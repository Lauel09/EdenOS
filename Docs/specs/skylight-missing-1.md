# SkyLight functions imported by Apple frameworks but absent from ravyn (s9)

Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: `dyld_info -imports` of the host macOS 26.0 (25A354) `AppKit`, `CoreGraphics` and
`HIToolbox` binaries (each import attributed by dyld_info to SkyLight), compared with
`Frameworks/SkyLight/SkyLight.h` at `s9-d4/re-specs`; a shared-cache-extracted SkyLight dylib
(SHA-256 bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f) read with REA's
Ghidra 12.2 backend (argument counts, register classes, return widths); host `dlsym` probes
(`re/probes/s9g.m`, `s9h.m`); SDK `CGDirectDisplay.h`, `CGGeometry.h`. s10 additions:
host probes with an initialized WindowServer connection (`re/probes/D0-sky10.m` …
`D0-sky13.m`), SDK `CoreGraphics.framework/Headers/CGError.h`, and REA Ghidra 12.2
register-class observations on the same SkyLight dylib (SHA-256
`bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`). Contains no Apple code,
assembly or decompiler text.

Evidence: **I** = import listing, **R** = REA signature/register observation, **P** = host
probe result, **H** = SDK/public header, **E** = export listing.

Selection: symbols imported from SkyLight by one or more of the three frameworks, minus the
153 names ravyn declares, ranked by (number of importing frameworks, total import references,
name). Ranks 1–14 are imported by both AppKit and HIToolbox; ranks 15–25 by CoreGraphics only.
1193 symbols were missing in total; only these 25 are in scope for s9.

