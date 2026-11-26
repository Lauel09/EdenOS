# libquarantine interface specification

Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: macOS 26.0 SDK `usr/lib/system/libquarantine.tbd` (current-version 196.0.1);
`dyld_info -exports/-imports` of the host `/usr/lib/system/libquarantine.dylib` (macOS 26.0
25A354, arm64e); Apple open-source callers: copyfile `copyfile.c`, libarchive
`archive_write_disk_posix.c`, WebKit `Source/WebCore/PAL/pal/spi/mac/QuarantineSPI.h`,
Security `libsecurity_translocate` and `libsecurity_codesigning/quarantine++.cpp` (in this
repo), swift-foundation `FileOperations.swift`; third-party public headers (darling
`src/quarantine/include/quarantine.h`, macports-legacy-support `src/quarantine.h`,
OSXPrivateSDK 10.10 sparse `quarantine.h`, nixpkgs copyfile package); host probes (small C
programs linked against the SDK stub, run on the host, results recorded below); lldb
observation of arguments at the `__mac_syscall` boundary; register-use reading for the
argument count of three functions with no public caller. Contains no Apple code.

Evidence key used in the tables: **C** = Apple open-source caller, **T** = third-party public
header, **P** = host probe (result recorded), **S** = syscall-boundary observation,
**R** = register use / argument count only, **K** = tbd/export listing.

## 1. Symbol naming

The tbd lists 49 quarantine names. All but three are exported with a leading underscore at
C level (Mach-O symbol `__qtn_x` = C identifier `_qtn_x`). Public headers map the documented
`qtn_*` spelling to the underscored identifier with `#define qtn_x _qtn_x` (C: WebKit,
copyfile). Three exports have no extra underscore: their C names are `qtn_proc_init_with_pid`,
`qtn_spawnattrs_get_tracking_data`, `qtn_spawnattrs_set_tracking_data`, and they need no macro.
The two `qtn_spawnattrs_*` names are exported for macOS targets only (not maccatalyst) (K).

The same tbd also exports `responsibility_*` functions; they are out of scope here.

Objects are opaque heap pointers: `typedef struct _qtn_file *qtn_file_t;`,
`typedef struct _qtn_proc *qtn_proc_t;` (C: WebKit). Struct tags are not part of the ABI.

## 2. Constants

### 2.1 Return/error convention
Functions returning `int` return 0 on success, a **positive errno value** on system errors
(not -1 + errno), or a **negative qtn code** below. copyfile treats a negative result as
"maps to ENOTSUP" and a positive one as an errno (C). `errno` is not a reliable channel: after
successful calls it may hold a stale value (P).

| Value | Name | `qtn_error()` string (P) | Name evidence |
|---|---|---|---|
| -1 | `QTN_NOT_QUARANTINED` | `Item not quarantined` | C (WebKit) |
| -2 | not publicly established | `Quarantine is unavailable` | P |
| -3 | not publicly established | `Failed to load a compatible version of libMatch` | P |

No other negative value yields a custom string (-4 .. -12 tested give `Unknown error: -N`) (P).

### 2.2 Flags (`uint32_t`, written as 4 lowercase hex digits)

| Value | Name | Evidence |
|---|---|---|
| 0x0001 | `QTN_FLAG_DOWNLOAD` | C (WebKit) |
| 0x0002 | `QTN_FLAG_SANDBOX` | C (WebKit) |
| 0x0004 | `QTN_FLAG_HARD` | C (WebKit) |
| 0x0040 | `QTN_FLAG_USER_APPROVED` | C (WebKit) |
| 0x0100 | `QTN_FLAG_DO_NOT_TRANSLOCATE` | name C (copyfile, Security, swift-foundation); value T (nixpkgs) only |
| ? | `QTN_FLAG_TRANSLOCATE` | name C (Security `SecTranslocateUtilities.cpp`); value not publicly established |
| 0x0008, 0x0010, 0x0020, 0x0080, 0x0200 | names not publicly established | accepted by setters (P) |

