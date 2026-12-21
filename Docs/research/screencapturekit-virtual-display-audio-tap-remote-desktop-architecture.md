# ScreenCaptureKit, Virtual Displays, CoreAudio Process Taps & Remote Desktop Architecture for EdenOS

- **Track:** Research-Only Track #21 (Architecture & Upstream Evaluation)
- **Date:** 2026-12-20
- **Scope:** Read-only codebase audit + first-principles ABI/pipeline design + zero-GPL upstream evaluation + file-disjoint Phase 8 work packages (`P8-CAP-1` through `P8-CAP-4`)
- **Target Architectures:** `arm64` (HVF/TCG) and `amd64` (TCG/KVM)
- **Status:** Research Complete — Ready for Director Review & Roadmap Promotion

---

## Executive Summary

Modern macOS desktop applications — Chromium, Electron, OBS Studio, Discord, Zoom, VS Code screen-sharing plugins, and Apple's own `Screenshot.app` — have converged on four tightly coupled OS primitives:

1. **`ScreenCaptureKit.framework` (macOS 12.3+ / 14+ / 15+)** for zero-copy display, window, and application-filtered video capture (`IOSurface`-backed `CVPixelBuffer` -> `CMSampleBuffer`) alongside legacy `CGDisplayStream` and `CGWindowListCreateImage`.
2. **`CGVirtualDisplay` (CoreGraphics private ObjC SPI)** for programmatic headless and multi-monitor virtual displays used by remote desktop sessions, CI/headless rendering, and second-screen streaming.
3. **`AudioHardwareCreateProcessTap` / `CATapDescription` (macOS 14.2+ CoreAudio)** for per-process, excluded-process, and global system audio loopback without kernel audio kexts (eliminating BlackHole/Soundflower).
4. **Permissively licensed Remote Desktop / Screen Sharing (`FreeRDP 3.x` `Apache-2.0` + `neatvnc`/`aml` `ISC` + optional `libdatachannel` `MPL-2.0`)** backed directly by the same `SkyLightServer` capture pipeline, `VideoToolbox` `VTCompressionSession` (`OpenH264`), and `coreaudiod` process taps.

EdenOS already has the right foundational building blocks: `SkyLightServer`'s Vulkan 1.3 compositor with `IOSurface` and multi-rect dirty damage tracking (`P8-GPU-4`), `Services/coreaudiod/` with RT Mach IPC, per-client `owner_pid`, and `speexdsp 1.2.1` resampling (`P8-MEDIA-2`), and staged LGPL `FFmpeg n7.1.2` + `OpenH264 2.5.0` + `libopus 1.5.2` (`P8-MEDIA-3/4`). However, our codebase audit confirms **zero** compositor capture pipeline, **zero** `ScreenCaptureKit.framework`, **zero** working `CGDisplayStream` / `CGDisplayCreateImage` / `CGWindowListCreateImage` backend, **zero** virtual display support, **zero** `coreaudiod` process tap routing, and **zero** Remote Desktop stack.

This memo specifies a unified, zero-duplication architecture where `ScreenCaptureKit`, `CGDisplayStream`, `CGWindowListCreateImage`, `Screenshot.app`, and the Remote Desktop server all consume a single `SkyLightServer` Vulkan/`IOSurface` capture ring and a single `coreaudiod` SPSC process-tap ring, governed by EdenOS's **FREEDOM policy** (immediate `true` access with a non-blocking Harmony recording/sharing pill and one-click Stop in `SystemUIServer`).

```
+-----------------------------------------------------------------------------------+
|  Apps: Chromium / Electron / OBS / Discord / Zoom / Screenshot.app / ScreenShare  |
+---------------------------+---------------------------+---------------------------+
|  ScreenCaptureKit.fw      |  CoreGraphics.fw          |  CoreAudio.fw             |
|  - SCShareableContent     |  - CGDisplayStream*       |  - AudioHardwareCreate    |
|  - SCStream / SCScreenshot|  - CGWindowListCreateImage|    ProcessTap / CATapDesc |
|  - SCRecordingOutput      |  - CGVirtualDisplay*      |  - Private Aggregate Dev  |
|  - SCStreamFrameInfo*     |  - CGPreflight/Request*   |  - CMAudioClock/Timebase  |
+-------------+-------------+-------------+-------------+-------------+-------------+
              | (Unified Mach IPC)        |                           | (Mach IPC + SPSC SHM)
              v                           v                           v
+-------------------------------------------------------+   +-----------------------+
|  CoreServices/SkyLightServer                          |   |  Services/coreaudiod  |
|  - Display Table: Physical (P8-UX-2) + Virtual Slots  |   |  - ca_tap_slot_t      |
|  - SLVulkanCompositor Capture Pass (Crop/Scale/NV12)  |   |    (PID include/excl/ |
|  - Per-Stream IOSurface Ring + Dirty-Rect Throttling  |   |     global + mute)    |
|  - MACH_NOTIFY_DEAD_NAME auto-teardown                |   |  - 48kHz f32 SPSC SHM |
+---------------------------+---------------------------+   +-----------+-----------+
                            | (Zero-Copy IOSurface)                     |
                            v                                           v
+-----------------------------------------------------------------------------------+
|  Zero-Copy Media & Remote Pipeline                                                |
|  IOSurface -> CVPixelBuffer -> CMSampleBuffer -> VTCompressionSession (OpenH264)  |
|                                               -> AVAssetWriter (FFmpeg MP4/MOV)   |
|  Remote Server: FreeRDP 3.35.0 (Apache-2.0) | neatvnc 1.0.4 (ISC) | libdatachannel|
+-----------------------------------------------------------------------------------+
                            | (SUI_MSG_CAPTURE_STATE = 62011)
                            v
+-----------------------------------------------------------------------------------+
|  CoreServices/SystemUIServer: Non-blocking Harmony Capture Pill + One-Click Stop  |
+-----------------------------------------------------------------------------------+
```

---

## 1. Exact Codebase Gap Audit

All paths below were verified directly against `/Users/ariya/eden-os/EdenOS` (read-only). Note one important path correction relative to older notes: the audio daemon lives at **`Services/coreaudiod/`** (not `CoreServices/coreaudiod/`).

### 1.1 `CoreServices/SkyLightServer/`

