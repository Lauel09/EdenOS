# Research Track #44: Harmony Window Management — Virtual Desktops (Spaces), Mission Control / Exposé, Native Tiling, Fullscreen Spaces, Global Hotkeys (`Carbon`/`HIToolbox`), and `NSWorkspace` / `SkyLight` `SLS*` App-Lifecycle Parity

**Status:** Read-Only Architecture Specification — Ready for Director Audit & Phase 8 Promotion (`P8-WM-1`..`P8-WM-4`)
**Date:** 2026-12-21
**Scope:** `CoreServices/SkyLightServer/**`, `Frameworks/SkyLight/**`, `Frameworks/CoreGraphics/{CGWindowLevel.h,CGWindowInfo.m,CGSSymbols.c,CGEvent.m}`, `Frameworks/AppKit/{NSWindow*,NSApplication*,NSWorkspace*}`, `Frameworks/Carbon/**`, `Frameworks/Foundation/NSProcessInfo.m`, `CoreServices/Dock/**`, `CoreServices/SystemUIServer/**`
**Policies:** EdenOS FREEDOM Policy (zero SIP/TCC/Accessibility/Screen-Recording/entitlement blocks on owner-run WM tools), Performance-First (heavy backdrop blur **OFF** by default, zero-copy `IOSurface` live thumbnails, `0` idle CPU wakeups), Harmony Brand (**Harmony** DE, **Atlas**, **Beacon**, **Pulse**, **Settings**; dual-theme `Harmony Modern` + `Harmony Classic`), Opt-In-By-Default for advanced features, Upstream-First (zero GPL/LGPL/AGPL).

---

## Executive Summary

EdenOS's `SkyLightServer` already ships a solid single-space, damage-tracked, vblank-paced compositor with basic window Z-ordering, 8-edge live resize, minimize/zoom choreography, a minimal `Cmd+Tab` HUD, and `Harmony` opt-in blur defaults (`g_harmony_backdrop_blur = 0`). However, our `file:line` baseline audit shows that **multi-Space window management, Fullscreen Spaces, Mission Control / Exposé, native window tiling / Split View, Carbon `HIToolbox` global hotkeys, cross-process `CGWindowList*`/`SLS*` introspection, `NSWorkspace`/`NSRunningApplication` process lifecycle, and `NSProcessInfo` power assertions are currently stubbed or absent**.

Specifically, six structural gaps block real macOS desktop workflows and third-party window managers (`yabai`, `Rectangle`, `AeroSpace`):

1. **Zero Virtual Desktop (Space) State:** `SkyLightServer` has no Space structs or Space membership; `Frameworks/SkyLight/SkyLight.c:1909-1977` hardcodes `SLSGetActiveSpace() == 1` and a fake 2-space array; `NSWindow.m:1441,1692,1737` leaves `collectionBehavior` and `isOnActiveSpace` unimplemented; `toggleFullScreen:` (`NSApplication.m:579`) is a no-op.
2. **Process-Local `CGWindowList*` & Incomplete Z-Locking:** `SLSGetOnScreenWindowList` (`SkyLight.c:515-532`) reads only a process-local cache (`sls_windows[256]`), and `CGWindowInfo.m:135` hardcodes `kCGWindowOwnerPID = getpid()`, blinding cross-process tools. `addChildWindow:ordered:` (`NSWindow.m:1805-1835`) ignores relative ordering and does not move child windows with their parent.
3. **No Mission Control, App Exposé, or Native Tiling:** `SkyLightServer` has no overview thumbnail layout, no drag-to-edge/corner snap zones, and no Split View divider. Meanwhile, the existing `Cmd+Tab` switcher (`SLChromeRender.c:1029-1034`) lacks `2x` Retina layout scaling, hardcodes CoreUI symbols by app name (`hud_style_for_app`), and omits `H` (hide), `Q` (quit), and `NSApplicationActivationPolicy` filtering.
4. **Zero `Carbon`/`HIToolbox` Global Hotkeys:** `Frameworks/Carbon/Carbon.c` exports only TIS keyboard-layout stubs — zero `RegisterEventHotKey`, `UnregisterEventHotKey`, `InstallEventHandler`, or `GetApplicationEventTarget` symbols exist, and `CGEventTap*` (`CGEvent.m:329-357`) is all no-ops.
5. **Stubbed `NSWorkspace` & `NSRunningApplication`:** `NSWorkspace.m` throws `NSInvalidAbstractInvocation()` on almost every selector, `NSRunningApplication` (`NSApplication.m:406-467`) returns only the calling process's own bundle info for *any* PID, and `LSUIElement`/`LSBackgroundOnly` are never parsed.
6. **Missing `NSProcessInfo` Activity Assertions:** `Frameworks/Foundation/NSProcessInfo.m` lacks `beginActivityWithOptions:reason:` and `endActivity:`, leaving apps unable to prevent idle/display sleep via `powerd` (`P8-DSK-5`).

This specification defines a clean-room `MPL-2.0` architecture across four strictly file-disjoint, dual-arch (`arm64` HVF + `amd64` TCG) work packages (**`P8-WM-1`..`P8-WM-4`**) that composes cleanly with all existing Phase 8 tracks without duplication or contradiction.

### Companion Specification Alignment Matrix (Zero Duplication / Zero Contradiction)

| Companion Research Memo | Stage IDs | Shared Boundary / Contract Respected by Track #44 |
|---|---|---|
| `Docs/research/gpu-compositor-and-metal-architecture.md` | `P8-GPU-1..4` | Reuses `SLVulkanCompositor` (`SLVulkanCompositor.h`, Pass 0–4) and its `EdenVkIOSurfaceImage` zero-copy texture cache (`SLVulkanCompositor.c:63`) for Mission Control / Exposé live thumbnails. Never uses `glReadPixels` or CPU surface readbacks. |
| `Docs/research/display-colorsync-hid-input-architecture.md` | `P8-UX-1..4` | Multi-monitor display IDs & mixed-HiDPI backing scales come from `P8-UX-2`; `CGEventTap` (`P8-UX-4`) runs at `kCGHIDEventTap` / `kCGSessionEventTap` around `SkyLightServer` Global Hotkeys (`P8-WM-3`). Zero overlap on `CGEventTapCreate` implementation. |
| `Docs/research/harmony-design-system-theming-icons-brand-architecture.md` | `P8-HARM-1..4` | Honors two-tier opt-in blur (**Blur OFF by default**, 0 MB blur cache), dual themes (`Harmony Modern` default + `Harmony Classic`), botanical Eden accents (`SL_HARMONY_ACCENT_*`), and EdenOS app names (**Harmony**, **Atlas**, **Beacon**, **Pulse**, **Settings**). |
| `Docs/research/system-performance-boot-memory-compositor-architecture.md` | `P8-PERF-1..4` | Preserves `P8-PERF-3` invariants: event-paced `kqueue` loop (`0` idle CPU wakeups, `< 10` total userspace wakeups/s), damage-rect culling, and vblank-driven animations (`sls_step_animations_vblank`, zero `usleep` polling threads). |
| `Docs/research/desktop-services-pboard-notifications-a11y-cups-power-architecture.md` | `P8-DSK-1..5` | `P8-DSK-3` owns `AXUIElement` / `NSAccessibility` IPC (with FREEDOM-compliant `AXAPIEnabled() = 1`); `P8-DSK-5` owns `powerd` (`IOPMAssertionCreateWithName`). `P8-WM-4` wires `NSProcessInfo` activities directly into `IOPMAssertion*` without duplicating `powerd`. |
| `Docs/research/i18n-ime-text-input-layouts-spellcheck-architecture.md` | `P8-I18N-1` | `P8-WM-3` Carbon `HIToolbox` hotkeys match hardware virtual keycodes (`kVK_*`) and resolve character-equivalent labels via `P8-I18N-1`'s `UCKeyTranslate` / TIS layout state rather than duplicating keyboard tables. |
| `Docs/research/quicklook-launchservices-uttype-document-architecture.md` | `lsd` / `UTType` | `lsd` owns static `.app` bundle/UTI/default-handler metadata and `LSIconCache`. `P8-WM-4` owns the **live running-process registry** in `SkyLightServer` + `NSRunningApplication` + `NSWorkspace` lifecycle notifications, delegating `openURL:`/`iconForFile:` to `lsd`/`LSIconCache`. |

