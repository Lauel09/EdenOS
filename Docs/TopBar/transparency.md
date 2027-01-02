# Transparency

The bar is opaque only when an accessibility or fallback state requires it. In
the normal state it is a **window-server surface**: its backdrop is built from
the content behind it, blurred, saturated and tinted; the app never supplies
the material.

## 1. Layer tree

Golden Gate uses `SolariumMenuBarContext` for the `Menubar` window plus a
companion `underbelly` window with its own CA context.

| Layer | Purpose |
|---|---|
| `menubar.root` | Container; the menu-bar layers below are children |
| `menubar.desktop_capture`, `menubar.desktop_capture.enhancement` | Captured desktop/window content and its colour adjustment layer |
| `menubar.backstop.ax` | CoreUI material layer (visual-effect / bezel-tint recipe); fallback when the capture path is not permitted |
| `menubar.backstop.fs` | Opaque black full-screen backstop |
| `menubar.logo` | Left slice of the app's strip (logo width from `appleLogoWidth`) |
| `menubar.text`, `menubar.text.group` | Remaining app menu titles |
| `menubar.pill.group`, `menubar.pill.primary`, `menubar.pill.help`, `menubar.pill.status_item` | Selection and status-item pill layers |
| `menubar.aux.shadow` | Auxiliary shadow layer (Solarium shadow pair) |
| `menubar.image.%x`, `menubar.%s.%x` | Per-image and helper sublayers generated from the template name |
| `underbelly.root` | Root layer of the separate `underbelly` companion window |
| `underbelly.backdrop` | Backdrop layer in the companion context |
| `underbelly.mask` | Mask layer in the companion context |

The `underbelly` window is a Window Server window at layer **-2147483602**.
On the 1920×1080 Golden Gate host its bounds are **1920×91**; the `Menubar`
window remains **1920×30** at layer 24. The companion window has its own local
CA context and is updated from the menu-bar context's reveal and light-text
state.

The pre-Tahoe (Glade) layer tree used `menubar.root`, `menubar.backing`,
`menubar.enhancement`, `menubar.backstop.ax`, `menubar.backstop.fs`,
`menubar.logo`, `menubar.text`, `menubar.text.group`,
`menubar.selection.1`/`.2`/`.group`/`.status_item`, and `menubar.shadow`.
Solarium replaced the backing/capture layers with the explicit desktop-capture
pair and pill groups above.

The menu-bar context keeps its tree in a per-space CA context. Every layout
update runs inside one context scope transaction with implicit actions and
signposts disabled, then commits once.

## 2. Normal transparent path

### a. Desktop capture

- The server walks the windows on the bar's display and collects captures of
  the content behind the bar, including normal windows that extend under the
  bar and desktop/wallpaper content.
- Captured windows go into an IOSurface, which is installed on the capture
  layer with the capture rectangle and opaque flags.
- The capture is rebuilt when the desktop content under the bar changes. This
  is why a window dragged under the bar shows through the blurred background,
  and why dragging does not require the backdrop to be recomputed per frame.
- Golden Gate also creates the `underbelly` companion window through
  `Underbelly`; its context contains `underbelly.root`, `underbelly.backdrop`
  and `underbelly.mask`. Its update path tracks reveal and light-text state
  and rebuilds the companion window/context when the display shape changes.

### b. Filters

The Solarium capture path uses colour-saturation and Gaussian-blur filters on
the captured backdrop, and the blurry selection pill shares the capture path.
Golden Gate retains `SolariumMenuBarContext` and the desktop-capture /
enhancement layers. Exact Golden Gate capture-filter constants remain to be
confirmed; the archived Mica backdrop filters are listed under CoreUI
materials below.

### c. CoreUI material path

The fallback/accessibility path builds a CoreUI layer recipe used on
`menubar.backstop.ax`:

```
widget           = visualEffectView
variant          = menuBarMaterial
bezelTintColor   = per-connection menu-bar title material tint
presentationState= active
backdropCompatible = true
scale            = display scale
```

- The per-connection tint is read from the connection's
  `menuBarTitleMaterialTintColor` property (16-byte colour); this is the
  per-app / wallpaper-derived tint hook.
