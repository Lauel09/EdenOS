Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: `dyld_info -imports` of the host macOS 26.0 (25A354) AppKit, CoreGraphics,
QuartzCore and HIToolbox images (SkyLight-attributed imports); `nm -gU` export
names and the shared-cache-extracted SkyLight dylib (SHA-256
`bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`) read with
REA's Ghidra 12.2 backend (native-API argument registers, sizes and low-confidence
default return models); the SDK headers `CGDirectDisplay.h`, `CGDisplayStream.h`,
`CGDisplayConfiguration.h` and `CoreGraphics.tbd` of MacOSX26.0.sdk; host `dlsym`
probe `re/probes/E0-tier3.c` (one case per fresh process, each SkyLight entry
called with the same shape as its public CoreGraphics counterpart where one
exists). Contains no Apple code, assembly, decompiler text or control-flow
description.

# Next 40 SkyLight symbols imported by host frameworks but absent from ravyn (s12 tier 3)

## 1. Selection

- [I] SkyLight import references counted by `dyld_info -imports` on this host:
  **AppKit 215**, **HIToolbox 25**, **CoreGraphics 1112** (1107 distinct names),
  **QuartzCore 0**. QuartzCore imports no SkyLight symbol; its display calls go
  through CoreGraphics.
- [I] The union has **1332** distinct imported names. After subtracting the names
  ravyn declares in `Frameworks/SkyLight/SkyLight.h` (and the sprint-9 declaration
  list) and every name already specified in `skylight-abi-audit.md`,
  `skylight-missing-1.md`, `skylight-missing-2.md`, `skylight-slps-1.md` and
  `sls-statusbar-required-space.md`, **1132** names remain. They were ranked by
  (number of importing frameworks, total import references, name). All 40 below
  are imported by CoreGraphics alone, each with one reference, so the 40 are the
  first 40 remaining names in that order. This continues tier 2 exactly: tier 2
  ended at `SLDisplayMirrorsDisplay`; tier 3 starts at
  `SLDisplayModeCopyPixelEncoding`.
- [NM] All 40 names are exported by the host SkyLight dylib as text symbols;
  addresses below come from `nm -gU`, not from guesses.

Evidence key: **I** = import listing, **NM** = exported-symbol listing,
**R** = REA native-API boundary (register class/size, low-confidence default
return model), **P** = host probe observation, **H** = SDK header/tbd declaration.
`x`/`w`/`d`/`s` name the observed general, 32-bit and FP argument registers.
A Ghidra `void` return means only that no return type was recovered; where a
host probe observed a value in a return register, that observation is published
instead and the mismatch is stated.

## 2. The 40 symbols

