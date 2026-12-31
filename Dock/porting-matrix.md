# Dock — what a lightweight clone can and cannot use

Goal: a Dock that looks and behaves like macOS Dock, stays lightweight, and is maintainable. This matrix separates **public, lightweight building blocks** from **private Dock/WindowServer machinery**.

The short version: **you can reproduce the bar, tile model, stacks, magnification, auto-hide, labels, recents, drag-and-drop and accessibility with public AppKit/QuartzCore APIs.** You cannot reproduce window-server space reservation, other apps' minimized-window snapshots, other apps' badges/custom tiles, Mission Control/Spaces UI, the wallpaper window, or system hot corners without private APIs and Apple's entitlements. A visual/behavioral clone can get very close; a system-integration replacement cannot be both exact and public/lightweight.

## 1. Use: public, lightweight building blocks

| Need | Public API / technique | Notes |
|---|---|---|
| Agent app with no Dock icon | `NSApplication.ActivationPolicy.accessory`; `LSUIElement` in `Info.plist` | No storyboard/main menu needed. |
| Bar window at Dock level | Borderless `NSPanel`, `level = NSWindow.Level(rawValue: Int(CGWindowLevelForKey(.dockWindow)))` (20), `isOpaque = false`, `backgroundColor = .clear`, `hasShadow = false`, `.nonactivatingPanel` | `NSDockWindowLevel` is deprecated; the `CGWindowLevelForKey(.dockWindow)` expression is current. |
| One bar per display | `NSScreen.screens`, `NSApplication.didChangeScreenParametersNotification` | Rebuild/reposition panels when displays change. |
| All-spaces/full-screen presence | `NSWindow.CollectionBehavior`: `.canJoinAllSpaces`, `.stationary`, `.fullScreenAuxiliary`, `.ignoresCycle` | `fullScreenAuxiliary` makes the bar appear over full-screen apps, which is not the real Dock's behavior; decide per design. |
| Layer rendering | `NSView.wantsLayer = true`, root `CALayer`, per-tile `CALayer`, `CALayer.contents`, `CATransform3D`, `opacity`, `shadowPath` | Use layers rather than one `NSView` per tile for a lightweight bar. |
| Shelf material | One `NSVisualEffectView` behind the bar (`.menu`, `.popover`, `.hudWindow`, `.fullScreenUI`, etc.) or custom gradient/blur layers | Do **not** use one visual-effect view per tile; that gets heavy quickly. Per-tile "glass" can be a lightweight border/gradient/shadow layer. |
| App/folder/volume icons | `NSWorkspace.shared.icon(forFile:)`, `NSRunningApplication.icon`, `NSImage` | Uses IconServices under the hood. Do not link private IconServices directly. |
| Running app state | `NSWorkspace.shared.runningApplications`, `NSWorkspace.didLaunchApplicationNotification`, `didTerminateApplicationNotification`, `didActivateApplicationNotification`, `didHideApplicationNotification`, `didUnhideApplicationNotification` | No polling. Use bundle identifier + PID; Carbon PSNs are unnecessary. |
| Launch / activate / quit | `NSWorkspace.openApplication(at:configuration:completionHandler:)`, `NSWorkspace.open(_:)`, `NSRunningApplication.activate(options:)`, `.terminate()`, `.forceTerminate()` | Public replacements for Dock's LaunchServices/CPS calls. |
| Context menus | In-process `NSMenu` / `NSMenu.popUp(positioning:at:in:)` | Real Dock uses the `DockHelper` XPC service because it has no AppKit. A clone can just use AppKit. |
| Labels | One `CATextLayer`/`NSTextField` per bar, repositioned to the hovered tile | The real Dock also uses a single label layer per bar; do the same, not one label per tile. |
| Magnification / auto-hide / bounce | Custom layout state + `CADisplayLink` (or `CVDisplayLink`/timer while animating) + `CABasicAnimation`/`CASpringAnimation`/`CATransaction` | No separate animation thread is required. Animate layer transforms/opacity; run the display link only while something is moving. |
| Event handling | `NSPanel` mouse/key/gesture events, `NSTrackingArea`, local/global `NSEvent` monitors | Keep a simple main-thread event/command queue; no need for Dock's 20+ event classes initially. |
| Drag reorder and drops | `NSDraggingSource`/`NSDraggingDestination`, `NSPasteboard`, `NSDraggingItem`, custom drag image/layer | Works for reordering, dropping files onto Trash/stacks, and external drags. |
| Folder stacks | `FileManager`, `DispatchSourceFileSystemObject`/FSEvents, `NSMetadataQuery` for smart folders | Load icons asynchronously and cache them. Fan/grid are layer trees; list can be an `NSMenu`. |
| Trash | `URL.trashDirectory` (or `FileManager.urls(for: .trashDirectory, in: .userDomainMask)`), `NSWorkspace.recycle(_:completionHandler:)` | Emptying Trash has no simple public one-call `NSWorkspace` API; drive Finder via Apple Events (Automation permission) or carefully remove Trash contents yourself. |
| Launch at login | `SMAppService.mainApp.register()` (ServiceManagement, macOS 13+) | Avoid deprecated `LSSharedFileList` APIs. |
| Preferences | Own `Codable` model + JSON/plist in `Application Support`; `UserDefaults` for small flags | Do not write `com.apple.dock`; see “Use with caution”. |
| Appearance / accent | `NSApp.effectiveAppearance`, `NSColor.controlAccentColor`, semantic/dynamic `NSColor`s; KVO on `NSApp.effectiveAppearance` if you need a callback | Use dynamic colors and template images where possible. |
| Accessibility | `NSAccessibility` protocol/`NSAccessibilityElement` (or AppKit views per accessible element) | A pure-layer bar needs an explicit AX tree; budget for this. |
| Screen capture for previews (optional) | `ScreenCaptureKit` (`SCShareableContent`, `SCScreenshotManager`/`SCStream`) | Public but requires Screen Recording permission and is much heavier than a window-server snapshot. Optional, not v1. |

