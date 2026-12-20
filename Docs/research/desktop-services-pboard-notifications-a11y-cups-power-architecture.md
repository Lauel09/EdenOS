<!-- SPDX-License-Identifier: MPL-2.0 -->
# EdenOS Desktop Integration Services Architecture: Pasteboard & Drag-and-Drop, UserNotifications, Accessibility (`AXUIElement`), CUPS Printing, and Power/Thermal Management

**Author:** Slot #6 (Dedicated Research Track)  
**Date:** 2026-12-20  
**Status:** Architecture Specification — Ready for Director Audit & Phase 8 Promotion (`P8-DSK-1`..`P8-DSK-4`)  
**Target Architectures:** Dual-Arch Parity (`arm64` + `amd64`), Real Hardware (ACPI / DeviceTree / PCIe) + QEMU (`virt` / `q35`)  
**Cross-References:**
- [`Docs/research/networking-bonjour-security-keychain-architecture.md`](./networking-bonjour-security-keychain-architecture.md) (in-tree `mDNSResponder` / `libdns_sd` for `_ipp._tcp` & `_ipps._tcp`, shared `OpenSSL 3.5 LTS` for IPPS TLS 1.3, `configd` `SCDynamicStore` Mach MIG)
- [`Docs/research/display-colorsync-hid-input-architecture.md`](./display-colorsync-hid-input-architecture.md) (`SkyLightServer` multi-monitor logical coordinates, `hidd` HID activity / `CGEventTap` under FREEDOM policy)
- [`Docs/research/storage-fsevents-spotlight-architecture.md`](./storage-fsevents-spotlight-architecture.md) (`Filer.app` drag-and-drop & file promises, `LaunchServices` `lsd`, in-tree `SQLite 3.46.0` WAL)
- [`Docs/fleet/ROADMAP.md`](../fleet/ROADMAP.md) (Phase 7/8 dependency & disjoint-ownership rules)

---

## 1. Executive Summary & Current-State Gap Audit

### Executive Summary
EdenOS has already closed Layers 1, 2, and 4 to 100% (`XNU`, `launchd`, `libxpc`, `libdispatch`, `CoreFoundation`, `Onyx2D`/`CoreGraphics`, `IOKitUser`, `SkyLightServer`, `SystemUIServer`, `distnoted`, `notifyd`, `mDNSResponder`), yet five everyday desktop integration subsystems remain either half-wired, ABI-broken, or completely absent:

1. **Clipboard & Cross-Process Drag-and-Drop:** `CoreServices/pboard/store.c` already implements `PB_FLAVOR_PROMISED` lazy promises, `pb_promise_resolver_fn`, `pb_store_peer_disconnected()`, and on-the-fly UTF-8/UTF-16 UTI translation — **but `CoreServices/pboard/main.c:258` zero-initializes `pb_store_config_t`**, leaving `promise_resolver == NULL` and never monitoring `MACH_NOTIFY_DEAD_NAME`. Meanwhile, `AppKit`'s `NSPasteboard.m` hardcodes single-item `item_id = 1` (colliding with `pbcopy.c:110` which writes `item_id = 0`), ignores `owner:`, lacks `NSPasteboardItem`, and `NSDraggingManager.m:48` is an empty no-op with zero `SkyLightServer` cross-process drag-and-drop routing.
2. **Notification Center & `UserNotifications.framework`:** `CoreFoundation/CFUserNotification.c:109` already speaks Apple's `com.apple.UNCUserNotification` Mach protocol, and `distnoted`/`notifyd` are live, **but `UserNotifications.framework`, `NSUserNotification`, and `usernoted` do not exist**, and `SystemUIServer` has no Notification Center drawer, banner queue, or Do Not Disturb / Focus state.
3. **Accessibility (`AXUIElement` / `NSAccessibility`):** `HIServices.c:4-6` **violates EdenOS's FREEDOM policy** by hardcoding `AXAPIEnabled() = 0` and `AXIsProcessTrusted() = 0` while exporting zero `AXUIElement*` / `AXObserver*` / `AXValue*` symbols. Worse, `AppKit/NSAccessibility.m:4-281` has an **ABI-breaking constant bug**: every attribute/role/action constant is set to its ObjC symbol name (`@"NSAccessibilityRoleAttribute"`, `@"NSAccessibilityButtonRole"`) instead of Apple's canonical wire strings (`@"AXRole"`, `@"AXButton"`).
4. **Printing & PDF Output (`CUPS` / `PrintCore` / `NSPrintOperation`):** `CoreGraphics/CGPDFContext.m` + `Onyx2D/O2PDFContext.m` already provide a working PDF writer (used by `NSPrintOperationFile`), **but `PrintCore.{h,c}` is empty (23 bytes), `NSPrinter.m` is an empty class, `NSDisplay.m:1101` (`runModalPrintPanelWithPrintInfoDictionary:`) throws `NSUnimplementedMethod()`, and `CUPS` is absent.** Adopting **OpenPrinting `CUPS 2.4.x` (`Apache-2.0 WITH LLVM-exception`)** with **PDF-native IPP Everywhere / AirPrint** over in-tree `mDNSResponder` + `OpenSSL 3.5 LTS` delivers full real-world network/USB printing with **zero GPL/AGPL Ghostscript**.
5. **Power, Sleep & Thermal Management (`IOKit` PM / `powerd` / `pmset`):** **Apple APSL-2.0 `Kernel/IOKitUser/pwr_mgt.subproj` (`IOPMLib`, `IOPMAssertions`, `IOPMEnergyPrefs`) and `ps.subproj` (`IOPowerSources`) plus XNU's `IOPMrootDomain` are ALREADY compiled and staged in `IOKit.framework`!** Every call fails today purely because **no `powerd` daemon checks in for `com.apple.PowerManagement.control` (`MIG subsystem 73000`) or `com.apple.iokit.powerdxpc`**, `IOACPIFamily` lacks ACPI battery/AC/thermal/S3 drivers, ARM64 lacks a DT/PSCI power source/suspend driver, `loginwindow.c:1109` prints `"Display sleep unavailable"`, `NSWorkspace` never posts sleep/wake notifications, and `pmset`/`caffeinate` are missing.

### Concrete Current-State Gap Audit Table

