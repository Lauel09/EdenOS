# Top Bar Theme Values — Confirmed vs. Remaining Gaps

Branch: `track/topbar-glass` (worktree outside main checkout)
Base: PR 569 `docs/golden-gate-harmony-themes` at `b8d16e2cff`
Host: macOS 27.3.1 (Golden Gate, arm64, build 26C91), Apple M4,
1920×1080 display at 2×.

## Confirmed

### Heights, geometry and runtime plumbing

- **Classic menu bar height: 22 pt.** OS X 10.9 Mavericks menu bar height,
  applied to `Resources/HarmonyTheme/classic.json` (`menuBarHeight`,
  `menuBarCatalogHeight`) and consumed at runtime through theme metrics.
- **Modern menu bar height: 30 pt.** Golden Gate host `Menubar` window is
  1920×30 at layer 24; `NSScreen.visibleFrame` differs from `frame` by 30 pt
  at the top. `modern.json` keeps `menuBarHeight` 30 pt
  (`menuBarCatalogHeight` remains 26 pt).
- **Golden Gate companion window.** Window Server also owns the `underbelly`
  window: CGWindow layer **-2147483602**, bounds **1920×91** at `(0,0)` on the
  host display. `Display 2 Backstop` is full-screen at layer -2147483626.
  `Underbelly::new_underbelly` creates its own local CA context containing
  `underbelly.root`, `underbelly.backdrop` and `underbelly.mask`; its update
  path tracks reveal and light-text state.
- **Host status-bar geometry.** On Golden Gate, `NSSystemStatusBar` returns
  `thickness` **22.0**, `contentPadding` **16.0**, and
  `backgroundSelectionInset` **`CGSize(-10.0, -1.0)`**.
  `NSStatusBarButtonCell.selectionInset` is `(0, 0, 0, 0)`; `NSStatusBarWindow`
  exposes no `selectionInset` selector.
- **Theme plumbing.** `menuBar.style` selects Classic server-rendered
  gradient/hairline vs. Modern SkyLight backdrop blur. `menuBarHeight`,
  `menuBarSelectionRadius`, and `menuBarSelectionInsetY` load from CoreUI theme
  data into SkyLight, SystemUIServer, PopoverHost, and AppKit. `NSMenuBarView`
  reads its vertical inset and radius from those theme metrics alongside
  `menuBarHeight`.
- **Palette token provenance.** The Classic/Mavericks palette values and the
  remaining Modern palette tokens (window/control colours, accent tokens, and
  the inherited menu blur radius 5 pt) came from PR 569 and remain branch-local
  choices. Modern menu-bar surface tokens use the Golden Gate Mica effect-view
  tints/opacities and saturation 1.2; the 1 pt Modern separator and
  selection-overlay tokens remain branch choices.

### Golden Gate (macOS 27) Liquid Glass reference

- **Menu-bar material (SystemAppearance Mica assets).**

  | Host appearance | Variant | CGS material | Effect-view color | Vibrancy |
  |---|---|---|---|---|
  | Aqua / light | Active | `MenuBarLight` | `#F6F6F6` @ 0.8 | `PlusD` |
  | Aqua / light | Inactive | `MenuBarInactiveLight` | `#F2F2F2` @ 1.0 | `PlusD` |
  | DarkAqua / dark | Active | `MenuBarDark` | `#2D2D2D` @ 0.9 | `PlusL` |
  | DarkAqua / dark | Inactive | `MenuBarInactiveDark` | `#282828` @ 0.9 | `PlusL` |

  All four set `NSVisualEffectViewNeedsDarkenLayer = 0` and
  `NSVisualEffectViewShouldVibrantizeAppearance = 1`.
- **Archived `MenuBar.caar` backdrop.** Each variant contains one
  `CABackdropLayer` named `backdrop` at scale 0.5 with these filters:
  - `gaussianBlur`: radius **180** light / **360** dark, quality `default`,
    `inputNormalizeEdges = true`; dark also sets `inputHardEdges = false`.
  - `luminanceCurveMap`: `inputValues = [0.477027, 0.484363, 0.538031,
    0.876911]`, `inputAmount = 0.08`.
  - `colorSaturate`: amount **1.2**.
  - Backdrop layer background: light `(0.9647, 0.9647, 0.9647, 0.0)`; dark
    active `(0.0941, 0.0941, 0.0941, 0.7)`; dark inactive
    `(0.0471, 0.0471, 0.0471, 0.45)`.
