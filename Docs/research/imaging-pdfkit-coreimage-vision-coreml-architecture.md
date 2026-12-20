# Research Track #13: Document Rendering (`CGPDF`/`PDFKit`), GPU Image Processing (`CoreImage`), Modern `ImageIO` Codecs & Local Compute (`Vision`/`CoreML`)

**Status:** Read-Only Engineering Deep-Dive (Phase 8 Architecture Memo)  
**Target Repository:** `/Users/ariya/eden-os/EdenOS`  
**Architectures:** Dual-arch parity — `arm64` (`../build/sysroot-arm64`) and `amd64` / `x86_64` (`../build/sysroot-amd64`)  
**License Policy:** Strictly permissive (`MIT`, `BSD-2/3-Clause`, `Apache-2.0`, `ISC`, `MPL-2.0`, `0BSD`). Zero GPL/AGPL anywhere in the dependency graph. Zero duplicate vendoring of in-tree libraries.

---

## Executive Summary

EdenOS has established a unified Phase 8 foundation across typography (`P8-FONT-1` FreeType 2.14.3, `P8-FONT-3` HarfBuzz), GPU & Metal (`P8-GPU-2` Mesa Venus Vulkan 1.3, `P8-GPU-3` Darling `Indium`/`Iridium` `0BSD` AIR/MSL -> SPIR-V 1.6), media (`P8-MEDIA-3` `dav1d 1.5.x` + `FFmpeg n7.1.2`), color management (`P8-UX-1` `LittleCMS 2`), and printing (`P8-DSK-3` OpenPrinting CUPS 2.4.x + `cgpdftoraster`). However, four critical macOS imaging and local-compute frameworks remain either legacy Cocotron partial code or completely absent:

1. **`CGPDF` & `PDFKit.framework`:** `Frameworks/Onyx2D/*PDF*` can only parse PDF 1.0–1.4 text cross-reference tables, lacks `JBIG2`/`JPX`/`CCITT` filters, `Type0`/`CID` Unicode fonts, `SMask` transparency, and `AES-256` encryption, and `PDFKit.framework` does not exist. **Decision:** Adopt **`PDFium` (`chromium/8206`, `BSD-3-Clause` / `Apache-2.0`)** built GN-free via CMake (`pdf_enable_v8=false`, `pdf_enable_xfa=false`, `pdf_use_skia=false`) reusing in-tree `FreeType`, `libpng`, `libjpeg-turbo`, `zlib`, `ICU`, and `LittleCMS 2`, plus **`OpenJPEG 2.5.4` (`BSD-2-Clause`)**. Back `CGPDFDocument`/`CGContextDrawPDFPage`, a new `PDFKit.framework` (enabling unmodified `Skim.app` and Print Preview), and `P8-DSK-3` `cgpdftoraster` on this single engine. Reject `Poppler` (GPLv2), `MuPDF` (AGPLv3), and `Ghostscript` (AGPLv3).
2. **`ImageIO.framework`:** Currently advertises 58 UTIs in `CGImageSource.m:899-917` while `sniff_type()` (`CGImageSource.m:592-603`) decodes only 6 formats (PNG/APNG, JPEG, GIF, TIFF, BMP, ICNS), encodes only 4, omits APP13 IPTC and HDR `cICP` metadata, and full-decodes every thumbnail before CPU scaling. **Decision:** Add **`libwebp 1.6.0` (`BSD-3-Clause`)**, **`libavif 1.4.2` (`BSD-2-Clause`)** linked against `P8-MEDIA-3`'s `dav1d`, **`OpenJPEG 2.5.4` (`BSD-2-Clause`)**, **`TinyEXR 1.0.13` (`BSD-3-Clause`)** reusing `Libraries/zlib`, and optional **`libjxl 0.11.1` + `highway 1.3.0`** behind `ENABLE_JXL=1`. Replace hand-rolled metadata gaps with a clean `MPL-2.0` TIFF/EXIF/APP13-IPTC parser + `Libraries/libxml2` XMP handler (avoiding `libexif` LGPL-2.1 and `libheif` LGPLv3).
3. **`CoreImage.framework`:** No standalone `/System/Library/Frameworks/CoreImage.framework` exists; `Frameworks/QuartzCore` compiles 9 legacy Cocotron stubs whose `CIContext.m:50-101` only draws `CILinearGradient` and has `// FIXME: implement` on `CIBoxBlur`. **Decision:** Extract and build a dedicated **`CoreImage.framework` (`MPL-2.0`)** implementing a lazy immutable `CIImage` DAG with ROI/DOD propagation, linear-light working color space via `LittleCMS 2`, a Tier-1 catalog of ~45 `CIFilter`s executed on `P8-GPU-2` Vulkan 1.3 / `P8-GPU-3` Metal compute with `vImage`/NEON/AVX2 CPU fallback, **`libzint` (`backend/` ONLY, `BSD-3-Clause`, GPL frontends stripped)** for QR/Code128/PDF417/Aztec generators, and `CIKernel` MSL bridging via `Iridium`.
4. **`Vision.framework` & `CoreML.framework` (+ `BNNS`/`MPS` subset):** Completely absent. **Decision:** Standardize local ML execution on a single minimal **`ONNX Runtime 1.32.0` (`MIT`)** engine (`MLAS` NEON/AVX2 CPU + optional Vulkan/WebGPU EP) shared by both frameworks:
   - **`Vision.framework`:** **`ZXing-C++ 3.2.2` (`Apache-2.0`)** for `VNDetectBarcodesRequest`, **`RapidOCR 1.4.4` / `PP-OCRv4` ONNX (`Apache-2.0`, ~14 MB)** for `VNRecognizeTextRequest` (Live Text OCR), and **`YuNet` (`MIT`, ~230 KB)** for `VNDetectFaceRectanglesRequest`.
   - **`CoreML.framework`:** In-process `.mlmodel`/`.mlpackage` (Apple `coremltools` `.proto` spec, `BSD-3-Clause`) loader lowering MIL/NeuralNetwork/TreeEnsemble graphs directly into ONNX Runtime, plus a pragmatic `BNNS` subset in `Accelerate` (`libopenblas.a`) and `MPSImageGaussianBlur`/`MPSMatrixMultiplication` in `MetalPerformanceShaders.framework`.

---

## 1. Codebase Audit (Concrete `file:line` Inventory)

### 1.1 Framework Presence & Absence Inventory

Inspection of `/Users/ariya/eden-os/EdenOS/Frameworks/` (46 entries) and `PrivateFrameworks/` (6 entries: `CoreAutoLayout`, `CoreUI`, `CoreUtils`, `UIFoundation`, `ktrace`, `CMakeLists.txt`) confirms:

