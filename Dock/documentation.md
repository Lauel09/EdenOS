# Dock — macOS Dock Architecture & Runtime Probes (Clean-Room Reference)

Clean-room architectural study of `Dock.app` on **macOS 26.3.1 (25D2128)**, Dock **1.8 (2427.2.4.101)**. Everything in this document comes from observable live runtime probes (`probes/run.sh`, `ps`, `sample`, `launchctl`, `codesign`), bundle resources (`Info.plist`, `default.plist`, `DockMenus.plist`), and linked-library/symbol manifests. No decompilation or reverse-engineered implementation details are included.

## 1. Why the macOS Dock is Smooth (Key Architectural Takeaways)

Dock is a **lightweight, layer-hosted WindowServer client**, not a heavy AppKit view hierarchy:

1. **No AppKit in the main process.** `Dock` does not link `AppKit.framework` (see `api/Dock-linked-frameworks.md`). Its UI is a tree of Core Animation `CALayer`s hosted in a transparent full-screen window at level 20 (`kCGDockWindowLevel`).
2. **Layers, not views, per tile.** Tiles are lightweight data/model objects backed by `CALayer`s rather than one `NSView` per icon. Compositing, scaling, opacity, and shadows happen directly on the compositor's layer tree.
3. **Single shared hover label layer.** There is one hover label/cartouche layer per bar repositioned to the hovered tile, rather than allocating a text view/layer per tile.
4. **Single shelf material backdrop.** One backdrop/material layer sits behind the bar instead of expensive per-tile blur views.
5. **Event-driven, not polling.** Idle `sample` traces show only 3 threads at rest (`com.apple.main-thread` blocked in `CFRunLoop`/`mach_msg`, `com.apple.dock.animation` blocked in `pthread_cond_wait`, and one idle workqueue thread) with ~48.5 MB physical footprint.
6. **Dedicated display-rate animation pacing + single transaction flush.** Animated properties (magnification, auto-hide, tile moves/scales, bounce) advance at display rate only while active and commit via Core Animation transactions, rather than triggering full widget layout/redraws on every mouse event.
7. **Out-of-process isolation for AppKit and plugins.** Context menus (`NSMenu`) and third-party `NSDockTilePlugIn` bundles run in XPC helpers inside `Dock.app/Contents/XPCServices/`, keeping AppKit overhead and third-party code out of the hot Dock process.
8. **Asynchronous icon & folder loading.** Folder stacks and icons are scanned and cached off the main thread so hover/scroll remains responsive.

## 2. Process, Bundle, and Privileges

| Property | Value |
|---|---|
| Bundle / executable | `/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock` |
| Identifier | `com.apple.dock` |
| Version | 1.8, build `2427.2.4.101` |
| Architectures | universal |
| Agent flags (`Info.plist`) | `LSUIElement = true`; no `NSPrincipalClass` or `NSMainNibFile` |
| Launchd job | `com.apple.Dock.agent`, parent `launchd` (PID 1) |
| Idle threads (`sample`) | 3: `com.apple.main-thread` in `CFRunLoop`/`mach_msg`; `com.apple.dock.animation` in `pthread_cond_wait`; 1 idle workqueue thread |
| Physical footprint (`sample`) | ~48.5 MB |
| Directly linked images | 77 (see `api/Dock-linked-frameworks.md`) |

Key direct links: `SkyLight`, `WindowManager`, `DynamicDesktop`, `Wallpaper`, `DesignLibrary`, `SwiftUICore`, `QuartzCore`, `CoreGraphics`, `CoreServices`, `ApplicationServices`, `IconServices`, `QuickLook`, `RunningBoardServices`, `BackgroundTaskManagement`, `UniversalControl`, `ChronoServices`, `Synapse`. **AppKit is absent.**

### Entitlements (`codesign -d --entitlements`)

Dock is a privileged system UI agent with private entitlements including:

- `com.apple.private.SkyLight.displaycontrol`, `screencapturedirect`, `skylight.universal-owner`, `user-accessibility-report`
- `com.apple.private.windowmanager`, `com.apple.private.wallpaper`, `com.apple.private.universalcontrol`
- `com.apple.private.tcc.allow` (`kTCCServicePostEvent`, `AppleEvents`, `ScreenCapture`, Desktop/Documents/Downloads/Network/Removable volumes)
- `com.apple.private.xpc.launchd.job-manager` (`com.apple.Dock`), `com.apple.runningboard.assertions.dock`, `com.apple.private.backgroundtaskmanagement.manage`, `com.apple.private.uninstalld.client`, `com.apple.private.screen-time`, `com.apple.chrono.controls`

