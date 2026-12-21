# EdenOS System Observability Architecture: Unified Logging (`os_log`/`logd`), Crash Reporting & Symbolication (`ReportCrash`/`CoreSymbolication`), and Kernel Tracing & Telemetry (`kdebug`/`powermetrics`)

- **Document ID:** Research #20 (`P8-OBS`)
- **Status:** Architecture Specification (Research-Only)
- **Target Architectures:** `arm64` (`qemu_virt`, Apple Silicon-class ABI) and `amd64` (`x86_64`)
- **Policy Alignment:** Upstream-First, Zero GPL/AGPL, EdenOS FREEDOM Policy (Owner-Controlled Diagnostics, Zero SIP/Redaction/Entitlement Lockouts)

---

## 1. Executive Summary & Current EdenOS Gap Audit (`file:line` Inventory)

EdenOS already possesses substantial foundational plumbing for macOS-compatible observability: XNU's full corpse-generation subsystem (`corpse.c`, `kern_cdata.c`, `exception.c`), XNU's complete per-CPU `kdebug` ring and `proc_info` telemetry syscalls, a working Denim-based `CoreServices/logd`, an Objective-C-compatible `libsystem_trace`, a minimal `ReportCrash` daemon, and in-tree copies of **LLVM (`swift-6.0-RELEASE`, `Apache-2.0 WITH LLVM-exception`)**, **`libsqlite3`**, **`libzstd`**, and **`libarchive`**.

However, five structural gaps prevent unmodified macOS binaries, developer workflows, `Console.app`, and `Pulse.app` from achieving macOS-grade observability:
1. **Split-brain & lossy logging:** `libsystem_trace` formats synchronously on caller threads (invoking `objc_getClassList()` on every `%@`), silently drops UDP/dgram messages under load, discards `os_signpost_type_t` (begin/end/event), and competes with `syslogd` over exclusive `/dev/klog` (`EBUSY` race) while `syslog(3)` bypasses `logd` entirely. `OSLog.framework` and `/usr/bin/log` do not exist.
2. **Legacy, unsymbolicated single-thread crash dumps:** `CoreServices/ReportCrash/ReportCrash.c` captures only the crashing thread, walks raw frame pointers without `arm64` PAC stripping or DWARF/`__unwind_info` unwinding, caps loaded images at 96, ignores `__DATA,__crash_info`, and emits legacy `.crash` text without symbol names instead of macOS `.ips` JSON v2.
3. **Missing `CoreSymbolication.framework`:** Neither `PrivateFrameworks/CoreSymbolication` nor any shared Mach-O/DWARF symbolicator exists, blocking `ReportCrash`, `spindump`, Swift runtime backtraces, Electron/V8, and `P8-DEV-3`'s `atos`/`sample`.
4. **Incomplete `KDEBUG` kernel configuration & missing tracing CLIs:** `Kernel/xnu/config/MASTER.arm64.qemu_virt` only enables limited `IST_KDEBUG` and `MASTER.x86_64` omits `KDEBUG` altogether; `PrivateFrameworks/ktrace` is a header-only stub; and `/usr/bin/{fs_usage,sc_usage,latency,spindump,powermetrics,sysdiagnose}` are absent.
5. **No shared telemetry library for `Pulse.app` and `powermetrics`:** Process resource usage (`proc_pid_rusage`), Mach VM/CPU counters, and IOKit disk/thermal/GPU metrics have no shared C abstraction.

### 1.1 Grounded `file:line` Codebase Audit

| Subsystem | Inspected Path (`file:line`) | Current State in EdenOS | Concrete Gaps |
| :--- | :--- | :--- | :--- |
| **`libsystem_trace` (Core)** | `Libraries/Libsystem/libsystem_trace/log_internal.h:50-61`<br>`Libraries/Libsystem/libsystem_trace/log.c:95-145,262-315,350-496,526-608,663-704,790-954`<br>`Libraries/Libsystem/libsystem_trace/init.c:58` | ObjC-compatible `struct os_log_s` (`OS_os_log` isa), mutex-interned `os_log_create`, synchronous binary format expansion `_libtrace_expand` into 4 KiB stack buffer, `os_log_backtrace_create_from_current` with `LC_UUID` via `dladdr`. | `log_is_objc_object()` (`log.c:280-315`) calls `objc_getClassList()` on every `%@`; `<private>` controlled only by `OS_ACTIVITY_DT_MODE` (`log.c:262-270`); `log_emit_va()` rewrites `%@` to `%p` (`log.c:588-608`); `_os_log_pack_init` has empty body (`log.c:663-678`); `_os_trace_encode_and_send` never transmits (`log.c:690-704`); `os_log_preferences_*` & `os_state_add_handler` are `EDEN_UNIMPL_LOG` stubs (`log.c:790-845`); debug `printf` in `init.c:58`. |
| **`libsystem_trace` (Client/Signpost/Activity)** | `Libraries/Libsystem/libsystem_trace/logd_client.c:22-237`<br>`Libraries/Libsystem/libsystem_trace/signpost.c:60-182`<br>`Libraries/Libsystem/libsystem_trace/os_activity.c:1-162`<br>`Libraries/Libsystem/libsystem_trace/trace_stubs.c:1-340` | Encodes ELOG v1 (80 B header + UTF-8 + CRC32) over `AF_UNIX` `SOCK_DGRAM` `/var/run/logd.sock` with `MSG_DONTWAIT`; hooks `_NSSetLogCStringFunction` for `NSLog`; TLS `os_activity` stack. | Silent drops on `EAGAIN`/`ENOBUFS` (no batching, no drop counter); `signpost_emit` (`signpost.c:89-101`) discards `os_signpost_type_t` (`(void)type;`) and `os_signpost_interval_begin`/`end`/`event_emit` (`:155-182`) are no-ops; `_os_activity_set_breadcrumb`/`label_useraction` (`os_activity.c:152-162`) are no-ops and activity metadata never reaches `logd`. |
| **`logd` Daemon** | `CoreServices/logd/src/engine.den:7-8,126-144`<br>`CoreServices/logd/elog/src/codec.den:1-290`<br>`CoreServices/logd/elog/src/journal.den:8-10,198-206`<br>`CoreServices/logd/c/os_kqueue.c:24-298` | Strict Denim core + C `kqueue` loop on `/var/run/logd.sock` (256 KiB rcvbuf), `/var/run/logd.stream.sock` (`RING`/`STAT`/`STRM`, max 32 clients), and `/dev/klog` (`proc_kmsgbuf` fallback `:166-196`). Persists to `/var/db/diagnostics/boot-<id>-<seg>.elog`. | Tiny ring (`2048` records / `2 MiB`, `O(N)` half-drop compaction); `journal.den:198-206` opens/writes/closes segment file on *every record*; uncompressed 64 MiB cap, no index, no predicate query; `os_kqueue.c:102-116` uses blocking `usleep(1000)` retry on stream sockets (slow reader stalls daemon). |
| **`syslogd` & `syslog(3)`** | `BSD/usr.sbin/syslogd/com.apple.syslogd.plist`<br>`BSD/usr.sbin/syslogd/klog_in.c:96`<br>`Libraries/Libsystem/libsystem_c/gen/oldsyslog.c:284`<br>`Libraries/Libsystem/libsystem_platform/simple/asl.c:54` | `syslogd` listens on `/var/run/syslog` (`_PATH_LOG`) and `com.apple.system.logger` (`ASL_DISABLE=1`); opens `/dev/klog`. | **Split-brain & race:** `klog_in.c:96` collides with `logd/c/os_kqueue.c:241` on exclusive `/dev/klog` (`EBUSY`); `syslog(3)` messages to `_PATH_LOG` never enter `logd`. |
| **`OSLog.framework` & `/usr/bin/log`** | `Frameworks/` (49 entries)<br>`BSD/usr.bin/` | **Missing.** | Neither `Frameworks/OSLog/` nor `BSD/usr.bin/log` exists. |
| **`ReportCrash` & `CrashReporterClient`** | `CoreServices/ReportCrash/ReportCrash.c:168-492`<br>`CoreServices/ReportCrash/com.apple.ReportCrash.plist`<br>`BSD/include/CrashReporterClient.h:31-42` | Registers `HOST_EXC_PORTS` `EXC_MASK_CORPSE_NOTIFY` (`:436-438`), handles MIG `2405` (`:462-482`), maps `kcdata` (`task_map_corpse_info_64`, 5 keys), reads up to 96 dyld images (`:213-257`), writes `.crash` to `/Library/Logs/DiagnosticReports/`. | Single crashing thread only (no `task_threads`); raw FP/RBP walk (`max 32`) with **no `arm64` PAC strip** and **no DWARF/`__unwind_info`**; no `LC_UUID` or `__DATA,__crash_info` read; no symbolication (64 MiB heuristic `:267`); no `.ips` JSON v2; no per-user `~/Library/Logs/DiagnosticReports/`. |
| **XNU Corpses & Exceptions** | `Kernel/xnu/osfmk/corpses/corpse.c:1-600`<br>`Kernel/xnu/osfmk/kern/exception.c:233-520`<br>`Kernel/xnu/osfmk/kern/kern_cdata.c:1-380`<br>`Kernel/xnu/bsd/kern/kern_exit.c:160-506,989-1105` | **Complete upstream XNU implementation:** thread→task→host exception triage (`exception.c:233-520`), `task_mark_corpse` + `populate_corpse_crashinfo` (`kern_exit.c:1039-1105`), `task_generate_corpse`, `task_map_corpse_info_64`, `kcdata` serialization. | No major kernel gaps for corpse delivery; verify `TOTAL_CORPSES_ALLOWED` and `CORPSEINFO_ALLOCATION_SIZE` under multi-process stress on both `arm64` and `amd64`. |
| **`CoreSymbolication` & In-Tree LLVM** | `PrivateFrameworks/` (5 entries)<br>`Developer/Default.xctoolchain/llvm/` | `CoreSymbolication` **missing**. In-tree LLVM (`swift-6.0-RELEASE`) already ships `llvm/lib/DebugInfo/{DWARF,Symbolize,GSYM}`, `llvm/lib/Object`, `libunwind`, `libcxxabi`. | Need `PrivateFrameworks/CoreSymbolication.framework` C ABI wrapping Mach-O fast path + in-tree LLVM `DebugInfoDWARF`/`Symbolize`/`Object`. |
| **XNU `kdebug` & `ktrace`** | `Kernel/xnu/bsd/kern/kdebug.c:1726-2046,3478-3765`<br>`Kernel/xnu/bsd/sys/kdebug.h:1-520`<br>`Kernel/xnu/bsd/kern/kern_ktrace.c:236-308`<br>`Kernel/xnu/config/MASTER:625-627`<br>`Kernel/xnu/config/MASTER.arm64.qemu_virt:55-58`<br>`Kernel/xnu/config/MASTER.x86_64:44-47`<br>`PrivateFrameworks/ktrace/ktrace/session.h` | Full `kdebug` per-CPU storage, 8 KiB `kdbg_typefilter` shared page, `kdbg_control()` sysctls, and `ktrace_configure()` (root check only, no SIP lockout!). | `MASTER.arm64.qemu_virt:56` only enables `ist_kdebug` (limited); `MASTER.x86_64:44-47` omits `kdebug` completely; `PrivateFrameworks/ktrace` is a guessed header-only stub; `/usr/share/misc/trace.codes` and `fs_usage`/`sc_usage`/`latency`/`powermetrics`/`spindump`/`sysdiagnose` are missing from `BSD/usr.bin/`. |
| **XNU `proc_info` Telemetry** | `Kernel/xnu/bsd/kern/proc_info.c:286,1600-1612,3302` | `proc_pid_rusage()`, `PROC_PIDTASKINFO`, `PROC_PIDTASKALLINFO`, `PROC_PIDLISTTHREADS`, `PROC_PIDREGIONINFO`, `PROC_KERNMSGBUF` all implemented in-tree. | Missing shared userspace C telemetry library (`libedentelemetry`) unifying `proc_pid_rusage`, Mach `host_statistics64`, and IOKit counters for `powermetrics` and `Pulse.app`. |

