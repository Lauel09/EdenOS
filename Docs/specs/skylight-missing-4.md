Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: `dyld_info -imports` of the host macOS 26.0 (25A354) AppKit, CoreGraphics,
HIToolbox and QuartzCore images; `nm -gU` export names and the shared-cache-extracted
SkyLight dylib (SHA-256 `bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`)
read with REA's Ghidra 12.2 backend; the installed `CGEvent.h`/`CGDirectDisplay.h`
SDK headers and `CoreGraphics.tbd`; host `dlsym` probe `re/probes/E0-tier4.c` (one
case per fresh process, compared with the public CoreGraphics counterpart where
one exists). Contains no Apple code, assembly, decompiler text or control-flow
description.

# Next 40 SkyLight symbols imported by host frameworks but absent from ravyn (s12 tier 4)

## 1. Selection and evidence

- [I] The post-tier-3 ranking `re/E0-rank3.txt` has **1092** names still
  missing; all 40 below are imported by CoreGraphics alone with one reference
  each, so they are the first 40 remaining names in (framework count, total
  references, name) order. Tier 3 ended at `SLEventSetTimestamp`; tier 4 starts
  at `SLDisplayUsesInvertedPolarity`. None of the 40 appears in
  `skylight-abi-audit.md`, `skylight-missing-1.md`, `skylight-missing-2.md`,
  `skylight-missing-3.md`, `skylight-slps-1.md` or
  `sls-statusbar-required-space.md`.
- [NM] Every name is exported by the host SkyLight dylib; the addresses below
  come from `nm -gU`, not from guesses. `_SLEventCreate` is ambiguous by name
  in Ghidra and was selected by its exact entry `0x186d1bfb8`.

Evidence key: **I** = import listing, **NM** = exported-symbol listing,
**R** = REA native-API boundary (register storage/size, low-confidence
default return model), **P** = host `dlsym` probe case (raw output
`re/E0-tier4.host.txt`), **H** = SDK header/tbd declaration. A Ghidra `void`
or zero-argument model is only a recovered default, never a claim about the
real signature; where a host probe observed a value, that observation is
published. Host is Apple Silicon, so no x86_64 or kext fact is asserted.

State-changing host calls were deliberately not made: event posting,
display-mode/palette changes and global event-state changes are recorded as
`INFO_NEEDED`, not guessed.

## 2. The 40 rows

