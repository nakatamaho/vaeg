/*
 * Copyright (c) 2026 Nakata Maho
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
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

#include "sdlapi.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <locale.h>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#if defined(VAEG_HAVE_LIBARCHIVE)
#include <archive.h>
#include <archive_entry.h>
#endif

#include "compiler.h"
#include "diskdrv.h"
#include "fddfile.h"
#include "fdd_d88.h"
#include "dosio.h"
#include "dropmedia.h"
#include "gui/gui.h"
#include "gui/ui_text.h"
#include "io/td2img.h"
#include "io/td2va.h"
#include "np2.h"
#include "pccore.h"
#include "sysmng.h"

namespace {

namespace fs = std::filesystem;

constexpr std::uintmax_t kMaxImageBytes = 64u * 1024u * 1024u;
constexpr std::uintmax_t kMaxExtractedBytes = 128u * 1024u * 1024u;
constexpr std::size_t kMaxArchiveEntries = 4096;
constexpr std::size_t kMaxImageCandidates = 256;
constexpr const char kArchiveSourceDirectoryFile[] = ".source-directory";
/* M116: the archive an image was extracted from, for 最近の起動. */
constexpr const char kArchiveSourceFile[] = ".source-archive";

struct DiskCandidate {
	std::string path;
	std::string basename;
	std::string source_directory;
	std::string origin; /* M110: the dropped file (an archive or the image) */
};

std::vector<std::string> g_dropped_paths;
std::string g_status;
std::string g_session_references[2];
std::string g_session_td2_references[2]; /* M196: 2TD paths a --2td option replaced */
std::string g_mounted_archive_paths[2];
std::string g_archive_source_directories[2];

static std::string ascii_lower(std::string value) {
	std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
		return static_cast<char>(std::tolower(ch));
	});
	return value;
}

static std::string path_extension(const std::string &path) {
	return ascii_lower(fs::u8path(path).extension().u8string());
}

static std::string display_file_name(const std::string &path) {
	std::string name = fs::u8path(path).filename().u8string();
	const std::size_t separator = name.find_last_of("/\\");
	if (separator != std::string::npos) {
		name.erase(0, separator + 1);
	}
	return name;
}

static const char *const kImageExtensions[] = {".d88", ".88d", ".d98", ".98d", ".fdi", ".xdf",
                                               ".hdm", ".dup", ".2hd", ".tfd", ".img"};

static bool image_extension_supported(const std::string &path) {
	const std::string extension = path_extension(path);

	return std::any_of(std::begin(kImageExtensions), std::end(kImageExtensions),
	                   [&extension](const char *candidate) {
		                   return extension == candidate;
	                   });
}

static std::string compressed_image_basename(const std::string &path) {
	const std::string name = fs::u8path(path).filename().u8string();
	const std::string lower_name = ascii_lower(name);

	for (const char *image_extension : kImageExtensions) {
		const std::string suffix = std::string(image_extension) + ".xz";
		if ((lower_name.size() >= suffix.size()) &&
		    (lower_name.compare(lower_name.size() - suffix.size(), suffix.size(), suffix) == 0)) {
			return name.substr(0, name.size() - 3);
		}
	}
	return std::string();
}

static bool compressed_image_extension_supported(const std::string &path) {
	return !compressed_image_basename(path).empty();
}

/* Cassette tape images (M106): opened from an archive through the tape menu. */
static bool tape_extension_supported(const std::string &path) {
	const std::string extension = path_extension(path);

	return (extension == ".cmt") || (extension == ".t88");
}

/* zip, 7z and lzh only: compressed single images are disk images. */
static bool tape_archive_extension_supported(const std::string &path) {
	const std::string extension = path_extension(path);

	return (extension == ".zip") || (extension == ".7z") || (extension == ".lzh");
}

static bool archive_extension_supported(const std::string &path) {
	const std::string extension = path_extension(path);

	return (extension == ".zip") || (extension == ".7z") || (extension == ".lzh") ||
	       compressed_image_extension_supported(path);
}

/* M196: 2TD drive images (.2td, and .d88 used as 2TD media), and their
 * archives: zip, 7z, lzh and an xz-compressed single .2td or .d88. */
static bool td2_image_extension_supported(const std::string &path) {
	const std::string extension = path_extension(path);

	return (extension == ".2td") || (extension == ".d88");
}

static std::string td2_compressed_image_basename(const std::string &path) {
	const std::string name = fs::u8path(path).filename().u8string();
	const std::string lower_name = ascii_lower(name);

	for (const char *suffix : {".2td.xz", ".d88.xz"}) {
		const std::size_t length = std::strlen(suffix);
		if ((lower_name.size() > length) &&
		    (lower_name.compare(lower_name.size() - length, length, suffix) == 0)) {
			return name.substr(0, name.size() - 3);
		}
	}
	return std::string();
}

static bool td2_archive_extension_supported(const std::string &path) {
	const std::string extension = path_extension(path);

	return (extension == ".zip") || (extension == ".7z") || (extension == ".lzh") ||
	       !td2_compressed_image_basename(path).empty();
}

/* M196: what an image is, by its content.  A .2td or .d88 file that the 2TD
 * image reader (io/td2img.c, M174) opens is usable in a 2TD drive; with the
 * 2TD media type (50h) it is a 2TD-format image, which an FDD cannot use.
 * Any other image with an FDD extension is an FDD image. */
static unsigned image_kind(const std::string &path) {
	unsigned kind = 0;
	bool td2_format = false;

	if (td2_image_extension_supported(path)) {
		std::error_code ec;
		const std::uintmax_t size = fs::file_size(fs::u8path(path), ec);
		if (!ec && (size >= 0x20) && (size <= kMaxImageBytes)) {
			std::vector<uint8_t> buffer(static_cast<std::size_t>(size));
			std::ifstream input(fs::u8path(path), std::ios::binary);
			input.read(reinterpret_cast<char *>(buffer.data()),
			           static_cast<std::streamsize>(buffer.size()));
			std::unique_ptr<TD2IMG> image(new (std::nothrow) TD2IMG);
			if (input && (image != nullptr) &&
			    (td2img_open(image.get(), buffer.data(), buffer.size()) == TD2IMG_OK)) {
				kind |= DROPMEDIA_IMAGE_TD2;
				td2_format = td2img_is_2td(image.get()) != 0;
			}
		}
	}
	if (td2_format) {
		kind |= DROPMEDIA_IMAGE_TD2_FORMAT;
	} else if (image_extension_supported(path)) {
		kind |= DROPMEDIA_IMAGE_FDD;
	}
	return kind;
}

/* M196: a dropped image goes to a 2TD drive when it is a 2TD-format image,
 * or a 2TD-usable image (a .2td file) that no FDD can take. */
static bool drop_to_td2(unsigned kind) {
	return ((kind & DROPMEDIA_IMAGE_TD2_FORMAT) != 0) ||
	       (((kind & DROPMEDIA_IMAGE_FDD) == 0) && ((kind & DROPMEDIA_IMAGE_TD2) != 0));
}

/* M196: what a drop extracts from an archive: FDD and 2TD images. */
static bool drop_extension_supported(const std::string &path) {
	return image_extension_supported(path) || td2_image_extension_supported(path);
}

static bool candidate_less(const DiskCandidate &left, const DiskCandidate &right) {
	const std::string left_name = ascii_lower(left.basename);
	const std::string right_name = ascii_lower(right.basename);

	if (left_name != right_name) {
		return left_name < right_name;
	}
	return left.path < right.path;
}

static bool archive_path_safe(const char *entry_path) {
	std::string normalized;
	fs::path path;

	if ((entry_path == nullptr) || (entry_path[0] == '\0')) {
		return false;
	}
	normalized = entry_path;
	std::replace(normalized.begin(), normalized.end(), '\\', '/');
	if ((normalized.size() >= 3) && std::isalpha(static_cast<unsigned char>(normalized[0])) &&
	    (normalized[1] == ':') && (normalized[2] == '/')) {
		return false;
	}
	path = fs::u8path(normalized);
	if (path.is_absolute() || path.has_root_name() || path.has_root_directory()) {
		return false;
	}
	for (const fs::path &component : path) {
		const std::string name = component.u8string();
		if ((name == "..") || name.empty()) {
			return false;
		}
	}
	return true;
}

#if defined(VAEG_HAVE_LIBARCHIVE)
#if !defined(_WIN32)
class ScopedArchiveLocale {
  public:
	ScopedArchiveLocale() : locale_(create_utf8_locale()), previous_(nullptr) {
		if (locale_ != nullptr) {
			previous_ = uselocale(locale_);
		}
	}

	~ScopedArchiveLocale() {
		if (previous_ != nullptr) {
			uselocale(previous_);
		}
		if (locale_ != nullptr) {
			freelocale(locale_);
		}
	}

	ScopedArchiveLocale(const ScopedArchiveLocale &) = delete;
	ScopedArchiveLocale &operator=(const ScopedArchiveLocale &) = delete;

