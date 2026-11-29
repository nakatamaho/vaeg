<!--
Copyright (c) 2026 Nakata Maho

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.
-->

# M175 — HOSTDRV write-phase design amendment

Stage 1 proposal; no implementation or gate result. Extends the
[M172 design](m172_hostdrv_design.md) and the shipped M173 read-only contract
([task](../tasks/M173_hostdrv_readonly.md), [report](../reports/m173_hostdrv_readonly.md)).
Where M172's proposed packet table differs from M173, the shipped packet
wins (notably `SPACE`, which returns eight bytes, not sixteen).

## Decisions for the maintainer

| Decision | Options and recommendation |
|---|---|
| (a) Opt-in | **Use `--hostdrv-dir PATH --hostdrv-write`**, rather than a second path option or a saved preference. Require both on the same invocation and fresh foreground confirmation before each writable grant. No unattended approval, no default path, no silent fallback on refusal; the user can explicitly restart read-only. `/VAEG` and selection of a DOS drive remain separate. No UI picker in this milestone. |
| (b) DOS times | **Keep `5701h` DOS-local**, or opt into the conditional `SET_TIME` contract below. Deferral avoids guessing at dirty flags, local-time conversion and read-access-only SFT behavior. Do not confuse normal host mtime changes caused by data/length writes with propagation of DOS-requested times. |
| (c) Wildcards | **Reject initially** with access denied before namespace lookup or mutation, including DOS-expanded `?`; alternatively support DOS matching, substitution and per-match failure only after a separate traced design. Never use a host glob. |
| (d) Platforms | **Linux first, then local NTFS Windows**, independently gated on the containment proof below. Do not enable arbitrary mutable directories merely because the read-only backend accepts them. macOS and other providers remain disabled unless they can meet the same guarantees. |
| (e) Further amendments | **Require an enforceably isolated write root wherever the OS cannot exclude interference for the entire mutation**; otherwise keep that backend read-only. A managed work area is preferable to an arbitrary folder plus advisory lock or post-check. Also retain read-only FCBs and initially reject mutations of open files by pathname (except content/length changes through an authorized token). These limits are preferable to unproved share/delete or FCB semantics. |

The opt-in is session authority, not a configuration property. Retain M173's
profile/exclusivity checks and private Windows command-line path handling.
Confirmation must describe the selected folder and irreversible changes; a
missing confirmation mechanism blocks writable startup. Never serialize the
path, confirmation or write privilege in a state or replay it on reset/load.

## Wire additions

Keep v1 `HDR1`/`HDS1`, common 64-byte header, bounce window, sequence,
generation, response validation and exact size/reserved rules. `QUERY`
returns exactly `0001h` for read-only or `0002h` for a proven writable
session (bit 1 set, bit 0 clear). All other patterns are refused unless a
later extension defines them. Old M173 clients reject `0002h` before attach;
new clients accept either and select the corresponding verb set. No version
bump: the read-only exchange stays byte-for-byte identical. In read-only
mode new opcodes still get M173's `HD_BAD_PACKET` (no guest packet write),
and writable `OPEN` access is denied as in M173. The updated TSR returns
DOS 5 for owned mutating calls without sending a new opcode. Wrong/stale
generation on a recognized session verb in the writable profile returns 21;
bad file token returns 6; malformed fields still get `HD_BAD_PACKET`.
Validate before any backend operation. `QUERY` alone does not attach.

In the table, numbers for opcodes/actions are hex; DOS errors are decimal.
`P` is one nonempty canonical relative DOS path, `Q` a second, each at most
127 bytes; `T` is a file token. `M` is M173 size/attributes/time/date;
`O` is `OPEN`'s token, serial and `M`. Total request length is exactly the
sum shown; payloads are concatenated without padding, LE for integers.
Unused header fields are zero; response cap is exact as in M173.

