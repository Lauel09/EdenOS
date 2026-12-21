# CoreMIDI, AudioUnit v2/v3 (`AUAudioUnit`) Plugin Hosting, & CoreAudioKit — Upstream-First Dual-Arch Architecture

- **Track:** Research Track #30 (READ-ONLY Architecture & Upstream Evaluation)
- **Target Repo:** `/Users/ariya/eden-os/EdenOS`
- **Architectures:** `arm64` (Apple Silicon / QEMU HVF) + `amd64` (`x86_64`, QEMU TCG `-mno-avx -mno-avx2`)
- **Date:** 2026-12-21
- **Status:** Architecture Specification Ready for Director Promotion to `Docs/fleet/ROADMAP.md`
- **Policy Compliance:** 100% Zero-GPL / Zero-AGPL; Upstream-First; FREEDOM Policy (no code-signing, notarization, or hardened-runtime plugin blocks)

---

## Executive Summary

EdenOS's Stage 5 media pipeline (`P8-MEDIA-1..3`) establishes a lock-free, real-time `coreaudiod` Mach-IPC daemon, a multi-client `CoreAudio.framework`, and a lock-free built-in `AudioToolbox.framework` (`DefaultOutput`, `SystemOutput`, `HALOutput`, `GenericOutput`, `MultiChannelMixer`, `AUConverter`, `AUVarispeed`). However, unmodified macOS music-production apps, DAWs, synthesizers, notation editors, and browser WebMIDI clients (JUCE apps/plugins, Reaper, MuseScore, Audacity, SuperCollider, Vital/Surge XT, Electron/WebKit WebMIDI) still cannot launch or function because four core layers are missing:

1. **`CoreMIDI.framework` + `MIDIServer` (absent):** No timestamped (`mach_absolute_time()`) MIDI 1.0 (`MIDIPacketList`) or MIDI 2.0 Universal MIDI Packet (`MIDIEventList` / UMP) routing, no virtual inter-app IAC endpoints, no USB-MIDI class transport (`bInterfaceClass == 0x01`, `bInterfaceSubClass == 0x03`), and no Bonjour Network RTP-MIDI (`RFC 6295` / `_apple-midi._udp`).
2. **`AudioUnit.framework` + Dynamic `.component` (AUv2) & `.appex` (AUv3) Hosting (absent):** `Frameworks/AudioToolbox/AudioUnit.c` uses a static 7-entry `g_builtin_components[]` table (`AudioUnit.c:40-76`) with no `AudioComponentRegister`, no `CFBundle`/`dlopen` `.component` scanner, no `AudioComponentPlugInInterface` dispatch, no `AUAudioUnit` / `AUParameterTree` / `AUAudioUnitBusArray` Objective-C ABI, no out-of-process `.appex` crash-isolated audio IPC, and no standalone `AudioUnit.framework` re-export shim.
3. **Built-in General MIDI / SoundFont2 Synthesizer (absent):** Neither `kAudioUnitSubType_DLSSynth` (`'dls '`), `kAudioUnitSubType_Sampler` (`'samp'`), `MusicDeviceMIDIEvent`, `AVAudioUnitSampler`, nor `AVMIDIPlayer` exists, leaving macOS MIDI apps silent out of the box.
4. **`CoreAudioKit.framework` (absent):** No `AUGenericView` / `AUGenericViewController`, no `AUViewController` plugin UI embedding, and no `CANetworkBrowserWindowController` / `CABTLEMIDIWindowController` Harmony Light/Dark UI.

This memo documents an evidence-backed, **100% permissive upstream-first** architecture (`AM_MIDI2.0Lib` `MIT`, `TinySoundFont` `MIT`, `MS Basic` / `FluidR3_GM` `MIT` GM soundbank, plus in-tree `coreaudiod`, `libxpc`, `mDNSResponder`, and `EdenXHCIUSBBus`), decomposed into **four cleanly file-disjoint work packages (`P8-MIDI-1` .. `P8-MIDI-4`)** with host-first ABI parity checks and dual-arch (`arm64` HVF + `amd64` TCG) QEMU verification gates.

---

## 1. Current EdenOS Codebase & Dependency Audit (`file:line` Inventory)

### 1.1 Existing Frameworks & Services Inventory

| Subsystem | Current Path(s) | Status & Exact Findings (`file:line`) |
|---|---|---|
| **`CoreAudio.framework`** | `Frameworks/CoreAudio/{AudioHardware.c,HALEngine.c,CoreAudio.h,AudioHardware.h,Makefile}` | **Present (`P8-MEDIA-2`).** Mach IPC client (`com.apple.audio.audiohald`) with lock-free RT `IOProc` engine; installs to `/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio` (`Makefile:4-7,23-28`, `current_version 5.0`, `compatibility_version 1.0`). |
| **`coreaudiod`** | `Services/coreaudiod/{coreaudiod.c,coreaudiod_mixer.c,coreaudiod_pll.c,coreaudiod_plugin.c,coreaudiod_proto.h}` | **Present (`P8-MEDIA-2`).** Multi-client LaunchDaemon with XNU `THREAD_TIME_CONSTRAINT_POLICY`, `mach_vm_remap` SPSC client rings, 2nd-order PLL clock tracker, and `AudioServerPlugIn` C-COM host. Reusable blueprint for `MIDIServer` RT rings and `AUAudioUnit` out-of-process audio IPC. |
| **`AudioToolbox.framework`** | `Frameworks/AudioToolbox/{AudioUnit.c,AudioToolbox.h,AudioComponent.h,AudioUnit.h,AudioQueue.c,AudioConverter.c,AudioFile.c,ExtAudioFile.c,FFmpegBridge.c,Makefile}` | **Present (`P8-MEDIA-3`), built-in AUv2 subset only.** `AudioComponent.h:4` and `AudioUnit.h:4` are 5-line umbrella forwards to `<AudioToolbox/AudioToolbox.h>`. Dynamically links shared LGPL `libav*` + BSD `libspeexdsp`/`libsamplerate`/`libopus` + Apache-2.0 `libalac` (`Makefile:25-29`). |
| **`AVFoundation.framework`** | `Frameworks/AVFoundation/{AVAudio.m,AVAudioEngine.h,AVAudioBuffer.h,AVAudioFile.h,AVAudioFormat.h,AVAudioPlayer.h}` | **Present (`P8-MEDIA-3`), basic `AVAudioEngine` only.** `AVAudio.m` implements `AVAudioFormat` (`:97`), `AVAudioBuffer` (`:221`), `AVAudioPCMBuffer` (`:240`), `AVAudioFile` (`:327`), `AVAudioPlayer` (`:644`), `AVAudioTime` (`:1037`), `AVAudioNode` (`:1146`), `AVAudioIONode` (`:1270`), `AVAudioOutputNode` (`:1274`), `AVAudioInputNode` (`:1279`), `AVAudioMixerNode` (`:1347`), `AVAudioPlayerNode` (`:1382`), and `AVAudioEngine` (`:1657`). **Missing:** `AVAudioUnit`, `AVAudioUnitComponent`, `AVAudioUnitComponentManager`, `AVAudioUnitEffect`, `AVAudioUnitMIDIInstrument`, `AVAudioUnitSampler`, `AVMIDIPlayer`. |
| **`AudioUnit.framework`** | *(absent from `Frameworks/`)* | **Missing.** Zero matches across `Frameworks/`, `SysApps/`, `Services/`, and `tools/`. Any macOS binary linked with `-framework AudioUnit` fails dyld load immediately. |
| **`CoreMIDI.framework`** | *(absent from `Frameworks/`)* | **Missing.** Zero matches across the repository. No `MIDIServer` daemon in `Services/` or `SysApps/`. |
| **`CoreAudioKit.framework`** | *(absent from `Frameworks/`)* | **Missing.** Zero matches across the repository. |
| **`Frameworks/Makefile`** | `Frameworks/Makefile:9-33` | Does not yet list `CoreAudio`, `AudioToolbox`, `AudioUnit`, `CoreMIDI`, or `CoreAudioKit` in the top-level `SUBDIR` chain (built via individual targets / `FMWK_SUBDIR`). |

