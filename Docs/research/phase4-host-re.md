<!-- SPDX-License-Identifier: MPL-2.0 -->
# Phase 4 Host Black-Box Interoperability & Binary-Layout Specification (`arm64` macOS 26.0)

**Clean-Room Provenance**: Interoperability facts only (Indian Copyright Act 1957 s52(1)(ab) and `AGENTS.md`). All layouts, offsets, endianness rules, Mach port reference counts, and runtime call sequences in this specification were obtained exclusively via black-box C/Objective-C API behavioral probes executed in `/tmp/re-probe` on this `arm64` macOS host (`dlsym`, `CGEvent*`, `IOSurface*`, `QuartzCore` `CAContext`, Objective-C runtime introspection, `mach_port_*`, and DYLD/Mach IPC harnesses), cross-checked against public macOS SDK headers/ `.tbd` stubs and existing un-sandboxed host probe traces in `tools/tests/`. **Zero Apple binaries were disassembled or decompiled; zero Apple code is reproduced.**

- **Host Baseline**: `macOS 26.0` (Build `25A354`), `arm64`, `mach_timebase_info` `numer = 125, denom = 3` (`24 MHz` ticks -> nanoseconds), CommandLineTools SDK `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk`.
- **Primary Sources**:
  - `host probe: /tmp/re-probe` (`probe1_events`, `probe1b_events`, `probe1d_final`, `introspect_ca`, `probe3_mock_cars`, `probe_xproc_mach`; cleaned up post-run)
  - `host probe: tools/tests/skylight-probe2/host-trace.txt` & `host-hello.log` (un-sandboxed `NSWindow` -> `SkyLight` / `CARenderServer` MIG trace on `25A354`)
  - `host probe: tools/tests/W8-iosurface.c` & `spec: Docs/compat/W8.md` (un-sandboxed cross-process `IOSurfaceRoot` baseline on `25A354`)
  - `SDK: CoreGraphics/CGEventTypes.h`, `SDK: CoreGraphics/CGEvent.h`, `SDK: IOSurface/IOSurfaceRef.h`, `SDK: SkyLight.tbd`, `SDK: QuartzCore.tbd`
  - `spec: Docs/specs/macos-compat-audit.md` (Wave 3), `spec: Docs/specs/skylight-mig.md`, `spec: Docs/specs/skylight-abi-audit.md`, `spec: Docs/specs/phase4-display-cutover.md`
- **Execution Environment Note**: Under the Seatbelt command-runner profile, direct `bootstrap_look_up("com.apple.CARenderServer")` returns `kr = 1100` (`BOOTSTRAP_NOT_PRIVILEGED`) and `IOServiceOpen("IOSurfaceRoot")` returns `0xe00002e2` (`kIOReturnNotPermitted`). In-process `CGEvent`/`SkyLight` event synthesis, XNU Mach IPC `MACH_NOTIFY_NO_SENDERS` reference counting across `fork()`ed tasks, and real `QuartzCore` `+[CAContext remoteContextWithOptions:@{ kCAContextPortNumber: ... }]` client-to-server Mach MIG conversations ran live in `/tmp/re-probe`; live `IOSurfaceRoot` kernel behavior and `NSWindow` -> `WindowServer` traffic were cross-verified against the un-sandboxed `25A354` host captures in `Docs/compat/W8.md` and `tools/tests/skylight-probe2/host-trace.txt`. Any fact not directly observed is explicitly tagged `INFO_NEEDED`.

---

## 1. SkyLight 248-Byte (`0xf8`) Event Record & `CGEventCreateData` Binary Layout

### 1.1 Architectural Distinction: `SLSEventRecord` (`0xf8` Fixed Struct) vs `CGEventCreateData` (Variable TLV Stream)

Live differential probing resolved a critical distinction that previously left internal offsets marked `INFO_NEEDED`:

1. **`SLSEventRecord` (In-Memory / SkyLight 248-Byte Record)**:
   - Fixed **`248`-byte (`0xf8`) Little-Endian** C struct embedded inside `CGEventRef` / `SLEventRef`.
   - Accessed directly via `SLEventRecordPointer(CGEventRef)` (returns pointer to internal `248`-byte buffer), copied out via `SLEventGetEventRecord(CGEventRef, void *outBuf, size_t len)` (`rc = 0`), reconstructed via `SLEventCreateWithEventRecord(const void *buf, size_t len)`, initialized via `SLSClearEvent(void *buf)`, and dequeued from WindowServer via `SLSGetNextEventRecord(CGSConnectionID cid, void *outBuf)`.
   - `SLSEventRecordLength()` returns **`248` (`0xf8`)**. Passing a `512`-byte `0xAA`-filled sentinel buffer to `SLSClearEvent` touches **exact bytes `0x00..0xf7` (`248` bytes)** and leaves `0xf8..0x1ff` untouched (`0xAA`).
2. **`CGEventCreateData` / `SLEventCreateData` (Flattened `CFDataRef` Wire Stream)**:
   - **Not** a fixed struct and **not** a raw slice of `SLSEventRecord`.
   - Produces a **variable-length Big-Endian Version-2 Tag-Length-Value (TLV)** byte stream prefixed by `00 00 00 02` (`uint32_t` BE format version `2`).
   - Measured `CFDataGetLength` varies by event type and populated optional fields:
     - Baseline `kCGEventLeftMouseDown` (`timestamp == 0`): **`248` bytes (`0xf8`)** (coincidentally equal in length to `SLSEventRecord`, but completely different Big-Endian TLV layout).
     - `kCGEventLeftMouseDown` with non-zero `timestamp` (adds tag `0x00a9` unmodified timestamp): **`260` bytes (`0x104`)**.
     - Baseline `kCGEventKeyDown` (`1` UTF-16 `UniChar` `'a'`, `timestamp == 0`): **`200` bytes (`0xc8`)**.
     - `kCGEventKeyDown` with `3` UTF-16 `UniChar`s (`{'A', 0x00E9, 'Z'}`): **`208` bytes (`0xd0`)** (each `UniChar` serialized as a 4-byte BE `uint32_t` under tag `0x4052`).

### 1.2 Host `SkyLight.framework` Event Symbol Audit (`dlsym` on `25A354`)

| Symbol Name | `dlsym` Status | Verified Role / Signature Shape |
| :--- | :--- | :--- |
| `SLSEventRecordLength` | **PRESENT** | `size_t SLSEventRecordLength(void)` -> returns `248` (`0xf8`). |
| `SLSClearEvent` | **PRESENT** | `CGError SLSClearEvent(void *rec248)` -> returns `0`, zeroes `0x00..0xf7` except `[+0x04] = 0x000000f8` (`u32` LE) and `[+0x38] = 0xffffffff` (`u32` LE). |
| `SLSClearEventOfLength` | **PRESENT** | `CGError SLSClearEventOfLength(void *rec, size_t len)`. |
| `SLEventRecordPointer` | **PRESENT** | `const void *SLEventRecordPointer(CGEventRef ev)` -> direct pointer to internal `0xf8`-byte `SLSEventRecord` (byte-identical to `SLEventGetEventRecord`). |
| `SLEventGetEventRecord` | **PRESENT** | `CGError SLEventGetEventRecord(CGEventRef ev, void *outBuf, size_t maxLen)` -> copies `248` bytes (`rc = 0`). |
| `SLEventCreateWithEventRecord` | **PRESENT** | `CGEventRef SLEventCreateWithEventRecord(const void *rec248, size_t len)` -> materializes `CGEventRef` (usable directly with `+[NSEvent eventWithCGEvent:]`). |
| `SLSGetNextEventRecord` | **PRESENT** | `bool SLSGetNextEventRecord(CGSConnectionID cid, void *outRec248)` -> public/SPI SkyLight event dequeue entry point. |
| `SLSGetNextEventRecordInternal` | **ABSENT** | Not exported by `SkyLight.framework` on macOS 26.0 (`25A354`); internal symbol only. Callers and `AppKit` link `SLSGetNextEventRecord` / `SLSGetNextEventRecordFromMessage` / `SLEventCreateNextEvent`. |
| `SLSGetNextEventRecordFromMessage` | **PRESENT** | Parses a `248`-byte `SLSEventRecord` directly out of a Mach message received on `SLSGetEventPort`. |
| `SLSExtractEventRecordsFromMessage` | **PRESENT** | Batch extraction helper for Mach messages arriving on `SLSGetEventPort`. |
| `SLSEventRecordTimeFromRealTimeStamp` | **PRESENT** | `uint64_t SLSEventRecordTimeFromRealTimeStamp(double seconds)` -> `1.0` (`d0`) -> `1000000000ULL` (`10^9` ns). |
| `SLSRealTimeStampFromEventRecordTime` | **PRESENT** | `double SLSRealTimeStampFromEventRecordTime(uint64_t recordNs)` -> `1000000000ULL` (`x0`) -> `1.000000000` (`d0`, seconds). |
| `SLEventSetWindowLocation` / `SLEventGetWindowLocation` | **PRESENT** | Mutates/reads `windowLocation` (`CGPoint`, two IEEE-754 LE `double`s at `+0x20` and `+0x28`). |