Valid-bit mask: `qtn_file_set_flags` and `qtn_proc_set_flags` accept exactly the bits in
0x03FF; any value with a bit outside 0x03FF returns 22 (EINVAL) and leaves the object
unchanged (P: every single bit 0..31 tested; 0xffffffff and 0x10000 rejected). 0 is accepted.
Real-world values seen on host files: 0x0081, 0x0086, 0x0087, 0x0281, 0x0381 (P).

Kernel-side observation: writing a record with flags 0x0041 or 0x0000 to a file from an
unsandboxed host process produced an on-disk value with 0x0200 also set (0x0241, 0x0281); a
process that applied flags 0x0003 to itself read back 0x0203; an unquarantined process reads
0x0200 from `qtn_proc_init_with_self` (P). The 0x0200 bit is added by the host kernel, not by
the library (S: the library passed 0x0041 across the syscall).

### 2.3 Data symbols and sizes

| Item | Fact | Evidence |
|---|---|---|
| `qtn_xattr_name` (`__qtn_xattr_name`) | a **NUL-terminated char array** (the symbol address holds the bytes), value `"com.apple.quarantine"`. Declare as `extern const char _qtn_xattr_name[];` — declaring it `const char *` (as OSXPrivateSDK/macports do) is wrong. | P |
| `qtn_label_name` (`__qtn_label_name`) | char array, value `"q"` (1 char + NUL) | P |
| `QTN_SERIALIZED_DATA_MAX` | 4096 (header macro; callers stack-allocate a buffer of this size for `qtn_file_to_data`/`qtn_proc_to_data`) | T (darling, macports, nixpkgs, OSXPrivateSDK agree); C (copyfile, libvproc use it) |
| identifier max length | 255 bytes; 256 or more returns 34 (ERANGE) (file and proc) | P |
| file metadata max | 64 bytes; 65+ returns 34 (ERANGE) | P |
| proc metadata / tracking data max | 64 bytes each; 65+ returns 34 (ERANGE) | P |
| proc path exclusion pattern | no limit up to 3000 bytes tested | P |
| largest file serialization | 1294 bytes (`q/` + 4 + `;` + 8 + `;` + 255x4 escaped + `;` + 64x4 escaped + NUL), well under 4096 | computed from P limits; 1038-byte case observed |

## 3. Text formats