- **Opaque menu-bar assets (`MenuBar-Opaque.caar`).** Effect-view properties
  match the regular active/inactive pairs: light active `(0.9647, 0.9647,
  0.9647, 1.0)` `PlusD`, light inactive `(0.949, 0.949, 0.949, 1.0)` `PlusD`;
  dark active `(0.1765, 0.1765, 0.1765, 0.9)` `PlusL`, dark inactive
  `(0.1569, 0.1569, 0.1569, 0.9)` `PlusL`; all set `NeedsDarkenLayer = 0` and
  `ShouldVibrantizeAppearance = 1`. Archived opaque fill layers store:
  - Aqua active gray 0.8549, inactive 0.8548 (opaque).
  - DarkAqua active and inactive gray 0.1255 (opaque).
  - AquaAX active gray 0.9020, inactive gray 0.8236 (opaque).
  - DarkAquaAX active gray 0.1765, inactive gray 0.0980 (opaque).
- **Menubar Image / Text effects.** Golden Gate simplified text effects for
  `Menubar Image` and `Menubar Text`:
  - Aqua: normal active `On` uses `rgb(0, 122, 255)` (tintable; Image uses
    `Vibrant Color Source Over`, Text uses `Normal`); active `Off` black @
    0.85. Inactive `On` black @ 0.50, `Off` black @ 0.25. Pressed active white
    @ 1.0; pressed inactive black @ 0.50. Disabled active black @ 0.25 (`Off`)
    / 0.50 (`On`); disabled inactive black @ 0.10.
  - DarkAqua: normal active `On` uses `rgb(20, 142, 255)` (tintable; Image
    vibrant source-over, Text vibrant source-over); active `Off` white @ 0.90.
    Inactive `On` and `Off` white @ 0.25. Pressed active white @ **0.90** (both
    `Off` and `On`); pressed inactive white @ 0.25. Disabled active white @
    0.25; disabled inactive white @ 0.10.
  - AquaAX: normal active `Off` black @ 1.0, inactive `Off` black @ 0.50;
    normal active `On` `rgb(0, 64, 221)` (tintable, Normal blend); inactive
    `On` black @ 0.50. Pressed active white @ 1.0, pressed inactive black @
    0.50; disabled active black @ 0.50, disabled inactive black @ 0.30.
  - DarkAquaAX: normal active `Off` white @ 1.0, inactive `Off` white @ 0.50;
    normal active `On` white @ 0.16 with `Plus Lighter` blend and no
    output-opacity entry; inactive `On` white @ 0.50. Pressed active white @
    1.0, pressed inactive white @ 0.50; disabled active white @ 0.50, disabled
    inactive white @ 0.30.
- **Selection pill.** Golden Gate keeps `SelectionPill::new_pill` with a
  **12 pt continuous** corner radius on the material layer and mask;
  `BlurrySelectionPill` is the active pill implementation. The pill still uses
  CoreUI `MenuTitle` (pressed, indicator-only, backdrop-compatible, scale,
  presentation state, bezel tint).
- **Selection assets (`Mica: MenuBarSelection*.caml`).**

  | Asset | Appearance / state | Archived layer |
  |---|---|---|
  | `MenuBarSelection.caml` | Light active | brighten gray 0.149, `plusL`, 4 pt continuous |
  | `MenuBarSelection.caml` | Light inactive | darken gray 0.898, `plusD`, 4 pt continuous |
  | `MenuBarSelection-Opaque.caml` | Light active and inactive | darken gray 0.898, `plusD`, 4 pt continuous |
  | `MenuBarSelection.caml` | Dark active | brighten gray 0.149, `plusL`, 4 pt continuous |
  | `MenuBarSelection.caml` | Dark inactive | darken gray 0.898, `plusD`, 4 pt continuous |
  | `MenuBarSelection-Opaque.caml` | Dark active and inactive | brighten gray 0.102, `plusL`, 4 pt continuous |
  | `MenuBarSelection-Opaque.caml` | AquaAX active and inactive | darken black @ 0.44, `plusD`, 4 pt continuous |
  | `MenuBarSelection-Opaque.caml` | DarkAquaAX active and inactive | brighten white @ 0.29, `plusL`, 4 pt continuous |

  Host does not use an opaque teal selection fill.
