# Research Track #53: Darwin PID 1 (`launchd`), Modern `launchctl` Domains, `xpcproxy`, `notifyd`, `opendirectoryd` & Core System Daemon Plane Architecture

- **Track:** Research Track #53 (Read-Only Engineering Audit & Architecture Specification)
- **Target Repository:** `/Users/ariya/eden-os/EdenOS`
- **Date:** 2026-12-21
- **Policy Constraints:** Dual-Arch Parity (`arm64` HVF + `amd64` TCG), Compiled Languages Only (C / C++ / Objective-C / Swift / Denim; zero Rust/Go/Zig/Nim), Upstream-First & Zero GPL/LGPL (`APSL-2.0`, `MIT`, `BSD`, `Apache-2.0`, `MPL-2.0`), FREEDOM / Privacy / Opt-In-by-Default (zero lockdown/SIP/AMFI/TCC blocks; zero default telemetry/cloud/background downloads).
- **Prior Research Built Upon (Zero Duplication):**
  - `Docs/research/system-performance-boot-memory-compositor-architecture.md` (`P8-PERF-1` lazy daemon activation, `0.212s` cold boot, `JetsamProperties`/`ProcessType` via `memorystatus_control()`)
  - `Docs/research/security-auth-pam-fde-firewall-architecture.md` (`P8-SEC-*` `opendirectoryd` auth/PAM/Argon2id+PBKDF2-SHA512 design & `/var/db/dslocal/nodes/Default` layout)
  - `Docs/research/app-extensions-pluginkit-servicemanagement-sharing-architecture.md` (`SMAppService` / `SMLoginItemSetEnabled` / `pluginkit` architecture)
  - `Docs/research/foundation-corefoundation-xpc-runtime-architecture.md` (`libxpc` wire protocol & `CoreFoundation` runtime)
  - `Docs/research/networking-bonjour-security-keychain-architecture.md` (`P8-NET-2` `configd` & `mDNSResponder`)

---

## 1. Executive Summary & Architectural Verdict

EdenOS already possesses a surprisingly capable Darwin PID 1 and notification foundation: Apple OSS 10.9-era `launchd` (`Apache-2.0`) augmented with an `MPL-2.0` XPC pipe domain shim (`BSD/sbin/launchd/b14xpc.c`), `P8-PERF-1` lazy activation and `JetsamProperties`, Apple Libnotify-241 `notifyd` + `libsystem_notify` + `notifyutil` wired into `libSystem.B.dylib`, a clean-room `BSD-2-Clause` `distnoted` broker wired into `CoreFoundation`/`Foundation`, and an initial `ServiceManagement.framework`.

However, running real macOS 12–15 applications, Homebrew (`brew services`), Electron/WebKit/AppKit helper bundles, and multi-user/CLI directory tools (`dscl`, `dsmemberutil`, `id`, `sudo`) hits **six structural gaps** in the core system daemon plane:

1. **Collapsed `launchd` Domain Model & Volatile State:** `b14_resolve_domain()` (`BSD/sbin/launchd/b14xpc.c:340-346`) only isolates `gui/<uid>` (`type == 8`); `user/<uid>`, `login/<asid>`, and `pid/<pid>` silently collapse into `root_jobmgr` (`system`). `b14_disabled` (`b14xpc.c:114-127`) is purely in-memory (lost on reboot and unchecked during `bootstrap`), and `B14_ROUTINE_SPAWN_XPC_SERVICE` (`0x340`, `b14xpc.c:518-568`) spawns bundled `.xpc` services as `root` in the `system` domain.
2. **Legacy `launchctl` Missing Modern Subcommands:** `BSD/bin/launchctl/Makefile:15,46` still builds `BSD/old-launchd/support/launchctl.c` with partial `b14_*` patches (`bootstrap`, `bootout`, `print`), missing `enable`, `disable`, `kickstart [-k] [-p]`, `print-disabled`, `blame`, `procinfo`, `kill`, `plist`, and `uncache`—breaking `brew services` and modern installers. `ServiceManagement.m:135-154,275,299` still shells out to deprecated `launchctl load`/`unload`.
3. **Missing `xpcproxy`, Broken Binary-Plist `.xpc` Discovery, and Stubbed `xpc_activity` / `LaunchEvents`:** `/usr/libexec/xpcproxy` does not exist. `xpc_find_service_executable()` (`Libraries/Libsystem/libxpc/xpc_connection.c:1318-1370`) uses an XML-only `strstr` parser (breaks on `bplist00`) and misses `.framework/Versions/A/XPCServices/*.xpc`. `xpc_activity_register()` (`c3_impl.c:935-980`) has no scheduler, `launch_activate_socket()` (`d7_exports.c:189-198`) returns `ESRCH` unconditionally, and `xpc_set_event_stream_handler()` (`d7_exports.c:208-215`) is a no-op.
4. **`notifyd` Plist Race & Entitlement Gating:** While `notifyd` and `libsystem_notify`'s `apple.shm.notification_center` shared-memory fast path are compiled into `bmake world`, `BSD/usr.sbin/notifyd/Makefile:49` overwrites `SystemLibrary/LaunchDaemons/com.apple.notifyd.plist` with a conflicting upstream plist (`JetsamPriority: -1000`, no `RunAtLoad`), and `notify_proc.c:402,443,1065,1111` gates reserved prefixes on Apple private entitlements (`has_root_entitlement()`).
5. **Unwired Local Directory Plane (`DS_AVAILABLE` Disabled):** `Libraries/Libsystem/libsystem_info/makefile:140` explicitly disables `-DDS_AVAILABLE`, compiling out `ds_module.c` and `membership.c`. `opendirectoryd`, `dscl`, and `dsmemberutil` do not exist, and `Frameworks/OpenDirectory` is not built in `Frameworks/Makefile:10-28`.
6. **Single-Broker `distnoted` Session Leakage & Missing Minimal `UserEventAgent`:** `CoreServices/distnoted/main.c:297-305` binds both `@1v3` (daemon) and `@Uv3` (agent) into one unisolated `dn_broker_t` (leaking notifications across UIDs/sessions), uses a custom `"op"` XPC schema incompatible with unmodified Apple `CoreFoundation` clients, and lacks a `LaunchAgents` plist. `UserEventAgent` is absent.

### Architectural Verdict
- **Evolve in-tree `BSD/sbin/launchd` (DO NOT rewrite PID 1 from scratch):** `BSD/sbin/launchd/core.c` already implements `EVFILT_VNODE` `WatchPaths`/`QueueDirectories`, `StartCalendarInterval`, `KeepAlive` predicates, `ThrottleInterval`, `ExitTimeOut`, `EnableTransactions`, `JetsamProperties`, and `P8-PERF-1`'s `0.212s` cold boot. Extending `b14xpc.c` + `core.c` with full domain isolation (`user/<uid>`, `login/<asid>`, `pid/<pid>`), persistent `disabled*.plist`, and `xpcproxy` handoff achieves macOS 12–15 parity at a fraction of the risk while preserving `P8-PERF-1` boot speed.
- **Retire `BSD/old-launchd/`:** Move `launchctl.c` into `BSD/bin/launchctl/`, remove the stale `-I.../BSD/old-launchd/liblaunch` include from `BSD/sbin/launchd/Makefile:29` (use `Libraries/Libsystem/liblaunch`), and delete `BSD/old-launchd/`.
- **Build `xpcproxy` (C, `BSD-2-Clause`/`MPL-2.0`), `opendirectoryd` + `dscl` + `dsmemberutil` (C/ObjC, `MPL-2.0`, coordinating with `P8-SEC-*`), and a minimal lazy `UserEventAgent` (C, `MPL-2.0`, strictly opt-in local plugins).**
- **Ship in 6 strictly file-disjoint work packages (`P8-DAEMON-1` through `P8-DAEMON-6`)** gated on dual-arch (`arm64` HVF + `amd64` TCG) parity.

---

## 2. Current EdenOS Codebase Audit (`file:line` Matrix)