### 1.2 Detailed Audit of `Frameworks/AudioToolbox/AudioUnit.c` & `AudioToolbox.h`

Inspection of `Frameworks/AudioToolbox/AudioUnit.c` (1,725+ lines) and `Frameworks/AudioToolbox/AudioToolbox.h` reveals exact gaps blocking third-party plugins and MIDI instruments:

1. **Static-only `AudioComponent` Registry (`AudioUnit.c:34-115`):**
   - `struct OpaqueAudioComponent` (`AudioUnit.c:34-38`) stores only `{ desc, name, version }` — no bundle path, no `AudioComponentFactoryFunction`, no `CFBundleRef`, and no AUv3 extension identifier.
   - `g_builtin_components[]` (`AudioUnit.c:40-76`) hardcodes exactly 7 Apple built-in units: `AUDefaultOutput`, `AUSystemOutput`, `AUHAL`, `AUGenericOutput`, `AUMultiChannelMixer`, `AUConverter`, and `AUVarispeed`.
   - `AudioComponentFindNext()` (`AudioUnit.c:93-107`) performs pointer arithmetic `inComponent - g_builtin_components` against that static array; it cannot traverse dynamically registered or filesystem-discovered `.component`/`.appex` plugins.
   - **Missing C APIs:** `AudioComponentRegister`, `AudioComponentInstantiate` (async), `AudioComponentInstanceCanDo`, `AudioComponentCopyConfigurationInfo`, `AudioComponentValidate` / `AudioComponentValidateWithResults`, `AudioUnitAddPropertyListener` / `AudioUnitRemovePropertyListenerWithUserData`, `AudioUnitScheduleParameters`, `AudioUnitProcess`, `AudioUnitProcessMultiple`, `AudioUnitComplexRender`, `MusicDeviceMIDIEvent`, `MusicDeviceSysEx`, `MusicDeviceStartNote`, `MusicDeviceStopNote`, `MusicDevicePrepareInstrument`, `MusicDeviceReleaseInstrument`, and `AUMIDIController*`.
2. **Hardcoded Unit Instantiation & Render Dispatch (`AudioUnit.c:483-547, 1022-1254`):**
   - `AudioComponentInstanceNew()` (`AudioUnit.c:483-547`) allocates a fixed `struct ComponentInstanceRecord` and branches only on `au_is_output_unit` / `au_is_mixer_unit` / `au_is_converter_unit` / `au_is_varispeed_unit` (`AudioUnit.c:230-252`). There is no `AudioComponentPlugInInterface *` vtable dispatch (`Open`/`Close`/`Lookup`) for external `.component` plugins.
   - `AudioToolbox.h:465-483` defines only `kAudioUnitType_Output` (`'auou'`), `kAudioUnitType_FormatConverter` (`'aufc'`), and `kAudioUnitType_Mixer` (`'aumx'`). Missing FourCCs: `kAudioUnitType_MusicDevice` (`'aumu'`), `kAudioUnitType_MusicEffect` (`'aumf'`), `kAudioUnitType_Effect` (`'aufx'`), `kAudioUnitType_Generator` (`'augn'`), `kAudioUnitType_Panner` (`'aupn'`), `kAudioUnitSubType_DLSSynth` (`'dls '`), `kAudioUnitSubType_Sampler` (`'samp'`), and `kAudioUnitSubType_MIDISynth` (`'msyn'`).
3. **Missing `AUAudioUnit` v3 Objective-C/Swift Surface:**
   - Zero Objective-C classes exist in `Frameworks/AudioToolbox/` (`Makefile:3` compiles only `.c` files). Missing: `AUAudioUnit`, `AUAudioUnitBus`, `AUAudioUnitBusArray`, `AUAudioUnitPreset`, `AUAudioUnitV2Bridge`, `AUParameterNode`, `AUParameter`, `AUParameterGroup`, `AUParameterTree`, `AUHostExtensionContext`, `AURemoteExtensionContext`.

### 1.3 Audit of `Kernel/Extensions/EdenXHCIPort/` & Composition with `P8-AUTH-2`

Inspecting `Kernel/Extensions/EdenXHCIPort/` proves that USB-MIDI (`bInterfaceClass == 0x01`, `bInterfaceSubClass == 0x03`, Bulk-IN + Bulk-OUT 4-byte USB-MIDI Event Packets) can be implemented with **zero file overlap** against `P8-AUTH-2`:

- **Current `EdenXHCIPort` Scope Limit (`EdenXHCIPort.h:202-219`, `EdenXHCIPort.cpp:1485-1542`):** `SlotResources` currently holds only a single `bulkInRing` + `bulkOutRing` pair per slot (`EdenXHCIPort.h:210-217`), and `configureInterruptInEndpoint()` (`EdenXHCIPort.cpp:1542`) reuses `bulkInRing`.
- **Generic USB Device Publishing Already Exists (`EdenXHCIPort.cpp:2130-2156`, `EdenXHCIUSBBus.h:8-22`):** For any USB device that `EdenXHCIPort::enumerateSlotDevice()` (`EdenXHCIPort.cpp:1962`) does not special-case as a hub or Mass Storage (`MSC`), `EdenXHCIPort` already attaches a generic `IOUSBDevice` (`EdenXHCIPort.cpp:2130-2156`) backed by `EdenXHCIUSBBus` (`IOUSBController` subclass implementing `UIMOpenPipe`, `UIMClosePipe`, `UIMAbortPipe`, `UIMClearPipeStall`, `UIMDeviceRequest`, `UIMReadWrite` in `EdenXHCIUSBBus.h:35-44`) and lets `IOUSBCompositeDriver` call `SetConfiguration()` and publish per-interface `IOUSBInterface` nubs!
- **Clean Composition with `P8-AUTH-2` (`Docs/fleet/ROADMAP.md:508`):** `P8-AUTH-2` owns `Kernel/Extensions/EdenXHCIPort/{EdenXHCIPort.{h,cpp},EdenXHCIUSBBus.{h,cpp},EdenXHCIHID.{h,cpp}}` and replaces the single `bulkInRing`/`bulkOutRing` pair with per-DCI transfer rings (`fEpRings[64][32]`), removing all aliasing between bulk and interrupt endpoints on composite USB audio+MIDI devices (e.g., USB audio interfaces that expose both `AudioControl`/`AudioStreaming` and `MIDIStreaming` interfaces in one slot).
- **Zero-Collision USB-MIDI Design:** By placing our USB-MIDI class driver in a **separate IOKit kext** (`Kernel/Extensions/IOUSBHostMIDI/`) matching IOKit `IOUSBInterface` nubs with `bInterfaceClass == 0x01` (Audio) and `bInterfaceSubClass == 0x03` (MIDIStreaming) — exposing `/dev/edenmidiN` (or an `IOUserClient` / Mach port to `MIDIServer`) — we touch **zero files** in `Kernel/Extensions/EdenXHCIPort/` and inherit `P8-AUTH-2`'s multi-endpoint per-DCI rings automatically.

