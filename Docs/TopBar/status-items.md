# Status Items

## 1. Public ABI (AppKit)

`NSStatusBar`:
- `+systemStatusBar`, `-statusItemWithLength:`, `-removeStatusItem:`,
  `isVertical`, `thickness`.
- Length constants: `NSVariableStatusItemLength = -1.0`,
  `NSSquareStatusItemLength = -2.0`.

`NSStatusItem`:
- `length`, `menu`, `button` (an `NSStatusBarButton`), `behavior`
  (`RemovalAllowed = 1<<1`, `TerminationOnRemoval = 1<<2`),
  `visible` (KVO-observable; stays `YES` when merely clipped by space),
  `autosaveName`.
- Deprecated forwarding properties (`title`, `image`, `target`, `action`,
  `enabled`, `toolTip`, `sendActionOn:`, `popUpStatusItemMenu:`, …) all forward
  to `button`.
- `NSStatusBarButton` is an `NSButton` subclass; status-bar-specific methods
  include `selectionInset`, `statusMenu`, `rightMouseDown:`,
  `setAppearsDisabled:`, `setLooksDisabled:` and `setDoubleAction:`.

AppKit status-bar types include `NSSystemStatusBar`, `NSStatusBar`,
`NSStatusItem`, `NSSceneStatusItem`, `NSLocalStatusItem`,
`NSStatusBarButton`, `NSStatusBarButtonCell`, `NSStatusBarWindow`,
`NSStatusBarContentView`, `NSStatusBarShadowView`, `NSStatusItemHost`,
`NSStatusItemHostingView`, `NSStatusItemHostListener`, `NSStatusItemScene`,
`NSStatusItemSceneExtension`, `NSStatusItemReplicantView`,
`NSStatusItemReplicantImageView` and `NSStatusItemNavigationController`.

## 2. macOS 26 and Golden Gate hosting model

On macOS 26 and Golden Gate:

- `[NSStatusBar systemStatusBar]` is an `NSSystemStatusBar` with
  `thickness = 22.0`. On Golden Gate it also reports `contentPadding = 16.0`
  and `backgroundSelectionInset = CGSize(-10.0, -1.0)`; `NSStatusBarWindow`
  exposes no `selectionInset`, and `NSStatusBarButtonCell.selectionInset` is
  `(0, 0, 0, 0)`.
- `[bar statusItemWithLength:NSVariableStatusItemLength]` returns an
  `NSSceneStatusItem` (a KVO-notifying subclass); `button` is an
  `NSStatusBarButton`; `button.window` is an `NSStatusBarWindow`; the default
  `autosaveName` is `Item-0`.
- The visible status-item windows are **layer-25 windows owned by Control
  Center**, not by the client. Adding two items creates two new Control Center
  windows; no visible window belongs to the client.

Two halves implement this:

**Client side**
- `NSSystemStatusBar` creates `NSSceneStatusItem` (an `NSStatusItem` subclass
  with scene identifier, scene, scene host and scene connection options). It
  connects a FrontBoard scene and publishes the item's content view as a remote
  scene. It keeps a proxy `NSStatusBarWindow` so `button.window` and frame math
  work; actions arrive back through the scene (present/dismiss dropdown,
  request scene, connect auxiliary view scene).
- `NSStatusItemHost`/`NSStatusItemHostingView` implement the hosting glue:
  scene workspace, scene, client process, hosting controller, positioning
  item, replicant serial, persistent identifier and auxiliary views. The
  hosting view routes mouse events (`mouseDown:`, `mouseUp:`, `mouseDragged:`,
  event routing and hosting-view send-mouse-down). Scene actions include send
  event, present/dismiss dropdown content, navigate, start drag, change
  visibility and clear autosave state.
- `NSStatusItemSceneExtension` is a FrontBoard scene extension exposing
  client/host settings components for status-item scenes.

**Host side (Control Center)**
- Control Center's status-item host features include `StatusItemHost`,
  `StatusItemHostListener`, `StatusItem`, app status items, ephemeral and
  Live Activities status items, and the BentoBox slot with geometry and drag
  handling.
- Its `Info.plist` declares the Mach service
  `com.apple.controlcenter.statusitems`.
- The host listener methods cover initialisation with a local service
  identifier, activation with a delegate, accepting client connections and
  receiving scenes from processes.
- The host creates a normal local status item (`NSLocalStatusItem` on an
  `NSStatusBarWindow`) whose content contains an `NSStatusItemHostingView` for
  the client scene; this local item's level-25 window is what WindowServer
  positions. The host also manages built-in items and the Control Center
  BentoBox slot.

**Implication:** the client never owns the on-screen status-item window on
macOS 26 or Golden Gate. An EdenOS design where the client owns a level-25
window matches the older AppKit model but not the macOS 26+ ownership. Pick
one owner process explicitly (see [edenos-rewrite.md](edenos-rewrite.md)).

