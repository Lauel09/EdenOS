Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: `dyld_info -imports` of the host macOS 26.0 (25A354) AppKit, CoreGraphics,
HIToolbox and QuartzCore images; `nm -gU` export names and the shared-cache-extracted
SkyLight dylib (SHA-256 `bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`)
read with REA's Ghidra 12.2 backend. Contains no Apple code, assembly,
decompiler text or control-flow description.

# Next 40 SkyLight symbols imported by host frameworks but absent from ravyn (s12 tier 6)

## 1. Selection and limits

- [I] `re/E0-rank6.txt` re-ranked the imports after excluding every name
  already specified in tiers 1–5; these 40 are the next block, all imported
  by CoreGraphics alone with one reference each. Tier 5 ended at
  `SLPSCreateStubApplicationWithConnection`; tier 6 starts at
  `SLSActuateDeviceWithPattern`.
- [NM] All 40 are exported by the host SkyLight dylib at the addresses below.
- Evidence key: **I** import listing, **NM** exported-symbol listing,
  **R** REA native-API boundary (register storage/size; all return models are
  low-confidence Ghidra defaults). **No host calls were made**: every entry in
  this block changes WindowServer state (window regions, surfaces, display
  configuration, event masks or capture) or needs a live connection object
  that cannot be safely constructed from a probe process. Values, success
  codes and argument meanings are therefore `INFO_NEEDED`, not guessed.
  Host is Apple Silicon; no x86_64 or kext fact is asserted.

## 2. Boundaries (REA, raw `re/E0-tier6.rea.txt`)

