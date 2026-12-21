# Gaming Subsystem Architecture for EdenOS: `GameController`, `CoreHaptics`, 3D Spatial Audio, Low-Latency Presentation & Game Mode

- **Track:** Research-Only Track #22 (Architecture & Upstream Evaluation)
- **Date:** 2026-12-21
- **Scope:** Read-only codebase gap audit (`file:line` evidence) + first-principles macOS Gaming ABI & subsystem design + zero-GPL upstream evaluation + file-disjoint Phase 8 work packages (`P8-GAME-1` through `P8-GAME-4`)
- **Target Architectures:** `arm64` (HVF/TCG) and `amd64` (TCG/KVM)
- **Status:** Research Complete — Ready for Director Review & Roadmap Promotion

---

## Executive Summary

EdenOS has already built (or is actively landing) the graphics, audio, and base input foundations needed for modern macOS desktop workloads: `IOVirtIOGPU` 3D blob/fence transport (`P8-GPU-1`), Mesa 24.3.4 Venus/Zink Vulkan 1.3 (`P8-GPU-2`), `Metal.framework` on Darling Indium + Iridium (`P8-GPU-3`), `SkyLightServer` Vulkan 1.3 compositor + `CVDisplayLink` (`P8-GPU-4`), multi-client RT `coreaudiod` (`P8-MEDIA-2`), `AVAudioEngine`/`AUGraph` (`P8-MEDIA-3`), and the USB/VirtIO `IOHIDFamily` input stack (`P8-UX-3`, `P8-HW-2`).

However, running **unmodified macOS games and engines** (SDL2/SDL3, Godot 4.x, Unity, Unreal, OpenGL/Metal native titles) is currently blocked by **five architectural gaps** verified directly in the EdenOS codebase:

1. **Missing Gaming Frameworks & Broken `IOHIDManager` Plugin Path:** `GameController.framework`, `CoreHaptics.framework`, `ForceFeedback.framework`, and `OpenAL.framework` do not exist in `Frameworks/Makefile`. Worse, although `Kernel/IOKitUser/hid.subproj/IOHIDManager.cpp` and `IOHIDDevice.cpp` are compiled into `IOKit.framework`, `IOHIDDevice.cpp:414` fails at runtime because `IOHIDLib.plugin` is not built by `Kernel/Extensions/IOHIDFamily/Makefile:126`, and both `EdenXHCIHID.cpp:385-390` and `EdenVirtIOHID.cpp:863-910` explicitly drop non-keyboard/non-pointer HID interfaces and lack Interrupt-OUT pipes for rumble/haptic output reports.
2. **Broken FPS Relative Mouse Lock:** `CGAssociateMouseAndMouseCursorPosition(false)` and `CGGetLastMouseDelta()` in `Frameworks/CoreGraphics/CGDirectDisplay.m:1200-1235` call legacy `_windowServerRPC` opcodes unhandled by `SkyLightServer` (with an explicit `FIXME` returning absolute coordinates), while `CoreServices/SkyLightServer/SkyLightServer.c:3691-3699` unconditionally clamps `g_cursor_x`/`g_cursor_y` to display bounds, breaking 3D camera controls.
3. **Metal Swapchain Pacing & CPU Readback Bottleneck:** `Frameworks/Metal/Metal.m:1935` performs a synchronous CPU readback (`syncToIOSurface` -> `eden_vkm_texture_readback`) on every `CAMetalDrawable -present`, lacks `displaySyncEnabled`, `allowsNextDrawableTimeout`, and `presentAfterMinimumDuration:`/`addPresentedHandler:`, and `SLVulkanCompositor.c:1275-1340` has no fullscreen direct-scanout bypass (`VIRTIO_GPU_CMD_SET_SCANOUT_BLOB`).
4. **Zero 3D Spatial Audio / HRTF:** `AVAudioEngine.h` / `AVAudio.m` lack `AVAudioEnvironmentNode` and `AVAudio3DMixing`, `AudioUnit.c` lacks `kAudioUnitSubType_SpatialMixer` (`'3dem'`), and `OpenAL.framework` is absent.
5. **No Game Mode Policy Daemon:** XNU (`Kernel/xnu/osfmk/kern/thread_policy.c:358-395, 568-571`) already implements `THREAD_TIME_CONSTRAINT_POLICY`, `THREAD_QOS_USER_INTERACTIVE` urgent foreground boosts, and `TASK_POLICY_DARWIN_BG` I/O throttling, but no `gamepolicyd` daemon exists in `CoreServices/` to detect `LSApplicationCategoryType = public.app-category.*-games` and coordinate foreground boosts with background indexer throttling under EdenOS's FREEDOM policy.

This memo specifies an **upstream-first, zero-GPL/AGPL** gaming architecture adopting `mdqinc/SDL_GameControllerDB` (`zlib`), SDL3 HIDAPI gamepad protocol tables (`zlib`), `ValveSoftware/steam-audio` v4.8.1 (`Apache-2.0`) + `hoene/libmysofa` v1.3.5 (`BSD-3-Clause`) for `AVAudioEnvironmentNode`/`SpatialMixer`, and dynamic LGPL-2.0+ §6 `kcat/openal-soft` v1.25.2 for `OpenAL.framework`, decomposed into four file-disjoint Phase 8 work packages (`P8-GAME-1`..`P8-GAME-4`) with strict `arm64` HVF + `amd64` TCG verification gates.

---

## 1. Exact Codebase Gap Audit (`file:line` Evidence)

Every subsystem below was inspected read-only against the live `/Users/ariya/eden-os/EdenOS` tree on `2026-12-21`.

