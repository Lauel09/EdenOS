# App Extensions (`PlugInKit` / `NSExtension` / `ExtensionKit`), `ServiceManagement` (`SMAppService`), Share Sheet / Services (`NSSharingService` / `pbs`) & `FinderSync` Architecture for EdenOS

**Track:** Research Track #34 (Slot #6 — Research-Only)  
**Target Tree:** `/Users/ariya/eden-os/EdenOS` (Dual-Arch `arm64` + `amd64`)  
**Status:** Architectural Specification (Ready for Director Review)

---

## 1. Executive Summary & System Architecture

Four Phase 8 EdenOS tracks already depend on out-of-process `.appex` extension discovery, lifecycle management, and crash-isolated XPC hosting: `P8-DOC` (QuickLook `QLPreviewProvider` / `QLThumbnailProvider`), `P8-NETFS` (`FileProvider` `NSFileProviderReplicatedExtension`), `P8-MIDI` (`AUv3` `AUAudioUnit` / `AUViewController`), and `P8-VPN` (`NetworkExtension` `NEPacketTunnelProvider`). Without a unified extension and background-service substrate, each stage risks building incompatible ad-hoc bundle scanners and process launchers.

This specification defines a single, macOS ABI-compatible architecture across five pillars—**`PlugInKit` (`pkd` + `pluginkit(8)`)**, **`NSExtension` / `ExtensionFoundation` / `ExtensionKit` + `SkyLightServer` Remote UI**, **`ServiceManagement` (`SMAppService` + `backgroundtaskmanagementd` + `launchd`)**, **Share Sheet (`NSSharingService` / `NSSharingServicePicker`) & Classic Services (`NSServices` / `pbs`)**, and **`FinderSync` (`FinderSync.framework` + Atlas)**—reusing EdenOS's existing `libxpc`, `NSXPCConnection`, `launchd`, `lsd`, `contrib/sqlite3`, and `SkyLightServer` `IOSurface` foundations under a strict **zero-GPL/AGPL/LGPL-viral** and **FREEDOM** (unsigned/ad-hoc/re-signed friendly, zero blocking TCC walls) policy.

```text
+----------------------------------------------------------------------------------+
|                       User & System Applications (Host Process)                  |
|  +----------------------+  +---------------------+  +-------------------------+  |
|  | NSExtension /        |  | NSSharingService /  |  | SMAppService /          |  |
|  | AppExtensionProcess  |  | NSServices (AppKit) |  | SMLoginItem / SMJobBless|  |
|  | NSRemoteView /       |  | Atlas (Filer)       |  | SystemSettings (Harmony)|  |
|  | EXHostViewController |  | FIFinderSync Host   |  | pluginkit(8) / sfltool  |  |
|  +----------+-----------+  +----------+----------+  +------------+------------+  |
+-------------|-------------------------|--------------------------|---------------+
              | NSXPCConnection         | Mach/XPC                 | Mach/XPC
              v                         v                          v
+-------------------------+  +---------------------+  +----------------------------+
| pkd (PlugInKit Daemon)  |  | pbs (Pasteboard     |  | backgroundtaskmanagementd  |
| com.apple.pluginkit.pkd |  | Services Scanner)   |  | com.apple.backgroundtask.. |
| - SQLite WAL registry   |  | com.apple.pbs       |  | - btm.sqlite3 (persisted)  |
| - Elections (use/ignore)|  | - NSServices index  |  | - LoginItems / Agents /    |
| - Activation predicates |  | - Dynamic services  |  |   Daemons state + status   |
+------+-------------+----+  +----------+----------+  +-------------+--------------+
       |             |                  |                           |
       | sync .appex |                  | scan .app/Info.plist      | B14 XPC bootstrap/
       | discovery   |                  |                           | bootout/kickstart
       v             |                  v                           v
+------+-------------+----+  +-----------------------------------------------------+
| lsd (LaunchServices)    |  | launchd (BSD/sbin/launchd — gui/<uid> & system)     |
| - FSEvents bundle watch |  | - B14_ROUTINE_SPAWN_XPC_SERVICE (0x340) + UUID scope|
| - Contents/PlugIns/*.   |  | - B14_ROUTINE_BOOTSTRAP (0x320) / BOOTOUT (0x321)   |
|   appex + UTI DAG       |  | - Persistent disabled overrides + LoginItems spawn  |
+-------------------------+  +-------------------------+---------------------------+
                                                       | posix_spawn / MachServices
                                                       v
+----------------------------------------------------------------------------------+
|            Crash-Isolated Extension Process (.appex — NSExtensionMain)           |
|  +----------------------------------+   +-------------------------------------+  |
|  | NSExtensionContext /             |   | Optional UI Extension View Tree     |  |
|  | NSExtensionRequestHandling       |   | (Share / QuickLook / AUv3 / Action) |  |
|  | - Anonymous NSXPCListenerEndpoint|   | - CAContext -> SkyLightServer       |  |
|  | - Out-of-band xpc_fd / IOSurface |   | - CALayerHost contextId handoff     |  |
|  +-----------------+----------------+   +------------------+------------------+  |
+--------------------|---------------------------------------|---------------------+
                     | XPC (SIGKILL -> interruptionHandler)  | CA_MSG_COMMIT_TREE
                     v                                       v
           Host App Survives Cleanly         SkyLightServer (com.apple.CARenderServer)
                                             - Cross-process IOSurface & CALayerHost
                                             - Reaps dead contexts on client SIGKILL
                                             - Forwards mouse/key events to remote PID
```

---

## 2. Current EdenOS Codebase Inventory (`file:line` Audit)

All findings below are grounded in direct read-only inspection of `/Users/ariya/eden-os/EdenOS`.

