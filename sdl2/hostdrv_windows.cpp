/*
 * Copyright (c) 2026 Nakata Maho
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
#include "hostdrv_windows.h"
#include "io/hostdrv_wire.h"

#include <winternl.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <utility>

namespace hostdrv {
#ifdef VAEG_HOSTDRV_WINDOWS_TEST
DWORD windows_test_name_error(std::wstring_view leaf);
void windows_test_note_flush();
#endif
namespace {

constexpr DWORD share_all = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
constexpr ULONG dont_reparse = 0x1000; // OBJ_DONT_REPARSE
constexpr DWORD reopen_flags = FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT;
constexpr std::size_t max_scan = 4096;
const HANDLE invalid = INVALID_HANDLE_VALUE;

using NtOpen = NTSTATUS (NTAPI *)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK,
    PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);

NtOpen native_open() {
    static const auto fn = reinterpret_cast<NtOpen>(reinterpret_cast<void (*)()>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtCreateFile")));
    return fn;
}

using NtSet = NTSTATUS (NTAPI *)(HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, FILE_INFORMATION_CLASS);

NtSet native_set() {
    static const auto fn = reinterpret_cast<NtSet>(reinterpret_cast<void (*)()>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtSetInformationFile")));
    return fn;
}

bool suppress_access_time(HANDLE handle) {
    const FILETIME suppress{0xffffffffu, 0xffffffffu};
    return SetFileTime(handle, nullptr, &suppress, nullptr);
}

std::wstring wide(std::string_view text) {
    if (text.empty() || text.size() > 32767) {
        return {};
    }
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), nullptr, 0);
    std::wstring result(length, L'\0');
    if (length && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()),
                                      result.data(), length) != length) {
        return {};
    }
    return result;
}

std::string utf8(std::wstring_view text) {
    const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), int(text.size()),
                                          nullptr, 0, nullptr, nullptr);
    std::string result(length, '\0');
    if (length && WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), int(text.size()),
                                     result.data(), length, nullptr, nullptr) != length) {
        return {};
    }
    return result;
}

bool component(std::wstring_view name) {
    if (name.empty() || name.size() > 255 || name.back() == L'.' || name.back() == L' ') {
        return false;
    }
    return std::none_of(name.begin(), name.end(), [](wchar_t ch) {
        return ch < 32 || std::wstring_view(L"/\\:*?\"<>|").find(ch) != std::wstring_view::npos;
    });
}

void trace(WindowsRoot::Diagnostic diagnostic, const char *stage, std::wstring_view name, DWORD code = 0) {
    if (diagnostic) diagnostic(stage, name, code);
}

DWORD last_error(const char *origin) {
    const DWORD error = GetLastError();
    hostdrv_diag_hint(origin, error);
    return error;
}

DWORD nt_dos_error(NTSTATUS status) {
    using Convert = ULONG (NTAPI *)(NTSTATUS);
    static const auto convert = reinterpret_cast<Convert>(reinterpret_cast<void (*)()>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlNtStatusToDosError")));
    return convert ? convert(status) : ERROR_MR_MID_NOT_FOUND;
}

int identity_error(DWORD error) {
    switch (error) {
    case ERROR_TOO_MANY_OPEN_FILES: return EMFILE;
    case ERROR_NOT_ENOUGH_MEMORY: case ERROR_OUTOFMEMORY: case ERROR_NO_SYSTEM_RESOURCES:
    case ERROR_NOT_ENOUGH_QUOTA: return ENOMEM;
    default: return EIO;
    }
}

// Verify only the leaf: the parent is a held object. Explicit mount paths
// can use Windows case folding, but never a short-name alias. Guest lookups
// still require the exact spelling returned by filesystem enumeration.
int name_error(HANDLE handle, std::wstring_view name, bool selecting, WindowsRoot::Diagnostic diagnostic,
               bool revalidate = false) {
#ifdef VAEG_HOSTDRV_WINDOWS_TEST
    if (revalidate) {
        const auto error = windows_test_name_error(name);
        if (error) return identity_error(error);
    }
#else
    (void)revalidate;
#endif
    // FileNameInfo can return the opened short alias instead of the real
    // leaf. Query the normalized spelling from the held object, not a path.
    std::array<wchar_t, 32768> buffer;
    const auto length = GetFinalPathNameByHandleW(handle, buffer.data(), DWORD(buffer.size()),
                                                  FILE_NAME_NORMALIZED | VOLUME_NAME_NONE);
    if (!length || length >= buffer.size()) {
        const DWORD error = length ? ERROR_INSUFFICIENT_BUFFER : GetLastError();
        hostdrv_diag_hint("win32_normalized_name", error);
        trace(diagnostic, "GetFinalPathNameByHandleW(normalized) Win32", name, error);
        return identity_error(error);
    }
    const std::wstring_view full(buffer.data(), length);
    const auto actual = full.substr(full.rfind(L'\\') + 1);
    if (actual == name) return 0;
    if (selecting) {
        const auto order = CompareStringOrdinal(name.data(), int(name.size()), actual.data(), int(actual.size()), TRUE);
        if (order == CSTR_EQUAL) return 0;
        if (!order) {
            const auto error = last_error("win32_compare_name");
            trace(diagnostic, "CompareStringOrdinal Win32", name, error);
            return identity_error(error);
        }
    }
    hostdrv_diag_hint("policy_name_mismatch", 0);
    trace(diagnostic, "Normalized requested spelling", name);
    trace(diagnostic, "Normalized actual spelling", actual);
    return EPERM;
}

unsigned query_error(int reason) {
    return reason == EPERM ? 5 : (reason == EMFILE || reason == ENOMEM) ? 4 : 31;
}

} // namespace

unsigned WindowsRoot::dos_error(DWORD error) {
    hostdrv_diag_hint("win32", error);
    switch (error) {
    case ERROR_FILE_NOT_FOUND: return 2;
    case ERROR_PATH_NOT_FOUND: return 3;
    case ERROR_ACCESS_DENIED: case ERROR_SHARING_VIOLATION: case ERROR_DIR_NOT_EMPTY:
    case ERROR_WRITE_PROTECT: case ERROR_DELETE_PENDING: case ERROR_CANNOT_MAKE:
    case ERROR_INVALID_NAME: case ERROR_CANT_ACCESS_FILE: return 5;
    case ERROR_LOCK_VIOLATION: return 33;
    case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL: case ERROR_DISK_QUOTA_EXCEEDED: return 39;
    case ERROR_FILE_EXISTS: case ERROR_ALREADY_EXISTS: return 80;
    default: return identity_error(error) == EIO ? 31 : 4;
    }
}

unsigned WindowsRoot::nt_error(NTSTATUS status) {
    const DWORD native = nt_dos_error(status);
    hostdrv_diag_hint("win32_nt", native);
    if (ULONG(status) == 0xc0000056u || ULONG(status) == 0xc0000121u || // DELETE_PENDING / CANNOT_DELETE
        ULONG(status) == 0xc000050bu || ULONG(status) == 0xc0000103u || // REPARSE_POINT_ENCOUNTERED / NOT_A_DIRECTORY
        ULONG(status) == 0xc00000bau) { // STATUS_FILE_IS_A_DIRECTORY
        return 5;
    }
    if (ULONG(status) == 0xc0000044u) return 39; // STATUS_QUOTA_EXCEEDED
    if (ULONG(status) == 0xc000009au) return 4; // STATUS_INSUFFICIENT_RESOURCES
    return dos_error(native);
}

namespace {

bool information(HANDLE handle, BY_HANDLE_FILE_INFORMATION &id, FILE_BASIC_INFO &basic,
                 WindowsRoot::Diagnostic diagnostic = nullptr, std::wstring_view name = {}, int *reason = nullptr) {
    const auto record = [&](DWORD error) {
        if (reason) *reason = identity_error(error);
        return error;
    };
    const DWORD type = GetFileType(handle);
    if (type != FILE_TYPE_DISK) {
        const DWORD error = type == FILE_TYPE_UNKNOWN ? last_error("win32_file_type") : 0;
        if (!error) hostdrv_diag_hint("policy_not_disk", type);
        if (error) record(error);
        else if (reason) *reason = EPERM;
        trace(diagnostic, "GetFileType type", name, type);
        if (error) trace(diagnostic, "GetFileType Win32", name, error);
        return false;
    }
    FILE_ATTRIBUTE_TAG_INFO tag{};
    if (!GetFileInformationByHandleEx(handle, FileAttributeTagInfo, &tag, sizeof(tag))) {
        trace(diagnostic, "GetFileInformationByHandleEx(FileAttributeTagInfo) Win32", name, record(last_error("win32_attribute_tag")));
        return false;
    }
    trace(diagnostic, "FileAttributeTagInfo attributes", name, tag.FileAttributes);
    trace(diagnostic, "FileAttributeTagInfo reparse tag", name, tag.ReparseTag);
    constexpr DWORD denied = FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE;
    if ((tag.FileAttributes & denied) || tag.ReparseTag) {
        hostdrv_diag_hint("policy_reparse_or_device", tag.ReparseTag ? tag.ReparseTag : tag.FileAttributes);
        if (reason) *reason = EPERM;
        return false;
    }
    if (!GetFileInformationByHandle(handle, &id)) {
        trace(diagnostic, "GetFileInformationByHandle Win32", name, record(last_error("win32_file_identity")));
        return false;
    }
    if (!GetFileInformationByHandleEx(handle, FileBasicInfo, &basic, sizeof(basic))) {
        trace(diagnostic, "GetFileInformationByHandleEx(FileBasicInfo) Win32", name, record(last_error("win32_basic_info")));
        return false;
    }
    if (basic.FileAttributes & denied) {
        hostdrv_diag_hint("policy_denied_attributes", basic.FileAttributes);
        if (reason) *reason = EPERM;
        trace(diagnostic, "FileBasicInfo denied attributes", name, basic.FileAttributes);
        return false;
    }
    return true;
}

bool eligible_file(const BY_HANDLE_FILE_INFORMATION &id) {
    return id.nNumberOfLinks == 1 && id.nFileSizeHigh == 0 && id.nFileSizeLow <= 0x7fffffffu;
}

bool eligible(HANDLE handle, std::uint64_t volume, bool require_directory,
              WindowsRoot::Diagnostic diagnostic = nullptr, std::wstring_view name = {}) {
    BY_HANDLE_FILE_INFORMATION id{};
    FILE_BASIC_INFO basic{};
    if (!information(handle, id, basic, diagnostic, name)) return false;
    if (id.dwVolumeSerialNumber != volume) {
        hostdrv_diag_hint("policy_cross_volume", 0);
        trace(diagnostic, "unexpected volume serial", name, id.dwVolumeSerialNumber);
        return false;
    }
    if (basic.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) return true;
    if (require_directory || !eligible_file(id)) hostdrv_diag_hint("policy_ineligible_object", id.nNumberOfLinks);
    if (require_directory) trace(diagnostic, "directory required", name, basic.FileAttributes);
    else if (id.nNumberOfLinks != 1) trace(diagnostic, "ineligible link count", name, id.nNumberOfLinks);
    else if (!eligible_file(id)) trace(diagnostic, "file exceeds DOS size limit", name);
    return !require_directory && eligible_file(id);
}

} // namespace

WindowsRoot::Handle::~Handle() { close_checked(); }
WindowsRoot::Handle::Handle(Handle &&other) noexcept
    : handle_(std::exchange(other.handle_, invalid)), ancestors_(std::move(other.ancestors_)) {}
WindowsRoot::Handle &WindowsRoot::Handle::operator=(Handle &&other) noexcept {
    if (this != &other) {
        close_checked();
        handle_ = std::exchange(other.handle_, invalid);
        ancestors_ = std::move(other.ancestors_);
    }
    return *this;
}
bool WindowsRoot::Handle::close_checked() noexcept {
    const bool closed = handle_ == invalid || CloseHandle(std::exchange(handle_, invalid));
    ancestors_.clear();
    return closed;
}

void WindowsRoot::Handle::retain_parent(Handle parent) {
    // checked_parent reserved room for its own leaf before any mutation.
    ancestors_.swap(parent.ancestors_);
    ancestors_.push_back(std::move(parent));
}

bool WindowsRoot::Handle::metadata(HostMetadata &out, Diagnostic diagnostic, int *error) const {
    const bool ok = sample(out, diagnostic, error, false);
    if (!ok && error && *error == EPERM) *error = EIO;
    return ok;
}

bool WindowsRoot::Handle::sample(HostMetadata &out, Diagnostic diagnostic, int *error, bool strict) const {
    if (error) *error = EIO;
    BY_HANDLE_FILE_INFORMATION id{};
    FILE_BASIC_INFO basic{};
    if (!information(handle_, id, basic, diagnostic, {}, error)) {
        return false;
    }
    if (strict && !(basic.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !eligible_file(id)) {
        if (error) *error = EPERM;
        return false;
    }
    const auto time = basic.LastWriteTime.QuadPart / 10000000 - 11644473600LL;
    out = {id.dwVolumeSerialNumber, (std::uint64_t(id.nFileIndexHigh) << 32) | id.nFileIndexLow,
           (std::uint64_t(id.nFileSizeHigh) << 32) | id.nFileSizeLow,
           std::uint64_t(basic.LastWriteTime.QuadPart), std::uint64_t(basic.ChangeTime.QuadPart),
           // The Windows CRT cannot represent pre-1970 dates in localtime_s.
           std::time_t(std::clamp(time, 0LL, 7500000000LL)),
           (basic.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0,
           basic.FileAttributes & (file_attributes | 0x10u)};
    return out.id != 0;
}

Identity WindowsRoot::Handle::same_object(const Handle &other, Diagnostic diagnostic) const {
    HostMetadata a{}, b{};
    int error;
    if (!metadata(a, diagnostic, &error) || !other.metadata(b, diagnostic, &error)) {
        return {Identity::error, error};
    }
    return {a.id == b.id && a.volume == b.volume && a.directory == b.directory ? Identity::same : Identity::different};
}

WindowsRoot::WindowsRoot(Handle root, std::wstring path, std::uint64_t volume)
    : root_(std::move(root)), volume_path_(std::move(path)), volume_(volume) {}

std::optional<WindowsRoot> WindowsRoot::select(const std::string &path, Diagnostic diagnostic) {
    return select(path, false, diagnostic);
}

std::optional<WindowsRoot> WindowsRoot::select(const std::string &path, bool writable, Diagnostic diagnostic) {
    if (!native_open() || (writable && !native_set())) {
        hostdrv_diag_hint("win32_native_api", ERROR_PROC_NOT_FOUND);
        trace(diagnostic, "Required native file API unavailable", {});
        return {};
    }
    auto text = wide(path);
    if (text.empty() && !path.empty()) {
        hostdrv_diag_hint("policy_invalid_utf8", 0);
        trace(diagnostic, "invalid or oversized UTF-8 selection", {});
        return {};
    }
    std::replace(text.begin(), text.end(), L'\\', L'/');
    if (text.size() < 3 || text[1] != L':' || text[2] != L'/' ||
        !((text[0] >= L'A' && text[0] <= L'Z') || (text[0] >= L'a' && text[0] <= L'z'))) {
        hostdrv_diag_hint("policy_fixed_drive_path", 0);
        trace(diagnostic, "absolute drive-letter path required", text);
        return {};
    }
    const std::wstring drive = text.substr(0, 2) + L"\\";
    const auto drive_type = GetDriveTypeW(drive.c_str());
    trace(diagnostic, "GetDriveTypeW type", drive, drive_type);
    if (drive_type != DRIVE_FIXED) {
        hostdrv_diag_hint("policy_drive_type", drive_type);
        return {};
    }
    Handle anchor(CreateFileW((L"\\\\?\\" + drive).c_str(), FILE_READ_ATTRIBUTES, share_all,
                             nullptr, OPEN_EXISTING, reopen_flags, nullptr));
    if (anchor.handle_ == invalid) {
        trace(diagnostic, "CreateFileW(volume root) Win32", drive, last_error("win32_volume_open"));
        return {};
    }
    wchar_t filesystem[16]{}, guid[64]{};
    DWORD serial = 0, flags = 0;
    if (!GetVolumeInformationByHandleW(anchor.handle_, nullptr, 0, &serial, nullptr, &flags,
                                       filesystem, DWORD(std::size(filesystem)))) {
        trace(diagnostic, "GetVolumeInformationByHandleW Win32", drive, last_error("win32_volume_info"));
        return {};
    }
    trace(diagnostic, "GetVolumeInformationByHandleW filesystem and flags", filesystem, flags);
    trace(diagnostic, "GetVolumeInformationByHandleW serial", drive, serial);
    if (std::wstring_view(filesystem) != L"NTFS") {
        hostdrv_diag_hint("policy_ntfs_required", 0);
        return {};
    }
    if (!eligible(anchor.handle_, serial, true, diagnostic, drive)) {
        return {};
    }
    // GUID volume naming is unavailable on remote providers. Require the
    // actual volume root, not SUBST or a redirected drive-letter subtree.
    const DWORD length = GetFinalPathNameByHandleW(anchor.handle_, guid, DWORD(std::size(guid)), VOLUME_NAME_GUID);
    if (!length) {
        trace(diagnostic, "GetFinalPathNameByHandleW(VOLUME_NAME_GUID) Win32", drive, last_error("win32_volume_guid"));
        return {};
    }
    if (length != 49 || std::wstring_view(guid, 11) != L"\\\\?\\Volume{" || guid[47] != L'}' || guid[48] != L'\\') {
        hostdrv_diag_hint("policy_volume_guid", length);
        trace(diagnostic, "GetFinalPathNameByHandleW not a GUID volume root (length)",
              length < std::size(guid) ? std::wstring_view(guid, length) : std::wstring_view{}, length);
        return {};
    }
    if (writable && (flags & FILE_READ_ONLY_VOLUME)) {
        hostdrv_diag_hint("policy_read_only_volume", 0);
        return {};
    }
    WindowsRoot result(std::move(anchor), std::wstring(guid, length), serial);
    result.writable_ = writable;
    if (text.size() > 3 && text.back() == L'/') {
        text.pop_back();
    }
    if (text.size() > 3) {
        auto selected = result.lookup(std::wstring_view(text).substr(3), nullptr, writable, nullptr,
                                      true, diagnostic, writable);
        if (!selected) {
            return {};
        }
        result.root_ = std::move(selected->leaf);
    }
    // Reject a mount that cannot obtain a directory handle with suppression.
    const auto probe = result.upgrade(result.root_, true, diagnostic);
    if (!probe) {
        return {};
    }
    return result;
}

std::optional<WindowsRoot::Lookup> WindowsRoot::lookup(std::wstring_view raw, const Handle *parent,
                                                      bool lock_leaf, int *error, bool selecting,
                                                      Diagnostic diagnostic, bool traverse_leaf) const {
    int ignored;
    if (!error) {
        error = &ignored;
    }
    *error = EIO;
    Lookup result{{}, Handle(invalid)};
    if (raw.empty()) {
        HANDLE copy = nullptr;
        if (parent || !DuplicateHandle(GetCurrentProcess(), root_.handle_, GetCurrentProcess(), &copy,
                                       0, FALSE, DUPLICATE_SAME_ACCESS)) {
            if (!parent) last_error("win32_duplicate_root");
            return {};
        }
        result.leaf = Handle(copy);
        return result;
    }
    const Handle *base = &root_;
    for (;;) {
        if (result.ancestors.size() >= 256) {
            hostdrv_diag_hint("policy_path_depth", 0);
            trace(diagnostic, "too many path components", {});
            return {};
        }
        const auto slash = raw.find(L'/');
        const bool leaf = slash == raw.npos;
        const auto name = raw.substr(0, slash);
        if (!component(name)) {
            hostdrv_diag_hint("policy_path_component", 0);
            trace(diagnostic, "invalid path component", name);
            *error = EPERM;
            return {};
        }
        if (leaf && parent) {
            const auto match = base->same_object(*parent, diagnostic);
            if (match.match != Identity::same) {
                if (match.match != Identity::error) hostdrv_diag_hint("policy_parent_identity", 0);
                *error = match.match == Identity::error ? match.reason : ENOENT;
                return {};
            }
        }
        UNICODE_STRING string{};
        string.Buffer = const_cast<PWSTR>(name.data());
        string.Length = string.MaximumLength = USHORT(name.size() * sizeof(wchar_t));
        OBJECT_ATTRIBUTES attrs{};
        InitializeObjectAttributes(&attrs, &string, dont_reparse | (selecting ? OBJ_CASE_INSENSITIVE : 0),
                                   base->handle_, nullptr);
        IO_STATUS_BLOCK io{};
        HANDLE handle = nullptr;
        // NTFS share checking ignores attribute-only opens. FILE_TRAVERSE
        // (FILE_EXECUTE) makes the directory handle participate in sharing
        // without granting FILE_LIST_DIRECTORY. Never request it on a leaf.
        const NTSTATUS status = native_open()(&handle, FILE_READ_ATTRIBUTES | SYNCHRONIZE |
                                               (leaf && !traverse_leaf ? 0 : FILE_TRAVERSE),
            &attrs, &io, nullptr, 0, leaf && !lock_leaf ? share_all : share_all & ~FILE_SHARE_DELETE,
            FILE_OPEN, FILE_OPEN_REPARSE_POINT | FILE_SYNCHRONOUS_IO_NONALERT |
                (leaf && !traverse_leaf ? 0 : FILE_DIRECTORY_FILE), nullptr, 0);
        if (status < 0) {
            const auto dos = traverse_leaf ? nt_error(status) : 0;
            hostdrv_diag_hint(leaf && !lock_leaf ? "win32_leaf_open" : "win32_no_delete_open", nt_dos_error(status));
            if (writable_ && ULONG(status) == 0xc0000056u) { // STATUS_DELETE_PENDING
                *error = EBUSY;
            } else if (ULONG(status) == 0xc000050bu) { // STATUS_REPARSE_POINT_ENCOUNTERED
                *error = ELOOP;
                trace(diagnostic, "NtCreateFile reparse point encountered (NTSTATUS)", name, ULONG(status));
            } else {
                if (traverse_leaf) {
                    if (ULONG(status) == 0xc0000103u) {
                        *error = ENOTDIR;
                        return {};
                    }
                    switch (dos) {
                    case 2: case 3: *error = ENOENT; break;
                    case 4: *error = EMFILE; break;
                    case 5: *error = EACCES; break;
                    }
                }
                trace(diagnostic, "NtCreateFile NTSTATUS", name, ULONG(status));
            }
            return {};
        }
        Handle pin(handle);
        if (!eligible(handle, volume_, !leaf || selecting || traverse_leaf, diagnostic, name)) {
            // Distinguish ineligible objects from metadata inspection errors.
            FILE_ATTRIBUTE_TAG_INFO tag{};
            BY_HANDLE_FILE_INFORMATION info{};
            if (GetFileInformationByHandleEx(handle, FileAttributeTagInfo, &tag, sizeof(tag)) &&
                ((tag.FileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)) || tag.ReparseTag)) {
                *error = ELOOP;
            } else if (GetFileType(handle) == FILE_TYPE_DISK && GetFileInformationByHandle(handle, &info) &&
                       !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !eligible_file(info)) {
                *error = EPERM;
            }
            return {};
        }
        if (const auto failure = name_error(handle, name, selecting, diagnostic)) {
            *error = failure == EPERM ? EIO : failure;
            return {};
        }
        if (leaf) {
            result.leaf = std::move(pin);
            return result;
        }
        result.ancestors.push_back(std::move(pin));
        base = &result.ancestors.back();
        raw.remove_prefix(slash + 1);
    }
}

std::optional<WindowsRoot::Handle> WindowsRoot::resolve(std::string_view raw, int *error) const {
    const auto path = wide(raw);
    if (!raw.empty() && path.empty()) {
        if (error) *error = EPERM;
        return {};
    }
    auto result = lookup(path, nullptr, false, error);
    return result ? std::optional<Handle>(std::move(result->leaf)) : std::nullopt;
}

std::optional<WindowsRoot::Handle> WindowsRoot::resolve_entry(std::string_view raw, const Handle &parent,
                                                             int *error) const {
    const auto path = wide(raw);
    if (path.empty()) {
        if (error) *error = EPERM;
        return {};
    }
    auto result = lookup(path, &parent, false, error);
    return result ? std::optional<Handle>(std::move(result->leaf)) : std::nullopt;
}

std::optional<WindowsRoot::Handle> WindowsRoot::upgrade(const Handle &metadata, bool directory,
                                                       Diagnostic diagnostic, int *error) const {
    HostMetadata before{};
    if (!eligible(metadata.handle_, volume_, directory, diagnostic, L"before reopen")) return {};
    if (!metadata.metadata(before, diagnostic) || before.directory != directory) {
        trace(diagnostic, "metadata identity or type check before reopen failed", {});
        return {};
    }
    // Open the checked NTFS object by ID, not by name. The metadata handle
    // stays live so the ID cannot be recycled and supplies the volume hint.
    // This also works for an exported root whose original name has moved.
    FILE_ID_DESCRIPTOR descriptor{};
    descriptor.dwSize = sizeof(descriptor);
    descriptor.Type = FileIdType;
    descriptor.FileId.QuadPart = static_cast<LONGLONG>(before.id);
    Handle data(OpenFileById(metadata.handle_, &descriptor,
                             (directory ? FILE_LIST_DIRECTORY : FILE_READ_DATA) |
                                 FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
                             share_all, nullptr, reopen_flags));
    if (data.handle_ == invalid) {
        trace(diagnostic, "OpenFileById Win32", {}, last_error("win32_open_by_id"));
        return {};
    }
    if (!eligible(data.handle_, volume_, directory, diagnostic, L"after reopen")) return {};
    const auto match = metadata.same_object(data, diagnostic);
    if (match.match != Identity::same) {
        if (error) *error = match.reason;
        if (match.match != Identity::error) hostdrv_diag_hint("policy_reopen_identity", 0);
        trace(diagnostic, "reopened object identity check failed", {});
        return {};
    }
    // -1 changes per-handle NTFS update behavior, not an on-disk timestamp.
    // Only the reopened handle can perform data operations; fail on refusal.
    if (!suppress_access_time(data.handle_)) {
        trace(diagnostic, "SetFileTime(suppress last access) Win32", {}, last_error("win32_no_atime"));
        return {};
    }
    return data;
}

std::optional<WindowsRoot::Handle> WindowsRoot::open_file(std::string_view raw, const Handle &parent,
                                                         const Handle &expected, int *error) const {
    const auto path = wide(raw);
    auto result = path.empty() ? std::nullopt : lookup(path, &parent, true, error);
    if (!result) {
        return {};
    }
    const auto match = result->leaf.same_object(expected);
    if (error) *error = match.reason;
    if (match.match != Identity::same) {
        return {};
    }
    // Keep the entire walk's no-delete handles alive until data authorization.
    return upgrade(result->leaf, false, nullptr, error);
}

bool WindowsRoot::read(const Handle &file, std::uint32_t offset, void *buffer,
                       std::uint16_t count, std::uint16_t &actual) {
    HostMetadata info{};
    if (offset > 0x7fffffffu || !count || count > 4096 || !file.metadata(info) ||
        info.directory || info.size > 0x7fffffffu) {
        return false;
    }
    LARGE_INTEGER position{};
    position.QuadPart = offset;
    DWORD done = 0;
    if (!SetFilePointerEx(file.handle_, position, nullptr, FILE_BEGIN) ||
        !ReadFile(file.handle_, buffer, std::min<DWORD>(count, 0x7fffffffu - offset), &done, nullptr)) {
        last_error("win32_read");
        return false;
    }
    actual = std::uint16_t(done);
    return true;
}

bool WindowsRoot::capacity(std::uint64_t &total) const {
    ULARGE_INTEGER bytes{};
    if (!GetDiskFreeSpaceExW(volume_path_.c_str(), nullptr, &bytes, nullptr)) {
        last_error("win32_disk_space");
        return false;
    }
    total = bytes.QuadPart;
    return true;
}

std::optional<WindowsRoot::Handle> WindowsRoot::checked_parent(std::string_view raw,
                                                               const Handle &expected, int *error) const {
    *error = EACCES;
    const auto path = wide(raw);
    if (!writable_ || (!raw.empty() && path.empty())) return {};
    auto walk = lookup(path, nullptr, true, error, false, nullptr, true);
    if (!walk) return {};
    const auto match = walk->leaf.same_object(expected);
    *error = match.match == Identity::different ? ENOENT : match.reason;
    if (match.match != Identity::same) return {};
    walk->ancestors.reserve(walk->ancestors.size() + 1);
    walk->leaf.ancestors_ = std::move(walk->ancestors);
    return std::move(walk->leaf);
}

WindowsRoot::Handle WindowsRoot::relative(const Handle &parent, std::wstring_view leaf, ACCESS_MASK access,
                                          ULONG sharing, ULONG disposition, ULONG options, ULONG attributes,
                                          NTSTATUS &status) {
    UNICODE_STRING name{};
    name.Buffer = const_cast<PWSTR>(leaf.data());
    name.Length = name.MaximumLength = USHORT(leaf.size() * sizeof(wchar_t));
    OBJECT_ATTRIBUTES object{};
    InitializeObjectAttributes(&object, &name, dont_reparse | (disposition == FILE_CREATE ? OBJ_CASE_INSENSITIVE : 0),
                               parent.handle_, nullptr);
    IO_STATUS_BLOCK io{};
    HANDLE handle = nullptr;
    status = native_open()(&handle, access | FILE_READ_ATTRIBUTES | SYNCHRONIZE, &object, &io, nullptr,
                          attributes, sharing, disposition,
                          options | FILE_OPEN_REPARSE_POINT | FILE_SYNCHRONOUS_IO_NONALERT, nullptr, 0);
    return Handle(status < 0 ? invalid : handle);
}

std::optional<WindowsRoot::Handle> WindowsRoot::checked_leaf(const Handle &parent, const std::string &leaf,
                                                            const Handle &expected, ACCESS_MASK access,
                                                            ULONG sharing, bool directory, unsigned &error) {
    error = 5;
    const auto name = wide(leaf);
    if (!component(name)) return {};
    NTSTATUS status;
    auto current = relative(parent, name, access, sharing, FILE_OPEN,
                            directory ? FILE_DIRECTORY_FILE : FILE_NON_DIRECTORY_FILE, 0, status);
    if (status < 0) {
        error = nt_error(status);
        return {};
    }
    HostMetadata prior{}, info{};
    if ((error = metadata_rw(expected, prior)) || (error = metadata_rw(current, info))) return {};
    if (info.directory != directory || info.volume != prior.volume) {
        error = 5;
        return {};
    }
    if (const auto failure = name_error(current.handle_, name, false, nullptr, true)) {
        error = query_error(failure);
        return {};
    }
    if (info.id != prior.id || info.directory != prior.directory) {
        error = 2;
        return {};
    }
    error = 0;
    return current;
}

std::optional<WindowsRoot::Handle> WindowsRoot::checked_file(const Handle &parent, const std::string &leaf,
                                                            const Handle &expected, unsigned access,
                                                            unsigned &error) {
    error = 5;
    if (access > 2) return {};
    constexpr ACCESS_MASK data[]{FILE_READ_DATA, FILE_WRITE_DATA, FILE_READ_DATA | FILE_WRITE_DATA};
    auto file = checked_leaf(parent, leaf, expected, data[access] | FILE_WRITE_ATTRIBUTES,
                             share_all & ~FILE_SHARE_DELETE, false, error);
    if (file && !suppress_access_time(file->handle_)) {
        error = dos_error(GetLastError());
        return {};
    }
    return file;
}

unsigned WindowsRoot::make(const Handle &parent, const std::string &leaf, unsigned attributes, bool directory,
                           std::optional<Handle> &file, std::optional<Handle> &pin) {
    const auto name = wide(leaf);
    HostMetadata base{};
    if (!component(name) || !parent.metadata(base) || !base.directory || (attributes & ~file_attributes)) return 5;
    NTSTATUS status;
    const ULONG type = directory ? FILE_DIRECTORY_FILE : FILE_NON_DIRECTORY_FILE;
    // Internal write access permits flushing even a DOS read-access create;
    // the service enforces the guest access independently. Install attributes
    // at creation, including read-only, before publishing either handle.
    const auto access = directory ? FILE_TRAVERSE : FILE_READ_DATA | FILE_WRITE_DATA | FILE_WRITE_ATTRIBUTES;
    auto created = relative(parent, name, access, share_all & ~FILE_SHARE_DELETE, FILE_CREATE, type,
                            attributes ? attributes : FILE_ATTRIBUTE_NORMAL, status);
    if (status < 0) return nt_error(status);
    auto identity = relative(parent, name, 0, share_all, FILE_OPEN, type, 0, status);
    if (status < 0 || !eligible(created.handle_, base.volume, directory) ||
        name_error(created.handle_, name, false, nullptr) || identity.same_object(created).match != Identity::same ||
        (!directory && (!suppress_access_time(created.handle_) || flush(created)))) {
        return uncertain;
    }
    if (!directory) file = std::move(created);
    pin = std::move(identity);
    return 0;
}

unsigned WindowsRoot::create(const Handle &parent, const std::string &leaf, unsigned access, unsigned attributes,
                             std::optional<Handle> &file, std::optional<Handle> &pin) {
    return access > 2 ? 5 : make(parent, leaf, attributes, false, file, pin);
}

unsigned WindowsRoot::mkdir(const Handle &parent, const std::string &leaf, std::optional<Handle> &pin) {
    std::optional<Handle> unused;
    const auto result = make(parent, leaf, 0, true, unused, pin);
    return result == 80 ? 5 : result;
}

unsigned WindowsRoot::remove(const Handle &parent, const std::string &leaf, const Handle &expected, bool directory) {
    if (!writable_) return 5;
    unsigned error;
    auto file = checked_leaf(parent, leaf, expected, DELETE | FILE_READ_DATA, 0, directory, error);
    if (!file) return error;
    HostMetadata info{};
    if (const auto failure = metadata_rw(*file, info)) return failure;
    if (!directory && (info.attributes & 1)) return 5;
    // Classic disposition would leave a pending name while a metadata-only
    // host pin survives. POSIX disposition removes the name on our close.
    ULONG flags = 0x1 | 0x2; // FILE_DISPOSITION_DELETE | FILE_DISPOSITION_POSIX_SEMANTICS
    IO_STATUS_BLOCK io{};
    const auto status = native_set()(file->handle_, &io, &flags, sizeof(flags),
                                     static_cast<FILE_INFORMATION_CLASS>(64)); // FileDispositionInformationEx
    if (status < 0) {
        switch (ULONG(status)) {
        case 0xc0000003u: case 0xc00000bbu: case 0xc000000du: // invalid class, not supported, invalid parameter
            if (!logged_disposition_unsupported_) {
                std::fputs("HOSTDRV: NTFS POSIX delete disposition is unsupported here\n", stderr);
                logged_disposition_unsupported_ = true;
            }
            return 5;
        default: return nt_error(status);
        }
    }
    return file->close_checked() ? 0 : uncertain;
}

unsigned WindowsRoot::rename(const Handle &parent, const std::string &leaf, const Handle &expected,
                             const Handle &destination, const std::string &new_leaf) {
    const auto name = wide(new_leaf);
    if (!writable_ || !component(name)) return 5;
    unsigned error;
    auto file = checked_leaf(parent, leaf, expected, DELETE | FILE_READ_DATA, 0, false, error);
    if (!file) return error;
    if (leaf == new_leaf && parent.same_object(destination).match == Identity::same) return 0;
    // Native layout (not the Win32 wrapper's variable-length allocation).
    struct RenameInfo {
        BOOLEAN replace;
        HANDLE parent;
        ULONG length;
        wchar_t name[255];
    } info{};
    info.parent = destination.handle_;
    info.length = ULONG(name.size() * sizeof(wchar_t));
    std::copy(name.begin(), name.end(), info.name);
    IO_STATUS_BLOCK io{};
    const auto status = native_set()(file->handle_, &io, &info,
        ULONG(offsetof(RenameInfo, name)) + info.length, FileRenameInformation);
    if (status < 0) {
        const auto result = nt_error(status);
        return result == 80 ? 5 : result;
    }
    return !name_error(file->handle_, name, false, nullptr) && file->close_checked() ? 0 : uncertain;
}

unsigned WindowsRoot::metadata_rw(const Handle &file, HostMetadata &info) {
    int error;
    return file.sample(info, nullptr, &error, true) ? 0 : query_error(error);
}

unsigned WindowsRoot::set_attributes(const Handle &file, unsigned attributes) {
    HostMetadata info{};
    if ((attributes & ~file_attributes) || metadata_rw(file, info) || info.directory) return 5;
    FILE_BASIC_INFO current{};
    if (!GetFileInformationByHandleEx(file.handle_, FileBasicInfo, &current, sizeof(current))) {
        return dos_error(GetLastError());
    }
    FILE_BASIC_INFO update{}; // Leave all timestamps unchanged.
    update.FileAttributes = (current.FileAttributes & ~(file_attributes | FILE_ATTRIBUTE_NORMAL)) | attributes;
    if (!update.FileAttributes) update.FileAttributes = FILE_ATTRIBUTE_NORMAL;
    return SetFileInformationByHandle(file.handle_, FileBasicInfo, &update, sizeof(update))
        ? 0 : dos_error(GetLastError());
}

unsigned WindowsRoot::set_mtime(const Handle &file, std::time_t time) {
    FILE_BASIC_INFO update{};
    update.LastWriteTime.QuadPart = (std::int64_t(time) + 11644473600LL) * 10000000;
    return SetFileInformationByHandle(file.handle_, FileBasicInfo, &update, sizeof(update))
        ? 0 : dos_error(GetLastError());
}

unsigned WindowsRoot::set_length(const Handle &file, std::uint32_t length) {
    FILE_END_OF_FILE_INFO end{};
    end.EndOfFile.QuadPart = length;
    if (length > 0x7fffffffu) return 5;
    return SetFileInformationByHandle(file.handle_, FileEndOfFileInfo, &end, sizeof(end))
        ? 0 : dos_error(GetLastError());
}

unsigned WindowsRoot::write(const Handle &file, std::uint32_t offset, const void *data,
                            std::uint16_t count, std::uint16_t &actual) {
    actual = 0;
    if (!count || count > 4096 || std::uint64_t(offset) + count > 0x7fffffffu) return 5;
    LARGE_INTEGER position{};
    position.QuadPart = offset;
    DWORD done = 0;
    if (!SetFilePointerEx(file.handle_, position, nullptr, FILE_BEGIN)) return dos_error(GetLastError());
    const bool ok = WriteFile(file.handle_, data, count, &done, nullptr);
    const auto error = ok ? 0 : dos_error(GetLastError());
    actual = std::uint16_t(done);
    return error ? error : (done == count ? 0 : 31);
}

unsigned WindowsRoot::flush(const Handle &file) {
#ifdef VAEG_HOSTDRV_WINDOWS_TEST
    windows_test_note_flush();
#endif
    return FlushFileBuffers(file.handle_) ? 0 : dos_error(GetLastError());
}

bool WindowsRoot::capacity_rw(std::uint64_t &total, std::uint64_t &available) const {
    ULARGE_INTEGER bytes{}, free{};
    if (!GetDiskFreeSpaceExW(volume_path_.c_str(), &free, &bytes, nullptr)) return false;
    total = bytes.QuadPart;
    available = std::min(total, free.QuadPart);
    return true;
}

bool WindowsRoot::enumerate(std::string_view raw, const Handle &expected, std::vector<Entry> &entries,
                            int *error) const {
    const auto matches = [&](const Handle &pin) {
        const auto match = pin.same_object(expected);
        if (error) *error = match.reason;
        return match.match == Identity::same;
    };
    const auto path = wide(raw);
    if (!raw.empty() && path.empty()) {
        return false;
    }
    auto locked = lookup(path, nullptr, true, nullptr);
    if (!locked || !matches(locked->leaf)) {
        return false;
    }
    const auto listing = upgrade(locked->leaf, true, nullptr, error);
    if (!listing) {
        return false;
    }
    locked.reset();
    std::vector<Entry> staged;
    std::size_t scanned = 0;
    auto mode = FileIdBothDirectoryRestartInfo;
    alignas(FILE_ID_BOTH_DIR_INFO) std::array<unsigned char, 16384> buffer;
    while (GetFileInformationByHandleEx(listing->handle_, mode, buffer.data(), DWORD(buffer.size()))) {
        mode = FileIdBothDirectoryInfo;
        std::size_t offset = 0;
        for (;;) {
            constexpr auto fixed = offsetof(FILE_ID_BOTH_DIR_INFO, FileName);
            if (++scanned > max_scan || buffer.size() - offset < fixed) {
                return false;
            }
            const auto *info = reinterpret_cast<const FILE_ID_BOTH_DIR_INFO *>(buffer.data() + offset);
            const auto next = info->NextEntryOffset;
            if ((next && (next < fixed || next > buffer.size() - offset || next % alignof(FILE_ID_BOTH_DIR_INFO))) ||
                info->FileNameLength % sizeof(wchar_t) ||
                info->FileNameLength > (next ? next : buffer.size() - offset) - fixed) {
                return false;
            }
            const std::wstring_view name(info->FileName, info->FileNameLength / sizeof(wchar_t));
            if (component(name)) {
                auto spelling = utf8(name);
                if (!spelling.empty()) {
                    staged.push_back({std::move(spelling), std::uint64_t(info->FileId.QuadPart)});
                }
            }
            if (!next) break;
            offset += next;
        }
    }
    const DWORD failure = GetLastError();
    if (failure != ERROR_NO_MORE_FILES) {
        hostdrv_diag_hint("win32_enumeration", failure);
        return false;
    }
    const auto current = resolve(raw);
    if (!current || !matches(*current)) {
        return false;
    }
    entries.swap(staged);
    return true;
}

} // namespace hostdrv