## 2. Use with caution: possible, but not a drop-in

| Thing | What you can do | Why it is not “exactly like Dock” |
|---|---|---|
| `com.apple.dock.plist` | **Read** `persistent-apps`, `persistent-others`, `recent-apps` once to import a user's current layout. | It is a private, version-dependent schema. `book` blobs are not a stable API. Writing it fights Dock/cfprefsd and can corrupt the user's real Dock. Use your own store after import. |
| `CGWindowListCopyWindowInfo` | List on-screen windows, owners, bounds, layers; useful for “is a full-screen app frontmost?” heuristics and App Exposé-like lists. | Window titles/names may be hidden without Screen Recording. It is not a spaces API and cannot transform other apps' windows. |
| `NSWorkspace.activeSpaceDidChangeNotification` | Hide/show or refresh the bar when the active Space changes. | It does not tell you per-display full-screen suppression, Stage Manager state, or whether a Space suppresses the Dock. The real Dock's visibility logic uses private SkyLight space APIs. |
| `NSDockTile` / `NSDockTilePlugIn` | For **your own** app's Dock tile: set badge/custom content; host plugins you control. | It cannot read or change another app's Dock tile. Hosting arbitrary third-party `NSDockTilePlugIn` bundles requires an XPC host, bundle validation and a security model; not lightweight. |
| `ScreenCaptureKit` | Capture other apps' windows for minimized-window previews/App Exposé thumbnails. | User permission required; latency/memory cost; no WindowServer genie/suck transform. It is a preview, not the real minimized window. |
| Accessibility API (`AXUIElement`) | Read other apps' window titles, maybe scrape the real Dock's tiles/badges. | Requires Accessibility permission; brittle; reading badges from the real Dock is an implementation hack, not a supported integration. |
| Global mouse monitoring for hot corners | `NSEvent.addGlobalMonitorForEvents` (needs Accessibility/Input Monitoring in practice) or `CGEventTap` (permission). | System hot corners belong to Dock/WindowServer. You can implement your own corners, but you cannot replace the system ones. |
| `NSVisualEffectView` per bar | One material view behind the bar is fine. | The real Dock uses private material layers with per-tile treatments. Per-tile `NSVisualEffectView` is too heavy for a lightweight clone. |

