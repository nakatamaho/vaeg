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

Stage 1 decisions and Linux host-side stage 2a recorded; G175 is pending. Extends the
[M172 design](m172_hostdrv_design.md) and the shipped M173 read-only contract
([task](../tasks/M173_hostdrv_readonly.md), [report](../reports/m173_hostdrv_readonly.md)).
Where M172's proposed packet table differs from M173, the shipped packet
wins (notably `SPACE`, whose shipped reply is 16 bytes: total capacity as
a u64 followed by eight zero bytes; keep that layout byte for byte).

## Maintainer decisions (2026-11-29)

| Decision | Accepted contract |
|---|---|
| (a) Opt-in | Require `--hostdrv-dir PATH --hostdrv-write` on the same invocation. The explicit flag is consent; no confirmation dialog. Log one line that the session is writable, showing the folder. Authority is session-only, never serialized or replayed on reset/load. Without `--hostdrv-write` the session behaves exactly as M173 shipped. |
| (b) DOS times | Persist `5701h` timestamps from the marked SFT at commit or last close, through the open authorized handle (`futimens` / `SetFileInformationByHandle`). Use local civil time, DOS range and two-second granularity; application is best effort and never fails a DOS close or commit. Stage 2 must confirm the exact SFT marker and behavior with a DOS trace before enabling. Data writes without `5701h` leave host mtime to the OS. |
| (c) Wildcards | Support wildcard delete in the DOS namespace using the same `MetaCompare` matcher as find-first, never a host glob. Delete each regular, non-read-only, non-open match and use the result rules below (file not found when nothing matched). Reject wildcard rename with access denied before lookup or mutation. |
| (f) FCB delete/rename | Maintainer decision 2026-11-29, amending G172(a) for the write phase. MS-DOS 4.0 COMMAND issues `DEL`/`ERASE` through FCB delete (21h/13h, `CMD/COMMAND/TUCODE.ASM:57–126`) and `REN` through FCB rename (21h/17h, `CMD/COMMAND/TCMD1B.ASM`). On a writable session allow both; they reach the redirector as `1113h`/`1111h` with no open-FCB/SFT state. Apply exactly the handle rules: anchored operations, open-file refusal, the wildcard delete batch of (c), wildcard rename denied before lookup. Read-only sessions deny both as M173 does. FCB make (16h), record/sequential/random/block writes and all other FCB mutations stay denied; FCB read/search behavior is unchanged. |
| (d) Platforms | Linux first, then Windows on local NTFS. macOS write mode remains disabled. |
| (e) Threat model | The guest is untrusted; other host processes belong to the user and are trusted, as with Samba or VirtualBox shared folders. An ordinary user folder is sufficient. Containment means the guest cannot name, create or reach anything outside the root. Use pinned, handle-relative operations; the guest cannot create links, reparse points or device names. A trusted host process moving a directory out of the root during a mutation can cause the effect to land in the moved directory; this residual risk is accepted. Keep FCB create and FCB writes denied (see (f)) and deny delete, rename and attribute changes by name on files open by the guest; allow content/length changes through the guest's own authorized handle. Reject special files and links encountered in the tree as M173 does. |

Retain M173's profile/exclusivity checks and private Windows command-line
path handling. No default path or silent fallback on writable startup
failure; the user can explicitly restart read-only. `/VAEG` and selection
of a DOS drive remain separate. No UI picker in this milestone. Never store
the path or write privilege in a state.

## Wire additions