| Subsystem | Inspected Path(s) | Current State (`file:line` Evidence) | Concrete Gap Blocking Unmodified Games |
| :--- | :--- | :--- | :--- |
| **Framework Roster** | `Frameworks/Makefile:11-30` | Builds 19 core frameworks (`CoreFoundation`..`Cocoa`); `Metal`, `MetalKit`, `AVFoundation`, `AudioToolbox`, `CoreAudio`, `CoreVideo` built separately. | **Absent:** `GameController.framework`, `CoreHaptics.framework`, `ForceFeedback.framework`, `OpenAL.framework`. |
| **`IOKit` Userspace HID (`IOHIDManager`)** | `Kernel/IOKitUser/Makefile:18-95`<br>`Kernel/IOKitUser/hid.subproj/IOHIDDevice.cpp:414, 1889-1915`<br>`Kernel/Extensions/IOHIDFamily/Makefile:36, 126` | `IOHIDManager.cpp`, `IOHIDDevice.cpp`, `IOHIDValue.cpp`, `IOHIDElement.cpp`, `IOHIDQueue.cpp`, `IOHIDUserDevice.cpp` are compiled into `IOKit.framework`. `IOHIDLibUserClient.cpp` is compiled into `IOHIDFamily.kext` (`Makefile:36`). | `IOHIDDevice.cpp:414` calls `IOCreatePlugInInterfaceForService(service, kIOHIDDeviceTypeID, ...)`, which requires `IOHIDLib.plugin`. `IOHIDFamily/Makefile:126` sets `SUBDIR = IOHIDSystem` and does **not** build `IOHIDLib.plugin`. Every `IOHIDDeviceOpen` / `IOHIDDeviceSetReport` fails at `plugin_fail`. |
| **USB HID Driver (`EdenXHCIPort`)** | `Kernel/Extensions/EdenXHCIPort/EdenXHCIHID.cpp:385-390, 418-431, 450-501` | Parses boot/report descriptors only for keyboard (`fIsKeyboard`) and mouse/tablet (`fIsPointer`). Opens only a single Interrupt-IN pipe (`epReq.direction = kUSBIn`, clamped to `64` bytes at `:431`). Publishes `EdenXHCIKeyboardService` / `EdenXHCIPointingService` (`IOHIDEventService`). | Line `385-390` explicitly rejects all other HID interfaces (`unrecognized HID interface ... skipping`): **all USB gamepads** (`GamePad`, `Joystick`, `MultiAxisController`) and Xbox GIP (`class 0xFF, sub 0x47, proto 0xD0`) are dropped. No Interrupt-OUT pipe (`kUSBOut`), no `SET_REPORT` path, and no `IOHIDDevice` nub for raw report descriptors. |
| **VirtIO HID Driver (`EdenVirtIOHID`)** | `Kernel/Extensions/EdenVirtIOHID/EdenVirtIOHID.cpp:96-105, 694-725, 863-910` | Distinguishes QEMU keyboard vs tablet vs mouse via `VIRTIO_INPUT_CFG_EV_BITS` (`EV_ABS` / `EV_REL`). Handles `EV_KEY` (`BTN_LEFT/RIGHT/MIDDLE` `0x110..0x112`, keyboard `< 0x100`), `EV_ABS` (tablet X/Y), and `EV_REL` (mouse X/Y). | Ignores `BTN_GAMEPAD` (`0x130..0x13E`), `ABS_X..ABS_RZ`, `ABS_HAT0X/Y`, and `EV_FF`. Does not publish an `IOHIDDevice` nub, preventing QEMU `virtio-input` gamepad passthrough or deterministic CI gamepad testing. |
| **Pointer Lock & Relative Mouse Deltas** | `Frameworks/CoreGraphics/CGDirectDisplay.m:1200-1235`<br>`CoreServices/SkyLightServer/SkyLightServer.c:3665-3700`<br>`CoreServices/SkyLightServer/CARenderProto.h:27-44, 118` | `CGAssociateMouseAndMouseCursorPosition`, `CGWarpMouseCursorPosition`, and `CGGetLastMouseDelta` call legacy `_windowServerRPC()`. `CGDirectDisplay.m:1230` carries `// FIXME: these are absolute positions from WS`. `NSEvent_mouse.m:13-51` stores `_deltaX`/`_deltaY`. | `SkyLightServer` does **not** serve `WINDOWSERVER_SVC_NAME` RPCs for cursor lock or raw delta queries (`CARenderProto.h` has only `CA_MSG_CURSOR_SET` and `CA_WM_ACT_SET_CURSOR_SHAPE`). `SkyLightServer.c:3691-3699` unconditionally adds `rx/ry` to `g_cursor_x/y` and clamps to `[0, disp_w-1] × [0, disp_h-1]`, breaking 360° FPS camera rotation at screen edges. |
| **Metal `CAMetalLayer` & Swapchain Pacing** | `Frameworks/Metal/CAMetalLayer.h:22-31`<br>`Frameworks/Metal/Metal.m:611-623, 1928-1944, 2009-2120`<br>`Libraries/VulkanMetal/indium_bridge.cpp:406`<br>`Libraries/VulkanMetal/vk_backend.cpp:332, 916` | Implements a 3-surface `IOSurface` swapchain ring (`EDEN_SWAPCHAIN_MAX_SLOTS = 3`), `maximumDrawableCount` (`2..3`), and async timeline-semaphore completion handlers (`Metal.m:1025-1065`). | 1. Missing `displaySyncEnabled` (`BOOL`), `allowsNextDrawableTimeout` (`BOOL`), `presentAfterMinimumDuration:`, `presentAtTime:`, `addPresentedHandler:`.<br>2. `Metal.m:2059` uses unbounded `pthread_cond_wait` instead of 1-second timeout when `allowsNextDrawableTimeout == YES`.<br>3. `EdenCAMetalDrawable -present` (`Metal.m:1935`) invokes `[_texture syncToIOSurface]` -> `eden_vkm_texture_readback`, incurring a synchronous GPU-to-CPU pixel copy on every frame instead of zero-copy VirtIO-GPU blob export. |
| **Compositor Direct Scanout & VBlank/VRR** | `CoreServices/SkyLightServer/SLVulkanCompositor.c:88, 982-988, 1275-1340`<br>`Frameworks/CoreVideo/CVDisplayLink.m:18-54, 122-180` | `SLVulkanCompositor.c` probes `VIRTIO_GPU_F_RESOURCE_BLOB` (`:988`) and composes all windows into `g_vk.main_rt`. `CVDisplayLink.m` mmaps `/tmp/.eden_display_vblank` (`eden_vblank_page_t`) to phase-lock to `SkyLightServer` VBlank timestamps. | `SLVulkanCompositor.c:1275-1340` has **no fullscreen direct-scanout fast path** to hand a single opaque fullscreen `CAMetalLayer`/`CGL` `IOSurface` blob directly to `VIRTIO_GPU_CMD_SET_SCANOUT_BLOB`. `CVDisplayLink.m:163-164` hardcodes `videoTimeScale = 600, period = 10` (60 Hz) instead of propagating dynamic `vb->refresh_ns` for 120 Hz / 144 Hz / VRR displays. |
| **OpenGL (`CGL`)** | `Frameworks/OpenGL/OpenGL.c:1-70` | Wraps Mesa 24.3.4 EGL surfaceless + Gallium Zink over `libvulkan.1.dylib` (Venus -> Lavapipe -> SwiftShader) with zero-copy `IOSurface` VirtIO blob info. | Ready for OpenGL 2.1 / 3.3 Core Profile games; needs `kCGLCPSwapInterval` (`0` = uncapped/mailbox, `1` = VSync) wired to `SkyLightServer` presentation pacing. |
| **3D Spatial Audio (`AVFoundation` / `AudioToolbox` / `OpenAL`)** | `Frameworks/AVFoundation/AVAudioEngine.h:1-92`<br>`Frameworks/AVFoundation/AVAudio.m:756-877`<br>`Frameworks/AudioToolbox/AudioUnit.c:31-50`<br>`Frameworks/AudioToolbox/AudioToolbox.h:468-473` | Implements `AVAudioNode`, `AVAudioOutputNode`, `AVAudioMixerNode`, `AVAudioPlayerNode`, `AVAudioEngine`, and `AudioUnit` (`HALOutput`, `DefaultOutput`, `SystemOutput`, `MultiChannelMixer`, `AUConverter`). | **Missing:** `AVAudioEnvironmentNode`, `AVAudio3DMixing` protocol, `AVAudioEnvironmentDistanceAttenuationParameters`, `AVAudioEnvironmentReverbParameters`, `kAudioUnitSubType_SpatialMixer` (`'3dem'`), `kAudioUnitSubType_3DMixer` (`'3dmx'`), and `OpenAL.framework`. |
| **Kernel RT Scheduling & Game Mode** | `Kernel/xnu/osfmk/kern/thread_policy.c:60-115, 358-395, 568-571`<br>`Services/coreaudiod/coreaudiod_mixer.c:323-325`<br>`CoreServices/` directory | XNU supports `THREAD_TIME_CONSTRAINT_POLICY` (used by `coreaudiod` for 48 kHz / 10.67 ms RT mixing), `THREAD_QOS_USER_INTERACTIVE` (pri 46 -> 47 via `thep_qos_ui_is_urgent` when frontmost), and `TASK_POLICY_DARWIN_BG` / `THROTTLE_LEVEL_TIER2/3`. | **Missing:** `CoreServices/gamepolicyd/` daemon, `LSApplicationCategoryType` game classification hook in `lsd`/`SkyLightServer`, and background throttling coordination for `fseventsd` / future `mds` during active fullscreen gaming. |

---

## 2. Apple/macOS Gaming ABI & Subsystem Architecture

### 2.1 End-to-End Gaming Dataflow Architecture

```
  [USB Gamepad (xHCI)]     [BT HID Gamepad (P8-HW-3)]     [QEMU virtio-input / IOHIDUserDevice]
           │                          │                                    │
           ▼                          ▼                                    ▼
  EdenXHCIHID (IN+OUT)      IOBluetoothHIDDriver                   EdenVirtIOHID (Gamepad)
           └──────────────────────────┴────────────────────────────────────┘
                                      │ IOHIDDevice nub (Report Descriptor + SetReport)
                                      ▼
                       IOHIDFamily.kext (IOHIDLibUserClient)
                                      │ Mach IPC / Shared Queue
                                      ▼
                IOKit.framework (IOHIDManager + IOHIDLib.plugin)
                      ├──► Direct HIDAPI consumers (SDL2/3, Unity, Godot, Chrome WebHID)
                      ├──► ForceFeedback.framework (FFCreateDevice / FFDeviceCreateEffect)
                      └──► GameController.framework (GCController, DualSense/DS4/Xbox/Switch)
                                      │
                                      ▼
                           CoreHaptics.framework (CHHapticEngine -> GCDeviceHaptics)
                                      │ 120 Hz Envelope Synthesis -> HID Output Report
                                      ▼
                     [Dual-Motor Rumble / DualSense Voice-Coil / Adaptive Triggers]

  [Game App: Metal / OpenGL / SDL3 / Godot]
      ├──► Graphics: CAMetalLayer (displaySyncEnabled, 3-slot VirtIO Blob IOSurface)
      │       └──► SkyLightServer (Direct-Scanout Bypass -> VIRTIO_GPU_CMD_SET_SCANOUT_BLOB)
      ├──► Input:    CGAssociateMouseAndMouseCursorPosition(false) -> SkyLightServer Raw Delta
      ├──► Audio:    AVAudioEnvironmentNode / OpenAL.framework -> Steam Audio (HRTF) -> coreaudiod
      └──► Policy:   LSApplicationCategoryType -> gamepolicyd (QoS Boost + Background Throttle)
```