## 3. Do not use: private, unavailable, or not reusable

| Thing in real Dock | Why you cannot use it |
|---|---|
| `SLSSetDockRectWithOrientation`, `SLSNewWindowWithOpaqueShapeAndContext`, `SLSWindowSetTrustedForObscuring`, `SLSTransaction*Space*`, `SLSTransaction*Window*`, `SLSSpaceIterator*`, `SLSManagedDisplayIterator*` | Private SkyLight SPI. Apple-gated/entitlement-dependent, undocumented, version-fragile, and not App Store-safe. This is what reserves screen space and manipulates Spaces. |
| `CGSSetWindowWarp`, `CGSSetWindowTags`, `CGSSetWindowLevel`, `CGSSetWindowProperty`, `CGSSetWindowResolution`, `CGEventCreateNextEvent(dockConnection)` | Private CoreGraphics/SkyLight window-server calls. Use `NSWindow`/`CALayer` equivalents; you cannot warp other apps' windows. |
| `WindowManager.framework` | Private Swift framework for Mission Control, App Exposé, Show Desktop, Spaces transitions, layout state, remote transitions, desktop peek. Not a public dependency. |
| Dock's internal bar/tile/window modules | Built into Dock itself, not a framework you can import. Reimplement the behavior with public APIs; do not copy Apple's implementation. |
| `DockHelper`, `com.apple.dock.extra`, `external.extra.*`, `ecap`, `ecti` XPC protocols | Private helper services/protocols tied to Dock's code signature and internal message formats. A clone should use in-process `NSMenu` and its own extension API. |
| Wallpaper window (`Wallpaper-…`, layer below desktop icons) | Private Wallpaper/WindowServer integration; leave wallpaper to the system. |
| Other apps' minimized-window thumbnails and genie/suck animation | Window snapshots and warping are WindowServer-private. Public alternatives are ScreenCaptureKit (permissioned, slower) or skipping window thumbnails. |
| Other apps' Dock badges/custom tile images | `NSDockTile` is per-process; `NSRunningApplication` exposes no badge. No public API to read them. |
| Mission Control, Spaces bar, full-screen Dock suppression, Stage Manager integration | Built on private SkyLight spaces + `WindowManager.framework`. A public clone can hide on `activeSpaceDidChangeNotification` but cannot reproduce the system behavior. |
| Real system hot corners | Owned by Dock/WindowServer and preference keys `wvous-*`; no public registration API. |
| Dock's resources (`Assets.car`, `ecsb_*` images, trash icons, app icons, `DockMenus.plist` command IDs) | Apple copyrighted assets/private data; do not ship them. Use `NSWorkspace` icons, SF Symbols (within its license), and your own drawings/menu model. |
| `CoreDock*` / HIServices Dock client functions | Exported but not public headers/API; intended for AppKit's `NSDockTile` client side. Do not build on them. |

## 4. Parity checklist