| # | Symbol (imported by) | Signature / sizes (R unless noted) | Return / observed value | Observable effect | Evidence |
|---|---|---|---|---|---|
| 1 | `SLSGetAppearanceThemeLegacy` (AppKit, HIToolbox) | `int (void)`; no arguments. REA renders the return as void, but the host returns 1 in the integer return register. | 1 on this host | Reports the legacy appearance theme. | I, R, P |
| 2 | `SLSGetDisplayAppleThemeLegacyRect` (AppKit, HIToolbox) | **s10:** 6 arguments: a 16-byte by-value struct in FP registers q0, three 64-bit **floating-point** values in d1–d3, one 32-bit `int` display ID in w0, one `uint64_t out[4]` pointer in x1. | **s10:** 0; writes `{+inf, +inf, 0, 0}` (words `7ff0000000000000`, `7ff0000000000000`, 0, 0) for display IDs 0, 1, 2 and the host main display ID 1, and all zeros for display ID -1. | **s10:** The leading struct and three FP values are ignored (zero struct and real display bounds gave identical output); the display ID in argument 5 selects whether the four-word result is filled. | I, R, P, s10 |
| 3 | `SLSGetMenuBarUsesRTLLayoutOnDisplayLegacy` (AppKit, HIToolbox) | `bool (CFStringRef displayUUID)`; one pointer argument whose REA type use is a CFString object, 1-byte return. | 0 with the host's main-display UUID string | Legacy RTL-layout predicate; an integer display ID is the wrong argument type. | I, R, P |
| 4 | `SLSGetMenuBarVisibilityOverrideOnDisplay` (AppKit, HIToolbox) | `CGError (CFStringRef displayUUID, uint32_t *out)`; 2 arguments. | 0; out unchanged (9) with the main-display UUID string | Menu-bar visibility override getter. | I, R, P |
| 5 | `SLSGetSpaceNeedsSafeAperture` (AppKit, HIToolbox) | `CGError (uint64_t spaceID, uint64_t *out)`; 2 arguments. | 0; out-pointer unchanged (9) on this host | Space predicate getter. | I, R, P |
| 6 | `SLSGetSystemUIHasRTLDirectionLegacy` (AppKit, HIToolbox) | `bool (void)`; no arguments, 1-byte-wide return. | 0 on this host | Legacy RTL predicate. | I, R, P |
| 7 | `SLSGetUnifiedKeyMapping` (AppKit, HIToolbox) | `CGError (uint64_t *out)`; 1 pointer argument. | 0; writes 8 bytes (host: 0) through the pointer | Fills a 64-bit key-mapping value. | I, R, P |
| 8 | `SLSStatusBarGetRequiredSpace` (AppKit, HIToolbox) | `CGSize (void)`: 16-byte result returned by value, first field a double produced from an internal unsigned integer, second field 0. **s11:** only the first field is written by the function; the second is undefined (see `Docs/specs/sls-statusbar-required-space.md`). | Host: {190, 0} (earlier session); s11 host 182 with no status items — server-session state, not a constant. | Status-bar required-space size. | I, R, P, s11 |
| 9 | `kSLMenuBarIsRevealedKey` (AppKit, HIToolbox) | `extern CFStringRef` **data** symbol (export address 0x603F11A0). | String value: `kSLMenuBarIsRevealedKey` | Dictionary key constant. | I, E, P |
| 10 | `kSLMenuBarRevealDurationKey` (AppKit, HIToolbox) | `extern CFStringRef` data symbol (0x603F11A8). | String value: `kSLMenuBarRevealDurationKey` | Dictionary key constant. | I, E, P |
| 11 | `kSLSMenuBarHasHiddenUserspaceBarKey` (AppKit, HIToolbox) | `extern CFStringRef` data symbol (0x603F11B8). | String value: `kSLSMenuBarHasHiddenUserspaceBarKey` | Dictionary key constant. | I, E, P |
| 12 | `kSLSMenuBarIncreasedContrast` (AppKit, HIToolbox) | `extern CFStringRef` data symbol (0x603F11C8). | String value: `kSLSMenuBarIncreasedContrast` | Dictionary key constant. | I, E, P |
| 13 | `kSLSMenuBarRTLKey` (AppKit, HIToolbox) | `extern CFStringRef` data symbol (0x603F11C0). | String value: **`menuBarRTL`** (differs from the symbol name) | Dictionary key constant. | I, E, P |
| 14 | `kSLSMenuBarReduceTransparency` (AppKit, HIToolbox) | `extern CFStringRef` data symbol (0x603F11D0). | String value: `kSLSMenuBarReduceTransparency` | Dictionary key constant. | I, E, P |
| 15 | `SLAcquireDisplayFadeReservation` (CoreGraphics) | 2 arguments: first single-precision float (s0), second `uint32_t *`; REA shows a 32-bit return. | Host `(0.5f, &out)` returned 0 and wrote 0 | Acquires a display-fade reservation; the output receives a token. | I, R, P |
| 16 | `SLAssociateMouseAndMouseCursorPosition` (CoreGraphics) | `void (int associated)`; 1 32-bit argument. | Host call returned normally | Mouse/cursor association toggle (distinct spelling from ravyn's `SLS…` name). | I, R, P |
| 17 | `SLBeginDisplayConfiguration` (CoreGraphics) | `CGError (void **outConfig)`; 1 pointer argument. | 0; wrote a non-zero config token | Starts a display configuration transaction. | I, R, P |
| 18 | `SLCancelDisplayConfiguration` (CoreGraphics) | `CGError (void *config)`; 1 pointer argument. | 1001 on a host probe (invalid argument) | Cancels a transaction. | I, R, P |
| 19 | `SLCaptureAllDisplays` (CoreGraphics) | `void (void)`; no arguments. | Host call returned normally | Captures all displays. | I, R, P |
| 20 | `SLCaptureAllDisplaysWithOptions` (CoreGraphics) | `CGError (uint64_t options)`; 1 64-bit argument. | 0 for options=0 | Captures all displays with options. | I, R, P |
| 21 | `SLCompleteDisplayConfiguration` (CoreGraphics) | **s10:** one 64-bit argument, the configuration token by value; 32-bit integer return. REA rendered zero parameters; the host uses the token in the first register. | **s10:** 0 with a token from `SLBeginDisplayConfiguration`; 1001 (`kCGErrorIllegalArgument`) with no arguments; a second argument is ignored. | **s10:** Completes a display-configuration transaction. | I, R, P, s10 |
| 22 | `SLConfigureDisplayFadeEffect` (CoreGraphics) | **s10:** 6 arguments: five single-precision floats in s0–s4 plus the 64-bit configuration token in x0 (argument 6); 64-bit return register. | **s10:** 0 for `(0.5f,0,0,0,0,cfg)`, `(1.0f,0,0,0,0,cfg)` and all-zero floats. Passing those five values as integer/general-register arguments instead caused SIGSEGV or 1001. | **s10:** Sets a fade effect in a configuration; FP register class matters. | I, R, P, s10 |
| 23 | `SLConfigureDisplayMirrorOfDisplay` (CoreGraphics) | **s10:** 3 arguments: configuration token (8 bytes), `int` display ID, `int` mirror-target display ID. REA rendered `void`; a 32-bit return value is observable. | **s10:** 0 for mirror target 0; 1007 (`kCGErrorRangeCheck`) when the main display is set to mirror itself. | **s10:** Sets a mirror relationship in a configuration; 0 clears mirroring. | I, R, H, P, s10 |
| 24 | `SLConfigureDisplayMode` (CoreGraphics) | **s10:** 3 arguments: configuration token (8 bytes), 64-bit mode, 64-bit display ID in registers x0/x1/x2 (REA). | **s10:** 1001 (`kCGErrorIllegalArgument`) for mode 0x1b5 (the value returned by `SLSGetCurrentDisplayMode(displayID, &out)` and `SLDisplayModeGetIODisplayModeID`), 0x10001, 0x20000 and a `CGDisplayModeRef` pointer; SIGBUS for mode 0 or 1 in an all-integer call shape. No success value observed. | **s10:** Sets a display mode; the accepted representation of `mode` is not established. `INFO_NEEDED: valid mode value for SLConfigureDisplayMode (sources tried: SDK CGDisplayMode APIs, REA register classes, host probes D0-sky10..13)`. | I, R, H, P, s10 |
| 25 | `SLConfigureDisplayOrigin` (CoreGraphics) | **s10:** 4 arguments: configuration token (8 bytes), `int` display ID, `int` x, `int` y. REA rendered `void`; a 32-bit return value is observable. | **s10:** 0 both for the main display at its current origin and for display ID 0 with origin (0,0) — invalid display IDs are not rejected. | **s10:** Sets a display origin in a configuration. | I, R, H, P, s10 |

## Notes for the implementer

- Rows 9–14 are **data**, not functions: declare them as `extern CFStringRef` and use the
  string values in the table (one differs from its symbol name).
- REA renders several by-value struct returns as `void`; where that happens, the return width
  in the table comes from the host probe or from the struct-return register use (rows 8, 15).
- Rows 2–4 and 21–25 are settled only as far as argument counts, widths and register classes;
  field names are not claimed where no probe succeeded.
- **s10 re-probe:** rows 2 and 21–25 were re-probed from a host process with an initialized
  WindowServer connection (`[NSApplication sharedApplication]`, a front-window,
  `SLSMainConnectionID()`; SDK `CoreGraphics.framework/Headers/CGError.h` for error names).
  Results are marked "s10" in the table above; raw probe sources are
  `re/probes/D0-sky10.m`, `D0-sky11.m`, `D0-sky12.m`, `D0-sky13.m`. REA register classes
  were decisive for rows 2 and 22: their leading arguments are floating-point register
  values, and passing integers in general registers crashes or returns
  `kCGErrorIllegalArgument`. REA rendered rows 21, 23, 24 and 25 as `void` or with no
  arguments; the host return values and the configuration-token argument in row 21 are
  published instead.
- `SLBeginDisplayConfiguration(&token)` returned 0 and wrote a token;
  `SLCancelDisplayConfiguration(token)` returned 0, while passing the token's address
  returned 1001 — the token is passed **by value**.
- The six `SLPS*` functions imported from CoreGraphics (`SLPSEqualProcess`, `SLPSGetCurrentProcess`,
  `SLPSGetFrontProcess`, `SLPSRegisterWithServer`, `SLPSSetFrontProcessWithOptions`, and others)
  rank below these 25; host results for them (e.g. `SLPSGetFrontProcess` returned 0 with
  PSN `0xb00b00000000`, `SLPSEqualProcess` returned 1 for two zero PSNs) are recorded in
  `re/probes/s9g.m` for a later spec.