---

## 1. Current EdenOS Baseline Audit (`file:line` Grounded)

### 1.1 Component-by-Component Inventory

| Subsystem | Source Files (`file:line`) | What Works Today | Stubbed / Missing |
|---|---|---|---|
| **SkyLightServer Protocol** | `CoreServices/SkyLightServer/CARenderProto.h:16-124,349,488-497` | Mach IPC opcodes `50101..50140` (context, window surface/attrs/flush/title/state, WM actions `1..13`, win list/activate, Harmony prefs with `backdrop_blur=0`, `P8-DSK-1` DnD `50131..50139`, `P8-PERF-3` capture `50140`); async events `50301`, `50310..50315`. `CA_MENUBAR_HEIGHT=26`, `CA_TITLEBAR_HEIGHT=26`, `CA_SHIELDING_WINDOW_LEVEL=2147483629`. | Zero opcodes for Spaces, Fullscreen, Mission Control, Tiling/Split View, Global Hotkeys, App Registry metadata, or autohide Menu Bar/Dock. Next free request opcode: `50141+`; next free async notify: `50320+`. |
| **SkyLightServer WM Core** | `CoreServices/SkyLightServer/SkyLightServer.c:136,156-201,244,469-529,654-796,861-911,1378-1437,1609-1713,1953-2025,2592-2753` | `MAX_WIN 64`; back-to-front sorting by `(level ASC, z_order ASC)` (`L1378-1437`); `handle_30010` supports `kCGSOrderOut`/`Above`/`Below` with relative `other_wid` (`L1609-1713`); shield enforcement (`L861-874`); focus recompute skips `level >= 20` & `menubar_extra` (`L890-911`); vblank-paced minimize animation (`L469-529`); `wm_toggle_zoom_locked` respects `g_dock_*` (`L752-796`); `Cmd+Tab`/`Cmd+\``/`Cmd+W`/`Cmd+M`/`Cmd+H` in `hid_event_cb` (`L2592-2753`); `g_harmony_backdrop_blur = 0` (`L244`). | `struct swin` lacks `space_mask`, `collection_behavior`, `parent_wid`/`child_order`, `fullscreen_space_id`, `tile_state`, `hidden_by_app`. `struct sconn` lacks `bundle_id`, `bundle_url`, `executable_url`, `activation_policy`, `app_hidden`, `finished_launching`, `icon_surface_id`, `hotkey_port`. Zero Spaces (`grep Space` only hits `CGColorSpace`), zero Mission Control/tiling, zero global hotkey registry, `Cmd+H` hides windows server-side without notifying AppKit, `Cmd+Tab` lacks `H`/`Q`/policy filtering/hidden apps. |
| **Vulkan & Chrome Rendering** | `CoreServices/SkyLightServer/SLVulkanCompositor.{h,c}`, `CARenderServerCore.h`, `SLChromeRender.c:790-818,1013-1110` | 5-pass Vulkan 1.3 compositor (`Pass 0` dirty-rect culling up to 8 rects, `Pass 1` resident wallpaper + opaque windows, `Pass 2` opt-in Dual-Kawase blur with `0` bytes when OFF, `Pass 3` SDF rounded corners/shadows/rims, `Pass 4` zero-copy `SET_SCANOUT_BLOB`); `EdenVkIOSurfaceImage` LRU cache (`SLVulkanCompositor.c:63`); `CARenderServerCore` `kqueue` idle-zero loop. | `sl_chrome_draw_app_switcher_bgra` (`SLChromeRender.c:1029-1034`) hardcodes `tile_w=118`, `panel_h=118`, `icon_sz=56` unscaled by `backing_scale` (breaks `2x` Retina proportions) and uses hardcoded string matching (`hud_style_for_app`, `L790-818`) instead of real `.app` bundle icons. No Mission Control thumbnail pass, no snap-zone overlay, no Split View divider. |
| **SkyLight Client SPI** | `Frameworks/SkyLight/SkyLight.c:302-319,515-532,1909-1977,2360-2417` | Basic window creation, ordering, level, move, resize, backdrop, Harmony prefs IPC. | `SLSGetOnScreenWindowList` (`L515-532`) reads only process-local `sls_windows[256]`. Spaces are hardcoded stubs (`SLSGetActiveSpace` → `1`, `SLSCopyManagedDisplaySpaces` → fake 2-space array `id64=1,5`, `SLSCopySpaces` → empty). Missing `SLSCopySpacesForWindows`, `SLSAddWindowsToSpaces`, `SLSRemoveWindowsFromSpaces`, `SLSMoveWindowsToManagedSpace`, `SLSSpaceCreate`/`Destroy`, `SLSShowSpaces`/`SLSHideSpaces`, `SLSManagedDisplaySetCurrentSpace`, `SLSRegisterNotifyProc`. `SLSGetGlobalHotKeyOperatingMode` → `0`, `SLSGetMenuBarAutohideEnabled` → `false`. |
| **CoreGraphics Window & Event** | `Frameworks/CoreGraphics/{CGWindowLevel.h,CGWindowInfo.m,CGSSymbols.c,CGEvent.m}` | `CGWindowLevelKey` enum (`CGWindowLevel.h`); CGS→SLS forwarders (`CGSSymbols.c:207-218`). | `CGWindowInfo.m:93-101,135` relies on process-local `SLSGetOnScreenWindowList`, compares `wid >= relativeToWindow` numerically instead of Z-order, hardcodes `kCGWindowOwnerPID = getpid()`, `alpha = 1.0`, `isOnscreen = true`, and omits `kCGWindowOwnerName`/`Name`/`Workspace`. `CGSOrderedWindowNumbers()` returns empty (`CGSSymbols.c:147-155`). `CGEventTapCreate`/`Enable`/`Post`/`CGEventPost` (`CGEvent.m:329-357`) are all NULL/no-op stubs (tracked in `P8-UX-4`). |
| **AppKit Window, App & Workspace** | `Frameworks/AppKit/{NSWindow.h:71-80,NSWindow.m:975,1441,1692,1737,1805-1835,2356}`, `NSApplication.m:406-467,503-528,579,2318`, `NSWorkspace.m:32-194` | `setLevel:` (`NSWindow.m:975`) calls `SLSSetWindowLevel`; `beginSheet:modalForWindow:` (`NSApplication.m:2318` → `NSWindow.m:2356`) orders sheet above parent. | `NSWindowCollectionBehavior` missing `FullScreenPrimary`/`Auxiliary`/`None`/`AllowsTiling`/`DisallowsTiling`. `setCollectionBehavior:`/`collectionBehavior`/`isOnActiveSpace` are `NSUnimplementedMethod()`. `addChildWindow:ordered:` ignores `ordered` and `_parentWindowDidChangeFrame:` is empty. `toggleFullScreen:` is `{ (void)sender; }` with zero fullscreen notifications/delegate callbacks. `setActivationPolicy:`/`setPresentationOptions:` are no-ops. `NSRunningApplication` returns calling PID's info for any PID. `NSWorkspace.m` is `NSInvalidAbstractInvocation()` stubs. `LSUIElement`/`LSBackgroundOnly` never parsed. |
| **Carbon / HIToolbox** | `Frameworks/Carbon/Carbon.c` | 7 TIS keyboard-layout stubs (`LMGetKbdType`, `TISCopyCurrent*`, `TISGetInputSourceProperty`). | **Zero** HIToolbox Event Manager symbols: no `RegisterEventHotKey`, `UnregisterEventHotKey`, `InstallEventHandler`, `RemoveEventHandler`, `GetApplicationEventTarget`, `GetEventDispatcherTarget`, `GetEventParameter`, `GetEventClass`, `GetEventKind`. |
| **Foundation `NSProcessInfo`** | `Frameworks/Foundation/NSProcessInfo.m` | `processorCount`, `physicalMemory`, `operatingSystemVersion`, `systemUptime`, `hostName`, `processName`, `processIdentifier`, `arguments`, `environment`. | **Zero** activity assertion APIs (`beginActivityWithOptions:reason:`, `endActivity:`, `performActivityWithOptions:reason:usingBlock:`, `disableSuddenTermination`/`enableSuddenTermination`). |
| **Dock & SystemUIServer** | `CoreServices/Dock/{main.m,DockIPC.h}`, `CoreServices/SystemUIServer/{SystemUIServer.m,StatusBarIPC.h}` | Dock tracks minimized windows (`main.m:1490,1544-1549`) and communicates badges via `DockIPC.h` (`61001..61002`). SystemUIServer renders status items, menus, popovers via `StatusBarIPC.h` (`62001..62010`) and Harmony backdrop prefs (`SystemUIServer.m:793-815,884`). | Neither Dock nor SystemUIServer implements fullscreen auto-hide, edge-dwell reveal, Space-change notifications, or `NSApplicationPresentationOptions` enforcement. |