- CoreUI obtains the recipe through its theme/AX transaction. The recipe is
  generated once per key and cached in the material-layer data cache and the
  renderer cache, so material updates do not redraw the bar every frame.
- CoreUI exposes dark glossy, dark matte, opaque and selection variants, plus
  material IDs for normal, opaque and selection materials.

Golden Gate `SystemAppearance` Mica menu-bar assets:

| Property | Light active | Light inactive | Dark active | Dark inactive |
|---|---|---|---|---|
| CGS material | `MenuBarLight` | `MenuBarInactiveLight` | `MenuBarDark` | `MenuBarInactiveDark` |
| Effect-view color | `#F6F6F6` @ 0.8 | `#F2F2F2` @ 1.0 | `#2D2D2D` @ 0.9 | `#282828` @ 0.9 |
| Vibrancy | `PlusD` | `PlusD` | `PlusL` | `PlusL` |
| Archived backdrop blur | 180 | 180 | 360 | 360 |
| Archived backdrop color | `(0.9647, 0.9647, 0.9647, 0)` | same | `(0.0941, 0.0941, 0.0941, 0.7)` | `(0.0471, 0.0471, 0.0471, 0.45)` |

All four archived `MenuBar.caar` variants use a 0.5-scale `CABackdropLayer`
named `backdrop` with:

- `gaussianBlur`: `inputQuality = default`, `inputNormalizeEdges = true`;
  dark variants also set `inputHardEdges = false`.
- `luminanceCurveMap`: `inputValues = [0.477027, 0.484363, 0.538031,
  0.876911]`, `inputAmount = 0.08`.
- `colorSaturate`: `inputAmount = 1.2`.

All Golden Gate Mica effects set `NeedsDarkenLayer = 0` and
`ShouldVibrantizeAppearance = 1`.

Opaque variants (`Mica: MenuBar-Opaque.caar`) keep effect-view colours and
vibrancy, while the archived fill layer stores different grays:

| Appearance | State | Archived fill layer | Effect-view color |
|---|---|---|---|
| Light (`Aqua`) | Active | gray 0.8549, opaque | `#F6F6F6` @ 1.0, `PlusD` |
| Light (`Aqua`) | Inactive | gray 0.8548, opaque | `#F2F2F2` @ 1.0, `PlusD` |
| Dark (`DarkAqua`) | Active | gray 0.1255, opaque | `#2D2D2D` @ 0.9, `PlusL` |
| Dark (`DarkAqua`) | Inactive | gray 0.1255, opaque | `#282828` @ 0.9, `PlusL` |
| Light AX (`AquaAX`) | Active | gray 0.9020, opaque | `#F6F6F6` @ 1.0, `PlusD` |
| Light AX (`AquaAX`) | Inactive | gray 0.8236, opaque | `#F2F2F2` @ 1.0, `PlusD` |
| Dark AX (`DarkAquaAX`) | Active | gray 0.1765, opaque | `#2D2D2D` @ 0.9, `PlusL` |
| Dark AX (`DarkAquaAX`) | Inactive | gray 0.0980, opaque | `#282828` @ 0.9, `PlusL` |

Golden Gate selection materials (`Mica: MenuBarSelection*.caml`):

| Asset | Appearance / state | Archived layer |
|---|---|---|
| `MenuBarSelection.caml` | Light active | brighten gray 0.149, `plusL`, 4 pt continuous radius |
| `MenuBarSelection.caml` | Light inactive | darken gray 0.898, `plusD`, 4 pt continuous radius |
| `MenuBarSelection-Opaque.caml` | Light active and inactive | darken gray 0.898, `plusD`, 4 pt continuous radius |
| `MenuBarSelection.caml` | Dark active | brighten gray 0.149, `plusL`, 4 pt continuous radius |
| `MenuBarSelection.caml` | Dark inactive | darken gray 0.898, `plusD`, 4 pt continuous radius |
| `MenuBarSelection-Opaque.caml` | Dark active and inactive | brighten gray 0.102, `plusL`, 4 pt continuous radius |
| `MenuBarSelection-Opaque.caml` | Light AX active and inactive | darken black @ 0.44, `plusD`, 4 pt continuous radius |
| `MenuBarSelection-Opaque.caml` | Dark AX active and inactive | brighten white @ 0.29, `plusL`, 4 pt continuous radius |