  private:
	static locale_t create_utf8_locale() {
		static const char *names[] = {"C.UTF-8", "C.utf8", "en_US.UTF-8", ""};

		for (const char *name : names) {
			locale_t locale = newlocale(LC_CTYPE_MASK, name, nullptr);
			if (locale != nullptr) {
				return locale;
			}
		}
		return nullptr;
	}

	locale_t locale_;
	locale_t previous_;
};
#endif

static fs::path archive_storage_root(void) {
	char path[MAX_PATH];

	file_getstatepath(path, sizeof(path), "archive-drop");
	return fs::u8path(path);
}

static bool path_is_within(const fs::path &path, const fs::path &directory) {
	const fs::path normalized_path = path.lexically_normal();
	const fs::path normalized_directory = directory.lexically_normal();
	auto path_part = normalized_path.begin();
	auto directory_part = normalized_directory.begin();

	for (; directory_part != normalized_directory.end(); directory_part++, path_part++) {
		if ((path_part == normalized_path.end()) || (*path_part != *directory_part)) {
			return false;
		}
	}
	return true;
}

static std::string archive_source_directory(const std::string &archive_path) {
	std::error_code ec;
	fs::path path = fs::absolute(fs::u8path(archive_path), ec);

	if (ec) {
		path = fs::u8path(archive_path);
	}
	path = path.parent_path();
	return path.empty() ? std::string() : path.u8string();
}

static void write_archive_source_directory(const fs::path &archive_directory,
                                           const std::string &source_directory) {
	if (source_directory.empty() || (source_directory.size() >= MAX_PATH)) {
		return;
	}
	std::ofstream output(archive_directory / kArchiveSourceDirectoryFile,
	                     std::ios::binary | std::ios::trunc);
	if (output) {
		output.write(source_directory.data(),
		             static_cast<std::streamsize>(source_directory.size()));
	}
}

static void write_archive_source(const fs::path &archive_directory,
                                 const std::string &archive_path) {
	std::error_code ec;
	const std::string absolute = fs::absolute(fs::u8path(archive_path), ec).u8string();
	if (ec || absolute.empty() || (absolute.size() >= MAX_PATH)) {
		return;
	}
	std::ofstream output(archive_directory / kArchiveSourceFile,
	                     std::ios::binary | std::ios::trunc);
	if (output) {
		output.write(absolute.data(), static_cast<std::streamsize>(absolute.size()));
	}
}

static fs::path managed_archive_directory(const std::string &mounted_path,
                                          const fs::path &storage_root) {
	std::error_code ec;
	const fs::path root = storage_root.lexically_normal();
	fs::path path = fs::absolute(fs::u8path(mounted_path), ec);

	if (ec) {
		path = fs::u8path(mounted_path);
	}
	path = path.lexically_normal();
	if (!path_is_within(path, root)) {
		return fs::path();
	}
	const fs::path relative = path.lexically_relative(root);
	if (relative.empty()) {
		return fs::path();
	}
	auto component = relative.begin();
	if (component == relative.end()) {
		return fs::path();
	}
	const fs::path batch_name = *component++;
	if (batch_name.u8string().rfind("drop-", 0) != 0) {
		return fs::path();
	}
	if (component == relative.end()) {
		return fs::path();
	}
	const fs::path image_name = *component;
	const std::string image_name_string = image_name.u8string();
	if ((image_name_string.size() != 4) ||
	    (!std::all_of(image_name_string.begin(), image_name_string.end(), [](unsigned char ch) {
		    return std::isdigit(ch) != 0;
	    }))) {
		return fs::path();
	}
	return root / batch_name / image_name;
}

static std::string read_archive_source_directory(const std::string &mounted_path,
                                                 const fs::path &storage_root) {
	const fs::path archive_directory = managed_archive_directory(mounted_path, storage_root);
	char buffer[MAX_PATH];

	if (archive_directory.empty()) {
		return std::string();
	}
	std::ifstream input(archive_directory / kArchiveSourceDirectoryFile, std::ios::binary);
	if (!input) {
		return std::string();
	}
	input.read(buffer, sizeof(buffer));
	const std::streamsize size = input.gcount();
	if ((size <= 0) || (size >= static_cast<std::streamsize>(sizeof(buffer)))) {
		return std::string();
	}
	const std::string source_directory(buffer, static_cast<std::size_t>(size));
	std::error_code ec;
	if ((source_directory.find('\0') != std::string::npos) ||
	    (!fs::is_directory(fs::u8path(source_directory), ec)) || ec) {
		return std::string();
	}
	return source_directory;
}

/* M116: the archive written by write_archive_source, if it still exists. */
static std::string read_archive_source(const std::string &mounted_path,
                                       const fs::path &storage_root) {
	const fs::path directory = managed_archive_directory(mounted_path, storage_root);
	char buffer[MAX_PATH];

	if (directory.empty()) {
		return std::string();
	}
	std::ifstream input(directory / kArchiveSourceFile, std::ios::binary);
	if (!input) {
		return std::string();
	}
	input.read(buffer, sizeof(buffer));
	const std::streamsize count = input.gcount();
	if ((count <= 0) || (count >= static_cast<std::streamsize>(sizeof(buffer)))) {
		return std::string();
	}
	const std::string path(buffer, static_cast<std::size_t>(count));
	std::error_code ec;
	if ((path.find('\0') != std::string::npos) || !fs::is_regular_file(fs::u8path(path), ec) ||
	    ec) {
		return std::string();
	}
	return path;
}

static std::string read_archive_source_directory(const std::string &mounted_path) {
	return read_archive_source_directory(mounted_path, archive_storage_root());
}

static fs::path create_archive_directory(const fs::path &root, std::string *error) {
	std::error_code ec;
	std::random_device random;

	if ((!fs::create_directories(root, ec)) && ec) {
		*error = "archive storage directory is unavailable";
		return fs::path();
	}
	for (unsigned int attempt = 0; attempt < 64; attempt++) {
		char name[64];
		std::snprintf(name, sizeof(name), "drop-%08x-%02u", random(), attempt);
		fs::path candidate = root / name;
		if (fs::create_directory(candidate, ec)) {
			return candidate;
		}
		if (ec && (ec != std::errc::file_exists)) {
			break;
		}
		ec.clear();
	}
	*error = "could not create an archive storage directory";
	return fs::path();
}

static bool write_test_archive_payloads(
    const fs::path &path, bool seven_zip,
    const std::vector<std::pair<const char *, const std::string *>> &entries) {
#if !defined(_WIN32)
	ScopedArchiveLocale archive_locale;
#endif
	struct archive *writer = archive_write_new();
	int result;

	if (writer == nullptr) {
		return false;
	}
	result =
	    seven_zip ? archive_write_set_format_7zip(writer) : archive_write_set_format_zip(writer);
	if ((!seven_zip) && (result == ARCHIVE_OK)) {
		result = archive_write_set_options(writer, "zip:compression=deflate");
	}
	if (result == ARCHIVE_OK) {
		result = archive_write_open_filename(writer, path.u8string().c_str());
	}
	for (const auto &[entry_path, payload] : entries) {
		struct archive_entry *entry = archive_entry_new();
		if ((result != ARCHIVE_OK) || (entry == nullptr)) {
			if (entry != nullptr) {
				archive_entry_free(entry);
			}
			result = ARCHIVE_FATAL;
			break;
		}
		archive_entry_set_pathname_utf8(entry, entry_path);
		archive_entry_set_filetype(entry, AE_IFREG);
		archive_entry_set_perm(entry, 0600);
		archive_entry_set_size(entry, static_cast<la_int64_t>(payload->size()));
		result = archive_write_header(writer, entry);
		if (result == ARCHIVE_OK) {
			result = (archive_write_data(writer, payload->data(), payload->size()) ==
			          static_cast<la_ssize_t>(payload->size()))
			             ? ARCHIVE_OK
			             : ARCHIVE_FATAL;
		}
		archive_entry_free(entry);
	}
	if (archive_write_close(writer) != ARCHIVE_OK) {
		result = ARCHIVE_FATAL;
	}
	archive_write_free(writer);
	return result == ARCHIVE_OK;
}

static bool write_test_archive_entries(const fs::path &path, bool seven_zip,
                                       const std::vector<const char *> &entry_paths) {
	static const std::string payload = "D88";
	std::vector<std::pair<const char *, const std::string *>> entries;
	for (const char *entry_path : entry_paths) {
		entries.emplace_back(entry_path, &payload);
	}
	return write_test_archive_payloads(path, seven_zip, entries);
}

static bool write_test_archive(const fs::path &path, bool seven_zip, const char *entry_path) {
	return write_test_archive_entries(path, seven_zip, {entry_path});
}

