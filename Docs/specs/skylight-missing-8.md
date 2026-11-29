Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: `dyld_info -imports` of the host macOS 26.0 (25A354) AppKit, CoreGraphics,
HIToolbox and QuartzCore images; `nm -gU` export names and the shared-cache-extracted
SkyLight dylib (SHA-256 `bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`)
read with REA's Ghidra 12.2 backend; host `dlsym` probe `re/probes/E0-tier8.c`
(two read-only display getters). Contains no Apple code, assembly, decompiler
text or control-flow description.

# Next 40 SkyLight symbols imported by host frameworks but absent from ravyn (s12 tier 8)

## 1. Selection and evidence

- [I] `re/E0-rank8.txt` re-ranked the imports after excluding tiers 1–7;
  these 40 are the next block, all imported by CoreGraphics alone with one
  reference each. Tier 7 ended at `SLSDisplayChangedSeed`; tier 8 starts at
  `SLSGetConnectionIDForPSN`.
- [NM] All 40 are exported by the host SkyLight dylib at the addresses below.
- Evidence key: **I** import listing, **NM** export listing,
  **R** REA native-API boundary (low-confidence default return model),
  **P** host `dlsym` probe (raw `re/E0-tier8.host.txt`). Only two read-only
  getters were called; all other rows are boundary facts with values
  `INFO_NEEDED`, not guesses. Host is Apple Silicon; no x86_64 or kext fact
  is asserted.

## 2. The 40 rows