---

## 2. Virtual Desktops (Spaces) & Fullscreen Spaces Architecture

### 2.1 First-Principles macOS SkyLight Spaces Model

On macOS, `WindowServer` / `SkyLight` models virtual desktops as first-class **Managed Spaces** partitioned per physical display (`displays have separate Spaces` enabled by default):

- **Space Types (`CGSSpaceType`):**
  - `kCGSSpaceUser = 0`: Standard user desktop Space (at least 1 per active display; up to 16 per display, 64 total fast-path).
  - `kCGSSpaceFullscreen = 4`: Dedicated Space created dynamically when a window enters native Fullscreen or Split View (holds 1 primary fullscreen window or 2 tiled Split View windows + any `FullScreenAuxiliary` panels/sheets).
  - `kCGSSpaceSystem = 2`: System-owned Space (e.g., Login/Lock Screen shield, Screen Saver).
- **Identity & Ordering:** Each Space has a monotonic 64-bit `CGSSpaceID` (`uint64_t`, starting at `1`, never `0`), a stable `CFUUID` string (`uuid[40]`), an owning `display_uuid[40]` (matching `P8-UX-2` display IDs, defaulting to `"Main"` on single-display), a `type`, and an ordered index within its display's Space list.
- **Window-to-Space Membership & `NSWindowCollectionBehavior`:**
  Every managed window belongs to a set of Spaces (`uint64_t space_mask` covering Space IDs `1..64`, plus an optional overflow array if Space IDs exceed 64) governed by its `NSWindowCollectionBehavior` bitmask (`NSWindow.h`):
  - `NSWindowCollectionBehaviorDefault (0)`: Bound to the Space active when ordered front; stays on that Space when switching.
  - `NSWindowCollectionBehaviorCanJoinAllSpaces (1 << 0)`: Sticky — visible on every User Space (and Fullscreen Spaces if combined with `FullScreenAuxiliary`).
  - `NSWindowCollectionBehaviorMoveToActiveSpace (1 << 1)`: Automatically migrated to the newly activated Space on Space switch.
  - `NSWindowCollectionBehaviorManaged (1 << 2)`: Participates in Spaces and Mission Control (default for normal titled windows).
  - `NSWindowCollectionBehaviorTransient (1 << 3)`: Floats with its parent/active app, hidden from Mission Control thumbnails unless attached.
  - `NSWindowCollectionBehaviorStationary (1 << 4)`: Unaffected by Mission Control / Exposé / Show Desktop (e.g., desktop icons, wallpaper widgets).
  - `NSWindowCollectionBehaviorParticipatesInCycle (1 << 5)` / `IgnoresCycle (1 << 6)`: Controls `Cmd+\`` window cycling.
  - `NSWindowCollectionBehaviorFullScreenPrimary (1 << 7)`: Eligible to enter a dedicated `kCGSSpaceFullscreen` Space.
  - `NSWindowCollectionBehaviorFullScreenAuxiliary (1 << 8)`: Can appear on top of a fullscreen Space (palettes, HUDs, sheets, **Beacon** search).
  - `NSWindowCollectionBehaviorFullScreenNone (1 << 9)`: Explicitly disallowed from fullscreen.
  - `NSWindowCollectionBehaviorFullScreenAllowsTiling (1 << 11)` / `FullScreenDisallowsTiling (1 << 12)`: Eligibility for Split View tiling.

### 2.2 `SkyLightServer` Data Structures & Mach IPC Opcodes

Extend `CoreServices/SkyLightServer/SkyLightServer.c` and `CARenderProto.h` with zero ABI breakage to existing `50101..50140` opcodes:

```c
/* Space types matching Apple SkyLight ABI */
#define SL_SPACE_TYPE_USER        0u
#define SL_SPACE_TYPE_SYSTEM      2u
#define SL_SPACE_TYPE_FULLSCREEN  4u
#define SL_MAX_SPACES             64
#define SL_MAX_DISPLAYS           8

typedef struct sspace {
    uint64_t space_id;          /* Monotonic non-zero CGSSpaceID */
    uint32_t type;              /* SL_SPACE_TYPE_* */
    uint32_t display_idx;       /* Index into g_displays[] (P8-UX-2) */
    int32_t  order_index;       /* 0-based position in display's Space bar */
    int32_t  absolute_level;    /* kCGSSpaceAbsoluteLevelDefault (0) or override */
    int      active;            /* 1 if currently active on its display */
    int      in_use;
    char     uuid[40];          /* RFC 4122 uppercase UUID string */
    /* Fullscreen / Split View ownership (type == SL_SPACE_TYPE_FULLSCREEN) */
    uint32_t fs_primary_wid;
    uint32_t fs_secondary_wid;  /* Non-zero when Split View active */
    float    split_ratio;       /* [0.25, 0.75], default 0.50 */
} sspace_t;

/* Additions to struct swin (SkyLightServer.c:156) */
typedef struct swin_wm_ext {
    uint64_t space_mask;            /* Bit (slot) per sspace_t membership */
    uint64_t collection_behavior;   /* NSWindowCollectionBehavior bitmask */
    uint32_t parent_wid;            /* Non-zero if child window or modal sheet */
    int32_t  child_order;           /* +1 (NSWindowAbove) or -1 (NSWindowBelow) */
    int      is_sheet;              /* 1 if modal sheet attached to parent_wid */
    uint64_t fullscreen_space_id;   /* Non-zero while in fullscreen/Split View */
    int32_t  pre_fs_x, pre_fs_y, pre_fs_w, pre_fs_h; /* Saved restore frame */
    uint32_t tile_zone;             /* 0=none, 1=L, 2=R, 3=TL, 4=TR, 5=BL, 6=BR, 7=MAX */
    int      hidden_by_app;         /* 1 when owning sconn is hidden (Cmd+H) */
} swin_wm_ext_t;
```