| # | Symbol (address) | Signature / argument classes | Host observation / effect | Evidence |
|---:|---|---|---|---|
| 1 | `SLDisplayModeCopyPixelEncoding` (`0x186e10828`) | `CFStringRef (CGDisplayModeRef)`; `SDK CGDirectDisplay.h:177`; REA 1 pointer arg in `x0`, 8-byte pointer return. | Same CFString pointer as `CGDisplayModeCopyPixelEncoding` for the main-display mode; value `--------RRRRRRRRGGGGGGGGBBBBBBBB`. | I, NM, R, H, P |
| 2 | `SLDisplayModeCreate` (`0x186e1062c`) | REA boundary: 1 pointer arg in `x0`, no recovered return; REA thunk target `_create_display_mode` (`0x186c4a274`) has the same 1-arg boundary and uses that argument in object-introspection calls and keyed lookups (§6). No SDK header declares the public counterpart (name present in `CoreGraphics.tbd` only). | One-, two- and three-argument probe shapes all returned 0 and left the presumed out-pointer unchanged; a 24-entry dictionary of arbitrary keys also returned 0. The public `CGDisplayModeCreate` returned 0 for the same shapes. The required key set and any success value are `INFO_NEEDED` (§4). | I, NM, R, P, I3 |
| 3 | `SLDisplayModeGetHeight` (`0x186e0ca28`) | `size_t (CGDisplayModeRef)`; `SDK CGDirectDisplay.h:171`; REA 1 pointer arg in `x0`. | 1080 in `x0` for the main-display mode; identical to `CGDisplayModeGetHeight`. Ghidra `void` model contradicted by the observed value. | I, NM, R, H, P |
| 4 | `SLDisplayModeGetIOFlags` (`0x186e0cbb0`) | `uint32_t (CGDisplayModeRef)`; `SDK CGDirectDisplay.h:188`; REA 1 pointer arg in `x0`. | 33554439 (`0x2000007`) in `x0`/`w0`, identical to the public getter. | I, NM, R, H, P |
| 5 | `SLDisplayModeGetPixelDensity` (`0x186e10760`) | REA 1 pointer arg in `x0`; no SDK header for this name (exported in `CoreGraphics.tbd`). | Double 139.0 in `d0`, identical to `CGDisplayModeGetPixelDensity`. Ghidra `void` model contradicted. The unit of 139.0 is `INFO_NEEDED` (§4). | I, NM, R, P |
| 6 | `SLDisplayModeGetPixelHeight` (`0x186e106c4`) | `size_t (CGDisplayModeRef)`; `SDK CGDirectDisplay.h:229`; REA 1 pointer arg in `x0`. | 2160 in `x0`, identical to the public getter. | I, NM, R, H, P |
| 7 | `SLDisplayModeGetPixelWidth` (`0x186e10630`) | `size_t (CGDisplayModeRef)`; `SDK CGDirectDisplay.h:224`; REA 1 pointer arg in `x0`. | 3840 in `x0`, identical to the public getter. | I, NM, R, H, P |
| 8 | `SLDisplayModeGetPixelsHigh` (`0x186e1075c`) | REA 1 pointer arg in `x0`; no SDK header for this name (exported in `CoreGraphics.tbd`). | 2160 in `x0`, identical to `CGDisplayModeGetPixelsHigh`. | I, NM, R, P |
| 9 | `SLDisplayModeGetPixelsWide` (`0x186e10758`) | REA 1 pointer arg in `x0`; no SDK header for this name (exported in `CoreGraphics.tbd`). | 3840 in `x0`, identical to `CGDisplayModeGetPixelsWide`. | I, NM, R, P |
| 10 | `SLDisplayModeGetRefreshRate` (`0x186e0caa0`) | `double (CGDisplayModeRef)`; `SDK CGDirectDisplay.h:183`; REA 1 pointer arg in `x0`, 16-byte aggregate default return model. | Double 60.0 in `d0`, identical to the public getter; the REA return model does not match the observed FP-scalar return. | I, NM, R, H, P |
| 11 | `SLDisplayModeGetResolution` (`0x186e0cb28`) | REA 1 pointer arg in `x0`; no SDK header for this name (exported in `CoreGraphics.tbd`). | Double 2.0 in `d0`, identical to `CGDisplayModeGetResolution`. | I, NM, R, P |
| 12 | `SLDisplayModeGetTypeID` (`0x186e10930`) | `CFTypeID (void)`; `SDK CGDirectDisplay.h:206`; REA no arguments, 8-byte return. | 77 in `x0`, identical to `CGDisplayModeGetTypeID` on this host (host-state value, not a constant to bake in). | I, NM, R, H, P |
| 13 | `SLDisplayModeGetWidth` (`0x186e0c9b0`) | `size_t (CGDisplayModeRef)`; `SDK CGDirectDisplay.h:166`; REA 1 pointer arg in `x0`. | 1920 in `x0`, identical to the public getter. | I, NM, R, H, P |
| 14 | `SLDisplayModeIsUsableForDesktopGUI` (`0x186e108e4`) | `bool (CGDisplayModeRef)`; `SDK CGDirectDisplay.h:200`; REA 1 pointer arg in `x0`, 1-byte return. | 1 in `w0`, identical to the public getter. | I, NM, R, H, P |
| 15 | `SLDisplayModeRelease` (`0x186e10924`) | `void (CGDisplayModeRef)`; `SDK CGDirectDisplay.h:219`; REA 1 pointer arg in `x0`. | Call with the main-display mode returned normally. | I, NM, R, H, P |
| 16 | `SLDisplayModeRetain` (`0x186e0f760`) | `CGDisplayModeRef (CGDisplayModeRef)`; `SDK CGDirectDisplay.h:212`; REA 1 pointer arg in `x0`, 8-byte return. | Returned the same mode pointer, as did the public getter. | I, NM, R, H, P |
| 17 | `SLDisplayMoveCursorToPoint` (`0x186e104b4`) | `CGError (CGDirectDisplayID display, CGPoint point)`; `SDK CGDirectDisplay.h:412`. REA passes the point's two doubles in `d0`/`d1` and the display ID in `x0` — the same register shape as the public declaration. | Not called: it would move the host pointer. | I, NM, R, H |
| 18 | `SLDisplayPrimaryDisplay` (`0x186da6e14`) | REA 1 32-bit argument in `x0`/`w0`, 8-byte return register; no public SDK declaration of this private name. | With one argument 0, 1, 2 or `0xffffffff`, returned the same 32-bit value; with no argument, the return register held `0xffffffff`. The no-argument result is an unset register, not a success value. Semantics are `INFO_NEEDED` (§4). | I, NM, R, P |
| 19 | `SLDisplayRegisterReconfigurationCallback` (`0x186e0c720`) | `CGError (CGDisplayReconfigurationCallBack callback, void *userInfo)`; `SDK CGDisplayConfiguration.h:235`; REA 2 pointer args in `x0`/`x1`. | Not called: it would register a host callback. | I, NM, R, H |
| 20 | `SLDisplayRelease` (`0x186e0fc2c`) | `CGError (CGDirectDisplayID)`; `SDK CGDirectDisplay.h:344`; REA 1 arg in `x0`, 8-byte return. | Not called: it would release a host display capture. | I, NM, R, H |
| 21 | `SLDisplayRemoveReconfigurationCallback` (`0x186e0dd6c`) | `CGError (CGDisplayReconfigurationCallBack callback, void *userInfo)`; `SDK CGDisplayConfiguration.h:242`; REA 2 pointer args in `x0`/`x1`. | Not called: it would change host callbacks. | I, NM, R, H |
| 22 | `SLDisplayRestoreColorSyncSettings` (`0x186e0fb18`) | `void (void)`; `SDK CGDirectDisplay.h:314`; REA no arguments, no recovered return. | Not called: it would change host gamma tables. | I, NM, R, H |
| 23 | `SLDisplaySetDisplayMode` (`0x186e1045c`) | REA 2 args in `x0` (8 bytes) and `x1` (8 bytes), 8-byte return register. The public `CGDisplaySetDisplayMode` takes 3 args (`SDK CGDirectDisplay.h:160`); the 2-arg REA boundary of the private entry is published as observed and is not claimed to be the public signature. | Not called: it would change the host display mode. | I, NM, R, H |
| 24 | `SLDisplaySetInvertedPolarity` (`0x186e77420`) | REA 1 8-byte arg in `x0`, no recovered return. | Not called: it would change host display polarity. | I, NM, R |
| 25 | `SLDisplaySetPalette` (`0x186e10580`) | REA no arguments, 8-byte return register. | Not called: it would change the host palette. Semantics are `INFO_NEEDED` (§4). | I, NM, R |
| 26 | `SLDisplaySetStereoOperation` (`0x186da6ccc`) | `CGError (CGDirectDisplayID display, boolean_t stereo, boolean_t forceBlueLine, CGConfigureOption option)`; `SDK CGDisplayConfiguration.h:275`. REA args `x0`, `w1` (int32), `w2` (int32), `x3` (8 bytes) — the same class/width shape as the public declaration. | Not called: it would change host stereo operation. | I, NM, R, H |
| 27 | `SLDisplayShowCursor` (`0x186e10494`) | The public `CGError (CGDirectDisplayID)` is declared at `SDK CGDirectDisplay.h:404`; REA reports no arguments, which disagrees. Whether the private entry ignores an argument is `INFO_NEEDED` (§4). | Not called: it would change the host cursor hide count. | I, NM, R, H |
| 28 | `SLDisplayStreamCreate` (`0x186e0201c`) | `CGDisplayStreamRef (CGDirectDisplayID, size_t width, size_t height, int32_t pixelFormat, CFDictionaryRef properties, CGDisplayStreamFrameAvailableHandler handler)`; `SDK CGDisplayStream.h:242`. REA 6 args in `x0`–`x5`, 8-byte pointer return — same arity. | Called with `(main display, 16, 16, 'BGRA', NULL, NULL)`: returned NULL, as did the public `CGDisplayStreamCreate` with the same arguments. No stream object was available on this host, so the object-taking entries below were not probed with a real object. | I, NM, R, H, P |
| 29 | `SLDisplayStreamCreateWithDispatchQueue` (`0x186e02c90`) | The public `CGDisplayStreamCreateWithDispatchQueue` takes 7 args (`SDK CGDisplayStream.h:261`); the REA boundary recovered 0 args and is not usable for this entry. | Not called. Argument shape is `INFO_NEEDED` (§4). | I, NM, R, H |
| 30 | `SLDisplayStreamGetRunLoopSource` (`0x186e030ec`) | `CFRunLoopSourceRef (CGDisplayStreamRef)`; `SDK CGDisplayStream.h:294`; REA 1 pointer arg in `x0`, 8-byte return. | Not called with a stream object: stream creation returned NULL on this host (row 28). | I, NM, R, H, P |
| 31 | `SLDisplayStreamGetTypeID` (`0x186e01500`) | `CFTypeID (void)`; `SDK CGDisplayStream.h:219`; REA no arguments, 8-byte return. | 77 in `x0`, identical to `CGDisplayStreamGetTypeID`. | I, NM, R, H, P |
| 32 | `SLDisplayStreamStart` (`0x186e02e6c`) | `CGError (CGDisplayStreamRef)`; `SDK CGDisplayStream.h:272`; REA 1 pointer arg in `x0`, no recovered return. | Not called without a stream object; host-call value is `INFO_NEEDED` (§4). | I, NM, R, H, P |
| 33 | `SLDisplayStreamStop` (`0x186e02fac`) | `CGError (CGDisplayStreamRef)`; `SDK CGDisplayStream.h:284`; REA 1 pointer arg in `x0`, no recovered return. | Not called without a stream object; host-call value is `INFO_NEEDED` (§4). | I, NM, R, H, P |
| 34 | `SLDisplayStreamUpdateCreateMergedUpdate` (`0x186e00cd8`) | `CGDisplayStreamUpdateRef (CGDisplayStreamUpdateRef first, CGDisplayStreamUpdateRef second)`; `SDK CGDisplayStream.h:121`; REA 2 pointer args in `x0`/`x1`, 8-byte return. | Not called without update objects. | I, NM, R, H, P |
| 35 | `SLDisplayStreamUpdateGetDropCount` (`0x186e0148c`) | `size_t (CGDisplayStreamUpdateRef)`; `SDK CGDisplayStream.h:146`; REA 1 pointer arg in `x0`, 8-byte return. | Called with a NULL update: 0 in `x0`, identical to `CGDisplayStreamUpdateGetDropCount`. | I, NM, R, H, P |
| 36 | `SLDisplayStreamUpdateGetMovedRectsDelta` (`0x186e013fc`) | `void (CGDisplayStreamUpdateRef, CGFloat *dx, CGFloat *dy)`; `SDK CGDisplayStream.h:134`. REA 1 pointer arg plus two 8-byte out-pointers in `x1`/`x2`, no recovered return — same shape. | Not called without an update object. | I, NM, R, H, P |
| 37 | `SLDisplayStreamUpdateGetRects` (`0x186e00e34`) | `const CGRect * (CGDisplayStreamUpdateRef, CGDisplayStreamUpdateRectType rectType, size_t *rectCount)`; `SDK CGDisplayStream.h:106`. REA `x0` pointer, 32-bit `w1`, `x2` out-pointer — same shape. | Not called without an update object. | I, NM, R, H, P |
| 38 | `SLDisplayStreamUpdateGetTypeID` (`0x186e00a08`) | `CFTypeID (void)`; `SDK CGDisplayStream.h:95`; REA no arguments, 8-byte return. | 78 in `x0`, identical to `CGDisplayStreamUpdateGetTypeID`. | I, NM, R, H, P |
| 39 | `SLDisplaySwitchToMode` (`0x186e10028`) | `CGError (CGDirectDisplayID display, CFDictionaryRef mode)`; `SDK CGDirectDisplay.h:491`; REA 2 args in `x0`/`x1`, 8-byte return. | Not called: it would change the host display mode. | I, NM, R, H |
| 40 | `SLDisplayUsesForceToGray` (`0x186e776ac`) | REA no arguments, no recovered return; the public `CGDisplayUsesForceToGray` name is exported by `CoreGraphics.tbd`. | Both a no-argument call and a call with `x0 = 0` returned 0 in `x0`/`w0`, identical to `CGDisplayUsesForceToGray` on this host. | I, NM, R, P |