### 1.4 Cross-Track `ROADMAP.md` Dependency Map

| Upstream Track (`Docs/fleet/ROADMAP.md`) | Exact Owned Paths | What Track #30 Reuses (Zero Duplication) |
|---|---|---|
| **`P8-MEDIA-2`** (`ROADMAP.md:354`) | `Services/coreaudiod/**`, `Frameworks/CoreAudio/**` | `coreaudiod` RT HAL (`THREAD_TIME_CONSTRAINT_POLICY`, `mach_vm_remap` SPSC rings) for `AudioUnit` output & `AVAudioEngine`. |
| **`P8-MEDIA-3`** (`ROADMAP.md:355`) | `Frameworks/{AudioToolbox,CoreMedia}/**`, `Frameworks/AVFoundation/AVAudio*` | Lock-free `AudioUnit.c`, `AUGraph`, `AVAudioEngine`, `libsamplerate`. Track #30's `P8-MIDI-3` depends on `P8-MEDIA-3` + `P8-GAME-3` completing first. |
| **`P8-GAME-3`** (`ROADMAP.md:469`) | `Frameworks/AudioToolbox/AUSpatialMixer.c`, `Frameworks/AVFoundation/AVAudioEnvironmentNode.*` | Spatial mixer built-in component; `P8-MIDI-3` preserves its registration cleanly via `AudioComponentRegister`. |
| **`P8-APP-2`** (`ROADMAP.md:417`) | `Libraries/Libsystem/libxpc/**`, `BSD/sbin/launchd/b14xpc.c`, `Frameworks/Foundation/NSXPC*` | Out-of-band Mach port / `XPC_TYPE_SHMEM` passing + `NSXPCConnection` + `.appex` on-demand spawning for out-of-process AUv3 plugins. |
| **`P8-NET-2`** (`ROADMAP.md:372`) | `SysApps/mDNSResponder/**`, `Frameworks/Foundation/NSNetService/**` | `libdns_sd` / `NSNetService` for advertising & browsing `_apple-midi._udp` Bonjour RTP-MIDI sessions. |
| **`P8-AUTH-2`** (`ROADMAP.md:508`) | `Kernel/Extensions/EdenXHCIPort/**` | Per-DCI xHCI transfer rings (`fEpRings[64][32]`) enabling composite USB Audio+MIDI devices over `EdenXHCIUSBBus`. |

---

## 2. Host macOS SDK `.tbd` & Closed-Source Architecture Analysis

All metadata, symbol tables, and struct layouts below were inspected directly from `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk` on host macOS and verified with `clang -arch arm64` and `clang -arch x86_64`.

### 2.1 Framework `.tbd` Topology, Install Names, Versions, & Re-Exports

| Framework | Exact Host SDK `install-name` | `current-version` / `compat` | Re-export Topology | Key Exported C / ObjC Symbols |
|---|---|---|---|---|
| **`CoreMIDI.framework`** | `/System/Library/Frameworks/CoreMIDI.framework/Versions/A/CoreMIDI` | `69` / `1.0` | Standalone (links `CoreFoundation`, `Foundation`, `IOKit`) | C APIs: `MIDIClientCreate{,WithBlock}`, `MIDIClientDispose`, `MIDIInputPortCreate{,WithBlock,WithProtocol}`, `MIDIOutputPortCreate`, `MIDISourceCreate{,WithProtocol}`, `MIDIDestinationCreate{,WithProtocol}`, `MIDIPortConnectSource`, `MIDIPortDisconnectSource`, `MIDISend`, `MIDISendEventList`, `MIDIReceived`, `MIDIReceivedEventList`, `MIDISendSysex`, `MIDISendUMPSysex`, `MIDIPacketList{Init,Add}`, `MIDIEventList{Init,Add,ForEachEvent}`, `MIDIGetNumberOf{Devices,Sources,Destinations}`, `MIDIGet{Device,Source,Destination}`, `MIDIObject{Get,Set}{Integer,String,Data,Dictionary}Property`, `MIDIObjectFindByUniqueID`, `MIDIFlushOutput`, `MIDIRestart`, `MIDIThruConnection*`, `kMIDIProperty*`.<br>ObjC classes: `MIDINetworkSession`, `MIDINetworkHost`, `MIDINetworkConnection`, `MIDIUMPEndpoint`, `MIDIUMPEndpointManager`, `MIDIUMPFunctionBlock`, `MIDICIDevice`, `MIDICIDeviceManager`, `MIDICIProfile`, `MIDICISession`, `BLEMIDIAccessor`. |
| **`AudioUnit.framework`** | `/System/Library/Frameworks/AudioUnit.framework/Versions/A/AudioUnit` | `1.0` / `1.0` | **Re-export shim** (`AudioUnit.tbd:152-177`) re-exporting all `AudioComponent*`, `AudioUnit*`, `AudioOutputUnit*`, `AudioCodec*`, and `MusicDevice*` symbols from `AudioToolbox`! | Exact 46 re-exported C symbols (`_AudioComponentFindNext`, `_AudioComponentCount`, `_AudioComponentCopyName`, `_AudioComponentGetDescription`, `_AudioComponentGetVersion`, `_AudioComponentInstanceNew`, `_AudioComponentInstanceDispose`, `_AudioComponentInstanceGetComponent`, `_AudioComponentInstanceCanDo`, `_AudioComponentRegister`, `_AudioOutputUnitStart`, `_AudioOutputUnitStop`, `_AudioUnitInitialize`, `_AudioUnitUninitialize`, `_AudioUnitGetPropertyInfo`, `_AudioUnitGetProperty`, `_AudioUnitSetProperty`, `_AudioUnitAddPropertyListener`, `_AudioUnitRemovePropertyListenerWithUserData`, `_AudioUnitAddRenderNotify`, `_AudioUnitRemoveRenderNotify`, `_AudioUnitGetParameter`, `_AudioUnitSetParameter`, `_AudioUnitScheduleParameters`, `_AudioUnitRender`, `_AudioUnitProcess`, `_AudioUnitProcessMultiple`, `_AudioUnitComplexRender`, `_AudioUnitReset`, `_MusicDeviceMIDIEvent`, `_MusicDeviceSysEx`, `_MusicDeviceStartNote`, `_MusicDeviceStopNote`, `_MusicDevicePrepareInstrument`, `_MusicDeviceReleaseInstrument`, `_AudioCodec*`). On EdenOS, `AudioUnit.framework` MUST link `-Wl,-reexport_framework,AudioToolbox` so binaries linked against `-framework AudioUnit` resolve identically with zero symbol duplication. |
| **`AudioToolbox.framework`** | `/System/Library/Frameworks/AudioToolbox.framework/Versions/A/AudioToolbox` | `1000` / `1.0` | Re-exports `PrivateFrameworks/AudioToolboxCore.framework` (`AudioToolbox.tbd:8-11`), which owns the `AUAudioUnit` / `AUParameter*` ObjC classes (`AudioToolboxCore.tbd:871-877`). On EdenOS, exporting those ObjC classes directly from `AudioToolbox.framework` (and optionally providing a thin `AudioToolboxCore` re-export stub if needed) satisfies all public macOS binaries. | C APIs: `AudioComponent*`, `AudioUnit*`, `AUGraph*`, `MusicDevice*`, `AUMIDIController*`, `AUParameterSet`, `AUParameterListenerNotify`, `AUParameterFormatValue`, `AUParameterValue{From,To}Linear`.<br>ObjC classes (`AudioToolboxCore.tbd:871-877`): `AUAudioUnit`, `AUAudioUnitBus`, `AUAudioUnitBusArray`, `AUAudioUnitPreset`, `AUAudioUnitV2Bridge`, `AUParameterNode`, `AUParameter`, `AUParameterGroup`, `AUParameterTree`, `AUHostExtensionContext`, `AURemoteExtensionContext`, `AudioComponentRegistrar`. |
| **`CoreAudioKit.framework`** | `/System/Library/Frameworks/CoreAudioKit.framework/Versions/A/CoreAudioKit` | `1.0` / `1.0` | Standalone (links `AppKit`, `AudioToolbox`, `CoreMIDI`, `Foundation`) | ObjC classes (`CoreAudioKit.tbd:58-67`): `AUGenericView`, `AUGenericViewController`, `AUViewController`, `AUAudioUnitViewConfiguration`, `AUAudioUnitRemoteViewController`, `AUAudioUnitViewService`, `AUPannerView`, `CABTLEMIDIWindowController`, `CANetworkBrowserWindowController`, `CAInterDeviceAudioViewController`.<br>C helpers: `_CAUI_fetchRemoteAUv2ViewController`, `_CAUI_fetchRemoteAUv3ViewController`. |