### 1.3 `SLSClearEvent` Baseline & Timestamp Units

Measured 248-byte output of `SLSClearEvent(buf)` on `arm64` host:

```text
+0x00 (  0): 00 00 00 00  f8 00 00 00   00 00 00 00  00 00 00 00
+0x10 ( 16): 00 00 00 00  00 00 00 00   00 00 00 00  00 00 00 00
+0x20 ( 32): 00 00 00 00  00 00 00 00   00 00 00 00  00 00 00 00
+0x30 ( 48): 00 00 00 00  00 00 00 00   ff ff ff ff  00 00 00 00
+0x40..0xf7: all 0x00
```

- **Timestamp Unit Contract**: Although `mach_absolute_time()` on Apple Silicon runs at `24 MHz` (`mach_timebase_info` `numer = 125, denom = 3`), `SLSEventRecord` at `+0x30..0x37` stores **`CGEventTimestamp` in monotonic nanoseconds (`10^9` Hz)** (`clock_gettime_nsec_np(CLOCK_UPTIME_RAW)` / `mach_absolute_time() * numer / denom`). `SLSRealTimeStampFromEventRecordTime(rec_ts)` divides by `1e9` to yield `NSEvent.timestamp` (`NSTimeInterval` seconds).

### 1.4 Complete Byte-Offset Layout of the 248-Byte (`0xf8`) `SLSEventRecord`

All multi-byte integers and IEEE-754 floating-point fields in `SLSEventRecord` are **native Little-Endian (`LE`)**.

#### Table 1.4A — Common Header, Coordinates, Flags & Process Routing (`+0x00` .. `+0x87`, 136 Bytes)

| Offset (Hex) | Offset (Dec) | Width | Endian & Type | `CGEventField` / Accessor | Field Meaning & Measured Host Values |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `+0x00` | `0` | `2 B` | `LE uint16_t` | `Field 53` (TLV `0x4035`) | Record major/origin word (`0x0000` on cleared & synthesized events). |
| `+0x02` | `2` | `2 B` | `LE uint16_t` | `Field 54` (TLV `0x4036`) | Record minor/version word (`0x0000` on cleared & synthesized events). |
| `+0x04` | `4` | `4 B` | `LE uint32_t` | `Field 50` / `SLSClearEvent` | `recordLength`: always **`0x000000f8` (`248`)**. |
| `+0x08` | `8` | `4 B` | `LE uint32_t` | `Field 55` / `CGEventGetType` | `type` (`CGEventType`): `0`=Null, `1`=LeftMouseDown, `2`=LeftMouseUp, `3`=RightMouseDown, `4`=RightMouseUp, `5`=MouseMoved, `6`=LeftMouseDragged, `7`=RightMouseDragged, `10` (`0x0a`)=KeyDown, `11` (`0x0b`)=KeyUp, `12` (`0x0c`)=FlagsChanged, `22` (`0x16`)=ScrollWheel, `25` (`0x19`)=OtherMouseDown, `26` (`0x1a`)=OtherMouseUp, `27` (`0x1b`)=OtherMouseDragged. |
| `+0x0c` | `12` | `4 B` | `LE uint32_t` | *(alignment pad)* | Always `0x00000000` (aligns `location` `CGPoint` to 16-byte boundary `+0x10`). |
| `+0x10` | `16` | `8 B` | `LE double` | `CGEventGetLocation().x` | Global screen `location.x` in CG points (`321.5` -> `00 00 00 00 00 18 74 40` = `0x4074180000000000`). Note: calling `CGEventSetLocation` resets `+0x20` and `+0x28` to `-1.0` (`0xbff0000000000000`). |
| `+0x18` | `24` | `8 B` | `LE double` | `CGEventGetLocation().y` | Global screen `location.y` in CG points (top-left origin; `654.25` -> `00 00 00 00 00 72 84 40` = `0x4084720000000000`). |
| `+0x20` | `32` | `8 B` | `LE double` | `SLEventGetWindowLocation().x` | Window-local `windowLocation.x` (`77.125` -> `00 00 00 00 00 48 53 40` = `0x4053480000000000`; `NSEvent->CGEvent` with `location:(50.5, 60.25)` stores `50.5` = `0x4049400000000000`). |
| `+0x28` | `40` | `8 B` | `LE double` | `SLEventGetWindowLocation().y` | Window-local `windowLocation.y` (`88.75` -> `00 00 00 00 00 30 56 40` = `0x4056300000000000`; `NSEvent->CGEvent` flips Y: `-60.25` = `0xc04e200000000000` when `window == nil`). |
| `+0x30` | `48` | `8 B` | `LE uint64_t` | `Field 58` / `CGEventGetTimestamp` | `timestamp`: monotonic uptime in **nanoseconds** (`0x0102030405060708` -> `08 07 06 05 04 03 02 01`; `NSEvent` `timestamp:123.456` -> `123456000000` = `0x1cbe8d1000`). |
| `+0x38` | `56` | `4 B` | `LE uint32_t` | `Field 59` / `CGEventGetFlags` | `flags` (32-bit modifier & device bitmask; `CGEventSetFlags(0xAABBCCDD11223344)` masks upper 32 bits so `CGEventGetFlags` returns `0x0000000011223344` stored at `+0x38..0x3b`; `SLSClearEvent` initializes to `0xffffffff`). Byte `+0x38` = device key masks (`0x02` LShift, `0x08` LCmd); byte `+0x39` bit 0 = `0x0100` NonCoalesced; byte `+0x3a` = modifier masks (`0x01` AlphaShift, `0x02` Shift, `0x04` Control, `0x08` Alternate, `0x10` Command, `0x20` NumericPad, `0x40` Help, `0x80` SecondaryFn). |
| `+0x3c` | `60` | `4 B` | `LE uint32_t` | `Field 51` (TLV `0x4033`) / `NSEvent.windowNumber` | **`windowID` (`CGSWindowID`)**: verified via `SLEventCreateWithEventRecord` -> `+[NSEvent eventWithCGEvent:].windowNumber == 0x13572468`. |
| `+0x40` | `64` | `4 B` | `LE uint32_t` | `Field 52` (TLV `0x4034`) | **`connectionID` / receiver context ID**: 32-bit connection/context word paired immediately after `windowID` (`0x00000000` on unrouted local events). |
| `+0x44` | `68` | `4 B` | `LE uint32_t` | *(internal / zero)* | `0x00000000` across all synthesized mouse, scroll, and key events (`INFO_NEEDED: server-internal use if any`). |
| `+0x48` | `72` | `4 B` | `LE int32_t` | `Field 41` (`kCGEventSourceUnixProcessID`) | Creator/source UNIX `pid_t` (auto-populated with `getpid()` on `CGEventCreate*`, e.g. `0x000100e8` = `65768`). |
| `+0x4c` | `76` | `4 B` | `LE uint32_t` | `Field 43` (`kCGEventSourceUserID`) | Creator/source `uid_t` (auto-populated with `getuid()`, e.g. `0x000001f5` = `501`). |
| `+0x50` | `80` | `4 B` | `LE uint32_t` | `Field 44` (`kCGEventSourceGroupID`) | Creator/source `gid_t` (auto-populated with `getgid()`, e.g. `0x00000014` = `20`). |
| `+0x54` | `84` | `4 B` | `LE uint32_t` | `Field 101` | Source presence/tag flags (`0x00000010` on fresh `CGEventCreate*`, `0x00000002` when `kCGEventSourceUserData` is assigned, cleared to `0x00000000` by `CGEventCreateCopy`). |
| `+0x58` | `88` | `8 B` | `LE int64_t` | `Field 42` (`kCGEventSourceUserData`) | 64-bit caller `userData` payload (`0x1122334455667788` -> `88 77 66 55 44 33 22 11`). |
| `+0x60` | `96` | `4 B` | `LE int32_t` | `Field 45` (`kCGEventSourceStateID`) | `CGEventSourceStateID` (`0` = CombinedSession, `1` = HIDSystem, `-1` = Private). |
| `+0x64` | `100` | `2 B` | `LE uint16_t` | `Field 102` (TLV `0x406a`) | Source filter/suppression mask (default `0x003f` = `63` on all `CGEventCreate*`). |
| `+0x66` | `102` | `1 B` | `uint8_t` | `Field 103` | 8-bit event metadata byte (`0x00` default). |
| `+0x67` | `103` | `1 B` | `uint8_t` | `Field 104` | 8-bit event metadata byte (`0x00` default). |
| `+0x68` | `104` | `8 B` | `LE uint64_t` | `Field 87` | 64-bit event counter / serial number (`0` on local synthesis). |
| `+0x70` | `112` | `4 B` | `LE int32_t` | `Field 40` (`kCGEventTargetUnixProcessID`) | Target UNIX `pid_t` (`0` until targeted via `CGEventPostToPid` / `Field 40`). |
| `+0x74` | `116` | `8 B` | `2 x LE uint32_t` | `Field 39` (`kCGEventTargetProcessSerialNumber`) | Target `ProcessSerialNumber { uint32_t highLongOfPSN; uint32_t lowLongOfPSN; }`. Setting `0x1122334455667788` writes `0x11223344` (`44 33 22 11`) at `+0x74..0x77` and `0x55667788` (`88 77 66 55`) at `+0x78..0x7b`. |
| `+0x7c` | `124` | `4 B` | `LE uint32_t` | `Field 85` | 32-bit routing/tap field (`0x00000000` default). |
| `+0x80` | `128` | `4 B` | `LE uint32_t` | `Field 105` | 32-bit routing/options field (`0x00000000` default). |
| `+0x84` | `132` | `4 B` | `LE uint32_t` | *(union alignment pad)* | `0x00000000` (aligns event-type payload union to 8-byte boundary **`+0x88`**). |

