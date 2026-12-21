# Research Track #28: `Accelerate.framework` (`vecLib` / `vDSP` / `vImage` / `vForce` / `BLAS` / `LAPACK`) & `Compression` (`libcompression.dylib` + `NSData`) Upstream-First Dual-Arch Architecture

- **Status:** Architecture Specification (READ-ONLY Research Track #28 — for Director review before promoting to `Docs/fleet/ROADMAP.md`)
- **Scope:** Dual-arch (`arm64` + `amd64`), 100% permissively licensed, upstream-first design for:
  1. `Accelerate.framework` umbrella -> `vecLib.framework` (`libBLAS.dylib`, `libLAPACK.dylib`, `libvDSP.dylib`, `libvMisc.dylib`, `libLinearAlgebra.dylib`, `libSparse.dylib`, `libSparseBLAS.dylib`, `libQuadrature.dylib`, and Stage-14 `libBNNS.dylib` slot) + `vImage.framework`.
  2. `/usr/lib/libcompression.dylib` + `/usr/include/compression.modulemap` (`Compression` Clang/Swift module) + `Foundation` `NSData`/`NSMutableData` compression APIs.
- **Licensing Policy:** Strictly **ZERO GPL / AGPL** and **ZERO LGPL** across all math, DSP, imaging, and compression libraries (`BSD-3-Clause`, `BSD-2-Clause`, `0BSD`, `MIT`, `BSL-1.0`, `zlib`, `Apache-2.0`, `MPL-2.0` glue).
- **Stage 14 Composition:** Cleanly file-disjoint from `P8-IMG-4` (`CoreImage` + filter kernels) and `P8-IMG-5` (`Vision` / `CoreML` / `BNNS` / `MPS`).

---

## 1. Executive Summary & Key Architectural Decisions

1. **Correct the Umbrella & Sub-Library Topology (`Accelerate` -> `vecLib` + `vImage`):** Today EdenOS ships a flat `Accelerate.framework/Versions/A/Accelerate` (`compat 0.0.0`, `cur 0.0.0`, 272 exported symbols) with **no** `vecLib.framework`, **no** `vImage.framework`, and **no** sub-libraries (`libBLAS.dylib`, `libLAPACK.dylib`, `libvDSP.dylib`, `libvMisc.dylib`, etc.). Unmodified macOS binaries compiled against `Accelerate`, `vecLib`, `libBLAS`, `libLAPACK`, `libvDSP`, `libvMisc`, or `vImage` (`numpy`, `scipy`, `llama.cpp`, `whisper.cpp`, `ffmpeg`, `CoreAudio`/`AudioUnit` plugins) fail `dyld` load unless the exact nested re-export graph and install names exist in `sysroot-{arm64,amd64}/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/`.
2. **Reuse In-Tree `OpenBLAS 0.3.28` (`BSD-3-Clause`) with Pure-C `C_LAPACK=1` + Dual LP64/ILP64 Build:** EdenOS already builds `OpenBLAS 0.3.28` in `tools/build-math-media-upstream.sh:219-280`, but currently passes `ONLY_CBLAS=1 NO_LAPACK=1 NOFORTRAN=1 USE_THREAD=0`. Crucially, `OpenBLAS-0.3.28/Makefile.system:376-377` automatically enables pure-C **`C_LAPACK=1`** when `NOFORTRAN=1` and `NO_LAPACK=0`, compiling full BLAS + Netlib LAPACK 3.12 with Clang alone (zero `gfortran` dependency!). Building two static passes — LP64 (`libopenblas_lp64.a`) and ILP64 (`INTERFACE64=1 SYMBOLSUFFIX=64_`, `libopenblas_ilp64.a`) — lets `libBLAS.dylib` and `libLAPACK.dylib` serve legacy 32-bit, macOS 13.3+ `$NEWLAPACK`, and `$NEWLAPACK$ILP64` symbols simultaneously with zero symbol collisions and safe hidden-pointer complex-dot (`cdotc_`/`zdotc_`) shims.
3. **Upgrade `vDSP` (PocketFFT + Vectorized Kernels) & Add `vForce` (`SLEEF`, `BSL-1.0`):** Retain in-tree `PocketFFT` (`BSD-3-Clause`, already staged by `tools/build-math-media-upstream.sh:282-313`), fix `Frameworks/Accelerate/vDSP.c`'s thread-safety race and per-call `malloc()`, add `vDSP_DFT_*` (arbitrary `f * 2^n` via PocketFFT mixed-radix/Bluestein), `vDSP_biquad`/`vDSP_biquadm`, FIR/convolution/windowing/double-precision vector ops, and back `libvMisc.dylib` (`vForce.h` `vv*`/`VV*`) with upstream **`SLEEF` (`BSL-1.0`)** (1.0/3.5 ULP accuracy, NEON on `arm64`, SSE2 baseline on `amd64` with optional runtime AVX2 dispatch).
4. **Upgrade `vImage.framework` with Upstream `libyuv` (`BSD-3-Clause`) + Modular Kernels:** Promote `vImage` out of the 3-function stub in `Frameworks/Accelerate/vImage.c` into its own `vImage.framework` sub-framework (`current-version 627.1.1`) backed by upstream **`libyuv` (`BSD-3-Clause`)** for NEON/SSE2 planar YUV <-> ARGB conversions (`420Yp8_CbCr8ToARGB8888`, ITU-R 601/709), scaling, rotation, and alpha blending, plus a clean two-pass `kvImageGetTempBufferSize` engine and separable convolution/morphology/histogram kernels cleanly separated from `P8-IMG-4` (`CoreImage`).
5. **No `Compression.framework` Binary on macOS — Fix & Complete `/usr/lib/libcompression.dylib` + `compression.modulemap` + `Foundation` `NSData`:** Host macOS SDK inspection proves there is **no** `/System/Library/Frameworks/Compression.framework` binary; C/ObjC binaries link `/usr/lib/libcompression.dylib` and Clang/Swift `import Compression` resolves via `/usr/include/compression.modulemap`. EdenOS already has `Libraries/libcompression/`, but our audit uncovered **five concrete defects**: (a) **duplicate vendoring of `lzfse`** between `contrib/lzfse/` and `tools/build-compression-deps.sh`, (b) missing **`COMPRESSION_BROTLI` (`0xB02`)** (add upstream `google/brotli`, `MIT`), (c) **~95 leaked `_LZ4_*`/`_LZ4F_*`/`_lzfse_*` symbols** exported from `libcompression.dylib` (fix with `-Wl,-exported_symbols_list`), (d) **`compression_decode_buffer` truncation contract bug** returning `0` instead of `dst_size`, and (e) O(N) RAM-buffered streaming for LZFSE/LZ4 plus missing `Foundation` `NSDataCompressionAlgorithm` / `-compressedDataUsingAlgorithm:error:` methods.

---

## 2. Codebase & Host macOS SDK Audit (`file:line` Inventory)

### 2.1 Existing `Frameworks/Accelerate/` Audit

| File | Exact Lines | Current State & Gaps |
| :--- | :--- | :--- |
| `Frameworks/Accelerate/Makefile` | `:1-34` | Builds a single flat `Accelerate.framework/Versions/A/Accelerate` (`compat 0.0.0`, `cur 0.0.0`, verified via `otool -L`). Links `${THIRD_PARTY_MATH_MEDIA}/lib/libopenblas.a` and `libpocketfft.a` (`:23-25`). Produces **no** `vecLib.framework`, **no** `vImage.framework`, and **no** `libBLAS`/`libLAPACK`/`libvDSP`/`libvMisc`/`libLinearAlgebra`/`libSparse`/`libQuadrature` dylibs. |
| `Frameworks/Accelerate/Accelerate.h` | `:1-10` | Includes only `<Accelerate/vDSP.h>`, `<Accelerate/vImage.h>`, `<Accelerate/cblas.h>`. Missing `<vecLib/vecLib.h>`, `<vecLib/vForce.h>`, `<vecLib/lapack.h>`, `<vecLib/LinearAlgebra/LinearAlgebra.h>`, `<vecLib/Sparse/Solve.h>`, `<vecLib/Quadrature/Quadrature.h>`, `<vecLib/BNNS/bnns.h>`. |
| `Frameworks/Accelerate/cblas.h` & `cblas.c` | `cblas.h:1-84`, `cblas.c:1-215` | Declares 22 real-only CBLAS L1/L2/L3 functions (`cblas.h:18-77`) and exports 20 `$NEWLAPACK` aliases (`cblas.c:18-215`). **Missing:** all complex BLAS (`c*`/`z*`), all Fortran BLAS (`dgemm_`, `sgemm_`, `cdotc_`, `zdotc_`), all `$NEWLAPACK$ILP64` symbols, all LAPACK (`dgetrf_`, `dgesdd_`, `dpotrf_`, etc.), and Apple extensions (`appleblas_sgeadd`, `appleblas_dgeadd`, `catlas_*`, `BLASSetThreading`). |
| `Frameworks/Accelerate/vDSP.h` & `vDSP.c` | `vDSP.h:1-105`, `vDSP.c:1-277` | Implements 10 single-precision vector ops (`vDSP_vadd/vmul/vsmul/vsadd/dotpr/meanv/maxv/minv/vclr/vfill`, scalar loops except `dotpr` -> `cblas_sdot`), 4 split-complex converters (`ctoz`/`ztoc`/`ctozD`/`ztocD`), and 6 PocketFFT 1D FFTs (`fft_zip`/`zrop`/`zrip` + `D`). **Bugs & gaps:** (1) `get_cplan`/`get_rplan` (`vDSP.c:127-140`) mutate `setup->cplans[]`/`rplans[]` lazily **without synchronization** (data race when concurrent threads share an `FFTSetup`, which Apple guarantees is thread-safe); (2) `vDSP_fft_*` calls `malloc()`/`free()` on every invocation (`vDSP.c:177, 198, 224, 255`); (3) **zero** `vDSP_DFT_*`, `vDSP_biquad`/`vDSP_biquadm`, `vDSP_conv`/`vDSP_desamp`, window functions (`vDSP_hann_window`, `vDSP_hamm_window`, `vDSP_blkman_window`), `vDSP_vabs`/`vDSP_vsub`/`vDSP_vdiv`/`vDSP_vclip`/`vDSP_zvmul`/`vDSP_zvabs`/`vDSP_vdbcon`, or double-precision vector ops (`*D`). |
| `Frameworks/Accelerate/vImage.h` & `vImage.c` | `vImage.h:1-47`, `vImage.c:1-147` | Implements only **3 functions** (`vImagePremultiplyData_RGBA8888`, `vImageUnpremultiplyData_RGBA8888`, `vImageScale_ARGB8888`, plus `BGRA8888` macros). Ignores `tempBuffer` (`vImage.c:143`) and `flags` (`kvImageGetTempBufferSize` is NOT supported; returns `kvImageNoError` even on NULL pointers or OOM at `vImage.c:96,127,135,144`!). Missing `ARGB8888` premultiply/unpremultiply, `vImageAlphaBlend_ARGB8888`, YUV <-> ARGB (`vImageConvert_420Yp8_CbCr8ToARGB8888`), convolution, morphology, histogram, and `vImage_CGImageFormat`/`vImage_CVImageFormat`. |
| Built `sysroot-arm64/.../Accelerate` | `nm -gU` | Exports only **272 symbols** total (vs. **9,234 symbols** across host macOS `Accelerate.tbd`). |

### 2.2 Existing `Libraries/libcompression/`, `Foundation/NSData/`, & Duplicate Vendoring Audit

| Component | Exact File / Path | License & Version | Audit Findings & Duplicate Vendoring Risks |
| :--- | :--- | :--- | :--- |
| `contrib/lzfse/` | `contrib/lzfse/{Makefile,LICENSE,src/*.c}` | `BSD-3-Clause` (Apple `lzfse-1.0`) | **DUPLICATE VENDORING DETECTED:** `contrib/lzfse/Makefile:49-53` already builds and installs `sysroot-{arm64,amd64}/usr/lib/liblzfse.a` and `usr/include/lzfse.h`. However, `tools/build-compression-deps.sh:24-25,59-65,97-120` clones a **second copy** into `../build/upstream-src/lzfse` -> `../build/lzfse-{arm64,amd64}/lib/liblzfse.a`, and `Libraries/libcompression/Makefile:20,46-48` links that duplicate copy instead of `$(SYSROOT)/usr/lib/liblzfse.a`. **Fix:** Delete the `lzfse` fetch/build block from `tools/build-compression-deps.sh` and link `contrib/lzfse`'s staged `liblzfse.a`. |
| `Libraries/zlib/` | `Libraries/zlib/zlib.h:1-25` | `zlib` license (`1.3.2`) | Already staged as `/usr/lib/libz.1.dylib` on both `arm64` and `amd64`. Reused cleanly by `libcompression.dylib`. |
| `Libraries/liblzma/` | `Libraries/liblzma/Makefile:1-93` + `Frameworks/CoreText/xz/COPYING:1-20` | **`0BSD`** (`XZ Utils 5.8.3`; GPL scripts/LGPL `getopt_long` excluded) | Already staged as `/usr/lib/liblzma.5.dylib` (`compat 6.0.0`, `cur 6.3.0`, 114 exported symbols via `exports.txt`) on both `arm64` and `amd64`. Reused cleanly by `libcompression.dylib`. |
| `lz4` | `tools/build-compression-deps.sh:26-27,123-141` | `BSD-2-Clause` (`v1.10.0`) | Built out-of-tree into `../build/lz4-{arm64,amd64}/lib/liblz4.a` (`-mno-avx -mno-avx2` on `amd64`). Good — keep and extend `build-compression-deps.sh` with `google/brotli` (`MIT`). |
| `libzstd` | `sysroot-{arm64,amd64}/usr/lib/libzstd.1.dylib` | `BSD-3-Clause` (`1.6.0`) | Already staged in sysroot (not part of Apple `compression_algorithm`, used by `libarchive`/`os_log`). |
| `Libraries/libcompression/` | `Makefile:1-64`, `compression.h:1-125`, `libcompression.c:1-547` | `MPL-2.0` glue | **5 concrete defects:** (1) `COMPRESSION_BROTLI` (`0xB02`, `compression.h:27`) is unimplemented (`libcompression.c:267,341,375` fall through to error); (2) **~95 internal `_LZ4_*`, `_LZ4F_*`, `_lzfse_*` symbols leak** into `libcompression.dylib`'s export table (`nm -gU` verified — upstream `LZ4LIB_API`/`LZFSE_API` override `-fvisibility=hidden`, and `Makefile:31-35` omits `-Wl,-exported_symbols_list`); (3) `compression_decode_buffer` returns `0` instead of `dst_size` on destination overflow (`libcompression.c:130-132,324-326,338-340`), violating host SDK `/usr/include/compression.h:247-251`; (4) `process_buffered()` (`libcompression.c:377-449`) buffers entire LZFSE/LZ4 streams in RAM up to 256 MiB until `FINALIZE`; (5) missing `_compression_stream_init_with_state_buffer` (present in host `/usr/lib/libcompression.tbd`). |
| `Frameworks/Foundation/` | `Headers/Foundation/NSData.h:1-118`, `NSData/{NSData.m,NSMutableData.m}`, `Makefile:412-425` | `MIT`/`MPL-2.0` | **Zero** `NSDataCompressionAlgorithm` enum or `-compressedDataUsingAlgorithm:error:` / `-decompressedDataUsingAlgorithm:error:` / `-compressUsingAlgorithm:error:` / `-decompressUsingAlgorithm:error:` methods. `Foundation/Makefile` does not link `-lcompression`. |
| In-tree callers | `Frameworks/Security/KeychainCircle/PairingChannel.m:27,213-245`, `tools/tests/F176-corevideo-accelerate/F176-probe.c` | — | `Security` (`KeychainCircle`) already calls `compression_encode_buffer` / `compression_decode_buffer`; `F176-probe.c` pins `vImageScale_ARGB8888` to within 8 LSB (mean < 2 LSB) vs host macOS. |

### 2.3 Stage 14 (`P8-IMG-4` & `P8-IMG-5`) Coordination & File Ownership Boundary

From `Docs/fleet/ROADMAP.md:407-413` and `Docs/research/imaging-pdfkit-coreimage-vision-coreml-architecture.md:50,83-87,259-261,276-277`:
- **`P8-IMG-4`** currently lists `Frameworks/Accelerate/vImage.c` to add `CoreImage` CPU fallback kernels (`vImageConvolve_ARGB8888`, `vImageTentConvolve_ARGB8888`, `vImageBoxConvolve_ARGB8888`, `vImageMatrixMultiply_ARGB8888`, `vImageConvert_PlanarFtoARGB8888`, `vImageAffineWarp_ARGB8888`).
- **`P8-IMG-5`** owns `Frameworks/Accelerate/BNNS*` (`BNNSFilterCreateLayer*` / `BNNSFilterApply` backed by `libopenblas.a`) -> which will naturally compile into `vecLib.framework/Versions/A/libBNNS.dylib` once our umbrella topology lands!
- **Zero-Collision Architecture:** Split `vImage` into clean per-domain translation units inside `Frameworks/Accelerate/vImage/` (`vImage_buffer.c`, `vImage_alpha.c`, `vImage_geometry.c`, `vImage_convert_yuv.c`, `vImage_convolve.c`, `vImage_histogram.c`). Our `P8-ACCEL-3` builds the `vImage.framework` sub-framework and all core `libyuv`/alpha/scale/YUV/convolution/histogram primitives so `P8-IMG-4` simply links against `vImage.framework` without needing to touch `Frameworks/Accelerate/vImage.c` at all, and `P8-ACCEL-1` provides a clean empty/stub `libBNNS.dylib` re-export slot in `vecLib.framework` that `P8-IMG-5` populates in place.

---

## 3. Host macOS SDK `.tbd` & Closed-Source ABI Analysis

### 3.1 Exact Umbrella & Re-Export Topology (Verified from Host `MacOSX.sdk`)

Inspected directly from `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk`:

```text
/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate
  install-name:          /System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate
  current-version:       4.0.0   compatibility-version: 1.0.0   (0 own symbols; pure umbrella)
  LC_REEXPORT_DYLIB:
    ├── /System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vImage.framework/Versions/A/vImage
    │     current-version: 627.1.1  compatibility-version: 1.0.0  (774 SDK symbols)
    └── /System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A/vecLib
          current-version: 1121.0.0 compatibility-version: 1.0.0  (0 own symbols; pure sub-umbrella)
          LC_REEXPORT_DYLIB (9 sub-libraries):
            ├── .../vecLib.framework/Versions/A/libBLAS.dylib          (cur 1.0, 987 syms: 310 $NEWLAPACK, 310 $ILP64)
            ├── .../vecLib.framework/Versions/A/libLAPACK.dylib        (cur 1.0, 5579 syms: 2054 $NEWLAPACK, 2054 $ILP64)
            ├── .../vecLib.framework/Versions/A/libvDSP.dylib          (cur 1.0, 469 syms)
            ├── .../vecLib.framework/Versions/A/libvMisc.dylib         (cur 1121.0, 381 syms — includes vForce vv*/VV*)
            ├── .../vecLib.framework/Versions/A/libLinearAlgebra.dylib (cur 1.0, 42 syms)
            ├── .../vecLib.framework/Versions/A/libSparse.dylib        (cur 1.0, 462 syms)
            ├── .../vecLib.framework/Versions/A/libSparseBLAS.dylib    (cur 1.0, 127 syms)
            ├── .../vecLib.framework/Versions/A/libQuadrature.dylib    (cur 1.0, 1 sym: _quadrature_integrate)
            └── .../vecLib.framework/Versions/A/libBNNS.dylib          (cur 1.0, 412 syms — populated by P8-IMG-5)

/usr/lib/libcompression.dylib
  install-name:          /usr/lib/libcompression.dylib
  current-version:       1.0.0   compatibility-version: 1.0.0
  (NO Compression.framework binary exists on macOS; /usr/include/compression.modulemap defines
   `module Compression [system] { header "compression.h"; export *; link "compression"; }`)
```

**Backward-compatibility symlinks:** Legacy macOS binaries (pre-10.10 or hand-linked) occasionally reference `/System/Library/Frameworks/vecLib.framework/Versions/A/vecLib` directly. Staging a symlink `/System/Library/Frameworks/vecLib.framework -> Accelerate.framework/Versions/A/Frameworks/vecLib.framework` guarantees zero `dyld` lookup failures for older binaries as well.

### 3.2 macOS 13.3+ `$NEWLAPACK` & `$NEWLAPACK$ILP64` Symbol ABI

Verified from `vecLib.framework/Headers/lapack_version.h:6-20`, `lapack_types.h:24-30`, `blas_new.h:159-183`, and `vecLib.tbd`:

1. **Header Macro Mechanics:**
   - Default (legacy, pre-13.3): `cblas.h` / `clapack.h` bind un-suffixed `_cblas_dgemm`, `_dgemm_`, `_dgetrf_` with `int` (`__CLPK_integer` = 32-bit `int`).
   - `-DACCELERATE_NEW_LAPACK` (LP64, `__LAPACK_int` = `int`):
     ```c
     #define __LAPACK_ALIAS(sym) __asm("_" __STRING(sym) "$NEWLAPACK")
     ```
     Produces `_cblas_dgemm$NEWLAPACK`, `_dgemm_$NEWLAPACK`, `_dgetrf_$NEWLAPACK`, `_dgesdd_$NEWLAPACK`.
   - `-DACCELERATE_NEW_LAPACK -DACCELERATE_LAPACK_ILP64` (ILP64, `__LAPACK_int` = `long`, 64-bit):
     ```c
     #define __LAPACK_ALIAS(sym) __asm("_" __STRING(sym) "$NEWLAPACK$ILP64")
     ```
     Produces `_cblas_dgemm$NEWLAPACK$ILP64`, `_dgemm_$NEWLAPACK$ILP64`, `_dgetrf_$NEWLAPACK$ILP64`, `_dgesdd_$NEWLAPACK$ILP64`.
   - **Important `vecLib.tbd` detail:** For Fortran symbols in `libBLAS.dylib` and `libLAPACK.dylib`, Apple exports **both** underscore and non-underscore `$NEWLAPACK` forms for BLAS (e.g. `_dgemm_`, `_dgemm_$NEWLAPACK`, `_dgemm_$NEWLAPACK$ILP64`, `_dgemm$NEWLAPACK`, `_dgemm$NEWLAPACK$ILP64`) so both `blas_new.h` (`dgemm_` -> `_dgemm_$NEWLAPACK`) and legacy C/Fortran callers resolve.

2. **Coexistence Strategy (LP64 + ILP64 in One Dual-Arch Build, Zero Collisions):**
   - **Pass 1 (LP64):** Build `OpenBLAS 0.3.28` with `NOFORTRAN=1 C_LAPACK=1 NO_LAPACK=0 NO_LAPACKE=1 NO_SHARED=1 INTERFACE64=0` -> `libopenblas_lp64.a` (exports `_cblas_*`, `_dgemm_`, `_dgetrf_`, etc. using 32-bit `int`).
   - **Pass 2 (ILP64):** Build `OpenBLAS 0.3.28` with `NOFORTRAN=1 C_LAPACK=1 NO_LAPACK=0 NO_LAPACKE=1 NO_SHARED=1 INTERFACE64=1 SYMBOLSUFFIX=64_` -> `libopenblas_ilp64.a` (exports `_cblas_*64_`, `_dgemm_64_`, `_dgetrf_64_`, etc. using 64-bit `int64_t`/`long` — **zero** symbol overlap with Pass 1!).
   - **Alias Generation (Automated, Not Hand-Typed):** Generate thin C/asm alias tables at build time (a ~120-line Python generator driven by the exact symbol list) emitting:
     - Legacy `_sym` -> direct export from `libopenblas_lp64.a`
     - `_sym$NEWLAPACK` -> `.set` / `__asm` alias or thin tail-call thunk to LP64 `_sym`
     - `_sym$NEWLAPACK$ILP64` -> thin tail-call thunk to ILP64 `_sym64_`
   - **Critical Complex Return-Value ABI (`cdotc_`, `zdotc_`, `cdotu_`, `zdotu_`):**
     - Verified in host SDK `blas_new.h:159-183`: Apple's `$NEWLAPACK` and `$NEWLAPACK$ILP64` Fortran complex dot functions use the **f2c hidden-pointer ABI** (`void cdotc_(__LAPACK_float_complex *ret_val, const __LAPACK_int *N, ...)`), NOT C99 `_Complex` struct-by-value return in SIMD registers (`s0,s1` / `d0,d1` on `arm64`, `xmm0` / `xmm0,xmm1` on `x86_64`)!
     - Because OpenBLAS compiled with Clang returns `_Complex` in registers by default, directly aliasing `_cdotc_$NEWLAPACK` to OpenBLAS's `_cdotc_` **would corrupt the stack/registers and crash `scipy` / `numpy` on both `arm64` and `amd64`**.
     - **Fix:** Never alias `cdotc_`/`zdotc_`/`cdotu_`/`zdotu_` directly. Implement all 8 variants (LP64 + ILP64, `$NEWLAPACK` + `$NEWLAPACK$ILP64` + legacy) as explicit 4-line C wrappers that write `*ret_val` by calling `cblas_cdotc_sub` / `cblas_zdotc_sub` / `cblas_cdotu_sub` / `cblas_zdotu_sub` (and their `64_` ILP64 counterparts), which always take the output pointer explicitly and are 100% immune to complex-return ABI divergence!

3. **What Real Unmodified macOS Binaries Bind at `dyld` Load Time:**
   - **NumPy 2.x / SciPy 1.14+ (macOS wheels):** Compiled with `-DACCELERATE_NEW_LAPACK -DACCELERATE_LAPACK_ILP64` (SciPy ILP64) and `-DACCELERATE_NEW_LAPACK` (NumPy LP64). Binds `Accelerate.framework` -> `libBLAS.dylib` (`_cblas_dgemm$NEWLAPACK`, `_cblas_sgemm$NEWLAPACK`, `_cblas_zgemm$NEWLAPACK`, `_dgemm_$NEWLAPACK$ILP64`) and `libLAPACK.dylib` (`_dgetrf_$NEWLAPACK`, `_dgesdd_$NEWLAPACK`, `_dsyevd_$NEWLAPACK`, `_dpotrf_$NEWLAPACK`, `_dgelsd_$NEWLAPACK`, plus `$ILP64` twins).
   - **`llama.cpp` / `whisper.cpp` (CPU Accelerate backend):** Binds `_cblas_sgemm` (or `_cblas_sgemm$NEWLAPACK`), `_cblas_sgemv`, `_vDSP_dotpr`, `_vDSP_vsmul`, `_vDSP_vadd`.
   - **`CoreAudio` / DAW / AudioUnit plugins (`FFmpeg`, `JUCE`, `WebRTC`):** Binds `libvDSP.dylib` (`_vDSP_create_fftsetup`, `_vDSP_fft_zrip`, `_vDSP_fft_zrop`, `_vDSP_DFT_zrop_CreateSetup`, `_vDSP_biquad`, `_vDSP_biquadm`, `_vDSP_hann_window`, `_vDSP_conv`) and `libvMisc.dylib` (`_vvexpf`, `_vvlogf`, `_vvsinf`, `_vvcosf`, `_vvsincosf`, `_vvpowf`, `_vvsqrtf`).

### 3.3 `vDSP` Exact Semantics & Contract

- **Packed Real-FFT Layout (`vDSP_fft_zrip` / `vDSP_fft_zrop` / `vDSP_DFT_zrop`):**
  - Real signal `x[0..N-1]` is packed into `N/2` split-complex pairs: `realp[j] = x[2*j]`, `imagp[j] = x[2*j+1]` (typically via `vDSP_ctoz((const DSPComplex *)x, 2, &split, 1, N/2)`).
  - **Forward (`kFFTDirection_Forward = +1`):** Output is scaled by **`2.0`** per Apple's specification (`realp[0] = 2 * Re(X[0])` [DC], `imagp[0] = 2 * Re(X[N/2])` [Nyquist], `realp[k] = 2 * Re(X[k])`, `imagp[k] = 2 * Im(X[k])` for `1 <= k < N/2`).
  - **Inverse (`kFFTDirection_Inverse = -1`):** Output is scaled by **`1.0`**, so Forward followed by Inverse scales the original signal by **`2 * N`** (callers multiply by `1.0f / (2.0f * N)` via `vDSP_vsmul`).
  - **Thread-Safety & Allocation Fix:** Current `vDSP.c:127-140` lazily allocates `setup->cplans[log2n]` without locking and calls `malloc()` on every FFT. Replace with: (1) pre-allocating `cplans[0..Log2n]` and `rplans[1..Log2n]` inside `vDSP_create_fftsetup` (making `FFTSetup` strictly immutable and lock-free thread-safe at execution time), and (2) using stack scratch (`double stack_buf[2048]`) for `N <= 1024` and thread-local reusable scratch buffers for larger `N` (zero heap traffic on audio real-time threads!).
- **`vDSP_DFT_*` (`vDSP_DFT_zop_CreateSetup`, `vDSP_DFT_zrop_CreateSetup`, `vDSP_DFT_Execute`):** Supports lengths `N = f * 2^n` where `f in {1, 3, 5, 15}` (and arbitrary lengths via PocketFFT's Bluestein algorithm). Uses the same 2x forward scaling on `zrop` real DFTs and 1x on `zop` complex DFTs.
- **`vDSP_biquad` & `vDSP_biquadm`:**
  - `vDSP_biquad_CreateSetup(const double *coefficients, vDSP_Length M)`: `M` cascaded 2nd-order sections, 5 coefficients per section `[b0, b1, b2, a1, a2]` in `double` precision. Difference equation: $y[n] = b_0 x[n] + b_1 x[n-1] + b_2 x[n-2] - a_1 y[n-1] - a_2 y[n-2]$.
  - Caller provides `float *Delay` of length **`2 * M + 2`** (`Delay[0..1]` for input history, `Delay[2*m..2*m+1]` for section `m` output history); `vDSP_biquad` updates `Delay` in place and is re-entrant across threads if each thread has its own `Delay`.
  - `vDSP_biquadm_CreateSetup`: `M` sections x `N` channels with **internal mutable state** inside `vDSP_biquadm_Setup` (non-reentrant per SDK `vDSP.h:438-440`); supports `vDSP_biquadm_ResetState`, `vDSP_biquadm_CopyState`, `vDSP_biquadm_SetCoefficientsSingle`/`Double`, and `vDSP_biquadm_SetActiveFilters`.
- **Strides, Alignment & Denormals:** `vDSP_Stride` is signed `long` (`int64_t` on LP64) — negative strides traverse backwards from the initial pointer (`A[i * IA]`). Do not assume 16-byte alignment (handle unaligned head/tail cleanly). Preserve IEEE-754 `NaN` propagation (e.g., `vDSP_maxv`/`vDSP_minv` follow IEEE compare semantics without crashing on `N == 0`).

### 3.4 `vImage` Exact Semantics & Contract

- **Two-Pass Scratch Buffer Contract (`kvImageGetTempBufferSize = 0x100`):** When a caller passes `flags | kvImageGetTempBufferSize` to `vImageScale_*`, `vImageConvolve_*`, `vImageBoxConvolve_*`, `vImageTentConvolve_*`, or `vImageAffineWarp_*`, the function performs **zero pixel work** and returns the required temporary buffer size in bytes as a non-negative `vImage_Error` (`>= 0`). Passing a negative return value signals an error (`kvImageNullPointerArgument = -21776`, `kvImageMemoryAllocationError = -21773`, `kvImageInvalidParameter = -21770`, `kvImageBufferSizeMismatch = -21766`). Passing `tempBuffer == NULL` without `kvImageGetTempBufferSize` allocates internally and frees before return.
- **Border Handling Flags:** Support `kvImageEdgeExtend (0x8)`, `kvImageBackgroundColorFill (0x4)`, `kvImageTruncateKernel (0x10)`, `kvImageLeaveAlphaUnchanged (0x1)`, `kvImageCopyInPlace (0x2)`, `kvImageHighQualityResampling (0x20)`.
- **Alpha Channel Order:** Distinguish `ARGB8888` (alpha at byte `0`: `[A, R, G, B]`) from `RGBA8888`/`BGRA8888` (alpha at byte `3`: `[R, G, B, A]` / `[B, G, R, A]`)! Current `vImage.c` only implements `RGBA8888` (`s[3]`). Add `vImagePremultiplyData_ARGB8888`, `vImageUnpremultiplyData_ARGB8888`, `vImageAlphaBlend_ARGB8888` (Porter-Duff source-over on premultiplied pixels), and `vImageAlphaBlend_NonpremultipliedToPremultiplied_ARGB8888`.
- **Planar YUV <-> ARGB (`CoreVideo` / `AVFoundation` / `CoreImage`):** Implement `vImageConvert_YpCbCrToARGB_GenerateConversion` (using exported `kvImage_YpCbCrToARGBMatrix_ITU_R_601_4` and `kvImage_YpCbCrToARGBMatrix_ITU_R_709_2` structs), `vImageConvert_420Yp8_CbCr8ToARGB8888` (NV12 -> ARGB/BGRA), `vImageConvert_420Yp8_Cb8_Cr8ToARGB8888` (I420 -> ARGB), and `vImageConvert_ARGB8888To420Yp8_CbCr8`, delegating the hot SIMD paths directly to upstream **`libyuv`** (`NV12ToARGB`, `I420ToARGB`, `ARGBToNV12`, `ARGBScale`, `ARGBRotate`, `ARGBBlend`).

### 3.5 `vForce` (`vecLib/vForce.h` in `libvMisc.dylib`)

- All `vForce.h` functions use Fortran-style pass-by-pointer count `const int *n`: e.g., `void vvexpf(float *y, const float *x, const int *n)`, `void vvsincosf(float *z, float *y, const float *x, const int *n)`, `void vvpowf(float *z, const float *y, const float *x, const int *n)` (**note argument order:** `vvpowf(z, y, x, n)` computes `z[i] = powf(x[i], y[i])`, whereas `vvpowsf(z, y, x, n)` raises vector `x` to scalar `*y`!).
- `libvMisc.dylib` also exports uppercase Fortran aliases (`_VVEXPF`, `_VVEXPF_`, `_VVEXP`, `_VVEXP_`, etc.) — generate these as thin `__asm` aliases to the `vv*` C entry points.
- **Accuracy Target:** `SLEEF` `u10` (`<= 1.0 ULP`) for `double` and `float` elementary functions (`exp`, `exp2`, `expm1`, `log`, `log2`, `log10`, `log1p`, `sin`, `cos`, `tan`, `sincos`, `asin`, `acos`, `atan`, `atan2`, `sinh`, `cosh`, `tanh`, `asinh`, `acosh`, `atanh`, `pow`, `cbrt`, `sqrt`, `rsqrt`, `fabs`, `ceil`, `floor`, `fmod`, `copysign`, `rec`, `div`).

### 3.6 `libcompression.dylib` Wire Framing & `NSData` Contract

| Algorithm | Enum Value | Wire Format | Streaming Backend |
| :--- | :--- | :--- | :--- |
| `COMPRESSION_LZFSE` | `0x801` | Apple `bvx2`/`bvx1`/`bvxn`/`bvx-` blocks terminated by `bvx$` (`contrib/lzfse`) | Chunked block streaming (64 KiB–1 MiB input blocks -> independent `bvx*` blocks + single trailing `bvx$` on `FINALIZE`; decoder strips/reassembles per-block without O(N) RAM buffering). |
| `COMPRESSION_LZ4` | `0x100` | Apple `bv41` (`[4B magic][4B u32 raw_sz][4B u32 cmp_sz][payload]`) / `bv4-` (`[4B magic][4B u32 raw_sz][raw]`) / `bv4$` (`[4B end]`) framing around raw `LZ4_compress_default` blocks; decoder also accepts standard `0x184D2204` LZ4 frames. | True block-by-block streaming: encode emits 64 KiB–1 MiB `bv41`/`bv4-` blocks incrementally and emits `bv4$` on `FINALIZE`; decode parses 12-byte/8-byte headers incrementally with constant O(block_size) memory. |
| `COMPRESSION_LZ4_RAW` | `0x101` | Raw LZ4 block (`LZ4_compress_default` / `LZ4_decompress_safe`), no header/footer. | One-shot buffer or `FINALIZE`-flushed single block (per Apple spec, `LZ4_RAW` is unframed). |
| `COMPRESSION_ZLIB` | `0x205` | **Raw RFC 1951 deflate** (`windowBits = -15`, NO 2-byte zlib header, NO Adler-32 trailer, encode level 5). | Native streaming via sysroot `/usr/lib/libz.1.dylib` (`deflate`/`inflate`). |
| `COMPRESSION_LZMA` | `0x306` | **XZ container** (`0xFD '7' 'z' 'X' 'Z' 0x00`, encode level 6, `LZMA_CHECK_CRC64`). | Native streaming via sysroot `/usr/lib/liblzma.5.dylib` (`lzma_code`). |
| `COMPRESSION_BROTLI` | `0xB02` | **Raw RFC 7932 Brotli stream** (`google/brotli` `MIT`, default quality 6 / window 22). | Native streaming via `BrotliEncoderCompressStream` / `BrotliDecoderDecompressStream`. |

- **`compression_decode_buffer` Truncation Contract Fix:** Per host SDK `/usr/include/compression.h:247-251`, when `dst_size` is too small to hold the full decompressed output, **write the first `dst_size` bytes and return `dst_size`** (never `0`!).
  - `LZFSE`: `lzfse_decode_buffer` already returns `dst_size`.
  - `ZLIB`: when `inflate(&zs, Z_FINISH)` returns `Z_OK` or `Z_BUF_ERROR` with `zs.avail_out == 0`, return `dst_size`.
  - `LZMA`: when `lzma_code(&ls, LZMA_FINISH)` returns `LZMA_OK` with `ls.avail_out == 0`, return `dst_size`.
  - `BROTLI`: when `BrotliDecoderDecompressStream` returns `BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT`, return `dst_size`.
  - `LZ4`: when a `bv41` block's `raw_sz > dst_size - dst_off`, decompress into a scratch block (or `LZ4_decompress_safe_partial`), copy `dst_size - dst_off` bytes, and return `dst_size`.
- **`Foundation` `NSData` / `NSMutableData` Wiring (`macOS 10.15+`):**
  - Add `NSDataCompressionAlgorithm` (`LZFSE = 0`, `LZ4 = 1`, `LZMA = 2`, `Zlib = 3`) in `Frameworks/Foundation/Headers/Foundation/NSData.h`.
  - Implement `-compressedDataUsingAlgorithm:error:`, `-decompressedDataUsingAlgorithm:error:` in `Frameworks/Foundation/NSData/NSData.m` and `-compressUsingAlgorithm:error:`, `-decompressUsingAlgorithm:error:` in `Frameworks/Foundation/NSData/NSMutableData.m` using `compression_stream_init`/`process`/`destroy` in 64 KiB chunks (so large `NSData` objects compress/decompress in bounded memory and return `NSError` in `NSCocoaErrorDomain` on invalid data or unsupported algorithm).

---

## 4. Permissive Upstream-First Library Evaluation (ZERO GPL / AGPL / LGPL)

### 4.1 Component Selection Matrix

| Subsystem | Recommended Upstream | Repo / Version | License | Alternatives Evaluated & Why Rejected | Dual-Arch (`arm64` + `amd64`) Build Notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **BLAS + LAPACK (LP64 & ILP64)** | **`OpenBLAS`** *(already staged!)* | `OpenMathLib/OpenBLAS` `v0.3.28` | `BSD-3-Clause` | `BLIS` + `libflame` (`BSD-3-Clause`, lacks full Netlib LAPACK 3.12 coverage); `Reference-LAPACK` alone (unoptimized BLAS). | `arm64`: `TARGET=ARMV8` (NEON). `amd64`: `TARGET=GENERIC` + `-msse2 -mno-avx -mno-avx2` for QEMU TCG Penryn safety (optional `DYNAMIC_ARCH=1 DYNAMIC_LIST="PRESCOTT CORE2 NEHALEM HASWELL"` once HVF/bare-metal `amd64` runtime dispatch is validated — `TARGET=GENERIC` guarantees zero SIGILL on TCG). Both passes use `NOFORTRAN=1 C_LAPACK=1 NO_LAPACK=0 NO_LAPACKE=1 USE_THREAD=1 NUM_THREADS=64` (Pass 1: `INTERFACE64=0`; Pass 2: `INTERFACE64=1 SYMBOLSUFFIX=64_`). |
| **vDSP FFT / DFT** | **`PocketFFT`** *(already staged!)* | `malfet/pocketfft` (C99) | `BSD-3-Clause` | `KissFFT` (slower on non-pow2/large N); `pffft` (power-of-2/small factors only, single-precision only); `MuFFT` (SSE/AVX focused, no arbitrary Bluestein DFT). | Pure C99, compiles cleanly with Clang for `arm64` + `amd64` (`-mno-avx -mno-avx2`), handles arbitrary radix + Bluestein for `vDSP_DFT_*`, supports both `float` (via `double` internal) and `double` (`*D`). |
| **vDSP Vector / Biquad / FIR** | **Portable Clang SIMD C11** + `OpenBLAS` (`dotpr`/`mmul`) | Native `MPL-2.0` + `OpenBLAS` | `MPL-2.0` / `BSD-3-Clause` | `NE10` (ARM-only, archived); `Eigen` (heavy C++ template compile time for simple C strided loops). | Clang `-O3 -fno-math-errno` auto-vectorizes unit-stride `vDSP` loops into NEON (`arm64`) and SSE2 (`amd64`), with explicit NEON/SSE2 fast paths for `vDSP_biquad`, `vDSP_conv`, and `vDSP_mmul` (delegated to `cblas_sgemm`/`cblas_dgemm`). |
| **vForce (`libvMisc.dylib`)** | **`SLEEF`** | `shibatch/sleef` `v3.7` / `v3.8` | `BSL-1.0` | `arm-optimized-routines` (`MIT`, ARM64-centric, no x86_64 SIMD); `libmvec` (`LGPL-2.1`, glibc-coupled — rejected). | CMake cross-build: `arm64` enables `SLEEF_ENABLE_ADVSIMD` (NEON); `amd64` enables `SLEEF_ENABLE_SSE2` (`-mno-avx -mno-avx2` for TCG safety; `SLEEF_BUILD_DFT=OFF`, `SLEEF_BUILD_TESTS=OFF`, `SLEEF_BUILD_QUAD=OFF`, static `libsleef.a`). Gives 1.0 ULP (`u10`) accuracy across all `vv*` functions. |
| **vImage YUV / Scale / Blend / Rotate** | **`libyuv`** + in-tree **`LittleCMS 2`** | `chromium.googlesource.com/libyuv/libyuv` (pinned commit) | `BSD-3-Clause` | `libswscale` (LGPL-2.1 — already in sysroot for FFmpeg, avoid pulling LGPL into `Accelerate`); `Highway` (`Apache-2.0`, useful later for generic SIMD, overkill for YUV/ARGB). | Build static `libyuv.a` (`arm64`: NEON enabled; `amd64`: `-msse2 -mssse3 -mno-avx -mno-avx2 -DLIBYUV_DISABLE_AVX2=1` for TCG safety). Handles `NV12`/`I420` <-> `ARGB`/`BGRA`, `ARGBScale` (bilinear/box/linear), `ARGBRotate`, `ARGBBlend`, `ARGBAttenuate`/`ARGBUnattenuate`. Pair with clean `MPL-2.0` Lanczos3, separable box/tent/general convolution, morphology, and histogram kernels. |
| **Sparse / LinearAlgebra / Quadrature** | **`Eigen` (header-only `MPL-2.0` subset)** + `OpenBLAS` | `libeigen/eigen` `3.4.0` (`EIGEN_MPL2_ONLY`) | `MPL-2.0` | **`SuiteSparse` LICENSE TRAP:** `UMFPACK`, `SPQR`, and `CHOLMOD/{Supernodal,MatrixOps,Modify,Partition}` are **GPL-2.0+**; `KLU`/`BTF`/`LDL`/`CXSparse`/`CHOLMOD/Core` are **LGPL-2.1+**. Only `SuiteSparse_config`, `AMD`, `CAMD`, `COLAMD`, `CCOLAMD` are `BSD-3-Clause`. Using `Eigen` with `-DEIGEN_MPL2_ONLY` enforces 100% permissive `MPL-2.0` at compile time! | Header-only C++17 compiled with `-DEIGEN_MPL2_ONLY` backs `libSparse.dylib` (`SparseFactor` Cholesky/LDLT/QR/LU via `SimplicialLDLT`/`SparseQR`/`SparseLU`) and `libLinearAlgebra.dylib` (`la_solve`, `la_matrix_product`, `la_norm_as_float` via `OpenBLAS`). `libQuadrature.dylib` (`quadrature_integrate`) is a single ~250-LOC adaptive Gauss-Kronrod G7-K15/G10-K21 integrator (`MPL-2.0`). |
| **Compression (`libcompression.dylib`)** | **In-tree `contrib/lzfse` + `Libraries/zlib` + `Libraries/liblzma` + `lz4` + `google/brotli`** | `lzfse-1.0`, `zlib 1.3.2`, `xz 5.8.3`, `lz4 1.10.0`, `brotli 1.1.0` | `BSD-3`, `zlib`, `0BSD`, `BSD-2`, `MIT` | Zero GPL/LGPL; eliminates duplicate `lzfse` clone in `build-compression-deps.sh`. | Build `brotli` static (`libbrotlicommon.a`, `libbrotlienc.a`, `libbrotlidec.a`) via CMake in `tools/build-compression-deps.sh` with `-fvisibility=hidden` + `-mno-avx -mno-avx2` on `amd64`. Link all 3 static libs (`liblzfse.a` from sysroot, `liblz4.a`, `libbrotli*.a`) into `libcompression.dylib` with strict `-Wl,-exported_symbols_list,exports.txt`. |

---

## 5. Dual-Arch Packaging, Binary Hygiene & Parity Probe Strategy

### 5.1 Mach-O Re-Export & Export Hygiene Rules

1. **Exact Install Names & Versions:** Every sub-library must carry its exact macOS install name (`otool -D`) and version numbers from Section 3.1:
   - `Accelerate`: `-Wl,-install_name,/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate -Wl,-compatibility_version,1.0.0 -Wl,-current_version,4.0.0 -Wl,-reexport_framework,vecLib -Wl,-reexport_framework,vImage`
   - `vecLib`: `-Wl,-install_name,/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A/vecLib -Wl,-compatibility_version,1.0.0 -Wl,-current_version,1121.0.0` + `-Wl,-reexport_library,.../lib{BLAS,LAPACK,vDSP,vMisc,LinearAlgebra,Sparse,SparseBLAS,Quadrature,BNNS}.dylib`
   - `vImage`: `-Wl,-install_name,/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vImage.framework/Versions/A/vImage -Wl,-compatibility_version,1.0.0 -Wl,-current_version,627.1.1`
   - `libcompression.dylib`: `-Wl,-install_name,/usr/lib/libcompression.dylib -Wl,-compatibility_version,1.0.0 -Wl,-current_version,1.0.0 -Wl,-exported_symbols_list,Libraries/libcompression/exports.txt` (exporting **only** the 14 public `_compression_*` symbols — zero `_LZ4_*`/`_lzfse_*`/`_Brotli*` leaks!).
2. **Sysroot, SDK & `mkimage.sh` Staging:**
   - Install `Accelerate.framework` (with nested `Versions/A/Frameworks/{vecLib,vImage}.framework`) and `/System/Library/Frameworks/vecLib.framework` symlink into both `../build/sysroot-{arm64,amd64}` and the EdenOS SDKs.
   - Install `/usr/include/compression.modulemap` and wire `extern module Compression "compression.modulemap"` in `usr/include/module.modulemap` so Clang/Swift `import Compression` works out of the box.
   - Verify `otool -L` on every dylib has **zero** `/opt/homebrew`, `/usr/local`, `/Users/`, or `@rpath` leaks, and `lipo -archs` matches `arm64` / `x86_64` strictly.
   - Ad-hoc `codesign -s - --force` every dylib on both architectures.

### 5.2 Host-First & Dual-Arch QEMU Parity Probe Matrix

All probes compile cleanly on host macOS (generating golden reference outputs) and execute inside EdenOS QEMU on **both `arm64` and `amd64`** with `FAILS=0`:

| Probe Suite | Test Coverage | Pass/Fail Tolerance vs. Host macOS |
| :--- | :--- | :--- |
| **`P8-ACCEL-1` (BLAS + LAPACK + Umbrella)** | (1) `otool -D`/`-L` + `dyld` symbol resolution via `Accelerate`, `vecLib`, `libBLAS`, `libLAPACK` independently; (2) LP64 legacy, `$NEWLAPACK`, and `$NEWLAPACK$ILP64` `sgemm`/`dgemm`/`cgemm`/`zgemm`, `cdotc_`/`zdotc_` complex-return ABI check, `dgetrf`+`dgetrs` (LU), `dpotrf` (Cholesky), `dgesdd`/`dgesvd` (SVD), `dsyevd` (eigenvalues), `dgels` (least-squares); (3) **Unmodified host-compiled macOS Mach-O binary** compiled with `-framework Accelerate -DACCELERATE_NEW_LAPACK -DACCELERATE_LAPACK_ILP64` running unmodified on EdenOS `arm64` and `amd64`. | `rel_err <= 1e-5` (float32) and `<= 1e-12` (float64) on GEMM/LU/Cholesky/SVD residuals ($\|A - U\Sigma V^T\|_F / \|A\|_F$); exact sign/conjugate match on `cdotc_`/`zdotc_`. |
| **`P8-ACCEL-2` (`vDSP` + `vForce` + `LinearAlgebra`/`Sparse`/`Quadrature`)** | (1) `vDSP_fft_zrip`/`zrop`/`zip` (+ `D`) across `Log2N = 4..14` verifying 2x forward scale and `2*N` round-trip, plus 4-thread concurrent `FFTSetup` stress test (0 races/leaks); (2) `vDSP_DFT_zrop` for non-pow2 `N = 48, 80, 240, 960`; (3) `vDSP_biquad` & `vDSP_biquadm` impulse/frequency response vs host; (4) `vForce` `vvexpf`/`vvlogf`/`vvsinf`/`vvcosf`/`vvsincosf`/`vvpowf`/`vvsqrtf`/`vvrsqrtf` (+ `double`) across normal, subnormal, `0`, `-0`, `NaN`, `±Inf`; (5) `SparseFactor` (SPD Cholesky + QR) & `quadrature_integrate` ($\int_0^\pi \sin(x)\,dx = 2$). | `vDSP` FFT/DFT: `max_abs_err <= 1e-5` (f32), `<= 1e-12` (f64); `vForce`: `<= 1.5 ULP` vs host macOS across 10k test points; `Sparse`/`Quadrature`: `rel_err <= 1e-10`. |
| **`P8-ACCEL-3` (`vImage.framework`)** | (1) `kvImageGetTempBufferSize` two-pass contract (positive byte size, no mutation); (2) `vImagePremultiplyData`/`UnpremultiplyData` for `ARGB8888` & `RGBA8888`, `vImageAlphaBlend_ARGB8888`; (3) `vImageScale_ARGB8888` (bilinear & `kvImageHighQualityResampling` Lanczos3, preserving `F176` parity); (4) `vImageConvert_420Yp8_CbCr8ToARGB8888` (ITU-R 601 & 709) + round-trip; (5) `vImageBoxConvolve`/`TentConvolve`/`Convolve`/`MatrixMultiply`/`HistogramCalculation` with `kvImageEdgeExtend` & `kvImageBackgroundColorFill`. | Exact (`0 LSB`) on alpha premultiply/blend/histogram; `max_abs_diff <= 2 LSB` on YUV<->ARGB & convolutions; `<= 8 LSB` (mean `< 2 LSB`) on Lanczos3 scaling vs host macOS. |
| **`P8-ACCEL-4` (`libcompression.dylib` + `Foundation` `NSData`)** | (1) Export table hygiene (`nm -gU` has ONLY `_compression_*` symbols, 0 leaked `_LZ4_*`/`_lzfse_*`/`_Brotli*`); (2) **Bidirectional host <-> guest cross-decode interop** across all 6 algorithms (`LZFSE`, `LZ4`, `LZ4_RAW`, `ZLIB`, `LZMA`, `BROTLI`): host macOS compresses -> EdenOS guest decompresses AND EdenOS guest compresses -> host macOS decompresses (both one-shot buffer and 257-byte-chunked streaming); (3) `compression_decode_buffer` truncation contract (returns `dst_size`, not `0`); (4) `NSData` `-compressedDataUsingAlgorithm:error:` / `-decompressedDataUsingAlgorithm:error:` and `NSMutableData` in-place variants across all 4 `NSDataCompressionAlgorithm` values + corrupt-input `NSError` check. | 100% bit-exact SHA-256 match on all 6 algorithms x 2 directions x 2 modes (buffer + streaming) + unmodified host-compiled `libcompression` binary passing on EdenOS `arm64` & `amd64`. |

---

## 6. Recommended Staged Work Packages (`P8-ACCEL-1` .. `P8-ACCEL-4`)

Designed to be **100% file-disjoint** with each other and with Stage 14 (`P8-IMG-4`, `P8-IMG-5`):

| WP | Scope & Concrete Owned File Paths | Dependencies | Pass / Fail Gate |
| :--- | :--- | :--- | :--- |
| **`P8-ACCEL-1`** | **`Accelerate`/`vecLib` Umbrella Topology + Dual LP64/ILP64 `libBLAS.dylib` & `libLAPACK.dylib` (`$NEWLAPACK` / `$NEWLAPACK$ILP64`):** Upgrade `OpenBLAS 0.3.28` in `tools/build-math-media-upstream.sh` to build pure-C `C_LAPACK=1` LP64 + ILP64 (`INTERFACE64=1 SYMBOLSUFFIX=64_`) archives; restructure `Frameworks/Accelerate/` into `Accelerate` umbrella -> `vecLib.framework` (`libBLAS.dylib`, `libLAPACK.dylib`, plus stub re-export slot for `libBNNS.dylib` owned by `P8-IMG-5`); add automated `$NEWLAPACK`/`$NEWLAPACK$ILP64` alias generator + safe `cdotc_`/`zdotc_` hidden-pointer shims.<br>**Owned:** `tools/build-math-media-upstream.sh` (OpenBLAS section), `Frameworks/Accelerate/{Makefile,Accelerate.h,vecLib/Makefile,vecLib/libBLAS/**,vecLib/libLAPACK/**,vecLib/gen_lapack_aliases.py}`, `tools/tests/HB-P8-ACCEL-1-blas-lapack-gate.sh`. | None | Dual-arch (`arm64` + `amd64`) `otool -D`/`-L` hygiene PASS; LP64 + `$NEWLAPACK` + `$NEWLAPACK$ILP64` GEMM/LU/Cholesky/SVD/eigen/complex-dot parity PASS vs host macOS; unmodified host-compiled `Accelerate` Mach-O binary runs & passes on EdenOS (`FAILS=0`). |
| **`P8-ACCEL-2`** | **`libvDSP.dylib` + `libvMisc.dylib` (`vForce` via `SLEEF` `BSL-1.0`) + `libLinearAlgebra` / `libSparse` (`Eigen` `MPL-2.0`) / `libQuadrature`:** Stage `SLEEF` (`BSL-1.0`) and `Eigen 3.4.0` (`EIGEN_MPL2_ONLY`) in a new `tools/build-accelerate-deps.sh`; fix `vDSP` FFT thread-safety & zero-malloc hot path; add `vDSP_DFT_*`, `vDSP_biquad`/`vDSP_biquadm`, FIR/conv/windowing/vector ops; implement `vForce.h` (`vv*`/`VV*`) on `SLEEF`; implement `libLinearAlgebra`, `libSparse`/`libSparseBLAS`, `libQuadrature`.<br>**Owned:** `tools/build-accelerate-deps.sh`, `Frameworks/Accelerate/vecLib/{libvDSP/**,libvMisc/**,libLinearAlgebra/**,libSparse/**,libQuadrature/**}`, `tools/tests/HB-P8-ACCEL-2-vdsp-vforce-gate.sh`. | `P8-ACCEL-1` | Dual-arch `vDSP` FFT/DFT (incl. non-pow2 + 4-thread stress), `biquad`/`biquadm`, `vForce` (`<= 1.5 ULP` vs host), `SparseFactor`, and `quadrature_integrate` PASS (`FAILS=0`). |
| **`P8-ACCEL-3`** | **`vImage.framework` Sub-Framework Backed by Upstream `libyuv` (`BSD-3-Clause`):** Stage `libyuv` (`BSD-3-Clause`, NEON on `arm64`, SSE2/SSSE3 `-DLIBYUV_DISABLE_AVX2=1` on `amd64`) in `tools/build-accelerate-deps.sh`; build standalone `Accelerate.framework/Versions/A/Frameworks/vImage.framework/Versions/A/vImage` (`cur 627.1.1`) with modular `vImage_{buffer,alpha,geometry,convert_yuv,convolve,histogram}.c`, two-pass `kvImageGetTempBufferSize`, YUV <-> ARGB (ITU-R 601/709), alpha premultiply/blend (`ARGB8888` + `RGBA8888`), Lanczos3 scaling, and separable convolutions (cleanly serving `P8-IMG-4` `CoreImage` CPU fallback & `CoreVideo`/`AVFoundation`).<br>**Owned:** `Frameworks/Accelerate/vImage/**`, `tools/tests/HB-P8-ACCEL-3-vimage-gate.sh`. | `P8-ACCEL-1` (parallelizable with `P8-ACCEL-2`) | Dual-arch `vImage` parity vs host macOS (`0 LSB` alpha/histogram, `<= 2 LSB` YUV/convolve, `<= 8 LSB` Lanczos3) + existing `F176-corevideo-accelerate` gate remains green (`FAILS=0`). |
| **`P8-ACCEL-4`** | **`/usr/lib/libcompression.dylib` Hardening (Deduplicate `lzfse`, Add `Brotli` `MIT`, Fix Export Hygiene/Truncation/Streaming) + `compression.modulemap` + `Foundation` `NSData` Compression:** Remove duplicate `lzfse` build from `tools/build-compression-deps.sh` (reuse `contrib/lzfse/`), add `google/brotli` (`MIT`), add `Libraries/libcompression/exports.txt` (strip ~95 leaked `_LZ4_*`/`_lzfse_*` symbols), implement `COMPRESSION_BROTLI`, `compression_stream_init_with_state_buffer`, true chunked streaming for LZFSE/LZ4, and Apple `dst_size` truncation contract; install `/usr/include/compression.modulemap`; wire `Foundation` `NSDataCompressionAlgorithm` + `NSData`/`NSMutableData` compression methods.<br>**Owned:** `tools/build-compression-deps.sh`, `Libraries/libcompression/{Makefile,compression.h,libcompression.c,exports.txt,compression.modulemap}`, `Frameworks/Foundation/Headers/Foundation/NSData.h`, `Frameworks/Foundation/NSData/{NSData.m,NSMutableData.m}`, `Frameworks/Foundation/Makefile` (`-lcompression` link line), `tools/tests/HB-P8-ACCEL-4-compression-gate.sh`. | None (fully independent of `P8-ACCEL-1..3`!) | Dual-arch `nm -gU` zero leaked internal symbols; 6-algorithm bidirectional host <-> EdenOS cross-decode interop (buffer + streaming) 100% bit-exact; `dst_size` truncation + `NSData`/`NSMutableData` compression + unmodified host-compiled binary PASS (`FAILS=0`). |