## 3. Observable Window Stack (`probes/run.sh`)

Running `./probes/run.sh` prints the live `CGWindowListCopyWindowInfo` stack. On a 1440×932 display with the Dock at the bottom:

| Window Level | Owner / Window | Meaning |
|---:|---|---|
| 25 | Control Center items | Status items above the menu bar |
| 24 | Window Server `Menubar` | Menu bar (`kCGMainMenuWindowLevel`) |
| **20** | **Dock `Dock`** | **Dock bar window** (`kCGDockWindowLevel` = 20) |
| 0 | App windows | Normal application windows |
| -2147483601 | Notification Center | Desktop widgets |
| -2147483602 | Window Server `underbelly` | Desktop underlay |
| -2147483603 | Finder | Desktop icon layer (`kCGDesktopIconWindowLevel`) |
| **-2147483624** | **Dock `Wallpaper-…`** | **Desktop wallpaper window**, one below `kCGDesktopWindowLevel` (-2147483623) |
| -2147483626 | Window Server `Display 1 Backstop` | Backstop |

Notably, the Dock bar window reports bounds `0,0 1440×932` — **full display bounds**, not a thin shelf rect. The shelf, tiles, magnification overflow, hover label, and expanded stacks are all composited as layers inside that transparent full-screen window.

## 4. High-Level Subsystem Split

```text
                         launchd  (com.apple.Dock.agent)
                                     |
                              Dock (no AppKit)
             +-----------------------+----------------------------+
             |                                                    |
      System integration                                  Bar & layer UI
   Spaces, Mission Control,                           Per-display bar, tiles,
   WindowManager bridge,                              magnification, autohide,
   wallpaper, display/session                         labels, stacks, floor
             |                                                    |
             +-----------------------+----------------------------+
                                     |
               SkyLight, WindowManager, LaunchServices,
               QuartzCore, CoreGraphics, IconServices, QuickLook
                                     |
                      XPC helpers (AppKit lives here)
        DockHelper | dock.extra | external.extra | ecap | ecti | DockControls
```

### XPC Helpers in `Dock.app/Contents/XPCServices/`

| Helper | Linked UI Stack | Observable Role |
|---|---|---|
| `DockHelper.xpc` (`com.apple.dock.helper`) | AppKit + Carbon + Swift | Out-of-process `NSMenu` popup/tracking for Dock context menus and list-view stacks |
| `com.apple.dock.extra.xpc` | AppKit | Hosts `NSDockTilePlugIn` bundles for Apple-signed apps |
| `com.apple.dock.external.extra.*` | AppKit | Hosts `NSDockTilePlugIn` bundles for third-party apps |
| `com.apple.dock.ecap.xpc` / `com.apple.dock.ecti.xpc` | AppKit | AppKit menu/tile proxy helpers |
| `DockControls.appex` | WidgetKit extension | Dock controls widget extension on macOS 26 |

## 5. Persistent Model & Preferences

`~/Library/Preferences/com.apple.dock.plist` stores `persistent-apps`, `persistent-others`, `recent-apps`, and behaviour/layout preferences (`orientation`, `tilesize`, `largesize`, `magnification`, `autohide`, `autohide-delay`, `mineffect`, `minimize-to-application`, `show-process-indicators`, `show-recents`, etc.).

- `Contents/Resources/default.plist` provides the first-run seed (`version = 1`).
- `Contents/Resources/com.apple.dockfixup.plist` provides migration rules across OS upgrades.
- `Contents/Resources/DockMenus.plist` defines declarative context menus per tile kind.
- Full schema and keys: `api/Dock-preferences.md`.

## 6. Public Tile API vs. System-Private Capabilities

- **Public app-side API:** `NSDockTile` and `NSDockTilePlugIn` (AppKit) let an application customize its own Dock icon, badge label, and Dock menu.
- **System-private capabilities:** Space reservation (`SLSSetDockRectWithOrientation` so maximized windows stop above the Dock), live minimized-window thumbnails/warping, reading other apps' badges, wallpaper hosting, and Mission Control/Spaces orchestration rely on private `SkyLight` and `WindowManager.framework` interfaces.
- See `porting-matrix.md` for a full breakdown of what to build with public/lightweight primitives vs. what requires WindowServer integration.

## 7. Observable IPC & Notification Surface

### Registered Mach Services (`launchctl print gui/$(id -u)`)