### 2.2 `CoreMIDI` & `MIDIServer` Real-Time Architecture

#### A. Exact `MIDIPacketList` & `MIDIEventList` Binary ABI (`arm64` vs. `x86_64`)

Inspection of host SDK `CoreMIDI.framework/Headers/MIDIServices.h:446-613` and `2584-2691`, verified by compiling and running a struct-layout probe under both `clang -arch arm64` and `clang -arch x86_64`:

- **Struct Packing (`MIDIServices.h:446, 613`):** All four structs (`MIDIEventPacket`, `MIDIEventList`, `MIDIPacket`, `MIDIPacketList`) are enclosed in `#pragma pack(push, 4)` ... `#pragma pack(pop)`.
- **Verified Sizes, Offsets, & Alignments (identical on both `arm64` and `x86_64`):**

| Struct | `sizeof` | `_Alignof` | Exact Field Offsets |
|---|---:|---:|---|
| `MIDIPacket` | `268` | `4` | `timeStamp` (`uint64_t`) = `0`, `length` (`uint16_t`) = `8`, `data[256]` (`uint8_t`) = `10` |
| `MIDIPacketList` | `272` | `4` | `numPackets` (`uint32_t`) = `0`, `packet[1]` = `4` |
| `MIDIEventPacket` | `268` | `4` | `timeStamp` (`uint64_t`) = `0`, `wordCount` (`uint32_t`) = `8`, `words[64]` (`uint32_t`) = `12` |
| `MIDIEventList` | `276` | `4` | `protocol` (`int32_t`) = `0`, `numPackets` (`uint32_t`) = `4`, `packet[1]` = `8` |

- **CRITICAL Architecture Divergence in `MIDIPacketNext()` (`MIDIServices.h:2678-2691`):**
  - On **`arm64` (`TARGET_CPU_ARM || TARGET_CPU_ARM64`)**: `MIDIPacket` entries inside a `MIDIPacketList` MUST be **4-byte aligned**:
    `((MIDIPacket *)(((uintptr_t)(&pkt->data[pkt->length]) + 3) & ~3))`
  - On **`x86_64` (`amd64`)**: `MIDIPacket` entries are **unaligned / tightly packed**:
    `((MIDIPacket *)(&pkt->data[pkt->length]))`
  - **`MIDIEventPacketNext()` (`MIDIServices.h:2596-2599`):** Always 4-byte aligned on both architectures because `words[]` are `UInt32`: `(MIDIEventPacket *)(&pkt->words[pkt->wordCount])`.
  - **Mandatory Compile-Time Verification (`_Static_assert`):** `Frameworks/CoreMIDI/MIDIServices.h` MUST include `_Static_assert` checks for all four struct sizes, alignments, and field offsets, plus a runtime test verifying `MIDIPacketListAdd` + `MIDIPacketNext` stride matches `arm64` 4-byte rounding vs. `amd64` 1-byte packing!

#### B. MIDI 1.0 <-> MIDI 2.0 UMP Translation Rules

`MIDIServer` stores each endpoint's native `MIDIProtocolID` (`kMIDIProtocol_1_0 = 1` or `kMIDIProtocol_2_0 = 2`). When a MIDI 1.0 source sends to a MIDI 2.0 destination (or vice versa), `MIDIServer` transparently translates packets per the MIDI Association M2-104-UM specification:
- **MIDI 1.0 Byte Stream -> UMP (MT `0x2` or MT `0x4`):** Strips running status, assembles complete 1/2/3-byte channel voice messages into 32-bit MT `0x2` (MIDI 1.0 Channel Voice in UMP) or upscales to 64-bit MT `0x4` (MIDI 2.0 Channel Voice): 7-bit velocity -> 16-bit (`(v << 9) | (v << 2) | (v >> 5)`), 7-bit CC -> 32-bit bit-replicated scaling, 14-bit pitch bend -> 32-bit, SysEx `F0..F7` -> 64-bit MT `0x3` Data64 (SysEx7) packets (up to 6 bytes per packet with Complete/Start/Continue/End status nibbles).
- **UMP MT `0x4` -> MIDI 1.0 Byte Stream / `MIDIPacketList`:** Downscales 16-bit velocity -> 7-bit (`v >> 9`, clamping non-zero Note-On velocity to `>= 1` so quiet notes never become Note-Off), 32-bit CC -> 7-bit (`v >> 25`), 32-bit pitch bend -> 14-bit (`v >> 18`), and reassembles MT `0x3` SysEx7 chunks into `F0 ... F7`.

#### C. `MIDIServer` Process Architecture & Zero-Allocation RT Delivery

```
  Hardware USB-MIDI (IOUSBHostMIDI)     Bonjour RTP-MIDI (RFC 6295 / _apple-midi._udp)
                 \                                    /
                  v                                  v
        +-----------------------------------------------------+
        |         Services/MIDIServer (LaunchDaemon)          |
        |   Mach bootstrap: com.apple.midiserver              |
        |   - Device/Entity/Endpoint registry + UniqueIDs     |
        |   - IAC Virtual Bus (default 1+ bidirectional port) |
        |   - UMP <-> MIDI 1.0 translator (AM_MIDI2.0Lib)     |
        |   - High-priority RT delivery thread                |
        |     (XNU THREAD_TIME_CONSTRAINT_POLICY)             |
        +----------+------------------------------------------+
                   |  Control: Mach MIG/XPC (client/port/property CRUD, notifications)
                   |  RT Data: mach_vm_remap lock-free SPSC ring + Mach semaphore
                   v
        +-----------------------------------------------------+
        |  Client App (CoreMIDI.framework)                    |
        |  - Dedicated RT receiver pthread (zero malloc,      |
        |    zero ObjC msgSend, zero mutex locks)             |
        |  - Delivers MIDIPacketList / MIDIEventList with     |
        |    exact mach_absolute_time() timestamps            |
        +-----------------------------------------------------+
```