static bool write_test_xz_image(const fs::path &path) {
#if !defined(_WIN32)
	ScopedArchiveLocale archive_locale;
#endif
	struct archive *writer = archive_write_new();
	struct archive_entry *entry;
	static const char payload[] = "D88";
	int result;

	if (writer == nullptr) {
		return false;
	}
	result = archive_write_set_format_raw(writer);
	if (result == ARCHIVE_OK) {
		result = archive_write_add_filter_xz(writer);
	}
	if (result == ARCHIVE_OK) {
		result = archive_write_open_filename(writer, path.u8string().c_str());
	}
	entry = archive_entry_new();
	if ((result != ARCHIVE_OK) || (entry == nullptr)) {
		if (entry != nullptr) {
			archive_entry_free(entry);
		}
		archive_write_free(writer);
		return false;
	}
	archive_entry_set_pathname_utf8(entry, "test.d88");
	archive_entry_set_filetype(entry, AE_IFREG);
	archive_entry_set_perm(entry, 0600);
	archive_entry_set_size(entry, sizeof(payload) - 1);
	result = archive_write_header(writer, entry);
	if (result == ARCHIVE_OK) {
		result = (archive_write_data(writer, payload, sizeof(payload) - 1) ==
		          static_cast<la_ssize_t>(sizeof(payload) - 1))
		             ? ARCHIVE_OK
		             : ARCHIVE_FATAL;
	}
	archive_entry_free(entry);
	if (archive_write_close(writer) != ARCHIVE_OK) {
		result = ARCHIVE_FATAL;
	}
	archive_write_free(writer);
	return result == ARCHIVE_OK;
}

static bool extract_xz_image(const std::string &image_path, const std::string &basename,
                             std::vector<DiskCandidate> *images, std::string *error,
                             const fs::path &storage_root) {
	const std::string source_directory = archive_source_directory(image_path);
	struct archive *reader;
	struct archive_entry *entry;
	fs::path temp_dir;
	fs::path output_dir;
	fs::path output_path;
	std::uintmax_t image_bytes = 0;
	std::uintmax_t total_bytes = 0;
	char buffer[16384];
	int result;

	if (basename.empty()) {
		*error = "compressed image has an unsupported name";
		return false;
	}
	temp_dir = create_archive_directory(storage_root, error);
	if (temp_dir.empty()) {
		return false;
	}
	reader = archive_read_new();
	if (reader == nullptr) {
		fs::remove_all(temp_dir);
		*error = "libarchive initialization failed";
		return false;
	}
	archive_read_support_filter_all(reader);
	result = archive_read_support_format_raw(reader);
	if (result != ARCHIVE_OK) {
		archive_read_free(reader);
		fs::remove_all(temp_dir);
		*error = "raw archive support is unavailable";
		return false;
	}
#if defined(_WIN32)
	result = archive_read_open_filename_w(reader, fs::u8path(image_path).c_str(), 10240);
#else
	result = archive_read_open_filename(reader, image_path.c_str(), 10240);
#endif
	if (result != ARCHIVE_OK) {
		*error = archive_error_string(reader) ? archive_error_string(reader) : "image open failed";
		archive_read_free(reader);
		fs::remove_all(temp_dir);
		return false;
	}
	result = archive_read_next_header(reader, &entry);
	if ((result != ARCHIVE_OK) || (archive_entry_filetype(entry) != AE_IFREG) ||
	    (archive_entry_symlink(entry) != nullptr) || (archive_entry_hardlink(entry) != nullptr)) {
		*error = archive_error_string(reader) ? archive_error_string(reader)
		                                      : "compressed image payload is invalid";
		archive_read_free(reader);
		fs::remove_all(temp_dir);
		return false;
	}
	output_dir = temp_dir / "0000";
	std::error_code ec;
	if ((!fs::create_directory(output_dir, ec)) || ec) {
		*error = "could not create an archive extraction directory";
		archive_read_free(reader);
		fs::remove_all(temp_dir);
		return false;
	}
	output_path = output_dir / fs::u8path(basename);
	{
		std::ofstream output(output_path, std::ios::binary | std::ios::trunc);
		if (!output) {
			*error = "could not create an extracted disk image";
			archive_read_free(reader);
			fs::remove_all(temp_dir);
			return false;
		}
		for (;;) {
			const la_ssize_t count = archive_read_data(reader, buffer, sizeof(buffer));
			if (count == 0) {
				break;
			}
			if (count < 0) {
				*error = archive_error_string(reader) ? archive_error_string(reader)
				                                      : "compressed image extraction failed";
				archive_read_free(reader);
				fs::remove_all(temp_dir);
				return false;
			}
			if ((static_cast<std::uintmax_t>(count) > (kMaxImageBytes - image_bytes)) ||
			    (static_cast<std::uintmax_t>(count) > (kMaxExtractedBytes - total_bytes))) {
				*error = "compressed image extraction limit exceeded";
				archive_read_free(reader);
				fs::remove_all(temp_dir);
				return false;
			}
			output.write(buffer, count);
			if (!output) {
				*error = "could not write an extracted disk image";
				archive_read_free(reader);
				fs::remove_all(temp_dir);
				return false;
			}
			image_bytes += static_cast<std::uintmax_t>(count);
			total_bytes += static_cast<std::uintmax_t>(count);
		}
	}
	result = archive_read_next_header(reader, &entry);
	if (result != ARCHIVE_EOF) {
		*error = "compressed image contains more than one payload";
		archive_read_free(reader);
		fs::remove_all(temp_dir);
		return false;
	}
	archive_read_free(reader);
	write_archive_source_directory(output_dir, source_directory);
	write_archive_source(output_dir, image_path);
	if ((output_path.u8string().size() >= MAX_PATH) || (image_bytes == 0)) {
		*error = (image_bytes == 0) ? "compressed image is empty"
		                            : "extracted disk image path is too long";
		fs::remove_all(temp_dir);
		return false;
	}
	images->push_back({output_path.u8string(), basename, source_directory});
	return true;
}

/* Extract the archive's regular files that accept() takes (disk images by
 * default, tape images for the tape menu); kind names them in errors. */
static bool extract_archive_images(const std::string &archive_path,
                                   std::vector<DiskCandidate> *images, std::string *error,
                                   const fs::path &storage_root,
                                   bool (*accept)(const std::string &) = image_extension_supported,
                                   const char *kind = "disk image") {
	struct archive *reader;
	struct archive_entry *entry;
	fs::path temp_dir;
	std::uintmax_t total_bytes;
	std::size_t entry_count;
	std::size_t image_count;
	const std::size_t initial_image_count = images->size();
	const std::string source_directory = archive_source_directory(archive_path);
#if !defined(_WIN32)
	ScopedArchiveLocale archive_locale;
#endif
	int result;

	if ((accept == image_extension_supported) &&
	    compressed_image_extension_supported(archive_path)) {
		return extract_xz_image(archive_path, compressed_image_basename(archive_path), images,
		                        error, storage_root);
	}
	if ((accept == td2_image_extension_supported) &&
	    !td2_compressed_image_basename(archive_path).empty()) {
		return extract_xz_image(archive_path, td2_compressed_image_basename(archive_path), images,
		                        error, storage_root);
	}

	temp_dir = create_archive_directory(storage_root, error);
	if (temp_dir.empty()) {
		return false;
	}
	reader = archive_read_new();
	if (reader == nullptr) {
		fs::remove_all(temp_dir);
		*error = "libarchive initialization failed";
		return false;
	}
	archive_read_support_filter_all(reader);
	archive_read_support_format_all(reader);
#if defined(_WIN32)
	result = archive_read_open_filename_w(reader, fs::u8path(archive_path).c_str(), 10240);
#else
	result = archive_read_open_filename(reader, archive_path.c_str(), 10240);
#endif
	if (result != ARCHIVE_OK) {
		*error =
		    archive_error_string(reader) ? archive_error_string(reader) : "archive open failed";
		archive_read_free(reader);
		fs::remove_all(temp_dir);
		return false;
	}
	total_bytes = 0;
	entry_count = 0;
	image_count = 0;
	while ((result = archive_read_next_header(reader, &entry)) == ARCHIVE_OK) {
		const char *entry_path = archive_entry_pathname_utf8(entry);
		if (entry_path == nullptr) {
			entry_path = archive_entry_pathname(entry);
		}
		entry_count++;
		if (entry_count > kMaxArchiveEntries) {
			*error = "archive contains too many entries";
			goto extract_error;
		}
		if (!archive_path_safe(entry_path)) {
			*error = "archive contains an unsafe path";
			goto extract_error;
		}
		if ((archive_entry_symlink(entry) != nullptr) ||
		    (archive_entry_hardlink(entry) != nullptr)) {
			*error = "archive links are not allowed";
			goto extract_error;
		}
		if ((archive_entry_filetype(entry) != AE_IFREG) || (!accept(entry_path))) {
			archive_read_data_skip(reader);
			continue;
		}
		if (image_count >= kMaxImageCandidates) {
			*error = "archive contains too many disk images";
			goto extract_error;
		}
		const la_int64_t declared_size = archive_entry_size(entry);
		if ((declared_size < 0) || (static_cast<std::uintmax_t>(declared_size) > kMaxImageBytes) ||
		    (static_cast<std::uintmax_t>(declared_size) > (kMaxExtractedBytes - total_bytes))) {
			*error = "archive disk image exceeds the extraction limit";
			goto extract_error;
		}
		fs::path basename = fs::u8path(entry_path).filename();
		char subdir_name[16];
		std::snprintf(subdir_name, sizeof(subdir_name), "%04zu", image_count);
		fs::path output_dir = temp_dir / subdir_name;
		fs::path output_path = output_dir / basename;
		std::error_code ec;
		if ((!fs::create_directory(output_dir, ec)) || ec) {
			*error = "could not create an archive extraction directory";
			goto extract_error;
		}
		std::ofstream output(output_path, std::ios::binary | std::ios::trunc);
		if (!output) {
			*error = "could not create an extracted disk image";
			goto extract_error;
		}
		std::uintmax_t image_bytes = 0;
		char buffer[16384];
		for (;;) {
			la_ssize_t count = archive_read_data(reader, buffer, sizeof(buffer));
			if (count == 0) {
				break;
			}
			if (count < 0) {
				*error = archive_error_string(reader) ? archive_error_string(reader)
				                                      : "archive extraction failed";
				goto extract_error;
			}
			if ((static_cast<std::uintmax_t>(count) > (kMaxImageBytes - image_bytes)) ||
			    (static_cast<std::uintmax_t>(count) > (kMaxExtractedBytes - total_bytes))) {
				*error = "archive extraction limit exceeded";
				goto extract_error;
			}
			output.write(buffer, count);
			if (!output) {
				*error = "could not write an extracted disk image";
				goto extract_error;
			}
			image_bytes += static_cast<std::uintmax_t>(count);
			total_bytes += static_cast<std::uintmax_t>(count);
		}
		output.close();
		if (!output) {
			*error = "could not finish an extracted disk image";
			goto extract_error;
		}
		write_archive_source_directory(output_dir, source_directory);
		write_archive_source(output_dir, archive_path);
		if (output_path.u8string().size() >= MAX_PATH) {
			*error = "extracted disk image path is too long";
			goto extract_error;
		}
		images->push_back({output_path.u8string(), basename.u8string(), source_directory});
		image_count++;
	}
	if (result != ARCHIVE_EOF) {
		*error =
		    archive_error_string(reader) ? archive_error_string(reader) : "archive read failed";
		goto extract_error;
	}
	archive_read_free(reader);
	if (image_count == 0) {
		fs::remove_all(temp_dir);
		*error = std::string("archive contains no supported ") + kind;
		return false;
	}
	return true;

extract_error:
	archive_read_free(reader);
	fs::remove_all(temp_dir);
	images->resize(initial_image_count);
	return false;
}
#endif

