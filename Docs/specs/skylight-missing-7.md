Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: `dyld_info -imports` of the host macOS 26.0 (25A354) AppKit, CoreGraphics,
HIToolbox and QuartzCore images; `nm -gU` export names and the shared-cache-extracted
SkyLight dylib (SHA-256 `bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`)
read with REA's Ghidra 12.2 backend; host `dlsym` probe `re/probes/E0-tier7.c`
(one case per fresh process). Contains no Apple code, assembly, decompiler
text or control-flow description.

# Next 40 SkyLight symbols imported by host frameworks but absent from ravyn (s12 tier 7)

## 1. Selection and evidence

- [I] `re/E0-rank7.txt` re-ranked the imports after excluding tiers 1–6;
  these 40 are the next block, all imported by CoreGraphics alone with one
  reference each. Tier 6 ended at `SLSConfigureDisplayMode`; tier 7 starts at
  `SLSCreateMetalSheetWindowAnimationWithParent`.
- [NM] All 40 are exported by the host SkyLight dylib at the addresses below.
  `SLSDefaultConnection` is exported as `__SLSDefaultConnection` and was
  selected in REA by exact address `0x186f68394`.
- Evidence key: **I** import listing, **NM** export listing,
  **R** REA native-API boundary (low-confidence default return model),
  **P** host `dlsym` probe (raw `re/E0-tier7.host.txt`). Only read-only getters
  were called; state-changing entries and two getters that trapped are
  recorded as `INFO_NEEDED`. Host is Apple Silicon; no x86_64 or kext fact is
  asserted.

## 2. The 40 rows

