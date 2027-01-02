# Architecture

## 1. Components and owners

| Component | Role in the top bar |
|---|---|
| **WindowServer / SkyLight** | Owns the `Menubar` window at level 24 and, in Golden Gate, the companion `underbelly` window at layer -2147483602; maintains a menu-bar context per managed menu space, including display/space identity, active app images, reveal state, bounds and status-bar buckets. Runs layout, animation, backdrop capture and compositing. |
| **SkyLight shaders** | Metal shadow-blur kernels for window and bar shadows. Background blur kernels are built into SkyLight. |
| **AppKit** | Owns the menu model (`NSApplication.mainMenu`), renders the app strip, manages per-display presentation state, menu tracking and auto-show/hide timers. |
| **Control Center** | Hosts built-in status items and, on macOS 26 and Golden Gate, third-party status items. Owns the visible level-25 status-item windows and status-item scenes. |
| **SystemUIServer** | Remains at login as the legacy `NSMenuExtra` host and for older UI services. |
| **SystemUIPlugin** | Provides `NSMenuExtra` and `NSMenuExtraView` for legacy `.menu` extras. |
| **CoreUI** | Menu-bar material recipes and keys: `kCUIVariantMenuBarMaterial`, `kCUIVariantMenuBarDarkGlossy`, `kCUIVariantMenuBarDarkMatte`, `kCUIVariantMenuBarOpaque`, `kCUIVariantMenuBarSelectionMaterial`, `kCUIBezelTintColor`, `CUIMenuBarLayer`, `CUIMenuBarSelectionLayer`, `CUIMenuBarAppleLayer`. |

CoreGraphics window levels used here:

- `kCGMainMenuWindowLevel = 24`
- `kCGStatusWindowLevel = 25`
- `kCGPopUpMenuWindowLevel = 101`

## 2. Layer stack

On a single display, with the bar at height `H` and width `W`:

| Layer | Owner | Window | Notes |
|---|---|---|---|
| 25 | Control Center | one per status item | Visible status items, each `H` tall (for example 33×30, 56×30, 128×30) |
| 24 | Window Server | `Menubar` | Full-width on-screen bar, `W×H` |
| 24 | Window Server | `Menubar` | Off-screen duplicate |
| 25 | Window Server | `System Status Item Clone` | Off-screen clones used for space and display transitions |
| 0 | Front app | four windows | Off-screen `(0,0,W×H)` menu-strip images: active/inactive × light/dark |
| 20 | Dock | full-screen | Dock layer |
| < 0 | Window Server | `underbelly` | Golden Gate companion window below the bar: 1920×91 at 1920×1080 host, layer -2147483602; own local CA context (`underbelly.root`, `underbelly.backdrop`, `underbelly.mask`) |
| < 0 | Window Server / wallpaper / Finder | wallpaper and desktop | Below everything |

The app menu-strip windows are not visible CGWindows. They exist so WindowServer
can read their surfaces.

## 3. Responsibilities

### WindowServer / SkyLight

- Owns the `Menubar` window at level 24 and a menu-bar context per managed menu
  space. The preceding generations are:
  - **Glade** — the Big Sur–Sequoia material and capture path.
  - **Solarium** — the macOS 26 glass path, with extra pill layers and
    “magic pocket” animation.
  - **Golden Gate** — the current macOS release followed by **Harmony Modern**;
    it keeps `SolariumMenuBarContext` and adds the `underbelly` companion
    window, `LiveActivitiesQFAMenuBarContext` and menu-bar agent hooks.
- Maintains per-space state: managed menu space, active display, front
  connection, reveal scalar, alpha, menu-bar bounds, companion window and
  status-bar buckets.
- Runs the layout and animation engine: app-activation menu-bar updates,
  per-space rebuilds, layer updates, opaque-shape updates, reveal updates and
  status-bar rebuilds.
- Provides the private menu-bar interface used by AppKit and Control Center:
  set menu bars, bounds, companion window, auto-hide, blurred appearance,
  inset/alpha and visibility override; query space menu-bar reveal, revealed
  bounds, display menu-bar height and process menu-bar window lists.

### AppKit in the front app

- Owns the menu model and renders the left strip. The strip is drawn by the
  menu-bar implementation through its presentation representation: backing
  views contain menu item views, each drawing a cached `CTLine` in the app's
  process. Notch and RTL awareness live here.
- Maintains one presentation instance per space/display. It tracks full-screen
  state, auto-show/auto-hide timers and the reveal animation.
- Tracks mouse and keyboard menu selection with a local event monitor and
  reports selection bounds to the server.
- Keeps the full-screen titlebar/toolbar reveal in step with the menu bar.

The per-space menu-bar transaction carries:

| Group | Fields |
|---|---|
| Flags | reveal interrupted, Reduce Transparency, Increase Contrast, full-screen menu-bar appearance, general flags |
| Display/space | display ID, represented space type, space ID |
| App images | active window IDs for light and dark; inactive window IDs for light and dark |
| Layout | available space, logo width, title break offsets, selected title bounds, auxiliary selected bounds |
| Reveal | reveal value, reveal duration |

### Control Center and SystemUIServer

- On macOS 26 and Golden Gate, Control Center owns **all visible status-item
  windows**, including third-party `NSStatusItem`s. Adding two status items
  creates two new windows owned by Control Center and none owned by the client.
- The client side uses scenes: `NSSystemStatusBar` creates an
  `NSSceneStatusItem` (an `NSStatusItem` subclass), which connects a FrontBoard
  scene and publishes the item's content view as a remote scene. The client
  keeps a proxy `NSStatusBarWindow` so `button.window` and frame math work;
  actions arrive back through the scene.
