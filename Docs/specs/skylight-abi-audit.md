# SkyLight ABI audit of Frameworks/SkyLight/SkyLight.h

Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: host macOS 26.0 (25A354, arm64e) SkyLight.framework and CoreGraphics.framework
(dyld shared cache) exercised through `dlsym` from small host probe programs (an AppKit probe
creates a real window and calls each function with sentinel-filled out-buffers, recording
return value and how many bytes each out-parameter received); `dyld_info -exports`; Apple
open-source WebKit `Source/WebCore/PAL/pal/spi/cg/CoreGraphicsSPI.h`; third-party public
headers NUIKit `CGSInternal` (CGSConnection/Window/Region/Space/Displays/Cursor/Event.h) and
yabai `src/misc/extern.h`; for twelve functions with no public prototype and a probe that could
not settle the shape, argument-register use only (which argument registers are read: count and
integer vs floating-point class). Contains no Apple code.

Evidence key: **P** = host probe (observed result given), **H** = public header(s), **R** =
argument-register use only, **E** = export listing / dlsym.

Scope: 152 distinct `SLS*`/`SL*` function declarations plus 2 data declarations in
`Frameworks/SkyLight/SkyLight.h` at `fork/darwin-dev` 4699a1b05f. Functions used outside
SkyLight (AppKit, CoreGraphics, WindowServer): `SLSMainConnectionID`, `SLSGetOnScreenWindowList`,
`SLSGetWindowLevel`, `SLSGetWindowOwner`, `SLSGetWindowBounds` (CoreGraphics `CGWindowInfo.m`)
and `SLSGetCurrentCursorLocation` (WindowServer RPC). Only mismatches and uncertain items are
listed. "cid" = `CGSConnectionID` (int), "wid" = `CGSWindowID` (uint32), "did" =
`CGDirectDisplayID` (uint32). Return type `CGError` = int32.

## 1. Used outside SkyLight (highest priority)

| Function | ravyn decl | Correct signature / fact | Evidence |
|---|---|---|---|
| `SLSGetOnScreenWindowList` | `(cid, int workspace, int maxCount, CGSWindowID *list, int *count)` | `CGError (cid, CGSConnectionID targetCID, int maxCount, CGSWindowID *list, int *outCount)`. Types are ABI-compatible; the 2nd argument is a **connection ID filter**: 0 = windows of all connections (host returned 5), the caller's own cid = only its windows, **-1 returns 0 windows**. `CGWindowInfo.m` passes -1 expecting "all" | P, H |
| `SLSGetCurrentCursorLocation` | `void (CGPoint *point)` | `CGError (cid, CGPoint *outPoint)`; returns 0 and fills the point in global coordinates | P, H |
| `SLSGetWindowLevel`, `SLSGetWindowOwner`, `SLSGetWindowBounds`, `SLSMainConnectionID` | — | match (level/owner write 4 bytes; bounds writes a CGRect, all zero until the window is realized by the server) | P |

## 2. Signature mismatches (confirmed)