**Visibility Predicate in `sls_collect_visible_windows` (`SkyLightServer.c:1378`):**
A window `w` is visible on display `d` (whose active Space is `S_act`, slot `k`) iff:
1. `w->onscreen && !w->minimized && !w->hidden_by_app`
2. And either:
   - `w->level >= kCGStatusWindowLevel` (menu bar / Dock / shield / popups — subject to fullscreen autohide), OR
   - `(w->collection_behavior & NSWindowCollectionBehaviorCanJoinAllSpaces)` (and if `S_act->type == FULLSCREEN`, also has `FullScreenAuxiliary`), OR
   - `(w->space_mask & (1ULL << k)) != 0`.

**Child Windows & Modal Sheets Z-Lock:**
When `SLSSetWindowParent(cid, child_wid, parent_wid, order, is_sheet)` is set:
- Moving `parent_wid` by `(dx, dy)` atomically translates all attached child windows and sheets by `(dx, dy)` inside `SkyLightServer` (fixing `NSWindow.m:1835` empty `_parentWindowDidChangeFrame:`).
- `sls_collect_visible_windows` sorts children directly adjacent to their parent (`child_order > 0` immediately above, `< 0` immediately below) and forces `child->space_mask = parent->space_mask`.
- Modal sheets block pointer/key events to `parent_wid` while allowing the parent window to be dragged by its titlebar (moving the sheet in lockstep).

**New Mach IPC Opcodes (`CARenderProto.h`, strictly non-overlapping `50141..50165` & `50320..50330`):**

| Opcode | Name | Direction | Purpose |
|---|---|---|---|
| `50141` | `CA_MSG_WIN_LIST_GLOBAL` | Client → Server | Cross-process window table (wid, pid, owner_name, title, frame, level, z_order, alpha, onscreen, space_id, collection_behavior) — powers `CGWindowListCopyWindowInfo` & `SLSGetOnScreenWindowList` for all processes with **zero TCC/Screen-Recording gates**. |
| `50142` | `CA_MSG_SPACE_QUERY` | Client → Server | Returns all `sspace_t` descriptors per display (IDs, UUIDs, types, active Space per display). |
| `50143` | `CA_MSG_SPACE_CREATE` | Client → Server | Creates a new User or Fullscreen Space on a target display; returns `space_id` + `uuid`. |
| `50144` | `CA_MSG_SPACE_DESTROY` | Client → Server | Destroys a Space (migrating any remaining windows to the adjacent User Space). |
| `50145` | `CA_MSG_SPACE_SWITCH` | Client → Server | Activates `space_id` on its display (`kCGSSpaceSwitch*`), handles `MoveToActiveSpace` windows, runs optional vblank slide transition (or instant cut when `reduce_motion == 1`), broadcasts `CA_NOTIFY_SPACE_CHANGED`. |
| `50146` | `CA_MSG_SPACE_WIN_MUTATE` | Client → Server | Add/remove/move window IDs across Space IDs (`SLSAddWindowsToSpaces`, `SLSRemoveWindowsFromSpaces`, `SLSMoveWindowsToManagedSpace`). |
| `50147` | `CA_MSG_WIN_SET_BEHAVIOR` | Client → Server | Sets `NSWindowCollectionBehavior`, parent/child attachment, and fullscreen/tile state. |
| `50148` | `CA_MSG_FULLSCREEN_TRANSITION` | Client → Server | Enters/exits native Fullscreen or Split View for `wid` (creates/destroys `kCGSSpaceFullscreen`, coordinates Menu Bar/Dock autohide). |
| `50149` | `CA_MSG_WM_OVERVIEW` | Client → Server | Toggles Mission Control (`mode=1`), App Exposé (`mode=2`, `pid`), Show Desktop (`mode=3`), or exits (`mode=0`). |
| `50150` | `CA_MSG_WM_TILE` | Client → Server | Snaps `wid` to a tile zone (`L/R/TL/TR/BL/BR/MAX`) or starts Split View (`wid1`, `wid2`, `ratio`). |
| `50151` | `CA_MSG_HOTKEY_REGISTER` | Client → Server | Registers `(key_code, modifiers, hotkey_id, flags)` + client notify Mach port; returns `server_hotkey_handle`. |
| `50152` | `CA_MSG_HOTKEY_UNREGISTER` | Client → Server | Removes a registered hotkey handle (auto-reaped on Mach dead-name notification). |
| `50153` | `CA_MSG_APP_REGISTER` | Client → Server | Registers/updates `sconn` app metadata (`bundle_id`, `bundle_url`, `executable_url`, `activation_policy`, `icon_surface_id`, `finished_launching`, `presentation_options`). |
| `50154` | `CA_MSG_APP_LIST_QUERY` | Client → Server | Returns all live GUI apps (`NSRunningApplication` table) with active/hidden/ownsMenuBar/MRU state. |
| `50155` | `CA_MSG_APP_LIFECYCLE_ACT` | Client → Server | Cross-process activate, hide, unhide, hide-others, terminate (`SIGTERM`), or forceTerminate (`SIGKILL`). |
| `50156` | `CA_MSG_NOTIFY_SUBSCRIBE` | Client → Server | Registers a client Mach port for `SLSRegisterNotifyProc` / `NSWorkspace` async events (`50320..50329`). |
| `50320` | `CA_NOTIFY_SPACE_CHANGED` | Server → Client | Active Space changed (`display_idx`, `old_space_id`, `new_space_id`). |
| `50321` | `CA_NOTIFY_HOTKEY_EVENT` | Server → Client | Global hotkey pressed/released (`hotkey_id`, `pressed`, `timestamp_ns`). |
| `50322` | `CA_NOTIFY_APP_EVENT` | Server → Client | App launched, terminated, activated, deactivated, hidden, unhidden (`event_kind`, `pid`, `bundle_id`). |
| `50323` | `CA_NOTIFY_CHROME_AUTOHIDE` | Server → Client | Instructs `SystemUIServer` / `Dock` to hide or edge-reveal (`target=MENUBAR|DOCK`, `visible`, `slide_progress`). |

### 2.3 Required `SkyLight.framework` & `CoreGraphics` `SLS*` / `CGS*` SPI Surface

To achieve binary and source compatibility with real macOS apps and third-party WMs (`yabai`, `Rectangle`, `AeroSpace`) — **with zero SIP/entitlement/TCC gates under EdenOS FREEDOM** — `Frameworks/SkyLight/SkyLight.c` and `Frameworks/CoreGraphics/CGSSymbols.c` must implement and export:

- **Connection & Window Introspection:** `SLSMainConnectionID`, `SLSGetOnScreenWindowList` (backed by `CA_MSG_WIN_LIST_GLOBAL`, never process-local), `SLSGetWindowList`, `SLSGetWindowBounds`, `SLSGetWindowLevel`, `SLSGetWindowOwner`, `SLSCopyWindowProperty`, `CGSOrderedWindowNumbers`, and fixed `CGWindowListCopyWindowInfo` / `CGWindowListCreate` (Z-order relative filtering, real `kCGWindowOwnerPID`, `kCGWindowOwnerName`, `kCGWindowName`, `kCGWindowLayer`, `kCGWindowBounds`, `kCGWindowAlpha`, `kCGWindowIsOnscreen`, `kCGWindowWorkspace`).
- **Spaces SPI (`SLS*` + `CGS*` aliases):**
  - `SLSGetActiveSpace(cid)` → active `CGSSpaceID` on main display.
  - `SLSManagedDisplayGetCurrentSpace(cid, displayUUID)` & `SLSManagedDisplaySetCurrentSpace(cid, displayUUID, spaceID)`.
  - `SLSCopyManagedDisplaySpaces(cid)` → `CFArray` of per-display `CFDictionary` (`"Display Identifier"`, `"Current Space"`, `"Spaces"` array of `{ "id64", "uuid", "type", "ManagedSpaceID" }`).
  - `SLSCopySpaces(cid, mask)` (`kCGSAllSpacesMask=7`, `kCGSCurrentSpacesMask=5`, `kCGSOtherSpacesMask=2`).
  - `SLSCopySpacesForWindows(cid, selectorMask, windowIDsArray)`.
  - `SLSAddWindowsToSpaces(cid, windowIDsArray, spaceIDsArray)` & `SLSRemoveWindowsFromSpaces(cid, windowIDsArray, spaceIDsArray)`.
  - `SLSMoveWindowsToManagedSpace(cid, windowIDsArray, spaceID)`.
  - `SLSSpaceCreate(cid, flags, optionsDict)` & `SLSSpaceDestroy(cid, spaceID)`.
  - `SLSShowSpaces(cid, spaceIDsArray)` & `SLSHideSpaces(cid, spaceIDsArray)`.
  - `SLSSpaceGetType(cid, spaceID)` & `SLSSpaceSetAbsoluteLevel(cid, spaceID, level)`.
  - `SLSRegisterNotifyProc(callback, eventType, userData)` supporting `kCGSWorkspaceChangedNotification (1401)` → automatically bridged in `AppKit` to `NSWorkspaceActiveSpaceDidChangeNotification`.