## 3. Reusable quantity facts from the host probe

- [P] Main display ID was 2 during this probe (it was 1 in the tier-2 session):
  display IDs and type IDs are host-session state, not constants.
- [P] Main-display mode: width 1920, height 1080, pixel width/height 3840/2160,
  refresh rate 60.0, resolution 2.0, pixel density 139.0, IO flags
  `0x2000007`, usable-for-desktop-GUI 1, pixel encoding
  `--------RRRRRRRRGGGGGGGGBBBBBBBB`, CFTypeID 77. Each value was checked by
  calling both the `SL` and the public `CG` entry on the same mode object.
- [P] `SLDisplayModeRetain` returned the same pointer; `SLDisplayModeRelease`
  returned normally. `CGDisplayStreamCreate` and its `SL` counterpart both
  returned NULL for a 16×16 BGRA stream on this host, so no stream/update
  object could be used.
- [P] Cases that would alter host display state (set mode, polarity, palette,
  stereo, gamma, cursor, callbacks, capture release) were deliberately not
  called; their signatures are REA/SDK facts only.

## 4. INFO_NEEDED (not determined; no value guessed)

- `SLDisplayModeCreate`: the required dictionary keys and a success value. The
  one-argument shape is now established (§6). Sources tried: MacOSX26.0 SDK
  headers and `CoreGraphics.tbd` (name only), REA native-API boundary and
  instruction-level observation of the entry and its thunk target, host probe
  shapes with 1, 2 and 3 arguments and with a 24-entry dictionary of arbitrary
  keys (`re/probes/E0-tier3.c`, cases `modecreate-dict`, `modecreate2`,
  `modecreate3`, `modecreate24`). All returned 0 without writing an out-pointer.