### 2.2 `GameController.framework` ABI Surface

Unmodified SDL2/SDL3 (`src/joystick/apple/SDL_mfijoystick.m`), Godot 4.x (`platform/macos/joypad_macos.mm`), Unity, Unreal, and native macOS games link `/System/Library/Frameworks/GameController.framework/Versions/A/GameController` and inspect controllers via Objective-C runtime class/protocol queries.

#### Required Objective-C Classes & Protocols
1. **`GCController` (`NSObject`):**
   - Class methods: `+ (NSArray<GCController *> *)controllers`, `+ (void)startWirelessControllerDiscoveryWithCompletionHandler:(void (^)(void))completionHandler`, `+ (void)stopWirelessControllerDiscovery`, `+ (nullable GCController *)current` (macOS 11+).
   - Properties: `vendorName` (`NSString *`), `productCategory` (`NSString *`, e.g. `GCProductCategoryDualSense`, `GCProductCategoryXboxOne`, `GCProductCategoryNintendoSwitchProController`), `isAttachedToDevice` (`BOOL`), `playerIndex` (`GCControllerPlayerIndex`, `-1`..`3`), `handlerQueue` (`dispatch_queue_t`, defaults to `dispatch_get_main_queue()`), `extendedGamepad` (`GCExtendedGamepad *`), `microGamepad` (`GCMicroGamepad *`), `physicalInputProfile` (`GCPhysicalInputProfile *`), `motion` (`GCMotion *`, optional), `battery` (`GCDeviceBattery *`), `light` (`GCDeviceLight *`), `haptics` (`GCDeviceHaptics *`).
   - Methods: `- (GCController *)capture` (snapshot for polling).
   - Required `NSNotificationName` constants:
     * `GCControllerDidConnectNotification` (`object` = `GCController *`)
     * `GCControllerDidDisconnectNotification` (`object` = `GCController *`)
     * `GCControllerDidBecomeCurrentNotification` / `GCControllerDidStopBeingCurrentNotification` (Apple macOS 11+ exact names; also export `GCControllerCurrentDidChangeNotification` alias if referenced).
2. **Input Element Hierarchy:**
   - `GCControllerElement`: `collection`, `analog`, `localizedName`, `sfSymbolsName`, `aliases`.
   - `GCControllerButtonInput : GCControllerElement`: `value` (`float` `[0.0, 1.0]`), `pressed` (`BOOL`), `touched` (`BOOL`), `valueChangedHandler`, `pressedChangedHandler`, `touchedChangedHandler`.
   - `GCControllerAxisInput : GCControllerElement`: `value` (`float` `[-1.0, 1.0]`), `valueChangedHandler`.
   - `GCControllerDirectionPad : GCControllerElement`: `xAxis`, `yAxis`, `up`, `down`, `left`, `right`, `valueChangedHandler`.
   - `GCControllerTouchpad : GCControllerDirectionPad` (for DualShock 4 / DualSense touchpad).
3. **Gamepad Profiles:**
   - `GCExtendedGamepad : GCPhysicalInputProfile`: `dpad`, `buttonA`, `buttonB`, `buttonX`, `buttonY`, `leftShoulder`, `rightShoulder`, `leftTrigger`, `rightTrigger`, `leftThumbstick`, `rightThumbstick`, `leftThumbstickButton`, `rightThumbstickButton`, `buttonMenu`, `buttonOptions`, `buttonHome`, `valueChangedHandler`.
   - `GCMicroGamepad : GCPhysicalInputProfile`: `dpad`, `buttonA`, `buttonX`, `buttonMenu`, `allowsRotation`, `reportsAbsoluteDpadValues`.
   - `GCDualSenseGamepad : GCExtendedGamepad`: `touchpadButton`, `touchpadPrimary`, `touchpadSecondary`, `leftTrigger` / `rightTrigger` typed as `GCDualSenseAdaptiveTrigger : GCControllerButtonInput` (with `setModeOff`, `setModeFeedbackWithStartPosition:resistiveStrength:`, `setModeWeaponWithStartPosition:endPosition:resistiveStrength:`, `setModeVibrationWithStartPosition:amplitude:frequency:`, `armPosition`, `mode`, `status`).
   - `GCDualShockGamepad : GCExtendedGamepad`: `touchpadButton`, `touchpadPrimary`, `touchpadSecondary`.
   - `GCXboxGamepad : GCExtendedGamepad`: `paddleButton1..4`, `buttonShare`.
4. **Device Peripherals & Auxiliary Input:**
   - `GCDeviceBattery`: `batteryLevel` (`float` `[0.0, 1.0]`), `batteryState` (`GCDeviceBatteryStateUnknown/Discharging/Charging/Full`).
   - `GCDeviceLight`: `color` (`GCColor *` with `red`, `green`, `blue` floats `[0.0, 1.0]`). Setting `light.color` dispatches the controller-specific LED HID output report.
   - `GCDeviceHaptics`: `supportedLocalities` (`NSSet<GCHapticsLocality> *`: `GCHapticsLocalityDefault`, `GCHapticsLocalityAll`, `GCHapticsLocalityHandles`, `GCHapticsLocalityLeftHandle`, `GCHapticsLocalityRightHandle`, `GCHapticsLocalityTriggers`, `GCHapticsLocalityLeftTrigger`, `GCHapticsLocalityRightTrigger`), `- (nullable CHHapticEngine *)createEngineWithLocality:(GCHapticsLocality)locality`.
   - `GCKeyboard` (`GCKeyboardDidConnectNotification`, `GCKeyboardDidDisconnectNotification`, `coalescedKeyboard`, `keyboardInput` with `GCKeyCode` HID usage lookup) and `GCMouse` (`GCMouseDidConnectNotification`, `GCMouseDidDisconnectNotification`, `current`, `mice`, `mouseInput` with `mouseMovedHandler`, `leftButton`, `rightButton`, `middleButton`, `scroll`). Both subscribe directly to `SkyLightServer`/`IOHIDEventSystem` so games using `GCKeyboard`/`GCMouse` instead of `NSEvent` receive zero-latency input.

### 2.3 HID Gamepad Enumeration, Protocol Codecs & `ForceFeedback.framework`

#### Kernel & `IOHIDManager` Foundation
- **USB (`EdenXHCIHID`):** Extend `EdenXHCIHID.cpp` beyond keyboard/pointer to accept **any** USB HID interface (`bInterfaceClass == 0x03`) whose parsed Report Descriptor declares a top-level application collection in `kHIDPage_GenericDesktop` (`0x01`) for `kHIDUsage_GD_GamePad` (`0x05`), `kHIDUsage_GD_Joystick` (`0x04`), or `kHIDUsage_GD_MultiAxisController` (`0x08`), **plus** vendor-specific Xbox GIP (`bInterfaceClass == 0xFF, bInterfaceSubClass == 0x47, bInterfaceProtocol == 0xD0`, VID `0x045E` and licensed third-party VIDs).
  - Open **both** Interrupt-IN (`kUSBIn`) and optional Interrupt-OUT (`kUSBOut`) pipes; raise max packet size cap from `64` bytes (`EdenXHCIHID.cpp:431`) to `512` bytes (USB 2.0 High-Speed / USB 3.x HID reports, e.g., DualSense BT `78`-byte reports).
  - Publish a standard `IOHIDDevice` subclass (`EdenUSBHIDGamepadDevice : IOHIDDevice`) that implements `newReportDescriptor()`, `handleReport()`, and `setReport(IOMemoryDescriptor*, IOHIDReportType, IOOptionBits)` (routing Output reports via Interrupt-OUT pipe when present, falling back to control endpoint `SET_REPORT` `0x09`).