### 2.4 Fullscreen Space Lifecycle & Auto-Hiding Menu Bar / Dock

1. **Entry (`-[NSWindow toggleFullScreen:]`):**
   - Guard: verify `collectionBehavior` does not contain `NSWindowCollectionBehaviorFullScreenNone` and window is resizable or `FullScreenPrimary`.
   - Post `NSWindowWillEnterFullScreenNotification` and invoke `delegate windowWillEnterFullScreen:`.
   - Save current frame (`pre_fs_x/y/w/h`) and send `CA_MSG_FULLSCREEN_TRANSITION(wid, ENTER)`.
   - `SkyLightServer` creates a `kCGSSpaceFullscreen` Space on the window's current display, moves `wid` (plus any attached sheets/`FullScreenAuxiliary` children) into it, hides titlebar chrome (`titled = 0` while fullscreen), resizes `wid` to full display bounds `(0, 0, disp_w, disp_h)`, and switches the display's active Space to the new Fullscreen Space.
   - `SkyLightServer` sends `CA_NOTIFY_CHROME_AUTOHIDE(MENUBAR, hidden=1)` to `SystemUIServer` and `CA_NOTIFY_CHROME_AUTOHIDE(DOCK, hidden=1)` to `Dock`.
   - Once the client commits its full-bleed `IOSurface` frame (bounded by a 250 ms timeout so slow apps never stall), `AppKit` sets `NSWindowStyleMaskFullScreen`, posts `NSWindowDidEnterFullScreenNotification`, and invokes `delegate windowDidEnterFullScreen:`.