#### Table 1.4B — Mouse Event Payload Union (`+0x88` .. `+0xcf`, Event Types `1..7, 25..27`)

| Offset (Hex) | Offset (Dec) | Width | Endian & Type | `CGEventField` | Field Meaning & Measured Host Encoding |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `+0x88` | `136` | `1 B` | `uint8_t` | `Field 89` | Mouse auxiliary byte 0 (`0x00` default). |
| `+0x89` | `137` | `1 B` | `uint8_t` | `Field 90` | Mouse auxiliary byte 1 (`0x00` default). |
| `+0x8a` | `138` | `2 B` | `LE int16_t` | `Field 0` (`kCGMouseEventNumber`) | Mouse button event serial (`NSEvent.eventNumber`: `777` = `0x0309` -> `09 03`). |
| `+0x8c` | `140` | `4 B` | `LE int32_t` | `Field 1` (`kCGMouseEventClickState`) | **`clickState`**: `1` on mouse down/up/drag (`01 00 00 00`), `2` on double-click (`02 00 00 00`), `0` on `kCGEventMouseMoved`. |
| `+0x90` | `144` | `1 B` | `uint8_t` | `Field 2` (`kCGMouseEventPressure`) | **`pressure`**: quantized 8-bit integer `uint8_t(clamp(p, 0, 1) * 255)`: `1.0` -> `0xff` (`255`, default on down/up/drag), `0.75` -> `0xbf` (`191`), `0.5` -> `0x7f` (`127`), `0.0` -> `0x00` (default on `kCGEventMouseMoved`). |
| `+0x91` | `145` | `1 B` | `uint8_t` | `Field 3` (`kCGMouseEventButtonNumber`) | **`buttonNumber`**: `0` = Left (`kCGMouseButtonLeft`), `1` = Right (`kCGMouseButtonRight`), `2` = Center, `3..31` = Other button `N`. |
| `+0x92` | `146` | `1 B` | `uint8_t` | `Field 7` (`kCGMouseEventSubtype`) | `subtype`: `0` = `kCGEventMouseSubtypeDefault`, `1` = `TabletPoint`, `2` = `TabletProximity`. |
| `+0x93` | `147` | `1 B` | `uint8_t` | *(pad)* | `0x00`. |
| `+0x94` | `148` | `2 B` | `LE int16_t` | `Field 4` (`kCGMouseEventDeltaX`) | Integer pointer `deltaX` (truncates `double` `12.5` -> `0x000c`). |
| `+0x96` | `150` | `2 B` | `LE int16_t` | `Field 5` (`kCGMouseEventDeltaY`) | Integer pointer `deltaY` (truncates `double` `12.5` -> `0x000c`). |
| `+0x98..0xb7` | `152..183` | `32 B` | `uint8_t[32]` | Tablet sub-union | Zero for `kCGEventMouseSubtypeDefault`; holds tablet point/proximity fields when `subtype` is `1` or `2`. |
| `+0xb8` | `184` | `4 B` | `LE uint32_t` | `Field 6` (`kCGMouseEventInstantMouser`) | Bit 0 (`0x01`) = `instantMouser` boolean. |
| `+0xbc` | `188` | `4 B` | `LE uint32_t` | `Field 91` (`kCGMouseEventWindowUnderMousePointer`) | Hit-tested `CGSWindowID` directly under cursor (`0` until set by hit-tester). |
| `+0xc0` | `192` | `4 B` | `LE uint32_t` | `Field 92` (`...ThatCanHandleThisEvent`) | Hit-tested `CGSWindowID` capable of handling the event (`!ignoresMouseEvents`). |
| `+0xc4` | `196` | `4 B` | `LE uint32_t` | `Field 108` (TLV `0x406c`) | **`pressedButtonsBitmask`**: `1u << buttonNumber` on down/drag (`Left`=`0x1`, `Right`=`0x2`, `Other(3)`=`0x8`), `0x0` on `kCGEventMouseMoved`. |
| `+0xc8..0xcf` | `200..207` | `8 B` | `uint8_t[8]` | *(unused in mouse union)* | `0x00`. |

#### Table 1.4C — ScrollWheel Event Payload Union (`+0x88` .. `+0xcf`, Event Type `22` / `0x16`)

Measured on `CGEventCreateScrollWheelEvent2(NULL, kCGScrollEventUnitPixel, 3, /*dy=*/17, /*dx=*/-23, /*dz=*/5)`:

```text
+0x88..0xa7: 01 00  fe ff  01 00  00 00   33 b3 01 00  34 b3 fd ff
             00 80 00 00  11 00 00 00   e9 ff ff ff  05 00 00 00
```

| Offset (Hex) | Offset (Dec) | Width | Endian & Type | `CGEventField` | Field Meaning & Measured Conversion Formula |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `+0x88` | `136` | `2 B` | `LE int16_t` | `Field 11` (`kCGScrollWheelEventDeltaAxis1`) | Coarse line delta Y (`17 px` -> `+1` = `0x0001`, `@ 10 px/line` rounded). |
| `+0x8a` | `138` | `2 B` | `LE int16_t` | `Field 12` (`kCGScrollWheelEventDeltaAxis2`) | Coarse line delta X (`-23 px` -> `-2` = `0xfffe`). |
| `+0x8c` | `140` | `2 B` | `LE int16_t` | `Field 13` (`kCGScrollWheelEventDeltaAxis3`) | Coarse line delta Z (`5 px` -> `+1` = `0x0001`). |
| `+0x8e` | `142` | `2 B` | `LE uint16_t` | *(pad)* | `0x0000`. |
| `+0x90` | `144` | `4 B` | `LE int32_t` (Q16.16) | `Field 93` (`kCGScrollWheelEventFixedPtDeltaAxis1`) | Signed **16.16 fixed-point** line delta Y: `12.5` -> `0x000c8000` (`12.5 * 65536`); for `17 px` (`1.7` lines), `1.7 * 65536 = 111411` = `0x0001b333` (`33 b3 01 00`). |
| `+0x94` | `148` | `4 B` | `LE int32_t` (Q16.16) | `Field 94` (`kCGScrollWheelEventFixedPtDeltaAxis2`) | Signed **16.16 fixed-point** line delta X: `12.5` -> `0x000c8000`; for `-23 px` (`-2.3` lines), `-2.3 * 65536 = -150732` = `0xfffdb334` (`34 b3 fd ff`). |
| `+0x98` | `152` | `4 B` | `LE int32_t` (Q16.16) | `Field 95` (`kCGScrollWheelEventFixedPtDeltaAxis3`) | Signed **16.16 fixed-point** line delta Z: `5 px` (`0.5` lines) -> `0x00008000` (`00 80 00 00`). |
| `+0x9c` | `156` | `4 B` | `LE int32_t` | `Field 96` (`kCGScrollWheelEventPointDeltaAxis1`) | Exact pixel delta Y (`17` -> `0x00000011` = `11 00 00 00`). |
| `+0xa0` | `160` | `4 B` | `LE int32_t` | `Field 97` (`kCGScrollWheelEventPointDeltaAxis2`) | Exact pixel delta X (`-23` -> `0xffffffe9` = `e9 ff ff ff`). |
| `+0xa4` | `164` | `4 B` | `LE int32_t` | `Field 98` (`kCGScrollWheelEventPointDeltaAxis3`) | Exact pixel delta Z (`5` -> `0x00000005` = `05 00 00 00`). |
| `+0xa8` | `168` | `4 B` | `LE uint32_t` | `Field 99` (`kCGScrollWheelEventScrollPhase`) | Trackpad gesture `NSEventPhase` bitmask. |
| `+0xac` | `172` | `4 B` | `LE int32_t` | `Field 100` (`kCGScrollWheelEventScrollCount`) | Discrete scroll tick count. |
| `+0xb0` | `176` | `4 B` | `LE uint32_t` | *(reserved)* | `0x00000000`. |
| `+0xb4` | `180` | `4 B` | `LE uint32_t` | `Field 123` / `Field 173` (`MomentumPhase` / `MomentumOptionPhase`) | Trackpad momentum phase (`Field 123` encodes enum->bitmask; `Field 173` writes raw 32-bit mask). |
| `+0xb8` | `184` | `4 B` | `LE uint32_t` | `Field 14`, `Field 88`, `Field 137` | Scroll flags bitfield: **bit 0 (`0x01`)** = `InstantMouser` (`Field 14`); **bit 1 (`0x02`)** = `IsContinuous` (`Field 88`, `1` -> `0x02` for `kCGScrollEventUnitPixel`, `0` -> `0x00` for `kCGScrollEventUnitLine`); **bit 2 (`0x04`)** = `Field 137`. |
| `+0xbc..0xcf` | `188..207` | `20 B` | `uint8_t[20]` | *(window / pad)* | `+0xbc` and `+0xc0` remain available for hit-tested window IDs (`Fields 91/92`). |