- **VirtIO (`EdenVirtIOHID`):** Extend `EdenVirtIOHID.cpp` to detect gamepad capability via `VIRTIO_INPUT_CFG_EV_BITS` (`EV_KEY` containing `BTN_GAMEPAD`/`BTN_SOUTH = 0x130` or `EV_ABS` containing `ABS_X/ABS_Y/ABS_RX/ABS_RY`), synthesize a standard 16-button + 6-axis + 1-hat USB HID Report Descriptor, and publish an `IOHIDDevice` nub so QEMU `-device virtio-input-host-pci` or virtual test devices appear natively in `IOHIDManager`.
- **`IOHIDLib.plugin` (`Kernel/Extensions/IOHIDFamily/IOHIDLib/`):** Build and install `IOHIDLib.plugin` for both `arm64` and `amd64` (and add a direct `IOHIDLibUserClient` fallback in `Kernel/IOKitUser/hid.subproj/IOHIDDevice.cpp:414` if CFPlugIn discovery is unavailable in minimal test environments). This unlocks `IOHIDManagerCopyDevices`, `IOHIDDeviceRegisterInputReportCallback`, `IOHIDDeviceGetValue`, and `IOHIDDeviceSetReport` for **all** macOS HID consumers.

#### Controller HID Output Report Codecs (Rumble, LEDs, Adaptive Triggers)
Rather than inventing protocols from scratch, `GameController.framework` implements clean, table-driven protocol drivers modeled on `libsdl-org/SDL` (`zlib`) `src/joystick/hidapi/`:

| Controller Family | VID / PID Examples | Transport | Input Report | Output Report (Rumble / LED / Triggers) |
| :--- | :--- | :--- | :--- | :--- |
| **Sony DualSense (PS5)** | `0x054C` / `0x0CE6`, `0x0DF2` (Edge) | USB & BT | USB Report `0x01` (64 B); BT Report `0x31` (78 B, CRC-32 verified after feature report `0x05` read) | USB Report `0x02` (48 B); BT Report `0x31` (78 B, `0xA2` seed + IEEE CRC-32 tail). `valid_flag0` bit 0/1 = compatible rumble / haptic vibration; `motor_right` (high-freq), `motor_left` (low-freq); bytes `11..21` right adaptive trigger, `22..32` left adaptive trigger; bytes `45..47` RGB lightbar. |
| **Sony DualShock 4 (PS4)** | `0x054C` / `0x05C4`, `0x09CC` | USB & BT | USB Report `0x01` (64 B); BT Report `0x11` (78 B) | USB Report `0x05` (32 B); BT Report `0x11` (78 B, `0xA2` seed + CRC-32). Flags `0x07` (rumble + RGB + flash), bytes `4..5` weak/strong motors, bytes `6..8` RGB LED. |
| **Xbox One / Series X\|S** | `0x045E` / `0x02EA`, `0x0B12`, `0x0B13` | USB (GIP) & BT (HID) | USB GIP `0x20` (button/axis); BT HID Report `0x01` | USB GIP command `0x09` (`enable_mask` 4 motors: left/right trigger + left/right handle, magnitudes `0..100`, duration/delay in 10 ms units). BT HID Output Report `0x03` (9 B: enable mask `0x0F`, 4 motor magnitudes `0..100`, duration, delay, loop count). |
| **Nintendo Switch Pro** | `0x057E` / `0x2009` | USB & BT | Standard `0x30` (full 60 Hz IMU+sticks after subcommand `0x03 0x30`) | Report `0x10` (rumble-only, 10 B) or `0x01` (subcommand + 8-byte HD Rumble encoded freq/amp pair for left/right linear resonant actuators). |
| **Generic USB/BT HID** | Any VID/PID in `gamecontrollerdb.txt` | USB & BT | Parsed via `IOHIDDevice` element array + `SDL_GameControllerDB` GUID mapping | Standard USB HID PID (`kHIDPage_PID = 0x0F`) if descriptor advertises `Set Effect` / `Effect Operation` output reports; otherwise graceful no-op. |

#### Legacy `ForceFeedback.framework`
Older macOS games, SDL2's legacy haptic backend (`SDL_syshaptic.c`), and racing/flight sims link `/System/Library/Frameworks/ForceFeedback.framework/Versions/A/ForceFeedback`.
- **Required C API:** `FFIsForceFeedback(io_service_t)`, `FFCreateDevice(io_service_t, FFDeviceObjectReference *)`, `FFReleaseDevice`, `FFDeviceGetForceFeedbackCapabilities`, `FFDeviceSendForceFeedbackCommand` (`FFSFFC_RESET`, `FFSFFC_STOPALL`, `FFSFFC_SETACTUATORSON/OFF`), `FFDeviceSetForceFeedbackProperty` (`FFPROP_FFGAIN`, `FFPROP_AUTOCENTER`), `FFDeviceCreateEffect` (supporting `kFFEffectType_ConstantForce_ID`, `kFFEffectType_Sine_ID`, `kFFEffectType_Square_ID`, `kFFEffectType_RampForce_ID`), `FFDeviceReleaseEffect`, `FFEffectSetParameters`, `FFEffectStart`, `FFEffectStop`, `FFEffectGetEffectStatus`.
- **Implementation:** Thin `MPL-2.0` wrapper translating `FFEFFECT` parameters (magnitude, duration, attack/fade envelope) into the exact same HID output report dispatcher shared with `CoreHaptics.framework`, avoiding any duplicate rumble transport code.

### 2.4 `CoreHaptics.framework` & `GCDeviceHaptics` Bridge

Modern macOS games (Unity 2022+, Godot 4.x, SDL3 `SDL_PlayHapticRumble`, Apple Arcade ports) drive controller haptics through `CoreHaptics.framework` (`CHHapticEngine`) obtained from `[controller.haptics createEngineWithLocality:]`.

- **Required Objective-C API Surface:**
  - `CHHapticEngine`: `+ (id<CHHapticDeviceCapability>)capabilitiesForHardware`, `- (instancetype)initAndReturnError:`, `- (BOOL)startAndReturnError:`, `- (void)startWithCompletionHandler:`, `- (void)stopWithCompletionHandler:`, `- (id<CHHapticPatternPlayer>)createPlayerWithPattern:error:`, `- (id<CHHapticAdvancedPatternPlayer>)createAdvancedPlayerWithPattern:error:`, `stoppedHandler`, `resetHandler`, `playsHapticsOnly`, `isAutoShutdownEnabled`, `currentTime`.
  - `CHHapticPattern`: `- (instancetype)initWithEvents:parameters:error:`, `- (instancetype)initWithEvents:parameterCurves:error:`, `- (instancetype)initWithDictionary:error:` (AHAP JSON dictionary), `duration`.
  - `CHHapticEvent`: `CHHapticEventTypeHapticTransient`, `CHHapticEventTypeHapticContinuous`, `relativeTime`, `duration`, `eventParameters` (`CHHapticEventParameterIDHapticIntensity`, `CHHapticEventParameterIDHapticSharpness`, `AttackTime`, `DecayTime`, `ReleaseTime`).
  - `CHHapticDynamicParameter` / `CHHapticParameterCurve` (`CHHapticDynamicParameterIDHapticIntensityControl`, `SharpnessControl`).
  - `CHHapticPatternPlayer` / `CHHapticAdvancedPatternPlayer`: `startAtTime:error:`, `stopAtTime:error:`, `sendParameters:atTime:error:`, `cancelAndReturnError:`, `loopEnabled`, `loopEnd`, `playbackRate`.
- **120 Hz Waveform-to-Actuator Synthesis Engine:**
  - Each active `CHHapticEngine` bound to a `GCDeviceHaptics` locality runs a lightweight `dispatch_source_t` timer (8.33 ms / 120 Hz tick, coalesced when idle -> 0% CPU when no pattern is playing).
  - At each tick `t`, active `CHHapticEvent`s (transient pulses modeled as 25 ms raised-cosine impulses; continuous events modulated by ADSR + `CHHapticParameterCurve`s) are summed into `(intensity ∈ [0,1], sharpness ∈ [0,1])`.
  - **Actuator Mapping:**
    * **Dual-Motor Rumble (Xbox / DS4 / Generic):** Low-frequency strong motor `M_low = clamp(intensity * (1.0 - 0.5 * sharpness))`; high-frequency weak motor `M_high = clamp(intensity * (0.4 + 0.6 * sharpness))`. Trigger localities (`LeftTrigger`/`RightTrigger`) map directly to Xbox GIP trigger motors `2` & `3`.
    * **DualSense Voice-Coil Actuators:** When connected over USB with audio-haptics enabled (optional) or via standard Report `0x02`/`0x31` improved rumble emulation (`valid_flag0 = 0x03`, `valid_flag2 = 0x04`), intensity/sharpness map to left/right voice-coil amplitude + frequency bands without needing a separate USB Audio sink.
  - Rate-limits HID output reports to `<= 60 Hz` (or change-threshold `> 1/255`) to prevent Bluetooth HCI buffer saturation, and automatically sends a zero-rumble stop packet on `stopWithCompletionHandler:`, `dealloc`, or process exit.