| Component / Path | Current State (`file:line`) | Exact Gaps & Reusable Foundations |
|---|---|---|
| `Frameworks/ServiceManagement/Makefile:25-33` | Builds dual-arch `arm64` + `amd64` (`-mno-avx -mno-avx2`) `ServiceManagement.framework` (`current_version 3089.0.11`). | Reusable build & install-name scaffolding. |
| `Frameworks/ServiceManagement/SMAppService.h:9-33` | Declares `SMAppServiceStatus` (`NotRegistered=0`, `Enabled=1`, `RequiresApproval=2`, `NotFound=3`), `SMAppServiceErrorDomain`, `mainAppService`, `loginItemServiceWithIdentifier:`, `agentServiceWithPlistName:`, `daemonServiceWithPlistName:`, `registerAndReturnError:`, `unregisterAndReturnError:`, `unregisterWithCompletionHandler:`, `status`, `statusForLegacyURL:`, `openSystemSettingsLoginItems`. | Header surface matches macOS 13+ ABI; needs `SMAppServiceStatus` wired to real `btm` + `launchd` state. |
| `Frameworks/ServiceManagement/ServiceManagement.m:225-349` | `SMJobSubmit` (`L225-269`) writes XML plist to `/Library/LaunchDaemons` or `~/Library/LaunchAgents` (fallback `/tmp/eden-launchagents-<uid>`, `L55-74`) and calls `/bin/launchctl load -w` (`L135-159`). `SMJobRemove` (`L271-297`) unloads + deletes plist. `SMJobBless` (`L299-339`) copies `Contents/Library/LaunchServices/<label>` to `/Library/PrivilegedHelperTools/<label>` (chmod 0755) without signature rejection (FREEDOM-compliant). `SMLoginItemSetEnabled` (`L341-349`) **only** writes `@YES`/`@NO` to `~/Library/Preferences/org.edenos.ServiceManagement.loginItems.plist` (`L161-185`). | `SMLoginItemSetEnabled` never resolves `Contents/Library/LoginItems/<id>.app`, never registers with `launchd`, and `CoreServices/loginwindow/` has **0 references** to `LoginItems`. |
| `Frameworks/ServiceManagement/ServiceManagement.m:384-490` | `SMAppService` is **stubbed**: `registerAndReturnError:` (`L436-449`) only sets `store[@"<kind>:<id>"] = @YES` in `org.edenos.ServiceManagement.loginItems.plist`; `unregisterAndReturnError:` (`L451-464`) only removes the key; `status` (`L415-434`) checks `sm_find_plist_path` or plist fallback; `openSystemSettingsLoginItems` (`L486-488`) is an empty no-op comment. | Does **not** parse `Contents/Library/LaunchAgents/<plist>` or `LaunchDaemons/<plist>` or `LoginItems/`, does **not** resolve `BundleProgram`, does **not** bootstrap/bootout via `launchd`, does **not** return `SMAppServiceStatusNotFound` on missing bundle plist, and does **not** open Harmony Settings. |
| `Frameworks/Foundation/NSConstantKeys.m:183-192` | Exports 10 `NSExtension*` string constants (`NSExtensionJavaScriptPreprocessingResultsKey`, `NSExtensionItemsAndErrorsKey`, `NSExtensionItemAttributedTitleKey`, `NSExtensionItemAttributedContentTextKey`, `NSExtensionItemAttachmentsKey`, `NSExtensionHostWillResignActiveNotification`, etc.). | **Zero** `NSExtension`, `NSExtensionContext`, `NSExtensionItem`, `NSExtensionRequestHandling`, or `NSExtensionMain` symbols exist in `Frameworks/Foundation/`. |
| `Frameworks/Foundation/Headers/Foundation/NSItemProvider.h:34` & `NSItemProvider.m:1-425` | Clean-room MPL-2.0 `NSItemProvider` with `registerDataRepresentation`, `registerFileRepresentation`, `registerItemForTypeIdentifier`, `registerObject`, `loadDataRepresentation`, `loadFileRepresentation`, `loadInPlaceFileRepresentation`, `loadItemForTypeIdentifier`, and `UTTypeConformsTo` via `dlsym` (`L71-81`). | **Gaps:** (1) conforms only to `<NSCopying>` (`NSItemProvider.h:34`), **not** `<NSSecureCoding>` (cannot cross `NSXPCConnection`); (2) `initWithContentsOfURL:` (`NSItemProvider.m:180-191`) hardcodes `@"public.data"` instead of UTI lookup; (3) no out-of-band `xpc_fd` / `NSFileHandle` cross-process file passing. |
| `Frameworks/Foundation/NSXPCConnection.m` & `NSXPCListener.m` | `P8-APP-2` complete: out-of-band `NSXPCListenerEndpoint` marshaling via `tls_xpc_encode_endpoints`/`tls_xpc_decode_endpoints` (`NSXPCConnection.m:142-186`), AAPCS64 & SysV AMD64 proxy trampolines (`L562-615`), `initWithServiceName:` / `initWithMachServiceName:options:` / `initWithListenerEndpoint:` (`L750-795`), `interruptionHandler` / `invalidationHandler` (`L879-915`), audit/PID/UID/GID (`L1044-1074`); `+serviceListener` (`NSXPCListener.m:21-40`, `dispatch_main()` at `L137-139`) and `+anonymousListener` (`L42-59`). | **Primary transport foundation.** Reusable directly for host ↔ `pkd` and host ↔ `.appex` per-instance XPC sessions. Add out-of-band `xpc_fd` (`NSFileHandle`) marshaling alongside existing endpoint TLS list. |
| `Libraries/Libsystem/libxpc/xpc_connection.c` | `xpc_find_service_executable()` (`L55, 1310-1420`) scans `EDEN_XPC_SERVICES_DIR` and `<App>.app/Contents/XPCServices/*.xpc` (`L1357`), parses `CFBundleIdentifier` + `CFBundleExecutable`, calls `EDEN_B14_ROUTINE_SPAWN_XPC_SERVICE (0x340)` (with `posix_spawn` + `bootstrap_register` fallback `L1395-1420`). `xpc_connection_watch_remote_pid()` (`L540-590`) monitors `DISPATCH_SOURCE_TYPE_PROC` (`DISPATCH_PROC_EXIT`) so `SIGKILL` reliably delivers `XPC_ERROR_CONNECTION_INTERRUPTED`. | **Reusable crash-detection & spawning substrate.** Extend `xpc_endpoint_create` / `0x340` for `.appex` UUID-scoped instances in `gui/<uid>`. |
| `BSD/sbin/launchd/b14xpc.c` | Implements modern XPC pipe routines (`L236-244`): `B14_ROUTINE_BOOTSTRAP (0x320)`, `BOOTOUT (0x321)`, `ENABLE (0x328)`, `DISABLE (0x329)`, `KICKSTART (0x2be)`, `PRINT_DOMAIN (0x33c)`, `PRINT_SERVICE (0x2c4)`, `LIST (0x32f)`, and `SPAWN_XPC_SERVICE (0x340)` (`L515-566`). `b14_resolve_domain()` (`L284-290`) supports `gui/<uid>` (`type == 8`) and `system` (`type == 1`). | **Gaps:** `b14_disabled` (`L106`) is in-memory only (not persisted across reboots); `0x340` imports into `root_jobmgr` rather than per-user `gui/<uid>` with per-instance UUID scoping. |
| `Frameworks/AppKit/NSApplication.h:215-219`, `NSApplication.m:2543-2566, 2701-2708` | `NSSharingService`, `NSSharingServicePicker`, `NSServicesRequests`, `NSRegisterServicesProvider`: **completely absent** (0 matches). `servicesMenu` (`L2543-2545`) reads `_NSServicesMenu`; `setServicesMenu:` (`L2547-2549`), `validRequestorForSendType:returnType:` (`L2562-2565`), `NSUpdateDynamicServices()` (`L2701-2703`), and `NSPerformService()` (`L2705-2708`) call `NSUnimplementedMethod()` / `NSUnimplementedFunction()`. `setServicesProvider:` (`L2555-2556`) and `registerServicesMenuSendTypes:returnTypes:` (`L2558-2560`) are empty no-ops. | Full Share Sheet and Services menu runtime must be built on top of `PlugInKit` + `pboard` (`CoreServices/pboard/com.apple.pboard.plist`, provides `com.apple.pasteboard.1` only). |
| `CoreServices/lsd/lsdb.h:50-71` & `main.c:77-115, 218-221` | Clean-room `BSD-2-Clause` daemon with UTI DAG + bundle DB; currently 5 text commands over `/tmp/eden-lsd-%s-%u.sock`, no `.appex` scanning yet. | Track #27 (`P8-DOC-1`) upgrades `lsd` to SQLite WAL + `extensions` table + XPC `com.apple.lsd.*` + `FSEvents`. `pkd` coordinates directly with `lsd`. |
| `CoreServices/SkyLightServer/CARenderProto.h:163-190` & `CARenderServerCore.c:1214-1271, 1491-1511` | `com.apple.CARenderServer` already composites cross-process `IOSurface` nodes (`CA_MSG_CREATE_CONTEXT 50101`, `CA_MSG_COMMIT_TREE 50103`, `CA_NODE_HAS_IOSURFACE (1u<<3)`, `IOSurfaceLookup`), Mach-port window backing (`CA_MSG_WIN_SET_SURFACE 50110`), drag-drop (`50131..50139`), and reaps dead contexts on client exit (`ca_render_server_reap_dead_contexts`, `L1491-1511`). | **Gaps:** `Frameworks/QuartzCore/` has **0 matches** for `CALayerHost`; `CARenderProto.h` lacks `CA_NODE_HAS_HOST_CONTEXT` (cross-process `CAContext` embedding) and remote-view input-event forwarding RPCs. |
| `CoreServices/Filer/FLFileModel.h:31-56` & `FLBrowserController.m:135-210, 640-648, 749-849` | `FLFileItem` has `path`, `name`, `kind`, `symbolName`, `iconCategory`. Custom `FLToolbarContentView` (`back`, `forward`, `createFolder`, `info`, `trash`). | **Gaps:** `FLFileItem` lacks `badgeIdentifier` / `badgeImage`; `CoreServices/Filer/` has **0 matches** for `NSMenu`, `menuForEvent`, or `rightMouseDown` (no context menu hook yet) and no `FinderSync` toolbar slot. |
| `CoreServices/SystemSettings/SSAppController.m:208-293, 367-371` & `SSBackend.h` | 7 panes (`about`/"General", `appearance`, `displays`, `sound`, `network`, `keyboard`, `users`), `x-apple.systempreferences:` URL normalizer (`L278-293`), frosted `NSVisualEffectView` sidebar (`L367-371`). | **Gaps:** No "Login Items & Extensions" pane (`com.apple.LoginItems-Settings.extension` / `com.apple.ExtensionsPreferences`); `SSBackend.h` has no `SMAppService` / `PlugInKit` backend methods. |
| Missing Frameworks & Daemons | `Frameworks/` (50 entries) lacks `PlugInKit`, `ExtensionFoundation`, `ExtensionKit`, `FinderSync`. `CoreServices/` (22 entries) lacks `pkd`, `pbs`, `backgroundtaskmanagementd`. | New clean-room components scoped in Section 6 (`P8-EXT-1`..`P8-EXT-4`). |