static void remember_archive_source(std::size_t drive, const std::string &mounted_path,
                                    const std::string &source_directory) {
	if (drive >= 2) {
		return;
	}
	if (mounted_path.empty() || source_directory.empty()) {
		g_mounted_archive_paths[drive].clear();
		g_archive_source_directories[drive].clear();
		return;
	}
	g_mounted_archive_paths[drive] = mounted_path;
	g_archive_source_directories[drive] = source_directory;
}

static void append_status_line(const std::string &line) {
	if (!g_status.empty()) {
		g_status += '\n';
	}
	g_status += line;
}

#if defined(VAEG_HAVE_LIBARCHIVE)
/* M196: every image extracted from the same archive as mounted_path, in
 * the order the archive's disks go into the drives; empty when the path
 * is not an extracted image. */
static std::vector<DiskCandidate> archive_members(const std::string &mounted_path,
                                                  const fs::path &storage_root) {
	std::vector<DiskCandidate> members;
	const fs::path directory = managed_archive_directory(mounted_path, storage_root);
	std::error_code ec;

	if (directory.empty()) {
		return members;
	}
	for (const fs::directory_entry &image_directory :
	     fs::directory_iterator(directory.parent_path(), ec)) {
		const std::string image_name = image_directory.path().filename().u8string();
		if ((image_name.size() != 4) ||
		    (!std::all_of(image_name.begin(), image_name.end(), [](unsigned char ch) {
			    return std::isdigit(ch) != 0;
		    }))) {
			continue;
		}
		std::error_code inner;
		for (const fs::directory_entry &entry :
		     fs::directory_iterator(image_directory.path(), inner)) {
			const std::string name = entry.path().filename().u8string();
			std::error_code file_error;
			if (name.empty() || (name[0] == '.') || !entry.is_regular_file(file_error) ||
			    file_error) {
				continue;
			}
			const std::string path = entry.path().u8string();
			members.push_back(
			    {path, name, read_archive_source_directory(path, storage_root), std::string()});
		}
	}
	std::sort(members.begin(), members.end(), candidate_less);
	return members;
}
#endif

/* M196: whether two paths are images extracted from the same archive. */
static bool same_archive(const std::string &first, const std::string &second) {
#if defined(VAEG_HAVE_LIBARCHIVE)
	const fs::path root = archive_storage_root();
	const fs::path first_directory = managed_archive_directory(first, root);
	const fs::path second_directory = managed_archive_directory(second, root);
	return !first_directory.empty() && !second_directory.empty() &&
	       (first_directory.parent_path() == second_directory.parent_path());
#else
	(void)first;
	(void)second;
	return false;
#endif
}

/* Put one extracted or dropped image into drive (its first disk). */
static void mount_candidate(const DiskCandidate &image, std::size_t drive) {
	diskdrv_setfdd(static_cast<REG8>(drive), image.path.c_str(), 0);
	file_cpyname(np2oscfg.fdd_image[drive], image.path.c_str(), sizeof(np2oscfg.fdd_image[drive]));
	np2oscfg.fdd_image_index[drive] = 0; /* M120: the first disk */
	remember_archive_source(drive, image.path, image.source_directory);
	sysmng_update(SYS_UPDATEOSCFG);
}

/* M196: the status line for the disks of an archive that went into no
 * drive; they stay extracted and are offered in the FDD ディスク menus. */
static std::string other_disks_status(std::size_t count) {
	return std::to_string(count) +
	       ui_text(" more disk image(s) in the archive: choose them from FDD1/FDD2 ディスク.");
}

static void mount_candidates(std::vector<DiskCandidate> *images, std::size_t first_drive) {
	if ((images == nullptr) || (first_drive >= 2)) {
		return;
	}
	const std::size_t capacity = 2 - first_drive;
	std::sort(images->begin(), images->end(), candidate_less);
	const std::vector<DiskCandidate> all = *images;
	// M124: an archive of several disks opened for FDD2 (from its history or
	// a recent boot that recorded the archive for both drives) puts its
	// second disk there, as when it is opened for FDD1, not its first.
	if ((first_drive == 1) && (images->size() >= 2)) {
		images->erase(images->begin());
	}
	const std::size_t mounted = std::min(images->size(), capacity);
	for (std::size_t index = 0; index < mounted; index++) {
		mount_candidate((*images)[index], first_drive + index);
	}
	// M196: the other disks of a mounted archive stay extracted and can be
	// chosen later; other dropped files are not kept.
	std::size_t kept = 0;
	std::size_t ignored = 0;
	for (const DiskCandidate &image : all) {
		bool in_drive = false;
		bool sibling = false;
		for (std::size_t index = 0; index < mounted; index++) {
			in_drive = in_drive || ((*images)[index].path == image.path);
			sibling = sibling || same_archive(image.path, (*images)[index].path);
		}
		if (!in_drive) {
			(sibling ? kept : ignored)++;
		}
	}
	if (kept != 0) {
		append_status_line(other_disks_status(kept));
	}
	if (ignored != 0) {
		append_status_line("Ignored " + std::to_string(ignored) + " additional disk image(s).");
	}
	// M120: one multi-image D88 for FDD1 also puts its second disk in FDD2.
	if ((first_drive == 0) && (images->size() == 1) &&
	    (fddd88_images((*images)[0].path.c_str(), nullptr, 0) >= 2)) {
		const DiskCandidate &image = (*images)[0];
		diskdrv_setfddex(1, image.path.c_str(), 0, 1);
		file_cpyname(np2oscfg.fdd_image[1], image.path.c_str(), sizeof(np2oscfg.fdd_image[1]));
		np2oscfg.fdd_image_index[1] = 1;
		remember_archive_source(1, image.path, image.source_directory);
		sysmng_update(SYS_UPDATEOSCFG);
		append_status_line("FDD2: disk 2 of the same file.");
	}
	dropmedia_prune_storage();
}

/* M196: put dropped 2TD images into 2TD1/2TD2 in name order, only into
 * drives the 2TD drive count configures; a drive configured but not yet
 * attached takes its image at the next reset.  Not pruned here. */
