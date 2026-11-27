Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)). Sources: `dyld_info -imports` of the host macOS 26.0 (25A354) AppKit, CoreGraphics, HIToolbox and QuartzCore images (SkyLight-attributed imports); `nm -gU` and the shared-cache-extracted SkyLight dylib (SHA-256 `bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`) read with REA's Ghidra 12.2 backend (argument count, register classes, return width; instruction-level observation for select bodies); host `dlsym` probes `re/probes/D0-sls-tier2.c` run one case per fresh process on the host Mac. Contains no Apple code, assembly or decompiler text in published form.

# Next 40 SkyLight symbols imported by host frameworks but absent from ravyn (s11 tier 2)

## 1. Selection

- [I] SkyLight import references counted by `dyld_info -imports` on this host: **AppKit 215**, **HIToolbox 25**, **CoreGraphics 1112**, **QuartzCore 0**. QuartzCore imports no SkyLight symbol (its CoreGraphics-looking calls come through CoreGraphics), so the ranking is the same three-framework ranking used in sprint 9.
- [I] After subtracting the 153 names ravyn declares in `Frameworks/SkyLight/SkyLight.h`, **1214** distinct symbols remain. Symbols already specified in `Docs/specs/skylight-abi-audit.md`, `skylight-missing-1.md` (25), `skylight-slps-1.md` and `sls-statusbar-required-space.md` were removed. The remaining symbols were ranked by (number of importing frameworks, total import references, name); this reproduces the s9 rank order exactly for ranks 1–14 (AppKit+HIToolbox) and 15+ (CoreGraphics).
- [I] The 40 symbols below are the first 40 of that ranking not already specified. All 40 are imported by CoreGraphics except the first (AppKit); each has one import reference in this host's images.

Evidence key: **I** = import listing, **R** = REA native-API boundary / instruction observation, **P** = host probe result, **NM** = exported-symbol listing. Sizes are bytes; `x`/`w`/`d`/`s` are the observed general/32-bit/FP/single register classes. A REA `void` model means no return value was recovered by the decompiler; where a host probe observed a value in the 8-byte return register, that observation is published instead and the mismatch is stated.

## 2. The 40 symbols