| # | Symbol (NM address) | Recovered argument shape (R) | Recovered return model (R) |
|---:|---|---|---|
| 1 | `SLSActuateDeviceWithPattern` (`0x186caeda0`) | 4 × 8-byte `x0`–`x3` | `void` |
| 2 | `SLSAddActivationRegion` (`0x18708d3c0`) | 3 × 8-byte `x0`–`x2` | `void` |
| 3 | `SLSAddButtonRegionInWindow` (`0x18708ef90`) | 3 × 8-byte | `void` |
| 4 | `SLSAddDragRegion` (`0x18708d22c`) | 3 × 8-byte | `void` |
| 5 | `SLSAddDragRegionInWindow` (`0x18708efa0`) | 3 × 8-byte | `void` |
| 6 | `SLSAddStructuralRegion` (`0x186f4ecfc`) | 4 × 8-byte | `void` |
| 7 | `SLSAddSurface` (`0x186f517b8`) | 2 × 8-byte `x0`/`x1` + 32-bit out-pointer `x2` | `mach_msg_return_t` (32-bit) |
| 8 | `SLSAddTrackingArea` (`0x186f50168`) | `w0` 32-bit, `x1`–`x3` 8-byte, `w4` 8-bit, `x5` 8-byte | 8 bytes |
| 9 | `SLSAddTrackingAreas` (`0x186f503ac`) | `w0`, `x1`, `x2`, `x3` pointer, `x4`, `x5`, `w6` 32-bit | 8 bytes |
| 10 | `SLSAddTrackingRect` (`0x186f50b34`) | 5 × 8-byte | 8 bytes |
| 11 | `SLSAddTrackingRegion` (`0x186f4f11c`) | 4 × 8-byte | `void` |
| 12 | `SLSAddWindowFilter` (`0x186f57f14`) | 3 × 8-byte + `w3` 32-bit | `void` |
| 13 | `SLSAddWindowToWindowMovementGroup` (`0x18708d4c8`) | 3 × 8-byte | 8 bytes |
| 14 | `SLSAddWindowToWindowOrderingGroup` (`0x18708dd84`) | 3 × 8-byte + `w3` 32-bit | 8 bytes |
| 15 | `SLSAddWindowsToSpaces` (`0x186f10e08`) | 3 × 8-byte | `void` |
| 16 | `SLSAdjustSystemStatusBarWindows` (`0x186fbddfc`) | none recovered | `void` |
| 17 | `SLSBeginDisplayConfiguration` (`0x186ddd2d4`) | 1 × pointer `x0` | 8 bytes |
| 18 | `SLSBindSurface` (`0x186f5214c`) | 2 × 16-byte aggregates `q0`/`q1`, `d2`/`d3` doubles, `x0`–`x5` | 8 bytes |
| 19 | `SLSBlockWindowOrdering` (`0x186e5a384`) | `x0` 8-byte + `w1` 32-bit | `void` |
| 20 | `SLSBringAirDisplayOffline` (`0x186de3618`) | none recovered | `mach_msg_return_t` |
| 21 | `SLSBringAirDisplayOnline` (`0x186de3344`) | 1 × 8-byte | 32 bits |
| 22 | `SLSCancelDisplayConfiguration` (`0x186dddecc`) | 1 × 64-bit pointer `x0` | 8 bytes |
| 23 | `SLSCaptureDisplay` (`0x186ddecf4`) | 2 × 8-byte + `w2` 32-bit | `void` |
| 24 | `SLSCaptureWindowsContentsToRect` (`0x186dfdab0`) | none recovered | `void` |
| 25 | `SLSCaptureWindowsContentsToRectWithOptions` (`0x186dfdabc`) | `d0`–`d3` doubles, `x0`/`x1` 8-byte, `w2` 32-bit, `x3` 8-byte, `x4` pointer | 8 bytes |
| 26 | `SLSClearActivationRegion` (`0x18708d3b0`) | 2 × 8-byte | `void` |
| 27 | `SLSClearButtonRegionInWindow` (`0x18708ef80`) | 2 × 8-byte | `void` |
| 28 | `SLSClearDragRegion` (`0x18708d180`) | 2 × 8-byte | `void` |
| 29 | `SLSClearWindowListTags` (`0x186f4d4b0`) | `x0`, `x1` 32-bit out-pointer, `w2`, `x3`, `x4` | 32-bit `int` |
| 30 | `SLSClearWindowMovementGroup` (`0x18708d3d0`) | 2 × 8-byte | `void` |
| 31 | `SLSClearWindowOrderingGroup` (`0x18708dc78`) | 2 × 8-byte | 8 bytes |
| 32 | `SLSCoalesceEventsInMask` (`0x186da3a48`) | `x0` 8-byte + `w1` 32-bit | `void` |
| 33 | `SLSCompleteDisplayConfiguration` (`0x186dddf30`) | 1 × 8-byte | `void` |
| 34 | `SLSCompleteDisplayConfigurationWithOption` (`0x186dddf8c`) | none recovered | 32-bit `int` |
| 35 | `SLSCompleteWindowRightsGrant` (`0x186fd44c4`) | `x0`/`x1` 8-byte + `w2`/`w3` 32-bit | 32-bit `int` |
| 36 | `SLSConfigureDisplayEnabled` (`0x186ddd61c`) | `x0` `CGSConfigData *`, `w1` 32-bit, `w2` 32-bit | `void` |
| 37 | `SLSConfigureDisplayFadeEffect` (`0x186dddab8`) | `s0`–`s4` 32-bit FP, `x0` `CGSConfigData *` | 8 bytes |
| 38 | `SLSConfigureDisplayMirrorOfDisplay` (`0x186ddd7c8`) | `x0` `CGSConfigData *`, `w1`/`w2` 32-bit | `void` |
| 39 | `SLSConfigureDisplayMirrored` (`0x186ddd754`) | 3 × 8-byte | `void` |
| 40 | `SLSConfigureDisplayMode` (`0x186ddd984`) | `x0` `CGSConfigData *`, `w1`/`w2` 32-bit | `void` |

`CGSConfigData` is named in the recovered boundary; the installed SDK headers
and `.tbd` files do not declare it, so no layout is claimed for it.

## 3. INFO_NEEDED (not determined; no value guessed)

- Argument meanings, accepted values and success/error returns for all 40
  rows (sources tried: REA boundaries only, plus the import and export
  listings). In particular the four `mach_msg_return_t`/`int` models (rows
  7, 20, 29, 34, 35) are low-confidence Ghidra defaults, not observed
  success codes.
- The zero-argument models in rows 16, 20, 24 and 34 are not trusted: they
  may reflect Ghidra's default signature rather than the real call shape.
- Whether `SLSConfigureDisplayMode` (row 40) is the same entry as the
  `SLConfigureDisplayMode` specified in `skylight-missing-1.md` row 24; they
  have different addresses and no host call was made to compare them.

## 4. REA limits

No pseudocode, translated disassembly or control-flow description is
published. No state-changing call was attempted on the host. No x86_64, kext
or ACPI fact was attempted on this Apple Silicon host.

---

Independent interoperability research. Not affiliated with or endorsed by Apple. macOS is a trademark of Apple Inc. Host: macOS 26.0 (25A354), Apple Silicon arm64. Method: symbol listing and REA native-API boundaries. License: CC BY-SA 4.0.