static void mount_td2_candidates(std::vector<DiskCandidate> *images) {
	const UINT configured = std::min<UINT>(np2cfg.td2_drives, 2);
	std::vector<std::string> inserted;

	std::sort(images->begin(), images->end(), candidate_less);
	for (std::size_t index = 0; index < images->size(); index++) {
		const DiskCandidate &image = (*images)[index];
		const UINT slot = static_cast<UINT>(index);
		if (slot >= 2) {
			break;
		}
		if (slot >= configured) {
			append_status_line("2TD image " + image.basename + " not inserted: no 2TD" +
			                   std::to_string(slot + 1) +
			                   ui_text(" drive; set 模擬 > 詳細設定 > 2TD ドライブ数 and reset."));
			continue;
		}
		if (slot < td2va_drives()) {
			if (!td2va_insert(slot, image.path.c_str())) {
				append_status_line("2TD" + std::to_string(slot + 1) +
				                   ": not a usable 2TD image: " + image.basename);
				continue;
			}
			append_status_line("2TD" + std::to_string(slot + 1) + ": " + image.basename);
		} else {
			append_status_line("2TD" + std::to_string(slot + 1) + ": " + image.basename +
			                   " (configured; reset to attach the drive)");
		}
		file_cpyname(np2cfg.td2img[slot], image.path.c_str(), sizeof(np2cfg.td2img[slot]));
		sysmng_update(SYS_UPDATECFG);
		gui_history_add(GUI_HISTORY_TD2_1 + static_cast<int>(slot),
		                image.origin.empty() ? image.path.c_str() : image.origin.c_str());
		inserted.push_back(image.path);
	}
	std::size_t kept = 0;
	for (const DiskCandidate &image : *images) {
		const bool in_drive =
		    std::find(inserted.begin(), inserted.end(), image.path) != inserted.end();
		const bool sibling =
		    std::any_of(inserted.begin(), inserted.end(), [&image](const std::string &path) {
			    return same_archive(image.path, path);
		    });
		if (!in_drive && sibling) {
			kept++;
		}
	}
	if (kept != 0) {
		append_status_line(
		    std::to_string(kept) +
		    ui_text(" more 2TD image(s) in the archive: choose them from 2TD1/2TD2 ディスク."));
	}
}

#if defined(VAEG_HAVE_LIBARCHIVE)
/* M196: the FDD and 2TD images of a dropped archive or compressed image. */
static bool extract_drop_archive(const std::string &path, std::vector<DiskCandidate> *images,
                                 std::string *error) {
	if (compressed_image_extension_supported(path)) {
		return extract_archive_images(path, images, error, archive_storage_root());
	}
	if (!td2_compressed_image_basename(path).empty()) {
		return extract_archive_images(path, images, error, archive_storage_root(),
		                              td2_image_extension_supported, "2TD image");
	}
	return extract_archive_images(path, images, error, archive_storage_root(),
	                              drop_extension_supported, "disk image");
}
#endif

static void process_drop_batch(void) {
	std::vector<DiskCandidate> found;
	std::vector<DiskCandidate> images;
	std::vector<DiskCandidate> td2_images;

	g_status.clear();
	for (const std::string &path : g_dropped_paths) {
		std::error_code ec;
		const fs::path fs_path = fs::u8path(path);
		if ((!fs::is_regular_file(fs_path, ec)) || ec) {
			append_status_line("Drop ignored: file not found: " + display_file_name(path));
			continue;
		}
		if (drop_extension_supported(path)) {
			if (path.size() >= MAX_PATH) {
				append_status_line("Drop ignored: path is too long: " + display_file_name(path));
				continue;
			}
			found.push_back({path, fs_path.filename().u8string(), std::string()});
			continue;
		}
		if (archive_extension_supported(path) || td2_archive_extension_supported(path)) {
#if defined(VAEG_HAVE_LIBARCHIVE)
			std::string error;
			const std::size_t first = found.size();
			if (!extract_drop_archive(path, &found, &error)) {
				append_status_line("Archive drop failed: " + error + ": " +
				                   fs_path.filename().u8string());
			}
			for (std::size_t index = first; index < found.size(); index++) {
				found[index].origin = path;
			}
#else
			append_status_line("Archive drop unavailable: this build has no LibArchive support.");
#endif
			continue;
		}
		append_status_line("Unsupported dropped file: " + fs_path.filename().u8string());
	}
	// M196: each image goes to the FDD or 2TD drives by its content.
	for (const DiskCandidate &image : found) {
		const unsigned kind = image_kind(image.path);
		if (drop_to_td2(kind)) {
			td2_images.push_back(image);
		} else if ((kind & DROPMEDIA_IMAGE_FDD) != 0) {
			images.push_back(image);
		} else {
			append_status_line("Drop ignored: not a usable disk image: " + image.basename);
		}
	}
	// 2TD first: mount_candidates prunes the storage, which must already see
	// the 2TD drives' new images.
	if (!td2_images.empty()) {
		mount_td2_candidates(&td2_images);
	}
	if (!images.empty()) {
		mount_candidates(&images, 0);
		/* mount_candidates sorted the list: entry N went into FDD N+1. */
		for (std::size_t drive = 0; (drive < images.size()) && (drive < 2); drive++) {
			const DiskCandidate &image = images[drive];
			gui_history_add(static_cast<int>(drive),
			                image.origin.empty() ? image.path.c_str() : image.origin.c_str());
		}
	} else {
		dropmedia_prune_storage();
		if (td2_images.empty() && g_status.empty()) {
			g_status = "Drop contained no supported disk image.";
		}
	}
	g_dropped_paths.clear();
}

} // namespace

extern "C" BOOL dropmedia_process_event(const void *event) {
	const SDL_Event *sdl_event;

	if (event == nullptr) {
		return FALSE;
	}
	sdl_event = static_cast<const SDL_Event *>(event);
	switch (sdl_event->type) {
	case SDL_DROPBEGIN:
		g_dropped_paths.clear();
		return TRUE;

	case SDL_DROPFILE:
		if (sdl_event->drop.file != nullptr) {
			g_dropped_paths.emplace_back(sdl_event->drop.file);
			SDL_free(sdl_event->drop.file);
		}
		return TRUE;

	case SDL_DROPCOMPLETE:
		process_drop_batch();
		return TRUE;

	default:
		return FALSE;
	}
}

extern "C" BOOL dropmedia_path_is_archive(const char *path) {
	return ((path != nullptr) && archive_extension_supported(path)) ? TRUE : FALSE;
}

extern "C" BOOL dropmedia_path_is_tape_archive(const char *path) {
	return ((path != nullptr) && tape_archive_extension_supported(path)) ? TRUE : FALSE;
}

/* Extract the first .cmt/.t88 (by name) of a zip/7z/lzh archive into the
 * managed storage and return its path; the tape is read into memory when
 * it is opened, so later pruning of the storage does not affect it. */
extern "C" BOOL dropmedia_extract_tape(const char *path, char *extracted, UINT size) {
	g_status.clear();
	if ((path == nullptr) || (extracted == nullptr) || (size == 0) ||
	    !tape_archive_extension_supported(path)) {
		g_status = "Archive open failed: not a zip, 7z or lzh archive.";
		return FALSE;
	}
#if defined(VAEG_HAVE_LIBARCHIVE)
	std::vector<DiskCandidate> tapes;
	std::string error;

	if (!extract_archive_images(path, &tapes, &error, archive_storage_root(),
	                            tape_extension_supported, "tape image")) {
		g_status = "Archive open failed: " + error + ": " + fs::u8path(path).filename().u8string();
		return FALSE;
	}
	std::sort(tapes.begin(), tapes.end(), candidate_less);
	if (tapes[0].path.size() >= size) {
		g_status = "Archive open failed: extracted tape path is too long.";
		return FALSE;
	}
	std::memcpy(extracted, tapes[0].path.c_str(), tapes[0].path.size() + 1);
	g_status = "Tape " + tapes[0].basename + " from " + fs::u8path(path).filename().u8string();
	if (tapes.size() > 1) {
		g_status += " (first of " + std::to_string(tapes.size()) + " tape images)";
	}
	return TRUE;
#else
	g_status = "Archive open unavailable: this build has no LibArchive support.";
	return FALSE;
#endif
}

extern "C" BOOL dropmedia_mount_archive(const char *path, UINT first_drive) {
	g_status.clear();
	if ((path == nullptr) || (path[0] == '\0')) {
		g_status = "Archive open failed: path is empty.";
		return FALSE;
	}
	if (first_drive >= 2) {
		g_status = "Archive open failed: invalid FDD drive.";
		return FALSE;
	}
	if (!archive_extension_supported(path)) {
		g_status = "Archive open failed: unsupported archive extension.";
		return FALSE;
	}
	std::error_code ec;
	if ((!fs::is_regular_file(fs::u8path(path), ec)) || ec) {
		g_status = "Archive open failed: file not found.";
		return FALSE;
	}
#if defined(VAEG_HAVE_LIBARCHIVE)
	std::vector<DiskCandidate> images;
	std::string error;

	if (!extract_archive_images(path, &images, &error, archive_storage_root())) {
		g_status = "Archive open failed: " + error + ": " + fs::u8path(path).filename().u8string();
		return FALSE;
	}
	mount_candidates(&images, first_drive);
	return TRUE;
#else
	g_status = "Archive open unavailable: this build has no LibArchive support.";
	return FALSE;
#endif
}

