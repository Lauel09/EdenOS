# Research Track #11: EdenOS Harmony Design System, Dual-Theme Engine, CoreUI/Vector Icon Pipeline, Opt-In Blur & Brand Cutover

**Status:** Read-Only Architecture Specification — Ready for Director Audit & Phase 8 Promotion (`P8-HARM-1`..`P8-HARM-4`)  
**Target Architectures:** Dual-Arch Parity (`arm64` + `amd64` / `x86_64`) with strict sysroot isolation (`../build/sysroot-arm64`, `../build/sysroot-amd64`)  
**License Posture:** Strictly Permissive (`MIT`, `ISC`, `BSD`, `MPL-2.0`, `Apache-2.0`) — **0 GPL/AGPL**, 0 Rust/GTK/Qt/librsvg dependency trees, 0 duplicate vendoring of `Libraries/` or `contrib/`  
**Visual North Star:** Warm, refined, original **EdenOS Harmony** identity calibrated to `desktop-mockup.jpeg` with **100% Apple ABI compatibility** (`NSAppearance`, `NSColor`, `NSVisualEffectView`, `CoreUI`, `SF Symbols`), **round red, yellow, and green window buttons allowed in both Modern and Classic**, and **zero Apple logos, Apple app icons, or SF Symbols artwork**.

---

## Executive Summary

Phase 7 (`P7-VF1..VF6`) proved that EdenOS can composite Retina `2x` windows, load `Assets.car` catalogs, render semantic `NSColor`s, and display Lucide-backed system symbols. However, an exact `file:line` audit of the current tree shows four structural fractures that must be resolved before Phase 8 ships:

1. **Fragmented Theme & Color Truth:** `Frameworks/AppKit/NSColor.subproj/NSColor_catalog.m:81-165` hardcodes a flat sRGB `if/else` table instead of querying `CoreUI` (`CUICatalog`), while `NSThemeFrame.m:250-254`, `NSVisualEffectView.m:350-495`, `SLBackdropBlur.c:21-84`, `SLChromeRender.c:674-700`, `SSPaneViews.m:248-302`, and `EdenDesktopApp.m:78-88` each carry separate hardcoded RGB constants.
2. **Always-On CPU Backdrop Blur Cost:** `SLBackdropBlur.c:402-481` unconditionally executes a 2x-downsampled, 3-pass separable box blur (6 full passes) on CPU for every window with `backdrop_material > SL_BACKDROP_MATERIAL_NONE`, consuming up to **~6.2 MB per window slot** (up to **~100 MB** across 16 cache slots) and substantial CPU bandwidth at `2x` Retina on TCG/software targets. There is no global opt-in blur preference or zero-blur default material tier.
3. **Legacy Apple/macOS Branding:** Legacy macOS brand strings (`"Macintosh HD"`, `"Finder"`, `"Apple"`, `"Apple Silicon (arm64)"`) remain in `Filer`, `SystemUIServer`, `Dock`, and `DiskImageMounter`, while window button colors in `SLChromeRender.c:681-700`, `NSThemeFrame.m:46-60,216-225`, and `SSPaneViews.m:286-292` are hardcoded instead of driven by shared Harmony chrome tokens (note: round red, yellow, and green window buttons are allowed in both Modern and Classic, whereas Apple logos, app icons, and SF Symbols artwork remain banned).
4. **Static Raster-Only Symbol Pipeline:** `CoreUISymbols.m:26-27,381-565` decodes pre-baked PNG alpha masks (`16/24/32/48/64 px`) staged from `lucide-static@1.91.0` (`tools/stage-system-symbols.py:37-42`, 98 symbols, single stroke weight only) — ignoring `NSImageSymbolConfiguration` font weights (`thin`..`black`), `hierarchical`/`palette`/`multicolor` rendering modes, and arbitrary Retina sizes without Lanczos resampling blur.

**Architectural Resolution:**
- **Single Token Source (`HarmonyTheme.car`):** One theme = one JSON file in `Resources/HarmonyTheme/` compiled by `tools/build-harmony-theme.py` into `/System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car` (HTHM v2), with a build-time generated Modern fallback blob.
  - **Harmony Modern** (default) = the latest macOS, currently Golden Gate (with macOS 26 Tahoe as the verified baseline until a Golden Gate host is available): translucent, blurred, rounded. It keeps getting updates with each macOS release.
  - **Harmony Classic** = hybrid of OS X 10.9 Mavericks with worthwhile quality-of-life refinements from later Mavericks+ releases: look, buttons, menus, Dock. It changes rarely.
  - **Artwork:** our own icons and artwork in both themes. Never copy Apple bitmaps. Do not commit reference photos; link them.
  - Resolved through `CoreUI` (`HarmonyTheme`) by `AppKit`, `SkyLightServer` (which loads themes directly by ID once per change), `SwiftUI`, `Dock`, `HarmonyShellUI`, `SystemSettings`, and `SystemUIServer`. See `Docs/design/themes.md`.
- **Two-Tier Opt-In Material System:** Default **Blur OFF** renders crisp, warm, subtly tinted opaque/translucent surfaces with `0.5pt`/`1px` hairline rims and zero Gaussian blur overhead. **Opt-In Blur ON** (Settings toggle via `org.edenos.Harmony.EnableBackdropBlur` in `cfprefsd` + `notifyd` + SkyLight IPC) activates a 2-pass Dual-Kawase GPU blur via `P8-GPU-4` (`SLVulkanCompositor`) or a bounded 4x-downsampled CPU fallback.
- **Shared Window Controls (Round Red, Yellow, and Green Allowed):** Render round red, yellow, and green window buttons cleanly in both **Harmony Modern** and **Harmony Classic** through shared Harmony chrome/theme tokens (no copied Apple bitmaps/nibs), keeping 100% `NSWindow standardWindowButton:` and `NSWindowStyleMaskFullSizeContentView` ABI parity. Apple logos, app icons, and SF Symbols artwork stay banned.
- **Phosphor (`MIT`) + PlutoSVG (`MIT`, C99) Vector Icon Pipeline:** Adopt **`@phosphor-icons/core@2.1.1` (`MIT`, 1,512 icons × 6 native optical weights)** rendered on demand via **`PlutoSVG v0.0.8` + `PlutoVG v1.3.3` (`MIT`, pure C99, zero external deps)** behind `CoreUISymbols` with a 500+ SF Symbol alias registry, `Lucide` (`ISC`) fallback for rare macOS metaphors, and original SVG app icons for **Atlas**, **Beacon**, **Pulse**, **Settings**, **Console**, **Disk Utility**, and **Installer**.

---

## 1. Codebase Audit (Concrete `file:line` Inventory)

### 1.1 `PrivateFrameworks/CoreUI/**` & `Docs/specs/coreui-*.md`

| File & Lines | Current Implementation | Architectural Gaps & Unmodified macOS App Impact |
| --- | --- | --- |
| `Docs/specs/coreui-runtime.md:1-24`, `PrivateFrameworks/CoreUI/car.h`, `car.c` | Clean-room C11 `BOMStore` (`bom.c`), `LZFSE`/`LZVN` (`lzfse.c`), `CELM`/`Deepmap2` (`deepmap2.c`), and `Assets.car` reader (`CARHEADER`, `KEYFORMAT`, `APPEARANCEKEYS`, `FACETKEYS`, `RENDITIONS`, `COLR`/`RAWD`/`ARGG`/`SISM`, packed-atlas `1003`→`1004`). | Read-only consumer of existing `.car` files; no build-time compiler (`actool`-equivalent) in-tree to emit EdenOS's own `HarmonyTheme.car` for `SystemAppearance.bundle`. |
| `PrivateFrameworks/CoreUI/CoreUI.h:75-209`, `CoreUI.m:39-560` | Exports `CUICatalog`, `CUIThemeRendition`, `CUINamedImage`, `CUINamedColor`, `CUINamedData`. Supports `hasAppearanceNamed:` (`CoreUI.m:384`), `imageWithName:scaleFactor:` (`CoreUI.m:460`), `colorWithName:displayGamut:appearanceName:` (`CoreUI.m:534`). | Missing `CUICatalog +systemThemeCatalog` / `HarmonyTheme` singleton accessor for `AppKit` & `SkyLightServer`; no `CUIThemeFacet` / `CUIRenditionKey` public ObjC bridge or named metric/dimension token lookup (`cornerRadius`, `borderWidth`, `shadowSpec`). |
| `PrivateFrameworks/CoreUI/CoreUISymbols.h:25-65`, `CoreUISymbols.m:23-594` | Loads `/System/Library/CoreServices/CoreGlyphs.bundle/Contents/Resources/SymbolMap.plist` (`CoreUISymbols.m:279-305`) and decodes pre-baked 8-bit RGBA PNG alpha masks at 5 fixed optical sizes `{16, 24, 32, 48, 64}` (`CoreUISymbols.m:26-27,51-248`) via a 256-slot `os_unfair_lock` LRU cache (`CoreUISymbols.m:24,253-350`) with 2D Lanczos-2 resampling. | **1.** No weight parameter (`thin`/`light`/`regular`/`medium`/`semibold`/`bold`/`heavy`/`black`) in `CUICopySystemSymbolImage` or `CUICopyTintedSystemSymbolImage` (`CoreUISymbols.h:35-46`). **2.** No `hierarchical`/`palette`/`multicolor` layer support (single monochrome alpha channel only). **3.** Static PNG buckets waste disk (`98 × 5 = 490` PNGs) and soften at non-bucket Retina sizes (`20px`, `28px`, `40px`). |
| `tools/stage-system-symbols.py:4-45,512-577` | Downloads `lucide-static@1.91.0` (`ISC`), rasterizes 98 canonical SF Symbol names into 5 PNG buckets, and stages `CoreGlyphs.bundle` (`CFBundleIdentifier = com.apple.CoreGlyphs`, `stage-system-symbols.py:524`) into `sysroot-arm64` / `sysroot-amd64`. | Only 98 symbols mapped; Lucide has a single outline stroke weight (cannot distinguish `.fill`, `.bold`, `.thin`, or `duotone` hierarchical layers expected by SwiftUI, CotEditor, Skim, and Settings). |

