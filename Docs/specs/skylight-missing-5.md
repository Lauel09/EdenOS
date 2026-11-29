Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: `dyld_info -imports` of the host macOS 26.0 (25A354) AppKit, CoreGraphics,
HIToolbox and QuartzCore images; `nm -gU` export names and the shared-cache-extracted
SkyLight dylib (SHA-256 `bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`)
read with REA's Ghidra 12.2 backend; the installed `CGEvent.h`, `CGEventSource.h`,
`CGDirectDisplay.h` SDK headers and `CoreGraphics.tbd`; host `dlsym` probe
`re/probes/E0-tier5.c` (one case per fresh process). Contains no Apple code,
assembly, decompiler text or control-flow description.

# Next 40 SkyLight symbols imported by host frameworks but absent from ravyn (s12 tier 5)

## 1. Selection and evidence

- [I] The post-tier-4 ranking `re/E0-rank3.txt` continues with these 40 names,
  all imported by CoreGraphics alone with one reference each. Tier 4 ended at
  `SLEventSetTimestamp`; tier 5 starts at `SLEventSetType`. None of the 40
  appears in any earlier missing-symbol spec.
- [NM] All 40 are exported by the host SkyLight dylib. The last is exported as
  `__SLPSCreateStubApplicationWithConnection` (Mach-O double underscore) at
  `0x186e465f8` and was selected by address in REA.
- Evidence key: **I** import listing, **NM** exported-symbol listing,
  **R** REA native-API boundary (low-confidence default return model),
  **P** host `dlsym` probe (raw `re/E0-tier5.host.txt`), **H** SDK header/tbd.
  A Ghidra `void`/zero-argument model is only a recovered default. Host is
  Apple Silicon; no x86_64, kext or ACPI fact is asserted.

Four host cases could not be completed: the `CGRect`-taking
`SLGetDisplaysWithRect` call hit a CoreGraphics `CGS_REQUIRE_INIT` assertion,
and the event-source state calls (button/key/flags state, counters, tap-enabled
queries) did not return within 8 seconds and were killed. No result from them
is published; they are recorded as `INFO_NEEDED` below.

## 2. The 40 rows