#### Table 1.4D — Keyboard & `FlagsChanged` Payload Union (`+0x88` .. `+0xcf`, Event Types `10, 11, 12`)

| Offset (Hex) | Offset (Dec) | Width | Endian & Type | `CGEventField` / Accessor | Field Meaning & Measured Host Values |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `+0x88` | `136` | `2 B` | `LE uint16_t` | `CGEventKeyboardGetUnicodeString` | **`uniCharCount`**: total UTF-16 code unit count (`1` for `'a'`, `3` for `{'A', 0x00E9, 'Z'}`, `24` for 24-char test). |
| `+0x8a` | `138` | `2 B` | `LE uint16_t` | `Field 8` (`kCGKeyboardEventAutorepeat`) | `autorepeat`: `0` = initial press/release, `1` = key repeat. |
| `+0x8c` | `140` | `2 B` | `LE uint16_t` | *(TLV `0x404c`)* | `charSet`: `0x00fc` (`252`, Roman/Unicode encoding marker on macOS). |
| `+0x8e` | `142` | `2 B` | `LE uint16_t` | *(TLV `0x404d`)* | `charCode`: 8/16-bit legacy character (`0x0061` `'a'` for `vk=0`, `0x005c` `'\\'` for `vk=0x2A`). |
| `+0x90` | `144` | `2 B` | `LE uint16_t` | `Field 9` (`kCGKeyboardEventKeycode`) | **`keycode`**: macOS virtual keycode `kVK_*` (`0x0000`=`kVK_ANSI_A`, `0x002a`=`kVK_ANSI_Backslash`, `0x0038`=`kVK_Shift` on `kCGEventFlagsChanged`). *(Note: if `kCGEventFlagsChanged` is formed by calling `CGEventSetType` on a mouse event without clearing `+0x90`, mouse pressure `0xff` sits at `+0x90` until `kCGKeyboardEventKeycode` is set!)* |
| `+0x92` | `146` | `2 B` | `LE uint16_t` | *(TLV `0x404e`)* | `origCharCode`: unmodified character (`0x0061` `'a'` for `vk=0`, `0x005c` `'\\'` for `vk=0x2A`). |
| `+0x94` | `148` | `2 B` | `LE uint16_t` | *(TLV `0x404f`)* | Reserved / key data (`0x0000`). |
| `+0x96` | `150` | `2 B` | `LE uint16_t` | *(TLV `0x4050`)* | Keyboard translation flags (`0x0a00` auto-translated from keymap; `0x1a00` after `CGEventKeyboardSetUnicodeString`). |
| `+0x98` | `152` | `4 B` | `LE uint32_t` | `Field 10` (`kCGKeyboardEventKeyboardType`) | `keyboardType`: physical keyboard Gestalt ID (host default `0x000000c6` = `198`). |
| `+0x9c` | `156` | `4 B` | `LE uint32_t` | `Field 127` (TLV `0x407f`) | Extended keyboard field A (`0x00000000` default). |
| `+0xa0` | `160` | `4 B` | `LE uint32_t` | `Field 128` (TLV `0x4080`) | Extended keyboard field B (`0x00000000` default). |
| `+0xa4` | `164` | `4 B` | `LE uint32_t` | *(pad)* | `0x00000000`. |
| `+0xa8..0xcf` | `168..207` | `40 B` | `LE uint16_t[20]` | `CGEventKeyboardSetUnicodeString` | **Inline `20`-`UniChar` UTF-16LE buffer**: stores code units `0..19` directly inline (`{'A', 0x00E9, 'Z'}` -> `41 00 e9 00 5a 00`). Verified exact cap: `20` `UniChar`s (`'A'..'T'`) fit completely inline with `[+0xe0] == NULL`; `24` `UniChar`s (`'A'..'X'`) store `'A'..'T'` in `+0xa8..0xcf`, set `uniCharCount = 24` (`0x0018`) at `+0x88`, and allocate an auxiliary heap extension pointer at `+0xe0..0xe7`. |

#### Table 1.4E — Record Tail & Auxiliary Heap Extension Pointer (`+0xd0` .. `+0xf7`, 40 Bytes)

| Offset (Hex) | Offset (Dec) | Width | Endian & Type | `CGEventField` / Accessor | Field Meaning & Ownership Warning |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `+0xd0` | `208` | `8 B` | `LE uintptr_t` | *(internal pointer slot)* | Must remain `0` (`NULL`) in wire/synthesized records; non-zero bogus values crash `CFRelease` after `SLEventCreateWithEventRecord`. |
| `+0xd8` | `216` | `2 B` | `LE uint16_t` | `Field 106` | 16-bit extended field (`0x0000` default). |
| `+0xda` | `218` | `2 B` | `LE uint16_t` | `Field 107` | 16-bit extended field (`0x0000` default). |
| `+0xdc` | `220` | `4 B` | `LE uint32_t` | *(pad)* | `0x00000000`. |
| `+0xe0` | `224` | `8 B` | `LE void *` | `SLSEventRecordSet*` / `Fields 146, 166, 169..171, 175..178` | **Auxiliary heap extension pointer**: `NULL` (`0x0`) by default. Lazily allocated on the heap when any extended property is set (`SLSEventRecordSetContextID`, `SetContextOrigin`, `SetUnmodifiedTimestamp`, `SetDFRTouchTimestamp`, `SetScrollAcceleratedDeltaX/Y` [`175/176`], `SetScrollRawDeltaX/Y` [`177/178`], `SetUnacceleratedPointerMoveX/Y` [`170/171`], or `>20` `UniChar` keyboard overflow). **Must be `0` across cross-process IPC buffers.** |
| `+0xe8` | `232` | `4 B` | `LE uint32_t` | `Field 141` | 32-bit scalar metadata word (`0x00000000` default). |
| `+0xec` | `236` | `4 B` | `LE uint32_t` | *(pad)* | `0x00000000`. |
| `+0xf0` | `240` | `8 B` | `LE uintptr_t` | *(internal CF/HID/auth pointer slot)* | `NULL` (`0x0`) by default; dereferenced/released on `CGEvent` destruction (`SLEventSetIOHIDEvent` / `SLEventSetAuthenticationMessage`). **Must be `0` across cross-process IPC buffers.** |

### 1.5 Measured Event Synthesis Summary & `CGEventCreateData` Big-Endian TLV Format

#### A. Per-Event-Type Key Field Matrix (Measured via `SLEventRecordPointer`)