### 1.2 Integration Seams with Existing Phase 8 Architecture Docs

To prevent duplicate engineering or conflicting file ownership, `P8-OBS` strictly respects boundaries already established in `Docs/fleet/ROADMAP.md` and peer research memos:

- **`P8-DEV-3` (`Docs/research/developer-toolchain-sdk-swift-homebrew-architecture.md:263`):** Owns `lldb`+`debugserver`, `dtrace`+`libdtrace`, XNU FREEDOM `task_for_pid`/`PT_DENY_ATTACH`, and `BSD/usr.bin/{atos,sample,vmmap,leaks,heap}`.
  - *Seam:* `P8-OBS-2` builds `PrivateFrameworks/CoreSymbolication.framework` once over in-tree LLVM `DebugInfoDWARF`/`Symbolize`/`Object`. `ReportCrash`, `spindump`, Swift runtime backtracing, Electron/V8, **and** `P8-DEV-3`'s `atos`/`sample` all link `CoreSymbolication.framework`—eliminating duplicate DWARF parsers.
- **`P8-APP-1` & `P8-APP-2` (`Docs/research/electron-chromium-app-compat-architecture.md:265-280,373-374`):** `P8-APP-1` owns Crashpad `task_set_exception_ports` and FREEDOM `csops`; `P8-APP-2` owns `libxpc` OOL Mach ports and `NSXPCConnection`.
  - *Seam:* `ReportCrash` (`P8-OBS-3`) registers strictly on `HOST_EXC_PORTS` (`EXC_MASK_CORPSE_NOTIFY`), guaranteeing Crashpad's task-level exception ports always execute first. `logd` (`P8-OBS-1`) adopts `P8-APP-2` XPC/Mach transport once available while maintaining a non-blocking `SOCK_DGRAM` + `mach_msg` fast path immediately.
- **`P8-APPS-5` (`Docs/research/core-apps-productivity-suite-architecture.md:200-245,265`):** Owns GUI `Applications/Console.app` and `Applications/Pulse.app`.
  - *Seam:* `P8-OBS-1` supplies `OSLog.framework` (`OSLogStore`) and `logd`'s non-blocking live stream socket for `Console.app`; `P8-OBS-3` supplies `.ips` v2 crash reports in `/Library/Logs/DiagnosticReports/` and `~/Library/Logs/DiagnosticReports/` for `Console.app`'s Crash Reports pane; `P8-OBS-4` supplies `Libraries/libedentelemetry/` (`libedentelemetry.dylib`) so `Pulse.app` and `/usr/bin/powermetrics` share identical CPU/memory/I/O/energy/thermal collection code.

### 1.3 Upstream-First & Zero GPL/AGPL Dependency Matrix

| Capability | Selected Upstream / In-Tree Component | Location / License | Rejected Alternatives & Rationale |
| :--- | :--- | :--- | :--- |
| **DWARF, Mach-O, & Symbolization** | In-tree LLVM `libLLVMDebugInfoDWARF`, `libLLVMSymbolize`, `libLLVMObject`, `libLLVMDemangle` | `Developer/Default.xctoolchain/llvm` (`swift-6.0-RELEASE`, `Apache-2.0 WITH LLVM-exception`) | **Rejected:** GNU `binutils`/`libbfd` (GPL-3.0), `elfutils`/`libdw` (GPL-2.0/LGPL), `gimli`/`addr2line` (unnecessary Rust toolchain coupling when LLVM C++ is already in-tree). |
| **DWARF/Compact Unwinding** | In-tree LLVM `libunwind` + `libcxxabi` (`__cxa_demangle`) | `Developer/Default.xctoolchain/llvm/{libunwind,libcxxabi}` (`Apache-2.0 WITH LLVM-exception`) | **Rejected:** GNU `libgcc` unwinder (GPL-3.0 w/ runtime exception); custom `.eh_frame` parser. |
| **Log Metadata Indexing & Query** | In-tree `libsqlite3` (WAL mode) | `BSD/lib/libsqlite3` (Public Domain) | **Rejected:** Custom B-tree index; external RocksDB/LMDB. |
| **Log Block & `sysdiagnose` Compression** | In-tree `libzstd` + `libarchive` | `BSD/lib/libzstd` (`BSD-3-Clause`), `BSD/lib/libarchive` (`BSD-2-Clause`) | **Rejected:** `gzip`-only (slower decompression for `log show`); GNU `tar` (GPL-3.0). |
| **Core Logging Daemon** | Existing Denim `CoreServices/logd` | In-tree (`MPL-2.0` / EdenOS native) | Reuses existing Denim codec/engine architecture rather than rewriting in another language. |
| **Kernel Tracing & Telemetry** | Existing XNU `kdebug.c`, `kern_ktrace.c`, `proc_info.c`, `corpse.c`, `kern_cdata.c` | `Kernel/xnu/` (`APSL-2.0`) | Zero kernel reimplementation; only config enablement + thin `MPL-2.0` userspace CLIs. |

### 1.4 FREEDOM Policy Invariants (Non-Negotiable)