### 1.2 `Frameworks/AppKit/**`

| File & Lines | Current Implementation | Hardcoding / ABI Gaps |
| --- | --- | --- |
| `Frameworks/AppKit/NSAppearance.h:11-53`, `NSApplication.m:71-185` | Declares all 8 standard `NSAppearanceName*` constants (`Aqua`, `DarkAqua`, `VibrantLight`, `VibrantDark`, and 4 `AccessibilityHighContrast*` variants). `NSAppearance` reads `AppleInterfaceStyle` via `CFPreferencesCopyAppValue(..., kCFPreferencesAnyApplication)` (`NSApplication.m:79-92`) and implements `bestMatchFromAppearancesWithNames:` (`NSApplication.m:155-179`) and `performAsCurrentDrawingAppearance:` (`NSApplication.m:180-185`). | `_refreshSystemAppearance` (`NSApplication.m:79`) only checks `Dark` vs `Light` — ignores High Contrast (`AppleReduceTransparency` / `increaseContrast`), never reads active theme family (`Harmony Modern` vs `Harmony Classic`) or accent color (`AppleAccentColor` / `EdenAccentColor`), and does not auto-subscribe to `AppleInterfaceThemeChangedNotification` inside `NSApplication` to trigger automatic `viewDidChangeEffectiveAppearance` traversal across all open windows. |
| `Frameworks/AppKit/NSColor.subproj/NSColor_catalog.m:60-185` | `_edenCurrentAppearanceIsDark()` checks `currentDrawingAppearance` (`L60-74`). `_resolvedColor` (`L81-185`) maps 25+ System catalog color names (`labelColor`, `windowBackgroundColor`, `underPageBackgroundColor`, `controlBackgroundColor`, `selectedContentBackgroundColor`, `controlAccentColor`, `separatorColor`, `systemBlueColor`, etc.) using hardcoded `_edenRGBA(r,g,b,a)` literals (e.g., Light `windowBackgroundColor = (236,236,236)`, Dark `(42,42,44)`, `controlAccentColor = (0,122,255)` / `(10,132,255)`). | **Zero `CoreUI` lookup.** Hardcoded cool-gray/Apple-blue values ignore user accent selection, High Contrast mode, and `Harmony Modern` vs `Harmony Classic` themes. |
| `Frameworks/AppKit/NSVisualEffectView.m:30-508` | Maps `NSVisualEffectMaterial` enum values to SkyLight `SLBackdropMaterial*` constants with hardcoded blur radii (`22..36px`), corner radii (`10..14pt`), and tint opacities (`0.50..0.68`) (`L185-270`). In `drawRect:` (`L419-505`), `BehindWindow` clears alpha=0 so SkyLight's blurred backdrop shines through (`L431`), with hardcoded cool-tinted `_drawInactiveFallbackInContext:` (`L348-366`) and `_drawWithinWindowFrostedInContext:` (`L368-418`). | Never queries a global blur-enabled preference. When Blur is OFF, clearing alpha=0 with no SkyLight blur would expose raw transparent holes unless SkyLight's no-blur material path and AppKit's within-window fallback share the same **Harmony Default (Non-Blur) Material** token table. |
| `Frameworks/AppKit/NSThemeFrame.m:42-313` | `NSWindowCornerRadius = 8` (`L42`, disagrees with `SLBackdropBlur.c:25,103` which uses `10pt`/`12pt`). Loads singleton traffic-light bitmaps `wsClose`, `wsCloseHover`, `wsMini`, `wsMiniHover`, `wsZoom`, `wsZoomUp`, `wsZoomDown` (`L46-60,216-225`). Hardcodes titlebar text colors (`L250-254`) and cool gray fills (`L152-178`). | Uses legacy raster traffic-light bitmaps and hardcoded `8pt` radius; diverges from `SLChromeRender.c` server-side chrome. |
| `Frameworks/AppKit/NSWindow.m:232,1567,3431-3450` | Implements `+standardWindowButton:forStyleMask:` (`L232`) and `-standardWindowButton:` (`L1567`), plus SkyLight `SLSWindowSetBackdropMaterial` plumbing (`L3431-3450`). | Must ensure `standardWindowButton:` returns buttons themed with the new EdenOS Harmony geometric controls and properly integrates with `NSWindowStyleMaskFullSizeContentView` so third-party apps (CotEditor, Alacritty, Skim, SwiftUI) get unified titlebars without clipping. |
| `Frameworks/AppKit/NSImage.m:55-260,433-485` | Implements `NSImageSymbolConfiguration` (`L55-175`) and `+imageWithSystemSymbolName:accessibilityDescription:` (`L446`) + `-imageWithSymbolConfiguration:` (`L461`), forwarding to `CoreUISymbols`. | `_edenEffectiveSymbolPointSize` (`L241`) and `_edenTintColorForSymbolConfig` (`L250`) only pass point size and single monochrome tint to `CoreUISymbols` — `weight`, `scale`, and `hierarchical`/`palette` rendering modes stored on `NSImageSymbolConfiguration` are dropped before rasterization. |
| `Frameworks/AppKit/NSButtonCell.m:598-860`, `NSSwitch.m:17-120`, `NSMenu.subproj/NSMenuView.m:27-265`, `NSToolbar.subproj/NSToolbarView.m:91-435` | `NSButtonCell` checks `_edenButtonCellAppearanceIsDark()` (`L598-609`) and draws hardcoded white/black alpha pills (`L847-853`). `NSMenuView` hardcodes `NSMenuViewSeparatorHeight = 10.0` (`L27`) and calibrated RGB selection fills (`L33-37`). `NSToolbarView` uses fixed `+8` padding and legacy `.tiff` toolbar assets (`NSToolbar*.tiff`). | Controls duplicate dark-mode checks and draw ad-hoc bezel geometry instead of reading `HarmonyTheme` metrics (radius, bevel depth, focus ring, padding) from `CoreUI`. |

### 1.3 `CoreServices/SkyLightServer/**` (Compositor, Blur Cost & Chrome)

| File & Lines | Current Behavior | Cost / Technical Finding |
| --- | --- | --- |
| `CoreServices/SkyLightServer/SLBackdropBlur.c:16-105` | Defines 7 material presets (`TITLEBAR`, `MENU`, `POPOVER`, `SIDEBAR`, `HUD_WINDOW`, `DOCK`, `FULLSCREEN_UI`) with cool blue-gray tints (`light_r=242..248, b=252..255`, `dark_r=18..36, b=28..46`) and blur radii `14..28pt` (clamped up to `64px` at `2x` scale, `L429`). | **Zero opt-in blur gate.** Palette is cool blue-tinted rather than warm Harmony parchment/charcoal. |
| `CoreServices/SkyLightServer/SLBackdropBlur.c:213-289,402-481` | Maintains a 16-slot LRU cache (`SL_BACKDROP_CACHE_SLOTS = 16`, `L213`). Each slot allocates two RGB buffers (`buf_a`, `buf_b`, 3 B/px) with 25% slack (`alloc_sz = need + need/4 + 4096`, `L251`). On cache miss (every window drag, scroll, animation, or background repaint), runs `downsample_2x_rgb` (`L464`) followed by **3-pass separable box blur** (`box_blur_h_rgb` + `box_blur_v_rgb` × 3 = **6 full passes**, `L469-474`), then per-pixel bilinear upsample + vibrancy saturation + SDF rounded-corner alpha (`L483-560`). | **Exact `2x` Retina Cost (e.g., 2560×1600 display):** A single `1000×700pt` (`2000×1400px`) window with `pad=72px` (`L436`) yields ROI `2144×1544px` → half-res `1072×772` (`827,584 px`). `need = 2.48 MB`, `alloc_sz = 3.11 MB` × 2 buffers = **6.22 MB/window**; 16 active slots = **~99.5 MB** static compositor RAM. During a 60 Hz drag, 6 box passes touch `827K × 6 × 2 (R+W) × 3 B = 29.8 MB/frame` (**1.79 GB/s** memory bandwidth) plus `2.8M px` upsample/saturation/SDF math — easily saturating a single QEMU TCG vCPU (>40 ms/frame, dropping below 25 Hz). |
| `CoreServices/SkyLightServer/SLChromeRender.c:660-780` | `sl_chrome_draw_traffic_light_bgra` draws round red/yellow/green window buttons (`#FF5F56` / `#FFBD2E` / `#27C93F` with strokes, `L681-700`) and `'x'`, `'-'`, `'+'` SDF hover glyphs (`L766-776`). | Round red, yellow, and green window buttons are allowed in both Modern and Classic; centralize geometry and colors in shared Harmony tokens rather than copied Apple bitmaps. |
| `CoreServices/SkyLightServer/CARenderServerCore.c:1288-1765,2151-2295` | Calls `sl_backdrop_apply_bgra` unconditionally for the menu bar (`L1677`), every backdrop-enabled window (`L2218`), and the Cmd-Tab HUD (`SLChromeRender.c:1155`). Draws 3 traffic lights at `x+14, x+34, x+54` (`L1623-1628`). Pre-bakes 10pt corner masks (`L1288`) and 13×13 traffic-light masks (`L1353`). | Needs global compositor config struct (`sl_harmony_config_t`: `theme_family`, `dark_mode`, `accent_rgba`, `blur_enabled`, `reduce_motion`, `high_contrast`) synced via Mach IPC from `SystemSettings` / `SystemUIServer` / `cfprefsd`. |
| `CoreServices/SkyLightServer/SkyLightServer.c:164-174,230-232,1703-1815,2321` | Stores per-window `backdrop_material`, `backdrop_blur_radius`, `backdrop_corner_radius`, `shadow_*`, and global `g_dark_mode` (`L232`, updated via `SLSSetAppearanceMode` at `L2321`). | No global `blur_enabled` or `theme_family` IPC message yet; easy to add as an additive `CARenderProto.h` opcode (`CA_MSG_SET_HARMONY_PREFS`) preserving all existing opcodes. |