### 2.5 3D Spatial Audio (`AVAudioEnvironmentNode` + `SpatialMixer` AU + `OpenAL.framework`)

#### Shared Permissive DSP Core: `ValveSoftware/steam-audio` (`libphonon` v4.8.1, `Apache-2.0`)
Instead of hand-rolling HRTF convolution, spherical interpolation, or reverb filters, EdenOS builds `libphonon.dylib` (`Apache-2.0`) + `libmysofa.dylib` (`BSD-3-Clause`) once in `contrib/` and consumes it from two Apple ABI surfaces:

1. **`kAudioUnitSubType_SpatialMixer` (`'3dem'`) & `kAudioUnitSubType_3DMixer` (`'3dmx'`) in `AudioToolbox.framework`:**
   - Registered in `Frameworks/AudioToolbox/AudioUnit.c` alongside `kAudioUnitSubType_MultiChannelMixer` (`'mcmx'`).
   - Supports up to 64 mono/stereo input buses, each with azimuth/elevation/distance (or 3D Cartesian position), gain, distance attenuation model, Doppler shift (pitch/resampling ratio via existing `contrib/speexdsp`), and reverb send level.
   - Internally instantiates an `IPLContext` + `IPLHRTF` (default embedded HRTF or user-supplied SOFA file via `libmysofa`) + per-bus `IPLBinauralEffect` (for `HRTF`/`HRTFHQ` modes) or `IPLPanningEffect` (for `EqualPowerPanning` / `SphericalHead`), plus a shared `IPLReflectionEffect` (parametric/convolution reverb) mixed into the stereo output bus fed to `coreaudiod`.
   - Zero heap allocations on the real-time audio render callback (`AURenderCallback`): all `IPLAudioBuffer` scratch buffers (512 frames @ 48 kHz = `10.67 ms`, matching `Services/coreaudiod/coreaudiod_proto.h:33`) are pre-allocated during `AudioUnitInitialize()`.
2. **`AVAudioEnvironmentNode` & `AVAudio3DMixing` in `AVFoundation.framework`:**
   - **`AVAudio3DMixing` protocol** (adopted by `AVAudioPlayerNode` and `AVAudioMixerNode`): `renderingAlgorithm` (`EqualPowerPanning`, `SphericalHead`, `HRTF`, `HRTFHQ`, `Auto`), `rate`, `reverbBlend`, `position` (`AVAudio3DPoint`), `sourceMode`, `pointSourceInHeadMode`, `obstruction`, `occlusion`.
   - **`AVAudioEnvironmentNode : AVAudioNode`**: `listenerPosition` (`AVAudio3DPoint`), `listenerVectorOrientation` (`AVAudio3DVectorOrientation`: `forward`, `up`), `listenerAngularOrientation` (`AVAudio3DAngularOrientation`: `yaw`, `pitch`, `roll`), `distanceAttenuationParameters` (`AVAudioEnvironmentDistanceAttenuationParameters`: `Inverse`, `Linear`, `Exponential`, `referenceDistance`, `maximumDistance`, `rolloffFactor`), `reverbParameters` (`AVAudioEnvironmentReverbParameters`: `enable`, `level`, `loadFactoryReverbPreset:`), `outputType` (`Auto`, `Headphones`, `BuiltInSpeakers`, `ExternalSpeakers`), `applicableRenderingAlgorithms`.
   - Connects seamlessly inside `AVAudioEngine` (`AVAudioPlayerNode` -> `AVAudioEnvironmentNode` -> `mainMixerNode` -> `outputNode`), delegating all DSP to `kAudioUnitSubType_SpatialMixer`.
3. **`OpenAL.framework` (`/System/Library/Frameworks/OpenAL.framework/Versions/A/OpenAL`):**
   - Built from upstream `kcat/openal-soft` v1.25.2 (`LGPL-2.0-or-later`, dynamic `.dylib` only — see Section 3 for LGPL §6 compliance analysis) configured strictly with `-DALSOFT_BACKEND_COREAUDIO=ON` and all other OS backends disabled, plus Apache-2.0 SADIE II HRTF tables.
   - Exports the complete Apple `OpenAL.framework` symbol surface: OpenAL 1.1 (`al*`, `alc*`), `ALC_EXT_CAPTURE`, `AL_EXT_STATIC_BUFFER` (critical for classic macOS/iOS OpenAL ports), `ALC_EXT_EFX` (reverb/filters), and `ALC_SOFT_HRTF`.
   - Streams directly into EdenOS's RT `coreaudiod` via `CoreAudio.framework` (`AudioUnit` `HALOutput`).

### 2.6 Low-Latency Game Presentation, Pointer Lock & FREEDOM Game Mode

#### A. Relative Mouse Lock & Cursor Confinement (`SkyLightServer` + `CoreGraphics` + `AppKit`)
To fix the clamping bug at `SkyLightServer.c:3691-3699` and the legacy `_windowServerRPC` mismatch at `CGDirectDisplay.m:1200-1235`:
1. **New `SkyLightServer` Mach IPC Opcodes (`CoreServices/SkyLightServer/CARenderProto.h`):**
   - `CA_MSG_MOUSE_SET_ASSOCIATION` (`pid`, `wid`, `bool associated`): When `associated == false` and the caller owns the focused window (or holds display capture), `SkyLightServer` enters **Pointer-Locked Relative Mode** for that client.
   - `CA_MSG_MOUSE_WARP` (`x`, `y`): Moves `g_cursor_x`/`g_cursor_y` directly and suppresses synthetic delta spikes on the next event.
   - `CA_MSG_MOUSE_GET_LAST_DELTA` (reply: `int32_t dx, dy`): Atomically reads and clears the client's accumulated raw relative delta counter.
   - `CA_MSG_CURSOR_VISIBILITY` (`bool visible`): Properly hides/shows both hardware (`IOVirtIOGPU` cursor) and software cursors per-client (automatically restored when the client loses focus or terminates).
2. **`SkyLightServer.c` Event Loop Changes (`~3678-3730`):**
   - Always record raw unclamped `(raw_dx, raw_dy)` from `EV_REL` (or `abs_dx, abs_dy` delta in relative-emulation mode for QEMU `usb-tablet`) *before* clamping `g_cursor_x/y`.
   - When `g_mouse_associated == 0` for the focused client: freeze `g_cursor_x`/`g_cursor_y` at the lock anchor point (never hitting screen edges), accumulate `(raw_dx, raw_dy)` into `focus_conn->pending_dx/dy`, and deliver `(raw_dx, raw_dy)` inside every `CA_EV_MOUSE_MOVED` / `CA_EV_MOUSE_DRAGGED` event sent to `AppKit` so `[NSEvent deltaX]` / `[NSEvent deltaY]` (`NSEvent_mouse.m:50-55`) and `CGGetLastMouseDelta()` report exact, unbounded, sub-pixel-accurate deltas.
   - Automatically release pointer lock on `Cmd+Tab`, `Cmd+Q`, focus loss, or client Mach port death (`MACH_NOTIFY_DEAD_NAME`) so a crashed game can never trap the user's cursor.
3. **Wire `CGDirectDisplay.m:1170-1235`** (`CGDisplayHideCursor`, `CGDisplayShowCursor`, `CGAssociateMouseAndMouseCursorPosition`, `CGWarpMouseCursorPosition`, `CGGetLastMouseDelta`) directly to `SkyLight` (`SL*`) client wrappers backed by the new `CARenderProto.h` messages, eliminating the dead `_windowServerRPC` calls and the `FIXME` at line `1230`.