| # | Symbol | Signature / argument classes | Host observation / effect | Evidence |
|---:|---|---|---|---|
| 1 | `OBJC_CLASS_$_SLSIconAppearanceConfiguration` (AppKit) | Objective-C class data symbol, not a function; no ABI signature. | Exported by SkyLight as an Objective-C class symbol; imported by AppKit. | I, NM |
| 2 | `SLConfigureDisplayStereoOperation` | `void` with 4 arguments: two 8-byte integers, two 32-bit integers. | Not called on the host (would change display configuration). | I, R |
| 3 | `SLConfigureDisplayWithDisplayMode` | `void` with 3 eight-byte arguments. | Not called on the host (would change display mode). | I, R |
| 4 | `SLContextCopyDisplayCaptureContentsToRect` | `void` with 11 arguments: four 64-bit FP registers (a 32-byte by-value rectangle), two 8-byte integers and one 32-bit integer. | Not called (needs a valid capture context). | I, R |
| 5 | `SLContextCopyWindowCaptureContentsToRect` | `void` with 7 arguments: four FP registers (rectangle), two 8-byte integers, one 32-bit integer. | Not called (needs a valid capture context). | I, R |
| 6 | `SLContextCopyWindowContentsToRect` | `void` with 11 arguments: four FP registers, three 8-byte integers. | Not called (needs a valid capture context). | I, R |
| 7 | `SLCursorIsDrawnInFramebuffer` | 1-byte unsigned return in `w0`; no arguments. | 1 with the host display state. | I, R, P |
| 8 | `SLCursorIsVisible` | 1-byte unsigned return in `w0`; no arguments. | 0 with the host display state. | I, R, P |
| 9 | `SLDirectDisplayCopyCurrentMetalDevice` | 8-byte pointer return in `x0`; one 8-byte argument. | nonnull for main display ID 1. | I, R, P |
| 10 | `SLDisplayAddressForPosition` | One 32-bit integer argument in `w0`; REA models no return. | Probes passing a by-value point, with and without a leading display ID, produced a large, run-varying 64-bit value in `x0`; the scalar/address interpretation is not established. See §4. | I, R, P |
| 11 | `SLDisplayAvailableModes` | 8-byte pointer return in `x0`; one 8-byte argument. | A CFArray of 974 modes for main display ID 1. | I, R, P |
| 12 | `SLDisplayBaseAddress` | One 32-bit integer argument in `w0`; REA models no return. | nonnull 8-byte return in `x0` for display ID 1. | I, R, P |
| 13 | `SLDisplayBeamPosition` | 8-byte return in `x0`; no arguments. | 0 on this host. | I, R, P |
| 14 | `SLDisplayBestModeForParameters` | REA models no arguments and no return. | No arguments or three integer arguments crashed (signal 11); a four-integer call `(32, 32, 8, 0)` returned 0. The argument shape is not established. See §4. | I, R, P |
| 15 | `SLDisplayBestModeForParametersAndRefreshRate` | At address `0x186e0f6e8`: REA models no arguments and no return (a neighbouring entry point at `0x186e0f6f4` has a 7-argument shape; see row 16). | A call shaped `(60.0, 32, 32, 8, 0, 0, 0)` returned 0 without crashing. | I, R, P |
| 16 | `SLDisplayBestModeForParametersAndRefreshRateWithProperty` | 8-byte return in `x0`; 7 arguments: one single-precision FP value in `d0` and six 8-byte integers in `x0`–`x5`. | Not called (requires a valid mode/property set). | I, R |
| 17 | `SLDisplayCanSetPalette` | `void` with one 8-byte argument. | Called with display ID 1: 0 in `x0`; no state change observed. | I, R, P |
| 18 | `SLDisplayCapture` | 8-byte return in `x0`; two 8-byte arguments. | Called with one display-ID argument: 0 in `x0`; the second argument's shape is not established. | I, R, P |
| 19 | `SLDisplayCaptureWithOptions` | 8-byte return in `x0`; two 8-byte arguments. | Called with `(display ID, 0)`: 0 in `x0`. | I, R, P |
| 20 | `SLDisplayCapturedByPsn` | 8-byte return in `x0`; two 8-byte arguments. | A call shaped `(display ID, pid *)` crashed (signal 11); shape not established. | I, R, P |
| 21 | `SLDisplayCopyAllDisplayModes` | 8-byte return in `x0`; two 8-byte arguments (display ID, options dictionary). REA body reads a mutable CFArray created from the display's mode array. | A CFArray of 441 modes for display ID 1 with a NULL options dictionary. | I, R, P |
| 22 | `SLDisplayCopyColorSpace` | 8-byte return in `x0`; one 8-byte argument. | nonnull color space for display ID 1. | I, R, P |
| 23 | `SLDisplayCopyDisplayMode` | One 8-byte argument; REA models no return. | nonnull 8-byte return in `x0` for display ID 1. | I, R, P |
| 24 | `SLDisplayCreateImage` | One 8-byte argument; REA models no return. | A CGImage 3840 × 2160 pixels for display ID 1. | I, R, P |
| 25 | `SLDisplayCreateImageForRect` | One 8-byte argument in the REA boundary; REA models no return. | A probe passing display ID 1 and an 8 × 8 rectangle produced a CGImage 16 × 16 pixels (the extra argument and the 2× factor are not established as facts). See §4. | I, R, P |
| 26 | `SLDisplayCurrentMode` | 8-byte return in `x0`; one 8-byte argument. | nonnull for display ID 1. | I, R, P |
| 27 | `SLDisplayDefaultVisualBell` | `void`; no arguments. | Called successfully with no arguments; no host-observable value or side effect established. | I, R, P |
| 28 | `SLDisplayDoesNotDim` | One 8-byte argument; REA models no return. | 0 in `x0` for display ID 1. | I, R, P |
| 29 | `SLDisplayFade` | 4-byte return in `w0`; 8 arguments: six single-precision FP values in `s0`–`s5` and two 32-bit integers in `w0`, `w1`. | Not called (would fade the host display). | I, R |
| 30 | `SLDisplayFadeOperationInProgress` | 1-byte unsigned return in `w0`; no arguments. | 0 on this host. | I, R, P |
| 31 | `SLDisplayForceToGray` | `void` with one 8-byte argument. | Not called (would change display gamma). | I, R |
| 32 | `SLDisplayGammaTableCapacity` | One 8-byte argument; REA models no return. | 1024 in `x0` for display ID 1. | I, R, P |
| 33 | `SLDisplayGetDrawingContext` | 8-byte return in `x0`; one 8-byte argument. | 0 for display ID 1. | I, R, P |
| 34 | `SLDisplayHideCursor` | 8-byte return in `x0`; one 8-byte argument. | 0 for display ID 1. | I, R, P |
| 35 | `SLDisplayIOServicePort` | 8-byte return in `x0`; REA boundary reports no arguments, but the REA body reads a display number argument. | Probe passing display ID 1 returned 0: no I/O-service port for that display on this host. | I, R, P |
| 36 | `SLDisplayIsAlwaysInMirrorSet` | One 8-byte argument; REA models no return. | 0 in `x0` for display ID 1. | I, R, P |
| 37 | `SLDisplayIsInHWMirrorSet` | One 8-byte argument; REA models no return. | 0 in `x0` for display ID 1. | I, R, P |
| 38 | `SLDisplayIsInMirrorSet` | One 8-byte argument; REA models no return. REA body queries a display-status table with selector 7. | 0 in `x0` for display ID 1. | I, R, P |
| 39 | `SLDisplayIsStereo` | One 8-byte argument; REA models no return. | 0 in `x0` for display ID 1. | I, R, P |
| 40 | `SLDisplayMirrorsDisplay` | One 8-byte argument in the REA boundary. | A probe passing display ID 1 twice returned 0 in `x0`; the second argument is not established. See §4. | I, R, P |