- AppKit's `NSStatusItemHost` and `NSStatusItemHostingView` provide the hosting
  glue: scene workspace, scene, client process, hosting view and positioning
  item. The hosting view routes mouse events to the client scene.
- Control Center runs a status-item host listener with a local service
  identifier; its `Info.plist` declares the Mach service
  `com.apple.controlcenter.statusitems`. The host creates a normal local status
  item (`NSLocalStatusItem` on an `NSStatusBarWindow`) whose content contains
  an `NSStatusItemHostingView` for the client scene. This local item's
  level-25 window is what WindowServer positions. The host also manages
  built-in items and the Control Center BentoBox slot.
- SystemUIServer still runs and links SystemUIPlugin for `.menu` extras; it
  does not normally show on-screen windows.

### CoreUI

- Turns a material key/variant plus tint, scale, presentation and AX
  attributes into a cached `CALayer` recipe used by WindowServer through
  `PKGCoreUITransaction` / `PKGCoreUIRenderer`.
- Material keys: `kCUIWidgetKey = visualEffectView`,
  `kCUIVariantKey = menuBarMaterial`, `kCUIBezelTintColor`,
  `kCUIPresentationStateKey = active`, `kCUIBackdropCompatibleKey`,
  `kCUIScaleKey`.
- Menu-bar material IDs: `kCoreThemeMenuBarMaterialID`,
  `kCoreThemeMenuBarOpaqueMaterialID`, `kCoreThemeMenuBarSelectionMaterialID`,
  `kCoreThemeMenuBarEffectID`; variants include `MenuBarMaterial`,
  `MenuBarOpaque`, `MenuBarSelectionMaterial`, `MenuBarDarkGlossy`,
  `MenuBarDarkMatte`.

## 4. Activation and composition flow

```
front app (AppKit)
  menu-bar implementation / representation
      │ draws strip into 4 hidden windows (active/inactive × light/dark)
      ▼
  per-space menu-bar transaction:
    four window IDs, logo width, title break offsets,
    selected title bounds, flags, reveal, space
      │
      ▼
WindowServer / SkyLight  (per space, per display)
  validate front connection + space
  update app-strip image
      ├─ read the selected hidden window's surface
      ├─ copy/capture into IOSurfaces (logo and title areas)
      ├─ split at logo width → logo surface + text surface
      └─ assign layer contents (menubar.logo, menubar.text)
  update layers
      ├─ desktop capture / CoreUI material / opaque fallback
      ├─ selection pill bounds from the transaction
      └─ commit one CA context scope transaction
      ▼
compositor: layer 24 Menubar + layer 25 status-item windows + popovers
```

Server responsibilities:

| Responsibility | Behaviour |
|---|---|
| Update app-strip image | Builds or reuses the logo and text IOSurfaces from the app's hidden menu-bar windows; skips copies when the app's CA context change token and colour space are unchanged |
| Configure/update Glade layers | Builds the pre-Tahoe layer tree; switches capture, material, opaque and full-screen states |
| Configure/update Solarium layers | Builds the macOS 26+ glass layer tree and pill animation; Golden Gate adds the `underbelly` companion window and QFA/agent hooks |
| Configure/update Underbelly | Golden Gate: creates the `underbelly` window and local CA context (`underbelly.root`, `underbelly.backdrop`, `underbelly.mask`); updates reveal and light-text state |
| Install desktop capture | Places the desktop-capture IOSurface and sets the layer's opaque flags |
| Build capture filters | Produces the saturation + Gaussian blur filter array for the capture |
| Update opaque shape | Recomputes the bar's opaque hit/damage shape from the active context |
| Resolve desktop changes | Rebuilds the capture when desktop or window content below the bar changes |

### App menu strip capture

- Each app has four hidden strip windows at `(0,0, width × barHeight)`,
  carried in the transaction as window IDs. The app draws all four variants;
  the server selects by light/dark and active/inactive state.
- The server creates or reuses IOSurfaces sized to the logo (`appleLogoWidth`)
  and remaining title area, copies the chosen window's content into them, and
  assigns them as the `menubar.logo` and `menubar.text` layer contents.
- The copy is skipped when the app's CA context change token and colour space
  match the cached values, so a static menu bar costs no per-frame work.
- Title break offsets and selected-title bounds let the server track per-title
  regions without decoding text.

## 5. Spaces, displays, full-screen and auto-hide

- **Spaces:** every managed space has its own menu-bar context and reveal
  scalar. Some spaces keep a stationary menu bar. Space rebuild and reset paths
  clear per-space state. Status items move between spaces through cloned
  windows (`System Status Item Clone`).
- **Displays:** only the active menu-bar display shows the bar. AppKit keeps one
  presentation instance per display; the AppKit display window carries display
  ID, backing scale factor, RTL flag and aperture frame. WindowServer exposes
  APIs to get/set the active menu-bar display and includes display lists in
  status metrics.
- **Notch:** represented as a safe aperture. AppKit tracks the aperture frame,
  the last view index before the notch, whether menus follow the notch, and
  available status-bar width. Menu-bar display management reacts to notch
  bound changes. Menu items after the notch are truncated rather than clipped
  unpredictably.
- **Full-screen:** the bar is hidden in full-screen spaces and revealed by a
  hot region at the top edge. State is per presentation instance (on
  full-screen space, full-screen UI mode, always visible in full-screen), with
  menu tracking plus auto-show timers. Server-side reveal is a scalar and
  duration animated over time; AppKit keeps titlebar/toolbar reveal in sync.
- **Auto-hide desktop bar:** uses the same reveal path, driven by the top
  hot region and the `_HIHideMenuBar` preference.
- **Animation coordination:** WindowServer posts coordinated distributed
  notifications for menu-bar reveal changes, blurred-background changes and
  status-bar metrics changes so AppKit and status-item hosts stay in step.