Keep v1 `HDR1`/`HDS1`, common 64-byte header, bounce window, sequence,
generation, response validation and exact size/reserved rules. `QUERY`
returns exactly `0001h` for read-only or `0002h` for a proven writable
session without explicit-time support (bit 1 set, bit 0 clear), or `0006h`
with verified `SET_TIME` support (bit 2 added). All other patterns are
refused. Old M173 clients reject writable capabilities before attach;
new clients select the verb set from the advertised capability. No version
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
| `14 MKDIR`, `15 RMDIR` | P | P / 0 | none |
| `16 UNLINK` | Both options carry the masked DOS `SATTRIB` in the attributes field (hidden/system eligibility). Options 0: P. Options 1: canonical parent path D (empty for root), then 11-byte padded DOS pattern; path length = length of D, count = 11, attributes = masked `SATTRIB` as for `FIND_FIRST` | P or D+11 / 0 | none |
| `17 RENAME` | P then Q | P+Q / 0 | none; never replaces a destination |
| `18 SET_ATTR` | P, attributes word (low byte only) | P / 0 | none |
| `19 SET_TIME` | T, packed time and date words | 0 / 0 | none; requires capability bit 2 |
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
than granting a hidden write privilege. This is a deliberate divergence from
local DOS, which applies the requested mode after replacement
(`DOS/CREATE.ASM:153–156`). A read-access create may be staged
with creation rights but must publish only a read token. A request to make
an already-read-only file writable by replacing it is denied. Creation may
set read-only and still return the creating writable handle, as DOS permits
(`DOS/DISK.ASM:455–474`). Wire `FLUSH` and `CLOSE` do not take DOS
SFT timestamps; the TSR explicitly sends `SET_TIME` before sync when
required. Never advertise bit 2 until the guest trace and backend pass.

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
this grant, including applicable filesystem quotas, not an unrelated volume. Use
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
| `1101`, `1103` | 21h/3Ah rmdir, 39h mkdir; `DOS/DIRCALL.ASM:79–90,306–317`; THISCDS, WFP, CURR_DIR_END | No SFT/CDS changes; deny root, nonempty or protected directory, collisions (5; current directory 16 where identified). No recursive removal. |
| `1106` | Close (including abort and FCB eviction), `DOS/CLOSE.ASM:54–90`, `DOS/HANDLE.ASM:131–152`, `DOS/FCBIO.ASM:762–778`; ES:DI SFT | FCB close copies the FCB size/date into the SFT and sets `sf_close_nodate` on every close (`DOS/FCBIO.ASM:221–229`); on an FCB SFT neither `sf_size` nor the marker is taken as a change. Retire precisely one reference even on error. Attempt pending DOS time on final live close, then flush and consume the token regardless of the time result; report the first data, flush or close error (FCB cleanup retains M173's error 6 rule). Nonfinal close is not a commit. Detached close retires refs locally. |
| `1107` | Commit via 68h / DOS_COMMIT, `DOS/CLOSE.ASM:349–366`; ES:DI SFT | Attempt pending DOS time, then flush the owned token regardless of the time result; retain reference, size and position. Preserve dirty state on failed flush; 21 if detached. RO unchanged. |
| `1108`, `1109` | DOS read/write, `DOS/DISK.ASM:124–192,422–502`; ES:DI SFT, DMAADD, CX | Preserve ES:DI; return CX actual, advance position only by actual bytes, update size on write; CX=0 on error without progress. For input CX=0 to write, set size to position and leave position unchanged. Errors include 5 access, 6 token, 33 lock, 39 no-progress full. No fabricated cluster pointers. |
| `110A` | 21h/5Ch, `DOS/LOCK.ASM:86–132,184–210`; ES:DI, original AX in BX (BL 0/1), DS:DX dword start and length, CX=1 | No SFT/CDS changes. Overlap with another token or invalid unlock: 33; bad subfunction 1. Reject zero/overflow range (33); no extended lock ABI. |
| `110C` | 21h/36h, `DOS/DINFO.ASM:41–68`; THISCDS | AL sectors/unit, AH media ID per M173, BX total units, CX sector size, DX free units. No SFT/CDS updates; preserve DOS failure mapping. |
| `110E`, `110F` | 21h/43h, `DOS/FINFO.ASM:47–100,203–215`; path and, for set, pushed attr word low byte | Set does not rewrite CDS or unrelated SFTs; reject unavailable/structural bit changes (5). Get returns AX attr, CX time, DX date, BX:DI high:low size as before; missing leaf 2. |
| `1111` | 21h/56h rename, `DOS/RENAME.ASM:113–141`; WFP and REN_WFP | No SFT/CDS edits. Reject wildcard in either path before lookup, directory rename, protected files (nonregular files, links, link count > 1, or other M173 eligibility refusals) and collisions (5); absent file 2, open source 32. The DOS read-only attribute does not protect a file from rename. FCB rename (17h) is accepted under (f) with the same rules; a wildcard FCB rename is denied before lookup. |
| `1113` | 21h/41h delete, `DOS/DELETE.ASM:116–143`; WFP and `SATTRIB` (single name and wildcard) | No SFT/CDS edits. Single name: honor `SATTRIB` (41h uses hidden+system, `DOS/FILE.ASM:366–367`; normal FCB delete 0, extended FCB its attribute byte, `DOS/MACRO2.ASM:154–160`), so a hidden/system file not covered is absent (2); protected/nonregular 5; open target 5 (as local DOS with SHARE, which skips it; `DOS/DELETE.ASM`). Wildcard: use the batch result rules below. FCB delete (13h) is accepted under (f) and is the route by which stock `DEL *.*` reaches the batch. |
| `1116` | Open existing (3Dh or equivalent), `DOS/OPEN.ASM:63–173`; pushed mode, THISSFT, SATTRIB | Allocate SFT as below; no new state on failure. 2 absent, 4 table/serial exhausted, 12 mode, 32 share. FCB normalization unchanged. |
| `1117`, `1118` | `DOS/FILE.ASM:450–475,590–624`, `DOS/CREATE.ASM:85–103,114–162,273–280`; 3Ch create, 5Bh exclusive and 5Ah temp-create use the create path. Pushed AX low byte attrs, AH=0 truncate allowed / AH=1 truncate forbidden; THISSFT/WFP | For owned `1117h`, choose `12h`/`10h` and initialize SFT. 80 for exclusive collision, 4/5/32/39 as appropriate. `1118h` is the direct/UNC branch, not exclusive-create; chain. DOS temp name retries are DOS policy, not transport retries. |
| `111D` | Process end, `DOS/ABORT.ASM:54–132`; DOS has processed JFNs first | Preserve M173 search and FCB cleanup and release exiting PSP locks. In RW, attempt any marked DOS time, then flush and release each remaining live ordinary HOSTDRV token whose SFT PID and UID match the exiting process. Leave all its SFT fields, including 4000h, to DOS. Chain the broadcast without reporting a result. |
| `1120` | DOS disk reset (21h/0Dh), `DOS/MISC.ASM:220–249`; global, no owned path/SFT | Sweep live dirty tokens in RW, then chain with original context; read-only just chains. DOS explicitly has no error return; retain flush errors on affected tokens for subsequent commit/final close, no INT 24 or machine reset. |
| `1121` | EOF seek on selected modes, `DOS/HANDLE.ASM:502–539`; ES:DI and signed CX:DX displacement | Refresh size by token, return DX:AX position for DOS to store; no write/extend. Check range; DOS-local EOF seeks may see cached size unless updated as below. |
| `112D` | 57h extended attrs, `DOS/HANDLE.ASM:578–623`, `DOS/EXTATTR.ASM` | Read-only: unchanged M173 query and set denial. Writable: `5702h`/`5703h` return size 2 or a zero entry count and size 2; with `CX=1`, local DOS returns success without updating anything. `5704h` succeeds on a valid handle without reading the list, changing the SFT or sending a wire request. `5701h` does not call this verb; its SFT marker is handled at sync, best effort, including for read-access handles in writable sessions. |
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

FCB file writes stay **out of scope** under G172(a); FCB delete and rename
are allowed under decision (f). Reject FCB make and record writes, even with
write capability; use SFT FCB
bit on file verbs and original DOS function (`USER_IN_AX` AH, including
16h) on create verbs before mutation; 13h/17h follow (f). Retain DOS's FCB read,
search, eviction and abort semantics; test sequential, random and block
write denial (DOS may reject before `1109h`) without hiding errors as zero
progress. See `DOS/FCBIO.ASM:116–132,267–298,817–867,1005–1009`,
`DOS/FCBIO2.ASM:297–360,610–630` and M172's cache-age caveat. Pin down each FCB
path's caller discriminator in the synthetic trace before enabling it.

### Explicit DOS times at commit and last close

`DOS/HANDLE.ASM:664–696` writes `sf_Time`/`sf_Date`, clears
`devid_file_clean` (`0040h`, bit 6) and sets `sf_close_nodate` (`4000h`,
bit 14 of `sf_flags`, zero-based; `INC/SF.INC:106–117`). There is no direct
`5701h` redirector notification. `DOS/CLOSE.ASM:65–90,349–366` dispatches
remote close and commit; commit skips a clean SFT. The local timestamp
logic tests `sf_close_nodate` instead of stamping the current time when
it is set (`DOS/CLOSE.ASM:402–422`).

**TSR-maintained SFT flags (remote path).** DOS does not maintain these
flags for a redirected SFT: the remote write path returns right after
`1109h` without touching `sf_flags` (`DOS/DISK.ASM:483–501`; only local
DISKWRITE clears them, `DOS/DISK3.ASM:111`), and `DOS_COMMIT` returns without
`1107h` when `devid_file_clean` is set (`DOS/CLOSE.ASM:355–358`). M173 opens
with `8040h|drive` (remote, clean; `tools/pc88va/hostdrv/hdfiles.inc:354`).
Therefore HOSTDRV itself must:
- on every successful `1109h` that writes or changes length (including
  CX=0), clear `devid_file_clean` (40h) and `sf_close_nodate` (4000h), like
  local DOS: a write after `5701h` cancels the explicit time and the host
  OS stamps the modification;
- on a successful `1107h`, set 40h again; consume 4000h on a definite
  `SET_TIME` reply, before sync;
- leave 4000h set by `5701h` untouched until a sync boundary or a later
  successful data change. At `111Dh` DOS owns the SFT, so release the token
  without clearing its marker.
Synthetic fixtures that call `1107h` directly do not prove this; stage 2
must drive 68h through DOS (`DOS_COMMIT`) after writes and after `5701h`.

At `1107h` and final `1106h`, detect the explicit-time mark on the owned
non-FCB SFT and send its packed pair, including a same-value set. Do not
infer intent from a pair difference or the dirty bit alone. Preserve the
pending DOS pair through ordinary metadata refresh; data or length changes
alone leave mtime to the host OS. After a definite `SET_TIME` reply, consume the
marker without marking unsynced data clean; a definite sync failure retains
flush state, not a replay of `SET_TIME`. Stage 2 must trace marker ownership,
consumption and rearming after commit, including writes before and after
`5701h`, and verify the same checked SFT logic for a disk-reset sweep. If
the marker is insufficient, the timestamp capability stays disabled until
there is a proven observation path; pair comparison is not a substitute.

Apply mtime only via the open authorized handle (`futimens` with unchanged
atime / `SetFileInformationByHandle` with `FileBasicInfo` and other fields
unchanged). Decode the packed local civil time at two-second granularity
in the DOS range 1980–2107. Choose the earlier instant in an ambiguous
fold; do not clamp invalid, nonexistent or unrepresentable times. In a
writable session, attempt the update through the authorized handle even
for a read-access SFT. Linux `futimens` with explicit times needs file
ownership (or `CAP_FOWNER`); NTFS needs `FILE_WRITE_ATTRIBUTES` on the
handle. If conversion or the host call fails, leave mtime unchanged,
acknowledge the best-effort step, and warn at most once per session without
a guest filename. Order: data writes, `SET_TIME`, then `FLUSH` (`CLOSE`
includes the final flush and release). Definite time failures never skip
flush or close and are not DOS-visible. Loss of transport integrity still
latches/revokes the session; never retry an ambiguous reply.

### Wildcard delete

Validate a literal parent and the final padded 8+3-byte pattern (including
DOS-expanded `?`) before entering the host namespace. Use the same VA
folding, DBCS handling and `MetaCompare` as find-first (`DOS/DIR.ASM:197–261`),
with its DOS visibility filtering, not a host glob. Reject wildcards in the
parent. Take one bounded pre-mutation snapshot in deterministic DOS namespace
order and reserve resources before deleting anything. For each matched eligible
regular file, run the same anchored identity, permission and open-file checks
as for a single-name delete. Never delete a directory, link, special file,
read-only entry or guest-open file. Skip protected/open matches and continue;
each successful deletion frees its DOS name exactly as a single-name guest
delete does (no tombstone; see the name-reuse rule below). Do not re-enumerate or roll
back a completed deletion. FCB delete reaches this batch under (f).

For a valid parent, return DOS 2 if no visible name matched; return 5 if
names matched but all were skipped by policy; return success if at least one
was deleted and the remainder were merely skipped. This follows the local
`FoundDel` result pattern (`DOS/DELETE.ASM:223–253,309–347`), not its local
sharing critical-error path or special deletion modes. A definite backend
I/O failure stops the batch and returns the first mapped failure even if
some deletions completed; a lost/uncertain completion revokes as below.
Neither failure rolls back completed deletions. Trace public carry, AX and
`59h` on the redirector path, which returns directly to DOS from `1113h`.

**DOS entry points:** `$UNLINK` (`DOS/FILE.ASM:355–378`) rejects meta
characters with path not found before dispatching to the redirector, so
handle delete (41h) only ever sends single names. COMMAND's `DEL`/`ERASE`
uses FCB delete (`CMD/COMMAND/TUCODE.ASM:57–126`), which decision (f)
allows; stock `DEL *.*` is therefore in scope and a guest gate item. Stage 2
traces the original AH from `USER_IN_AX`, carry, AX and `59h` on both routes.
Handle rename (56h) always rejects meta characters in both operands
(`DOS/FILE.ASM:410,418–419`), so a wildcard `1111h` only comes from FCB 17h;
the redirector denies it (5) before lookup.

## Host authorization and effects

### Containment against an untrusted guest

The root grant is to a pinned object in an ordinary user folder, not a
string. Other host processes belong to the user and are trusted; they need
not be excluded by the OS. The guest cannot name, create or reach anything
outside the root, including via links, reparse points or device names.
Keep M173 checks for ordinary files/directories, identity, regular-file
link count one, no streams or mount/volume crossings, and no host reads
that modify atime. Reject special objects and links. Authorize fresh path
operations from the root, never from a cached child. Serialize emulator-side
resolution and mutation, do a bounded full directory scan for namespace
choices, and reserve alias/handle resources before issuing a mutation.

A pinned Linux parent can still be moved out of the root by a trusted host
process between resolution and mutation; effects then land in the moved
directory. Inode and link-count checks likewise do not synchronize with a
trusted host process relinking or replacing objects. These host-side races
are residual risks, not guest capabilities or a gate requiring OS exclusion.
Detect ordinary mismatches before issuing a mutation when possible, but do
not claim that prechecks or rollback make host-side races impossible.

All Linux mutation paths resolve relative to pinned fds with `openat2`
using `RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS | RESOLVE_NO_MAGICLINKS |
RESOLVE_NO_XDEV`. Operations then use verified fds or single validated leaf
names relative to verified parent fds, not global pathname APIs. Refuse
write mode if required kernel or filesystem primitives are unavailable;
never substitute a check-then-act fallback for a missing primitive.

| Operation | Linux | Windows local NTFS |
|---|---|---|
| Existing leaf / data | Pin and verify the leaf with strict `openat2`. For writable authority, obtain the data/metadata fd with the same strict resolution, match regular type/dev/ino/link count to the pin before use, and fail on mismatch. Do not reuse M173's procfs magic-link upgrade for writable authority. Request minimum access, keep `O_NOATIME` and use positioned I/O; never open by name with `O_TRUNC`. Use `ftruncate` on the checked fd after share/lock checks. | Keep M173 one-component `NtCreateFile` (`OBJ_DONT_REPARSE`), hold traversed ancestors with effective no-delete sharing, verify volume, file ID, reparse/type/link count. Acquire data and metadata rights with relative `NtCreateFile` from the pinned parent (minimum access, preserve suppression of atime updates); match the returned handle to the checked leaf. Keep effective barriers for the whole mutation, not just data-open. Use positioned `WriteFile` and handle-based end-of-file update; no path-based reopen or overwrite disposition for an existing file. |
| Absent leaf create / mkdir | Resolve and pin parent using the same rooted rules; `openat2` with `O_CREAT\|O_EXCL\|O_NOFOLLOW` for files, `mkdirat` for directories. Verify identity of newly created leaf before publishing; no follow/reopen of an unexpected object. `EEXIST` (an ineligible or invisible host entry, or another case spelling) maps to 80 for exclusive create and 5 otherwise; never retry as open or truncate. | Pin destination parent chain; relative `NtCreateFile` with `FILE_CREATE` and appropriate file/directory options; inspect the new handle. Never use `FILE_OPEN_IF` or supersede to bypass checked action selection. A guest name can collide with another file's NTFS 8.3 short name (`FOO~1.TXT`): treat `FILE_CREATE`/no-replace rename collision as authoritative (80 exclusive / 5 otherwise); a name-only scan never proves absence. Stage 3 fixture covers this. `STATUS_DELETE_PENDING` from `FILE_CREATE` maps to 5, never 80. |
| Rename / delete | Resolve and pin source and destination parents with the same rooted rules; `renameat2(RENAME_NOREPLACE)`, `unlinkat` or `unlinkat(AT_REMOVEDIR)`. Require actual filesystem support for no-replace rename. No check-then-unconditional-rename fallback. | Resolve and pin both chains. Take the DELETE-capable handle by relative `NtCreateFile` under the pinned parent, verify the selected leaf and file ID, then rename using classic handle-relative `FileRenameInformation` (`ReplaceIfExists = FALSE`, no POSIX rename flags). Delete files and empty directories using `FileDispositionInformationEx` with exactly `FILE_DISPOSITION_DELETE` and `FILE_DISPOSITION_POSIX_SEMANTICS`, then close the disposing handle. On fixed local NTFS this makes the name reusable immediately, even with a competing metadata-only handle (see [stage 3 results](#stage-3-implementation-notes)); no ignore-read-only flag, and the DOS read-only rule still applies. Require an effective sharing barrier on the verified DELETE handle: a competing data handle blocking that open is DOS 5, no effect; guest-open sources retain the separately specified guest sharing rules. `STATUS_INVALID_INFO_CLASS`, `STATUS_NOT_SUPPORTED` and `STATUS_INVALID_PARAMETER` for the Ex request are definite DOS 5 failures, logged once per session. No fallback to classic disposition, no startup mutation probe, and no global path mutations. |
| Metadata / sync | Checked fd for `fchmod` if supported and `futimens` once verified; `fsync` file and, for durable namespace acknowledgment, affected parent directories. | Checked handles for `SetFileInformationByHandle` (`FileBasicInfo`) with appropriate rights, `FlushFileBuffers` for writable files; prove per-handle behavior and successful close/disposition on admitted NTFS versions. Don't assume directory-handle flushing is equivalent to Linux. |

Hold the NTFS ancestor handles without `FILE_SHARE_DELETE` as in M173,
so ancestors cannot be renamed while held. This is not exclusion of new
hard links, host writes or existing writable mappings; those are outside
the guest threat model. Do not advertise write capability on the strength
of Win32 path prechecks or read-only coverage alone. Sharing errors in
acquiring a barrier fail closed; M173's metadata pins
must not be weakened to get around such an error. A disposition that would
remain pending because of a conflicting open does not count as completed
DOS deletion; prove immediate usable namespace semantics under admitted
flags/handles or reject. Stage 3 must establish how to combine its own
pins, rights and share flags without releasing the ancestor pins.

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
**Guest-performed mutations free the name.** The M172/M173 no-reuse rule
exists to stop a *host-observed* replacement from masquerading as the issued
identity. A remove or key-changing rename that the service itself completed
for the guest has a known identity, so it retires the old binding without a
tombstone: the old DOS name is immediately available to a later create or
rename (including rename back), which binds the new object to it. Stock
patterns depend on this: EDLIN's save renames `FOO.TXT` to `FOO.BAK` and then
`FOO.$$$` to `FOO.TXT` (`CMD/EDLIN/EDLIN.ASM:1492–1515`) and does not check
the second rename's error; `DEL X` then `COPY Y X` recreates `X`. Tombstones
remain only for host-observed removals or replacements (another host process
changed the folder), exactly as in M173. Freeing removes only the guest's
own former binding: (1) a freed name is never rebound to another existing
host entry on a rescan; every other entry keeps the name already issued to
it for the rest of the grant; (2) the live raw-name keys of other entries
still win, so a create or rename onto a freed name whose folded key matches
another live host entry (for example `readme.txt`, issued as `README~1.TXT`,
after the guest deleted `README.TXT`) is refused with 5 (80 for exclusive
create), never bound to that entry. Gate: EDLIN edit-save-reedit, `DEL X` +
`COPY Y X` and `DEL *.TXT` + `COPY Y A.TXT` on the host drive; CTest the
fold-collision refusal and no-rebind cases. Destination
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
regular files using owner-write mode on the verified fd (no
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
| Mkdir/rmdir; delete/rename | CTest root/empty/nonempty/collision/no-replace, guest delete/rename frees the name (no tombstone) while host-observed removal still tombstones, literal FCB delete of a hidden/system file (absent), `EEXIST` mapping, snapshot stability and case-only rename. Wildcard delete: `*.*`, `?`, padded names, DBCS matching, aliases, no match, all skipped, mixed eligible/read-only/open/nonregular, definite I/O failure after progress and ambiguous completion. Prove wildcard rename is denied before lookup on either operand. Guest (FCB routes per (f)): `DEL X`, `DEL *.*` and `DEL *.TXT` over mixed eligible/read-only/open files, `REN A B`, `REN *.A *.B` denied before lookup, FCB make and record writes still denied; trace `MD`/`RD`, original AH, wildcard carry/AX/59h and resulting namespace. | Same on NTFS with disposition completion, same-directory case-only behavior, conflict/not-empty and no-replace checks. |
| Attr/time limits | Attribute readback and no-effect negatives, guest `ATTRIB`. Before enabling time persistence, trace `5700h`/`5701h`, `sf_flags`/packed pair entering `1107h` and nonfinal/final `1106h`, same-value sets, writes before/after `5701h`, repeat commits and rearming; check on-host mtime after commit and final close. Cover invalid packed dates, DOS range/two-second precision, DST, atime unchanged, read-access rights, failure and sync ordering; verify ordinary writes leave host mtime to the OS. | Repeat supported time and attr cases on NTFS using handle-based updates, preserving other fields. |
| Guest containment and stale identities | Test traversal, special/device names, symlinks/hard links already present, cross-mount paths and unsupported primitives; assert outside sentinel unchanged. Replace/remove leaf before reauthorization and verify stale bindings cannot authorize a replacement. Include legal DOS Japanese names, DBCS trail-byte separator, collisions and alias pin exhaustion. A concurrent trusted host move after pinning is documented residual risk, not a Linux gate check. | Maintainer-side local NTFS fixture: reparse/junction, hard-link, stream and stale leaf rejection, effective ancestor no-delete sharing and pre-existing competing handles. Verify policy refusal on unsupported access/provider and validate raw spelling/ID and Japanese round trip. |
| Guest file use and capacity | VA and VA2: `COPY` in both directions with byte comparison, in-place edit and reopen (EDLIN edit-save-reedit; `DEL X` then `COPY Y X`), 68h commit through DOS after writes and after `5701h`, DOS-created Japanese names, `DIR`/36h capacity at normal/capped/full cases, no `CHKDSK` dependency. | Run equivalent guest checks on writable Windows build and perform required G175 Windows operations; do not infer VA/VA2 guest coverage from host tests. |
| Session opt-in | Verify both flags must be on the same invocation, no dialog, one writable-session log line showing the folder, and refusal without silent fallback on an unsupported write backend. | Repeat with local NTFS and verify macOS cannot grant write authority in the platform policy tests. |
| Flush, cleanup and lifecycle | Inject flush/close and lost-reply faults; verify that an inheriting child's exit preserves the live opener's dirty reference, while the opener's exit commits and releases the token even if a JFN remains in another PSP. Exercise both machine reset paths with open write handles plus warm reboot, force detach, `/U` refusal then success, guarded and then uninstalled save/load with no regrant. Run synthetic hooks and mapped guest-path checks separately. | Repeat handle-release and guarded lifecycle checks and validate Windows persistence/reopen results. No claim of crash survival from a successful orderly test. |
| Read-only regression | Repeat full M173 read-only checks, including malformed-wire and negative writes, guest ABI/FCB, naming, profile, install/dependency/drive exhaustion, console, and lifecycle. Verify cap remains `0001h`, free remains zero, and no host data/attribute/time mutation. | Repeat NTFS read-only fixture and applicable shared/guest coverage before enabling RW shipping; Windows cross-build alone is not execution evidence. |

**Stage 2 order:** ROM-free synthetic ABI and transport first
(`tools/pc88va/hostdrv/hdabi.asm`, `hdresident.asm`, `hdreply.asm`,
`hdwire.inc`, `io/hostdrv_wire.*`, `tests/pc88va/hostdrv_wire.c`); then fake
backend/service and namespace cases (`sdl2/hostdrv_service.*`,
`hostdrv_namespace.*`, `hostdrv_names.*`, matching `tests/pc88va/hostdrv_*`),
then Linux anchored resolution and mutation (`sdl2/hostdrv_linux.*`, Linux fixtures),
and session opt-in (`sdl2/hostdrv_session.*`, `cliopts.*`, `np2.c`). Extend
`hostdrv.asm`, `hdfiles.inc`, `hdresident.inc`, query/packet includes and
transient guest probes (including `hdfcbtest.asm`) for verified verbs. Keep
`io/hostdrv_lifecycle.*` / reset hooks unless tests demonstrate a required
change; tests retain the guard contract. Register focused CTests in
`CMakeLists.txt`; follow with Linux and VA/VA2 focused guest checks.

**Stage 3 order:** Windows ancestor pin/share/ID preflight, native Windows
backend and accompanying `tests/pc88va/hostdrv_windows.cpp` fixture
(`sdl2/hostdrv_windows.*`, shared backend seam only if needed); session
platform gating and CTest wiring; maintainer-side local NTFS evidence;
read-only regression and guest verification; then clean static MinGW
handoff and G175. Do not change the shared guest/wire contract merely to
make an unsafe platform operation succeed. A late ABI or containment
amendment returns to the decision checkpoint before implementation.

## Items to resolve before enablement

- Verify Linux strict resolution and required kernel/filesystem primitives,
  including no-replace rename, without fallback. Verify NTFS ancestor
  sharing, relative handle acquisition and disposition on supported
  local NTFS versions. This was the pre-implementation checklist; see the stage notes for implemented checks and remaining gate scope.
- Trace original DOS AX on the FCB paths, create mode/AH and 6C00h mode
  bits (including auto-commit), DOS immediate/extended error remapping,
  and case-only spelling surviving DOS canonicalization. Do not infer
  these dynamic results from the static call sites.
- Prove `5701h` marker ownership and same-value detection on the actual
  SFT paths before enabling the timestamp bit. Verify wildcard pattern and
  result mapping in fixtures and through stock `DEL *.*` (FCB delete).

## Stage 2a clarifications (Opus, 2026-11-29)

- **Capacity and quotas (Linux).** A writable grant stays writable when
  quota status cannot be verified. `SPACE_RW` reports root `fstatvfs`
  totals and `f_bavail` as best effort (under decision (e) host
  accounting is not a security boundary); it returns 31 only when
  `fstatvfs` itself fails. A write that hits `EDQUOT` or `ENOSPC` maps to
  the design's disk-full result (partial progress reported, no retry).
- **`O_NOATIME` and non-owned files.** Keep mandatory `O_NOATIME`. A file
  the host user does not own (and no `CAP_FOWNER`) is refused at `OPEN`
  with 5, as M173 already does for reads. Test the real non-owner refusal
  at `OPEN`; inject `EPERM` from `futimens` to check best-effort success
  and no mtime change (initially specified as DOS error 5, superseded in
  stage 2b).
- **No startup write probe.** Write opt-in must not create anything in the
  granted root. At startup check only side-effect-free prerequisites
  (strict `openat2` available on the root). If `renameat2(RENAME_NOREPLACE)`
  later fails with `EINVAL`/`ENOSYS`, that rename returns 5 (no fallback)
  and the service logs once that no-replace rename is unsupported here.
- **`SET_TIME` before the timestamp capability.** While capability bit
  `0004h` is not advertised, a well-formed `SET_TIME` on the current
  generation completes with DOS error 1 and no backend call. The guest
  never sends `SET_TIME` unless the bit is advertised.

## Stage 2a implementation notes

- **Read-only rename.** Match local MS-DOS 4.0 `DOS/RENAME.ASM`:
  `REN_DEL_Check` rejects open sources (32), but rename does not test
  `attr_read_only`. Rename preserves the file's read-only mode and frees
  the old DOS name. Delete of a read-only file still returns 5.

- Write selection uses the M173 local filesystem allowlist, rejects a known
  read-only mount, and checks strict root resolution and a no-atime directory
  open without probing a write. No-replace rename is checked on use only.
- A freed key may be explicitly claimed by the guest but is reserved against
  automatic assignment on subsequent scans. The retirement set is bounded;
  if it cannot reserve a key, the mutation stops before any filesystem effect.
- Linux creates private files/directories (0600/0700, or 0400 for a read-only
  file, subject to the host umask); create and replacement retain the fixed
  archive policy. Attribute changes affect only the owner-write bit.
- A short Linux `pwrite` has no separate errno. Report the proven bytes and
  terminal 31, then surface the deferred fault at sync/close. A zero-progress
  `ENOSPC` or `EDQUOT` reports 39. No unwritten suffix is replayed.
- The native handle timestamp primitive is exercised separately, preserving
  atime and mapping denied ownership to 5. The wire still advertises `0002h`
  only; DOS civil-time conversion and SFT marker validation belong to stage 2b.
- A revoked but still resident writable client recognizes its old wire profile
  only to report not-ready; no grant, tokens, locks, or dirty state survive.
- ROM-free coverage includes a real bounded tmpfs for cross-mount refusal,
  partial/full writes and zero available space. Real differently owned-file
  `OPEN` was not run in this unprivileged fixture; mandatory `O_NOATIME` and
  refusal without fallback are checked by injecting `EPERM`. No guest, Windows,
  macOS, or G175 acceptance is claimed here.

## Stage 3 implementation notes

The [approved host rules](#host-authorization-and-effects) are implemented
on fixed local NTFS only, behind the same CLI opt-in. The read-only grant
still uses the M173 protocol. Mutations use pinned parent chains and
revalidate exact normalized raw spelling, volume, type and file ID; short
names can block create/rename but are not raw namespace bindings. Size,
write, flush, quota-aware capacity, basic attributes and explicit times
use the admitted volume or checked handles. Attribute-only updates use
`FileBasicInfo`; a time-only update does not introduce a DOS-visible data
flush failure. A successful explicit time on a Windows write-access token
still schedules a best-effort metadata flush. Both backends revalidate
live token identity and file eligibility before applying explicit times.
Namespace success is not a claim of crash durability.

Published Windows tokens own their checked parent's no-delete chain until
close or revoke. The native fixture measures the additional handles and
checks release at final close (also the wire operation used by `111Dh`),
revoke and both reset paths. The direct pin-lifetime check isolates the
chain from cached namespace identity handles: on NTFS, those independent
metadata handles to descendants can themselves prevent directory rename.
The fixture also checks replacement after lookup, DOS 5 for pending
names at the service, and definite errors stopping a wildcard deletion
batch at the failing entry without rolling back earlier deletions.

The native disposition preflight on fixed local NTFS found that a
competing data open blocked the exclusive DELETE open, but metadata-only
and synchronize-only opens did not. Classic disposition then left the
name pending until the other handle closed, with `STATUS_DELETE_PENDING`
on immediate `FILE_CREATE`. The native backend fixture reproduced that
pending state as a control and confirmed DOS 5 for create against it.
It also confirmed immediate reuse with Ex disposition while a competing
metadata-only handle was still open, for both a file and an empty
directory. A competing data handle, read-only file, nonempty directory and
no-delete-pinned directory all returned 5 without removing the entry.
The same fixture checks authoritative 8.3 create and rename collisions.
These are host fixture results, not G175 acceptance.

- **Guest results (maintainer-approved wording, 2026-12-01).** On
  corrected candidate `4a3f1074`, 24 headless Windows runs on VA and VA2
  with MS-DOS 4.0 VA yielded 22 complete passes and two partial results.
  On fixed local NTFS the writable repeat passed byte-exact COPY both ways
  (including a date-zero source), MD/RD, rename, read-only attributes, DEL
  and wildcard deletion, EDLIN edit/save/re-edit, DOS-created Japanese
  names, nonzero capacity and explicit timestamp persistence on commit and
  close. The focused read-only repeat checked directory names, zero free
  space, TYPE, exact copy-out, write denial, uninstall and profile/handle
  checks. Full frontend reset revoked the grant and allowed an uninstalled
  save; resident saves and loads were refused. Both VA warm-entry runs
  verified the save guard but did not return to DOS within the capture
  interval, so regrant was not checked there; VA2 verified the guard and
  regrant refusal. On final candidate `4aa47405`, a VA2 smoke repeated
  byte-exact COPY both ways, DEL and uninstall. In the maintainer's
  interactive G175 check on Windows (fixed local NTFS) with that
  candidate, VA and VA2 both passed every step of the G175 checklist,
  including return to DOS after reset with regrant refused. NTFS
  quota/full and the exhaustive read-only repeat remain untested.

## Stage 2b implementation notes

- **Accepted teardown rule: match `DOS_ABORT`.** `DOS/ABORT.ASM:54–132`
  closes the exiting PSP's JFNs, calls `Net_Abort` (`111Dh`), then scans
  the FCB cache and the ordinary SFTs. The ordinary scan clears any
  nonzero refcount matching the exiting PID and UID, local or remote.
  Keep M173's `PROC_ID`/`USER_ID` initialization; substituting a non-PSP
  PID would diverge from local DOS, SHARE and `CheckOwner`
  (`DOS/HANDLE.ASM:768–777`). If an inheriting child exits, a live opener's
  dirty reference stays usable and can commit later. If the opener exits,
  any remaining reference in another PSP's JFN table becomes stale once
  DOS clears the refcount; it does not extend the host token's lifetime.
  Before DOS's scan, `111Dh` performs final-close synchronization and
  teardown for each matching live ordinary writable-profile SFT without
  changing its fields. With explicit-time support disabled, wire `CLOSE`
  syncs the file and then consumes the token and all its locks, including
  when sync reports a definite error. There is no broadcast result. The
  resident fixture models the subsequent DOS scan; the Linux fixture checks
  actual token/lock release and the final sync.
- **Timestamp capability at the initial write-verb checkpoint.** At that
  checkpoint the TSR did not send `SET_TIME`.
  Successful writes clear both marks; a successful commit with no explicit
  DOS time pending marks the SFT clean. The explicit mark is not consumed
  by a data-only flush. No runtime `5701h` trace is established here.
- **Supported DOS profile (static).** MS-DOS 4.0 VA from `msdos4-va.3`
  or current `release/msdos-va` supplies the Japan NLS defaults in the
  `PC88VA` branch of `DOS/DOSMES.ASM`. M173's unchanged `check_install_nls`
  requires active and system CP932: `DOS/GETSET.ASM`'s `$GetSetCdPg`
  returns the active page in BX and the system page in DX. The older
  `msdos4-va.2` tag initializes the system page to CP437 and is refused
  by design, even if the active page is CP932.
- **Writable XA matches local DOS.** `DOS/HANDLE.ASM` (`$File_Times`)
  checks handle ownership before forwarding remote XA calls to `112Dh`.
  Local calls use `DOS/EXTATTR.ASM` (`GetSet_XA`): the set exits without
  examining the list, and both get subfunctions return an empty list or
  its size (2). For `CX=1`, `CMP` leaves carry clear on equality and the
  `insuff_space` error instructions are commented out, so DOS returns
  success without modifying the buffer or saved `CX`. HOSTDRV mirrors
  those results in a writable session, bounds-checks get outputs, and
  leaves the M173 read-only results unchanged. No XA is stored and no
  host request is made. COMMAND is unchanged: `Set_file_code_page`
  (`CMD/COMMAND/TCMD1B.ASM`) uses `5704h` after destination open;
  `COPYPR1.ASM` routes failure through `xa_set_error` to `COPERR`,
  which aborts the copy and removes the destination.
- **Checkpoint coverage.** The focused Release CTest set passed 22/22.
  The port-free `HDTEAR` and `HDREPLY` fixtures also executed successfully.
  This covers the post-broadcast SFT scan, ownership, searches, locks,
  zero-count write and commit, and writable reply validation. NASM build
  checks do not establish the complete DOS caller/action matrix, COMMAND
  and FCB behavior, or the reset and save/load flows with a live guest TSR.
  This was the initial write-verb checkpoint, not a stage 2b acceptance.

- **Linux explicit timestamps.** Writable QUERY advertises `0006h`. The
  TSR submits the packed SFT pair only on explicit `4000h`, on an owned
  ordinary SFT. `1120h` checks the live SFT identities before applying
  pending times, sends the token-zero flush, and chains the original DOS
  frame regardless of definite errors. Older cap `0002h` hosts still get
  data-only sync. Cap `0001h` is unchanged.
- **Review correction: time application is best effort.** Local DOS stores
  the packed pair without making close depend on its validity. COMMAND
  COPY calls `5701h` with the source time in `CMD/COMMAND/COPY.ASM`, then
  closes the destination (`DODCLOSE`); a close error reaches
  `xa_cleanup_err` and `DestDelete`. A zero date or host time/permission
  mismatch must not remove a successfully written destination. Linux
  therefore warns once and acknowledges failed time application; valid
  changes (including same-value sets) mark the checked fd dirty, with
  `UTIME_OMIT` for atime. The TSR consumes the marker on definite replies
  and proceeds to sync, even if a peer reports a time error. `111Dh`
  submits the marked pair and releases the token without editing the SFT.
- **Guest results (maintainer-approved wording, 2026-11-29).** On VA and
  VA2 in the Japanese MS-DOS 4.0 VA guest, stock COMMAND copied files both
  to and from writable HOSTDRV with byte-identical destinations. EDLIN
  edit/save/re-edit, reuse of a deleted name, DOS-created Japanese
  filenames, mixed wildcard deletion, and bounded-volume disk-full
  reporting passed. Explicit `5701h` timestamps persisted on Linux after
  DOS commit and final close; a write without `5701h` kept the
  host-generated mtime. After the best-effort timestamp correction, stock
  COPY kept a byte-identical destination for a source dated `0000h`, a
  normal COPY preserved the source time, and `3D00h`/`5701h`/`3Eh` updated
  mtime without changing the file bytes on both models. Earlier lifecycle
  checks showed warm firmware entry and a debugger-injected CPU shutdown
  request revoked live writable handles and retained the save guard on
  both models; VA2 also returned to DOS and refused regrant. VA post-entry
  guest regrant remains inconclusive. The read-only repeat passed the
  focused handle and injected FCB suites, directory and naming checks,
  live changes, profile and drive-exhaustion refusals, full reset and
  save/load guards on both models; the exhaustive M173 repeat and Windows
  write acceptance remain open.
