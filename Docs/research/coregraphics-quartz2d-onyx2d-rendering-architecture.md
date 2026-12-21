# EdenOS Research Track #48: Modern `CoreGraphics` (`Quartz 2D` / `Onyx2D`) Rendering Architecture

- **Status:** Research-Only Engineering Memo (Slot #6)
- **Date:** 2026-12-21
- **Target Scope:** `Frameworks/CoreGraphics/**`, `Frameworks/Onyx2D/**` (with clean interfaces to `Libraries/PlutoSVG/plutovg`, `Frameworks/ColorSync`, `contrib/lcms2`, `contrib/pdfium`, and `Frameworks/Accelerate/vImage`)
- **Non-Negotiable Policies Enforced:**
  1. **Dual-Arch Parity (`arm64` + `amd64`):** Identical rendering, ABI layout, and SIMD safety on `arm64` (NEON) and `amd64` (`x86_64` baseline SSE2/SSSE3 with `-mno-avx -mno-avx2 -mno-fma -mno-f16c`; zero AVX/FMA leaks).
  2. **Upstream-First & Zero-GPL/LGPL:** Permissive licenses only (`MIT`, `BSD`, `Apache-2.0`, `Zlib`, `MPL-2.0`, `FTL`). Reuse in-tree `Libraries/` and `contrib/` (`PlutoVG`, `lcms2`, `FreeType`, `PDFium`, `vImage`) without vendoring duplicate copies. Explicitly reject `cairo` (LGPLv2.1/MPL), `poppler` (GPLv2/v3), `ghostscript` (AGPLv3), and `agg` (GPLv2).
  3. **Performance-First, Freedom & Privacy:** Fast CPU/SIMD + zero-copy `IOSurface` paths with low idle RAM; heavy effects (e.g., full-window backdrop blur) stay opt-in / OFF by default; zero network/cloud fetches during ICC profile, PDF, or image processing; zero macOS lockdown enforcement.

---

## Executive Summary

EdenOS's `CoreGraphics` framework (`Frameworks/CoreGraphics/`, compatibility version `64`, current `1965.2.3`) is a thin Apple-ABI wrapper over Cocotron's `Onyx2D` (`Frameworks/Onyx2D/`). While recent Phase 8 tracks landed major foundations—FreeType 2.14.3+ glyph caching (`P8-FONT-1`), `ColorSync` backed by LittleCMS 2.17 (`P8-UX-1`), `PlutoVG` 1.3.3 in `Libraries/PlutoSVG/plutovg` (`P8-HARM-1`), and `PDFium` for `CGPDFDocument`/`CGPDFPage` reading (`P8-IMG-1`)—**the core `Onyx2D` 2D rendering, compositing, color-pipeline, shadow, gradient, and `CGPDFContext` export paths remain largely legacy scalar Cocotron code** with severe correctness bugs, memory leaks, and 10x–1000x performance cliffs.

**Recommended Architecture (Hybrid Upstream Reuse — Zero New Heavy Dependencies):**
1. **Vector Rasterizer & Clip Masks:** Replace `O2Context_builtin`'s Khronos OpenVG Hammersley multi-sample rasterizer (and its 16 MB/clip-phase full-surface `O2Surface` allocations) with **in-tree `Libraries/PlutoSVG/plutovg`'s FreeType `ftgrays` analytic 256-level scanline rasterizer** (`MIT`, pure C, zero per-edge `malloc`, exact subpixel area coverage) coupled with an **8-bit RLE/span clip-mask engine** and fast axis-aligned rect-clip bypass.
2. **28 `CGBlendMode`s, Gradients & Gaussian Shadows:** Fix the 4 formula bugs in `O2argb32f.m` (`ColorDodge`, `ColorBurn`, `SoftLight`, `PlusDarker`), unlock 8-bit integer NEON/SSE2 SIMD span compositors for all Porter-Duff + common PDF blend modes (eliminating the dead-code dispatch bug in `O2Context_builtin.m:2585-2595`), replace `CGGradient.m`'s catastrophic **per-pixel `CGContextFillRect(1x1)` loop** with span-based 1024-entry LUT gradient paints, bound transparency layers to `rect`, fix the `O2Surface` shadow leak, and accelerate separable alpha-only Gaussian shadow blur via `vImage` (`P8-ACCEL-3`) / SIMD.
3. **Color-Managed Pipeline (`Display P3` / ICC):** Wire `O2ColorSpace` and `O2Paint_image` directly to in-tree **`ColorSync` (`contrib/lcms2` 2.17, `MIT`)** with a **zero-overhead identity bypass** when `srcSpace == dstSpace` and a **3x3 matrix + 1D TRC LUT fast path** for 60 Hz `sRGB <-> Display P3` UI rendering, reserving full `lcms2` transforms for arbitrary ICC profiles, CMYK, and `CGColorRenderingIntent`.
4. **Vector `CGPDFContext` & Zero-Copy `CGBitmapContext`:** Upgrade in-tree clean-room `O2PDFContext` (already supporting PDF 1.7, AES-128 encryption, Tagged PDF, links/destinations) rather than vendoring `libharu`, adding `/ExtGState` (`/CA`/`/ca`/`/BM`), vector `/Shading`, `/SMask` alpha image export with un-premultiplication, proper `CGPDFContextSetOutline` tree serialization, glyph-position `TJ`/`Td` emission, per-page streaming, and `hb-subset` (`MIT`, once `P8-FONT-3` lands HarfBuzz 14.4) for TrueType/OpenType font subsetting. Keep `CGPDFDocument`/`CGPDFPage` exclusively on already-staged `PDFium` (`Apache-2.0`, `P8-IMG-1`). Add `IOSurface`-backed zero-copy `CGBitmapContext`, copy-on-write `CGBitmapContextCreateImage`, and `float16` / `RGB10A2` / `AlphaFirst` pixel formats.

---

## 1. Current EdenOS `CoreGraphics` + `Onyx2D` Audit (`file:line` Inventory)

### 1.1 Path, Geometry Rasterization & Clipping

| Subsystem | Exact `file:line` | Current State & Bottlenecks / Bugs |
|---|---|---|
| **Build & Linkage** | `Frameworks/CoreGraphics/Makefile:1-50`, `Frameworks/Onyx2D/Makefile:1-90` | `CoreGraphics` links `Onyx2D`, `ColorSync`, `Foundation`, `CoreFoundation` (upward-links `SkyLight`). `Onyx2D` links `libjpeg`, `libpng`, `libtiff`, `libfreetype`, `libpdfium`, `-lz`. Does **not** link `plutovg`, `ColorSync`/`lcms2`, or `Accelerate`/`vImage`. |
| **Scanline Rasterizer** | `Frameworks/Onyx2D/O2Context_builtin.m:1688-2425` | Uses Khronos OpenVG 1.0.1 Reference Implementation Hammersley multi-sample rasterizer (`radicalInverseBase2` at `1740`), **not** analytic area coverage. Calls `NSZoneMalloc` per edge (`1717`), allocates per-edge `samples` array on AET entry (`2068`), and allocates per-span `CoverageNode` (`2380`). Zero SIMD (no NEON, no SSE2). |
| **Clipping Architecture** | `Frameworks/Onyx2D/O2Context_builtin.m:355-460`, `O2ClipMask.h` (98B), `O2ClipMask.m` (0B) | `O2ClipMask.{h,m}` are empty stubs. In `clipToState:` (`387-460`), **any** non-empty clip—even a single axis-aligned `CGContextClipToRect`—allocates a full-surface 32bpp `O2Surface` (`maskSurface`: **16 MB** at 2560x1600) plus a full nested `O2Context_builtin` (`_clipContext`). Each additional clip phase (`i > 0`, lines `415-452`) allocates **another** full-surface `phaseSurface` + `O2Context_builtin` and multiplies pixels scalarly (`msk[x].a * ph[x].a / 255`). |
| **Clip Mask Stack Hazard** | `Frameworks/Onyx2D/O2Context_builtin.m:317-353` | `O2RenderClipMaskSurface` calls `__builtin_alloca(width * sizeof(O2argb8u))` (stack-overflow risk on wide surfaces) and loops over the entire surface height/width even outside the clip mask `rect`. `O2ContextClipViewportToPath` (`278-290`) ignores `O2ClipPhaseMask` (`378`). |
| **Path Geometry & Booleans** | `Frameworks/CoreGraphics/CGPath.m:74, 230-256, 387, 563, 770, 919`, `CGPathOps.m:1-755`, `Frameworks/Onyx2D/VGPath.m:281, 452, 515, 611` | `CGPath.m` implements `CGPathContainsPoint` (`74`), `CGPathAddRoundedRect`/`CreateWithRoundedRect` (`230-256`), `CGPathApplyWithBlock` (`387`), `CGPathCreateCopyByDashingPath` (`563`), `CGPathCreateCopyByStrokingPath` (`770`), `CGPathIntersectsPath` (`919`). `CGPathOps.m` implements all macOS 13+ boolean ops (`Union`, `Intersect`, `Subtract`, `SymmetricDifference`, `Normalize`, `SeparateComponents`) via polygonal flattening (`F111_FLATTEN = 0.01`). `O2Context.m:287-289` leaves `replacePathWithStrokedPath` as `O2UnimplementedFunction()`. |
| **Clip Bounding Box** | `Frameworks/Onyx2D/O2Context.m:635-663` | `O2ContextGetClipBoundingBox` intersects `gState clipBoundingBox` with surface bounds and returns exact vs `O2RectIntegral` depending on `shouldAntialias && allowsAntialiasing`. |

### 1.2 Blend Modes, Transparency Layers & Shadows

| Subsystem | Exact `file:line` | Current State & Bottlenecks / Bugs |
|---|---|---|
| **28 `CGBlendMode` Dispatch** | `Frameworks/Onyx2D/O2Context_builtin.m:2439-2598`, `O2argb8u.m:1-318`, `O2argb32f.m:148-716` | All 28 Apple `CGBlendMode` values (`0..27`) are wired to `O2BlendSpan*_ffff` in `O2argb32f.m`. **Dead 8-bit fast paths:** `O2argb8u.m` implements `Clear_8888`, `SourceIn_8888`, `XOR_8888`, `PlusLighter_8888`, but `O2Context_builtin.m:2585-2595` tests `else if (self->_blend_argb32f_PRE != NULL)` **before** `self->_blend_argb8u_PRE`, making all 4 dead code. Only `Normal` and `Copy` take the 8-bit path; the other **26 modes** convert every span to `float32` (`16 B/px`), run scalar C, and convert back. |
| **Blend Formula Bugs** | `Frameworks/Onyx2D/O2argb32f.m:254-265, 333, 352, 390, 688` | 1. **`ColorDodge` (`333`):** Missing `MIN(1.0f, ...)` clamp on `dc / (1.0f - sc)` -> produces values `> 1.0`, violating premultiplied `C <= A`.<br>2. **`ColorBurn` (`352`):** Missing `MAX(0.0f, ...)` clamp on `1.0f - (1.0f - dc) / sc` -> produces negative channel values.<br>3. **`SoftLight` (`390`):** Uses Pegtop `(1 - 2*sc)*dc^2 + 2*sc*dc` instead of Apple/PDF 1.7 piecewise `D(x)` (`x <= 0.25 ? ((16x-12)x+4)x : sqrt(x)`).<br>4. **`PlusDarker` (`688`):** Computes unpremultiplied `bc = dc + sc - 1.0f` without clamping `[0,1]` via `O2BlendComposite`, diverging from Apple `R = MAX(0, 1 - ((1 - D) + (1 - S)))`.<br>5. **`O2BlendSetLum` (`254-265`):** Unguarded division by `(l - mn)` and `(mx - cur)` can produce `NaN`/`Inf` at black/white boundaries. |
| **Transparency Layers** | `Frameworks/Onyx2D/O2Context_builtin.m:176-272` | `beginTransparencyLayerWithRect:` (`193-197`) **ignores `rect`** and allocates a full-surface `O2Layer` (`[self size]`). |
| **Shadow Leak & Blur Perf** | `Frameworks/Onyx2D/O2Context_builtin.m:240, 254`, `O2Surface.m:1293-1355`, `O2GraphicsState.m:532-553`, `O2Context.m:1251, 1415` | 1. **Memory leak:** `O2Context_builtin.m:240, 254` call `[self createSurfaceWithWidth:...]` (+1 retain) for `shadow` and **never release it**.<br>2. **131 MB RAM blowup:** `O2SurfaceGaussianBlur` (`O2Surface.m:1293-1355`) allocates **two full-surface `O2argb32f` buffers** (`32 * W * H` bytes = 131 MB at 2560x1600), blurs all 4 RGBA channels instead of alpha-only, and calls `O2SurfaceWriteSpan_largb32f_PRE(self, i, j, &sum, 1)` **one pixel at a time**.<br>3. **CTM bug:** `O2GraphicsState.m:532-543` stores raw `offset`/`blur` (`sigma = blur * 0.469f`) without transforming by CTM, and `endTransparencyLayer` (`248, 261`) draws the shadow via `O2ContextDrawImage` under the current CTM.<br>4. **Per-draw overhead:** `O2Context.m:1251, 1415` wraps every shadowed draw call in a full-surface transparency layer, triggering the leak and 131 MB blur on every shadowed shape/image. |

### 1.3 Gradients, Shadings & Patterns

| Subsystem | Exact `file:line` | Current State & Bottlenecks / Bugs |
|---|---|---|
| **`CGGradient` Per-Pixel Cliff** | `Frameworks/CoreGraphics/CGGradient.m:80, 154-282` | **Catastrophic bottleneck:** Diagonal linear (`197-205`), all radial (`212-253`), and all conic (`259-282`) gradients evaluate the gradient in C **pixel-by-pixel** and invoke `CGContextSetFillColor` + `CGContextFillRect(ctx, CGRectMake(x, y, 1, 1))` **for every single pixel** (a 500x500 radial gradient triggers 250,000 full path/rasterizer invocations!). Also `CGGradientCreateWithColors` (`80`) logs `"color spaces don't match, conversion not implemented"` and zeroes mismatched stops. Bypasses `O2Paint_axialGradient` / `O2Paint_radialGradient` completely. |
| **Shading Ramp** | `Frameworks/Onyx2D/O2Paint_ramp.m:73-102` | `// FIXME: This assumes range=0..1, we need to map this to the functions range` (`102`); only handles Monochrome/RGB/CMYK (`73-88`). |
| **Patterns** | `Frameworks/Onyx2D/O2Paint_pattern.m:37, 46, 55`, `O2Context_builtin.m:467-490`, `O2Image.m:1388-1410` | `O2Paint_pattern.m` hardcodes `kO2PatternTilingNoDistortion` (`37, 46`) and `kO2PatternTilingConstantSpacing` (`55`), ignoring the pattern's configured tiling mode. `paintFromColor` (`O2Context_builtin.m:467-490`) re-rasterizes the pattern callback into a brand-new `O2Surface` on **every** `drawPath:` call with zero tile caching. |
| **Image Resampling** | `Frameworks/Onyx2D/O2Image.m:1079-1085, 1158-1231`, `O2Paint_image.m:172, 202` | **Bug:** `bicubic_largb8u_PRE` (`O2Image.m:1079-1085`) swaps green and blue (`result.b = cubic_8(a.g, ...); result.g = cubic_8(a.b, ...)`). Positive: `O2ImageHighQuality_largb8u_PRE` (`1158-1231`) has host-verified (`out/F36`) 24-bit fixed-point weights. `O2Paint_image.m:172, 202` has FIXMEs where `interpolationQuality` is ignored on some paths. |

### 1.4 Color Spaces & Color Management

| Subsystem | Exact `file:line` | Current State & Bottlenecks / Bugs |
|---|---|---|
| **`ColorSync` / `lcms2` Core** | `Frameworks/CoreGraphics/CGColorConversionInfo.m:1-260`, `CGColorSpace.m:765`, `CGICCProfiles.inc` (1.26 MB), `contrib/lcms2` (`LCMS_VERSION 2170`) | `P8-UX-1` landed LittleCMS 2.17 (`MIT`) behind `Frameworks/ColorSync/`. `CGColorConversionInfo` already converts 8/10/16/32-bit buffers via `ColorSyncTransformConvert`. `CGColorSpace` validates arbitrary ICC data via `ColorSyncProfileCreate` (`765`) and implements `Display P3`, `ExtendedSRGB`, `ExtendedLinearSRGB`, `PQ`, `HLG`, `GenericGrayGamma2_2`, `GenericCMYK` metadata queries (`IsWideGamutRGB`, `UsesExtendedRange`, `IsHDR`, `CopyICCData`). |
| **`O2ColorSpace` Bypasses `lcms2`** | `Frameworks/Onyx2D/O2ColorSpace.m:29-32, 167-210, 216-225, 273-412`, `O2Color.m:236-336` | **Critical gap:** `O2ColorSpaceConvertComponents` (`273-412`) **completely bypasses `ColorSync`/`lcms2`**. It uses hardcoded D65 3x3 matrices (`sRGBToP3Linear`/`P3TosRGBLinear`, `216-225`), naive `(1-c)(1-k)` CMYK->RGB (`313-321`), ignores `CGColorRenderingIntent` (no parameter), returns `NO` for arbitrary ICC profiles (`kO2ColorSpaceProfileUnknown`, `371-373`), and uses a mutex-locked linear-scan global table `sProfileEntries` (`29-32`). |
| **Unconverted `CGImage` Drawing** | `Frameworks/Onyx2D/O2Context_builtin.m:492-517`, `O2Paint_image.m` | Solid fill/stroke colors call `O2ColorSpaceConvertComponents`, but **`O2Paint_image` never converts `CGImage` pixels from the image's `CGColorSpace` to the destination `CGBitmapContext` color space** (e.g., drawing a Display P3 photo into an sRGB bitmap context copies raw P3 bytes unchanged, washing out colors). |

### 1.5 `CGBitmapContext`, `CGLayer`, `CGImage`, `CGPDFContext` & `CGPDFDocument`

| Subsystem | Exact `file:line` | Current State & Bottlenecks / Bugs |
|---|---|---|
| **Pixel Formats & `CGBitmapContext`** | `Frameworks/CoreGraphics/CGBitmapContext.m:23`, `Frameworks/Onyx2D/O2Surface.m:880, 1138`, `O2Image.m:177-180, 716-760, 915-937` | Supports 8-bit (`RGBA8`/`BGRA8`/`ARGB8`/`ABGR8`/`BGRX`/`XRGB`/`RGB888`/`BGR888`/`G8`/`GA88`/`A8`/`CMYK8888`), 16-bit (`RGBA64`, `G16`, `CMYK64`), 32-bit float (`argb32f`, `G32f`, `CMYK32f`). **Gaps & bugs:**<br>- **Float16 (`bpc=16` + `kCGBitmapFloatComponents`)** rejected at `CGBitmapContext.m:23`.<br>- **10-bit `RGB10A2`** unsupported.<br>- **Non-premultiplied `kCGImageAlphaFirst`** falls through to `break` at `O2Image.m:177-180` and `O2Surface.m:880` (fails init).<br>- **`O2ImageRead_CMYK8888_to_argb8u` (`O2Image.m:915-937`):** sets `result.a = 1` (nearly invisible!) and swaps `m` and `y` channels.<br>- **`O2ImageRead_RGBA64*_to_argb32f` (`O2Image.m:716-760`):** quantizes 16-bit samples down to 8-bit (`shortToFloat8`), losing wide-gamut precision.<br>- **`O2ImageCreateWithImageInRect` (`O2Image.m:516-540`):** byte-by-byte copy loop with no bounds clamping against `_width - x` / `_height - y` (OOB read risk).<br>- **`O2ImageCreateWithMaskingColors` (`O2Image.m:461-464`):** `O2UnimplementedMethod(); return nil;`.<br>- **`O2SurfaceCreateImage` (`O2Surface.m:1138`):** always deep-copies the entire pixel buffer instead of copy-on-write.<br>- **Zero `IOSurface` zero-copy path:** `CGRenderingBufferProvider.m` exists, but `CGBitmapContext`/`O2Surface` has no `IOSurface` lock/unlock backing path. |
| **`CGPDFDocument` / `CGPDFPage`** | `Frameworks/Onyx2D/O2PDFDocument.m:88`, `O2PDFPage.m:254-305` | **Already backed by `PDFium` (`P8-IMG-1`, `Apache-2.0`)** via `FPDF_LoadMemDocument64` and `FPDF_RenderPageBitmap`. Minor optimization: scalar premultiply loop at `O2PDFPage.m:281-297` can use SIMD/vImage. |
| **`CGPDFContext` Export** | `Frameworks/Onyx2D/O2PDFContext.m:323-484, 637-719, 893-1017, 1052-1053, 1114, 1195-1198`, `O2Font+PDF.m:149-336`, `O2Image+PDF.m:74-182`, `CGPDFContext.m:187-209` | Already has PDF 1.7 header, AES-128/RC4 encryption, Tagged PDF (`BDC`/`EMC`), URL links & named destinations, `Identity-H` + `ToUnicode` CMap, and JPEG `DCTDecode` passthrough. **Critical gaps:**<br>1. **Zero `/ExtGState` emission (`O2PDFContext.m:893-1017`):** `/CA`, `/ca` (alpha), and `/BM` (blend mode) are never written—transparency and blend modes vanish in exported PDFs.<br>2. **Zero font subsetting (`O2Font+PDF.m:149-156`):** Embeds the entire raw TTF file (5–20 MB per CJK/system font).<br>3. **Broken text positioning (`O2PDFContext.m:1052-1053`):** `// FIXME: use advances if not null` — ignores glyph advances/positions (breaks `CoreText` kerning/layout).<br>4. **Dropped image alpha (`O2Image+PDF.m:111-153`):** `/SMask` is a commented-out `FIX`; hardcodes 3-byte RGB without un-premultiplying premultiplied RGB (dark fringes) and breaks Gray/CMYK/16-bit images.<br>5. **No `clipToMask` (`O2PDFContext.m:1003-1013` `#if 0`), no transparency layers (`/Group << /S /Transparency >>`), no `drawLayer:inRect:` (`1114`), no vector `/Shading` for `CGGradient`.**<br>6. **Type-confusion bug in `CGPDFContextSetOutline` (`CGPDFContext.m:187-191`):** casts `CFDictionaryRef` directly to `(O2PDFObject *)` instead of building a PDF `/Outlines` indirect-object tree.<br>7. **No per-page streaming (`O2PDFContext.m:1195-1198`):** commented out; entire multi-page PDF accumulates in RAM until `close`. |

---

## 2. Apple / macOS First-Principles Mechanics

### 2.1 Premultiplied Alpha & Exact Formulas for All 28 `CGBlendMode`s

Quartz 2D composites in **premultiplied alpha** space: source $(S_r, S_g, S_b, \alpha_s)$ where $S_c = \alpha_s C_s$, destination $(D_r, D_g, D_b, \alpha_d)$ where $D_c = \alpha_d C_d$, and global context alpha $\alpha_g$ multiplies $S$ before blending ($S' = \alpha_g S$, $\alpha'_s = \alpha_g \alpha_s$).

#### Group A: PDF 1.7 Separable & Non-Separable Blend Modes (Enum `0..15`)
Using the Porter-Duff / PDF 1.7 generalized compositing equation (ISO 32000-1 §11.3.5):
$$\alpha_o = \alpha_s + \alpha_d (1 - \alpha_s)$$
$$C_{o,\text{pre}} = (1 - \alpha_d) S + (1 - \alpha_s) D + \alpha_s \alpha_d \, B(C_s, C_d)$$
where $C_s = S/\alpha_s$ and $C_d = D/\alpha_d$ (avoiding division when $\alpha_s = 0$ or $\alpha_d = 0$ by algebraic premultiplied simplification where possible):

| Enum | `CGBlendMode` | Exact Blend Function $B(c_s, c_d)$ (Unpremultiplied $[0,1]$) |
|---|---|---|
| 0 | `Normal` | $c_s$ (reduces directly to $S + D(1 - \alpha_s)$) |
| 1 | `Multiply` | $c_s \cdot c_d$ (premult: $S \cdot D + S(1-\alpha_d) + D(1-\alpha_s)$) |
| 2 | `Screen` | $c_s + c_d - c_s c_d$ (premult: $S + D - S \cdot D$) |
| 3 | `Overlay` | $\text{HardLight}(c_d, c_s)$: $c_d \le 0.5 \;?\; 2 c_s c_d : 1 - 2(1-c_s)(1-c_d)$ |
| 4 | `Darken` | $\min(c_s, c_d)$ |
| 5 | `Lighten` | $\max(c_s, c_d)$ |
| 6 | `ColorDodge` | $c_d = 0 \;?\; 0 : (c_s = 1 \;?\; 1 : \min(1,\; c_d / (1 - c_s)))$ |
| 7 | `ColorBurn` | $c_d = 1 \;?\; 1 : (c_s = 0 \;?\; 0 : 1 - \min(1,\; (1 - c_d) / c_s))$ |
| 8 | `SoftLight` | $c_s \le 0.5 \;?\; c_d - (1 - 2c_s) c_d (1 - c_d) : c_d + (2c_s - 1)(D(c_d) - c_d)$, where $D(x) = x \le 0.25 \;?\; ((16x - 12)x + 4)x : \sqrt{x}$ |
| 9 | `HardLight` | $c_s \le 0.5 \;?\; 2 c_s c_d : 1 - 2(1-c_s)(1-c_d)$ |
| 10 | `Difference` | $|c_d - c_s|$ |
| 11 | `Exclusion` | $c_s + c_d - 2 c_s c_d$ |
| 12 | `Hue` | $\text{SetLum}(\text{SetSat}(c_s, \text{Sat}(c_d)), \text{Lum}(c_d))$ |
| 13 | `Saturation` | $\text{SetLum}(\text{SetSat}(c_d, \text{Sat}(c_s)), \text{Lum}(c_d))$ |
| 14 | `Color` | $\text{SetLum}(c_s, \text{Lum}(c_d))$ |
| 15 | `Luminosity` | $\text{SetLum}(c_d, \text{Lum}(c_s))$ |

For non-separable modes (`12..15`), $\text{Lum}(C) = 0.3 R + 0.59 G + 0.11 B$, $\text{Sat}(C) = \max(R,G,B) - \min(R,G,B)$, and `ClipColor(C)` MUST guard $(l - n) > \epsilon$ and $(x - l) > \epsilon$ before dividing.

#### Group B: Porter-Duff & Apple Extended Blend Modes (Enum `16..27`)
Applied directly to premultiplied tuples $S, D$ (including $\alpha$ channel):
- `16 Clear`: $R = 0$
- `17 Copy`: $R = S$
- `18 SourceIn`: $R = S \cdot \alpha_d$
- `19 SourceOut`: $R = S \cdot (1 - \alpha_d)$
- `20 SourceAtop`: $R = S \cdot \alpha_d + D \cdot (1 - \alpha_s)$
- `21 DestinationOver`: $R = S \cdot (1 - \alpha_d) + D$
- `22 DestinationIn`: $R = D \cdot \alpha_s$
- `23 DestinationOut`: $R = D \cdot (1 - \alpha_s)$
- `24 DestinationAtop`: $R = S \cdot (1 - \alpha_d) + D \cdot \alpha_s$
- `25 XOR`: $R = S \cdot (1 - \alpha_d) + D \cdot (1 - \alpha_s)$
- `26 PlusDarker` (Apple Quartz 2D): $R = \max(0,\; 1 - ((1 - D) + (1 - S))) = \max(0,\; S + D - 1)$ per premultiplied channel, clamped to $[0, 1]$ (with $\alpha_o = \min(1, \alpha_s + \alpha_d)$ when composited with coverage).
- `27 PlusLighter` (Apple Quartz 2D): $R = \min(1,\; S + D)$ per premultiplied channel.

#### Alpha-Mask Clipping & Transparency Layer Isolation
- **`CGContextClipToMask(ctx, rect, mask)`:** If `mask` is an image mask (`CGImageIsMask == true`), grayscale value `0.0` (black) maps to opaque (`1.0`) and `1.0` (white) maps to transparent (`0.0`) after applying the `Decode` array; if `mask` is a regular `CGImage`, its alpha channel is used directly (or luminance if opaque grayscale). Pixels outside `rect` are clipped to `0`.
- **`CGContextBeginTransparencyLayerWithRect(ctx, rect, auxInfo)`:** Allocates an offscreen buffer sized to the **intersection of `rect` (transformed to device space) and the current clip bounding box** (expanded by shadow offset + $3\sigma$ blur radius if a shadow is active—NOT the full context surface). Inside the layer: global alpha resets to `1.0`, blend mode resets to `Normal`, shadow is temporarily disabled (so inner shapes do not cast shadows onto each other), and on `CGContextEndTransparencyLayer` the entire isolated buffer is composited once into the parent with the saved global alpha, blend mode, and shadow.

### 2.2 CTM, Line Dash/Join/Cap, Fill Rules & `CGPath` Exactness
- **Miter Limit:** Apple Quartz 2D computes $\text{miterLength} / \text{lineWidth} = 1 / \sin(\theta / 2)$ (default `miterLimit = 10.0`). When exceeded, the join falls back to `kCGLineJoinBevel` (never truncated to a partial miter).
- **Zero-Length Dashed Caps:** A zero-length dash segment (`length == 0`) with `kCGLineCapRound` draws a filled circle of diameter `lineWidth`; with `kCGLineCapSquare` it draws a `lineWidth x lineWidth` oriented square; with `kCGLineCapButt` it draws nothing. `CGPathCreateCopyByStrokingPath` must preserve these exact rules.
- **Shadow CTM Semantics:** `CGContextSetShadowWithColor(ctx, offset, blur, color)` captures `offset` in **base/device space** (unaffected by subsequent `CGContextRotateCTM`/`ScaleCTM` on macOS, except the initial base-to-device Retina scale factor). Blur radius $b$ maps to a Gaussian kernel with $\sigma \approx b / 2.0$ (or $b \cdot 0.469$ as measured on host) truncated at $\lceil 3\sigma \rceil$, applied strictly to the **alpha channel** and tinted by `shadowColor`.
- **Antialiasing & Interpolation:** `shouldAntialias` (gState, default `YES`) AND `allowsAntialiasing` (context-level override, default `YES`) both must be true to enable subpixel AA; when off, edges snap to pixel centers. `interpolationQuality`: `None` (nearest-neighbor), `Low` (bilinear), `Medium` (host-verified 2-tap / mipmap downscale), `High` (bicubic/Lanczos-2 or host-verified `O2HighWeights`).

### 2.3 Color Management & Wide-Gamut Display P3 (Zero 60 Hz Penalty)
macOS renders natively into `Display P3` or `sRGB` `CGBitmapContext` / `IOSurface` targets while apps freely mix `DeviceRGB`, `sRGB`, `Display P3`, `ExtendedLinearSRGB`, `GenericGrayGamma2_2`, `GenericCMYK`, and embedded ICC profiles on `CGColor`, `CGGradient`, and `CGImage`.
- **3-Tier Fast-Path Architecture:**
  1. **Tier 0 — Identity Bypass (0 ns):** Pointer/tag equality check (`srcSpace->profileTag == dstSpace->profileTag`, or `DeviceRGB` matched to destination RGB surface). Skips all conversion. Covers >90% of 60 Hz UI drawing.
  2. **Tier 1 — Analytic Matrix + 1D LUT Fast Path (~1–2 cycles/px SIMD):** Precomputed 256-entry sRGB/P3 EOTF (`u8 -> linear f32` or `u16`), 3x3 chromatic-adaptation/gamut matrix (`sRGB <-> Display P3` D65), and 4096-entry OETF (`linear -> u8`), vectorized with NEON / SSE2. Used for all standard RGB spaces (`sRGB`, `Display P3`, `GenericRGB`, `LinearSRGB`, `ExtendedSRGB`).
  3. **Tier 2 — Full `ColorSync` / `lcms2` Transform (Cached by `(srcSpaceID, dstSpaceID, intent)`):** Handles arbitrary embedded ICC profiles (v2/v4, CLUT/A2B0/B2A0), CMYK (`GenericCMYK`, SWOP/FOGRA), Lab, and all 4 `CGColorRenderingIntent` values (`Perceptual`, `RelativeColorimetric`, `Saturation`, `AbsoluteColorimetric`). Transforms are cached in a lock-free/RW-locked LRU cache (64 entries) so `cmsCreateTransform` never runs per-draw.

### 2.4 Vector `CGPDFContext` (PDF 1.7 Export)
Unmodified macOS apps (`AppKit` `NSPrintOperation` / "Save as PDF", `PDFKit`, `WebKit`) expect `CGPDFContext` to emit crisp, compact, searchable PDF 1.7 (ISO 32000-1) streams:
- **Page Lifecycle & Coordinate System:** Bottom-left origin in 72 dpi points (`MediaBox`, `CropBox`, `BleedBox`, `TrimBox`, `ArtBox`). Per-page content stream flushed to `CGDataConsumer` on `CGPDFContextEndPage` so 500-page documents use $O(1)$ RAM.
- **Graphics State (`/ExtGState`):** Deduplicated `/GSn` resource dictionaries emitting `/CA` (stroke alpha), `/ca` (fill alpha), `/BM` (PDF blend mode name: `/Normal`, `/Multiply`, ..., `/Luminosity`), `/AIS false`.
- **Vector Gradients & Transparency Layers:** `CGContextDrawLinearGradient` -> `/ShadingType 2` (Axial) and `CGContextDrawRadialGradient` -> `/ShadingType 3` (Radial) with `/FunctionType 3` (Stitching) of `/FunctionType 2` (Exponential) functions (zero rasterization!). `CGContextBeginTransparencyLayer` -> Form XObject (`/Subtype /Form`) with `/Group << /S /Transparency /CS /DeviceRGB /I true >>`.
- **Fonts & Searchable Text:** TrueType/OpenType subsetting via `hb-subset` (keeping only referenced GIDs + required SFNT tables: `head`, `hhea`, `hmtx`, `maxp`, `loca`, `glyf`/`CFF `, `cmap`, `post`, `name`), `Type0` + `CIDFontType2` with `Identity-H`, `/W` widths array, and `/ToUnicode` CMap mapping GID -> UTF-16BE. Emit `showGlyphs:positions:` / `advances:` via `Td`/`Tm` and `TJ` kerning arrays so `CoreText` layout prints identically.
- **Images:** Preserve JPEG (`DCTDecode`), Flate-compress (`FlateDecode` + PNG predictor `12` / `15`) un-premultiplied RGB/Gray/CMYK streams, and emit alpha channels as separate 8-bit `DeviceGray` `/SMask` streams.
- **Annotations & Outlines:** `CGPDFContextSetURLForRect` (`/Subtype /Link` + `/A << /S /URI ... >>`), `CGPDFContextAddDestinationAtPoint` / `SetDestinationForRect`, and `CGPDFContextSetOutline` converting Apple's `CFDictionaryRef` (`kCGPDFOutlineTitle`, `kCGPDFOutlineDestination`, `kCGPDFOutlineChildren`) into a linked `/Outlines` indirect-object tree.

---

## 3. Upstream Open-Source Evaluation (Permissive Only — Dual-Arch `arm64` + `amd64`)

### 3.1 2D Vector Rasterizer & Compositor Comparison

| Candidate | Repo & Version | License | Binary Size (stripped) | C/C++ ABI | `arm64` NEON + `amd64` SSE2-Only Safety | Coverage of Quartz 2D Needs | Verdict |
|---|---|---|---|---|---|---|---|
| **1. In-Tree `PlutoVG`** (`Libraries/PlutoSVG/plutovg`) | `sammycage/plutovg` **v1.3.3** (already in-tree!) | `MIT` | **~95 KB** (939 KB C source) | Pure C99 | **100% safe:** Uses only `__SSE2__` for `memfill32`; zero AVX/FMA, zero JIT, zero C++ runtime. | Analytic `ftgrays` 256-level AA rasterizer, span buffers, dashes/joins/caps, 1024-LUT linear/radial gradients, 12 Porter-Duff ops. **Missing:** 16 PDF blend modes, wide-gamut/16f/32f, shadows, ICC. | **REUSE** its `ftgrays` rasterizer & span architecture directly! |
| **2. `Blend2D`** | `blend2d/blend2d` **v0.21.3** | `Zlib` | ~1.4 MB (w/ `asmjit`) | C + C++17 | **High risk on `amd64` TCG / `arm64`:** Primary speed comes from `asmjit` runtime JIT (allocates `RWX` / `W^X` pages, complex on EdenOS Mach VM + QEMU TCG). `BLEND2D_NO_JIT=1` falls back to scalar/partial SIMD without full feature parity. | Analytic rasterizer, gradients, 28+ blend modes (incl. PDF modes). **Missing:** ICC/Display P3, 16f/32f float surfaces, `CGShading` callbacks, shadows. | **REJECT** (JIT `W^X` complexity + `amd64` TCG overhead + C++17 weight). |
| **3. `ThorVG`** | `thorvg/thorvg` **v1.1.0** | `MIT` | ~350–600 KB | C++14 (C API) | **Partial:** Has NEON and AVX2/AVX-512 paths (no dedicated SSE2 baseline path — falls back to scalar on `-mno-avx`). | Scene-graph / SVG / Lottie focus; SW + GL/WebGPU/Vulkan backends; 17 blend modes. **Missing:** Immediate-mode `CGContext` clip-stack/state-machine fit, full 28 `CGBlendMode`s, wide-gamut/ICC, 16/32f surfaces. | **REJECT** (Scene-graph mismatch + AVX2-only x86 SIMD + duplicates `PlutoVG`). |
| **4. `Skia`** | `google/skia` | `BSD-3-Clause` | **12–25 MB** | C++20 | Requires GN/Ninja + massive build graph; `SkOpts` runtime CPU dispatch can leak AVX2/FMA unless carefully stripped. | Complete 2D engine, GPU/Ganesh/Graphite, color management, PDF backend. **Overkill:** 150x larger than `PlutoVG`, duplicates `FreeType`, `libpng`, `libjpeg`, `harfbuzz`, `lcms2` already in EdenOS. | **REJECT** (Massive binary/build bloat + massive duplication). |
| **5. Hybrid: `Onyx2D` + in-tree `PlutoVG` (`ftgrays`) + `vImage` (`P8-ACCEL-3`) + `ColorSync`/`lcms2`** | All **already in-tree** | `MIT` + `MPL-2.0` | **~150 KB** incremental | C / ObjC | **100% deterministic parity:** Portable C99 + explicit `arm64` NEON (`<arm_neon.h>`) and `amd64` SSE2/SSSE3 (`<emmintrin.h>`/`<tmmintrin.h>`), zero AVX/FMA, zero JIT. | **100% Quartz 2D coverage:** Analytic AA (`PlutoVG` `ftgrays`), all 28 `CGBlendMode`s (8u SIMD + 32f exact), bounded transparency layers + `vImage` Gaussian shadows, 1024-LUT gradients, ICC/P3 via `ColorSync`/`lcms2`, all pixel formats (`8u`/`16f`/`32f`/`RGB10A2`), zero-copy `IOSurface`. | **RECOMMENDED** |

### 3.2 Explicitly Rejected Copyleft Libraries
- **`cairo`** (`LGPL-2.1` / `MPL-1.1` dual, but pulls `pixman` + LGPL ecosystem; note `O2Context.m:40` still lists legacy `"O2Context_cairo"` string which should never be enabled).
- **`poppler`** (`GPLv2`/`GPLv3`) — rejected; `PDFium` (`Apache-2.0`) is already staged in `contrib/pdfium`.
- **`ghostscript`** (`AGPLv3`) — rejected.
- **`agg` (Anti-Grain Geometry 2.5+)** (`GPLv2`) — rejected; `PlutoVG`'s `ftgrays` (`MIT` / `FTL`) provides equal analytic subpixel coverage with permissive licensing.

### 3.3 Color Management & Vector PDF Writer Choices
- **Color Management (`contrib/lcms2` 2.17, `MIT` via `Frameworks/ColorSync/`):** Already in-tree and wired to `CGColorConversionInfo` (`P8-UX-1`). No new library needed—simply connect `O2ColorSpace` and `O2Paint_image` to `ColorSync` with Tier-0 identity bypass + Tier-1 NEON/SSE2 3x3+LUT fast path for `sRGB <-> Display P3`.
- **Vector PDF Writer (`CGPDFContext`) & Font Subsetting:**
  - **`libharu` (`Zlib`, v2.4.x):** Evaluated and **rejected**. `libharu` lacks native PDF 1.7 transparency groups, `/BM` blend modes, axial/radial `/Shading` dictionaries, Tagged PDF (`BDC`/`EMC`), and OpenType font subsetting; wrapping it would discard working AES-128 encryption, Tagged PDF, and `O2PDFObject` infrastructure already in `O2PDFContext.m`.
  - **Recommended:** Upgrade in-tree clean-room **`O2PDFContext` + `zlib` (`Zlib`)** directly, and wire **`hb-subset` (`MIT`)** as soon as `P8-FONT-3` lands HarfBuzz 14.4 in `Libraries/HarfBuzz/` (until `P8-FONT-3` lands, Flate-compress embedded `FontFile2` streams via `zlib` to cut font bloat by ~50–65% immediately, then swap in `hb-subset` for 95%+ reduction).
  - **PDF Reading (`CGPDFDocument` / `CGPDFPage`):** Keep exclusively on already-staged **`contrib/pdfium` (`Apache-2.0`, `P8-IMG-1`)** — zero duplicate PDF parser.

---

## 4. Proposed Phased Implementation Plan (4 Strictly Disjoint Work Packages)

All 4 work packages are **strictly file-disjoint** from each other and have **zero file overlap** with `AppKit` (`P8-APPKIT-1..4`), `QuartzCore` (`P8-CA-1..4`), `TextKit` (`P8-TEXT-1..5`), `PDFKit` (`P8-IMG-2`), and `vImage` (`P8-ACCEL-3`, consumed strictly via public `<Accelerate/Accelerate.h>` headers).

### Work Package Matrix

| WP ID | Scope | Strictly Owned Files / Directories | Dependencies |
|---|---|---|---|
| **`P8-CG-1`** | **Analytic Rasterizer, Span Clipping & Path/Gradient Fast Paths** | `Frameworks/Onyx2D/O2Context_builtin.{h,m}`, `Frameworks/Onyx2D/O2ClipMask.{h,m}`, `Frameworks/Onyx2D/O2ClipState.{h,m}`, `Frameworks/Onyx2D/O2Paint_axialGradient.{h,m}`, `Frameworks/Onyx2D/O2Paint_radialGradient.{h,m}`, `Frameworks/Onyx2D/O2Paint_ramp.{h,m}`, `Frameworks/Onyx2D/O2Paint_pattern.{h,m}`, `Frameworks/CoreGraphics/CGGradient.m`, `Frameworks/Onyx2D/Makefile` (link `plutovg` static/objs) | `P8-HARM-1` (`PlutoVG` already in-tree) |
| **`P8-CG-2`** | **All 28 `CGBlendMode`s (SIMD + Exact Math), Bounded Transparency Layers & Gaussian Shadows** | `Frameworks/Onyx2D/O2argb8u.{h,m}`, `Frameworks/Onyx2D/O2argb32f.{h,m}`, `Frameworks/Onyx2D/O2BlendSIMD.{h,c}` (new), `Frameworks/Onyx2D/O2Surface_blur.{h,c}` (new), `Frameworks/Onyx2D/O2GraphicsState.{h,m}`, `Frameworks/Onyx2D/O2Context.{h,m}`, `Frameworks/Onyx2D/O2Layer.{h,m}` | `P8-ACCEL-3` (optional `vImage` Gaussian blur fast path; standalone NEON/SSE2 fallback included) |
| **`P8-CG-3`** | **Color-Managed Pipeline (`Display P3`/ICC), Full Pixel Formats & Zero-Copy `IOSurface` `CGBitmapContext`** | `Frameworks/Onyx2D/O2ColorSpace.{h,m}`, `Frameworks/Onyx2D/O2Color.{h,m}`, `Frameworks/Onyx2D/O2ColorTransformCache.{h,c}` (new), `Frameworks/Onyx2D/O2Image.{h,m}`, `Frameworks/Onyx2D/O2Paint_image.{h,m}`, `Frameworks/Onyx2D/O2Surface.{h,m}`, `Frameworks/CoreGraphics/CGBitmapContext.{h,m}`, `Frameworks/CoreGraphics/CGRenderingBufferProvider.{h,m}` | `P8-UX-1` (`ColorSync`/`lcms2` already in-tree) |
| **`P8-CG-4`** | **Production Vector `CGPDFContext` (PDF 1.7 Export) & `PDFium` Polish** | `Frameworks/Onyx2D/O2PDFContext.{h,m}`, `Frameworks/Onyx2D/O2Font+PDF.{h,m}`, `Frameworks/Onyx2D/O2Image+PDF.{h,m}`, `Frameworks/Onyx2D/O2ColorSpace+PDF.{h,m}`, `Frameworks/Onyx2D/O2PDFPage.m`, `Frameworks/CoreGraphics/CGPDFContext.m` | `P8-IMG-1` (`PDFium` already in-tree); optional `P8-FONT-3` (`hb-subset`) |

### Key Deliverables Per Work Package
- **`P8-CG-1`:** Replace Hammersley rasterizer with `PlutoVG` `ftgrays` analytic rasterizer; add fast rect-clip bypass + 8-bit RLE/span `O2ClipMask` (eliminating 16 MB/phase full-surface allocations and `__builtin_alloca`); replace `CGGradient.m`'s 1px `CGContextFillRect` loop with 1024-entry LUT span paints (axial, radial, conic) + stop color-space normalization; fix `O2Paint_pattern` tiling modes & tile caching; implement `O2ContextReplacePathWithStrokedPath`.
- **`P8-CG-2`:** Fix `ColorDodge`, `ColorBurn`, `SoftLight`, `PlusDarker`, and `O2BlendSetLum` bugs; fix dead 8-bit dispatch order; implement `arm64` NEON + `amd64` SSE2/SSSE3 span blenders for all 12 Porter-Duff + `PlusLighter`/`PlusDarker` + `Multiply`/`Screen`/`Darken`/`Lighten`; bound transparency layers to `rect ∩ clipBounds` (+ shadow padding); fix `O2Surface` shadow leak; implement alpha-only separable Gaussian shadow blur (SIMD / `vImage`) with exact CTM-independent device-space offset.
- **`P8-CG-3`:** Wire `O2ColorSpace` + `O2Paint_image` to `ColorSync`/`lcms2` via 3-tier `O2ColorTransformCache` (identity bypass -> NEON/SSE2 3x3+LUT `sRGB <-> Display P3` -> cached `lcms2` for ICC/CMYK/intents); fix `O2ImageRead_CMYK8888_to_argb8u` (`a=1` + M/Y swap), `bicubic_largb8u_PRE` (G/B swap), `RGBA64` 8-bit truncation, `O2ImageCreateWithImageInRect` bounds clamp, `kO2ImageAlphaFirst`, and `O2ImageCreateWithMaskingColors`; add `float16` & `RGB10A2` bitmap formats, copy-on-write `CGBitmapContextCreateImage`, and zero-copy `IOSurface`-backed `CGBitmapContext`.
- **`P8-CG-4`:** Emit `/ExtGState` (`/CA`, `/ca`, `/BM`), vector `/Shading` (axial/radial), transparency Form XObjects (`/Group /Transparency`), `clipToMask` `/SMask`, un-premultiplied image + `/SMask` alpha export, `showGlyphs:positions:` / `advances:` via `Td`/`TJ`, proper `/Outlines` tree in `CGPDFContextSetOutline`, per-page streaming flush, and Flate + `hb-subset` TrueType/OpenType font subsetting.

### Dual-Arch Verification Gates (Mandatory Before Marking Any WP Done)
1. **Clean Dual-Arch Build + Zero AVX/FMA Audit:** Build both `arm64` and `amd64` (`-mno-avx -mno-avx2 -mno-fma -mno-f16c`); run `objdump -d` disassembly audit on `Onyx2D` and `CoreGraphics` binaries to verify zero `v*` AVX/AVX2/FMA/F16C instructions on `amd64`.
2. **Host-vs-Guest Pixel-Diff Parity Probes (Both `arm64` HVF & `amd64` TCG):**
   - **28-Mode Blend Matrix Probe:** Render all 28 `CGBlendMode`s at $\alpha \in \{0.0, 0.25, 0.5, 0.75, 1.0\}$ against macOS host `CoreGraphics`; require max per-channel delta $\le 1/255$ (8-bit) and $\le 10^{-3}$ (32f).
   - **Vector/Stroke/Dash/Clip Probe:** Analytic AA circles, rounded rects, miter-limit fallbacks, zero-length dashed round/square caps, even-odd vs winding fills, nested non-rectangular + alpha-mask clips; verify `< 1` LSB AA edge parity and `< 2 MB` peak clip RAM on 2560x1600 canvas.
   - **Gradient, Transparency Layer & Shadow Probe:** Axial/radial/conic gradients (500x500 in `< 5 ms`), bounded `BeginTransparencyLayerWithRect`, Gaussian shadows under rotated/scaled CTM, zero leaked `O2Surface` allocations under `malloc`/ASAN check.
   - **Color Management Probe:** `Display P3` -> `sRGB`, `sRGB` -> `Display P3`, `GenericCMYK` -> `sRGB`, and custom ICC profile image/color draws across all 4 `CGColorRenderingIntent`s; verify $\Delta E_{2000} < 1.0$ vs macOS host and zero-copy `IOSurface` round-trip.
   - **`CGPDFContext` Round-Trip Probe:** Generate multi-page PDF with vector gradients, `/ExtGState` blend modes + alpha, `CoreText` positioned Unicode text, RGBA transparent PNG (`/SMask`), URL links, and `/Outlines`; verify text extraction + pixel rendering via in-tree `PDFium` AND macOS host Preview/`CoreGraphics`.
3. **Visual Craft & Vision-Critique Gate:** `>= 2`-pass `2x` Retina Light + Dark visual inspection of rendered UI/document sheets (crisp AA curves, smooth banding-free gradients, soft artifact-free shadows, accurate P3 vibrancy).

### Explicit "Do NOT Build / Defer" List
- **`CGPSConverter` (PostScript-to-PDF):** Deprecated on macOS 14 Sonoma; do not implement or vendor Ghostscript (AGPL).
- **`CGDisplayStream`:** Deprecated in favor of `ScreenCaptureKit`; defer / keep minimal stub.
- **EDR > 1.0 HDR Tone-Mapping (`CGColorSpaceITUR_2100_PQ` / `HLG` live compositing):** Keep metadata/color-space creation APIs working (`P8-UX-1`), but defer live EDR > 1.0 tone-mapping until the display/SkyLight pipeline supports 10-bit/16f scanout.
- **GPU-Accelerated 2D Path Tessellation (Metal/Vulkan `CGContext` backend):** Defer until `P8-CG-1..4` CPU/SIMD + zero-copy `IOSurface` pipeline is rock-solid; `CoreAnimation` (`QuartzCore`) already handles GPU layer compositing.
