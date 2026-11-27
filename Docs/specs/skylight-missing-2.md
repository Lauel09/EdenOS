Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)). Sources: `dyld_info -imports` of the host macOS 26.0 (25A354) AppKit, CoreGraphics, HIToolbox and QuartzCore images (SkyLight-attributed imports); `nm -gU` and the shared-cache-extracted SkyLight dylib (SHA-256 `bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`) read with REA's Ghidra 12.2 backend (argument count, register classes, return width; instruction-level observation for select bodies); host `dlsym` probes `re/probes/D0-sls-tier2.c` run one case per fresh process on the host Mac. Contains no Apple code, assembly or decompiler text in published form.

# Next 40 SkyLight symbols imported by host frameworks but absent from ravyn (s11 tier 2)

## 1. Selection

- [I] SkyLight import references counted by `dyld_info -imports` on this host: **AppKit 215**, **HIToolbox 25**, **CoreGraphics 1112**, **QuartzCore 0**. QuartzCore imports no SkyLight symbol (its CoreGraphics-looking calls come through CoreGraphics), so the ranking is the same three-framework ranking used in sprint 9.
- [I] After subtracting the 153 names ravyn declares in `Frameworks/SkyLight/SkyLight.h`, **1214** distinct symbols remain. Symbols already specified in `Docs/specs/skylight-abi-audit.md`, `skylight-missing-1.md` (25), `skylight-slps-1.md` and `sls-statusbar-required-space.md` were removed. The remaining symbols were ranked by (number of importing frameworks, total import references, name); this reproduces the s9 rank order exactly for ranks 1–14 (AppKit+HIToolbox) and 15+ (CoreGraphics).
- [I] The 40 symbols below are the first 40 of that ranking not already specified. All 40 are imported by CoreGraphics except the first (AppKit); each has one import reference in this host's images.

Evidence key: **I** = import listing, **R** = REA native-API boundary / instruction observation, **P** = host probe result, **NM** = exported-symbol listing, **I2** = sprint-11 leg-2 REA instruction-level register-use observation (§5). Sizes are bytes; `x`/`w`/`d`/`s` are the observed general/32-bit/FP/single register classes. A REA `void` model means no return value was recovered by the decompiler; where a host probe observed a value in the 8-byte return register, that observation is published instead and the mismatch is stated.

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

- **Settled in §5 (leg 2):** argument register shapes for `SLDisplayAddressForPosition`, `SLDisplayCreateImageForRect`, `SLDisplayMirrorsDisplay`, `SLDisplayIOServicePort` and the three `SLDisplayBestMode*` entries, by instruction-level register use. The semantic meaning of the constants they supply is still not named (no SDK header or OSS caller); a wrong call shape risks a display-state change, so no state-changing call was attempted.
- **Settled for five rows by register use:** REA instruction-level observation shows an explicit write to the first return register before return in `SLDisplayAddressForPosition`, `SLDisplayBaseAddress`, `SLDisplayCopyDisplayMode`, `SLDisplayCreateImage` and `SLDisplayGammaTableCapacity`; they do return values (the host probes above observed them) despite the decompiler's `void` type. `SLDisplayIsInMirrorSet` is a tail call to `SLSDisplayStatusQuery` with selector 7 and returns that query's result. These are register-use facts, not a description of Apple's control flow.
- **Settled in §5 (leg 2):** rows 24, 28, 36, 37, 39 and 40 are thin wrappers that tail-call a shared implementation; each return is the callee's value in `x0`, not a hidden mechanism.
- **Settled in §5 (leg 2):** `0x186e0f6f4` and `0x186e0f6e8` are two function entry points to one shared implementation at `0x186e0ec44`, not two dispatch selectors; each supplies different defaults before branching there.

## 5. s11 leg-2 register-use follow-ups (REA instruction-level)

Clean-room note: these are facts-only observations of register use and call
sequences from the shared-cache-extracted SkyLight dylib (SHA-256
`bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`), re-opened
in REA Ghidra 12.2 in leg 2. No pseudocode, translated disassembly or Apple
control-flow description is published. Host probe values are those already
recorded in §2/§3. Each fact is an observed register write or forwarded
argument, not an inferred semantic name.

- [I2][R] **Row 10, `SLDisplayAddressForPosition`** (`0x186e0e774`): the single
  argument is a **32-bit integer in `w0`**; it is copied to `x20` and stored into
  a stack structure passed to a logging call. No floating-point/point argument
  is read. The return path loads `x0` from a global pointer and returns it, so
  the observable result is an **8-byte pointer**, not the decompiler's `void`.
  The earlier probe that passed a `CGPoint` by value left `w0` unset, which
  explains its run-varying 64-bit result: that probe's `w0` held the low bits
  of the point's first double, not a scalar. `AddressForPosition2`, which
  passes a scalar in `w0`, is the shape consistent with the body.