- **Strict Real-Time Guarantees:** Control operations (`MIDIClientCreate`, `MIDIObjectSet*Property`, topology change `MIDINotification`s) run over Mach IPC / `libxpc` and deliver `MIDINotifyProc`/`MIDINotifyBlock` on the client's `CFRunLoop` / GCD queue. MIDI packet delivery (`MIDISend`, `MIDISendEventList`, `MIDIReceived`, `MIDIReceivedEventList`) writes into a pre-mapped `mach_vm_remap` lock-free SPSC ringbuffer (64 KB per client port, atomic head/tail indices with `memory_order_release`/`acquire`) and signals a Mach semaphore.
- **Timestamp Scheduling (`mach_absolute_time()`):** Packets with `timeStamp == 0` or `timeStamp <= now` dispatch immediately; future-dated packets enter `MIDIServer`'s static pre-allocated min-heap priority queue (zero `malloc()`) and wake via `mach_wait_until(next_ts)` for sub-millisecond jitter.
- **Zero ObjC / `malloc` on RT Thread:** `CoreMIDI.framework`'s client receiver thread runs at elevated RT priority (`THREAD_TIME_CONSTRAINT_POLICY` on HVF, bounded priority on TCG), reads directly from the SPSC ring into a stack-allocated 64 KB `MIDIEventList`/`MIDIPacketList` buffer, and invokes the C function pointer or already-copied `MIDIReceiveBlock` with zero heap allocations and zero Objective-C runtime calls.

#### D. Network RTP-MIDI (`RFC 6295` + Apple MIDI Session Protocol)

Implemented inside `MIDIServer` (and controlled via `MIDINetworkSession` in `CoreMIDI.framework`) reusing in-tree `mDNSResponder` (`P8-NET-2`):
- **Bonjour Service:** Advertises and browses `_apple-midi._udp` (`MIDINetworkBonjourServiceType`) via `DNSServiceRegister`/`DNSServiceBrowse`/`DNSServiceResolve`.
- **Two-Port Apple MIDI Session Protocol:** Control UDP port `N` (default `5004`) and RTP-MIDI data UDP port `N+1` (`5005`). Session commands use the 2-byte signature `0xFFFF` followed by 2-ASCII command codes:
  - `IN` (Invitation: protocol version `2`, initiator token, SSRC, UTF-8 session name)
  - `OK` (Invitation Accepted) / `NO` (Invitation Rejected)
  - `CK` (3-way Clock Sync: count `0` -> `1` -> `2` carrying 64-bit 100 µs timestamps to align remote RTP timestamps to local `mach_absolute_time()`)
  - `BY` (Session Termination)
- **RFC 6295 RTP-MIDI Payload:** Standard 12-byte RTP header (PT `97`, 10 kHz clock rate) + MIDI Command Section (`B`/`J`/`Z`/`P` flags, delta-time varints, MIDI commands) + optional Recovery Journal (`J` flag) for packet-loss resilience.

---

### 2.3 `AudioUnit` v2 (`.component`) & v3 (`.appex` / `AUAudioUnit`) Hosting Architecture

#### A. AUv2 `.component` Bundle Discovery & `AudioComponentPlugInInterface` Dispatch

- **Search Paths (scanned lazily + on `kAudioComponentRegistrationsChangedNotification`):**
  1. `/System/Library/Components/*.component`
  2. `/Library/Audio/Plug-Ins/Components/*.component`
  3. `~/Library/Audio/Plug-Ins/Components/*.component`
- **`Info.plist` `AudioComponents` Array Schema (`AudioComponent.h:52-155`):**
  Each dictionary entry defines `type` (4-char string or `uint32`), `subtype`, `manufacturer`, `name`, `description`, `version` (`uint32`), `factoryFunction` (exported C symbol name), optional `sandboxSafe` (`BOOL`), `tags` (array of strings), and `resourceUsage`.
- **Dynamic Loading & Dispatch (`AudioComponent.h:340-360`):**
  1. `AudioComponentInstanceNew()` loads the bundle executable via `CFBundleLoadExecutable` / `dlopen(path, RTLD_LAZY | RTLD_LOCAL)` and resolves `dlsym(handle, factoryFunction)`.
  2. Invokes `AudioComponentPlugInInterface *iface = factory(&desc);`
  3. Calls `iface->Open(iface, instance)` and caches function pointers via `iface->Lookup(selector)` for all hot-path selectors (`kAudioUnitInitializeSelect = 0x0001`, `kAudioUnitUninitializeSelect = 0x0002`, `kAudioUnitGetPropertyInfoSelect = 0x0003`, `kAudioUnitGetPropertySelect = 0x0004`, `kAudioUnitSetPropertySelect = 0x0005`, `kAudioUnitGetParameterSelect = 0x0006`, `kAudioUnitSetParameterSelect = 0x0007`, `kAudioUnitRenderSelect = 0x000E`, `kAudioUnitResetSelect = 0x0009`, `kMusicDeviceMIDIEventSelect = 0x0101`, `kMusicDeviceSysExSelect = 0x0102`, `kMusicDeviceStartNoteSelect = 0x0105`, `kMusicDeviceStopNoteSelect = 0x0106`).
  4. `AudioUnitRender()` calls the cached `AudioUnitRenderProc` function pointer directly — **zero locks, zero `dlsym`, zero heap allocations** on the real-time audio thread.

#### B. AUv3 (`.appex` / `AUAudioUnit`) ABI & Out-of-Process Crash-Isolated Audio IPC

- **Discovery:** Scans `/Applications/*.app/Contents/PlugIns/*.appex`, `~/Applications/*.app/Contents/PlugIns/*.appex`, and `/System/Library/Components/*.appex` for `Info.plist` `NSExtension.NSExtensionPointIdentifier` equal to `com.apple.AudioUnit` or `com.apple.AudioUnit-UI` with `NSExtensionAttributes.AudioComponents`.
- **Core Objective-C ABI (`AudioToolbox.framework`):**
  - `AUAudioUnit`: `+instantiateWithComponentDescription:options:completionHandler:`, `-allocateRenderResourcesAndReturnError:`, `-deallocateRenderResources`, `inputBusses` / `outputBusses` (`AUAudioUnitBusArray` of `AUAudioUnitBus`), `renderBlock` / `internalRenderBlock` (`AURenderBlock`), `scheduleParameterBlock`, `scheduleMIDIEventBlock`, `scheduleMIDIEventListBlock` (UMP!), `parameterTree` (`AUParameterTree` / `AUParameterGroup` / `AUParameter`), `fullState` / `fullStateForDocument` (`NSDictionary`), `currentPreset`, `musicalContextBlock`, `transportStateBlock`, `requestViewControllerWithCompletionHandler:` (category in `CoreAudioKit/AUViewController.h`).
  - `AUAudioUnitV2Bridge`: Bidirectional bridge wrapping any AUv2 `AudioComponentInstance` as an `AUAudioUnit` (so `AVAudioUnit` / `AUGenericViewController` work uniformly on v2 plugins) AND wrapping any AUv3 `AUAudioUnit` behind a v2 `AudioComponentPlugInInterface` (so legacy AUv2 DAWs like Audacity/Reaper automatically host AUv3 `.appex` plugins!).