| # | Symbol (NM address) | Boundary (R) | Host observation (P) / SDK counterpart (H) | Evidence |
|---:|---|---|---|---|
| 1 | `SLEventSetType` (`0x186d1c90c`) | `x0` event + `w1` type, `void` | Not probed: no clean public-pair call shape. | I, NM, R |
| 2 | `SLEventSetWindowLocation` (`0x186d1cdf8`) | `d0` x, `d1` y, `x0` event; `void` | Not probed: public `CGEventSetLocation` takes a point (`CGEvent.h`). | I, NM, R, H |
| 3 | `SLEventSourceButtonState` (`0x186ce20ec`) | `x0` source + `w1` button, 1-byte return | Probe did not return within timeout; public counterpart `CGEventSourceButtonState` exists (`CGEventSource.h`). | I, NM, R, P, H |
| 4 | `SLEventSourceCounterForEventType` (`0x186ce2290`) | `x0` source + `w1` type, 32-bit return | Probe did not return within timeout; public counterpart exists. | I, NM, R, P, H |
| 5 | `SLEventSourceCreate` (`0x186ce1dd8`) | 1 × 64-bit state `x0`, 8-byte return | With `x0` = −1 (the private-state value of `CGEventSourceStateID`) returned a source object; a subsequent public `CGEventSourceGetSourceStateID` readback was not a valid state constant, so the accepted `x0` values are `INFO_NEEDED`. | I, NM, R, P, H |
| 6 | `SLEventSourceFlagsState` (`0x186ce21fc`) | `x0` source, 32-bit return | Probe did not return within timeout; public counterpart exists. | I, NM, R, P, H |
| 7 | `SLEventSourceGetKeyboardType` (`0x186ce1fec`) | `x0` source, 64-bit return | On a private-source event source returned **40**, identical to `CGEventSourceGetKeyboardType` (`CGEventSource.h`). | I, NM, R, P, H |
| 8 | `SLEventSourceGetLocalEventsFilterDuringSuppressionState` (`0x186ce2394`) | `x0` source + `w1` filter, 1-byte return | Not probed: no clean public-pair shape established. | I, NM, R |
| 9 | `SLEventSourceGetLocalEventsSuppressionInterval` (`0x186ce24b4`) | `x0` source, 16-byte return | After the SL setter wrote 0.25, returned **0.25**, identical to `CGEventSourceGetLocalEventsSuppressionInterval` (`CGEventSource.h`). | I, NM, R, P, H |
| 10 | `SLEventSourceGetPixelsPerLine` (`0x186ce20b0`) | `x0` source, 16-byte return | After the SL setter wrote 7.5, returned **7.5**, identical to `CGEventSourceGetPixelsPerLine` (`CGEventSource.h`). | I, NM, R, P, H |
| 11 | `SLEventSourceGetSourceStateID` (`0x186ce1fb0`) | `x0` source, 32-bit return | Readback on the object from row 5 was not a valid state constant; the accepted argument values for row 5 are unsettled, so no value is published. | I, NM, R, P |
| 12 | `SLEventSourceGetTypeID` (`0x186ce1d68`) | 0 arguments, 8-byte return | Returned **76**, identical to `CGEventSourceGetTypeID` (`CGEventSource.h`). | I, NM, R, P, H |
| 13 | `SLEventSourceGetUserData` (`0x186ce2320`) | `x0` source, 8-byte return | After the SL setter wrote `0x1234`, returned `0x1234`, identical to `CGEventSourceGetUserData` (`CGEventSource.h`). | I, NM, R, P, H |
| 14 | `SLEventSourceKeyState` (`0x186ce2134`) | `x0` source + `w1` key, 1-byte return | Probe did not return within timeout; public counterpart exists. | I, NM, R, P, H |
| 15 | `SLEventSourceSecondsSinceLastEventType` (`0x186ce2224`) | `x0` source + `w1` type, 16-byte return | Probe did not return within timeout; public counterpart exists. | I, NM, R, P, H |
| 16 | `SLEventSourceSetKeyboardType` (`0x186ce2068`) | `x0` source + `w1` type, `void` | Setting 6 (and 40) left the public keyboard-type getter at 40; the accepted argument encoding is `INFO_NEEDED`. | I, NM, R, P, H |
| 17 | `SLEventSourceSetLocalEventsFilterDuringSuppressionState` (`0x186ce235c`) | `x0` source, 1-byte + 32-bit arguments, `void` | Not probed: public counterpart exists but the recovered mixed-width argument shape is unsettled. | I, NM, R, H |
| 18 | `SLEventSourceSetLocalEventsSuppressionInterval` (`0x186ce23e4`) | `d0` seconds + `x0` source, `void` | Writing 0.25 made both the SL and public getters report 0.25. | I, NM, R, P, H |
| 19 | `SLEventSourceSetPixelsPerLine` (`0x186ce208c`) | `d0` value + `x0` source, `void` | Writing 7.5 made both getters report 7.5. | I, NM, R, P, H |
| 20 | `SLEventSourceSetUserData` (`0x186ce22fc`) | `x0` source + `x1` pointer, `void` | Writing `0x1234` made both getters report `0x1234`. | I, NM, R, P, H |
| 21 | `SLEventTapCreate` (`0x1870a17e4`) | 6 × 8-byte arguments, `void` return | Not probed: creating a real tap needs a callback and changes host event flow. | I, NM, R |
| 22 | `SLEventTapCreateForPSN` (`0x1870a1c84`) | 6 × 8-byte arguments, `void` | Not probed: same reason. | I, NM, R |
| 23 | `SLEventTapCreateForPid` (`0x1870a2054`) | 6 × 8-byte arguments, `void` | Not probed: same reason. | I, NM, R |
| 24 | `SLEventTapEnable` (`0x1870a217c`) | `w0` tap ID + `x1` proxy, `void` | Not probed: enables a host event tap. | I, NM, R |
| 25 | `SLEventTapIDEnable` (`0x1870a29bc`) | 2 × 8-byte arguments, `void` | Not probed: enables a host event tap. | I, NM, R |
| 26 | `SLEventTapIDIsEnabled` (`0x1870a2a28`) | 1 × 8-byte argument, `void` | Probe did not return within timeout. | I, NM, R, P |
| 27 | `SLEventTapIsEnabled` (`0x1870a2254`) | 1 × 8-byte argument, `void` | Probe did not return within timeout. | I, NM, R, P |
| 28 | `SLEventTapPostEvent` (`0x1870a2320`) | `x0` proxy + `x1` event, `void` | Not probed: posts to the host event stream. | I, NM, R |
| 29 | `SLGetActiveDisplayList` (`0x186e0e040`) | `x0` capacity + `x1` array + `x2` count pointer, 8-byte return | With capacity 8 returned error 0 and count 0, identical to `CGGetActiveDisplayList` (`CGDirectDisplay.h`). | I, NM, R, P, H |
| 30 | `SLGetDisplayTransferByFormula` (`0x186e0f9a0`) | 0 arguments, `void` (low confidence) | Not probed: public counterpart has a display ID and five out-pointers. | I, NM, R, H |
| 31 | `SLGetDisplayTransferByTable` (`0x186e0fa0c`) | 6 arguments including three void pointers and a count pointer, 8-byte return | Not probed: table-buffer ownership unsettled. | I, NM, R |
| 32 | `SLGetDisplaysWithOpenGLDisplayMask` (`0x186e0dfd0`) | 0 arguments, 8-byte return (low confidence) | Called with the public 4-argument shape (mask, capacity, array, count): error 0, count 1, display ID 2, identical to `CGGetDisplaysWithOpenGLDisplayMask` (`CGDirectDisplay.h`). | I, NM, R, P, H |
| 33 | `SLGetDisplaysWithPoint` (`0x186e0decc`) | `d0` x, `d1` y, `x0` capacity, `x1` array, `x2` count pointer, 8-byte return | With point (1,1), error 0, count 1, ID 2, identical to `CGGetDisplaysWithPoint` (`CGDirectDisplay.h`). | I, NM, R, P, H |
| 34 | `SLGetDisplaysWithRect` (`0x186e0df4c`) | `d0`–`d3` rect, `x0` capacity, `x1` array, `x2` count pointer, 8-byte return | Probe hit a CoreGraphics `CGS_REQUIRE_INIT` assertion; no value published. The REA eight-register shape agrees with the public counterpart's rect-by-value call. | I, NM, R, P, H |
| 35 | `SLGetEventTapList` (`0x1870a26e8`) | `w0` capacity, `x1` info array, `x2` count pointer, 8-byte return | Not probed: tap-list query needs a real tap to produce a non-trivial result. | I, NM, R |
| 36 | `SLGetLastMouseDelta` (`0x186e1054c`) | `x0`/`x1` int32 out-pointers, `void` | Returned (0,0), identical to `CGGetLastMouseDelta` (`CGDirectDisplay.h`). | I, NM, R, P, H |
| 37 | `SLGetOnlineDisplayList` (`0x186e0e0b0`) | `x0` capacity + `x1` array + `x2` count pointer, 8-byte return | With capacity 8 returned error 0, count 1, ID 2, identical to `CGGetOnlineDisplayList` (`CGDirectDisplay.h`). | I, NM, R, P, H |
| 38 | `SLInhibitLocalEvents` (`0x186f422e4`) | 1 × 32-bit `w0`, `void` | Not probed: changes global host event state. | I, NM, R |
| 39 | `SLOpenGLDisplayMaskToDisplayID` (`0x186e0e124`) | 1 × 8-byte mask `x0`, `void` return (low confidence) | With the main display's mask (2) returned ID **2**, identical to `CGOpenGLDisplayMaskToDisplayID` (`CGDirectDisplay.h`). | I, NM, R, P, H |
| 40 | `SLPSCreateStubApplicationWithConnection` (`0x186e465f8`) | `w0` int, `x1` 8-byte, `x2` int pointer, `x3` pointer-to-pointer; 8-byte return | Not probed: process-service SPI; no public counterpart and no safe argument values established. | I, NM, R |