| # | Symbol (NM address) | Boundary (R) | Host observation (P) / note | Evidence |
|---:|---|---|---|---|
| 1 | `SLSCreateMetalSheetWindowAnimationWithParent` (`0x186ca25e4`) | 0 args recovered, 8-byte return | Not called: animation/state object. | I, NM, R |
| 2 | `SLSCreateMetalSheetWindowAnimationWithParentAndShift` (`0x186ca25ec`) | 0 args recovered, 8-byte return | Not called: animation/state object. | I, NM, R |
| 3 | `SLSCreateRegisteredCursorImage` (`0x186da1e68`) | 3 × 8-byte, 8-byte return | Not called: cursor registration changes host state. | I, NM, R |
| 4 | `SLSCreateSession` (`0x186ecba84`) | `x0` + `int *x1`, 32-bit return | Not called: creates a WindowServer session. | I, NM, R |
| 5 | `SLSCreateSessionWithDataAndOptions` (`0x186ecbb0c`) | 8 arguments, 32-bit return | Not called. | I, NM, R |
| 6 | `SLSCreateSessionWithDataAndVisibility` (`0x186ecbc24`) | 8 arguments, 32-bit return | Not called. | I, NM, R |
| 7 | `SLSCreateShadowCacheDebugInfo` (`0x186c96088`) | 0 args, 8-byte return | Not called: debug object. | I, NM, R |
| 8 | `SLSCreateShadowGroup` (`0x186f580a0`) | 0 args, 8-byte return | Not called: creates a shadow group. | I, NM, R |
| 9 | `SLSCreateSheetWindowAnimation` (`0x186ca25d0`) | 0 args, 8-byte return | Not called. | I, NM, R |
| 10 | `SLSCreateSheetWindowAnimationWithParent` (`0x186ca25d8`) | 0 args, 8-byte return | Not called. | I, NM, R |
| 11 | `SLSCreateWindowDebugInfo` (`0x186c95e38`) | `w0`/`w1` 32-bit, 8-byte return | Not called. | I, NM, R |
| 12 | `SLSCurrentCursorSeed` (`0x186da0770`) | 0 args, 32-bit return | Returned **9302**. | I, NM, R, P |
| 13 | `SLSCurrentEventFlags` (`0x186e5a360`) | 0 args, 32-bit return | Returned **0x100**. | I, NM, R, P |
| 14 | `SLSCurrentEventMask` (`0x186e5a304`) | 2 × 8-byte, `void` return | Not called: the two-argument default model is untrusted. | I, NM, R |
| 15 | `SLSCurrentEventTimestamp` (`0x186caf7a8`) | 0 args, 8-byte return | Returned **15115988514250** (host clock dependent). | I, NM, R, P |
| 16 | `SLSCurrentInputPointerPosition` (`0x186caf320`) | 0 args, double return | Returned **1146.414062** (host state dependent). | I, NM, R, P |
| 17 | `SLSCurrentKeyboardEventSeed` (`0x186caf65c`) | 0 args, 32-bit return | Returned **4689**. | I, NM, R, P |
| 18 | `SLSCurrentRealTime` (`0x186cb3bfc`) | 0 args, 16-byte return | Not called: 16-byte aggregate return shape not exercised. | I, NM, R |
| 19 | `SLSCursorNameForSystemCursor` (`0x186da073c`) | 1 × 32-bit `w0`, 8-byte return | With `w0` 0–7 returned `com.apple.coregraphics.Arrow`, `IBeam`, `IBeamXOR`, `Alias`, `Copy`, `Move`, `ArrowCtx`, `Wait`. | I, NM, R, P |
| 20 | `SLSCycleWindows` (`0x18708e4e8`) | `x0` + `w1`/`w2`, `void` | Not called: changes window order. | I, NM, R |
| 21 | `SLSDeactivateCurrContext` (`0x186cb44b4`) | 0 args, `void` | Not called: changes context state. | I, NM, R |
| 22 | `SLSDefaultConnection` (`0x186f68394`) | 0 args, 32-bit return | Not called: `dlsym` for the exported name did not resolve in this host process. | I, NM, R, P |
| 23 | `SLSDeferWindowMoveEvents` (`0x18708e7c4`) | `x0` + 8-bit `w1`, `void` | Not called: changes event delivery. | I, NM, R |
| 24 | `SLSDeferredUpdates` (`0x186da8594`) | 0 args, 8-byte return | Returned **0**. | I, NM, R, P |
| 25 | `SLSDetectDisplays` (`0x186de2fe0`) | 0 args, `void` | Not called: triggers display detection. | I, NM, R |
| 26 | `SLSDeviceCopyColorSpace` (`0x18709fc34`) | 1 × 8-byte, `void` | Not called: needs a device object. | I, NM, R |
| 27 | `SLSDeviceCreate` (`0x18709fa50`) | 5 arguments, 8-byte return | Not called: creates an input device. | I, NM, R |
| 28 | `SLSDeviceDestroy` (`0x18709fb50`) | 1 × mach-port-name pointer, `void` | Not called: destroys a device. | I, NM, R |
| 29 | `SLSDeviceFinish` (`0x1870a0868`) | 1 × 8-byte, `void` | Not called. | I, NM, R |
| 30 | `SLSDeviceGetGeometry` (`0x18709fc78`) | `x0` + `long *x1`, 8-byte return | Not called: needs a device object. | I, NM, R |
| 31 | `SLSDeviceGetProfile` (`0x18709fbe8`) | `x0` + out-pointer, 8-byte return | Not called. | I, NM, R |
| 32 | `SLSDeviceGetResolution` (`0x18709fc3c`) | `x0` + out-pointer, 8-byte return | Not called. | I, NM, R |
| 33 | `SLSDeviceInvalidate` (`0x1870a0684`) | 3 × 8-byte, `void` | Not called. | I, NM, R |
| 34 | `SLSDeviceLock` (`0x18709fcd8`) | 7 arguments incl. 16-byte `q0` and double `d1`, 8-byte return | Not called: takes a device lock. | I, NM, R |
| 35 | `SLSDeviceScroll` (`0x1870a02fc`) | 2 out-pointers + `w2`/`w3`, `void` | Not called: scrolls a device. | I, NM, R |
| 36 | `SLSDeviceSynchronize` (`0x1870a06ec`) | 2 × 8-byte, `void` | Not called. | I, NM, R |
| 37 | `SLSDeviceUnlock` (`0x1870a05a8`) | 3 × 8-byte, `void` | Not called. | I, NM, R |
| 38 | `SLSDisableDisableUpdate` (`0x186f6b764`) | 0 args, 8-byte return | Not called: changes update state. | I, NM, R |
| 39 | `SLSDisableUpdateToken` (`0x186e0904c`) | 0 args, 8-byte return | Probe hit a CoreGraphics `CGSConnectionByID` assertion; no value published. | I, NM, R, P |
| 40 | `SLSDisplayChangedSeed` (`0x186dd8884`) | 0 args, 32-bit return | Returned **11**. | I, NM, R, P |

## 3. INFO_NEEDED (not determined; no value guessed)

- Units and stability of the getter values in rows 12, 13, 15, 16, 17, 24
  and 40 (sources tried: REA boundaries and one host observation each; no
  SDK header declares these private names).
- Semantic names of the system-cursor selector values 0–7 (sources tried:
  REA width and host string observation; the strings are Apple-authored
  identifiers, not an enum declaration).
- All state-changing rows and the two getters that did not complete (rows 22
  and 39); only the low-confidence REA boundaries are published.
- Zero-argument models in rows 1, 2, 7, 9, 10, 12–18, 21, 22, 24, 25, 38–40
  are recovered defaults, not proof of the real call shape.

## 4. REA limits

No pseudocode, translated disassembly or control-flow description is
published. No state-changing call was attempted on the host. No x86_64, kext
or ACPI fact was attempted on this Apple Silicon host.

---

Independent interoperability research. Not affiliated with or endorsed by Apple. macOS is a trademark of Apple Inc. Host: macOS 26.0 (25A354), Apple Silicon arm64. Method: symbol listing, REA native-API boundaries and read-only public/dlsym host probes. License: CC BY-SA 4.0.