The live Golden Gate selection pill uses `SelectionPill::new_pill` to set a
**12 pt continuous** corner radius on both the material layer and mask.
`BlurrySelectionPill` remains the active implementation. Its CoreUI
`MenuTitle` recipe and overlay tint constants are inherited from the Solarium
pill path; exact Golden Gate overlay values are listed as a remaining gap in
[UNCONFIRMED.md](UNCONFIRMED.md).

### d. Tint and shadow

- `menubar.desktop_capture.enhancement` receives the colour adjustment for the
  capture, so the same capture reads correctly in dark and light appearance.
- The menu-bar shadow is a separate rasterised layer pair in
  `SolariumMenuBarContext`: two shadow layers at opacity **0.08** each, offset
  y **−0.5**, radii **1.5 pt** and **0 pt**. This pair is retained in Golden
  Gate; `menubar.aux.shadow` carries the auxiliary shadow.
- Golden Gate's `underbelly` companion window has its own backdrop and mask
  layers and responds to reveal and light-text state.
- The pre-Tahoe Glade shadow is a single layer with shadow radius 2.5, offset
  y −1.75, and opacity 0.3 (Gaussian filter radius 0.9). Harmony Modern
  follows the Golden Gate treatment.

## 3. State matrix

Transaction flags carry Reduce Transparency, Increase Contrast, full-screen
menu-bar appearance and reveal-interrupted state. AppKit also exposes
menu-bar transparency and window-backdrop state, and the workspace notifies
when menu-bar appearance changes.

| State | Effect |
|---|---|
| Normal | Capture + enhancement tint; CoreUI material/selection; shadow pair visible; Golden Gate `underbelly` window follows reveal/light-text state |
| Reduce Transparency | Opaque solid backing path; no blur required; the server reports the effective blurred-appearance setting |
| Increase Contrast | High-contrast material/fallback variants (`MenuBarOpaque`, dark glossy/matte selection); CoreUI initialised with the AX theme flag |
| Full screen (hidden) | Reveal scalar 0; bar and companion hidden; opaque full-screen backstop when shown without material |
| Full screen (auto-revealed) | Server animates reveal from 0 to 1 over the reveal duration; the bar remains a space-scoped surface; AppKit hot-region/timer code triggers it |
| Auto-hide desktop | Same reveal path driven by the pointer in the top hot region |
| Light / dark appearance | App supplies four images (active/inactive × light/dark); server selects by appearance and focus |
| Inactive app / inactive display | Inactive image variants; selection pill and status-item dimming use inactive styles |
| Reduce desktop tinting | `AppleReduceDesktopTinting` disables wallpaper tint contribution; AppKit also supports an appearance override |

Accessibility exposes the menu bar as two bars: the app menu bar
(`NSAccessibilityMenuBarAttribute`) and the extras menu bar
(`NSAccessibilityExtrasMenuBarAttribute`). Status-item windows are exposed
through their hosts.

## 4. Wallpaper tinting and appearance coupling

- The bar's glass is not a fixed colour. Tint comes from two places:
  1. the sampled desktop/window content behind it (the capture), and
  2. the per-connection `menuBarTitleMaterialTintColor`, used as the CoreUI
     bezel tint.
- `NSWorkspace` posts `NSWorkspaceMenuBarAppearanceDidChangeNotification` when
  the desktop/wallpaper changes; AppKit then refreshes its appearance state
  and the transaction images.
- The menu bar can become dark over a dark wallpaper even in light mode. Do not
  equate `darkMode` with the menu bar's background polarity; the server
  decides from the content and the supplied light/dark variants.

## 5. Menubar Image / Text effects

Golden Gate's `Menubar Image` and `Menubar Text` simplified text effects use
the same colour-fill table across the four appearance variants, with one
Image-specific difference: active normal `On` uses `Vibrant Color Source Over`
for Image and `Normal` blend for Text in Aqua and DarkAqua.