| Function | ravyn decl | Correct signature / fact | Evidence |
|---|---|---|---|
| `SLSMoveWindow` | `(cid, wid, double x, double y)` | `CGError (cid, wid, const CGPoint *origin)`; with a pointer the window moved to exactly the given origin | P, H (yabai) |
| `SLSGetWindowList` | `(cid, int maxCount, void *list, int *count)` (4 args) | `CGError (cid, CGSConnectionID targetCID, int maxCount, CGSWindowID *list, int *outCount)` (5 args); with own cid as target returned the probe's one window | P, H |
| `SLSGetWindowCount` | `(cid, int *count)` | `CGError (cid, CGSConnectionID targetCID, int *outCount)` | P, H |
| `SLSGetOnScreenWindowCount` | `(cid, void *workspaces, int *count)` | `CGError (cid, CGSConnectionID targetCID, int *outCount)` (2nd arg an int, not a pointer) | P, H |
| `SLSGetWindowOpacity` | `(cid, wid, float *opacity)` | `CGError (cid, wid, bool *outIsOpaque)`: writes **1 byte** | P, H |
| `SLSSetWindowOpacity` | `(cid, wid, float opacity)` | `CGError (cid, wid, bool isOpaque)` (integer register, not FP) | H; P inconclusive (AppKit window kept opaque=1) |
| `SLSGetWindowResolution` | `(cid, wid, int *res)` | `CGError (cid, wid, double *outResolution)`: writes 8 bytes, 1.0 then 2.0 after set | P |
| `SLSSetWindowResolution` | `(cid, wid, int res)` | `CGError (cid, wid, double resolution)` (set 2.0, read back 2.0) | P, H (yabai) |
| `SLSGetWindowSubLevel` | `(cid, wid, int *level)` | `int (cid, wid)`: the sub-level is the **return value**; a 3rd pointer is never written | P, H (yabai) |
| `SLSGetWindowAutofill` | `(cid, wid, int *autofill)` | out-parameter is `bool *` (1 byte written); return value is not a CGError (returned a non-error-looking value) | P; H says `CGError (cid, wid, bool *)` |
| `SLSSetWindowShadowAndRimParameters` | `(cid, wid, double ×5, unsigned options)` | public: `CGError (cid, wid, CGFloat stdDev, CGFloat density, int offsetX, int offsetY, int flags)` (2 FP + 3 int) | H; P call returned 0 |
| `SLSGetWindowShadowAndRimParameters` | `(cid, wid, double *×5, unsigned *options)` (6 out) | 5 out-parameters, each receiving a **4-byte** write; host header: `(cid, wid, CGFloat *stdDev, CGFloat *density, int *offX, int *offY, int *flags)`. Width of the first two not settled (see section 4) | P, H |
| `SLSGetWindowGeometry` | `(cid, wid, void *geometry)` | at least `(cid, wid, CGRect *outBounds, int *out2)`: writes a 32-byte CGRect (same value as `SLSGetWindowBounds`) to arg 3 and 4 bytes to arg 4 | P |
| `SLSGetBackgroundEventMask` | `(unsigned *mask)` | `CGError (cid, int *outMask)` | P, H |
| `SLSGetCoalesceEventsMask` | `(unsigned *mask)` | `CGError (cid, uint32_t *outMask)` (host value 0x20000000) | P |
| `SLSAreEventsCaptured` | `int (void)` | `CGError (cid, bool *outCaptured)` (1 byte written) | P |
| `SLSAreEventsCapturedReturningMask` | `int (unsigned *mask)` | `CGError (cid, bool *outCaptured, uint32_t *outMask)` | P |
| `SLSCanCoalesceEvents` | `int (void)` | 3 arguments; args 2 and 3 are pointers to event records (a call with no valid pointers crashes) | R, P |
| `SLSCoalesceEvents` | `int (void)` | 2 pointer arguments (event records) | R |
| `SLSShowCursor` / `SLSHideCursor` | `void (void)` | `CGError (cid)` | R, H |
| `SLSWarpCursorPosition` | `void (double x, double y)` | x and y arrive in **single-precision** FP registers (`float`), not double. Public headers add a leading cid and a CGError return; the cid was not confirmed by register use (not probed, to avoid moving the host cursor) | R, H |
| `SLSAssociateMouseAndMouseCursorPosition` | `(int associated)` | 2 arguments: `(cid, int associated)` | R |
| `SLSGetDisplayBounds` | `CGRect (did)` | `CGError (did, CGRect *outRect)` (host: 0,0,1920,1080) | P, H |
| `SLSGetDisplayRowBytes` | `int (did)` | `CGError (did, int *outRowBytes)` (4 bytes written) | P, R |
| `SLSGetDisplayMenubarHeight` | `int (did)` | `CGError (did, uint32_t *outHeight)` (host: 30) | P, H (yabai) |
| `SLSGetDisplayMaxOpenGLSurfaceSize` | `int (did)` | `CGError (did, <8-byte> *out)`; the 8 bytes read as double 16384.0 | P |
| `SLSGetDebugOptions` | `int (void)` | `CGError (int *outOptions)` (4 bytes written to arg 1) | P |
| `SLSGetActiveMenuBarDrawingStyle` | `int (void)` | `CGError (cid, int *out)` | P |
| `SLSGetGlobalHotKeyOperatingMode` | `int (void)` | `CGError (cid, int *outMode)` | P, H (CGSInternal hotkeys) |
| `SLSGetMenuBarAutohideEnabled` | `int (void)` | `CGError (cid, bool-or-int *outEnabled)`; 1 byte observed changing (value 0), public header says `int *` | P, H (yabai) |
| `SLSCopyBestManagedDisplayForPoint` | `void *(CGPoint)` | `CFStringRef (cid, CGPoint point)`; returns the display UUID string | P, R, H |
| `SLSCopyBestManagedDisplayForRect` | `void *(CGRect)` | `CFStringRef (cid, CGRect rect)` | P, H |
| `SLSCopyDisplayUUID` | `void *(did)` | 2 arguments; arg 2 is an out-pointer that is cleared first (shape `CGError (did, CFUUIDRef *out)`); calling it with one argument crashes | R, P |
| `SLSCopyWindowGroup` | `void *(cid, wid)` | 5 arguments; calling with two crashes | R, P |
| `SLSNewConnection` | `(const void *properties, cid *out)` | `CGError (int zero, CGSConnectionID *out)`; ABI-compatible when callers pass 0/NULL | H |
| `_SLSDefaultConnection` / `_CGSDefaultConnection` | `extern CGSConnectionID` **data** | these are **functions** `CGSConnectionID _SLSDefaultConnection(void)` (export `__SLSDefaultConnection` in SkyLight; CoreGraphics re-exports `_CGSDefaultConnection` at the same address); calling it returned the same value as `SLSMainConnectionID()`. Reading it as an int yields an instruction word | E, P |
| `SLSSpaceCopySpaces` | declared | not exported by host SkyLight or CoreGraphics (no such Apple symbol); `SLSCopySpaces(cid, mask)` is the real one (returned space IDs, e.g. 26, 8, 1) | E, P |
| typedef `CGSSpaceID` | `unsigned int` | space IDs are 64-bit (`SLSGetActiveSpace` returns uint64; ravyn function decls already use `unsigned long long`) | P, H |