| Pillar | Component | Exact EdenOS Path & Lines | Build Status (`bmake world`) | Current State & Exact Gaps |
| :--- | :--- | :--- | :--- | :--- |
| **1. `launchd`** | PID 1 Core & Boot | `BSD/sbin/launchd/launchd.c:4-18,324`; `core.c:4755,5025-5026`; `Makefile:29-35` | Built (`BSD/sbin/Makefile:15`) | Apple OSS 10.9 `Apache-2.0` base. `P8-PERF-1` lazy boot & `memorystatus_control()` landed. `-DHAVE_SANDBOX=0 -DHAVE_QUARANTINE=0`. Still includes `-I.../BSD/old-launchd/liblaunch`. |
| **1. `launchd`** | XPC Pipe Domain Shim | `BSD/sbin/launchd/b14xpc.c:114-127,267-275,340-346,454-465,518-568,579`; `runtime.c:1142-1166`; `core.c:12731-12917` | Built | Handles 9 XPC routines (`0x2be`, `0x2c4`, `0x320`, `0x321`, `0x328`, `0x329`, `0x32f`, `0x33c`, `0x340`). **Gaps:** only `gui/<uid>` isolated; `user/<uid>`, `login/<asid>`, `pid/<pid>` collapse to `root_jobmgr`; `b14_disabled` not persisted & ignored by `bootstrap`; `0x340` spawns `.xpc` as root in `system`; `kickstart` ignores `-p`; unconditionally prints `B14PIPE` to `/dev/console`. |
| **1. `launchd`** | Job Lifecycle & Spawn | `BSD/sbin/launchd/core.c:514,543,1039-1056,1098-1114,2643-2645,2924-2934,3117-3195,4357-4366,4620-4636,4820-5026,5320-5560,5990-6130,6477-6565,7920-7960,8020-8118,9187-9192` | Built | Has `WatchPaths`, `QueueDirectories`, `StartInterval`, `StartCalendarInterval`, `KeepAlive` predicates, `ThrottleInterval`, `ExitTimeOut`, `EnableTransactions`, `posix_spawn` attrs, `eventsystem`. **Gaps:** no `POSIX_SPAWN_CLOEXEC_DEFAULT`; `audit_session_self`/`join` `#ifdef notyet` (`core.c:9187-9192`); `job_postfork_become_user()` falls back to `gid=20`/`/var/root` (`core.c:5358`). |
| **1. `launchd`** | Legacy Duplicate Tree | `BSD/old-launchd/` (`src/core.c` 328 KB vs `BSD/sbin/launchd/core.c` 358 KB) | Partial (source for `launchctl`) | Referenced only by `BSD/bin/launchctl/Makefile:15` and `BSD/sbin/launchd/Makefile:29`. Must be retired. |
| **1. `launchd`** | `launchproxy` | `BSD/libexec/launchproxy/launchproxy.c:1-233` | **NOT built** (`BSD/Makefile:1-16`) | Apple OSS `Apache-2.0` inetd socket-to-stdio trampoline. Needs wiring into `BSD/Makefile` if `inetdCompatibility` is supported. |
| **2. `launchctl`** | CLI & Domain Parser | `BSD/bin/launchctl/Makefile:15,46`; `BSD/old-launchd/support/launchctl.c:243-277,1671-1715,1866-1878` | Built (`BSD/bin/Makefile:14`) | Has legacy cmds + `bootstrap`, `bootout`, `print`. **Missing:** `enable`, `disable`, `kickstart [-k] [-p]`, `print-disabled`, `blame`, `procinfo`, `kill`, `plist`, `uncache`, `attach`, `config`. `b14_parse_domain_target()` omits `login/<asid>`, `pid/<pid>`. |
| **2. `ServiceMgmt`** | `ServiceManagement.framework` | `Frameworks/ServiceManagement/ServiceManagement.m:135-154,168-171,275,299,312-429` | Leaf Makefile | Implements `SMJobSubmit`, `SMJobRemove`, `SMJobBless`, `SMLoginItemSetEnabled`, `SMAppService`. **Gap:** shells out to legacy `launchctl load`/`unload` instead of `bootstrap`/`bootout` XPC pipe; login items stored in custom `org.edenos.ServiceManagement.loginItems.plist`. |
| **3. `xpcproxy`** | `.xpc` Discovery & Proxy | `Libraries/Libsystem/libxpc/xpc_connection.c:1218-1275,1278-1440,1470-1536`; `BSD/sbin/launchd/core.c:4849` | Built (`libxpc` in `Libraries/Libsystem/Makefile:72-86`) | **No `/usr/libexec/xpcproxy` binary.** `xpc_find_service_executable()` only scans `*.app/Contents/XPCServices/*.xpc` (no `.framework`), uses XML-only `strstr` (fails on `bplist00`), spawns via `0x340` into `system` domain as root, polls `xt_lookup` up to 10s (200×50ms). |
| **3. `xpc_activity`** | Scheduler & Sockets & Events | `Libraries/Libsystem/libxpc/c3_impl.c:21-98,875-1097`; `c3_stubs.c:228-235`; `d7_exports.c:189-215` | Built (`libxpc`) | 60+ `XPC_ACTIVITY_*` keys exported, but `xpc_activity_register()` has **no scheduler** (`c3_impl.c:979`), `should_defer()` only checks `state == 0` (`c3_impl.c:1036-1042`), 8 SPIs stubbed (`c3_stubs.c:228-235`). `launch_activate_socket()` returns `3` (`ESRCH`) (`d7_exports.c:189-198`). `xpc_set_event_stream_handler()` is a no-op (`d7_exports.c:208-215`). |
| **4. `notifyd`** | Daemon & Client & CLI | `BSD/usr.sbin/notifyd/{Makefile:49,notifyd.c:916,1244-1257,1303,notify_proc.c:402,443,1065,1111,com.apple.notifyd.plist,notify.conf.MacOSX}`; `SystemLibrary/LaunchDaemons/com.apple.notifyd.plist`; `Libraries/Libsystem/libsystem_notify/{Makefile,notify_client.c:776,1922,3175-3287,3529,3651,libnotify.c:114,120}`; `BSD/usr.bin/notifyutil/notifyutil.c` | All 3 built (`BSD/usr.sbin/Makefile:8`, `Libraries/Libsystem/Makefile:72-86`, `BSD/usr.bin/Makefile:17`) | Full Apple Libnotify-241 (`APSL-2.0`) with `apple.shm.notification_center` shm fast path, Mach/dispatch/fd/signal delivery, 64-bit state. **Gaps:** plist race between `BSD/usr.sbin/notifyd/Makefile:49` and `SystemLibrary/LaunchDaemons/com.apple.notifyd.plist`; `has_root_entitlement()` check in `notify_proc.c` blocks non-entitled owner processes; missing standard macOS reserved keys in `notify.conf`. |
| **5. `opendirectoryd`** | Directory Daemon, Framework, `libsystem_info`, CLIs | `Libraries/Libsystem/libsystem_info/{makefile:140,lookup.subproj/ds_module.c:24,180-182,291-312,lookup.subproj/search_module.c:1037,membership.subproj/membership.c:36,667-706}`; `Frameworks/{OpenDirectory,DirectoryService}/`; `CoreServices/loginwindow/loginwindow.c:584-631,668-711` | `libsystem_info` built **without** `-DDS_AVAILABLE`; `OpenDirectory`/`DirectoryService` **NOT built** (`Frameworks/Makefile:10-28`) | `ds_module.c` and `membership.c` compiled out (`makefile:140`). No `opendirectoryd`, `dscl`, or `dsmemberutil`. `loginwindow.c` reads `/etc/eden-passwd` & `/etc/master.passwd` directly. |
| **6. `distnoted` & `UEA`** | Distributed Notifications & Event Host | `CoreServices/distnoted/{Makefile:6,broker.h:28-39,main.c:72-77,166-243,297-305,com.apple.distnoted.xpc.agent.plist}`; `SystemLibrary/LaunchDaemons/com.apple.distnoted.xpc.daemon.plist`; `Frameworks/CoreFoundation/F16CFDistClient.c:5-30,165`; `Frameworks/Foundation/NSDistributedNotificationCenter.m:240-520` | Leaf Makefile only (`BUILD_DIR=/tmp/...`); **not** in `CoreServices/Makefile:15-40`; no `LaunchAgents` plist | Clean-room `BSD-2-Clause` broker with full `Drop`/`Coalesce`/`Hold`/`DeliverImmediately` & CF/Foundation client wiring. **Gaps:** `@1v3` & `@Uv3` share one unisolated `dn_broker_t` (cross-UID leak); custom `"op"` wire format differs from Apple binary `CFDistNote` wire protocol; no `UserEventAgent` exists. |