- Meaning/unit of the pixel-density value 139.0 and of the resolution value 2.0;
  no public header names these getters. Sources tried: SDK headers, tbd, host probe.
- `SLDisplayPrimaryDisplay`: semantic distinction from the public no-argument
  `CGMainDisplayID`; the private name is not declared in any SDK header.
- Whether `SLDisplayShowCursor` ignores an argument (REA recovered none; the
  public declaration takes one), and the exact 7-argument shape of
  `SLDisplayStreamCreateWithDispatchQueue` (REA recovered none).
- Return values of `SLDisplayStreamStart`/`Stop` with a real stream object, and
  of the object-taking stream/update entries: the host would not create a stream
  object. Sources tried: public `CGDisplayStreamCreate` and the `SL` counterpart,
  both NULL; no Xcode/entitlement on this host.

## 5. Implementer notes

- Rows 1, 3–16, 31, 35 and 38 have both an SDK declaration for the public
  counterpart and an equal-valued host observation of the SkyLight entry; these
  are the safest to implement first.
- Rows 5, 8, 9, 11 and 40 have no public SDK declaration, but the host probe
  compared each SkyLight entry with a same-named public `CG` export found in
  `CoreGraphics.tbd` and observed equal return values and register classes.
- Ghidra's default `void`/no-argument models are explicitly low-confidence and
  were contradicted by host values in rows 3, 4, 5, 8, 9, 11, 13 and 35; the host
  observations are the published facts.