| # | Symbol (NM address) | Boundary (R) | Host observation (P) / SDK counterpart (H) | Evidence |
|---:|---|---|---|---|
| 1 | `SLDisplayUsesInvertedPolarity` (`0x186e7753c`) | 0 arguments, `void` return (low confidence) | Called with no arguments: returned **0**. No SDK header declares this private name. | I, NM, R, P |
| 2 | `SLDisplayUsesOpenGLAcceleration` (`0x186da6dfc`) | 1 × 8-byte integer `x0` (low confidence) | With `x0`=0 returned **1**; with `x0`=`CGMainDisplayID()` returned **1**. The argument's meaning is `INFO_NEEDED`. | I, NM, R, P |
| 3 | `SLDisplayVisualBell` (`0x186e77700`) | 7 × 32-bit FP registers `s0`–`s6`, `void` return (low confidence) | Called with no arguments: returned **0** in `x0`; the seven-register model was not exercised. | I, NM, R, P |
| 4 | `SLDisplayWaitForBeamPositionOutsideLines` (`0x186e10588`) | 0 arguments, 8-byte return (low confidence) | Called with no arguments: returned **0**. | I, NM, R, P |
| 5 | `SLEnableEventStateCombining` (`0x186f4235c`) | 1 × 32-bit integer `w0`, 8-byte return (low confidence) | Not called: it changes global host event state. No SDK declaration. | I, NM, R |
| 6 | `SLEventCopyAuthenticationMessage` (`0x186d1eb70`) | 1 × 8-byte integer `x0`, 8-byte return (low confidence) | Not called: no public counterpart and no safe argument shape established. | I, NM, R |
| 7 | `SLEventCopyIOHIDEvent` (`0x186d1eaec`) | 1 × 8-byte integer `x0`, 8-byte return (low confidence) | Not called: no public counterpart; IOHID object ownership unknown. | I, NM, R |
| 8 | `SLEventCopyNextEvent` (`0x186d1ed9c`) | 1 × 32-bit unsigned `w0`, 8-byte return (low confidence) | Not called: no public counterpart. | I, NM, R |
| 9 | `SLEventCreate` (`0x186d1bfb8`) | 3 arguments: 16-byte value in `q0`, 8-byte FP `d1`, 8-byte `x0`; 8-byte return (low confidence) | Not called: a 16-byte aggregate first argument has no established public counterpart shape. | I, NM, R |
| 10 | `SLEventCreateCopy` (`0x186d1c748`) | 1 × 8-byte event `x0`, 8-byte return (low confidence) | With a private-source keyboard event returned a new event; `CGEventGetType` = 10 on both. Same observable effect as `CGEventCreateCopy` (`CGEvent.h`). | I, NM, R, P, H |
| 11 | `SLEventCreateData` (`0x186d291f0`) | 2 × 8-byte `x0`/`x1`, `void` return (low confidence) | With (`NULL`, keyboard event) returned 200 bytes, byte-identical to `CGEventCreateData` (`CGEvent.h`). The recovered `void` return is contradicted. | I, NM, R, P, H |
| 12 | `SLEventCreateFromData` (`0x186d1eec0`) | 2 × 8-byte `x0`/`x1`, `void` return (low confidence) | With (`NULL`, data from `CGEventCreateData`) returned an event whose type is 10, matching `CGEventCreateFromData` (`CGEvent.h`). | I, NM, R, P, H |
| 13 | `SLEventCreateKeyboardEvent` (`0x186d1c374`) | 3 arguments: `x0` source, `x1` key, `w2` down/up; 8-byte return (low confidence) | With (private source, virtual key 6, down) returned a keyboard event with keycode 6 and type 10. | I, NM, R, P |
| 14 | `SLEventCreateMouseEvent` (`0x186d1c21c`) | 5 arguments: `d0` x, `d1` y, `x0` source, `w1` type, `w2` button; 8-byte return (low confidence) | Called with that 5-argument shape: returned an event of type 5. The public `CGEventCreateMouseEvent` takes 4 arguments (`CGEvent.h`), so the extra argument is not the public one. | I, NM, R, P, H |
| 15 | `SLEventCreateNextEvent` (`0x186d1ed38`) | 0 arguments, 8-byte return (low confidence) | Not called: consumes host events. | I, NM, R |
| 16 | `SLEventCreateScrollWheelEvent` (`0x186d1c4c4`) | 4 arguments (`x0`, `w1`, `w2`, `x3`), 8-byte return (low confidence) | Not called: the public counterpart has 5 arguments (`CGEvent.h`), so the shape is unsettled. | I, NM, R, H |
| 17 | `SLEventCreateScrollWheelEvent2` (`0x186d1c714`) | 6 arguments (`x0`, `w1`, `w2`, `x3`, `w4`, `w5`), 8-byte return (low confidence) | Not called: no established public counterpart shape. | I, NM, R |
| 18 | `SLEventCreateSourceFromEvent` (`0x186d1c7cc`) | 1 × 8-byte event `x0`, 8-byte return (low confidence) | With one event argument returned a source object; `CGEventCreateSourceFromEvent` takes the same single argument (`CGEvent.h`). A two-argument call crashed, confirming the one-argument shape. | I, NM, R, P, H |
| 19 | `SLEventGetDoubleValueField` (`0x186d1d8b8`) | 2 × 8-byte `x0`/`x1`, 16-byte return (low confidence) | On a mouse event, field `kCGMouseEventPressure` returned 0.0, same as `CGEventGetDoubleValueField` (`CGEvent.h`). | I, NM, R, P, H |
| 20 | `SLEventGetFlags` (`0x186d1cb00`) | 1 × 8-byte event `x0`, 32-bit return (low confidence) | With shift flag set returned `0x20000`, identical to `CGEventGetFlags` (`CGEvent.h`). | I, NM, R, P, H |
| 21 | `SLEventGetIntegerValueField` (`0x186d1ce24`) | `x0` event + `w1` field, 8-byte return (low confidence) | Keycode field returned 6, identical to `CGEventGetIntegerValueField` (`CGEvent.h`). | I, NM, R, P, H |
| 22 | `SLEventGetLocation` (`0x186d1c9ac`) | 1 × 8-byte event `x0`, 16-byte return (low confidence) | Returned (11.5, 22.5) for a mouse event at that point, identical to `CGEventGetLocation` (`CGEvent.h`). | I, NM, R, P, H |
| 23 | `SLEventGetTimestamp` (`0x186d1c938`) | 1 × 8-byte event `x0`, 8-byte return (low confidence) | Returned 0 for a private-source keyboard event, identical to `CGEventGetTimestamp` (`CGEvent.h`). | I, NM, R, P, H |
| 24 | `SLEventGetType` (`0x186d1c8c4`) | 1 × 8-byte event `x0`, 32-bit return (low confidence) | Returned 10 for a keyboard event, identical to `CGEventGetType` (`CGEvent.h`). | I, NM, R, P, H |
| 25 | `SLEventGetTypeID` (`0x186d315a8`) | 0 arguments, 8-byte return (low confidence) | Returned **76**, identical to `CGEventGetTypeID` (`CGEvent.h`). | I, NM, R, P, H |
| 26 | `SLEventGetUnflippedLocation` (`0x186d1ca04`) | 1 × 8-byte event `x0`, 16-byte return (low confidence) | Returned (11.5, 1057.5), identical to `CGEventGetUnflippedLocation` (`CGEvent.h`). | I, NM, R, P, H |
| 27 | `SLEventGetUnflippedWindowLocation` (`0x186d1cda8`) | 1 × 8-byte event `x0`, 16-byte return (low confidence) | Not called: no public counterpart of that name in `CGEvent.h`. | I, NM, R, H |
| 28 | `SLEventGetWindowLocation` (`0x186d1cd50`) | 1 × 8-byte event `x0`, 16-byte return (low confidence) | Not called: no public counterpart of that name in `CGEvent.h`. | I, NM, R, H |
| 29 | `SLEventKeyboardGetUnicodeString` (`0x186d1cb74`) | `x0` event, `x1` length, `x2` length out-pointer, `x3` UTF-16 out-pointer; `void` return | With a keyboard event and an 8-character buffer returned count 1 and first code unit 122, identical to `CGEventKeyboardGetUnicodeString` (`CGEvent.h`). | I, NM, R, P, H |
| 30 | `SLEventKeyboardSetUnicodeString` (`0x186d1cbe4`) | `x0` event, `x1` length, `x2` UTF-16 pointer; `void` return | Setting one code unit 'A' made the public getter return 1 and 65. Same observable effect as `CGEventKeyboardSetUnicodeString` (`CGEvent.h`). | I, NM, R, P, H |
| 31 | `SLEventPost` (`0x1870a2468`) | 2 × 8-byte `x0`/`x1`, `void` return | Not called: it would post to the host event stream. | I, NM, R |
| 32 | `SLEventPostEventToPSN` (`0x186e48bfc`) | 2 × 8-byte `x0`/`x1`, `void` return | Not called: host event stream. | I, NM, R |
| 33 | `SLEventPostToPSN` (`0x1870a259c`) | 2 × 8-byte `x0`/`x1`, `void` return | Not called: host event stream. | I, NM, R |
| 34 | `SLEventPostToPid` (`0x1870a2690`) | 1 × 32-bit `w0`, `void` return | Not called: host event stream. | I, NM, R |
| 35 | `SLEventSetDoubleValueField` (`0x186d1e644`) | 1 × 8-byte `x0`, `void` return (low confidence) | Not probed: the recovered boundary has only one argument while the public setter takes three (`CGEvent.h`); shape unsettled. | I, NM, R, H |
| 36 | `SLEventSetFlags` (`0x186d1cb48`) | `x0` event + `w1` flags, `void` return | Setting control flag (`0x40000`) on a private event made the public getter report `0x40000`. Same observable effect as `CGEventSetFlags` (`CGEvent.h`). | I, NM, R, P, H |
| 37 | `SLEventSetIntegerValueField` (`0x186d1dbf0`) | 1 × 8-byte `x0`, `void` return (low confidence) | Not probed with the recovered one-argument shape. | I, NM, R |
| 38 | `SLEventSetLocation` (`0x186d1ca54`) | `d0` x, `d1` y, `x0` event; `void` return | Not called: no clean three-argument public-pair shape was established. | I, NM, R |
| 39 | `SLEventSetSource` (`0x186d1c85c`) | 2 × 8-byte `x0`/`x1`, `void` return | Not called: source ownership after assignment unknown. | I, NM, R |
| 40 | `SLEventSetTimestamp` (`0x186d1c980`) | 2 × 8-byte `x0`/`x1`, `void` return | Not called: no public counterpart with the same two-argument shape. | I, NM, R |