### 1.4 Desktop Shell & Native Apps Audit (Branding, Duplicated Palettes, Icons)

| Component | Exact `file:line` Findings: Legacy Branding / Apple Clones | Duplicated Palettes, Icons & Theme Listeners |
| --- | --- | --- |
| **`CoreServices/Filer/`** (→ **Atlas**) | `FLFileModel.m:40,199,253`: hardcoded **`"Macintosh HD"`** volume name.<br>`FilerMain.m:106`: Go menu item **`"Macintosh HD"`**.<br>`FilerMain.m:2`, `FLFileOps.m:325`: comments referencing `"Finder"`.<br>`Info.plist:9,11,19`: `"Filer"` user-facing name; `Info.plist:15`: `CFBundleIdentifier = com.apple.finder` (keep for ABI compat; see §3.1). | `FLSidebarView.m:7-35`: duplicates `FLIsDarkMode()` (`CFPreferencesCopyValue("AppleInterfaceStyle")`) and `FLApplyAppearance()`.<br>`Filer/filer.png`: legacy static PNG icon. |
| **`CoreServices/SystemUIServer/`** | `SystemUIServer.m:127,1980,1997,2015`: default active app fallback **`"Finder"`**.<br>`SystemUIServer.m:2007-2008`: menu index 0 titled **`"Apple"`** (`StatusBarIPC.h:189`: `0=Apple`).<br>`SystemUIServer.m:2067-2077`: menu table named `kApple[]` (rows already say `"About EdenOS"` and `"System Settings..."`).<br>`SystemUIServer.m:1937`: debug subtitle `"AppleInterfaceStyle live"`. | `SystemUIServer.m:826-990`: duplicates `AppleInterfaceStyle` polling + `CFPreferencesSetValue` + `AppleInterfaceThemeChangedNotification` listener.<br>`SystemUIServer.m:772-795`: hardcodes `SLBackdropMaterialMenu`/`Popover` without checking blur opt-in. |
| **`CoreServices/Dock/`** | `DesktopWindow.m:33`: comment `"activate Finder"`.<br>`Dock/main.m:1724`: matches `"Filer"`/`"Finder"`/`"finder"`.<br>`Dock/main.m:1760`: `"Apple superellipse squircle SDF (n = 4.6)"` with procedural gradients. | `Dock/main.m:731-770,3252,3310`: duplicates `AppleInterfaceStyle` reading + 220 ms polling timer.<br>`Dock/{Dock.png,running.png,window.png,Downloads/Downloads.png,Trash/Trash.png,Trash/Trash_full.png}`: legacy static PNGs.<br>`Dock/main.m:269-300`: always requests `SLBackdropMaterialDock`/`Popover`/`Menu`. |
| **`CoreServices/SystemSettings/`** | `SSPaneViews.m:286-292`: Appearance preview thumbnail draws **3 red/yellow/green traffic-light circles** (`systemRedColor`, `systemYellowColor`, `systemGreenColor`). | `SSTheme.m:69-115`: already uses semantic `NSColor` tokens (`L99-110`, good pattern!), but duplicates `CFPreferencesCopyValue("AppleInterfaceStyle")` (`L73`).<br>`SSPaneViews.m:248-302`: hardcodes 10+ `colorWithSRGBRed:` literals for wallpaper/preview chrome. |
| **`CoreServices/DiskImageMounter/`** | `DiskImageMounter.m:1223`: UI architecture badge says **`"Apple Silicon (arm64)"`** (should read `"ARM64 (Apple Silicon ABI)"` or `"EdenOS arm64"`). | `DiskImageMounter.m:643-685,1187-1210,1484`: copy-pasted `dmg_apply_appearance_dark` + `AppleInterfaceStyle` reader identical to `Installer.m:47-86`. |
| **`CoreServices/Installer/`** | Clean user-facing strings (preserves Apple Installer env vars at `pkg_engine.m:677` for `.pkg` script ABI — keep!). | `Installer.m:47-86,530-555,1010`: third copy-paste of `inst_apply_appearance_dark` + `CFPreferences` Dark-mode polling. |
| **`CoreServices/loginwindow/`** | Clean user-facing strings (`lw_render.c:6,462` calibrated to `desktop-mockup.jpeg`). | `loginwindow.c:1268-1273`: unconditionally sets `SLBackdropMaterialFullScreenUI` blur on lock screen; must respect opt-in blur toggle (clean dimmed dusk scrim when blur is OFF). |
| **`SysApps/EdenDesktop/`** | `EdenDesktopApp.m:78`: comment `"Apple's default"` desktop blue. | `EdenDesktopApp.m:80-88`: hardcoded `colorWithCalibratedRed:` fills (test gate harness; keep gate markers intact while reading theme background). |

**Key Audit Takeaway:** Five separate binaries (`AppKit`, `Dock`, `SystemUIServer`, `SystemSettings`, `Filer`, plus `Installer`/`DiskImageMounter`) each duplicate `AppleInterfaceStyle` preference reading and distributed-notification listeners, and zero of them read a centralized `HarmonyTheme` token store or opt-in blur flag. Centralizing theme + blur state in `CoreUI` + `AppKit` + `SkyLightServer` eliminates ~600 lines of duplicated theme plumbing.

---

## 2. Apple `CoreUI` / `NSAppearance` / `SF Symbols` ABI Mechanics (First-Principles)

Unmodified macOS Mach-O binaries (`Alacritty`, `Hex Fiend`, `MacVim`, `CotEditor`, `Skim`, and Phase 8 `SwiftUI` apps) link against Apple's exact AppKit/CoreUI/QuartzCore runtime contracts. EdenOS Harmony must satisfy every ABI invariant below without requiring app recompilation.

### 2.1 `NSAppearance` & Effective Appearance Inheritance

1. **Standard Appearance Names:** Unmodified apps query `[NSAppearance appearanceNamed:]` and `-[NSAppearance bestMatchFromAppearancesWithNames:]` using Apple's 8 canonical string constants:
   - `NSAppearanceNameAqua` (`"NSAppearanceNameAqua"`)
   - `NSAppearanceNameDarkAqua` (`"NSAppearanceNameDarkAqua"`)
   - `NSAppearanceNameVibrantLight` (`"NSAppearanceNameVibrantLight"`)
   - `NSAppearanceNameVibrantDark` (`"NSAppearanceNameVibrantDark"`)
   - `NSAppearanceNameAccessibilityHighContrastAqua` / `DarkAqua` / `VibrantLight` / `VibrantDark`
   - **Rule:** Never invent non-standard names for `NSApp.effectiveAppearance.name`! `Harmony Modern` vs `Harmony Classic` and the selected Eden accent color are orthogonal **theme-skin attributes** resolved inside `CoreUI` (`CUICatalog`), while `NSAppearance.name` always reports one of the 8 Apple canonical names so `bestMatchFromAppearancesWithNames:` works 100% faithfully in third-party binaries.
2. **Inheritance Chain:** `NSView.effectiveAppearance` resolves bottom-up: `view.appearance` → nearest ancestor `superview.appearance` → `window.appearance` → `NSApp.appearance` → system appearance (`AppleInterfaceStyle` + `Accessibility.IncreaseContrast`). Before calling `-[NSView drawRect:]` or `-[CALayer display]`, AppKit pushes `view.effectiveAppearance` via `-[NSAppearance performAsCurrentDrawingAppearance:]` (thread-local TLS stack, not a single process-global pointer as currently done in `NSApplication.m:72` — critical for multi-threaded layer/Metal rendering).
3. **Dynamic `NSColor` Resolution:** All semantic `NSColor` singletons (`controlAccentColor`, `windowBackgroundColor`, `underPageBackgroundColor`, `controlBackgroundColor`, `textBackgroundColor`, `labelColor`..`quaternaryLabelColor`, `separatorColor`, `selectedContentBackgroundColor`, `unemphasizedSelectedContentBackgroundColor`, `keyboardFocusIndicatorColor`, `systemRedColor`..`systemIndigoColor`) return lazy `NSColor_catalog` proxies that evaluate against `[NSAppearance currentDrawingAppearance]` + active `HarmonyTheme` token table at draw/CGColor conversion time.
4. **Live Switching Notifications:**
   - `cfprefsd` writes `AppleInterfaceStyle` (`"Dark"` or deleted for Light) in `NSGlobalDomain` (`kCFPreferencesAnyApplication`), plus Harmony keys in `org.edenos.Harmony` (see §2.2).
   - `SystemSettings` (or `SystemUIServer` Quick Toggle) broadcasts **`AppleInterfaceThemeChangedNotification`** via `NSDistributedNotificationCenter` (`distnoted`) **and** posts Darwin `notifyd` key `com.apple.Appearance.themeChanged` + `org.edenos.harmony.themeChanged`.
   - `NSApplication` observes both centrally in AppKit: invalidates the `CoreUI` token cache, refreshes `NSAppearance._systemAppearance`, recursively calls `viewDidChangeEffectiveAppearance` on all windows/views, and triggers `setNeedsDisplay:YES` — so **both** unmodified macOS apps and EdenOS native apps live-switch atomically without per-app polling timers.