- **Shadow pair.** Golden Gate `SolariumMenuBarContext` configures two shadow
  layers at opacity **0.08** each, offset y **−0.5**, radii **1.5 pt** and
  **0 pt**. `menubar.aux.shadow` is present in the Solarium layer list.
- **Layer names.** Golden Gate's Solarium layer tree uses
  `menubar.desktop_capture`, `menubar.desktop_capture.enhancement`,
  `menubar.backstop.ax`, `menubar.backstop.fs`, `menubar.logo`,
  `menubar.root`, `menubar.text`, `menubar.text.group`,
  `menubar.pill.group`, plus generated `menubar.pill.primary`,
  `menubar.pill.help`, `menubar.pill.status_item`, `menubar.image.%x` and
  `menubar.%s.%x` entries. Golden Gate also adds `LiveActivitiesQFAMenuBarContext`
  and the `SLSMenuBarAgentManager` / menu-bar agent hooks alongside
  `SolariumMenuBarContext`.
- **No dedicated host separator.** The Golden Gate Solarium and Glade layer
  trees contain no menu-bar separator layer, and SystemAppearance has no
  menu-bar separator asset. EdenOS's 1 pt `menuBarSeparatorColor` bottom row
  in the Modern path remains a branch choice.

### Classic implementation (branch code)

- **Classic renderer.** `sl_menubar_draw_classic_bgra` draws a per-row linear
  vertical gradient from `menuBarTopColor` to `menuBarBottomColor` over rows
  `0..h-1` (`t = min(y, h-1) / (h-1)`). In light mode row 0 is then blended
  with white at 185/255. The bottom row is blended with `menuBarSeparatorColor`
  using its alpha. Light/Dark tokens:
  - Light: `#EDEDED` → `#BABABA`, separator `#5E5E5E`, selection `#6385F6` →
    `#255AF1`.
  - Dark: `#3C3F44` → `#2A2C30`, separator `#141517`, selection `#4B83E0` →
    `#245BB8`.
  - HighContrastLight: `#F2F2F2` → `#D6D6D6`, separator `#4A4A4A`, selection
    `#5078EE` → `#1A4ED8`.
  - HighContrastDark: `#2E3034` → `#1E2024`, separator `#0D0E10`, selection
    `#5A94EA` → `#2A66CC`.
- **Classic palette variants.** `classic.json` has Light, Dark,
  HighContrastLight, and HighContrastDark appearances; there is no Studio
  palette. The SkyLight classic bar renderer loads only the Light and Dark
  menu-bar tokens; HSUITheme can select the HighContrast palettes for the
  SystemUIServer status strip.
- **Classic status strip margins and spacing.** Status strip and leftbar
  backgrounds are transparent so SkyLight owns the bar surface. Constants
  (pt): right margin 10, left pad 8, builtin gap 4, builtin icon width 28,
  clock floor width 104, clock pad 14, divider lead 8 / trail 7, client gap 6,
  client icon slot 20 / icon 16 / pad 14 / min width 26, builtin symbol 16,
  audio symbol 16.5, clock font 13, client font 12, vertical divider from y=6
  to h−12. Menu title layout: horizontal padding 10, minimum hit width 28,
  system mark x=10 w=34, app title starts x=44, adjacent title hitboxes abut.