| Synthesized Event | `+0x08` (`type`) | `+0x38` (`flags`) | `+0x8c` (`clickState` / `charSet`) | `+0x90` (`pressure` / `keycode` / `fixedPt1`) | `+0x91` (`button`) | `+0xb8` (`scrollFlags`) | `+0xc4` (`buttonMask`) |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `LeftMouseDown` (`btn=0`) | `1` (`0x01`) | `0x00000000` | `1` (`u32`) | `0xff` (`u8`, `1.0`) | `0x00` | `0x0` | `0x00000001` |
| `LeftMouseUp` (`btn=0`) | `2` (`0x02`) | `0x00000000` | `1` (`u32`) | `0xff` (`u8`, `1.0`) | `0x00` | `0x0` | `0x00000001` |
| `RightMouseDown` (`btn=1`) | `3` (`0x03`) | `0x00000000` | `1` (`u32`) | `0xff` (`u8`, `1.0`) | `0x01` | `0x0` | `0x00000002` |
| `RightMouseUp` (`btn=1`) | `4` (`0x04`) | `0x00000000` | `1` (`u32`) | `0xff` (`u8`, `1.0`) | `0x01` | `0x0` | `0x00000002` |
| `MouseMoved` | `5` (`0x05`) | `0x00000000` | `0` (`u32`) | `0x00` (`u8`, `0.0`) | `0x00` | `0x0` | `0x00000000` |
| `LeftMouseDragged` (`btn=0`) | `6` (`0x06`) | `0x00000000` | `1` (`u32`) | `0xff` (`u8`, `1.0`) | `0x00` | `0x0` | `0x00000001` |
| `RightMouseDragged` (`btn=1`) | `7` (`0x07`) | `0x00000000` | `1` (`u32`) | `0xff` (`u8`, `1.0`) | `0x01` | `0x0` | `0x00000002` |
| `OtherMouseDown` (`btn=3`) | `25` (`0x19`) | `0x00000000` | `1` (`u32`) | `0xff` (`u8`, `1.0`) | `0x03` | `0x0` | `0x00000008` |
| `OtherMouseUp` (`btn=3`) | `26` (`0x1a`) | `0x00000000` | `1` (`u32`) | `0xff` (`u8`, `1.0`) | `0x03` | `0x0` | `0x00000008` |
| `OtherMouseDragged` (`btn=3`) | `27` (`0x1b`) | `0x00000000` | `1` (`u32`) | `0xff` (`u8`, `1.0`) | `0x03` | `0x0` | `0x00000008` |
| `ScrollWheel` (Pixel, `17,-23,5`) | `22` (`0x16`) | `0x00000000` | `0x0001` (`axis3`) | `0x0001b333` (`Q16.16`) | *(part of Q16.16)* | `0x00000002` | `0x00000000` |
| `ScrollWheel` (Line, `0,0,0`) | `22` (`0x16`) | `0x00000000` | `0x0000` (`axis3`) | `0x00000000` (`Q16.16`) | *(part of Q16.16)* | `0x00000000` | `0x00000000` |
| `KeyDown` (`vk=0x2A`, `'\\'`) | `10` (`0x0a`) | `0x00000000` | `0x00fc` (`u16`) | `0x002a` (`u16`) | `0x00` (hi byte) | `0x0` | *(UTF-16 buf)* |
| `KeyUp` (`vk=0x2A`, `'\\'`) | `11` (`0x0b`) | `0x00000000` | `0x00fc` (`u16`) | `0x002a` (`u16`) | `0x00` (hi byte) | `0x0` | *(UTF-16 buf)* |
| `FlagsChanged` (`vk=0x38`, Shift) | `12` (`0x0c`) | `0x00020002` | `0x00fc` (`u16`) | `0x0038` (`u16`) | `0x00` (hi byte) | `0x0` | *(UTF-16 buf)* |

#### B. `CGEventCreateData` Big-Endian Version-2 TLV Format

`CGEventCreateData(allocator, event)` emits a **Big-Endian** stream:
- **Bytes `0x00..0x03`**: `00 00 00 02` (`uint32_t` BE stream version = `2`).
- **Repeated TLV Records**:
  - `uint16_t count` (BE): element count (`0x0001` for scalar, `0x0002` for 2-float `CGPoint`, `0x0003` for 3-character UTF-16 array).
  - `uint8_t type_code`:
    - `0x40` = `count` x `4`-byte Big-Endian `uint32_t` / `int32_t`
    - `0xc0` = `count` x `4`-byte Big-Endian IEEE-754 `float` (`321.5f` -> `43 a0 c0 00`, `654.25f` -> `44 23 90 00`; note `double` coordinates in `SLSEventRecord` narrow to `float32` in `CGEventCreateData`)
    - `0x00` = `count` x `8`-byte Big-Endian `uint64_t` / `int64_t`
  - `uint8_t tag_id`: equals the internal `CGEventField` ID!
    - Header tags emitted for all events: `0x35` (`Field 53`), `0x36` (`Field 54`), `0x37` (`Field 55` `type`), `0x38` (`location` `2 x f32`), `0x39` (`windowLocation` `2 x f32`), `0x3a` (`Field 58` `timestamp` `u64`), `0x3b` (`Field 59` `flags` `u32`), `0x33` (`Field 51` `windowID` `u32`), `0x34` (`Field 52` `connectionID` `u32`), `0x6a` (`Field 102` `u32`), `0x6b` (`u32`), plus optional `0xa9` (`unmodifiedTimestamp` `u64` when non-zero).
    - Mouse payload tags: `0x07`, `0x00..0x06`, `0x59`, `0x5a`, `0x5b` (`Field 91`), `0x5c` (`Field 92`), `0x6c` (`Field 108`).
    - Keyboard payload tags: `0x09` (`keycode`), `0x08` (`autorepeat`), `0x0a` (`keyboardType`), `0x4c..0x51`, `0x7f`, `0x80`, `0x52` (`count x u32` UTF-16 characters).
    - Source trailer tags (when present): `0x3c`, `0x3d` (`u64`), `0x3e` (`u64`), `0x3f`.

---

## 2. `IOSurface` Mach Port Lifetime & `MACH_NOTIFY_NO_SENDERS` Contract (`W8` `KNOWN-DIFF`s)

### 2.1 Measured XNU `arm64` Send-Right Reference Counting & `MACH_NOTIFY_NO_SENDERS` Timing

Live cross-process probe `probe_xproc_mach` (`PART A`) measured XNU's exact `mach_port_type`, `mach_port_get_refs(..., MACH_PORT_RIGHT_SEND, &urefs)`, and `MACH_NOTIFY_NO_SENDERS` behavior across two separate tasks (`SRV` owning the receive/kobject side and `CLIENT_CHILD` receiving a transferred send right):

| Step | Action Executed | `SRV` Port State (`type`, `SEND`, `RECV`) | `CLIENT` Port State (`type`, `SEND`, `RECV`) | `MACH_NOTIFY_NO_SENDERS` Status |
| :--- | :--- | :--- | :--- | :--- |
| `1` | `mach_port_allocate(RECEIVE)` | `0x20000` (`SEND=0, RECV=1`) | *(not present)* | Not armed |
| `2` | `MAKE_SEND` + `mach_port_request_notification(NO_SENDERS, sync=1)` | `0x30000` (`SEND=1, RECV=1`), `kr=0` | *(not present)* | Armed (`mscount = 1`, `ip_srights = 1`) |
| `3` | `mach_msg` transfer with `MACH_MSG_TYPE_COPY_SEND` to `CLIENT` | `0x30000` (`SEND=1, RECV=1`) | `0x10000` (`SEND=1, RECV=0`) | Silent (`ip_srights = 2`) |
| `4` | `CLIENT`: `mach_port_mod_refs(SEND, +1)` | `0x30000` (`SEND=1, RECV=1`) | `0x10000` (`SEND=2, RECV=0`) | Silent (`ip_srights = 2`, client `urefs = 2`) |
| `5` | `CLIENT`: 1st `mach_port_deallocate` (`urefs: 2 -> 1`) | `0x30000` (`SEND=1, RECV=1`) | `0x10000` (`SEND=1, RECV=0`) | Silent (`ip_srights = 2`, client `urefs = 1`) |
| `6` |Creator / `SRV` drops its own send right (`mach_port_deallocate`) | `0x20000` (`SEND=0, RECV=1`) | `0x10000` (`SEND=1, RECV=0`) | **Does NOT fire** (`poll kr = 268451843 = MACH_RCV_TIMED_OUT`; `ip_srights = 1` held by `CLIENT`) |
| `7` | `CLIENT`: final `mach_port_deallocate` (`urefs: 1 -> 0`) | `0x20000` (`SEND=0, RECV=1`) | `kr = 15` (`KERN_INVALID_NAME`, `SEND=0`) | **FIRES**: `msgh_id = 70` (`MACH_NOTIFY_NO_SENDERS`), `not_count (mscount) = 1`, measured kernel delivery latency = **`8,583 ns` (`~8.6 µs`)** |

*(Note on `IKOT_IOKIT_IDENT` kernel kobject ports in XNU 12377 `iokit_rpc.c` / `ipc_kobject.c`: when the receive endpoint is an in-kernel `IKOT_IOKIT_IDENT` kobject rather than a user-space receive queue, `ipc_kobject_notify` invokes `iokit_no_senders` **synchronously (`0 µs`)** inside the final `mach_port_deallocate` / `ipc_space_terminate` syscall before returning to user space; user space only ever observes pure `MACH_PORT_TYPE_SEND` (`0x10000`) rights.)*