| # | Symbol (NM address) | Recovered shape (R) | Host observation (P) / note |
|---:|---|---|---|
| 1 | `SLSGetConnectionIDForPSN` (`0x186fbd560`) | 3 args incl. 2 out-pointers; `mach_msg_return_t` | Not called: needs a process serial number. |
| 2 | `SLSGetConnectionPSN` (`0x186fbd73c`) | `w0` + out-pointer, 32-bit | Not called. |
| 3 | `SLSGetCursorData` (`0x186da1888`) | 9 args incl. out-pointer and stack arg, `void` | Not called: buffer ownership unsettled. |
| 4 | `SLSGetCursorDataSize` (`0x186da1600`) | 2 args, `void` | Not called: 2-arg model untrusted. |
| 5 | `SLSGetCursorScale` (`0x186da22dc`) | `x0` + `uint32 *`, `mach_msg_return_t` | Not called. |
| 6 | `SLSGetDisplayAddress` (`0x186ddc5f4`) | display + out-pointer, 8-byte | Not called. |
| 7 | `SLSGetDisplayAliasList` (`0x186de1c58`) | 4 args incl. 2 out-pointers, 8-byte | Not called. |
| 8 | `SLSGetDisplayBaseAddress` (`0x186ddb450`) | display + out-pointer, 8-byte | Not called. |
| 9 | `SLSGetDisplayForUUID` (`0x186de28e8`) | 1 arg, `void` | Not called: UUID object shape unsettled. |
| 10 | `SLSGetDisplayHardwareBounds` (`0x186ddbf54`) | `w0` + out-pointer, 8-byte | Not called. |
| 11 | `SLSGetDisplayLink` (`0x18709b1d0`) | 4 args incl. C++ aggregate pointers, 8-byte | Not called: needs a display-link object. |
| 12 | `SLSGetDisplayMaximumHDRValue` (`0x186de0524`) | 1 × 32-bit display ID, 32-bit return | With main display ID (2) returned **0**. |
| 13 | `SLSGetDisplayModeDescription` (`0x186de14f0`) | 0 args recovered, `void` | Not probed: default shape untrusted. |
| 14 | `SLSGetDisplayModeDescriptionOfLength` (`0x186ddc774`) | 4 args incl. void pointer + `w3`, 32-bit | Not called. |
| 15 | `SLSGetDisplayModeDescriptionsOfLength` (`0x186ddc97c`) | 4 args, `void` | Not called. |
| 16 | `SLSGetDisplayOpenGLDisplayAliasMask` (`0x186de1878`) | 1 × 32-bit display ID, 32-bit return | With main display ID (2) returned **0x2**. |
| 17 | `SLSGetDisplayPixelEncodingOfLength` (`0x186ddc244`) | `x0` length, `x1` char pointer, `x2` size, `void` | Not called. |
| 18 | `SLSGetDisplayPixelFormat` (`0x186ddc4c8`) | 2 args, `void` | Not called. |
| 19 | `SLSGetDisplayReconfigureTimeWhenWindowsLastMoved` (`0x18708e87c`) | 0 args recovered, `void` | Not probed. |
| 20 | `SLSGetDisplayTransfer` (`0x186dc0fac`) | display + 2 out-pointers, `void` | Not called. |
| 21 | `SLSGetDisplayTransferByFormula` (`0x186ddf20c`) | 10 args incl. two stack out-pointers, `mach_msg_return_t` | Not called. |
| 22 | `SLSGetDisplayTransferByTable` (`0x186dc0b6c`) | 6 args incl. 3 void pointers + count, 8-byte | Not called. |
| 23 | `SLSGetDisplaysWithPoint` (`0x186dda8f4`) | 4 args (pointer, `w1`, 2 count pointers), 8-byte | Not called: differs from the tier-5 `SLGetDisplaysWithPoint` entry. |
| 24 | `SLSGetDisplaysWithRect` (`0x186ddab34`) | 4 args, 8-byte | Not called: differs from the tier-5 entry. |
| 25 | `SLSGetDisplaysWithUUID` (`0x186de2630`) | 4 args, `void` | Not called. |
| 26 | `SLSGetDockRectWithReason` (`0x186fb8530`) | 3 args incl. out-pointer, `void` | Not called. |
| 27 | `SLSGetDragRegionLegacy` (`0x18708ce98`) | 1 arg, `void` | Not called. |
| 28 | `SLSGetEligiblePerAppDisplayList` (`0x186ddb1f0`) | 3 args incl. 2 out-pointers, 8-byte | Not called. |
| 29 | `SLSGetEventPort` (`0x186f6af78`) | 2 args incl. out-pointer, 8-byte | Not called. |
| 30 | `SLSGetEventTapList` (`0x1870a28d0`) | capacity + info array + count, `void` | Not called: differs from the tier-5 `SLGetEventTapList`. |
| 31 | `SLSGetGestureEventSubmask` (`0x186da4080`) | 2 args incl. out-pointer, 8-byte | Not called. |
| 32 | `SLSGetGlobalCursorData` (`0x186da1cec`) | 9 args, `void` | Not called. |
| 33 | `SLSGetGlobalCursorDataSize` (`0x186da183c`) | 2 args, `void` | Not called. |
| 34 | `SLSGetHotButton` (`0x1870724a8`) | 8 args incl. 4 out-pointers, `void` | Not called. |
| 35 | `SLSGetHotKey` (`0x187070804`) | 5 args incl. 3 out-pointers, 32-bit | Not called. |
| 36 | `SLSGetHotKeyRepresentation` (`0x1870725e4`) | 4 args, `mach_msg_return_t` | Not called. |
| 37 | `SLSGetHotKeyType` (`0x1870722d0`) | 3 args, 32-bit | Not called. |
| 38 | `SLSGetHotModifier` (`0x18707334c`) | 5 args incl. 3 out-pointers, `void` | Not called. |
| 39 | `SLSGetInkingState` (`0x186f467dc`) | 3 args, 32-bit | Not called. |
| 40 | `SLSGetKeys` (`0x186caf538`) | 1 × out-pointer, `void` | Not called. |

## 3. INFO_NEEDED

- Meaning and units of the two observed values (rows 12 and 16), and whether
  the `SLSGet*` entries in rows 23, 24 and 30 are aliases of the tier-5
  `SLGet*` entries with the same last name: addresses differ and no host
  comparison was made (sources tried: REA boundaries, `nm` addresses, two
  read-only calls). No identity or success code is asserted.
- All remaining rows: argument meanings, buffer ownership and return values
  (sources tried: REA boundaries only). Default `void`/zero-argument models
  in rows 4, 9, 13, 15, 18, 19, 23–27, 30 and 32–40 are not trusted as facts.

## 4. REA limits

No pseudocode, translated disassembly or control-flow description is
published. Only two read-only host calls were made. No x86_64, kext or ACPI
fact was attempted on this Apple Silicon host.

---

Independent interoperability research. Not affiliated with or endorsed by Apple. macOS is a trademark of Apple Inc. Host: macOS 26.0 (25A354), Apple Silicon arm64. Method: symbol listing, REA native-API boundaries and two read-only dlsym probes. License: CC BY-SA 4.0.