1. **No SIP / `csrutil` Lockouts:** `ReportCrash`, `CoreSymbolication`, `spindump`, `kdebug`, `fs_usage`, `sc_usage`, `latency`, and `powermetrics` must never fail with `EPERM`/`KERN_PROTECTION_FAILURE` due to System Integrity Protection or Apple-signed entitlement requirements (`com.apple.private.*`).
2. **Owner-Controlled `<private>` Disclosure:** Unlike macOS—which forces users to install Apple-signed `.mobileconfig` profiles to reveal `%{private}@` log arguments—EdenOS defaults to standard privacy redaction (`<private>`) for unprivileged processes while allowing the machine owner to toggle full disclosure system-wide or per-subsystem via `log config --mode "private-data:on"` (backed by `/etc/eden/log.conf` / `sysctl kern.eden.log_private_data`) or per-process via `OS_ACTIVITY_DT_MODE=1`.
3. **Unmodified macOS Binary ABI Compatibility:** All exported symbols (`_os_log_impl`, `_os_log_internal`, `_os_log_pack_size`, `_os_log_pack_fill`, `_os_signpost_emit_with_name_impl`, `OSLogStore`, `CSSymbolicatorCreateWithPid`, `kdebug_trace`, `kdebug_signpost`, `CRSetCrashLogMessage`) preserve exact Darwin calling conventions, struct layouts, and wire constants on both `arm64` and `amd64`.

---

## 2. Unified Logging Architecture (`libsystem_trace` → `logd` → `OSLog.framework` & `/usr/bin/log`)

### 2.1 How Apple's Unified Logging Works (ABI & Wire Semantics)

On macOS, Clang lowers `os_log(log, "User %{public}s code=%{errno}d obj=%{private}@", name, err, obj)` into:
1. A static format string placed in `__TEXT,__oslogstring` (so `logd` can resolve static strings by `(dso_uuid, offset)` without copying them on the hot path).
2. A compact stack-allocated binary buffer (`uint8_t buf[N]`) encoded by Clang's `__builtin_os_log_format`:
   - `buf[0]`: summary bitmask (`bit 0` = has private data, `bit 1` = has non-scalar/pointer data).
   - `buf[1]`: argument count (`argc`).
   - Followed by `argc` items, each prefixed by a 2-byte header `(desc, vsize)` where `desc` encodes privacy (`0x01` private, `0x02` public, `0x04` sensitive) and type (`0x00` scalar, `0x10` count, `0x20` C-string, `0x30` pointer/data, `0x40` ObjC object, `0x50` wide string, `0x60` errno, `0x70` mask), followed by `vsize` raw bytes.
3. A call to `_os_log_impl(void *dso, os_log_t log, os_log_type_t type, const char *format, uint8_t *buf, uint32_t size)` (or `_os_log_pack_size` / `_os_log_pack_fill` / `_os_log_pack_send` for deferred packing, and `_os_signpost_emit_with_name_impl(dso, log, type, spid, name, format, buf, size)` for signposts).
4. `libsystem_trace` stamps `mach_continuous_time()`, `pthread_threadid_np`, current TLS `os_activity_id_t`, and writes the compact binary record into a per-process shared memory / Mach-voucher ring flushed asynchronously to `logd`, which persists compressed `.tracev3` chunks under `/var/db/diagnostics/Persist/` and `/var/db/diagnostics/Special/`.

### 2.2 Fixing `libsystem_trace` Hot-Path Hazards & Completing the ABI

Inspecting `Libraries/Libsystem/libsystem_trace/` revealed six concrete bugs/gaps that must be fixed in `P8-OBS-1`:

1. **Eliminate `objc_getClassList()` on every `%@` (`log.c:280-315`):**
   - *Current hazard:* `log_is_objc_object()` allocates a buffer and calls `objc_getClassList()` across *every registered ObjC class in the process* on every `%@` log call—catastrophic latency (`O(N_classes)` + heap malloc) on UI/compositor threads.
   - *Fix:* Replace with tagged-pointer check (`(uintptr_t)obj & 0x1` or Apple arm64 MSB tag `0x8000000000000000ULL`) plus `object_getClass(obj)` validated via `class_isMetaClass(object_getClass(cls))` (or `objc_debug_isa_class_mask` / `CFGetTypeID` fast check), taking `< 20 ns` with zero allocations.
2. **Preserve `os_signpost_type_t` (`signpost.c:89-101,155-182`):**
   - *Current hazard:* `signpost_emit()` executes `(void)type;`, destroying `OS_SIGNPOST_EVENT` (`0x00`), `OS_SIGNPOST_INTERVAL_BEGIN` (`0x01`), and `OS_SIGNPOST_INTERVAL_END` (`0x02`). Additionally, `os_signpost_interval_begin`, `os_signpost_interval_end`, and `os_signpost_event_emit` (`signpost.c:155-182`) are empty no-ops.
   - *Fix:* Encode `signpost_type` (`u8`) and `signpost_scope` (`u8`: `OS_SIGNPOST_SCOPE_THREAD`/`PROCESS`/`SYSTEM`) into the ELOG v2 header flags/fields, and forward `signpost_name` explicitly (distinct from the format message) so `OSLogEntrySignpost` and `Console.app` can pair begin/end intervals by `(subsystem, category, name, signpost_id)` and compute exact interval durations.