| Feature | Lightweight public clone? | How |
|---|---|---|
| Bottom/left/right bar, level 20, per display | Yes | `NSPanel` + `CALayer` + `NSScreen` |
| Icons, labels, running dots, bounce | Yes | `NSWorkspace` icons/notifications, one label layer, Core Animation |
| Magnification, auto-hide, hover label | Yes | Custom state + display link + Core Animation |
| Launch / activate / hide / quit apps | Yes | `NSWorkspace` / `NSRunningApplication` |
| Stacks: fan/grid/list, folder drill-down, previews, type-ahead | Yes | FileManager/FSEvents/NSMetadataQuery + layers/NSMenu |
| Recents, separators, Trash, spacers | Yes | Own model + plist/JSON; Trash APIs |
| Reorder, drop files, drop on Trash, spring-loading | Yes | NSDragging + custom timers/animations |
| Context menus and Dock menu items | Yes | In-process `NSMenu` |
| Accessibility | Yes, with explicit work | `NSAccessibility` tree |
| Multi-display and display reconfiguration | Yes | `NSScreen` notifications |
| Reserve space so windows stop at the bar | **No** | Private `SLSSetDockRectWithOrientation`; otherwise accept overlap or auto-hide |
| Minimized window tiles with live thumbnails + genie | **No (exact)** | ScreenCaptureKit approximation with Screen Recording permission |
| Other apps' badges/custom tile content | **No** | No public API |
| Third-party Dock tile plugins | **Not lightweight** | Public `NSDockTilePlugIn` protocol, but you must build a secure XPC plugin host |
| Mission Control / Spaces bar / App Exposé / Show Desktop | **No (exact)** | Private WindowManager/SkyLight; only basic active-space notifications are public |
| Suppress in full-screen Spaces | **No (exact)** | Heuristics via `CGWindowListCopyWindowInfo`; not reliable |
| Wallpaper window / system hot corners | **No** | Leave to the system |

## 5. Recommended lightweight architecture

```text
LSUIElement NSApplication (accessory)
│
├─ DockStore             JSON/plist; optional one-time import from com.apple.dock
├─ AppMonitor            NSWorkspace notifications + NSRunningApplication map
├─ DockController        per-display panels, visibility, active-space handling
│   └─ BarView           one per NSScreen; layer-hosting NSView
│       ├─ shelfLayer    NSVisualEffectView or custom glass/gradient layer
│       ├─ tilesLayer    CALayer tree (icon, indicator, progress, mask)
│       ├─ labelLayer    one CATextLayer/cartouche
│       └─ hit testing   manual tile hit-test in BarView
├─ LayoutEngine          pure functions: bar rect, tile rects, fish/magnification targets
├─ AnimationClock        CADisplayLink/timer only while animating; CADisplayLink on macOS 14+
├─ StackController       fan/grid layers + NSMenu list
└─ MenuBuilder           NSMenu from tile kind + state
```

Keep it lightweight by choosing:

- **No helper processes** in v1. `NSMenu` runs in-process; no XPC unless you add third-party plugins.
- **One view per bar, layers per tile.** Manual hit testing; add an accessibility tree when you need it.
- **One label layer per bar**, not per tile.
- **One visual-effect view per bar**, not per tile; per-tile glass as cheap border/gradient layers if needed.
- **Notifications instead of polling** for app state, display changes, appearance and Space changes.
- **Core Animation for fades/scales**, display link only for interactive layout (magnification, auto-hide). No dedicated animation thread.
- **Own persistence.** Read `com.apple.dock` once only if you want an import; never write it.
- **Defer the private-API features.** Reserved space, window thumbnails, badges, plugins and Mission Control are separate projects, not part of a lightweight v1.

## 6. Suggested v1 scope

1. Bar on every display, bottom orientation, level 20, dark/light appearance.
2. Persistent apps + folders from your own store; optional import from `com.apple.dock`.
3. Icons, labels, running indicators, click to launch/activate, context menu (Open, Hide, Quit, Show in Finder, Remove).
4. Hover magnification and auto-hide with tracking; one label layer.
5. Folder stacks: fan/grid layers, list as `NSMenu`; drag-reorder; Trash drop.
6. Accessibility and keyboard navigation.

Then decide whether the next feature worth its cost is **ScreenCaptureKit minimized-window previews** (permission, heavier) or **private SkyLight window-server integration** (not App Store-safe, version-fragile). Do not start with Mission Control/Spaces or plugin hosting.