```text
com.apple.dock.server              com.apple.dock.spaces
com.apple.dock.fullscreen          com.apple.dock.launchpad
com.apple.dock.ppt                 com.apple.dock.notificationcenter
com.apple.dock.downloads           com.apple.dock.spotlight
com.apple.dock.sidecar             com.apple.dock.appstore
com.apple.dock.remotedesktoppicture
com.apple.dockling.server          com.apple.dockextra.server
com.apple.usernoted.dock
```

### Observable Notifications

| Area | Notification Names |
|---|---|
| Preferences | `com.apple.dock.prefchanged`, `com.apple.dock.autohide`, `com.apple.ec.Dock.preferences`, `com.apple.springing.prefchanged` |
| Session / Display | `com.apple.screenIsLocked`, `com.apple.screenIsUnlocked`, `com.apple.display.reconfig`, `com.apple.desktop.ready`, `com.apple.wallpaper.agent` |
| Spaces / Exposé | `com.apple.spaces`, `com.apple.workspaces.awake`, `com.apple.showdesktop.awake`, `com.apple.expose.awake`, `com.apple.expose.front.awake` |
| Apps / Launch | `com.apple.LaunchServices.applicationRegistered`, `com.apple.launchpad.toggle`, `com.apple.apps.launcher`, `com.apple.siri.launcher` |
| Menus / Springing | `com.apple.HIToolbox.beginMenuTrackingNotification`, `...endMenuTrackingNotification`, `...cancelMenuTrackingNotification`, `com.apple.springing.enabled`, `com.apple.springing.delay` |
| Drag / Downloads | `com.apple.dock.drag.started`, `com.apple.dock.drag.ended`, `com.apple.dock.windowdrag.started`, `com.apple.dock.windowdrag.ended`, `com.apple.DownloadFileChanged`, `com.apple.DownloadFileFinished`, `com.apple.progress.fractionCompleted` |
| Hot Corners | `com.apple.dock.hotcorner.updated` |

## 8. Applying This to EdenOS Dock

For a fast, smooth Dock implementation in EdenOS (see also `porting-matrix.md`):

1. **Separate pure model/layout from rendering:** Keep tile list, preferences, and running-app state in a pure data store; compute target tile rects/scales/opacity in a pure layout pass.
2. **Use a single layer-hosted bar surface per display:** Render tiles as lightweight compositor layers (`CALayer` / `SkyLight` surface) rather than heavyweight per-tile widgets/views.
3. **One hover label & one shelf material per bar:** Reposition a single label layer on hover and use a single background material layer instead of per-tile blur passes.
4. **Drive animations on demand at display rate:** Run the animation tick (`CADisplayLink`/vsync) only while magnification, auto-hide, reorder, or bounce is active; stop ticking completely at rest.
5. **Coalesce input & app-lifecycle events:** Drain mouse/app notifications into a single per-frame state update and commit one compositor transaction per frame.
6. **Cache icons and scan folders asynchronously:** Never do synchronous disk/icon I/O on the UI/animation thread.

## 9. File Map & Read-Only Reproduction

```text
Dock/
├─ documentation.md                  this clean-room architectural guide
├─ porting-matrix.md                 public vs. private building blocks & lightweight architecture
├─ api/
│  ├─ Dock-linked-frameworks.md      linked images and imported symbol names
│  ├─ Dock-preferences.md            on-disk plist schema, preference keys, menu command IDs
│  ├─ Dock-objc-classes.md           ObjC class & superclass name inventory (names only)
│  └─ Dock-swift-types.md            Swift type & protocol name inventory (names only)
└─ probes/
   ├─ run.sh                         build and run all read-only probes
   ├─ dock_windows.swift             print Dock's CGWindows
   ├─ screen_stack.swift             print on-screen CGWindowList layer stack
   └─ window_levels.swift            print named CGWindowLevel values
```

Read-only reproduction commands on macOS:

```bash
# Process facts & idle thread sample
ps -o pid,ppid,lstart,etime,rss,comm -p "$(pgrep -x Dock)"
sample "$(pgrep -x Dock)" 1 1 -file /tmp/dock.sample

# Registered Mach services in the GUI session
launchctl print "gui/$(id -u)" | grep -i dock

# Preferences and bundle resources
defaults read com.apple.dock
plutil -p /System/Library/CoreServices/Dock.app/Contents/Resources/default.plist
plutil -p /System/Library/CoreServices/Dock.app/Contents/Resources/DockMenus.plist

# Entitlements
codesign -d --entitlements :- /System/Library/CoreServices/Dock.app

# Runtime window/layer probes (read-only)
./probes/run.sh
```