### 3.1 Escaping ("mac-safe string")
Identifier, metadata and exclusion-pattern fields are escaped as `\xHH` (backslash, `x`, two
**lowercase** hex digits). Escaped bytes: 0x00 (metadata only; identifiers are C strings),
0x01-0x20, `"` 0x22, `$` 0x24, `,` 0x2c, `/` 0x2f, `:` 0x3a, `;` 0x3b, `[` 0x5b, `\` 0x5c,
`]` 0x5d, `{` 0x7b, `}` 0x7d, 0x7f-0xff. All other bytes are emitted literally (P, exhaustive
over 0..255 for file identifier, file metadata, proc identifier). Decoding accepts upper- or
lowercase hex (`\x3B` decodes to `;`) and accepts unescaped bytes such as a raw space (P).
Malformed escapes (`\xzz`) are not rejected (P); behavior otherwise unspecified.

### 3.2 On-disk xattr `com.apple.quarantine` (file)
`FFFF;TTTTTTTT;IDENTIFIER;METADATA` with no trailing NUL in the stored value (P: getxattr length
equals the text length).

| Field | Format |
|---|---|
| FFFF | flags, exactly 4 hex digits on output (lowercase) |
| TTTTTTTT | timestamp, seconds since 1970, exactly 8 lowercase hex digits on output (low 32 bits) |
| IDENTIFIER | escaped agent identifier (e.g. `Safari`, `Firefox`, `Microsoft Word`); may be empty |
| METADATA | escaped opaque bytes; in practice an uppercase UUID string; may be empty |

Writers always emit all four fields, so an empty identifier and metadata produce
`0081;6a05cd79;;` (P). Host examples: `0281;691ac3b1;Brave;FFBEE7A4-B78E-49BF-AD4F-3D77F9E95A5B`,
`0381;6af48f4a;;152BB76C-900D-44A4-B671-0867815C06D0`, `0086;6a056032;Microsoft Word;` (P).

Reading (P, values placed with `xattr -w`, then `qtn_file_init_with_path`):
- valid 4-field value: parsed; flags/timestamp/identifier/metadata as written.
- `FFFF;TTTTTTTT;ID;` (empty 4th field): accepted, empty metadata. In serialized form a 3-field
  value without the trailing `;` (`q/0081;6a05cd79;Firefox`) is rejected with 22 (P).
- unparsable value (`garbage`, or a value carrying the `q/` prefix): returns 22 (EINVAL).
- 2-field value `0081;6a05cd79`: returns 0 with flags 0x81, timestamp 0x6a05cd79, identifier
  `q/0081`, metadata `6a05cd79` (host quirk, reproducible).

### 3.3 Serialized file data (`qtn_file_to_data` / `qtn_file_init_with_data`)
`q/` + the xattr text of 3.2 + one NUL byte. The reported length **includes** the NUL
(fresh object: `q/0000;00000000;;` + NUL, length 18) (P). This is also the form exchanged
with the kernel (S).

`qtn_file_init_with_data(qf, data, len)` (P):
- requires the `q/` prefix; plain xattr text (no prefix), an `x/` prefix, empty input,
  `q/0081` alone return 22 (EINVAL).
- accepts `len` with or without the trailing NUL; bytes after an embedded NUL are ignored.
- flags field: 1-4 hex digits accepted (`q/81;1;A;B` gives flags 0x81, ts 1); 5+ digits
  rejected (EINVAL); flag values with a bit outside 0x03FF rejected (EINVAL) (`0400`, `abcd`);
  upper- and lowercase hex accepted in both flags and timestamp (`000A`, `03ff`, `6A05CD79`).
- timestamp field with more than 8 digits: first 8 digits used, then a quirky field shift
  (observed, `q/0081;16a05cd79;A;B` gives ts 0x16a05cd7, identifier `q/0081`).
- a 5th `;`-separated field is folded into metadata (`A;B;C` -> metadata `B;C`).
- total input longer than 81 bytes with 64-byte metadata returns 34 (ERANGE) (metadata limit).
- on failure the object is left reset (flags 0x0001, timestamp 0, identifier empty).

### 3.4 Serialized process data (`qtn_proc_to_data` / `qtn_proc_init_with_data`)
`q/FFFF;IDENTIFIER;PATTERN` + NUL; length includes the NUL. Fresh object: `q/0000;;` + NUL
(length 9). PATTERN is the escaped path-exclusion pattern (empty if unset). Metadata and
tracking data are **not** serialized (P).

`qtn_proc_init_with_data(qp, data, len)` (P): `len` must **exclude** the trailing NUL; passing
the NUL-inclusive length from `qtn_proc_to_data` aborts the calling process with an assertion
failure on the host. Requires `q/` and at least `q/FFFF;ID;` (two `;`); otherwise 22 (EINVAL).
Extra `;` after the identifier are part of the pattern (`q/0003;a;b;c` -> pattern `b;c`).
An empty pattern field yields `qtn_proc_get_path_exclusion_pattern` == NULL.

## 4. Functions

`qf` = `qtn_file_t`, `qp` = `qtn_proc_t`. Public name shown; export is `_name` unless noted.

### 4.1 File objects

| Function | Behavior / return | Evidence |
|---|---|---|
| `qtn_file_t qtn_file_alloc(void)` | new object; flags 0, timestamp 0, identifier `""` (non-NULL), metadata size 0 | C, P |
| `void qtn_file_free(qtn_file_t qf)` | releases | C |
| `qtn_file_t qtn_file_clone(qtn_file_t qf)` | new independent copy | C (libarchive, copyfile), P |
| `void qtn_file_init(qtn_file_t qf)` | resets: flags 0x0001, timestamp 0, identifier and metadata empty; no return value (x0 garbage) | P, R |
| `int qtn_file_init_with_path(qtn_file_t qf, const char *path)` | 0 and loads the record; `QTN_NOT_QUARANTINED` (-1) when no xattr; positive errno (2 ENOENT, etc.); 22 for unparsable xattr. Follows symlinks (C: copyfile uses the fd variant when it must not follow) | C, P |
| `int qtn_file_init_with_fd(qtn_file_t qf, int fd)` | as above on an open fd; 9 (EBADF) for a bad fd | C, P |
| `int qtn_file_init_with_data(qtn_file_t qf, const void *data, size_t len)` | see 3.3 | C, P |
| `int qtn_file_init_with_mount_point(qtn_file_t qf, const char *path)` | loads the quarantine record of a mounted volume; -1 for `/` (not quarantined), 2 for a nonexistent path | C (Security translocate passes `f_mntonname`), P |
| `int qtn_file_init_with_disk_image_backing_store(qtn_file_t qf, const char *path)` | two arguments; path of a mounted disk image's backing store; positive errno on failure (2 ENOENT for a nonexistent path) | R, P |
| `int qtn_file_to_data(qtn_file_t qf, void *buf, size_t *len)` | `*len` in = buffer size, out = bytes written incl. NUL; if too small returns 34 (ERANGE) and sets `*len` to the required size | C, P |
| `int qtn_file_apply_to_path(qtn_file_t qf, const char *path)` | writes the record to the file's `com.apple.quarantine`; 0 or positive errno (2 for missing path). If the object's timestamp is 0, the current time is written | C, P, S |
| `int qtn_file_apply_to_fd(qtn_file_t qf, int fd)` | same on fd; 9 for bad fd | C, P |
| `int qtn_file_apply_to_mount_point(qtn_file_t qf, const char *path)` | applies to a mounted volume; 1 (EPERM) for `/` as non-root | C (Security), P |
| `uint32_t qtn_file_get_flags(qtn_file_t qf)` | flags | C, P |
| `int qtn_file_set_flags(qtn_file_t qf, uint32_t flags)` | 0, or 22 if any bit outside 0x03FF | C, P |
| `const char *qtn_file_get_identifier(qtn_file_t qf)` | the 3rd xattr field (agent name); `""` when empty, pointer owned by the object | P |
| `int qtn_file_set_identifier(qtn_file_t qf, const char *id)` | copies; 0, or 34 if strlen > 255 | P |
| `time_t qtn_file_get_timestamp(qtn_file_t qf)` | full 64-bit value as last set (sign-extended: set -1 reads back -1); parsed values are 0..0xffffffff | P |
| `void qtn_file_set_timestamp(qtn_file_t qf, time_t t)` | no return value; serialization writes the low 32 bits | P, T (darling) |
| `const void *qtn_file_get_metadata(qtn_file_t qf)` | pointer to metadata bytes (non-NULL even when size 0), owned by the object | P |
| `size_t qtn_file_get_metadata_size(qtn_file_t qf)` | byte count (36 for a UUID string) | P |
| `int qtn_file_set_metadata(qtn_file_t qf, const void *data, size_t len)` | copies; 0, or 34 if len > 64 | P |

### 4.2 Process objects

| Function | Behavior / return | Evidence |
|---|---|---|
| `qtn_proc_t qtn_proc_alloc(void)` | flags 0, identifier `""`, metadata/tracking sizes 0 (pointers non-NULL), pattern NULL | C (WebKit), P |
| `void qtn_proc_free(qtn_proc_t qp)` | releases | C |
| `qtn_proc_t qtn_proc_clone(qtn_proc_t qp)` | copy (serializes identically) | P |
| `void qtn_proc_init(qtn_proc_t qp)` | resets the object; no return value | C (WebKit declares void), P |
| `int qtn_proc_init_with_self(qtn_proc_t qp)` | loads the calling process's state from the kernel; 0 (host: also for an unquarantined process, flags 0x0200) | C (WebKit), P |
| `int qtn_proc_init_with_pid(qtn_proc_t qp, pid_t pid)` | export `_qtn_proc_init_with_pid` (no extra underscore); returned 1 (EPERM) for pid 1, own pid and a nonexistent pid as an unprivileged host process | K, P |
| `int qtn_proc_init_with_data(qtn_proc_t qp, const void *data, size_t len)` | see 3.4 | T, P |
| `int qtn_proc_to_data(qtn_proc_t qp, void *buf, size_t *len)` | as `qtn_file_to_data`, format 3.4 | T (libvproc caller), P |
| `int qtn_proc_apply_to_self(qtn_proc_t qp)` | 0 on host; the process is then quarantined with the given flags (read back with 0x0200 added) | C (WebKit, syslogd), P |
| `int qtn_proc_apply_to_pid(qtn_proc_t qp, pid_t pid)` | 22 (EINVAL) for own pid on host as unprivileged | P |
| `uint32_t qtn_proc_get_flags(qtn_proc_t qp)` | flags | P |
| `int qtn_proc_set_flags(qtn_proc_t qp, uint32_t flags)` | 0, or 22 if any bit outside 0x03FF | C, P |
| `const char *qtn_proc_get_identifier(qtn_proc_t qp)` | `""` when unset | P |
| `int qtn_proc_set_identifier(qtn_proc_t qp, const char *id)` | 0, or 34 if strlen > 255 (old third-party headers declaring `void` are wrong) | P |
| `const void *qtn_proc_get_metadata(qtn_proc_t qp)` / `size_t qtn_proc_get_metadata_size(qtn_proc_t qp)` | pointer / size | P |
| `int qtn_proc_set_metadata(qtn_proc_t qp, const void *data, size_t len)` | 0, or 34 if len > 64 | P |
| `const void *qtn_proc_get_tracking_data(qtn_proc_t qp)` / `size_t qtn_proc_get_tracking_size(qtn_proc_t qp)` | pointer / size | P |
| `int qtn_proc_set_tracking_data(qtn_proc_t qp, const void *data, size_t len)` | 0, or 34 if len > 64 | T, P |
| `const char *qtn_proc_get_path_exclusion_pattern(qtn_proc_t qp)` | NULL when unset | P |
| `int qtn_proc_set_path_exclusion_pattern(qtn_proc_t qp, const char *pattern)` | copies; 0. Pattern matching uses the dynamically loaded libMatch (error -3 when it cannot be loaded) | P, K (imports dlopen) |

### 4.3 Other

| Function | Behavior / return | Evidence |
|---|---|---|
| `const char *qtn_error(int code)` | strings of 2.1 for -1..-3; for other values the `strerror()` text (`0` -> `Undefined error: 0`, `2` -> `No such file or directory`, `-4` -> `Unknown error: -4`) | C (copyfile prints it with %s), P |
| `int qtn_spawnattrs_set_tracking_data(posix_spawnattr_t *attr, const void *data, uint32_t len)` | stores tracking data into the spawn attributes as MAC policy info for policy `"Quarantine"` (24-byte policy-info blob); 0 on success | R, P, K (imports `posix_spawnattr_setmacpolicyinfo_np`) |
| `int qtn_spawnattrs_get_tracking_data(posix_spawnattr_t *attr, void **data, uint32_t *len)` | returns what was set (pointer and length); 3 (ESRCH) when no Quarantine policy info is set; 22 if the stored blob size is not 24; either out pointer may be NULL | R, P |

## 5. Kernel interface (host only; informative)

The host library does **not** call getxattr/setxattr (they are absent from its imports, K).
All file and process state crosses the kernel boundary through `__mac_syscall("Quarantine",
call, arg)` (S). Observed call numbers: 80 get info by path, 81 set info by path, 82 get by fd,
83 set by fd, 84 process self, 88 get by mount point. For set calls `arg` points to
`{ path-or-fd (8-byte slot), size_t len, const char *buf }` with `buf` in the `q/` serialized
form of 3.3 (NUL included in `len`); for get calls the second slot is a `size_t *` in/out length.
The kernel stores the xattr value without the `q/` prefix and NUL, and returns it to the
library with the prefix. ravynOS has no Quarantine policy module; an implementation may instead
read/write the `com.apple.quarantine` xattr directly, provided the on-disk value matches 3.2.

## 6. C4's declarations vs spec (mismatches only)

File compared: `wt/C4/ravynos/Libraries/Libsystem/libquarantine/quarantine.h`.

| # | C4 | Spec |
|---|---|---|
| 1 | Declares 15 of the 49 exports | Missing names used by Apple code already in tree / to be built: `qtn_file_clone`, `qtn_file_init_with_fd`, `qtn_file_apply_to_fd`, `qtn_file_init_with_data`, `qtn_file_to_data`, `qtn_error`, `qtn_xattr_name` (copyfile, libarchive, Security); `qtn_file_init_with_mount_point`, `qtn_file_apply_to_mount_point` (Security translocate); `qtn_proc_init`, `qtn_proc_init_with_self` (WebKit); `qtn_proc_to_data`, `qtn_proc_init_with_data` (libvproc); plus timestamp/metadata/tracking/pattern/clone/pid/spawnattrs functions (section 4) |
| 2 | `QTN_SERIALIZED_DATA_MAX` absent | 4096; copyfile and libvproc size stack buffers with it |
| 3 | Flags: only DOWNLOAD/SANDBOX/HARD/USER_APPROVED | Add `QTN_FLAG_DO_NOT_TRANSLOCATE` (0x0100, third-party value) and `QTN_FLAG_TRANSLOCATE` (value open); setters must reject bits outside 0x03FF with 22 |
| 4 | `enum qtn_error_code` has only -1 | -2 (`Quarantine is unavailable`) and -3 (`libMatch` load failure) also exist; positive return values are errno codes, not -1/errno |
| 5 | Header comment: "the xattr's hexadecimal flags and identifier" | identifier is the 3rd field (agent name, escaped text), not hex; the 4th field (UUID) is metadata. Timestamp is 8 hex digits |
| 6 | `qtn_proc_apply_to_self` documented to fail with ENOTSUP | Host returns 0. If ravyn cannot quarantine processes, returning the negative code -2 ("Quarantine is unavailable") is the library's own unavailability code; ENOTSUP (45) is not a value the host produces. Decision for the implementer |
| 7 | Implementation note: "implemented against the kernel's xattr syscalls, as on the host" | Host uses `__mac_syscall("Quarantine", 80..88)`, not xattr syscalls (section 5). Direct xattr use is acceptable for ravyn only if the stored text matches 3.2 (no `q/`, no NUL, 4 fields) |
| 8 | `qtn_xattr_name` not declared | must be `extern const char _qtn_xattr_name[]` (array data symbol), not a pointer variable and not a function |

## 7. s9: remaining flag bits (facts and limits)

Clean-room supplement: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources tried, in order: macOS 26.0 SDK headers (no public quarantine flag header); Apple
WebKit open source `QuarantineSPI.h` (only 0x0001/0x0002/0x0004/0x0040); Apple Security open
source `SecTranslocateUtilities.cpp` (uses the names `QTN_FLAG_TRANSLOCATE` and
`QTN_FLAG_DO_NOT_TRANSLOCATE` but declares no values); third-party headers (Darling
`quarantine.h` gives conflicting values 0x02/0x04; macports/OSXPrivateSDK disagree with
WebKit); host probes from §2; and REA Ghidra 12.2 analysis of the libquarantine dylib extracted
from the dyld shared cache (SHA-256 58b4dc07a0e303208ab8b27daa1903b12c559a83c0480a33e89cbd491f6cc02a).
Contains no Apple code.

| Item | What is a fact | Evidence |
|---|---|---|
| Bits 0x0008, 0x0010, 0x0020, 0x0080, 0x0200 | Accepted by both setters as part of the exact valid mask 0x03FF; each single bit outside that mask is rejected with 22 (EINVAL). REA shows the setters compare against the single constant 0x03FF and contain no per-bit constants or flag-name strings. No meaning can be attributed to any individual bit from the library. | P, R |
| `QTN_FLAG_TRANSLOCATE` | The **name** occurs in Apple open source (Security `SecTranslocateUtilities.cpp`, where it is tested together with `QTN_FLAG_DO_NOT_TRANSLOCATE`), but no Apple source or SDK declaration of its **value** was found. Third-party values (0x0002 in Darling; 0x0080 in a third-party re-declaration reported by quarantineparser.com) conflict with each other and with Apple's WebKit header. Its value is therefore **not established** and should not be asserted in an implementation. | C, T, R |
| 0x0200 | Added to file and process records by the host kernel, not by the library: the library passed 0x0041/0x0003 across `__mac_syscall` and the stored/read-back value contained 0x0200 (already recorded in §2.2). | P, S |

Conclusion: no additional flag-bit names or values are published here. A clean-room
implementation should preserve the valid-bit mask 0x03FF and the kernel-added 0x0200 bit, and
treat all other bit meanings as unknown (see §2.2).