| Framework | Current Status in EdenOS | Exact Location / Evidence |
|---|---|---|
| `PDFKit.framework` | **Absent** | No directory under `Frameworks/` or `PrivateFrameworks/` |
| `CoreImage.framework` | **Absent (standalone)**; 9 legacy stubs inside `QuartzCore` | `Frameworks/QuartzCore/Makefile:30-38,61-78` |
| `Vision.framework` | **Absent** | No directory under `Frameworks/` or `PrivateFrameworks/` |
| `CoreML.framework` | **Absent** | No directory under `Frameworks/` or `PrivateFrameworks/` |
| `MetalPerformanceShaders.framework` | **Absent** | No directory under `Frameworks/` or `PrivateFrameworks/` |
| `CoreGraphics` (`CGPDF*`) | Partial Cocotron wrapper over `Onyx2D` | `Frameworks/CoreGraphics/CGPDF*.m`, `Frameworks/Onyx2D/*PDF*.m` |
| `ImageIO.framework` | Partial (6 decoders, 4 encoders, stubbed metadata APIs) | `Frameworks/ImageIO/CGImageSource.m`, `CGImageDestination.m`, `CGImageAnimation.m` |

### 1.2 In-Tree & Phase 8 Shared Libraries (Strict Reuse — Do NOT Duplicate)

| Library | Verified Version / Artifact | Exact Repo Evidence | Reuse Consumer in Stage 14 |
|---|---|---|---|
| `libjpeg-turbo` | `3.0.2` | `BSD/lib/libjpeg/CMakeLists.txt:12-13`, built by `Frameworks/Onyx2D/Makefile:234-244` | `PDFium`, `ImageIO` (IDCT subsampled thumbnails + DCT decode/encode) |
| `libpng` | `1.6.43` | `BSD/lib/libpng/png.h:278`, built by `Frameworks/Onyx2D/Makefile:246-259` | `PDFium`, `ImageIO` |
| `libtiff` | `4.6.0` | `BSD/lib/libtiff/libtiff/tiffvers.h:11-25`, built by `Frameworks/Onyx2D/Makefile:261-276` (`-Dwebp=OFF -Dlzma=OFF -Dzstd=OFF -Djbig=OFF -Dlerc=OFF -Dlibdeflate=OFF` at `:274`) | `ImageIO` (enable `-Dwebp=ON` once `libwebp` lands) |
| `zlib` | In-tree | `Libraries/zlib` | `PDFium`, `TinyEXR` (`TINYEXR_USE_MINIZ=0`), `ImageIO` |
| `libxml2` | In-tree | `Libraries/libxml2` | `ImageIO` XMP RDF/XML parsing & serialization |
| `ICU` | In-tree | `Libraries/ICU` | `PDFium` (`FPDFText_*` Unicode/BiDi/CJK) |
| `FreeType` | `2.14.3` (`FTL`) | `Frameworks/Onyx2D/freetype`, `Docs/fleet/ROADMAP.md:300` (`P8-FONT-1`) | `PDFium` glyph rasterization |
| `OpenBLAS` & `PocketFFT` | Static archives | `Frameworks/Accelerate/Makefile:17-25` (`../build/third_party/math-media-{arm64,amd64}/lib/{libopenblas.a,libpocketfft.a}`) | `Accelerate` `BNNS`, `vImage` |
| `Mesa Venus` Vulkan 1.3 | Phase 8 GPU | `Docs/fleet/ROADMAP.md:307` (`P8-GPU-2`) | `CoreImage` compute shaders, `MPS` |
| `Metal` (`Indium`/`Iridium`, `0BSD`) | Phase 8 GPU | `Docs/fleet/ROADMAP.md:308` (`P8-GPU-3`), `Docs/research/gpu-compositor-and-metal-architecture.md:157,249` | `CoreImage` `CIKernel` MSL -> SPIR-V 1.6, `CIContext` |
| `dav1d` & `FFmpeg` | `dav1d 1.5.x` (`BSD-2-Clause`), `FFmpeg n7.1.2` (`LGPL-2.1`) | `Docs/fleet/ROADMAP.md:320` (`P8-MEDIA-3`), `Docs/research/coreaudio-avfoundation-media-architecture.md:22,162` | `libavif` (`-DAVIF_CODEC_DAV1D=SYSTEM`) |
| `LittleCMS 2` | `lcms2 2.19/2.20` (`MIT`) | `Docs/fleet/ROADMAP.md:330` (`P8-UX-1`), `Docs/research/display-colorsync-hid-input-architecture.md:20,294,307` (`contrib/lcms2`) | `PDFium` ICC profiles, `ImageIO` ICC/`cICP`, `CoreImage` linear working space |
| `CUPS 2.4.x` + `cgpdftoraster` | Phase 8 Printing | `Docs/fleet/ROADMAP.md:356` (`P8-DSK-3`), `Docs/research/desktop-services-pboard-notifications-a11y-cups-power-architecture.md:176,243` | Consumes `PDFium`-backed `CGContextDrawPDFPage` |

### 1.3 `CoreGraphics/CGPDF*` & `Onyx2D/*PDF*` Deep Audit

`CoreGraphics` delegates all PDF calls directly to `Onyx2D`:
- `Frameworks/CoreGraphics/CGPDFDocument.m:22-46` wraps `O2PDFDocument`.
- `Frameworks/CoreGraphics/CGPDFPage.m:14-56` wraps `O2PDFPage`.
- `Frameworks/CoreGraphics/CGPDFContext.m:102-144` wraps `O2PDFContext`, while `CGPDFContextSetPageTagStructureTree` (`CGPDFContext.m:196-200`) is an `EDEN_UNIMPL_LOG` stub.
- `Frameworks/CoreGraphics/CGContext.m:531-533` delegates `CGContextDrawPDFPage` to `O2ContextDrawPDFPage`.

Concrete capability gaps in `Frameworks/Onyx2D/`:
1. **PDF Version & XRef/Object Streams:** `O2PDFDocument.m:24-39` and `O2PDFScanner.m:828-933` only parse classic PDF 1.0–1.4 text `xref` / `trailer` tables. Any PDF 1.5+ file using `/Type /XRef` cross-reference streams or `/Type /ObjStm` compressed object streams (the majority of modern PDFs from Chrome, Word, macOS Quartz, and LaTeX) fails to open.
2. **Stream Filters & Predictors:** `O2PDFFilter.m:31-56` supports only `FlateDecode` (`FL`, backed by a 2006 `stbi_zlib_decode_malloc`), `DCTDecode` (`DCT`), and `LZWDecode` (`LZW`). `JBIG2Decode`, `JPXDecode`, `CCITTFaxDecode`, `ASCII85Decode`, `ASCIIHexDecode`, and `RunLengthDecode` are completely missing. Worse, `O2PDFFilter.m:86-112` implements a broken PNG predictor (only handles filter bytes 0/1/2; filter 2 subtracts horizontally instead of adding the prior row; Average=3 and Paeth=4 are absent), corrupting compressed images and xref streams.
3. **Fonts & Text Encoding:** `O2PDFFont.m:131-164` only handles `Type1` and `TrueType` with `MacRoman`/`MacExpert`/`WinAnsi` encodings. It logs `Font subtype %s unimplemented` for `Type0`, `MMType1`, `Type3`, `CIDFontType0`, and `CIDFontType2` — breaking every modern Unicode, CJK, and subset-embedded PDF. `ToUnicode` is parsed at `O2PDFFont.m:131` and never used.
4. **Rendering, Transparency & Annotations:** `O2Context.m:1441-1458` -> `O2PDFPage.m:181-184` -> `O2PDFOperators.m` leaves `SMask` unimplemented (`O2PDFOperators.m:576-581`), `BX`/`EX`/`d0`/`d1` unimplemented (`:112`, `:264`, `:269`, `:380`), and `ImageMask` flagged in `O2Image+PDF.m:229-230`. There is no transparency group compositing, no soft-mask blending, and no `/Annots` (links, form widgets, highlights) rendering.
5. **Encryption:** `O2PDFCrypt.m:154-279` supports RC4-40/128 (V1–3/R2–3) and AES-128 (`AESV2`, V4/R4 at `:192`, hard-capping `_keyLength` at 16 bytes at `:200`). AES-256 (`AESV3`, V5/R5/R6, standard since PDF 1.7 Ext 3 / PDF 2.0) is unsupported.
6. **PDF Emission (`CGPDFContext`):** `O2PDFContext.m:190` emits `%PDF-1.3`. `O2Font+PDF.m:47-116` writes `/Subtype /TrueType` with hardcoded `MacRomanEncoding` and **never embeds `FontFile2` streams or CID/Unicode subsets**, so generated PDFs fail on non-ASCII text and render with wrong metrics on other machines. `O2Image+PDF.m:74-113` does embed DCT/Flate images and `SMask`, which is salvageable.

