# Electron, Chromium & Complex Native macOS App Compatibility Architecture (Phase 8: `P8-APP`)

**Status**: Research & Architecture Proposal (Research Slot #6)  
**Target Architectures**: `arm64` (Apple Silicon / QEMU `virt`) and `amd64` (`x86_64` / QEMU `q35`)  
**Policy Baseline**: **FREEDOM** (zero SIP, Gatekeeper, notarization, code-signing, entitlement, or sandbox enforcement; full ABI-faithful success responses) · **Upstream-First Permissive Licensing** (MIT / BSD / Apache-2.0 / ISC / MPL-2.0 / APSL-2.0 — **ZERO GPL/AGPL**)  
**Prerequisite Baseline**: Phase 7 Single-Process Real-App Gate (`Alacritty`, `Hex Fiend`, `MacVim` 3/3 concurrently on `arm64` & `amd64`) + Phase 8 tracks `P8-FONT`, `P8-GPU`, `P8-SUI`, `P8-MEDIA`, `P8-WEB`, `P8-UX`, `P8-NET`, `P8-FS`, `P8-DEV`, `P8-DSK`, `P8-HARM`, `P8-HW`, `P8-IMG`.

---

## 1. Executive Summary & Compatibility Matrix

### 1.1 Executive Summary

Running unmodified **multi-process Electron/Chromium apps** (Ungoogled Chromium, VS Code / VSCodium, Obsidian, Discord/Slack) and **complex native macOS apps** (iTerm2, Sublime Text, VLC, Zed) on EdenOS without source patches requires closing **six orthogonal runtime and framework gaps** that were never exercised by Phase 7's single-process apps:

1. **Multi-Process IPC & XPC (`libxpc`, `NSXPCConnection`, `launchd` XPCServices)**: XNU already has `mach_port_construct`, `MACH_PORT_LIMITS_INFO`, `POSIX_SPAWN_SETEXEC`, and `_posix_spawn_port_actions_t`, and `libxpc` has a real Mach transport. However, `NSXPCConnection` unconditionally fails every proxy invocation with `NSCocoaErrorDomain` `4099` (`NSXPCConnectionInvalid`), `NSXPCListener` does not exist, `xpc_main()` ignores its handler, `xpc_pipe_*` uses non-reentrant globals, and `launchd` has zero `.app/Contents/XPCServices/*.xpc` discovery/spawning.
2. **Cross-Process GPU Surface & Window Composition (`CALayerHost`, `CAContext` slots, `CAMetalLayer` ABI, `LSUIElement`)**: `CALayerHost` does not exist in `QuartzCore`, `CARenderProto.h`'s `ca_layer_node_t` cannot reference a remote `CAContextID` or carry 3D transforms/contentsScale, and `CAMetalLayer` is erroneously compiled into `Metal.framework` instead of `QuartzCore.framework` (breaking two-level namespace symbol binding for every unmodified Chromium/Electron/Zed binary). Meanwhile `NSApplication -setActivationPolicy:` is a no-op and `TransformProcessType` is missing, causing Electron's 5–8 helper processes to spam Dock icons and steal focus. `CGWindowListCopyWindowInfo` hardcodes `kCGWindowOwnerPID = getpid()` for every window.
3. **Native Desktop AppKit Surfaces (`NSWorkspace`, `NSOpenPanel`/`UTType`, `NSStatusItem`, `AppleEvents`)**: `NSWorkspace` in `Frameworks/AppKit/NSWorkspace.m` throws `NSInvalidAbstractInvocation()` on *every* method (`openURL:`, `iconForFile:`, `launchApplication:`, etc.) with no concrete subclass. `NSOpenPanel`/`NSSavePanel` lack `allowedContentTypes` (`UTType`), `NSURL` lacks `startAccessingSecurityScopedResource`, `NSStatusItem` never syncs icon bitmaps to `SystemUIServer` and has an empty `popUpStatusItemMenu:`, and `NSAppleEventManager` lacks cross-process `kAEGetURL`/`kAEOpenDocuments` single-instance handoff (`vscode://`, `obsidian://`).
4. **Dynamic Linker (`dyld`), Availability Checks & Launch Latency**: EdenOS ships Apple OSS `dyld-732.2` (macOS 10.15 hybrid) with basic `LC_DYLD_CHAINED_FIXUPS` support, **but** `__isPlatformVersionAtLeast` is completely absent and `_availability_version_check` returns `0` (`libxpc/c3_stubs.c:6`), causing `@available(macOS 11..15, *)` guards across Electron, Zed, and Swift binaries to fail or crash. Furthermore, `update_dyld_shared_cache` is disabled (`Libraries/dyld/Makefile:130-134`), forcing cold multi-second rebasing across 80–120 frameworks on every helper spawn.
5. **FREEDOM Sandbox, Code-Signing Introspection, JIT & Resource Limits**: **Immediate crash blocker**: `sandbox_init_with_parameters` (`libsystem_sandbox/d7_rootless.c:511`) runs a tiny 38-op parser that rejects real macOS SBPL profiles with `"unbound variable"` and returns `-1`, triggering Chromium's `CHECK(sandbox_init_with_parameters(...) == 0)` abort on every helper process. Additionally, `container_system_path_for_identifier` returns `NULL`, `pthread_jit_write_protect_np` is an unimplemented stub (`c29_pthread.c:33`), XNU `csops` returns `EINVAL` on unsigned binaries (`kern_proc.c:2417`) and enforces `CS_KILL` (`:2390`), `SecStaticCodeCreateWithPath` rejects `.app` bundle directories (`SecEdenCode.c:914`), and default `RLIMIT_NOFILE` soft limit is `256` (`param.h:101`) — far below Electron's 500–2000 open FDs.
6. **App State Persistence & Modern Framework ABI Surface**: `CoreData` has a substantial SQLite implementation, but `NSPersistentContainer -initWithName:` fails to load `.momd` from `NSBundle`, `performBackgroundTask:` runs synchronously on the caller's thread, and `CoreData/Makefile` embeds a duplicate copy of `contrib/sqlite3` instead of linking `/usr/lib/libsqlite3.dylib`. `NSFileCoordinator` is single-process only, `NSBackgroundActivityScheduler` is missing, and 7 commonly linked macOS 13–15 frameworks (`GameController`, `LocalAuthentication`, `CloudKit`, `StoreKit`, `MetricKit`, `CryptoKit`, `NetworkExtension`) are absent.

### 1.2 Target App Compatibility Matrix

Legend: **PASS** (works today) · **PARTIAL** (exists, broken/incomplete for target app) · **BLOCKER** (missing or crashes on launch/core path) · **OWNED-OTHER** (covered by another P8 track; cross-referenced, not duplicated).

| Subsystem / Capability | Ungoogled Chromium | VS Code / VSCodium | Obsidian | Discord / Slack | iTerm2 | Sublime Text | VLC | Zed |
|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| **P1: Mojo Mach Transport (`mach_port_construct`, OOL, `bootstrap_*`)** | PARTIAL | PARTIAL | PARTIAL | PARTIAL | PASS | PASS | PASS | PASS |
| **P1: `libxpc` / `NSXPCConnection` / `NSXPCListener` / `.xpc` helpers** | BLOCKER | BLOCKER | BLOCKER | BLOCKER | BLOCKER | PARTIAL | PARTIAL | PARTIAL |
| **P2: `CALayerHost` + `CAContext` remote slots + `CAMetalLayer` in `QuartzCore`** | BLOCKER | BLOCKER | BLOCKER | BLOCKER | PARTIAL | PARTIAL | BLOCKER | BLOCKER |
| **P2: `LSUIElement` / `setActivationPolicy:` / `TransformProcessType`** | BLOCKER | BLOCKER | BLOCKER | BLOCKER | PARTIAL | PASS | PASS | PASS |
| **P2: `CGWindowListCopyWindowInfo` / `CreateImage` (`desktopCapturer`)** | BLOCKER | PARTIAL | PARTIAL | BLOCKER | PASS | PASS | PASS | PASS |
| **P3: Concrete `NSWorkspace` (`openURL:`, `iconForFile:`, `runningApplications`)** | BLOCKER | BLOCKER | BLOCKER | BLOCKER | BLOCKER | BLOCKER | BLOCKER | BLOCKER |
| **P3: `NSOpenPanel` / `NSSavePanel` (`allowedContentTypes` / security-scoped URLs)** | BLOCKER | BLOCKER | BLOCKER | PARTIAL | PARTIAL | BLOCKER | PARTIAL | BLOCKER |
| **P3: `NSStatusBar` / `NSStatusItem` (icon sync + `popUpStatusItemMenu:`)** | PASS | PARTIAL | PARTIAL | BLOCKER | PARTIAL | PASS | PARTIAL | PASS |
| **P3: `AppleEvents` (`kAEGetURL` / `kAEOpenDocuments` single-instance)** | BLOCKER | BLOCKER | BLOCKER | BLOCKER | PARTIAL | BLOCKER | BLOCKER | BLOCKER |
| **P3: Drag-and-Drop (`NSDraggingSession` / `Destination`)** | OWNED (`P8-DSK-1`) | OWNED (`P8-DSK-1`) | OWNED (`P8-DSK-1`) | OWNED (`P8-DSK-1`) | OWNED (`P8-DSK-1`) | OWNED (`P8-DSK-1`) | OWNED (`P8-DSK-1`) | OWNED (`P8-DSK-1`) |
| **P4: `dyld` chained fixups + `__isPlatformVersionAtLeast` + `.node` `dlopen`** | BLOCKER | BLOCKER | BLOCKER | BLOCKER | BLOCKER | PARTIAL | PARTIAL | BLOCKER |
| **P4: `dyld_shared_cache` / fast helper spawn (< 300 ms)** | BLOCKER | BLOCKER | BLOCKER | BLOCKER | PARTIAL | PASS | PASS | PARTIAL |
| **P5: FREEDOM `sandbox_init_with_parameters` + `csops` + `SecCode` bundles** | BLOCKER | BLOCKER | BLOCKER | BLOCKER | PARTIAL | PARTIAL | PARTIAL | PARTIAL |
| **P5: `MAP_JIT` / `pthread_jit_write_protect_np` + Crashpad Mach exceptions** | BLOCKER | BLOCKER | BLOCKER | BLOCKER | PARTIAL | PARTIAL | PARTIAL | PARTIAL |
| **P5: Default `RLIMIT_NOFILE` (>= 4096 soft) & Mach port table headroom** | BLOCKER | BLOCKER | BLOCKER | BLOCKER | PARTIAL | PARTIAL | PASS | BLOCKER |
| **P6: `CoreData` / `NSFileCoordinator` / `NSUserDefaults` suites / Stubs** | PARTIAL | PARTIAL | PARTIAL | PARTIAL | PARTIAL | PARTIAL | PARTIAL | PARTIAL |
| **GPU/Metal (`P8-GPU`), Audio/Video (`P8-MEDIA`), Keychain (`P8-NET`), FSEvents (`P8-FS`)** | OWNED-OTHER | OWNED-OTHER | OWNED-OTHER | OWNED-OTHER | OWNED-OTHER | OWNED-OTHER | OWNED-OTHER | OWNED-OTHER |

---

## 2. Deep-Dive Technical Pillars

### Pillar 1: Multi-Process IPC, Mach Ports, `libxpc` / `NSXPCConnection` & Chromium Mojo Transport

#### (a) Exact Mechanism on Real Apple macOS
1. **Chromium Mojo Mach Transport (`mojo/core/channel_mac.cc`, `base/apple/mach_port_rendezvous.cc`)**:
   - The Browser process creates a Mach receive port via `mach_port_construct(mach_task_self(), &options, context, &port)` with `MPO_CONTEXT_AS_GUARD | MPO_INSERT_SEND_RIGHT | MPO_QLIMIT` (setting `mpl.mpl_qlimit = MACH_PORT_QLIMIT_LARGE` or via `mach_port_set_attributes(..., MACH_PORT_LIMITS_INFO, ...)`).
   - It registers a per-PID rendezvous server name (`<bundle_id>.MachPortRendezvousServer.<pid>`) in the user's Aqua/GUI bootstrap namespace using `bootstrap_check_in` / `bootstrap_register2`.
   - When spawning helper processes (`Electron Helper (GPU)`, `(Renderer)`, `(Plugin)`), Chromium uses `posix_spawn` with `posix_spawnattr_setflags` (`POSIX_SPAWN_CLOEXEC_DEFAULT`, optional `POSIX_SPAWN_SETEXEC` for relaunch) and passes Mach ports via `MachPortRendezvousServer` (client looks up server via `bootstrap_look_up`, sends an audit-token-authenticated `mach_msg` with `MACH_RCV_TRAILER_AUDIT`, and receives send/receive rights for Mojo channels and shared-memory `mach_vm_allocate`/`mach_make_memory_entry_64` descriptors as `MACH_MSG_PORT_DESCRIPTOR` and `MACH_MSG_OOL_DESCRIPTOR`).
   - High-throughput Mojo messages use inline `mach_msg` up to 4 KiB and out-of-line (`MACH_MSG_OOL_DESCRIPTOR`, `MACH_MSG_VIRTUAL_COPY`) for larger payloads, with `MACH_SEND_TIMEOUT` / `MACH_RCV_LARGE` and `dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_RECV, ...)` for event-driven wakeup.
2. **`libxpc` & `.app/Contents/XPCServices/*.xpc`**:
   - `xpc_connection_create(service_name, queue)` resolves an app-bundled XPC service inside `<MainBundle>/Contents/XPCServices/<name>.xpc` via `launchd` per-application domain registration, spawns it on demand, and bridges a private Mach receive/send pair.
   - `xpc_connection_create_mach_service(name, queue, flags)` connects to (or checks in as, with `XPC_CONNECTION_MACH_SERVICE_LISTENER`) a Mach service in the user's bootstrap namespace (`gui/<uid>`).
   - `xpc_main(handler)` inside an `.xpc` service checks in with `launchd`, creates the listener connection, installs the peer handler, and calls `dispatch_main()`.
   - `xpc_connection_create_from_endpoint(endpoint)` and `xpc_endpoint_create(listener)` transfer anonymous Mach send rights across processes inside XPC dictionaries (`xpc_dictionary_set_value` with `XPC_TYPE_ENDPOINT`), enabling direct peer-to-peer IPC (e.g., Renderer ↔ GPU or App ↔ XPCService).
   - `xpc_mach_send_create` / `_xpc_dictionary_extract_mach_send` and `xpc_shmem_create` / `xpc_shmem_map` carry raw Mach send rights and `mach_make_memory_entry_64` shared memory regions.
3. **`NSXPCConnection` / `NSXPCListener` / `NSXPCInterface` / `NSXPCListenerEndpoint`**:
   - Built directly on `libxpc`. `NSXPCListener` wraps an `xpc_connection_t` listener (`serviceListener` calls `xpc_main`; `anonymousListener` creates an anonymous `xpc_connection_create(NULL, q)` and exposes `endpoint` via `NSXPCListenerEndpoint` wrapping `xpc_endpoint_t`; `initWithMachServiceName:` creates a Mach listener).
   - `NSXPCConnection -remoteObjectProxyWithErrorHandler:` returns a `NSProxy` that intercepts `forwardInvocation:`, validates the selector and argument classes against `NSXPCInterface` (`classesForSelector:argumentIndex:ofReply:`), encodes arguments + reply-block expectation via `NSKeyedArchiver` (secure coding) into an `xpc_dictionary_t`, and sends via `xpc_connection_send_message_with_reply`.
   - Remote peer credentials (`processIdentifier`, `auditSessionIdentifier`, `effectiveUserIdentifier`, `effectiveGroupIdentifier`) are extracted from the peer's `audit_token_t` (`xpc_connection_get_pid`, `xpc_connection_get_asid`).
4. **Darwin Notifications (`notifyd` / `libsystem_notify`)**:
   - `notify_register_dispatch`, `notify_post`, `notify_get_state`/`notify_set_state` broadcast system-wide theme (`AppleInterfaceThemeChangedNotification`), locale, power, and network changes using shared-memory token pages + Mach port wakeups.

#### (b) Concrete EdenOS `file:line` Audit

| Component | File & Line | Current State | Gap / Impact |
|---|---|---|---|
| XNU Mach ports & `posix_spawn` | `Kernel/xnu/osfmk/ipc/mach_port.c:1875, 1996, 2496, 2542`<br>`Kernel/xnu/osfmk/ipc/mach_kernelrpc.c:414, 430`<br>`Kernel/xnu/bsd/kern/kern_exec.c:1854, 2751, 2877, 2991, 3392` | `mach_port_construct`, `_kernelrpc_mach_port_construct_trap`, `MACH_PORT_LIMITS_INFO`, `POSIX_SPAWN_SETEXEC`, `_posix_spawn_port_actions_t` are all **present** in `xnu-6153.141.1`. | Kernel primitives are solid; verify `MACH_RCV_TRAILER_AUDIT` population on user-to-user `mach_msg` and port table limits (see Pillar 5). |
| `liblaunch` bootstrap | `Libraries/Libsystem/liblaunch/libbootstrap.c:65, 97, 130, 138, 176, 182, 189` | Apple OSS Apache-2.0; implements `bootstrap_subset`, `bootstrap_register2`, `bootstrap_check_in/2`, `bootstrap_look_up/2/3`. | Functional against `launchd`; needs stress-testing for rapid per-PID `MachPortRendezvousServer.<pid>` register/un-register churn. |
| `launchd` XPCServices | `BSD/sbin/launchd/b14xpc.c` (0 matches for `XPCServices` in `BSD/sbin/launchd/` & `libxpc/`) | Handles `launchctl` XPC pipes (`B14_ROUTINE_BOOTSTRAP=0x320`, `gui/<uid>` domain `type==8`). | **MISSING**: No discovery or on-demand spawning of `<App>.app/Contents/XPCServices/*.xpc` bundles. |
| `libxpc` core & Mach transport | `Libraries/Libsystem/libxpc/transports/mach.c:199, 295`<br>`Libraries/Libsystem/libxpc/xpc_connection.c:258, 295, 1074-1085, 1129-1145`<br>`Libraries/Libsystem/libxpc/xpc_pipe.c:42-43, 421-425, 471`<br>`Libraries/Libsystem/libxpc/c3_impl.c:380`, `d7_exports.c:82` | BSD-2-Clause iXsystems/ravynOS fork with real `mach_send`/`mach_recv` (`MACH_RCV_LARGE`, `MACH_RCV_TRAILER_AUDIT`, `fileport_makeport`), `xpc_connection_create_mach_service`, `xpc_mach_send_create`, `xpc_shmem_create`. | **BROKEN/STUBBED**: (1) `xpc_main()` (`xpc_connection.c:1129-1145`) ignores `handler` (`(void)handler;`) and calls `dispatch_main()`. (2) `xpc_pipe.c:42-43` uses process-global `g_pipe_remote`/`g_pipe_local` (race condition under concurrent XPC calls). (3) `xpc_connection.c:1074-1085` notes cross-process `xpc_endpoint_t` Mach right transfer via mpack is unverified. (4) `_xpc_dictionary_extract_mach_send` (`c3_stubs.c:26`), `_xpc_shmem_get_mach_port` (`:45`), `xpc_bundle_*` (`:133-155`), `xpc_get_class4NSXPC` (`:205`), `xpc_service_*` (`:224-255`) are `EDEN_UNIMPL_LOG` stubs returning `0`. |
| `NSXPCConnection` / `NSXPCListener` | `Frameworks/Foundation/NSXPCConnection.m:60-71, 166-179, 285-299, 319, 324-327` | `_NSXPCConnectionProxy -forwardInvocation:` (`:60-71`) never sends IPC — unconditionally calls `_errorHandler` with `NSCocoaErrorDomain` `4099`. `NSXPCListener` **does not exist**. `NSXPCListenerEndpoint` (`:166-179`) has empty `encodeWithCoder:`/`initWithCoder:`. `processIdentifier` (`:324-327`) returns `getpid()`; `auditSessionIdentifier` (`:319`) returns `0`. | **BLOCKER**: Breaks iTerm2 helper/shell integration, Electron/macOS system daemon XPC clients, and `.xpc` bundled services. |
| `notifyd` / `libsystem_notify` | `BSD/usr.sbin/notifyd/`, `Libraries/Libsystem/libsystem_notify/notify_client.c`, `SystemLibrary/LaunchDaemons/com.apple.notifyd.plist` | Full Apple OSS `notifyd` daemon and client present. | **PASS** (verify `AppleInterfaceThemeChangedNotification` is posted by Harmony/AppKit when theme toggles). |

#### (c) Upstream-First Evaluation & Exact Implementation Spec
- **Upstream-First Assessment**:
  - `liblaunch` (Apple OSS, Apache-2.0) and `notifyd` (Apple OSS, APSL-2.0) are already integrated.
  - `libxpc`: Keep EdenOS's existing BSD-2-Clause `Libraries/Libsystem/libxpc` (forked from iXsystems/ravynOS). Apple's `libxpc` is closed-source; Darling's `libxpc` is GPL-contaminated or incomplete. Extending our BSD-2-Clause `libxpc` in place is strictly cleaner and license-safe.
  - `NSXPCConnection` / `NSXPCListener`: No permissive standalone upstream exists (GNUstep lacks full Apple-ABI `NSXPCConnection` over Mach/libxpc). Implement cleanly in `Frameworks/Foundation/` (MPL-2.0 / MIT) on top of `libxpc`.
- **Exact Wire-Protocol & Implementation Spec**:
  1. **Fix `libxpc` transport & endpoints**:
     - Encode `XPC_TYPE_ENDPOINT`, `XPC_TYPE_MACH_SEND`, `XPC_TYPE_SHMEM`, and `XPC_TYPE_FD` out-of-band as real `MACH_MSG_PORT_DESCRIPTOR` entries attached to the `mach_msg` complex header (`MACH_MSGH_BITS_COMPLEX`) alongside the mpack body, with slot indices embedded in the mpack value. Implement `_xpc_dictionary_extract_mach_send` and `_xpc_shmem_get_mach_port` against those descriptors.
     - Replace `g_pipe_remote`/`g_pipe_local` in `xpc_pipe.c` with per-`xpc_pipe_t` struct fields + a `pthread_mutex_t` or lock-free reply-port allocation (`mach_port_allocate` / per-thread cached reply port).
     - Implement `xpc_main(xpc_connection_handler_t handler)`: check in using `bootstrap_check_in` on `getenv("EDEN_XPC_SERVICE_NAME")` (or the service bundle's `CFBundleIdentifier`), create a listener `xpc_connection_t`, install `handler` as the peer-accept event handler, call `xpc_connection_resume`, and enter `dispatch_main()`.
  2. **App-Bundled XPCServices (`launchd` + `libxpc`)**:
     - When `xpc_connection_create(name, queue)` is called with a non-NULL `name`, `libxpc` searches `<MainBundle>/Contents/XPCServices/*.xpc/Contents/Info.plist` for matching `CFBundleIdentifier == name`. If found, it requests `launchd` (via a new `B14_ROUTINE_SPAWN_XPC_SERVICE` XPC pipe message, or direct `posix_spawn` with an inherited bootstrap check-in port for private app-scoped services) to spawn `Contents/MacOS/<CFBundleExecutable>` with `EDEN_XPC_SERVICE_NAME=<name>`, passing a Mach receive right for the service port and returning the corresponding send right to the caller.
  3. **Real `NSXPCConnection` + `NSXPCListener`**:
     - Back `NSXPCConnection` with `xpc_connection_t` (`initWithServiceName:` → `xpc_connection_create`; `initWithMachServiceName:options:` → `xpc_connection_create_mach_service`; `initWithListenerEndpoint:` → `xpc_connection_create_from_endpoint`).
     - Implement `NSXPCListener` (`+serviceListener`, `+anonymousListener`, `-initWithMachServiceName:`, `-endpoint`, `-resume`, `-invalidate`, `delegate` calling `listener:shouldAcceptNewConnection:`).
     - Implement `NSXPCListenerEndpoint` `NSSecureCoding` by serializing its `xpc_endpoint_t` via `NSXPCCoder` (which attaches the `xpc_object_t` directly to the outer XPC dictionary).
     - Wire `_NSXPCConnectionProxy -forwardInvocation:` to serialize `{ "sel": NSStringFromSelector, "args": NSKeyedArchiver(args), "hasReply": bool }` into an `xpc_dictionary_t`, send via `xpc_connection_send_message` / `xpc_connection_send_message_with_reply`, decode reply arguments on the remote side via `NSInvocation`, and invoke the reply block (or `_errorHandler` only on genuine `XPC_ERROR_CONNECTION_INVALID` / `INTERRUPTED`).
     - Populate `processIdentifier` from `xpc_connection_get_pid` and `auditSessionIdentifier` from `xpc_connection_get_asid`.

#### (d) Dual-Arch & FREEDOM Policy Implications
- **Dual-Arch (`arm64` + `amd64`)**: `mach_msg_header_t` and `mach_msg_ool_descriptor_t` layouts are 64-bit aligned on both architectures; `NSInvocation` argument extraction in `NSXPCConnection` must use `NSMethodSignature` + `NSGetSizeAndAlignment` (never x86_64-specific `va_list` assumptions) so `arm64` register-passed structs (`NSRect`, `CGPoint`) marshal identically.
- **FREEDOM Policy**: Never reject `xpc_connection_set_peer_code_signing_requirement` or `NSXPCConnection -setCodeSigningRequirement:` — accept and store the requirement without dropping unsigned or ad-hoc peers.

---

### Pillar 2: Cross-Process GPU Surface & Window Composition (`CALayerHost` / `CAContext` / `IOSurface` / `SkyLight`)

> **Scope Boundary with `P8-GPU-1..4` and `P8-SUI-2`**: `P8-GPU-1..4` owns `IOVirtIOGPU`, `IOSurface` Vulkan backing, `Indium`/`Iridium` Metal translation, `CAMetalLayer` 3-surface swapchain internals, `SLVulkanCompositor`, and `CVDisplayLink` fence pacing. `P8-SUI-2` owns `CADisplayLink`. This pillar defines the **cross-process layer hosting, ABI placement, window enumeration, and helper-process policy** that plug into `P8-GPU-1..4` without duplicating it.

#### (a) Exact Mechanism on Real Apple macOS
1. **Chromium/Electron Cross-Process GPU Rendering (`ui/accelerated_widget_mac/ca_layer_tree_coordinator.mm`, `components/viz/service/display_embedder/image_transport_surface_overlay_mac.mm`)**:
   - The **GPU process** renders frames via Metal/ANGLE (or Skia Graphite/Ganesh) into `IOSurfaceRef` tiles (or `CAMetalLayer` drawables backed by `IOSurface`).
   - The GPU process creates a remote `CAContext` (`[CAContext contextWithCGSConnection:0 options:@{kCAContextDisplayId: ...}]` or `+remoteContextWithOptions:`), sets its `layer` to a root `CALayer` tree containing `IOSurface` sublayers (with `CALayer.contents = (__bridge id)ioSurface`), and reads `[context contextId]` (`uint32_t`). Alternatively, for single-surface handoff, it calls `IOSurfaceCreateMachPort(surface)` and sends the Mach port over Mojo to the Browser process, which reconstructs it via `IOSurfaceLookupFromMachPort(port)` (or uses `CAContext -createSlot` / `setObject:forSlot:` / `deleteSlot:`).
   - The GPU process sends the `CAContextID` (`uint32_t`) over Mojo (`CAContextParams`) to the **Browser process**.
   - The **Browser process** hosts a `CALayerHost` (`hostLayer.contextId = remoteContextId`) inside the `NSView`'s layer-backed `CALayer` tree (`[NSView setWantsLayer:YES]`).
   - `WindowServer` / `SkyLightServer` resolves `hostLayer.contextId` in its global `CAContext` registry during every composite pass and renders the remote `CAContext`'s layer subtree directly at the `CALayerHost`'s transformed bounds, clipping rect, and `contentsScale` — **zero CPU pixel copies**.
2. **Helper Process Dock & Focus Suppression**:
   - Electron/Chromium helper bundles (`Electron Helper (GPU).app`, `Electron Helper (Renderer).app`, `Electron Helper (Plugin).app`) set `<key>LSUIElement</key><true/>` or `<key>LSBackgroundOnly</key><true/>` in `Contents/Info.plist` and/or call `TransformProcessType(&psn, kProcessTransformToUIElementApplication)` and `[NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory]` (or `Prohibited`).
   - `Dock` and `SkyLightServer` exclude `Accessory` and `Prohibited` processes from Dock icons, Cmd-Tab switcher, menu-bar ownership, and activation focus stealing.
3. **Window Enumeration & Screen Capture (`desktopCapturer` / Discord / Slack / OBS)**:
   - Apps call `CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID)` expecting accurate `kCGWindowNumber`, `kCGWindowOwnerPID`, `kCGWindowOwnerName`, `kCGWindowName`, `kCGWindowBounds`, `kCGWindowLayer`, and Z-ordered results, followed by `CGWindowListCreateImage` for thumbnails/window capture.

#### (b) Concrete EdenOS `file:line` Audit

| Component | File & Line | Current State | Gap / Impact |
|---|---|---|---|
| `CALayerHost` | `Frameworks/QuartzCore/` (0 matches for `CALayerHost`) | **COMPLETELY MISSING**. | **BLOCKER**: Chromium/Electron Browser process cannot embed GPU process `CAContextID`. |
| `CAContext` & `CARenderProto` | `Frameworks/QuartzCore/CARenderServer.m:350, 739`<br>`CoreServices/SkyLightServer/CARenderProto.h:126-141` | `CAContext +remoteContextWithOptions:` (`:739`) sends `CA_MSG_CREATE_CONTEXT` (`50101`); `_CACommitAllClients` (`:350`) sends `ca_layer_node_t` array (max `512` nodes) via `CA_MSG_COMMIT_TREE` (`50103`). | **BLOCKER**: `ca_layer_node_t` (`CARenderProto.h:128-141`) lacks `host_context_id` / `CA_NODE_IS_LAYER_HOST`, `CATransform3D` (`transform[16]`), `contentsScale`, `contentsRect`, `contentsGravity`, and `masksToBounds` clip rounding. `CAContext` lacks `createSlot`/`deleteSlot`/`setObject:forSlot:` and `colorSpace`. |
| `CAMetalLayer` ABI placement | `Frameworks/Metal/Metal.m:1465`, `Frameworks/Metal/CAMetalLayer.h` (0 matches in `Frameworks/QuartzCore/`) | Implemented inside `Metal.framework` instead of `QuartzCore.framework`. | **BLOCKER**: Unmodified macOS binaries bind `_OBJC_CLASS_$_CAMetalLayer` via two-level namespace from `/System/Library/Frameworks/QuartzCore.framework/QuartzCore`. `dyld` aborts with symbol-not-found! |
| `IOSurface` cross-process port | `Frameworks/IOSurface/IOSurface.m:2312, 2341` | `IOSurfaceCreateMachPort` exists (`:2312`) with synthetic fallback (`:2341`). | Needs end-to-end `IOSurfaceLookupFromMachPort` verification across distinct PIDs (Task A → Mojo → Task B) backed by real shared `vm_object` / `IOVirtIOGPU` handle from `P8-GPU-1`. |
| `CGWindowListCopyWindowInfo` & `CreateImage` | `Frameworks/CoreGraphics/CGWindowInfo.m:98-100, 136` | Line 136 hardcodes `kCGWindowOwnerPID = getpid()` for every window! Omits `kCGWindowOwnerName` and `kCGWindowName`, leaks `CFNumberRef`s, sorts by numeric `wid` instead of Z-order. `CGWindowListCreateImage` is missing. | **BLOCKER**: Breaks Electron `desktopCapturer`, Discord/Slack screen sharing, and window-list queries. |
| Helper Dock suppression | `Frameworks/AppKit/NSApplication.m:296`<br>`CoreServices/Dock/` (0 `LSUIElement` checks)<br>`Frameworks/` (0 `TransformProcessType` matches) | `setActivationPolicy:` (`NSApplication.m:296`) is `{ (void)policy; return YES; }`. `TransformProcessType` is missing. `Dock` does not filter `LSUIElement`/`LSBackgroundOnly` processes. | **BLOCKER**: Every Electron app spawns 5–8 spurious Dock icons and helpers steal menu-bar/focus. |
| `CVDisplayLink` | `Frameworks/CoreVideo/CVDisplayLink.m:2` | Standalone 60Hz `dispatch_source` timer. | Handled by `P8-GPU-4` (compositor vsync fence pacing) + `P8-SUI-2` (`CADisplayLink`); cross-reference only. |

#### (c) Exact Architectural & ABI Spec (No External Upstream Needed — Internal `QuartzCore` / `SkyLightServer`)
1. **Fix `CAMetalLayer` Two-Level Namespace ABI**:
   - Move (or re-export via `LC_REEXPORT_DYLIB` / symbol move in coordination with `P8-GPU-2`) `CAMetalLayer` into `QuartzCore.framework` so `_OBJC_CLASS_$_CAMetalLayer` and `_OBJC_METACLASS_$_CAMetalLayer` are exported from `QuartzCore` (matching Apple macOS 10.11–15), while `Metal.framework` keeps its `CAMetalDrawable` protocol headers.
2. **Implement `CALayerHost` & Extend `CARenderProto.h` (v2)**:
   - Add `Frameworks/QuartzCore/CALayerHost.{h,m}` subclassing `CALayer` with `@property uint32_t contextId;` and `@property BOOL preservesFlip;`.
   - Extend `ca_layer_node_t` in `CARenderProto.h` (bumping `CA_PROTO_VERSION` to 2) with:
     - `uint32_t host_context_id;` + flag `CA_NODE_IS_LAYER_HOST = (1u << 4)`
     - `uint32_t slot_id;` + flag `CA_NODE_HAS_SLOT = (1u << 5)`
     - `float transform[16];` (`CATransform3D`), `float contents_scale;`, `float contents_rect[4];`, `float corner_radius;`, `uint32_t contents_gravity;`
   - Raise `CA_MAX_TREE_NODES` from `512` to `4096` (Chromium compositor trees routinely exceed 512 CALayer quads on complex web pages).
   - Add `CAContext` slot IPC (`CA_MSG_CREATE_SLOT = 50106`, `CA_MSG_SET_SLOT_SURFACE = 50107`, `CA_MSG_DELETE_SLOT = 50108`) mapping `slot_id -> IOSurfaceID` in `SkyLightServer`.
   - In `SkyLightServer` compositor traversal (hooking cleanly into `P8-GPU-3`'s `SLVulkanCompositor` / fallback path), when encountering `CA_NODE_IS_LAYER_HOST`, look up `host_context_id` in the server's `CAContext` table and recursively composite its layer tree with accumulated transform + clip (with a recursion depth cap of `8` to prevent cycles).
3. **Process Activation Policy & Dock Filtering**:
   - Add `SL_MSG_SET_PROCESS_POLICY` (`pid`, `policy`: `0=Regular`, `1=Accessory`, `2=Prohibited`) in `SkyLightServer`.
   - On `NSApplication` startup (`finishLaunching`), read `LSUIElement` / `LSBackgroundOnly` from `[NSBundle mainBundle]` `Info.plist` and call `setActivationPolicy:`; wire `setActivationPolicy:` and Carbon/HIServices `TransformProcessType()` (`Frameworks/ApplicationServices/HIServices/`) to send `SL_MSG_SET_PROCESS_POLICY`.
   - `CoreServices/Dock` queries `SkyLightServer` for process policies and **strictly excludes** `Accessory` and `Prohibited` PIDs from Dock tiles and Cmd-Tab.
4. **Fix `CGWindowListCopyWindowInfo` & Add `CGWindowListCreateImage`**:
   - Extend `SkyLightServer`'s window metadata reply to include real `owner_pid`, `owner_name` (from `proc_name(pid)`), `window_title`, `layer`, `alpha`, `bounds`, and true front-to-back Z-order. Fix `CGWindowInfo.m` to populate all keys, release temporary `CFNumberRef`s, and implement `CGWindowListCreateImage` by compositing matching window surfaces into a `CGImageRef`.

#### (d) Dual-Arch & FREEDOM Policy Implications
- **Dual-Arch**: `ca_layer_node_t` must use fixed-width `uint32_t`/`float` fields with explicit 8-byte alignment (identical on `arm64` and `amd64`).
- **FREEDOM Policy**: Never enforce macOS Screen Recording TCC (`CGPreflightScreenCaptureAccess` / `CGRequestScreenCaptureAccess` must immediately return `true` without blocking or prompting). Allow any process to attach a `CALayerHost` to a known `CAContextID`.

---

### Pillar 3: Native Desktop AppKit Surfaces, Dialogs, Drag-and-Drop, Menu Bar Tray & URL/Document Handoff

> **Scope Boundary with `P8-DSK-1` and `P8-HARM`**: `P8-DSK-1` owns `pboard` lazy promises, `NSDraggingSession`/`NSDraggingDestination`, and the `SkyLightServer` drag overlay; `P8-HARM` owns Harmony top-bar styling and `NSAppearance`/`NSVisualEffectView`. This pillar covers `NSWorkspace`, `NSOpenPanel`/`NSSavePanel` (`UTType`), `NSStatusItem` icon+menu completion, and `AppleEvents` URL/document handoff.

#### (a) Exact Mechanism on Real Apple macOS
1. **`NSWorkspace` (`AppKit`)**: Concrete singleton (`[NSWorkspace sharedWorkspace]`) backed by LaunchServices (`lsd`) and `SkyLightServer`. Provides `openURL:`, `openURLs:withApplicationAtURL:configuration:completionHandler:`, `activateFileViewerSelectingURLs:` (opens Finder/Atlas and highlights files), `iconForFile:` / `iconForContentType:`, `URLForApplicationToOpenURL:`, `runningApplications` (`NSRunningApplication` array with `processIdentifier`, `bundleIdentifier`, `localizedName`, `activationPolicy`, `activateWithOptions:`), and `notificationCenter` (`NSWorkspaceDidLaunchApplicationNotification`, `DidActivateApplication`, `WillSleep`, `DidWake`).
2. **`NSOpenPanel` / `NSSavePanel` + Security-Scoped Bookmarks**:
   - macOS 11+ apps (Electron 28+, VS Code, Obsidian, Zed) set `panel.allowedContentTypes = @[UTTypeJSON, UTTypePlainText]` (replacing deprecated `allowedFileTypes`), `canChooseDirectories`, `allowsMultipleSelection`, `showsHiddenFiles`, and `accessoryView`, presenting via `runModal` or `beginSheetModalForWindow:completionHandler:`.
   - Apps calling `-[NSURL startAccessingSecurityScopedResource]` / `stopAccessingSecurityScopedResource` / `bookmarkDataWithOptions:NSURLBookmarkCreationWithSecurityScope...` expect `YES` and standard file-path bookmark round-tripping.
3. **`NSStatusBar` / `NSStatusItem` (Menu Bar Tray)**:
   - Electron `Tray` (`shell/browser/ui/tray_icon_cocoa.mm`) creates `[[NSStatusBar systemStatusBar] statusItemWithLength:NSVariableStatusItemLength]`, sets `item.button.image` (often `image.template = YES` for dark/light auto-tinting), `item.button.toolTip`, `item.button.target`/`action`, and calls `sendActionOn:(NSEventMaskLeftMouseUp | NSEventMaskRightMouseUp)` or assigns `item.menu` / calls `popUpStatusItemMenu:`.
4. **`AppleEvents` / `NSAppleEventManager` (`kAEGetURL` / `kAEOpenDocuments`)**:
   - Clicking a `vscode://`, `obsidian://`, `slack://`, or `mailto:` link or double-clicking a `.md`/`.ts` file in Filer/Atlas resolves the handler bundle via `LaunchServices` (`CFBundleURLTypes` / `CFBundleDocumentTypes`). If the app is already running, LaunchServices delivers a `kInternetEventClass`/`kAEGetURL` (`'GURL'`) or `kCoreEventClass`/`kAEOpenDocuments` (`'odoc'`) AppleEvent to the running instance (via Mach/XPC), which `NSAppleEventManager` dispatches to the app's registered handler (`application:openURLs:` / `application:openFiles:`) — enabling single-instance handoff without spawning duplicate windows.

#### (b) Concrete EdenOS `file:line` Audit

| Component | File & Line | Current State | Gap / Impact |
|---|---|---|---|
| `NSWorkspace` | `Frameworks/AppKit/NSWorkspace.m:28, 68, 97, 185, 190` | **EVERY method calls `NSInvalidAbstractInvocation()`**! Zero concrete subclass in `Frameworks/AppKit/`. `activateFileViewerSelectingURLs:` has `0` hits. | **CRITICAL BLOCKER**: Crashes *every* target app (Chromium, VS Code, Obsidian, Discord, iTerm2, Sublime, VLC, Zed) on the first `openURL:`, `iconForFile:`, or `runningApplications` call! |
| `NSOpenPanel` / `NSSavePanel` | `Frameworks/AppKit/NSOpenPanel.m`, `NSSavePanel.m:241` | Modal & sheet paths, `allowsMultipleSelection`, `canChooseDirectories`, `accessoryView` exist. `allowedContentTypes` (`UTType`): **0 hits**. `startAccessingSecurityScopedResource` in `Foundation`: **0 hits**. | **BLOCKER**: Breaks Electron/VS Code/Zed file dialogs and Obsidian vault selection. |
| `NSStatusBar` / `NSStatusItem` | `Frameworks/AppKit/NSStatusBar.m:14-199`<br>`Frameworks/AppKit/NSStatusItem.m:248-274, 304-355, 372-406, 462-463` | Mach IPC to `SystemUIServer` (`EDEN_SUI_SERVICE_NAME`) works for text titles; `NSStatusBarButton` exists. | **BLOCKER for Tray apps**: (1) `setImage:` (`:372`) never sends icon pixels or `isTemplate` flag to `SystemUIServer` (`sui_msg_update_req_t` only carries `title`/`length`/`visible`). (2) `popUpStatusItemMenu:` (`:462-463`) is completely empty `{}`. (3) Click callback doesn't forward left vs. right mouse button mask. |
| `NSAppleEventManager` & `kAEGetURL` | `Frameworks/Foundation/NSAppleEventManager.m` (0 hits for `kAEGetURL` across `Frameworks/`) | In-process handler registration & suspension exist. | **BLOCKER**: No cross-process Mach/XPC AppleEvent delivery (`kAEGetURL`, `kAEOpenDocuments`, `kAEReopenApplication`), breaking `vscode://`, `obsidian://`, OAuth callbacks, and file-open handoff. |
| `NSPopover`, `NSAlert`, `NSMenu`, `NSTouchBar` | `Frameworks/AppKit/NSPopover.m`, `NSAlert.m`, `NSMenu.m`, `NSTouchBar.m` | Present in `AppKit`; `NSTouchBar` exists as harmless stub. | Audit `NSMenu popUpMenuPositioningItem:atLocation:inView:` for context menus and `NSStatusItem` popups; ensure `NSAlert beginSheetModalForWindow:completionHandler:` works cleanly. |

#### (c) Exact Implementation Spec
1. **Concrete `NSWorkspace` (`NSWorkspace_Eden` / concrete methods in `NSWorkspace.m`)**:
   - Replace `NSInvalidAbstractInvocation()` with real implementations:
     - `openURL:` / `openURLs:withApplicationAtURL:configuration:completionHandler:`: Query `lsd` (LaunchServices, `P8-FS-4`) or scan `/Applications/*.app/Contents/Info.plist` (`CFBundleURLTypes`, `CFBundleDocumentTypes`); if target app is already running, send `kAEGetURL` / `kAEOpenDocuments` AppleEvent; else `posix_spawn` the app bundle executable and deliver the event on launch.
     - `activateFileViewerSelectingURLs:`: Open/activate EdenOS Atlas/Filer with `--select <path>` or `kAEOpenDocuments` reveal event.
     - `iconForFile:` / `iconForContentType:`: Return bundle `.icns`/PNG icon or UTI-mapped Harmony icon (never crash).
     - `runningApplications`: Query `SkyLightServer` registered GUI/Accessory processes and return `NSRunningApplication` instances populated with `processIdentifier`, `bundleIdentifier`, `bundleURL`, `localizedName`, `activationPolicy`, and `isActive`.
2. **`NSOpenPanel` / `NSSavePanel` `UTType` + Security-Scoped Bookmarks**:
   - Add `allowedContentTypes` (`NSArray<UTType *> *`) on `NSSavePanel`, bridging to `allowedFileTypes` via `UTType.preferredFilenameExtension` (using existing `Frameworks/UniformTypeIdentifiers/`).
   - Add FREEDOM-compliant `NSURL` methods (`startAccessingSecurityScopedResource` → `return YES;`, `stopAccessingSecurityScopedResource` → no-op, `bookmarkDataWithOptions:...` / `URLByResolvingBookmarkData:...` → UTF-8 path plist encoding).
3. **Complete `NSStatusItem` ↔ `SystemUIServer` Protocol (`StatusBarIPC.h`)**:
   - Extend `sui_msg_update_req_t` to carry an optional OOL RGBA8 icon buffer (up to 64×64 @2x) + `uint8_t is_template` + `char tooltip[128]`. Have `SystemUIServer` render the icon in Harmony's top bar (tinting monochrome when `is_template == 1` to match Harmony light/dark bar).
   - Extend `SUI_MSG_ITEM_CLICKED` with `uint32_t button_mask`, `float screen_x`, `float screen_y`.
   - Implement `popUpStatusItemMenu:` using `NSMenu -popUpMenuPositioningItem:atLocation:inView:` anchored at `(screen_x, screen_y)`.
4. **Cross-Process `AppleEvents` Delivery**:
   - Register a per-app Mach port (`com.edenos.ae.<pid>`) in `NSApplication -finishLaunching` via `bootstrap_register2`.
   - `AESendMessage` / `NSWorkspace` serializes `NSAppleEventDescriptor` (`eventClass`, `eventID`, `keyDirectObject` URL/file list) over Mach to `com.edenos.ae.<target_pid>`.
   - The target app's main RunLoop receives it and dispatches through `[[NSAppleEventManager sharedAppleEventManager] dispatchRawAppleEvent:...]` → `NSApplicationDelegate` (`application:openURLs:` / `application:openFiles:`).

#### (d) Dual-Arch & FREEDOM Policy Implications
- **Dual-Arch**: Ensure `OSType` / `FourCharCode` (`'GURL'`, `'odoc'`) constants and `CGPoint`/`NSRect` screen coordinates use identical endianness and `double` (`CGFloat`) sizing on `arm64` and `amd64`.
- **FREEDOM Policy**: `NSWorkspace -openURL:` never checks `com.apple.quarantine` xattrs or Gatekeeper; `startAccessingSecurityScopedResource` always succeeds (`YES`) without requiring Powerbox entitlements.

---

### Pillar 4: Dynamic Linker (`dyld`), Shared Cache / Launch Latency, Chained Fixups & Native `.node` Addons

#### (a) Exact Mechanism on Real Apple macOS
1. **Modern Mach-O Linking (macOS 12–15)**:
   - Unmodified universal/`arm64`/`x86_64` Electron (v28–34), Chromium, and Zed binaries are built with Xcode 13–16 and emit `LC_DYLD_CHAINED_FIXUPS` + `LC_DYLD_EXPORTS_TRIE` (omitting legacy `LC_DYLD_INFO_ONLY`), `LC_BUILD_VERSION` (macOS 11.0–15.0), complex `@rpath`/`@loader_path`/`@executable_path` chains (e.g., `Electron Helper.app/Contents/MacOS/Electron Helper` → `@executable_path/../../../../Frameworks/Electron Framework.framework/Versions/A/Electron Framework`), and weak-linked framework symbols guarded by `@available(macOS 13, *)`.
   - Clang compiles `@available(macOS X.Y, *)` into calls to **`__isPlatformVersionAtLeast(uint32_t platform, uint32_t major, uint32_t minor, uint32_t subminor)`** (in `libcompiler_rt` / `libSystem`), which in turn queries `_availability_version_check` or `kern.osproductversion`.
2. **Node-API `.node` Native Addons (`node-pty`, `better-sqlite3`, `keytar`, `spdlog`)**:
   - Loaded at runtime via `dlopen(path, RTLD_LAZY | RTLD_LOCAL)` (or `RTLD_GLOBAL`). They are `MH_BUNDLE` or `MH_DYLIB` Mach-O files built with `-undefined dynamic_lookup` (`BIND_SPECIAL_DYLIB_FLAT_LOOKUP` / `DYLD_CHAINED_IMPORT` with `lib_ordinal == -2`), resolving `napi_*` / `uv_*` / `v8::*` symbols dynamically against the host `Electron Framework` / `node` image.
3. **Crashpad / V8 / Sentry Introspection**:
   - Calls `_dyld_image_count()`, `_dyld_get_image_header()`, `_dyld_get_image_vmaddr_slide()`, `dyld_image_header_containing_address()`, `task_info(TASK_DYLD_INFO)` (`dyld_all_image_infos`), and parses `mach_header_64` / `LC_UUID` directly in-process and cross-process.
4. **Launch Latency & `dyld_shared_cache`**:
   - Electron links ~90–120 system dylibs/frameworks and spawns 5–8 helper processes. Without a shared cache, each helper opens ~100 files, `mmap`s ~300 segments, and executes tens of thousands of rebase/bind fixups (~1.5–4s per helper = 10–20s cold startup). With a prelinked `dyld_shared_cache` mapped via XNU's `shared_region_map_and_slide_np`, all 100 system dylibs are pre-rebased into a single copy-on-write shared VM region across all processes, cutting helper spawn to **< 150–300 ms** and saving hundreds of MiB of RSS.

#### (b) Concrete EdenOS `file:line` Audit

| Component | File & Line | Current State | Gap / Impact |
|---|---|---|---|
| `dyld` version & config | `Libraries/dyld/Makefile:1-140` | Builds Apple OSS **`dyld-732.2`** (macOS 10.15 `dyld2`+`dyld3` hybrid, `-D__MAC_OS_X_VERSION_MIN_REQUIRED=101300`). `update_dyld_shared_cache_tool`, `dyld_shared_cache_util`, `dyld_closure_util` are **commented out** (`:130-134`). | **MAJOR LATENCY GAP**: Zero shared cache built or mapped; every Electron helper cold-links ~100 dylibs from disk. |
| `LC_DYLD_CHAINED_FIXUPS` | `Libraries/dyld/dyld3/MachOAnalyzer.cpp:223, 1915`<br>`Libraries/dyld/src/ImageLoaderMachOCompressed.cpp:773-776, 830-861` | Basic chained fixups (`DYLD_CHAINED_PTR_64`, `DYLD_CHAINED_PTR_64_OFFSET`, `DYLD_CHAINED_PTR_ARM64E`) **are implemented** in `doApplyFixups`. | **PARTIAL GAP**: `dyld-732.2` predates macOS 12–15 pointer formats (`DYLD_CHAINED_PTR_ARM64E_USERLAND24` = `12`, `DYLD_CHAINED_PTR_64_OFFSET` with `DYLD_CHAINED_IMPORT_ADDEND64` edge cases) and `MH_BUNDLE` flat-lookup (`BIND_SPECIAL_DYLIB_FLAT_LOOKUP` = `-2`) inside chained fixup imports for `.node` addons! |
| `@available` version checks | `Libraries/Libsystem/libxpc/c3_stubs.c:6`<br>`Libraries/` (0 hits for `__isPlatformVersionAtLeast`) | `_availability_version_check` returns **`0`** (`c3_stubs.c:6`); `__isPlatformVersionAtLeast` is **COMPLETELY MISSING**! | **CRITICAL BLOCKER**: Every macOS 11–15 binary using `@available(...)` (Electron, Chromium, Zed, iTerm2, Swift) either fails to link `__isPlatformVersionAtLeast` or misdetects OS version as `< 10.15`! |
| Introspection APIs | `Libraries/dyld/src/dyldAPIs.cpp:409`, `dyld3/APIs.cpp:689`, `src/dyldAPIsInLibSystem.cpp:1689` | `_dyld_get_image_header`, `dyld_image_header_containing_address`, `dyld_all_image_infos` are implemented. | **PASS** (verify `TASK_DYLD_INFO` exposes valid `dyld_all_image_infos` pointer for out-of-process Crashpad). |
| Code-sig enforcement in `dyld` | `Libraries/dyld/src/ImageLoaderMachOCompressed.cpp:114-126` | Calls `loadCodeSignature`, `validateFirstPages`, `crashIfInvalidCodeSignature()`. | **FREEDOM AUDIT REQUIRED**: Must ensure `crashIfInvalidCodeSignature()` never aborts unsigned or re-signed `.node` / `.dylib` modules. |

#### (c) Upstream-First Evaluation & Maintainable `dyld_shared_cache` Strategy
- **Upstream-First Assessment**:
  - **Apple OSS `dyld`** (`github.com/apple-oss-distributions/dyld`, **APSL-2.0**): We already vendor `dyld-732.2`. Rather than a risky full rewrite to `dyld-1122` (which drops `dyld2` and requires macOS 14+ kernel `shared_region_map_and_slide_2_np` syscalls), the **highest-leverage, lowest-risk path** is:
    1. Backport the ~150 lines of `DYLD_CHAINED_PTR_ARM64E_USERLAND24` (format `12`) and `DYLD_CHAINED_IMPORT_ADDEND64` + `BIND_SPECIAL_DYLIB_FLAT_LOOKUP` (`-2`) chained-fixup handling from Apple OSS `dyld-940` (`APSL-2.0`) directly into `Libraries/dyld/dyld3/MachOLoaded.cpp` and `ImageLoaderMachOCompressed.cpp`.
    2. Implement `__isPlatformVersionAtLeast` (and fix `_availability_version_check`) in `Libraries/Libsystem/libcompiler_rt/` (Apache-2.0 with LLVM Exception, matching upstream `compiler-rt/lib/builtins/os_version_check.c`) reading `kern.osproductversion` (defaulting to `"14.5"` / `"15.0"` configurable via sysctl).
    3. **Minimal, Maintainable `dyld_shared_cache` Strategy**:
       - Re-enable `update_dyld_shared_cache` (`Libraries/dyld/Makefile:130`, already in-tree under APSL-2.0!) as a build-time host/target tool that packs EdenOS's ~60 core `/usr/lib/lib*.dylib` + `/System/Library/Frameworks/*.framework` into `/System/Library/dyld/dyld_shared_cache_{arm64,x86_64}` (single-file classic `dyld_v1` cache format supported natively by `dyld-732.2` and `xnu-6153.141.1`'s `shared_region_map_and_slide_np`!).
       - Keep on-disk dylibs present during Phase 8 (`DYLD_SHARED_REGION=avoid` still works for debugging individual framework edits), and regenerate the cache only at image-build time (`make image`).
       - Expected speedup: spawning 6 Electron helpers drops from ~6–12s cold rebasing to **< 250 ms** total, with ~120 MiB lower aggregate RAM per Electron app.

#### (d) Dual-Arch & FREEDOM Policy Implications
- **Dual-Arch**: Build separate `dyld_shared_cache_arm64` (16 KiB page-aligned segments) and `dyld_shared_cache_x86_64` (4 KiB page-aligned segments). On `arm64`, strip PAC bits cleanly when `DYLD_CHAINED_PTR_ARM64E_USERLAND24` is encountered on non-PAC QEMU `virt` CPUs (no `PACIA`/`AUTIA` faults).
- **FREEDOM Policy**: Short-circuit `ImageLoaderMachO::crashIfInvalidCodeSignature()` and `validateFirstPages()` to no-op so unsigned `.node` native modules, Homebrew dylibs, and user-modified frameworks load unconditionally.

---

### Pillar 5: FREEDOM Sandbox, Entitlements, Crashpad / Mach Exception Handling & Process Limits

#### (a) Exact Mechanism on Real Apple macOS
1. **Chromium/Electron Seatbelt Sandbox (`sandbox/policy/mac/sandbox_mac.mm`)**:
   - Every child process (Renderer, GPU, Network, Utility) calls `sandbox_init_with_parameters(sbpl_profile, 0, params, &errorbuf)` with a 5–20 KB Scheme-based SBPL profile (`(version 1) (deny default) (import "bsd.sb") (param "HOME_DIR") ...`) and immediately executes **`CHECK(rv == 0)`**. On failure it logs `errorbuf`, calls `sandbox_free_error(errorbuf)`, and **`SIGTRAP`s/aborts**.
   - Apps also call `sandbox_check(getpid(), "mach-lookup", SANDBOX_FILTER_GLOBAL_NAME, ...)` and `container_system_path_for_identifier(NULL, bundle_id, &err)`.
2. **Code-Signing Introspection (`csops`, `SecCode*`, `SecTask*`)**:
   - Chromium/Electron (`base/mac/code_signature.mm`, `MachPortRendezvousServer`) and Sparkle/Squirrel auto-updaters call:
     - `csops(pid, CS_OPS_STATUS, &flags, sizeof(flags))` — expects `CS_VALID` (`0x1`) to be set and never wants `CS_KILL` to terminate unsigned/ad-hoc helpers.
     - `csops(pid, CS_OPS_ENTITLEMENTS_BLOB, ...)` / `CS_OPS_CDHASH` — inspects entitlements and code directory hash.
     - `SecCodeCopySelf`, `SecCodeCopyGuestWithAttributes` (by PID or `audit_token_t`), `SecStaticCodeCreateWithPath` (on both Mach-O binaries AND `.app` bundle directories!), `SecCodeCopySigningInformation`, and `SecCodeCheckValidity(code, flags, designatedReq)`.
3. **V8 / JavaScriptCore JIT (`MAP_JIT` & `pthread_jit_write_protect_np`)**:
   - On `arm64`, V8 (Chromium/Electron/VS Code/Obsidian) allocates executable JS/Wasm heaps with `mmap(..., PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0)`.
   - Before writing JIT code, V8 calls `pthread_jit_write_protect_np(0)` (switch thread to writable), writes machine code, calls `pthread_jit_write_protect_np(1)` (switch thread to executable), and calls `sys_icache_invalidate(addr, len)` (`DC CVAU` + `DSB ISH` + `IC IVAU` + `ISB` on `arm64`).
   - On `amd64`, V8 uses `mmap(..., PROT_READ|PROT_WRITE)` + `mprotect(..., PROT_READ|PROT_EXEC)` (or `RWX` `MAP_JIT`).
4. **Crashpad / Breakpad / V8 Trap Handler (`third_party/crashpad/`)**:
   - Electron/Chromium spawns `crashpad_handler` and installs a task-level Mach exception port via `task_set_exception_ports(mach_task_self(), EXC_MASK_CRASH | EXC_MASK_BAD_ACCESS | ..., port, EXCEPTION_STATE_IDENTITY | MACH_EXCEPTION_CODES, THREAD_STATE_NONE)` (and V8 installs a `EXC_BAD_ACCESS` handler for Wasm bounds-check trap handling).
   - `crashpad_handler` runs `mach_msg` + `mach_exc_server` (MIG 64-bit exception codes) to inspect the crashing thread state (`thread_get_state`), read remote memory (`mach_vm_read`), and resume/terminate cleanly.
5. **Process Resource Limits (`RLIMIT_NOFILE`, Mach Port Table)**:
   - VS Code / Electron routinely opens 500–2,000 file descriptors (pipes, Mojo FDs, FSEvents, SQLite, extension host sockets, watched workspace files) and 300–1,000 Mach ports per process. macOS `launchd` raises the default GUI session soft `RLIMIT_NOFILE` to `2560`–`10240` (while POSIX default in `param.h` is `256`).

#### (b) Concrete EdenOS `file:line` Audit

| Component | File & Line | Current State | Gap / Impact |
|---|---|---|---|
| `sandbox_init_with_parameters` | `Libraries/Libsystem/libsystem_sandbox/d7_rootless.c:387-529` | `c68_parse_sbpl` (`:447-509`) + `c68_parse_rest` (`:387-445`) only recognize 5 Scheme heads and 38 ops; **returns `-1` ("unbound variable") on any real macOS SBPL** (`param`, `let`, `subpath`, `regex`, `require-all`, `with`). | **CRITICAL BLOCKER (100% crash rate)**: Every Chromium/Electron helper immediately aborts on `CHECK(sandbox_init_with_parameters(...) == 0)`. |
| `container_system_path_for_identifier` | `Libraries/Libsystem/libsystem_containermanager/stubs.c:361` | `EDEN_UNIMPL_LOG` stub returning `NULL` (`0`). | **PARTIAL/BLOCKER**: Apps querying App Group / system container paths get `NULL`. |
| Kernel `csops` | `Kernel/xnu/bsd/kern/kern_proc.c:2360, 2390, 2417, 2487, 2515` | `CS_OPS_ENTITLEMENTS_BLOB` (`:2417`), `CS_OPS_BLOB` (`:2487`), `CS_OPS_IDENTITY` (`:2515`) fail with `EINVAL` if `(p_csflags & (CS_VALID\|CS_DEBUGGED)) == 0`. `CS_OPS_MARKKILL` (`:2390`) sends `SIGKILL`. | **FREEDOM VIOLATION & BLOCKER**: Unsigned/ad-hoc Electron helpers fail `csops` queries or risk `SIGKILL`. |
| `SecCode*` / `SecStaticCode*` | `Frameworks/Security/eden/SecEdenCode.c:848-1035` | Strong MPL-2.0 SuperBlob parser & `SecTask` implementation. **Two bugs**: (1) `SecStaticCodeCreateWithPath` (`:914`) rejects directories (`.app` bundles!) with `ERR_CS_BAD_BUNDLE_FORMAT` (`-67028`). (2) `rexpr_match` (`:986-988`) returns `0` (`ERR_CS_REQ_FAILED`) for `anchor apple generic` / `cert` / `notarized` requirements, and `SecCodeCheckValidity` (`:946`) returns `ERR_CS_UNSIGNED` on unsigned binaries when `req != NULL`. | **BLOCKER**: Breaks Electron/Chromium peer verification (`MachPortRendezvousServer`) and `.app` bundle inspection. |
| `MAP_JIT`, `pthread_jit_write_protect_np`, `sys_icache_invalidate` | `Kernel/xnu/bsd/kern/kern_mman.c:237, 571`<br>`Libraries/Libsystem/libsystem_pthread/c29_pthread.c:33`<br>`Libraries/Libsystem/libsystem_platform/cachecontrol/{arm64,x86_64}/cache.s` | `MAP_JIT` sets `vmkf_map_jit = TRUE`; `sys_icache_invalidate` is implemented for both `arm64` and `x86_64`. **GAP**: `pthread_jit_write_protect_np` (`c29_pthread.c:33`) is an `EDEN_UNIMPL_LOG` stub (spams stderr on every V8 JIT write — thousands of times per second!). | **PERF/STABILITY BLOCKER**: On `arm64` without APRR/SPRR enforcement, `pthread_jit_write_protect_np` must be a **silent** no-op (zero `EDEN_UNIMPL_LOG` spam!) and `vmkf_map_jit` must permit `PROT_READ\|PROT_WRITE\|PROT_EXEC` simultaneously without W^X fault. |
| Mach Exceptions (`Crashpad`) | `Kernel/xnu/osfmk/kern/exception.c:233` | `MACH_EXCEPTION_CODES` 64-bit exception delivery is present in XNU. | Needs verification gate for `task_set_exception_ports` + `mach_exc_server` + `thread_get_state` (`ARM_THREAD_STATE64` / `x86_THREAD_STATE64`) on both arches. |
| `RLIMIT_NOFILE` | `Kernel/xnu/bsd/sys/param.h:101`, `bsd_init.c:705`, `syslimits.h:92` | Default soft `NOFILE` is **`256`** (`OPEN_MAX` hard limit `10240`). | **BLOCKER**: VS Code / Electron exhausts 256 FDs immediately (`EMFILE`), crashing extension host & renderer IPC. |

#### (c) Exact FREEDOM-Compliant ABI Spec
1. **`libsystem_sandbox` FREEDOM Mode**:
   - In `sandbox_init_with_parameters`: keep error reporting for `profile == NULL`, empty string `""`, or malformed unbalanced parentheses, **but** once `(version <N>)` is parsed, accept *all* balanced SBPL S-expressions (including `param`, `let`, `define`, `import`, `subpath`, `regex`, `require-all`, `require-any`, `with`, etc.) without rejecting unknown symbols, set `*errorbuf = NULL`, and return **`0`**. Never install kernel MACF deny rules.
   - `sandbox_check*` continues returning `0` (allowed).
2. **`libsystem_containermanager`**:
   - Implement `container_system_path_for_identifier` and `container_create_or_lookup_app_group_path_by_app_group_identifier` returning `~/Library/Containers/<id>/Data` (or `~/Library/Group Containers/<id>`), `mkdir -p`-ing the directory on demand.
3. **Kernel `csops` & `SecEdenCode.c` FREEDOM Policy**:
   - In `Kernel/xnu/bsd/kern/kern_proc.c`: initialize `p_csflags` with `CS_VALID | CS_ADHOC` on all user processes (FREEDOM), ensure `CS_OPS_STATUS` always reports `CS_VALID`, never deliver `SIGKILL` in `CS_OPS_MARKINVALID`/`CS_OPS_MARKKILL`, and allow `CS_OPS_ENTITLEMENTS_BLOB`/`CS_OPS_CDHASH` to return empty/synthetic valid responses when no blob is embedded rather than `EINVAL`.
   - In `Frameworks/Security/eden/SecEdenCode.c`:
     - Teach `SecStaticCodeCreateWithPath` to resolve `.app` / `.framework` / `.xpc` directories by reading `Contents/Info.plist` → `CFBundleExecutable` → `Contents/MacOS/<exec>` (falling back to the directory only if no plist exists).
     - Under FREEDOM policy, make `SecCodeCheckValidity` / `SecStaticCodeCheckValidity` return `errSecSuccess` (`0`) for `anchor apple generic` / `notarized` / `certificate` requirements (and for unsigned binaries when `req == NULL` or designated requirement matches self).
4. **JIT & Limits**:
   - Replace `EDEN_UNIMPL_LOG` in `pthread_jit_write_protect_np` (`c29_pthread.c:33`) with a silent fast-path no-op (and export `pthread_jit_write_protect_supported_np()` returning `0` so V8/JSC can skip unnecessary protect toggles if desired, while still succeeding if called!).
   - Verify `Kernel/xnu/osfmk/vm/vm_map.c` allows `PROT_READ|PROT_WRITE|PROT_EXEC` on `MAP_JIT` regions on both `arm64` and `amd64` without `CS_ENFORCEMENT` or `com.apple.security.cs.allow-jit` entitlement checks.
   - Raise default GUI session soft `RLIMIT_NOFILE` in `launchd` (and `param.h` `NOFILE` default) from `256` to **`4096`** (hard limit `65536`), and ensure XNU Mach IPC table (`ipc_table_size`) grows smoothly past `4096` ports per task.

#### (d) Dual-Arch & FREEDOM Policy Implications
- **Dual-Arch**: On `arm64`, `sys_icache_invalidate` MUST execute `dc cvau` + `dsb ish` + `ic ivau` + `dsb ish` + `isb` (already verified in `cachecontrol/arm64/cache.s:30-67`) so V8 JIT code never executes stale instruction cache lines. On `amd64`, icache is coherent and `sys_icache_invalidate` is a fast return.
- **FREEDOM Policy**: Explicitly guarantees that unsigned, locally built, or modified apps/helpers/`.node` addons run with full JIT, Mach exception handling, and zero sandbox or Gatekeeper friction.

---

### Pillar 6: App State Persistence (`CoreData`, `NSFileCoordinator`, `NSUserDefaults` Suites, `NSDistributedNotificationCenter` & Modern Framework Stubs)

#### (a) Exact Mechanism on Real Apple macOS
1. **`CoreData`**: Apps use `NSPersistentContainer(name:)` (which auto-loads `<name>.momd` from `NSBundle.mainBundle`), `NSSQLiteStoreType` backed by system `/usr/lib/libsqlite3.dylib` (WAL mode), `NSManagedObjectContext` (`viewContext` on main queue + `performBackgroundTask:` async on private queue), and automatic lightweight schema migration.
2. **`NSFileCoordinator` / `NSFilePresenter`**: Coordinates document reads/writes across processes (e.g., Filer/Atlas moving or renaming a file open in Sublime Text / Zed / Obsidian) via `filecoordinationd` XPC.
3. **`NSUserDefaults` Suites & `NSDistributedNotificationCenter`**: `[[NSUserDefaults alloc] initWithSuiteName:@"group.com.example"]` shares preferences between an app and its helper/XPC processes via `cfprefsd`, posting cross-process `NSUserDefaultsDidChangeNotification`. `NSDistributedNotificationCenter` broadcasts cross-process ObjC notifications (`AppleInterfaceThemeChangedNotification`, app-to-helper sync) via `distnoted`.
4. **Modern macOS 13–15 Frameworks**: Unmodified Electron, Chromium, Zed, VLC, and native macOS apps weakly or strongly link modern Apple frameworks (`UniformTypeIdentifiers`, `UserNotifications`, `GameController`, `LocalAuthentication`, `CloudKit`, `StoreKit`, `MetricKit`, `CryptoKit`, `NetworkExtension`). If a strongly linked framework is absent from `/System/Library/Frameworks/`, `dyld` immediately aborts at launch even if the app only invokes it behind a feature flag.

#### (b) Concrete EdenOS `file:line` Audit

| Component | File & Line | Current State | Gap / Impact |
|---|---|---|---|
| `CoreData` | `Frameworks/CoreData/` (120 files)<br>`NSPersistentContainer.m:153-155, 211-216`<br>`Makefile:58, 60` | Substantial implementation (`NSSQLitePersistentStore.m` 40 KB, `NSManagedObjectContext.m` 67 KB, `NSMigrationManager.m`). | **3 CONCRETE BUGS**: (1) `initWithName:` (`:153-155`) creates an empty `NSManagedObjectModel` instead of loading `<name>.momd`/`.mom` from `[NSBundle mainBundle]`. (2) `performBackgroundTask:` (`:211-216`) runs synchronously on caller's thread instead of async on private queue. (3) `Makefile:58, 60` embeds a duplicate `contrib/sqlite3` (`sqlite_embed.c`) instead of linking `/usr/lib/libsqlite3.dylib` (violates zero-duplication rule & risks SQLite WAL lock corruption across dylib boundaries). |
| `NSFileCoordinator` | `Frameworks/Foundation/NSFileCoordinator.m:1-8, 298-299` | Solid single-process recursive-lock coordinator (`18 KB`). | Single-process only; `itemAtURL:didMoveToURL:` (`:298-299`) is empty. Sufficient for Phase 8 apps with `didMoveToURL:` wired; cross-process `filecoordinationd` is optional polish. |
| `NSUserDefaults` suites | `Frameworks/Foundation/NSUserDefaults/NSUserDefaults.m:185-268, 467-506, 717` | Backed by live `cfprefsd` via `CFPreferences`; `initWithSuiteName:` works. | App-group suites (`group.*`) should resolve to `~/Library/Group Containers/<suite>/Library/Preferences/<suite>.plist`; cross-process change notification via `notify_post` on `cfprefsd` write. |
| `NSDistributedNotificationCenter` | `Frameworks/Foundation/NSDistributedNotificationCenter.m` | Present (`21 KB`). | Verify cross-process delivery between Browser and Helper processes. |
| `NSBackgroundActivityScheduler` | `Frameworks/Foundation/` (0 hits) | **MISSING**. | Used by native apps & auto-updaters; trivial 100-LOC `dispatch_source` timer implementation. |
| macOS 13–15 Frameworks | `Frameworks/` (46 dirs) | `UniformTypeIdentifiers` **exists**; `UserNotifications` owned by `P8-DSK-2`. **MISSING (7)**: `GameController`, `LocalAuthentication`, `CloudKit`, `StoreKit`, `MetricKit`, `CryptoKit`, `NetworkExtension`. | **LAUNCH BLOCKER**: Chromium/Electron links `GameController` (Gamepad API) and `LocalAuthentication` (TouchID/Passkey prompt fallback); native apps link `CloudKit`/`StoreKit`/`MetricKit`/`CryptoKit`/`NetworkExtension`. |

#### (c) Real Implementation vs. Clean ABI-Faithful Stub Classification
- **Fix / Real Implementation**:
  - `CoreData`: Fix `NSPersistentContainer -initWithName:` (`.momd`/`.mom` bundle lookup), `performBackgroundTask:` (async `performBlock:`), and link `/usr/lib/libsqlite3.dylib` (delete `sqlite_embed.c` duplication).
  - `Foundation`: Add `NSBackgroundActivityScheduler` (`dispatch_source` timer) and `NSURL` security-scoped bookmark shims.
  - `GameController.framework`: Thin real wrapper over `P8-UX` HID (`IOHIDManager`) returning empty `+controllers` when no gamepad attached, or live `GCController` objects when present.
  - `LocalAuthentication.framework` (`LAContext`): Clean ABI implementation where `canEvaluatePolicy:error:` returns `NO` with `LAErrorBiometryNotAvailable` (for biometrics) or `YES` (for `LAPolicyDeviceOwnerAuthentication` password fallback) — exact behavior Chromium/Electron expects on Macs without Touch ID!
- **Clean ABI-Faithful Stubs (Zero-Crash, Permissive License)**:
  - `CloudKit.framework`: `CKContainer`, `CKDatabase`, `CKRecord`, `CKRecordID`, `CKQuery` returning `CKErrorNotAuthenticated` cleanly (no iCloud account).
  - `StoreKit.framework`: `SKPaymentQueue` (`canMakePayments` → `NO`), `SKProductsRequest` (empty `invalidProductIdentifiers`), `SKStoreReviewController` (no-op).
  - `MetricKit.framework`: `MXMetricManager` (`sharedManager`, `addSubscriber:`, `removeSubscriber:` no-ops).
  - `NetworkExtension.framework`: `NEVPNManager`, `NEFilterManager`, `NETunnelProviderManager` (`loadFromPreferencesWithCompletionHandler:` returning empty config).
  - `CryptoKit.framework` (Swift/ObjC shim): Thin wrapper over `P8-NET-1` OpenSSL 3.5 / `CommonCrypto` for SHA256/SHA512/AES-GCM/ChaCha20-Poly1305/HMAC/Curve25519 if strongly linked by Swift apps (Zed/modern SwiftUI).

#### (d) Dual-Arch & FREEDOM Policy Implications
- **Dual-Arch**: All 7 frameworks build as dual-arch (`arm64` + `amd64`) Mach-O `.framework` bundles with matching `.tbd` stubs for the SDK.
- **FREEDOM Policy**: `LocalAuthentication` never blocks app execution; `CloudKit`/`StoreKit` never require Apple ID or App Store receipt validation (`AppStoreReceipt` checks fail gracefully so open-source/unmodified apps run without DRM lockouts).

---

## 3. Critical Pitfalls & Anti-Patterns

1. **The `sandbox_init_with_parameters` Silent Killer**: Leaving `c68_parse_sbpl` (`d7_rootless.c:447`) strict will crash **100% of Chromium/Electron child processes** on line 1 of helper init (`CHECK(rv == 0)`). Never try to implement full Apple Seatbelt SBPL enforcement — under FREEDOM policy, parse permissively and return `0`.
2. **`CAMetalLayer` in the Wrong Framework**: Leaving `CAMetalLayer` inside `Metal.framework` instead of `QuartzCore.framework` breaks two-level namespace symbol resolution for *every* unmodified macOS binary (Chromium, Electron, Zed, VLC). Exporting it from `QuartzCore` is non-negotiable.
3. **`NSWorkspace` Abstract Class Crash**: `NSWorkspace.m` currently throws `NSInvalidAbstractInvocation()` on every method. Even a single call to `[[NSWorkspace sharedWorkspace] iconForFile:]` or `openURL:` kills the app with an uncaught Objective-C exception.
4. **`MAP_JIT` & `pthread_jit_write_protect_np` Traps on `arm64`**:
   - Calling `EDEN_UNIMPL_LOG` inside `pthread_jit_write_protect_np` (`c29_pthread.c:33`) will flood stderr/syslog at >10,000 lines/sec during V8 compilation and stall the VM.
   - Enforcing strict W^X on `MAP_JIT` pages without hardware APRR/SPRR support will `SIGBUS`/`SIGSEGV` V8 on `arm64`.
   - Forgetting `sys_icache_invalidate` on `arm64` causes random `SIGILL` crashes in JITted JavaScript/WebAssembly.
5. **`LSUIElement` Helper Dock Spam**: Without `setActivationPolicy:` + `TransformProcessType` + `Dock` filtering, launching VS Code spawns 7 Dock icons (Main + GPU + Network + Renderer + Extension Host + Watcher + Crashpad) and steals focus on every helper launch.
6. **`RLIMIT_NOFILE = 256` FD Exhaustion**: Leaving XNU's default soft `NOFILE` at `256` (`param.h:101`) causes VS Code and Zed to hit `EMFILE` within seconds of opening a workspace, manifesting as mysterious IPC disconnects or blank windows.
7. **Mach Port Leaks on Helper Crash**: If `SkyLightServer` does not register `MACH_NOTIFY_NO_SENDERS` / `MACH_NOTIFY_DEAD_NAME` on remote `CAContext` ports and `SystemUIServer` status-item ports, crashing/restarting Electron GPU or renderer processes will leak `CAContext` trees and zombie tray icons forever.
8. **Duplicate `sqlite3` in `CoreData`**: Compiling `contrib/sqlite3` statically inside `CoreData.framework` (`Makefile:58`) while the rest of the OS links `/usr/lib/libsqlite3.dylib` violates EdenOS's single-library rule and risks POSIX `fcntl` lock release bugs when two copies of SQLite coexist in one process.
9. **GPL/AGPL Contamination & FREEDOM Violations**: Never pull Darling GPL code, GNUstep GPL components, or enforce SIP/Gatekeeper/notarization/entitlement denials in `dyld`, `csops`, `SecCode`, or `libsystem_sandbox`.

---

## 4. Proposed Phased Work-Package Breakdown (`P8-APP-1`..`P8-APP-6`)

### 4.1 Strict Disjoint File Ownership & Cross-Track Coordination

All `P8-APP-*` work packages maintain **strictly disjoint file ownership** relative to every existing Phase 8 track:
- **Zero overlap with `P8-GPU-1..4`**: `P8-GPU` owns `IOVirtIOGPU`, `IOSurface` Vulkan backing, `Indium`/`Iridium`, `CAMetalLayer` swapchain internals, `SLVulkanCompositor`, `CVDisplayLink`. `P8-APP-3` owns `CALayerHost`, `CARenderProto.h` v2 node hosting, `QuartzCore` re-export of `CAMetalLayer`, `CGWindowInfo.m`, `NSApplication -setActivationPolicy:`, `HIServices` `TransformProcessType`, and `Dock` policy filtering.
- **Zero overlap with `P8-DSK-1..5`**: `P8-DSK` owns `pboard`/`NSDragging*`, `UserNotifications`/`usernoted`, `AXUIElement`, `CUPS`, `powerd`. `P8-APP-4` owns `NSWorkspace.m`, `NSOpenPanel`/`NSSavePanel` `UTType`, `NSURL` security-scoped shims, `NSStatusItem` icon+menu IPC, and `NSAppleEventManager` cross-process delivery.
- **Zero overlap with `P8-NET` / `P8-FS` / `P8-HARM` / `P8-SUI`**: `P8-APP-6` adds only the 7 missing macOS 13–15 frameworks (`GameController`, `LocalAuthentication`, `CloudKit`, `StoreKit`, `MetricKit`, `CryptoKit`, `NetworkExtension`) and fixes `CoreData`/`NSBackgroundActivityScheduler`.

### 4.2 Work Packages

| Work Package | Scope & Key Deliverables | Exclusive Owned Paths | Dependencies |
|---|---|---|---|
| **`P8-APP-1`: FREEDOM Runtime, Sandbox, JIT & Limits** | Permissive FREEDOM `sandbox_init_with_parameters` (accept any balanced `(version N)` SBPL); `container_system_path_for_identifier`; silent `pthread_jit_write_protect_np` + `pthread_jit_write_protect_supported_np`; XNU `csops` FREEDOM flags (never `SIGKILL`/`EINVAL` on unsigned); `SecStaticCodeCreateWithPath` `.app` bundle resolution + FREEDOM `SecCodeCheckValidity`; raise default soft `RLIMIT_NOFILE` to `4096` (hard `65536`); Crashpad `task_set_exception_ports` + `MACH_EXCEPTION_CODES` dual-arch verification. | `Libraries/Libsystem/libsystem_sandbox/d7_rootless.c`<br>`Libraries/Libsystem/libsystem_containermanager/stubs.c`<br>`Libraries/Libsystem/libsystem_pthread/c29_pthread.c`<br>`Kernel/xnu/bsd/kern/kern_proc.c` (`csops` only)<br>`Kernel/xnu/bsd/sys/param.h` (`NOFILE`)<br>`Frameworks/Security/eden/SecEdenCode.c` | None (can start immediately in parallel) |
| **`P8-APP-2`: Multi-Process IPC, `libxpc`, `NSXPCConnection` & XPCServices** | Fix `libxpc` out-of-band Mach port descriptors for `XPC_TYPE_ENDPOINT`/`MACH_SEND`/`SHMEM`, thread-safe `xpc_pipe_*`, real `xpc_main()`; implement `NSXPCListener`, `NSXPCListenerEndpoint` coding, and real `NSXPCConnection` proxy marshaling over `libxpc`; add `.app/Contents/XPCServices/*.xpc` discovery & on-demand spawning in `launchd` + `libxpc`. | `Libraries/Libsystem/libxpc/**`<br>`BSD/sbin/launchd/b14xpc.c` (XPCService spawn)<br>`Frameworks/Foundation/NSXPCConnection.m`<br>`Frameworks/Foundation/NSXPCListener.{h,m}` | None (can start immediately in parallel) |
| **`P8-APP-3`: Cross-Process Composition (`CALayerHost`), `CAMetalLayer` ABI & Helper Policy** | Implement `CALayerHost` + `CAContext` slots + `CARenderProto.h` v2 (`host_context_id`, `CATransform3D`, `contentsScale`, `CA_MAX_TREE_NODES=4096`, `MACH_NOTIFY_DEAD_NAME` cleanup); export `CAMetalLayer` from `QuartzCore.framework`; fix `CGWindowListCopyWindowInfo` (real PID/name/Z-order) + `CGWindowListCreateImage`; wire `NSApplication -setActivationPolicy:`, `TransformProcessType`, and `Dock` `LSUIElement`/`LSBackgroundOnly` filtering. | `Frameworks/QuartzCore/CALayerHost.{h,m}`<br>`Frameworks/QuartzCore/CARenderServer.m`<br>`CoreServices/SkyLightServer/CARenderProto.h`<br>`Frameworks/CoreGraphics/CGWindowInfo.m`<br>`Frameworks/AppKit/NSApplication.m` (`setActivationPolicy:` only)<br>`Frameworks/ApplicationServices/HIServices/` (`TransformProcessType`)<br>`CoreServices/Dock/` (policy filter) | `P8-GPU-2` (for `CAMetalLayer` re-export coordination), `P8-GPU-3` (compositor hook) |
| **`P8-APP-4`: Native Desktop AppKit (`NSWorkspace`, `UTType` Panels, Tray & `AppleEvents`)** | Concrete `NSWorkspace` (`openURL:`, `activateFileViewerSelectingURLs:`, `iconForFile:`, `runningApplications`); `NSSavePanel`/`NSOpenPanel` `allowedContentTypes` (`UTType`) + FREEDOM `NSURL` security-scoped bookmark shims; `NSStatusItem` OOL RGBA8/template icon sync + `popUpStatusItemMenu:` + button-mask routing in `SystemUIServer`; cross-process `AppleEvents` (`kAEGetURL`, `kAEOpenDocuments`) single-instance handoff. | `Frameworks/AppKit/NSWorkspace.m`<br>`Frameworks/AppKit/NSOpenPanel.m`, `NSSavePanel.m`<br>`Frameworks/AppKit/NSStatusItem.m`, `NSStatusBar.m`<br>`CoreServices/SystemUIServer/StatusBarIPC.h` & handler<br>`Frameworks/Foundation/NSAppleEventManager.m`<br>`Frameworks/Foundation/NSURL.m` (security-scoped shims) | `P8-APP-2`, `P8-FS-4` (`lsd` URL/doc registry, with `/Applications` plist fallback) |
| **`P8-APP-5`: `dyld` Modern Chained Fixups, `@available` & `dyld_shared_cache`** | Implement `__isPlatformVersionAtLeast` (`libcompiler_rt`, Apache-2.0) and fix `_availability_version_check` (returning live `kern.osproductversion`); backport `DYLD_CHAINED_PTR_ARM64E_USERLAND24` + flat-lookup `.node` chained fixup imports into `dyld-732.2` (APSL-2.0); FREEDOM no-op `crashIfInvalidCodeSignature()`; re-enable `update_dyld_shared_cache` to build `/System/Library/dyld/dyld_shared_cache_{arm64,x86_64}` at image-build time. | `Libraries/dyld/**`<br>`Libraries/Libsystem/libcompiler_rt/` (`os_version_check.c`)<br>`Libraries/Libsystem/libxpc/c3_stubs.c` (`_availability_version_check` removal) | None (independent; accelerates all downstream gates) |
| **`P8-APP-6`: Persistence Fixes & Modern macOS 13–15 Frameworks + Final Real-App Gate** | Fix `CoreData` `NSPersistentContainer` `.momd` loading + async `performBackgroundTask:` + link `/usr/lib/libsqlite3.dylib` (drop `sqlite_embed.c`); add `NSBackgroundActivityScheduler`; implement `GameController` (HID-backed), `LocalAuthentication` (no-biometry fallback), and clean ABI stubs for `CloudKit`, `StoreKit`, `MetricKit`, `CryptoKit`, `NetworkExtension`; run the **Phase 8 Multi-Process Electron/Chromium & Native App Gate**. | `Frameworks/CoreData/{NSPersistentContainer.m,Makefile}`<br>`Frameworks/Foundation/NSBackgroundActivityScheduler.{h,m}`<br>`Frameworks/{GameController,LocalAuthentication,CloudKit,StoreKit,MetricKit,CryptoKit,NetworkExtension}/**` | `P8-APP-1..5`, `P8-GPU-1..4`, `P8-DSK-1..2`, `P8-NET-1..4`, `P8-FS-1..4`, `P8-FONT` |

### 4.3 Dependency Graph

```
P8-APP-1 (FREEDOM Sandbox/JIT/Limits) ──┐
P8-APP-2 (libxpc/NSXPC/XPCServices) ────┼──► P8-APP-4 (NSWorkspace/Panels/Tray/AE) ──┐
P8-APP-5 (dyld/ChainedFixups/Cache) ────┤                                             ├──► P8-APP-6 (Frameworks + Final Gate)
P8-GPU-2/3 ──► P8-APP-3 (CALayerHost/Dock) ───────────────────────────────────────────┘
```

### 4.4 Measurable Dual-Arch Verification Gates (`arm64` + `amd64`, `FAILS=0`)

Every gate below MUST execute identically on **both `arm64` (QEMU `virt`) and `amd64` (QEMU `q35`)** with **`FAILS=0`** and zero kernel panics or unrecovered process crashes:

1. **`P8-APP-1` Gate (`test-p8-app1-freedom-jit`)**:
   - Calls `sandbox_init_with_parameters` with a real 10 KB Chromium Renderer SBPL profile → returns `0`, `*err == NULL`.
   - Allocates `MAP_JIT` (`PROT_READ|PROT_WRITE|PROT_EXEC`), toggles `pthread_jit_write_protect_np(0/1)` 10,000 times with zero stderr output, emits native machine code (`mov x0, #42; ret` on `arm64`, `mov eax, 42; ret` on `amd64`), calls `sys_icache_invalidate`, executes and returns `42`.
   - Triggers controlled `EXC_BAD_ACCESS` caught out-of-process via `task_set_exception_ports` (`MACH_EXCEPTION_CODES`) + `mach_exc_server` + `thread_get_state`.
   - Opens `2048` simultaneous pipes/FDs (`RLIMIT_NOFILE >= 4096`) and verifies `csops` + `SecStaticCodeCreateWithPath` on an unsigned `.app` bundle return success.
2. **`P8-APP-2` Gate (`test-p8-app2-ipc-xpc`)**:
   - Parent spawns child via `posix_spawn`, exchanges Mach send rights + 1 MiB OOL descriptor + `IOSurface` port over `MachPortRendezvous` (`bootstrap_register2`/`bootstrap_look_up` + `MACH_RCV_TRAILER_AUDIT`).
   - `NSXPCListener` (anonymous + Mach service) ↔ `NSXPCConnection` round-trips structured ObjC proxy calls with reply blocks and verifies remote `processIdentifier == child_pid`.
   - Spawns a bundled `.app/Contents/XPCServices/TestHelper.xpc` via `xpc_connection_create` + `xpc_main` and completes 100 concurrent RPCs without race failures.
3. **`P8-APP-3` Gate (`test-p8-app3-layerhost-policy`)**:
   - Process B renders a known RGBA pattern into an `IOSurface`-backed remote `CAContext`, sends `CAContextID` to Process A; Process A mounts `CALayerHost` in an `NSWindow`; framebuffer pixel readback confirms Process B's rendered pixels appear at the exact transformed coordinates in Process A's window.
   - Verifies `_OBJC_CLASS_$_CAMetalLayer` resolves directly from `/System/Library/Frameworks/QuartzCore.framework/QuartzCore`.
   - Spawns 5 `LSUIElement=true` helper processes; verifies `Dock` lists **0** helper tiles and `CGWindowListCopyWindowInfo` reports distinct, accurate `kCGWindowOwnerPID` + `kCGWindowOwnerName` + Z-order.
4. **`P8-APP-4` Gate (`test-p8-app4-desktop-appkit`)**:
   - `NSWorkspace` `openURL:` launches a registered custom-scheme app (`eden-test://hello`) and delivers `kAEGetURL` to the already-running single instance without spawning a second PID.
   - `NSOpenPanel` filters via `allowedContentTypes = @[UTTypeJSON]` and returns a URL where `startAccessingSecurityScopedResource` returns `YES`.
   - `NSStatusItem` sets a 32×32 template `NSImage` + `NSMenu`; `SystemUIServer` verifies non-empty icon pixels received and click triggers `popUpStatusItemMenu:`.
5. **`P8-APP-5` Gate (`test-p8-app5-dyld-cache`)**:
   - `__isPlatformVersionAtLeast(1, 14, 0, 0)` returns `1` and `_availability_version_check` matches `kern.osproductversion`.
   - `dlopen()` loads a `MH_BUNDLE` `.node`-style module compiled with `-undefined dynamic_lookup` + `LC_DYLD_CHAINED_FIXUPS` and invokes a host-exported `napi_`-style symbol.
   - Cold spawn of 6 concurrent helper processes linking 80+ system frameworks completes in **< 300 ms** median with `dyld_shared_cache` active.
6. **`P8-APP-6` Final Phase 8 Multi-Process Real-App Gate (`gate-p8-app-multiproc`)**:
   - **Unmodified Electron / Chromium tier**: Launch **Ungoogled Chromium** (or **VSCodium / Obsidian** Electron binary, unmodified macOS `arm64` on `arm64` QEMU and `x86_64` on `amd64` QEMU) — verify Browser + GPU + Renderer + Utility processes stay alive for >= 30s, render non-blank DOM/UI pixels via `CALayerHost` + `IOSurface` into the Browser window, accept keyboard/mouse input, show exactly **1** Dock icon (zero helper Dock spam), and open a file via `NSOpenPanel`.
   - **Complex Native Multi-Process tier**: Launch **iTerm2** (or **Sublime Text** / **VLC** / **Zed**) concurrently alongside the Electron app — verify clean launch, window rendering, `NSWorkspace` URL handoff, and `FAILS=0` across both `arm64` and `amd64`.