| Subsystem | macOS 15 Reference Behavior | EdenOS Today (Exact `file:line` Citations) | Broken / Stubbed Behaviors & Dual-Arch Gaps |
| :--- | :--- | :--- | :--- |
| **1a. Pasteboard Daemon (`pboard`)** | Multi-item Mach service (`com.apple.pasteboard.1`), lazy promise callbacks to owner task, dead-name cleanup, UTI translation, changeCount. | `CoreServices/pboard/main.c:258-260`, `pboard_proto.h:20-41`, `store.h:55-70`, `store.c:555-560`, `BSD/usr.bin/pbcopy/pbcopy.c:110`, `pbpaste/pbpaste.c:92` | `main.c:258` passes zeroed `pb_store_config_t` (`promise_resolver = NULL`); no reverse Mach callback opcode in `pboard_proto.h`; no `MACH_NOTIFY_DEAD_NAME` cleanup (`pb_store_peer_disconnected` unreachable); `pbcopy.c:110` uses `item_id=0` while `NSPasteboard.m:281` uses `item_id=1`. |
| **1b. `NSPasteboard` & `NSDragging`** | `NSPasteboardItem`, `NSPasteboardWriting`/`Reading`, `NSPasteboardItemDataProvider`, `NSDraggingSession`, `NSDraggingItem`, `NSFilePromiseProvider`. | `Frameworks/AppKit/NSPasteboard.m:73-387`, `NSDragging.h:1-60`, `NSDraggingManager.m:44-50`, `NSWindow-Drag.m:46-61` | `_EdenPasteboard` ignores `owner:` (`NSPasteboard.m:255,263`), hardcodes single-item `item_id=1`, falls back to `/tmp/eden-pboard-*.utf8` (`NSPasteboard.m:187`), lacks `NSPasteboardItem`/`pasteboardItems`. `NSDraggingManager.m:48` `dragImage:...` is a no-op stub; `NSDraggingSession` missing. |
| **1c. Compositor Cross-App Drag** | WindowServer drag session: floating overlay window (`kCGDraggingWindowLevel`), cross-app hit-test, `draggingEntered:`/`Updated:`/`Exited:`/`performDragOperation:` IPC. | `CoreServices/SkyLightServer/SkyLightServer.c:216-218, 2989-3114` | `g_drag_wid` only moves window titlebars (`W7SKY wm drag-start`). Zero cross-process drag-and-drop session state, zero drag-image overlay surface, zero drop-target routing. |
| **2a. `UserNotifications` & `NSUserNotification`** | `UserNotifications.framework` (`UNUserNotificationCenter`, `UNNotificationRequest`, `UNNotificationAction`, categories) + legacy `Foundation` `NSUserNotification` + `CFUserNotification`. | `Frameworks/CoreFoundation/CFUserNotification.c:109, 180-249`; `Frameworks/UserNotifications/` (absent); `Frameworks/Foundation/` (`NSUserNotification`: 0 matches) | `CFUserNotification` sends XML plist Mach msgs to `com.apple.UNCUserNotification` which has no listener (falls back to `CFLog` at line 249). `UserNotifications.framework` and `NSUserNotification` do not exist. |
| **2b. `usernoted` & Notification Center UI** | Persistent SQLite history, interactive banner queue, DND/Focus filter, Notification Center drawer in Menu Bar. | `CoreServices/distnoted/main.c:66-71`, `CoreServices/SystemUIServer/StatusBarIPC.h:29-34`, `SystemUIServer.m:115, 1938` | `distnoted` & `notifyd` work for low-level IPC, but no `usernoted` daemon exists. `SystemUIServer` has only 4 popovers (`Sound`, `Network`, `Appearance`, `Clock`); no banner overlay, no Notification Center drawer, no DND state. |
| **3a. `HIServices` `AXUIElement` API** | `AXUIElementCreateSystemWide`, `AXUIElementCreateApplication(pid)`, `AXUIElementCopyAttributeValue`, `AXUIElementPerformAction`, `AXObserverCreate`, `AXValueCreate`, `AXIsProcessTrusted`. | `Frameworks/ApplicationServices/HIServices/HIServices.c:3-6`, `HIServices.h:1-8`, `ApplicationServices/Makefile:95` | **FREEDOM violation:** `AXAPIEnabled()`, `AXIsProcessTrusted()`, `AXIsProcessTrustedWithOptions()` all return `0`! Zero `AXUIElement*`/`AXObserver*`/`AXValue*` exports. |
| **3b. `AppKit` `NSAccessibility`** | `AX*` wire strings (`@"AXRole"`, `@"AXTitle"`, `@"AXButton"`, `@"AXPress"`), `@protocol NSAccessibility`, per-control tree + Mach/XPC server endpoint. | `Frameworks/AppKit/NSAccessibility.h:1-306`, `NSAccessibility.m:4-302` | **ABI bug:** all 270+ constants use `"NSAccessibility..."` instead of `"AX..."` wire values (`NSAccessibility.m:4-281`). `NSAccessibilityPostNotification` (line 283), `RoleDescription` (line 290), `UnignoredAncestor` (line 298) are empty/`nil`. No AppKit AX server endpoint. |
| **4a. `CUPS` & IPP Everywhere** | `cupsd` + `libcups.2.dylib` + `lp`/`lpstat`/`lpadmin`/`cancel`, mDNS `_ipp._tcp`/`_ipps._tcp` auto-discovery, driverless PDF/URF/PWG printing. | Absent from tree (`BSD/usr.sbin/mDNSResponder/` and `OpenSSL 3.5` from `P8-NET-1` available in-tree) | No `cupsd`, no `libcups.2.dylib`, no `lp*` CLI utilities, no IPP Everywhere discovery or job spooler on either arch. |
| **4b. `PrintCore` & AppKit Printing** | `PrintCore.framework` (`PMCreateSession`, `PMPageFormat`, `PMPrintSettings`), `NSPrinter`, `NSPrintInfo`, `NSPrintPanel`, `NSPrintOperation` -> `CGPDFContext` -> CUPS. | `Frameworks/ApplicationServices/PrintCore/PrintCore.{h,c}` (empty), `AppKit/NSPrinter.m:12-14` (empty), `NSPrintPanel.m:26` -> `NSDisplay.m:1101`, `NSPrintOperation.m:208-237`, `CoreGraphics/CGPDFContext.m:82-155` | `PrintCore` exports 0 symbols; `NSPrinter` is empty; `NSDisplay` print/page-layout panels throw `NSUnimplementedMethod()`. `CGPDFContext` (`O2PDFContext.m`) already generates valid PDFs for `NSPrintOperationFile`, ready to feed CUPS directly. |
| **5a. `powerd` & `IOKit` PM/PS** | `powerd` serving `com.apple.PowerManagement.control` (MIG `73000`) & `com.apple.iokit.powerdxpc`, `IOPMAssertion*`, `IOPSCopyPowerSourcesInfo`, `notifyd` battery keys. | `Kernel/IOKitUser/Makefile:32-36, 46-49, 76, 336`, `pwr_mgt.subproj/powermanagement.defs:30`, `IOPMLibPrivate.h:132`, `IOPMAssertions.c:41`, `ps.subproj/IOPowerSources.c:49, 105-290` | **Client library already built & staged in `IOKit.framework`!** Fails at runtime solely because no `powerd` daemon listens on `com.apple.PowerManagement.control` / `com.apple.iokit.powerdxpc` or publishes `notifyd` power source keys. |
| **5b. Kernel Power/Thermal, Shell & CLI** | XNU `IOPMrootDomain`, ACPI `_BST`/`_BIF`/`_PSR`/`_TZ`/S3 (`amd64`), DT/PSCI (`arm64`), `SkyLightServer` idle/DPMS, `NSWorkspace` sleep/wake, `pmset`/`caffeinate`, battery menu item. | `Kernel/xnu/iokit/Kernel/IOPMrootDomain.cpp:735`, `Kernel/Extensions/IOACPIFamily/`, `CoreServices/loginwindow/loginwindow.c:1109`, `SkyLightServer.c:3590`, `AppKit/NSWorkspace.m:11-13` | `IOACPIFamily` has 0 battery/AC/thermal/S3 drivers; ARM64 lacks DT/PSCI battery/suspend nub; `loginwindow.c:1109` prints `"Display sleep unavailable"`; `SkyLightServer` has no idle-dim/sleep timer; `NSWorkspace` never posts sleep/wake; `SystemUIServer` has no battery item; `pmset`/`caffeinate` absent. |

---

## 2. Apple/macOS Technical Mechanisms (First-Principles)

### 2.1 Clipboard (`pboard` / `NSPasteboard`) & Cross-Process Drag-and-Drop (`SkyLightServer`)

