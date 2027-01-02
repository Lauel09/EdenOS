# Smoothness

The bar stays smooth because almost nothing on it is rendered per frame by a
normal app. It is a server-side layer tree updated on transactions, with cached
surfaces and server-driven animation.

## 1. Frame path

```
input / activation / menu change / theme change
        │
        ▼
AppKit (front app)  ── updates its hidden strip windows only when needed
        │  transaction (window IDs, bounds, flags)
        ▼
WindowServer
  validate front connection → capture or reuse cached IOSurfaces
  update menu-bar context layers inside one CA context scope transaction
  commit → CA renderer composites with the display link
        │
        ▼
  layer 24 Menubar + Golden Gate underbelly companion + layer 25 status items + popovers
```

No app runs during compositing. A composited frame is produced from existing
IOSurfaces and CALayer contents.

## 2. What is cached, and what invalidates it

| Cached object | Produced by | Rebuilt only when |
|---|---|---|
| App strip images (logo + text IOSurfaces) | Server app-strip update, through surface copy/reuse | The app's CA context change token, colour space or window geometry changes; the surface is reused if size, format and row bytes match |
| App hidden strip windows (4 variants) | AppKit menu-bar presentation | Menu title/menu change, activation, appearance switch, screen or scale change |
| CoreUI material layer | CoreUI transaction with material-layer data cache and renderer cache | Theme, AX flag, variant, scale or tint key changes; otherwise the archived layer is reused |
| Desktop capture IOSurface | Desktop capture and surface population | Desktop/window content behind the bar changes, or display size/scale changes |
| Menu-bar layers / opaque shape | Layer and opaque-shape update | Transaction (activation, selection bounds, flags, reveal), theme or display change |
| Golden Gate `underbelly` context | `Underbelly` window/CA context | Display shape, reveal or light-text state changes; rebuilt only when the display shape changes |
| Status-item windows | Host process (Control Center) + AppKit | Client publishes new content, or host/WindowServer metrics change |
| Status-item layout (x positions, buckets) | Server bucket assignment and positioning | Item add/remove/resize/visibility, space/display change, metrics or required-space change |

Important properties:

- Layout uses **item rectangles and cached surfaces**, never text shaping in
  WindowServer. Text (`CTLine`) is shaped and rasterised in the app (menu
  strip) or in the status-item host, at screen scale.
- The app-strip update skips the copy when nothing in the app's CA context
  changed. This is the main reason idle desktop CPU stays low while the bar
  stays pixel-sharp.
- The server does not ask apps for images every frame; apps push changes and
  the server pulls from their hidden windows only on a transaction.

## 3. Batching and commit

- Menu-bar changes are packed into the per-space menu-bar transaction and
  committed with the rest of the space/window transaction.
- Layer configuration, reshaping and updates wrap mutations in a CA context
  scope transaction, disable implicit actions and signposts during the edit,
  then commit once. Layer frames are updated in place; the context is not
  rebuilt for a hover or a text change.
- Rebuild, capture, redraw, layer-update and intersection-test intervals are
  instrumented in the server. These are useful names for EdenOS's own profiler
  counters.
- Several state changes are coalesced before the rebuild: space menu-bar
  rebuild requests, app menu-bar rebuild requests, rebuild callbacks and
  status-bar rebuild/position updates.

## 4. Animation

Animations are server-side scalar interpolations, not repeated layout.

| Animation | Mechanism / value |
|---|---|
| Menu bar show/hide / system UI mode | AppKit starts an async menu-bar animation with a **0.15 s** transition duration |
| Full-screen / auto-hide reveal | `reveal` (0…1) and `revealDuration` in the per-space transaction; server-side reveal update; optional server animation timing |
| Status-item appearance change | Server animation of **0.5 s** |
| Status-item movement/drag | Server-side animated move, drop priority and drag state |
| Status-item space/display switch | Cloned `System Status Item Clone` windows, appearance animation and appearance-out path |
| Solarium selection pills | `BlurrySelectionPill` / Solarium magic-pocket animation (macOS 26 and Golden Gate) |
| Golden Gate underbelly | Reveal scalar sets the `underbelly` window reveal (clamped 0…1); light-text state swaps the companion appearance without app work |
| Display-linked timing | Server compositor commits at display refresh; AppKit presentation instances share state through coordinated distributed notifications |

Server-side animation objects are stored with each status-bar item. AppKit does
not run a menu-bar animation loop; it updates hot-region timers and sends a
reveal transaction.

## 5. Input path

- **App menus:** AppKit menu tracking owns mouse and keyboard tracking in the
  front app (local event monitor, arrow-key and tab navigation). The
  highlighted title's bounds are sent in the per-space transaction; WindowServer
  draws the selection layer or pill. The app opens the dropdown menu in its own
  process.
- **Hover/auto-show:** AppKit keeps auto-show/hide timers and the mouse hot
  region; moving into the top edge starts the reveal without touching app code.
  Menu tracking also ends on mouse exit or Escape.
- **Status items:** on a status-item mouse-down, WindowServer retargets the
  event, makes that window's display the active menu-bar display, sets the
  active space and routes focus. The host window then receives the event.
  Control Center's hosting view forwards mouse down/up/drag to the client
  scene; scene actions cover presenting/dismissing dropdown content, sending
  events, navigation, drag and visibility changes. Golden Gate's
  `underbelly` window follows the same space/display and reveal state as the
  bar.
- **Right click / modifiers:** `NSStatusBarButton` handles
  `rightMouseDown:`; event data carries button and modifier state, and the
  client keeps `NSApp.currentEvent` semantics.
- **Menus/popovers:** opened by the app or host; level 101 for menus; the host
  anchors popovers to the live item frame, including when the item is clipped
  or in the overflow state.

## 6. Engineering rules for EdenOS

1. **Do not redraw the bar on a timer.** Update on transactions only. The only
   continuous work should be the compositor presenting already-built layers.
2. **Cache by generation.** App strip surfaces keyed by
   `(window id, CA context generation, colour space, scale, size)`; material
   keyed by `(theme generation, variant, tint, scale, AX)`; capture keyed by
   display plus desktop change generation.
3. **Reuse IOSurfaces.** Match width/height/format/bytesPerRow before
   allocating. Never round-trip pixels through CPU in the hot path.
4. **Commit once per transaction.** Suppress implicit CA actions during layer
   edits; do not rebuild layers for hover or selection changes.
5. **Keep text out of the compositor.** Shape and rasterise text in the app
   strip or status-item host at backing scale; pass surfaces and break-offset
   rectangles.
6. **Precompute layout.** Status-bar buckets, positions and clipping are
   computed when items or metrics change; the commit path only applies rects.
7. **Animate scalars, not layout.** Reveal, alpha and selection use
   server-side interpolation; no per-frame Objective-C callbacks.
8. **Instrument the same stages.** Measure rebuild, capture, layout, material
   generation and commit separately so regressions are attributable.
