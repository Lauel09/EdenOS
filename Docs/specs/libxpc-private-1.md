# Private XPC / os_log SPI signatures (sprint 10)

Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: macOS 26.0 (25A354) SDK `usr/include/xpc/xpc.h`, `usr/include/xpc/activity.h`
and `usr/include/os/activity.h` (public declarations); SDK `.tbd` files (symbol
names only); the in-tree Apple OSS libxpc/libsystem_trace sources (no private
declarations found); `dyld_info -exports/-imports -all_dyld_cache` and per-image
export lists; host `dlsym` probes `re/probes/D0-xpc1.c` … `D0-xpc4.c`; REA Ghidra
12.2 analysis of the extracted host dylibs
`libxpc.dylib` (SHA-256 `d3faeb0100171467522912b01f4eb278023fd50616f11ad45233c95762ecfdae`)
and `libsystem_trace.dylib` (SHA-256
`33ff97600be143e25d9ef628ffc39c1360d3b9c9a0acfed68eeb370c3cc50025`).
Contains no Apple code, assembly or decompiler text.

Evidence: **H** = SDK/public header, **E** = export/import listing, **P** = host
probe, **R** = REA signature/register observation.

## 1. `xpc_coalition_copy_info`

- Exported by `/usr/lib/system/libxpc.dylib` at offset `0x1A394`; also reachable
  through `/usr/lib/libSystem.B.dylib` (**E, P**).
- Signature: **one** 64-bit integer argument (coalition ID) and an 8-byte
  pointer return. REA recovered one parameter in `x0` (width 8) and a pointer
  return in `x0` (**R**). The host probe passed a second register as an
  out-buffer; it was never written (**P**).
- Host results on this machine (**P**, each a separate check):

| Argument | Return |
|---|---|
| 0 | non-NULL pointer; `xpc_get_type` equals `XPC_TYPE_NULL`, and `xpc_copy_description` prints `<null: 0x…>: null-object` |
| 1, 2, -1, host PID | NULL pointer |
| 0 with a second-register out-buffer | same non-NULL pointer; buffer unchanged |

- Dictionary lookups on the object returned for 0 (`cid`, `leader_pid`,
  `bundle_id`, `name`, `resource_usage_blob`) all returned NULL (**P**).
- `errno` was 0 after every successful call shape (**P**).
- `INFO_NEEDED: return value for a genuinely valid non-zero coalition ID and ownership of that returned object (sources tried: SDK xpc headers, in-tree Apple OSS callers, all dyld-cache imports — only PowerLog imports this SPI and uses ID 0 paths; host probes for IDs 1, 2, -1 and PID all returned NULL).`

## 2. `_os_log_preferences_copy_cache`

- The C symbol name **includes** a leading underscore: `dlsym(handle,
  "os_log_preferences_copy_cache")` fails, while `dlsym(handle,
  "_os_log_preferences_copy_cache")` succeeds. It is exported by
  `/usr/lib/system/libsystem_trace.dylib` at offset `0x18750`, reachable through
  libSystem (**E, P**).
- Signature: **one** argument, `size_t *out_length`, and a pointer return
  (`void *`, 8 bytes). REA recovered exactly one parameter in `x0` typed
  `size_t *` and a pointer return (**R**).
- The argument must be a writable pointer: calling with no arguments, NULL, or
  a small integer (1…16) caused SIGSEGV; passing the address of an 8-byte
  variable succeeded (**P**).
- On success the function writes the byte length of the returned buffer through
  the argument. Observed length: **72864** on three separate processes; the
  returned pointer differed between processes (ASLR) (**P**).
- The returned memory was readable; first 16 bytes were
  `06 00 00 00 4c 00 00 00 16 00 00 00 a8 75 9c 0c`, with the ASCII text
  `com.appl…` beginning at offset `0x10` (**P**).
- `errno` was observed as 2 (ENOENT) on calls that nevertheless returned a
  non-NULL buffer and a length, so `errno` is **not** a success indicator for
  this SPI (**P**).
- `INFO_NEEDED: format of the returned buffer and whether the caller owns/releases it (sources tried: SDK os/log headers, in-tree Apple OSS libsystem_trace (only _os_log_preferences_refresh is present), host probes — only size and first bytes were established).`

## 3. `xpc_activity_current` — symbol does not exist on this host

No symbol named `xpc_activity_current` or `_xpc_activity_current` is exported or
imported by **any** image in the host dyld shared cache, and the extracted
`libxpc.dylib` symbol table has no such name (**E**). The related public SDK
symbol is a **data** object, not a function: `os/activity.h` declares
`struct os_activity_s _os_activity_current;` and defines
`OS_ACTIVITY_CURRENT` as that object cast to `os_activity_t` (**H**). In
`libsystem_trace.dylib` it is a global symbol of size 0 at address
`0x1edb43cc0` (data, not code) (**E, R**). There is therefore no argument count
or return value to specify for it.

Host facts for the public object (**P**):

- `dlsym(RTLD_DEFAULT, "_os_activity_current")` yields its address
  (e.g. `0x1f0eefcc0`).
- With no activity in scope, `os_activity_get_identifier(OS_ACTIVITY_CURRENT,
  &parent)` returns 0 and sets `parent` to 0.
- `os_activity_create("D0-probe", OS_ACTIVITY_CURRENT, 0)` returned a non-NULL
  activity whose identifier was `9223372036855626784`; inside
  `os_activity_apply(a, …)`, `os_activity_get_identifier(OS_ACTIVITY_CURRENT,
  NULL)` returned the same identifier, and 0 again after the block.

`INFO_NEEDED: which distinct symbol D7 intended by `_xpc_activity_current` (sources tried: SDK headers, all dyld-cache export/import lists, extracted libxpc symbol table, host dlsym — no such symbol exists on macOS 26.0 25A354).`

## 4. REA notes

REA low-confidence types were cross-checked against host probes and agree where
they can: one 64-bit parameter and pointer return for `xpc_coalition_copy_info`;
one `size_t *` parameter and pointer return for
`_os_log_preferences_copy_cache`. No disagreement was found for these two
functions. REA identified `_os_activity_current` as a data symbol, consistent
with the SDK header.