#### Pasteboard Data Model & Lazy Promise Protocol
On macOS, `pboard` owns named pasteboards (`com.apple.pasteboard.clipboard`, `.find`, `.font`, `.ruler`, `.drag`, plus unique UUID pasteboards `com.apple.pasteboard.unique-<n>`). Each pasteboard stores:
- A monotonic 64-bit **`changeCount`** incremented on every `clearContents` / `declareTypes:owner:`.
- An **`owner_peer_id`** (audit-token PID) + **`owner_callback_port`** (Mach send right to the owning process's background promise-server port, watched via `mach_port_request_notification(..., MACH_NOTIFY_DEAD_NAME, ...)`).
- An ordered array of **`pb_item_t`** entries (1-based `item_id` assigned monotonically — fixing the `pbcopy` `0` vs `NSPasteboard` `1` mismatch by canonicalizing `item_id == 0` in `pb_store_put_flavor` to auto-assign item `1`). Each item holds an ordered list of flavors `(uti, flags, data_or_promise)`.

**Lazy Promise Resolution (Zero-Deadlock Design):**
1. Owner calls `PB_OP_REGISTER_PROMISE_PORT` passing a Mach send right (`callback_port`) handled on a dedicated background `dispatch_queue` inside `AppKit` (never blocking the main thread if the owner is synchronously reading its own pasteboard, and bounded by a `2500 ms` timeout in `pboard`).
2. Owner writes flavor with `PB_FLAVOR_PROMISED` (`data_len = 0`).
3. When a reader calls `PB_OP_GET_FLAVOR_DATA`, `pb_store_get_flavor_data` releases the store mutex (`store.c:555-560` already does this!) and invokes `promise_resolver`, which sends `PB_CB_PROVIDE_DATA(pb_name, item_id, uti)` over `owner_callback_port`.
4. The owner's `NSPasteboardItemDataProvider` (`-pasteboard:item:provideDataForType:`) or legacy owner (`-pasteboard:provideDataForType:`) materializes the bytes and replies with an OOL descriptor; `pboard` caches the resolved bytes on the flavor (clearing `PB_FLAVOR_PROMISED`) so subsequent reads are instantaneous.
5. On owner exit/crash, `MACH_NOTIFY_DEAD_NAME` fires on `pboard`'s notification port → `pb_store_peer_disconnected(store, owner_peer_id)` marks unfulfilled promises as `PB_ERR_PROMISE_FAILED` and reaps orphaned unique pasteboards. If the owner is quitting cleanly, `NSApplication` calls `PB_OP_RESOLVE_ALL_PROMISES` (or flushes promised text/RTF/file-URL flavors under a 4 MiB threshold) before exit.

**UTI Type Negotiation:**
- Reuse `UniformTypeIdentifiers.framework` (already 100% done in Layer 4) and `CoreServices/pboard/uti_translate.c` to map legacy `NS*PboardType` ↔ canonical UTIs (`NSStringPboardType` ↔ `public.utf8-plain-text`, `NSFilenamesPboardType` ↔ `public.file-url` array, `NSTIFFPboardType` ↔ `public.tiff`, `NSPDFPboardType` ↔ `com.adobe.pdf`, `NSRTFPboardType` ↔ `public.rtf`, `NSHTMLPboardType` ↔ `public.html`) and synthesize UTF-8 ↔ UTF-16LE/BE on demand.

#### Cross-Process Drag-and-Drop Protocol (`NSDraggingSession` ↔ `SkyLightServer`)
macOS drag-and-drop separates **payload transport** (`NSPasteboardNameDrag` in `pboard`) from **spatial hit-testing, visual overlay, and lifecycle arbitration** (`SkyLightServer`):

```
Source App (AppKit)               pboard                    SkyLightServer                  Target App (AppKit)
  |                                 |                             |                                |
  |-- clear + write drag items ---->|                             |                                |
  |-- SLSDragBegin(wid, surf_id,    |                             |                                |
  |     hotspot, op_mask, pb_gen) --|---------------------------->|                                |
  |                                 |          [Creates kCGDraggingWindowLevel overlay]            |
  |                                 |          [Captures pointer until mouse-up / ESC]             |
  |                                 |                             |-- SLS_EVT_DRAG_ENTER(x,y) ---->|
  |                                 |                             |<-- SLSDragReply(op_mask) ------|
  |                                 |                             |   (target queries pboard)      |
  |<-- SLS_EVT_DRAG_FEEDBACK(op) ---|-----------------------------|                                |
  |   [On pointer move:]            |                             |-- SLS_EVT_DRAG_UPDATE(x,y) --->|
  |                                 |                             |<-- SLSDragReply(op_mask) ------|
  |   [On mouse-up over target:]    |                             |-- SLS_EVT_DRAG_DROP(x,y) ----->|
  |                                 |                             |   (prepare/perform/conclude)   |
  |                                 |<-- get_flavor_data / promise|------------------------------->|
  |                                 |                             |<-- SLSDragDropResult(ok,op) ---|
  |<-- SLS_EVT_DRAG_END(ok, op) ----|-----------------------------|                                |
  |   [If !ok && slideBack: 180ms   |                             |                                |
  |    compositor slide-back anim]  |                             |                                |
```

Key invariants:
- **Zero compositor blocking:** `SkyLightServer` sends `SLS_EVT_DRAG_{ENTER,UPDATE,EXIT,DROP}` asynchronously to the target window's event port. While waiting for `SLSDragReply` (bounded at `150 ms`), the compositor continues rendering the drag-image `IOSurface` at 60Hz at `(cursor_x - hotspot_x, cursor_y - hotspot_y)` with `0.78` alpha and an optional `+` (Copy) / curved-arrow (Link) Phosphor badge based on modifier keys (`Option` = Copy, `Command` = Move, `Command+Option` = Link) intersected with `source_mask & target_reply_mask`.
- **Window registration:** `NSWindow -registerForDraggedTypes:` registers a bitmask / flag with `SkyLightServer` (`SLSWindowSetAcceptsDrag(wid, true)`) so `SkyLightServer` skips non-accepting windows during hit-testing and only forwards drag IPC to registered windows.
- **Same-process fast path:** When `target_pid == source_pid`, `NSDraggingManager` still routes through `SkyLightServer` for the overlay surface & pointer capture so crossing out of and back into the source app works seamlessly without dual state machines.
- **File Promises (`NSFilePromiseProvider` / `NSFilePromiseReceiver`):** Written to `NSPasteboardNameDrag` as `com.apple.pasteboard.promised-file-content-type` + `com.apple.pasteboard.promised-file-url`; on drop, target supplies destination directory URL via `PB_OP_SET_DROP_DESTINATION` and resolves the promise asynchronously via `pboard` callback.

---

### 2.2 Notification Center & `UserNotifications.framework` (`usernoted`)

#### Architecture & IPC Contracts
- **Daemon:** `/System/Library/CoreServices/usernoted` (LaunchAgent per user session `gui/<uid>`, checking in for two services):
  1. **`com.apple.usernoted.client`** (XPC Mach service) — used by `UserNotifications.framework` (`UNUserNotificationCenter`) and `Foundation` (`NSUserNotificationCenter` legacy bridge).
  2. **`com.apple.UNCUserNotification`** (raw Mach port, exact Apple wire format from `Frameworks/CoreFoundation/CFUserNotification.c:109-225`) — renders modal/sheet system alerts for `CFUserNotificationDisplayAlert` / `CFUserNotificationCreate`!
- **Persistent Store (in-tree `SQLite 3.46.0` WAL):** `~/Library/Application Support/EdenOS/usernoted/notifications.db` with tables:
  - `delivered(id TEXT PRIMARY KEY, bundle_id TEXT, thread_id TEXT, category_id TEXT, title TEXT, subtitle TEXT, body TEXT, user_info BLOB, sound TEXT, badge INT, delivered_at REAL, read_flag INT, dismissed_flag INT)`
  - `pending(id TEXT PRIMARY KEY, bundle_id TEXT, request_plist BLOB, trigger_type INT, fire_at REAL, repeats INT)` (supports `UNTimeIntervalNotificationTrigger` and `UNCalendarNotificationTrigger` driven by a single coalesced `dispatch_source_t` timer in `usernoted`)
  - `app_prefs(bundle_id TEXT PRIMARY KEY, enabled INT DEFAULT 1, style INT DEFAULT 1, sound INT DEFAULT 1, badge INT DEFAULT 1)` (user-controllable mute/banner-style in Harmony Settings)
  - `focus_state(key TEXT PRIMARY KEY, value TEXT)` (Do Not Disturb / Focus schedule & active toggle, mirrored to `notifyd` key `com.edenos.focus.dnd` so `SystemUIServer` and apps can observe it in `O(1)`).
- **FREEDOM Policy Compatibility:**
  - `UNUserNotificationCenter.requestAuthorizationWithOptions:completionHandler:` **never** blocks the user with a nag popup; it checks `app_prefs` (defaulting to `UNAuthorizationStatusAuthorized` with alerts, sounds, and badges enabled) and immediately invokes `completionHandler(YES, nil)`. Users can mute or silence any app at any time from **System Settings → Notifications** or the banner's `⋯` overflow menu.
- **Interactive Action Callbacks:**
  - When a user clicks a banner or an action button (`UNNotificationAction` / `UNTextInputNotificationAction`), `usernoted` launches/activates the target app via `LaunchServices` (`lsd`) if needed and delivers an XPC `response` message (`action_id`, `user_text`, `notification_id`) to the app's `UNUserNotificationCenterDelegate` (`userNotificationCenter:didReceiveNotificationResponse:withCompletionHandler:`).
- **Legacy `NSUserNotification` Bridge:**
  - Implemented in `Frameworks/Foundation/NSUserNotification.{h,m}` as a thin client over the same `com.apple.usernoted.client` XPC protocol, translating `NSUserNotification` ↔ `UNNotificationRequest` and `NSUserNotificationCenterDelegate` ↔ `UNUserNotificationCenterDelegate`.

#### EdenOS Harmony UI Integration (Banners & Notification Center Drawer)
- **Visual Language (Zero Apple Clones, Opt-In Blur Off by Default):**
  - Rendered by a lightweight `SystemUIServer` UI host (or dedicated `NotificationCenterUI` agent sharing `StatusBarIPC.h` mutual-exclusion with menu bar popovers):
  - **Palette:** Warm Alabaster surface (`#F7F5F0`, `1px` border `#E3DFD6`) in Light mode; Deep Slate (`#1E2026`, `1px` border `#313540`) in Dark mode; crisp soft drop shadow; **Phosphor (`MIT`)** icons (`bell`, `bell-slash`, `moon`, `x`, `paper-plane-tilt`).
  - **Performance:** Heavy Gaussian backdrop blur (`NSVisualEffectView` / `SLSWindowSetBackdropMaterial`) is **OPT-IN and disabled by default** (controlled by `defaults write com.edenos.harmony EnableBackdropBlur -bool true`), ensuring crisp 60Hz animation on both HVF and `amd64` TCG with minimal RAM/CPU overhead.
  - **Banner Stack:** Top-right (`12pt` inset below the 24pt Menu Bar), max 3 simultaneous banners (`340pt × auto`), `5.0 s` auto-dismiss into history (pauses on pointer hover), supports inline action buttons + `UNTextInputNotificationAction` reply field.
  - **Notification Center Drawer:** Slides in from the right edge (`360pt` wide) on clicking the Menu Bar Clock/Bell pill (`SUI_POPOVER_NOTIFICATIONS = 5`), displaying a top **Do Not Disturb** pill toggle, grouped-by-app notification cards with "Clear All", and a compact Calendar/System status header. Suppressed banners during DND go silently into the drawer history.

---

### 2.3 Accessibility (`AXUIElement` / `NSAccessibility`)

#### First-Principles Cross-Process Tree & IPC Architecture
On macOS, Accessibility is **decentralized**: there is no central daemon copying every app's widget tree. Instead, each GUI process hosts a lightweight Mach/XPC accessibility server inside `AppKit`, and `HIServices` (`AXUIElementRef`) acts as the client proxy:

1. **Canonical Wire Strings (Fixing the `NSAccessibility.m` ABI Bug):**
   - Replace all 270+ `"NSAccessibility..."` strings in `Frameworks/AppKit/NSAccessibility.m` with Apple's exact `AX*` wire strings (`NSAccessibilityRoleAttribute = @"AXRole"`, `NSAccessibilitySubroleAttribute = @"AXSubrole"`, `NSAccessibilityTitleAttribute = @"AXTitle"`, `NSAccessibilityValueAttribute = @"AXValue"`, `NSAccessibilityChildrenAttribute = @"AXChildren"`, `NSAccessibilityParentAttribute = @"AXParent"`, `NSAccessibilityPositionAttribute = @"AXPosition"`, `NSAccessibilitySizeAttribute = @"AXSize"`, `NSAccessibilityFocusedUIElementAttribute = @"AXFocusedUIElement"`, `NSAccessibilityWindowsAttribute = @"AXWindows"`, `NSAccessibilityMainWindowAttribute = @"AXMainWindow"`, `NSAccessibilityButtonRole = @"AXButton"`, `NSAccessibilityTextFieldRole = @"AXTextField"`, `NSAccessibilityPressAction = @"AXPress"`, etc.).
2. **Element Identity (`AXUIElementRef`):**
   - CoreFoundation toll-free-ish `CFRuntimeBase` struct containing `{ pid_t pid; uint64_t element_id; }`:
     - `pid == 0, element_id == 0`: **System-Wide Element** (`AXUIElementCreateSystemWide()`), routed to `SkyLightServer` (for `AXFocusedApplication`, `AXElementAtPosition(x, y)` hit-testing across windows) and `SystemUIServer` (for system menu bar).
     - `pid > 0, element_id == 0`: **Application Root Element** (`AXUIElementCreateApplication(pid)`), routed to target PID's AX endpoint (`NSApp`).
     - `pid > 0, element_id > 0`: Opaque 64-bit generation-tagged token (`(gen << 32) | slot`) mapped in the target process's weak-reference `AXElementTable` to an `NSWindow`, `NSView`, `NSCell`, or `NSMenuItem`. Generation tags prevent stale-pointer use-after-free when a view is deallocated (`kAXErrorInvalidUIElement`).
3. **Endpoint Discovery & Transport (Zero Extra Daemons):**
   - When `NSApplication` initializes its `SkyLightServer` connection, it creates a Mach receive port (`ax_port`) on a dedicated `libdispatch` Mach source and registers it with `SkyLightServer` via `SLSSetApplicationAXPort(cid, ax_port)`.
   - When a client (screen reader, UI test harness, automation tool, window manager) calls `AXUIElementCopyAttributeValue(elem, attr, &val)` for `pid`, `HIServices` caches `SLSCopyApplicationAXPort(pid)` (invalidated on `MACH_NOTIFY_DEAD_NAME`) and sends a binary-plist-encoded Mach RPC directly to that process's `ax_port` (with configurable `AXUIElementSetMessagingTimeout`, default `6.0 s`).
   - **Supported Operations:**
     - `AX_OP_COPY_ATTR_NAMES` (`AXUIElementCopyAttributeNames`)
     - `AX_OP_COPY_ATTR_VALUE` (`AXUIElementCopyAttributeValue`) & `AX_OP_COPY_MULTI_ATTR_VALUES` (batch fetch)
     - `AX_OP_IS_ATTR_SETTABLE` / `AX_OP_SET_ATTR_VALUE` (e.g., setting `AXPosition`/`AXSize` on a window, `AXValue` on a text field, `AXFocused` on a control)
     - `AX_OP_COPY_PARAM_ATTR_NAMES` / `AX_OP_COPY_PARAM_ATTR_VALUE` (e.g., `AXBoundsForRange`, `AXStringForRange` for text editors like `CotEditor`/`Alacritty`)
     - `AX_OP_COPY_ACTION_NAMES` / `AX_OP_PERFORM_ACTION` (`AXPress`, `AXRaise`, `AXShowMenu`, `AXConfirm`, `AXCancel`)
     - `AX_OP_ELEMENT_AT_POSITION` (`AXUIElementCopyElementAtPosition`)
     - `AX_OP_ADD_OBSERVER` / `AX_OP_REMOVE_OBSERVER` (`AXObserverCreate` + `AXObserverAddNotification` — target process stores observer's Mach callback port and pushes `NSAccessibilityPostNotification` events onto the observer's `CFRunLoop` source).
   - **Typed Value Serialization (`AXValueRef`):** Supports `kAXValueTypeCGPoint`, `kAXValueTypeCGSize`, `kAXValueTypeCGRect`, `kAXValueTypeCFRange`, and `kAXValueTypeAXError`, serialized cleanly alongside `CFString`, `CFNumber`, `CFBoolean`, `CFArray`, and nested `AXUIElementRef` tokens.
4. **AppKit Control Tree & Keyboard Navigation:**
   - Implement `@protocol NSAccessibility` defaults on `NSApplication`, `NSWindow`, `NSView`, `NSControl`, `NSButton`, `NSTextField`, `NSTextView`, `NSSlider`, `NSTableView`, `NSMenu`, `NSMenuItem`, and `NSScrollView`.
   - Wire `Full Keyboard Access` (`Tab` / `Shift-Tab` key-view loop, `Space` to press focused button, `Return` for default button, `Escape` to cancel, focus ring rendering) directly into `NSWindow` + `NSAccessibilityFocusedUIElementChangedNotification`.
5. **FREEDOM Policy (Zero TCC Blocking):**
   - `AXAPIEnabled()` → **`return 1;` (always enabled)**
   - `AXIsProcessTrusted()` → **`return 1;` (always permitted for the owner's session)**
   - `AXIsProcessTrustedWithOptions(options)` → **`return 1;` (ignores `kAXTrustedCheckOptionPrompt`, zero TCC popups)**
   - Same-UID (or root) processes can inspect/automate any GUI app without TCC database prompts or code-signing entitlements; cross-UID isolation between different Unix users is still respected by checking `audit_token` UID in `SkyLightServer`.

---

### 2.4 Printing & PDF Output (`CUPS` / `PrintCore` / `NSPrintOperation`)

#### Upstream CUPS + Zero-GPL PDF-Native IPP Everywhere Architecture
Modern macOS printing is **PDF-native** end-to-end:
```
AppKit NSView ──▶ NSPrintOperation ──▶ CGPDFContext (O2PDFContext) ──▶ /tmp/printjob.pdf
                                                                              │
  NSPrintPanel (Harmony UI) ──▶ PrintCore (PM*) ──▶ libcups.2.dylib ──────────┘
                                                          │ (IPP/HTTP over /var/run/cupsd)
                                                          ▼
                                                       cupsd (OpenPrinting CUPS 2.4.x)
                                                          ├── mDNS discovery via in-tree libdns_sd
                                                          │     (_ipp._tcp, _ipps._tcp, _universal._sub._ipp._tcp)
                                                          ├── Direct PDF passthrough (IPP Everywhere / AirPrint)
                                                          ├── cgpdftoraster (MPL-2.0, Onyx2D -> PWG/Apple URF Raster)
                                                          └── Backends: ipp, ipps (OpenSSL 3.5), dnssd, file/pdf-virtual
```

Why this completely eliminates GPL/AGPL:
- **OpenPrinting `CUPS 2.4.x`** (latest `2.4.21`) is licensed under **`Apache-2.0 WITH LLVM-exception`** (plus BSD-2/3-Clause & Zlib).
- Traditional Linux printing pulls in `cups-filters` + **AGPL-3.0 `Ghostscript`** to translate PostScript/PDF for legacy vendor printers.
- **Every AirPrint / IPP Everywhere / Mopria printer built since 2010** accepts **`application/pdf`**, **`image/urf` (Apple Raster)**, **`image/pwg-raster`**, or **`image/jpeg`** directly over IPP 2.0 (`_ipp._tcp` / `_ipps._tcp`) — **zero PostScript and zero PPD vendor drivers required!**
- When a printer advertises `document-format-supported` containing `application/pdf`, `cupsd` streams the `CGPDFContext` PDF **unmodified** (zero rasterization).
- When a raster-only AirPrint/IPP Everywhere printer only accepts `image/urf` or `image/pwg-raster`, a compact (~450-LoC `MPL-2.0`) `cgpdftoraster` CUPS filter uses EdenOS's **in-tree `CoreGraphics` (`O2PDFDocument` + `O2BitmapContext`)** to render each PDF page at the printer's negotiated DPI and encode the trivial PackBits-compressed PWG Raster / Apple URF Raster header + scanlines (`RFC 5102` / PWG 5102.4).
- **Virtual "Save as PDF" & QEMU Test Printer:**
  - `NSPrintPanel` always includes a **"PDF ▾"** menu (`Save as PDF…` via `NSSavePanel` writing `CGPDFContext` directly to disk, zero `cupsd` needed for local PDF export).
  - For dual-arch QEMU verification without physical hardware, `cupsd` supports `ippeveprinter` (bundled inside OpenPrinting CUPS 2.4.x itself under `Apache-2.0 WITH LLVM-exception`!) listening on localhost IPP (`_ipp._tcp` via `mDNSResponder`) and capturing submitted PDF/PWG jobs to `/tmp/cups-test-spool/` for byte-exact verification.

#### `PrintCore.framework` & `AppKit` Integration
- **`PrintCore.framework` (`Frameworks/ApplicationServices/PrintCore/`):** Implement the core Carbon/CorePrinting C API (`PMCreateSession`, `PMRelease`, `PMCreatePageFormat`, `PMSessionDefaultPageFormat`, `PMCreatePrintSettings`, `PMSessionDefaultPrintSettings`, `PMGetAdjustedPageRect`, `PMGetAdjustedPaperRect`, `PMSetCopies`, `PMSetFirstPage`/`PMSetLastPage`, `PMSessionCreatePrinterList`, `PMPrinterGetName`, `PMPrinterGetState`, `PMSessionBeginCGDocumentNoDialog`, `PMSessionBeginPageNoDialog`, `PMSessionGetCGGraphicsContext`, `PMSessionEndPageNoDialog`, `PMSessionEndDocumentNoDialog`) backed by `libcups.2.dylib` + `CGPDFContext`.
- **`AppKit` Printing (`NSPrinter`, `NSPrintInfo`, `NSPrintPanel`, `NSPrintOperation`):**
  - Populate `NSPrinter` (`+printerNames`, `+printerWithName:`, `-name`, `-type`, `-pageSizeForPaper:`) from `cupsGetDests2()` / `PMPrinter`.
  - Wire `NSPrintOperation` (`NSPrintOperationPrinter`) to create a temporary `CGPDFContext` (fixing `NSPrintOperation.m:208-237`), paginate via `knowsPageRange:` / `_autopaginatePageRange:`, close the PDF, and submit via `cupsPrintFile2()` (or copy to `NSPrintSavePath` for `NSPrintSaveJob`).
  - Implement a clean **EdenOS Harmony `NSPrintPanel`** (`NSDisplay.m:1101`) with live first-page PDF preview (rendered via `O2PDFDocument`), Printer picker (auto-populated from `cupsd` + Bonjour), Copies, Pages (All / Range), Paper Size, Orientation, **PDF ▾ → Save as PDF…**, and Print/Cancel buttons (using Phosphor icons, warm Harmony palette, blur off by default).

---

### 2.5 Power, Sleep & Thermal Management (`IOKit` PM / `powerd` / `pmset`)

#### Exact Apple IPC & Kernel Contracts (Leveraging In-Tree `IOKitUser`!)
Because `Kernel/IOKitUser/pwr_mgt.subproj` and `ps.subproj` are **already built and staged** in `IOKit.framework`, implementing `/System/Library/CoreServices/powerd` to speak the **exact existing MIG + XPC + `notifyd` protocol** makes unmodified macOS apps (`IOPMAssertionCreateWithName`, `IOPSCopyPowerSourcesInfo`, `IORegisterForSystemPower`, `pmset`, `caffeinate`) work out of the box:

1. **MIG Server (`com.apple.PowerManagement.control`, subsystem `73000`):**
   - Generated directly from in-tree `Kernel/IOKitUser/pwr_mgt.subproj/powermanagement.defs` (`mig -server powermanagementServer.c`)!
   - Core routines to implement in `powerd`:
     - `io_pm_assertion_create` / `io_pm_assertion_set_properties` / `io_pm_assertion_retain_release` / `io_pm_assertion_copy_details`: Tracks active assertions per `audit_token` PID (`PreventUserIdleSystemSleep`, `PreventUserIdleDisplaySleep`, `NoDisplaySleepAssertion`, `NoIdleSleepAssertion`, `PreventSystemSleep`, `UserIsActive`). Watches each client task via `proc_pidinfo` / `DISPATCH_SOURCE_TYPE_PROC` (`DISPATCH_PROC_EXIT`) so crashed/exited processes automatically release all assertions (preventing stuck-awake leaks).
     - `io_pm_declare_user_active` / `io_pm_declare_system_active`: Resets idle timers and wakes display if dimmed/asleep.
     - `io_pm_connection_create` / `io_pm_connection_schedule_notification` / `io_pm_connection_acknowledge_event` / `io_pm_connection_release`: Sleep/wake notification handshake for `SystemConfiguration` (`dy_framework.c:174-248`) and `NSWorkspace`.
     - `io_ps_copy_powersources_info` / `io_ps_new_pspowersource` / `io_ps_update_pspowersource`: Returns binary-plist `CFArray` of `IOPSKeys.h` dictionaries (`kIOPSPowerSourceStateKey` = `"AC Power"` or `"Battery Power"`, `kIOPSCurrentCapacityKey`, `kIOPSMaxCapacityKey`, `kIOPSIsChargingKey`, `kIOPSIsChargedKey`, `kIOPSTimeToEmptyKey`, `kIOPSTimeToFullChargeKey`, `kIOPSNameKey`, `kIOPSTypeKey`).
     - `io_pm_get_value_int` / `io_pm_set_value_int` / `io_pm_force_active_settings`: Persists and applies `pmset` energy preferences (`/Library/Preferences/com.apple.PowerManagement.plist` — `displaysleep`, `sleep`, `disksleep`, `womp`, `lowpowermode`).
2. **XPC Server (`com.apple.iokit.powerdxpc`):**
   - Handles `kPSAdapterDetails` (`IOPSCopyExternalPowerAdapterDetails` at `IOPowerSources.c:218`) and async assertion messages (`IOPMAssertions.c:250`).
3. **`notifyd` State Keys (Fast Lock-Free Reads):**
   - `powerd` updates and posts `kIOPSNotifyPercentChange` (packed 64-bit bitfield matching `IOPowerSources.c:119-145`), `kIOPSTimeRemainingNotificationKey` (`IOPowerSources.c:89-115`), `kIOPMSystemPowerStateNotify`, and `com.apple.system.thermalpressurelevel` (`OSThermalNotificationCurrentLevel`: Nominal=0, Moderate=1, Heavy=2, Trapping=3, Sleeping=4).

#### Dual-Arch Hardware & QEMU Telemetry (`amd64` + `arm64`)
| Platform / Arch | Power Source (AC / Battery) | Thermal Sensors | Display Sleep / System Sleep |
| :--- | :--- | :--- | :--- |
| **`amd64` Real Hardware (ACPI)** | New `EdenACPIPower` kext in `IOACPIFamily`: evaluates `ACPI0003` (`_PSR` AC online) and `PNP0C0A` (`_BIF`/`_BIX` design/full capacity + `_BST` state/rate/remaining/voltage), publishes `IOPMPowerSource` properties in IORegistry. | `EdenACPIPower` enumerates ACPI Thermal Zones (`_TZ` / `_TMP` in tenths of Kelvin, `_CRT`, `_PSV`), exports `IOPlatformThermalProfile` & `Temperature` in IORegistry. | Display sleep via `SkyLightServer` DPMS blank (`SLSDisplaySetPowerState`); System S3 suspend via ACPI `PM1a_CNT_BLK` (`SLP_TYPa \| SLP_EN`), wake via ACPI SCI / RTC / HID IRQ; S5 poweroff already working. |
| **`arm64` Real Hardware (DT / ACPI)** | New `EdenPlatformPower` kext: probes DeviceTree `power-supply` / SBS-battery I2C or ACPI `ACPI0003`/`PNP0C0A` (for ARM64 UEFI/ACPI laptops), publishes identical `IOPMPowerSource` IORegistry schema. | Probes DT `thermal-zones` / SCMI / ACPI `_TZ`, exports identical `IOPlatformThermalProfile` IORegistry keys. | Display sleep via `SkyLightServer` DPMS blank; System suspend via ARM **PSCI `SYSTEM_SUSPEND` (`0xC400000E`)** / `CPU_SUSPEND` SMC/HVC call; poweroff via PSCI `SYSTEM_OFF` (`0x84000008`). |
| **QEMU `arm64` (`virt`) & `amd64` (`q35`)** | When no physical battery ACPI/DT node exists, `powerd` defaults cleanly to **AC Power (`100%`, `IOPSDrawingUnlimitedPower() = true`)** AND supports a deterministic simulated battery override (`/var/run/powerd-sim-battery.plist` or `pmset` test hook) for dual-arch CI testing of discharging/charging/low-battery UI & notifications. | Reports Nominal (`0`) thermal pressure (`38.0 °C` baseline) when no hardware sensor is present, with IORegistry override for thermal-throttling tests. | Display dim (`50%` gamma ramp via `CGSetDisplayTransferByTable` / compositor dim factor) → Display sleep (DPMS black scanout + compositor pause at ~0% CPU) → wake instantly on any `hidd` key/mouse event! `loginwindow` Sleep button triggers display sleep cleanly (fixing `loginwindow.c:1109`). |

#### `NSWorkspace` Sleep/Wake & CLI Tools (`pmset`, `caffeinate`)
- **`NSWorkspace` (`Frameworks/AppKit/NSWorkspace.m`):** On first `[NSWorkspace sharedWorkspace]` init, register with `IORegisterForSystemPower` (or `IOPMConnectionCreate` on `com.apple.PowerManagement.control`). On `kIOMessageCanSystemSleep` / `kIOMessageSystemWillSleep`, post `NSWorkspaceWillSleepNotification` (and `NSWorkspaceScreensDidSleepNotification` on display sleep) to `_notificationCenter` and call `IOAllowPowerChange()`; on `kIOMessageSystemHasPoweredOn`, post `NSWorkspaceDidWakeNotification` (and `NSWorkspaceScreensDidWakeNotification`).
- **`SkyLightServer` Idle Timer:** Track monotonic timestamp `g_last_hid_activity_ns` on every `hidd` event (`SkyLightServer.c`), expose `SLSSecondsSinceLastInputEvent()` (also backing `CGEventSourceSecondsSinceLastEventType`), and report idle threshold crossings to `powerd`. When `idle_secs >= displaysleep * 60` and no `PreventUserIdleDisplaySleep` / `NoDisplaySleepAssertion` assertion is held, `powerd` instructs `SkyLightServer` to dim (at 75% of timeout) then sleep the display.
- **`caffeinate` (`/usr/bin/caffeinate`) & `pmset` (`/usr/bin/pmset`):**
  - `caffeinate [-dimsu] [-t timeout] [-w pid] [utility ...]`: Thin `MPL-2.0` CLI directly calling `IOPMAssertionCreateWithName` (`-i` idle sleep, `-d` display sleep, `-m` disk, `-s` system, `-u` `IOPMAssertionDeclareUserActivity`) and waiting on child command / PID / timeout.
  - `pmset [-g [live|custom|batt|ps|assertions|therm|log]] [-a|-b|-c] [displaysleep N | sleep N | ...]` + `pmset sleepnow` / `pmset displaysleepnow`: Directly calls `IOPM*` / `IOPS*` APIs in `IOKit.framework`.
- **Harmony Menu Bar Battery/Power Indicator (`SystemUIServer`):**
  - Adds `SUI_POPOVER_POWER = 6` to `StatusBarIPC.h` using Phosphor battery/plug icons (`battery-full`, `battery-medium`, `battery-low`, `battery-charging`, `plug`).
  - Always visible on laptops / when a battery is present (and opt-in on desktops/QEMU via Settings or when simulated battery is active); popover displays Power Source (`AC Power` / `Battery`), Percentage & Time Remaining, **Low Power Mode** toggle, and active `caffeinate`/app sleep-prevention assertions (`IOPMCopyAssertionsByProcess`).

---

## 3. Upstream-First Selection & License Matrix

Every selected component is **strictly permissive** (`Apache-2.0 WITH LLVM-exception`, `Apache-2.0`, `MIT`, `BSD-2/3-Clause`, `APSL-2.0`, `Public Domain`, or `MPL-2.0` for EdenOS-original daemons/glue). **Zero GPL / AGPL / LGPL dependencies are introduced.**

| Subsystem | Upstream / In-Tree Component | Version | Exact License | Status & Role | Explicitly Rejected (License / Bloat) |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Printing (`cupsd`, `libcups`, `lp*`, `ippeveprinter`)** | **OpenPrinting `cups`** (`github.com/OpenPrinting/cups`) | `2.4.21` (2.4 LTS) | **`Apache-2.0 WITH LLVM-exception`** (+ BSD-2/3-Clause, Zlib) | **Vendor & cross-build** (`--enable-ssl=openssl` linking in-tree `OpenSSL 3.5`, `--enable-dnssd` linking in-tree `libdns_sd`, `--disable-dbus`, `--disable-systemd`, `--disable-gssapi` optional). | **Ghostscript (`AGPL-3.0`)**, **Gutenprint (`GPL-2.0`)**, **Poppler (`GPL-2.0+`)**, **`cups-filters` Ghostscript/Poppler paths** — all rejected; PDF-native IPP Everywhere + `cgpdftoraster` makes them unnecessary. |
| **PDF Generation & Rasterization** | **In-tree `CoreGraphics` (`CGPDFContext`) + `Onyx2D` (`O2PDFContext` / `O2PDFDocument`)** | In-tree | `MIT` (Cocotron/Onyx2D) + `MPL-2.0` | **Reuse in-tree** for `NSPrintOperation` PDF generation, `NSPrintPanel` preview, and `cgpdftoraster` PWG/URF raster output. | No duplicate PDF engine (`PDFium`, `MuPDF` AGPL, `qpdf`, `Cairo`). |
| **Printer Discovery & IPPS TLS** | **In-tree `mDNSResponder` (`libdns_sd`)** + **In-tree `OpenSSL 3.5 LTS`** (from `P8-NET-1`) | In-tree (`OpenSSL 3.5`) | `APSL-2.0` / `Apache-2.0` | **Reuse in-tree** for `_ipp._tcp` / `_ipps._tcp` Bonjour discovery and TLS 1.3 IPPS transport. | **Avahi (`LGPL-2.1`)**, **GnuTLS (`LGPL-2.1+`)** — rejected; EdenOS already has native `mDNSResponder` & `OpenSSL 3.5`. |
| **Notification Persistence** | **In-tree `BSD/lib/libsqlite3`** | `3.46.0` | `Public Domain` | **Reuse in-tree** (WAL mode) for `usernoted` delivered/pending notification history & per-app preferences. | No external DB or JSON flat-file races. |
| **Power Management Client & Kernel Root** | **In-tree `Kernel/IOKitUser/{pwr_mgt,ps}.subproj`** + **In-tree XNU `IOPMrootDomain`** | In-tree (Apple OSS) | `APSL-2.0` | **Reuse in-tree** (`IOPMLib`, `IOPMAssertions`, `IOPowerSources`, `powermanagement.defs` MIG `73000`). Build clean-room `MPL-2.0` `powerd` server + `pmset`/`caffeinate` CLIs + ACPI/DT kexts. | **UPower (`GPL-2.0`)**, **TLP (`GPL-2.0`)**, **ACPICA-Linux/systemd-logind (`LGPL`)** — rejected. |
| **Pasteboard & Drag-and-Drop** | **In-tree `CoreServices/pboard`** + **`UniformTypeIdentifiers`** + **`SkyLightServer`** | In-tree | `BSD-2-Clause` / `MPL-2.0` | **Extend in-tree** `pboard` (wire existing `promise_resolver` + dead-name reaping), `AppKit` (`NSPasteboardItem`, `NSDraggingSession`), and `SkyLightServer` drag overlay. | No X11/Wayland clipboard shims. |
| **Accessibility (`AXUIElement`)** | **In-tree `HIServices` + `AppKit/NSAccessibility`** | In-tree | `MPL-2.0` | **Clean-room Mach/XPC AX IPC** over `SkyLightServer` port registry + AppKit AX tree. | **AT-SPI2 / ATK / D-Bus (`LGPL-2.1` / `AFL`)** — rejected; macOS ABI is `AXUIElementRef` over Mach. |
| **Harmony UI Icons** | **In-tree Phosphor Icons** (from `P7-VF3`) | `2.x` | `MIT` | **Reuse in-tree** for Notification Center, Print Panel, Drag badges, and Battery Menu Bar popover. | Zero Apple SF Symbols binary blobs or trademarks. |

#### Dual-Arch (`arm64` + `amd64`) Cross-Build Notes for OpenPrinting CUPS 2.4.x
- Cross-build CUPS in `tools/build-cups-upstream.sh` (following `tools/build-net-crypto-upstream.sh` conventions) with `--host=${TARGET_TRIPLE}`, `CC/AR/RANLIB` pointing to EdenOS LLVM toolchain, `--sysroot=${EDEN_SDKROOT}`, and `-mno-avx -mno-avx2` on `amd64` (matching QEMU TCG CPU baseline).
- Set `ac_cv_func_getaddrinfo=yes`, `--with-tls=openssl`, `--with-dnssd=mdnsresponder`, `--with-domainsocket=/var/run/cupsd`, `--without-ondemand` (or LaunchDaemon socket activation via `launchd` `com.apple.cupsd.plist`), `--disable-avahi`, `--disable-dbus`, `--disable-systemd`, `--disable-pam` (or PAM enabled cleanly with FREEDOM-compatible local user policy so `lpadmin` works without friction).
- Install `libcups.2.dylib` with `-install_name /usr/lib/libcups.2.dylib` into **both** `../build/sysroot-arm64` and `../build/sysroot-amd64` (verifying `lipo -archs` single-arch hygiene and `otool -L` zero `/usr/local/lib` host leaks).

---

## 4. Target Architecture & Integration Design

### System Daemon & Framework Topology

```
┌───────────────────────────────────────────────────────────────────────────────────┐
│                         Unmodified macOS Apps & OS Shell                          │
│   Alacritty · CotEditor · Hex Fiend · Filer.app · System Settings · CLI Tools     │
└───────┬────────────────────┬───────────────────┬──────────────────┬───────────────┘
        │                    │                   │                  │
        ▼                    ▼                   ▼                  ▼
┌───────────────┐  ┌──────────────────┐  ┌──────────────┐  ┌────────────────────────┐
│    AppKit     │  │UserNotifications │  │  HIServices  │  │ PrintCore / AppKit     │
│ NSPasteboard  │  │  NSUserNotif     │  │ AXUIElement  │  │ NSPrintOperation/Panel │
│ NSDragging    │  │  CFUserNotif     │  │  AXObserver  │  │ CGPDFContext (Onyx2D)  │
│ NSWorkspace   │  │                  │  │ (FREEDOM=1)  │  │ libcups.2.dylib        │
└───────┬───────┘  └────────┬─────────┘  └──────┬───────┘  └───────────┬────────────┘
        │                   │                   │                      │
        ├─────────┐         │                   │                      │
        ▼         ▼         ▼                   ▼                      ▼
┌──────────┐ ┌────────────────────────┐ ┌───────────────┐  ┌────────────────────────┐
│  pboard  │ │     SkyLightServer     │ │   usernoted   │  │         cupsd          │
│(Mach IPC)│ │ • Drag overlay & route │ │ (XPC + Mach   │  │ (OpenPrinting 2.4.x)   │
│• Promise │ │ • AX port registry     │ │  UNCUserNotif)│  │ • IPP/IPPS (OpenSSL3.5)│
│  cb port │ │ • HID idle + DPMS dim  │ │ • SQLite WAL  │  │ • mDNS (libdns_sd)     │
│• DeadName│ └───────────┬────────────┘ │ • DND/Focus   │  │ • cgpdftoraster (O2)   │
└──────────┘             │              └───────┬───────┘  └────────────────────────┘
                         │                      │
                         ▼                      ▼
              ┌──────────────────────────────────────────────────────┐
              │       SystemUIServer (EdenOS Harmony Shell UI)       │
              │ • Notification Banners + Drawer (blur OPT-IN / OFF)  │
              │ • Battery / Power Popover (Phosphor MIT icons)       │
              └──────────────────────────┬───────────────────────────┘
                                         │
                                         ▼
              ┌──────────────────────────────────────────────────────┐
              │       powerd (com.apple.PowerManagement.control      │
              │               + com.apple.iokit.powerdxpc)           │
              │ • MIG 73000 (IOPMAssertions, IOPSCopyPowerSources)   │
              │ • notifyd battery/thermal keys + pmset/caffeinate    │
              └──────────────────────────┬───────────────────────────┘
                                         │ IORegistry / IOPMrootDomain
                    ┌────────────────────┴────────────────────┐
                    ▼                                         ▼
       ┌─────────────────────────┐               ┌─────────────────────────┐
       │ amd64: EdenACPIPower    │               │ arm64: EdenPlatformPower│
       │ (_BST/_BIF/_PSR/_TZ/S3) │               │ (DT/ACPI/PSCI Suspend)  │
       └─────────────────────────┘               └─────────────────────────┘
```

### Key Architectural Invariants
1. **Harmony Performance & Visual Policy:**
   - All new shell surfaces (Notification Banners, Notification Center Drawer, Battery Popover, `NSPrintPanel`) use the shared **EdenOS Harmony** semantic token palette (Light/Dark `NSAppearance`), **Phosphor (`MIT`)** vector icons, crisp `1px` borders, and lightweight opaque/tinted surfaces by default.
   - Heavy Gaussian backdrop blur is strictly **OPT-IN** (`EnableBackdropBlur = NO` by default), avoiding per-frame blur overhead on TCG and low-power hardware while honoring the user's opt-in preference when toggled in System Settings.
   - Zero Apple trademarks, zero traffic-light clones on Harmony-native popovers/drawers.
2. **FREEDOM Policy Everywhere:**
   - `AXAPIEnabled()` / `AXIsProcessTrusted()` / `AXIsProcessTrustedWithOptions()` always return `1` with zero prompts.
   - `UNUserNotificationCenter` grants authorization without blocking prompts (with user mute/DND in Settings).
   - `cupsd` allows local session users to print and manage printers without opaque sandbox denials.
3. **Zero Blocking in Compositor or Daemons:**
   - `pboard` resolves promises outside its store mutex (`store.c:555`) with a `2.5 s` timeout.
   - `SkyLightServer` drag IPC and AX port lookups are non-blocking to the 60Hz render loop.
   - `powerd` reaps assertions automatically on client `DISPATCH_PROC_EXIT`.

---

## 5. Proposed Phase 8 Work Packages (`P8-DSK-1`..`P8-DSK-4`)

### Dependency DAG

```
P8-DSK-1 (Clipboard Promises + Cross-Process Drag-and-Drop)   ──┐
P8-DSK-2 (UserNotifications + usernoted + AXUIElement/A11y)   ──┼──▶ P8-DSK-4 (Power/Thermal + Harmony Shell UI Integration)
P8-DSK-3 (CUPS 2.4.x + PrintCore + NSPrintPanel/Operation)    ──┘
```
*Note: `P8-DSK-1`, `P8-DSK-2`, and `P8-DSK-3` own **strictly disjoint paths** (aside from minor additive `AppKit` headers/files cleanly partitioned per package below) and can run in parallel once Phase 7 `AppKit`/`SkyLightServer` stabilizes; `P8-DSK-3` depends on `P8-NET-1` (`OpenSSL 3.5 LTS`) and `P8-NET-2` (`mDNSResponder`) if IPPS TLS 1.3 + Bonjour are tested end-to-end (or can build against staged OpenSSL/libdns_sd immediately).*

---

### `P8-DSK-1` — Multi-Item Lazy Pasteboard (`pboard`) & Cross-Process Drag-and-Drop (`SkyLightServer` + `AppKit`)
- **Strictly Disjoint Owned Paths:**
  - `CoreServices/pboard/**`
  - `BSD/usr.bin/{pbcopy,pbpaste}/**`
  - `PrivateFrameworks/SkyLight/SLDrag*.{h,c}`
  - `CoreServices/SkyLightServer/SLDragServer.{h,c}` (plus hook call-site in `SkyLightServer.c`)
  - `Frameworks/AppKit/{NSPasteboard.{h,m},NSPasteboardItem.{h,m},NSDragging.{h,m},NSDraggingSession.{h,m},NSDraggingItem.{h,m},NSDraggingManager.{h,m},NSWindow-Drag.{h,m}}`
  - `tools/tests/HB-P8-DSK-1-pasteboard-drag-gate.sh` & test probes
- **Key Deliverables:**
  1. Wire `PB_OP_REGISTER_PROMISE_PORT`, `PB_CB_PROVIDE_DATA`, `MACH_NOTIFY_DEAD_NAME` → `pb_store_peer_disconnected()`, and `item_id=0` normalization in `CoreServices/pboard/{pboard_proto.h,main.c,store.c}`.
  2. Implement `NSPasteboardItem`, `NSPasteboardItemDataProvider`, `NSPasteboardWriting`/`Reading`, `pasteboardItems`, `pasteboardWithUniqueName`, and remove the `/tmp/eden-pboard-*.utf8` hack from `NSPasteboard.m`.
  3. Implement `SkyLightServer` cross-process drag session (`SLSDragBegin`/`Reply`/`End`, floating `kCGDraggingWindowLevel` `IOSurface` overlay, modifier-key cursor badges, `180 ms` slide-back on cancel) and `AppKit` `NSDraggingSession` / `NSDraggingItem` / `NSFilePromiseProvider`.
- **Dual-Arch (`arm64` + `amd64`) QEMU Acceptance Gate (`HB-P8-DSK-1-pasteboard-drag-gate.sh --arch both`):**
  - Process A puts a promised `public.utf8-plain-text` + `public.rtf` `NSPasteboardItem` (verifying provider callback is NOT called on write); Process B (`pbpaste` and a Cocoa reader) reads it, triggering lazy resolution once and caching subsequent reads.
  - Process A dies (`SIGKILL`) while holding an unfulfilled promise; Process B receives `PB_ERR_PROMISE_FAILED` cleanly in `< 500 ms` with zero `pboard` hang/leak.
  - Real cross-process drag-and-drop between two live Cocoa windows (App A → App B) via QMP pointer drag: QMP screenshot confirms floating drag-image overlay mid-drag, App B receives `draggingEntered:` → `draggingUpdated:` → `performDragOperation:` → `concludeDragOperation:` with exact dropped text/file URL, and App A receives `draggingSession:endedAtPoint:operation:`. `FAILS=0` on `arm64` + `amd64`.

---

### `P8-DSK-2` — `UserNotifications.framework`, `usernoted`, `AXUIElement` & `NSAccessibility` (FREEDOM)
- **Strictly Disjoint Owned Paths:**
  - `CoreServices/usernoted/**`
  - `Frameworks/UserNotifications/**`
  - `Frameworks/Foundation/NSUserNotification.{h,m}`
  - `Frameworks/ApplicationServices/HIServices/**`
  - `Frameworks/AppKit/NSAccessibility.{h,m}`, `Frameworks/AppKit/NSAccessibilityServer.{h,m}`
  - `CoreServices/SkyLightServer/SLAXRegistry.{h,c}` (port registry hook)
  - `tools/tests/HB-P8-DSK-2-notifications-a11y-gate.sh` & test probes
- **Key Deliverables:**
  1. Build `/System/Library/CoreServices/usernoted` (LaunchAgent) listening on `com.apple.usernoted.client` (XPC) and `com.apple.UNCUserNotification` (Mach for `CFUserNotification`), backed by in-tree `SQLite 3.46.0` WAL with `UNTimeIntervalNotificationTrigger`/`UNCalendarNotificationTrigger`, DND/Focus state (`com.edenos.focus.dnd`), and action response callbacks.
  2. Build `UserNotifications.framework` (`UNUserNotificationCenter`, `UNNotificationRequest`, `UNMutableNotificationContent`, `UNNotificationAction`, `UNTextInputNotificationAction`, `UNNotificationCategory`, FREEDOM-permissive `requestAuthorizationWithOptions:`) + `NSUserNotification` legacy bridge in `Foundation`.
  3. Fix `Frameworks/AppKit/NSAccessibility.m` (all 270+ constants to canonical `@"AX*"` wire values) + implement `@protocol NSAccessibility` on core AppKit controls (`NSApplication`, `NSWindow`, `NSView`, `NSButton`, `NSTextField`, `NSTableView`, `NSMenu`) + per-app `NSAccessibilityServer` Mach endpoint registered with `SkyLightServer`.
  4. Implement `HIServices` `AXUIElement*`, `AXObserver*`, `AXValue*`, and fix `AXAPIEnabled()` / `AXIsProcessTrusted()` / `AXIsProcessTrustedWithOptions()` to return `1` (FREEDOM policy, zero TCC prompts).
- **Dual-Arch (`arm64` + `amd64`) QEMU Acceptance Gate (`HB-P8-DSK-2-notifications-a11y-gate.sh --arch both`):**
  - App posts a `UNNotificationRequest` with action buttons + a legacy `NSUserNotification` + a `CFUserNotificationDisplayNotice`: all persist in `usernoted` SQLite WAL; DND toggle suppresses banner display while retaining history; clicking an action invokes `didReceiveNotificationResponse:`.
  - External CLI inspector calls `AXIsProcessTrusted() == 1`, `AXUIElementCreateSystemWide()` → `AXFocusedApplication` → `AXWindows` → walks live AppKit app hierarchy (`AXWindow` → `AXButton` / `AXTextField`), reads `AXTitle`/`AXValue`/`AXPosition`/`AXSize`, triggers `AXPress` on a button (verified by app callback), and receives `AXObserver` `AXValueChangedNotification` within `200 ms`. `FAILS=0` on `arm64` + `amd64`.

---

### `P8-DSK-3` — OpenPrinting `CUPS 2.4.x`, `PrintCore.framework`, `cgpdftoraster` & Harmony `NSPrintPanel`
- **Strictly Disjoint Owned Paths:**
  - `contrib/cups/**` (or `Libraries/CUPS/**`), `tools/build-cups-upstream.sh`
  - `CoreServices/cups-filters/cgpdftoraster.m` (`MPL-2.0` Onyx2D PDF → PWG/URF raster filter)
  - `Frameworks/ApplicationServices/PrintCore/**`
  - `Frameworks/AppKit/{NSPrintInfo.{h,m},NSPrintOperation.{h,m},NSPrintPanel.{h,m},NSPrinter.{h,m},NSPageLayout.{h,m}}` (plus `NSDisplay.m` print-panel dispatch)
  - `tools/tests/HB-P8-DSK-3-cups-printing-gate.sh` & test probes
- **Key Deliverables:**
  1. Cross-build OpenPrinting `CUPS 2.4.x` (`Apache-2.0 WITH LLVM-exception`) for `arm64` + `amd64` linking in-tree `OpenSSL 3.5` + `libdns_sd` (zero Ghostscript, zero GPL); stage `cupsd` (LaunchDaemon `com.apple.cupsd.plist`), `libcups.2.dylib`, `lp`, `lpstat`, `lpadmin`, `cancel`, `lpoptions`, `ippeveprinter`, and `cgpdftoraster`.
  2. Implement `PrintCore.framework` (`PM*` session/page-format/print-settings/CGContext APIs) over `libcups.2.dylib` + `CGPDFContext`.
  3. Implement `NSPrinter`, `NSPrintOperation` (direct PDF-to-CUPS and Save-to-PDF), and the **EdenOS Harmony `NSPrintPanel`** (live `O2PDFDocument` preview, printer selector, copies/page-range, `PDF ▾ → Save as PDF…`, Phosphor icons, blur opt-in/off by default).
- **Dual-Arch (`arm64` + `amd64`) QEMU Acceptance Gate (`HB-P8-DSK-3-cups-printing-gate.sh --arch both`):**
  - License audit confirms zero GPL/AGPL binaries/libraries in sysroot (`otool -L` clean, no `libgs`/`ghostscript`).
  - Start `cupsd` + `ippeveprinter` advertising `_ipp._tcp` via `mDNSResponder`; `lpstat -e` discovers the Bonjour printer; `lp` submits a test PDF and `ippeveprinter` receives a byte-verified PDF job.
  - Live Cocoa app invokes `NSPrintOperation` (both Print-to-PDF and Print-to-CUPS via Harmony `NSPrintPanel`): captures `2x` Retina Light + Dark QMP PNGs of `NSPrintPanel` (passing >= 2 visual critique rounds) and verifies the spooled PDF contains valid `%PDF-1.x` header + expected page count and vector text. `FAILS=0` on `arm64` + `amd64`.

---

### `P8-DSK-4` — `powerd`, Dual-Arch ACPI/DT Power & Thermal Drivers, `pmset`/`caffeinate` & Harmony Shell UI Integration
- **Depends On:** `P8-DSK-2` (Notification Center drawer/banner UI hook in `SystemUIServer`)
- **Strictly Disjoint Owned Paths:**
  - `CoreServices/powerd/**`
  - `BSD/usr.bin/{pmset,caffeinate}/**`
  - `Kernel/Extensions/IOACPIFamily/EdenACPIPower.{h,cpp}` (`amd64` ACPI `_BST`/`_BIF`/`_PSR`/`_TZ`/S3)
  - `Kernel/Extensions/EdenPlatformPower/**` (`arm64` DT/ACPI/PSCI battery, thermal & `SYSTEM_SUSPEND`)
  - `CoreServices/SystemUIServer/**` (Harmony Notification Banners + Drawer + Battery/Power Popover `SUI_POPOVER_NOTIFICATIONS`/`SUI_POPOVER_POWER`)
  - `CoreServices/loginwindow/loginwindow.c` (wire Sleep button to `powerd` / `SLSDisplaySetPowerState`, fixing line 1109)
  - `Frameworks/AppKit/NSWorkspace.m` (wire `IORegisterForSystemPower` → `NSWorkspaceWillSleepNotification` / `DidWakeNotification`)
  - `tools/tests/HB-P8-DSK-4-power-harmony-ui-gate.sh` & test probes
- **Key Deliverables:**
  1. Build `/System/Library/CoreServices/powerd` (LaunchDaemon) implementing MIG subsystem `73000` (`com.apple.PowerManagement.control` from in-tree `powermanagement.defs`) + XPC `com.apple.iokit.powerdxpc` + `notifyd` battery/thermal keys + `SkyLightServer` idle-dim/DPMS display-sleep orchestration.
  2. Implement `EdenACPIPower` (`amd64` ACPI battery/AC/thermal/S3) and `EdenPlatformPower` (`arm64` DT/ACPI/PSCI power/thermal/suspend) publishing standard `IOPMPowerSource` / `IOPlatformThermalProfile` IORegistry trees, with clean AC-default + simulated-battery CI hook in QEMU.
  3. Build `/usr/bin/pmset` and `/usr/bin/caffeinate` over `IOKit.framework`; wire `NSWorkspace` sleep/wake notifications and `loginwindow` Sleep button.
  4. Integrate **EdenOS Harmony** Notification Banners, Notification Center Drawer (with DND toggle), and Battery/Power Popover into `SystemUIServer` (Phosphor MIT icons, warm Harmony palette, **blur opt-in & disabled by default**).
- **Dual-Arch (`arm64` + `amd64`) QEMU Acceptance Gate (`HB-P8-DSK-4-power-harmony-ui-gate.sh --arch both`):**
  - `caffeinate -di sleep 3 &` → `pmset -g assertions` lists the active `PreventUserIdleDisplaySleep` + `PreventUserIdleSystemSleep` assertions; killing `caffeinate` (`SIGKILL`) auto-reaps both assertions within `500 ms`.
  - `IOPSCopyPowerSourcesInfo()` returns valid AC Power on QEMU default and switches live to `Battery Power (72%, Discharging)` when simulated battery is injected, firing `IOPSNotificationCreateRunLoopSource` callback and updating `SystemUIServer` battery icon + popover.
  - `pmset displaysleepnow` dims/blanks display via `SkyLightServer` and posts `NSWorkspaceScreensDidSleepNotification`; synthetic HID key wakes display and posts `NSWorkspaceScreensDidWakeNotification`.
  - Capture `2x` Retina Light + Dark QMP PNGs of (a) interactive Notification Banner, (b) Notification Center Drawer with DND toggle, and (c) Battery/Power Popover; pass `>= 2` vision-critique rounds confirming Harmony craft and blur-off-by-default crispness. `FAILS=0` on `arm64` + `amd64`.