| File & Lines | Current Implementation | Exact Gap for Capture & Virtual Displays |
| :--- | :--- | :--- |
| `CARenderProto.h:23-62` | Defines Mach IPC opcodes `CA_MSG_CREATE_CONTEXT` (`50101`) through `CA_MSG_DRAG_QUERY` (`50139`). | **Zero** capture stream opcodes (`50140+`), **zero** single-window/display snapshot opcodes, and **zero** virtual display lifecycle opcodes (`50150+`). |
| `SkyLightServer.c:4186-4306` | Main Mach IPC dispatch switch handles context/window/drag/Harmony/cursor messages only; triggers `ca_render_server_composite_dirty(...)` (`lines 1576, 1681, 1833, 1895, 2047, 2124, 2186, 2268, 2316, 2355, 2460, 2807, 2828, 3325`) and marks damage via `ca_damage_mark_rect(...)` (`lines 334, 474, 513, 528, 574, 646, 822, 829, 844`). | **Zero** handlers for legacy `kCGDisplayCreateImageForRect` or `kCGDisplayStream*` (`0` matches in `SkyLightServer.c`), **zero** capture subscriber registry, and **zero** `MACH_NOTIFY_DEAD_NAME` cleanup for capture clients or virtual displays. |
| `CARenderServerCore.c:105-165, 343-385` | Hardcodes a single global `static struct ca_display_state g_disp` (`lines 105-165`) owning one `IOSurfaceRef comp_surface` (`line 118`, BGRA `0x42475241` via `create_compositor_surface()` at `lines 343-385`), one `/dev/fb` fd/map, and one `io_connect_t gpu_conn`. | No multi-display or virtual-display array yet (physical multi-scanout is planned in `P8-UX-2`). Virtual displays need display slots with `is_virtual = true` that composite into an `IOSurface` without requiring `/dev/fb` or `IOVirtIOGPU` hardware scanouts. |
| `CARenderServerCore.c:168-290, 1072-1294` | Implements multi-rect damage tracking (`CA_MAX_DIRTY_RECTS = 8`, `g_dmg_rects[]`, `ca_damage_mark_rect`, `ca_damage_notify`, `lines 168-290`), shared `eden_vblank_page_t` (`lines 42-75`), and `kqueue` idle-sleeping 60 Hz compositor loop (`lines 1255-1294`). | `ca_render_server_composite_dirty` (`lines 1072-1244`) presents solely to `g_disp.comp_surface` and `/dev/fb`. **Zero** capture stream fan-out, **zero** per-stream dirty-rect accumulation/pacing (`minimumFrameInterval`), and **zero** offscreen filtered composite pass for window/app-excluded streams. |
| `SLVulkanCompositor.c:262, 302, 484, 535, 1271-1695` | `sl_vk_comp_composite_frame` (`lines 1271-1695`) executes Pass 0 (dirty-rect culling), Pass 1 (wallpaper, `line 1342`), Pass 2 (Dual-Kawase blur, `lines 1391-1533`), Pass 3a-3e (shadow, tint, titlebar, SDF `IOSurface` blit, rim, `lines 1537-1632`), and Pass 4 (`vkCmdCopyImageToBuffer` -> `readback_buf` -> `memcpy` to `comp_surface`, `lines 1636-1695`). Hardcodes `VK_FORMAT_B8G8R8A8_UNORM` (`lines 262, 302, 484, 535`). | **Zero** capture export pass, **zero** GPU crop/scale (`vkCmdBlitImage`), **zero** Vulkan compute shader for BGRA8 -> NV12 (`'420v'`/`'420f'`) or 10-bit (`'l10r'`), **zero** filtered window-list / cursor-toggle render path, and **zero** direct-to-ring-slot `IOSurface` delivery. |

### 1.2 `Frameworks/CoreGraphics/` & `CoreServices/WindowServer/rpc.h` & `SysApps/grabscr.m`