#### B. Zero-Copy `CAMetalLayer` Pacing & Fullscreen Direct-Scanout Bypass
1. **`CAMetalLayer` Spec Completeness (`Frameworks/Metal/CAMetalLayer.h` & `Metal.m`):**
   - Add `@property BOOL displaySyncEnabled;` (default `YES` on macOS). When `YES` (FIFO / VSync), `nextDrawable` / `present` paces to `/tmp/.eden_display_vblank` (`eden_vblank_page_t`). When `NO` (Mailbox / immediate), `present` submits the latest completed surface immediately without blocking on VBlank, dropping superseded frames cleanly in the 3-slot ring (eliminating input-to-photon stall while preventing tearing via atomic `IOSurface` swap).
   - Add `@property BOOL allowsNextDrawableTimeout;` (default `YES`). Replace unconditional `pthread_cond_wait` (`Metal.m:2059`) with `pthread_cond_timedwait` (1.0 s timeout returning `nil` when `YES`), matching Apple Metal's documented anti-deadlock contract.
   - Implement `MTLDrawable` pacing methods on `EdenCAMetalDrawable`: `- (void)presentAtTime:(CFTimeInterval)`, `- (void)presentAfterMinimumDuration:(CFTimeInterval)`, `- (void)addPresentedHandler:(MTLDrawablePresentedHandler)`, and `@property (readonly) CFTimeInterval presentedTime;`.
   - **Eliminate CPU Readback on Present:** Replace `[_texture syncToIOSurface]` (`Metal.m:1935`) with a zero-copy VirtIO-GPU `RESOURCE_BLOB` / `VK_KHR_external_memory_fd` path when `IOVirtIOGPU` blob sharing is active (falling back to `eden_vkm_texture_readback` only on software Lavapipe/SwiftShader or non-blob surfaces).
2. **Fullscreen Direct-Scanout Bypass (`CoreServices/SkyLightServer/SLVulkanCompositor.c`):**
   - At the start of `sl_vk_compose_frame()` (`SLVulkanCompositor.c:1275`), check the **Direct-Scanout Precondition**:
     1. Exactly one top-most visible window covers `100%` of the display bounds (`x==0, y==0, w==fb_w, h==fb_h`) with `alpha == 1.0f`, no visible menubar/Dock/notification overlay above it, and `titled == 0` (fullscreen).
     2. The window's `IOSurface` has a valid `IOVirtIOGPU` `RESOURCE_BLOB` ID (`virtio_res_id != 0`) and matching pixel format (`BGRA8` / `RGBA8`).
     3. Either hardware cursor is active (`ca_render_server_hw_cursor_available()`) OR cursor is hidden (`g_cursor_visible == 0`).
   - When all three hold, **skip all 4 Vulkan composition passes** and issue `VIRTIO_GPU_CMD_SET_SCANOUT_BLOB` directly on the game's `IOSurface` blob resource ID + fence, then update `/tmp/.eden_display_vblank` immediately on fence completion. This removes an entire full-screen GPU blit + memory bandwidth pass (saving `2–6 ms` per frame at 1440p/4K).
3. **Dynamic Refresh Rate / VRR (`Frameworks/CoreVideo/CVDisplayLink.m`):**
   - Update `CVDisplayLink.m:163-164` to derive `videoTimeScale` and `videoRefreshPeriod` dynamically from `vb->refresh_ns` (e.g., 60 Hz, 120 Hz, 144 Hz, or VRR) rather than hardcoding `600 / 10`.
   - Wire `CGLSetParameter(ctx, kCGLCPSwapInterval, &val)` in `Frameworks/OpenGL/OpenGL.c` to the same `displaySyncEnabled` (`val == 0` -> mailbox/uncapped, `val >= 1` -> VBlank-paced) mechanism.

#### C. FREEDOM-Aligned macOS Game Mode (`CoreServices/gamepolicyd/`)
Apple introduced Game Mode in macOS 14 Sonoma via `gamepolicyd`. EdenOS implements a clean, transparent, **FREEDOM-aligned** equivalent:
- **Zero Lockdown / Owner-First Control:** Unlike Apple's opaque policy daemon, EdenOS's `gamepolicyd` is 100% inspectable and user-controllable via `defaults write org.edenos.gamepolicyd Mode -string auto|on|off` (and a lightweight CLI `eden-gamemode status|on|off|pid <pid>`), with **zero** code-signing/entitlement gates and **zero** restrictions on debugging, modding, or attaching profilers (`lldb`/`dtrace`) to games.
- **Automatic Activation Criteria (when `Mode == auto`):**
  1. `SkyLightServer` notifies `gamepolicyd` (via Mach IPC) when the focused window enters fullscreen (`fullscreen == 1`).
  2. `gamepolicyd` inspects the process's `Info.plist` (`LSApplicationCategoryType` matching `public.app-category.*-games`) OR a user-configured allowlist (`~/.config/eden/gamemode-apps.plist`) OR explicit opt-in via `eden-gamemode`.
- **Kernel & Subsystem Actions While Active:**
  1. **Foreground Game Boost:** Calls `task_policy_set()` / `proc_set_bgtask()` (`TASK_CATEGORY_POLICY` -> `TASK_FOREGROUND_APPLICATION`, `TASK_LATENCY_QOS_POLICY` -> `LATENCY_QOS_TIER_0`, `TASK_THROUGHPUT_QOS_POLICY` -> `THROUGHPUT_QOS_TIER_0`), ensuring `thep_qos_ui_is_urgent = 1` (`thread_policy.c:568-571`) and preventing timer coalescing on game threads. Game audio/physics threads calling `thread_policy_set(..., THREAD_TIME_CONSTRAINT_POLICY, ...)` (`thread_policy.c:358-395`) are honored without privilege blocks.
  2. **Background Indexer & Maintenance Throttling:** Places non-interactive background daemons (`fseventsd` log compaction, future `mds`/Spotlight indexing, `periodic` maintenance) into `TASK_POLICY_DARWIN_BG` / `THROTTLE_LEVEL_TIER3` (`thread_policy.c:89-95`) via `setpriority(PRIO_DARWIN_PROCESS, pid, PRIO_DARWIN_BG)` until the game exits fullscreen or loses focus.
  3. **Input Latency Hint:** Signals `IOHIDFamily` / `bluetoothd` (when `P8-HW-3` lands) to request minimum Bluetooth HID connection interval (`7.5 ms` / `125–250 Hz` polling) and disables USB selective suspend on active gamepad endpoints.

---

## 3. Upstream-First Library Evaluation (ZERO GPL/AGPL)

Every candidate library was verified against live upstream GitHub repositories and EdenOS's existing `Libraries/` and `contrib/` directories (`contrib/speexdsp`, `Libraries/zlib`, `Libraries/VulkanLoader`, `contrib/indium`).