## 3. INFO_NEEDED (not determined; no value guessed)

- Meaning of the argument to `SLDisplayUsesOpenGLAcceleration` (both 0 and the
  main display ID gave 1) and of the seven FP registers in
  `SLDisplayVisualBell` (sources tried: REA boundary, host calls with the
  recovered shapes, SDK display headers).
- Signatures and returns of `SLEnableEventStateCombining`,
  `SLEventCopyAuthenticationMessage`, `SLEventCopyIOHIDEvent`,
  `SLEventCopyNextEvent`, `SLEventCreate`, `SLEventCreateNextEvent`,
  `SLEventCreateScrollWheelEvent`, `SLEventCreateScrollWheelEvent2`, the four
  `SLEventPost*` entries, `SLEventSetDoubleValueField`,
  `SLEventSetIntegerValueField`, `SLEventSetLocation`, `SLEventSetSource` and
  `SLEventSetTimestamp` (sources tried: REA low-confidence boundaries and the
  public `CGEvent.h` counterparts; safe host calls were not available).
- Window-location variants in rows 27–28 (sources tried: `CGEvent.h` does not
  declare those names; no host call was made).

## 4. REA limits

Every REA return model in §2 is a low-confidence Ghidra default. In rows 11
and 12 the model says `void` while the host probe observed a returned object,
and in row 18 the one-argument boundary was confirmed by a crashed two-argument
call. No pseudocode, translated disassembly or control-flow description is
published. No x86_64, kext or ACPI fact was attempted on this Apple Silicon
host.

---

Independent interoperability research. Not affiliated with or endorsed by Apple. macOS is a trademark of Apple Inc. Host: macOS 26.0 (25A354), Apple Silicon arm64. Method: symbol listing, REA native-API boundaries and public-API/dlsym host probes. License: CC BY-SA 4.0.