3. **Implement `_os_log_pack_*` & Fix `log_emit_va` (`log.c:588-608,663-704`):**
   - Complete `_os_log_pack_size(size_t)` / `_os_log_pack_fill(os_log_pack_t, size_t, int, void *, const char *)` / `_os_log_pack_send` (used by Swift's `os.Logger` and `OSLogMessage`!).
   - Fix `log_emit_va()` so `%@` invokes `log_format_objc_object()` instead of silently rewriting `%@` to `%p`.
   - Remove the stray `printf("initialized libsystem_trace: ...")` at `init.c:58`.
4. **Propagate `os_activity` Metadata (`os_activity.c:1-162`):**
   - Emit an `ELOG_SOURCE_ACTIVITY` record to `logd` on `os_activity_create` / `_os_activity_create_impl` carrying `(activity_id, parent_activity_id, description, dso_uuid, pc)` and on `_os_activity_set_breadcrumb` / `_os_activity_label_useraction`, enabling `OSLogEntryActivity` and parent-chain reconstruction in `Console.app`.
5. **Owner-Configurable `<private>` Policy (`log.c:262-270`):**
   - Read a shared read-only `mmap` page `/var/run/logd.policy` (updated by `logd` on `log config`) containing `uint32_t generation`, `uint8_t global_private_data` (`0` = redact `<private>`, `1` = disclose), `uint8_t default_persist_level`, and a compact hash table of per-subsystem overrides (`com.apple.*`, `org.eden.*`). Checking policy on the hot path is a single lock-free atomic load (`< 2 ns`), with `OS_ACTIVITY_DT_MODE=1` overriding locally for developer sessions.
6. **Non-Blocking Batched Transport with Drop Counters (`logd_client.c:103-173`):**
   - *Problem:* Single-record `sendto(..., MSG_DONTWAIT)` incurs a syscall per log line and silently loses messages on `EAGAIN`/`ENOBUFS`.
   - *Design:* Each process initializes a lock-free 64 KiB MPSC ring buffer (`_Atomic uint32_t head, tail, dropped_count`).
     * **Fast path (caller thread):** Encodes an ELOG v2 record into the ring in `< 300 ns` without syscalls or locks. If the ring is full (e.g., `logd` stalled or flood), increments `dropped_count` atomically and returns immediately—**never blocking real-time audio (`CoreAudio`) or compositor (`WindowServer`) threads**.
     * **Flush path:** A lightweight background flusher (or `dispatch_source` timer at 10 ms / 75% high-water mark, plus `atexit` and `Error`/`Fault` immediate flush) batches up to 32 KiB per `sendmsg` over `/var/run/logd.sock` (or `P8-APP-2` `xpc_connection` OOL Mach descriptor once available). The next emitted frame carries `ELOG_FLAG_DROPPED_BEFORE` and the exact `dropped_count` so `logd` and `Console.app` display `[N messages dropped by pid P]`.

### 2.3 Persistent Indexed Storage Evaluation & ELOG v2 Design

`CoreServices/logd` currently suffers from three storage/streaming bottlenecks:
- `engine.den:7-8`: 2048-record / 2 MiB ring with `O(N)` half-drop compaction.
- `journal.den:198-206`: Opens, appends, and closes the segment file on *every single persisted record* (burning ~20,000+ `open`/`close` syscalls per second under burst).
- `os_kqueue.c:102-116`: `write_all_fd()` loops with `usleep(1000)` on `EAGAIN`, allowing one stalled `log stream` client to freeze the entire `logd` event loop.

#### Storage Architecture Comparison

| Metric | Option A: Pure SQLite WAL + zstd blobs | Option B: Append-Only ELOG v2 + zstd Blocks + Async SQLite WAL Index (**Recommended**) |
| :--- | :--- | :--- |
| **Sustained Ingestion Rate** | ~15k–30k events/sec (B-tree insert per row + WAL fsync overhead) | **>150k events/sec** (sequential append to active 256 KiB zstd block buffer; 1 `write()` per block or 1 s flush) |
| **Write Amplification** | High (4–8x due to WAL + B-tree page splits + index maintenance per row) | **Low (~1.1x)** (sequential segment append; SQLite indexes *blocks*, not individual rows—1 SQLite row per ~1,000 log events) |
| **Compression Ratio** | ~3–4x (per-row or micro-batch) | **~6.5–8x** (256 KiB zstd-3 blocks of homogeneous UTF-8 + structured headers → ~32–40 KiB on disk) |
| **Time-Range / Predicate Query (`log show --last 1h --predicate 'subsystem == "..."'`)** | Fast (<50 ms) via SQLite B-tree | **Fast (<80 ms)**: SQLite block index filters by `(boot_id, ts_min..ts_max)` + 64-bit Bloom filters for `pid`, `subsystem`, `category`, `level`, `source`; only matching zstd blocks are decompressed (~800 MB/s zstd decode) |
| **Disk Cap & Rotation** | `DELETE` + `VACUUM` causes fragmentation & I/O spikes | **O(1) `unlink()`** of oldest closed 4 MiB `.elog2` segment + single SQLite `DELETE FROM blocks WHERE seg_id = ?` |
| **Crash Consistency** | ACID via WAL | Unflushed tail is bounded to ≤1 s; closed zstd frames have per-frame CRC32; SQLite index rebuildable from `.elog2` segments |
| **`Console.app` Live Stream Latency** | Requires polling or separate pub-sub | **< 5 ms p99** directly from `logd`'s in-memory 16 MiB circular ring via per-client non-blocking `EVFILT_WRITE` output queues (slow clients dropped with `DROPPED` marker, never stalling `logd`) |

#### Recommended Storage Layout (`/var/db/diagnostics/`)
- **In-Memory Ring (`CoreServices/logd/src/engine.den`):** Upgrade to a true power-of-two circular ring (`65,536` slots / `16 MiB` payload buffer, O(1) overwrite, zero `O(N)` compaction).
- **ELOG v2 Wire & Disk Frame:** Extend ELOG v1 (`codec.den:1-290`, `ver = 2`) with:
  - `signpost_type` (`u8`: `0=none, 1=event, 2=begin, 3=end`), `signpost_scope` (`u8`), `dropped_before` (`u16`), `parent_activity_id` (`u64`), `signpost_name_len` (`u16`) + `signpost_name` UTF-8 bytes.
  - Maintain backward-compatible decoding for `ver == 1` frames.
- **On-Disk Segments:**
  - `/var/db/diagnostics/Persist/boot-<boot_id>-<seq>.elog2`: `Default`/`Error`/`Fault`/`Kernel`/`Activity` (retention cap: **256 MiB** or **7 days**, configurable in `/etc/eden/log.conf`).
  - `/var/db/diagnostics/Special/boot-<boot_id>-<seq>.elog2`: `Info`/`Signpost` when enabled (cap: **64 MiB**).
  - `/var/db/diagnostics/index.sqlite3` (WAL mode, `synchronous=NORMAL`): one row per compressed zstd block `(seg_id, file_offset, compressed_len, raw_len, ts_first_ns, ts_last_ns, level_mask, source_mask, pid_bloom64, subsys_bloom64, cat_bloom64)`.
- **`.logarchive` Export (`log collect`):** Produces a directory bundle `system_logs.logarchive/` containing `Info.plist`, `index.sqlite3`, selected `.elog2` segments, and `uuidtext/` (optional static string table), readable natively by `/usr/bin/log show <archive>` and `OSLogStore(url:)`.

### 2.4 Eliminating Split-Brain Logging (`syslogd`, `asl`, and `/dev/klog`)

Currently, `BSD/usr.sbin/syslogd/klog_in.c:96` and `CoreServices/logd/c/os_kqueue.c:241` race to open XNU's exclusive `/dev/klog`, while `libsystem_c/gen/oldsyslog.c:284` and `libsystem_platform/simple/asl.c:54` send `syslog(3)` messages to `_PATH_LOG` (`/var/run/syslog`), bypassing `logd`.

**Consolidation Plan:**
1. **`logd` becomes the sole owner of `/dev/klog` and `/var/run/syslog`:**
   - Remove `/dev/klog` polling from `syslogd` (or retire `com.apple.syslogd.plist` by default in favor of `logd` taking over `/var/run/syslog` and `com.apple.system.logger`).
   - `logd` parses RFC 3164 / BSD `syslog(3)` datagrams arriving on `/var/run/syslog` (extracting `<PRI>` facility/severity, tag, PID, message) and ingests them directly as `ELOG_SOURCE_SYSLOG` records with mapped levels (`LOG_DEBUG`→Debug, `LOG_INFO`/`NOTICE`→Info, `LOG_WARNING`→Default, `LOG_ERR`→Error, `LOG_CRIT`/`ALERT`/`EMERG`→Fault).
   - `logd` optionally mirrors `Default`+ syslog/kernel lines to `/var/log/system.log` (size-capped at 10 MiB with rotation) for legacy scripts expecting a flat text file.
   - Kernel `printf`/`os_log` lines read exclusively from `/dev/klog` (with `proc_kmsgbuf()` initial boot-drain at startup) enter `logd` as `ELOG_SOURCE_KERNEL` with zero `EBUSY` races.

### 2.5 `Frameworks/OSLog.framework` & `/usr/bin/log` CLI

- **`Frameworks/OSLog.framework` (ObjC + Swift overlay):**
  - `OSLogStore`: `+localStoreAndReturnError:`, `+storeWithScope:error:` (`OSLogStoreCurrentProcessIdentifier`), `+storeWithURL:error:`, `-positionWithDate:`, `-positionWithTimeIntervalSinceEnd:`, `-positionWithTimeIntervalSinceLatestBoot:`, `-entriesEnumeratorWithOptions:position:predicate:error:`.
  - `OSLogEntry` hierarchy: `OSLogEntryLog` (`composedMessage`, `date`, `storeCategory`, `activityIdentifier`, `process`, `processIdentifier`, `sender`, `threadIdentifier`, `category`, `subsystem`, `level`, `components`), `OSLogEntrySignpost` (`signpostIdentifier`, `signpostName`, `signpostType`), `OSLogEntryActivity` (`parentActivityIdentifier`), `OSLogEntryBoundary`.
  - **Predicate Pushdown:** Translates common `NSPredicate` AST nodes (`subsystem ==`, `category ==`, `process ==`, `processID ==`, `messageType >=`, `eventType ==`, `composedMessage CONTAINS[c]`) into `logd` query IPC filters so `index.sqlite3` Bloom filters prune >95% of blocks before deserialization.
- **`/usr/bin/log` CLI (`BSD/usr.bin/log`, `MPL-2.0`):**
  - `log stream [--predicate <expr>] [--level debug|info|default] [--process <name|pid>] [--style default|compact|syslog|json|ndjson] [--color auto|always|none]`
  - `log show [<archive>] [--last <N><m|h|d>] [--start <ts>] [--end <ts>] [--predicate <expr>] [--info] [--debug] [--signpost] [--style ...]`
  - `log collect [--output <path.logarchive>] [--last <N><m|h|d>] [--size <N>m]`
  - `log config [--status] [--subsystem <name>] [--mode "level:debug,persist:info,private-data:on"] [--reset]`
  - `log stats [--overview | --process <name>]` (reads `logd` `"STAT"` metrics: ring utilization, total ingested, per-PID drop counts, disk segments).

---

## 3. Crash Reporting, Corpses & `.ips` v2 Format (`ReportCrash` + `CrashReporterClient`)

### 3.1 Exact XNU Exception & Corpse Delivery Pipeline

XNU in EdenOS already implements the full Darwin crash pipeline:
1. **Exception Triage (`Kernel/xnu/osfmk/kern/exception.c:233-520`):** `exception_triage_thread()` walks exception port layers in strict order: **Thread** → **Task** → **Host**.
2. **Crashpad / Breakpad Coexistence (`P8-APP-1` Seam):** Electron/Chromium Crashpad registers its Mach handler on the **Task** exception port (`task_set_exception_ports(task, EXC_MASK_BAD_ACCESS | EXC_MASK_BAD_INSTRUCTION | EXC_MASK_ARITHMETIC | EXC_MASK_SOFTWARE | EXC_MASK_BREAKPOINT | EXC_MASK_CRASH, ...)`). Because task ports fire *before* host ports, Crashpad always intercepts first. If Crashpad handles the crash or forwards it, or if no task handler is registered, XNU proceeds to `kern_exit.c:1039-1105`.
3. **Corpse Creation (`Kernel/xnu/bsd/kern/kern_exit.c:1039-1105` & `Kernel/xnu/osfmk/corpses/corpse.c:1-600`):** When `EXC_CRASH` is unhandled, `kern_exit.c:1054` calls `task_mark_corpse(p->task)` and `populate_corpse_crashinfo()` (`:312-506`), writing structured `kcdata` items (`kern_cdata.c:1-380`) including PID, PPID, UID, proc name/path, crashed thread ID, exception codes, rusage, and memory ledgers. XNU then delivers an asynchronous `EXC_CORPSE_NOTIFY` Mach message (`msgh_id == 2405`, `mach_exception_raise`) to the `HOST_EXC_PORTS` listener (`ReportCrash`), allowing the original process to finish exiting immediately without blocking on report generation.

### 3.2 Upgrading `CoreServices/ReportCrash` to macOS-Grade `.ips` v2

`ReportCrash.c` currently handles the Mach MIG receive loop (`:436-490`) correctly, but must be upgraded across five subsystems:

1. **Full `kcdata` Decoding (`parse_kcdata`):**
   - Extend beyond the current 5 keys (`ReportCrash.c:168-211`) to parse `TASK_CRASHINFO_PPID`, `TASK_CRASHINFO_UID`, `TASK_CRASHINFO_RUSAGE_INFO`, `TASK_CRASHINFO_PROC_STARTTIME`, `TASK_CRASHINFO_PROC_CSFLAGS`, `TASK_CRASHINFO_USERSTACK`, `TASK_CRASHINFO_CRASHED_THREADID`, `TASK_CRASHINFO_EXCEPTION_CODES`, `TASK_CRASHINFO_PROC_ARGC`, `TASK_CRASHINFO_EXIT_REASON` (namespace/code/description from `os_reason`).
2. **Dynamic Image Enumeration + `LC_UUID` + `__DATA,__crash_info` Reading:**
   - Remove the `MAX_IMAGES = 96` cap (`ReportCrash.c:213-257`); allocate dynamically up to `infos.infoArrayCount` (clamped at 4096 for safety).
   - For each image's `mach_header_64` read via `mach_vm_read_overwrite`, walk load commands to extract:
     * `LC_UUID` (16-byte UUID formatted as RFC 4122 lowercase/uppercase hex).
     * `LC_SEGMENT_64` `__TEXT` `vmsize` (replacing the broken 64 MiB heuristic at `ReportCrash.c:267`).
     * `LC_SEGMENT_64` `__DATA` / `__DATA_DIRTY` section `__crash_info`: read `struct crashreporter_annotations_t` (version 4/5, matching `BSD/include/CrashReporterClient.h`):
       ```c
       struct crashreporter_annotations_t {
           uint64_t version;          /* 4 or 5 */
           uint64_t message;          /* char* in target VA space */
           uint64_t signature_string; /* char* */
           uint64_t backtrace;        /* char* */
           uint64_t message2;         /* char* */
           uint64_t thread;           /* uint64_t */
           uint64_t dialog_mode;      /* uint64_t */
           uint64_t abort_cause;      /* uint64_t (version >= 5) */
       };
       ```
     * Dereference non-null `message`, `message2`, and `backtrace` pointers via `mach_vm_read_overwrite` (max 4 KiB each) and populate `.ips` `asi` (`Application Specific Information`) and `asiBacktraces`—surfacing `abort()`, `assert()`, Swift `fatalError()`, ObjC uncaught exception, and `dyld` missing-library diagnostics!
3. **All-Thread Capture & Dual-Arch Unwinding (`arm64` PAC + `amd64`):**
   - Call `task_threads(corpse_task, &threads, &thread_count)` to capture **every** thread (not just `thread_port`), identifying the faulting thread via `THREAD_IDENTIFIER_INFO` (`thread_id == crashed_threadid`), reading thread names (`PROC_PIDTHREADINFO` / `pth_name`), dispatch queue names (if present), and full register state (`ARM_THREAD_STATE64` + `ARM_EXCEPTION_STATE64` on `arm64`; `x86_THREAD_STATE64` + `x86_EXCEPTION_STATE64` on `amd64`).
   - **`arm64` PAC Stripping:** Before looking up or unwinding any `pc`, `lr`, or saved `lr` on the stack, strip Pointer Authentication Codes (`arm64e` / `arm64` PAC bits) using `xpaci` when executing on PAC-capable hardware or bitmask canonicalization:
     ```c
     static inline uint64_t arm64_strip_pac(uint64_t ptr) {
         /* User VA on 48-bit (or 47-bit) Darwin arm64 has bit 55 == 0 -> mask to 48 bits */
         return (ptr & (1ULL << 55)) ? (ptr | 0xFFFF000000000000ULL)
                                     : (ptr & 0x0000FFFFFFFFFFFFULL);
     }
     ```
   - **Hybrid Unwinding (max 512 frames, cycle-checked):**
     1. Primary: `CoreSymbolication` / in-tree LLVM `libunwind` remote cursor reading Mach-O `__TEXT,__unwind_info` (compact unwind) and `.eh_frame` (DWARF CFI) via `mach_vm_read_overwrite`.
     2. Fallback: Frame-pointer chain (`__fp` on `arm64` with PAC strip; `__rbp` on `amd64`) with strict monotonic stack-growth check (`next_fp > fp && next_fp - fp < 16 MiB`) and alignment check.
   - Resolve every frame through `CoreSymbolication.framework` (`CSSymbolicatorCreateWithTask(corpse_task)`) to emit `imageIndex`, `imageOffset`, `symbol`, `symbolLocation`, `sourceFile`, and `sourceLine`.
4. **Modern macOS `.ips` JSON v2 Output Format:**
   - Emit two-part `.ips` v2 files (compatible with macOS `Console.app`, Xcode Organizer, and `P8-APPS-5` `Console.app`):
     * **Line 1 (Header JSON):** `{"app_name":"...","timestamp":"2026-12-20 20:30:00.00 +0000","app_version":"...","slice_uuid":"...","build_version":"...","platform":1,"share_with_app_devs":0,"is_first_party":0,"bug_type":"309","os_version":"EdenOS 1.0 (Darwin 19.6.0)","incident_id":"<UUID>","name":"..."}`
     * **Line 2+ (Body JSON):** `uptime`, `procRole`, `version: 2`, `userID`, `deployVersion: 210`, `modelCode`, `procStartAbsTime`, `coalitionID`, `osVersion`, `captureTime`, `incident`, `pid`, `cpuType` (`ARM-64` or `X86-64`), `procName`, `procPath`, `parentProc`, `parentPid`, `exception` (`codes`, `rawCodes`, `type`, `signal`, `subtype`), `termination` (`flags`, `code`, `namespace`, `indicator`, `byProc`, `byPid`), `asi` (dict of image → strings), `asiBacktraces`, `faultingThread`, `threads[]` (`id`, `name`, `triggered`, `frames[]`, `threadState`), `usedImages[]` (`source`, `arch`, `base`, `size`, `uuid`, `path`, `name`), `vmSummary`, `legacyInfo`.
   - **Destination Routing & Rotation:**
     * Root / system daemons (`uid == 0`): `/Library/Logs/DiagnosticReports/<ProcName>-<YYYY-MM-DD-HHMMSS>.ips` (mode `0644`).
     * User processes (`uid != 0`): `~<user>/Library/Logs/DiagnosticReports/<ProcName>-<YYYY-MM-DD-HHMMSS>.ips` (owned by `uid:gid`, fallback to `/Library/Logs/DiagnosticReports/` if home unavailable).
     * Automatic per-process cap (keep latest 20 reports per `<ProcName>`, unlink older) and atomic write (`.ips.tmp` → `rename()`).
   - Emit a structured `Fault`-level `os_log` entry (`subsystem: "com.apple.ReportCrash"`) with the saved `.ips` path so `Console.app` and `log stream` correlate crashes with logs instantly.

### 3.3 Hang & Spin Diagnostics (`spindump` + `watchdogd` Seam)

- **`/usr/bin/spindump` (`BSD/usr.bin/spindump`, `MPL-2.0`):**
  - Usage: `spindump [pid | proc_name] [duration_sec [interval_ms]] [-o <file>] [-file <file>] [-notarget] [-heavy] [-flamegraph]`
  - Mechanism: Samples target task (or all active tasks for system-wide spin) at `interval_ms` (default 10 ms) over `duration_sec` (default 10 s):
    1. `task_suspend(target_task)` (brief `< 200 µs` pause) → `task_threads` → `thread_get_state` + `mach_vm_read_overwrite` of top 32 KiB of each thread's stack (or fast FP/compact-unwind) → `task_resume(target_task)` immediately.
    2. Off-line (after resume), symbolicate all unique PCs in one batch via `CoreSymbolication.framework` and aggregate identical call stacks into a weighted prefix tree (heaviest stack first).
    3. Emit standard Apple `spindump` indented call-tree text (`.spin` / `.diag` in `/Library/Logs/DiagnosticReports/`) or optional folded-stack format (`funcA;funcB;funcC 42`) for flamegraphs.
  - **WindowServer / `watchdogd` Hang Seam:** When `WindowServer` detects an unresponsive app (> 3 s beachball), it can invoke `spindump <pid> 3 10 -o ~/Library/Logs/DiagnosticReports/<App>-hang-<ts>.diag` (or trigger via `launchd` Mach service `com.apple.spindump`).

---

## 4. Symbolication & Unwinding (`CoreSymbolication.framework` + `dSYM` + In-Tree LLVM)

### 4.1 Upstream-First Evaluation

| Candidate | License | Pros | Cons / Verdict |
| :--- | :--- | :--- | :--- |
| **In-tree LLVM (`DebugInfoDWARF` + `Symbolize` + `Object` + `Demangle`) + `libunwind`** | `Apache-2.0 WITH LLVM-exception` | Already vendored in `Developer/Default.xctoolchain/llvm` (`swift-6.0-RELEASE`); battle-tested Mach-O universal/fat + `.dSYM` + DWARF v2–v5 + inlined frames + C++ Itanium demangling; zero new external downloads. | Larger static footprint (~6–8 MiB) if linked into every CLI—solved by encapsulating inside a single shared `CoreSymbolication.framework` dylib. **SELECTED (Slow Path / Full DWARF).** |
| **Compact Mach-O Fast Path (`LC_SYMTAB` + `LC_FUNCTION_STARTS` + `LC_UUID` + `dyld_shared_cache` local symbols)** | `MPL-2.0` (~600 LOC C) | Zero-allocation `mmap` binary search; resolves stripped & unstripped symbols in `< 10 µs` without parsing DWARF when no `.dSYM` exists. | No line numbers or inlined frames without DWARF. **SELECTED (Fast Path inside `CoreSymbolication`).** |
| **`gimli` + `addr2line` (Rust)** | `MIT` / `Apache-2.0` | Clean DWARF parser. | Introduces Rust/Cargo build-graph dependency into core OS frameworks when LLVM C++ is already in-tree. **REJECTED.** |
| **GNU `binutils`/`libbfd`, `elfutils`** | `GPL-3.0` / `GPL-2.0` | Widely known on Linux. | **STRICTLY REJECTED (Zero GPL/AGPL policy)** and weak Mach-O/dSYM support. |

### 4.2 `PrivateFrameworks/CoreSymbolication.framework` Design & C ABI

`CoreSymbolication.framework` is linked by macOS apps, `ReportCrash`, `spindump`, Swift's runtime backtracer, Electron/V8, and `P8-DEV-3`'s `atos`/`sample`.

#### Exact Opaque Handle & Exported C ABI
Apple's `CSTypeRef` is a 16-byte struct passed by value:
```c
typedef struct _CSTypeRef {
    uintptr_t _opaque_1; /* csCppData (object pointer) */
    uintptr_t _opaque_2; /* csCppObj  (vtable / owner ref) */
} CSTypeRef;

typedef CSTypeRef CSSymbolicatorRef;
typedef CSTypeRef CSSymbolOwnerRef;
typedef CSTypeRef CSSymbolRef;
typedef CSTypeRef CSSourceInfoRef;
typedef struct _CSRange { uint64_t location; uint64_t length; } CSRange;
typedef uint64_t CSMachineTime; /* kCSNow = 0x80000000u */
```

Required exported functions (`CoreSymbolication.tbd` + `CoreSymbolication.h`):
- **Lifecycle:** `CSRetain`, `CSRelease`, `CSIsNull`, `CSEqual`.
- **Symbolicator Creation:**
  - `CSSymbolicatorCreateWithPid(pid_t pid)` (obtains task via `task_for_pid` under FREEDOM policy).
  - `CSSymbolicatorCreateWithTask(task_t task)` (works on live tasks AND XNU corpse tasks!).
  - `CSSymbolicatorCreateWithPathAndArchitecture(const char *path, cpu_type_t arch)` (offline symbolication for `atos` and `.ips` re-symbolication).
  - `CSSymbolicatorCreateWithBinaryImageListCountPathAndFlags(...)`.
- **Owner & Symbol Lookup:**
  - `CSSymbolicatorForeachSymbolOwnerAtTime(CSSymbolicatorRef, CSMachineTime, int (^block)(CSSymbolOwnerRef))`
  - `CSSymbolicatorGetSymbolOwnerWithAddressAtTime(CSSymbolicatorRef, uint64_t addr, CSMachineTime)`
  - `CSSymbolOwnerGetName`, `CSSymbolOwnerGetPath`, `CSSymbolOwnerGetCFUUIDBytes`, `CSSymbolOwnerGetBaseAddress`, `CSSymbolOwnerGetArchitecture`
  - `CSSymbolOwnerGetSymbolWithAddress(CSSymbolOwnerRef, uint64_t addr)`
  - `CSSymbolOwnerGetSourceInfoWithAddress(CSSymbolOwnerRef, uint64_t addr)`
  - `CSSymbolGetName` (demangled), `CSSymbolGetMangledName` (raw), `CSSymbolGetRange`, `CSSymbolIsFunction`, `CSSymbolIsExternal`
  - `CSSourceInfoGetPath`, `CSSourceInfoGetFilename`, `CSSourceInfoGetLineNumber`, `CSSourceInfoGetColumn`, `CSSourceInfoGetRange`

#### Two-Tier Lookup & `.dSYM` Resolution Pipeline
1. **Fast Path (Mach-O `mmap`):** On owner load, parse `mach_header_64` → `LC_UUID`, `LC_SEGMENT_64` (`__TEXT`, `__LINKEDIT`), `LC_SYMTAB`, `LC_DYSYMTAB`, and `LC_FUNCTION_STARTS` (ULEB128 delta-encoded function offsets). Sort nlist entries once into a flat `(uint64_t addr, uint32_t strx)` table for `O(log N)` binary search. For images residing in the `dyld_shared_cache`, also consult the cache's `dyld_cache_local_symbols_info` table (if present).
2. **`.dSYM` UUID Lookup & LLVM DWARF Slow Path:** Triggered lazily on `CSSymbolOwnerGetSourceInfoWithAddress` or when `LC_SYMTAB` is stripped:
   - Search order for matching `LC_UUID`:
     1. Adjacent `<binary_path>.dSYM/Contents/Resources/DWARF/<basename>`
     2. `$EDEN_DSYM_PATH` / `/Library/Developer/dSYMs/<UUID>.dSYM`
     3. `~/Library/Developer/dSYMs/`
     4. Optional UUID cache DB `/var/db/eden/dsym_uuids.sqlite3` (updated by `dsymutil` / Spotlight indexer).
   - Validate `LC_UUID` byte-for-byte before instantiating `llvm::symbolize::LLVMSymbolizer` (backed by `libLLVMDebugInfoDWARF` + `libLLVMObject`) with `Demangle = true` and `UseSymbolTable = true`.
3. **C++ & Swift Demangling:**
   - C++ (`_Z...`): `abi::__cxa_demangle` from in-tree `libcxxabi` (or `llvm::itaniumDemangle`).
   - Swift (`$s...`, `_$s...`, `_T0...`): Lazy `dlopen("/usr/lib/swift/libswiftCore.dylib")` → `dlsym("swift_demangle")`, gracefully falling back to mangled name if Swift runtime is not installed.

---

## 5. Kernel Tracing (`kdebug`) & Live System Telemetry (`fs_usage`, `sc_usage`, `powermetrics`, `sysdiagnose`)

### 5.1 XNU `kdebug` Audit (`arm64` + `amd64`) & Config Fix

Our reconnaissance of XNU revealed that the **entire `kdebug` runtime is already present in-tree** (`Kernel/xnu/bsd/kern/kdebug.c`, `Kernel/xnu/bsd/sys/kdebug.h`, `Kernel/xnu/bsd/kern/kern_ktrace.c`):
- Per-CPU `kd_storage` buffers (`EVENTS_PER_STORAGE_UNIT = 2048`), 64-bit `kd_buf` records `(timestamp, arg1..arg4, arg5=tid, debugid, cpuid)`.
- Shared 8 KiB `kdbg_typefilter` bitmap mapped read-only into userspace via `SYS_kdebug_typefilter` (`kdebug.c:1726-1786`), allowing `kdebug_is_enabled(debugid)` to filter in userspace with zero syscall overhead.
- Userspace emission syscalls: `SYS_kdebug_trace` / `SYS_kdebug_trace64` (`kdebug.c:1790-1830`) and `SYS_kdebug_trace_string` (`kdebug.c:1992-2046`).
- Control sysctl `CTL_KERN / KERN_KDEBUG` (`kdbg_control()` at `kdebug.c:3478-3765`): `KERN_KDSETBUF`, `KERN_KDSETUP`, `KERN_KDENABLE`, `KERN_KDREADTR`, `KERN_KDSET_TYPEFILTER`, `KERN_KDTHRMAP`, `KERN_KDREMOVE`, `KERN_KDBUFWAIT`, `KERN_KDPIDTR`, `KERN_KDPIDEX`.
- **Privilege Check (`kern_ktrace.c:236-308`):** `ktrace_configure()` and `ktrace_read_check()` check only `kauth_cred_issuser()`—no SIP or Apple entitlement lockouts exist! Under FREEDOM policy, we additionally propose an owner-tunable sysctl `kern.ktrace.allow_wheel` (default `0`, settable to `1` by owner) so `wheel`-group GUI tools (`Pulse.app`) can read `kdebug` without running as root.

**Critical Build-Config Gap to Fix in `P8-OBS-4`:**
- `Kernel/xnu/config/MASTER.arm64.qemu_virt:55-58` currently specifies `PERF_DBG_RELEASE = [ PERF_DBG_BASE ist_kdebug ]` (limited `IST_KDEBUG` only—disabling full VFS/BSD/syscall tracing needed by `fs_usage` and `sc_usage`).
- `Kernel/xnu/config/MASTER.x86_64:44-47` omits `kdebug` from `PERF_DBG_RELEASE` altogether.
- **Fix:** Add `kdebug` (enabling `options KDEBUG`, `KDEBUG_LEVEL_FULL`) to `PERF_DBG_BASE` / `PERF_DBG_RELEASE` in both `MASTER.arm64.qemu_virt` and `MASTER.x86_64`, and ship `/usr/share/misc/trace.codes` (generated from `Kernel/xnu/bsd/sys/kdebug.h` + `bsd/kern/syscalls.master`) mapping `(class, subclass, code)` → human-readable names (`DBG_MACH`, `DBG_NETWORK`, `DBG_FSYSTEM`, `DBG_BSD`, `DBG_IOKIT`, `DBG_DYLD`, `DBG_APPS`).

### 5.2 `PrivateFrameworks/ktrace.framework` & Shared `libedentelemetry`

1. **`PrivateFrameworks/ktrace.framework` (`MPL-2.0`, replacing header-only `PrivateFrameworks/ktrace/ktrace/session.h`):**
   - Implements `ktrace_session_create`, `ktrace_session_destroy`, `ktrace_events_range`, `ktrace_events_single`, `ktrace_filter_pid`, `ktrace_start`, `ktrace_end`, `ktrace_get_execname_for_thread` over `KERN_KDEBUG` sysctls (`KERN_KDSETBUF` → `KERN_KDSET_TYPEFILTER` → `KERN_KDSETUP` → `KERN_KDTHRMAP` → `KERN_KDENABLE` → loop `KERN_KDBUFWAIT` + `KERN_KDREADTR`).
   - Handles `SIGINT`/`SIGTERM` cleanup cleanly (`KERN_KDREMOVE`) so crashed tools never leave `ktrace` wedged in `EBUSY`.
2. **`Libraries/libedentelemetry/` (`libedentelemetry.dylib`, `MPL-2.0`, shared with `P8-APPS-5` `Pulse.app`):**
   - Clean C11 API (`eden_telemetry_snapshot_t`) collecting:
     * **Per-Process:** `proc_listallpids` + `proc_pidinfo(PROC_PIDTASKALLINFO)` + `proc_pid_rusage(pid, RUSAGE_INFO_V4, &ri)` (CPU user/sys ns, idle wakeups, `ri_phys_footprint`, `ri_diskio_bytesread/written`, `ri_billed_system_time`, `ri_energy_nj` when supported).
     * **System CPU & VM:** `host_processor_info(PROCESSOR_CPU_LOAD_INFO)` (per-core user/sys/idle/nice ticks), `host_statistics64(HOST_VM_INFO64)` (active/inactive/wired/compressed/pageins/pageouts).
     * **Storage, Network, Thermal & GPU:** IOKit `IOServiceMatching("IOBlockStorageDriver")` statistics (`Bytes (Read)`/`Bytes (Write)`/`Operations`), `getifaddrs()` `AF_LINK` `if_data` (`ifi_ibytes`/`ifi_obytes`), `IOPMrootDomain` / thermal sensor properties, and GPU driver performance statistics dictionary (gracefully reporting `N/A` on QEMU software/virtio-gpu).

### 5.3 Clean-Room `MPL-2.0` Observability CLIs (`BSD/usr.bin/`)

| Tool | Underlying Mechanism | Key Capabilities & Flags |
| :--- | :--- | :--- |
| **`/usr/bin/fs_usage`** | `ktrace.framework` filtering `DBG_FSYSTEM` (`DBG_FSRW`, `DBG_DKRW`, `DBG_FSVN`, `DBG_FSLOOKUP`, `DBG_VFS`, `DBG_HFS`, `DBG_APFS`) + `DBG_BSD_EXCP_SC` + `DBG_MACH_VM` (page-ins) | Tracks VFS/HFS/VirtIOFS/FUSE open/read/write/stat/fsync/page-in latencies; `-w` wide, `-f filesys|network|pathname|cachehit`, `-e` exclude PIDs, `[pid|proc]`. |
| **`/usr/bin/sc_usage`** | `ktrace.framework` filtering `DBG_BSD_EXCP_SC` + `DBG_MACH_EXCP_SC` + `DBG_MACH_IPC` + `DBG_MACH_SCHED` | Real-time per-process table of BSD syscall & Mach trap counts, cumulative CPU/wall time, context switches, and page faults; `-c <file>`, `-l` non-curses line mode, `-t <sec>`. |
| **`/usr/bin/latency`** | `ktrace.framework` filtering `DBG_MACH_SCHED` (`MACH_MAKE_RUNNABLE`→`MACH_DISPATCH`) + `DBG_MACH_EXCP_INTR` + `DBG_MACH_VM` | Reports interrupt & scheduler dispatch latency histograms (µs buckets, min/avg/max/p99); `-t <sec>`, `-l <log>`, `-m` non-interactive. |
| **`/usr/bin/powermetrics`** | `libedentelemetry` + optional `ktrace` wakeup/timer sampling | `--samplers cpu_power,tasks,interrupts,disk,network,thermal,gpu`, `-i <ms>`, `-n <count>`, `-f text|plist|json`, `-o <file>`. |
| **`/usr/bin/sysdiagnose`** | Orchestrator + in-tree `libarchive` + `libzstd` | Captures `/var/tmp/sysdiagnose_<YYYY.MM.DD_HH-MM-SS>.tar.gz` containing `log collect --last 30m`, recent `.ips` crash reports, 5 s `spindump`, `powermetrics -n 2 -f json`, `vm_stat`, `sysctl -a`, `launchctl list`, `ps aux`, `netstat -an`, `ioreg -l`, and a 2 s `kdebug` trace; `-f <dir>`, `-b` no-interactive. |

---

## 6. Dual-Arch (`arm64` + `amd64`) Verification & Parity Gate Design

Every observability work package must pass deterministic, automated parity probes on **both** `arm64` (`qemu_virt`) and `amd64` (`x86_64`) before merge:

1. **`tools/tests/obs_oslog_signpost_parity.m` (P8-OBS-1 Gate):**
   - Emits `os_log_debug`/`info`/`default`/`error`/`fault` with `%{public}s`, `%{private}@` (testing both tagged-pointer `NSNumber` and heap `NSString` without `objc_getClassList`), `%{errno}d`, and `NSLog`.
   - Emits `os_signpost_interval_begin` / `os_signpost_event_emit` / `os_signpost_interval_end` inside nested `os_activity_initiate` scopes.
   - Emits a `syslog(3)` message and verifies it lands in `logd` with `source == Syslog` (confirming split-brain elimination and zero `/dev/klog` `EBUSY`).
   - Floods 10,000 messages in a tight loop from a secondary thread and verifies: (a) caller thread never blocks (`max_call_ns < 500_000`), (b) if drops occur, `dropped_before > 0` is reported accurately.
   - Verifies `<private>` redaction by default, then enables `log config --mode "private-data:on"` and verifies full plaintext disclosure (FREEDOM policy).
   - Queries via `OSLogStore` (`NSPredicate` on `subsystem` & `category`) AND `/usr/bin/log show --style json` AND `/usr/bin/log collect`, verifying 100% field parity (signpost begin/end pairing, activity IDs, timestamps).

2. **`tools/tests/obs_reportcrash_symbolication_parity.c` (P8-OBS-2 & P8-OBS-3 Gate):**
   - Spawns two helper binaries compiled with `-g` + `.dSYM` (one stripped of `LC_SYMTAB`, one unstripped) containing a 6-frame call chain, a background worker thread, and `CRSetCrashLogMessage("EDEN_CRASH_SENTINEL_42")`.
   - **Test A (Unhandled Crash → `ReportCrash`):** Helper triggers `SIGSEGV` / `__builtin_trap()`. Gate waits up to 5 s for new `.ips` file in `~/Library/Logs/DiagnosticReports/`, validates JSON v2 schema (Line 1 header + Line 2 body), asserts:
     * `threads.count >= 2` (both crashing and worker threads captured).
     * `asi` contains `"EDEN_CRASH_SENTINEL_42"`.
     * All 6 frames are unwound and symbolicated with exact function names, `sourceFile`, and `sourceLine` (proving `arm64` PAC stripping + `__unwind_info`/DWARF unwinding + `.dSYM` UUID resolution on `arm64`, and RBP/DWARF unwinding on `amd64`).
     * `usedImages[]` contains valid RFC 4122 `uuid` and exact `__TEXT` `size`.
   - **Test B (Crashpad Coexistence):** Helper installs a task-level `EXC_MASK_BAD_ACCESS` handler (`task_set_exception_ports`), triggers a fault, handles it in-process, and exits cleanly (`0`). Gate verifies the task handler ran and **no** spurious `.ips` report was generated.
   - **Test C (`CoreSymbolication` & `spindump`):** Calls `CSSymbolicatorCreateWithPid(getpid())`, resolves `main` (C), a C++ mangled symbol, and verifies `CSSourceInfoGetLineNumber`; runs `spindump <helper_pid> 1 10` and asserts non-empty symbolicated call tree.

3. **`tools/tests/obs_kdebug_telemetry_parity.c` (P8-OBS-4 Gate):**
   - Verifies `kdebug_trace(APPSDBG_CODE(DBG_APP_SIGNPOST, 0x42) | DBG_FUNC_NONE, 0x11, 0x22, 0x33, 0x44)` is captured via `ktrace.framework` (`KERN_KDSET_TYPEFILTER` + `KERN_KDREADTR`) with exact args and `tid` on both `arm64` and `amd64`.
   - Runs `fs_usage -w <self_pid>` while performing `open`/`write`/`fsync`/`unlink` on a temp file and verifies VFS events appear.
   - Runs `sc_usage -l -t 1 <self_pid>`, `latency -m -t 1`, and `powermetrics -n 1 -f json --samplers cpu_power,tasks,disk,network`, validating well-formed JSON output and non-zero `proc_pid_rusage` counters.
   - Runs `sysdiagnose -b -f /tmp/sd_test` and verifies the resulting `.tar.gz` contains `system_logs.logarchive`, `spindump.txt`, and `powermetrics.json`.

---

## 7. Proposed Work-Package Breakdown (`P8-OBS-1`..`4`)

All four work packages are strictly file-disjoint from one another and from `P8-DEV-3`, `P8-APP-1`, `P8-APP-2`, and `P8-APPS-5`.

| WP ID | Scope & Deliverables | Owned Paths (Disjoint) | Dependencies | Upstream / License | Acceptance Gate |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **`P8-OBS-1`** | **Unified Logging Stack:** Fix `libsystem_trace` (`%@`, `os_signpost_type_t`, `_os_log_pack_*`, `os_activity` metadata, lock-free MPSC ring + drop counters, owner `<private>` policy); upgrade `logd` to ELOG v2 + 16 MiB ring + zstd-blocked segments + SQLite WAL block index + non-blocking stream fan-out; unify `/dev/klog` & `/var/run/syslog`; build `Frameworks/OSLog.framework` & `/usr/bin/log`. | `Libraries/Libsystem/libsystem_trace/*`<br>`CoreServices/logd/*`<br>`BSD/usr.sbin/syslogd/com.apple.syslogd.plist`<br>`Frameworks/OSLog/*`<br>`BSD/usr.bin/log/*` | In-tree `BSD/lib/libsqlite3`, `BSD/lib/libzstd`; optional `P8-APP-2` XPC seam | In-tree `libsqlite3` (PD), `libzstd` (`BSD-3-Clause`), EdenOS `MPL-2.0` | `obs_oslog_signpost_parity.m` passes on `arm64` + `amd64`; `< 5 ms` p99 stream latency; `0` `/dev/klog` `EBUSY` races; `Console.app` (`P8-APPS-5`) consumes `OSLogStore`. |
| **`P8-OBS-2`** | **`CoreSymbolication.framework`:** Implement Darwin `CSTypeRef` / `CSSymbolicator*` / `CSSymbolOwner*` / `CSSymbol*` / `CSSourceInfo*` C ABI with Mach-O fast path (`LC_SYMTAB`, `LC_FUNCTION_STARTS`, `LC_UUID`, `dyld_shared_cache` local symbols) + `.dSYM` UUID lookup + in-tree LLVM `DebugInfoDWARF`/`Symbolize`/`Object` + C++/Swift demangling. | `PrivateFrameworks/CoreSymbolication/*` | In-tree `Developer/Default.xctoolchain/llvm` (`DebugInfoDWARF`, `Symbolize`, `Object`, `libunwind`, `libcxxabi`) | LLVM `swift-6.0-RELEASE` (`Apache-2.0 WITH LLVM-exception`), wrapper `MPL-2.0` | `CoreSymbolication` unit & `obs_reportcrash_symbolication_parity.c` (Test C) pass on `arm64` + `amd64` for unstripped, stripped+`.dSYM`, C++, and Swift symbols; linkable by `P8-DEV-3` `atos`/`sample`. |
| **`P8-OBS-3`** | **`ReportCrash` `.ips` v2 & `spindump`:** Upgrade `ReportCrash` for full `kcdata`, dynamic image list + `LC_UUID`, `__DATA,__crash_info` (`crashreporter_annotations_t`), all-thread capture, `arm64` PAC strip + `libunwind` hybrid unwinding, `CoreSymbolication` resolution, `.ips` JSON v2 to `/Library/Logs/DiagnosticReports/` & `~/Library/Logs/DiagnosticReports/`; implement `/usr/bin/spindump`. | `CoreServices/ReportCrash/*`<br>`BSD/include/CrashReporterClient.h`<br>`BSD/usr.bin/spindump/*` | `P8-OBS-2` (`CoreSymbolication.framework`), `P8-OBS-1` (`os_log` fault emission), XNU `corpse.c` | In-tree XNU (`APSL-2.0`), `libunwind` (`Apache-2.0 WITH LLVM-exception`), `ReportCrash`/`spindump` (`MPL-2.0`) | `obs_reportcrash_symbolication_parity.c` (Tests A, B, C) passes on `arm64` + `amd64`; Crashpad (`P8-APP-1`) task-port coexistence verified; `.ips` v2 schema valid. |
| **`P8-OBS-4`** | **Kernel Tracing (`kdebug`) & Telemetry Suite:** Enable `options KDEBUG` in `MASTER.arm64.qemu_virt` and `MASTER.x86_64`; add FREEDOM `kern.ktrace.allow_wheel`; implement `PrivateFrameworks/ktrace.framework`, `/usr/share/misc/trace.codes`, shared `Libraries/libedentelemetry/`, and `/usr/bin/{fs_usage,sc_usage,latency,powermetrics,sysdiagnose}`. | `Kernel/xnu/config/MASTER.arm64.qemu_virt`<br>`Kernel/xnu/config/MASTER.x86_64`<br>`Kernel/xnu/bsd/kern/kern_ktrace.c`<br>`PrivateFrameworks/ktrace/*`<br>`Libraries/libedentelemetry/*`<br>`BSD/usr.bin/{fs_usage,sc_usage,latency,powermetrics,sysdiagnose}/*`<br>`BSD/share/misc/trace.codes` | `P8-OBS-1` (`log collect`), `P8-OBS-2` (`CoreSymbolication`), `P8-OBS-3` (`spindump`), in-tree `libarchive` + `libzstd` | XNU (`APSL-2.0`), `libarchive` (`BSD-2-Clause`), `libzstd` (`BSD-3-Clause`), CLIs & `libedentelemetry` (`MPL-2.0`) | `obs_kdebug_telemetry_parity.c` passes on `arm64` + `amd64`; `Pulse.app` (`P8-APPS-5`) consumes `libedentelemetry.dylib`; zero GPL/AGPL dependencies. |
