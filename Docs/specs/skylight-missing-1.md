# SkyLight functions imported by Apple frameworks but absent from ravyn (s9)

Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: `dyld_info -imports` of the host macOS 26.0 (25A354) `AppKit`, `CoreGraphics` and
`HIToolbox` binaries (each import attributed by dyld_info to SkyLight), compared with
`Frameworks/SkyLight/SkyLight.h` at `s9-d4/re-specs`; a shared-cache-extracted SkyLight dylib
(SHA-256 bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f) read with REA's
Ghidra 12.2 backend (argument counts, register classes, return widths); host `dlsym` probes
(`re/probes/s9g.m`, `s9h.m`); SDK `CGDirectDisplay.h`, `CGGeometry.h`. Contains no Apple code,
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
| 2 | `SLSGetDisplayAppleThemeLegacyRect` (AppKit, HIToolbox) | 6 arguments: a 16-byte by-value struct, three 64-bit values, one `int` (display ID), one `uint64_t out[4]` pointer. REA shows only argument 5 and the four-word output are used. | Not observed (all plausible host call shapes crashed) | Total argument count and output width (4×8 bytes) are settled; leading field types are not. | I, R, P |
| 3 | `SLSGetMenuBarUsesRTLLayoutOnDisplayLegacy` (AppKit, HIToolbox) | `bool (CFStringRef displayUUID)`; one pointer argument whose REA type use is a CFString object, 1-byte return. | 0 with the host's main-display UUID string | Legacy RTL-layout predicate; an integer display ID is the wrong argument type. | I, R, P |
| 4 | `SLSGetMenuBarVisibilityOverrideOnDisplay` (AppKit, HIToolbox) | `CGError (CFStringRef displayUUID, uint32_t *out)`; 2 arguments. | 0; out unchanged (9) with the main-display UUID string | Menu-bar visibility override getter. | I, R, P |
| 5 | `SLSGetSpaceNeedsSafeAperture` (AppKit, HIToolbox) | `CGError (uint64_t spaceID, uint64_t *out)`; 2 arguments. | 0; out-pointer unchanged (9) on this host | Space predicate getter. | I, R, P |
| 6 | `SLSGetSystemUIHasRTLDirectionLegacy` (AppKit, HIToolbox) | `bool (void)`; no arguments, 1-byte-wide return. | 0 on this host | Legacy RTL predicate. | I, R, P |
| 7 | `SLSGetUnifiedKeyMapping` (AppKit, HIToolbox) | `CGError (uint64_t *out)`; 1 pointer argument. | 0; writes 8 bytes (host: 0) through the pointer | Fills a 64-bit key-mapping value. | I, R, P |
| 8 | `SLSStatusBarGetRequiredSpace` (AppKit, HIToolbox) | `CGSize (void)`: 16-byte result returned by value, first field a double produced from an internal unsigned integer, second field 0. | Host: {190, 0} | Status-bar required-space size. | I, R, P |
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
| 21 | `SLCompleteDisplayConfiguration` (CoreGraphics) | `int (void)` per REA (no argument registers read). | Not probed | Completes a transaction; REA's argument count is the settled fact. | I, R |
| 22 | `SLConfigureDisplayFadeEffect` (CoreGraphics) | 6 arguments: five 32-bit values plus a `CGSConfigData *` (config in argument 6); 64-bit return register. | Not probed | Sets a fade effect in a configuration. | I, R |
| 23 | `SLConfigureDisplayMirrorOfDisplay` (CoreGraphics) | `void (CGSConfigData *config, int displayID, int mirrorOfDisplayID)`; 3 arguments. | Not probed | Sets a mirror relationship in a configuration. | I, R, H |
| 24 | `SLConfigureDisplayMode` (CoreGraphics) | `void (CGSConfigData *config, uint64_t mode, int displayID)`; 3 arguments. | Not probed | Sets a display mode in a configuration. | I, R, H |
| 25 | `SLConfigureDisplayOrigin` (CoreGraphics) | `void (CGSConfigData *config, int displayID, int x, int y)`; 4 arguments. | Not probed | Sets a display origin in a configuration. | I, R, H |

## Notes for the implementer

- Rows 9–14 are **data**, not functions: declare them as `extern CFStringRef` and use the
  string values in the table (one differs from its symbol name).
- REA renders several by-value struct returns as `void`; where that happens, the return width
  in the table comes from the host probe or from the struct-return register use (rows 8, 15).
- Rows 2–4 and 21–25 are settled only as far as argument counts, widths and register classes;
  field names are not claimed where no probe succeeded. A host probe with an initialized
  WindowServer connection is the next step for those rows.
- The six `SLPS*` functions imported from CoreGraphics (`SLPSEqualProcess`, `SLPSGetCurrentProcess`,
  `SLPSGetFrontProcess`, `SLPSRegisterWithServer`, `SLPSSetFrontProcessWithOptions`, and others)
  rank below these 25; host results for them (e.g. `SLPSGetFrontProcess` returned 0 with
  PSN `0xb00b00000000`, `SLPSEqualProcess` returned 1 for two zero PSNs) are recorded in
  `re/probes/s9g.m` for a later spec.
