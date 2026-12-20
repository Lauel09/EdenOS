<!-- SPDX-License-Identifier: MPL-2.0 -->
# macOS-Grade Font Rendering Architecture for EdenOS (`arm64` + `amd64`)

Status: Engineering research memo and normative implementation specification (Slot #6 Dedicated Research Track).
Scope: `Frameworks/Onyx2D/`, `Frameworks/CoreGraphics/`, `Frameworks/CoreText/`, `Frameworks/AppKit/`, `Libraries/HarfBuzz/` (proposed), `Libraries/ICU/`, and `SystemLibrary/Fonts/` (`/System/Library/Fonts/`).
Target architectures: Dual-arch `arm64` (`arm64-apple-macos`) and `amd64` (`x86_64-apple-macos`).
Clean-room provenance & primary evidence:
- EdenOS source audit (`Frameworks/AppKit/`, `Frameworks/CoreText/`, `Frameworks/CoreGraphics/`, `Frameworks/Onyx2D/`, `CoreServices/SkyLightServer/`, `PrivateFrameworks/CoreUI/`, `Libraries/ICU/`, `SystemLibrary/Fonts/`, `tools/stage-p7-fonts.py`).
- Sysroot binary & SFNT table audit (`../build/sysroot-arm64`, `../build/sysroot-amd64`, `/usr/lib/libicucore.A.dylib`, `/System/Library/Fonts/*`).
- Unmodified universal macOS app symbol import audit (`Alacritty.app` v0.17.0, `Hex Fiend.app` v2.18.1, `MacVim.app` r184).
- Host macOS empirical CoreText/CoreGraphics behavioral & metric probes (`SFNS.ttf`, `SFNSMono.ttf`, `Menlo.ttc`, `NewYork.ttf`).
- Upstream permissive references: FreeType 2.13.2–2.15.0 (`FTL`), HarfBuzz 14.4.x (`MIT`), ICU 78.3 (`Unicode-3.0`), Skia `SkMaskGamma` / `SkScalerContext_FreeType` (`BSD-3-Clause`), Inter v4.1 (`SIL OFL-1.1`), JetBrains Mono (`SIL OFL-1.1`), Source Serif 4 (`SIL OFL-1.1`), Liberation Fonts v2 (`SIL OFL-1.1`), DejaVu Fonts (`Bitstream Vera / Arev`), Noto Color Emoji `COLRv1` (`SIL OFL-1.1`).

---

## 1. Current EdenOS Font & Text Pipeline Audit (`file:line` Evidence)

### 1.1 Executive Smoking Gun: The Split-Brain AppKit `_FT` Hijack

EdenOS currently contains **two incompatible FreeType pipelines** in the same repository. Offscreen CLI test probes that link only `CoreGraphics` + `CoreText` execute a relatively modern `Onyx2D` path (`O2Font_freetype` + `O2Context_builtin`), whereas **every GUI process that links `AppKit.framework`** (`Dock`, `SystemUIServer`, `Filer`, `System Settings`, `Alacritty.app`, `Hex Fiend.app`, `MacVim.app`, `CotEditor.app`) is **silently hijacked at runtime by three 2008 Cocotron classes compiled into `AppKit.framework`** (`Frameworks/AppKit/Makefile:282–284`):

```text
[CLI C Probes: -framework CoreText -framework CoreGraphics (NO AppKit)]
  CTLineDraw / CGContextShowGlyphs*
    -> KTFont (Frameworks/CoreText/KTFont.m:23)
    -> O2Font_freetype (Frameworks/Onyx2D/O2Font_freetype.m:20)
    -> O2Context_builtin (Frameworks/Onyx2D/O2Context_builtin.m:932)
       [512-entry cache, 1/4-px subpixel phase, CTM scale, linear-light LUT, COLRv0/BGRA]

[ALL Real GUI Apps & Desktop Shell Daemons: -framework AppKit]
  NSStringDrawing / NSLayoutManager / CTLineDraw / Alacritty CGBitmapContextCreate
    |-- [HIJACK #1] +[KTFont(KTFont_FT) allocWithZone:] (Frameworks/AppKit/KTFont_FT.m:24-27)
    |     Redirects ALL [KTFont alloc] (including CTFontCreateUIFontForLanguage!) to KTFont_FT:
    |     - Returns nil for all CTFontUIFontType roles except types 2, 4, 6 (KTFont_FT.m:36-52)
    |     - Measures glyphs with FT_Load_Glyph(..., FT_LOAD_DEFAULT) at 1x 72 DPI (KTFont_FT.m:88-98)
    |     - Hardcodes *isNominalp = YES with zero kerning (KTFont_FT.m:113)
    |
    |-- [HIJACK #2] +[O2Font(FreeType) allocWithZone:] & O2FontCreateWithFontName_platform
    |     (Frameworks/AppKit/O2Font_FT.m:19-39)
    |     Redirects O2Font creation to O2Font_FT instead of O2Font_freetype:
    |     - Separate FT_Library with ZERO stem darkening (O2Font_FT.m:44-53)
    |     - Broken FcFontList PostScript name lookup falling back to NimbusSans (O2Font_FT.m:81-119)
    |     - Wrong capHeight = xHeight = _face->height (O2Font_FT.m:150-151)
    |     - Integer-hinted FT_LOAD_DEFAULT advance table (O2Font_FT.m:237-249)
    |     - Missing O2GlyphCacheInvalidateFace on dealloc -> dangling FT_Face pointer (O2Font_FT.m:164-168)
    |
    +-- [HIJACK #3] O2Context_builtin_FT (Frameworks/AppKit/O2Context_builtin_FT.m:7-192)
          Activated BOTH directly in -[NSWindow createCGContextIfNeeded] (NSWindow.m:556)
          AND globally for CGBitmapContextCreate via reverse iteration of possibleContextClasses
          (Frameworks/Onyx2D/O2Context.m:38, 110: while (--count >= 0)):
          - Completely ignores advances parameter ("// FIXME: use advances if not NULL", line 116)
          - Ignores 2x Retina CTM scale in FT_Set_Char_Size(face,0,pointSize*64,72,72) (line 148)
          - Enables full TrueType bytecode hinting (FT_LOAD_DEFAULT, line 156)
          - Truncates glyph origins to integer pixels and shifts advances by >> 6 (lines 164-166)
          - Zero glyph cache (re-rasterizes every glyph on every draw)
          - Naive gamma-incorrect sRGB coverage multiply (lines 40-51)
          - Zero COLR/sbix/BGRA color emoji support (treats bitmap->buffer as 1-channel gray, lines 82-84)
```

### 1.2 Stage-by-Stage `file:line` Pipeline Trace

#### A. `AppKit` Layer (`Frameworks/AppKit/`)
1. **`NSFont` (`Frameworks/AppKit/NSFont.m`)**:
   - **Wrong macOS UI font default point sizes**: `+systemFontSize` returns `12.0` (`NSFont.m:180–182`; real macOS is `13.0`), `+labelFontSize` returns `12.0` (`NSFont.m:188–190`; real macOS is `10.0`), and `+controlContentFontOfSize:`, `+labelFontOfSize:`, `+messageFontOfSize:`, `+paletteFontOfSize:`, and `+userFontOfSize:` replace `size == 0` with `10.0` (`NSFont.m:230–252, 308–310`), causing `+systemFontOfSize:0` (`NSFont.m:254–256`, which delegates to `+messageFontOfSize:`) to return a **10pt** font instead of macOS's standard **13pt** regular control font!
   - **Lossy UI font descriptor round-trip**: `+_uiFontOfType:size:fallbackName:` calls `CTFontCreateUIFontForLanguage(type, size, nil)` (`NSFont.m:209`), extracts `CTFontCopyFullName(ctFont)`, immediately releases `ctFont`, and calls `[NSFont fontWithName:name size:size]` (`NSFont.m:211–217`). Any optical size (`opsz`), variation axis dictionary, UI role (`_uiUsage`), or system tracking curve attached to `CTFontRef` is destroyed before `NSFont` is constructed.
   - **Static discrete weight bucketing**: `+systemFontOfSize:weight:` (`NSFont.m:258–285`) maps `CGFloat weight` into only 5 discrete static filenames (`Inter-Bold`, `Inter-SemiBold`, `Inter-Medium`, `Inter-Light`, or default `Inter-Regular`) rather than binding continuous `wght` coordinates on `InterVariable.ttf`.
   - **Context binding**: `-[NSFont setInContext:]` (`NSFont.m:704–719`) sets `CGContextSetFont(cgContext, _cgFont)` and `CGContextSetFontSize(cgContext, _pointSize)`, resetting `textMatrix` to `{1, 0, 0, -1, 0, 0}` on flipped `NSGraphicsContext`s (`NSFont.m:713–718`).
2. **`KTFont_FT` (`Frameworks/AppKit/KTFont_FT.m`)**:
   - Hijacks `+[KTFont allocWithZone:]` (`KTFont_FT.m:23–28`) across the entire process.
   - `-initWithUIFontType:size:language:` (`KTFont_FT.m:33–59`) handles only `kCTFontMenuTitleFontType` (14pt), `kCTFontMenuItemFontType` (12pt), and `kCTFontSystemFontType` (12pt), returning `nil` for `kCTFontControlContentFontType`, `kCTFontLabelFontType`, `kCTFontEmphasizedSystemFontType`, `kCTFontSmallSystemFontType`, `kCTFontMiniSystemFontType`, `kCTFontPushButtonFontType`, `kCTFontToolTipFontType`, and `kCTFontUserFixedPitchFontType` — forcing `NSFont.m:219` onto raw string fallbacks and breaking direct `CTFontCreateUIFontForLanguage` callers.
   - `-getGlyphs:forCharacters:length:` (`KTFont_FT.m:69–79`) loops 16-bit `unichar` values through `FT_Get_Char_Index(face, characters[i])`, splitting UTF-16 surrogate pairs (`U+10000..U+10FFFF`, all emoji and supplementary symbols) into two `.notdef` (`0`) glyphs.
   - `-getAdvancements:forGlyphs:count:` (`KTFont_FT.m:81–102`) and `-positionOfGlyph:precededByGlyph:isNominal:` (`KTFont_FT.m:110–123`) invoke `FT_Set_Char_Size(face, 0, _size * 64.0f, 72, 72)` and `FT_Load_Glyph(face, ..., FT_LOAD_DEFAULT)`, returning grid-fitted hinted advances at `1x` 72 DPI rather than linear unhinted advances, with zero pair kerning.
3. **`NSStringDrawing`, `NSStringDrawer`, `NSGlyphGenerator`, `NSLayoutManager`, and `NSTypesetter`**:
   - `-[NSString boundingRectWithSize:options:attributes:]` (`Frameworks/AppKit/NSStringDrawing.m:29–32`) and `-[NSAttributedString boundingRectWithSize:options:]` (`NSStringDrawing.m:50–53`) call `NSUnimplementedMethod()` and return `NSMakeRect(0,0,0,0)`, breaking modern AppKit label/auto-layout measurement.
   - `NSStringDrawer` (`Frameworks/AppKit/NSStringDrawer.m:23–78`) funnels every `-drawAtPoint:withAttributes:` and `-drawInRect:withAttributes:` through a per-thread `NSTextStorage` + `NSLayoutManager` + `NSTextContainer` triad instead of a lightweight CoreText `CTLineRef`/`CTFramesetterRef` fast path.
   - `NSGlyphGenerator` (`Frameworks/AppKit/NSGlyphGenerator.m:35–55`) maps UTF-16 `unichar` chunks 1-to-1 via `[font _getNSGlyphs:glyphChunk forCharacters:characterChunk length:chunkSize]` (`NSFont.m:789–805`). It performs **zero OpenType `GSUB` shaping** (no `liga`/`calt` ligatures, no Arabic contextual joining, no Indic reordering, no emoji ZWJ ligatures), **zero font fallback cascading** (characters missing in the primary `NSFont` stay `CGGlyph 0` = `.notdef`!), and **zero `GPOS` kerning or mark positioning**.
   - `NSLayoutManager` (`Frameworks/AppKit/NSTextView.subproj/NSLayoutManager.m:1312–1333, 1878, 1909`) accumulates unkerned widths from `[font positionOfGlyph:precededByGlyph:isNominal:]` and emits `CGContextShowGlyphsWithAdvances(context, cgGlyphs, advances, cgGlyphsLength)` (`NSLayoutManager.m:1332`), where `O2Context_builtin_FT` subsequently discards `advances` (`O2Context_builtin_FT.m:116`).
4. **`backingScaleFactor` & Display Scaling Propagation**:
   - `NSScreen` (`Frameworks/AppKit/NSScreen.m:35–56`) initializes `_backingScaleFactor` solely from `getenv("EDEN_BACKING_SCALE")` or `getenv("EDEN_HIDPI_SCALE")`, defaulting to `1.0` (`NSScreen.m:44`). `-[NSScreen _propertiesFromMode:colorSpace:displayID:]` (`NSScreen.m:71–75`) never derives HiDPI backing scale from `CGDisplayModeGetPixelWidth(mode) / CGDisplayModeGetWidth(mode)`.
   - `NSDisplay` (`Frameworks/AppKit/NSDisplay.m:717–731`) constructs `[NSScreen frame]` directly from `SLDisplayPixelsWide` / `SLDisplayPixelsHigh` without reconciling logical points vs. physical backing pixels.
   - `NSWindow` (`Frameworks/AppKit/NSWindow.m:521–557`) correctly allocates a physical `IOSurface` of `(ceil(_frame.size.width * scale), ceil(_frame.size.height * scale))`, and `-[NSView _lockFocusInContext:]` (`Frameworks/AppKit/NSView.m:1902–1907`) concatenates `CGAffineTransformMakeScale(scale, scale)` onto the `CGContext` CTM. However, `NSWindow.m:556` wraps that surface in `O2Context_builtin_FT`, which transforms the string start point by the `2x` CTM (`O2Context_builtin_FT.m:125–126`) **but rasterizes glyphs at `1x` point size** (`FT_Set_Char_Size(face, 0, gState->_pointSize * 64, 72.0, 72.0)` at `O2Context_builtin_FT.m:148`)! Meanwhile `-[NSWindow deviceDescription]` (`NSWindow.m:600–611`) hardcodes `NSDeviceResolution` to `(96.0, 96.0)` regardless of `backingScaleFactor`.

#### B. `CoreText` Layer (`Frameworks/CoreText/`)
1. **`CTFont` & `KTFont` (`CTFont.m`, `KTFont.m`)**:
   - **Broken Variable Font Plumbing**: `CTFontCreateWithFontDescriptorAndOptions` (`CTFont.m:497–498`) and `CTFontCreateCopyWithAttributes` (`CTFont.m:533–560`) apply `kCTFontVariationAttribute` by calling `[(KTFont *)font setVariation:variation]`. In `Frameworks/CoreText/KTFont.m:197–201`, `-setVariation:` **merely retains the `NSDictionary` ivar** and never calls `CGFontCreateCopyWithVariations(_font, ...)` (`CGFont.m:144–146` -> `O2Font_freetype.m:325–344` `FT_Set_Var_Design_Coordinates`). Consequently, `CTFont` metrics, glyph advances, and `CTFontDrawGlyphs` render every variable font frozen at its default axis coordinates (`wght=400, opsz=14`).
   - **Missing Optical Sizing (`opsz`) & Tracking (`trak`)**: `-[KTFont initWithUIFontType:size:language:]` (`KTFont.m:41–63`, when not hijacked by `KTFont_FT`) switches abruptly to `"Inter Display"` at `size >= 20.0` (`KTFont.m:50`) instead of binding `InterVariable.ttf` with continuous `opsz`, and applies **zero size-dependent UI tracking** (`trak`).
   - **Unbatched Per-Glyph Draw Loop**: `CTFontDrawGlyphs` (`CTFont.m:1182–1193`, heavily used by `Alacritty.app` and `MacVim.app`) loops `for (size_t i = 0; i < count; i++)` calling `CGContextSetTextPosition` + `CGContextShowGlyphs(context, &glyphs[i], 1)`, acquiring and releasing `gO2GlyphCacheLock` and re-converting fill colors once per glyph (`O2Context_builtin.m:995–1033`).
   - **Hardcoded 5-Font Global Cascade**: `CTFontCopyDefaultCascadeListForLanguages` (`CTFont.m:824–854`) ignores `languagePrefList` (`(void)languagePrefList;` at `:825`) and returns a static 5-entry list (`Inter-Regular`, `JetBrainsMono-Regular`, `LiberationSerif-Regular`, `DejaVuSans`, `EdenColorEmoji`). For monospaced terminal fonts (`JetBrainsMono`), falling back to proportional `DejaVuSans` for Braille (`U+2800..U+28FF`) breaks fixed-width cell alignment.
2. **`CTFontDescriptor` & `CTFontManager` (`CTFontDescriptor.m`, `CTFontManager.m`)**:
   - `CTFontManager.m:254–345` scans `/System/Library/Fonts` and `/Library/Fonts` by reading full font files into `CFDataRef` and parsing `name`/`OS/2`/`head`/`post` tables directly in Objective-C; `O2Font_freetype.m:623–780` maintains a *second*, independent directory scanner and PostScript alias table; and `O2Font_FT.m:55–102` maintains a *third* scanner via `fontconfig`!
   - **`fontconfig` Dead Weight & GPLv3 Build Tooling**: `Frameworks/CoreText/Makefile:25–89` builds `Frameworks/CoreText/fontconfig` (`libfontconfig.a`), stages 25 X11 `.conf` symlinks (`10-hinting-medium.conf`, `10-sub-pixel-bgr.conf`, `11-lcdfilter-default.conf` — none of which `CoreText` or `Onyx2D` reads!), and vendors `Frameworks/CoreText/gperf` (**GPLv3**, `Frameworks/CoreText/gperf/COPYING`). `CoreText.framework` itself imports zero `Fc*` symbols; only `AppKit`'s obsolete `O2Font_FT.m` calls `fontconfig`.
3. **`CTLine`, `CTFramesetter`, `CTTypesetter`, and `KTShaping` (`CTLine.m`, `CTTypesetter.m`, `KTShaping.m`)**:
   - **Hand-Rolled 2,215-LoC OpenType Parser (`Frameworks/CoreText/KTShaping.m`)**: Implements manual `GSUB`/`GPOS` table walking (`KTShaping.h:20–89`) and a hardcoded Arabic joining table (`CTLine.m:126–208`). It violates `UPSTREAM-FIRST`, lacks Universal Shaping Engine (USE) / Indic / Khmer / Myanmar / Thai / Hangul syllable state machines, lacks Apple AAT (`morx`/`kerx`/`trak`/`ankr`), ignores variable-font `ItemVariationStore` deltas in `GPOS`/`HVAR`, and drops `MultipleSubst` expansions in fixed buffers (`KTShaping.h:47–48`).
   - **Simplified BiDi & Single-Run Collapse**: `CTLine.m:985–1008` checks `_EdenStringIsRightToLeft(_string)` rather than running full Unicode UAX #9 `ubidi_*` (even though `Libraries/ICU` 78.3 is already linked into `/usr/lib/libicucore.A.dylib` with `_ubidi_open`, `_ubidi_setPara`, `_ubidi_countRuns`, `_ubidi_getVisualRun`!), and `CTRunDraw` (`CTLine.m:1686`) draws using `_publicAdvances` (`CGSizeMake(next - _positions[i].x, 0)` at `CTLine.m:1012`), **discarding vertical `y` mark-attachment and baseline offsets** for all glyphs after the first glyph in a run!
   - **Quadratic `$O(N^2)$` ASCII Line Breaking (`Frameworks/CoreText/CTTypesetter.m:64–180`)**: `_EdenFitPrefix` (`CTTypesetter.m:64–72`) calls `_EdenTypesetterWidth` (which constructs, shapes, and measures a brand-new `CTLineRef` from scratch!) inside a `for (CFIndex k = start + 1; k <= end; k++)` loop — `$O(N^2)$` shaping per line — and breaks words only on ASCII `' '`, `'\t'`, and `'\n'` (`CTTypesetter.m:154–170`), failing UAX #14 line breaking for CJK, Thai, hyphens, and punctuation.

#### C. `CoreGraphics`, `Onyx2D`, and `SkyLightServer` Compositing Layer
Even when `O2Context_builtin` (`Frameworks/Onyx2D/O2Context_builtin.m:640–1065`) and `O2Font_freetype` (`Frameworks/Onyx2D/O2Font_freetype.m`) are reached directly (or once `O2Context_builtin_FT` is deleted), five concrete rendering bugs remain:
1. **FreeType 2.13.2 Build & Hinting Flags (`Onyx2D/freetype/include/freetype/freetype.h:5223–5225`, `O2Context_builtin.m:745`)**:
   - Compiled via CMake (`Frameworks/Onyx2D/freetype/Makefile:11–29`) with `FT_CONFIG_OPTION_USE_PNG`, `TT_CONFIG_OPTION_COLOR_LAYERS`, `TT_CONFIG_OPTION_SUBPIXEL_HINTING`, and `TT_CONFIG_OPTION_GX_VAR_SUPPORT` enabled (`ftoption.h:276, 581, 684, 713`), and `-DFT_DISABLE_HARFBUZZ=TRUE`.
   - However, `O2GlyphCacheLookupOrRender` calls `FT_Load_Glyph(face, glyph, FT_LOAD_COLOR | FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL)` (`O2Context_builtin.m:745`) **without `FT_LOAD_NO_HINTING`**. For TrueType fonts with `cvt `/`fpgm`/`prep` bytecode (`Inter-*.ttf`, `JetBrainsMono-*.ttf`, `Liberation*.ttf`, `DejaVuSans.ttf`), FreeType executes TrueType grid-fitting at `(0,0)` before applying `FT_Set_Transform` subpixel translation (`O2Context_builtin.m:742–745`), distorting glyph proportions and fighting subpixel placement.
   - Furthermore, `COLRv1` vector-gradient color fonts (`Noto-COLRv1.ttf`) are **not** rendered by `FT_LOAD_COLOR | FT_LOAD_RENDER` alone (`FT_LOAD_COLOR` auto-renders only `COLRv0` flat layers and `CBDT`/`sbix` PNG bitmaps; `COLRv1` requires walking `FT_Get_Color_Glyph_Paint` or HarfBuzz `hb_font_paint_glyph`).
2. **TrueType Stem Darkening Is Completely Inactive (`O2Font_freetype.m:35–38`)**:
   - `+[O2Font_freetype initialize]` sets `FT_Property_Set(freeTypeLibrary, "cff", "no-stem-darkening", &noDarkening)` and `"cff"` `"darkening-parameters"`. FreeType's `"cff"` driver property applies **exclusively to OpenType/CFF (`.otf`) outlines**. Because **100% of EdenOS's installed UI fonts (`Inter`, `JetBrainsMono`, `Liberation`, `DejaVu`) are TrueType (`glyf`) `.ttf` files**, FreeType stem darkening never executes on any UI text.
3. **Subpixel Positioning Flags Ignored & Biased Phase Truncation (`O2Context_builtin.m:1021–1023`)**:
   - `showGlyphs:advances:count:` computes `int ix = (int)floor(fx); uint8_t phase = (uint8_t)(((int)floor((fx - (double)ix) * 4.0)) & 3);` (`O2Context_builtin.m:1021–1022`).
   - It completely ignores `gState->_shouldSubpixelPositionFonts`, `O2ContextAllowsFontSubpixelPositioning(self)`, `gState->_shouldSubpixelQuantizeFonts`, and `gState->_shouldAntialias` (all of which `Alacritty.app` explicitly configures via `CGContextSetShouldSubpixelPositionFonts` / `CGContextSetShouldSubpixelQuantizeFonts`!).
   - Using `floor((fx - ix) * 4.0)` instead of nearest-quarter rounding `floor(fx * 4.0 + 0.5)` introduces a systematic `-0.125 px` leftward bias (e.g., `fx = 10.99` gets placed at `10.75` instead of `11.00`).
4. **Glyph Cache Key Collisions, Thread-Safety Race, and `$O(N)$` Linear Scan (`O2Context_builtin.m:643–787`)**:
   - `gO2GlyphCache` is a 512-entry flat array scanned linearly (`for (i = 0; i < 512; i++)` at `:713`) under a single global mutex.
   - Its cache key is `(FT_Face face, O2Glyph glyph, int32_t sizeX26_6, int32_t sizeY26_6, uint8_t phase)` (`O2Context_builtin.m:715–716`). It omits **variable font axis coordinates** (if `FT_Set_Var_Design_Coordinates` changes on a face or cloned face), omits **stem-darkening / font-smoothing mode**, and mutates `face` (`FT_Set_Char_Size`, `FT_Set_Transform`, `FT_Load_Glyph` at `:729–746`) without synchronizing against concurrent `O2Font_freetype` readers of the same `FT_Face`.
5. **Frosted-Glass (`NSVisualEffectView`) & Translucent Alpha/Gamma Blitter Defects (`O2Context_builtin.m:878–924`, `NSVisualEffectView.m:389, 434`, `CARenderServerCore.c:619–643, 710`)**:
   - **Active `BehindWindow` Frosted Glass (`d.a == 0`)**: In `Frameworks/AppKit/NSVisualEffectView.m:429–435`, active `BehindWindow` materials (sidebars, menus, popovers, HUDs, titlebars, Dock/menu bar glass) execute `CGContextClearRect(ctx, dirtyRect)`, leaving `dst` pixels in the window's `IOSurface` at **`d.a == 0`**. When text is drawn onto that `IOSurface`, `O2BlitCachedGlyph` hits `if (d.a == 0)` (`O2Context_builtin.m:879–884`), which **skips ALL gamma and polarity compensation**, writing raw linear FreeType coverage `outA = lrintf(cov * 255.0f)` into the `IOSurface`. Later, `SkyLightServer` (`CoreServices/SkyLightServer/CARenderServerCore.c:710` -> `blend_src_over_bgra` at `:619–643`) composites those premultiplied pixels onto the blurred desktop backdrop in **naive sRGB space**, causing white Dark Mode text on frosted glass to bloom/irradiate with muddy halos.
   - **Active `WithinWindow` Frosted Glass (`0 < d.a < 255`)**: `NSVisualEffectView.m:389` fills translucent tint with `baseA = 0.72..0.78` (or `< 0.50` on custom vibrancy subviews). In `O2Context_builtin.m:900–923`, if `d.a < 128`, polarity exponents are skipped altogether (`:907`); even when `d.a >= 128`, lines `916–922` compute `oR = O2LinearToSrgb8((fgLinR * cov + bgLinR * wBg) / outA) / 255.0f` and store `dst.r = lrintf(oR * outA * 255.0f)` — applying non-linear sRGB encoding `pow(..., 1/2.4)` *before* premultiplying by `outA`, which violates Porter-Duff premultiplied associativity (`(x / outA)^(1/2.4) * outA != x^(1/2.4)`) and inflates edge brightness by up to `+61%`.
   - **Per-Pixel `powf()` Cost & Light-Mode Thinning**: On opaque pixels (`d.a == 255`, `O2Context_builtin.m:885–899`), `O2BlitCachedGlyph` calls `powf(cov, ...)` per pixel and blends in $\gamma = 2.4$ linear light (`gO2SrgbToLin` / `gO2LinToSrgb`). Because TrueType stem darkening is inactive (`O2Font_freetype.m:37` only set `"cff"`) and `lightExp = 0.90` when `smoothFonts == NO` (`:822`), $\gamma = 2.4$ linear blending maps a 50%-covered black-on-white edge pixel to `O2LinearToSrgb8(1.0 * (1 - 0.5^0.90)) = 180/255` (`0.706` sRGB vs. macOS's stem-darkened `~142/255`), making Light Mode `.ttf` strokes visibly thin and washed out.

#### D. Shipped System Fonts & Licensing Audit (`SystemLibrary/Fonts/` & `sysroot-*/System/Library/Fonts/`)

| Shipped Asset | Repo / Sysroot Location | Format & Tables | Metrics (`UPEM`, `hhea`, `sx`/`sCap`) | Size & Count | Audit Finding |
|---|---|---|---|---|---|
| `InterVariable.ttf` + `InterVariable-Italic.ttf` | `SystemLibrary/Fonts/TTF/` & sysroots | TrueType variable (`glyf`, `fvar`: `opsz[14..32]`, `wght[100..900]`, `HVAR`, `MVAR`, `STAT`, `GPOS`, `GSUB`) | `UPEM=2048`, `hhea=(+1984,-494,0)`, `sx=1118`, `sCap=1490` | `1.72 MB` (2 files, 2,926 glyphs) | **SIL OFL-1.1.** Metric-matched to `SFNS.ttf` (`UPEM=2048`, `hhea=(+1980,-432,0)`), **but currently unused** by `NSFont`/`KTFont`! |
| `Inter-*.ttf` (18) + `InterDisplay-*.ttf` (18) | `SystemLibrary/Fonts/TTF/` & sysroots | Static TrueType (`glyf`, `cvt `, `fpgm`, `prep`, `GPOS`, `GSUB`) | `UPEM=2048`, `hhea=(+1984,-494,0)` | `14.5 MB` (36 files) | **Redundant bloat** duplicating `InterVariable*.ttf`. |
| `Inter.ttc` | `SystemLibrary/Fonts/Inter.ttc` | 36-face TrueType Collection | `UPEM=2048` | `13.0 MB` (1 file) | **Orphaned in git** (`SystemLibrary/Fonts/Makefile:2` globs only `TTF/*.ttf`). |
| `JetBrainsMono-{Regular,Bold,Italic,BoldItalic}.ttf` | `SystemLibrary/Fonts/TTF/` & sysroots | Static TrueType (`glyf`, `GPOS`, `GSUB`) | `UPEM=1000`, `adv=600` (`0.600 em`), `sx=550`, `sCap=730` | `1.08 MB` (4 files, 1,743 glyphs) | **SIL OFL-1.1.** 128/128 Box Drawing, 32/32 Block Elements, 7/7 Powerline, **0/256 Braille** (`U+2800..28FF`). |
| `LiberationMono-*.ttf` (4) + `LiberationSerif-*.ttf` (4) | `SystemLibrary/Fonts/TTF/` & sysroots | Static TrueType (`glyf`, `GPOS`, `GSUB`) | `UPEM=2048` (`Courier` & `Times` metric clones) | `2.65 MB` (8 files) | **SIL OFL-1.1.** Clean metric aliases for Courier/Times, but lacks `opsz` variable serif for `New York`. |
| `(URW)++` Base35 (`NimbusSans*`, `NimbusRoman*`, `NimbusMonoPS*`, `C059*`, `P052*`, `URW*`, `D050000L`, `Z003`, `StandardSymbolsPS`) | `SystemLibrary/Fonts/TTF/` & sysroots | Static TrueType (`glyf`, no `GPOS`/`GSUB` on `NimbusSans`!) | `UPEM=2048`, only 859 glyphs in `NimbusSans-Regular` | `6.45 MB` (35 files) | **LICENSE HAZARD: Upstream Artifex `(URW)++` base35 is GNU AGPL-3.0!** Also `NimbusSans` lacks OpenType `GPOS`/`GSUB`. Must replace with `LiberationSans` (`SIL OFL-1.1`). |
| `Font Awesome 6 *.otf` (3 files) | `SystemLibrary/Fonts/TTF/*.otf` | OpenType CFF (`OTTO`) | `UPEM=512`, PUA icons | `1.77 MB` (3 files) | **Not staged** (`SystemLibrary/Fonts/Makefile:2` globs only `*.ttf`); PUA codepoints do not match Unicode symbols or Apple SF Symbols. |
| `DejaVuSans.ttf` + `DejaVuSans-Bold.ttf` | Staged out-of-tree by `tools/stage-p7-fonts.py:22–34` | Static TrueType (`glyf`, `GPOS`, `GSUB`, `MATH`) | `UPEM=2048`, 6,253 glyphs | `1.43 MB` (2 files) | **Bitstream Vera / Arev permissive.** Staged from sibling `../raven-planner/...` (fragile external path!). Missing `DejaVuSansMono.ttf` for fixed-cell Braille fallback. |
| `EdenColorEmoji.ttf` | Generated by `tools/stage-p7-fonts.py:38–140` | Synthetic `COLRv0` + `CPAL` geometric polygons | `UPEM=1000`, **only 77 glyphs** | `6.3 KB` (1 file) | **Placeholder toy font** (16-gon circles/polygons for 77 codepoints); misses >98% of Unicode Emoji 16.0 and all ZWJ sequences. |

### 1.3 Root-Cause Summary Matrix (Visual Gaps vs. Real macOS)

| Visual Defect Observed on EdenOS | Exact Root Cause(s) with Concrete `file:line` Provenance |
|---|---|
| **Thin, spindly glyphs in Light Mode** | (1) `O2Font_freetype.m:35–38` enables `"cff"` stem darkening only, leaving 100% of shipped `.ttf` (`glyf`) UI fonts un-darkened; (2) `O2Context_builtin.m:893–898` blends un-darkened `.ttf` coverage in $\gamma=2.4$ linear light (lifting 50% black-on-white edge pixels to `180/255` sRGB); (3) in AppKit apps, `O2Context_builtin_FT.m:156` runs `FT_LOAD_DEFAULT` bytecode grid-fitting which pinches thin stems to 1px. |
| **Overly heavy, bloomed, or muddy white text on Dark Mode frosted glass** | (1) Active `NSVisualEffectView` (`NSVisualEffectView.m:434`) clears `BehindWindow` `IOSurface` regions to `d.a == 0`; `O2BlitCachedGlyph` (`O2Context_builtin.m:879–884`) skips `darkExp` completely when `d.a == 0`, and `SkyLightServer` (`CARenderServerCore.c:710`) blends raw linear coverage in sRGB; (2) on `WithinWindow` glass (`0 < d.a < 255`, `NSVisualEffectView.m:389`), `O2Context_builtin.m:907–922` skips `darkExp` below `alpha 128` and breaks premultiplied associativity via `LinearToSrgb(lin / outA) * outA`. |
| **Integer-snapped kerning jitter & uneven letter rhythm** | (1) `O2Context_builtin_FT.m:116, 164, 166` ignores `advances`, truncates `(int)(point.x + bitmap_left)`, and advances `point.x += slot->advance.x >> 6` (dropping fractional subpixels on every glyph!); (2) `NSGlyphGenerator.m:48` + `NSLayoutManager.m:1878` + `KTFont.m:170–180` apply **zero `GPOS` pair kerning**; (3) `O2Context_builtin.m:745` omits `FT_LOAD_NO_HINTING`, allowing TrueType bytecode to grid-snap outlines, and `:1022` uses biased `floor` phase quantization. |
| **`1x` vs. `2x` Retina scaling defects** | (1) `NSWindow.m:556` + `O2Context.m:38, 110` instantiate `O2Context_builtin_FT`, which transforms origins by the `2x` CTM (`O2Context_builtin_FT.m:125`) **but rasterizes glyphs at `1x` 72 DPI** (`FT_Set_Char_Size(..., _pointSize*64, 72, 72)` at `:148`); (2) `NSScreen.m:35–52` & `NSDisplay.m:717–731` default `_backingScaleFactor = 1.0` unless `EDEN_BACKING_SCALE` env var is set instead of reading SkyLight/CoreDisplay HiDPI mode ratios. |
| **Missing optical sizing (`opsz`), continuous weights (`wght`), and UI tracking (`trak`)** | (1) `KTFont.m:197–201` `-setVariation:` stores `_variation` without calling `CGFontCreateCopyWithVariations` (`FT_Set_Var_Design_Coordinates` never runs from `CTFont`!); (2) `NSFont.m:206–256` defaults `size==0` to `10pt` instead of `13pt`, strips `CTFont` descriptors by name, and uses static `Inter-*.ttf` instead of `InterVariable.ttf` `opsz` + Apple `SFNS` tracking curves. |
| **Missing `COLRv1`/`sbix` emoji, broken UTF-16 surrogates & terminal Braille drift** | (1) `O2Context_builtin_FT.m:82–84` reads `FT_Bitmap` as 1-byte gray (corrupting 4-byte `FT_PIXEL_MODE_BGRA` emoji); (2) `KTFont_FT.m:76–78` & `NSGlyphGenerator.m:37–48` split UTF-16 surrogate pairs (`> U+FFFF`) into `.notdef`; (3) `EdenColorEmoji.ttf` (`tools/stage-p7-fonts.py:38`) has only 77 polygon glyphs, and `O2Context_builtin.m:745` lacks a `COLRv1` paint renderer; (4) `CTFont.m:831–837` cascades monospaced `JetBrainsMono` (0/256 Braille) into proportional `DejaVuSans`. |

---

## 2. First-Principles Analysis of Apple/macOS Font Rendering

Understanding why macOS typography looks effortlessly crisp, balanced, and "printed on glass" across Light Mode, Dark Mode, and `2x` Retina displays requires decomposing six coupled physical and perceptual mechanisms in Apple's `CoreText` + `CoreGraphics` stack.

### 2.1 Outline Fidelity vs. Grid-Fitting Hinting

Historically, Windows GDI/DirectWrite prioritized pixel-grid sharpness by executing TrueType bytecode instructions (`cvt `, `fpgm`, `prep`, `glyf` opcodes) to snap vertical and horizontal stem edges onto integer pixel boundaries. At 96–110 PPI (`1x`), aggressive grid-fitting makes individual stems sharp at the cost of **destroying typeface design fidelity and inter-letter rhythm**:
- A stem whose ideal width is $1.35\,\text{px}$ is forced to $1.0\,\text{px}$ (26% too thin) or $2.0\,\text{px}$ (48% too thick), causing abrupt weight jumps between 11pt, 12pt, and 13pt.
- Grid-fitted advance widths (`hdmx` / hinted `advance.x`) change non-linearly with scale factor, causing text reflow jitter during zoom/animation and uneven grey density ("clumping" where two adjacent letters snap toward each other).

Apple chose the opposite first-principles invariant in Quartz 2D / `CoreGraphics`: **preserve exact outline geometry and typographic rhythm (`FT_LOAD_NO_HINTING`)**. Outlines are scaled purely linearly from font design units (`UPEM = 2048`) to device pixels ($s = \text{ptSize} \times |\text{CTM}| / \text{UPEM}$), and glyph advances are computed strictly in unhinted floating-point units. On `2x` Retina ($\ge 218\,\text{PPI}$, where a 13pt UI glyph spans $\sim 26\,\text{px}$ vertically and main vertical stems are $2.2\text{--}2.6\,\text{px}$ wide), `FT_LOAD_NO_HINTING` preserves exact stroke proportions, counter apertures, and baseline curves without grid distortion.

### 2.2 Fractional Subpixel Positioning (`1/4-px` Horizontal Phase Quantization)

When unhinted floating-point glyph advances are accumulated across a line ($x_{k+1} = x_k + \Delta x_k$), each glyph's device-space origin $x_k$ lands at an arbitrary fractional pixel coordinate. If the rasterizer snaps $x_k$ to the nearest integer pixel $\lfloor x_k + 0.5 \rfloor$ before rasterizing a single cached bitmap, adjacent glyph gaps fluctuate by up to $\pm 1.0\,\text{px}$ ($\pm 0.5\,\text{pt}$ even on `2x` Retina, or $\pm 9\%$ of an `11pt` narrow letter's advance!), producing visible kerning clumping in words like `"minimum"`, `"file"`, or `"SystemUIServer"`.

macOS eliminates spacing jitter by quantizing the fractional horizontal device coordinate into $P$ discrete subpixel phases ($P = 4$, i.e. **$1/4\text{-px}$ = `16/64` in FreeType `26.6` fixed-point** on `2x` Retina; $P = 4$ or $8$ on `1x`):

$$q = \lfloor 4 x_{\text{dev}} + 0.5 \rfloor, \qquad x_{\text{int}} = \lfloor q / 4 \rfloor = q \gg 2, \qquad \phi = q \bmod 4 \in \{0, 1, 2, 3\}$$

Before scan-converting the unhinted outline into an 8-bit analytic area-coverage mask (`FT_RENDER_MODE_NORMAL`, 256 gray levels via exact trapezoidal scanline integration), the outline is translated horizontally by $+\phi / 4$ device pixels (`delta.x = phase * 16` in `26.6` units).
- Maximum positional error drops to $\pm 0.125\,\text{device px}$ ($\pm 0.0625\,\text{pt}$ on `2x` Retina — **below the human vernier acuity threshold** of $\sim 0.5\text{--}1.0\,\text{arcmin}$ at desktop viewing distance!).
- Vertical origin $y_{\text{dev}}$ is rounded to the nearest integer device pixel ($\lfloor y_{\text{dev}} + 0.5 \rfloor$, vertical phase $= 0$) so baselines and horizontal crossbars remain uniformly sharp across every character on a line.

### 2.3 Stem Darkening & `AppleFontSmoothing` Dilation (`1x` vs. `2x` Retina)

Unhinted analytic area-coverage rasterization at small sizes ($10\text{--}28\,\text{ppem}$) splits a $1.1\,\text{px}$ vertical stem across 2–3 device pixel columns (e.g., coverages `[0.30, 0.55, 0.25]`), reducing peak contrast so no pixel reaches 100% ink density. Without compensation, unhinted small text looks low-contrast and spindly compared to grid-fitted text.

Apple solves this prior to (and coupled with) coverage blending via two mechanisms:
1. **Size-Dependent Outline Stem Darkening**: First formalized by Adobe and Apple for CFF/OpenType rasterization (and integrated into FreeType's Adobe CFF engine by Nikolaus Waxweiler), glyph stems are thickened in outline space by a piecewise-linear function of pixels-per-em ($\text{ppem}$). Thickening is **strongest at small sizes ($10\text{--}14\,\text{ppem}$)**, tapers across `2x` Retina UI sizes ($22\text{--}28\,\text{ppem}$), and **reaches zero at display sizes ($\ge 38\text{--}48\,\text{ppem}$)** so headlines never look artificially bolded. Crucially, darkening is **anisotropic (horizontal-dominant)**: horizontal stem expansion $\Delta_x$ thickens vertical strokes without altering glyph advance widths (preserving layout invariant $\sum \Delta x_k$), while vertical expansion $\Delta_y \le 0.5 \Delta_x$ (or $0$) prevents ascender/descender growth or baseline drift.
2. **`AppleFontSmoothing` (`CGContextSetShouldSmoothFonts` / `CGContextSetFontSmoothingStyle`)**:
   - Prior to macOS 10.14 Mojave, `AppleFontSmoothing` controlled subpixel RGB LCD rendering plus outline/mask dilation. Starting in **macOS 10.14 Mojave through macOS 15+ Sequoia**, Apple completely removed subpixel RGB LCD rendering (which causes color fringing on high-PPI panels, screenshots, rotated views, and translucent `NSVisualEffectView` surfaces) in favor of **pure 8-bit grayscale antialiasing + subtle resolution-aware smoothing dilation**.
   - On `2x` Retina, when `shouldSmoothFonts && allowsFontSmoothing` is active (default `style = 2` / `16`), CoreGraphics applies half the physical dilation used on `1x` non-Retina displays, giving `11–13pt` UI text crisp editorial authority while turning completely off when an app calls `CGContextSetShouldSmoothFonts(ctx, false)` (e.g., `Alacritty` when `font.use_thin_strokes` / `apple_font_smoothing: false` is configured).

### 2.4 Linear-Light & Dual-Polarity Gamma-Corrected Compositing (Including Translucent Frosted Glass)

This is the single most misunderstood equation in computer graphics typography.

#### Why Naive sRGB Alpha Blending Fails
Standard display framebuffers store color channels in non-linear **sRGB** ($C_{\text{lin}} \approx C_{\text{sRGB}}^{2.2}$), whereas FreeType's grayscale coverage value $\alpha \in [0, 1]$ represents **physical geometric pixel area** (which is proportional to **linear photon radiance**, not sRGB voltage!).
When a naive blitter (`O2Context_builtin_FT.m:49`) computes linear interpolation directly on sRGB bytes:

$$C_{\text{out,sRGB}} = \alpha F_{\text{sRGB}} + (1 - \alpha) B_{\text{sRGB}}$$

the physical emitted luminance on the monitor is $L_{\text{out}} = (\alpha F_{\text{sRGB}} + (1 - \alpha) B_{\text{sRGB}})^{2.2}$:
- **Black text ($F=0$) on White ($B=1$) at $\alpha = 0.5$**: $C_{\text{out,sRGB}} = 0.5 \implies L_{\text{out}} = 0.5^{2.2} = \mathbf{0.218}$ instead of true linear midpoint $0.500$ (darkening midtones by $-56\%$ photon energy — harsh/pinched edges).
- **White text ($F=1$) on Black ($B=0$) at $\alpha = 0.5$**: $C_{\text{out,sRGB}} = 0.5 \implies L_{\text{out}} = 0.5^{2.2} = \mathbf{0.218}$ instead of $0.500$.
- **Colored text on colored backgrounds** (e.g., green syntax tokens on dark blue editor backgrounds in `Alacritty`/`MacVim`/`CotEditor`): naive sRGB blending produces dark muddy fringes along glyph edges where total photon luminance dips below *both* foreground and background!

#### Why Pure Physical $\gamma = 2.2\text{--}2.4$ Linear Blending *Alone* Breaks Dark Mode vs. Light Mode Symmetry
If we switch naively to pure physical $\gamma = 2.2$ linear-light blending *without* perceptual polarity calibration:

$$C_{\text{out,sRGB}} = \left( \alpha F_{\text{sRGB}}^{2.2} + (1 - \alpha) B_{\text{sRGB}}^{2.2} \right)^{1/2.2}$$

two perceptual asymmetries immediately appear:
1. **Un-darkened Light Mode thinning**: For black on white ($F=0, B=1, \alpha=0.5$), $C_{\text{out,sRGB}} = 0.5^{1/2.2} = \mathbf{0.730}$ (`186/255`). Without outline stem darkening, every anti-aliased edge becomes bright gray, making `11–13pt` dark-on-light text look washed-out and thin.
2. **Dark Mode irradiation bloom**: For white on black ($F=1, B=0, \alpha=0.5$), $C_{\text{out,sRGB}} = 0.5^{1/2.2} = \mathbf{0.730}$ (`186/255`). In human vision, **Galileo's / Helmholtz's irradiation illusion** causes bright features against a dark surround to spread across retinal receptive fields, appearing **15–20% thicker** than dark features of identical physical width on a light surround. Furthermore, human lightness perception ($L^*$ in CIELAB $\propto Y^{1/3}$, Stevens' power law $\propto Y^{0.42\text{--}0.50}$) makes a `186/255` pixel next to `18/255` Dark Mode chrome register as part of the stroke core rather than a soft edge. If stem darkening is *also* applied, white text on Dark Mode frosted glass blooms into heavy, blurry halos.

#### How macOS CoreGraphics & Skia (`SkMaskGamma`) Achieve Optical Parity
Both macOS `CoreGraphics` and Google **Skia** (`SkMaskGamma` + `SkScalerContext_FreeType`) resolve both physics and psychophysics simultaneously:
1. **Blend in perceptual-linear gamma space ($\gamma_{\text{blend}} \approx 1.9\text{--}2.0$, matching Apple's historical Mac gamma `1.8`–`2.0`)** so colored text never suffers dark fringes.
2. **Couple outline stem darkening with a polarity-aware contrast/coverage curve**:
   - **Dark-on-Light ($L_F < L_B$)**: Outline stem darkening ($\Delta_x$) restores physical stem mass lost to subpixel area averaging, plus a subtle S-curve/contrast boost when `shouldSmoothFonts` is enabled, landing $\alpha = 0.5$ edge pixels cleanly around sRGB `~140–150/255`.
   - **Light-on-Dark ($L_F > L_B$)**: Compensate for retinal irradiation (just as Apple's `SFNS.ttf` reduces `GRAD` grade in Dark Mode and CoreGraphics reduces smoothing dilation when foreground luminance exceeds background luminance) by applying an irradiation-damping coverage exponent $\alpha' = \alpha^{\beta_{\text{dark}}}$ ($\beta_{\text{dark}} \approx 1.35\text{--}1.45$ inside $\gamma = 2.0$ linear blend, equivalent to effective sRGB coverage $\approx 0.47\text{--}0.51$ at $\alpha = 0.50$), keeping Dark Mode white text razor-crisp and **optically identical in perceived stroke weight** to Light Mode black text!
3. **Pre-Blend Coverage LUT for Transparent / Translucent `NSVisualEffectView` Surfaces**:
   When drawing text into a transparent layer (`d.a == 0`, such as `NSVisualEffectView`'s `BehindWindow` `IOSurface` before `SkyLightServer` blurs and composites the backdrop in sRGB!), the blitter does not yet have the final backdrop pixels. Apple solves this via the private/SPI context state **`CGContextSetFontSmoothingBackgroundColor(ctx, bgColor)`** (which `AppKit` sets automatically from `-[NSView interiorBackgroundStyle]` / `NSAppearanceNameDarkAqua` vs. `NSAppearanceNameAqua` — and when unset, falls back to foreground polarity: dark background assumed if $L_F > 0.5$, light background assumed if $L_F \le 0.5$!). Using Skia's `SkMaskGamma` analytic pre-blend inversion (derived rigorously in Section 4.3), raw coverage $a \in [0..255]$ is mapped via a **256-byte LUT** to the exact premultiplied sRGB alpha $\hat{a}$ that produces the target gamma-corrected appearance after `SkyLightServer` executes standard sRGB Porter-Duff `SrcOver`!

### 2.5 Optical Sizing (`opsz`), Variable Weights (`wght`), and Apple `SFNS` Tracking (`trak`)

Small UI text (10–13pt) and large display headings (22–36pt) have fundamentally different typographic requirements:
- Small text (`opsz` 11–14) requires taller x-height, wider open apertures (`e`, `a`, `c`, `s`), sturdier hairlines, looser inter-letter spacing, and wider ink traps.
- Display text (`opsz` 24–32+) requires tighter proportions, finer stroke contrast, and tighter tracking.

Direct inspection of host macOS `/System/Library/Fonts/SFNS.ttf` (`UPEM = 2048`) reveals four variable axes (`wdth [30..150]`, `opsz [17..96]`, `GRAD [400..1000]`, `wght [1..1000]`) **plus an AAT `trak` table** whose horizontal track `0.0` (verified empirically via host `CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, NULL)` + `CTFontGetAdvancesForGlyphs` in `/2048` em units) applies:
- **Positive loosening below 12pt**: `+82` units (`+0.0400 em`) at `6pt`, `+38` (`+0.0186 em`) at `9pt`, `+24` (`+0.0117 em`) at `10pt`, `+12` (`+0.0059 em`) at `11pt`.
- **Neutral pivot at 12pt**: `0` units at `12pt`.
- **Progressive tightening across 13–20pt body/subhead sizes**: `-12` (`-0.0059 em`) at `13pt`, `-22` (`-0.0107 em`) at `14pt`, `-32` (`-0.0156 em`) at `15pt`, `-40` (`-0.0195 em`) at `16pt`, `-52` (`-0.0254 em`) at `17pt`, `-46` (`-0.0225 em`) at `20pt`.
- **Crucial ABI invariant proven on host macOS**: For system UI fonts returned by `CTFontCreateUIFontForLanguage`, macOS bakes the `trak` per-glyph advance delta **directly into `CTFontGetAdvancesForGlyphs`** (so `10 * CTFontGetAdvancesForGlyphs('H') == CTLineGetTypographicBounds("HHHHHHHHHH")` to `0.00000pt`!). That guarantees `AppKit` `NSLayoutManager` and third-party callers measuring individual glyph advances automatically match `CTLine` widths 1:1.

### 2.6 Shaping, BiDi, Line Breaking, Color Emoji, and System Symbols

- **Unified OpenType + AAT Shaping**: macOS `CoreText` shapes both OpenType (`GSUB`/`GPOS`/`GDEF`/`HVAR`) and Apple AAT (`morx`/`kerx`/`trak`/`ankr`) tables per script/font/direction run, propagating variable-font axis coordinates into `GPOS`/`HVAR` `ItemVariationStore` deltas so kerning and mark anchors shift smoothly across weights and optical sizes.
- **UAX #9 BiDi & UAX #24 Script Itemization**: Paragraphs are segmented into directional levels via full Unicode Bidirectional Algorithm (UAX #9, including explicit isolates `LRI`/`RLI`/`FSI`/`PDI` and paired bracket resolution `PBA`), then split by script (`Common`/`Inherited` resolved to neighbor scripts) and font cascade coverage *before* shaping each `CTRun` in visual order.
- **UAX #14 Line Breaking & UAX #29 Grapheme Clusters**: Line breaks obey Unicode UAX #14 (handling CJK ideographs without spaces, non-breaking punctuation, soft/hard hyphens, and ZWJ emoji clusters as indivisible UAX #29 extended grapheme clusters) in `$O(N)$` amortized time using cumulative shaped cluster advances (re-shaping only across hyphenation/Arabic-joining break candidates rather than `$O(N^2)$` prefix reconstruction).
- **Color Emoji (`COLRv1` / `sbix` / `CBDT`) & `CoreGlyphs` Baseline Alignment**: Multi-codepoint ZWJ emoji sequences (e.g., `👨‍👩‍👧‍👦`, skin-tone modifiers `U+1F3FB..1F3FF`, variation selector `U+FE0F`, regional indicator flag pairs) resolve through `GSUB` `ccmp`/`liga` into a single color glyph ID, scaled so its em-box centers optically on `(capHeight / 2)` of the surrounding text run, matching `PrivateFrameworks/CoreUI/CoreUISymbols.h` optical symbol alignment.

---

## 3. Upstream-First Open-Source Evaluation (Permissive Licenses ONLY)

In strict compliance with `AGENTS.md` and `LICENSES.md` (**no GPL/LGPL/AGPL code or fonts**), we evaluate mature upstream permissive libraries across rasterization, shaping/layout, and system fonts for dual-arch (`arm64` + `amd64`) integration.

### 3.1 Rasterization, Stem Darkening & Coverage Gamma

| Upstream Project | Version | SPDX License | Evaluation & Exact Role in EdenOS |
|---|---|---|---|
| **FreeType** (`freetype/freetype`) | **2.14.3** (or **2.15.0**, Oct 2026; currently **2.13.2** in `Frameworks/Onyx2D/freetype`) | **FTL** (dual FTL / GPLv2; select **FTL** — BSD-style permissive with attribution) | **ADOPT / UPGRADE IN PLACE.** Battle-tested C99 rasterizer on `arm64` + `amd64`. Already integrated in `Onyx2D` with `libpng` + `zlib`. Upgrade `2.13.2 -> 2.14.3+` for 2024–2026 security fixes and ISO OFF 5th Ed support. Use `FT_LOAD_NO_HINTING` + `FT_RENDER_MODE_NORMAL`, native Adobe `"cff"` darkener for `.otf`, `FT_Outline_EmboldenXY` for `.ttf` (`glyf`), `FT_LOAD_COLOR` for `COLRv0`/`CBDT`/`sbix`, and `FT_Get_Color_Glyph_Paint` (or HarfBuzz `hb-paint`) for `COLRv1`. |
| **Skia `SkMaskGamma` & `SkScalerContext_FreeType` model** (`google/skia`) | Chrome M132+ / 2026 | **BSD-3-Clause** | **PORT SELF-CONTAINED LUT & DARKENING MATH (~250 LoC), DO NOT VENDOR FULL SKIA.** Full Skia is ~1.5M LoC C++17 (`gn` build) duplicating `Onyx2D`; however, Skia's `SkMaskGamma` analytic pre-blend LUT equation and `FT_Outline_EmboldenXY` anisotropic stem-darkening parameters are BSD-3-Clause and map cleanly into 250 lines of pure C in `Onyx2D`. |
| **HarfBuzz `hb-raster` / `hb-paint`** (`harfbuzz/harfbuzz`) | **14.4.x** (2026) | **MIT** (`Old MIT`) | **ADOPT `hb-paint` FOR `COLRv1`; SKIP `hb-raster` AS PRIMARY RASTERIZER.** `hb-paint` (`hb_font_paint_glyph`) cleanly traverses `COLRv1` gradient/composite DAGs into `Onyx2D` callbacks. Keep FreeType (not `hb-raster`) for primary outline/bitmap rasterization because FreeType supports `CBDT`/`sbix` PNG strikes, legacy Type1/CFF1/BDF, and `FT_Outline_EmboldenXY`. |
| **Blend2D** (`blend2d/blend2d`) | 0.11+ | **Zlib** | **REJECT.** Fast `AsmJit` 2D engine, but lacks `COLRv1`/`sbix`/`CBDT` emoji decoding, lacks Adobe CFF stem darkener, and would introduce a redundant 2D vector engine alongside `Onyx2D`. |

### 3.2 Text Shaping, BiDi, Script Segmentation & Line Breaking

| Upstream Project | Version | SPDX License | Evaluation & Exact Role in EdenOS |
|---|---|---|---|
| **HarfBuzz** (`harfbuzz/harfbuzz`) | **14.4.x** (Oct 2026) | **MIT** (`Old MIT`) | **ADOPT DIRECTLY (`Libraries/HarfBuzz` or `Frameworks/CoreText/harfbuzz`).** Replaces the 2,215-LoC hand-rolled `Frameworks/CoreText/KTShaping.m` and manual Arabic tables in `CTLine.m`. Provides 100% OpenType (`GSUB`/`GPOS`/`GDEF`/`BASE`, USE, Indic, Arabic, Hebrew, CJK, Hangul, Thai, Myanmar, Khmer, Emoji ZWJ) **plus Apple AAT (`morx`, `kerx`, `trak`, `ankr`, `feat`) Unishaper** and variable-font `HVAR`/`MVAR`/`GPOS` `ItemVariationStore` deltas. Compiles as a single amalgamated C++11 translation unit (`harfbuzz.cc`, `-DHB_NO_GLIB -DHB_NO_FREETYPE -DHB_HAVE_ICU=0` using built-in `hb-ucdn` or `-licucore`) into static `libharfbuzz.a` (<4s build on `arm64` & `amd64`, zero circular dependency with FreeType via `hb_ot_font_set_funcs`). |
| **ICU** (`unicode-org/icu`, **already in `Libraries/ICU`**) | **78.3** (already built & staged!) | **Unicode-3.0** (permissive) | **REUSE EXISTING `/usr/lib/libicucore.A.dylib`.** Already built dual-arch (`Libraries/ICU/Makefile:75–92`) with `--disable-renaming` and verified to export `_ubidi_open`, `_ubidi_setPara`, `_ubidi_countRuns`, `_ubidi_getVisualRun`, `_ubrk_open`, `_ubrk_next`, `_ubrk_close`, and `_uscript_getScript`. Linking `-licucore` into `CoreText.framework` matches real macOS `CoreText` ABI linkage, adds **0 bytes** to the OS image, and gives full Unicode 16/17 UAX #9 BiDi, UAX #14 Line Breaking, UAX #29 Grapheme Clusters, and UAX #24 Script detection. |
| **SheenBidi** (`Tehreer/SheenBidi`) & **libunibreak** (`adah1972/libunibreak`) | v2.8 / v6.1 | **Apache-2.0** / **Zlib** | **SKIP (REDUNDANT WITH BUNDLED ICU 78.3).** Both are clean permissive C libraries, but vendoring them would duplicate Unicode character property tables already resident in every Cocoa process via `/usr/lib/libicucore.A.dylib`, violating the `UPSTREAM-FIRST` anti-duplication mandate. |
| **fontconfig** (`Frameworks/CoreText/fontconfig` + `gperf` + `xz` + `gettext-tiny`) | Vendored 2.14 | MIT (`fontconfig`), **GPLv3 (`gperf`)** | **RETIRE FROM `CoreText` & `AppKit`.** `CoreText` does not call `fontconfig` at all; only legacy `AppKit/O2Font_FT.m` calls it. Removing `O2Font_FT` lets us drop `-lfontconfig -lxml2 -liconv -llzma` from `AppKit.framework`, eliminate `/tmp/fontconfig-cache` cold-start XML parsing, and remove GPLv3 `Frameworks/CoreText/gperf` from the build. |

### 3.3 Permissive Metric-Matched System Font Stack (`/System/Library/Fonts/`)

All recommended fonts use **100% permissive open licenses (`SIL OFL-1.1` and `Bitstream Vera / Arev`)**, eliminate all **35 AGPL-3.0 `(URW)++` font files**, and shrink total font disk footprint from **`~38.1 MB` down to `~12.6 MB`** while dramatically expanding variable axes, scripts, symbols, and full color emoji:

| macOS Role & Aliases | Recommended Upstream Font(s) | Repo & SPDX License | Axes, Metrics & Fidelity vs. macOS | Footprint |
|---|---|---|---|---|
| **UI Sans** (`.AppleSystemUIFont`, `.SFNS`, `SF Pro`, `system-ui`, `Lucida Grande`) | **`InterVariable.ttf` + `InterVariable-Italic.ttf`** (v4.1 — *already in repo*; delete 36 static `Inter*.ttf` + `Inter.ttc`) | `rsms/inter` — **SIL OFL-1.1** | Variable `opsz [14..32]` + `wght [100..900]`, `HVAR`/`MVAR`. `UPEM=2048`, `hhea=(+1984,-494,0)`, `sCap=1490` (matches `SFNS.ttf` `UPEM=2048`, `hhea=(+1980,-432,0)`, `sCap=1443`). Includes 11/12 Mac menu symbols (`⌘⌥⇧⌃⌫⏎⇥⎋✓•…`). | `1.72 MB` (saves `27.5 MB`!) |
| **UI Monospace** (`.AppleSystemUIFontMonospaced`, `SF Mono`, `Menlo`, `Monaco`) | **`JetBrainsMono[wght].ttf` + `JetBrainsMono-Italic[wght].ttf`** (upgrade 4 static TTFs to variable `wght [100..800]`) | `JetBrains/JetBrainsMono` — **SIL OFL-1.1** | `0.600 em` advance (`Menlo` = `0.602 em`, `-0.34%` delta!), `xHeight=0.550 em` (`Menlo` = `0.547 em`), `capHeight=0.730 em` (`Menlo` = `0.729 em`). **128/128 Box Drawing**, **32/32 Block Elements**, **7/7 Powerline** for `Alacritty`/`MacVim`. | `0.62 MB` |
| **Monospace Symbol / Braille Fallback** (Terminal cascade slot #2) | **`DejaVuSansMono.ttf` + `DejaVuSansMono-Bold.ttf`** | `dejavu-fonts/dejavu-fonts` — **Bitstream Vera / Arev** | `0.602 em` fixed cell width (`1233/2048`, identical to `Menlo`!), **256/256 Braille (`U+2800..28FF`)**, full Arrows, Math, Technical symbols so `Alacritty` `btop`/`htop` graphs never drift onto proportional `DejaVuSans`. | `0.68 MB` |
| **UI Serif (`New York`)** (`kCTFontUIFontDesignSerif`, `New York`, `ui-serif`) | **`SourceSerif4Variable-Roman.ttf` + `SourceSerif4Variable-Italic.ttf`** | `adobe-fonts/source-serif` — **SIL OFL-1.1** | True variable `opsz [8..60]` + `wght [200..900]`, matching Apple `NewYork.ttf` (`opsz` + `wght`) editorial optical transitions across small body and large titles. | `0.72 MB` |
| **Document Metric Clones** (`Helvetica`/`Arial`, `Times`/`Times New Roman`, `Courier`) | **`LiberationSans-*.ttf` (4)** + **`LiberationSerif-*.ttf` (4, in repo)** + **`LiberationMono-*.ttf` (4, in repo)** | `liberationfonts/liberation-fonts` v2.1.5 — **SIL OFL-1.1** | Exact 1:1 advance-width metric clones of `Helvetica`/`Arial`, `Times New Roman`, and `Courier New`. Replaces all 35 **AGPL-3.0** `(URW)++` `Nimbus*`/`C059`/`P052`/`URW*` files cleanly! | `4.05 MB` (12 files) |
| **Unicode Pan-Script & Technical Fallback** | **`DejaVuSans.ttf` + `DejaVuSans-Bold.ttf`** (vendor into `SystemLibrary/Fonts/TTF/` instead of fragile `../raven-planner` path) + **`NotoSansSymbols2-Regular.ttf`** | `dejavu-fonts` (**Vera/Arev**) + `notofonts/symbols` (**SIL OFL-1.1**) | 6,253 glyphs in `DejaVuSans` + 2,674 technical/dingbat/geometric/legacy-computing symbols (`U+1FB00..1FBFF`, `⎋ U+238B`) in `NotoSansSymbols2`. | `2.15 MB` |
| **Color Emoji** (`Apple Color Emoji` alias) | **`Noto-COLRv1.ttf`** (Unicode Emoji 16.0 vector color emoji; replaces 77-glyph `EdenColorEmoji.ttf`) | `googlefonts/noto-emoji` — **SIL OFL-1.1** | Crisp resolution-independent vector `COLRv1` + `CPAL` gradients at any Retina scale (`12px` to `256px`) with full `GSUB` ZWJ sequences, skin tones, and flags, rendered via `hb_font_paint_glyph` -> `Onyx2D` and cached as `BGRA8` in `O2GlyphCache` (~`2.7 MB` no-flags or `~3.9 MB` full with flags, vs. `188 MB` `sbix` PNGs). | `~2.7–3.9 MB` |

### 3.4 Upstream vs. Thin Apple-ABI Glue Boundary

| Layer | Adopted 100% Directly From Upstream (Zero Reimplementation) | Thin EdenOS Apple-ABI Glue (`MPL-2.0` / Existing MIT Onyx2D) |
|---|---|---|
| **Outline & Color Rasterization** | **FreeType 2.14.3+** (`FT_New_Memory_Face`, `FT_Set_Var_Design_Coordinates`, `FT_Outline_EmboldenXY`, `FT_Outline_Translate`, `FT_Render_Glyph`, `FT_LOAD_COLOR`) + **HarfBuzz `hb-paint`** (`hb_font_paint_glyph` for `COLRv1` paint trees). | `O2Font_freetype` (`CGFont` bridge) + `O2GlyphCache` (set-associative glyph bitmap cache) + `hb_paint_funcs_t` callbacks forwarding `COLRv1` fills/gradients into an offscreen `O2Context_builtin` (~220 LoC). |
| **Coverage Gamma & Blitting** | **Skia `SkMaskGamma` analytic pre-blend mathematical model** (`BSD-3-Clause`). | `O2BlitCachedGlyph` 256-entry integer LUT generator and span blitter for `O2Surface` (`d.a == 255` linear-light + `d.a < 255` associative premultiplied pre-blend, ~180 LoC). |
| **Shaping (`GSUB`/`GPOS`/`AAT`)** | **HarfBuzz 14.4.x** (`hb_shape`, `hb_ot_font_set_funcs`, `hb_font_set_variations`, `hb_aat_layout_*`) — **delete 2,215-LoC `KTShaping.m`**. | `CoreText` `CTLine` / `CTRun` builder translating `CFAttributedString` features (`kCTKernAttributeName`, `kCTLigatureAttributeName`, `kCTFontFeaturesAttribute`, UI `opsz`/`trak`) into `hb_feature_t[]` and unpacking `hb_glyph_info_t` / `hb_glyph_position_t` into `CTRun` arrays (~350 LoC). |
| **BiDi, Script & Line Breaking** | **ICU 78.3** (`libicucore.A.dylib`: `ubidi_*`, `uscript_getScript`, `ubrk_open(UBRK_LINE / UBRK_CHARACTER)`). | `CTTypesetter` / `CTFramesetter` `$O(N)$` line-break walker using ICU `UBreakIterator` boundaries over shaped `CTLine` cluster widths (~200 LoC). |
| **AppKit Text & Controls** | None needed beyond `CoreText` + `CoreGraphics` (mirrors real macOS where `AppKit` delegates string measurement/drawing to `CoreText`). | Delete `KTFont_FT`, `O2Font_FT`, `O2Context_builtin_FT`; route `NSStringDrawing` (`drawAtPoint:`, `drawInRect:`, `boundingRectWithSize:`) and `NSLayoutManager` shaping/kerning through `CoreText` `CTLine` / `CTFramesetter`. |

---

## 4. Exact Mathematical & Architectural Specification (Implementation-Ready)

### 4.1 Glyph Cache Architecture (`O2GlyphCache` in `Frameworks/Onyx2D/`)

#### Cache Key & Face Identity (Eliminating `FT_Face` ABA & Variation Bugs)
Assign each `O2Font_freetype` instance a monotonically increasing `uint64_t _uniqueFontID = atomic_fetch_add(&gNextO2FontID, 1)` at `-initWithDataProvider:` (and `-createCopyWithVariations:`) plus a per-instance `pthread_mutex_t _faceLock` protecting `FT_Face` mutations (`FT_Set_Char_Size`, `FT_Set_Transform`, `FT_Load_Glyph`). Because `CGFontCreateCopyWithVariations` produces a distinct `O2Font_freetype` with its own `_uniqueFontID` and pre-computed `uint32_t _variationHash` (FNV-1a over `FT_Fixed coords[num_axis]`), ABA pointer reuse after `FT_Done_Face` becomes impossible.

```c
typedef struct {
    uint64_t font_id;          /* Monotonic O2Font_freetype._uniqueFontID (never raw FT_Face*) */
    int32_t  px_size_x_26_6;   /* round(pointSize * scaleX * 64.0) */
    int32_t  px_size_y_26_6;   /* round(pointSize * scaleY * 64.0) */
    uint32_t var_coords_hash;  /* FNV-1a of FT_Fixed[num_axis], 0 for static faces */
    uint16_t glyph_id;         /* CGGlyph */
    uint8_t  subpixel_x_phase; /* 0, 1, 2, 3 (in 1/4-px increments; 0 when quantized/unpositioned) */
    uint8_t  raster_flags;     /* bit0: antialias, bit1..2: darken_mode (0=off, 1=1x, 2=2x), bit3: color */
} O2GlyphCacheKey;             /* 24 bytes, 0 padding holes */
```

#### Set-Associative Table, Memory Cap & Thread Safety
- **Index topology**: **4-way set-associative table with `1024` sets (`4096` total glyph slots)** indexed by `set_idx = XXH3_64bits(&key, sizeof(key)) & 1023` (or 64-bit SplitMix/FNV-1a mix). Lookup touches **at most 4 cache-line-resident headers ($O(1)$, `< 15 ns`)**, replacing the 512-entry linear scan (`O(512)`).
- **Bitmap storage & `32 MiB` hard cap**: Arena/slab pool capped at **`32 MiB` (`33,554,432` bytes)** (`~2,500 KB` typical working set for full `2x` Retina desktop + `Alacritty` + `CotEditor`, with headroom for large `64–128px` `COLRv1` `BGRA8` emoji bitmaps). On cache miss:
  1. Rasterize the glyph under `font->_faceLock` (without holding the global cache shard lock during FreeType outline/paint work!).
  2. Acquire the shard spin/mutex lock (`16` shards covering 64 sets each: `shard = set_idx & 15`), evict the way with minimum `uint64_t lru_tick` (and if `total_bitmap_bytes + need > 32 MiB`, evict LRU entries until under cap), copy bitmap bytes (`1-byte A8` for grayscale/mono, premultiplied `4-byte BGRA8` for `COLRv0`/`COLRv1`/`CBDT`/`sbix`), and release the shard lock.

### 4.2 Anisotropic Outline Stem Darkening (`TrueType` + `CFF`)

For scalable monochrome outlines (`!(slot->format == FT_GLYPH_FORMAT_BITMAP)` and non-color glyph), load with:

```c
FT_Int32 load_flags = FT_LOAD_NO_HINTING | FT_LOAD_NO_AUTOHINT | FT_LOAD_NO_BITMAP;
```

Let $H_{\text{px}} = \text{px\_size\_y\_26\_6} / 64.0$ be physical pixel ppem, and $S_{\text{scale}} = \max(1.0, \text{scaleY})$ be the CTM display backing scale (`1.0` non-Retina, `2.0` Retina):
1. **CFF / CFF2 faces (`FT_IS_SFNT` with `'CFF '` or `'CFF2'`)**: FreeType's built-in Adobe CFF darkener runs automatically during `FT_Load_Glyph` with parameters `{500, 325, 1000, 225, 1667, 150, 2333, 0}`.
2. **TrueType (`'glyf'`) faces**: Evaluate the identical piecewise-linear darkening curve in thousandths of an em as a function of scaled ppem, modulated by `raster_flags` (`smoothFonts` & `S_scale`):

$$\text{ppem} = H_{\text{px}}, \qquad d_{\text{em1000}}(\text{ppem}) = \begin{cases}
325 & \text{ppem} \le 10.0 \\
325 - \frac{\text{ppem} - 10.0}{6.0}\cdot 100 & 10.0 < \text{ppem} \le 16.0 \\
225 - \frac{\text{ppem} - 16.0}{12.0}\cdot 100 & 16.0 < \text{ppem} \le 28.0 \\
125 - \frac{\text{ppem} - 28.0}{14.0}\cdot 125 & 28.0 < \text{ppem} < 42.0 \\
0 & \text{ppem} \ge 42.0
\end{cases}$$

Scale by smoothing multiplier $m_s$ (`0.0` if `!antialias`; `0.55` if `!smoothFonts` [base linear-light compensation only]; `0.85` for `style == 1` Light; `1.00` for `style == 2/16` Medium default; `1.25` for `style == 3` Strong):

$$\Delta_x^{(26.6)} = \text{round}\!\left( m_s \cdot \frac{d_{\text{em1000}}(\text{ppem})}{1000.0} \cdot \text{ppem} \cdot 64.0 \cdot \frac{1.0}{2.0} \right) \times 2, \qquad \Delta_y^{(26.6)} = \lfloor \Delta_x^{(26.6)} / 3 \rfloor$$

Apply before subpixel translation and `FT_Render_Glyph`:
```c
if (dx_26_6 > 0 && slot->format == FT_GLYPH_FORMAT_OUTLINE) {
    FT_Outline_EmboldenXY(&slot->outline, dx_26_6, dy_26_6);
    /* Re-center horizontally by -dx/2 so stem thickening is symmetric around stroke center
       and does not shift perceived glyph bearing relative to unhinted advance. */
    FT_Outline_Translate(&slot->outline, -(dx_26_6 >> 1) + (FT_Pos)(phase * 16), -(dy_26_6 >> 2));
} else if (slot->format == FT_GLYPH_FORMAT_OUTLINE && phase != 0) {
    FT_Outline_Translate(&slot->outline, (FT_Pos)(phase * 16), 0);
}
FT_Render_Glyph(slot, antialias ? FT_RENDER_MODE_NORMAL : FT_RENDER_MODE_MONO);
```
At `13pt @ 2x` ($\text{ppem} = 26.0$, default `style = 2`), $d_{\text{em1000}}(26) = 141.7$, yielding $\Delta_x \approx 0.37\,\text{device px}$ (`24/64` total = $\pm 0.185\,\text{px}$ per stem edge, $\Delta_y \approx 0.12\,\text{px}$), tapering smoothly to $0$ at $42\,\text{ppem}$ (`21pt @ 2x`).

### 4.3 Dual-Polarity Gamma-Corrected Coverage Compositing Math (`256`-Entry Integer LUTs)

#### Constants & Precomputed Static Tables (Initialized Once via `pthread_once`, Zero Per-Pixel Floats)
- **Blending gamma**: $\gamma = 2.0$ (exact square / `sqrtf` at init time; matches Apple Quartz perceptual gamma and simplifies 12-bit linear representation).
  - `uint16_t gSrgb8ToLin12[256]`: $\text{round}\!\left((i / 255.0)^{2.0} \times 4095.0\right)$ (or exact IEC 61966-2-1 sRGB-to-linear blended with $\gamma = 2.0$: using $\gamma = 2.0$ directly avoids sRGB toe over-brightening on dark backgrounds).
  - `uint8_t gLin12ToSrgb8[4096]`: $\text{round}\!\left(\sqrt{k / 4095.0} \times 255.0\right)$.
- **Polarity classification**: Let foreground perceptual luminance be $Y_F = (54 \cdot F_r + 183 \cdot F_g + 19 \cdot F_b) \gg 8 \in [0..255]$ (BT.709 integer weights $54+183+19 = 256$).
  Determine background reference luminance $Y_B \in [0..255]$ in strict precedence order:
  1. If destination pixel is opaque (`d.a == 255`): $Y_B = (54 \cdot d_r + 183 \cdot d_g + 19 \cdot d_b) \gg 8$.
  2. Else if `gState->_hasFontSmoothingBackgroundColor` (set via `CGContextSetFontSmoothingBackgroundColor`, which `AppKit` `NSVisualEffectView` / `NSView` sets from effective `NSAppearance`): $Y_B = Y(\text{smoothingBgColor})$.
  3. Else if `d.a >= 128`: unpremultiply $u_c = \min(255, (d_c \cdot 255 + (d_a \gg 1)) / d_a)$ and take $Y_B = (54 u_r + 183 u_g + 19 u_b) \gg 8$.
  4. Else (`d.a < 128` transparent `IOSurface` / `CALayer` without explicit smoothing bg): infer opposite polarity from foreground luminance: $Y_B = (Y_F > 128) \ ? \ 30 \ : \ 235$.

  Define polarity $p \in \{0 = \text{DarkOnLight } (Y_F \le Y_B), \ 1 = \text{LightOnDark } (Y_F > Y_B)\}$.

#### Polarity-Calibrated Coverage Exponents
To counteract retinal irradiation on Light-on-Dark text while preserving crisp stem density on Dark-on-Light text, precompute **two families of 256-entry `uint8_t` LUTs** across smoothing levels $s \in \{0=\text{Off}, 1=\text{Light}, 2=\text{Medium}, 3=\text{Strong}\}$:

1. **Linear-Space Coverage LUT `gLinearCovLUT[2][4][256]`** (used when `d.a == 255` opaque):
   For raw coverage $a \in [0..255]$, let $t = a / 255.0$:
   $$\hat{t}_{\text{lin}}(t; p, s) = t^{\beta(p, s)}, \qquad \text{where } \begin{cases}
   \beta(0, s) \in \{1.00,\ 0.94,\ 0.88,\ 0.80\} & \text{(Dark-on-Light)} \\
   \beta(1, s) \in \{1.42,\ 1.36,\ 1.32,\ 1.24\} & \text{(Light-on-Dark irradiation damping)}
   \end{cases}$$
   Store $\hat{a}_{\text{lin}} = \text{round}(255.0 \cdot \hat{t}_{\text{lin}})$. The opaque per-pixel inner loop is pure integer math (zero branches, zero floats, SIMD-vectorizable):
   ```c
   uint32_t ca = (gLinearCovLUT[polarity][style][rawCov] * fgA255 + 127u) / 255u;
   uint32_t inv = 255u - ca;
   dst[c].r = gLin12ToSrgb8[(fgLin12_R * ca + gSrgb8ToLin12[d.r] * inv + 127u) / 255u];
   dst[c].g = gLin12ToSrgb8[(fgLin12_G * ca + gSrgb8ToLin12[d.g] * inv + 127u) / 255u];
   dst[c].b = gLin12ToSrgb8[(fgLin12_B * ca + gSrgb8ToLin12[d.b] * inv + 127u) / 255u];
   dst[c].a = 255u;
   ```
   *Sanity check at $t = 0.50$, default Medium `style = 2`*:
   - **Light Mode** ($F=0, B=255$, after $+0.37\,\text{px}$ stem darkening lifts edge $t: 0.50 \to 0.62$): $\hat{t}_{\text{lin}} = 0.62^{0.88} = 0.656 \implies C_{\text{lin}} = 1 - 0.656 = 0.344 \implies C_{\text{sRGB}} = \sqrt{0.344} = 0.586$ (`149/255`) — rich, crisp black-on-white editorial density.
   - **Dark Mode** ($F=255, B=24$, $t = 0.50$): $\hat{t}_{\text{lin}} = 0.50^{1.32} = 0.400 \implies C_{\text{lin}} = 0.400(1.0) + 0.600(0.0088) = 0.405 \implies C_{\text{sRGB}} = \sqrt{0.405} = 0.637$ (`162/255`, a `138/255` contrast step above `24/255` dark chrome, **matching Light Mode's `255 - 149 = 106..135` contrast step without white halo bloom!**).

2. **Analytic sRGB Pre-Blend LUT `gPreBlendSrgbCovLUT[2][4][256]`** (used when `d.a < 255` — **solves `NSVisualEffectView` `d.a == 0` BehindWindow & `0 < d.a < 255` WithinWindow frosted glass!**):
   Using Skia's `SkMaskGamma` closed-form inversion against canonical normalized polarity endpoints $(F_0, B_0) = (0.0, 0.94)$ for $p = 0$ (Light Mode glass) and $(F_1, B_1) = (1.0, 0.12)$ for $p = 1$ (Dark Mode glass):

   $$\alpha_{\text{sRGB}}(t; p, s) = \operatorname{clamp}_{[0,1]}\!\left( \frac{\sqrt{\hat{t}_{\text{lin}}(t; p, s) \cdot F_p^2 + \left(1 - \hat{t}_{\text{lin}}(t; p, s)\right) B_p^2} - B_p}{F_p - B_p} \right)$$

   Store $\hat{a}_{\text{sRGB}} = \text{round}(255.0 \cdot \alpha_{\text{sRGB}})$. When `d.a < 255`, emit **strictly associative premultiplied sRGB Porter-Duff `SrcOver`**:
   ```c
   uint32_t sa = (gPreBlendSrgbCovLUT[polarity][style][rawCov] * fgA255 + 127u) / 255u;
   uint32_t sr = (fgSrgb8_R * sa + 127u) / 255u;
   uint32_t sg = (fgSrgb8_G * sa + 127u) / 255u;
   uint32_t sb = (fgSrgb8_B * sa + 127u) / 255u;
   uint32_t inv = 255u - sa;
   dst[c].a = (uint8_t)(sa + (d.a * inv + 127u) / 255u);
   dst[c].r = (uint8_t)(sr + (d.r * inv + 127u) / 255u);
   dst[c].g = (uint8_t)(sg + (d.g * inv + 127u) / 255u);
   dst[c].b = (uint8_t)(sb + (d.b * inv + 127u) / 255u);
   ```
   Because `CARenderServerCore.c:619` (`blend_src_over_bgra`) applies the identical associative premultiplied sRGB operator against the blurred desktop backdrop, `BehindWindow` (`d.a == 0`) and `WithinWindow` (`0 < d.a < 255`) frosted glass produce the **exact same pixel values** on screen as direct opaque linear-light rendering!

### 4.4 `CGContext`, `Onyx2D`, `CoreText`, and `AppKit` Plumbing Contract

1. **Retire All Three Legacy `_FT` Overrides in `AppKit`**:
   - Remove `O2Font_FT.m`, `KTFont_FT.m`, and `O2Context_builtin_FT.m` from `Frameworks/AppKit/Makefile:282–284`, remove `@"O2Context_builtin_FT"` from `Frameworks/Onyx2D/O2Context.m:38`, and change `Frameworks/AppKit/NSWindow.m:556` to:
     ```objc
     _context = [[O2Context_builtin alloc] initWithSurface:surface flipped:NO];
     ```
   - Every `NSWindow` and every `CGBitmapContextCreate` (including `Alacritty`, `MacVim`, `Hex Fiend`, `CotEditor`, `Dock`, `SystemUIServer`) immediately converges onto the single canonical `O2Context_builtin` + `O2Font_freetype` + `KTFont` stack.
2. **Exact Boolean State Algebra for `CGContext` Font Flags**:
   - `effectiveAntialias = context->_allowsAntialiasing && gState->_shouldAntialias`
   - `effectiveSmooth = effectiveAntialias && context->_allowsFontSmoothing && gState->_shouldSmoothFonts`
   - `effectiveSubpixelPos = effectiveAntialias && context->_allowsFontSubpixelPositioning && gState->_shouldSubpixelPositionFonts && !(context->_allowsFontSubpixelQuantization && gState->_shouldSubpixelQuantizeFonts)`
   - Export Apple SPI `CGContextSetFontSmoothingBackgroundColor(CGContextRef ctx, CGColorRef color)` and `CGContextSetAllowsFontSmoothing(CGContextRef ctx, bool allows)` (imported directly by `Alacritty.app`, verified via `nm -u`!).
   - In `-[NSView _lockFocusInContext:]` (`NSView.m:1910`) and `NSVisualEffectView -drawRect:`, set `CGContextSetFontSmoothingBackgroundColor` according to `[self _isDarkEffectiveAppearance]` (`(0.11, 0.11, 0.13, 1.0)` in Dark Mode; `(0.95, 0.95, 0.96, 1.0)` in Light Mode).
3. **Batched `O2ContextShowGlyphsAtPositions` (Eliminating Per-Glyph Lock Thrash)**:
   - Implement native `O2ContextShowGlyphsAtPositions(O2ContextRef self, const O2Glyph *glyphs, const O2Point *positions, size_t count)` on `O2Context_builtin`, transforming all `positions[i]` by `TextMatrix * CTM` inside a **single** color-conversion setup and per-batch shard lookup. Route both `CGContextShowGlyphsAtPositions` (`CGContext.m:497`), `CTFontDrawGlyphs` (`CTFont.m:1182`), and `CTRunDraw` (`CTLine.m:1673` — using `_positions` instead of y-discarding `_publicAdvances`!) directly to `CGContextShowGlyphsAtPositions`.
4. **Fix `KTFont -setVariation:` -> `CGFontCreateCopyWithVariations`**:
   - In `Frameworks/CoreText/KTFont.m:197`, `-setVariation:` MUST normalize axis keys (accepting both 4-char `OSType` `CFNumberRef` tags like `'wght'`/`'opsz'` from `kCTFontVariationAttribute` and axis name `CFStringRef`s from `kCGFontVariationAxisName`), invoke `CGFontRef varied = CGFontCreateCopyWithVariations(_font, cgVarDict)`, and swap `_font` to `varied` so FreeType `FT_Set_Var_Design_Coordinates` and HarfBuzz `hb_font_set_variations` receive the exact coordinates.
5. **Prevent `1x` Upscaling and `4x` Double-Scaling Across `AppKit` & Real Apps**:
   - **Rule 1 (Single CTM Scale Authority)**: `NSWindow` allocates its `IOSurface` at `(round(framePt.width * S), round(framePt.height * S))` where $S = \text{backingScaleFactor} \in \{1.0, 2.0\}$. `NSView -_lockFocusInContext:` sets the CTM scale to $S$. `NSFont` / `CTFont` ALWAYS remain in **logical points** (`13.0pt`), and `O2Context_builtin` computes `px_size_26_6 = llround(pointSize * |CTM_scale| * 64.0)` (`26.0px` at `2x`). Never pre-multiply `CTFont` point size by `backingScaleFactor` in `AppKit`.
   - **Rule 2 (HiDPI `NSScreen` / `CGDisplayMode` Contract for Third-Party Apps)**: In `NSDisplay.m:715–731` and `NSScreen.m:71`, query logical point dimensions from `CGDisplayModeGetWidth(mode)` (`SLDisplayBounds`) and physical pixel dimensions from `CGDisplayModeGetPixelWidth(mode)`, setting `_backingScaleFactor = pixelWidth / pointWidth` (`2.0` on Retina boot modes) and `[NSScreen frame]` in **logical points**. That ensures `Alacritty` (`winit` + `crossfont`), `MacVim`, and `Hex Fiend` create `2x` `CGBitmapContext` / Metal / OpenGL surfaces with exact `2x` font pixel sizes without double-scaling.

### 4.5 Optical Sizing (`opsz`) & Tracking (`trak`) Table for `.AppleSystemUIFont`

When `CTFontCreateUIFontForLanguage(uiType, size, lang)` or `[NSFont systemFontOfSize:weight:]` creates a system UI font backed by `InterVariable.ttf` (`UPEM = 2048`, `fvar`: `opsz ∈ [14.0..32.0]`, `wght ∈ [100.0..900.0]`):

1. **Default Control Sizes (Fixing `NSFont.m:180–256`)**:
   - `NSRegularControlSize` / `systemFontSize`: **`13.0 pt`**
   - `NSSmallControlSize` / `smallSystemFontSize`: **`11.0 pt`**
   - `NSMiniControlSize`: **`9.0 pt`**
   - `labelFontSize`: **`10.0 pt`**
   - `menuBarFontOfSize:0` / `menuFontOfSize:0`: **`13.0 pt`** (`wght = 600` Semibold for active menu titles / bold roles; `wght = 400` Regular for menu items).
   - Continuous weight mapping (`NSFontWeight` $\in [-1.0, +1.0] \to \text{wght} \in [100, 900]$):
     `UltraLight(-0.80)->200`, `Thin(-0.60)->250`, `Light(-0.40)->300`, `Regular(0.00)->400`, `Medium(+0.23)->500`, `Semibold(+0.30)->600`, `Bold(+0.40)->700`, `Heavy(+0.56)->800`, `Black(+0.62)->900`.

2. **Point-Size $\to$ `InterVariable` `opsz` + Apple `SFNS`-Matched Tracking Curve**:
   Map point size $p$ linearly/clamped onto `InterVariable`'s `opsz` axis: $\text{opsz}(p) = \operatorname{clamp}_{[14.0, 32.0]}(p)$, and interpolate tracking $\Delta_{\text{units}}(p)$ (in `/2048` em units, matching host-measured `SFNS.ttf` `trak` track `0.0`, baked directly into `KTFont` UI-font glyph advances and `CTLine` shaping when no explicit `kCTKernAttributeName` overrides it):

| Point Size (`pt`) | `InterVariable` `opsz` | Tracking $\Delta_{\text{units}}$ (`/2048 em`) | Tracking $\Delta_{\text{em}}$ (`em`) | Advance Delta $\Delta_{\text{pt}}$ (`pt`) | Typical macOS UI Surface |
|---:|---:|---:|---:|---:|---|
| `9.0` | `14.0` | `+38` | `+0.01855` | `+0.1670 pt` | Mini controls, badge captions |
| `10.0` | `14.0` | `+24` | `+0.01172` | `+0.1172 pt` | `labelFontSize`, Dock/status captions |
| `11.0` | `14.0` | `+12` | `+0.00586` | `+0.0645 pt` | `smallSystemFontSize`, sidebar headers, tooltips |
| `12.0` | `14.0` | `0` | `0.00000` | `0.0000 pt` | Compact table cells, secondary labels |
| `13.0` | `14.0` | `-12` | `-0.00586` | `-0.0762 pt` | **`systemFontSize`**, menu bar, menus, push buttons |
| `14.0` | `14.0` | `-22` | `-0.01074` | `-0.1504 pt` | Alert titles, emphasized headers |
| `15.0` | `15.0` | `-32` | `-0.01562` | `-0.2344 pt` | Subheadings |
| `16.0` | `16.0` | `-40` | `-0.01953` | `-0.3125 pt` | Section headers |
| `17.0` | `17.0` | `-52` | `-0.02539` | `-0.4316 pt` | Sheet/panel titles |
| `20.0` | `20.0` | `-46` | `-0.02246` | `-0.4492 pt` | Title 3 (`System Settings` pane headers) |
| `24.0` | `24.0` | `+6` | `+0.00293` | `+0.0703 pt` | Title 2 (Inter `opsz=24` tightens intrinsic sidebearings!) |
| `28.0` | `28.0` | `+18` | `+0.00879` | `+0.2461 pt` | Title 1 |
| `>= 32.0` | `32.0` | `+14 -> 0` | `+0.0068 -> 0` | tapers to `0` at `64pt` | Large Display / About EdenOS hero headings |

*(Note: Above `20pt`, because `InterVariable`'s `opsz` axis `[14..32]` already tightens intrinsic glyph sidebearings at `opsz=24..32` slightly more aggressively than `SFNS` `[17..96]`, capping positive display tracking to `+18/2048` at `28pt` tapering to `0` at `64pt` matches `SF Pro Display` word widths within `< 0.8%`.)*

---

## 5. Proposed Dual-Arch (`arm64` + `amd64`) Rollout Plan & Verification Gate Design

To adhere to EdenOS's bottom-up anti-churn fleet convention (`<= 5` disjoint-path workers, zero cross-slot file collisions), the architecture decomposes cleanly into **4 strictly disjoint work packages**:

### 5.1 Disjoint Build-Slot Work Packages

#### WP-1: `Onyx2D` & `CoreGraphics` Unified Rasterizer, Set-Associative Cache & Dual-Polarity Blitter
- **Owned Paths**: `Frameworks/Onyx2D/**`, `Frameworks/CoreGraphics/**`.
- **Dependencies**: None (foundational Layer 4/5 graphics substrate).
- **Scope**:
  1. Upgrade `Frameworks/Onyx2D/freetype` from `2.13.2` to **FreeType `2.14.3+`** under **FTL** (`_PROVENANCE` + `LICENSES.md` entry), preserving `-DPNG_FOUND=TRUE -DZLIB_FOUND=TRUE` on both `arm64` and `amd64`.
  2. Replace the 512-entry linear cache in `O2Context_builtin.m` with the 4-way set-associative `4096`-slot (`32 MiB`-capped) `O2GlyphCache` keyed by `O2GlyphCacheKey`, with per-`O2Font_freetype` `_faceLock` and monotonic `_uniqueFontID`.
  3. Switch scalable loads to `FT_LOAD_NO_HINTING | FT_LOAD_NO_AUTOHINT | FT_LOAD_NO_BITMAP`, add nearest-`1/4-px` phase rounding respecting `CGContext` subpixel/quantization/antialias flags, and add anisotropic TrueType `FT_Outline_EmboldenXY` stem darkening.
  4. Replace per-pixel `powf()` blending in `O2BlitCachedGlyph` with the 256-entry `gLinearCovLUT` (`d.a == 255`) and `gPreBlendSrgbCovLUT` (`d.a < 255` associative premultiplied `SrcOver`), and export `CGContextSetFontSmoothingBackgroundColor` + `CGContextSetAllowsFontSmoothing` + batched `O2ContextShowGlyphsAtPositions`.
  5. Remove `@"O2Context_builtin_FT"` from `O2Context.m:38`.
- **ABI / Real-App Risk Mitigation**: `Alacritty.app` and `MacVim.app` import `_CGContextSetAllowsFontSmoothing`, `_CGContextSetShouldSmoothFonts`, `_CGContextSetFontSmoothingStyle`, and `_CGContextSetShouldSubpixelPositionFonts` — verify all symbols export cleanly in `CoreGraphics.tbd`/Mach-O on both `arm64` and `amd64`.

#### WP-2: Permissive Metric-Matched System Font Stack & AGPL/GPL Hygiene Cleanup
- **Owned Paths**: `SystemLibrary/Fonts/**`, `tools/stage-p7-fonts.py`, `LICENSES.md` (font rows).
- **Dependencies**: Disjoint from WP-1/3/4 (can run in parallel with WP-1!).
- **Scope**:
  1. Remove all **35 AGPL-3.0 `(URW)++` font files** (`Nimbus*`, `C059*`, `P052*`, `URW*`, `D050000L.ttf`, `Z003*`, `StandardSymbolsPS.ttf`), the 36 redundant static `Inter-*.ttf` / `InterDisplay-*.ttf` files, orphaned `Inter.ttc`, and unstaged `Font Awesome 6 *.otf`.
  2. Vendor and stage 100% permissive fonts into `SystemLibrary/Fonts/TTF/` (`Makefile` installing both `*.ttf` and `*.otf` into `${BUILDROOT}/System/Library/Fonts` on `arm64` and `amd64`): `InterVariable{,-Italic}.ttf` (`OFL-1.1`), `JetBrainsMono{,-Italic}[wght].ttf` (`OFL-1.1`), `DejaVuSansMono{,-Bold}.ttf` (`Vera/Arev`), `SourceSerif4Variable-{Roman,Italic}.ttf` (`OFL-1.1`), `LiberationSans-*` (4, `OFL-1.1`), `LiberationSerif-*` (4, `OFL-1.1`), `LiberationMono-*` (4, `OFL-1.1`), `DejaVuSans{,-Bold}.ttf` (`Vera/Arev`, eliminating external `../raven-planner` dependency), `NotoSansSymbols2-Regular.ttf` (`OFL-1.1`), and `Noto-COLRv1.ttf` (`OFL-1.1`).
  3. Update `O2FontFamilyAlias` (coordinated or table-driven) so `Helvetica`/`Arial` -> `Liberation Sans`, `New York`/`ui-serif` -> `Source Serif 4`, `Menlo`/`SF Mono` -> `JetBrains Mono`, `Apple Color Emoji` -> `Noto Color Emoji`.

#### WP-3: `HarfBuzz` + `ICU 78.3` `CoreText` Engine, `COLRv1` Paint & `fontconfig` Retirement
- **Owned Paths**: `Libraries/HarfBuzz/**` (new, `_PROVENANCE` = `MIT`), `Frameworks/CoreText/**`.
- **Dependencies**: Requires WP-1 (`O2ContextShowGlyphsAtPositions` & `O2Font_freetype` variation copy) and WP-2 (permissive font stack).
- **Scope**:
  1. Vendor HarfBuzz 14.4.x amalgamated build (`harfbuzz.cc`) under `Libraries/HarfBuzz` producing static `libharfbuzz.a` for `arm64` (`-arch arm64`) and `amd64` (`-arch x86_64`) with `-fno-exceptions -fno-rtti -DHB_NO_GLIB -DHB_NO_FREETYPE`.
  2. Link `libharfbuzz.a` and `/usr/lib/libicucore.A.dylib` (`-licucore`) into `Frameworks/CoreText/Makefile`; **delete `KTShaping.m` (2,215 LoC)**, `Frameworks/CoreText/fontconfig`, `Frameworks/CoreText/gperf` (GPLv3), `Frameworks/CoreText/xz`, and `Frameworks/CoreText/gettext-tiny`.
  3. Wire `KTFont -setVariation:` -> `CGFontCreateCopyWithVariations`, implement the Section 4.5 `opsz` + `trak` UI font table in `CTFontCreateUIFontForLanguage`, wire `hb_shape` (OpenType + AAT + `hb_font_set_variations`) + ICU `ubidi_*` (UAX #9) + `uscript_getScript` (UAX #24) + `CTFontCreateForString` per-cluster cascade (with `DejaVuSansMono` before `DejaVuSans` for monospaced parents!) into `CTLine.m`, wire `$O(N)$` ICU `ubrk_open(UBRK_LINE)` into `CTTypesetter.m`, fix `CTRunDraw` & `CTFontDrawGlyphs` to batch via `CGContextShowGlyphsAtPositions` preserving vertical `y` mark offsets, and wire `hb_font_paint_glyph` -> `Onyx2D` for `Noto-COLRv1.ttf`.

#### WP-4: `AppKit` Legacy `_FT` Removal, `CoreText`-Backed Text Drawing & `2x` Retina Display Sync
- **Owned Paths**: `Frameworks/AppKit/**`, `tools/tests/HB-P7-macos-typography-gate.sh` (new gate).
- **Dependencies**: Requires WP-1, WP-2, WP-3.
- **Scope**:
  1. Delete `Frameworks/AppKit/{KTFont_FT.*,O2Font_FT.*,O2Context_builtin_FT.*}` and drop `-lfontconfig -lxml2 -liconv -llzma` from `Frameworks/AppKit/Makefile`.
  2. Update `NSWindow.m:556` to `O2Context_builtin`; fix `NSDisplay.m` / `NSScreen.m` to set `_backingScaleFactor` automatically from `CGDisplayMode` pixel/point ratio; set `CGContextSetFontSmoothingBackgroundColor` in `NSView` / `NSVisualEffectView` from effective `NSAppearance`.
  3. Fix `NSFont.m` macOS control point sizes (`13pt` system, `11pt` small, `10pt` label), preserve `CTFontRef` descriptors/variations/UI-tracking directly inside `NSFont` without name-string stripping, implement `-[NSString boundingRectWithSize:options:attributes:]` + fast-path `NSStringDrawing` via `CTLine` / `CTFramesetter`, and feed `CoreText`-shaped glyph runs & `GPOS` advances into `NSLayoutManager`.

### 5.2 Objective Dual-Arch (`arm64` + `amd64`) Visual & Metric Verification Gate

Extend `tools/tests/HB-P7-font-visual-diff-gate.sh` into **`tools/tests/HB-P7-macos-typography-gate.sh --arch both`** running identical cold-boot `2x` Retina probes on `arm64` (HVF) and `amd64` (TCG) against a host macOS reference JSON/PNG baseline:

1. **Zero `.notdef` & Fallback Audit (`FAIL` if `.notdef > 0`)**:
   - Shape and draw a multi-script + symbol + emoji corpus: Latin (`"System Settings — File Edit View Window Help"`), Menu Shortcuts (`"⌘Q ⌥⌘Esc ⇧⌘3 ⌃⇥ ⌫ ⏎ ⎋"`), Terminal TUI (`"┌──┬──┐ █▓▒░ ⠋⠙⠹⠸⠼⠴⠦⠧⠇⠏"` in `JetBrainsMono`), BiDi (`"EdenOS שלום بالعربية 123"`), and Emoji (`"😀 🚀 ❤️ 👍🏽 👨‍👩‍👧‍👦 🇮🇳"`). Assert `0` glyph ID `0` across all `CTRun`s and assert every terminal TUI + Braille glyph advance equals `JetBrainsMono`'s exact cell width (`±0.01 pt`).
2. **Stem-Width & Dual-Polarity Contrast Symmetry Check (Light Mode, Dark Mode, and `NSVisualEffectView` Frosted Glass)**:
   - Render `"HHHHHHHHHH"` and `"minimum il1I"` at `11pt`, `13pt`, `17pt`, `24pt` `@ 2x` onto: (a) opaque Light (`#F5F5F7`), (b) opaque Dark (`#1C1C1E`), (c) active `BehindWindow` Light frosted glass, and (d) active `BehindWindow` Dark frosted glass (`SkyLightServer` QMP PNG capture).
   - Measure horizontal luminance profiles across vertical stems of `'H'` and `'l'`:
     - **Full-Width at Half-Maximum (FWHM) stem thickness**: Light Mode vs. Dark Mode FWHM at `13pt @ 2x` must match within **`<= 0.25 device px`** (proving zero Light Mode spindliness and zero Dark Mode white-text halo bloom, both on opaque views and over `d.a == 0` frosted glass!).
     - **Host macOS parity**: FWHM and integrated perceptual contrast (`CIELAB ΔL*`) within **`±10%`** of host macOS `CoreText` rendering `InterVariable.ttf` at identical point sizes.
3. **Fractional `1/4-px` Subpixel Spacing Check**:
   - Render `"iiiiiiiiiiiiiiii"` (16 narrow `'i'`s whose unhinted advance at `13pt @ 2x` is non-integer) and measure centroid-to-centroid horizontal distances $\Delta c_k = c_{k+1} - c_k$ from the `2x` PNG grayscale buffer. Assert $\max_k |\Delta c_k - \overline{\Delta c}| \le \mathbf{0.20\,\text{device px}}$ (whereas integer-snapped `>> 6` `O2Context_builtin_FT` fails with `>= 1.0 px` jumps!).
4. **Baseline, Ascender & Descender Zero-Clip Check**:
   - Render `"Ågjpqy|()[]{}"` inside standard `NSTextField`, `NSMenuItem`, `NSTableView` row, and `NSButton` at `11pt` and `13pt @ 2x`; verify non-background ink rows exist below baseline for `'g'/'j'/'p'/'q'/'y'` and above cap-height for `'Å'` with `>= 1 px` margin inside clip bounds.
5. **Color Emoji Chromatic & `arm64`/`amd64` Bit-Exactness Check**:
   - Verify rendered emoji bounding boxes contain `>= 3` distinct non-grayscale chromatic hues (`max(R,G,B) - min(R,G,B) > 40`) centered within `±1.5 px` of `(capHeight / 2)`, and assert offscreen `Onyx2D` RGBA framebuffers on `arm64` and `amd64` have **max channel delta `<= 1/255`** across the entire test suite.
6. **Real Unmodified Universal App Regression Check**:
   - Launch unmodified `Alacritty.app`, `MacVim.app`, and `Hex Fiend.app` on both `arm64` and `amd64`, capture `2x` QMP PNGs, and verify crisp `2x` Retina glyph density (zero `1x`-in-`2x` tiny glyphs, zero `4x` clipped glyphs, zero missing symbols).

---

## 6. Executive Decision Matrix

| Architecture Option | Technical Quality & macOS Fidelity | Performance & Memory Cost | SPDX License Status | Verdict |
|---|---|---|---|---|
| **1. Recommended Architecture:** Upgrade **FreeType 2.14.3+** (`FT_LOAD_NO_HINTING` + anisotropic `FT_Outline_EmboldenXY` + CFF darkener) + **Skia `SkMaskGamma` 256-entry dual-polarity LUTs** (`Onyx2D`) + **HarfBuzz 14.4** (`OT`+`AAT`+`hb-paint` `COLRv1`) + existing **ICU 78.3** (`libicucore`) + **OFL Variable Font Stack** (`InterVariable`, `JetBrainsMono`, `SourceSerif4`, `Liberation`, `DejaVuSansMono`, `Noto-COLRv1`) + **Delete `AppKit/*_FT` & `fontconfig`** | **macOS-Grade (1:1 ABI & Optical Parity).** Solves Light/Dark/Frosted-Glass optical weight symmetry, `1/4-px` subpixel spacing, variable `opsz`+`wght`+`trak`, complex scripts + AAT, `COLRv1` vector emoji, and `2x` Retina real-app compatibility. | **$O(1)$ 4-way cache (`<= 32 MiB`)**, zero per-pixel floats (`~10x` faster blitter), `$O(N)$` line breaking, **`-25.5 MB` smaller disk image**, faster app launch (no `fontconfig` XML scan). | **100% Permissive** (`FTL`, `MIT`, `BSD-3-Clause`, `Unicode-3.0`, `SIL OFL-1.1`, `MPL-2.0`). Eliminates 35 AGPL-3.0 URW fonts & GPLv3 `gperf`! | **RECOMMENDED — Promote WP-1..WP-4 to `ROADMAP.md`** |
| **2. Status Quo + Incremental Patching** (Keep `AppKit/*_FT`, `KTShaping.m`, `fontconfig`, static `Inter*.ttf` & URW fonts; tweak gamma exponents) | **Fails.** Leaves `AppKit` split-brain hijack, broken Indic/AAT/Emoji ZWJ in 2,215-LoC custom shaper, `$O(N^2)$` ASCII line breaker, inactive `.ttf` stem darkening, and `d.a == 0` glass bloom bugs. | High CPU (per-glyph lock + `powf()` + `$O(N^2)$` line break + `fontconfig` startup) and `38.1 MB` bloated font dir. | **Tainted by 35 AGPL-3.0 `(URW)++` fonts & GPLv3 `CoreText/gperf`.** | **REJECTED** (Violates `UPSTREAM-FIRST`, Visual Craft & License Hygiene) |
| **3. Vendor Full Google Skia (`SkCanvas` + `SkParagraph`)** as `CoreGraphics`/`CoreText` backend | High rendering quality, **but** poor `CGContext` PDF/shading/layer/CoreText AAT internals integration without rewriting all of `Onyx2D`. | Massive build & binary bloat (`~1.5M LoC` C++17, `gn` build toolchain, `+18–25 MB` dylib footprint per arch). | Permissive (`BSD-3-Clause`), heavy maintenance burden. | **REJECTED** (Overkill; porting 250-LoC `SkMaskGamma` LUT gives 100% of the text benefit at 0.02% of the cost) |
| **4. Cairo + Pango + Fontconfig** (Linux GTK desktop stack) | **Non-macOS look & incompatible semantics**; Pango depends on `GLib`/`GObject` and X11 `fontconfig` patterns rather than Apple `CTFontDescriptor`/AAT/`trak` semantics. | Pulls `GLib`/`GObject`/`Pixman`/`Cairo` dylibs into every Cocoa process; slower startup. | **LGPL-2.1 (`Pango`, `GLib`, `Cairo`)** — conflicts with EdenOS static/APSL rules. | **REJECTED** (LGPL copyleft + Linux visual feel) |
| **5. Subpixel RGB LCD Rendering (`FT_RENDER_MODE_LCD` / ClearType)** | **Obsolete & broken on composited glass.** Apple removed LCD subpixel AA in macOS 10.14 Mojave because RGB subpixel masks produce severe color fringing on `d.a == 0` translucent `NSVisualEffectView` surfaces, window transforms, and `2x` HiDPI screenshots. | `3x` horizontal bitmap memory & requires two-source/component-alpha compositor changes in `SkyLightServer`. | `FTL` (ClearType patents expired 2019). | **REJECTED** (Matches Windows XP / pre-2018 non-Retina, breaks `SkyLight` frosted glass) |
| **6. Vendor `Apple Color Emoji.ttc` (`sbix`) or `SFNS.ttf` from macOS** | Identical to macOS, **but illegal to redistribute**. | `+197 MB` disk bloat (`188.6 MB` `Apple Color Emoji.ttc` + `8.3 MB` `SFNS.ttf`). | **Proprietary Apple EULA — Strictly Non-Redistributable.** | **REJECTED** (Copyright violation) |
| **7. SheenBidi + `libunibreak` instead of `Libraries/ICU` 78.3** | Good UAX #9 / UAX #14 conformance, but lacks ICU's CLDR locale-tailored break iterators (`Thai`/`CJ` dictionary breaking) that macOS `CoreText` exposes. | Duplicates Unicode character property tables already loaded in RAM via `/usr/lib/libicucore.A.dylib`. | Permissive (`Apache-2.0` / `Zlib`). | **REJECTED** (Violates anti-duplication rule; `ICU 78.3` is already built & loaded) |