- No Apple binary, disassembly or decompiler output is reproduced here; REA was
  used only to observe argument/return register classes at function boundaries.

## 6. s12 register-use follow-ups for the low-confidence REA rows

Clean-room note: these are facts-only observations of argument and return
register use from the same shared-cache-extracted SkyLight dylib (SHA-256
`bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`), read in
REA Ghidra 12.2. Only register writes, forwarded arguments, tail branches and
small constants are published; no assembly, pseudocode or control-flow
description is reproduced. Host values are those already recorded in §2/§3.
Evidence tag **I3** = this instruction-level observation.

- [I3] **Rows 3, 5, 6, 7, 10, 11 and 13** (`SLDisplayModeGetWidth`,
  `GetHeight`, `GetPixelWidth`, `GetPixelHeight`, `GetRefreshRate`,
  `GetResolution`, `GetPixelDensity`): the integer-valued entries load a field
  through a shared helper with the 32-bit selector `9` in `w1` and return a
  32-bit value sign-extended into `x0`; the floating-point entries use selector
  `13` and return a double in `d0`. The width/height entries write their
  32-bit result with a sign-extending load into `x0`; `GetIOFlags` (row 4)
  also uses selector `9` but writes its 32-bit result with a zero-extending
  load into `w0`. These observations explain why the decompiler's
  `void`/aggregate return models were wrong; the host values in §2 remain the
  published results.