| Candidate Library | Repo & Latest Verified Version | Exact License | `arm64` + `amd64` Cross-Build & Deps | Already in EdenOS? | Verdict & Rationale |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **`SDL_GameControllerDB`** | `mdqinc/SDL_GameControllerDB` (rolling `master`, commit `3fcd764`, Dec 2026) | **`zlib`** | Pure text DB (`gamecontrollerdb.txt`), zero build deps, arch-independent. | No | **ADOPT.** Industry-standard mapping table for 1000+ USB/BT controllers. Ship in `GameController.framework/Resources/` and load at runtime for generic HID controllers. |
| **`libsdl-org/SDL` (SDL3)** | `libsdl-org/SDL` (`v3.5.x` / `3.6.0-dev`, commit `03fdc8b`, Dec 2026) | **`zlib`** | CMake/clang cross-build for `arm64`+`amd64`; links only EdenOS `Cocoa`, `Metal`, `OpenGL`, `IOKit`, `CoreAudio`, `GameController`, `CoreHaptics`. | No | **ADOPT (Dual Role):** (1) Cleanly reuse/port its `zlib` HIDAPI controller report tables (DualSense/DS4/Xbox GIP/Switch Pro) into `GameController.framework`; (2) Build unmodified `SDL3` + `testcontroller`/`testrumble`/`testsprite` as primary CI verification target. |
| **`libusb/hidapi`** | `libusb/hidapi` (`v0.16.0`, commit `2df47a9`, Dec 2026) | **Tri-license: `BSD-3-Clause` / `GPL-3.0` / original** (use strictly under **`BSD-3-Clause`**) | Single C file (`mac/hid.c`), links `IOKit` + `CoreFoundation`. | No | **TEST TARGET ONLY (Do not vendor underneath IOKit).** On macOS, `hidapi` is a *client* of `IOHIDManager`. Fixing `IOHIDLib.plugin` makes unmodified `hidapi` apps work automatically; build `hidapi` `hidtest` under `BSD-3-Clause` to validate `IOHIDManager` ABI. |
| **`ValveSoftware/steam-audio` (`libphonon`)** | `ValveSoftware/steam-audio` (`v4.8.1`, Feb 2026) | **`Apache-2.0`** | CMake C++17 cross-build for `arm64`+`amd64` with `-DSTEAMAUDIO_ENABLE_IPP=OFF -DSTEAMAUDIO_ENABLE_MKL=OFF -DSTEAMAUDIO_ENABLE_EMBREE=OFF -DSTEAMAUDIO_ENABLE_RADEONRAYS=OFF -DSTEAMAUDIO_ENABLE_TRUEAUDIONEXT=OFF` + `pffft` (BSD-like) + `flatbuffers` (`Apache-2.0`) + `libmysofa` (`BSD-3-Clause`). | No | **ADOPT.** Battle-tested, permissive `Apache-2.0` C ABI (`phonon.h`) providing production HRTF binauralization, Ambisonics, distance attenuation, occlusion, and reverb. Powers `AVAudioEnvironmentNode` + `kAudioUnitSubType_SpatialMixer` with zero LGPL coupling. |
| **`hoene/libmysofa`** | `hoene/libmysofa` (`v1.3.5`, Aug 2026) | **`BSD-3-Clause`** | CMake C99 cross-build; depends **only** on `zlib` (already in `Libraries/zlib/`). | `zlib` present; `libmysofa` new | **ADOPT.** Required by `steam-audio` for AES69 SOFA HRTF file loading; tiny footprint (`~80 KB` dylib) and zero duplicate deps. |
| **`kcat/openal-soft`** | `kcat/openal-soft` (`v1.25.2`, Nov 2026) | **`LGPL-2.0-or-later`** (+ `Apache-2.0` SADIE II HRTF) | CMake C++17 cross-build (`-DALSOFT_BACKEND_COREAUDIO=ON`, `-DALSOFT_UTILS=OFF`); links `CoreAudio` + `AudioToolbox` + `CoreFoundation`. | No | **ADOPT (Dynamic `.dylib` Only — LGPL §6 Hygiene).** Consistent with EdenOS's existing LGPL §6 dynamic-library policy (`FFmpeg` in `P8-MEDIA-3`): build strictly as standalone `/System/Library/Frameworks/OpenAL.framework/Versions/A/OpenAL` dynamic library so users can freely replace it and zero LGPL code links statically into `MPL-2.0` frameworks. Delivers 100% OpenAL 1.1 + EFX + `ALC_SOFT_HRTF` compatibility immediately. |
| **`mackron/miniaudio`** | `mackron/miniaudio` (`v0.11.26`, Nov 2026) | **`MIT-0` / `Unlicense`** | Single-header C; zero deps. | No | **REJECT.** Lacks built-in HRTF convolution and duplicates audio routing already provided by `coreaudiod` + `speexdsp` (`contrib/speexdsp`) + `steam-audio`. |
| **`Godot Engine 4.x`** | `godotengine/godot` (`v4.4.1` .. `v4.8`, Dec 2026) | **`MIT`** | Official macOS `arm64`/`x86_64` binaries + native Metal renderer (since 4.4) + OpenGL 3.3 Compatibility renderer. | No | **ADOPT AS E2E SMOKE TARGET.** Unmodified upstream `MIT` engine exercising Metal `CAMetalLayer`, `GameController`, `CoreHaptics`, `CoreAudio`, and relative mouse lock simultaneously. |
| **`Quake3e` / `OpenArena` / `SuperTuxKart`** | Upstream repos | **`GPL-2.0` / `GPL-3.0`** | N/A | No | **REJECT FOR IN-TREE VENDORING.** Strictly banned from EdenOS git/CI trees by zero-GPL/AGPL policy. May only be run manually out-of-tree by developers as external user binaries. |

---

## 4. Concrete Work-Package Breakdown & Dual-Arch Verification Gates

All four work packages (`P8-GAME-1`..`P8-GAME-4`) are strictly file-disjoint, respect existing Phase 8 stage ownership (`P8-GPU-3/4`, `P8-MEDIA-2/3`, `P8-UX-3`, `P8-HW-2`), and require passing dual-arch (`arm64` HVF + `amd64` TCG) verification gates before promotion.

### Dependency Graph
```
P8-UX-3 + P8-HW-2 ──► P8-GAME-1 (HID Gamepad Pipe & IOHIDLib.plugin)
                            │
                            ▼
                      P8-GAME-2 (GameController + CoreHaptics + ForceFeedback)
                                                │
P8-MEDIA-2 + P8-MEDIA-3 ──► P8-GAME-3 (Steam Audio HRTF + AVAudioEnvironmentNode + OpenAL)
                                                │
P8-GPU-3 + P8-GPU-4 + P8-GAME-2 + P8-GAME-3 ────┴──► P8-GAME-4 (Pointer Lock, Direct Scanout, Game Mode & E2E)
```

### Work Package Table