---

## 3. Deep Technical Analysis (Pillars 1–6)

### Pillar 1 — Modern `launchd` (PID 1) & XPC-Native Domain Model

#### 1.1 Apple's 5-Tier Domain Hierarchy & Bootstrap Port Isolation
On macOS 12–15, `launchd` organizes every job and Mach bootstrap namespace into a strict tree of **domains**, identified by `(uint64_t type, uint64_t handle)` in XPC pipe messages (`Libraries/Libsystem/libxpc/xpc/launchd.h`):

| Domain Target | Type ID | Handle | Parent Domain | Mach Bootstrap Namespace (`bootstrap_port`) | Lifecycle & Teardown |
| :--- | :---: | :--- | :--- | :--- | :--- |
| `system` | `1` | `0` | *(root)* | Global `root_jobmgr->jm_port`; visible to all child domains for lookup, writable only by `system` jobs. | Boot to shutdown/reboot. |
| `user/<uid>` | `2` | `uid_t` | `system` | Per-UID background domain (`LimitLoadToSessionType: Background`). Survives GUI logout if `KeepAlive` or background jobs active. | Created on first login/bootstrap for `<uid>`; torn down on explicit `bootout user/<uid>` or shutdown. |
| `login/<asid>` | `3` | `au_asid_t` | `system` | Pre-login / `LoginWindow` security audit session (`LimitLoadToSessionType: LoginWindow`). | Created per loginwindow session; torn down when GUI session replaces it. |
| `pid/<pid>` | `5` | `pid_t` | Caller's domain (`gui/<uid>` or `system`) | Private per-process XPC service domain. Bundled `.xpc` services spawned for `<pid>` register here so sibling apps cannot see or hijack them. | Created lazily on first `.xpc` lookup by `<pid>`; auto-reaped via `EVFILT_PROC` (`NOTE_EXIT`) when `<pid>` exits. |
| `gui/<uid>` | `8` | `uid_t` | `user/<uid>` (fallback `system`) | Per-UID Aqua graphical session (`LimitLoadToSessionType: Aqua`). Hosts Dock, SystemUIServer, `distnoted` agent, user `LaunchAgents`. | Created by `loginwindow` on login; synchronously torn down on logout (`jobmgr_b14_bootout_gui_domain()`, `core.c:12891-12917`). |