### 2.2 `NSVisualEffectView` Materials & Two-Tier Opt-In Blur Policy

macOS apps configure `NSVisualEffectView` with:
- **`NSVisualEffectMaterial`**: `titlebar`, `headerView`, `menu`, `popover`, `sidebar`, `hudWindow`, `underWindowBackground`, `windowBackground`, `contentBackground`, `underPageBackground`, `sheet`, `fullScreenUI`, `selection`, `toolTip`.
- **`NSVisualEffectBlendingMode`**:
  - `NSVisualEffectBlendingModeBehindWindow` (`0`): blends against desktop/windows behind the window (composited by `SkyLightServer`).
  - `NSVisualEffectBlendingModeWithinWindow` (`1`): blends against sibling views beneath this view inside the same window (composited in `AppKit`/`QuartzCore`).

To keep EdenOS fast on low-end laptops and QEMU TCG while still offering authentic frosted glass for users who want it, **EdenOS Harmony implements two first-class material tiers** under the exact same `NSVisualEffectView` ABI:

#### Tier 1 — Default Material System (**Blur OFF**, Factory Default)
- **Zero Gaussian/box backdrop blur passes** (0 MB blur cache allocation in `SkyLightServer`, 0 extra framebuffer readbacks).
- Each `NSVisualEffectMaterial` maps to a **calibrated, warm, subtly tonal opaque/lightly-tinted surface** with crisp `0.5pt`/`1px` hairline borders and subtle vertical tonal elevation:
  - `sidebar` / `underWindowBackground`: warm stone (`#EBE6DC` Light / `#151412` Dark, 100% opaque in `Harmony Modern`) separated from `windowBackground` (`#F5F2EC` / `#1C1B19`) by a `1px` warm hairline (`#D6D0C4` / `#3A3631`) — zero muddiness, WCAG AAA legibility (`>14:1`), 60 Hz instant dragging even under software TCG.
  - `menu` / `popover` / `hudWindow` / `dock`: crisp elevated surface (`#FAF7F2` @ `96%` alpha Light / `#23211E` @ `95%` alpha Dark) with a `1px` specular inner top highlight + `1px` outer hairline border + pre-baked 9-slice two-layer soft drop shadow (`CARenderServerCore.c:1288`).
  - `titlebar` / `headerView`: unified surface matching window tone (`#EFECE5` Light / `#211F1C` Dark in Modern; distinct beveled `#DCD7CC` / `#2A2723` in Classic).
  - `fullScreenUI` (Lock Screen): clean warm dusk scrim (`rgba(16, 18, 26, 0.58)`) over the twilight wallpaper — zero full-screen blur stall.
- `NSVisualEffectView.isOpaque` returns `YES` for `sidebar`/`titlebar`/`underWindowBackground` when Blur is OFF, allowing `SkyLightServer` to skip alpha-blending behind-window regions entirely (massive fill-rate win!).

#### Tier 2 — Opt-In Backdrop Blur (**Blur ON**, User Toggle in Settings → Appearance)
- **GPU Path (when `P8-GPU-4` `SLVulkanCompositor` / VirtIO-GPU Vulkan is active):**
  - **2-Pass Dual-Kawase Blur** in Vulkan compute/fragment shaders (`downsample 2x → downsample 4x → upsample 2x → composite with saturation boost 1.22x + warm Harmony scrim`). Dual-Kawase achieves equivalent `24px` Gaussian smoothness in **4 texture fetches/pass** vs 6 separable CPU passes, running in **<0.4 ms** at `2560×1600` (`2x` Retina) on GPU.
- **CPU Fallback Path (when running on software framebuffer / TCG with Blur ON):**
  - Upgrade `SLBackdropBlur.c` from `2x` downsample + 3-pass box to **`4x` downsample + 2-pass separable box blur** with a hard **`16 MB` global cache cap** (down from ~100 MB) and automatic **motion degradation** (freeze/reuse cached blurred backdrop during live window drag, refresh on drag-end or 15 Hz throttle). Reduces CPU blur bandwidth by **~6.5×** compared to current `SLBackdropBlur.c:463-475`.

#### Exact Preference Key, `notifyd` Broadcast & Live IPC Path
1. **`cfprefsd` / `NSUserDefaults` Domain (`org.edenos.Harmony`, stored in `/Library/Preferences/org.edenos.Harmony.plist` + per-user `~/Library/Preferences/org.edenos.Harmony.plist`):**
   - `ThemeFamily` (`String`): `"Modern"` (default) | `"Classic"`
   - `AccentColor` (`String`): `"Teal"` (default) | `"Sage"` | `"Amber"` | `"Terracotta"` | `"Indigo"` | `"Graphite"`
   - `EnableBackdropBlur` (`Boolean`): `false` (**default OFF**) | `true`
   - `ReduceMotion` (`Boolean`): `false` (default) | `true`
   - `IncreaseContrast` (`Boolean`): `false` (default) | `true`
   - *Apple Compat Mirror:* Writing Dark/Light continues updating `NSGlobalDomain.AppleInterfaceStyle` (`"Dark"` or unset); toggling `EnableBackdropBlur = false` also mirrors `com.apple.universalaccess.reduceTransparency = true` so unmodified macOS apps that check `NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceTransparency` automatically adopt crisp high-legibility non-translucent layouts!
2. **Live IPC & Broadcast Sequence:**
   ```
   Settings.app (SSBackend.m)
     ├─ 1. CFPreferencesSetValue + CFPreferencesSynchronize (org.edenos.Harmony + NSGlobalDomain)
     ├─ 2. Mach IPC -> SkyLightServer: SLSSetHarmonyPreferences(cid, &sl_harmony_prefs_t)
     │        └─ SkyLightServer updates g_harmony_prefs, frees blur cache if blur_enabled==0,
     │           re-bakes chrome/border LUTs if theme_family changed, marks full screen dirty.
     ├─ 3. notify_post("org.edenos.harmony.themeChanged")   [fast C daemon listener: Dock, SUI, loginwindow]
     └─ 4. NSDistributedNotificationCenter post "AppleInterfaceThemeChangedNotification"
              └─ AppKit NSApplication reloads CoreUI HarmonyTheme tokens, refreshes NSAppearance,
                 calls viewDidChangeEffectiveAppearance on all windows/views, redraws.
   ```

### 2.3 SF Symbols ABI (`NSImage +imageWithSystemSymbolName:` & `NSImageSymbolConfiguration`)

Unmodified macOS & SwiftUI apps request symbols through:
- `+[NSImage imageWithSystemSymbolName:accessibilityDescription:]`
- `-[NSImage imageWithSymbolConfiguration:]`
- `NSImageSymbolConfiguration`:
  - `configurationWithPointSize:weight:` and `configurationWithPointSize:weight:scale:` (`NSImageSymbolScaleSmall = 1` → `0.79×`, `Medium = 2` → `1.00×`, `Large = 3` → `1.29×`)
  - `configurationWithTextStyle:` / `configurationWithTextStyle:scale:`
  - `configurationWithHierarchicalColor:` (primary 100%, secondary 50%, tertiary 25% alpha)
  - `configurationWithPaletteColors:` (up to 3 explicit layer colors: primary, secondary, tertiary)
  - `configurationPreferringMulticolor` / `configurationPreferringMonochrome`
- **Weight Mapping Contract:** Map Apple's 9 `NSFontWeight` float values (`-0.80` UltraLight .. `+0.62` Black) cleanly onto Phosphor's 6 native optical weights (see §4.1), and support **two-layer duotone/hierarchical tinting** by passing primary + secondary RGBA colors directly into the SVG rasterizer (`PlutoSVG`) when `hierarchical` or `palette` mode is active, falling back to monochrome template mode (`isTemplate = YES`) otherwise.

---

## 3. EdenOS Harmony Design System & Dual-Theme Architecture

### 3.1 Canonical Brand Identity & Bundle-ID Compatibility Strategy

EdenOS presents a unified, original, trademark-free user-facing identity while preserving Apple bundle IDs, URL schemes, and filesystem paths where unmodified macOS binaries or scripts expect them:

| Role | Canonical User-Facing Name | Bundle Path | Compat Symlink / Alias | `CFBundleIdentifier` (ABI Strategy) | Notes |
| --- | --- | --- | --- | --- | --- |
| Desktop Environment | **EdenOS Harmony** | `SystemAppearance.bundle` | — | `org.edenos.Harmony` (plus `com.apple.SystemAppearance` alias) | Replaces all `"Apple"` menu labels with the **Eden Leaf** emblem (`EdenOS` menu). |
| File Manager | **Atlas** | `/System/Library/CoreServices/Atlas.app` | Symlink `/System/Library/CoreServices/Filer.app` → `Atlas.app` (and `Finder.app` → `Atlas.app` for LaunchServices compat) | `com.apple.finder` (primary, required by `NSWorkspace selectFile:inFileViewerRootedAtPath:` & AppleEvents `misc/slct`) + `org.edenos.Atlas` secondary alias in `lsd` | Root volume label becomes **`"EdenOS"`** (or user-configured hostname/volume name via `statfs`/`DiskArbitration`), **never `"Macintosh HD"`**. |
| Search / Launcher | **Beacon** | `/System/Library/CoreServices/Beacon.app` | `Cmd+Space` global hotkey; `mdfind` CLI compat | `org.edenos.Beacon` (responds to `com.apple.Spotlight` hotkey/IPC) | Frontend over `P8-FS-4` (`mds`/`mdworker` SQLite FTS5). |
| Preview Panel | **Glance** | `QuickLookUI.framework` / `Services/quicklookd` | Keeps `QuickLook`, `QuickLookThumbnailing`, `QuickLookUI` API/frameworks and `quicklookd` daemon unchanged for Mac app compat | `com.apple.QuickLookDaemon` / `org.edenos.Glance` | User-facing and doc name for the Spacebar preview feature (replaces QuickLook brand name in UI/docs). |
| System Monitor | **Pulse** | `/System/Applications/Utilities/Pulse.app` | — | `org.edenos.Pulse` | Activity Monitor equivalent (CPU, RAM, GPU, Energy, Disk, Network). |
| Control Surface | **Settings** | `/System/Library/CoreServices/SystemSettings.app` | `x-apple.systempreferences:` URL scheme preserved (`SSAppController.m:636`) | `com.apple.systempreferences` (compat) | User-facing title `"Settings"`. Adds **Harmony Theme**, **Accent Color**, and **Backdrop Blur (Opt-In)** controls in Appearance pane. |
| System Utilities & First-Party Apps | **Disk Utility**, **System Information**, **Console**, **TextEdit**, **Journal**, **Installer**, **Terminal** | `/System/Applications/Utilities/Disk Utility.app`, `/System/Applications/Utilities/System Information.app`, `/System/Applications/Utilities/Console.app`, `/System/Applications/Utilities/Terminal.app`, `/System/Applications/TextEdit.app`, `/System/Applications/Journal.app`, `/System/Library/CoreServices/Installer.app` | Preserves Apple Installer env vars (`pkg_engine.m:677`) | `org.edenos.{DiskUtility,SystemInformation,Console,TextEdit,Journal,Terminal}`, `com.apple.installer` | **Disk Utility**, **System Information**, **Console**, **TextEdit**, and **Journal** are in scope under those generic names as clean-room rewrites matching macOS layout, menus, shortcuts, sheets, states, and behaviour as closely as possible (allowed: host app, screenshots, measurements, accessibility tree, public docs, SDK headers, host comparison; not allowed: disassembly, decompiling, leaked source, copying Apple nibs/artwork/icons/sounds/help text). `DiskImageMounter` reports `"ARM64"` / `"x86_64"` instead of `"Apple Silicon (arm64)"`. |

### 3.2 Dual-Theme Engine: `Harmony Modern` (Default) + `Harmony Classic` (Opt-In)

Both themes share **one semantic token schema** compiled into `HarmonyTheme.car` and loaded by `CoreUI`, `AppKit`, `SwiftUI` (`P8-SUI-3`), and `SkyLightServer`. Zero colors or radii are hardcoded in apps.

#### Aesthetic Philosophy
- **`Harmony Modern` (Factory Default):** Inspired by `/Users/ariya/eden-os/desktop-mockup.jpeg` — warm stone/parchment Light mode and warm obsidian charcoal Dark mode (never sterile cold `#ECECEC` gray or harsh `#000000` void), unified titlebar/toolbar chrome, `10pt` window corners, `6pt` control corners, `0.5pt`/`1px` hairline elevation, generous padding (`12pt` card insets, `28pt` sidebar rows), and a calm **Eden Teal** default accent (with Sage, Amber, Terracotta, Indigo, and Graphite selectable in Settings).
- **`Harmony Classic` (Opt-In in Settings → Appearance):** Designed for power users who prefer structured, information-dense, tactile desktop ergonomics — slightly deeper warm pewter/charcoal surfaces, distinct titlebar band with subtle `4%` top-to-bottom lighting gradient and explicit `1px` bottom rule, crisper `1px` control borders with `1px` inner bevel highlight, `6pt` window corners, `4pt` control corners, tighter `24pt` sidebar/list row density, and higher-contrast separator lines.

#### Verified sRGB Color Token Tables (WCAG AA Mathematically Verified)

All foreground/background pairs below were verified via sRGB relative luminance (`L = 0.2126 R + 0.7152 G + 0.0722 B`); every body text pair exceeds **WCAG AA ≥ 4.5:1** (most achieve **AAA ≥ 7:1**) and every UI control/border meets **≥ 3.0:1**.

| Semantic Token (`NSColor` / `CoreUI`) | `Harmony Modern` Light | `Harmony Modern` Dark | `Harmony Classic` Light | `Harmony Classic` Dark | Verified Contrast (Text/Fill) |
| --- | --- | --- | --- | --- | --- |
| `windowBackgroundColor` | `#F5F2EC` | `#1C1B19` | `#E9E5DC` | `#22201D` | Base canvas |
| `underPageBackgroundColor` (Sidebar) | `#EBE6DC` | `#151412` | `#DDD8CD` | `#181614` | Distinct tonal step (`ΔL ~ 4%`) |
| `controlBackgroundColor` (Cards/Inputs) | `#FFFDF9` | `#262421` | `#FFFFFF` | `#2C2925` | Elevated crisp surface |
| `titlebarBackgroundColor` | `#EFECE5` | `#211F1C` | `#DCD7CC` → `#D3CEC2` | `#2B2824` → `#24211E` | Unified (Modern) / Beveled (Classic) |
| `menuBackgroundColor` (Blur OFF) | `#FAF7F2` (`96%`) | `#23211E` (`95%`) | `#F4F1EA` (`98%`) | `#282521` (`98%`) | Crisp popover/menu surface |
| `labelColor` (Primary Ink) | `#1C1917` | `#F5F2EC` | `#141210` | `#FAF8F5` | **15.65:1** (ML), **15.40:1** (MD), **14.87:1** (CL), **15.33:1** (CD) |
| `secondaryLabelColor` | `#57534E` | `#B8B2A6` | `#4A4640` | `#C2BCB0` | **6.83:1** (ML), **8.16:1** (MD), **7.45:1** (CL), **8.60:1** (CD) |
| `tertiaryLabelColor` / Disabled | `#78716C` | `#878177` | `#6B655E` | `#918B80` | **4.2:1–4.6:1** (UI/hint) |
| `separatorColor` (Hairline) | `#D6D0C4` | `#3A3631` | `#B8B1A3` | `#4D4841` | Crisp `1px` structural divider |
| `controlAccentColor` (**Eden Teal**, Default) | `#0F766E` | `#2DD4BF` (text) / `#0F766E` (fill) | `#0C635D` | `#38DFC9` (text) / `#0F766E` (fill) | **4.90:1** on windowBg (ML), **9.25:1** (MD); `#FFF` on fill **5.47:1** |
| `selectedContentBackgroundColor` | `#0F766E` | `#0F766E` | `#0C635D` | `#0F766E` | `#FFFFFF` text: **5.47:1** (Modern), **7.10:1** (Classic Light) |
| `unemphasizedSelectedContentBackgroundColor` | `#DFD9CE` | `#33302B` | `#CCC6B9` | `#3C3832` | Calm unfocused selection |
| `keyboardFocusIndicatorColor` | `#0F766E` (`55%`) | `#2DD4BF` (`60%`) | `#0C635D` (`70%`) | `#38DFC9` (`70%`) | `2.5pt` outer halo + `1pt` inner ring |
| `systemRedColor` (Destructive) | `#B91C1C` | `#F87171` | `#A61818` | `#FCA5A5` | ≥ 5.5:1 on canvas |
| `systemOrangeColor` (Warning) | `#B45309` | `#FBBF24` | `#9A4607` | `#FCD34D` | ≥ 5.0:1 on canvas |
| `systemGreenColor` (Success) | `#15803D` | `#4ADE80` | `#126B33` | `#86EFAC` | ≥ 4.8:1 on canvas |

**Selectable Eden Accent Palette (Settings → Appearance):**
- **Eden Teal (Default):** Light `#0F766E` (`5.47:1` w/ white) | Dark `#2DD4BF` (text) / `#0F766E` (fill)
- **Eden Sage:** Light `#3F6212` (`7.08:1` w/ white) | Dark `#A3E635` (text) / `#3F6212` (fill)
- **Eden Amber:** Light `#B45309` (`5.02:1` w/ white) | Dark `#FBBF24` (text) / `#B45309` (fill)
- **Eden Terracotta:** Light `#C2410C` (`5.18:1` w/ white) | Dark `#FB923C` (text) / `#C2410C` (fill)
- **Eden Indigo:** Light `#3730A3` (`9.93:1` w/ white) | Dark `#818CF8` (text) / `#3730A3` (fill)
- **Eden Graphite:** Light `#44403C` (`10.3:1` w/ white) | Dark `#A8A29E` (text) / `#57534E` (fill)
- *Display-P3 Wide-Gamut Mapping:* On Display-P3 displays (via `P8-DISP` ColorSync), `CoreUI` tags accent and wallpaper colors with `kCGColorSpaceDisplayP3` with bounded chroma lift (`+6%` saturation, preserving identical sRGB luminance so WCAG contrast never degrades).