2. **Edge-Dwell Reveal (Zero Polling):**
   - While on a Fullscreen Space (or when an active app sets `NSApplicationPresentationAutoHideMenuBar` / `AutoHideDock`), `SkyLightServer` arms a one-shot `EVFILT_TIMER` (`180 ms` dwell) only when the cursor enters the top `2pt` band (for Menu Bar) or bottom `2pt` band (for Dock).
   - If the cursor remains in the band for `180 ms`, `SkyLightServer` sends `CA_NOTIFY_CHROME_AUTOHIDE(visible=1)` so `SystemUIServer` / `Dock` slides in at `kCGPopUpMenuWindowLevel` (and renders the window's top titlebar strip beneath the revealed Menu Bar). Moving the cursor outside the revealed chrome rect + `24pt` hysteresis immediately hides it again. When idle, **0 timers are armed (`0` wakeups/s)**.
3. **Exit (`toggleFullScreen:` or `Esc` / Menu Bar exit button):**
   - Post `NSWindowWillExitFullScreenNotification`, send `CA_MSG_FULLSCREEN_TRANSITION(wid, EXIT)`.
   - `SkyLightServer` restores `wid` to its original User Space and `pre_fs_x/y/w/h` frame, restores `titled = 1`, switches back to the User Space, destroys the `kCGSSpaceFullscreen` Space, restores Menu Bar & Dock visibility, and posts `NSWindowDidExitFullScreenNotification`.

---

## 3. Mission Control, App Exposé, Window Tiling & `Cmd+Tab` Switcher (Zero-Copy & Fast)

### 3.1 Mission Control, App Exposé & Show Desktop

#### Mathematical Layout Algorithm: Shelf / Row-Balanced Aspect-Preserving Packing
Given $N$ eligible windows on the active Space (all managed non-minimized windows for Mission Control; filtered to `w->conn == active_conn` for App Exposé) with logical dimensions $(w_i, h_i)$ and an overview viewport $(V_x, V_y, V_w, V_h)$ (below the `88pt` Space Bar strip, with `24pt` outer margins and `18pt` gutter $g$, reserving `26pt` below each thumbnail for its title pill):

1. **Row Count Search ($R \in [1, \lceil \sqrt{N} \rceil + 1]$):**
   Partition the $N$ windows (sorted deterministically by original `(y_center_band, x_center)` so windows stay visually near their live desktop positions — minimizing spatial disorientation) into $R$ balanced rows using greedy-balanced aspect-ratio sums $A_r = \sum_{i \in r} \frac{w_i}{h_i}$ so $\max_r A_r - \min_r A_r$ is minimized.
2. **Uniform-Height Shelf Scaling:**
   For a candidate row count $R$:
   - Available row height: $H_{\text{avail}} = \frac{V_h - (R - 1)(g + 26) - 26}{R}$.
   - For each row $r$ with $n_r$ windows, the maximum height that fits horizontally is:
     $$H_r = \min\!\left(H_{\text{avail}},\; \frac{V_w - (n_r - 1) g}{\sum_{i \in r} (w_i / h_i)}\right)$$
   - Each window $i \in r$ receives scale factor $s_i = \text{clamp}\!\left(\frac{H_r}{h_i},\; 0.12,\; 0.85\right)$ so tiny utility windows are never blown up larger than `85%` of their real size, and thumbnails never collapse below `12%`.
   - Compute total covered thumbnail area $\mathcal{A}(R) = \sum_{i=1}^N (s_i w_i)(s_i h_i)$.
3. **Optimal Row Selection & Centering:**
   Choose $R^* = \arg\max_R \mathcal{A}(R)$. Vertically center the $R^*$ rows inside $V_y..V_y+V_h$, and horizontally center each row inside $V_x..V_x+V_w$. This guarantees **strictly non-overlapping**, aspect-preserving, spatially coherent thumbnails in $O(N \sqrt{N})$ time (`< 50 µs` for $N \le 64$).

#### Zero-Copy GPU `IOSurface` Live Thumbnail Rendering (`SLVulkanCompositor`)
- **Zero Readbacks, Zero Blur Default:** In `SLVulkanCompositor.c`, every window's `IOSurfaceRef` is already imported into a resident `EdenVkIOSurfaceImage` texture (`SLVulkanCompositor.c:63`). During Mission Control / App Exposé, Pass 1/3 simply binds each window's existing `VkDescriptorSet` with a linear-filtering sampler and draws a textured quad at its packed thumbnail rect `(tx, ty, tw, th)` with `8pt` analytical SDF rounded corners, a subtle `1px` Harmony hairline border, and (on hover/keyboard focus) a `2pt` botanical Eden accent ring (`SL_HARMONY_ACCENT_*`).
- **Background Surface (Blur OFF by default):** Over the resident twilight wallpaper, draw a single lightweight warm-dusk scrim (`rgba(20, 22, 26, 0.56)` in Dark, `rgba(28, 30, 36, 0.42)` in Light) — **zero Gaussian/Dual-Kawase blur passes and 0 MB blur buffer allocation** unless the user explicitly enables Backdrop Blur in **Settings**.
- **Idle Wakeups:** While Mission Control is open and static, `CARenderServerCore` stays parked in `kevent` with **`0` idle wakeups/s**; only cursor hover changes, live window surface commits, or drag-to-Space events mark the affected thumbnail rect dirty.
- **Interactive Space Bar (Top `88pt` Strip):**
  - Displays `16:10` mini-previews of each Space on the current display (labeled `Desktop 1`, `Desktop 2`, or app name for Fullscreen Spaces) plus a `+` button to create a new User Space and an `x` hover button on secondary User Spaces.
  - Dragging any window thumbnail onto a Space preview (or onto `+` to spawn a new Space) calls `SLSMoveWindowsToManagedSpace` immediately.
- **Show Desktop (`F11` / 4-finger spread):** Animates all non-`Stationary` windows radially off-screen edges while keeping a `12pt` dark-tinted edge peek frame; clicking the edge peek or pressing `F11` restores all windows.

### 3.2 Native Window Tiling, Split View & Opt-In WM Scripting Socket

1. **Drag-to-Edge / Corner Snap Zones:**
   - During a titlebar drag (`SkyLightServer.c`), entering within `12pt` of a screen edge or `48pt` of a corner shows a lightweight tinted Harmony snap-preview rectangle (accent-tinted fill at `18%` alpha + `2pt` solid accent border, **zero blur**):
     - Left / Right edge → Left / Right half (`50%` width × usable height).
     - Top-Left / Top-Right / Bottom-Left / Bottom-Right corner → `50% × 50%` quarter tile.
     - Top edge (center `60%` band) → Maximize / Fill usable work area (respecting Menu Bar & Dock).
   - Releasing the mouse commits the frame and records `tile_zone` (saving `pre_tile_frame` so dragging the window back out automatically restores its prior size).
2. **Split View Two-Window Tiling:**
   - Triggered by hovering the Harmony Maximize/Zoom button (`hover_button == 3` for `400 ms` popover: *Tile Left*, *Tile Right*, *Enter Full Screen*) or via `CA_MSG_WM_TILE(SPLIT_VIEW)`.
   - Places two windows side-by-side on a `kCGSSpaceFullscreen` Space separated by an `8pt` draggable Harmony divider (`min_width = 320pt` per pane; divider drag coalesces resize IPC to vblank so both clients resize smoothly at 60 Hz).
3. **Keyboard Tiling Shortcuts (Default, User-Remappable in Settings):**
   - `Ctrl+Opt+Left` / `Right` (halves), `Ctrl+Opt+U/I/J/K` (quarters), `Ctrl+Opt+Return` (maximize/fill), `Ctrl+Opt+C` (center), `Ctrl+Left` / `Right` (switch Space), `Ctrl+Up` (Mission Control), `Ctrl+Down` (App Exposé).
4. **Opt-In Harmony WM Scripting Socket (Power Users & Tiling WMs):**
   - **Strictly OFF by default** (`wm_ipc_socket_enabled = 0` in Harmony prefs; enabled via **Settings → Window Management → External WM Scripting Socket**).
   - When enabled, `SkyLightServer` listens on a `0600` owner-only Unix domain socket (`/tmp/eden-harmony-wm-<uid>.sock`) accepting newline-delimited JSON commands (`query_spaces`, `query_windows`, `focus_window`, `move_window`, `resize_window`, `tile_window`, `switch_space`, `create_space`, `destroy_space`) — enabling lightweight shell/Python tiling scripts alongside full native `SLS*` / `AXUIElement` support for `yabai`, `Rectangle`, and `AeroSpace` with **zero SIP disablement**.

### 3.3 `Cmd+Tab` Application Switcher & `Cmd+\`` Window Cycling

Upgrading `SkyLightServer.c:654-750,2592-2687` and `SLChromeRender.c:790-818,1013-1110`:

- **MRU & Policy Filtering:** `wm_collect_switcher_apps_locked` iterates all live `sconn` entries with `activation_policy == NSApplicationActivationPolicyRegular (0)` (strictly excluding `Accessory` like **Dock**/**SystemUIServer**/**Beacon** HUD and `Prohibited` background daemons), sorted by `mru_seq DESC`. Hidden regular apps (`app_hidden == 1`) remain in the list (rendered with a `55%` dimmed icon badge) so users can unhide them via `Cmd+Tab`.
- **In-Switcher Actions:** While `Cmd` is held and the switcher HUD is active:
  - `Tab` / `Right` advances selection; `Shift+Tab` / `Left` moves backward; `Esc` cancels.
  - `H` hides (or unhides) the highlighted app via `CA_MSG_APP_LIFECYCLE_ACT(HIDE)` and updates its badge live.
  - `Q` sends a graceful terminate request (`CA_MSG_APP_LIFECYCLE_ACT(TERMINATE)`) to the highlighted app and removes it from the HUD once exited.
- **Zero-Copy Real App Icons & `2x` Retina Fix:**
  - Replace hardcoded `hud_style_for_app` (`SLChromeRender.c:790-818`) with the app's `icon_surface_id` (a `128×128` premultiplied BGRA `IOSurface` resolved once at launch via `LSIconCache` and cached on `sconn`), falling back to CoreUI symbols only for bare CLI/X11 binaries without a `.app` bundle.
  - Fix `SLChromeRender.c:1029-1034` so `tile_w = 118 * sc`, `panel_h = 118 * sc`, `icon_sz = 56 * sc`, `gap = 10 * sc`, `pad_x = 18 * sc` scale cleanly at `2x` Retina in both `Harmony Modern` (rounded `16pt` panel, warm tinted surface, Blur OFF default) and `Harmony Classic` (`8pt` crisp panel with subtle hairline border).
- **`Cmd+\`` Window Cycling:** Cycles only windows of the active `sconn` on the active Space whose `collection_behavior` does not set `NSWindowCollectionBehaviorIgnoresCycle` (and `level < 20`), wrapping cleanly in MRU order.

---

## 4. Global Hotkeys (`Carbon.framework` / `HIToolbox`) & App-Lifecycle / Process Management

### 4.1 Global Hotkeys (`Carbon.framework` / `HIToolbox` ABI + `CGEventTap` Ordering)

Many real macOS apps (**Beacon**/Spotlight-style launchers, clipboard managers, Electron/Chromium apps, terminal dropdowns, tiling WMs) register system-wide hotkeys through Carbon's `HIToolbox` Event Manager.

#### Exported `Carbon.framework` C ABI (`Frameworks/Carbon/HIToolboxEvents.c`)
Implement clean-room `MPL-2.0` binary-compatible exports matching Apple's `<Carbon/Carbon.h>` (`HIToolbox/CarbonEvents.h`):

```c
typedef struct EventHotKeyID {
    OSType   signature;  /* 4-char creator code, e.g. 'htk1' */
    UInt32   id;
} EventHotKeyID;

typedef struct EventTypeSpec {
    UInt32   eventClass; /* kEventClassKeyboard = 'keyb' */
    UInt32   eventKind;  /* kEventHotKeyPressed = 5, kEventHotKeyReleased = 6 */
} EventTypeSpec;

OSStatus RegisterEventHotKey(UInt32 inHotKeyCode, UInt32 inHotKeyModifiers,
                             EventHotKeyID inHotKeyID, EventTargetRef inTarget,
                             OptionBits inOptions, EventHotKeyRef *outRef);
OSStatus UnregisterEventHotKey(EventHotKeyRef inHotKey);
OSStatus InstallEventHandler(EventTargetRef inTarget, EventHandlerUPP inHandler,
                             ItemCount inNumTypes, const EventTypeSpec *inList,
                             void *inUserData, EventHandlerRef *outRef);
OSStatus RemoveEventHandler(EventHandlerRef inHandlerRef);
EventTargetRef GetApplicationEventTarget(void);
EventTargetRef GetEventDispatcherTarget(void);
OSStatus GetEventParameter(EventRef inEvent, EventParamName inName,
                           EventParamType inDesiredType, EventParamType *outActualType,
                           ByteCount inBufferSize, ByteCount *outActualSize,
                           void *outData);
UInt32   GetEventClass(EventRef inEvent);
UInt32   GetEventKind(EventRef inEvent);
```

#### Event Pipeline & Keyboard-Layout Integration
1. **Registration:** `RegisterEventHotKey` translates Carbon modifier masks (`cmdKey=1<<8`, `shiftKey=1<<9`, `optionKey=1<<11`, `controlKey=1<<12`) to unified SkyLight modifier flags and sends `CA_MSG_HOTKEY_REGISTER` with a dedicated `CFMachPort` receive port attached to the app's main `CFRunLoop` (so delivery wakes the app directly on the main thread with **zero polling**).
2. **Dispatch Priority in `SkyLightServer` (`hid_event_cb`):**
   ```
   HID Key Event (eden-hidd, P8-UX-3)
     ├─► 1. kCGHIDEventTap (P8-UX-4, if registered — FREEDOM: zero TCC blocks)
     ├─► 2. System Reserved Shortcuts (Cmd+Tab, Mission Control, Space Switch)
     ├─► 3. SkyLightServer Global Hotkey Table (Carbon RegisterEventHotKey)
     │        └─ match (virtual_keycode, modifiers) → swallow & send CA_NOTIFY_HOTKEY_EVENT
     ├─► 4. kCGSessionEventTap (P8-UX-4)
     └─► 5. Focused Application Key Window
   ```
3. **Layout Awareness (`P8-I18N-1`):** Hardware virtual keycodes (`kVK_ANSI_*`) match identically to macOS across physical keyboards; when an app or **Settings** displays or binds a layout-dependent character shortcut, `HIToolbox` queries `P8-I18N-1`'s `TISCopyCurrentKeyboardLayoutInputSource` + `UCKeyTranslate` so non-US layouts (QWERTZ, AZERTY, Dvorak) display and bind accurately.
4. **Dead-Client Cleanup:** `SkyLightServer` requests `MACH_NOTIFY_DEAD_NAME` on every hotkey client port and automatically unregisters all hotkeys owned by a crashed/exited process.

### 4.2 `NSWorkspace`, `NSRunningApplication` & App-Lifecycle State Machine

#### Authoritative Process Registry (`SkyLightServer` + `lsd`)
- **`lsd` (owned by `quicklook-launchservices-uttype-document-architecture.md`):** Static `.app` bundle metadata, UTI handlers, `openURL:` / `openFile:` launch dispatch, and `LSIconCache` icon decoding.
- **`SkyLightServer` (owned by `P8-WM-4`):** Live GUI process table in `struct sconn`:
  - `pid`, `bundle_id[128]`, `bundle_url[512]`, `executable_url[512]`, `app_name[64]`
  - `activation_policy` (`Regular=0`, `Accessory=1`, `Prohibited=2`)
  - `active`, `hidden`, `finished_launching`, `owns_menubar`, `presentation_options`, `mru_seq`, `icon_surface_id`
- **`Info.plist` Launch-Time Parsing (`NSApplication.m`):** At `+[NSApplication sharedApplication]` initialization, inspect `[[NSBundle mainBundle] infoDictionary]`:
  - `LSBackgroundOnly == YES` → default `NSApplicationActivationPolicyProhibited` (no Dock icon, no Menu Bar, excluded from `Cmd+Tab`).
  - `LSUIElement == YES` → default `NSApplicationActivationPolicyAccessory` (no Dock icon, can show floating panels/status items, excluded from `Cmd+Tab`; e.g., **Dock**, **SystemUIServer**, **Beacon**).
  - Otherwise → `NSApplicationActivationPolicyRegular`.
  - Immediately register via `CA_MSG_APP_REGISTER`, and update `finished_launching = 1` inside `finishLaunching`.

#### `NSRunningApplication` & `NSWorkspace` Lifecycle Semantics
- `NSRunningApplication` (`Frameworks/AppKit/NSRunningApplication.m`, split cleanly out of `NSApplication.m:406-467`) queries `CA_MSG_APP_LIST_QUERY`:
  - Class methods: `currentApplication`, `runningApplicationWithProcessIdentifier:`, `runningApplicationsWithBundleIdentifier:`.
  - Properties: `processIdentifier`, `bundleIdentifier`, `bundleURL`, `executableURL`, `localizedName`, `activationPolicy`, `active`, `hidden`, `finishedLaunching`, `ownsMenuBar`, `icon` (wraps `icon_surface_id` or `LSIconCache`).
  - Actions: `activateWithOptions:` (supports `NSApplicationActivateIgnoringOtherApps`, switches to app's Space if needed), `hide`, `unhide`, `terminate` (sends `NSApplicationDelegate applicationShouldTerminate:` via Mach event → fallback `SIGTERM`), `forceTerminate` (`SIGKILL`).
- `NSWorkspace` (`Frameworks/AppKit/NSWorkspace.m`):
  - Live queries: `runningApplications`, `frontmostApplication`, `menuBarOwningApplication`, `hideOtherApplications`.
  - Launch/Open delegation: `openURL:`, `openFile:`, `openFile:withApplication:`, `launchApplication:`, `iconForFile:` delegate cleanly to `lsd` / `LSIconCache` (zero duplicate bundle scanning).
  - `notificationCenter` (`NSWorkspace.sharedWorkspace.notificationCenter`): subscribes to `CA_NOTIFY_APP_EVENT` and `CA_NOTIFY_SPACE_CHANGED` to deliver all 8 standard notifications in strict state-machine order:
    - `NSWorkspaceWillLaunchApplicationNotification` → `NSWorkspaceDidLaunchApplicationNotification`
    - `NSWorkspaceDidActivateApplicationNotification` / `NSWorkspaceDidDeactivateApplicationNotification`
    - `NSWorkspaceDidHideApplicationNotification` / `NSWorkspaceDidUnhideApplicationNotification`
    - `NSWorkspaceDidTerminateApplicationNotification`
    - `NSWorkspaceActiveSpaceDidChangeNotification`

### 4.3 `NSProcessInfo` Activity Assertions & Optional User-Controlled App Nap

Implement in `Frameworks/Foundation/NSProcessInfo.m`:
- **Public API:** `beginActivityWithOptions:reason:`, `endActivity:`, `performActivityWithOptions:reason:usingBlock:`, `performExpiringActivityWithReason:usingBlock:`, `automaticTerminationSupportEnabled`, `disableSuddenTermination`, `enableSuddenTermination`.
- **Direct `powerd` Wiring (`P8-DSK-5`):**
  - `NSActivityIdleDisplaySleepDisabled (1ULL << 40)` → calls `IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleDisplaySleep, kIOPMAssertionLevelOn, reason, &aid)`.
  - `NSActivityIdleSystemSleepDisabled (1ULL << 20)` → calls `IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleSystemSleep, kIOPMAssertionLevelOn, reason, &aid)`.
  - `endActivity:` releases the exact `IOPMAssertionID` via `IOPMAssertionRelease(aid)` (and `dealloc` safety-net releases leaked tokens).
- **Opt-In App Nap (FREEDOM-Compliant):**
  - **OFF by default** (`app_nap_enabled = 0` in **Settings → Power & Performance**). EdenOS never silently throttles or kills user-started background builds, servers, or audio/compute tasks.
  - When explicitly opted in by the user, only apps with *all* windows occluded/minimized/hidden and **zero** active `NSActivityUserInitiated` / `NSActivityLatencyCritical` / `NSActivityIdleSystemSleepDisabled` assertions have their non-interactive timer coalescing relaxed (never `SIGSTOP` or `SIGKILL`).

---

## 5. Upstream-First Evaluation & Dual-Arch Phased Work-Package Proposal

### 5.1 Permissive Upstream Audit (Zero GPL / LGPL / AGPL)

No permissively licensed upstream library provides an Apple-binary-compatible Mach-IPC `SkyLightServer` Spaces/tiling engine or Carbon `HIToolbox` Event Manager. Therefore, EdenOS owns these components in clean-room `MPL-2.0`, while reusing existing permissive upstreams from companion tracks and validating ABI parity against permissive open-source macOS WM references:

| Component / Reference | License | Role in Track #44 |
|---|---|---|
| `libxkbcommon` (`P8-UX-3` / `P8-I18N-1`) | `MIT` | Already planned for keyboard layout / `UCKeyTranslate`; reused by `P8-WM-3` for layout-aware hotkey display/translation (zero re-vendoring). |
| `pixman` (`P8-PERF-3`) | `MIT` | Already planned for TCG/CPU 2D blit fallback; reused for software thumbnail scaling when Vulkan is absent. |
| `yabai` (`github.com/koekeishiya/yabai`) | `MIT` | Clean-room **SPI compatibility reference** for the exact `SLS*`/`CGS*` Spaces & window-move symbols expected by real macOS tiling WMs (not vendored). |
| `AeroSpace` (`github.com/nikitabobko/AeroSpace`) | `MIT` | Reference for deterministic tiling/workspace invariants and `AXUIElement` + `CGWindowList` multi-monitor behavior (not vendored). |
| `Rectangle` (`github.com/rxhanson/Rectangle`) | `MIT` | Reference for snap-zone ergonomics and keyboard tiling shortcuts (not vendored). |
| EdenOS `SkyLightServer`, `SkyLight`, `AppKit`, `Carbon`, `Foundation` | `MPL-2.0` | Clean-room implementation of Mach IPC, Spaces, Exposé, Tiling, HIToolbox Hotkeys, `NSWorkspace`/`NSRunningApplication`, and `NSProcessInfo` assertions. |

### 5.2 Strictly File-Disjoint Dual-Arch Work Packages (`P8-WM-1`..`P8-WM-4`)

| Stage | Title | Exact Files Owned (File-Disjoint) | Dependencies | Dual-Arch (`arm64` HVF + `amd64` TCG) Verification Gate & Visual Criteria |
|---|---|---|---|---|
| **`P8-WM-1`** | **Spaces Engine, Cross-Process `CGWindowList`/`SLS*` SPI, Child Windows & Fullscreen Spaces** | `CoreServices/SkyLightServer/{CARenderProto.h,SkyLightServer.c,SLSpaces.{h,c}}`, `Frameworks/SkyLight/{SkyLight.h,SkyLight.c}`, `Frameworks/CoreGraphics/{CGWindowInfo.m,CGSSymbols.c}`, `Frameworks/AppKit/{NSWindow.h,NSWindow.m}`, `CoreServices/Dock/main.m`, `CoreServices/SystemUIServer/SystemUIServer.m` | `P8-PERF-3`, `P8-UX-2`, `P8-HARM-1` | **`HB-P8-WM-1-spaces-fullscreen-gate.sh` (`arm64` + `amd64`):** Creates 3 User Spaces, verifies `SLSGetActiveSpace` / `SLSCopyManagedDisplaySpaces` / `SLSCopySpacesForWindows` / `SLSMoveWindowsToManagedSpace`; verifies cross-process `CGWindowListCopyWindowInfo` returns real PIDs/titles/bounds/workspaces with **0 TCC prompts**; verifies `CanJoinAllSpaces` & `addChildWindow:ordered:` Z-lock + parent-move; enters/exits `toggleFullScreen:` verifying `kCGSSpaceFullscreen` creation, Menu Bar/Dock autohide + 180 ms edge-dwell reveal, and exact frame restore. |
| **`P8-WM-2`** | **Zero-Copy Mission Control, App Exposé, Native Tiling / Split View & `2x` Retina `Cmd+Tab`** | `CoreServices/SkyLightServer/{SLVulkanCompositor.{h,c},SLChromeRender.c,SLOverviewLayout.{h,c},SLTiling.{h,c},SLWmSocket.{h,c}}` | `P8-WM-1`, `P8-GPU-4`, `P8-PERF-3`, `P8-HARM-2` | **`HB-P8-WM-2-overview-tiling-switcher-gate.sh` (`arm64` + `amd64`):** Opens 6 windows across 2 apps; triggers Mission Control & App Exposé, asserting zero overlapping thumbnail rects, `0` `glReadPixels`/CPU readbacks, `0` blur buffer bytes (Blur OFF default), and `0` idle wakeups over 10 s quiescent hold; tests drag-snap halves/quarters, Split View divider resize, `Cmd+Tab` `H`/`Q`/policy filtering, and opt-in WM socket (`OFF` by default, `ON` when toggled). **Visual Gate:** Captures `2x` Retina Light + Dark QMP PNGs (Mission Control, Split View, `Cmd+Tab` HUD) in both `Harmony Modern` and `Harmony Classic` — verifies crisp typography, real app icons, zero clipping, zero overlap. |
| **`P8-WM-3`** | **Carbon `HIToolbox` Global Hotkeys & Layout-Aware Dispatch** | `Frameworks/Carbon/{Carbon.h,Carbon.c,HIToolboxEvents.c,Makefile}`, `CoreServices/SkyLightServer/SLHotKey.{h,c}` | `P8-UX-3`, `P8-UX-4`, `P8-I18N-1` | **`HB-P8-WM-3-carbon-hotkeys-gate.sh` (`arm64` + `amd64`):** Background daemon registers `Cmd+Shift+K` via `RegisterEventHotKey` + `InstallEventHandler(GetApplicationEventTarget(), ...)`; focused foreground app receives unrelated keys while `Cmd+Shift+K` is intercepted globally with `GetEventParameter(kEventParamDirectObject, typeEventHotKeyID)` matching signature/ID; verifies `UnregisterEventHotKey`, dead-client auto-reap on `SIGKILL`, `P8-I18N-1` non-US layout translation, and `CGEventTap` priority ordering with **0 TCC/Accessibility blocks**. |
| **`P8-WM-4`** | **`NSWorkspace`, `NSRunningApplication`, `LSUIElement` & `NSProcessInfo` → `powerd` Assertions** | `Frameworks/AppKit/{NSApplication.m,NSRunningApplication.{h,m},NSWorkspace.{h,m}}`, `Frameworks/Foundation/{NSProcessInfo.h,NSProcessInfo.m}`, `CoreServices/SkyLightServer/SLAppRegistry.{h,c}` | `P8-WM-1`, `P8-DSK-5`, `lsd` | **`HB-P8-WM-4-workspace-lifecycle-gate.sh` (`arm64` + `amd64`):** Launches Regular, `LSUIElement` (Accessory), and `LSBackgroundOnly` (Prohibited) test apps; verifies `NSWorkspace.runningApplications` / `frontmostApplication` / `menuBarOwningApplication`, `NSRunningApplication` `activateWithOptions:`/`hide`/`unhide`/`terminate`, exact 8 `NSWorkspace` notification orderings, and `LSUIElement`/`LSBackgroundOnly` exclusion from `Cmd+Tab` and Dock; calls `NSProcessInfo beginActivityWithOptions:NSActivityIdleDisplaySleepDisabled` and verifies live `IOPMAssertion` count in `powerd` (`P8-DSK-5`) increments and decrements cleanly on `endActivity:`; confirms App Nap defaults `OFF`. |