/* M196: the images extracted from the same archive as mounted_path, in
 * drive order; 0 when mounted_path is not an extracted image. */
extern "C" UINT dropmedia_archive_members(const char *mounted_path, char (*paths)[MAX_PATH],
                                          UINT max_paths) {
#if defined(VAEG_HAVE_LIBARCHIVE)
	if ((mounted_path == nullptr) || (mounted_path[0] == '\0')) {
		return 0;
	}
	const std::vector<DiskCandidate> members =
	    archive_members(mounted_path, archive_storage_root());
	UINT count = 0;
	for (const DiskCandidate &member : members) {
		if ((paths == nullptr) || (count >= max_paths) || (member.path.size() >= MAX_PATH)) {
			break;
		}
		file_cpyname(paths[count], member.path.c_str(), MAX_PATH);
		count++;
	}
	return count;
#else
	(void)mounted_path;
	(void)paths;
	(void)max_paths;
	return 0;
#endif
}

/* M196: extract the archive again and put its image named member (disk
 * image of a multi-image D88) into drive alone, as a recent boot recorded. */
extern "C" BOOL dropmedia_mount_archive_member(const char *path, UINT drive, const char *member,
                                               UINT image) {
	g_status.clear();
	if ((path == nullptr) || (path[0] == '\0') || (member == nullptr) || (member[0] == '\0') ||
	    (drive >= 2) || !archive_extension_supported(path)) {
		g_status = "Archive open failed: invalid archive disk.";
		return FALSE;
	}
	std::error_code ec;
	if ((!fs::is_regular_file(fs::u8path(path), ec)) || ec) {
		g_status = "Archive open failed: file not found.";
		return FALSE;
	}
#if defined(VAEG_HAVE_LIBARCHIVE)
	std::vector<DiskCandidate> images;
	std::string error;

	if (!extract_archive_images(path, &images, &error, archive_storage_root())) {
		g_status = "Archive open failed: " + error + ": " + fs::u8path(path).filename().u8string();
		return FALSE;
	}
	std::sort(images.begin(), images.end(), candidate_less);
	const auto found =
	    std::find_if(images.begin(), images.end(), [member](const DiskCandidate &candidate) {
		    return candidate.basename == member;
	    });
	if (found == images.end()) {
		g_status = std::string("Archive open failed: no disk image ") + member + " in " +
		           fs::u8path(path).filename().u8string();
		dropmedia_prune_storage();
		return FALSE;
	}
	diskdrv_setfddex(static_cast<REG8>(drive), found->path.c_str(), 0, image);
	file_cpyname(np2oscfg.fdd_image[drive], found->path.c_str(), sizeof(np2oscfg.fdd_image[drive]));
	np2oscfg.fdd_image_index[drive] = static_cast<BYTE>(image);
	remember_archive_source(drive, found->path, found->source_directory);
	sysmng_update(SYS_UPDATEOSCFG);
	dropmedia_prune_storage();
	return TRUE;
#else
	(void)image;
	g_status = "Archive open unavailable: this build has no LibArchive support.";
	return FALSE;
#endif
}

extern "C" UINT dropmedia_image_kind(const char *path) {
	return ((path != nullptr) && (path[0] != '\0')) ? image_kind(path) : 0;
}

extern "C" BOOL dropmedia_path_is_td2_archive(const char *path) {
	return ((path != nullptr) && td2_archive_extension_supported(path)) ? TRUE : FALSE;
}

/* M196: extract the .2td/.d88 images of an archive for a 2TD drive and
 * return the one named member, or the first by name when member is empty.
 * The caller records the path in the 2TD configuration, which keeps the
 * extracted images from being pruned. */
extern "C" BOOL dropmedia_extract_td2(const char *path, const char *member, char *extracted,
                                      UINT size) {
	g_status.clear();
	if ((path == nullptr) || (extracted == nullptr) || (size == 0) ||
	    !td2_archive_extension_supported(path)) {
		g_status = "Archive open failed: not a 2TD archive (zip, 7z, lzh, .2td.xz, .d88.xz).";
		return FALSE;
	}
	extracted[0] = '\0';
#if defined(VAEG_HAVE_LIBARCHIVE)
	std::vector<DiskCandidate> images;
	std::string error;

	if (!extract_archive_images(path, &images, &error, archive_storage_root(),
	                            td2_image_extension_supported, "2TD image")) {
		g_status = "Archive open failed: " + error + ": " + fs::u8path(path).filename().u8string();
		return FALSE;
	}
	std::sort(images.begin(), images.end(), candidate_less);
	// the first 2TD-format image by name, else the first image
	auto chosen = std::find_if(images.begin(), images.end(), [](const DiskCandidate &candidate) {
		return (image_kind(candidate.path) & DROPMEDIA_IMAGE_TD2_FORMAT) != 0;
	});
	if (chosen == images.end()) {
		chosen = images.begin();
	}
	if ((member != nullptr) && (member[0] != '\0')) {
		chosen =
		    std::find_if(images.begin(), images.end(), [member](const DiskCandidate &candidate) {
			    return candidate.basename == member;
		    });
		if (chosen == images.end()) {
			g_status = std::string("Archive open failed: no 2TD image ") + member + " in " +
			           fs::u8path(path).filename().u8string();
			return FALSE;
		}
	}
	if (chosen->path.size() >= size) {
		g_status = "Archive open failed: extracted 2TD image path is too long.";
		return FALSE;
	}
	file_cpyname(extracted, chosen->path.c_str(), static_cast<int>(size));
	g_status = "2TD image " + chosen->basename + " from " + fs::u8path(path).filename().u8string();
	if (images.size() > 1) {
		g_status += " (" + std::to_string(images.size() - 1) +
		            ui_text(" more: choose them from 2TD1/2TD2 ディスク)");
	}
	return TRUE;
#else
	(void)member;
	g_status = "Archive open unavailable: this build has no LibArchive support.";
	return FALSE;
#endif
}

/* M116: the archive a managed (extracted) image came from; FALSE when the
 * image is not one or the archive no longer exists. */
extern "C" BOOL dropmedia_source_archive(const char *mounted_path, char *archive, UINT size) {
	if ((archive != nullptr) && (size != 0)) {
		archive[0] = '\0';
	}
#if defined(VAEG_HAVE_LIBARCHIVE)
	if ((mounted_path == nullptr) || (mounted_path[0] == '\0') || (archive == nullptr) ||
	    (size == 0)) {
		return FALSE;
	}
	const std::string path = read_archive_source(mounted_path, archive_storage_root());
	if (path.empty() || (path.size() >= size)) {
		return FALSE;
	}
	file_cpyname(archive, path.c_str(), static_cast<int>(size));
	return TRUE;
#else
	(void)mounted_path;
	return FALSE;
#endif
}

extern "C" BOOL dropmedia_fdd_source_directory(UINT drive, const char *mounted_path,
                                               char *directory, UINT directory_size) {
	if ((directory != nullptr) && (directory_size != 0)) {
		directory[0] = '\0';
	}
	if ((drive >= 2) || (mounted_path == nullptr) || (mounted_path[0] == '\0') ||
	    (directory == nullptr) || (directory_size == 0)) {
		return FALSE;
	}
#if defined(VAEG_HAVE_LIBARCHIVE)
	// M196: another disk of the same archive chosen from the FDD menu
	if (g_mounted_archive_paths[drive] != mounted_path) {
		const std::string source_directory = read_archive_source_directory(mounted_path);
		if (!source_directory.empty()) {
			remember_archive_source(drive, mounted_path, source_directory);
		}
	}
#endif
	if ((g_mounted_archive_paths[drive] != mounted_path) ||
	    g_archive_source_directories[drive].empty() ||
	    (g_archive_source_directories[drive].size() >= directory_size)) {
		return FALSE;
	}
	std::error_code ec;
	if ((!fs::is_directory(fs::u8path(g_archive_source_directories[drive]), ec)) || ec) {
		return FALSE;
	}
	file_cpyname(directory, g_archive_source_directories[drive].c_str(),
	             static_cast<int>(directory_size));
	return TRUE;
}

extern "C" const char *dropmedia_status(void) {
	return g_status.c_str();
}

#if defined(VAEG_HAVE_LIBARCHIVE)
static bool storage_directory_referenced(const fs::path &directory, const char *const *references,
                                         std::size_t reference_count) {
	for (std::size_t index = 0; index < reference_count; index++) {
		if ((references[index] != nullptr) && (references[index][0] != '\0') &&
		    path_is_within(fs::u8path(references[index]), directory)) {
			return true;
		}
	}
	return false;
}