### 1.4 `ImageIO.framework` Deep Audit

- **Linked Libraries:** `Frameworks/ImageIO/Makefile:14-18` links only `CoreGraphics`, `Onyx2D`, `Foundation`, `CoreFoundation`, and `-lz`. No `libwebp`, `libavif`, `libjxl`, `OpenJPEG`, `TinyEXR`, or dedicated EXIF library is present in `Libraries/`, `BSD/lib/`, or `contrib/`.
- **Decoder Gap (58 Advertised vs. 6 Implemented):** `CGImageSource.m:899-917` (`kSourceTypeIds[]`) advertises 58 UTIs including `org.webmproject.webp`, `public.avif`, `public.jpeg-xl`, `com.ilm.openexr-image`, `public.heic`, `public.jpeg-2000`, `com.microsoft.ico`, and camera RAWs. In reality, `sniff_type()` (`CGImageSource.m:592-603`) recognizes only **6 formats**: PNG (with custom APNG chunk handling), JPEG, GIF, TIFF, BMP, and ICNS (`CGImageSourceICNS.m`).
- **Encoder Gap:** `CGImageDestination.m:37-43,1826-1849` advertises 20+ UTIs but implements only 4 encoders (`F29MODE_PNG`/APNG, `JPEG`, `GIF`, `TIFF`). `CGImageDestinationAddImageAndMetadata` (`CGImageDestination.m:2096-2105`) and `CGImageDestinationAddImageFromSourceWithMetadata` (`:2115-2138`) are `EDEN_UNIMPL_LOG` stubs.
- **Metadata & Color Gaps:** `CGImageSource.m:76-260` uses a hand-rolled 3-pass TIFF/EXIF/GPS parser; `:785-789` only synthesizes `{IPTC}["Caption/Abstract"]` from TIFF `ImageDescription` (zero APP13 IPTC IIM parsing); `:1340+` uses a hand-rolled XML/XMP parser/serializer rather than `Libraries/libxml2`. There is no `cICP` (Coding-Independent Code Points) parsing, no HDR/10-bit/16-bit float pipeline, and no gain-map support.
- **Thumbnails & Animation:** `CGImageSourceCreateThumbnailAtIndex` (`CGImageSource.m:492-575,717-739,2986-3048`) correctly applies EXIF orientation 1–8 (`apply_exif_orientation` at `:953-965`), but **always full-decodes the entire image** before CPU downscaling — never leveraging `libjpeg-turbo` DCT scaling (`1/2`, `1/4`, `1/8`) or its own `tiff_embedded_thumb()` helper at `:263`. `CGImageAnimation.m:43-55` and `CGImageSource.m:3083-3091` animate only `{GIF}` and `{PNG}` (no animated WebP or AVIF).

### 1.5 `Accelerate`, `Metal`, `QuartzCore` & `AppKit` Hooks Audit

- **`Frameworks/Accelerate/`:**
  - `cblas.h:18-76`: 22 BLAS L1/L2/L3 functions backed by `libopenblas.a`.
  - `vDSP.h:56-100`: 10 float vector operations + 1D PocketFFT.
  - `vImage.h:30-40` & `vImage.c:1-147`: Only **3 functions** exist (`vImagePremultiplyData_RGBA8888`, `vImageUnpremultiplyData_RGBA8888`, `vImageScale_ARGB8888`).
  - Zero LAPACK wrappers, zero `BNNS` neural-network primitives.
- **`Frameworks/Metal/`:**
  - `Makefile:24-27` links `-leden_vkmetal`.
  - `MTLDevice.h:31-42` and `Metal.m:1008-1170,1363-1402` already expose `MTLComputeCommandEncoder` (`dispatchThreadgroups:`, `dispatchThreads:`) and `newComputePipelineStateWithFunction:`, giving `CoreImage` and `MPS` a ready compute dispatch surface on top of `P8-GPU-2`/`P8-GPU-3`.
- **`Frameworks/QuartzCore/`:**
  - `Makefile:30-38,61-78` compiles 9 legacy Cocotron CoreImage stub files (`CIAffineTransform`, `CIBloom`, `CIBoxBlur`, `CIColor`, `CIContext`, `CIFilter`, `CIImage`, `CILinearGradient`, `CIVector`, `CoreImage.h`).
  - `CIContext.m:50-101` only renders `CILinearGradient` and contains `// FIXME: implement` on `CIBoxBlur` (`:95`).
  - `CALayer.h:1-118` lacks `filters`, `backgroundFilters`, and `compositingFilter` properties.
- **`Frameworks/AppKit/NSView.m:1644-1672`:**
  - `backgroundFilters` calls `NSUnimplementedMethod()` (`:1645`), `setBackgroundFilters:` is a no-op (`:1650`), and `_contentFilters` / `_compositingFilter` are stored in ivars without ever being evaluated during layer/view compositing.

---

## 2. Document Rendering Architecture: `CGPDF` & `PDFKit.framework` (Zero GPL/AGPL)

### 2.1 Upstream Engine Evaluation & License Audit

| Engine | License | PDF 1.7/2.0 & CID/SMask Fidelity | C/C++ Embedding & Footprint | Decision |
|---|---|---|---|---|
| **`PDFium` (`chromium/8206`)** | **`BSD-3-Clause` / `Apache-2.0`** | Chrome-grade: PDF 1.0–2.0, XRef/ObjStm, AES-256, JBIG2, JPX, Type0/CID, transparency groups, AcroForm, annotations, text extraction | Pure C API (`fpdfview.h`, `fpdf_text.h`, `fpdf_annot.h`, `fpdf_doc.h`); ~4.5 MB static with V8/XFA/Skia disabled | **ADOPT** |
| `Poppler` | **GPLv2 / GPLv3** | High | C++ / GLib / Qt | **REJECT (Copyleft violation)** |
| `MuPDF` | **AGPLv3** | High | C | **REJECT (Strict AGPL violation)** |
| `Ghostscript` | **AGPLv3** | High | C | **REJECT (Strict AGPL violation)** |
| `Hayro` / `pdf.js` | Apache-2.0 / MIT | Partial / JS runtime required | Rust / requires V8 or SpiderMonkey | **REJECT (Runtime & ABI overhead)** |