**Exact Gap in EdenOS `BSD/sbin/launchd/`:**
- `jobmgr_b14_find_gui_domain()` (`core.c:12731-12762`) creates a child `jobmgr_t` with `shortdesc = "gui"`, `req_euid = uid`, and its own `jm_port`—proving `core.c`'s `jobmgr_new()` tree already supports isolated Mach bootstrap ports!
- However, `b14_resolve_domain()` (`b14xpc.c:340-346`) ignores `type == 2` (`user/<uid>`), `type == 3` (`login/<asid>`), and `type == 5` (`pid/<pid>`), returning `root_jobmgr`.
- **Required Fix:** Generalize `jobmgr_b14_find_gui_domain()` into `jobmgr_b14_find_or_create_domain(uint64_t type, uint64_t handle, bool create)` with parent chaining (`gui/<uid>` → `user/<uid>` → `system`; `pid/<pid>` → caller's `jobmgr_t`), and attach an `EVFILT_PROC` (`NOTE_EXIT`) watcher to every `pid/<pid>` domain so all private `.xpc` helpers are torn down cleanly when the host app exits.

#### 1.2 `posix_spawn` Attributes, `CLOEXEC`, Graceful Shutdown & Job Predicates
`BSD/sbin/launchd/core.c` already implements the majority of Apple's job specification:
- **Scheduling & Triggers:** `WatchPaths` & `QueueDirectories` via `EVFILT_VNODE` (`core.c:514,543,3117-3195,8030-8052`), `StartInterval` (`core.c:2924-2934`), `StartCalendarInterval` (`core.c:5990-6130`), `ThrottleInterval` (`core.c:4620-4636`), and `KeepAlive` predicates (`SuccessfulExit`, `Crashed`, `PathState`, `OtherJobEnabled`, `OtherJobActive`, `NetworkState`, `AfterInitialDemand` at `core.c:6477-6565,7920-7960`).
- **Resource & Credential Plumbing:** `ProcessType`, `JetsamProperties` (`memorystatus_control()` at `core.c:4755`), `Nice`, `LowPriorityIO`, `RootDirectory`, `WorkingDirectory`, `UserName`/`GroupName`, `InitGroups`, `Umask`, `EnvironmentVariables` (`core.c:4820-5026,5320-5560`), `EnableTransactions` (`core.c:2643-2645`), and `ExitTimeOut` `SIGTERM`→`SIGKILL` (`core.c:1039-1056,4357-4366`; plus synchronous 350ms+500ms domain teardown in `b14_teardown_jobs_sync()` at `core.c:12793-12875`).
- **Remaining Gaps to Close:**
  1. **`POSIX_SPAWN_CLOEXEC_DEFAULT`:** Ensure child spawns set `POSIX_SPAWN_CLOEXEC_DEFAULT` (or close all fds > 2 except explicitly inherited `Sockets` / `Standard{In,Out,Error}Path`) so `launchd`'s internal kqueue/pipe/audit fds never leak into daemons.
  2. **`Sockets` + `launch_activate_socket()`:** `core.c:1098-1114` already binds inet/unix `Sockets` and passes them in `LAUNCH_KEY_CHECKIN`, but `Libraries/Libsystem/libxpc/d7_exports.c:189-198` stubs `launch_activate_socket()` to return `ESRCH`. Implement `launch_activate_socket(const char *name, int **fds, size_t *cnt)` in `libxpc` by caching the `LAUNCH_KEY_CHECKIN` `LAUNCH_JOBKEY_SOCKETS` fd array (using `dispatch_once`) and duplicating/returning the matching socket fds.
  3. **Audit Sessions:** `core.c:9187-9192` has `audit_session_self()` / `audit_session_join()` disabled behind `#ifdef notyet`. Wire `au_asid_t` tracking into `jobmgr_t` so `login/<asid>` and `gui/<uid>` sessions have deterministic session IDs for `distnoted`, `opendirectoryd`, and `loginwindow`.
  4. **Console Spam Removal:** Gate `b14_console_note("B14PIPE ...")` (`b14xpc.c:579`) behind `b14_trace_enabled()` (off by default) to avoid serializing every XPC pipe call onto `/dev/console`.
  5. **Retire `BSD/old-launchd/`:** Move `BSD/old-launchd/support/launchctl.c` to `BSD/bin/launchctl/launchctl.c`, point `BSD/sbin/launchd/Makefile:29` at `Libraries/Libsystem/liblaunch`, and delete `BSD/old-launchd/` (eliminating 328 KB of duplicate stale `core.c` source).

---

### Pillar 2 — Modern `launchctl` CLI & `ServiceManagement` / `brew services` Compatibility

#### 2.1 Modern `launchctl` Subcommand & XPC Pipe Routine Matrix
Real macOS installers, `brew services`, and developer workflows rely on modern domain-targeted `launchctl` subcommands. Extending `b14xpc.c` and `BSD/bin/launchctl/launchctl.c` requires the following routine table (preserving all existing `b14xpc.c:267-275` routine IDs and legacy `load`/`unload`/`list`/`start`/`stop`):

| Subcommand | Target Grammar | XPC Pipe Routine ID | Persistence / Side Effect | Standard Exit Codes |
| :--- | :--- | :---: | :--- | :--- |
| `bootstrap <domain> <plist>` | `system`, `gui/<uid>`, `user/<uid>`, `login/<asid>` | `0x320` (exists) | Checks `disabled*.plist` first; imports & dispatches job into target `jobmgr_t`. | `0` OK; `3` (`ESRCH`) no domain; `5` (`EIO`) parse/spawn err; `37` (`EALREADY`) already loaded; `125` (`EDISABLED`) disabled. |
| `bootout <domain> [plist\|service]` | `<domain>` or `<domain>/<label>` | `0x321` (exists) | Sync `SIGTERM`→`SIGKILL` teardown (`core.c:12793`), removes job or entire domain. | `0` OK; `3` (`ESRCH`) not found; `113` (`ENOTFOUND`) service missing. |
| `enable <service-target>` | `<domain>/<label>` | `0x328` (exists in `b14xpc.c`, **missing in CLI**) | Clears disabled bit in `/var/db/com.apple.xpc.launchd/disabled[.<uid>].plist`. | `0` OK; `64` (`EX_USAGE`) bad target. |
| `disable <service-target>` | `<domain>/<label>` | `0x329` (exists in `b14xpc.c`, **missing in CLI**) | Persists `label = true` in `/var/db/com.apple.xpc.launchd/disabled[.<uid>].plist`. **Never** refuses system labels (FREEDOM). | `0` OK; `64` (`EX_USAGE`). |
| `kickstart [-k] [-p] <service>` | `<domain>/<label>` | `0x2be` (exists; **add `-p` PID reply + CLI**) | `-k` kills running instance first; `-p` returns spawned `pid` in reply dict (`"pid"` int64) and prints `service spawned with pid: <N>`. | `0` OK; `113` service not found. |
| `print <domain\|service>` | `<domain>` or `<domain>/<label>` | `0x33c` / `0x2c4` (exists) | Prints domain/service state, PID, `path`, `program`, `endpoints`, `last exit code`, `state = running\|waiting`. | `0` OK; `113` not found. |
| `print-disabled <domain>` | `system`, `gui/<uid>`, `user/<uid>` | `0x33d` (new) | Prints `disabled services = { "label" => enabled\|disabled }` from persisted store. | `0` OK. |
| `blame <service>` | `<domain>/<label>` | `0x2c5` (new) | Prints human-readable spawn reason (`ipc (mach)`, `keepalive`, `runatload`, `manual`, `watchpath`, `timer`). | `0` OK; `113` not found. |
| `procinfo <pid>` | `<pid>` | `0x2c6` (new) | Prints owning domain, job label, UID/GID, jetsam priority/limit, `ProcessType`. | `0` OK; `3` (`ESRCH`). |
| `kill <sig> <service>` | `<domain>/<label>` | `0x2bf` (new) | Sends named/numeric signal (`SIGTERM`, `HUP`, `9`, etc.) to active job PID. | `0` OK; `3`/`113`. |
| `plist <segment,section> <macho>` | binary path | *(local CLI)* | Reads `__TEXT,__launchd_plist` section from Mach-O binary (`arm64`/`amd64` fat/thin) and prints plist. | `0` OK; `1` missing. |
| `uncache <service>` | `<domain>/<label>` | `0x32a` (new) | Invalidates cached bundle/plist state for `<service>`. | `0` OK. |

#### 2.2 Persistent `disabled.plist` Storage
- **System domain:** `/var/db/com.apple.xpc.launchd/disabled.plist` (XML plist dictionary `<string>label</string><true/>` or `<false/>`, atomic write via `rename(2)`).
- **Per-user domains (`user/<uid>`, `gui/<uid>`):** `/var/db/com.apple.xpc.launchd/disabled.<uid>.plist`.
- **Load-time precedence:** `launchd` loads `disabled.plist` on boot (before scanning `/System/Library/LaunchDaemons` and `/Library/LaunchDaemons`) and `disabled.<uid>.plist` when creating `user/<uid>` or `gui/<uid>`. An explicit override in `disabled*.plist` takes precedence over the `<key>Disabled</key>` key inside the job's `.plist` (matching macOS `launchd` semantics).

#### 2.3 `ServiceManagement.framework` (`SMAppService` & `SMLoginItemSetEnabled`)
`Frameworks/ServiceManagement/ServiceManagement.m` already implements `SMAppService`, `SMLoginItemSetEnabled`, `SMJobSubmit`, `SMJobRemove`, and `SMJobBless`, but currently shells out to deprecated `launchctl load` / `unload` (`ServiceManagement.m:135-154,275,299`).
- **Upgrade:** Switch `ServiceManagement.m` to call `launchd` directly via `xpc_pipe_routine()` (or `launchctl bootstrap gui/<uid>` / `bootout gui/<uid>/<label>` for agents & login items, `system` for daemons), honoring `disabled.<uid>.plist`.
- **FREEDOM Rule:** `SMAppService.status` returns `SMAppServiceStatusEnabled` immediately upon `registerAndReturnError:` (never blocking on `SMAppServiceStatusRequiresApproval` or Gatekeeper/notarization prompts). Users can inspect and disable any registered item via `launchctl disable` or System Settings.

---

### Pillar 3 — `xpcproxy`, Bundled `.xpc` Services, `xpc_activity` & `LaunchEvents`

#### 3.1 Bundled `.xpc` Discovery & `/usr/libexec/xpcproxy` Architecture
Real macOS apps (WebKit/Safari, Chromium/Electron, SwiftUI/AppKit helpers, QuickLook, AudioUnits) embed `.xpc` bundles inside both:
1. `<App>.app/Contents/XPCServices/*.xpc`
2. `<Framework>.framework/Versions/A/XPCServices/*.xpc` (for every loaded framework image in the caller's process, discoverable via `_dyld_image_count()` / `_dyld_get_image_name()`, or via `NSBundle.allFrameworks`)

**Why Current EdenOS Discovery & Spawning Fails (`xpc_connection.c:1218-1440`):**
- `xpc_plist_get_string()` (`xpc_connection.c:1218-1275`) uses `strstr("<key>CFBundleIdentifier</key>")` — completely fails on binary plists (`bplist00`), which Xcode produces by default.
- Only scans `*.app/Contents/XPCServices` (misses framework-embedded `.xpc` bundles).
- Spawns via `0x340` into `root_jobmgr` (`system` domain as `root`!), breaking multi-app isolation and user `$HOME`/UID expectations, then polls `xt_lookup` for up to 10 seconds (`200 × 50ms`).

**Target Architecture:**
1. **Binary + XML Plist Parsing in `libxpc`:** Replace `xpc_plist_get_string()` with a lightweight `bplist00` + XML plist reader (or call `CFPropertyListCreateWithData` when CoreFoundation is loaded, with a self-contained C `bplist00`+XML fallback in `libxpc` so pure-C binaries don't pull in CF). Read `CFBundleIdentifier`, `CFBundleExecutable`, and the `XPCService` dictionary (`ServiceType`: `Application` [default, per-caller `pid/<pid>` domain] vs `User` [`gui/<uid>` domain]; `JoinExistingSession`; `RunLoopType`; `EnvironmentVariables`).
2. **Per-Caller `pid/<pid>` Domain + `/usr/libexec/xpcproxy`:**
   - When `xpc_connection_create(service_name, q)` cannot find `service_name` in the caller's bootstrap port, `libxpc` sends `B14_ROUTINE_SPAWN_XPC_SERVICE` (`0x340`) with `{ "name": service_name, "path": exec_path, "service_type": "Application"|"User", "env": {...} }`.
   - `launchd` verifies the caller's audit token (`pid`, `uid`, `gid`, `asid`), creates/reuses `pid/<caller_pid>` (for `Application`) or `gui/<caller_uid>` (for `User`), pre-allocates the Mach service receive right in that domain's bootstrap port (eliminating the 10-second `xt_lookup` polling loop!), and spawns `/usr/libexec/xpcproxy <label> <domain_type> <exec_path>`.
   - **`/usr/libexec/xpcproxy`** (compact C binary, `MPL-2.0`, `< 400` LOC):
     - Runs as the caller's `uid`/`gid` (set by `launchd` via `posix_spawn` / `setuid`/`setgid`), never as `root` for user apps.
     - Applies `XPCService` plist environment variables, `WorkingDirectory`, `Umask`, `ProcessType`, and `JetsamProperties`.
     - **FREEDOM:** Explicitly parses and ignores `CodeSigning`, `Entitlements`, `LaunchConstraints`, and `_SandboxProfile` — **never** calls `sandbox_init` or AMFI rejection; `execve()`s the target `.xpc/Contents/MacOS/<CFBundleExecutable>` cleanly regardless of signing status.

#### 3.2 `xpc_activity` Scheduler & Criteria Specification
`Libraries/Libsystem/libxpc/c3_impl.c:21-98` already exports all 60+ `XPC_ACTIVITY_*` keys, but `xpc_activity_register()` (`c3_impl.c:935-980`) is unscheduled.
- **Criteria to Support:** `XPC_ACTIVITY_INTERVAL`, `XPC_ACTIVITY_DELAY`, `XPC_ACTIVITY_GRACE_PERIOD`, `XPC_ACTIVITY_REPEATING`, `XPC_ACTIVITY_PRIORITY` (`MAINTENANCE` vs `UTILITY`), `XPC_ACTIVITY_ALLOW_BATTERY`, `XPC_ACTIVITY_REQUIRE_SCREEN_SLEEP`, `XPC_ACTIVITY_REQUIRE_NETWORK_CONNECTIVITY`, `XPC_ACTIVITY_COMMUNICATES_WITH_PARENT`.
- **State Machine (`xpc_activity_state_t`):**
  - `CHECK_IN` (`0`) → `WAIT` (`1`) → `RUN` (`2`) → `DEFER` (`3`) / `CONTINUE` (`4`) / `DONE` (`5`).
- **Implementation Strategy (Dual-Tier, Zero Daemon Bloat):**
  1. **In-Process `libdispatch` Timer + `notifyd` State Observer (Phase 1):** Inside `libxpc` (`c3_impl.c`), schedule registered non-`CHECK_IN` activities on a dedicated `DISPATCH_QUEUE_PRIORITY_BACKGROUND` timer queue respecting `DELAY`, `INTERVAL`, `GRACE_PERIOD`, and `REPEATING`. Subscribe to `notifyd` keys (`com.apple.system.powersources.source`, `com.apple.system.thermalpressurelevel`, `com.apple.iokit.hid.displayStatus`) so `xpc_activity_should_defer()` returns `true` when battery/thermal/screen-sleep criteria are unmet.
  2. **Cross-Process `launchd` `LaunchEvents` / `XPCActivity` Wakeup (Phase 2):** For `LaunchDaemons`/`LaunchAgents` with `XPC_ACTIVITY_CHECK_IN`, persist next-fire timestamps in `launchd` (in-memory + `/var/db/com.apple.xpc.launchd/activities.plist`) and wake the daemon on demand when eligible.
  3. **Privacy & Opt-In Gate:** Any activity requesting `XPC_ACTIVITY_REQUIRE_NETWORK_CONNECTIVITY` or belonging to a non-essential background service must be inspectable via `launchctl print` and disabled unless explicitly opted in by the user.

#### 3.3 `LaunchEvents` & `xpc_set_event_stream_handler`
`BSD/sbin/launchd/core.c:8020-8118` already contains Apple's `eventsystem` / `externalevent` registry, but `Libraries/Libsystem/libxpc/d7_exports.c:208-215` stubs `xpc_set_event_stream_handler()` as a no-op.
- **Wire Protocol:** When a daemon calls `xpc_set_event_stream_handler(stream, queue, handler)`:
  1. `libxpc` opens an XPC pipe/connection to `launchd` for `stream` (`com.apple.notifyd.matching`, `com.apple.iokit.matching`, `com.apple.distnoted.matching`, `com.apple.fsevents.matching`).
  2. `launchd` reads the job's `LaunchEvents` plist dictionary, registers the corresponding publisher subscription (`notifyd` token for `notifyd.matching`, `fseventsd` watch for `fsevents.matching`, IOKit notification for `iokit.matching`), and delivers matching XPC event dictionaries containing `XPC_EVENT_KEY_NAME` (`"XPCEventName"`) to the handler on `queue` (spawning the daemon on demand if not running).

---

### Pillar 4 — `notifyd` & `libsystem_notify` Shared-Memory Fast Path & `notifyutil`

#### 4.1 Audit of Current Dual-Path Implementation
EdenOS builds and installs Apple's Libnotify-241 (`APSL-2.0`) end-to-end:
- `BSD/usr.sbin/notifyd/` (`BSD/usr.sbin/Makefile:8`),
- `Libraries/Libsystem/libsystem_notify/` (`Libraries/Libsystem/Makefile:72-86`, re-exported by `libSystem.B.dylib`),
- `BSD/usr.bin/notifyutil/` (`BSD/usr.bin/Makefile:17`).

Apple's dual-path architecture is **already present in the compiled source**:
1. **Zero-Syscall Shared-Memory Fast Path (`apple.shm.notification_center`):**
   - `notifyd.c:1244-1257,1303` calls `shm_open("apple.shm.notification_center", O_RDWR | O_CREAT, 0644)` and maps a fixed-size `uint32_t` generation counter array (4 bytes per slot; default 1024 slots = 1×4 KiB page, growing up to 4096 slots = 16 KiB).
   - `notify_client.c:776` maps `shm_open(SHM_ID, O_RDONLY, 0)` read-only into every client process.
   - `notify_check(token, &check)` (`notify_client.c:3175-3255`) performs a **lock-free atomic read** of `shm_base[slot]` vs `node->last_val`—zero syscalls, zero Mach IPC!
2. **Active Delivery Paths:**
   - **Mach Port** (`notify_register_mach_port`),
   - **GCD / `libdispatch`** (`notify_register_dispatch` at `notify_client.c:1922`, multiplexed over a single per-process Mach port source),
   - **File Descriptor** (`notify_register_file_descriptor`),
   - **POSIX Signal** (`notify_register_signal`, implemented via `notify_register_dispatch` + `kill(getpid(), sig)` at `notify_client.c:2434`),
   - **64-bit Per-Key State:** `notify_get_state()` / `notify_set_state()` (`notify_client.c:3529,3651`) over MIG `notify_ipc.defs`.

#### 4.2 Exact Defects & Hardening Required
1. **Resolve Plist Overwrite Race:** `BSD/usr.sbin/notifyd/Makefile:49` copies `BSD/usr.sbin/notifyd/com.apple.notifyd.plist` (`JetsamPriority: -1000`, no `RunAtLoad`, no `KeepAlive`) over `SystemLibrary/LaunchDaemons/com.apple.notifyd.plist` (`RunAtLoad: true`, `KeepAlive: true`, `JetsamPriority: 19`, `JetsamMemoryLimit: 32` MiB). Unify on a single canonical plist (`RunAtLoad: false` — lazy Mach-service activation on first `com.apple.system.notification_center` lookup to preserve `P8-PERF-1` boot budget, `KeepAlive: false`, `EnableTransactions: true`, `JetsamMemoryLimit: 16` MiB, target idle RSS `<= 2 MiB`).
2. **Verify XNU `shm_open("apple.shm.notification_center")` on Both `arm64` & `amd64`:** `notifyd` silently falls back to Mach RPC if `shm_open` fails (`notifyd.c:1257`, `notify_client.c:3237`). Add a dual-arch boot test asserting `shm_base != NULL` and zero-syscall `notify_check()` latency (`< 1 µs`).
3. **FREEDOM ACL Audit (`notify_proc.c` & `notify.conf`):**
   - `notify_proc.c:402,443,1065,1111` gates non-root writes to controlled prefixes on `has_root_entitlement(audit)`. Under FREEDOM, allow UID 0 and `admin` group (`gid 80`) members to post/set_state on `com.apple.system.*` without requiring Apple private code-signing entitlements, while keeping standard `notify.conf` Unix mode bits (`rwr-r-`) for basic multi-user hygiene.
   - Add standard macOS system notification keys to `notify.conf.MacOSX` (and document publishers):
     - `AppleInterfaceThemeChangedNotification` (user-writable, `WindowServer`/`System Settings`),
     - `com.apple.system.timezone` (already monitored on `/etc/localtime`, `notify.conf.MacOSX:7`),
     - `com.apple.system.locale` (published on locale preference update),
     - `com.apple.system.thermalpressurelevel` (64-bit state `0..3`),
     - `com.apple.system.config.network_change` (published by `configd`, `P8-NET-2`),
     - `com.apple.system.powersources.source` / `com.apple.system.powersources.percent`.

---

### Pillar 5 — `opendirectoryd`, `OpenDirectory.framework`, `dscl`, `dsmemberutil` & `libsystem_info`

*(Coordinates directly with `Docs/research/security-auth-pam-fde-firewall-architecture.md:67,93-114` without duplicating its PAM/Argon2id/credential-storage design; focuses here on the Darwin daemon/IPC/Libinfo/CLI directory plane.)*

#### 5.1 Current State & Why `libsystem_info` Is Blind to OpenDirectory
- `Libraries/Libsystem/libsystem_info/makefile:140`: `# -DDS_AVAILABLE -- zoe 2/11/26 Put this back once we have DirectoryService`.
- Because `DS_AVAILABLE` is undefined:
  - `ds_module.c` (`#ifdef DS_AVAILABLE` at line 24) and `search_module.c:1037` are compiled out; `getpwnam`/`getpwuid`/`getgrnam`/`getgrgid`/`getgrouplist` only consult `file_module.c` (`/etc/passwd`, `/etc/group`).
  - `membership.c` (`#ifdef DS_AVAILABLE` at line 36) falls back to synthetic UUIDs (`FFFFEEEE-DDDD-CCCC-BBBB-AAAA<uid>`) and flat `/etc/group` scans without nested-group resolution (`mbr_check_membership()`).
- `Frameworks/OpenDirectory/` (`APSL-2.0`) and `Frameworks/DirectoryService/` (`APSL-2.0`) exist in-tree but are NOT in `Frameworks/Makefile:10-28`.
- `CoreServices/loginwindow/loginwindow.c:584-631,668-711` parses `/etc/eden-passwd` and `/etc/master.passwd` directly.

#### 5.2 Local-First `opendirectoryd` Architecture & Exact XPC Pipe Contracts
Apple's modern `opendirectoryd` is closed-source, whereas `libsystem_info`'s client side (`ds_module.c`, `membership.c`) and `Frameworks/OpenDirectory/` (`CFOpenDirectory` / `ODSession` / `ODNode` / `ODQuery` / `ODRecord`) are **already open-source (`APSL-2.0`) in-tree**!

1. **Daemon (`Services/opendirectoryd`, C/ObjC, `MPL-2.0`, lazy Mach-service activation, `<= 4 MiB` RSS):**
   - **Authoritative Local Store:** `/var/db/dslocal/nodes/Default/{users,groups,aliases,computers}/*.plist` (standard macOS XML/binary plist schema: `name`, `uid`, `gid`, `home`, `shell`, `realname`, `generateduid`, `passwd`, `ShadowHashData` with `SALTED-SHA512-PBKDF2` + `EDEN-ARGON2ID` per `P8-SEC-*`, `users`, `nestedgroups`, `groupmembers`).
   - **In-Memory Index + SQLite Cache (reusing in-tree `SQLite3`, zero vendored copies):** On lazy startup (or `EVFILT_VNODE` change in `/var/db/dslocal/nodes/Default/`), index all user/group plists by `name`, `uid`/`gid`, and `GeneratedUID` UUID, plus compute transitive closure of `nestedgroups` (`admin` gid 80, `staff` gid 20, `wheel` gid 0, `_developer` gid 204; UID `< 500` system/daemon accounts, UID `>= 501` interactive users).
   - **Atomic POSIX Mirror:** On every local write (user/group create, modify, delete), atomically regenerate `/etc/passwd`, `/etc/master.passwd`, and `/etc/group` (`0644`/`0600`, `rename(2)`) so early-boot and static POSIX tools stay 100% in sync.
   - **Three Mach XPC Services (`SystemLibrary/LaunchDaemons/com.apple.opendirectoryd.plist`, `RunAtLoad: false`):**
     1. `com.apple.system.opendirectoryd.libinfo` (`kODMachLibinfoPortName`, `ds_module.c:182`): serves `libsystem_info` `xpc_pipe_routine()` RPCs (`getpwnam`, `getpwuid`, `getpwent`, `getgrnam`, `getgrgid`, `getgrent`, `getgrouplist`, `getpwuuid`, `getgruuid`).
     2. `com.apple.system.opendirectoryd.membership` (`membership.c:706`): serves `mbr_uid_to_uuid`, `mbr_gid_to_uuid`, `mbr_uuid_to_id`, `mbr_check_membership` (with nested-group closure).
     3. `com.apple.system.opendirectoryd.api`: serves `OpenDirectory.framework` (`ODNode`, `ODQuery`, `ODRecord`, `ODRecordVerifyPassword`, `ODRecordChangePassword`).
2. **Upstream Reuse vs. Scope Cut:**
   - **Reuse:** Re-enable `-DDS_AVAILABLE` in `Libraries/Libsystem/libsystem_info/makefile:140` (with graceful fallback to `file_module.c` if `opendirectoryd` is unreachable during single-user/early boot). Build `Frameworks/OpenDirectory/` (or a clean `MPL-2.0` `ODNode`/`ODQuery`/`ODRecord` wrapper over `com.apple.system.opendirectoryd.api` if the Apple 10.9 `Frameworks/OpenDirectory` tree pulls in deprecated `DirectoryService` CDSA deps—do **not** build legacy `Frameworks/DirectoryService` / CDSA!).
   - **Zero Enterprise Bloat:** No Active Directory, LDAP, Kerberos, or cloud-IDP plugins enabled by default; architecture allows optional loadable plugins under `/Library/DirectoryServices/PlugIns/` only if explicitly installed by the user.
3. **Essential Darwin Directory CLIs (`BSD/usr.bin/dscl`, `BSD/usr.bin/dsmemberutil`):**
   - **`dscl` (`MPL-2.0`):** Supports `. -read`, `-list`, `-create`, `-append`, `-delete`, `-passwd`, `-authonly`, `-merge` against `/Local/Default` (`/Users/*`, `/Groups/*`), matching scripts used by Homebrew, Docker/Colima, and macOS admin guides.
   - **`dsmemberutil` (`MPL-2.0`):** Supports `checkmembership -U <user> -G <group>`, `getuuid -U/-G`, `getid -X <uuid>`, `flushcache` — directly exercising `libsystem_info/membership.c`.

---

### Pillar 6 — `distnoted` (`NSDistributedNotificationCenter`) & Minimal `UserEventAgent`

#### 6.1 `distnoted` Hardening & Session/UID Isolation
EdenOS's clean-room `BSD-2-Clause` `CoreServices/distnoted/` (`broker.h`, `broker.c`, `main.c`) is already remarkably complete on semantics (`DN_SUSPEND_DROP`, `DN_SUSPEND_COALESCE`, `DN_SUSPEND_HOLD`, `DN_SUSPEND_DELIVER_IMMEDIATELY`, `DN_POST_DELIVER_IMMEDIATELY`, `DN_POST_TO_ALL_SESSIONS`) and already wired to `Frameworks/CoreFoundation/F16CFDistClient.c` and `Frameworks/Foundation/NSDistributedNotificationCenter.m`.

**Four Concrete Fixes Required:**
1. **Per-UID / Per-Session Isolation:**
   - Stop binding `com.apple.distributed_notifications@Uv3` inside the root `daemon` instance (`CoreServices/distnoted/main.c:297-305`).
   - Install `SystemLibrary/LaunchAgents/com.apple.distnoted.xpc.agent.plist` (copying/upgrading `CoreServices/distnoted/com.apple.distnoted.xpc.agent.plist`, `RunAtLoad: false`, `EnablePressuredExit: true`, `JetsamMemoryLimit: 16` MiB) so each `gui/<uid>` domain runs its own user-owned `distnoted agent` serving `com.apple.distributed_notifications@Uv3`.
   - Keep `SystemLibrary/LaunchDaemons/com.apple.distnoted.xpc.daemon.plist` (`RunAtLoad: false`) for `com.apple.distributed_notifications@1v3` (system/root) and `com.apple.distributed_notifications@0v3` (loginwindow), plus forward `DN_POST_TO_ALL_SESSIONS` (`1u << 1`) from daemon to active agent sessions.
   - Record each peer's `uid` and `asid` from `xpc_connection_get_euid()` / `xpc_connection_get_asid()` so even within the daemon instance, non-`POST_TO_ALL_SESSIONS` posts never cross UID boundaries.
2. **Dual Wire-Format Compatibility:**
   - Retain EdenOS's clean `"op"` dictionary schema (`main.c:193-236`) for `F16CFDistClient.c` AND add a thin compatibility decoder for Apple's `CFDistNote` XPC message format (numeric `"command"` / `"name"` / `"object"` / `"userinfo"` keys) so unmodified macOS binaries calling `NSDistributedNotificationCenter` interoperate seamlessly.
3. **Integrate into `bmake world`:** Replace `BUILD_DIR ?= /tmp/eden-distnoted-build` (`CoreServices/distnoted/Makefile:6`) with standard `bsd.prog.mk` installing `/usr/libexec/distnoted` + both plists into `SYSROOT_DIR` on `arm64` and `amd64`.

#### 6.2 Verdict on `UserEventAgent` — Minimal, Lazy, Strictly Opt-In Host
- **Do we need `UserEventAgent`?** Yes, **only** as a minimal, lazy, zero-telemetry plugin host (`<= 2 MiB` RSS) to bridge hardware/system events (timezone/locale changes, power source/AC-battery transitions, USB/IOKit attach/detach, thermal pressure) into `notifyd` keys and `launchd` `LaunchEvents` (`xpc_set_event_stream_handler`).
- **What we MUST NOT build:** Never replicate Apple's 40+ default `UserEventPlugins` (telemetry, `DiagnosticReport`, `CrashReporter` upload, `CloudKit`, `Siri`, `Location`, `SoftwareUpdate` auto-download, `Analytics`).
- **Design:** `/usr/libexec/UserEventAgent` (`MPL-2.0`, C/ObjC, `RunAtLoad: false`, `EnablePressuredExit: true`) loads only explicitly allowlisted local-only plugins from `/System/Library/UserEventPlugins/` (default set: `com.edenos.power.plugin`, `com.edenos.locale.plugin`, `com.edenos.iokit-match.plugin` — zero network sockets, zero disk telemetry). Third-party or user plugins in `/Library/UserEventPlugins/` are strictly opt-in.

---

## 4. FREEDOM, Privacy & Opt-In-by-Default Compliance Table

| Mechanism / Key / Behavior | macOS Lockdown Behavior | EdenOS Policy (NON-NEGOTIABLE) | Exact Enforcement Point |
| :--- | :--- | :--- | :--- |
| `LaunchConstraints`, `AssociatedBundleIdentifiers`, `CodeSigning`, `Entitlements` in LaunchDaemon/Agent/`.xpc` plists | Refuses to spawn unsigned, ad-hoc, or modified binaries (`AMFI`/`launchd` rejection) | **Parse for schema compatibility; NEVER reject.** Unsigned, ad-hoc, re-signed, and user-modified daemons/agents/`.xpc` services spawn identically to signed ones. | `BSD/sbin/launchd/core.c`, `/usr/libexec/xpcproxy` |
| SIP-protected un-disableable system daemons | Blocks `launchctl bootout` / `disable` on `/System/Library/LaunchDaemons/*` | **NEVER block the machine owner.** `launchctl bootout`, `disable`, `kill`, and `attach` succeed on every daemon/agent (with clear warning only if targeting PID 1 itself). | `BSD/sbin/launchd/b14xpc.c`, `BSD/bin/launchctl/launchctl.c` |
| `SMAppService` / `SMLoginItemSetEnabled` | Gatekeeper/notarization checks & `RequiresApproval` lockdown gates | **Zero Gatekeeper/notarization blocks.** Owner-initiated registration succeeds immediately; all items remain visible & disableable in `launchctl` and System Settings. | `Frameworks/ServiceManagement/ServiceManagement.m` |
| `xpcproxy` Sandbox Profiles (`_SandboxProfile`) & Data Vault / TCC | Forces opaque Seatbelt/TCC denials on user-owned tools & helpers | **Zero forced Seatbelt/TCC denials for the owner.** Parse keys silently; optional user-requested sandboxing only. | `/usr/libexec/xpcproxy` |
| `notifyd` `has_root_entitlement()` (`notify_proc.c:402,443,1065,1111`) | Requires Apple private code-signing entitlements for reserved keys | **Allow UID 0 and `admin` (`gid 80`) without Apple entitlements.** Preserve standard Unix `notify.conf` `rwr-r-` mode bits. | `BSD/usr.sbin/notifyd/notify_proc.c`, `notify.conf.MacOSX` |
| `xpc_activity` & `UserEventAgent` background jobs | Runs telemetry, analytics, crash-upload, iCloud sync, ML indexing, silent downloads by default | **Strictly local-only by default; zero telemetry/cloud/AI/background downloads.** Network/AI/location/heavy-resource background activities require explicit user opt-in and are inspectable via `launchctl print`. | `Libraries/Libsystem/libxpc/c3_impl.c`, `UserEventAgent` |
| `opendirectoryd` directory plugins | Heavy enterprise AD/Kerberos/iCloud/MDM hooks | **Local `/var/db/dslocal/nodes/Default` only by default.** Network directory plugins are strictly opt-in. | `Services/opendirectoryd` |

---

## 5. Recommended Phased Work Packages (`P8-DAEMON-1` .. `P8-DAEMON-6`)

All 6 work packages have **strictly file-disjoint ownership boundaries** so they can execute in parallel or sequentially without merge conflicts.

| WP ID | Scope & Deliverables | Strictly Owned Paths (File-Disjoint) | Upstream / In-Tree Deps | Dual-Arch (`arm64` HVF + `amd64` TCG) Parity Gates |
| :--- | :--- | :--- | :--- | :--- |
| **`P8-DAEMON-1`** | **Full `launchd` Domain Engine & Persistence:** Implement `user/<uid>`, `login/<asid>`, `pid/<pid>` (with `EVFILT_PROC` auto-teardown) in `core.c`/`b14xpc.c`; persist `disabled*.plist` in `/var/db/com.apple.xpc.launchd/`; add `kickstart -p`, `print-disabled`, `blame`, `procinfo`, `kill`, `uncache` XPC routines; add `POSIX_SPAWN_CLOEXEC_DEFAULT`; gate `B14PIPE` console log; retire `BSD/old-launchd/` (after `P8-DAEMON-2` moves `launchctl.c`). | `BSD/sbin/launchd/**`, `BSD/old-launchd/**` (removal phase) | Apple OSS `launchd` (`Apache-2.0`), `Libraries/Libsystem/liblaunch`, `libxpc` | Boot both `arm64` & `amd64` in `<= 0.25s` (no `P8-PERF-1` regression); verify `bootstrap`/`bootout`/`disable`/`enable` persistence across reboot on `system`, `gui/501`, `user/501`, `pid/<p>`; verify zero leaked fds (`lsof`/proc fd check). |
| **`P8-DAEMON-2`** | **Modern `launchctl` CLI & `ServiceManagement` Upgrade:** Relocate `launchctl.c` into `BSD/bin/launchctl/`; implement `enable`, `disable`, `kickstart [-k] [-p]`, `print-disabled`, `blame`, `procinfo`, `kill`, `plist`, `uncache`, and full `<domain>` target parser (`system`, `gui/<uid>`, `user/<uid>`, `login/<asid>`, `pid/<pid>`); upgrade `ServiceManagement.m` from `load`/`unload` to `bootstrap`/`bootout` with FREEDOM semantics. | `BSD/bin/launchctl/**`, `Frameworks/ServiceManagement/**` | `P8-DAEMON-1` XPC routine IDs | Host + guest tests on `arm64` & `amd64`: `brew services`-style `bootstrap`→`kickstart -k -p`→`print`→`disable`→`bootout` cycle; verify exact exit codes (`0`, `3`, `37`, `113`, `125`); `SMAppService` register/unregister without approval block. |
| **`P8-DAEMON-3`** | **`xpcproxy`, Binary-Plist `.xpc` Discovery, `xpc_activity`, `launch_activate_socket`, `LaunchEvents`:** Create `/usr/libexec/xpcproxy` (`MPL-2.0`, FREEDOM-compliant); add `bplist00`+XML parser & `.framework/Versions/A/XPCServices` scanning in `libxpc/xpc_connection.c`; wire `launch_activate_socket()` (`d7_exports.c`), `xpc_set_event_stream_handler()` (`d7_exports.c`), and `xpc_activity` GCD+`notifyd` scheduler (`c3_impl.c`). | `BSD/libexec/xpcproxy/**`, `Libraries/Libsystem/libxpc/**` | `P8-DAEMON-1` (`pid/<pid>` domain & pre-allocated Mach port) | Dual-arch guest test: app spawns both XML- and `bplist00`-packaged `.app` and `.framework` `.xpc` helpers as UID 501 (not root) in `pid/<pid>` domain; helper auto-reaped on app exit; `launch_activate_socket()` returns live socket fd; `xpc_activity` fires on `INTERVAL` and defers on power/thermal state; `xpc_set_event_stream_handler("com.apple.notifyd.matching")` delivers live event. |
| **`P8-DAEMON-4`** | **`notifyd` Plist Unification, SHM Fast-Path Gate & FREEDOM ACLs:** Resolve `BSD/usr.sbin/notifyd/Makefile:49` vs `SystemLibrary/LaunchDaemons/com.apple.notifyd.plist` conflict (lazy activation, `<= 2 MiB` RSS); relax `has_root_entitlement()` in `notify_proc.c` for UID 0/`admin`; expand `notify.conf.MacOSX` with standard macOS keys. | `BSD/usr.sbin/notifyd/**`, `Libraries/Libsystem/libsystem_notify/**`, `SystemLibrary/LaunchDaemons/com.apple.notifyd.plist` | Apple Libnotify-241 (`APSL-2.0`) | Dual-arch guest test via `notifyutil` + C harness: verify `shm_open("apple.shm.notification_center")` succeeds (`shm_base != NULL`), `notify_check()` completes lock-free (`< 1 µs`), `notify_register_dispatch` / Mach / fd / signal / 64-bit state all pass, RSS `<= 2 MiB`, UID 501 in `admin` can post system theme/test keys. |
| **`P8-DAEMON-5`** | **Local `opendirectoryd`, `libsystem_info` (`-DDS_AVAILABLE`), `dscl` & `dsmemberutil`:** Implement lazy `Services/opendirectoryd` (`MPL-2.0`, backed by `/var/db/dslocal/nodes/Default/{users,groups}/*.plist` + in-tree `SQLite3` index + atomic `/etc/{passwd,master.passwd,group}` mirror) serving `.libinfo`, `.membership`, and `.api` XPC pipes; re-enable `-DDS_AVAILABLE` in `libsystem_info/makefile:140`; ship `dscl` & `dsmemberutil` CLIs; wire `Frameworks/OpenDirectory` (without legacy CDSA `DirectoryService`). *(Coordinates with `P8-SEC-*` PAM/Argon2id auth.)* | `Services/opendirectoryd/**`, `Libraries/Libsystem/libsystem_info/**`, `Frameworks/OpenDirectory/**`, `BSD/usr.bin/dscl/**`, `BSD/usr.bin/dsmemberutil/**`, `SystemLibrary/LaunchDaemons/com.apple.opendirectoryd.plist` | In-tree `SQLite3`, `libxpc`, `P8-SEC-*` shadow hash schema | Dual-arch guest test: `dscl . -create /Users/testuser` + `dsmemberutil checkmembership -U testuser -G admin` (nested group) + `id testuser` + `getpwnam`/`mbr_uid_to_uuid` all agree; atomic `/etc/passwd` sync verified; `loginwindow` resolves UID `>= 501` via `opendirectoryd`; fallback to `file_module.c` verified when daemon stopped. |
| **`P8-DAEMON-6`** | **`distnoted` Session Isolation & Minimal Opt-In `UserEventAgent`:** Split `distnoted` into root `daemon` (`@1v3`/`@0v3`) + per-UID `LaunchAgents` `agent` (`@Uv3`) with `euid`/`asid` isolation and dual EdenOS/Apple `CFDistNote` wire decoding; wire `CoreServices/distnoted/Makefile` into `bmake world`; build minimal lazy `/usr/libexec/UserEventAgent` (`MPL-2.0`, local-only power/locale/IOKit plugins, zero telemetry). | `CoreServices/distnoted/**`, `CoreServices/UserEventAgent/**`, `SystemLibrary/LaunchDaemons/com.apple.distnoted.xpc.daemon.plist`, `SystemLibrary/LaunchAgents/com.apple.distnoted.xpc.agent.plist`, `SystemLibrary/LaunchAgents/com.apple.UserEventAgent-Aqua.plist` | `libxpc`, `libdispatch`, `P8-DAEMON-1` (`gui/<uid>`), `P8-DAEMON-4` (`notifyd`) | Dual-arch guest test: two UIDs (`501`, `502`) verify cross-UID notification isolation on `@Uv3` and intentional delivery on `DN_POST_TO_ALL_SESSIONS`; `Drop`/`Coalesce`/`Hold`/`DeliverImmediately` verified via `NSDistributedNotificationCenter`; `UserEventAgent` RSS `<= 2 MiB` and zero outbound network sockets. |

### Open Decisions for the Director
1. **Retire `BSD/old-launchd/` immediately in `P8-DAEMON-2`/`P8-DAEMON-1`?** Recommended **Yes** — once `launchctl.c` moves to `BSD/bin/launchctl/` and `BSD/sbin/launchd/Makefile:29` drops `-I.../BSD/old-launchd/liblaunch`, `BSD/old-launchd/` has zero consumers and eliminates a 328 KB duplicate `core.c` maintenance trap.
2. **Enable `BSD/libexec/launchproxy` (inetd compatibility)?** Recommended **Defer / Low Priority** — modern macOS daemons use `launch_activate_socket()` (`P8-DAEMON-3`) rather than `inetdCompatibility`; wire `launchproxy` into `BSD/Makefile` only if a concrete port requires it.
3. **`Frameworks/OpenDirectory` Build Strategy (`P8-DAEMON-5`):** Recommend a clean `MPL-2.0` `ODSession`/`ODNode`/`ODQuery`/`ODRecord` implementation over `com.apple.system.opendirectoryd.api` rather than reviving Apple's 10.9 `Frameworks/DirectoryService` (which depends on deprecated CDSA).
4. **Coordinate `P8-DAEMON-5` with `P8-SEC-*` (`opendirectoryd`):** Both tracks target `Services/opendirectoryd` and `/var/db/dslocal/nodes/Default/`. Recommend making `P8-DAEMON-5` own the daemon, `.libinfo`/`.membership`/`.api` XPC pipes, `libsystem_info`, and `dscl`/`dsmemberutil`, while `P8-SEC-*` owns `pam_opendirectory.so.2` and the `EDEN-ARGON2ID`/`SALTED-SHA512-PBKDF2` password verification module.
