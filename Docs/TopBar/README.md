# macOS Top Bar — Reference Notes

Reference for EdenOS's implementation of the macOS menu bar (“top bar”).

The notes cover how the bar is owned and composed, how transparency works, what
keeps it responsive, how status items are hosted and laid out, and how EdenOS
maps onto the same model.

**Theme note:** **Harmony Modern** follows the latest macOS, currently
**Golden Gate** (macOS 27): a translucent, blurred, rounded menu bar with the
current material and window treatment. macOS 26 (Tahoe, *Solarium*) and the
earlier Big Sur–Sequoia design (*Glade*) are the preceding generations in that
lineage. **Harmony Classic** is a hybrid of Mavericks with worthwhile
quality-of-life refinements from later releases; it is opaque and never blurs.

## 60-second model

| Layer | Owner | Responsibility |
|---|---|---|
| Bar surface | **WindowServer** | Owns the `Menubar` window at window level 24, per-space bar state, material, backdrop capture/blur, app-content compositing, selection pill and reveal animation; in Golden Gate it also owns the companion `underbelly` window below the bar |
| App menu strip | **AppKit in the front app** | Draws the app name and menus (and system logo) into four off-screen windows: active/inactive × light/dark |
| Status items | **Control Center** (host) + AppKit scene in the client | The host owns the visible layer-25 windows; the client publishes its button content through a FrontBoard scene; WindowServer positions and animates the windows |
| Legacy menu extras | **SystemUIServer** | Hosts `NSMenuExtra` plugins from `/System/Library/CoreServices/Menu Extras` |
| Material recipes | **CoreUI** | Provides the menu-bar material, bezel tint, opaque and selection variants; WindowServer caches the rendered material layer |

Three rules explain most of the design:

1. **The bar is a server surface, not an app window.** The app never draws the
   bar background, tint or blur. WindowServer owns the layer tree at window
   level 24 and, in Golden Gate, the `underbelly` companion surface below it.
2. **App content is transferred as images.** The front app renders its own
   strip off-screen; WindowServer captures or reuses those surfaces and
   composites them over the material. Menu tracking stays in the app.
3. **Status items are separate windows above the bar.** On macOS 26 and
   Golden Gate their visible windows are owned by **Control Center** at level
   25, not by the client app. WindowServer lays them out, clips or clones them,
   animates them and routes clicks.

## Key numbers

| Item | Value |
|---|---|
| Menu bar window level / CGWindow layer | 24 (`kCGMainMenuWindowLevel`) |
| Golden Gate companion window | `underbelly`: CGWindow layer **-2147483602**, 1920×91 on the 1920×1080 host; own local CA context with `underbelly.root`, `underbelly.backdrop`, `underbelly.mask` |
| Status item level / CGWindow layer | 25 (`kCGStatusWindowLevel`) |
| Pop-up menu level | 101 (`kCGPopUpMenuWindowLevel`) |
| Menu bar height | 30 pt in Golden Gate and macOS 26; 24 pt in Big Sur–Sequoia; 22 pt in Mavericks |
| Off-screen app menu strip | Four windows per app at `(0,0,W×H)`, layer 0: active/inactive × light/dark |
| Status bar item window metrics | Full bar height; `NSStatusBar.thickness` reports 22 pt; Golden Gate `contentPadding` 16 pt and `backgroundSelectionInset` `CGSize(-10, -1)` |
| Inter-status-item gap | Up to 12 pt; shrinks to fit inside a bucket |
| Menu-bar show/hide transition | 0.15 s |
| Status-item appearance animation | 0.5 s |
| Glade selection capsule | 13 pt corner radius; shadow radius 2.5, offset y −1.75 |
| Golden Gate selection pill | 12 pt continuous corner radius (`SelectionPill::new_pill`; material and mask); `BlurrySelectionPill` is the active implementation; archived `MenuBarSelection` assets use a 4 pt continuous layer radius |
| Golden Gate Mica menu-bar material | Light active `#F6F6F6` @ 0.8 `PlusD`, inactive `#F2F2F2` @ 1.0 `PlusD`; dark active `#2D2D2D` @ 0.9 `PlusL`, inactive `#282828` @ 0.9 `PlusL`; archived backdrop blur 180 light / 360 dark, luminance curve 0.08, saturation 1.2 |
| Golden Gate opaque menu-bar assets | Effect-view color light active `#F6F6F6` @ 1.0, inactive `#F2F2F2` @ 1.0; dark active `#2D2D2D` @ 0.9, inactive `#282828` @ 0.9. Archived fills: light 0.8549 gray, dark 0.1255 gray; AX light 0.902 active / 0.8235 inactive, AX dark 0.1765 active / 0.098 inactive |
| Golden Gate selection assets | Regular light active brighten 0.149 `plusL` / inactive darken 0.898 `plusD`; regular dark same; opaque light darken 0.898 `plusD`; opaque dark brighten 0.102 `plusL`; opaque AquaAX darken black @ 0.44 `plusD`; opaque DarkAquaAX brighten white @ 0.29 `plusL` |
| Reduce Transparency / Increase Contrast | Off by default; switch the bar to opaque or high-contrast materials when enabled |

## Contents

| Document | Covers |
|---|---|
| [architecture.md](architecture.md) | Components, owners, layer stack, transaction flow, spaces/displays/full-screen |
| [transparency.md](transparency.md) | Capture → blur → tint pipeline, CoreUI material, fallback/state matrix, wallpaper tint |
| [smoothness.md](smoothness.md) | Caches, invalidation, batching, animation timing, input routing, performance rules |
| [status-items.md](status-items.md) | `NSStatusItem` ABI, scene hosting, layout/overflow, preferences, events, legacy menu extras |
| [edenos-rewrite.md](edenos-rewrite.md) | Current EdenOS code map, target ownership, milestones, gates and open decisions |