## 3. Server-side status bar

- Registration interface: register window, register sorted window, register
  replicant window, get preferred position, get current navigation window,
  navigate from window, query dragged-out-of-bar state, get drag state, prepare
  to unregister, unregister, adjust status-bar windows, set subitem offsets,
  copy status-bar metrics and query required space.
- Internal item state holds the window, priority, preferred position, current
  rectangle, display, desired space, flags (including never-clip), privacy
  indicator, animation and clone/next links. The container for a space is the
  status bar on its managed menu space; metrics are a dictionary keyed by
  active display identifier and display list.
- Layout:
  - Bucket assignment and reassignment distribute items across buckets,
    honouring never-clip and ordering.
  - Bucket positioning assigns x positions. The default gap is up to **12 pt**,
    clamped to fit when the container is tight; cloning uses a 12 pt bucket
    gap. Item frames are rewritten in one pass.
  - Reposition/clip, visibility, resort and animated-move paths handle
    clipping, visibility, ordering and movement.
  - Required-space queries and status-bar metrics let the host size items and
    identify the active display.
- Grouping and spaces: bucket assignment, move-item-to-space, space-assignment
  updates with cleanup, and cloned windows (`System Status Item Clone`, level
  25, owned by Window Server) during space or display transitions.
- Events: clicking a status-item window retargets the event, makes its display
  the active menu-bar display, records the event target and retargets the
  mouse-down. Support queries return windows on a display and set the privacy
  indicator.
- Animations: appearance changes use a 0.5 s server animation; removal and
  clone paths animate appearance out. Status-item windows are normal layer-25
  windows; no app drawing occurs in the compositor.

## 4. Preferences and defaults

Control Center's preferences use keys of these forms:

```
"NSStatusItem Preferred Position BentoBox" = 170
"NSStatusItem Preferred Position Bluetooth" = 277
"NSStatusItem Preferred Position NowPlaying" = 354
"NSStatusItem Preferred Position WiFi" = 204
"NSStatusItem Visible BentoBox" = 1
"NSStatusItem VisibleCC BentoBox-0" = 1
"NSStatusItem VisibleCC Clock" = 1
"NSStatusItem VisibleCC WiFi" = 1
```

AppKit mirrors these through preferred-position, visible and visibleCC
defaults keys, saved preferred position, preference restoration from
`autosaveName` and autosave-state clearing. Keys use the item's `autosaveName`;
default names are `Item-0`, `Item-1`, ….

## 5. Menus, popovers and right click

- Clicking a status item highlights it (host button/selection layer) and
  either opens the item's menu or fires its button action. Control
  Center/WindowServer handle the highlight and keep the bar active while the
  item's menu tracks.
- A menu owned by the client is presented by the client (`NSSceneStatusItem`
  dropdown content / scene actions); popovers can be hosted by the system host
  and anchored to the item's frame. The host exposes status-item highlight,
  indicator presentation, selected content frame, menu-bar height and
  selection/focus state.
- Right-click is delivered as a normal right-mouse event to
  `NSStatusBarButton.rightMouseDown:`; the client builds the context menu.

## 6. Legacy menu extras

SystemUIServer is an LSUIElement agent linked against SystemUIPlugin; its
`Info.plist` declares the `MenuExtra plugin` type (`.menu`), and
SystemUIPlugin defines `NSMenuExtra` / `NSMenuExtraView`.
`/System/Library/CoreServices/Menu Extras` contains the legacy extras
(AirPort, TimeMachine, VPN, Eject, …). These are distinct from modern
`NSStatusItem`s and can be supported later or left to the legacy host.

## 7. ABI / behaviour checklist for EdenOS

- `NSStatusBar.systemStatusBar` and `thickness`, `isVertical`; variable, square
  and fixed lengths. On Golden Gate, match `thickness = 22`, `contentPadding =
  16`, and `backgroundSelectionInset = CGSize(-10, -1)`.
- `NSStatusItem.button` always yields a valid `NSStatusBarButton`; the button's
  `window` is a real `NSWindow` (at minimum a valid proxy with frame, screen
  and window number) even when hosted remotely.
- `length`, `visible`, `behavior`, `autosaveName` take effect immediately and
  persist; `visible` remains `YES` when only clipped for space.
- `menu`, `target/action`, `sendActionOn:`, `popUpStatusItemMenu:`, tooltips,
  alternate image, template-image appearance/vibrancy, right-click.
- One host owner per visible status window; reject updates from non-owners and
  authenticate by audit token; never trust a client-supplied pid.
- Layout beyond a small fixed cap: bucket/overflow path, never silently drop
  items; keep hidden items' frames usable for popover anchoring.
- Cloned windows for space/display switches; 0.5 s appearance transitions;
  drag/reorder persistence into the autosave keys above.