## 3. INFO_NEEDED (not determined; no value guessed)

- Accepted `x0` values for `SLEventSourceCreate` and the readback meaning of
  `SLEventSourceGetSourceStateID` (sources tried: REA boundary, host call with
  the public private-state value, public `CGEventSource.h`).
- Results of the event-source state queries in rows 3, 4, 6, 14, 15 and the
  tap-enabled queries in rows 26–27 (sources tried: host dlsym calls with
  public counterpart shapes, each killed after 8 seconds without a result).
- Argument encoding of `SLEventSourceSetKeyboardType` (values 6 and 40 left
  the public getter at 40) and the mixed-width argument shape of row 17.
- Values of rows 1, 2, 8, 21–25, 28, 30, 31, 35, 38 and 40 (state-changing,
  callback-dependent or no safe public-pair shape).

## 4. REA limits

Every REA return model in §2 is a low-confidence Ghidra default; in rows 21–23
and 26–28 the model says `void` where a query/creation result is expected, and
in row 32 it says zero arguments while the host call with four arguments
worked. No pseudocode, translated disassembly or control-flow description is
published. No x86_64, kext or ACPI fact was attempted on this Apple Silicon
host.

---

Independent interoperability research. Not affiliated with or endorsed by Apple. macOS is a trademark of Apple Inc. Host: macOS 26.0 (25A354), Apple Silicon arm64. Method: symbol listing, REA native-API boundaries and public-API/dlsym host probes. License: CC BY-SA 4.0.