A second host probe pass (`re/probes/D0-sls-tier2b.c`, one case per fresh
process) supplied rows 10, 14, 15, 17–20, 27 and 40. Cases that would change
display state (`SLConfigureDisplay*`, `SLDisplayFade`, `SLDisplayForceToGray`)
were still not called; three attempted shapes crashed and are recorded as
shape uncertainties, not as behaviour facts.

## 3. Reusable quantity facts from the probe

- [P] Main display ID was 1. `SLDisplayAvailableModes` returned 974 modes and `SLDisplayCopyAllDisplayModes` returned 441 modes for that display; these are host-state counts, not constants to embed in an implementation.
- [P] `SLDisplayCreateImage` produced a 3840 × 2160 CGImage while `SLDisplayCreateImageForRect` with an 8 × 8 rectangle produced 16 × 16; both are observations of this host's single display, not ABI sizes.
- [P] Probe cases that would alter host display state (configure/fade/force-gray/capture) were deliberately not called; their signatures are REA-only.

## 4. Open facts (not determinable from the sources used)

- INFO_NEEDED: exact argument types of `SLDisplayAddressForPosition`, `SLDisplayCreateImageForRect`, `SLDisplayMirrorsDisplay`, `SLDisplayIOServicePort`, `SLDisplayBestModeForParameters` and `SLDisplayBestModeForParametersAndRefreshRate` (sources tried: no SDK header or OSS caller; REA models differ from the shapes that produced the observed host values; a wrong shape risks a display-state change).
- **Settled for five rows by register use:** REA instruction-level observation shows an explicit write to the first return register before return in `SLDisplayAddressForPosition`, `SLDisplayBaseAddress`, `SLDisplayCopyDisplayMode`, `SLDisplayCreateImage` and `SLDisplayGammaTableCapacity`; they do return values (the host probes above observed them) despite the decompiler's `void` type. `SLDisplayIsInMirrorSet` is a tail call to `SLSDisplayStatusQuery` with selector 7 and returns that query's result. These are register-use facts, not a description of Apple's control flow.
- INFO_NEEDED: whether the remaining REA `void` rows (24, 25, 28, 36, 37, 39, 40) return a value by a mechanism other than the observed register (sources tried: REA high-function types, instruction-level observation of the five rows above, host probes).
- INFO_NEEDED: semantics of the 7-argument selector at `0x186e0f6f4` versus the entry point at `0x186e0f6e8` (sources tried: REA boundaries and `nm` addresses).