static void prune_storage_root(const fs::path &root, const char *const *references,
                               std::size_t reference_count) {
	std::error_code ec;

	if ((!fs::exists(root, ec)) || ec) {
		return;
	}
	for (const fs::directory_entry &batch : fs::directory_iterator(root, ec)) {
		if (ec) {
			return;
		}
		const std::string batch_name = batch.path().filename().u8string();
		if ((batch_name.rfind("drop-", 0) != 0) || (!batch.is_directory(ec)) || ec) {
			ec.clear();
			continue;
		}
		// M196: an archive in a drive keeps all its extracted disks, so that
		// any of them can be chosen; an archive in no drive goes as a whole.
		if (storage_directory_referenced(batch.path(), references, reference_count)) {
			continue;
		}
		for (const fs::directory_entry &image : fs::directory_iterator(batch.path(), ec)) {
			if (ec) {
				return;
			}
			const std::string image_name = image.path().filename().u8string();
			if ((image_name.size() != 4) ||
			    (!std::all_of(image_name.begin(), image_name.end(), [](unsigned char ch) {
				    return std::isdigit(ch) != 0;
			    }))) {
				continue;
			}
			if (!storage_directory_referenced(image.path(), references, reference_count)) {
				fs::remove_all(image.path(), ec);
				ec.clear();
			}
		}
		if (fs::is_empty(batch.path(), ec) && !ec) {
			fs::remove(batch.path(), ec);
		}
		ec.clear();
	}
}
#endif

extern "C" void dropmedia_prune_storage(void) {
#if defined(VAEG_HAVE_LIBARCHIVE)
	const char *references[8] = {np2oscfg.fdd_image[0],
	                             np2oscfg.fdd_image[1],
	                             g_session_references[0].c_str(),
	                             g_session_references[1].c_str(),
	                             np2cfg.td2img[0],
	                             np2cfg.td2img[1],
	                             g_session_td2_references[0].c_str(),
	                             g_session_td2_references[1].c_str()};

	prune_storage_root(archive_storage_root(), references, std::size(references));
#endif
}

extern "C" void dropmedia_initialize(void) {
	g_session_references[0].clear();
	g_session_references[1].clear();
	g_session_td2_references[0].clear();
	g_session_td2_references[1].clear();
	for (std::size_t drive = 0; drive < 2; drive++) {
		g_mounted_archive_paths[drive].clear();
		g_archive_source_directories[drive].clear();
#if defined(VAEG_HAVE_LIBARCHIVE)
		const std::string source_directory =
		    read_archive_source_directory(np2oscfg.fdd_image[drive]);
		remember_archive_source(drive, np2oscfg.fdd_image[drive], source_directory);
#endif
	}
	dropmedia_prune_storage();
}

extern "C" void dropmedia_set_session_fdd_references(const char *first, const char *second) {
	g_session_references[0] = (first != nullptr) ? first : "";
	g_session_references[1] = (second != nullptr) ? second : "";
}

extern "C" void dropmedia_set_session_td2_references(const char *first, const char *second) {
	g_session_td2_references[0] = (first != nullptr) ? first : "";
	g_session_td2_references[1] = (second != nullptr) ? second : "";
}

extern "C" void dropmedia_shutdown(void) {
	g_dropped_paths.clear();
	g_status.clear();
	g_session_references[0].clear();
	g_session_references[1].clear();
	g_session_td2_references[0].clear();
	g_session_td2_references[1].clear();
	g_mounted_archive_paths[0].clear();
	g_mounted_archive_paths[1].clear();
	g_archive_source_directories[0].clear();
	g_archive_source_directories[1].clear();
}

