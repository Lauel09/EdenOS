# Harmony Themes

Harmony themes are plug-in data files paired with small, stateless style modules. No UI code outside the theme loader, style registries, and legacy preference migration checks which theme is active.

## Definitions

- **Classic** = hybrid of OS X 10.9 Mavericks with worthwhile quality-of-life refinements from later Mavericks+ releases: look, buttons, menus, Dock. It changes rarely.
- **Modern** = the latest macOS, currently Golden Gate: translucent, blurred, rounded. It keeps getting updates with each macOS release.
- **Artwork** = our own icons and artwork in both themes. Never copy Apple bitmaps. Do not commit reference photos; link them.

## Architecture

- **Single source of truth:** Each theme is one JSON file in `Resources/HarmonyTheme/` (alongside `accents.json`), compiled by `tools/build-harmony-theme.py` into `HarmonyTheme.car` (HTHM v2). `include/eden/HarmonyMetrics.h` keeps only theme-invariant geometry.
- **Built-in fallback:** `build-harmony-theme.py --emit-fallback-header` generates `HarmonyThemeFallback.h` at build time from `modern.json` (never committed). A missing, corrupt, or wrong-version catalog, or a theme with missing values or an unknown style, logs one line and falls back to `modern`.
- **Server-side ownership:** Clients send only `theme_id` and options (`SLHarmonyPrefThemeId`) to `SkyLightServer`; the compositor loads materials and window colors directly from CoreUI once per change with no per-frame lookups or polling.

## How to Add a Theme

1. Create `Resources/HarmonyTheme/<id>.json` (`$schema_version: 2`, unique `id` and `name`).
2. Populate `options`, top-level `defaultBackdropBlur`, `styles`, `metrics`, `shadows`, and `appearances` (`Light`, `Dark`, `HighContrastLight`, `HighContrastDark`). Include `materials` (all 7 SkyLight material keys) only if `"backdropBlur"` is in `options`; themes without `"backdropBlur"` (such as Classic) omit `materials` and perform zero blur work.
3. Run `python3 tools/build-harmony-theme.py --arch both` to validate WCAG AA contrast, required keys, and known styles, and stage `HarmonyTheme.car`.
4. The new theme appears automatically in **Settings → Appearance** and the menu bar Appearance popover with no C/ObjC code changes.

## How to Add a Style

1. **Dock (`CoreServices/Dock/`):** Implement a stateless `dock_style_ops_t` (`DockStyle.h`: `layout_metrics`, `hit_shape`, `draw_background`, `draw_separator`, `draw_indicator`, `draw_badge`, `draw_tooltip`, `draw_reflection`) in `DockStyle<Name>.c` and register it in `DockStyleRegistry.c`.
2. **HarmonyShellUI (`CoreServices/HarmonyShellUI/`):** Implement a stateless `HSUIStyleOps` (`HSUIStyle.h`: `drawSurfaceChrome`, `drawSurfaceAccent`, `drawTextFieldAccent`, `drawButtonAccent`, `pillBadgeRadiusPt`) in `HSUIStyle<Name>.c` and register it in `HSUIStyleRegistry.c`.
3. **HarmonyLoginShell (`CoreServices/loginwindow/`):** Implement a stateless `HLSStyleOps` (`HLSStyle.h`: `computeLayout`, `bakeStatic`, `renderRegion`, `dirtyRectForInput`, `dirtyRectForPowerBar`) in `HLSStyle<Name>.c` and register it in `HLSStyleRegistry.c`.
4. Add the new style name to `KNOWN_STYLE_VALUES` in `tools/build-harmony-theme.py` and `hthm_is_known_style()` in `PrivateFrameworks/CoreUI/HarmonyTheme.c`, then reference it in a theme JSON file's `styles` map.

## How to Add an Option

1. Add the option key (e.g. `"reduceTransparency"`) to the `options` array in each theme JSON file that supports it.
2. In **Settings** (`CoreServices/SystemSettings/SSPaneViews.m`) and the Appearance popover (`CoreServices/SystemUIServer/Popups/SUIAppearancePopover.m`), gate the control on `CUIHarmonyThemeSupportsOptionForId(themeId, "<option>")` (via `[SSTheme activeThemeSupportsOption:]` in Settings).
3. Persist the preference under `org.edenos.Harmony`, push only the option flag over `SLSSetHarmonyPreferences`, and post `org.edenos.harmony.themeChanged`.