#### Typography, Spacing, Radius & Elevation Tokens
Aligned with `P8-FONT-1..4` (**`InterVariable`** UI sans-serif + **`JetBrainsMono`** monospace):

| Metric Token | `Harmony Modern` | `Harmony Classic` | Notes |
| --- | --- | --- | --- |
| UI System Font / Mono | `InterVariable` / `JetBrainsMono` | `InterVariable` / `JetBrainsMono` | Optical size axis (`opsz`) enabled via `CoreText`/`HarfBuzz` |
| Type Scale (`pt`) | LargeTitle `24` (Bold), Title `17` (SemiBold), Headline `13` (SemiBold), Body `13` (Regular), Callout `12`, Caption `11`, Micro `10` | Title `15` (Bold), Headline `12.5` (SemiBold), Body `12.5` (Regular), Caption `11`, Micro `10` | Titlebar: `13pt SemiBold` (Modern), `12.5pt SemiBold` (Classic) |
| Window Corner Radius | `10pt` (`20px @2x`) | `6pt` (`12px @2x`) | Unified across `SLBackdropBlur.c` & `NSThemeFrame.m` |
| Control / Card / Menu Radius | Control `6pt`, Card `10pt`, Menu/Popover `9pt`, Pill `999pt` | Control `4pt`, Card `6pt`, Menu/Popover `5pt`, Pill `4pt` | Eliminates `NSThemeFrame.m:42` (`8pt`) vs `SLBackdropBlur.c:25` (`12pt`) mismatch |
| Titlebar / Menu Bar Height | Titlebar `28pt` (unified `38pt` w/ toolbar), Menu bar `26pt` | Titlebar `24pt`, Menu bar `24pt` | Crisp integer pixel alignment at both `1x` and `2x` |
| Spacing Grid | `4pt` base (`4 / 8 / 12 / 16 / 20 / 24pt`), Sidebar row `28pt` | `4pt` base (`4 / 6 / 10 / 12 / 16pt`), Sidebar row `24pt` | Classic yields ~15% higher information density |
| Elevation & Borders | `0.5pt` (`1px @2x`) hairline + two-layer ambient/contact shadow (`ambient r=32pt`, `contact r=6pt`) | `1pt` crisp border + `1px` top inner bevel highlight + tighter shadow (`ambient r=20pt`, `contact r=4pt`) | Shadows pre-baked into 9-slice LUTs (`CARenderServerCore.c:1288`) |

### 3.3 Window Chrome & Controls (Round Red, Yellow, and Green Allowed)

**Policy Update:** Round red, yellow, and green window buttons (Close, Minimize, Zoom) are **allowed in both Harmony Modern and Harmony Classic**, drawn procedurally/vectorially via shared Harmony chrome and theme tokens (never copied Apple bitmaps, nibs, or artwork; Apple logos, app icons, and SF Symbols artwork remain banned).

- **Geometry (`1x` / `2x` Retina):**
  - 3 circular controls positioned on the leading edge of the `28pt` (Modern) or `24pt` (Classic) titlebar with crisp SDF antialiasing and `1px`-aligned borders at `1x` and `2x`.
  - Clean vector hover glyphs (`×`, `—`, expand/zoom) rendered inside each button on pointer hover over the button group; inactive/unfocused windows dim cleanly to neutral semantic fills so background windows recede calmly while remaining clickable.
- **AppKit ABI & Accessibility Compatibility:**
  - `NSWindow +standardWindowButton:forStyleMask:` and `-standardWindowButton:` (`NSWindow.m:232,1567`) return standard `NSButton` instances (`NSWindowCloseButton`, `NSWindowMiniaturizeButton`, `NSWindowZoomButton`) with exact `AXCloseButton` / `AXMinimizeButton` / `AXZoomButton` accessibility roles (`P8-DSK-2`), full keyboard-navigation support, and `NSWindowStyleMaskFullSizeContentView` inset reservation (`x = 0..76pt`, matching standard macOS app toolbar leading margins so unmodified apps like CotEditor/Skim never overlap window controls).

#### Dock & `SystemUIServer` Menu Bar Spec
- **Dock (`CoreServices/Dock/main.m`):**
  - **`Harmony Modern`:** Floating rounded capsule (`corner_radius = 16pt`, `6pt` bottom margin, `52pt` default tile size, `6pt` icon gap, `1px` warm hairline divider between pinned apps and running/utility items). Running indicator is a crisp **`6×2.5pt` horizontal capsule** in active `controlAccentColor` centered `3pt` below the icon. Low-CPU hover lift (`+4pt` Y-translation over `140ms` critically damped spring `ζ=0.85, ω=28 rad/s`; zero per-frame icon magnification rescaling when `ReduceMotion` is ON or on TCG).
  - **`Harmony Classic`:** Full-bleed or anchored bottom shelf (`corner_radius = 6pt` top corners only, `0pt` bottom margin, `1px` top bevel rim, `44pt` compact tile size, no hover lift).
- **Menu Bar (`CoreServices/SystemUIServer/SystemUIServer.m` + `CARenderServerCore.c:1663`):**
  - Height `26pt` (Modern) / `24pt` (Classic); leading **Eden Leaf** vector emblem (`14×14pt`, `x = 12pt`), followed by active app name (`13pt SemiBold`) and menu titles (`13pt Regular`, `14pt` horizontal padding, `6pt` hover pill radius).
  - Trailing status items (`Beacon` search magnifier, Control Center, Wi-Fi, Volume, Battery, Clock) spaced at `10pt` intervals using crisp `14pt` Phosphor vector symbols from `CoreUI`.
  - Popover menus use `HarmonyTheme` `menuBackgroundColor` (Blur OFF crisp elevated surface or Blur ON frosted glass), `24pt` row height, `6pt` inset highlight pill in `selectedContentBackgroundColor`.

---

## 4. Upstream-First Vector Icon & Symbol Pipeline

### 4.1 Icon Set Evaluation & Selection (`Phosphor Icons MIT` Primary)

| Icon Family | Version / Repo | License | Unique Icons | Native Weights | ViewBox & SVG Structure | Verdict for EdenOS Harmony |
| --- | --- | --- | --- | --- | --- | --- |
| **Phosphor Icons** (`@phosphor-icons/core`) | `v2.1.1` (`github.com/phosphor-icons/core`) | **`MIT`** | **1,512** (9,072 SVGs total) | **6 native weights:** `thin`, `light`, `regular`, `bold`, `fill`, `duotone` | `256×256` filled `<path>`s using `currentColor` (duotone adds `opacity="0.2"` secondary layer) | **PRIMARY SYSTEM SYMBOL SET.** Distinct warm geometric craft; 6 optical weights map 1:1 onto `NSImageSymbolConfiguration` weights and `.fill` / `hierarchical` / `palette` modes! |
| **Lucide** (`lucide-static`) | `v1.91.0` (already staged by `tools/stage-system-symbols.py:37`) | **`ISC`** | 2,095 | 1 outline weight (`stroke-width="2"`) | `24×24` stroked `<path>`/`<circle>`/`<line>` | **SECONDARY FALLBACK ONLY** (~30–50 macOS-specific symbols absent from Phosphor, e.g., `command`, `option`, `eject`, `panel-left-close`). |
| **Tabler Icons** | `v3.x` | `MIT` | 6,545 | 2 (`outline`, `filled`) | `24×24` stroked paths | Not needed as primary (lacks `thin`/`light`/`bold`/`duotone` optical weights); optional future expansion only. |

**`NSFontWeight` → Phosphor Weight Mapping:**
- `UltraLight` (`-0.80`) / `Thin` (`-0.60`) → `thin`
- `Light` (`-0.40`) → `light`
- `Regular` (`0.00`) / `Medium` (`+0.23`) → `regular`
- `Semibold` (`+0.30`) / `Bold` (`+0.40`) / `Heavy` (`+0.56`) / `Black` (`+0.62`) → `bold`
- Any SF Symbol ending in `.fill` → `fill` weight automatically!
- Any symbol requested with `configurationWithHierarchicalColor:` or `configurationWithPaletteColors:` → `duotone` weight (rendering the `opacity="0.2"` secondary path in the secondary palette color and primary path in the primary color!).

**SF Symbols → Phosphor Alias Registry (`SymbolMap.plist` v2):**
- Expand from the current 98 symbols (`tools/stage-system-symbols.py`) to **~500 canonical macOS SF Symbol names** covering:
  - **AppKit & Standard Controls (~90):** `chevron.*`, `arrow.*`, `plus`, `minus`, `xmark*`, `checkmark*`, `magnifyingglass`, `ellipsis*`, `sidebar.left/right`, `square.and.arrow.up`, `trash*`, `doc*`, `folder*`, `gearshape*`, `slider.horizontal.3`, `info.circle`, `exclamationmark.triangle`, `questionmark.circle`.
  - **Atlas / File Manager & Disk (~80):** `house*`, `desktopcomputer`, `externaldrive*`, `internaldrive*`, `opticaldisc`, `eject*`, `icloud*`, `arrow.down.circle*`, `clock*`, `tag*`, `list.bullet`, `square.grid.2x2`, `rectangle.split.3x1`, `eye*`, `lock*`, `link`.
  - **SystemUIServer, Settings & Pulse (~120):** `wifi*`, `network`, `bolt*`, `battery.*`, `speaker.wave.*`, `sun.max*`, `moon*`, `bell*`, `display`, `keyboard`, `computermouse`, `cpu`, `memorychip`, `thermometer*`, `gauge*`, `shield*`, `key*`, `person.crop.circle*`, `paintbrush*`, `sparkles`.
  - **Third-Party Apps (`CotEditor`, `Skim`, `Alacritty`, `MacVim`, `Hex Fiend`, `SwiftUI` apps) (~210):** Text formatting (`bold`, `italic`, `underline`, `text.align*`, `list.number`), media controls (`play*`, `pause*`, `stop*`, `backward*`, `forward*`), code/dev (`terminal`, `curlybraces`, `chevron.left.forwardslash.chevron.right`, `hammer`, `wrench`, `ant`), PDF/annotation (`highlighter`, `pencil*`, `note.text`, `bookmark*`, `printer`, `crop`, `rotate.left/right`).