### 2.2 `PDFium` Dependency Hygiene & Dual-Arch GN-Free CMake Build

To avoid Chromium's `depot_tools`/`gn` build complexity and guarantee zero duplicate vendoring across `arm64` and `amd64`, EdenOS builds `PDFium` (`chromium/8206`) using a clean CMake wrapper (`contrib/pdfium/CMakeLists.txt`, modeled on standard standalone GN-free `pdfium` CMake builds):

- **Disabled Chromium Subsystems:**
  - `pdf_enable_v8=false` (eliminates V8 JS engine and ~20 MB binary bloat; safe for viewer/print/CGPDF).
  - `pdf_enable_xfa=false` (eliminates legacy Adobe XFA XML forms).
  - `pdf_use_skia=false` (uses PDFium's built-in **AGG** `BSD-3-Clause` rasterizer, avoiding a 15 MB Skia dependency and aligning with `CoreGraphics` BGRA32 bitmap surfaces).
- **Zero Duplicate Vendoring (System-Linked In-Tree Libraries):**
  - `FreeType 2.14.3` -> link `Frameworks/Onyx2D/freetype` (`USE_SYSTEM_FREETYPE=ON`)
  - `libjpeg-turbo 3.0.2` -> link `BSD/lib/libjpeg` (`USE_SYSTEM_LIBJPEG=ON`)
  - `libpng 1.6.43` -> link `BSD/lib/libpng` (`USE_SYSTEM_LIBPNG=ON`)
  - `zlib` -> link `Libraries/zlib` (`USE_SYSTEM_ZLIB=ON`)
  - `ICU` -> link `Libraries/ICU` (`USE_SYSTEM_ICUUC=ON`)
  - `LittleCMS 2` -> link `contrib/lcms2` (`P8-UX-1`, `USE_SYSTEM_LCMS2=ON`)
  - `OpenJPEG 2.5.4` (`BSD-2-Clause`) -> staged once in `contrib/openjpeg` and shared by both `PDFium` (`JPXDecode`) and `ImageIO` (`public.jpeg-2000`).
  - `fx_agg` (`BSD-3-Clause`), `fx_jbig2` (`BSD-3-Clause`), and `fx_libopenjpeg` glue stay internal to `PDFium` (all permissive).
- **Dual-Arch Parity (`arm64` & `amd64`):**
  - Cross-compiled via EdenOS's existing `sysroot-arm64` and `sysroot-amd64` CMake toolchains into `../build/third_party/pdfium-{arm64,amd64}/lib/libpdfium.a`.
  - No architecture-specific assembly is required when V8 is disabled; NEON/SSE2 optimizations come automatically from the linked `libjpeg-turbo`, `libpng`, and `zlib`.

### 2.3 Unified Integration: `CGPDF`, `PDFKit.framework` & `P8-DSK-3` `cgpdftoraster`

1. **`CoreGraphics` (`CGPDFDocument` / `CGPDFPage` / `CGContextDrawPDFPage`):**
   - Retain `O2PDFContext` for PDF *generation* (`CGPDFContext`), upgrading `O2PDFContext.m:190` to `%PDF-1.7` and fixing `O2Font+PDF.m:47-116` to emit `Type0` / `CIDFontType2` with `ToUnicode` CMap and subset `FontFile2` streams (using `FreeType` + `HarfBuzz` tables).
   - Replace `O2PDFDocument` / `O2PDFPage` *parsing & rendering* internals with a thread-safe `PDFium` handle (`FPDF_LoadMemDocument` / `FPDF_LoadCustomDocument` for `CGDataProviderRef`, guarded by an internal `os_unfair_lock` since `PDFium` is single-threaded per document).
   - `CGPDFPageGetBoxRect` maps directly to `FPDF_GetPageBoundingBox` / `FPDFPage_GetMediaBox` / `CropBox` / `BleedBox` / `TrimBox` / `ArtBox`.
   - `CGContextDrawPDFPage` computes the effective CTM scale (including `2x` Retina backing scale), renders via `FPDF_RenderPageBitmapWithMatrix` (`FPDF_ANNOT | FPDF_LCD_TEXT` as appropriate) into a `BGRA8888` `CGImage` tile/buffer, and composites onto the target `CGContext`.
2. **`PDFKit.framework` (New Framework under `Frameworks/PDFKit/`):**
   - **`PDFDocument`:** Wraps `FPDF_DOCUMENT` (unlock via password, `pageCount`, `pageAtIndex:`, `outlineRoot`, `findString:withOptions:` via `FPDFText_FindStart`/`FPDFText_FindNext`, `writeToURL:` via `FPDF_SaveAsCopy`).
   - **`PDFPage`:** Wraps `FPDF_PAGE` (`boundsForBox:`, `rotation`, `drawWithBox:toContext:`, `string` via `FPDFText_GetText`, `selectionForRect:` / `selectionForRange:`, `annotations` via `FPDFPage_GetAnnot*`, `thumbnailOfSize:forBox:`).
   - **`PDFView` (`NSView` subclass):** Tiled `512x512` backing-store cache rendered asynchronously on a serial `PDFium` dispatch queue at native `2x` HiDPI scale, smooth pinch/scroll zoom (`scaleFactor`, `autoScales`), `PDFDisplayMode` (single/continuous/two-up), live text selection highlight, `NSPasteboard` copy, and clickable `FPDFLink_*` navigation.
   - **`PDFOutline`, `PDFDestination`, `PDFSelection`, `PDFAnnotation`, `PDFThumbnailView`:** Full public AppKit/Objective-C ABI required so unmodified **`Skim.app` (`BSD`)**, Quick Look PDF previews, and Print Preview sheets run natively.
3. **`P8-DSK-3` `cgpdftoraster` Upgrade:**
   - `Docs/research/desktop-services-pboard-notifications-a11y-cups-power-architecture.md:176,243` already routes CUPS `cgpdftoraster` through `CGContextDrawPDFPage`. Swapping `O2PDFDocument` to `PDFium` immediately gives CUPS full PDF 1.5–2.0, CID font, transparency, and ICC color fidelity at 300/600 DPI with zero duplicate rasterizer code.

---

## 3. Modern `ImageIO.framework` Codecs & Metadata Pipeline (Dual-Arch `arm64` + `amd64`)

### 3.1 Permissive Codec Matrix (Zero GPL/AGPL, Zero Duplicate Vendoring)

| Format | UTI | Upstream Library & Pin | License | Shared In-Tree Deps | Priority & Notes |
|---|---|---|---|---|---|
| **WebP** (static + animated) | `org.webmproject.webp` | **`libwebp 1.6.0`** | `BSD-3-Clause` | None (NEON + SSE2/AVX2 built-in) | **P0.** Uses `WebPAnimDecoder` / `WebPAnimEncoder`. Also re-enable `-Dwebp=ON` in `BSD/lib/libtiff` (`Frameworks/Onyx2D/Makefile:274`). |
| **AVIF** (static + animated + 10/12-bit HDR) | `public.avif` | **`libavif 1.4.2`** | `BSD-2-Clause` | **`dav1d 1.5.x`** (`BSD-2-Clause`, `P8-MEDIA-3`) | **P0 (Decode-first).** Configure `-DAVIF_CODEC_DAV1D=SYSTEM -DAVIF_LIBYUV=OFF`. Optional encode later via `SVT-AV1` (`BSD-3-Clause-Clear`) or `aom` (`BSD-2-Clause`). |
| **JPEG 2000** | `public.jpeg-2000` | **`OpenJPEG 2.5.4`** | `BSD-2-Clause` | Shared with `PDFium` (`contrib/openjpeg`) | **P0 (Free via PDFium).** Zero extra binary cost. |
| **OpenEXR** (HDR / 16f / 32f) | `com.ilm.openexr-image` | **`TinyEXR 1.0.13`** | `BSD-3-Clause` | `Libraries/zlib` (`TINYEXR_USE_MINIZ=0`) | **P1.** Single-header C++, ~150 KB compiled vs. OpenEXR+Imath multi-MB tree; supports scanline/tiled ZIP/PIZ/RLE/ZFP. |
| **ICO / CUR** | `com.microsoft.ico` | In-house C parser (`MPL-2.0`) | `MPL-2.0` | Reuses `libpng` + BMP decoder | **P1.** Trivial header + embedded PNG/DIB frames (~250 LOC). |
| **JPEG XL (`JXL`)** | `public.jpeg-xl` | **`libjxl 0.11.1`** + **`highway 1.3.0`** | `BSD-3-Clause` + `Apache-2.0` | `Libraries/zlib`, `contrib/lcms2` | **P2 (Optional `ENABLE_JXL=1`).** ~2.5 MB combined footprint + C++17 cross-compile cost; gate behind build flag so base sysroot stays lean. |
| **HEIC / HEIF** | `public.heic` | **Explicitly deferred** (`libheif` is **`LGPLv3`**) | `LGPLv3` (avoid in core) | N/A | Do **not** statically link `libheif`. If HEIC is needed later, parse ISOBMFF `ftyp`/`meta`/`iprp` in `MPL-2.0` and delegate HEVC NAL units to `P8-MEDIA-3`'s dynamically loaded `libavcodec` (`LGPL-2.1`). |

### 3.2 Metadata Pipeline (EXIF / TIFF / IPTC / XMP / ICC / `cICP`)

- **License Trap Avoided:** `libexif` is `LGPL-2.1` and `exiv2` is `GPLv2+` (strictly rejected).
- **Recommended Architecture (`MPL-2.0` + `Libraries/libxml2`):**
  1. **TIFF/EXIF/GPS/MakerNote IFD Engine:** Refactor the existing `CGImageSource.m:76-260` 3-pass reader into a dedicated `IIOExifParser.{h,c}` (`MPL-2.0`) supporting little/big-endian TIFF, SubIFD, ExifIFD, GPSIFD, InteropIFD, and structured write-back (for `CGImageDestinationAddImageAndMetadata`).
  2. **APP13 IPTC IIM Parser:** Add a ~300 LOC `IIOIptcParser.{h,c}` (`MPL-2.0`) parsing Photoshop `8BIM` resource `0x0404` datasets (`2:05` ObjectName, `2:25` Keywords, `2:80` Byline, `2:116` CopyrightNotice, `2:120` Caption/Abstract) instead of the single-field `ImageDescription` hack at `CGImageSource.m:785-789`.
  3. **XMP (`CGImageMetadata`):** Replace the hand-rolled XML tokenizer at `CGImageSource.m:1340+` with `Libraries/libxml2` (`xmlReadMemory` with `XML_PARSE_NONET | XML_PARSE_NOENT` to prevent XXE) supporting full RDF/XMP namespaces (`dc:`, `xmp:`, `exif:`, `tiff:`, `photoshop:`, `hdrgm:`) and implementing `CGImageDestinationAddImageAndMetadata` / `CGImageDestinationAddImageFromSourceWithMetadata` (`CGImageDestination.m:2096-2138`).
  4. **Color & HDR Preservation:** Extract embedded ICC profiles (`iCCP` in PNG, `APP2` in JPEG, `ICCP` chunk in WebP, `colr`/`prof` box in AVIF) and `cICP` (primaries/transfer/matrix/range for Display P3, BT.2020, PQ, HLG), attaching them to `CGColorSpaceRef` backed by `P8-UX-1` `LittleCMS 2`.

### 3.3 Apple `ImageIO` Behavioral Fidelity

- **Hardware-Friendly Subsampled Thumbnails:**
  - `kCGImageSourceCreateThumbnailFromImageAlways` / `kCGImageSourceCreateThumbnailFromImageIfAbsent` + `kCGImageSourceThumbnailMaxPixelSize` + `kCGImageSourceCreateThumbnailWithTransform`:
    - **JPEG:** Use `libjpeg-turbo`'s native DCT scaling (`cinfo.scale_num / cinfo.scale_denom` in `{1/8, 1/4, 1/2, 1}`) before final Lanczos/bilinear resize — cutting decode memory and latency by up to 8x–16x on 12–48 MP camera photos.
    - **WebP:** Use `WebPDecoderConfig.options.use_scaling = 1` + `scaled_width`/`scaled_height` to decode directly at target size.
    - **TIFF / EXIF:** Honor embedded IFD1 / `tiff_embedded_thumb()` (`CGImageSource.m:263`) when `CreateThumbnailFromImageIfAbsent` is set and resolution meets `ThumbnailMaxPixelSize`.
    - **Orientation:** Apply EXIF orientation 1–8 via `apply_exif_orientation` (`CGImageSource.m:953-965`) whenever `kCGImageSourceCreateThumbnailWithTransform` is `kCFBooleanTrue`.
- **Caching & Progressive Decode:** Implement `kCGImageSourceShouldCacheImmediately` (eager RGBA/RGBA16F decode into `CGImage` backing) and incremental `CGImageSourceUpdateData` (progressive JPEG scans, interlaced PNG, streaming WebP `WebPIDecoder`).
- **Unified `CGImageAnimation`:** Extend `CGImageAnimation.m:43-55` beyond `{GIF}` and `{PNG}` to dispatch `{WebP}` (`WebPAnimDecoderGetNext`) and `{AVIF}` (`avifDecoderNextImage`) with accurate per-frame delay clamping (`< 11ms` clamped to `100ms` matching Apple/browser convention) and loop-count honoring.

---

## 4. `CoreImage.framework` Architecture (DAG Filter Graph + Vulkan/Metal + CPU Fallback)

### 4.1 Apple `CoreImage` Execution Model

Apple's `CoreImage` is not an eager bitmap filter library; it is a **lazy, immutable Directed Acyclic Graph (DAG)** compiler:
1. **`CIImage`** is a lightweight recipe node (backed by a `CGImage`, `CVPixelBuffer`, `IOSurface`, `MTLTexture`, constant color, or another `CIFilter` output) with an infinite or bounded **Domain of Definition (DOD, `extent`)**.
2. **`CIFilter`** constructs new `CIImage` nodes by wiring input keys (`kCIInputImageKey`, `kCIInputRadiusKey`, etc.) without allocating intermediate pixel buffers.
3. **`CIContext`** evaluates the DAG only at render time (`createCGImage:fromRect:`, `render:toBitmap:...`, `render:toMTLTexture:...`, `render:toIOSurface:...`):
   - **Backward ROI Propagation:** Starting from the requested output rectangle, each node computes the exact input **Region of Interest (ROI)** required (e.g., `CIGaussianBlur(r)` expands ROI by `ceil(3*r)`).
   - **Linear-Light Working Color Space:** Inputs are converted into `kCIWorkingColorSpace` (default linear sRGB / extended linear Display P3 in `RGBA16F` or `RGBA32F` via `P8-UX-1` `LittleCMS 2`), filtered in linear light so blurs/blends do not produce dark gamma fringes, and converted to `kCIOutputColorSpace` on write-out.
   - **Graph Fusion & Tiling:** Consecutive point-wise color operations (`Exposure -> Gamma -> ColorControls -> ColorMatrix -> Blend`) fuse into a single compute dispatch; large images tile into `512x512` chunks to bound VRAM.

### 4.2 Standalone `CoreImage.framework` Strategy (`MPL-2.0`)

- **Clean Separation from `QuartzCore`:** Remove the 9 legacy Cocotron stubs from `Frameworks/QuartzCore/Makefile:30-38,61-78` (keeping compatibility re-exports if needed by `QuartzCore/QuartzCore.h`) and create a dedicated `/System/Library/Frameworks/CoreImage.framework` under `Frameworks/CoreImage/`.
- **Execution Backends (Dual-Arch `arm64` + `amd64`):**
  1. **Primary GPU Path (`P8-GPU-2` Vulkan 1.3 / `P8-GPU-3` Metal):** `CIContext` holds a `id<MTLDevice>` (backed by `-leden_vkmetal` on Mesa Venus / Lavapipe). Built-in filters ship as precompiled SPIR-V 1.6 compute shaders (compiled from `.metal` / GLSL at build time) dispatched via `MTLComputeCommandEncoder` (`Frameworks/Metal/Metal.m:1008-1170`). Zero-copy `IOSurface`/`MTLTexture` output plugs directly into `CALayer.filters` and `NSView.contentFilters`/`backgroundFilters` (`Frameworks/AppKit/NSView.m:1644-1672`).
  2. **CPU Fallback Path (`Accelerate` `vImage` + NEON/AVX2):** When no GPU device is available or `kCIContextUseSoftwareRenderer` is requested, `CIContext` executes the same DAG on CPU using `vImage` separable convolutions, SIMD-vectorized point-wise kernels (ARM64 NEON / x86_64 AVX2 with scalar fallback), and `LittleCMS 2` color transforms.

### 4.3 Tier-1 Built-In `CIFilter` Catalog (~45 Filters Covering ~95% of macOS Apps)

- **Blur & Sharpen:** `CIGaussianBlur` (separable H+V 1D passes + pyramid downscale for `sigma > 16`), `CIBoxBlur`, `CIDiscBlur`, `CIMotionBlur`, `CIZoomBlur`, `CISharpenLuminance`, `CIUnsharpMask`, `CIBloom`, `CIGloom`.
- **Geometry & Tiling:** `CIAffineTransform`, `CIAffineClamp`, `CIAffineTile`, `CICrop`, `CILanczosScaleTransform`, `CIPerspectiveTransform`, `CIPerspectiveCorrection`, `CIStraightenFilter`.
- **Color Adjustment & Effects:** `CIColorControls` (brightness/contrast/saturation), `CIExposureAdjust`, `CIGammaAdjust`, `CIHueAdjust`, `CIVibrance`, `CIWhitePointAdjust`, `CITemperatureAndTint`, `CIColorMatrix`, `CIColorClamp`, `CIColorInvert`, `CIColorMonochrome`, `CISepiaTone`, `CIVignette`, `CIVignetteEffect`, `CISRGBToneCurveToLinear`, `CILinearToSRGBToneCurve`, `CIColorPosterize`, `CIPhotoEffectMono`/`Noir`/`Chrome`/`Fade`/`Instant`.
- **Compositing & Generators:** `CISourceOverCompositing`, `CISourceAtopCompositing`, `CISourceInCompositing`, `CISourceOutCompositing`, `CIMultiplyCompositing`, `CIScreenBlendMode`, `CIOverlayBlendMode`, `CISoftLightBlendMode`, `CIDarkenBlendMode`, `CILightenBlendMode`, `CIDifferenceBlendMode`, `CIConstantColorGenerator`, `CILinearGradient`, `CIRadialGradient`, `CISmoothLinearGradient`, `CICheckerboardGenerator`, `CIRandomGenerator`.
- **Barcode Generators (Upstream `libzint` `backend/` ONLY):**
  - `CIQRCodeGenerator`, `CICode128BarcodeGenerator`, `CIPDF417BarcodeGenerator`, `CIAztecCodeGenerator`.
  - **Critical License Hygiene:** Upstream `zint/zint` is dual-tree: `backend/` is strictly **`BSD-3-Clause`** (pure C99, zero external deps, handles Reed-Solomon/BCH/ECl/compaction for all 4 symbologies), whereas `frontend/` (CLI) and `frontend_qt/` (GUI) are **`GPL-3.0-or-later`**. EdenOS vendors **ONLY `backend/`** into `contrib/libzint` (deleting `frontend*` before import and asserting zero GPL files in CI). Outputs a crisp 1-bit `CIImage` (nearest-neighbor scalable).

### 4.4 `CIKernel` / `CIColorKernel` / `CIWarpKernel` & `CALayer`/`NSView` Wiring

- **MSL Kernel Bridging (`init(functionName:fromMetalLibraryData:)`):** Pass the app-supplied `.metallib` / AIR payload directly to `P8-GPU-3` `Metal`/`Iridium` (`0BSD`) to lower MSL -> SPIR-V 1.6 compute shader, wrapping the user's `stitchable` pixel/warp function in a standard CoreImage tile-dispatch harness.
- **Legacy CoreImage Kernel Language (CIKL):** Support a minimal subset translator for simple `CIColorKernel` expressions (or log a structured diagnostic for unsupported legacy GLSL-like CIKL) while prioritizing MSL, which all modern macOS 10.14+ / SwiftUI apps use.
- **AppKit & QuartzCore Integration:** Add `filters`, `backgroundFilters`, and `compositingFilter` to `CALayer` (`Frameworks/QuartzCore/CALayer.h`) and wire `NSView.contentFilters` / `backgroundFilters` (`Frameworks/AppKit/NSView.m:1644-1672`) to trigger `CIContext` offscreen passes during `QuartzCore` layer compositing (enabling SwiftUI `.blur()`, `.saturation()`, `.colorMultiply()`, and translucent frosted-glass `NSVisualEffectView` backdrops).

---

## 5. Local Compute: `Vision.framework` & `CoreML.framework` (+ `BNNS` / `MPS` Subset)

### 5.1 Unified Local Inference Engine Evaluation (`arm64` + `amd64`)

| Runtime | License | Dual-Arch CPU Perf | CoreML / Vision Coverage | Binary Footprint | Decision |
|---|---|---|---|---|---|
| **`ONNX Runtime 1.32.0`** | **`MIT`** | MLAS (hand-tuned ARM64 NEON/FP16 + x86_64 AVX2/FMA) | Full `ai.onnx` (opset 18+) + `ai.onnx.ml` (TreeEnsemble, SVM, Scaler, OneHot) + `RapidOCR` + `YuNet` | ~6–9 MB minimal build (`--minimal_build` / stripped C++ API, zero Python/training) | **ADOPT (Shared by `Vision` + `CoreML`)** |
| `ncnn` | `BSD-3-Clause` | Strong ARM64 NEON + Vulkan | CNN-focused; lacks `ai.onnx.ml` classical ML ops and many Transformer/MIL ops | ~2.5 MB | Reject as primary (forces second runtime for CoreML classical/Transformer models) |
| `ggml` | `MIT` | Strong LLM matmul | Narrow LLM/quantized scope; poor fit for general CoreML MIL/Vision graphs | ~1.5 MB | Reject (orthogonal to Vision/CoreML; keep separate if LLM track ever added) |

### 5.2 `Vision.framework` Architecture (Zero GPL, Dual-Arch)

`VNImageRequestHandler` accepts `CGImageRef`, `CIImage *`, `CVPixelBufferRef`, or `NSURL`/`NSData` (decoded via `ImageIO` with EXIF orientation normalization) and dispatches `VNRequest` subclasses:

1. **`VNDetectBarcodesRequest` -> `ZXing-C++ 3.2.2` (`Apache-2.0`):**
   - Pure C++17, zero external dependencies, 10–40% ARM64 speedups in 3.x.
   - Supports QR, EAN-8/13, UPC-A/E, Code39/93/128, ITF, PDF417, DataMatrix, Aztec, and MaxiCode.
   - Maps directly to `VNBarcodeObservation` (normalized `[0,1]` bottom-left Vision bounding box, `symbology`, `payloadStringValue`, corner points).
2. **`VNRecognizeTextRequest` (Live Text OCR) -> `RapidOCR 1.4.4` / `PP-OCRv4` ONNX (`Apache-2.0`) vs. `Tesseract 5` (`Apache-2.0`):**
   - **Comparison:**
     - `Tesseract 5` (`Apache-2.0`) + `Leptonica` (`BSD-2-Clause`): Strong on clean scanned black-on-white pages, but fragile on macOS UI screenshots, dark mode, angled/scene text, and multi-column layouts; requires separate ~15–40 MB `.traineddata` per language and a separate runtime.
     - **`RapidOCR 1.4.4` / `PP-OCRv4` ONNX (`Apache-2.0`)**: 3-stage pipeline (DBNet text detection -> angle classifier -> SVTR-LCNet recognition) totaling **~14 MB** quantized INT8/FP16 ONNX models, running directly on our shared `ONNX Runtime 1.32.0` (`MLAS`). Superior accuracy on UI text, dark mode, PDFs, and rotated/multilingual text, with ~40–120 ms latency on modern ARM64/x86_64 CPUs.
   - **Decision:** Adopt **`RapidOCR` / `PP-OCRv4` ONNX** as the default `VNRecognizeTextRequest` backend (`VNRequestTextRecognitionLevelFast` uses mobile v4; `Accurate` uses higher-res input + angle classifier). Store models as read-only data assets under `/System/Library/Frameworks/Vision.framework/Resources/Models/` (downloaded/staged at image build time, never checked into git as blobs).
3. **`VNDetectFaceRectanglesRequest` & `VNDetectFaceLandmarksRequest` -> `YuNet` (`MIT`):**
   - `face_detection_yunet_2026may.onnx` (`MIT`, **~230 KB**), dynamic input resolution, outputs face bounding box + confidence + 5 facial landmarks (eyes, nose, mouth corners) in <15 ms on CPU via `ONNX Runtime`.
4. **`VNCoreMLRequest`:** Bridges directly into `CoreML.framework`'s `MLModel` with Vision image pre-processing (aspect-fill/fit crop + normalization).

### 5.3 `CoreML.framework`, `BNNS` & `MetalPerformanceShaders` Subset

1. **`CoreML.framework` (`.mlmodel` / `.mlpackage` / `.mlmodelc`):**
   - **Schema:** Compile Apple's permissive **`coremltools` `.proto` definitions (`BSD-3-Clause`**, `apple/coremltools` `mlmodel/format/*.proto`: `Model.proto`, `NeuralNetwork.proto`, `MIL.proto`, `TreeEnsemble.proto`, `FeatureTypes.proto`) with `protobuf-lite` (`BSD-3-Clause`).
   - **In-Process Lowering (`CoreML -> ONNX`):** Implement an in-process C++ graph lowerer (`MLModelCompiler`) translating:
     - `MLProgram` (MIL ops) & `NeuralNetwork` v1–v5 -> ONNX opset 18+ operators (Conv, MatMul, Gemm, BatchNorm, LayerNorm, Softmax, Attention/SDPA, Add/Mul/Relu/Gelu/SiLU, Resize, Reshape/Transpose).
     - `TreeEnsembleClassifier`/`Regressor`, `GLM`, `SVM`, `Normalizer`, `OneHotEncoder`, `Pipeline` -> `ai.onnx.ml` operators (natively executed by `ONNX Runtime 1.32.0`).
     - `.mlpackage` weight blobs (`Data/com.apple.CoreML/weights/weight.bin`) memory-mapped zero-copy into `Ort::Value` initializers.
   - **API Surface:** `MLModel` (`modelWithContentsOfURL:configuration:error:`, `predictionFromFeatures:error:`, `compileModelAtURL:error:`), `MLMultiArray` (Float32/Float16/Int32/Double), `MLFeatureValue`, `MLDictionaryFeatureProvider`, `MLModelConfiguration` (`computeUnits`: CPU-only / CPU+GPU).
2. **`Accelerate` `BNNS` & `vImage` Expansion:**
   - Expand `Frameworks/Accelerate/vImage.c` beyond its 3 existing functions (`vImage.c:1-147`) to add `vImageConvolve_ARGB8888`, `vImageTentConvolve_ARGB8888`, `vImageBoxConvolve_ARGB8888`, `vImageMatrixMultiply_ARGB8888`, `vImageConvert_PlanarFtoARGB8888`, and `vImageAffineWarp_ARGB8888` (used by both `CoreImage` CPU fallback and `Vision` pre-processing).
   - Add a pragmatic **`BNNS`** subset (`BNNSFilterCreateLayerConvolution`, `BNNSFilterCreateLayerFullyConnected`, `BNNSFilterCreateLayerActivation`, `BNNSFilterCreateLayerPooling`, `BNNSFilterApply`) backed by `libopenblas.a` (`cblas_sgemm`, already linked in `Frameworks/Accelerate/Makefile:17-25`).
3. **`MetalPerformanceShaders.framework` (Minimal Subset):**
   - Implement the highest-frequency primitives used by macOS creative/imaging apps: `MPSImageGaussianBlur`, `MPSImageBox`, `MPSImageLanczosScale`, `MPSImageSobel`, and `MPSMatrixMultiplication` (tiled Vulkan/Metal compute shaders over `P8-GPU-2`/`P8-GPU-3`).

---

## 6. Concrete Staged Implementation Plan (Proposed Stage 14: `P8-IMG-1..5`)

Following EdenOS's anti-churn roadmap conventions (last existing stage in `Docs/fleet/ROADMAP.md:365-371` is Stage 13 `P8-HW-1..5`), this track maps cleanly onto **Stage 14 (`P8-IMG-1..5`)** with strictly file-disjoint ownership and dual-arch (`arm64` + `amd64`) verification gates:

| Stage | Scope & File Ownership | Dependencies | Dual-Arch Verification Gate (`arm64` + `amd64`) |
|---|---|---|---|
| **`P8-IMG-1`** | **PDFium + OpenJPEG Staging & `CGPDF` Upgrade:** Add GN-free CMake builds in `contrib/openjpeg` (`2.5.4`) and `contrib/pdfium` (`chromium/8206`, no V8/XFA/Skia, linked to in-tree FreeType/PNG/JPEG/zlib/ICU/lcms2). Swap `O2PDFDocument`/`O2PDFPage` rendering to `PDFium`, upgrade `O2PDFContext` to `%PDF-1.7` + CID/Unicode `FontFile2` embedding, and verify `P8-DSK-3` `cgpdftoraster`. | `P8-FONT-1`, `P8-UX-1` | Both `sysroot-arm64` & `sysroot-amd64` build `libpdfium.a` with zero GPL/AGPL symbols; test suite renders PDF 1.7 (XRef stream, AES-256, CJK Type0, JPX, JBIG2, SMask) to golden PNGs (`PSNR > 45 dB`) and round-trips Unicode `CGPDFContext` output. |
| **`P8-IMG-2`** | **`PDFKit.framework`:** Create `Frameworks/PDFKit/` (`PDFDocument`, `PDFPage`, `PDFView` tiled 2x HiDPI renderer, `PDFSelection`, `PDFOutline`, `PDFAnnotation`, `PDFThumbnailView`). | `P8-IMG-1`, `P8-UX-1` | Dual-arch `PDFKit` unit/UI tests pass: search/highlight/copy text, outline navigation, annotation hit-testing, and 60 fps tiled scroll/zoom smoke test; unmodified `Skim.app` (`BSD`) opens and renders multi-page PDFs. |
| **`P8-IMG-3`** | **Modern `ImageIO` Codecs & Metadata:** Stage `contrib/libwebp` (`1.6.0`), `contrib/libavif` (`1.4.2` -> `dav1d`), `contrib/tinyexr` (`1.0.13` -> `zlib`), optional `ENABLE_JXL=1` (`libjxl 0.11.1` + `highway 1.3.0`); re-enable `-Dwebp=ON` in `BSD/lib/libtiff`; add `IIOExifParser`, `IIOIptcParser`, `libxml2` XMP `CGImageMetadata`, `cICP`/ICC wiring, IDCT subsampled thumbnails, and animated WebP/AVIF in `CGImageAnimation`. | `P8-MEDIA-3`, `P8-UX-1`, `P8-IMG-1` (`OpenJPEG`) | Dual-arch codec matrix test passes decode + encode + round-trip EXIF/IPTC/XMP/ICC metadata across PNG, APNG, JPEG, GIF, TIFF, BMP, ICNS, ICO, WebP (static+anim), AVIF (8/10-bit), JP2, EXR; JPEG 1/8 IDCT thumbnail benchmark >= 4x faster than full decode. |
| **`P8-IMG-4`** | **`CoreImage.framework` + `CALayer`/`NSView` Filter Hooks + `vImage` Expansion:** Extract `Frameworks/CoreImage/` (`MPL-2.0` DAG + ROI/DOD + linear `lcms2` working space + Tier-1 ~45 filters on `Metal`/Vulkan compute + `vImage` CPU fallback); stage `contrib/libzint` (`backend/` ONLY, `BSD-3-Clause`); wire `CIKernel` MSL -> `Iridium` SPIR-V and `CALayer.filters`/`NSView.contentFilters`. | `P8-GPU-2`, `P8-GPU-3`, `P8-UX-1` | Dual-arch test suite validates GPU vs. CPU parity (`max_abs_diff <= 2/255`) across all Tier-1 filters, verifies `CIQRCodeGenerator`/`CICode128`/`PDF417`/`Aztec` output decoded back by `ZXing-C++`, and renders a `CIGaussianBlur` `NSView.contentFilters` pass. |
| **`P8-IMG-5`** | **`Vision.framework`, `CoreML.framework`, `BNNS` & `MPS` Subset:** Stage `contrib/onnxruntime` (`1.32.0`, `MIT` minimal build) and `contrib/zxing-cpp` (`3.2.2`, `Apache-2.0`); implement `Frameworks/Vision/` (`VNDetectBarcodesRequest`, `VNRecognizeTextRequest` via `RapidOCR`/`PP-OCRv4`, `VNDetectFaceRectanglesRequest` via `YuNet`, `VNCoreMLRequest`), `Frameworks/CoreML/` (`.proto` -> ONNX lowerer + `MLModel`), `Accelerate` `BNNS` subset, and `Frameworks/MetalPerformanceShaders/` core 5 primitives. | `P8-IMG-3`, `P8-IMG-4`, `P8-GPU-3` | Dual-arch tests pass: `ZXing-C++` decodes 6 barcode symbologies, `RapidOCR` achieves >= 95% word accuracy on macOS UI + PDF Live Text fixtures, `YuNet` detects faces with 5 landmarks, `CoreML` executes reference `.mlmodel` + `.mlpackage` (CNN + TreeEnsemble) within `1e-4` of reference outputs, and `MPSMatrixMultiplication` matches `cblas_sgemm`. |

---

## 7. Key Technical Risks & Mitigations

1. **`PDFium` Thread-Safety & Global Init:** `FPDF_InitLibrary` and `FPDF_DOCUMENT` calls are not thread-safe. *Mitigation:* Serialize per-document calls behind a dedicated GCD serial queue in `PDFDocument` and guard global library init/shutdown with `dispatch_once`.
2. **Accidental Copyleft Leakage (`zint`, `libheif`, `libexif`, `Poppler`):** Upstream `zint` mixes `BSD-3-Clause` (`backend/`) and `GPL-3.0` (`frontend/`). *Mitigation:* Strip non-permissive directories at import time in `contrib/` and enforce an automated SPDX license-header check in the build script for all `contrib/` third-party additions.
3. **Binary & Sysroot Bloat (`libjxl`, OCR Models, `ONNX Runtime`):** Full builds of `ONNX Runtime` and `libjxl` can add >50 MB per architecture. *Mitigation:* Build `ONNX Runtime` with `--minimal_build` / `--disable_exceptions` / stripped C++ symbols (~6–9 MB), gate `libjxl` behind `ENABLE_JXL=1`, and package `PP-OCRv4` (~14 MB) + `YuNet` (~230 KB) as shared architecture-independent read-only resources (not duplicated per arch).
4. **Dual-Arch SIMD Divergence (`arm64` NEON vs. `amd64` AVX2):** `CoreImage` CPU fallback and `ONNX Runtime` MLAS may produce minor FP rounding differences across architectures. *Mitigation:* Enforce identical tolerances (`<= 2/255` for 8-bit sRGB imaging, `<= 1e-4` for FP32 ML inference) in both `arm64` and `amd64` CI verification gates.