| WP ID | Dependencies | Owned File Paths (Strictly Disjoint) | Concrete Deliverables | Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG) |
| :--- | :--- | :--- | :--- | :--- |
| **`P8-GAME-1`**<br>HID Gamepad Kernel/UserClient Pipe & `IOHIDLib.plugin` | `P8-UX-3`, `P8-HW-2` | `Kernel/Extensions/IOHIDFamily/IOHIDLib/**`<br>`Kernel/Extensions/IOHIDFamily/Makefile` (add `IOHIDLib` subdir)<br>`Kernel/Extensions/EdenXHCIPort/{EdenXHCIHID.cpp,EdenXHCIHID.h}`<br>`Kernel/Extensions/EdenVirtIOHID/EdenVirtIOHID.cpp`<br>`Kernel/IOKitUser/hid.subproj/IOHIDDevice.cpp`<br>`tools/tests/P8-GAME-1-hid-gamepad-gate.sh` | 1. Build & install `IOHIDLib.plugin` (`arm64`+`amd64`) + direct `IOHIDLibUserClient` fallback in `IOHIDDevice.cpp`.<br>2. Add Interrupt-OUT pipe (`<= 512 B`), `SET_REPORT`, generic `IOHIDDevice` gamepad/joystick nub, and Xbox GIP matching in `EdenXHCIHID.cpp`.<br>3. Add `BTN_GAMEPAD`/`ABS_X..RZ`/`ABS_HAT0X/Y` + `IOHIDDevice` nub in `EdenVirtIOHID.cpp` + verify `IOHIDUserDeviceCreate` virtual HID injection. | **`P8-GAME-1-hid-gamepad-gate.sh`:** Boot both `arm64` HVF & `amd64` TCG QEMU guests; inject a virtual USB/HID gamepad via `IOHIDUserDeviceCreate` (and verify VirtIO-input gamepad descriptor); run `BSD-3-Clause` `hidapi` + native `IOHIDManager` probe asserting: (a) device matched on `kHIDPage_GenericDesktop`/`kHIDUsage_GD_GamePad`, (b) button + analog stick input reports delivered with `< 5 ms` latency, (c) `IOHIDDeviceSetReport` output report round-tripped back to virtual device verbatim with `kIOReturnSuccess`. |
| **`P8-GAME-2`**<br>`GameController`, `CoreHaptics` & `ForceFeedback` Frameworks | `P8-GAME-1` | `contrib/sdl_gamecontrollerdb/**`<br>`Frameworks/GameController/**`<br>`Frameworks/CoreHaptics/**`<br>`Frameworks/ForceFeedback/**`<br>`tools/tests/P8-GAME-2-gamecontroller-haptics-gate.sh` | 1. Vendor `mdqinc/SDL_GameControllerDB` (`zlib`).<br>2. Implement `GameController.framework` (`GCController`, `GCExtendedGamepad`, `GCMicroGamepad`, `GCDualSenseGamepad`, `GCDualShockGamepad`, `GCXboxGamepad`, `GCDeviceHaptics/Battery/Light`, `GCKeyboard`, `GCMouse`, notifications) with DualSense (USB/BT CRC-32 + adaptive triggers), DS4, Xbox GIP, Switch Pro, and generic HID codecs.<br>3. Implement `CoreHaptics.framework` (`CHHapticEngine`, `CHHapticPattern`, `CHHapticEvent`, 120 Hz synthesis engine -> `GCDeviceHaptics`).<br>4. Implement `ForceFeedback.framework` (`FFCreateDevice`, `FFDeviceCreateEffect`). | **`P8-GAME-2-gamecontroller-haptics-gate.sh`:** Boot both arches; inject virtual DualSense (`054C:0CE6`), Xbox Series (`045E:0B12`), and generic HID gamepads; verify:<br>(a) `GCControllerDidConnectNotification` fires with exact profile class (`GCDualSenseGamepad` / `GCXboxGamepad` / `GCExtendedGamepad`),<br>(b) button/axis/D-pad values match injected HID reports within `0.001` float tolerance,<br>(c) `CHHapticEngine` continuous+transient pattern produces valid DualSense Report `0x02` (motor/trigger bytes) & Xbox GIP `0x09` packets captured on the virtual device,<br>(d) `ForceFeedback` `FFEffectStart` emits matching rumble packet,<br>(e) `GCControllerDidDisconnectNotification` fires cleanly with 0 leaked objects. |
| **`P8-GAME-3`**<br>3D HRTF Spatial Audio (`AVAudioEnvironmentNode`, `SpatialMixer` & `OpenAL`) | `P8-MEDIA-2`, `P8-MEDIA-3` | `contrib/steam-audio/**`<br>`contrib/libmysofa/**`<br>`contrib/openal-soft/**`<br>`tools/build-spatial-audio-upstream.sh`<br>`Frameworks/AVFoundation/{AVAudioEnvironmentNode.h,AVAudioEnvironmentNode.m,AVAudio3DMixing.h}`<br>`Frameworks/AudioToolbox/AUSpatialMixer.c`<br>`Frameworks/OpenAL/**`<br>`tools/tests/P8-GAME-3-spatial-audio-gate.sh` | 1. Cross-build `ValveSoftware/steam-audio` v4.8.1 (`Apache-2.0`) + `hoene/libmysofa` v1.3.5 (`BSD-3-Clause`) for `arm64`+`amd64`.<br>2. Implement `kAudioUnitSubType_SpatialMixer` (`'3dem'`) & `3DMixer` (`'3dmx'`) over `libphonon` with lock-free RT render callback.<br>3. Implement `AVAudioEnvironmentNode` + `AVAudio3DMixing` (HRTF/HRTFHQ, distance attenuation, Doppler, reverb).<br>4. Cross-build dynamic `OpenAL.framework` (`kcat/openal-soft` v1.25.2, `LGPL-2.0+` §6 dynamic `.dylib` over `CoreAudio.framework`). | **`P8-GAME-3-spatial-audio-gate.sh`:** Boot both arches; run headless DSP + `coreaudiod` loopback probe verifying:<br>(a) `AVAudioEnvironmentNode` with `HRTF` renders a mono 1 kHz sine at `(-2, 0, 0)` (left) vs `(+2, 0, 0)` (right) with measured Interaural Level Difference (ILD `>= 6 dB`) and Interaural Time Difference (ITD `>= 0.3 ms`) flipping cleanly across azimuth,<br>(b) inverse distance attenuation drops RMS by `~6 dB` per distance doubling,<br>(c) `OpenAL.framework` (`alcOpenDevice`, `alSource3f`, `ALC_SOFT_HRTF`) renders spatialized stereo PCM with zero XRuns over 10 s and `otool -L` confirms dynamic LGPL isolation. |
| **`P8-GAME-4`**<br>Pointer Lock, Direct-Scanout `CAMetalLayer`, VRR & FREEDOM Game Mode | `P8-GPU-3`, `P8-GPU-4`, `P8-GAME-2`, `P8-GAME-3` | `CoreServices/SkyLightServer/{CARenderProto.h,SkyLightServer.c,SLVulkanCompositor.c}`<br>`Frameworks/CoreGraphics/CGDirectDisplay.m`<br>`Frameworks/Metal/{CAMetalLayer.h,Metal.m}`<br>`Frameworks/CoreVideo/CVDisplayLink.m`<br>`Frameworks/OpenGL/OpenGL.c` (`kCGLCPSwapInterval`)<br>`CoreServices/gamepolicyd/**`<br>`tools/tests/P8-GAME-4-gaming-e2e-gate.sh` | 1. Add `CA_MSG_MOUSE_SET_ASSOCIATION` / `WARP` / `GET_LAST_DELTA` / `CURSOR_VISIBILITY` in `SkyLightServer` and wire `CGDirectDisplay.m`.<br>2. Add `displaySyncEnabled`, `allowsNextDrawableTimeout`, `presentAfterMinimumDuration:`, `addPresentedHandler:`, and zero-copy VirtIO blob path in `CAMetalLayer`.<br>3. Add fullscreen direct-scanout bypass (`VIRTIO_GPU_CMD_SET_SCANOUT_BLOB`) in `SLVulkanCompositor.c` + dynamic `refresh_ns` in `CVDisplayLink.m`.<br>4. Implement FREEDOM-aligned `CoreServices/gamepolicyd/` (`LSApplicationCategoryType` + `eden-gamemode` CLI + `fseventsd` BG throttling). | **`P8-GAME-4-gaming-e2e-gate.sh`:** Boot both `arm64` HVF & `amd64` TCG QEMU guests:<br>(a) Pointer-lock test: call `CGAssociateMouseAndMouseCursorPosition(false)`, inject `+5000 px` continuous relative mouse motion, assert cursor stays pinned and `CGGetLastMouseDelta` + `NSEvent.deltaX` sum to exactly `+5000` with zero edge clamping,<br>(b) `CAMetalLayer` test: verify `allowsNextDrawableTimeout` returns `nil` after 1 s when all 3 drawables are held; verify `displaySyncEnabled = NO` achieves uncapped frame pacing and fullscreen direct-scanout counter increments in `SkyLightServer` telemetry,<br>(c) `gamepolicyd` test: launch fullscreen app with `LSApplicationCategoryType = public.app-category.action-games`, verify `task_policy_get` foreground latency QoS tier 0 + `fseventsd` throttled to `DARWIN_BG` and restored on exit,<br>(d) Real unmodified `SDL3` (`zlib`) Metal + OpenGL 3D cube/gamepad/audio smoke app (and optional `Godot 4.x` `MIT` headless/windowed smoke binary) runs 300 frames with measured FPS, p99 frame-time, and 0 crashes/leaks. |

---

## 5. Key Risks & Architectural Mitigations

1. **QEMU `usb-tablet` vs Relative Mouse in Pointer-Lock Mode:** QEMU defaults to `usb-tablet` (absolute coordinates) for seamless host mouse integration. When a game calls `CGAssociateMouseAndMouseCursorPosition(false)`, absolute coordinates stop changing if the host cursor hits the QEMU window edge. **Mitigation:** Document `-device virtio-mouse-pci` (or QEMU mouse grab) for FPS gameplay, and in `SkyLightServer.c` compute deltas from `EV_REL` natively while falling back to `abs - prev_abs` when only `EV_ABS` is present.
2. **Bluetooth Gamepad Output Report CRC-32 & MTU:** DualSense/DualShock 4 over Bluetooth silently drop output reports lacking the `0xA2` seed + IEEE CRC-32 trailer or sent before Feature Report `0x05` (calibration) enables enhanced mode. **Mitigation:** Implement the exact SDL3 (`zlib`) BT handshake state machine inside `GameController.framework` and unit-test CRC-32 byte vectors in `P8-GAME-2`.
3. **Zero-Copy `CAMetalLayer` Fallback on Software Rasterizers:** On `amd64` TCG (Lavapipe/SwiftShader) without host VirtIO-GPU 3D blob sharing, `VK_KHR_external_memory_fd` is unavailable. **Mitigation:** Keep `eden_vkm_texture_readback` as an automatic fallback when `iosurface_virtio_res_id == 0`, while taking the zero-copy blob path on `arm64` HVF / Venus / bare-metal GPUs.
4. **License Hygiene Audit (`symaudit` / `LICENSES.md`):** Ensure `contrib/openal-soft` is built strictly as a dynamic `.dylib` with zero static linkage into any `MPL-2.0` binary, and record `Apache-2.0` (`steam-audio`), `BSD-3-Clause` (`libmysofa`), `zlib` (`SDL_GameControllerDB`), and `LGPL-2.0-or-later` (`openal-soft` dynamic `.dylib`) in `LICENSES.md` when promoted.