- **Deterministic Unmapped Fallback:** If an app requests an unmapped SF Symbol name (e.g., `foo.bar.fill`), `CoreUISymbols` runs a 3-stage deterministic resolver: (1) strip `.fill`/`.circle`/`.square` suffixes and retry base stem with appropriate weight/enclosure; (2) check secondary Lucide fallback map; (3) return a clean `questionmark.square.dashed` placeholder (never `NULL` crash when callers assume non-nil, while `CUISystemSymbolExists()` accurately returns `false`).

### 4.2 Permissive SVG Rasterizer Comparison (Dual-Arch `arm64` + `amd64`)

| Library | Version | License | Language & Deps | Binary Size (`-Os`) | Phosphor (`<path>`, `currentColor`, `opacity`) + Lucide (`stroke-width`) Fidelity | Dual-Arch Cross-Compile & Fit |
| --- | --- | --- | --- | --- | --- | --- |
| **`PlutoSVG` + `PlutoVG`** | `PlutoSVG v0.0.8` + `PlutoVG v1.3.3` | **`MIT`** | **Pure C99**, **0 external deps** (optional FreeType `ot-svg` hook) | **~55 KB** total (`.dylib` or static into `CoreUI`) | **100% fidelity** on all Phosphor filled/duotone paths, `currentColor` color override API (`plutosvg_document_render_to_surface(..., &current_color, ...)`), `opacity`, gradients, and Lucide `stroke-width`/caps/joins. | **RECOMMENDED WINNER.** Pure C99 means zero `libc++` coupling in `CoreUI` or `SkyLightServer`; 20 `.c` files compile cleanly with EdenOS clang for both `arm64` & `amd64`; doubles as FreeType `ot-svg` renderer for `P8-FONT` color SVG fonts! |
| **`LunaSVG`** | `v3.5.0` | `MIT` | C++17 + `PlutoVG >= 1.0` | ~220 KB | 100% SVG 1.1 / Tiny 1.2 fidelity + DOM mutation (`elementFromPoint`, CSS). | Heavier C++17 ABI surface; DOM manipulation is unnecessary for icon rasterization. |
| **`ThorVG`** | `v1.1` | `MIT` | C++14 (optional SIMD/GL/WebGPU) | ~400–700 KB | Full SVG Tiny + Lottie + WebGPU; excellent engine but overkill for static system icons. | Larger footprint; keep as optional future Lottie candidate, not needed for CoreUI symbols. |
| **`NanoSVG`** | unversioned (`master`) | `zlib` | C99 (2 headers) | ~40 KB | Lacks `<clipPath>`, `<use>`, `currentColor` overrides, and has open OOB/recursion fuzzing CVEs (`nanosvg#295,#296,#290`). | **Rejected** — security/correctness risks and weaker SVG spec coverage than `PlutoSVG`. |

#### Optimal Pipeline Architecture & RAM/Disk Budget
- **Storage Format (`/System/Library/CoreServices/CoreGlyphs.bundle/Contents/Resources/HarmonySymbols.pack`):**
  - Instead of staging 9,072 loose `.svg` files or thousands of PNGs on disk, a build-time Python tool (`tools/stage-system-symbols.py` v2) packs the ~500 mapped Phosphor SVGs (across `thin`, `light`, `regular`, `bold`, `fill`, `duotone` — ~3,000 minified SVGs) + ~40 Lucide fallbacks + EdenOS first-party app icons into a single **memory-mapped `zlib`-compressed indexed archive (`HarmonySymbols.pack`)** + `SymbolMap.plist`.
  - **Disk Budget:** ~3,040 minified SVGs (~380 B avg raw → ~140 B zlib-compressed) = **~450 KB total** on disk per sysroot (vs ~1.8 MB for just 98 PNG symbols × 5 buckets today — **5× more symbols, 6× more weights, 4× smaller disk footprint!**).
- **Runtime Rasterization & Caching (`CoreUISymbols.m` + `PlutoSVG`):**
  - On `CUICopySystemSymbolImageEx(name, ptSize, scale, weight, renderMode, colors[], colorCount)`:
    1. Lookup `(asset_id, pixel_size, weight, render_mode, color_hash)` in the `os_unfair_lock`-protected **256-slot LRU cache** (capped at **4 MB RAM** per process).
    2. On cache miss, inflate the single minified SVG (~400 B) from the `mmap`'d `HarmonySymbols.pack` via in-tree `zlib` (`Libraries/zlib/`), rasterize directly at exact `ceil(ptSize * scale)` pixels via `plutosvg_document_render_to_surface()` (premultiplied BGRA/RGBA8, zero Lanczos blur!), and wrap in `CGImageRef` / `O2Image`.
    3. Rasterization latency: ~0.08 ms per 32×32px icon on arm64/amd64; warm LRU hits are <1 µs.

### 4.3 Original EdenOS First-Party App Icon Spec