extern "C" BOOL dropmedia_selftest(void) {
	std::vector<DiskCandidate> candidates = {{"/tmp/b.D88", "b.D88", std::string()},
	                                         {"/tmp/A.d88", "A.d88", std::string()},
	                                         {"/tmp/c.xdf", "c.xdf", std::string()}};

	if ((!image_extension_supported("disk.D88")) || (!image_extension_supported("disk.2HD")) ||
	    (!image_extension_supported("disk.IMG")) || image_extension_supported("disk.zip") ||
	    (!dropmedia_path_is_archive("set.ZIP")) || (!dropmedia_path_is_archive("set.7Z")) ||
	    (!dropmedia_path_is_archive("set.LZH")) || (!dropmedia_path_is_archive("disk.d88.xz")) ||
	    (!dropmedia_path_is_archive("disk.88d.xz")) ||
	    (!dropmedia_path_is_archive("disk.D88.XZ")) ||
	    (!dropmedia_path_is_archive("disk.88D.XZ")) || dropmedia_path_is_archive("disk.xz") ||
	    dropmedia_path_is_archive("disk.d88") || dropmedia_path_is_archive(NULL)) {
		return FAILURE;
	}
	if ((!archive_path_safe("folder/disk.d88")) || archive_path_safe("../disk.d88") ||
	    archive_path_safe("folder/../../disk.d88") || archive_path_safe("/absolute/disk.d88") ||
	    archive_path_safe("C:\\absolute\\disk.d88")) {
		return FAILURE;
	}
	std::sort(candidates.begin(), candidates.end(), candidate_less);
	if ((candidates[0].basename != "A.d88") || (candidates[1].basename != "b.D88") ||
	    (candidates[2].basename != "c.xdf")) {
		return FAILURE;
	}
#if defined(VAEG_HAVE_LIBARCHIVE)
	std::string error;
	std::error_code ec;
	fs::path test_dir = fs::temp_directory_path(ec) / "vaeg-dropmedia-selftest";
	fs::remove_all(test_dir, ec);
	if (ec || (!fs::create_directory(test_dir, ec)) || ec) {
		return FAILURE;
	}
	/* M106: a tape image inside a zip is extracted for the tape menu; a
	 * disk-only archive offers no tape. */
	if ((!tape_extension_supported("game.T88")) || (!tape_extension_supported("game.cmt")) ||
	    tape_extension_supported("game.d88") || (!dropmedia_path_is_tape_archive("tape.ZIP")) ||
	    dropmedia_path_is_tape_archive("disk.d88.xz")) {
		fs::remove_all(test_dir);
		return FAILURE;
	}
	{
		const fs::path tape_zip = test_dir / "tape-test.zip";
		const fs::path disk_zip = test_dir / "disk-test.zip";
		std::vector<DiskCandidate> tapes;
		std::vector<DiskCandidate> none;

		if ((!write_test_archive(tape_zip, false, "dir/game.t88")) ||
		    (!extract_archive_images(tape_zip.u8string(), &tapes, &error, test_dir / "storage-tape",
		                             tape_extension_supported, "tape image")) ||
		    (tapes.size() != 1) || (tapes[0].basename != "game.t88") ||
		    (!write_test_archive(disk_zip, false, "dir/game.d88")) ||
		    extract_archive_images(disk_zip.u8string(), &none, &error, test_dir / "storage-none",
		                           tape_extension_supported, "tape image") ||
		    (error.find("tape image") == std::string::npos)) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
	}
	for (bool seven_zip : {false, true}) {
		fs::path archive_path = test_dir / (seven_zip ? "dropmedia-test.7z" : "dropmedia-test.zip");
		const fs::path storage_root = test_dir / "storage";
		std::vector<DiskCandidate> extracted;
		char source_directory[MAX_PATH];
		char short_directory[2];
		const char *entry_path = "nested/test.d88";
		const char *expected_basename = "test.d88";
#if !defined(_WIN32)
		if (seven_zip) {
			entry_path = u8"nested/\u30c6\u30b9\u30c8.d88";
			expected_basename = u8"\u30c6\u30b9\u30c8.d88";
		}
#endif
		if ((!write_test_archive(archive_path, seven_zip, entry_path)) ||
		    (!extract_archive_images(archive_path.u8string(), &extracted, &error, storage_root)) ||
		    (extracted.size() != 1) || (extracted[0].basename != expected_basename) ||
		    (extracted[0].source_directory != test_dir.u8string()) ||
		    (read_archive_source_directory(extracted[0].path, storage_root) !=
		     test_dir.u8string()) ||
		    (read_archive_source(extracted[0].path, storage_root) !=
		     fs::absolute(archive_path).u8string())) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
		remember_archive_source(0, extracted[0].path, extracted[0].source_directory);
		if ((!dropmedia_fdd_source_directory(0, extracted[0].path.c_str(), source_directory,
		                                     sizeof(source_directory))) ||
		    strcmp(source_directory, test_dir.u8string().c_str()) ||
		    dropmedia_fdd_source_directory(0, extracted[0].path.c_str(), short_directory,
		                                   sizeof(short_directory)) ||
		    dropmedia_fdd_source_directory(0, "different.d88", source_directory,
		                                   sizeof(source_directory))) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
	}
	for (const char *name : {"sample.d88.xz", "sample.88d.xz", "sample.D88.XZ", "sample.88D.XZ"}) {
		const fs::path image_path = test_dir / name;
		const fs::path storage_root = test_dir / (std::string("storage-") + name);
		std::vector<DiskCandidate> extracted;
		if ((!write_test_xz_image(image_path)) ||
		    (!extract_archive_images(image_path.u8string(), &extracted, &error, storage_root)) ||
		    (extracted.size() != 1) || (extracted[0].basename != image_path.stem().u8string()) ||
		    (extracted[0].source_directory != test_dir.u8string())) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
		std::ifstream extracted_file(extracted[0].path, std::ios::binary);
		const std::string contents((std::istreambuf_iterator<char>(extracted_file)),
		                           std::istreambuf_iterator<char>());
		if ((contents != "D88") || (read_archive_source(extracted[0].path, storage_root) !=
		                            fs::absolute(image_path).u8string())) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
	}
	fs::path unsafe_path = test_dir / "dropmedia-unsafe.zip";
	std::vector<DiskCandidate> unsafe_images;
	if ((!write_test_archive(unsafe_path, false, "../escape.d88")) ||
	    extract_archive_images(unsafe_path.u8string(), &unsafe_images, &error,
	                           test_dir / "storage")) {
		fs::remove_all(test_dir);
		dropmedia_shutdown();
		return FAILURE;
	}
	/* M196: every disk of an archive is listed from any of them, in drive
	 * order; 2TD extraction takes .2td and .d88 and FDD extraction no .2td. */
	{
		const fs::path set_zip = test_dir / "set.zip";
		const fs::path storage_root = test_dir / "storage-set";
		std::vector<DiskCandidate> extracted;
		std::vector<DiskCandidate> td2;
		if ((!write_test_archive_entries(
		        set_zip, false, {"b.d88", "A.d88", "disk/C.d88", "extra.2td", "readme.txt"})) ||
		    (!extract_archive_images(set_zip.u8string(), &extracted, &error, storage_root)) ||
		    (extracted.size() != 3)) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
		for (const DiskCandidate &member : extracted) {
			const std::vector<DiskCandidate> members = archive_members(member.path, storage_root);
			if ((members.size() != 3) || (members[0].basename != "A.d88") ||
			    (members[1].basename != "b.d88") || (members[2].basename != "C.d88") ||
			    (members[0].source_directory != test_dir.u8string())) {
				fs::remove_all(test_dir);
				dropmedia_shutdown();
				return FAILURE;
			}
		}
		if ((!archive_members((test_dir / "set.zip").u8string(), storage_root).empty()) ||
		    (!extract_archive_images(set_zip.u8string(), &td2, &error, test_dir / "storage-td2",
		                             td2_image_extension_supported, "2TD image")) ||
		    (td2.size() != 4) ||
		    (std::count_if(td2.begin(), td2.end(), [](const DiskCandidate &candidate) {
			     return candidate.basename == "extra.2td";
		     }) != 1)) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
		const fs::path td2_xz = test_dir / "single.2td.xz";
		std::vector<DiskCandidate> td2_single;
		if ((!td2_archive_extension_supported("x.2TD.XZ")) ||
		    (!td2_archive_extension_supported("x.d88.xz")) ||
		    (!td2_archive_extension_supported("x.lzh")) ||
		    td2_archive_extension_supported("x.2td") ||
		    td2_archive_extension_supported("x.xdf.xz") || dropmedia_path_is_archive("x.2td.xz") ||
		    (!write_test_xz_image(td2_xz)) ||
		    (!extract_archive_images(td2_xz.u8string(), &td2_single, &error,
		                             test_dir / "storage-td2-xz", td2_image_extension_supported,
		                             "2TD image")) ||
		    (td2_single.size() != 1) || (td2_single[0].basename != "single.2td")) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
	}
	/* M196: drops go by content: a 2TD-format image (also named .d88) to the
	 * 2TD drives, an ordinary D88 to the FDDs, a .2td that no FDD takes to
	 * the 2TD drives; without a configured 2TD drive nothing is inserted. */
	{
		std::string td2_blank(td2img_blank_size(), '\0');
		td2img_make_blank(reinterpret_cast<uint8_t *>(&td2_blank[0]), "2TD");
		std::string d88_2dd(TD2IMG_D88_HEADER_BYTES, '\0');
		d88_2dd[0x1b] = static_cast<char>(TD2IMG_MEDIA_2DD);
		d88_2dd[0x1c] = static_cast<char>(TD2IMG_D88_HEADER_BYTES & 0xff);
		d88_2dd[0x1d] = static_cast<char>((TD2IMG_D88_HEADER_BYTES >> 8) & 0xff);
		const std::string plain = "D88";
		const fs::path mixed_zip = test_dir / "mixed.zip";
		const fs::path storage_root = test_dir / "storage-mixed";
		std::vector<DiskCandidate> mixed;
		if ((!write_test_archive_payloads(mixed_zip, false,
		                                  {{"big.d88", &td2_blank},
		                                   {"work.2td", &d88_2dd},
		                                   {"boot.d88", &d88_2dd},
		                                   {"data.xdf", &plain},
		                                   {"note.txt", &plain}})) ||
		    (!extract_archive_images(mixed_zip.u8string(), &mixed, &error, storage_root,
		                             drop_extension_supported, "disk image")) ||
		    (mixed.size() != 4)) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
		std::sort(mixed.begin(), mixed.end(), candidate_less);
		// big.d88, boot.d88, data.xdf, work.2td
		const unsigned kinds[4] = {image_kind(mixed[0].path), image_kind(mixed[1].path),
		                           image_kind(mixed[2].path), image_kind(mixed[3].path)};
		if ((kinds[0] != (DROPMEDIA_IMAGE_TD2 | DROPMEDIA_IMAGE_TD2_FORMAT)) ||
		    (kinds[1] != (DROPMEDIA_IMAGE_FDD | DROPMEDIA_IMAGE_TD2)) ||
		    (kinds[2] != DROPMEDIA_IMAGE_FDD) || (kinds[3] != DROPMEDIA_IMAGE_TD2) ||
		    (!drop_to_td2(kinds[0])) || drop_to_td2(kinds[1]) || drop_to_td2(kinds[2]) ||
		    (!drop_to_td2(kinds[3])) || (dropmedia_image_kind(mixed[0].path.c_str()) != kinds[0]) ||
		    (image_kind((test_dir / "missing.d88").u8string()) != DROPMEDIA_IMAGE_FDD)) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
		// The 2TD menus list the 2TD-usable images, the FDD menus the others.
		const std::vector<DiskCandidate> members = archive_members(mixed[0].path, storage_root);
		if (members.size() != 4) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
		const UINT saved_drives = np2cfg.td2_drives;
		char saved_images[2][MAX_PATH];
		file_cpyname(saved_images[0], np2cfg.td2img[0], MAX_PATH);
		file_cpyname(saved_images[1], np2cfg.td2img[1], MAX_PATH);
		np2cfg.td2_drives = 0;
		std::vector<DiskCandidate> td2_drop = {mixed[0], mixed[3]};
		g_status.clear();
		mount_td2_candidates(&td2_drop);
		const bool refused = (g_status.find("not inserted: no 2TD1 drive") != std::string::npos) &&
		                     (g_status.find("not inserted: no 2TD2 drive") != std::string::npos) &&
		                     (g_status.find("2TD ドライブ数") != std::string::npos) &&
		                     (std::strcmp(np2cfg.td2img[0], saved_images[0]) == 0) &&
		                     (std::strcmp(np2cfg.td2img[1], saved_images[1]) == 0);
		np2cfg.td2_drives = static_cast<UINT8>(saved_drives);
		g_status.clear();
		if (!refused) {
			fs::remove_all(test_dir);
			dropmedia_shutdown();
			return FAILURE;
		}
	}
	fs::path prune_root = test_dir / "prune";
	fs::path keep_first = prune_root / "drop-one" / "0000" / "first.d88";
	fs::path sibling_image = prune_root / "drop-one" / "0001" / "unused.d88";
	fs::path keep_second = prune_root / "drop-two" / "0000" / "second.d88";
	fs::create_directories(keep_first.parent_path(), ec);
	fs::create_directories(sibling_image.parent_path(), ec);
	fs::create_directories(keep_second.parent_path(), ec);
	std::ofstream(keep_first).put('\0');
	std::ofstream(sibling_image).put('\0');
	std::ofstream(keep_second).put('\0');
	const std::string first_reference = keep_first.u8string();
	const std::string second_reference = keep_second.u8string();
	const char *references[2] = {first_reference.c_str(), second_reference.c_str()};
	const fs::path unreferenced = prune_root / "drop-three" / "0000" / "gone.d88";
	fs::create_directories(unreferenced.parent_path(), ec);
	std::ofstream(unreferenced).put('\0');
	prune_storage_root(prune_root, references, std::size(references));
	// M196: a disk of an archive in a drive keeps its sibling; an archive
	// in no drive is removed as a whole.
	if ((!fs::exists(keep_first)) || (!fs::exists(sibling_image)) || (!fs::exists(keep_second)) ||
	    fs::exists(unreferenced.parent_path().parent_path())) {
		fs::remove_all(test_dir);
		dropmedia_shutdown();
		return FAILURE;
	}
	references[0] = "";
	prune_storage_root(prune_root, references, std::size(references));
	if (fs::exists(keep_first) || fs::exists(sibling_image) ||
	    fs::exists(keep_first.parent_path().parent_path()) || (!fs::exists(keep_second))) {
		fs::remove_all(test_dir);
		dropmedia_shutdown();
		return FAILURE;
	}
	fs::remove_all(test_dir);
	dropmedia_shutdown();
#endif
	return SUCCESS;
}