- **Out-of-Process `.appex` Isolation (Crash-Safe DAW Hosting):**
  - When instantiated with `kAudioComponentInstantiation_LoadOutOfProcess` (default for `.appex`), `AudioToolbox` spawns the `.appex` via `P8-APP-2` `launchd`/`NSXPCConnection` (`AUHostExtensionContext` <-> `AURemoteExtensionContext`).
  - **Control plane (XPC):** Parameter tree sync, `fullState` serialization, bus format negotiation, `allocateRenderResourcesAndReturnError:`.
  - **Real-time audio plane (Zero-XPC on RT thread):** During `allocateRenderResourcesAndReturnError:`, host and `.appex` exchange a `mach_vm_remap` shared-memory region (containing input/output `float32` non-interleaved bus slabs, `AudioTimeStamp`, frame count, and a lock-free MIDI/parameter event ring) plus two Mach semaphores (`host_to_plugin_sem`, `plugin_to_host_sem`).
  - On each render slice, the host copies input frames + scheduled MIDI events into shmem, signals `host_to_plugin_sem`, and calls `semaphore_timedwait(plugin_to_host_sem, slice_budget)`. If the `.appex` crashes or hangs, the XPC invalidation handler fires, the timedwait returns `KERN_OPERATION_TIMED_OUT`, the host outputs silence cleanly (`kAudioUnitRenderAction_OutputIsSilence`), marks `renderResourcesAllocated = NO`, and notifies the DAW — **the host DAW never crashes**.

#### C. Built-In SoundFont2/DLS Synthesizer (`DLSSynth` / `AVAudioUnitSampler` / `AVMIDIPlayer`)

- Registers built-in `kAudioUnitType_MusicDevice` (`'aumu'`) components `kAudioUnitSubType_DLSSynth` (`'dls '`), `kAudioUnitSubType_Sampler` (`'samp'`), and `kAudioUnitSubType_MIDISynth` (`'msyn'`) backed by `TinySoundFont` (`MIT`).
- Supports `MusicDeviceMIDIEvent`, `MusicDeviceSysEx`, `kMusicDeviceProperty_SoundBankURL` (loading `.sf2` banks; graceful fallback to bundled GM `.sf2` when unset), `AVAudioUnitSampler` (`loadSoundBankInstrumentAtURL:program:bankMSB:bankLSB:error:`), `AVAudioUnitMIDIInstrument` (`sendMIDIEvent:*`, `sendMIDIEventList:`), `AVAudioUnitComponentManager`, and `AVMIDIPlayer` (Standard MIDI File `.mid` parser + scheduled playback through `DLSSynth`).

#### D. FREEDOM Policy Alignment (Zero Signing / Notarization Blocks)

Under EdenOS's **FREEDOM policy**, `AudioComponentValidate` / `AudioComponentValidateWithResults` and `.component`/`.appex` discovery perform **zero** Apple Developer ID code-signature checks, zero notarization checks, zero Gatekeeper quarantine blocks, and zero hardened-runtime `com.apple.security.cs.disable-library-validation` rejections. Any user-installed unsigned, ad-hoc signed, or re-signed `.component` or `.appex` readable under standard UNIX file permissions loads immediately. `sandboxSafe` in `Info.plist` is respected as an advisory hint for in-process vs. out-of-process default hosting, never as a hard load block.

---

## 3. Permissive Upstream-First Evaluation (STRICTLY ZERO GPL / AGPL)

Every upstream component below was verified for exact license, repository, C/C++ portability, and dual-arch (`arm64` + `amd64` with `-mno-avx -mno-avx2` TCG safety).

### 3.1 Evaluation Matrix

| Domain | Candidate | Repo / Version | License | Verdict & Technical Rationale |
|---|---|---|---|---|
| **Built-in SoundFont2 Synth** | **`TinySoundFont`** | `schellingb/TinySoundFont` (`v0.9`, commit `a3621a1`) | **MIT** | **RECOMMENDED.** Single-header C99 (`tsf.h`, ~2,079 LoC), zero external dependencies (`libc` + `libm` only), pure scalar float32 DSP (`-mno-avx -mno-avx2` safe out of the box), supports full SF2 presets/envelopes/LFOs/filters/channels. Pre-calling `tsf_set_max_voices(f, 128)` and `tsf_channel_set_presetnumber()` for all 16 channels during `AudioUnitInitialize()` guarantees **zero `malloc()`** inside `tsf_render_float()` on the RT audio thread. |
| **Built-in SoundFont2 Synth** | `FluidSynth` | `FluidSynth/fluidsynth` (`2.4.x`) | LGPL-2.1 | **REJECTED.** Pulls in GLib/GThread runtime dependency and LGPL §6 dynamic-library obligations when `TinySoundFont` (`MIT`) delivers clean zero-dep SF2 synthesis in 90 KB. |
| **GM SoundBank (`.sf2`)** | **`MS Basic` / `FluidR3_GM`** | `Meowchestra/SoundFonts` (`MS Basic v2.0.0`, derived from `FluidR3` by Frank Wen) | **MIT** | **RECOMMENDED.** Pure `MIT` license (explicitly verified in `Meowchestra/SoundFonts/LICENSE`), complete 128-instrument General MIDI + Channel 10 drum kit. Can be shipped as a compact ~15–30 MB SF2 (or `GeneralUser GS SoftSynth v1.44` under **GeneralUser GS License v2.0**, ScanCode-classified `Permissive`, ~30 MB) at `/System/Library/Components/CoreAudio.component/Contents/Resources/gs_instruments.sf2`. |
| **GM SoundBank (`.sf2`)** | `TimGM6mb` | `arbruijn/TimGM6mb` | **GPL-2.0+** | **STRICTLY REJECTED (GPL).** Never vendor or bundle `TimGM6mb`. |
| **MIDI 1.0 <-> 2.0 UMP & MIDI-CI** | **`AM_MIDI2.0Lib`** | `midi2-dev/AM_MIDI2.0Lib` (latest `main`) | **MIT** | **RECOMMENDED.** Official MIDI Association community C++ library: streaming `bytestreamToUMP`, `umpToBytestream`, `umpProcessor`, and `midiCIProcessor` with zero heap allocation per packet, zero external deps, and trivial `arm64`/`amd64` cross-compilation. |
| **MIDI 1.0 <-> 2.0 UMP** | `microsoft/MIDI` | `microsoft/MIDI` | MIT | **REFERENCE ONLY.** Windows MIDI Services implementation is tightly coupled to WinRT/COM/KS; use only as a protocol conformance reference, not for direct vendoring. |
| **RTP-MIDI (`RFC 6295`)** | Native `MPL-2.0` module over `P8-NET-2` `mDNSResponder` | In-tree `Services/MIDIServer/RTPMIDI.c` | **MPL-2.0** | **RECOMMENDED.** No clean permissive C library exists without GPL/proprietary baggage (`rtpmidid` is GPL-3.0). RFC 6295 framing + Apple `IN`/`OK`/`NO`/`CK`/`BY` UDP state machine is ~650 LoC of clean C11 directly over POSIX `PF_INET`/`PF_INET6` UDP sockets + `libdns_sd`. |
| **AUv2/AUv3 Hosting & RT Rings** | In-tree EdenOS stack | `P8-MEDIA-2` `CoreAudio`, `P8-MEDIA-3` `AudioToolbox`, `P8-APP-2` `libxpc`, `P8-AUTH-2` `EdenXHCIUSBBus` | **MPL-2.0** | **RECOMMENDED.** Zero duplicate vendoring; reuses `coreaudiod`'s proven `mach_vm_remap` SPSC ring pattern and `libxpc` Mach port/shmem descriptors. |

### 3.2 Real Unmodified macOS Smoke Targets (100% Permissive)

*(Note: Popular open-source DAWs/synths like `Dexed`, `Surge XT`, `Vital`, `MuseScore`, and `Audacity` are `GPLv3` — they are great manual user-installed compatibility checks, NOT in-tree vendored CI targets. Our automated in-tree CI smoke targets MUST be strictly permissive:)*