| File & Lines | Current Implementation | Exact Gap |
| :--- | :--- | :--- |
| `CGDirectDisplay.h:78-101, 218-232` & `WindowServer/rpc.h:91-101` | Declares `CGDisplayStreamRef`, `CGDisplayStreamUpdateRef`, `CGDisplayStreamFrameStatus`, `CGDisplayStreamUpdateRectType`, property keys, and legacy RPC opcodes `kCGDisplayStreamCreate..kCGDisplayStreamUpdateGetTypeID`. | Declarations exist, but the RPC protocol in `WindowServer/rpc.h` is obsolete and unimplemented by `SkyLightServer`. |
| `CGDirectDisplay.m:1277-1318` | Implements all 11 `CGDisplayStream*` functions as **empty stubs** returning `NULL`, `kCGErrorFailure`, or `0`. | Completely non-functional; must be backed by the shared `SkyLightServer` capture stream engine. |
| `CGDirectDisplay.m:382-412` & `SysApps/grabscr.m:69` | `CGDisplayCreateImage` / `CGDisplayCreateImageForRect` send legacy `kCGDisplayCreateImageForRect` over `_windowServerRPC` using SysV `shmat`/`shmctl(IPC_RMID)`. | **Broken on `SkyLightServer`** (which has no handler for `kCGDisplayCreateImageForRect`); breaks `SysApps/grabscr.m:69`. Must migrate to `SkyLightServer` capture snapshot RPC (`IOSurface`-backed). |
| `CGDirectDisplay.h` & `CGDirectDisplay.m` | No privacy preflight/request symbols and no `CGVirtualDisplay*` SPI. | **Missing completely:** `CGPreflightScreenCaptureAccess()`, `CGRequestScreenCaptureAccess()`, and private ObjC classes `CGVirtualDisplay`, `CGVirtualDisplayDescriptor`, `CGVirtualDisplaySettings`, `CGVirtualDisplayMode`. |
| `CGWindow.h:31-44` & `CGWindowInfo.m:126` | `CGWindow.h` only declares `CGWindowListCopyWindowInfo`, `CGWindowListCreate`, and `CGWindowListCreateDescriptionFromArray`. `CGWindowInfo.m:126` hardcodes `kCGWindowOwnerPID` to `getpid()` (the caller's own PID!) and omits `kCGWindowOwnerName` and `kCGWindowName`. | **Missing completely:** `CGWindowListCreateImage`, `CGWindowListCreateImageFromArray`, `CGWindowImageOption`. `CGWindowInfo.m:126` must surface real per-window `owner_pid`, `owner_name`, and `window_title` from `SkyLightServer` (coordinates with `P8-APP-3`) so `SCShareableContent` can enumerate apps and windows accurately. |

### 1.3 `Services/coreaudiod/` & `Frameworks/CoreAudio/`

| File & Lines | Current Implementation | Exact Gap |
| :--- | :--- | :--- |
| `Services/coreaudiod/coreaudiod_proto.h:47-60` | `ca_ipc_op_t` defines `CA_OP_PING (1)` through `CA_OP_GET_CLOCK_INFO (12)`. | **Zero** Process Tap opcodes (`CA_OP_CREATE_PROCESS_TAP`, `CA_OP_DESTROY_PROCESS_TAP`, `CA_OP_GET_PROCESS_LIST`, `CA_OP_TRANSLATE_PID_TO_OBJECT`). |
| `Services/coreaudiod/coreaudiod_mixer.h:19-35` | `ca_client_slot_t` **already records** `pid_t owner_pid` (`line 26`) and pre-allocates `SpeexResamplerState *resampler` (`line 32`). | Good foundation, but **zero** `ca_tap_slot_t` table, **zero** per-tap PID include/exclude filter bitmask, and **zero** `CATapMuteBehavior` mute flag. |
| `Services/coreaudiod/coreaudiod_mixer.c:423-514` | RT mixer loop sums active clients into `mix_buf` and copies the global post-mix stereo float32 into a single `st->monitor_ring` (`lines 504-514`, `CA_MONITOR_RING_FRAMES = 65536`); duplex input rings (`lines 483-495`) are still zero-filled (`ring->in_pcm[...] = 0.0f`). | **Zero** per-PID inclusion/exclusion sub-mix accumulation, **zero** per-tap lock-free SPSC SHM ring exported to clients, and **zero** `CATapMuted` / `CATapMutedWhenTapped` suppression of tapped streams from hardware output. |
| `Frameworks/CoreAudio/CoreAudio.h:195-245` & `AudioHardware.c:615-640, 1071` | Implements core device/stream properties and aggregate device stubs. | **Missing completely:** `AudioHardwareCreateProcessTap`, `AudioHardwareDestroyProcessTap`, `CATapDescription` (ObjC class), `kAudioHardwarePropertyProcessObjectList`, `kAudioHardwarePropertyTranslatePIDToProcessObject`, `kAudioProcessPropertyPID` / `BundleID` / `IsRunningOutput`, `kAudioTapPropertyDescription` / `UID` / `Format`, and aggregate device keys `kAudioAggregateDeviceTapListKey`, `kAudioAggregateDeviceIsPrivateKey`, `kAudioAggregateDeviceTapAutoStartKey`, `kAudioSubTapUIDKey`, `kAudioSubTapDriftCompensationKey`. |

### 1.4 `Frameworks/AVFoundation/`, `Frameworks/ScreenCaptureKit/`, `Frameworks/VideoToolbox/`, `CoreServices/SystemUIServer/`

| Component / File & Lines | Current Implementation | Exact Gap |
| :--- | :--- | :--- |
| `Frameworks/ScreenCaptureKit/` | Directory does **not exist**. | Entire `ScreenCaptureKit.framework` missing. |
| `Frameworks/VideoToolbox/` | Directory does **not exist** (planned under `P8-MEDIA-4`). | `VTCompressionSession` (`OpenH264`) required for zero-copy hardware/software H.264 encoding of captured `CVPixelBuffer`s. |
| `Frameworks/AVFoundation/AVCaptureDevice.h` & `AVAssetPlayer.m:416-482` | `AVCaptureDevice` already enforces FREEDOM policy (`authorizationStatusForMediaType:` -> `AVAuthorizationStatusAuthorized`, `requestAccessForMediaType:` -> immediate `YES`), exposing 1 virtual audio device (`eden-default-audio-in`). | **Missing:** `AVCaptureSession`, `AVCaptureScreenInput`, `AVCaptureVideoDataOutput`, `AVAssetWriter`, `AVAssetWriterInput`, `AVAssetWriterInputPixelBufferAdaptor` (needed for MP4/MOV recording in `Screenshot.app` and `SCRecordingOutput`). |
| `CoreServices/SystemUIServer/StatusBarIPC.h:15-45` & `SystemUIServer.m:1604-1690, 2644+` | Opcodes `62001-62010`, popovers `SUI_POPOVER_NONE (0)`..`SUI_POPOVER_CLOCK (4)`, actions `SUI_ACT_CLICK_ITEM (1)`..`SUI_ACT_DISMISS_ALL (11)`. Renders right-side Harmony pills (Clock, Appearance, Network, Sound) with hover/active semantic tokens. | **Zero** capture/recording indicator pill (`SUI_MSG_CAPTURE_STATE = 62011`, `SUI_POPOVER_CAPTURE = 5`, `SUI_ACT_STOP_CAPTURE = 12`) and **zero** active-session Stop callback to `SkyLightServer`/`coreaudiod`. |

### 1.5 Existing In-Tree & Staged Libraries (Do Not Duplicate)

Per EdenOS's upstream-first policy, new work packages **must link against** these existing libraries rather than vendoring duplicates:
- **In-tree (`Libraries/` & `BSD/lib/` & `contrib/`):** `Libraries/zlib`, `Libraries/VulkanLoader`, `Libraries/VulkanMetal`, `Libraries/ICU`, `BSD/lib/libjpeg` (`libjpeg-turbo`), `BSD/lib/libpng`, `BSD/lib/libzstd`, `BSD/lib/libpixman`, `BSD/lib/libbearssl`, `contrib/speexdsp` (`1.2.1`, BSD-3-Clause), `contrib/lcms2`, `contrib/expat`, `contrib/curl`, `contrib/sqlite3`.
- **Staged crypto (`tools/build-net-crypto-upstream.sh`):** `OpenSSL 3.5` (`Apache-2.0`).
- **Staged media (`tools/build-math-media-upstream.sh`, `P8-MEDIA-3`):** shared LGPL `FFmpeg n7.1.2` (`CONFIG_GPL=0`), `OpenH264 2.5.0` (`BSD-2-Clause`), `dav1d 1.5.0` (`BSD-2-Clause`), `libopus 1.5.2` (`BSD-3-Clause`), `libsamplerate 0.2.2` (`BSD-2-Clause`).

---

## 2. Apple/macOS Architecture & ABI Fidelity

### 2.1 `ScreenCaptureKit.framework` (macOS 12.3+ / 14+ / 15+)

Chromium (`content/browser/media/capture/screen_capture_kit_device_mac.mm`), Electron (`desktopCapturer`), OBS Studio (`mac-capture/mac-sck-video-capture.m`), Discord, Zoom, and `Screenshot.app` depend on the exact Objective-C class, protocol, enum, and `CMSampleBuffer` attachment surface below. All classes must be exported from `/System/Library/Frameworks/ScreenCaptureKit.framework/ScreenCaptureKit` with standard Apple ObjC ABI (`arm64` + `amd64`) and Swift-compatible nullability annotations.

#### Core Classes & Protocols

| Symbol | Intro | Required Selectors / Properties |
| :--- | :--- | :--- |
| `SCShareableContent` | 12.3 / 14.4 | `+getShareableContentWithCompletionHandler:`, `+getShareableContentExcludingDesktopWindows:onScreenWindowsOnly:completionHandler:`, `+getShareableContentExcludingDesktopWindows:onScreenWindowsOnlyBelowWindow:completionHandler:`, `+getShareableContentExcludingDesktopWindows:onScreenWindowsOnlyAboveWindow:completionHandler:`, `+getCurrentProcessShareableContentWithCompletionHandler:` (14.4+). Properties: `windows`, `displays`, `applications`. |
| `SCDisplay` | 12.3 | `displayID` (`CGDirectDisplayID`), `width` (`NSInteger`), `height` (`NSInteger`), `frame` (`CGRect`). |
| `SCWindow` | 12.3 | `windowID` (`CGWindowID`), `frame` (`CGRect`), `title` (`NSString *`), `windowLayer` (`NSInteger`), `owningApplication` (`SCRunningApplication *`), `onScreen` (`BOOL`), `active` (`BOOL`, 13.1+). |
| `SCRunningApplication` | 12.3 | `bundleIdentifier` (`NSString *`), `applicationName` (`NSString *`), `processID` (`pid_t`). |
| `SCContentFilter` | 12.3 / 14.0 | `-initWithDisplay:excludingWindows:`, `-initWithDisplay:includingWindows:`, `-initWithDisplay:includingApplications:exceptingWindows:`, `-initWithDisplay:excludingApplications:exceptingWindows:`, `-initWithDesktopIndependentWindow:`. Properties: `contentRect` (`CGRect`, 14.0+), `pointPixelScale` (`float`, 14.0+), `style` (`SCShareableContentStyle`, 14.0+), `streamType` (`SCStreamType`, 14.0+), `includeMenuBar` (`BOOL`, 14.2+). |
| `SCStreamConfiguration` | 12.3 / 13 / 14 / 15 | Video: `width`, `height`, `sourceRect`, `destinationRect`, `scalesToFit`, `pixelFormat` (`'BGRA'`, `'420v'`, `'420f'`, `'l10r'`), `colorSpaceName`, `colorMatrix`, `showsCursor`, `backgroundColor`, `minimumFrameInterval` (`CMTime`), `queueDepth` (`NSInteger`), `preservesAspectRatio` (14.0+), `ignoresShadowsDisplay` / `ignoresShadowsSingleWindow` (14.2+), `shouldBeOpaque` (14.2+), `captureResolution` (`SCCaptureResolutionType`, 14.0+). Audio: `capturesAudio` (13.0+), `excludesCurrentProcessAudio` (13.0+), `sampleRate` (`NSInteger`, default 48000), `channelCount` (`NSInteger`, default 2), `captureMicrophone` (15.0+), `microphoneCaptureDeviceID` (15.0+). |
| `SCStream` | 12.3 / 13 / 15 | `-initWithFilter:configuration:delegate:`, `-addStreamOutput:type:sampleHandlerQueue:error:`, `-removeStreamOutput:type:error:`, `-startCaptureWithCompletionHandler:`, `-stopCaptureWithCompletionHandler:`, `-updateContentFilter:completionHandler:`, `-updateConfiguration:completionHandler:`, `synchronizationClock` (`CMClockRef`, 13.0+), `-addRecordingOutput:error:` / `-removeRecordingOutput:error:` (15.0+). |
| `SCStreamOutput` (protocol) | 12.3 / 13 / 15 | `-stream:didOutputSampleBuffer:ofType:` where `SCStreamOutputType` = `SCStreamOutputTypeScreen (0)`, `SCStreamOutputTypeAudio (1)`, `SCStreamOutputTypeMicrophone (2)`. |
| `SCStreamDelegate` (protocol) | 12.3 | `-stream:didStopWithError:`, `-outputVideoEffectDidStartForStream:` (14.0+), `-outputVideoEffectDidStopForStream:` (14.0+). |
| `SCScreenshotManager` | 14.0 | `+captureImageWithFilter:configuration:completionHandler:`, `+captureSampleBufferWithFilter:configuration:completionHandler:`. |
| `SCRecordingOutput` & `SCRecordingOutputConfiguration` | 15.0 | Direct MP4/MOV recording (`outputURL`, `videoCodecType`, `outputFileType`) backed internally by `AVAssetWriter` + `VTCompressionSession` (`OpenH264`) + `libopus`/AAC. |

#### `CMSampleBuffer` Attachment Dictionary (`kCMSampleAttachmentKey` -> `SCStreamFrameInfo*`)

Every video `CMSampleBuffer` delivered to `stream:didOutputSampleBuffer:ofType:` MUST attach a `CFDictionaryRef` via `CMSampleBufferGetSampleAttachmentsArray(sbuf, true)` containing:
- `SCStreamFrameInfoStatus` (`NSNumber` of `SCFrameStatus`: `Complete = 0`, `Idle = 1`, `Blank = 2`, `Suspended = 3`, `Started = 4`, `Stopped = 5`).
- `SCStreamFrameInfoDirtyRects` (`NSArray<NSValue *>` of `CGRect` dictionaries encoded via `CGRectCreateDictionaryRepresentation`, matching Apple's exact `CFDictionaryRef` rect representation expected by Chromium and OBS).
- `SCStreamFrameInfoContentRect` (`CFDictionaryRef` from `CGRectCreateDictionaryRepresentation`).
- `SCStreamFrameInfoContentScale` (`NSNumber` float).
- `SCStreamFrameInfoScaleFactor` (`NSNumber` float, e.g. `2.0` on Retina).
- `SCStreamFrameInfoScreenRect` (`CFDictionaryRef` from `CGRectCreateDictionaryRepresentation`).
- `SCStreamFrameInfoDisplayTime` (`NSNumber` `uint64_t` `mach_absolute_time()`).

### 2.2 Unified `SkyLightServer` Capture Pipeline (Zero Duplicated Compositor Code)

`ScreenCaptureKit`, `CGDisplayStream`, `CGWindowListCreateImage`, and `CGDisplayCreateImage` MUST NOT maintain separate framebuffers or separate compositor paths. All four APIs are thin client adapters over **one** `SkyLightServer` capture subsystem (`CoreServices/SkyLightServer/SLCaptureEngine.c`):

| Public API | Mode | Shared `SkyLightServer` RPC | Delivery Mechanism |
| :--- | :--- | :--- | :--- |
| `SCStream` (`ScreenCaptureKit`) | Continuous stream | `CA_MSG_CAPTURE_CREATE` / `START` / `UPDATE` / `STOP` / `ACK_SLOT` | Per-stream `IOSurface` ring (`queueDepth` slots, default 3-8) + Mach notification port (`CA_MSG_CAPTURE_FRAME_READY`) -> `CVPixelBufferCreateWithIOSurface` -> `CMSampleBuffer` |
| `CGDisplayStream` (`CoreGraphics`) | Continuous stream | **Same** `CA_MSG_CAPTURE_*` RPCs (with `display_id`, `source_rect`, `output_w/h`, `pixel_format`, `show_cursor`, `min_frame_time_ns`) | **Same** `IOSurface` ring -> wraps Mach notification into `CGDisplayStreamUpdateRef` (dirty/moved/reduced rects) + `IOSurfaceRef` passed directly to `CGDisplayStreamFrameAvailableHandler` |
| `SCScreenshotManager` (`ScreenCaptureKit`) | One-shot capture | `CA_MSG_CAPTURE_SNAPSHOT` (reuses `SLCaptureEngine` single-frame render pass) | Returns single `IOSurfaceID` -> `IOSurfaceLookup` -> `CGImageRef` or `CMSampleBufferRef` |
| `CGWindowListCreateImage` / `CGDisplayCreateImage` (`CoreGraphics`) | One-shot capture | **Same** `CA_MSG_CAPTURE_SNAPSHOT` (filters by `window_id` + `CGWindowListOption` / `CGWindowImageOption`) | **Same** single `IOSurfaceID` -> `CGImageRef` (replaces broken SysV `shmat` RPC in `CGDirectDisplay.m:382-412` and immediately fixes `SysApps/grabscr.m:69`) |

### 2.3 Zero-Copy Vulkan + `IOSurface` Compositor Capture Pipeline

#### A. Capture Modes & Window/Cursor Filtering
Inside `CoreServices/SkyLightServer/SLVulkanCompositor.c` + `SLCaptureEngine.c`:
1. **Fast Path (Unfiltered Full Display, Matching Format & Resolution, Cursor Excluded or Composited):**
   - If a capture stream requests the full display with no excluded windows and `pixelFormat == 'BGRA'` at native scale, `SLCaptureEngine` avoids re-rendering the scene: Pass 4 of `sl_vk_comp_composite_frame` copies/blits the already-composited Vulkan `VkImage` directly into the stream's next free `IOSurface` ring slot (or shares the read-only snapshot `IOSurface` with copy-on-write refcount when no crop/scale is needed).
2. **Filtered / Single-Window / App-Filtered Path:**
   - When `SCContentFilter` specifies `excludingWindows`, `includingApplications`, `excludingApplications`, or `initWithDesktopIndependentWindow:`, `SLCaptureEngine` invokes `sl_vk_comp_composite_filtered(...)` using the exact same Vulkan pipeline (`SLVulkanCompositor.c:1271-1695`) with a per-stream `window_predicate(win_id, owner_pid, layer)` and `include_cursor` / `include_shadows` flags.
   - Single-window capture renders into a tight offscreen `VkImage` sized to the window's bounds (with or without drop shadow per `ignoresShadowsSingleWindow`) so obscured portions of the window are still captured cleanly — matching macOS `ScreenCaptureKit` behavior.
3. **Crop, Scale & Pixel Format Conversion (`BGRA` / `NV12 '420v'/'420f'` / `10-bit 'l10r'`):**
   - **Crop & Scale:** Performed on-GPU via `vkCmdBlitImage` (`VK_FILTER_LINEAR`) from `sourceRect` into `destinationRect` with letterbox/pillarbox clear (`backgroundColor`) when `preservesAspectRatio == YES`.
   - **BGRA8 (`'BGRA'`):** Written directly to the single-plane `IOSurface` (`kIOSurfacePixelFormat = 'BGRA'`).
   - **NV12 (`'420v'` video-range BT.709 / `'420f'` full-range):** A compact 60-line GLSL/SPIR-V Vulkan compute shader (`sl_bgra_to_nv12.comp`, compiled at build time into a static `uint32_t[]` header) reads the cropped/scaled BGRA `VkImage` and writes 2-plane Y (`W×H`, `R8`) and interleaved UV (`W/2×H/2`, `R8G8`) directly into the 2-plane `IOSurface` backing memory. On Lavapipe/SwiftShader software Vulkan (`amd64` TCG), a SIMD/scalar NEON/SSE2 fallback path in `SLCaptureEngine` runs only when `vk_is_software == true` to avoid compute shader dispatch overhead.
   - **10-bit RGB (`'l10r'` / `kCVPixelFormatType_ARGB2101010LEPacked`):** Written via `VK_FORMAT_A2R10G10B10_UNORM_PACK32` blit/compute into a single-plane 32-bpp `IOSurface`.

#### B. Damage-Driven Emission & Zero-Idle-CPU Guarantee
- Each active capture stream holds a `dirty_rect_accumulator` (`CA_MAX_DIRTY_RECTS = 8` + overflow-to-full-bounds) fed directly from `ca_damage_mark_rect(...)` (`CARenderServerCore.c:168-290`) filtered by the stream's `sourceRect` and `window_predicate`.
- **Idle Desktop (~0% CPU/GPU):** Because `ca_render_server_run_compositor_loop` (`CARenderServerCore.c:1255-1294`) sleeps on `kqueue` when no damage occurs, capture streams **never poll or spin**. When no damage intersects a stream for `minimumFrameInterval`, zero Vulkan passes execute and zero frames are emitted (optional keepalive `SCFrameStatusIdle` frame emitted only on explicit state transitions or stream start, never on a busy timer).
- **Rate Pacing & Backpressure (`queueDepth`):**
  - Each stream allocates `N = clamp(queueDepth, 2, 8)` `IOSurface`s in a server-owned ring.
  - A frame is emitted only if `now_ns - stream->last_emit_ns >= stream->min_frame_interval_ns` AND at least one ring slot is in state `SLOT_FREE`.
  - If the client is slow and all `N` slots are `SLOT_IN_FLIGHT`, `SkyLightServer` drops the frame (coalescing its dirty rects into the next emitted frame) instead of stalling the desktop compositor. The client releases a slot via `CA_MSG_CAPTURE_ACK_SLOT` when the `CVPixelBuffer` refcount drops to zero (via `CVPixelBufferReleaseBytesCallback` / `IOSurface` release hook).

#### C. Zero-Copy Handoff to `VideoToolbox` & `AVAssetWriter`
```
SkyLightServer (writes IOSurface ring slot k)
   | Mach IPC: { surface_id, slot_idx, pts_ns, status, dirty_rects[], content_rect, scale }
   v
ScreenCaptureKit.framework (client process)
   | IOSurfaceLookup(surface_id)  [cached by slot_idx — 0 syscalls after warmup]
   | CVPixelBufferCreateWithIOSurface(NULL, surface, attrs, &pixelBuffer)
   | CMSampleBufferCreateForImageBuffer(..., pixelBuffer, &timingInfo, &sbuf)
   | Attach SCStreamFrameInfo* dict -> delegate stream:didOutputSampleBuffer:ofType:
   v
[1] VTCompressionSessionEncodeFrame(session, pixelBuffer, pts, dur, ...) -> OpenH264 NALUs
[2] AVAssetWriterInputPixelBufferAdaptor appendPixelBuffer:withPresentationTime: -> FFmpeg MP4/MOV
[3] FreeRDP / neatvnc / libdatachannel -> direct IOSurface base-address / NV12 plane read
```
Zero pixel copies occur between `SkyLightServer`, `ScreenCaptureKit`, `VideoToolbox`, and `AVAssetWriter`.

### 2.4 `CGVirtualDisplay` (Headless & Multi-Monitor Virtual Displays)

Apple's private CoreGraphics Objective-C SPI (`CGVirtualDisplay*`, introduced in macOS 11 and relied upon by DeskPad, BetterDisplay, Chromium headless tests, and remote-desktop virtual monitors) must be implemented in `Frameworks/CoreGraphics/CGVirtualDisplay.m` backed by `SkyLightServer`:

- **Objective-C ABI Surface:**
  - `CGVirtualDisplayDescriptor`: `name` (`NSString *`), `queue` (`dispatch_queue_t`), `maxPixelsWide` / `maxPixelsHigh` (`uint32_t`), `vendorID` / `productID` / `serialNum` (`uint32_t`), `sizeInMillimeters` (`CGSize`), `redPrimary` / `greenPrimary` / `bluePrimary` / `whitePoint` (`CGPoint`), `terminationHandler` (`void (^)(id, CGVirtualDisplay *)`).
  - `CGVirtualDisplayMode`: `-initWithWidth:(uint32_t)w height:(uint32_t)h refreshRate:(double)hz`, readonly `width`, `height`, `refreshRate`.
  - `CGVirtualDisplaySettings`: `hiDPI` (`uint32_t`), `modes` (`NSArray<CGVirtualDisplayMode *> *`), `rotation` (`uint32_t`).
  - `CGVirtualDisplay`: `-initWithDescriptor:`, `-applySettings:` (`BOOL`), readonly `displayID` (`CGDirectDisplayID`), `vendorID`, `productID`, `serialNum`, `name`, `queue`, `hiDPI`, `modes`.
- **`SkyLightServer` Virtual Scanout Table (coordinates with `P8-UX-2`):**
  - Refactor `CARenderServerCore.c:105` from single `static struct ca_display_state g_disp` to `static struct ca_display_state g_displays[CA_MAX_DISPLAYS]` (`CA_MAX_DISPLAYS = 8`: slots `0..3` physical scanouts from `P8-UX-2` `IOVirtIOGPU`, slots `4..7` dynamic virtual scanouts).
  - Virtual display IDs are assigned from a dedicated range (`0x10000001..0x10000004`) so `CGGetOnlineDisplayList`, `CGDisplayBounds`, `NSScreen.screens`, and `SCShareableContent.displays` expose them identically to physical monitors.
  - A virtual display has `has_hw_fb = false` (no `/dev/fb` write) and composites into its own `IOSurfaceRef comp_surface` driven by a `kqueue` timer at `mode.refreshRate` **only when damaged AND at least one capture subscriber is attached** (otherwise 0% GPU).
  - **Crash-Safe Teardown:** `CA_MSG_VIRTUAL_DISPLAY_CREATE` passes a client send-right (`client_port`). `SkyLightServer` registers `MACH_NOTIFY_DEAD_NAME` on `client_port`. If the owning process crashes or exits without releasing `CGVirtualDisplay`, `SkyLightServer` immediately destroys the virtual display, migrates windows back to display `0`, and broadcasts `kCGDisplayRemoveFlag` reconfiguration notifications — guaranteeing zero phantom displays.

### 2.5 System & Per-Process Audio Capture (`AudioHardwareCreateProcessTap` / `CATapDescription`)

macOS 14.2+ replaced fragile kernel loopback kexts with CoreAudio Process Taps. Because `Services/coreaudiod/coreaudiod_mixer.h:26` **already stores `pid_t owner_pid` on every `ca_client_slot_t`**, EdenOS can implement full Apple ABI fidelity cleanly inside `coreaudiod`:

#### A. CoreAudio.framework Public API Surface
- `CATapDescription` (ObjC class in `Frameworks/CoreAudio/CATapDescription.m`):
  - `-initStereoMixdownOfProcesses:(NSArray<NSNumber *> *)objectIDs`
  - `-initStereoGlobalTapButExcludeProcesses:(NSArray<NSNumber *> *)objectIDs`
  - `-initMonoMixdownOfProcesses:(NSArray<NSNumber *> *)objectIDs`
  - `-initMonoGlobalTapButExcludeProcesses:(NSArray<NSNumber *> *)objectIDs`
  - `-initWithProcesses:(NSArray<NSNumber *> *)objectIDs andDeviceUID:(NSString *)uid withStream:(NSInteger)stream`
  - Properties: `UUID` (`NSUUID *`), `name` (`NSString *`), `muteBehavior` (`CATapUnmuted = 0`, `CATapMutedWhenTapped = 1`, `CATapMuted = 2`), `privateTap` (`BOOL`), `exclusive` (`BOOL`), `mixdown` (`BOOL`), `mono` (`BOOL`), `processes` (`NSArray<NSNumber *> *`).
- C Functions & Properties (`Frameworks/CoreAudio/CoreAudio.h` & `AudioHardware.c`):
  - `OSStatus AudioHardwareCreateProcessTap(CATapDescription *inDescription, AudioObjectID *outTapID);`
  - `OSStatus AudioHardwareDestroyProcessTap(AudioObjectID inTapID);`
  - Process object queries: `kAudioHardwarePropertyProcessObjectList`, `kAudioHardwarePropertyTranslatePIDToProcessObject`, `kAudioProcessPropertyPID`, `kAudioProcessPropertyBundleID`, `kAudioProcessPropertyIsRunningOutput`.
  - Tap object queries: `kAudioTapPropertyDescription`, `kAudioTapPropertyUID`, `kAudioTapPropertyFormat` (returns `AudioStreamBasicDescription`: 48 kHz, float32, interleaved stereo or mono).
  - Aggregate device keys: `kAudioAggregateDeviceIsPrivateKey`, `kAudioAggregateDeviceTapListKey`, `kAudioAggregateDeviceTapAutoStartKey`, `kAudioAggregateDeviceMainSubDeviceKey`, `kAudioSubTapUIDKey`, `kAudioSubTapDriftCompensationKey`.

#### B. `Services/coreaudiod/` RT Mixer Tap Engine
- Add `ca_tap_slot_t taps[CA_MAX_TAPS]` (`CA_MAX_TAPS = 16`) to `ca_mixer_state_t` (`coreaudiod_mixer.h`). Each tap slot holds:
  - `uint32_t tap_id`, `char uid[64]`, `bool exclusive` (global-minus-exclude vs include-only), `bool mono`, `uint8_t mute_behavior`, `pid_t filter_pids[32]`, `uint32_t filter_count`, `pid_t owner_pid` (with `MACH_NOTIFY_DEAD_NAME` auto-cleanup).
  - A lock-free SPSC SHM ring (`ca_tap_shm_t`, `65536` frames × 2ch × `float32` = 512 KiB) mapped into the tapping client process, with atomic `write_idx`, `read_idx`, and `host_time_ns` timestamp per quantum.
- **Zero-Allocation RT Mix Pass (`coreaudiod_mixer.c:423-514`):**
  - During each RT quantum (e.g. 256 frames @ 48 kHz = 5.33 ms), for each active client slot `c` with `c->owner_pid`:
    1. Resample `c`'s output ring into `client_tmp_buf` (using existing `c->resampler`).
    2. For each active tap `t`: if `tap_matches_pid(t, c->owner_pid)`, accumulate `client_tmp_buf` into `t->scratch_buf` (downmixing `(L+R)*0.5f` if `t->mono`).
    3. If `c` matched any tap with `CATapMuted` (or `CATapMutedWhenTapped` with an active reader), skip adding `client_tmp_buf` to the hardware `mix_buf`; otherwise add to `mix_buf`.
  - After iterating clients, write each active `t->scratch_buf` into `t->shm_ring` with `mach_absolute_time()` anchored to `CA_OP_GET_CLOCK_INFO` (`coreaudiod_proto.h:59`).
- **A/V Synchronization (`< 10 ms` Drift Guarantee):**
  - `SCStream` creates a single `CMClockRef` (`CMAudioClockCreate` / `CMClockGetHostTimeClock()`) exposed via `stream.synchronizationClock`.
  - Both video `CMSampleBuffer`s (timestamped by `SkyLightServer` at VBlank/composite completion using `mach_absolute_time()`) and audio `CMSampleBuffer`s (timestamped by `coreaudiod` at quantum emission using the exact same `mach_absolute_time()` domain, plus optional `speexdsp` drift compensation when `kAudioSubTapDriftCompensationKey` is set) share one monotonic clock. Maximum A/V skew is bounded by one audio quantum (5.33 ms) — well under the `< 10 ms` gate.
- **Strict Teardown Order:** `AudioDeviceStop` -> `AudioDeviceDestroyIOProcID` -> `AudioHardwareDestroyAggregateDevice` -> `AudioHardwareDestroyProcessTap` (and `coreaudiod` automatically cleans up leaked taps on `MACH_NOTIFY_DEAD_NAME`).

### 2.6 FREEDOM Policy & Harmony Privacy Indicator

Under EdenOS's **FREEDOM policy**, the computer belongs to its owner:
1. **Zero TCC Lockouts & Zero App Restarts:**
   - `CGPreflightScreenCaptureAccess()` returns `true` unconditionally.
   - `CGRequestScreenCaptureAccess()` returns `true` immediately without presenting a blocking modal dialog or forcing the calling app to quit and relaunch.
   - `AVCaptureDevice authorizationStatusForMediaType:` continues returning `AVAuthorizationStatusAuthorized` (`AVAssetPlayer.m:416-482`).
2. **Non-Blocking Harmony Recording/Sharing Pill (`SystemUIServer`):**
   - Transparency replaces friction: whenever any process opens an active `SkyLightServer` capture stream (`CA_MSG_CAPTURE_START`) or `coreaudiod` process tap (`CA_OP_CREATE_PROCESS_TAP`), the daemon sends a fire-and-forget Mach IPC notification `SUI_MSG_CAPTURE_STATE = 62011` (`CoreServices/SystemUIServer/StatusBarIPC.h`) containing `{ uint32_t session_id; uint8_t kind (VIDEO=1, AUDIO=2, REMOTE=3); pid_t client_pid; char app_name[64]; uint8_t active; }`.
   - `SystemUIServer.m` (`lines 1604-1690`) renders a crisp, pill-shaped Harmony indicator in the right status bar (using AppKit `NSAppearance` semantic tokens — soft crimson/amber translucent capsule with vector SF-style record/cast symbol, crisp Retina typography, Light & Dark contrast-verified; never an opaque flat rectangle).
   - Clicking the pill opens `SUI_POPOVER_CAPTURE = 5` (Harmony translucent popover material) listing every active capture/sharing session (`app_name`, type badge, elapsed duration) with a one-click **Stop** button (`SUI_ACT_STOP_CAPTURE = 12`).
   - Clicking **Stop** sends `CA_MSG_CAPTURE_FORCE_STOP` to `SkyLightServer` (and/or `CA_OP_DESTROY_PROCESS_TAP` to `coreaudiod`), immediately terminating the stream and delivering `SCStreamDelegate stream:didStopWithError:` (`SCStreamErrorUserStopped = -3817`) to the capturing app so it updates its UI gracefully.

---

## 3. Upstream-First Remote Desktop & Screen Sharing Evaluation (Zero GPL/AGPL)

Every upstream candidate below was audited for **exact license**, **latest stable release**, **`arm64`+`amd64` cross-build feasibility on EdenOS**, and **dependency overlap with existing EdenOS libraries**. Any GPL or AGPL library is strictly rejected.

### 3.1 Comparison Matrix

| Protocol / Role | Upstream Project & Repo | Latest Stable Version | Exact License | `arm64`+`amd64` Cross-Build | Dependencies Already in EdenOS | New Dependencies Needed | Decision |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **RDP (Server + Client)** | **FreeRDP** (`FreeRDP/FreeRDP`) | `3.35.0` (Dec 2026) | **Apache-2.0** | High (CMake, native macOS/Darwin support, `arm64` NEON + `amd64` SSE2/AVX2) | `OpenSSL 3.5`, `zlib`, `OpenH264 2.5.0`, `FFmpeg n7.1.2`, `ICU` | `cJSON` (`MIT`, 1 C file) — optional `uriparser` disabled | **ADOPT** (Primary RDP Server & Client) |
| **RFB / VNC (Server)** | **neatvnc** (`any1/neatvnc`) + **aml** (`any1/aml`) | `neatvnc v1.0.4` (Nov 2026) / `aml v1.0.0` | **ISC** (both) | High (Meson, pure C11; build with `-Dgbm=disabled -Dtls=disabled` + OpenSSL 3.5 TLS wrapper) | `BSD/lib/libpixman`, `Libraries/zlib`, `BSD/lib/libjpeg` (`libjpeg-turbo`), `FFmpeg n7.1.2`, `OpenSSL 3.5` | `aml` (`ISC`, tiny event loop lib, ~2k LOC) | **ADOPT** (Primary VNC/RFB Server for macOS `vnc://` interop) |
| **RFB / VNC (Client)** | Clean-room **EdenRFBClient** (RFB 3.8 + Tight/ZRLE/Raw + VeNCrypt TLS) | In-tree | **MPL-2.0 / BSD-2-Clause** | Trivial (C11, zero external build system) | `Libraries/zlib`, `BSD/lib/libjpeg`, `OpenSSL 3.5` | None | **ADOPT** (Lightweight `vnc://` client; zero GPL alternatives exist in C) |
| **RFB / VNC (Server)** | **wayvnc** (`any1/wayvnc`) | `v0.9.1` | ISC | Low (hard-coupled to Linux `wlroots`/Wayland/`libdrm`/`libxkbcommon`) | — | Wayland stack (not on EdenOS) | **REJECT** (Use `neatvnc` directly with `SkyLightServer`) |
| **RFB / VNC (Server + Client)** | **libvncserver / libvncclient** (`LibVNC/libvncserver`) | `0.9.15` | **GPL-2.0+** | — | — | — | **REJECT (GPL-2.0+)** |
| **RFB / VNC (Server + Client)** | **TigerVNC** (`1.16.2`), **TightVNC** (`2.8.90`), **x11vnc** (`0.9.17`), **Remmina** (`1.4.43`) | Various | **GPL-2.0 / GPL-2.0+** | — | — | — | **REJECT (GPL-2.0)** |
| **WebRTC / Low-Latency LAN** | **libdatachannel** (`paullouisageneau/libdatachannel`) + **libjuice** | `v0.25.0` (2026) | **MPL-2.0** | High (CMake, native Darwin `arm64`+`amd64` support) | `OpenSSL 3.5`, `OpenH264 2.5.0`, `libopus 1.5.2` | `libjuice` (`MPL-2.0`), `usrsctp` (`BSD-3-Clause`), `libsrtp` (`BSD-3-Clause`), `plog` (`MIT`) | **ADOPT (Optional Phase 2 / `P8-CAP-4` LAN Streaming)** |
| **WebRTC** | **Pion** (`pion/webrtc`) | `v4.x` | MIT | Low (requires Go toolchain in base OS) | — | Go runtime | **REJECT** (Prefer C/C++ `libdatachannel`) |
| **Game / Low-Latency Streaming** | **Sunshine** (`LizardByte/Sunshine`) & **moonlight-common-c** | Various | **GPL-3.0-only** | — | — | — | **REJECT (GPL-3.0)** |

### 3.2 License & Dependency Audit Notes

1. **Zero GPL/AGPL Enforcement:** All mainstream C VNC libraries (`libvncserver`, `TigerVNC`, `TightVNC`, `x11vnc`) and the `Sunshine`/`Moonlight` game-streaming stack are GPL-2.0 or GPL-3.0 and are strictly excluded.
2. **Why `neatvnc` + `aml` (`ISC`) Works Cleanly on EdenOS:**
   - `neatvnc` is a modular RFB 3.8 server library supporting Raw, CopyRect, Tight (via `libjpeg-turbo`), ZRLE (via `zlib`), OpenH264, multi-display, and WebSockets.
   - Its only Linux-specific optional features are GBM/DMA-BUF (`-Dgbm=disabled`) and GnuTLS (`-Dtls=disabled`, avoiding LGPL GnuTLS). On EdenOS, TLS/VeNCrypt is terminated cleanly by a 150-line `OpenSSL 3.5` `BIO` socket adapter (`SSL_accept` -> `neatvnc` fd pair) reusing the already-staged `OpenSSL 3.5`.
   - Every core dependency (`pixman`, `zlib`, `libjpeg-turbo`, `OpenSSL 3.5`) is **already present** in EdenOS.
3. **Why `FreeRDP 3.35.0` (`Apache-2.0`) Is the Gold Standard for RDP:**
   - `FreeRDP 3.35.0` (Dec 2026) provides both `libfreerdp3` (client) and `freerdp-shadow` (server, with multi-monitor topology and configurable framerate limiting).
   - Its `MS-RDPEGFX` H.264/AVC420/AVC444 pipeline plugs directly into EdenOS's staged `OpenH264 2.5.0` / `FFmpeg n7.1.2`, and `RDPSND` plugs directly into `coreaudiod` Process Taps.
   - Custom `SkyLightServer` shadow subsystem (`shadow_subsystem_eden.c`) receives zero-copy `IOSurface` frames + dirty rects from `SCStream`, and injects remote keyboard/mouse events via `CGEventPost` -> `SkyLightServer` HID pipeline.

### 3.3 EdenOS Remote Desktop Server & Client Architecture

- **Server Daemon (`Services/ScreenSharingServer/`):**
  - Runs as a launchd on-demand service (`com.edenos.screensharingd`), disabled by default unless enabled in System Settings -> Sharing (or launched on-demand for headless sessions).
  - Supports **RDP (port 3389, `FreeRDP 3.35.0` `freerdp-shadow`)**, **RFB/VNC (port 5900, `neatvnc v1.0.4` + `OpenSSL 3.5` VeNCrypt TLS, macOS Screen Sharing `vnc://` compatible)**, and optional **WebRTC LAN (signaling + `libdatachannel v0.25.0` SRTP H.264/Opus)**.
  - Consumes `SCStream` (video + `AudioHardwareCreateProcessTap` system audio) and can spawn a headless `CGVirtualDisplay` when no physical monitor is attached or when a remote user requests an independent virtual session.
  - Registers with `SystemUIServer` (`SUI_MSG_CAPTURE_STATE`, `kind = REMOTE`) so the owner always sees an active Harmony sharing pill with one-click Disconnect/Stop.
- **Client App (`Applications/ScreenSharing.app`):**
  - Native AppKit + Harmony UI supporting `rdp://` (via `libfreerdp3`) and `vnc://` (via `EdenRFBClient`), rendering decoded `CVPixelBuffer`/`IOSurface` frames directly into a `CALayer` (`contents = (__bridge id)ioSurface`) with zero CPU blit, full Retina scaling, clipboard sync, and Light/Dark `NSAppearance` chrome.

---

## 4. Concrete Work-Package Breakdown & Dual-Arch Verification Gates

The work is decomposed into **4 cleanly scoped, file-disjoint build work packages (`P8-CAP-1`..`P8-CAP-4`)** that align with existing Phase 8 stages (`P8-GPU-4`, `P8-MEDIA-2`, `P8-MEDIA-3`, `P8-MEDIA-4`, `P8-UX-2`, `P8-APP-3`, `P8-APPS-7`).

### Dependency Graph

```
P8-GPU-4 (Vulkan Compositor) + P8-UX-2 (Multi-Display) + P8-APP-3 (Window PID/Title)
         \                          |                           /
          +-------------------------+--------------------------+
                                    v
         P8-CAP-1 (SkyLightServer Capture + CGVirtualDisplay + CGDisplayStream + CGWindowListCreateImage)
                                    |
         +--------------------------+--------------------------+
         v                                                     v
P8-MEDIA-2 (coreaudiod) -> P8-CAP-2 (Process Taps)            |
         |                                                     |
         +--------------------------+--------------------------+
                                    v
         P8-MEDIA-4 (VideoToolbox) -> P8-CAP-3 (ScreenCaptureKit + AVAssetWriter + SystemUIServer Pill)
                                    |
         +--------------------------+--------------------------+
         v                                                     v
   P8-APPS-7 (Screenshot.app MP4)                     P8-CAP-4 (FreeRDP 3.35 + neatvnc + ScreenSharing)
```

### Work Package Table

| WP ID | Title & Scope | Hard Dependencies | Disjoint Owned Paths |
| :--- | :--- | :--- | :--- |
| **`P8-CAP-1`** | **SkyLightServer Capture Engine, `CGVirtualDisplay` & CoreGraphics Legacy Capture** — Unified `SLCaptureEngine` (Vulkan crop/scale/NV12 compute + `IOSurface` ring + dirty-rect throttling + `MACH_NOTIFY_DEAD_NAME`), virtual scanout slots in `CARenderServerCore`, `CGVirtualDisplay*` SPI, real `CGDisplayStream*`, `CGWindowListCreateImage*`, `CGDisplayCreateImage*` (fixing `grabscr`), and `CGPreflightScreenCaptureAccess`/`CGRequestScreenCaptureAccess` (FREEDOM `true`). | `P8-GPU-4`, `P8-UX-2`, `P8-APP-3` | `CoreServices/SkyLightServer/SLCaptureEngine.{h,c}`, `CoreServices/SkyLightServer/sl_bgra_to_nv12.comp`, `CoreServices/SkyLightServer/CARenderProto.h` (opcodes `50140-50159`), `CoreServices/SkyLightServer/SLVulkanCompositor.{h,c}` (capture pass), `CoreServices/SkyLightServer/CARenderServerCore.c` (virtual slots + capture hooks), `Frameworks/CoreGraphics/CGVirtualDisplay.{h,m}`, `Frameworks/CoreGraphics/CGDisplayStream.m`, `Frameworks/CoreGraphics/CGWindowImage.m`, `Frameworks/CoreGraphics/CGDirectDisplay.{h,m}`, `Frameworks/CoreGraphics/CGWindow.h` |
| **`P8-CAP-2`** | **`coreaudiod` Process Taps (`AudioHardwareCreateProcessTap` / `CATapDescription`)** — Per-PID include/exclude/global tap routing in `coreaudiod_mixer.c` using `owner_pid`, `CATapMuteBehavior`, lock-free SPSC SHM ring per tap, `MACH_NOTIFY_DEAD_NAME` cleanup, `CATapDescription` ObjC class, Process/Tap CoreAudio object properties, and private aggregate device tap binding. | `P8-MEDIA-2` | `Services/coreaudiod/coreaudiod_tap.{h,c}`, `Services/coreaudiod/coreaudiod_proto.h` (opcodes `13-17`), `Services/coreaudiod/coreaudiod_mixer.{h,c}`, `Frameworks/CoreAudio/CATapDescription.{h,m}`, `Frameworks/CoreAudio/AudioProcessTap.c`, `Frameworks/CoreAudio/CoreAudio.h`, `Frameworks/CoreAudio/AudioHardware.c` |
| **`P8-CAP-3`** | **`ScreenCaptureKit.framework`, `AVAssetWriter` & Harmony `SystemUIServer` Capture Pill** — Full macOS 12.3/14/15 `ScreenCaptureKit` ABI (`SCShareableContent`, `SCStream`, `SCScreenshotManager`, `SCRecordingOutput`, `SCStreamFrameInfo*`), `CMAudioClock`/`CMTimebase` A/V sync (`< 10 ms`), `AVAssetWriter` MP4/MOV muxing over `FFmpeg` + `VTCompressionSession` (`OpenH264`), and `SystemUIServer` non-blocking Harmony capture pill + popover + one-click Stop (`SUI_MSG_CAPTURE_STATE = 62011`). | `P8-CAP-1`, `P8-CAP-2`, `P8-MEDIA-3`, `P8-MEDIA-4` | `Frameworks/ScreenCaptureKit/**`, `Frameworks/AVFoundation/AVAssetWriter.{h,m}`, `Frameworks/AVFoundation/AVCaptureScreenInput.{h,m}`, `CoreServices/SystemUIServer/StatusBarIPC.h` (opcode `62011`), `CoreServices/SystemUIServer/SystemUIServer.m` (capture pill & popover) |
| **`P8-CAP-4`** | **Upstream Remote Desktop & Screen Sharing (`FreeRDP 3.35.0` + `neatvnc 1.0.4` + Optional `libdatachannel 0.25.0`)** — Cross-build scripts for `FreeRDP 3.35.0` (`Apache-2.0`), `aml 1.0.0` + `neatvnc 1.0.4` (`ISC`), and optional `libdatachannel 0.25.0` (`MPL-2.0`); `Services/ScreenSharingServer/` (`SkyLightServer`/`SCStream` + `CGVirtualDisplay` + `coreaudiod` tap + `CGEventPost` HID injection); `Applications/ScreenSharing.app` (`rdp://` + `vnc://` Harmony client). | `P8-CAP-3`, `P8-MEDIA-3`, `P8-MEDIA-4` | `tools/build-remote-desktop-upstream.sh`, `Services/ScreenSharingServer/**`, `Applications/ScreenSharing/**` |

### Strict Dual-Arch Verification Gates (`arm64` HVF + `amd64` TCG)

Every WP must pass **all** gates on both `arm64` and `amd64` QEMU boots before promotion:

1. **`P8-CAP-1` Gates:**
   - **Stock-SDK `CGDisplayStream` + `CGWindowListCreateImage` + `grabscr` test:** Capture full display (`BGRA` and `NV12 '420v'`) and a single occluded window; verify non-black pixel checksums, valid `IOSurface` plane strides, and `grabscr /tmp/out.png` produces a valid PNG matching the desktop.
   - **Idle-CPU Gate:** With a 60 Hz `CGDisplayStream` active on an idle desktop for 10 seconds, verify `0` redundant frames emitted after initial frame and `SkyLightServer` CPU usage `< 2%` (`arm64` HVF) / `< 5%` (`amd64` TCG).
   - **`CGVirtualDisplay` Lifecycle Gate:** Instantiate a `1920x1080@60` HiDPI virtual display, verify `CGGetOnlineDisplayList` count increments by 1, render a window onto it and capture it, then `kill -9` the owning process and verify `SkyLightServer` removes the virtual display within `500 ms` with zero leak.
   - **FREEDOM Gate:** Assert `CGPreflightScreenCaptureAccess() == true` and `CGRequestScreenCaptureAccess() == true` in `< 1 ms` with zero modal dialogs.

2. **`P8-CAP-2` Gates:**
   - **Per-PID & Exclusion Tap Gate:** Spawn two test audio clients (`PID A` playing 440 Hz sine, `PID B` playing 880 Hz sine). Verify: (a) include-only tap of `PID A` captures 440 Hz with `> 40 dB` rejection of 880 Hz; (b) global-exclude tap of `PID A` captures 880 Hz with `> 40 dB` rejection of 440 Hz; (c) `CATapMuted` silences `PID A` on hardware output while still delivering 440 Hz to the tap ring.
   - **Crash Cleanup Gate:** `kill -9` the tapping process and verify `coreaudiod` frees the `ca_tap_slot_t` and restores unmuted playback within `200 ms`.

3. **`P8-CAP-3` Gates:**
   - **Stock-SDK `ScreenCaptureKit` ABI Gate:** Compile and run a stock macOS SDK Objective-C test binary exercising `SCShareableContent`, `SCContentFilter` (display, excluded window, single window), `SCStream` (video `'420v'` + audio 48 kHz float32), `SCStreamFrameInfo*` attachments, and `SCScreenshotManager`.
   - **A/V Sync & MP4 Recording Gate:** Record a 5-second `1280x720@30` H.264 + Opus/AAC MP4 via `SCRecordingOutput` / `AVAssetWriter` (and `Screenshot.app` `P8-APPS-7`) with a visual flash + 1 kHz beep pulse; verify `ffprobe` reports valid H.264 + audio streams and measured A/V offset `< 10 ms` with `< 2%` dropped frames.
   - **Harmony Visual & One-Click Stop Gate:** Boot QEMU, start a capture session, capture **2x Retina Light + Dark QMP PNG screenshots** of `SystemUIServer`, visually inspect the capture pill and popover for crisp Harmony materials/typography/contrast, click **Stop**, and assert `SCStreamDelegate stream:didStopWithError:` fires with `SCStreamErrorUserStopped` (`-3817`).

4. **`P8-CAP-4` Gates:**
   - **License Audit Gate:** Automated build check verifying zero GPL/AGPL libraries linked (`otool -L` / `ldd` audit + `CONFIG_GPL=0` on FFmpeg).
   - **RDP Loopback Round-Trip Gate:** Start `ScreenSharingServer` (RDP on `127.0.0.1:3389` backed by a `CGVirtualDisplay`), connect via `libfreerdp3` client (`H.264 GFX` + `RDPSND`), send synthetic mouse/key input, verify frame receipt (`> 25 fps` on `arm64` HVF), pixel match, and audio delivery.
   - **VNC (`vnc://`) Loopback Round-Trip Gate:** Start `neatvnc` + `OpenSSL 3.5` VeNCrypt TLS on `127.0.0.1:5900`, connect via `EdenRFBClient`, verify RFB 3.8 Tight/ZRLE frame receipt and key/pointer injection.
   - **Harmony Client UI Gate:** Capture 2x Retina Light + Dark QMP screenshots of `Applications/ScreenSharing.app` connected to a loopback session and verify zero visual defects.