| Appearance | State | `On` fill | `Off` fill |
|---|---|---|---|
| Aqua | Normal active | `rgb(0, 122, 255)`, tintable | black @ 0.85 |
| Aqua | Normal inactive | black @ 0.50 | black @ 0.25 |
| Aqua | Pressed active | white @ 1.0 | white @ 1.0 |
| Aqua | Pressed inactive | black @ 0.50 | black @ 0.50 |
| Aqua | Disabled active | black @ 0.50 | black @ 0.25 |
| Aqua | Disabled inactive | black @ 0.10 | black @ 0.10 |
| DarkAqua | Normal active | `rgb(20, 142, 255)`, tintable | white @ 0.90 |
| DarkAqua | Normal inactive | white @ 0.25 | white @ 0.25 |
| DarkAqua | Pressed active | white @ 0.90 | white @ 0.90 |
| DarkAqua | Pressed inactive | white @ 0.25 | white @ 0.25 |
| DarkAqua | Disabled active | white @ 0.25 | white @ 0.25 |
| DarkAqua | Disabled inactive | white @ 0.10 | white @ 0.10 |
| AquaAX | Normal active | `rgb(0, 64, 221)`, tintable, Normal blend | black @ 1.0 |
| AquaAX | Normal inactive | black @ 0.50 | black @ 0.50 |
| AquaAX | Pressed active | white @ 1.0 | white @ 1.0 |
| AquaAX | Pressed inactive | black @ 0.50 | black @ 0.50 |
| AquaAX | Disabled active | black @ 0.50 | black @ 0.50 |
| AquaAX | Disabled inactive | black @ 0.30 | black @ 0.30 |
| DarkAquaAX | Normal active | white @ 0.16, `Plus Lighter` (no output-opacity override) | white @ 1.0 |
| DarkAquaAX | Normal inactive | white @ 0.50 | white @ 0.50 |
| DarkAquaAX | Pressed active | white @ 1.0 | white @ 1.0 |
| DarkAquaAX | Pressed inactive | white @ 0.50 | white @ 0.50 |
| DarkAquaAX | Disabled active | white @ 0.50 | white @ 0.50 |
| DarkAquaAX | Disabled inactive | white @ 0.30 | white @ 0.30 |

Mask opacity is 1.00 and output opacity is 1.00 except for DarkAquaAX active
normal `On`, where the effect definition omits the output-opacity entry.

## 6. Public vs private

- Public `NSVisualEffectMaterial` has no menu-bar case. The bar material is
  private CoreUI/SkyLight state.
- EdenOS should define its own theme keys for bar material (tint, saturation,
  blur, opacity, selection, opaque fallback) in `Resources/HarmonyTheme/*.json`
  and keep all values server-side in SkyLight, rather than inventing public
  AppKit material enum values.

## 7. Lineage: Glade, Solarium, Golden Gate

- **Glade (Big Sur–Sequoia):** pre-Tahoe path with `menubar.backing` received
  capture content, 24 pt default bar height, 13 pt selection capsule and a
  single shadow layer. Opaque fallback and full-screen backstop share the
  same context.
- **Solarium (macOS 26):** adds `SolariumMenuBarContext`: explicit
  `menubar.desktop_capture` + `menubar.desktop_capture.enhancement`, extra
  `menubar.pill.*` layers, `BlurrySelectionPill` with a 12 pt continuous pill
  radius, `animate_magic_pocket`, a 30 pt default bar height, and the
  two-layer shadow pair (opacity 0.08, radii 1.5/0, offset y −0.5). It has no
  dedicated separator layer or asset.
- **Golden Gate (macOS 27):** keeps `SolariumMenuBarContext` and the 30 pt
  `Menubar` window, and adds the companion `underbelly` window/context
  (`underbelly.root`, `underbelly.backdrop`, `underbelly.mask`),
  `LiveActivitiesQFAMenuBarContext`, the menu-bar agent hooks and updated
  `MenuBar`/`MenuBar-Opaque`/`MenuBarSelection` assets listed above. The
  12 pt continuous selection pill remains active; no dedicated separator asset
  was added. Harmony Classic uses its solid gradient bar with no capture or
  blur.