Region functions (`SLSNewRegionWithRect` ... `SLSXorRegion`, 20 names) are not exported by host
SkyLight; Apple exports only the `CGS*` spellings from CoreGraphics (E). This matches the
header's own comment. `CGSRegionIntersectsRect` takes the CGRect **by value** (by-value call
gave correct in/out answers; the pointer form gave inverted ones), so the ravyn decl is correct
and CGSInternal's `const CGRect *` is wrong (P). `CGSPointInRegion`/`CGSRectInRegion` take
pointers (P), matching ravyn.

## 3. Verified as matching (no action)

`SLSGetWindowAlpha` (writes a 4-byte float), `SLSSetWindowAlpha` (float; 0.25 round-trips),
`SLSGetWindowEventMask` (writes 4 bytes; CGSInternal's 64-bit `CGEventMask *` is wrong),
`SLSGetWindowSharingState`, `SLSSetWindowSharingState`, `SLSGetWindowType`, `SLSGetWindowDepth`,
`SLSGetWindowFlushSeed`, `SLSGetWindowTags` (`(cid, wid, uint64_t *tags, int bitSize)`),
`SLSGetScreenRectForWindow`, `SLSGetWindowMouseLocation`, `SLSGetWindowEventReceiver`,
`SLSGetWindowPresenter`, `SLSGetWindowAccelerationCapability`,
`SLSGetWindowBackingStorePixelDimensionsHint` (16-byte CGSize),
`SLSConnectionGetPID`, `SLSConnectionGetPIDAndVersion`, `SLSConnectionSetSpinning`,
`SLSDisableUpdate`, `SLSDefaultKeyboardID` (returns 3), `SLSKitVersion` (returns 4),
`SLSGetDenyWindowServerConnections`, `SLSGetAppearanceThemeSwitchesAutomatically`,
`SLSGetDisplayOpenGLDisplayMask` (returns the mask), `SLSGetDisplayDepth`, `SLSGetActiveSpace`,
`SLSCopySpaces`, `SLSCopyManagedDisplays`, `SLSClearEvent` / `SLSClearEventOfLength` (event
record is 248 bytes, 0xf8), `SLSSetWindowSubLevel`, `SLSOrderWindow`, `SLSReleaseWindow`,
`SLSCopyWindowProperty`, `SLSSetWindowProperty`, `SLSManagedDisplayGetCurrentSpace`,
`SLSCopyManagedDisplaySpaces`, `SLSCopyManagedDisplayForSpace`, `SLSCopyManagedDisplayForWindow`,
`SLSReleaseConnection`, `SLSDefaultConnectionForThread`.

## 4. Uncertain (could not be settled by probe; s9 resolutions are in §6)

| Function | ravyn decl | Observation |
|---|---|---|
| `SLSGetWindowFrameBounds` | `(cid, wid, CGRect *)` | returns 0 but never writes a CGRect through arg 3, even after the window is realized: shape differs, unknown |
| `SLSGetWindowSize` | `(cid, wid, void *size)` | returns 0, writes nothing through args 3 or 4: shape unknown |
| `SLSGetWindowLayerContext` | `(cid, wid, void **)` | returns 0, writes nothing through args 3 or 4 |
| `SLSGetWindowResizeState` | `(cid, wid, int *)` | returns 1006 for an AppKit window; shape unconfirmed |
| `SLSGetZoomParameters` | `(cid, wid, void *)` | returns 1000, nothing written |
| `SLSGetEventTapTimeout` | `(double *seconds)` | does not write through a pointer argument; appears to return the value directly (type not settled) |
| `SLSGetCurrentMouseButtonState` | `(int button, int *state)` | arg 1 is read as a pointer by the host function; shape unknown |
| `SLSGetDisplayBrightness` | `(did, float *)` | returns 0 without writing on this host (external display) |
| `SLSConnectionGetHeldWindowRights` | `(cid, int *)` | returns 1001 for own cid, nothing written |
| `SLSGetLoginName` | `void *(void)` | takes at least one argument; calling as `(cid, p...)` crashed; shape unknown |
| `SLSGetWindowShadowAndRimParameters` first two outs | `double *` | 4 bytes written each; float vs int not settled |
| `SLSGetWindowAutofill` return value | `int` | not a CGError (see section 2) |

## 5. Not audited (s9 audit results are in §6)

- `SLDisplay*` family (21 functions: `SLDisplayBounds` ... `SLDisplayScreenSize`,
  `SLMainDisplayID`, `SLDisplayIDToOpenGLDisplayMask`): exported by SkyLight (E); their ravyn
  types mirror the public `CGDisplay*` functions of `CGDirectDisplay.h` and were compared to that
  public header only, not probed.
- `SLSBoundsEqualToBounds`, `SLSBoundsIntersection`, `SLSBoundsUnion`,
  `SLSGetWindowListWithTags`, `SLSGetWindowBackingStoreOverrideResolution` (4-byte write seen,
  type not settled), `SLSConnectionBarrier`, `SLSConnectionHasValidPort`,
  `SLSGetDisplayList` / `SLSGetActiveDisplayList` / `SLSGetOnlineDisplayList` /
  `SLSGetDisplaysWithOpenGLDisplayMask` (public `CGGet*DisplayList` shapes assumed),
  `SLSSetWindowTitle`, `SLSSetWindowTags` / `SLSClearWindowTags` (public headers agree with
  ravyn; not probed), `SLSFlushWindow` (see below).
- `SLSFlushWindow`: ravyn `(cid, wid)`; public CGSInternal says `(cid, wid, CGSRegionRef
  flushRegion)` (3 args). Not probed; treat as a likely mismatch.

## 6. s9 additions — settled rows (facts only)

Clean-room supplement: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: macOS 26.0 (25A354, arm64e) SkyLight dylib extracted from the dyld shared cache
into `$RT/re/dl/extracted/SkyLight` (SHA-256
bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f) and read with REA's
Ghidra 12.2 backend (function signatures, entry-argument register classes, return registers
and 4-byte store widths), plus fresh host `dlsym` probes (`re/probes/s9a..s9f.m`) on a real
AppKit window; SDK `CGDirectDisplay.h` / `CGGeometry.h` and the public CGS headers already
listed above. No Apple code, assembly or decompiler text is reproduced. Evidence:
**R** = REA Ghidra signature / register-class observation, **P** = host probe result,
**H** = SDK or public header. Each row below is new in s9 and supersedes the matching §4/§5
row.

Caveat on error values: status `0x10000003` appeared in one probe run for several unrelated
functions after repeated calls on the same WindowServer connection; it is an observed value,
not a per-function error constant. Argument counts, widths and register classes do not depend
on that run and are the primary evidence in the tables. SDK `CGError.h` names the CGError
values observed here: 0 = `kCGErrorSuccess`, 1000 = `kCGErrorFailure`, 1001 =
`kCGErrorIllegalArgument`, 1003 = `kCGErrorInvalidContext`, 1006 =
`kCGErrorNotImplemented` (H). `0x10000003` is not in the CGError enum.

### 6.1 §4 rows settled

| Function (s9) | Settled signature / fact | Evidence |
|---|---|---|
| `SLSGetWindowFrameBounds` | `void SLSGetWindowFrameBounds(CGSConnectionID cid, CGSWindowID wid)`. Exactly 2 integer arguments; no out-parameter (a third pointer is untouched) and no CGError return — the integer return register holds an internal status, not an error code. | R, P |
| `SLSGetWindowSize` | `CGSize SLSGetWindowSize(CGSConnectionID cid)`. One integer argument; the 16-byte result is returned **by value in two FP registers** (d0/d1), not through an out-pointer (a third pointer is untouched). | R, P |
| `SLSGetWindowLayerContext` | `void *SLSGetWindowLayerContext(CGSConnectionID cid, CGSWindowID wid)`. 2 arguments; returns a pointer (NULL for an ordinary AppKit window); a third pointer is untouched. | R, P |
| `SLSGetWindowResizeState` | `int SLSGetWindowResizeState(void)`. No argument is read; the observed value is the constant 1006 with real or bogus arguments and with or without an out-pointer. | R, P |
| `SLSGetZoomParameters` | `CGError SLSGetZoomParameters(CGSConnectionID cid, double outXY[2], double *outScale, bool *outFlag)`. 4 arguments: argument 2 receives **two** doubles (two 8-byte stores), argument 3 one double, argument 4 a single byte. Any null/zero argument returns 1000. Host: `(cid, XY, &s, &f)` returned 0 with XY={960,540}, s=1, and one byte 0x01 written through the flag pointer; a null-out call returned 1000. | R, P |
| `SLSGetEventTapTimeout` | `double SLSGetEventTapTimeout(void)`. No arguments; the result is a single-precision value converted to double and returned in d0; host returned 1.0. No out-pointer is written. (REA's decompiler rendered the return as void; REA's return-register observation and the host probe agree on a double return.) | R, P |
| `SLSGetCurrentMouseButtonState` | `CGError SLSGetCurrentMouseButtonState(int ignored, uint32_t *outState)`. 2 arguments, the second an out-pointer; writes exactly 4 bytes (host: 0x14). A 1-argument call crashes. Argument 1 is not read as a pointer. | R, P |
| `SLSGetDisplayBrightness` | `CGError SLSGetDisplayBrightness(float value, CGDirectDisplayID did)`. The first argument arrives in a **single-precision FP register** (s0), the second is a 32-bit display ID; the result is a 32-bit status. Host (did=1, value=1.0f) returned 0x10000003 and wrote no out-parameter. | R, P |
| `SLSConnectionGetHeldWindowRights` | `CGError SLSConnectionGetHeldWindowRights(CGSConnectionID cid, int unused, int32_t *outA, int32_t *outB, int32_t *outC)`. 5 arguments; three separate 32-bit words are written through arguments 3–5. Host returned 0x10000003 (unavailable on this host), so the values were not verified. | R, P |
| `SLSGetLoginName` | `CGError SLSGetLoginName(char *outName)`. One argument, a pointer; a NULL argument crashes, and the host wrote a NUL at `outName[0]` with status 0x10000003 (no login name available in this session). | R, P |
| `SLSGetWindowShadowAndRimParameters` | `mach_msg_return_t (cid, wid, int32_t *outStdDev, int32_t *outDensity, int32_t *outOffsetX, int32_t *outOffsetY, int32_t *outFlags)` — 7 integer-register arguments, five 32-bit out-pointers; the field order agrees with the public header and each output receives exactly 4 bytes. REA identifies the first two outputs with two adjacent 32-bit reply fields (float bit patterns) and the last three with two more 32-bit fields plus flags. Host `Set(1.0, 2.0, 11, 22, 33)` then `Get` wrote 0, 0, 0, 22, 0 (the server did not preserve the other four values in this probe), so value round-tripping is not claimed. | R, P, H |
| `SLSGetWindowAutofill` | `void SLSGetWindowAutofill(CGSConnectionID cid, CGSWindowID wid, bool *out)`. 3 arguments and no return value; the integer return register retains the connection ID on the host, so it is not a CGError. | R, P |

### 6.2 §5 rows settled

| Function (s9) | Settled signature / fact | Evidence |
|---|---|---|
| `SLSFlushWindow` | `CGError SLSFlushWindow(CGSConnectionID cid, CGSWindowID wid, CGSRegionRef region, CGRect flushRect)`: REA's entry-register use shows 3 integer arguments (connection ID, window ID, region pointer) and a 32-byte rectangle passed by value in FP registers d0–d3; the CGError result is 1000 for an unmapped window and 0 otherwise. The function is obsolete on the host and posts a one-time error. A 2-argument call crashes. Ravyn's 2-argument declaration is wrong. | R, P, H |
| `SLDisplayBounds` | `CGRect SLDisplayBounds(CGDirectDisplayID did)`; host 0,0,1920,1080 = `CGDisplayBounds`. REA reports it as a thin wrapper over `SLSGetDisplayBounds(did, &rect)`; a by-value struct return is reported as void by the decompiler in some of these wrappers, so the return type is taken from the host probe. | R, P, H |
| `SLMainDisplayID` | `CGDirectDisplayID SLMainDisplayID(void)`; host 1 = `CGMainDisplayID`. | R, P, H |
| `SLDisplayPixelsWide`, `SLDisplayPixelsHigh` | `size_t (CGDirectDisplayID)`; host 1920 / 1080 = the CG functions. Both return the value directly. | R, P, H |
| `SLDisplayBitsPerPixel`, `SLDisplayBitsPerSample`, `SLDisplaySamplesPerPixel` | `int (CGDirectDisplayID)`; host 64 / 16 / 3. | R, P, H |
| `SLDisplayBytesPerRow` | `size_t (CGDirectDisplayID)`; host 15360, returned directly in an integer register — no out-pointer is written. | R, P, H |
| `SLDisplayScreenSize` | `CGSize SLDisplayScreenSize(CGDirectDisplayID did)`; host 701.698×400.467 = `CGDisplayScreenSize`. | R, P, H |
| `SLDisplayIsActive`, `SLDisplayIsOnline`, `SLDisplayIsMain`, `SLDisplayIsBuiltin`, `SLDisplayIsAsleep`, `SLDisplayIsCaptured` | `bool (CGDirectDisplayID)`; host 1, 1, 1, 0, 0, 0. Same predicates and polarity as the CG functions. | R, P, H |
| `SLDisplayUnitNumber`, `SLDisplaySerialNumber`, `SLDisplayVendorNumber`, `SLDisplayModelNumber` | `int (CGDirectDisplayID)`; host 0, 552298, 7789, 23709. | R, P, H |
| `SLDisplayRotation` | `CGFloat (CGDirectDisplayID)`; host 0.0. | R, P, H |
| `SLDisplayIDToOpenGLDisplayMask` | `uint32_t (CGDirectDisplayID)`; host 1. | R, P, H |
| `SLSBoundsEqualToBounds` | `bool (uint64_t a0, uint64_t a1, uint64_t b0, uint64_t b1)`. Each 64-bit argument packs two int32 coordinates; integer rect {0,0,10,10} compares equal to itself and unequal to {5,5,10,10}. (CGRect floats do not work: the comparisons are integer.) | R, P |
| `SLSBoundsIntersection` | `bool (const int32_t (*a)[4], const int32_t (*b)[4], int32_t (*out)[4])`; the rect is 16 bytes of four int32. {0,0,10,10} ∩ {5,5,10,10} = {5,5,5,5}, return 1. | R, P |
| `SLSBoundsUnion` | `(uint64_t, uint64_t, uint64_t, uint64_t) -> ` 16-byte int32 rect returned in x0/x1 (two packed uint64s). | R |
| `SLSGetDisplayList`, `SLSGetActiveDisplayList`, `SLSGetOnlineDisplayList` | `CGError (CGDisplayCount max, CGDirectDisplayID *ids, CGDisplayCount *outCount)`; host results match `CGGetActiveDisplayList` (max 8 → n=1, id=1). | R, P, H |
| `SLSGetDisplaysWithOpenGLDisplayMask` | `CGError (uint32_t mask, CGDisplayCount max, CGDirectDisplayID *ids, CGDisplayCount *outCount)` (4 arguments). | R, H |
| `SLSSetWindowTitle` | `CGError (CGSConnectionID cid, CGSWindowID wid, CFStringRef title)`; host returned 0. | R, P |
| `SLSSetWindowTags`, `SLSClearWindowTags` | `CGError (CGSConnectionID cid, CGSWindowID wid, const uint64_t *tags, int bitSize)` (4 arguments); agrees with the public header and ravyn's declaration. | R, H |
| `SLSGetWindowBackingStoreOverrideResolution` | `CGError (cid, wid, uint32_t *out)`: 3 arguments, one 4-byte store through the third. Host returned 0x10000003 with the output unchanged on this host. | R, P |
| `SLSConnectionBarrier` | `void SLSConnectionBarrier(void)`; host call returned normally. | R, P |
| `SLSConnectionHasValidPort` | `bool SLSConnectionHasValidPort(uint32_t connectionID)`; host returned 0 for its own connection ID and for 0. | R, P |

### 6.3 Later s9 resolutions and still-open items

- `SLSGetWindowListWithTags` (s9 follow-up): 9 arguments. REA shows argument 4 is the window
  list pointer (asserted non-NULL), argument 3 is the capacity (asserted > 0), arguments 7 and
  8 are `uint64_t *` out-pointers that are dereferenced, and argument 9 is the tag size,
  asserted to equal 64. Arguments 1 and 2 are connection IDs; the result register is 0 on the
  normal path. A host call with these shapes crashed before returning, so no output values are
  published. Evidence: R, P.
- `SLSGetWindowShadowAndRimParameters` field mapping is settled by the REA reply-field layout
  (see §6.1); the earlier "not settled" note is superseded.
- `SLSFlushWindow`'s by-value argument is settled as a 32-byte CGRect in FP registers d0–d3
  (see §6.2); the earlier "7 opaque arguments" note is superseded.
- `SLSGetZoomParameters`'s argument layout and output widths are settled (see §6.1); the earlier
  "field names unsettled" note is superseded.
- Still open: the meaning of the values returned by
  `SLSGetWindowShadowAndRimParameters` (the host server did not round-trip four of the five
  values set by the probe). This is not guessed here.