- [I3] **Rows 8 and 9** (`SLDisplayModeGetPixelsWide`, `GetPixelsHigh`) are
  single-instruction tail branches to `SLDisplayModeGetPixelWidth`
  (`0x186e10630`) and `SLDisplayModeGetPixelHeight` (`0x186e106c4`)
  respectively; the two spellings share one implementation.
- [I3] **Row 18** (`SLDisplayPrimaryDisplay`, `0x186da6e14`): the caller's
  64-bit value in `x0` is kept in `x19`; the entry queries the same
  `SLSDisplayStatusQuery` helper used by the tier-2 status wrappers with the
  32-bit selector `8` in `w1`. One return path yields the saved `x19`; the
  other tail-branches to the helper with selector `9` and the same `x19`.
  This is consistent with the host identity results in §2; the semantic names
  of selectors 8 and 9 are `INFO_NEEDED` (no SDK header names them).
- [I3] **Rows 32 and 33** (`SLDisplayStreamStart`, `SLDisplayStreamStop`):
  both retain the caller's stream pointer in `x19`, pass a 32-bit constant
  `0x10` in `w1` to an internal helper, and write a value into `x0` before
  returning. The decompiler's `void` model is therefore not a return-width
  fact; the actual host return value remains unprobed because no stream object
  could be created (§4).
- [I3] **Row 2, `SLDisplayModeCreate`**: the thunk forwards its single `x0`
  argument to `_create_display_mode` (`0x186c4a274`), which keeps it in `x19`,
  checks it for NULL, compares a value obtained from it through a helper call
  with the constant `0x18` (24), then reads values through a helper using
  successive 8-byte keys from a global table at `0x1e702d000+0x3a0`. No second
  pointer argument is read. This establishes a
  single dictionary-like argument; the key names and success value remain
  `INFO_NEEDED`, and a host probe with 24 arbitrary keys still returned 0.
- **Not recovered:** `SLDisplayUsesForceToGray` (row 40) yielded only a single
  prologue instruction in this analysis pass, so no register-use fact is
  published for it beyond the §2 host observation. No value was inferred from
  the incomplete result.