1. **`ugufru/gm-synth` (`BSD-2-Clause`, v1.0):** Unmodified macOS terminal General MIDI synthesizer linking **only** `-framework CoreMIDI -framework AudioToolbox -framework AudioUnit -framework CoreFoundation` (zero third-party deps). Exercises `MIDIClientCreate`, `MIDIDestinationCreate` (virtual port `"GM Synth"`), `AudioComponentFindNext` for `kAudioUnitSubType_DLSSynth` + `kAudioUnitSubType_DefaultOutput`, `AUGraph`, `MusicDeviceMIDIEvent`, and includes a headless `--test` flag that renders a test melody and exits `0`.
2. **`celtera/libremidi` (`MIT AND BSD-2-Clause`, v4.x/v5.x):** Modern C++20 MIDI 1.0 & MIDI 2.0 UMP library with native macOS CoreMIDI 1.0 and CoreMIDI 2.0 (`MIDIEventList` / `MIDIInputPortCreateWithProtocol` / `MIDISendEventList`) backends and CLI examples (`midi_echo`, `ump_echo`, `midi_dump`). Ideal for verifying both legacy `MIDIPacketList` and modern UMP `MIDIEventList` end-to-end on `arm64` and `amd64`.
3. **In-Tree AUv2 `.component` + AUv3 `.appex` Reference Plugins (`MPL-2.0`):** A minimal gain/biquad `.component` (`AudioComponentPlugInInterface`) and a crash-injectable `.appex` (`AUAudioUnit` + `AUParameterTree` + `AUViewController`) built as part of the `P8-MIDI-3`/`P8-MIDI-4` test suite to prove dynamic loading, parameter automation, custom + generic UI rendering, and out-of-process crash survival.

---

## 4. Concrete Staged Work Packages & Dual-Arch Verification Gates

All four work packages are **strictly file-disjoint** from `P8-MEDIA-1..3`, `P8-GAME-3`, `P8-AUTH-2`, `P8-APP-2`, `P8-NET-2`, and every active Phase 8 build slot. Where `P8-MIDI-3` adds registration hooks to `AudioToolbox` / `AVFoundation`, it explicitly declares `depends on P8-MEDIA-3 + P8-GAME-3` so no two slots ever edit the same file concurrently.

| Package | Dependencies | Owned Files (Zero Overlap with Active Slots) | Parallelism |
|---|---|---|---|
| **`P8-MIDI-1`** | `P8-NET-2`, `P8-APP-2` | `contrib/am-midi2/**`, `tools/build-midi-upstream.sh`, `Services/MIDIServer/**`, `Frameworks/CoreMIDI/**`, `tools/tests/HB-P8-MIDI-1-coremidi-gate.sh` | **Can start immediately** (parallel with `P8-MEDIA-*`, `P8-AUTH-*`, `P8-GAME-*`) |
| **`P8-MIDI-2`** | `P8-MIDI-1`, `P8-AUTH-2` | `Kernel/Extensions/IOUSBHostMIDI/**`, `Services/MIDIServer/USBMIDITransport.c`, `tools/tests/HB-P8-MIDI-2-usb-midi-gate.sh` | Parallel with `P8-MIDI-3` |
| **`P8-MIDI-3`** | `P8-MEDIA-3`, `P8-GAME-3`, `P8-APP-2`, `P8-MIDI-1` | `contrib/tinysoundfont/**`, `contrib/soundfonts/ms_basic_gm.sf2`, `Frameworks/AudioUnit/**`, `Frameworks/AudioToolbox/{AudioComponentPlugin.c,AUAudioUnit.{h,mm},AUAudioUnitV2Bridge.mm,AUParameterTree.{h,mm},AUAudioUnitIPC.mm,AUDLSSynth.c,AUMIDIController.c}` (+ minimal hook in `AudioUnit.c`/`Makefile`), `Frameworks/AVFoundation/{AVAudioUnit.{h,m},AVAudioUnitComponent.{h,m},AVAudioUnitMIDIInstrument.{h,m},AVAudioUnitSampler.{h,m},AVMIDIPlayer.{h,m}}`, `tools/tests/HB-P8-MIDI-3-auv2-auv3-synth-gate.sh` | Parallel with `P8-MIDI-2` |
| **`P8-MIDI-4`** | `P8-MIDI-1`, `P8-MIDI-3`, `P8-HARM-4` | `Frameworks/CoreAudioKit/**`, `tools/tests/HB-P8-MIDI-4-coreaudiokit-e2e-gate.sh` | Final UI & unmodified-app E2E gate |

### 4.1 `P8-MIDI-1`: `CoreMIDI.framework` + `MIDIServer` + UMP (`AM_MIDI2.0Lib`) + Virtual IAC & RTP-MIDI

- **Scope:**
  - Cross-build `midi2-dev/AM_MIDI2.0Lib` (`MIT`, `-mno-avx -mno-avx2` on `amd64`) via `tools/build-midi-upstream.sh`.
  - Build `Services/MIDIServer/` LaunchDaemon (`com.apple.midiserver`) with virtual IAC bus, `mach_vm_remap` lock-free SPSC client rings + Mach semaphores, `THREAD_TIME_CONSTRAINT_POLICY` RT delivery thread, `mach_absolute_time()` future-timestamp priority queue, `AM_MIDI2.0Lib` MIDI 1.0 <-> MIDI 2.0 UMP translation, and native `MPL-2.0` RFC 6295 RTP-MIDI + Apple `IN`/`OK`/`NO`/`CK`/`BY` session engine over `_apple-midi._udp` (`mDNSResponder`).
  - Implement `Frameworks/CoreMIDI/` (`install-name: /System/Library/Frameworks/CoreMIDI.framework/Versions/A/CoreMIDI`, `current-version 69`) with full C + ObjC (`MIDINetworkSession`, `MIDIUMPEndpoint*`, `MIDICIDevice*`) ABI and `_Static_assert` verification of `MIDIPacket`/`MIDIPacketList`/`MIDIEventPacket`/`MIDIEventList` layouts and `arm64` 4-byte vs. `amd64` unaligned `MIDIPacketNext`.
- **Verification Gate (`HB-P8-MIDI-1-coremidi-gate.sh`, host-first + `arm64` HVF + `amd64` TCG):**
  1. Host-first `_Static_assert` + `MIDIPacketNext` stride parity test compiled for both `arm64` and `x86_64` against host macOS SDK values (`268`/`272`/`268`/`276`, align `4`).
  2. Virtual IAC loopback test: Client A (`MIDISourceCreateWithProtocol` MIDI 2.0 UMP) -> Client B (`MIDIInputPortCreateWithProtocol` MIDI 1.0 & MIDI 2.0) verifying exact Note-On/CC/SysEx7 translation and `< 2 ms` HVF timestamp delivery jitter with zero `malloc` on RT thread.
  3. Loopback RTP-MIDI test: two `MIDINetworkSession` peers over `127.0.0.1` (`_apple-midi._udp` Bonjour discovery -> `IN`/`OK`/`CK` clock sync -> 100 RTP-MIDI Note-On/Off round-trips -> `BY` clean teardown, `0` dropped packets).

### 4.2 `P8-MIDI-2`: USB-MIDI Class Driver (`IOUSBHostMIDI`) & Hotplug Transport