| Op | Header inputs and request payload | Request length / reply cap | Success outputs |
|---|---|---|---|
| `03 OPEN` | `P`, existing access/share options (`0077h`) | P / 0 | O; in RW allow access 0/1/2 subject to rights, attributes and share table |
| `10 WRITE` | T, absolute offset, count 1–4096, count data bytes | count / 2 | actual count, size, 2-byte terminal DOS status (0 or short-write reason) |
| `11 SET_LENGTH` | T, offset = new size; count zero, no data | 0 / 0 | size = resulting length; DOS position unchanged |
| `12 FLUSH` | T, or token zero to sweep all dirty handles | 0 / 0 | none; never closes or changes positions |
| `13 OPEN_ACTION` | P, same access/share options as OPEN, attributes, then one action byte following P | P+1 / 1 | O and one action byte (1 opened, 2 created, 3 replaced) |
| `14 MKDIR`, `15 RMDIR`, `16 UNLINK` | P | P / 0 | none |
| `17 RENAME` | P then Q | P+Q / 0 | none; never replaces a destination |
| `18 SET_ATTR` | P, attributes word (low byte only) | P / 0 | none |
| `19 SET_TIME` (conditional on b) | T, packed time and date words | 0 / 0 | none; reserved/unsupported if deferred |
| `1A LOCK_RANGE` | T, options 0 acquire / 1 release; payload start u32, length u32, owner PSP u16 | 10 / 0 | none |
| `1B REAP_LOCKS` | token zero; payload exiting owner PSP u16 | 2 / 0 | none; releases that PSP's locks, not files |
| `1C SPACE_RW` | no extra fields | 0 / 16 | total and caller-available byte counts as two u64s |
| `1D REVOKE_RW` | no extra fields | 0 / 0 | none; force revocation while retaining installation guard, even with open tokens |

Action byte uses DOS 6C00h convention: existing 0 fail / 1 open / 2
truncate, absent 0 fail / `10h` create. Accept only `01`, `02`, `10`, `11`,
`12`; ordinary create uses `12`, exclusive create `10`. Resolve and select
action in one service operation under the authorization described below;
never authorize truncate by name. Collision for fail-if-existing is 80;
missing final component for fail-if-absent is 2. Existing-open ignores
creation attrs; reject unsupported attrs before a selected mutation. DOS 3Ch
uses read/write; reject a replace action with read-only access (5) rather
than granting a hidden write privilege. A read-access create may be staged
with creation rights but must publish only a read token. A request to make
an already-read-only file writable by replacing it is denied. Creation may
set read-only and still return the creating writable handle, as DOS permits
(`DOS/DISK.ASM:455–474`). `FLUSH` and `CLOSE` never implicitly apply DOS
SFT timestamps. If (b) is approved, reserve QUERY bit 2 for `SET_TIME`
(`0006h` versus `0002h`), so an incapable backend cannot acknowledge it.

Offsets, resulting lengths and end positions must fit `7FFFFFFFh`; check
addition in a wider type. Success for `WRITE` means positive progress, with
actual <= count; full progress requires terminal zero, partial progress
requires a nonzero mapped reason (e.g. 39 for full/quota, 31 for I/O).
A completed no-progress error uses the normal DOS status with zero outputs;
zero-progress success for nonzero count is invalid. Return the size observed
for that write (derive from checked starting size and bytes written when
exclusive mutation makes that exact). `SET_LENGTH` may extend with logical
zeroes, including a sparse extension where supported; no promise of future
allocation. Never use `WRITE count=0` on the wire. Old `SPACE` stays intact;
new TSR uses `SPACE_RW` and M172 DOS geometry and saturation (512 bytes,
1–64 sectors/unit, free <= total <= 65535 units). Report space available to
this grant, including any provisioning quota, not an unrelated volume. Use
root `fstatvfs` on Linux (checked multiplication and caller-available blocks)
and a quota-aware query bound to the admitted NTFS volume on Windows;
refuse unverifiable capacity rather than resolving an untrusted path again.

## DOS redirector ABI

Changes and adjacent contracts only; retain the M172/M173 ownership,
register preservation and chaining for other verbs. WFP/REN_WFP and
THISCDS are validated DOSGroup/SDA inputs, not host paths; THISSFT or ES:DI
is accepted only at the verb's known call site. Path verbs do not rewrite
CDS state. `1105h` validates the directory and DOS updates the CDS
(`DOS/PATH.ASM:214–295`). Reject cross-drive rename with 17 where the call
is owned; never take over another provider's calls. Common failures: 3
bad/absent prefix, 5 policy/rights, 21 detached, 31 general I/O/transport;
DOS can remap these across its public API, so trace carry, AX and 59h.