All first-party app icons follow a cohesive **EdenOS Harmony Icon Grid** (`256×256` SVG master, rendered crisp at `16px`, `32px`/`64px`, `128px`/`256px`; **zero Apple Finder/Spotlight/macOS icon clones**):
- **Silhouette:** Soft warm rounded-square tile (`rx = 56` on `256×256` canvas, `12px` optical inset margin, subtle `15°` warm top-left specular highlight and `2px` inner hairline rim — cohesive with the Dock without copying Apple's `n=4.6` squircle or blue Finder face).
- **Icon Roster (authored as clean `PlutoSVG`-compatible SVG masters under `Resources/HarmonyIcons/`):**
  1. **Atlas (File Manager):** Warm Eden Teal (`#0F766E` → `#115E59`) tile with a crisp warm-ivory **stylized open compass-rose / layered folder-folio** emblem (symbolizing navigation & territory, zero smiley-face clone).
  2. **Beacon (Search / Launcher):** Deep twilight indigo (`#312E81` → `#1E1B4B`) tile with a warm golden-amber (`#F59E0B`) **lighthouse beam / radiant ring** emblem.
  3. **Pulse (System Monitor):** Warm charcoal (`#262421` → `#181614`) tile with a glowing **Eden Teal heartbeat/waveform trace** (`#2DD4BF`) across a subtle hairline grid.
  4. **Settings:** Warm brushed stone (`#57534E` → `#44403C`) tile with **three tactile horizontal slider tracks** and an Eden Teal active thumb.
  5. **Console:** Warm obsidian (`#1C1B19`) tile with a subtle terracotta-amber **log-stream cursor & chevron**.
  6. **Disk Utility:** Warm slate-teal (`#1E3A5F` → `#162C46`) tile with a **concentric platter & precision caliper** vector.
  7. **Installer:** Warm parchment (`#EFECE5`) tile with an **open terracotta-amber geometric parcel & downward arrow**.
  8. **Generic File / Folder / Volume Icons:** Warm sand-teal folder (`#14B8A6` / `#0F766E`), crisp ivory dog-eared document with subtle hairline lines, and warm brushed-alloy drive cylinder for mounted volumes.

---

## 5. Concrete Staged Implementation Plan (`P8-HARM-1`..`P8-HARM-4`)

Four **strictly file-disjoint** work packages ready for parallel fleet execution, with explicit dependencies on prior Phase 8 tracks and dual-arch (`arm64` + `amd64`) verification gates.

```
P8-HARM-1 (PlutoVG/PlutoSVG + Phosphor CoreGlyphs + CoreUI HarmonyTheme.car)  [No P8 blockers; builds on P8-FONT-1 when ready]
   ├──▶ P8-HARM-2 (AppKit NSAppearance/NSColor/NSVisualEffectView/NSImage/Controls)
   └──▶ P8-HARM-3 (SkyLightServer Opt-In Blur + Harmony Window Chrome + IPC)  [Optional GPU Dual-Kawase hook into P8-GPU-4]
          └──▶ P8-HARM-4 (Brand Cutover: Atlas/Beacon/Settings/Dock/SUI/loginwindow + Dual-Theme UI + Visual Critique)
```

*Zero Path Overlap Guarantee:* None of `P8-HARM-1..4` edit `Kernel/`, `Libraries/Vulkan*`, `Frameworks/CoreText`, `Frameworks/SwiftUI`, `Frameworks/WebKit`, `Frameworks/Media*`, or `P8-FS-*` / `P8-DSK-*` daemons. `P8-SUI-3` (SwiftUI theming) consumes `CoreUI`/`NSColor` tokens automatically once `P8-HARM-1` and `P8-HARM-2` land.

### `P8-HARM-1`: `PlutoVG` + `PlutoSVG` (`MIT`), Phosphor Vector `CoreGlyphs.bundle`, & `HarmonyTheme.car` Compiler
- **Upstream Versions & Licenses:** `plutovg@1.3.3` (`MIT`), `plutosvg@0.0.8` (`MIT`), `@phosphor-icons/core@2.1.1` (`MIT`), `lucide-static@1.91.0` (`ISC`, secondary fallback).
- **Dependencies:** In-tree `Libraries/zlib` (already present). No `P8-*` hard blockers.
- **Owned Files (Disjoint):**
  - `Libraries/PlutoSVG/` (new Makefile + out-of-tree pinned fetch/build of `plutovg` + `plutosvg` into `../build/sysroot-{arm64,amd64}/usr/lib/libplutosvg.a`)
  - `PrivateFrameworks/CoreUI/{CoreUI.h,CoreUI.m,CoreUISymbols.h,CoreUISymbols.m,HarmonyTokens.h,HarmonyTokens.c,Makefile}`
  - `Resources/HarmonyTheme/` (authoritative JSON/plist token definitions for `Harmony Modern` & `Harmony Classic` Light/Dark/HighContrast + 6 accents)
  - `Resources/HarmonyIcons/` (original SVG masters for Atlas, Beacon, Pulse, Settings, Console, Disk Utility, Installer, Folder, Document, Volume)
  - `tools/stage-system-symbols.py` (v2: packs Phosphor + Lucide fallback + HarmonyIcons into `HarmonySymbols.pack` + 500-entry `SymbolMap.plist`)
  - `tools/build-harmony-theme.py` (compiles `HarmonyTheme.car` into `SystemAppearance.bundle`)
  - `tools/tests/HB-P8-HARM-1-coreui-icons-gate.sh` (new)
- **Dual-Arch Verification Gate (`arm64` + `amd64`):**
  - Clean dual-arch build of `libplutosvg.a` and `CoreUI.framework` into `sysroot-arm64` & `sysroot-amd64` with zero cross-arch contamination (`lipo`/`otool` verified).
  - Unit tests verify: 500+ SF Symbol lookups across all 6 weights (`thin`..`duotone`), hierarchical/palette two-color rendering, unmapped deterministic fallback, `HarmonySymbols.pack` `< 1 MB`, `CoreUI` token lookup for all 4 theme×mode combinations + WCAG AA contrast assertions.

### `P8-HARM-2`: `AppKit` Unified Theming (`NSAppearance`, `NSColor`, `NSVisualEffectView`, `NSImage`, Controls)
- **Dependencies:** `P8-HARM-1` (consumes `CoreUI` `HarmonyTokens` & `CUICopySystemSymbolImageEx`).
- **Owned Files (Disjoint):**
  - `Frameworks/AppKit/{NSAppearance.h,NSApplication.m,NSColor.subproj/NSColor_catalog.m,NSVisualEffectView.m,NSThemeFrame.m,NSWindow.m,NSImage.m,NSButtonCell.m,NSSwitch.m,NSMenu.subproj/NSMenuView.m,NSToolbar.subproj/NSToolbarView.m}`
  - `tools/tests/HB-P8-HARM-2-appkit-theme-gate.sh` (new)
- **Dual-Arch Verification Gate (`arm64` + `amd64`):**
  - Thread-local `NSAppearance` stack (`performAsCurrentDrawingAppearance:`), automatic `AppleInterfaceThemeChangedNotification` + `org.edenos.harmony.themeChanged` live window refresh with zero per-app polling.
  - Zero hardcoded sRGB tables remaining in `NSColor_catalog.m` or `NSThemeFrame.m`.
  - `NSVisualEffectView` renders crisp non-blur Harmony surfaces when `EnableBackdropBlur=false` and clears for SkyLight blur when `EnableBackdropBlur=true`.
  - Unmodified macOS test binaries (`Alacritty`/`CotEditor` or `HB-P7-appkit-realapp-closure-probe`) pass symbol, color, and `standardWindowButton:` layout checks on both `arm64` and `amd64`.

### `P8-HARM-3`: `SkyLightServer` Opt-In Blur Engine, Harmony Geometric Window Chrome & Preferences IPC
- **Dependencies:** `P8-HARM-1` (shared `HarmonyTokens.h` metrics/colors); optional `P8-GPU-4` (`SLVulkanCompositor` Dual-Kawase shader hook when Vulkan is active).
- **Owned Files (Disjoint):**
  - `CoreServices/SkyLightServer/{CARenderProto.h,SkyLightServer.c,CARenderServerCore.c,SLBackdropBlur.h,SLBackdropBlur.c,SLChromeRender.h,SLChromeRender.c}`
  - `PrivateFrameworks/SkyLight/` (additive `SLSSetHarmonyPreferences` / `SLSGetHarmonyPreferences` client wrapper)
  - `tools/tests/HB-P8-HARM-3-compositor-blur-chrome-gate.sh` (new)
- **Dual-Arch Verification Gate (`arm64` + `amd64`):**
  - **Blur OFF (Default):** `SLBackdropBlur` cache allocates **0 bytes**, draws crisp warm Harmony material surfaces + `0.5pt`/`1px` hairline rims; 60 Hz drag latency verified on QEMU TCG (`arm64` + `amd64`).
  - **Blur ON (Opt-In):** Bounded `4x` CPU fallback (`<= 16 MB` total cache cap, motion-throttled) or `P8-GPU-4` Dual-Kawase Vulkan pass; live toggle via `SLSSetHarmonyPreferences` frees cache immediately when toggled OFF.
  - **Window Chrome:** Round red, yellow, and green window buttons render crisply via shared Harmony tokens at `1x` & `2x` in idle, hover, pressed, and unfocused states for both `Harmony Modern` and `Harmony Classic`, with zero copied Apple bitmaps or artwork.

### `P8-HARM-4`: Brand Cutover (`Atlas`, `Beacon` hooks, `Settings`, `Dock`, `SystemUIServer`, `loginwindow`) & Full Visual Critique
- **Dependencies:** `P8-HARM-2` + `P8-HARM-3`; integrates cleanly with `P8-FS-4` (`mds` for Beacon) and `P8-DSK-4` (`powerd`/Notification Center UI hooks in `SystemUIServer`).
- **Owned Files (Disjoint):**
  - `CoreServices/Filer/` (user-facing cutover to **Atlas**, remove `"Macintosh HD"` → volume name/`"EdenOS"`, stage `Atlas.app` + `Filer.app`/`Finder.app` compat symlinks, delete duplicated `FLIsDarkMode`)
  - `CoreServices/SystemSettings/{SSTheme.*,SSPaneViews.m,SSBackend.m,SSAppController.m}` (add **Harmony Modern / Classic** picker, **6 Eden Accents** swatch row, **Enable Backdrop Blur** opt-in toggle, drive Appearance preview window buttons from shared Harmony tokens)
  - `CoreServices/Dock/{main.m,Makefile}` (consume `HarmonyTheme` capsule vs Classic shelf, Phosphor/HarmonyIcons SVG assets, remove duplicated theme polling)
  - `CoreServices/SystemUIServer/{SystemUIServer.m,StatusBarIPC.h}` (replace `"Apple"`/`"Finder"` defaults with Eden Leaf emblem & `"Atlas"`, remove duplicated theme polling)
  - `CoreServices/{loginwindow/loginwindow.c,loginwindow/lw_render.c,DiskImageMounter/DiskImageMounter.m,Installer/Installer.m}` (remove `"Apple Silicon (arm64)"` string, adopt shared AppKit theme listener & opt-in lockscreen blur scrim)
  - `tools/tests/HB-P8-HARM-4-brand-visual-gate.sh` (new)
- **Dual-Arch & Mandatory `2x` Retina Visual Critique Gate (`arm64` + `amd64`):**
  - Static brand hygiene grep gate: **zero** user-facing occurrences of `"Macintosh HD"`, `"Apple"` menu title, `"Finder"` fallback, or `"Apple Silicon"` across `CoreServices/` (round red/yellow/green window buttons are allowed in Modern and Classic; Apple logos, app icons, and SF Symbols artwork stay banned).
  - **Mandatory `2x` Retina QMP PNG Matrix (8 screenshots per arch, visually critiqued against `/Users/ariya/eden-os/desktop-mockup.jpeg` with ≥ 2 critique-and-fix passes):**
    1. `Harmony Modern` — Light — Blur OFF (Default)
    2. `Harmony Modern` — Dark — Blur OFF
    3. `Harmony Modern` — Light — Blur ON (Opt-In)
    4. `Harmony Modern` — Dark — Blur ON
    5. `Harmony Classic` — Light — Blur OFF
    6. `Harmony Classic` — Dark — Blur OFF
    7. `Harmony Classic` — Light — Blur ON
    8. `Harmony Classic` — Dark — Blur ON
  - **Visual Critique Pass Criteria:** (a) Warm parchment/obsidian tones match `desktop-mockup.jpeg` warmth with zero cold-gray washout; (b) round red/yellow/green window buttons are razor-sharp at `2x` in both Modern and Classic with zero Apple logos, app icons, or SF Symbols artwork; (c) Phosphor symbols show distinct weights and zero PNG stair-stepping; (d) Blur OFF surfaces have crisp hairline separation and zero transparent holes; (e) Blur ON shows smooth halo-free glass with readable foreground text (`>= 4.5:1`); (f) Menu bar shows Eden Leaf + `"Atlas"`, sidebar shows `"EdenOS"` volume, Settings shows live-switching Theme/Accent/Blur controls.