### 2.2 Host `IOSurface` Mach Port & Global-Use Lifetime Matrix

Cross-referencing `tools/tests/W8-iosurface.c`, `Docs/compat/W8.md`, and XNU `IKOT_IOKIT_IDENT` send-right rules establishes the exact `IOSurface` lifetime contract on macOS 26.0 (`25A354`):

| Scenario | Creator `IOSurfaceRef` | Creator Mach Port | Client `IOSurfaceRef` | Client Mach Port (`SEND`) | `IOSurfaceGetUseCount` (Local) | `IOSurfaceIsInUse` (Global) | `IOSurfaceLookupFromMachPort(clientPort)` | `IOSurfaceLookup(id)` (Global Surface) |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| Fresh `IOSurfaceCreate` | Held (`1`) | None | None | None | `0` | `false` (`0`) | N/A | Non-NULL |
| `IOSurfaceCreateMachPort(s)` (`p1`) | Held (`1`) | `SEND urefs=1` | None | None | **`0`** (unchanged!) | **`true` (`1`)** | Non-NULL (`same ID`) | Non-NULL |
| 2nd `IOSurfaceCreateMachPort(s)` (`p2`) | Held (`1`) | `p1 != p2`, each `SEND urefs=1` | None | None | `0` | `true` (`1`) | Both `p1`, `p2` Non-NULL | Non-NULL |
| `p1` transferred (`COPY_SEND`) to Client; Creator calls `mach_port_deallocate(p1)` + `CFRelease(s)` | **Released (`0`)** | **Deallocated (`0`)** | None (`0`) | **`SEND urefs=1`** | N/A (`0`) | **`true` (`1`)** | **Non-NULL (SUCCEEDS)** | **Non-NULL** (port alone keeps surface alive!) |
| Creator process **exits (`_exit(7)`)**, closing its `IOUserClient` (`W8B afterdeath`) | Dead (`0`) | Dead (`0`) | Held or None | **`SEND urefs=1`** (NOT `DEAD_NAME`!) | `0` in Client | **`true` (`1`)** | **Non-NULL (SUCCEEDS, pixels intact)** | **Non-NULL** |
| Last Mach port (`clientPort`) deallocated while Client still holds `IOSurfaceRef` (`W8 afterportdealloc`) | `0` or `1` | `0` | **Held (`1`)** | **Deallocated (`0`)** | `0` | **`false` (`0`)** | N/A (port invalid) | **Non-NULL** (`CFRef` keeps surface allocated, though `inUse == 0`) |
| Last Mach port (`clientPort`) deallocated AND last `IOSurfaceRef` `CFRelease`d (`W8B afterrelease`) | `0` | `0` | **Released (`0`)** | **Deallocated (`0`)** | N/A | Freed | N/A | **`NULL` (Surface destroyed)** |

### 2.3 Exact Root Cause of Both `W8` `KNOWN-DIFF`s in `Kernel/Extensions/IOSurface/IOSurfaceRoot.cpp`

Inspecting `Kernel/Extensions/IOSurface/IOSurfaceRoot.cpp` lines `226-254` and `453-473` against the measured host table above pinpoints both `W8-compare.py` `KNOWN-DIFF`s:

1. **`W8B afterdeath` (`host INUSE=1` vs `guest INUSE=0`)**:
   - In `IOSurfaceRoot.cpp:463`, `mMachPortRef` records `r->machRefs++` inside the **creator's** `IOSurfaceUserClient::Rec`, and `Frameworks/IOSurface/IOSurface.m` hosts the port's receive right on a user-space watcher thread inside the **creator process**.
   - When the creator exits (`_exit(7)`), `IOSurfaceUserClient::clientClose() -> dropAllRecords()` (`IOSurfaceRoot.cpp:239-243`) executes `s->globalUse -= copy[i].machRefs` and the creator's user-space receive right dies (turning surviving client send rights into `MACH_PORT_TYPE_DEAD_NAME`), dropping `INUSE` to `0` while the surviving client process still holds its send right.
2. **`W8 afterportdealloc` (`host INUSE=0` vs `guest INUSE=1`)**:
   - When `mach_port_deallocate(mach_task_self(), port)` is called on the last user send right, `IOSurfaceRoot.cpp` receives no `MACH_NOTIFY_NO_SENDERS` callback, so `r->machRefs` and `s->globalUse` remain permanently incremented until process exit.
3. **Exact Fix Invariant**:
   - Move `IOSurfaceCreateMachPort` / `IOSurfaceLookupFromMachPort` to per-call kernel `OSObject` tokens exported via `IOUserClient::copyPortNameForObjectInTask` / `copyObjectForPortNameInTask` (`IKOT_IOKIT_IDENT`, pre-armed with `IPC_KOBJECT_ALLOC_NSREQUEST`), removing `Rec::machRefs` from `IOSurfaceUserClient::dropAllRecords()`. Each vended token holds `+1` `s->refs` and `+1` `s->globalUse` from creation until XNU's `IOMachPort::noMoreSendersForObject` frees the token upon `ip_srights: 1 -> 0`.

---

## 3. `CAContext` / `QuartzCore` ↔ `SkyLight` Surface Handoff & MIG Wire Contract

### 3.1 `CAContext` Objective-C Class & Option Keys (`macOS 26.0` `25A354`)

Runtime introspection (`introspect_ca` via `class_copyMethodList` and `dlsym` on `QuartzCore.framework`) measured the exact Objective-C selectors, type encodings, and option dictionary keys:

#### A. Key `CAContext` Methods & Type Encodings

| Selector | Type Encoding | Measured Return / Behavior on `25A354` |
| :--- | :--- | :--- |
| `+[CAContext remoteContextWithOptions:]` | `@24@0:8@16` | Connects to `com.apple.CARenderServer` (or explicit `kCAContextPortNumber` Mach send right), performs `40202`/`40253`/`40272` handshake, returns retained `CAContext *`. |
| `+[CAContext remoteContext]` | `@16@0:8` | Convenience wrapper calling `+remoteContextWithOptions:nil`. |
| `+[CAContext contextWithCGSConnection:options:]` | `@28@0:8I16@20` | Creates a `CAContext` associated with a `CGSConnectionID` (`uint32_t`). |
| `+[CAContext localContextWithOptions:]` | `@24@0:8@16` | In-process `CAContext` (zero Mach IPC; assigns random high-bit `contextId`, e.g. `0xef13f699`, `valid = 1`, `createFencePort` returns `0x0`). |
| `+[CAContext allContexts]` | `@16@0:8` | Returns `NSArray<CAContext *> *` of active contexts in process. |
| `+[CAContext contextWithId:]` | `@20@0:8I16` | Looks up process-local `CAContext *` by `uint32_t contextId`. |
| `-[CAContext contextId]` | `I16@0:8` | Server-assigned `uint32_t` ID from word `15` (byte offset `+60`) of `40302` reply. |
| `-[CAContext layer]` / `-[CAContext setLayer:]` | `@16@0:8` / `v24@0:8@16` | Attaches root `CALayer *`; dirties current `CATransaction` for commit on flush. |
| `-[CAContext commitId]` | `I16@0:8` | Monotonic client commit counter (`0` after `remoteContextWithOptions:`, increments `1, 2, ...` on each `[CATransaction flush]` that emits a `40002` commit). |
| `-[CAContext createFencePort]` | `I16@0:8` | Synchronous `40208 -> 40308` MIG RPC; returns `mach_port_t` send right with **`urefs = 2`**. |
| `-[CAContext setFencePort:]` | `v20@0:8I16` | Stages `mach_port_t` fence for next `[CATransaction flush]` (`40209` `OOL_PORTS` `MOVE_SEND`). |
| `-[CAContext setFence:count:]` | `v24@0:8I16I20` | Stages `mach_port_t` fence with explicit count (`40209` `OOL_PORTS` `MOVE_SEND`). |
| `-[CAContext createSlot]` / `-deleteSlot:` | `I16@0:8` / `v20@0:8I16` | Synchronous `40211 -> 40311` MIG RPC returning server `uint32_t` image/IOSurface slot ID. |
| `-[CAContext setObject:forSlot:]` | `v28@0:8@16I24` | Binds an `IOSurface` / image object to `slot` in the `40002` commit stream. |
| `-[CAContext orderAbove:]` / `-orderBelow:` | `v20@0:8I16` | Orders context relative to another `contextId`. |
| `-[CAContext invalidate]` | `v16@0:8` | Emits teardown `40002` message with a `MAKE_SEND_ONCE` notification descriptor. |

#### B. Exported `kCAContext*` Option String Values