| INT 2Fh AX | DOS caller and inputs | Required output and additional failures |
|---|---|---|
| `1101`, `1103` | 21h/3Ah rmdir, 39h mkdir; `DOS/DIRCALL.ASM:83–90,210–246`; THISCDS, WFP, CURR_DIR_END | No SFT/CDS changes; deny root, nonempty or protected directory, collisions (5; current directory 16 where identified). No recursive removal. |
| `1106` | Close (including abort and FCB eviction), `DOS/CLOSE.ASM:54–90`, `DOS/HANDLE.ASM:131–152`, `DOS/FCBIO.ASM:762–778`; ES:DI SFT | Retire precisely one reference even on error. Flush dirty data on final live close, then consume token regardless of flush result; report first error (FCB cleanup retains M173's error 6 rule). Nonfinal close is not a commit. Detached close retires refs locally. |
| `1107` | Commit via 68h / DOS_COMMIT, `DOS/CLOSE.ASM:349–366`; ES:DI SFT | Flush owned token, retain reference, size and position. Preserve dirty state on failed flush; 21 if detached. RO unchanged. |
| `1108`, `1109` | DOS read/write, `DOS/DISK.ASM:124–192,422–502`; ES:DI SFT, DMAADD, CX | Preserve ES:DI; return CX actual, advance position only by actual bytes, update size on write; CX=0 on error without progress. For input CX=0 to write, set size to position and leave position unchanged. Errors include 5 access, 6 token, 33 lock, 39 no-progress full. No fabricated cluster pointers. |
| `110A` | 21h/5Ch, `DOS/LOCK.ASM:86–132,184–210`; ES:DI, original AX in BX (BL 0/1), DS:DX dword start and length, CX=1 | No SFT/CDS changes. Overlap with another token or invalid unlock: 33; bad subfunction 1. Reject zero/overflow range (33); no extended lock ABI. |
| `110C` | 21h/36h, `DOS/DINFO.ASM:41–68`; THISCDS | AL sectors/unit, AH media ID per M173, BX total units, CX sector size, DX free units. No SFT/CDS updates; preserve DOS failure mapping. |
| `110E`, `110F` | 21h/43h, `DOS/FINFO.ASM:47–100,203–215`; path and, for set, pushed attr word low byte | Set does not rewrite CDS or unrelated SFTs; reject unavailable/structural bit changes (5). Get returns AX attr, CX time, DX date, BX:DI high:low size as before; missing leaf 2. |
| `1111`, `1113` | 21h/56h rename, 41h delete, `DOS/RENAME.ASM:113–141`, `DOS/DELETE.ASM:116–143`; WFP and REN_WFP for rename; check DOS name/search state too | No SFT/CDS edits. Reject wildcard, directory rename, protected files, collisions (5); absent file 2, open target 32. No shell expansion. FCB routes denied below. |
| `1116` | Open existing (3Dh or equivalent), `DOS/OPEN.ASM:63–173`; pushed mode, THISSFT, SATTRIB | Allocate SFT as below; no new state on failure. 2 absent, 4 table/serial exhausted, 12 mode, 32 share. FCB normalization unchanged. |
| `1117`, `1118` | `DOS/FILE.ASM:450–475,590–624`, `DOS/CREATE.ASM:85–103,114–162,273–280`; 3Ch create, 5Bh exclusive and 5Ah temp-create use the create path. Pushed AX low byte attrs, AH=0 truncate allowed / AH=1 truncate forbidden; THISSFT/WFP | For owned `1117h`, choose `12h`/`10h` and initialize SFT. 80 for exclusive collision, 4/5/32/39 as appropriate. `1118h` is the direct/UNC branch, not exclusive-create; chain. DOS temp name retries are DOS policy, not transport retries. |
| `111D` | Process end, `DOS/ABORT.ASM:54–96`; DOS has processed JFNs first | Preserve M173 search and FCB cleanup; release exiting PSP locks, never flush/close a surviving SFT solely by opener PSP. Chain the broadcast. |
| `1120` | DOS disk reset (21h/0Dh), `DOS/MISC.ASM:220–249`; global, no owned path/SFT | Sweep live dirty tokens in RW, then chain with original context; read-only just chains. DOS explicitly has no error return; retain flush errors on affected tokens for subsequent commit/final close, no INT 24 or machine reset. |
| `1121` | EOF seek on selected modes, `DOS/HANDLE.ASM:502–539`; ES:DI and signed CX:DX displacement | Refresh size by token, return DX:AX position for DOS to store; no write/extend. Check range; DOS-local EOF seeks may see cached size unless updated as below. |
| `112D` | 57h extended attrs, `DOS/HANDLE.ASM:580–623` | M173 empty XA query and denial of XA set, no SFT or host changes. `5701h` itself does not call this verb. |
| `112E` | 6C00h, `DOS/FILE.ASM:668–755,761–832`, `DOS/OPEN.ASM:129–139,163–175`, `DOS/CREATE.ASM:115–124,151–152`; THISSFT/mode, WFP, pushed attrs, EXTOPEN_FLAG, saved user frame | Snapshot action before modifying anything, validate saved frame, publish O and saved USER_CX action 1/2/3 only on success (DOS clears EXTOPEN_ON). Invalid action 1, missing 2, existing with fail action 80, access 5, sharing 32. Keep M173 no-XA behavior and no UNC ownership. |

On open/create initialize mode (preserve DOS FCB and inheritance bits),
attr, remote flags, IFS pointer, SFT serial, time/date/size, zero position,
name, UID and DOS PID bookkeeping as in M172/M173. Never synthesize refs
or FAT clusters; reserve token, SFT slot, serial and reply resources before
mutating. Set the writing SFT's cached size from the response. Other SFTs
can refresh by `FSTAT` where DOS sends an EOF seek; a DOS-local EOF seek
on another SFT may see cached size. Do not equate paths with identity to
update other SFTs. Refresh writable SFT's ordinary mtime when known, but do not
make a fallible metadata query after data progress a pretext for returning
zero progress. Preserve `5700h` visibility of explicit DOS-local time.

DOS's remote write returns before the local auto-commit branch
(`DOS/DISK.ASM:499–535`). For supported 6C00h auto-commit mode, TSR issues
`FLUSH` after the DOS write (including a successful zero-count length
change), not per 4096-byte chunk. If flush fails after positive progress,
return the known count and retain a reportable error; for zero-count change
return the mapped failure without claiming the length rolled back. No
artificial INT 24 or retry. Verify mode bits against the actual caller.

FCB write support is **out of scope** under G172(a). Reject FCB make,
delete, rename and record writes, even with write capability; use SFT FCB
bit on file verbs and original DOS function (`USER_IN_AX` AH, including
13h/16h/17h) on create/path verbs before mutation. Retain DOS's FCB read,
search, eviction and abort semantics; test sequential, random and block
write denial (DOS may reject before `1109h`) without hiding errors as zero
progress. See `DOS/FCBIO.ASM:116–132,267–298,817–867,1005–1009`,
`DOS/FCBIO2.ASM:297–360,610–630` and M172's cache-age caveat. Pin down each FCB
path's caller discriminator in the synthetic trace before enabling it.

### If explicit times are approved

`DOS/HANDLE.ASM:664–696` writes `sf_Time`/`sf_Date`, clears
`devid_file_clean` and sets `sf_close_nodate`; there is no direct 5701h
notification. At `1107h` and final `1106h`, compare that signature and the
packed pair against the last pair installed/acknowledged by the redirector;
keep a pending pair until acknowledged, never infer intent from the dirty
bit alone (data writes and FCBs are not evidence of 5701h). Do not overwrite
pending DOS times on metadata refresh. A same-value set is not necessarily
observable from a snapshot; verify whether the flags suffice, especially
following a normal write or a preceding commit. If not, persistence needs a
proven 5701h observation path or remains disabled; do not promise exact
behavior from pair comparison alone. A disk-reset sweep uses the same
checked SFT logic before flushing. Apply valid local civil DOS times via
pinned handle only, mtime only, with explicit timezone/DST ambiguity policy
(reject invalid or ambiguous conversions); require grant-specific metadata
write authority even for a read-access SFT or report 5. Order: data writes,
SET_TIME, then FLUSH; last close consumes the token even on failure. A
completed ordinary failure is reportable; an ambiguous reply is not retried.

## Host authorization and effects

### Containment is a separate write precondition

The root grant is to a pinned object, not a string. Keep M173 checks for
ordinary files/directories, identity, link count one, no reparses, no
streams, no mount/volume crossings and no host reads that modify atime.
Open no special object for data; no pathname reopen after a type check.
Fresh operations authorize the full path from the root; never walk from a
cached child. Perform a bounded full directory scan for namespace decisions
and reserve alias table/handle resources before invoking a mutation.

An inode/file-ID check proves what was opened, not where all its links
will be during a later write. Parent revalidation immediately before
`unlinkat`, `mkdirat` or `renameat2` cannot prevent the parent moving in the
syscall gap. A pre/post link-count check cannot prevent an outside link
from observing modified bytes, and a name-relative unlink can remove a
replacement between the last check and the syscall. Rollback does not
make any of these safe. Do not enable RW on that basis.

An acceptable isolated profile needs a provisioned private namespace
(including control of the root's parent and any alternate mounts), an
exclusive mutation principal/broker, and OS-enforced exclusion of other
untrusted handles, writers, movers and link creators for the lifetime of
the grant. Start from fresh storage or prove that no old writable or
namespace-authorizing handles/aliases survived provisioning. Control
external principals with actual OS permissions/isolation, not an advisory
lock, marker, mode-bit spot check, mount namespace alone, or user promise.
Host administrators with power to override kernel policy are outside this
model; ordinary concurrent processes are not. The backend must validate the
chosen profile before advertising RW, or report it unavailable. Document
which filesystem and provisioning contract are accepted; do not infer
that a private profile for fixtures qualifies arbitrary folders. Serialize
all emulator-side mutations with namespace resolution and token operations.

| Operation | Linux | Windows local NTFS |
|---|---|---|
| Existing leaf / data | M173 full-path `openat2` from the root (`RESOLVE_BENEATH`, `RESOLVE_NO_SYMLINKS`, `RESOLVE_NO_XDEV`), verify `O_PATH` result, upgrade through verified procfs fd, match type/dev/ino/link count. Acquire only requested data access, keep `O_NOATIME`, use positioned I/O; never open by name with `O_TRUNC`. Use `ftruncate` on the checked fd after share/lock checks. Require the isolated profile for both path and token mutations. | Keep M173 one-component `NtCreateFile` (`OBJ_DONT_REPARSE`), hold traversed ancestors with effective no-delete sharing, verify volume, file ID, reparse/type/link count. Use checked `OpenFileById` on the validated volume for data (minimum access, preserve suppression of atime updates); recheck the returned handle. Keep effective barriers for the whole mutation, not just data-open. Use positioned `WriteFile` and handle-based end-of-file update; no path-based reopen or overwrite disposition for an existing file. |
| Absent leaf create / mkdir | Resolve parent using the same rooted rules and hold under isolation; `openat2` with `O_CREAT\|O_EXCL\|O_NOFOLLOW` for files, `mkdirat` for directories. Verify identity of newly created leaf before publishing; no follow/reopen of an unexpected object. | Pin destination parent chain; relative `NtCreateFile` with `FILE_CREATE` and appropriate file/directory options; inspect the new handle. Never use `FILE_OPEN_IF` or supersede to bypass checked action selection. |
| Rename / delete | Resolve source and destination parent under isolation; `renameat2(RENAME_NOREPLACE)`, `unlinkat` or `unlinkat(AT_REMOVEDIR)`. Require actual filesystem support for no-replace rename. No check-then-unconditional-rename fallback. | Resolve and pin both chains. Obtain DELETE-capable source handle via checked authorization, prove same leaf and file ID and that the selected name is still attached; use handle-relative `FileRenameInformation` (destination parent handle, single leaf, no replace) or `FileDispositionInformation` on that source. Do not assume a by-ID handle necessarily names the intended link for disposition; if needed take the DELETE handle by anchored relative open under the parent barriers and isolation, then verify ID. Require effective delete-sharing barriers with appropriate rights (attribute-only opens do not suffice). No global path API or POSIX-style replace/disposition flags. |
| Metadata / sync | Checked fd for `fchmod` if supported, `futimens` only if decision (b) enables it; `fsync` file and, for durable namespace acknowledgment, affected parent directories. | Checked handles for `FileBasicInfo`/`SetFileTime` with appropriate rights, `FlushFileBuffers` for writable files; prove per-handle behavior and successful close/disposition on admitted NTFS versions. Don't assume directory-handle flushing is equivalent to Linux. |

NTFS no-delete sharing can stabilize an ancestor/name while held, but does
not by itself establish exclusion of new hard links, hostile writes or an
existing writable mapping. Require the isolated profile unless these gaps
are separately closed with verified barriers; never advertise the Windows
capability on the strength of Win32 path prechecks or the M173 read-only
fixture alone. Exercise races against the ACL/barriers, including attempted
link creation after file authorization and parent moves during rename.
Sharing errors in acquiring a barrier fail closed; M173's metadata pins
must not be weakened to get around such an error. A disposition that would
remain pending because of a conflicting open does not count as completed
DOS deletion; prove immediate usable namespace semantics under admitted
flags/handles or reject. Stage 3 must establish how to combine its own
pins, rights and share flags without opening an interference window.

### Sharing, locking, attributes and names

Track handles by generation and stable `(device/volume, inode/file ID)` with
live pins; never by spelling. Enforce sharing symmetrically: deny-all denies
both, deny-write denies write, deny-read denies read, deny-none denies
neither. Initial compatibility rule is reader deny-write, writer deny-all
(no same-PSP bypass); normalized FCB opens remain readers. DOS sharing
applies only among these guest opens; host access checks can further reject.
Do not truncate before admission; deny path unlink, rename and attribute
mutation on any open target and do not rename directories in this phase.
Use a bounded interval table keyed on identity, token and locking PSP;
reject overlapping locks and nonexact unlocks (33). Reads/writes by
another token conflict on overlap; a length change checks the changed
interval, including shrink/extend, and writes beyond EOF check any gap
created. Duplicate/inherited JFNs share a token and its I/O exemption; only
the locking PSP may explicitly unlock, and PSP exit or final token close
releases the appropriate intervals. This is a conservative redirector
policy, not a claim of full local SHARE equivalence or host-process locks;
validate it as part of (e).

For new names require a legal 8.3 leaf and exact CP932 host-encoding round
trip, with the VA-folded name key; no reserved basename, separator, wildcard,
stream or trailing-dot/space ambiguity. Use the validated DOS spelling
(M173 folding if DOS supplied only folded bytes), not a reconstructed host
alias. Check all live raw-name keys, issued aliases, native reservations
and tombstones, including entries hidden by eligibility policy; fail closed
on an incomplete scan or when absence cannot be established. Existing-file
operations resolve an issued alias to the exact pinned host identity;
replacing file contents keeps that identity and alias. Reserve a new DOS
name before creation or rename, so a fresh lookup finds exactly that object.
On completed remove or key-changing rename retire the old binding to a
tombstone; fresh lookups cannot reuse it until next grant (including
explicit recreate or rename back; return 5 rather than silently aliasing
that request). This is a deliberate compatibility cost of retaining the
M173 no-reuse rule; trace delete/recreate and editor save patterns. Destination
reservation becomes live on success. Search snapshots remain immutable;
an old DTA result does not authorize reopening a tombstone. On case-only
rename of the same identity in the same parent retain the binding, and
only change host spelling if DOS actually passed a distinct legal,
round-trippable spelling and backend proves no replacement. If DOS folded
away the difference, succeed as a same-entry no-op (after checks); if NTFS
cannot safely do a case-only update, reject rather than use a temporary
name or replace flag. Never grant authority through case folding alone.

Attribute support is intentionally limited. Reject structural bits (dir
is immutable, no volume ID/device) and unsupported changes before touching
host metadata. On Linux expose hidden from dot-name policy and archive
from the M173 default; support only read-only changes on eligible managed
regular files using owner-write mode under the provisioning policy (no
widening group/other permissions, no changing ACLs or overriding a protected
file). On NTFS support read-only/hidden/system/archive only where the
provider can set the filtered basic attributes by handle without altering
other flags/times. Apply the same limits on create/replace; accept fixed
attribute values but refuse requests the backend cannot represent. No
synthetic EA/permission store or renaming a file to simulate an attr.

### Completion, errors and durability

Map host failures at the service boundary (no errno/NTSTATUS leakage):
missing leaf 2, bad prefix 3, policy 5, table exhaustion 4, access mode 12,
sharing 32, byte-range lock 33, exhausted space/quota 39, exclusive create
collision 80, unknown I/O 31. A known failure of a mutating call with no
progress is not equivalent to a lost reply. Stop a DOS write after the
first short/error chunk, advance only by proven bytes and return MS-DOS
short success if any; carry and CX=0 only if no result bytes are known and
an error must be reported. Do not replay the unwritten suffix. Backend
writes that report positive progress without a reason use terminal 31 if
no better evidence exists; don't invent ENOSPC. Keep a per-token deferred
error for a partial I/O fault (not ordinary short/full capacity); report
it on commit/final close even if a subsequent flush succeeds. DOS callers
can choose a new operation after a definite result.

Lost/malformed/mismatched completion after a possible mutation, or a
backend sequence with uncertain effects (e.g. create succeeded but attr
initialization failed), revokes session authority and preserves residency.
Return 31 or a known short count from earlier completed chunks; never count
unknown bytes or retry, probe-and-reissue, or attempt destructive rollback.
Before issuing any command, validate guest ranges, reserved fields and
reply destinations; reserve resources so no allocation failure is treated
as a definite no-effect error after a syscall. Backend-detected ambiguity
revokes before returning a new transport result `HD_UNCERTAIN` (code 5,
no packet write) in the RW profile only. On a guest-detected ambiguous
reply, TSR blocks further I/O and makes at most one `REVOKE_RW` attempt
using the installed generation if the transport is still available; this
is teardown, not a retry of the mutation. If not confirmed, keep the guard
and require full reset, not `/U`, to recover. After ambiguity the operator
inspects the host directory before a new grant.

Mark data/length and supported metadata changes dirty. File `FLUSH`
reports host sync success/failure, does not close, and clears dirty state
only on successful synchronization. All-token flush visits every dirty
handle even on an ordinary failure, records failures on individual tokens
and returns the first; a later explicit commit can attempt synchronization
without replaying data. Successful close consumes the token after final
flush; completed flush/close errors do not leak file/lock records. Flush
new/changed metadata and any necessary namespace parents before claiming
Linux namespace durability; failure after an effect is treated as above.
Windows acknowledges completed namespace operations, not power-loss
persistence of directory entries; a failed or pending disposition is not
success. Neither backend promises atomic multi-step create/attribute
setup, host rollback, write-through on every write, or more durability
than the admitted filesystem and OS report. A crash or revocation can
leave partially updated files and names; do not implement a dirty replay
journal in emulator state.

## Lifecycle

| Event | Rule (M173 residency behavior unchanged) |
|---|---|
| CPU shutdown-request reset (`CPU_SHUT`) | Revoke grant/tokens, release locks, close handles and discard namespace/search state; DOS RAM survives, guard remains. No new guest commands or regrant. |
| Frontend/full machine reset | Same revocation; clear guard only when DOS image and owned refs are discarded. Old authorization never restored. |
| Guest warm/bootstrap entry | M173 model-specific firmware-entry hooks revoke before new guest execution; retain guard when RAM disposal is not proven. |
| Force detach, transport ambiguity, quit | Release host state and revoke generation. Except on quit or proved guest teardown, retain guard and locally retire stale refs on close; owned I/O fails not ready. Forced cleanup closes, but does not replay data/times or promise a commit. |
| `/U` | Existing default-drive, dependency, chain and busy/owned-ref checks first. Refuse with any live SFT (dirty or clean). Guest closes first; drain searches, detach, undo TSR/CDS and confirm `UNREGISTER` exactly as M173. |
| Save/load | Reject installed or detached-but-resident before output or state change (including with no handles and via override paths). Uninstalled state stores only M173 guard policy/high-water marks, never root authority, dirty state or handles. Merge marks by maximum and revoke any pending grant on load. |

These resets are not DOS `1120h`. Reset/detach cleanup is not an implicit
durable commit; it neither omits completed OS writes nor undoes them.
Preserve generation/boot serial high-water rules and the distinction at
`machine/pccore.c:395,477,493,959,982` and `io/hostdrv_lifecycle.c`.

## Verification and stage split

All checks below are **NOT RUN in stage 1** (design only). Stages 2 and 3
record semantic outcomes per platform, VA model and case; unavailable
fixture/backend/guest coverage is NOT RUN or BLOCKED with reason, not a
pass. No integration campaign is implied.

| Requirement | Stage 2 (Linux and shared guest) | Stage 3 (Windows NTFS) |
|---|---|---|
| ABI and protocol | First extend synthetic CDS/SFT and dispatcher fixtures: ownership, pushed AX/AH, SFT refs/mode/size/pos/saved CX, action matrix, 1120h chain/no-result, auto-commit, FCB denial, PSP teardown and inheritance, chunk/count/carry/59h. Paired valid/one-mutation negatives for lengths/ranges/options/caps/stale generation and lost/unmatched replies; assert backend effects, no replay and revocation. | Run same common fixtures in build profile; NTFS service transport and real reply/effect checks, not compile-only coverage. |
| Create and exclusive create | CTest action/side-effect matrix including existing object, exhaustion before mutation, protected files and read-access create. Guest 3Ch/5Bh/5Ah/6C00h traces. | NTFS `FILE_CREATE`, closed/pending destination and sharing cases with fixture. |
| Write, zero-count change and full disk | Unit tests for no progress, partial bytes and errors across chunks, lock intersections and zero-count shrink/extension with zeros; real bounded volume/quota fixture to force full; guest 40h and DOS extended error checks. | Same injected and real local NTFS quota/full fixture; if quota/full cannot be induced, mark that check NOT RUN, not replaced by injection. |
| Mkdir/rmdir; delete/rename | CTest root/empty/nonempty/collision/no-replace, alias tombstone, snapshot stability, case-only test and rejection of wildcard. Guest `MD`/`RD`, `DEL`, `REN` and wildcard-denial probes. | Same on NTFS with disposition completion, same-directory case-only behavior, conflict/not-empty and no-replace checks. |
| Attr/time limits | Attribute matrix with disk readback and no-effect negatives, guest `ATTRIB` and `5700h`/`5701h`; host-time set NOT RUN (out of scope) if deferred, prove DOS-local-only and normal host mtime separately. If approved, test bad packed dates, timezone/DST, same-value and commit/close ordering. | Same with NTFS basic attributes and atime/no-reparse checks; same conditional times policy. |
| Containment and races | Deterministic barriers before/after authorization: move parent, remove/replace leaf, create symlink/hard link, cross mount, external writer/alias. Assert denied actor or failed grant, preserved outside sentinel and no mutation of replacement. Include legal DOS Japanese names, DBCS trail-byte separator, collisions and alias pin exhaustion. | Maintainer-side local NTFS fixture: add reparse/junction, hard-link, stream, moved-parent and leaf replacement, pre-existing competing handle and attempted mutation while protected. Verify policy refusal on unsupported privilege/provider and validate raw spelling/ID and Japanese round trip. |
| Guest file use and capacity | VA and VA2: `COPY` in both directions with byte comparison, in-place edit and reopen, DOS-created Japanese names, `DIR`/36h capacity at normal/capped/full cases, no `CHKDSK` dependency. | Run equivalent guest checks on writable Windows build and perform required G175 Windows operations; do not infer VA/VA2 guest coverage from host tests. |
| Flush, cleanup and lifecycle | Inject flush/close and lost-reply faults; verify dirty inherited handle survives exiting opener while locks/searches retire. Exercise both machine reset paths with open write handles plus warm reboot, force detach, `/U` refusal then success, guarded and then uninstalled save/load with no regrant. Run synthetic hooks and mapped guest-path checks separately. | Repeat handle-release and guarded lifecycle checks and validate Windows persistence/reopen results. No claim of crash survival from a successful orderly test. |
| Read-only regression | Repeat full M173 read-only checks, including malformed-wire and negative writes, guest ABI/FCB, naming, profile, install/dependency/drive exhaustion, console, and lifecycle. Verify cap remains `0001h`, free remains zero, and no host data/attribute/time mutation. | Repeat NTFS read-only fixture and applicable shared/guest coverage before enabling RW shipping; Windows cross-build alone is not execution evidence. |

**Stage 2 order:** ROM-free synthetic ABI and transport first
(`tools/pc88va/hostdrv/hdabi.asm`, `hdresident.asm`, `hdreply.asm`,
`hdwire.inc`, `io/hostdrv_wire.*`, `tests/pc88va/hostdrv_wire.c`); then fake
backend/service and namespace cases (`sdl2/hostdrv_service.*`,
`hostdrv_namespace.*`, `hostdrv_names.*`, matching `tests/pc88va/hostdrv_*`),
then Linux isolation and mutation (`sdl2/hostdrv_linux.*`, Linux fixtures),
and session opt-in (`sdl2/hostdrv_session.*`, `cliopts.*`, `np2.c`). Extend
`hostdrv.asm`, `hdfiles.inc`, `hdresident.inc`, query/packet includes and
transient guest probes (including `hdfcbtest.asm`) for verified verbs. Keep
`io/hostdrv_lifecycle.*` / reset hooks unless tests demonstrate a required
change; tests retain the guard contract. Register focused CTests in
`CMakeLists.txt`; follow with Linux and VA/VA2 focused guest checks.

**Stage 3 order:** Windows isolation/share/ID preflight, native Windows
backend and accompanying `tests/pc88va/hostdrv_windows.cpp` fixture
(`sdl2/hostdrv_windows.*`, shared backend seam only if needed); session
platform gating and CTest wiring; maintainer-side local NTFS evidence;
read-only regression and guest verification; then clean static MinGW
handoff and G175. Do not change the shared guest/wire contract merely to
make an unsafe platform operation succeed. A late ABI or containment
amendment returns to the decision checkpoint before implementation.

## Items to resolve before enablement

- Choose and verify enforceable provisioning for Linux; `openat2` alone
  cannot meet the arbitrary mutable-folder requirement. Establish the NTFS
  handle-sharing/disposition and hard-link barrier on supported versions,
  or use a proven isolated profile. No platform is write-qualified here.
- Trace original DOS AX on the FCB paths, create mode/AH and 6C00h mode
  bits (including auto-commit), DOS immediate/extended error remapping,
  and case-only spelling surviving DOS canonicalization. Do not infer
  these dynamic results from the static call sites.
- If (b) is accepted, prove same-value `5701h` detection and clean/dirty
  ownership on the actual SFT paths before enabling the optional bit.
