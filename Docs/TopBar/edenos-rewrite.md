# EdenOS Rewrite Plan

This is the implementation-facing summary. It assumes the reference behaviour
in the other files, not Apple private APIs. Read with:
- `Docs/design/themes.md` (theme ownership; Modern vs Classic)
- `Docs/design/graphics-stack.md` (compositor, IOSurface, Mach ports)
- `Docs/research/desktop-ergonomics-uninstall-firewall-menubar-subpixel-architecture.md` §5
  (known current status-item defects and wire additions)

## 1. Current EdenOS map

| Concern | Where it lives today | Note |
|---|---|---|
| Menu bar backdrop | `CoreServices/SkyLightServer/CARenderServerCore.c` (`draw_menubar_bgra`), `SLBackdropBlur.c/.h` | SkyLight CPU/GPU backdrop, `SL_BACKDROP_MATERIAL_MENU`; bar height from `ca_scaled_menubar_h` |
| Bar chrome / theme | `SLChromeRender.c`, `Resources/HarmonyTheme/{modern,classic}.json`, `PrivateFrameworks/CoreUI/HarmonyTheme.c` | Modern uses `materials.menu` (blur 5, saturation 1.2, opacity .8/.9, `#F6F6F6`/`#2D2D2D` tints); Classic has no blur. Modern separator is transparent and selection uses white 35% / black 18% overlays. Modern `menuBarHeight` 30 (Golden Gate host confirmed 30 pt); Classic target 22 (set on `track/topbar-glass`; current main tree 24) |
| App menu titles and selection | `CoreServices/SystemUIServer/SystemUIServer.m` + `SUIAppMenuStore.c`; `g_mb_titles`, `sui_sync_menubar_titles_locked`, `sui_draw_menubar_text_pt` | SUI draws title text in overlay windows at level 26 over SkyLight's bar |
| Status items | `Frameworks/AppKit/NSStatusItem.m` + `CoreServices/SystemUIServer/SUIStatusStrip.m` via `StatusBarIPC.h` | Client sends `SUI_MSG_*` over Mach IPC; SUI lays out and draws status items; fixed `SUI_MAX_CLIENT_ITEMS` 16, title 48 |
| Status-item window | AppKit side has `NSStatusBarWindow`/`NSStatusBarButton` but button.window is nil in current tree (see the status-item gap note) | Must become real/proxy window per ABI |
| Geometry constants | `include/eden/HarmonyMetrics.h` (`HM_MENUBAR_HEIGHT_PT 30`, `HM_WIN_LEVEL_MAIN_MENU 24`, `HM_WIN_LEVEL_STATUS 25`, `HM_FONT_MENUBAR_PT 13`) | Theme-varying values belong in theme JSON; keep only invariant geometry here |
| Popovers | `CoreServices/SystemUIServer/Popups/SUIPopoverHost*` and `SUIAppearancePopover…` | Existing modern popover host; anchor to status items |

Known gaps in the current tree: fixed-width strip and dropped overflow;
title/visibility not synced; missing button/modifier fields; no owner
authentication; right-click only dismisses; popover without a positioning
window falls back to a fixed rect; menu-bar text and bar backdrop are drawn by
two processes with a hard-coded damage band. The rewrite should replace that
split rather than patch around it.

## 2. Target ownership in EdenOS

| Owner | Must own |
|---|---|
| **SkyLightServer** | The `Menubar` window at level 24, per-space/per-display `MenuBarState`, bar material/backdrop capture, layer composition, selection pill, reveal/alpha animation, opaque-shape/damage tracking, and Golden Gate's companion `underbelly` window/context (`underbelly.root`, `underbelly.backdrop`, `underbelly.mask`). Status-bar layout engine: item windows, buckets, clipping, ordering, clones, hit retargeting. No app semantics. |
| **AppKit (front app)** | `NSApplication.mainMenu` model; render the app strip (logo + titles + selection-independent styling) with CoreText into hidden windows/surfaces (four variants: active/inactive × light/dark); publish them by transaction; track menus and report selected-title bounds. |
| **SystemUIServer** (bar host) | Built-in status items and third-party item hosting; one system-owned layer-25 window per visible item; receive client content (IOSurface/Mach port or scene); forward click/right-click/drag events; host popovers anchored to real item frames. Absorb what Control Center does for status items; no need for Control Center/BentoBox in EdenOS. |
| **CoreUI / HarmonyTheme** | Material definitions in `Resources/HarmonyTheme/*.json` and compiled theme code only. Server loads them once per theme change; no per-frame lookups; no literals in C. |
| **WindowServer compositor** | Composite layer 24 + layer 25 windows + popovers with existing blur/material engine; keep the blur cache bounded and use GPU path when available; CPU fallback must match. |

**One owner per fact:** SkyLight owns geometry/timing and the bar surface; the
app owns its title strip pixels; SystemUIServer owns status-item content and
persistence; HarmonyTheme owns all visual tokens.

## 3. Suggested state and wire shape

Keep private wire structures fixed-width and versioned (both arches,
`_Static_assert` on size/offset). Names are EdenOS choices; map to whatever
`CGS`/`SLS`/`Sui` naming the tree uses, but the fields are the minimum macOS
needs:

```
EDMenuBarState {                 // per space + display, sent by AppKit
  uint32 spaceId, displayId, layoutGen;
  float reveal, revealDuration;   // server-driven
  uint32 activeWidLight, inactiveWidLight,
         activeWidDark,  inactiveWidDark;
  uint32 appleLogoWidth;          // split logo from text
  uint32 availableSpace;          // excludes notch/safe aperture
  float  selectedTitleBounds[4];  // active selection rect
  float  auxiliarySelectedBounds[4];
  uint32 breakOffsets[];          // title boundaries
  uint32 flags;                   // reduced transparency, high contrast,
                                  // full-screen bar, RTL, reveal interrupted
  float  tintColor[4];            // per-connection wallpaper/bezel tint
}
```

- Add surface ports rather than window IDs if the app can publish IOSurfaces
  directly through Mach ports; window-ID capture remains a fallback while the
  four hidden windows exist.
- Status-item host wire: register/update/remove by `item_id` with
  audit-token-derived identity, length, visibility, priority/insert order,
  preferred position, title, icon surface port, tooltip, enabled, flags
  (`neverClip`, `removalAllowed`, `applicationItem`), plus event callback with
  button/modifier/click-count fields. Server returns layout frames and
  `layout_gen`; the host updates its proxy windows on new generations.
- Every client message is validated for sender ownership and size; reject
  stale `layout_gen`; never trust a pid in the body (use the audit trailer).

## 4. Material slots to add to HarmonyTheme JSON

Add only what the server needs, theme-scoped, with fallbacks:
`bar.tintLight/Dark`, `bar.opacityLight/Dark`, `bar.blurRadius`,
`bar.saturation`, `bar.selectionTint`, `bar.edgeHighlight`,
`bar.opaqueTint`, `bar.shadowRadius/Offset/Opacity`, `bar.gap`, `bar.height`,
`bar.fontSize`, plus material behaviour flags for capture and blur. Keep
Classic's values complete without blur (`"backdropBlur": false`); Modern's
`materials.menu` is the starting point (currently blurRadius 5, saturation 1.2, Mica tints/opacities).
For Golden Gate, the bar surface also owns the companion `underbelly` window
(layer -2147483602, 1920×91 on the host display) and its reveal/light-text
state; model it as part of the server-owned bar surface, not an app window.

Resolve the height explicitly per theme: **Harmony Modern follows the latest
macOS (Golden Gate)**, confirmed at **30 pt** on the Golden Gate host.
**Harmony Classic** is a hybrid of Mavericks and later releases with a target
of 22 pt (Mavericks); the `track/topbar-glass` branch sets 22 pt, while the
current main tree still says 24 pt. Keep both in theme data, not
`HM_MENUBAR_HEIGHT_PT` literals.

## 5. Milestones and gates

| # | Deliverable | Gate (terminal-driven, per `AGENTS.md`) |
|---|---|---|
| 1 | **Server-owned bar** at level 24 with per-space state, material modes and capture/blur. SUI stops drawing bar background/titles. | Pixel checks for Modern transparent, Modern blur off, Classic solid, Reduce Transparency, Increase Contrast; theme switch; no stale bar after wallpaper/desktop change; idle CPU within limit |
| 2 | **App-owned strip surfaces**: AppKit renders the menu strip into hidden windows/surfaces (four variants), sends transaction; WindowServer composites logo/text, selection bounds. Remove SUI title rendering. | App activation switch (menu bar swaps in ≤ one transaction), light/dark, title change, menu tracking, selected pill bounds within 2 pt, kill front app, restart server |
| 3 | **Status item host**: system-owned layer-25 window per item, with valid client proxy window; length/visible/autosave; event forwarding (left/right/modifiers); buckets + clipping + ordering; remove 16-item cap. | Test app with `button.window != nil`, on-screen frame; 40+ items; visibility/length sync; right-click; popover anchor; kill client/host/restart; foreign update rejected; defaults compare with macOS |
| 4 | **Spaces, displays, full-screen reveal, notch/aperture, drag-reorder** and clones. | Full-screen auto-hide/reveal timing; space switch with clone; active display switch; reorder persistence; notch truncation; animation duration checks |

Cross-cutting gates (every milestone): both `arm64` and `amd64` builds;
`tools/fleet/verify-code.sh` and `verify-bin.sh`; compare against macOS with
the same checks; no per-frame table scans or IPC in draw/mouse paths; logs under
`arm64` after the last edit.

## 6. Decisions still open

1. **Host process name:** use `SystemUIServer` for both built-in and
   third-party items (simplest in EdenOS; Control Center's BentoBox is out of
   scope) or add a separate host. One owner is required.
2. **Height:** Modern tracks the latest macOS (Golden Gate, confirmed 30 pt).
   Classic is the hybrid design with a 22 pt Mavericks target (22 pt on
   `track/topbar-glass`, 24 pt in current main); keep both values in theme
   data.
3. **Capture source:** direct IOSurface publication from the app (cheaper, no
   hidden windows) vs window-ID capture (closer to macOS 26+'s four-window
   model). Either way, cache by generation and keep menu tracking in AppKit.
4. **Notch / multi-display:** design state fields now; enable after the single
   display path passes.
5. **Wallpaper tint:** decide whether `AppleReduceDesktopTinting` is honoured;
   macOS ships with it set to 1.