| Symbol | Measured `NSString *` Value | Purpose |
| :--- | :--- | :--- |
| `kCAContextPortName` | `@"port_name"` | Custom Mach bootstrap service name string (overrides `"com.apple.CARenderServer"`). |
| `kCAContextPortNumber` | `@"port_number"` | `NSNumber` (`uint32_t` `mach_port_t` send right) to `CARenderServer` port, bypassing `bootstrap_look_up`. |
| `kCAContextClientPortNumber` | `@"client_port_number"` | Explicit client port override. |
| `kCAContextDisplayId` / `DisplayName` | `@"displayId"` / `@"displayName"` | Target display binding. |
| `kCAContextDisplayable` | `@"displayable"` | Boolean displayable flag. |
| `kCAContextCIFilterBehavior` | `@"CIFilterBehavior"` | Filter evaluation mode (e.g. `@"ignore"`). |
| `kCAContextIgnoresHitTest` | `@"ignoresHitTest"` | Excludes remote context from server hit-testing. |
| `kCAContextSecure` / `CanBeObscured` / `CanZombify` | `@"secure"` / `@"canBeObscured"` / `@"canZombify"` | Security & occlusion flags. |

### 3.2 Measured `CAContext` ↔ `CARenderServer` Mach MIG Wire Protocol

By connecting real `QuartzCore.framework` (`+[CAContext remoteContextWithOptions:@{ kCAContextPortNumber: @(srv) }]`) across `fork()` to an instrumented Mach port-set receiver (`probe_xproc_mach` `PART B`), and cross-checking against the un-sandboxed `NSWindow` trace in `tools/tests/skylight-probe2/host-trace.txt`, every `40xxx` MIG message ID and port-right transition is pinned:

| MIG Req -> Rep | Target Port | Size (Req -> Rep) | `msgh_bits` (Req) | Exact Proven Operation & Wire Layout |
| :--- | :--- | :--- | :--- | :--- |
| **`40202 -> 40302`** | `CARenderServer` service port | `108 B -> 120 B` | `0x80001112` (Complex, `COPY_SEND` / `MOVE_SEND`, `MAKE_SEND_ONCE` reply) | **`CAContext` / Connection Registration**:<br>**Req (`108 B`)**: `24 B` hdr + `dcnt = 5` (`+24`): `d[0..1]` two client notify ports (`disp = 17` `MOVE_SEND` from `QuartzCore`, `disp = 19` `COPY_SEND` from `SkyLight`), `d[2..3]` null ports (`0x0`), `d[4]` `OOL` descriptor (`type = 1`) carrying a **`bplist00`**-encoded `options` dictionary (`61 B` in probe), plus `16 B` inline trailer (`{0, 1, 0, plist_len}`).<br>**Rep (`120 B`)**: `24 B` hdr + `dcnt = 2` (`+24`): `d[0]` = **`conn_a`** (`MAKE_SEND` -> `0x11` `MOVE_SEND` in reply, primary per-context commit/RPC port!), `d[1]` = **`conn_b`** (secondary port), `+52`: `0x00000000`, `+56`: `0x00000001` (NDR), **`+60` (`0x3c`): `uint32_t contextId`** (verified: server wrote `0xCAFE1234`, client `ctx.contextId` read `0xcafe1234`), `+64`: `0xa9`, `+68`: `0`, `+72`: `0x25` (`37`), `+76..+112`: 36-char ASCII UUID + NUL, `+113..+119`: zero pad. |
| **`40253 -> 40353`** | `CARenderServer` service port | `24 B -> 40 B` | `0x00001112` | Post-register `CAContext` capability query 1 (header-only `24 B` req; `SkyLight` main-connection init uses sibling ID `40254 -> 40354`). |
| **`40272 -> 40372`** | `CARenderServer` service port | `24 B -> 48 B` | `0x00001112` | Post-register `CAContext` capability query 2 (header-only `24 B` req; `SkyLight` main-connection init uses sibling ID `40273 -> 40373`). |
| **`40208 -> 40308`** | `conn_a` (`40302` `d[0]`) or service port | `24 B -> 56 B` | `0x00001112` | **`-[CAContext createFencePort]`** (resolves `skylight-mig.md` `40208` `INFO_NEEDED`):<br>**Req (`24 B`)**: header-only.<br>**Rep (`56 B`)**: Complex, `dcnt = 1` (`+24`), `d[0]` = fresh server-allocated receive port exported with `MAKE_SEND` (`12 B` at `+28..+39`), `+40`: `0`, `+44`: `1` (NDR), `+48`: monotonic fence counter, `+52`: `0xa9`. |
| **`40209 -> 40309`** | `conn_a` (`40302` `d[0]`) | `84 B -> 112 B` | `0x80001112` (Complex) | **Fence & Context Sync Handshake** (fired on `[CATransaction flush]` whenever `-setFencePort:` or `-setFence:count:` was armed, and on `NSWindow` order-front/resize; resolves `skylight-mig.md` `40209` `INFO_NEEDED`):<br>**Req (`84 B` on `arm64`)**: `24 B` hdr + `dcnt = 2` (`+24`):<br>• `d[0]` (`+28..+43`, `16 B` `mach_msg_ool_ports_descriptor_t`): `type = 2` (`OOL_PORTS`), **`disposition = 17` (`MACH_MSG_TYPE_MOVE_SEND`)**, `count = 2` (or `3` on `NSWindow`), `address` -> `[ool_port[0] = vended_fence_port, ool_port[1] = client_notify_port]`.<br>• `d[1]` (`+44..+59`, `16 B` `mach_msg_ool_descriptor_t`): `type = 1` (`OOL`), `size = 12` (or `20`), payload = **`{ contextId, contextId, 0 }`** (`cafe1234 cafe1234 00000000`).<br>• Inline tail (`+60..+83`, `24 B`): `00000000 00000001 00000001 00000002 00000003 00000000`.<br>**Rep (`112 B`)**: MIG reply (`status = 0`; in full WindowServer trace carries 2 OOL + 2 port descriptors). |
| **`40211 -> 40311`** | `conn_a` (`40302` `d[0]`) | `24 B -> 40 B` | `0x00001112` | **`-[CAContext createSlot]`**:<br>**Req (`24 B`)**: header-only.<br>**Rep (`40 B`)**: `24 B` hdr + `8 B` `NDR_record` + `4 B` `RetCode = 0` (`+32`) + **`4 B` `uint32_t slotId` (`+36`)** (verified: server wrote `0x42`, `[ctx createSlot]` returned `0x42`). |
| **`40002`** *(one-way)* | `conn_a` (`40302` `d[0]`) | `72..368+ B -> 0 B` | `0x00001100` (or `0x80001100` w/ ports) | **`CARender` Layer-Tree Commit / Slot Delete / Context Invalidate**:<br>• **Standard layer commit (`[CATransaction flush]`)**: `24 B` hdr (`reply = 0`) + `+24`: `0x00000000` + `+28`: `0x00000001` + **`+32` (`0x20`): `uint32_t contextId`** (`0xcafe1234`) + binary `CARender` layer encoder stream (layer bounds/position IEEE-754 `double`s, RGBA floats, property atoms e.g. `"opacity"`). When layers reference `IOSurface`s / Mach port attachments, `msgh_bits` sets `MACH_MSGH_BITS_COMPLEX` (`0x80001100`) and prepends Mach port descriptors before the `{1, contextId, ...}` body. Increments client `ctx.commitId` (`0 -> 1 -> 2`).<br>• **`-[CAContext invalidate]`**: sends `232 B` complex `40002` with `dcnt = 1`, `d[0]` = `MAKE_SEND_ONCE` (`disp = 18`) barrier port + teardown opcode stream. |
| **`40004`** *(one-way)* | `conn_a` (`0xa103` & main `0x2803`) | `72 B` / `1964 B -> 0 B` | `0x80130013` (Complex, `1` `COPY_SEND` port) | **`SLSTransaction` (`"SLSTxn"`) Commit Batch** (observed in `host-trace.txt` lines 387–393): `dcnt = 1` (`COPY_SEND` port `0xfd13`), inline `+40`: `0x00000003`, **`+44`: `uint32_t contextId`** (`0x25d29d88` on window context port; `0x918768b8` on main connection port with `"SLSID"` / `"SLSTxn"` binary payload). |
| **`40005`** *(one-way)* | Window `conn_a` (`0xa103`) | `92 B -> 0 B` | `0x80130013` (Complex, `dcnt = 5`) | **Backing Port / Surface Attachment Batch** (observed in `host-trace.txt` line 385 immediately before `40004` during `NSWindow` order-front): `1` `OOL` descriptor + `4` `MACH_MSG_TYPE_COPY_SEND` (`00130000`) Mach port descriptors sent directly to the window's `CAContext` session port (`0xa103`). |