- **Classic active menu highlight.** The branch draws a full-height square
  gradient using `menuBarSelectionTopColor` → `menuBarSelectionBottomColor`
  (0 pt radius, 0 pt vertical inset), plus a 1 px top line `#7593F5`
  (117,147,245) and a 1 px bottom line `#1246D5` (18,70,213). Active title text
  is white; light-mode non-active title text is black with a white emboss at
  alpha 135 shifted down 1 pt. Classic status-strip active pill uses the same
  gradient and top/bottom lines.
- **Live theme switch (code paths).** SkyLight damages the union of old and
  new menu-bar heights and repaints; SystemUIServer updates status-strip height,
  clears the leftbar surface, re-renders the leftbar when height changes, and
  PopoverHost moves an open popover to `menuBarHeight + 4`. AppKit refreshes its
  cached height and uses it for `visibleFrame` and menu geometry. These paths
  are implemented but have not been exercised in a running VM/GUI.

## Unconfirmed (visual, live-VM, or remaining Golden Gate gaps)

- **Golden Gate capture-filter and selection-overlay constants.** The
  Solarium capture path (`colorSaturate` + Gaussian blur) and pill overlay
  colours are present in Golden Gate, but their exact constants are not yet
  confirmed for this Golden Gate build. The archived Mica backdrop filters and
  selection-asset recipes above are confirmed.
- **Golden Gate pixel comparison.** A controlled 1×/2× comparison of clean
  menu-bar strips is still open. Still to verify visually: final rendered tint,
  blur extent, the 91 pt `underbelly` footprint below the bar, edge/hairline
  visibility, selection-pill overlay alpha, status-item highlight, and
  text/icon contrast.
- **EdenOS Modern visual match.** The branch aligns the confirmed Golden Gate
  tokens: Mica effect-view tints `#F6F6F6` light / `#2D2D2D` dark, saturation
  `1.2`, transparent Modern separator, `MenuBar-Opaque.caar` AX grays
  (`#E6E6E6` light / `#2D2D2D` dark), `MenuBarSelection-Opaque.caml` AX
  overlays (`#00000070` light AX / `#FFFFFF4A` dark AX), and white 35% / black
  18% regular selection overlays (`#FFFFFF59` / `#0000002E`). The `underbelly`
  companion surface is deferred to #573 until host pixel capture confirms its
  exact visual footprint. Pixel comparison is still open.
- **Historical Classic pixel match.** The branch sets the gradient, crown
  highlight, separator, selection highlight, status spacing, icon/text sizes,
  and title positions, but no live Mavericks system or reference captures
  were available for pixel comparison. HighContrastLight/HighContrastDark
  variant appearance and inner border/text contrast details are likewise not
  visually checked.
- **Live VM/GUI behaviour.** Theme switching, height changes, status strip,
  leftbar, open popover Y, AppKit cached height, and status-bar thickness have
  not been exercised in a booted EdenOS VM (arm64 or amd64). The branch now
  returns **22.0** from `NSStatusBar -thickness` via
  `HM_STATUS_BAR_THICKNESS_PT`, matching the Golden Gate host
  `NSSystemStatusBar` value; live guest measurement is still needed.

## How to close the remaining gaps

1. On the Golden Gate host with Screen Recording permission, capture clean
   menu-bar strips in light and dark mode over solid and varied wallpapers at
   1× and 2×. Sample the rendered tint, edge/hairline presence, selection pill
   bounds/radius, `underbelly` footprint, and active/inactive status-item fills;
   compare against the confirmed host recipes above.
2. Confirm the Golden Gate capture-filter and Blurry pill overlay constants
   for the current host path, then record them alongside the confirmed Mica
   asset values.
3. Obtain Mavericks reference images for Classic gradient stops, top crown,
   bottom hairline, active selection highlight, status spacing, title
   positions, and icon/text sizing; capture both high-contrast palette
   variants if required.
4. Boot EdenOS VM builds for arm64 and amd64, switch Classic/Modern live in
   light/dark and high-contrast modes, and verify height damage, status strip,
   leftbar, open popover Y, AppKit cached height, and status-bar thickness
   (`NSStatusBar -thickness` now returns 22 vs host 22).
5. Keep theme values in data; do not reintroduce per-theme hardcoding in
   renderers when closing the remaining visual gaps.