---

## 3. Detailed Technical Design (Pillars 1–5)

### Pillar 1: `PlugInKit` (`pkd`, `pluginkit(8)`) & `.appex` Registry

#### 1.1 Bundle Discovery & `Info.plist` Schema
`.appex` bundles are standard Mach-O macOS bundles discovered in four canonical search roots (in descending precedence order):
1. `~/Library/Application Support/EdenOS/PlugIns/*.appex` and any containing `.app/Contents/PlugIns/*.appex` registered with `lsd` (user-installed apps in `/Applications`, `~/Applications`, or launched from any directory).
2. `/Library/Extensions/*.appex` and `/Library/Application Support/.../*.appex` (system-wide third-party extensions).
3. `/System/Library/ExtensionKit/Extensions/*.appex` and `/System/Library/PrivateFrameworks/*/PlugIns/*.appex` (OS-bundled extensions).
4. Explicit ad-hoc paths added via `pluginkit -a <path>` (persisted in `pkd`'s SQLite DB for developer and CI workflows).

`pkd` parses **both** legacy `NSExtension` and modern macOS 13+ `EXAppExtensionAttributes` dictionaries in `Contents/Info.plist`:
- **Legacy `NSExtension`:** `NSExtensionPointIdentifier` (e.g., `com.apple.share-services`, `com.apple.FinderSync`, `com.apple.quicklook.preview`, `com.apple.fileprovider-nonui`, `com.apple.AudioUnit-UI`, `com.apple.networkextension.packet-tunnel`), `NSExtensionPrincipalClass`, `NSExtensionMainStoryboard`, `NSExtensionAttributes` (including `NSExtensionActivationRule`, `NSExtensionPointVersion`, `QLSupportedContentTypes`, `AudioComponents`, `NSExtensionServiceAllowsFinderPreviewItem`, etc.), and `NSExtensionServiceRoleType`.
- **Modern `EXAppExtensionAttributes`:** `EXExtensionPointIdentifier`, `EXPrincipalClass`, `EXAppExtensionAttributes` metadata dictionary, and `EXRequiresSceneSession`. `pkd` normalizes both schemas into a single canonical internal record so `NSExtension` and `ExtensionFoundation` callers see the same registry.

#### 1.2 `NSExtensionActivationRule` Predicate Evaluation
`NSExtensionActivationRule` accepts either:
1. **Dictionary shorthand** (e.g., `NSExtensionActivationSupportsFileWithMaxCount`, `NSExtensionActivationSupportsImageWithMaxCount`, `NSExtensionActivationSupportsWebURLWithMaxCount`, `NSExtensionActivationSupportsText`, `NSExtensionActivationSupportsAttachmentsWithMaxCount`), compiled by `pkd` into an `NSPredicate` AST; or
2. **Full `NSPredicate` string** (e.g., `SUBQUERY(extensionItems, $item, SUBQUERY($item.attachments, $att, ANY $att.registeredTypeIdentifiers UTI-CONFORMS-TO "public.image").@count >= 1).@count >= 1`).

`PlugInKit.framework` evaluates predicates using Foundation's `NSPredicate` extended with custom operators `UTI-CONFORMS-TO` and `UTI-EQUALS` backed by `UniformTypeIdentifiers` / `lsd`'s UTI DAG (`CoreServices/lsd/lsdb.h:50-71`).

#### 1.3 `pkd` Daemon (`CoreServices/pkd/`) & SQLite Registry
- **Mach Service:** `com.apple.pluginkit.pkd` (user LaunchAgent in `gui/<uid>`, launched on demand by `launchd`).
- **Database:** `~/Library/Caches/com.apple.pluginkit/pkd.sqlite3` (using in-tree `contrib/sqlite3` 3.46.0 in `WAL` mode) with tables:
  - `plugins(uuid TEXT PRIMARY KEY, bundle_id TEXT NOT NULL, path TEXT NOT NULL, container_bundle_id TEXT, container_path TEXT, extension_point TEXT NOT NULL, version TEXT, short_version TEXT, principal_class TEXT, main_storyboard TEXT, attributes_blob BLOB, is_extensionkit INT, mtime REAL, registered_at REAL)`
  - `elections(uuid TEXT PRIMARY KEY, bundle_id TEXT NOT NULL, extension_point TEXT NOT NULL, user_election INT NOT NULL, updated_at REAL)` where `user_election` matches Apple's bitmask: `PKUserElectionDefault (0)`, `PKUserElectionUse (1)`, `PKUserElectionIgnore (2)`, `PKUserElectionUseSuperseded (257)`.
- **Coordination with `lsd`:** `lsd` notifies `pkd` over XPC (`com.apple.pluginkit.pkd` `pkd_notify_bundle_changed`) whenever `FSEvents` detects an `.app` or `.appex` add/update/delete. `pkd` can also scan on demand if `lsd` is not yet indexed.
- **Version Conflict Resolution:** When two `.appex` bundles share `(bundle_id, extension_point)`, `pkd` selects the highest `CFBundleVersion` (numeric dot-tuple comparison), preferring `/Applications` over `~/Downloads` on ties, and marks the losing record `superseded` unless explicitly elected via `pluginkit -e use -u <uuid>`.
- **FREEDOM Election Default:** Under EdenOS FREEDOM policy, newly discovered extensions default to `PKUserElectionUse` for non-intrusive on-demand points (QuickLook, Share, AUv3, FileProvider, NetworkExtension) and `PKUserElectionDefault` (auto-enabled on first query, user-toggleable to `Ignore` at any time in Harmony Settings or `pluginkit -e ignore`). Zero code-signing or notarization checks gate registration.

#### 1.4 `pluginkit(8)` CLI Parity (`BSD/usr.bin/pluginkit/`)
Implements full diagnostic and test-gate parity over `com.apple.pluginkit.pkd`:
- `pluginkit -m [-v] [-A] [-D] [-i <bundle_id>] [-p <extension_point>]`: list matching plugins (`+` enabled, `-` ignored, `!` superseded; `-v` prints version, UUID, path; `-A` includes duplicates; `-D` prints debug info).
- `pluginkit -e use|ignore|default -i <bundle_id> | -u <uuid>`: set user election.
- `pluginkit -a <path_to_appex>` / `pluginkit -r <path_to_appex>`: add/remove explicit `.appex` registration (essential for dual-arch QEMU gates without waiting for `FSEvents`).

---

### Pillar 2: `NSExtension` / `NSExtensionContext` / `ExtensionFoundation` / `ExtensionKit` Runtime & Remote UI

#### 2.1 Extension-Side Entry Point (`NSExtensionMain`) & Lifecycle
Every `.appex` binary links `Foundation` (or `ExtensionFoundation`) and calls `NSExtensionMain(int argc, char **argv)` from `main()`.
1. `NSExtensionMain` reads environment/bootstrap keys injected by `pkd`/`launchd`: `EDEN_APPEX_INSTANCE_UUID`, `EDEN_APPEX_EXTENSION_POINT`, and `EDEN_APPEX_BOOTSTRAP_MACH_SERVICE` (or anonymous listener handoff).
2. Creates an `NSXPCListener` (`+anonymousListener`, `Frameworks/Foundation/NSXPCListener.m:42-59`), registers its `NSXPCListenerEndpoint` back to `pkd` (which forwards the endpoint to the requesting host process over XPC), and installs an internal `_NSExtensionContextVendor` exported object.
3. Instantiates `NSExtensionPrincipalClass` (via `NSClassFromString`) or loads `NSExtensionMainStoryboard` (for UI extensions).
4. Enters `NSApplicationMain` (if UI extension / links AppKit) or `dispatch_main()` (if headless non-UI extension like `FileProvider`, `NetworkExtension`, or headless `QLThumbnailProvider`).
5. On each host request, `_NSExtensionContextVendor` creates an `NSExtensionContext` populated with decoded `inputItems` (`NSArray<NSExtensionItem *>`) and invokes `-[principalObject beginRequestWithExtensionContext:]` (`<NSExtensionRequestHandling>`).
6. When the extension calls `-[NSExtensionContext completeRequestReturningItems:completionHandler:]` or `cancelRequestWithError:`, the vendor serializes return items back over XPC and invokes the host's completion block. `openURL:completionHandler:` forwards to `lsd` / `NSWorkspace`.

#### 2.2 `NSItemProvider` Cross-Process XPC Upgrade
To support real `NSExtensionItem.attachments` across process boundaries, `Frameworks/Foundation/NSItemProvider.{h,m}` (`NSItemProvider.h:34`, `NSItemProvider.m:1-425`) is upgraded in three surgical ways:
1. **Conform to `<NSSecureCoding>`:** Encode registered type identifiers, suggested name, and an anonymous `NSXPCListenerEndpoint` (`_NSItemProviderRemoteProxy`) so receiving processes lazily pull data on `loadDataRepresentationForTypeIdentifier:` or `loadItemForTypeIdentifier:` without eagerly copying large files.
2. **Out-of-Band File Descriptor Transfer:** Extend `NSXPCConnection.m:142-186` with a parallel thread-local `tls_xpc_encode_fds` / `tls_xpc_decode_fds` array (using `xpc_dictionary_set_fd` / `xpc_dictionary_dup_fd`) so `loadFileRepresentationForTypeIdentifier:` and `loadInPlaceFileRepresentationForTypeIdentifier:` pass read-only/read-write file descriptors zero-copy across processes.
3. **UTI Detection in `initWithContentsOfURL:` (`NSItemProvider.m:180-191`):** Replace the hardcoded `@"public.data"` with `UTType` lookup by path extension via `UniformTypeIdentifiers` (falling back to `@"public.data"` only if unknown).

#### 2.3 Host-Side `NSExtension` & Modern `ExtensionFoundation` / `ExtensionKit`
- **`NSExtension` (`Frameworks/Foundation/NSExtension.{h,m}`):**
  - `+extensionsWithMatchingAttributes:error:` and `+extensionsWithMatchingAttributes:completion:` (query `pkd`).
  - `+beginMatchingExtensionsWithAttributes:completion:` / `+endMatchingExtensions:` (live `pkd` observation).
  - `-beginExtensionRequestWithInputItems:completion:` (returns `NSUUID *requestIdentifier`, triggers `pkd` → `launchd` spawn if not already running, establishes per-instance `NSXPCConnection`).
  - `-cancelExtensionRequestWithIdentifier:`, `requestCompletionBlock`, `requestCancellationBlock`, `requestInterruptionBlock`, and `-_extensionContextForUUID:` (critical for `AUv3`, `QuickLook`, and `FileProvider` custom XPC protocols).
- **`ExtensionFoundation.framework` & `ExtensionKit.framework`:**
  - `AppExtensionIdentity` (wraps `pkd` record: `bundleIdentifier`, `extensionPointIdentifier`, `url`, `localizedName`).
  - `AppExtensionProcess` (`initWithConfiguration:error:`, `makeXPCConnectionWithError:`, `invalidate()`, `auditToken`) — clean ObjC/Swift bridge over the exact same `pkd` + `launchd` instance launcher.
  - `EXHostViewController` (AppKit `NSViewController` subclass hosting a remote `.appex` scene via `NSRemoteView` / `SkyLightServer` below).

#### 2.4 Crash Isolation, `SIGKILL` Survival & Watchdog Lifecycle
1. **Process Spawning:** `pkd` requests `launchd` via an extended `B14_ROUTINE_SPAWN_XPC_SERVICE (0x340)` (updated from `BSD/sbin/launchd/b14xpc.c:515-566` to target the caller's `gui/<uid>` domain and tag each instance with `EDEN_APPEX_INSTANCE_UUID`). `launchd` spawns the `.appex` executable as an independent child process (never `dlopen`'d into the host, except opt-in in-process AUv3 v2 compat).
2. **`SIGKILL` Survival:** Because `xpc_connection_watch_remote_pid()` (`Libraries/Libsystem/libxpc/xpc_connection.c:540-590`) monitors `DISPATCH_PROC_EXIT`, killing the `.appex` with `SIGKILL` immediately fires `XPC_ERROR_CONNECTION_INTERRUPTED` → `NSXPCConnection.interruptionHandler` (`NSXPCConnection.m:879-915`) → `NSExtension.requestInterruptionBlock(requestUUID)`. The host app remains completely alive and can cleanly respawn the `.appex` on the next request.
3. **Idle Watchdog:** `pkd` tracks active request counts per `.appex` PID; when active requests drop to 0 for 30 seconds (configurable per extension point; exempt for long-lived `FileProvider`, `FinderSync`, and `NetworkExtension` tunnels), `pkd` sends `SIGTERM` (followed by `SIGKILL` after 5s) to reclaim memory.

#### 2.5 Out-of-Process Remote UI Hosting (`SkyLightServer` + `CALayerHost` + `NSRemoteView`)
UI-bearing extensions (Share Sheet compose UI, QuickLook preview, AUv3 plugin UI, Action extensions) render inside their own `.appex` process without sharing an address space with the host app:
1. **Compositor Support (`CoreServices/SkyLightServer/`):**
   - Add `CA_NODE_HAS_HOST_CONTEXT (1u << 4)` and `uint32_t hosted_context_id` to `CARenderNode` in `CARenderProto.h:163-190`.
   - When `SkyLightServer` composites a host window's layer tree and encounters `CA_NODE_HAS_HOST_CONTEXT`, it recursively composites the child `.appex`'s `CAContext` (`hosted_context_id`) clipped and transformed into the host layer's bounds (reusing existing `IOSurface` rendering in `CARenderServerCore.c:1214-1271`).
   - On `.appex` crash (`SIGKILL`), `ca_render_server_reap_dead_contexts()` (`CARenderServerCore.c:1491-1511`) automatically removes the orphaned `hosted_context_id` and notifies the host (`CA_MSG_HOST_CONTEXT_DIED`) so the host swaps in a clean fallback placeholder instead of freezing or rendering stale pixels.
2. **Input Event Forwarding:** Add `CA_MSG_REMOTE_VIEW_EVENT` in `SkyLightServer` so mouse, scroll, and focused keyboard events landing inside the `CALayerHost` rect are translated to remote-view local coordinates and routed to the `.appex` process's `NSApplication` event loop.
3. **Frameworks Surface:**
   - `QuartzCore`: implement `CALayerHost` (`@property uint32_t contextId; @property BOOL preservesFlip;`).
   - `AppKit` / `ExtensionKit`: implement `NSRemoteView` (internal/SPI) and `EXHostViewController` (public API) wrapping `CALayerHost` + XPC size/appearance (`NSAppearance` Light/Dark) synchronization.

---

### Pillar 3: `ServiceManagement` (`SMAppService`), `backgroundtaskmanagementd` & `launchd` Login Items

#### 3.1 `backgroundtaskmanagementd` (`CoreServices/backgroundtaskmanagementd/`)
- **Mach Service:** `com.apple.backgroundtaskmanagement.agent` (`gui/<uid>`) and `com.apple.backgroundtaskmanagementd` (`system`).
- **Persistent Store:** `/var/db/com.apple.backgroundtaskmanagement/btm.sqlite3` (system daemons) and `~/Library/Application Support/com.apple.backgroundtaskmanagement/btm.sqlite3` (per-user login items & agents), schema:
  - `items(uuid TEXT PRIMARY KEY, kind INT, bundle_id TEXT, identifier TEXT, plist_name TEXT, app_url TEXT, program_path TEXT, disposition INT, status INT, updated_at REAL)`
  - `kind`: `1=mainApp`, `2=loginItem`, `3=agent`, `4=daemon`, `5=legacyLoginItem`, `6=legacyLaunchd`.
  - `status`: `0=NotRegistered`, `1=Enabled`, `2=RequiresApproval`, `3=NotFound`.

#### 3.2 `SMAppService` Real Implementation (`Frameworks/ServiceManagement/ServiceManagement.m`)
Replaces the plist-only stub (`ServiceManagement.m:384-490`) with real bundle resolution + `btm` + `launchd` wiring:
1. **`+mainAppService`:** Resolves `[[NSBundle mainBundle] bundleURL]`. `registerAndReturnError:` records `kind=mainApp, status=Enabled` in `btm.sqlite3`. At user login, `CoreServices/loginwindow/` queries `backgroundtaskmanagementd` for all `Enabled` `mainApp` and `loginItem` entries and launches them via `lsd` / `posix_spawn`.
2. **`+loginItemServiceWithIdentifier:`:** Validates `<MainBundle>/Contents/Library/LoginItems/<identifier>.app` exists (returning `SMAppServiceStatusNotFound` and `NSError(SMAppServiceErrorDomain, kSMErrorInvalidPlist)` if absent), registers with `btm`, and launches immediately on demand or at login.
3. **`+agentServiceWithPlistName:` / `+daemonServiceWithPlistName:`:**
   - Resolves `<MainBundle>/Contents/Library/LaunchAgents/<plistName>` (for `gui/<uid>`) or `<MainBundle>/Contents/Library/LaunchDaemons/<plistName>` (for `system`).
   - Parses the plist; if `BundleProgram` (relative path inside the `.app` bundle, e.g. `Contents/MacOS/MyHelper`) is present, expands it to the absolute executable path `<AppPath>/<BundleProgram>` before submitting to `launchd` via `B14_ROUTINE_BOOTSTRAP (0x320)` (`BSD/sbin/launchd/b14xpc.c:236-244`).
   - `unregisterAndReturnError:` calls `B14_ROUTINE_BOOTOUT (0x321)`, removes/disables the `btm` record, and stops the running job.
   - `status` queries `btm` + verifies the bundle plist still exists on disk (returning `SMAppServiceStatusNotFound` if the app or plist was deleted).
   - `openSystemSettingsLoginItems` (`L486-488`) opens `x-apple.systempreferences:com.apple.LoginItems-Settings.extension` via `NSWorkspace`.
4. **Legacy Compatibility:**
   - `SMLoginItemSetEnabled` (`ServiceManagement.m:341-349`) delegates to `loginItemServiceWithIdentifier:` so older macOS apps automatically gain real login-time launching and Harmony Settings visibility.
   - `SMJobBless` (`L299-339`) remains FREEDOM-compliant and also registers a `legacyLaunchd` record in `btm` so users can inspect/disable blessed helpers in Settings.
5. **`launchd` Persistence Fix (`BSD/sbin/launchd/b14xpc.c:106`):** Persist `b14_disabled` overrides to `/var/db/com.apple.xpc.launchd/disabled.plist` (system) and `~/Library/Preferences/com.apple.xpc.launchd.disabled.plist` (per-user) so `SMAppService` unregister / user-disabled toggles survive reboots.

#### 3.3 `sfltool dumpbtm` CLI Parity (`BSD/usr.bin/sfltool/`)
Implements `sfltool dumpbtm` printing all registered `btm` items (UUID, Name, Type, Disposition, Identifier, URL, Executable Path) in macOS-compatible tabular format for debugging and automated reboot-persistence gates.

---

### Pillar 4: Share Sheet (`NSSharingService` / `NSSharingServicePicker`) & macOS Services (`NSServices` / `pbs`)

#### 4.1 `NSSharingService` & `NSSharingServicePicker` (`Frameworks/AppKit/`)
- **`NSSharingService`:**
  - `+sharingServicesForItems:` queries (a) built-in system sharing services whose accepted `UTType`s match the items (`NSSharingServiceNameCopyLink`, `NSSharingServiceNameComposeEmail` → `mailto:` via `lsd`, `NSSharingServiceNameAddToSafariReadingList` / `SaveToFiles`, `NSSharingServiceNameSendViaAirDrop` → local LAN mDNS/HTTP drop or clean "Nearby Share" fallback when no peer is present) and (b) all enabled `com.apple.share-services` `.appex` extensions from `pkd` whose `NSExtensionActivationRule` matches the `NSExtensionItem` attachments built from `items`.
  - `+sharingServiceNamed:` returns built-in services by standard `NSSharingServiceName` constant.
  - `-performWithItems:` executes built-in handlers directly or invokes `NSExtension.beginExtensionRequestWithInputItems:completion:` (hosting the extension's compose UI via `EXHostViewController` / `NSRemoteView` inside a sheet if `NSExtensionMainStoryboard` / UI class is declared), calling `NSSharingServiceDelegate` (`willShareItems:`, `didShareItems:`, `didFailToShareItems:error:`).
- **`NSSharingServicePicker`:**
  - `initWithItems:`, `delegate`, `showRelativeToRect:ofView:preferredEdge:` displays a Harmony-styled popover menu (frosted `NSVisualEffectView`, semantic Light/Dark tokens, crisp 16×16 vector symbols + app icons, "Edit Extensions..." footer item opening Harmony Settings → Extensions).

#### 4.2 Classic macOS Services (`NSServices` / `pbs`)
- **`pbs` Daemon (`CoreServices/pbs/`, Mach service `com.apple.pbs`):**
  - Coordinates with `lsd` to scan `NSServices` arrays in `Contents/Info.plist` of installed `.app` and `.service` bundles (`/System/Library/Services`, `/Library/Services`, `~/Library/Services`).
  - Indexes `NSMenuItem.default`, `NSPortName`, `NSMessage`, `NSSendTypes`, `NSReturnTypes`, `NSKeyEquivalent`, `NSRequiredContext`, and `NSUserData`.
  - Runs as a user LaunchAgent alongside `CoreServices/pboard` (`com.apple.pasteboard.1`).
- **`AppKit` Wiring (`Frameworks/AppKit/NSApplication.m:2543-2566, 2701-2708`):**
  - Implement `setServicesMenu:`, `servicesProvider` / `setServicesProvider:`, `registerServicesMenuSendTypes:returnTypes:`, `validRequestorForSendType:returnType:`, `NSRegisterServicesProvider(id provider, NSString *name)`, `NSUnregisterServicesProvider(NSString *name)`, `NSUpdateDynamicServices()`, and `NSPerformService(NSString *itemName, NSPasteboard *pboard)`.
  - Service invocation flow: `NSPerformService` writes send data to a unique named pasteboard on `pboard` (`com.apple.pasteboard.1`), launches/contacts the provider app via `pbs` XPC (`com.apple.pbs`), invokes `-[provider <NSMessage>:userData:error:]` (standard `NSServicesRequests` selector signature), and reads return types back from the pasteboard into the caller's first responder (`readSelectionFromPasteboard:`).

---

### Pillar 5: `FinderSync` (`FinderSync.framework`) & Atlas (`CoreServices/Filer/`) Integration

#### 5.1 `FinderSync.framework` (`Frameworks/FinderSync/`)
Exports macOS ABI-compatible classes and protocols:
- **`FIFinderSyncController`** (`+defaultController`, `+isExtensionEnabled`, `+showExtensionManagementInterface`):
  - `@property (copy) NSSet<NSURL *> *directoryURLs` (pushed to Atlas over XPC).
  - `-setBadgeImage:label:forBadgeIdentifier:` (transfers PNG/TIFF/symbol representation over XPC).
  - `-setBadgeIdentifier:forURL:` (pushes per-URL badge updates to Atlas).
  - `-targetedURL`, `-selectedItemURLs`, `-badgeIdentifierForURL:`, `-lastUsedDateForItemWithURL:`, `-setTagData:forItemWithURL:completion:`.
- **`FIFinderSync` Protocol & Base Class:**
  - `-beginObservingDirectoryAtURL:`, `-endObservingDirectoryAtURL:`, `-requestBadgeIdentifierForURL:`, `-menuForMenuKind:` (`FIMenuKindContextualMenuForItems`, `FIMenuKindContextualMenuForContainer`, `FIMenuKindContextualMenuForSidebar`, `FIMenuKindToolbarItemMenu`), `toolbarItemName`, `toolbarItemImage`, `toolbarItemToolTip`.

#### 5.2 Atlas (`CoreServices/Filer/`) XPC Bridge
- Atlas runs a dedicated `FLFinderSyncHost` controller that queries `pkd` for enabled `com.apple.FinderSync` extensions and connects to each via `NSExtension` (crash-isolated out-of-process XPC).
- **Badges:** Add `badgeIdentifier` / `badgeImage` to `FLFileItem` (`CoreServices/Filer/FLFileModel.h:31-56`). When Atlas opens a directory inside an extension's `directoryURLs`, `FLFinderSyncHost` calls `beginObservingDirectoryAtURL:` and asynchronously requests badges (`requestBadgeIdentifierForURL:`). Badge overlays render in the bottom-left corner of the file icon (12×12pt @2x Retina, vector/image, semantic ring contrast in Light & Dark).
- **Context Menus & Toolbar:** Add `rightMouseDown:` / `menuForEvent:` contextual `NSMenu` support in `FLBrowserController.m` (currently 0 matches) and an optional extension button slot in `FLToolbarContentView` (`FLBrowserController.m:135-210`). Menu items returned from `menuForMenuKind:` are serialized as `{title, imageData, tag, actionUUID}` descriptors (never raw `NSMenu` pointers) and dispatched back to the `.appex` on click.
- **Crash Isolation:** If a `FinderSync` `.appex` crashes or hangs (>500ms timeout on `menuForMenuKind:`), `FLFinderSyncHost` drops its badges/menu items cleanly without stalling or crashing Atlas.

---

## 4. Cross-Stage Unification Contract (`P8-DOC`, `P8-NETFS`, `P8-MIDI`, `P8-VPN`)

All four Phase 8 stages consume `PlugInKit` (`pkd`) + `NSExtension` directly instead of inventing custom `.appex` loaders:

| Stage & Research Doc | Extension Point(s) | Principal / Context Protocol | Process Model & Special Transport | UI Hosting & Settings |
|---|---|---|---|---|
| **`P8-DOC`** (`quicklook-launchservices-uttype-document-architecture.md:102,118,391`) | `com.apple.quicklook.preview`, `com.apple.quicklook.thumbnail` | `QLPreviewProvider`, `QLThumbnailProvider`; `NSExtensionAttributes.QLSupportedContentTypes` | `pkd` discovery + `NSExtension` per-request XPC; 30s idle watchdog; `SIGKILL` survival; `IOSurface` bitmap handoff | `CALayerHost` / `NSRemoteView` for interactive previews; toggleable in Harmony Settings → Extensions → QuickLook |
| **`P8-NETFS`** (`network-filesystems-smb-nfs-webdav-fileprovider-architecture.md:174-204`) | `com.apple.fileprovider-nonui`, `com.apple.FinderSync` (optional badges) | `NSFileProviderReplicatedExtension` (`enumerateItems`, `fetchContents`, `createItem`/`modifyItem`/`deleteItem`) | `fileproviderd` discovers via `pkd` & connects via `NSExtension._extensionContextForUUID:`; exempt from 30s idle kill while mounted; `xpc_fd` zero-copy file handoff | Headless (`fileprovider-nonui`) + Atlas badges via Pillar 5 `FinderSync`; toggleable in Settings → Extensions → File Providers |
| **`P8-MIDI`** (`coremidi-auv3-proaudio-plugin-architecture.md:180-200,262-285`) | `com.apple.AudioUnit`, `com.apple.AudioUnit-UI` | `AUAudioUnit`, `AUHostExtensionContext` / `AURemoteExtensionContext`, `AUViewController`; `NSExtensionAttributes.AudioComponents` | `pkd` discovery + `NSExtension` crash-isolated `.appex` (`SIGKILL` survival) + `mach_vm_remap` RT audio shared memory alongside XPC control plane | `EXHostViewController` / `NSRemoteView` + `SkyLightServer` `CALayerHost` for `_CAUI_fetchRemoteAUv3ViewController`; Settings → Extensions → Audio Units |
| **`P8-VPN`** (`vpn-networkextension-utun-proxy-architecture.md:104-129,218`) | `com.apple.networkextension.packet-tunnel`, `app-proxy`, `filter-data` | `NEPacketTunnelProvider`, `NEAppProxyProvider`, `NEFilterDataProvider` | `nesessionmanager` resolves `.appex` via `pkd`, spawns via `launchd` (`system` or `gui/<uid>`), passes `utunN` fd via `xpc_dictionary_set_fd`; exempt from idle kill while tunnel active | Headless; status & enable/disable in Harmony Settings → Extensions & Network |

---

## 5. Upstream-First, Licensing, FREEDOM Policy & Dual-Arch Parity

### 5.1 Upstream-First & License Audit

| Candidate / Component | License | Decision | Rationale |
|---|---|---|---|
| `Libraries/Libsystem/libxpc` + `Frameworks/Foundation/NSXPCConnection*` | BSD / MPL-2.0 (in-tree) | **ACCEPT (Reuse)** | Already dual-arch, `P8-APP-2` complete, has `DISPATCH_PROC_EXIT` crash detection and endpoint marshaling. |
| `BSD/sbin/launchd` (`b14xpc.c`) | APSL-2.0 (in-tree) | **ACCEPT (Extend)** | Already implements `B14_ROUTINE_BOOTSTRAP`, `BOOTOUT`, `SPAWN_XPC_SERVICE (0x340)`, and `gui/<uid>`/`system` domains. |
| `contrib/sqlite3` (SQLite 3.46.0) | Public Domain (in-tree) | **ACCEPT (Reuse)** | Zero external deps; powers `pkd.sqlite3` and `btm.sqlite3` in WAL mode. |
| `CoreServices/lsd` + `Frameworks/UniformTypeIdentifiers` | BSD-2-Clause / MPL-2.0 (in-tree) | **ACCEPT (Reuse)** | Provides bundle scanning, `FSEvents` hook, and UTI DAG for `UTI-CONFORMS-TO`. |
| `CoreServices/SkyLightServer` (`CARenderServerCore.c`) | MPL-2.0 (in-tree) | **ACCEPT (Extend)** | Already composites cross-process `IOSurface` and reaps dead client contexts (`L1491-1511`). |
| `xdg-desktop-portal` / `flatpak` / `glib` / `GDBus` | LGPL-2.1+ | **REJECT** | D-Bus/Linux-centric, incompatible with macOS `NSExtension`/`PlugInKit` ABI, introduces LGPL dynamic-linking/relinking obligations and GLib main-loop bloat. |
| GNUstep `gpbs` / `make_services` (`gnustep-gui` / `gnustep-base`) | LGPL-2.1+ / GPL-3.0 | **REJECT** | GPL/LGPL licensing and Distributed Objects (`NSDistantObject`) architecture incompatible with EdenOS's clean-room Mach/XPC + MPL-2.0/BSD stack. |
| Apple `PlugInKit` / `ServiceManagement` binaries | Proprietary | **REJECT** | Clean-room re-implementation strictly from public Apple headers, manpages (`pluginkit(8)`, `sfltool(1)`), and documented ABI. |

### 5.2 FREEDOM Policy (Non-Negotiable)
- **Zero Signing / Notarization / Entitlement Gates:** Unsigned, ad-hoc signed (`codesign -s -`), re-signed, or locally compiled `.appex` bundles, `SMAppService` LoginItems, LaunchAgents, LaunchDaemons, `SMJobBless` helpers, and `NSServices` providers MUST register, enable, and execute freely. No Apple Developer ID, hardened runtime, notarization ticket, or `com.apple.security.app-sandbox` entitlement is ever required or enforced.
- **Zero Blocking TCC Nag Walls:** Registering an `SMAppService` agent/daemon immediately transitions to `SMAppServiceStatusEnabled` (never stuck in `RequiresApproval` behind a modal blocker).
- **Full User Agency & Transparency:** Every registered extension and background item is visible and instantaneously toggleable (`Enabled` ↔ `Disabled` / `Ignore`) in Harmony **Settings → Login Items & Extensions** and via `pluginkit -e ignore` / `sfltool dumpbtm`, with persistence across reboots.

### 5.3 Dual-Arch (`arm64` + `amd64`) Parity Considerations
- **Fat Mach-O `.appex` Bundles:** `pkd` and `launchd` accept universal (`arm64` + `x86_64`) and single-arch Mach-O `.appex` executables; `Makefile` targets must enforce `-mno-avx -mno-avx2` on `amd64` (matching `Frameworks/ServiceManagement/Makefile:25-33`).
- **`NSExtensionMain` Symbol & Calling Convention:** Exported with C linkage (`extern int NSExtensionMain(int argc, const char **argv);`) from `Foundation` (and re-exported by `PlugInKit` / `ExtensionFoundation`). `NSXPCConnection` proxy trampolines (`NSXPCConnection.m:562-615`) already handle AAPCS64 and SysV AMD64 ABI differences; new `xpc_fd` out-of-band arrays must use fixed-width `int32_t` / `uint64_t` wire types (zero `long` or pointer-width assumptions).
- **Remote UI `IOSurface` Rendering:** `CALayerHost` and `CA_NODE_HAS_HOST_CONTEXT` operate purely on global `IOSurfaceID` (`uint32_t`) and `CAContextID` (`uint32_t`) inside `SkyLightServer`—identical on `arm64` HVF (Metal/software) and `amd64` TCG (software rasterizer) with no GPU-specific assumptions.

---

## 6. Proposed Staged Implementation Plan (`P8-EXT-1` .. `P8-EXT-4`)

Each work package has **disjoint file ownership**, explicit dependencies, and dual-arch (`arm64` + `amd64`) verification gates.

### `P8-EXT-1`: `PlugInKit` (`pkd`, `pluginkit(8)`) & `NSExtension` / `NSItemProvider` Core Runtime
- **Dependencies:** `P8-APP-2` (DONE: `NSXPCConnection`), `P8-DOC-1` (optional soft hook for `lsd` `FSEvents`; works standalone via `pluginkit -a` and direct scan).
- **File Ownership:**
  - `CoreServices/pkd/` (new: daemon, SQLite WAL registry, election manager, `com.apple.pluginkit.pkd.plist`)
  - `BSD/usr.bin/pluginkit/` (new: `pluginkit(8)` CLI)
  - `Frameworks/PlugInKit/` (new: `PlugInKit.framework` client library)
  - `Frameworks/Foundation/NSExtension*.{h,m}`, `Frameworks/Foundation/NSItemProvider.{h,m}`, `Frameworks/Foundation/NSXPCConnection.m` (add `xpc_fd` TLS marshaling only)
  - `BSD/sbin/launchd/b14xpc.c` (extend `0x340` for `gui/<uid>` + `EDEN_APPEX_INSTANCE_UUID` scoping)
- **Dual-Arch Parity Gates (`arm64` + `amd64`):**
  - Build a sample unsigned `.appex` (`EchoExt.appex`) for both `arm64` and `amd64`.
  - `pluginkit -a EchoExt.appex && pluginkit -m -v` lists the plugin with `+` election and valid UUID.
  - Host test calls `+[NSExtension extensionsWithMatchingAttributes:completion:]` + `beginExtensionRequestWithInputItems:completion:` passing an `NSItemProvider` file URL (`xpc_fd`) and receives transformed return items.
  - **Crash Isolation Gate:** Send `SIGKILL` to `EchoExt.appex` mid-request; host process survives with exit code 0, receives `requestInterruptionBlock(uuid)` within 500ms, and successfully completes a second request (auto-respawn).
  - `pluginkit -e ignore -i org.edenos.EchoExt` hides the extension from subsequent queries; `-e use` restores it.

### `P8-EXT-2`: `ServiceManagement` (`SMAppService`), `backgroundtaskmanagementd`, `launchd` Persistence & `sfltool`
- **Dependencies:** None (can run in parallel with `P8-EXT-1`; coordinate only on `BSD/sbin/launchd/b14xpc.c` if batched).
- **File Ownership:**
  - `CoreServices/backgroundtaskmanagementd/` (new: daemon + `btm.sqlite3` + plists)
  - `BSD/usr.bin/sfltool/` (new: `sfltool dumpbtm`)
  - `Frameworks/ServiceManagement/ServiceManagement.m` (replace `SMAppService` & `SMLoginItemSetEnabled` stubs)
  - `CoreServices/loginwindow/` (add `LoginItems` launch pass querying `backgroundtaskmanagementd`)
  - `BSD/sbin/launchd/b14xpc.c` (persist `b14_disabled` overrides across reboot)
- **Dual-Arch Parity Gates (`arm64` + `amd64`):**
  - Unsigned sample app registers `SMAppService.agentServiceWithPlistName:` (`BundleProgram`), `loginItemServiceWithIdentifier:`, and `mainAppService`; all return `SMAppServiceStatusEnabled` immediately (FREEDOM).
  - `sfltool dumpbtm` displays all 3 items with accurate paths and `enabled` disposition; `launchctl print gui/<uid>/<label>` confirms the agent is running.
  - **Reboot Persistence Gate:** Reboot QEMU guest; verify `btm.sqlite3` and `launchd` disabled state persist, and `loginwindow` spawns the registered LoginItem automatically.
  - Call `unregisterAndReturnError:`; verify job stops (`launchctl print` returns not found) and `status == SMAppServiceStatusNotRegistered`.

### `P8-EXT-3`: `ExtensionFoundation` / `ExtensionKit`, `SkyLightServer` Remote UI (`CALayerHost` / `NSRemoteView`) & `FinderSync` Bridge
- **Dependencies:** `P8-EXT-1`.
- **File Ownership:**
  - `Frameworks/ExtensionFoundation/` (new)
  - `Frameworks/ExtensionKit/` (new: `EXHostViewController`)
  - `Frameworks/QuartzCore/CALayerHost.{h,m}` (new)
  - `CoreServices/SkyLightServer/CARenderProto.h`, `CARenderServerCore.c` (add `CA_NODE_HAS_HOST_CONTEXT` + `CA_MSG_REMOTE_VIEW_EVENT`)
  - `Frameworks/FinderSync/` (new: `FIFinderSyncController`, `FIFinderSync`)
  - `CoreServices/Filer/FLFileModel.h`, `FLFinderSyncHost.{h,m}`, `FLBrowserController.m` (add badge property, `rightMouseDown:` context menu hook, toolbar slot)
- **Dual-Arch Parity Gates (`arm64` + `amd64`):**
  - Sample UI `.appex` renders a colored view via `EXHostViewController` / `CALayerHost` inside a host window; mouse click inside the hosted rect is received by the `.appex` PID; `SIGKILL` of the `.appex` removes the hosted layer cleanly without crashing `SkyLightServer` or the host app.
  - Sample `FinderSync` `.appex` registers a badge + context-menu action on `/tmp/sync-test`; Atlas displays the badge and executes the menu action over XPC; killing the `FinderSync` `.appex` leaves Atlas responsive.

### `P8-EXT-4`: Share Sheet (`NSSharingService`), Classic Services (`NSServices` / `pbs`) & Harmony Settings UI
- **Dependencies:** `P8-EXT-1`, `P8-EXT-2`, `P8-EXT-3`.
- **File Ownership:**
  - `CoreServices/pbs/` (new: `NSServices` scanner daemon + `com.apple.pbs.plist`)
  - `Frameworks/AppKit/NSSharingService.{h,m}`, `NSSharingServicePicker.{h,m}`, `NSApplication.m` (services menu & `NSPerformService` / `NSRegisterServicesProvider`)
  - `CoreServices/SystemSettings/SSBackend.{h,m}`, `SSAppController.m`, `SSLoginItemsExtensionsPane.{h,m}` (new Harmony pane for `com.apple.LoginItems-Settings.extension` & `com.apple.ExtensionsPreferences`)
- **Harmony Visual Craft & Dual-Arch Gates (`arm64` + `amd64`):**
  - Built-in + third-party `.appex` Share Sheet items appear in `NSSharingServicePicker` popover and complete a share request.
  - Classic `NSServices` provider app transforms text via `NSPerformService` through `pbs` + `pboard`.
  - `SMAppService.openSystemSettingsLoginItems()` opens Harmony Settings directly to **Login Items & Extensions**, where toggling an extension or login item updates `pkd` / `btm` live.
  - **Mandatory Visual Quality Gate:** Capture 2x Retina QMP screenshots in **both Light and Dark modes** (`NSAppearance` semantic tokens, frosted `NSVisualEffectView`, crisp vector symbols, zero clipped text/overlapping badges) for (1) `NSSharingServicePicker` popover, (2) Atlas `FinderSync` badges + context menu, and (3) Harmony **Settings → Login Items & Extensions**, passing a `>= 2`-pass Vision-Critique review before closure.

---

## 7. Open Questions & Risks for Director Review

1. **`launchd` `0x340` Domain Scoping (`b14xpc.c:515-566`):** `B14_ROUTINE_SPAWN_XPC_SERVICE (0x340)` currently imports jobs into `root_jobmgr`. Moving `.appex` spawning into `gui/<uid>` requires ensuring `jobmgr_b14_find_gui_domain` is always initialized before the first GUI app launches an extension; fallback to `posix_spawn` + anonymous Mach endpoint in `pkd` mitigates early-boot races.
2. **Coordinate `P8-DOC-1` (`lsd` SQLite) vs. `P8-EXT-1` (`pkd` SQLite):** Should `pkd` own its own `pkd.sqlite3` (recommended here for crash isolation and clean ownership boundaries, mirroring macOS) and subscribe to `lsd` notifications, or share tables inside `lsd.sqlite3`? Keeping `pkd.sqlite3` separate avoids lock contention and lets `P8-EXT-1` land independently of `P8-DOC-1`.
3. **Remote View Keyboard Focus Routing in `SkyLightServer`:** Forwarding mouse hit-testing into `CALayerHost` is straightforward via existing layer bounds, whereas IME/text-input focus (`NSTextInputClient`) across processes can be subtle. Recommendation: ship direct mouse + key-down/key-up forwarding in `P8-EXT-3` (sufficient for AUv3, QuickLook, and Share sheets) and defer full cross-process IME composition if needed.
4. **System-Wide `SMAppService.daemonServiceWithPlistName:` Privilege Boundary:** Under FREEDOM, non-root apps calling `registerAndReturnError:` for a `LaunchDaemon` need `backgroundtaskmanagementd` (running as root in `system` domain) to bootstrap into `system` without a blocking admin modal; confirm whether single-user desktop sessions should allow immediate daemon registration or gate only on explicit user toggle in Settings.