### 3.3 Exact `createFencePort` Dual-Send-Right Ownership Contract

Isolated cross-process measurement in `probe_xproc_mach` (`PART B`) uncovered a subtle send-right reference-count invariant in `QuartzCore` that any compatible `CAContext` implementation must preserve to avoid leaking rights or tripping `EXC_GUARD`:

1. **Server Vending (`40208 -> 40308`)**: Server allocates a fresh receive right (`RECV = 1, SEND = 0`) and returns `1` send right in `40308` (`MACH_MSG_TYPE_MAKE_SEND`).
2. **Client `+1` Internal Retain (`SEND = 2`)**: Before `-[CAContext createFencePort]` returns to its caller, `QuartzCore` calls `mach_port_mod_refs(mach_task_self(), fp, MACH_PORT_RIGHT_SEND, +1)`, so `mach_port_get_refs` in the client immediately after `[ctx createFencePort]` reports **`SEND = 2, RECV = 0`** (`type = 0x10000`).
3. **Staging (`-setFencePort:` / `-setFence:count:`)**: Client `urefs` remains **`SEND = 2`** before flush.
4. **Commit Consumption (`40209` `MOVE_SEND` -> `SEND = 1`)**: During `[CATransaction flush]`, `QuartzCore` packs `fp` into `40209`'s `OOL_PORTS` descriptor with **`disposition = 17` (`MACH_MSG_TYPE_MOVE_SEND`)**. The kernel consumes `QuartzCore`'s internal send right during `mach_msg`, dropping the client's `urefs` from **`2 -> 1`**.
5. **Caller Deallocation (`SEND = 0`)**: The caller still owns its single returned send right (`SEND = 1`) and calls `mach_port_deallocate(mach_task_self(), fp)`, cleanly dropping client `urefs` **`1 -> 0`** (`kr = 15` `KERN_INVALID_NAME`). Once the server finishes rendering the fenced commit, the server destroys its receive right (or releases the transferred send right), completing the fence lifecycle.

### 3.4 Minimal Offscreen `NSWindow` ↔ `CAContext` / `SkyLight` Runtime Sequence

Combining the live `40xxx` MIG decode above with the un-sandboxed `macOS 26.0` (`25A354`) AppKit trace (`tools/tests/skylight-probe2/host-trace.txt` lines `5-420`, `window1-A`) and `SkyLight.tbd` surface/transaction exports documents the exact runtime sequence executed by AppKit when realizing and drawing a buffered `NSWindow`:

```text
Phase 1 — Main Connection Bootstrap (once per process, SLSMainConnectionID):
  1. bootstrap_look_up("com.apple.CARenderServer") -> service_port
  2. MIG 40202 (108B, 2 COPY_SEND client event/notify ports + empty/init OOL)
     <- MIG 40302 (120B): main_conn_a (0x2803), main_conn_b (0x2703), main_cid_ctx (0x918768b8), UUID
  3. MIG 40254 (24B -> 40B) & MIG 40273 (24B -> 48B) on service_port
  4. SLSGetEventPort(main_cid, &ev_port) -> returns local receive right for client[0]

Phase 2 — NSWindow Allocation (-[NSWindow initWithContentRect:styleMask:backing:Buffered defer:NO]):
  5. MIG 40208 -> 40308: acquires fence port (0x880b)
  6. CGSNewWindowWithOpaqueShape(main_cid, backing=5, ...) -> allocates server CGSWindowID (wid = 0xa2b)
  7. Per-Window CAContext Registration:
     MIG 40202 (108B to service_port, OOL bplist00 window CAContext options, size 0x7e = 126B)
     <- MIG 40302 (120B): win_conn_a (0xa103), win_conn_b (0xa003), win_contextId (0x25d29d88), UUID
  8. CGSNewRegionWithRect -> window shape / structural region initialization

Phase 3 — Layer Tree Backing, Surface Binding & First Display / Order-Front:
  9. AppKit attaches NSWindow root backing CALayer (_NSWindowTransformLayer / NSNextStepFrame layer)
     to the window's CAContext (win_contextId = 0x25d29d88); view rasterization / layer contents
     populate IOSurface backing buffer(s).
 10. MIG 40209 (84B to main_conn_a) <- MIG 40309 (112B): synchronizes OOL_PORTS (MOVE_SEND) fences.
 11. MIG 40005 (92B to win_conn_a = 0xa103): transfers 4 COPY_SEND backing/IOSurface Mach ports + 1 OOL desc.
 12. MIG 40004 (72B to win_conn_a carrying win_contextId = 0x25d29d88, then 1964B "SLSTxn"/"SLSID" batch
     to main_conn_a carrying main_cid_ctx = 0x918768b8): commits SLSTransaction binding wid (0xa2b),
     window geometry/order, and win_contextId (0x25d29d88).
 13. MIG 40002 (one-way to win_conn_a = 0xa103, word[8] = win_contextId = 0x25d29d88): commits serialized
     CALayer tree to CARenderServer; ctx.commitId advances monotonically on each subsequent display flush.
```

#### Direct `SLSSurface` / `SLSTransaction` Binding Entry Points (`SkyLight.tbd`)

For non-`NSWindow` clients (such as Metal `CAMetalLayer`, OpenGL `NSOpenGLContext`, WebKit/Chromium out-of-process GPU compositors, and raw `SkyLight` clients), `SkyLight.framework` exports two surface-binding families (re-exported under `CGS*` aliases by `CoreGraphics.framework`):

1. **Immediate Window-Surface API**:
   - `SLSAddSurface(cid, wid, &outSurfaceID)` -> allocates a per-window `CGSSurfaceID`.
   - `SLSSetSurfaceBounds(cid, wid, sid, CGRect)` / `SLSGetSurfaceBounds(cid, wid, sid, &outRect)`.
   - `SLSBindSurface(cid, wid, sid, x, y, machPort_or_contextID)` / `SLSGetSurfaceBinding(cid, wid, sid, &outBinding)`.
   - `SLSOrderSurface(cid, wid, sid, mode, otherSid)` (`1` = above, `-1` = below, `0` = out).
   - `SLSFlushSurface(cid, wid, sid, param)` / `SLSFlushSurfaceWithOptions(cid, wid, sid, ...)`.
2. **Transactional Window-Surface API (`SLSTransaction*`, serialized into `40004` `"SLSTxn"` batches)**:
   - `SLSTransactionCreate(cid)` -> `SLSTransactionBindSurface` / `SLSTransactionSetSurfaceBounds` / `SLSTransactionOrderSurface` / `SLSTransactionOrderWindow` -> `SLSTransactionCommit(txn, syncFlags)`.

---

## 4. Remaining `INFO_NEEDED` Boundaries

Per `AGENTS.md`, the following items were blocked by Seatbelt IPC restrictions (`BOOTSTRAP_NOT_PRIVILEGED = 1100` on `com.apple.CARenderServer` and `kIOReturnNotPermitted = 0xe00002e2` on `IOSurfaceRoot`) during this sandboxed session and are recorded explicitly rather than guessed:

1. **`INFO_NEEDED: Raw Mach message header & payload delivered on SLSGetEventPort`**: Whether `com.apple.WindowServer` embeds the `248`-byte `SLSEventRecord` inline inside the Mach message received on `SLSGetEventPort` (parsed directly by `SLSGetNextEventRecordFromMessage` / `SLSExtractEventRecordsFromMessage`) or sends a 24-byte `msgh_id = 0` wakeup followed by a connection-port MIG pull when `SLSGetNextEventRecord(cid, outRec)` is invoked (`sources tried: dlsym export audit proving SLSGetNextEventRecordFromMessage & SLSExtractEventRecordsFromMessage exist; direct mach_msg receive on SLSGetEventPort blocked in Seatbelt with cid=0`).
2. **`INFO_NEEDED: Internal binary opcode schema of 40002 (CARender layer stream) and 40004 ("SLSTxn" / "SLSID" stream)`**: Header offsets (`+28 = 1`, `+32 = contextId` in `40002`; `+44 = contextId` and `"SLSID"`/`"SLSTxn"` keys in `40004`) are proven from live wire captures, while full per-opcode tag numbers remain unparsed (`EdenOS` uses clean-room `CARenderProto.h` `50101..50114` between its own `QuartzCore`/`SkyLight` and `SkyLightServer`).
3. **`INFO_NEEDED: Exact return value written by SLSGetSurfaceBinding / SLSGetSurfaceFrontBufferID`**: Requires an un-sandboxed terminal run of `SLSAddSurface` + `SLSBindSurface` against live `com.apple.CARenderServer` (`sources tried: SkyLight.tbd export audit, Seatbelt-blocked SLSNewWindow`).