- **Scope:**
  - Create standalone, file-disjoint IOKit kext `Kernel/Extensions/IOUSBHostMIDI/` matching `IOUSBInterface` (`bInterfaceClass == 0x01`, `bInterfaceSubClass == 0x03`) published by `EdenXHCIUSBBus` + `P8-AUTH-2` per-DCI transfer rings (`fEpRings[64][32]`).
  - Parse USB-MIDI 1.0 Audio Class-Specific descriptors (IN/OUT Jack IDs, cable numbers `0..15`), open Bulk-IN & Bulk-OUT `IOUSBPipe`s, encode/decode 4-byte USB-MIDI Event Packets (`[CN|CIN, byte0, byte1, byte2]` per USB MIDI 1.0 §4), and expose `/dev/edenmidiN` with `kqueue` readability + `mach_absolute_time()` RX timestamps.
  - Add `Services/MIDIServer/USBMIDITransport.c` to auto-discover hotplugged `/dev/edenmidiN` devices and publish `MIDIDeviceRef` / `MIDIEntityRef` / `MIDIEndpointRef` objects with `kMIDIPropertyName`, `kMIDIPropertyManufacturer`, and `kMIDIPropertyUniqueID`.
- **Verification Gate (`HB-P8-MIDI-2-usb-midi-gate.sh`, `arm64` HVF + `amd64` TCG):**
  1. Unit + QEMU loopback USB-MIDI 4-byte packet codec test (CIN `0x4`..`0xF`: SysEx start/continue/end, 1/2/3-byte channel voice, multi-cable `CN=0..3` mux/demux).
  2. QEMU boot with virtual/mock USB-MIDI descriptor probe confirming `IOUSBHostMIDI` matches `0x01/0x03`, attaches without touching `EdenXHCIPort`, appears in `MIDIGetNumberOfDevices()`, and completes a 64-event Note-On/SysEx round-trip (`FAILS=0`).

### 4.3 `P8-MIDI-3`: `AudioUnit.framework`, Dynamic AUv2 `.component` + Out-of-Process AUv3 `.appex` Hosting, & `TinySoundFont` `DLSSynth`

- **Scope:**
  - Create `Frameworks/AudioUnit/` re-exporting all 46 AudioUnit/AudioComponent/MusicDevice/AudioCodec symbols from `AudioToolbox` via `-Wl,-reexport_framework,AudioToolbox`.
  - Extend `Frameworks/AudioToolbox/` with:
    - Dynamic `.component` bundle scanner (`/Library/Audio/Plug-Ins/Components`, `~/Library/Audio/Plug-Ins/Components`, `/System/Library/Components`), `AudioComponentRegister`, `AudioComponentInstantiate`, `AudioComponentValidate` (FREEDOM: zero signing/notarization blocks), and `AudioComponentPlugInInterface` (`Open`/`Close`/`Lookup`) RT dispatch.
    - Full `AUAudioUnit`, `AUAudioUnitBus`, `AUAudioUnitBusArray`, `AUParameterTree`, `AUParameter`, `AUParameterGroup`, `AUAudioUnitV2Bridge`, and out-of-process `.appex` XPC + `mach_vm_remap` shmem + Mach semaphore RT IPC.
    - Built-in `kAudioUnitSubType_DLSSynth` (`'dls '`), `kAudioUnitSubType_Sampler` (`'samp'`), and `kAudioUnitSubType_MIDISynth` (`'msyn'`) backed by `TinySoundFont` (`MIT`) + bundled `MIT` General MIDI `.sf2` soundbank (`tsf_set_max_voices(128)`, zero-malloc RT render), plus `MusicDeviceMIDIEvent`/`MusicDeviceSysEx` and `AUMIDIController*`.
  - Add `AVAudioUnit`, `AVAudioUnitComponent`, `AVAudioUnitComponentManager`, `AVAudioUnitMIDIInstrument`, `AVAudioUnitSampler`, and `AVMIDIPlayer` to `Frameworks/AVFoundation/`.
- **Verification Gate (`HB-P8-MIDI-3-auv2-auv3-synth-gate.sh`, `arm64` HVF + `amd64` TCG):**
  1. `otool -L` / `nm` ABI check proving `AudioUnit.framework` re-exports `AudioToolbox` cleanly and `AudioToolbox` has zero GPL/LGPL static taint.
  2. Dynamic unsigned `.component` AUv2 load + RT render test (48 kHz, 512-frame slices, verified RMS gain + parameter automation, `0` RT heap allocations).
  3. Out-of-process unsigned `.appex` AUv3 render + **crash-isolation test**: send `SIGKILL` to `.appex` mid-stream; assert host process survives, outputs clean silence (`kAudioUnitRenderAction_OutputIsSilence`), and cleanly tears down/re-instantiates.
  4. `AVAudioUnitSampler` + `DLSSynth` SoundFont2 render test: send MIDI Note-On C4 (note `60`, vel `100`), render 4,800 frames, assert non-silent PCM RMS (`> 0.01`) and dominant fundamental ~261.6 Hz.

### 4.4 `P8-MIDI-4`: `CoreAudioKit.framework` Harmony UI & Unmodified macOS Pro-Audio Smoke Gate

- **Scope:**
  - Implement `Frameworks/CoreAudioKit/` (`install-name: /System/Library/Frameworks/CoreAudioKit.framework/Versions/A/CoreAudioKit`) using the shared **AppKit + SkyLight Harmony design system** (translucent `NSVisualEffectView` backdrop materials, Light/Dark `NSAppearance` semantic tokens, vector SF-compatible system symbols, crisp `2x` Retina typography — zero opaque ad-hoc color hacks):
    - `AUGenericView` & `AUGenericViewController`: dynamically inspects `AUAudioUnit.parameterTree` (or AUv2 parameter list via `AUAudioUnitV2Bridge`), renders grouped parameter clumps with Harmony sliders, value readouts, unit labels, rotary/toggle controls, and bidirectional live KVO/observer updates.
    - `AUViewController` & `AUAudioUnitViewConfiguration`: plugin custom UI embedding (`requestViewControllerWithCompletionHandler:`) + remote `.appex` view hosting (`_CAUI_fetchRemoteAUv3ViewController`).
    - `CANetworkBrowserWindowController` & `CABTLEMIDIWindowController`: Harmony Light/Dark network RTP-MIDI session browser (wired to `MIDINetworkSession` + `_apple-midi._udp` Bonjour discovery) and BLE-MIDI panel stub/list.
  - Build & run unmodified permissive macOS smoke targets: `ugufru/gm-synth` (`BSD-2-Clause`, `--test` + virtual port loopback) and `celtera/libremidi` (`MIT`/`BSD-2-Clause`, `midi_echo` + `ump_echo`).
- **Verification Gate (`HB-P8-MIDI-4-coreaudiokit-e2e-gate.sh`, `arm64` HVF + `amd64` TCG):**
  1. Unmodified `gm-synth --test` and `libremidi` `midi_echo`/`ump_echo` pass with `FAILS=0` on both `arm64` and `amd64`.
  2. **Visual Craft & Vision-Critique Gate (`>= 2` passes):** Boot QEMU, render `AUGenericViewController` (hosting a multi-clump AUv3 plugin) and `CANetworkBrowserWindowController` (showing live `_apple-midi._udp` Bonjour peers), capture `2x` Retina **Light + Dark** QMP PNG screenshots, visually inspect against `/Users/ariya/eden-os/desktop-mockup.jpeg` and modern macOS standards, log concrete visual defects, and complete at least **2 critique-and-fix passes** before sign-off.