- [I2][R][P] **Row 25, `SLDisplayCreateImageForRect`** (`0x186e0e9e0`): a thin
  wrapper that sets `w1` to the constant `0x0004441` and tail-branches to
  `_SLSDisplayCreateImage` (`0x186e0e874`). The caller's first argument is a
  32-bit integer in `w0`; the rectangle is passed **by value in four double FP
  registers `d0`–`d3`** — the callee saves `d8`–`d13` and forwards `d0`–`d3`
  unchanged. The wrapper overwrites `x1`, so a caller-supplied second integer
  there is not used. Return is a pointer in `x0` (host probe: a CGImage). This
  settles the argument shape; the meaning of `0x4441` is `INFO_NEEDED`.
- [I2][R][P] **Row 40, `SLDisplayMirrorsDisplay`** (`0x186da6df4`): sets `w1`
  to **9** and tail-branches to `SLSDisplayStatusQuery` (`0x186dd9aa0`),
  forwarding `x0`. Only one caller argument is used; the second integer of the
  two-argument host probe is overwritten by the wrapper. Selector 9 is
  distinct from selector 7, which leg 1 recorded for `SLDisplayIsInMirrorSet`.
- [I2][R][P] **Row 35, `SLDisplayIOServicePort`** (`0x186da6e88`): one 64-bit
  argument in `x0` is forwarded as the first argument of an internal helper at
  `0x186de0a00`, with the address of a local 32-bit word in `x1` (initialised
  to `0xAAAAAAAA` as a sentinel). On helper success (`w0 == 0`) the function
  returns that word in `w0`, otherwise 0. The return is **32 bits**, zero-
  extended to `x0` — narrower than the decompiler's 8-byte `void` model. The
  host probe with display ID 1 observed 0 (helper failure).
- [I2][R][P] **Rows 14–16, `SLDisplayBestMode*`:** all three branch to one
  implementation at `0x186e0ec44`.
  - `SLDisplayBestModeForParameters` (`0x186e0ec34`) supplies `d0 = -2.0`,
    `x4 = 0`, `x5 = old x4`, forwarding `x0`–`x3`. A three-integer host call
    crashed; four integers `(32, 32, 8, 0)` returned 0.
  - `SLDisplayBestModeForParametersAndRefreshRate` (`0x186e0f6e8`) supplies
    `x4 = 0`, `x5 = old x4`, leaving `d0` to the caller; the probe
    `(60.0, 32, 32, 8, 0, 0, 0)` returned 0.
  - `...WithProperty` (`0x186e0f6f4`) branches with all arguments unchanged
    (REA boundary: one double in `d0` and six 8-byte integers in `x0`–`x5`).
  These are three entry points with different defaults, not two dispatch
  selectors. The semantic names of `x0`–`x5` and of the `-2.0` value remain
  `INFO_NEEDED`; no state-changing call was attempted.

- [I2][R][P] **Rows 24, 28, 36, 37, 39 — the remaining `void`-model rows.** Each
  is a one-argument wrapper that tail-calls one of two shared implementations:
  - `SLDisplayCreateImage` (`0x186e0e858`) loads four doubles from a global at
    `0x1e6aa5000+0xc18` (the display's full rectangle), sets `w1 = 0x4441`
    and branches to `_SLSDisplayCreateImage` (`0x186e0e874`), the same callee
    row 25 uses. It returns the callee's pointer in `x0` (host probe: a CGImage
    3840 × 2160), not `void`.
  - `SLDisplayDoesNotDim` (`0x186da6e0c`, selector `0x13` = 19),
    `SLDisplayIsAlwaysInMirrorSet` (`0x186da6de4`, selector `0xf` = 15),
    `SLDisplayIsInHWMirrorSet` (`0x186da6dec`, selector `0xe` = 14) and
    `SLDisplayIsStereo` (`0x186da6e04`, selector `0x14` = 20) each set `w1`
    to the selector and tail-call `SLSDisplayStatusQuery` (`0x186dd9aa0`),
    forwarding `x0`. That helper takes a 32-bit value in `w0` and a 32-bit
    selector in `w1` and returns an 8-byte value in `x0`; the observed host
    results (0 for each) are that return value. Row 40 uses selector 9 on the
    same helper; leg 1 recorded selector 7 for `SLDisplayIsInMirrorSet`.

- Remaining `INFO_NEEDED` (not addressed here): the semantic names of the
  selector numbers and of the `0x4441` / `-2.0` constants, and whether any
  status query returns an error in a second register. Sources tried: REA
  boundaries, instruction-level register use and host probes; no SDK header
  or OSS caller names these private functions. No value was guessed.
