<!-- SPDX-License-Identifier: MPL-2.0 -->
# macOS-Grade CoreAudio (`coreaudiod` / Audio HAL / AudioUnit) & `AVFoundation` / `CoreMedia` / `VideoToolbox` Low-Latency Media Architecture for EdenOS (`arm64` + `amd64`)

**Status:** Engineering Architecture Specification (Research Track #4 / Slot #6 — Read-Only Audit & Design Memo)
**Target Architectures:** `arm64` (Apple Silicon HVF / QEMU `virt` + bare metal) and `amd64` (QEMU `q35` + bare metal)
**Integration Baseline:** Aligns directly with `Docs/research/gpu-compositor-and-metal-architecture.md` (`WP1..WP4` / `P8-GPU-1..4`: `IOSurfaceRoot` blob handles, Mesa Venus/Lavapipe Vulkan 1.3, `Metal.framework`, `SkyLightServer` Vulkan compositor).

---

## Executive Summary

EdenOS's current audio and media stack (`IOAudioFamily`, `EdenIntelHDA`, `CoreAudio`, `AudioToolbox`, `CoreMedia`, `AVFoundation`, `CoreVideo`) passes basic Layer 4/6 bring-up probes, but cannot support real, unmodified macOS apps (browsers, media players, DAWs, video conferencing, games). Every layer currently has structural single-client, non-real-time, or stubbed-output defects:

1. **Single-client kernel lockout & zero hardware clock discipline:** `IOAudioFamily` (`IOAudioFamily.cpp:29, 173-196`) hardcodes a single global `gPrimaryEngine` at `/dev/edenaudio0`, lacks `mmap`/`kqueue` period wakeups, and omits `mach_absolute_time()` hardware timestamps from `eden_audio_status_t`. `CoreAudio` (`HALEngine.c:83-102`) opens `/dev/edenaudio0` directly from every client process, causing concurrent apps to corrupt the DMA ring. `EdenIntelHDA` spins up to 30 ms with interrupts disabled (`EdenIntelHDA.cpp:506-539, 695-720`) and overwrites unplayed DMA frames without LPIB backpressure (`lines 756-778`).
2. **Non-real-time allocations & locks on RT audio threads:** `HALEngine.c` takes `pthread_mutex_lock` twice per quantum and performs blocking `write()`/`fwrite()` syscalls inside `io_thread_main` (`lines 217-300`); `AudioUnit.c` calls `realloc()` inside the RT callback (`lines 145-152, 232, 513`); `AudioQueue.c` takes `pthread_mutex_lock` on the CoreAudio IOProc (`lines 90-162`); `AudioConverter.c` uses a hand-rolled 8-tap Lanczos sinc with `realloc`/`memmove` (`lines 20, 150-159, 637-678`).
3. **Silent `AVFoundation` stubs & missing `VideoToolbox`:** `AVAudioPlayer`'s render callback literally zeroes the output buffer (`AVAudio.m:393-409`) while faking `currentTime` with wall-clock time; `AVAudioEngine` never connects its mixer/player/output units (`AVAudio.m:680-724`); `AVURLAsset` is audio-only (`AVAssetPlayer.m:149-184`); `AVPlayer` performs zero audio or video decoding (`AVAssetPlayer.m:285-397`); `Frameworks/VideoToolbox/` does not exist; `CMSync.c` lacks `CMTimebase` and `CMAudioClock`; `CVPixelBufferCreateWithIOSurface` rejects planar NV12 (`420v`) surfaces (`CVPixelBuffer.m:218`) and `CVPixelBufferPool` is missing.
4. **LGPL-2.1+ static-linking hygiene defect:** `tools/build-math-media-upstream.sh:352-353` and `Frameworks/AudioToolbox/Makefile:25-33` statically link LGPL-2.1+ FFmpeg archives (`~16.8 MB` per arch) into MPL-2.0 `AudioToolbox.framework`. Expanding to `VideoToolbox` and `AVFoundation` would duplicate FFmpeg 3x and violate LGPL §6 dynamic-relinking cleanliness.

**Recommended Architecture (Upstream-First, Zero GPL):**
- **Kernel Drivers (`P8-MEDIA-1`):** Multi-instance `IOAudioFamily` (`/dev/edenaudioN`) with `mmap`able lock-free DMA/ring pages, IRQ-anchored `mach_absolute_time()` timestamps, and `kqueue`/Mach port period notifications; new `IOVirtIOSound` (`virtio-snd`, VirtIO 1.2 §5.14) over `IOVirtIOFamily` for low-latency QEMU `arm64`/`amd64` playback & capture alongside a fixed, bare-metal-capable `EdenIntelHDA`.
- **Multi-Client Audio Daemon (`P8-MEDIA-2`):** A lean, macOS-ABI-exact `coreaudiod` daemon over XNU Mach IPC (`THREAD_TIME_CONSTRAINT_POLICY` verified present in `Kernel/xnu/osfmk/kern/thread_policy.c:358-388`) with lock-free SPSC shared-memory client rings, hardware PLL clock-domain drift tracking, `AudioServerPlugIn` C-COM host, and **permissive BSD resampling (`speexdsp` BSD-3-Clause for RT/low-latency + `libsamplerate` BSD-2-Clause for high-precision offline/converter modes)**.
- **Real-Time Audio Graph & Shared Media Runtime (`P8-MEDIA-3`):** Convert `FFmpeg n7.1.2` (`--disable-gpl --disable-nonfree`) to **shared `.dylib`s** (`/usr/lib/lib{avutil,swresample,swscale,avcodec,avformat}.dylib`) + add `dav1d` (BSD-2-Clause), `OpenH264` (BSD-2-Clause), `libopus` (BSD-3-Clause), `libFLAC` (BSD-3-Clause), `libogg`/`libvorbis` (BSD-3-Clause). Implement lock-free `AudioUnit`/`AUGraph`/`AudioQueue`, streaming `FFmpegBridge`, `CMTimebase`/`CMAudioClock`, and real `AVAudioPlayer`/`AVAudioEngine`.
- **`VideoToolbox` & Zero-Copy `AVPlayer` (`P8-MEDIA-4`):** Implement `VideoToolbox.framework` (`VTDecompressionSession`, `VTCompressionSession`) backed by LGPL FFmpeg + `dav1d` + `OpenH264` + **Vulkan Video (`VK_KHR_video_decode_queue`)** when supported by the `P8-GPU-2` Vulkan ICD. Decode NV12 (`420v`) directly into `IOSurface`-backed `CVPixelBufferPool` surfaces for zero-copy `VK_KHR_sampler_ycbcr_conversion` presentation in `SkyLightServer` / `AVPlayerLayer` / `Metal`, synchronized to `CMAudioClock` via `CVDisplayLink`.

---

## 1. Current EdenOS Audio & Media Stack Audit

Every defect below is verified directly against the current EdenOS tree with exact `file:line` citations.

### 1.1 Kernel Audio & XNU Real-Time Scheduling

| Component | Exact Citation | Concrete Architectural Defect |
| :--- | :--- | :--- |
| **XNU RT Scheduling** | `Kernel/xnu/osfmk/kern/thread_policy.c:358-388, 663-666, 1232-1267` | **Verified Working Baseline:** `THREAD_TIME_CONSTRAINT_POLICY` is implemented in EdenOS XNU, setting `TH_MODE_REALTIME` and `BASEPRI_RTQUEUES` with `constraint >= computation` and `[min_rt_quantum, max_rt_quantum]` validation. Ready for `coreaudiod` and client RT threads. |
| **IOAudioFamily (Single Device)** | `Kernel/Extensions/IOAudioFamily/IOAudioTypes.h:15-16`<br>`Kernel/Extensions/IOAudioFamily/IOAudioFamily.cpp:29, 173-196` | Hardcodes `EDEN_AUDIO_DEV_PATH = "/dev/edenaudio0"` and a single global `static IOAudioEngine *gPrimaryEngine = NULL;`. If a second audio driver (e.g., `IOVirtIOSound` + `EdenIntelHDA` or USB Audio) registers, `registerAudioDevNode` silently returns `true` (`line 177`) without creating `/dev/edenaudio1`. |
| **IOAudioFamily (No Host Timestamp)** | `Kernel/Extensions/IOAudioFamily/IOAudioTypes.h:39-51` | `eden_audio_status_t` reports `play_lpib`, `play_irq_count`, `cap_lpib`, `cap_irq_count`, etc., but carries **zero `mach_absolute_time()` host timestamp** paired with the DMA position or period IRQ. Userspace cannot measure hardware sample-clock drift vs host monotonic time. |
| **IOAudioFamily (No mmap / Wakeups)** | `Kernel/Extensions/IOAudioFamily/IOAudioFamily.cpp:74-89, 259-280` | `gAudioCdevsw` wires `eno_select` and `eno_mmap`. No shared-memory DMA ring mapping and no `poll`/`kqueue` period interrupt notification. `handleDevWrite` (`lines 259-280`) copies 4096-byte stack chunks via `uiomove` with zero blocking/backpressure. |
| **IOAudioFamily (Format Rigidity)** | `Kernel/Extensions/IOAudioFamily/IOAudioFamily.cpp:222-230` | `performFormatChange` rejects any format other than 2-channel, 16-bit PCM at `{44100, 48000, 96000}` Hz (blocks 24-bit/32-bit float, mono mics, surround 5.1/7.1, 88.2/192 kHz). |
| **EdenIntelHDA (Interrupt-Disabled Spin)** | `Kernel/Extensions/EdenIntelHDA/EdenIntelHDA.cpp:506-539, 695-720` | `startStreams()` holds `IOSimpleLockLockDisableInterrupt(fHwLock)` across `programStream()`, which polls stream reset up to `600 × IODelay(50)` = **up to 30 ms spinning with interrupts disabled**, causing severe kernel latency spikes and audio glitches. |
| **EdenIntelHDA (Ring Overwrite / No Backpressure)** | `Kernel/Extensions/EdenIntelHDA/EdenIntelHDA.cpp:28-30, 756-799` | Hardcodes `HDA_PERIOD_BYTES = 4096` (~21.3 ms @ 48 kHz/16-bit/2ch) and `HDA_RING_BYTES = 65536` (~341 ms). `writePlayback` (`lines 756-778`) blindly writes at `fPlayWritePos` without checking `fPlayLastLpib`, silently overwriting unplayed audio with zero underrun/overrun accounting. `readCapture` (`lines 780-799`) has the same defect. |
| **EdenIntelHDA (Codec Topology)** | `Kernel/Extensions/EdenIntelHDA/EdenIntelHDA.cpp:365-434` | `probeAndConfigCodec` assumes a trivial linear DAC→OutPin / ADC→InPin topology; it does not walk HDA widget connection lists (`GET_CONN_LIST`), configure mixer/selector nodes, or handle unsolicited jack-sense events (breaks on bare-metal Realtek/Cirrus/Conexant codecs). |
| **VirtIO Sound Missing** | `Kernel/Extensions/` | No `IOVirtIOSound` (`virtio-snd`) kext exists despite `IOVirtIOFamily`, `IOVirtIOGPU`, `IOVirtIOBlock`, `IOVirtIOFS`, and `EdenVirtIONet` already existing. |

### 1.2 `CoreAudio.framework`

| Component | Exact Citation | Concrete Architectural Defect |
| :--- | :--- | :--- |
| **Single-Client Hardware Lockout** | `Frameworks/CoreAudio/HALEngine.c:83-102, 293, 369` | No `coreaudiod` daemon exists. Every process directly `open("/dev/edenaudio0")`, issues `EDEN_AUDIO_IOC_SET_FORMAT` + `EDEN_AUDIO_IOC_START`, and writes PCM from its own `io_thread_main`. Two simultaneous apps race and corrupt the single kernel DMA buffer. |
| **Non-RT Mutexes & Syscalls on RT Thread** | `Frameworks/CoreAudio/HALEngine.c:186-315`<br>`Frameworks/CoreAudio/AudioHardware.c:224-229` | Although `io_thread_main` requests `THREAD_TIME_CONSTRAINT_POLICY` (`lines 186-195`) and joins `os_workgroup_interval` (`lines 207-212`), it violates RT safety inside the loop: locks `pthread_mutex_lock(&g_eng.lock)` twice (`lines 217, 300`), calls `ca_hal_get_config` (`line 230` → locks `g_ca_hal.lock`), performs blocking `write(fd, ...)` (`lines 104-120, 293`), and calls `fwrite()` (`lines 167, 294`). |
| **Broken Capture & Fake Clock** | `Frameworks/CoreAudio/HALEngine.c:46, 240-267, 434` | Hardcodes `CA_CHANNELS = 2U`, zeroes `in_buf` every cycle (`line 267` — **audio input is completely silent**), sleeps on synthetic `mach_wait_until(next_wake)` (`lines 240-252`), and hardcodes `mRateScalar = 1.0` (`line 434`) with zero hardware LPIB drift compensation. |
| **Static Object Graph & Polling Mixer Hack** | `Frameworks/CoreAudio/AudioHardware.c:45-48, 57-220, 429-440` | Hardcodes 5 static `AudioObjectID`s (System=1, OutDev=2, OutStream=3, InDev=4, InStream=5). Reports `kAudioDevicePropertyLatency = 0` and `ClockDomain = 0`. Cross-process volume/mute uses an `mmap`'d `/var/run/eden_audio_mixer.bin` polled by a background thread (`usleep(20000)` every 20 ms) instead of Mach IPC property listeners. No dynamic hot-plug, aggregate devices, or `AudioServerPlugIn` support. |

### 1.3 `AudioToolbox.framework`

| Component | Exact Citation | Concrete Architectural Defect |
| :--- | :--- | :--- |
| **Static LGPL-2.1+ Linking Violation & Bloat** | `Frameworks/AudioToolbox/Makefile:25-33`<br>`tools/build-math-media-upstream.sh:352-353` | Links **static** LGPL-2.1+ FFmpeg archives (`lib{avformat,avcodec,swresample,avutil}.a`, ~16.8 MB/arch) directly into MPL-2.0 `AudioToolbox.framework`. Violates LGPL-2.1+ §6 dynamic-relinking hygiene and forces 3x code duplication once `VideoToolbox` and `AVFoundation` also need FFmpeg. |
| **Whole-File RAM Buffering in Demuxer** | `Frameworks/AudioToolbox/FFmpegBridge.c:147-291, 454` | `ff_demux_from_callbacks` loops `while (av_read_frame)` and `realloc`s **every compressed packet of the entire file into RAM** (`out->packet_blob`, `lines 222-265`) during `AudioFileOpenURL`. Unusable for large podcasts, lossless albums, or video containers. |
| **Non-RT, Low-Quality Resampler** | `Frameworks/AudioToolbox/AudioConverter.c:20, 150-159, 637-678` | Hand-rolled 8-tap Lanczos sinc (`AC_SINC_RADIUS = 4`) in scalar `double` with `realloc` FIFO growth and `memmove` compaction. Neither RT-safe nor high-fidelity (~50–60 dB stopband attenuation vs >100 dB polyphase Kaiser/SpeexDSP/SOXR; audible aliasing on 44.1↔48 kHz conversion). No AAC/Opus/FLAC encoding, no `kAudioConverterSampleRateConverterComplexity`, no varispeed. |
| **RT `realloc()` & Missing Graph in `AudioUnit`** | `Frameworks/AudioToolbox/AudioUnit.c:26-49, 145-152, 212-266, 475-477, 513` | `au_ensure_scratch()` calls **`realloc()` inside the RT `au_hal_ioproc` and `AudioUnitRender`** (`lines 232, 513`). Only 4 components exist (`DefaultOutput`, `SystemOutput`, `HALOutput`, `MultiChannelMixer`) — missing `AUConverter`, `AUGenericOutput`, `AUVarispeed`, `AUNBandEQ`, `AUGraph`, and third-party AU bundles. `au_hal_ioproc` drops `inInputData` (no duplex capture) and does not resample when bus rate != HAL rate. `AudioUnitSetParameter` writes non-atomically with no ramp smoothing. |
| **AudioQueue Mutex & Feature Gaps** | `Frameworks/AudioToolbox/AudioQueue.c:90-205, 301` | `aq_coreaudio_ioproc` locks `pthread_mutex_lock(&aq->lock)` and calls `pthread_cond_signal` on the RT audio thread. `AudioQueueNewOutput` rejects compressed formats (`line 173`), ignores `inCallbackRunLoop`, performs zero SRC (assumes queue rate == HAL rate), `AudioQueueNewInput` is missing, and `AudioQueueFlush` is a no-op (`line 301`). |

### 1.4 `CoreMedia`, `AVFoundation`, `CoreVideo` & `VideoToolbox`

| Component | Exact Citation | Concrete Architectural Defect |
| :--- | :--- | :--- |
| **`CoreMedia` Missing Sync & Attachments** | `Frameworks/CoreMedia/CMSync.c:1-74`<br>`Frameworks/CoreMedia/CMSampleBuffer.c:1-235` | `CMSync.c` only implements `CMClockGetHostTimeClock()`. **Zero `CMTimebase`**, **zero `CMAudioClockCreate`**, zero `CMSyncGetRelativeRate` / `CMTimebaseSetRateAndAnchorTime`. `CMSampleBuffer.c` lacks `CMSampleBufferGetSampleAttachmentsArray` (required for `kCMSampleAttachmentKey_NotSync` / keyframe flags and `VideoToolbox`) and `CMAudioSampleBufferCreateReadyWithPacketDescriptions`. |
| **`AVAudioPlayer` Renders Pure Silence** | `Frameworks/AVFoundation/AVAudio.m:393-409, 428-432, 500-516` | `av_player_render_cb` literally executes `memset(ioData->mBuffers[b].mData, 0, ...)` — **it never renders a single sample** of `_pcmBuffer`! It fakes playback progress via `av_monotonic_seconds()`, while eagerly decoding the entire audio file into RAM on init (`lines 428-432`). |
| **`AVAudioEngine` Disconnected Graph** | `Frameworks/AVFoundation/AVAudio.m:554, 593-605, 680-724` | `AVAudioPlayerNode.scheduleBuffer:` appends to an array and immediately fires `completionHandler()` synchronously without playing anything. `AVAudioEngine.connect:` only updates format dictionaries; `prepare` creates `_mixerUnit` and `_outputUnit` without connecting them or attaching player callbacks. No `inputNode` or `installTapOnBus:`. |
| **`AVURLAsset` / `AVPlayer` Silent & Audio-Only** | `Frameworks/AVFoundation/AVAssetPlayer.m:136-184, 285-397` | `AVURLAsset` only opens files via `AVAudioFile` (`line 149`) and emits a single hardcoded `AVMediaTypeAudio` track (`line 176`). `AVPlayer` has **zero audio output, zero video decoding, zero `AVPlayerLayer`, zero `AVPlayerItemVideoOutput`, and zero `AVAssetReader`** — it only interpolates wall-clock time. |
| **`CoreVideo` Rejects Planar `IOSurface` & Lacks Pools** | `Frameworks/CoreVideo/CVPixelBuffer.m:187-228`<br>`Frameworks/CoreVideo/CVDisplayLink.m:121, 206` | `CVPixelBufferCreateWithIOSurface` (`line 218`) explicitly rejects multi-planar surfaces (`if (!fi || fi->planes > 1) return kCVReturnInvalidPixelFormat`), breaking zero-copy NV12 (`420v`) video frames! `CVPixelBufferPool` does not exist. `CVDisplayLink` runs on a free-running 60 Hz dispatch timer with 1 ms leeway (`line 121`), completely decoupled from `SkyLightServer` / `IOVirtIOGPU` vblank fences. |
| **`VideoToolbox.framework` Missing** | `Frameworks/VideoToolbox/` | Directory does not exist. Unmodified macOS apps linking `VideoToolbox.framework` fail at `dyld` load time. |

### 1.5 Existing Upstream Media Build & License Audit

Inspecting `tools/build-math-media-upstream.sh` and `../build/third_party/math-media-{arm64,amd64}/lib/`:
- **Clean existing permissive libs:** `OpenBLAS 0.3.28` (`BSD-3-Clause`), `PocketFFT C99` (`BSD-3-Clause`), `Apple macosforge/alac` (`Apache-2.0`). Zero duplicate vendoring in `Libraries/` or `contrib/`.
- **FFmpeg `n7.1.2` (`tools/build-math-media-upstream.sh:319-373`):** Properly configured with `--disable-gpl --disable-nonfree --disable-version3` and verified `CONFIG_GPL=0` (`License: LGPL version 2.1 or later`).
- **Two critical build gaps to fix:**
  1. Built `--enable-static --disable-shared` → must switch to `--enable-shared --disable-static` installed to `/usr/lib/lib{avutil,swresample,swscale,avcodec,avformat}.dylib` so MPL-2.0 frameworks (`AudioToolbox`, `VideoToolbox`, `AVFoundation`) link dynamically per LGPL-2.1+ §6 with zero binary duplication.
  2. Built with `--disable-swscale` and audio-only codecs/demuxers → must add `libswscale`, `matroska`/`webm` demuxer, `h264`/`hevc`/`vp8`/`vp9`/`av1` decoders & parsers, `libdav1d` (AV1), `libopenh264` (H.264 encode), `libopus` (Opus encode/decode), and optional `--enable-vulkan` (`VK_KHR_video_decode_queue`) when `P8-GPU-2` Vulkan headers are present.

---

## 2. First-Principles Analysis of Apple/macOS Audio & Media Architecture

### 2.1 Real-Time Audio Path & `coreaudiod`

macOS achieves sub-10 ms multi-client audio with zero glitches by strictly separating **privileged hardware I/O**, **centralized real-time mixing**, and **client DSP graphs**:

1. **Privilege & Driver Separation:**
   - Kernel drivers (`IOAudioFamily` kexts such as `EdenIntelHDA`, `IOVirtIOSound`, USB Audio) or userspace DriverKit/HAL plugins (`AudioServerPlugIn` C-COM bundles loaded by `coreaudiod`) own exclusive access to hardware DMA rings. **No application process ever opens `/dev/edenaudio*` directly.**
   - `coreaudiod` is the single system daemon registered under Mach bootstrap name `com.apple.audio.audiohald` (and `com.apple.audio.coreaudiod`). It owns all hardware engines, exposes the unified `AudioObject` tree (`AudioSystemObject` → `AudioDevice` → `AudioStream` → `AudioControl`), synthesizes Aggregate and Multi-Output devices, and handles hot-plug + default-device routing (`kAudioHardwarePropertyDefaultOutputDevice`, `DefaultSystemOutputDevice`, `DefaultInputDevice`).

2. **Lock-Free Shared-Memory Rings & Mach Real-Time Threads:**
   - For each active client `AudioDeviceIOProcID`, `coreaudiod` and `CoreAudio.framework` map a shared memory region (`mach_vm_remap` / `shm_open` fd passed over Mach IPC) containing:
     - Lock-free single-producer/single-consumer (SPSC) ring buffers (non-interleaved `Float32` PCM) for output (client→daemon) and input (daemon→client) using C11 `atomic_load_explicit(..., memory_order_acquire)` / `atomic_store_explicit(..., memory_order_release)` head/tail indices on separate 64-byte cache lines.
     - A shared `CoreAudioClockSnapshot` page (seqlock-protected `{ host_time_ns, sample_time, rate_scalar, device_latency_frames, safety_offset_frames }`).
   - **Wakeup & Scheduling:** On each hardware period interrupt (e.g., 128 or 256 frames = 2.67 ms or 5.33 ms @ 48 kHz), `coreaudiod`'s RT I/O thread (running under XNU `THREAD_TIME_CONSTRAINT_POLICY` + `os_workgroup_interval`) wakes, snapshots hardware LPIB + `mach_absolute_time()`, signals each active client's Mach semaphore (`semaphore_signal`) with the target `AudioTimeStamp`, waits up to the client deadline (`io_buffer_frame_size - safety_offset`), sums all ready client float32 buffers with per-stream gain/mute, runs soft-clipping/limiting, converts to hardware format, and writes directly into the `mmap`'d kernel DMA ring.
   - **Zero-Allocation / Zero-Lock RT Invariant:** Inside both `coreaudiod`'s I/O thread and every client's `AudioDeviceIOProc`, **no `malloc`/`realloc`/`free`, no `pthread_mutex_lock`, no ObjC messaging, no file I/O, and no blocking Mach RPCs** are permitted. Control-plane mutations (volume, mute, property listeners, adding/removing IOProcs, stream format changes) run on a separate Mach IPC dispatch thread and publish lock-free atomic snapshots or SPSC command-ring messages consumed at quantum boundaries.

3. **`AudioTimeStamp` & Clock-Domain Drift Compensation:**
   - Every `IOProc` callback receives an `AudioTimeStamp` containing:
     - `mSampleTime` (monotonic hardware frame counter),
     - `mHostTime` (`mach_absolute_time()` ticks corresponding to `mSampleTime`),
     - `mRateScalar` (ratio of actual hardware sample clock rate to nominal rate, e.g., `1.000012` when a USB/HDA crystal or QEMU host clock drifts by +12 ppm).
   - `IOAudioFamily` captures `(dma_frame_pos, mach_absolute_time())` directly inside the hardware period ISR (zero jitter from userspace scheduling). `coreaudiod` feeds these `(host_t, sample_t)` pairs into a 2nd-order phase-locked loop (PLL / PI filter with ~1–2 s time constant) to compute smoothed `mRateScalar` and `zero_timestamp`.
   - When an Aggregate Device combines two devices in different `ClockDomain`s (or when a client's nominal rate differs from the hardware rate), `coreaudiod` engages a fractional-ratio polyphase resampler driven by `mRateScalar` so buffers never underrun or overrun even across multi-hour sessions.

### 2.2 `AudioToolbox` / `AudioUnit` / `AVAudioEngine`

- **Pull-Based Render Graph:** macOS audio graphs are strictly **pull-driven** from the hardware sink backward:
  `coreaudiod` wakeup → `CoreAudio` IOProc → `AUHAL` (`kAudioUnitSubType_HALOutput` / `DefaultOutput`) → pulls `AUMultiChannelMixer` → pulls `AUConverter` (if sample rate/channel layout differs) → pulls client `AURenderCallback` / `AVAudioPlayerNode` lock-free ring buffer.
- **Pre-Allocated Scratch & Lock-Free Parameters:** All scratch `AudioBufferList`s are allocated during `AudioUnitInitialize()` for `kAudioUnitProperty_MaximumFramesPerSlice` (default 512, configurable up to 4096) — never via `realloc()` in `AudioUnitRender`. `AudioUnitSetParameter` posts into a lock-free atomic slot; the render loop applies linear per-sample gain ramping over 32–64 frames to prevent zipper noise.
- **`AVAudioEngine` Real Implementation:** `AVAudioEngine` is a thin Objective-C graph manager over `AudioUnit`/`AUGraph`:
  - `AVAudioOutputNode` wraps `kAudioUnitSubType_DefaultOutput`; `AVAudioInputNode` wraps `kAudioUnitSubType_HALOutput` (Bus 1 input enabled).
  - `AVAudioMixerNode` wraps `kAudioUnitSubType_MultiChannelMixer`.
  - `AVAudioPlayerNode` maintains a lock-free SPSC ring of scheduled `AVAudioPCMBuffer` / streaming `AVAudioFile` slices; a background decode queue refills the ring and fires `completionHandler` asynchronously on the completion queue **only after the buffer's last frame has actually rendered**.
  - `connect:to:format:` automatically inserts an `AUConverter` when upstream and downstream formats differ in sample rate, interleaving, or channel count.

### 2.3 Media Pipeline: `CoreMedia` + `VideoToolbox` + `AVFoundation` + `CoreVideo`

1. **Master-Clock A/V Synchronization (`CMClock` / `CMTimebase`):**
   - Audio is the master clock (human ears detect 1–2 ms audio glitches/resampling artifacts far more readily than a 16.6 ms video frame drop/repeat).
   - `CMAudioClockCreate` creates a `CMClockRef` backed by `coreaudiod`'s shared `CoreAudioClockSnapshot` (`mHostTime`, `mSampleTime`, `mRateScalar`).
   - `AVPlayer` owns a `CMTimebaseRef` whose master clock is the `CMAudioClock` (or `CMClockGetHostTimeClock()` for video-only assets). Calling `player.rate = 1.0` calls `CMTimebaseSetRateAndAnchorTime(tb, 1.0, mediaTime, audioClockNow)`.
   - `AVPlayerLayer` subscribes to `CVDisplayLink` (phase-locked to `SkyLightServer`'s `P8-GPU-4` present fence). On each vblank callback, `AVPlayerLayer` converts the predicted `outOutputTime.hostTime` into media time via `CMTimebaseGetTimeWithTimeScale`, pops the decoded `CMSampleBuffer` whose PTS is closest to `mediaTime` (dropping late frames if `mediaTime - pts > 1.5 * frameDuration`, holding early frames), and commits its backing `IOSurface` directly to the `CALayer` contents. Result: steady-state A/V sync drift `< 10 ms` (well under the `< 20 ms` gate).

2. **`VideoToolbox` ABI & Zero-Copy `IOSurface` Path (Integrating with `P8-GPU-1..4`):**
   - `VTDecompressionSessionCreate` accepts a `CMVideoFormatDescriptionRef` (carrying `avcC` for H.264, `hvcC` for HEVC, `vpcC` for VP9, `av1C` for AV1 in `kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms`), destination `CVPixelBuffer` attributes (typically `kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange` `'420v'` + `kCVPixelBufferIOSurfacePropertiesKey`), and an output callback.
   - `VideoToolbox` allocates output frames from a `CVPixelBufferPool` backed by `IOSurface` (fixing `CVPixelBufferCreateWithIOSurface` to support multi-planar `'420v'`/`'420f'`/`'y420'` surfaces).
   - **Zero-Copy GPU Sampling Path:**
     - **Hardware / Vulkan Video path (HVF + Mesa Venus / Bare Metal RADV/ANV):** When the `P8-GPU-2` Vulkan 1.3 ICD advertises `VK_KHR_video_decode_queue` + `VK_KHR_video_decode_h264`/`h265`/`av1`, FFmpeg's `hwaccel` (`vulkan`) decodes directly into a `VkImage` bound to the `IOSurface`'s `WP1` `virtio_res_id` / blob memory — **zero CPU frame copies**.
     - **Software Decode + Zero-Copy GPU YUV→RGB path (TCG / Lavapipe / HVF fallback):** `FFmpeg` (H.264/HEVC/VP9) or `dav1d` (AV1) writes Y and UV planes directly into the locked `IOSurface`-backed `CVPixelBuffer` (using custom `AVCodecContext.get_buffer2` pointing into `CVPixelBufferPool` plane pointers — **zero intermediate frame copy**).
     - **Compositor / Metal Presentation:** `SkyLightServer`'s Vulkan compositor (`P8-GPU-4` `SLVulkanCompositor.c`) and `Metal.framework` (`P8-GPU-3` `MTLDevice newTextureWithDescriptor:iosurface:plane:`) import the `IOSurface` handle and sample NV12 directly via `VK_KHR_sampler_ycbcr_conversion` (BT.601 / BT.709 / BT.2020 color matrix read from `CVBuffer` attachments `kCVImageBufferYCbCrMatrixKey`). **Zero CPU YUV→RGB conversion.**

---

## 3. Upstream-First Evaluation (Permissive Licenses ONLY)

Strict license policy: **MIT / BSD-2/3-Clause / Apache-2.0 / MPL-2.0 / ISC / 0BSD / MIT-0**, or **LGPL-2.1+ dynamic-only (`.dylib`) with zero GPL (`--disable-gpl --disable-nonfree --disable-version3`)**.

### 3.1 Audio Resampling, Mixing, DSP & Codecs

| Candidate | License | Technical Evaluation | Verdict |
| :--- | :--- | :--- | :--- |
| **`speexdsp`** (`xiph/speexdsp` 1.2.1) | `BSD-3-Clause` | Battle-tested polyphase SIMD resampler (ARM NEON + x86 SSE2), zero dynamic allocations during `speex_resampler_process_float`, configurable quality 0–10 (Q5 = >95 dB stopband, <0.5% CPU; Q8 = >110 dB), dynamic ratio updates (`speex_resampler_set_rate_frac`) ideal for real-time clock-drift compensation. | **ADOPT (Primary RT Resampler)** for `coreaudiod` drift compensation and RT `AUConverter` / `AudioConverter`. |
| **`libsamplerate`** (`libsndfile/libsamplerate` 0.2.2) | `BSD-2-Clause` | Industry-standard band-limited sinc resampler (`SRC_SINC_BEST_QUALITY` >120 dB SNR, `SRC_SINC_MEDIUM_QUALITY`, `SRC_SINC_FASTEST`). Continuous `src_ratio` modulation for `AUVarispeed` and high-precision `kAudioConverterSampleRateConverterQuality_Max`. | **ADOPT (High-Precision / Mastering SRC)** for `AudioConverter` (`Max`/`High` quality) and `AUVarispeed`. |
| **`libsoxr`** (0.1.3) | `LGPL-2.1+` | Excellent quality, but adds an unnecessary LGPL dynamic library when `speexdsp` (BSD-3) + `libsamplerate` (BSD-2) already cover both RT NEON/SSE2 and >120 dB mastering quality under fully permissive BSD licenses. | **SKIP** (superseded by BSD `speexdsp` + `libsamplerate`). |
| **`miniaudio`** (0.11.x) | `MIT-0` / Public Domain | Great single-header abstraction for cross-platform apps, but its audio graph & backend model is not Apple's `AudioUnit`/`coreaudiod` ABI. Useful only as a reference for channel-map matrix math. | **SKIP** as runtime dependency; build native `coreaudiod` + `AudioUnit` ABI. |
| **`libopus`** (`xiph/opus` 1.5.2) | `BSD-3-Clause` | Reference low-latency Opus encoder & decoder (WebRTC, WebM, Discord, VoIP). FFmpeg's native Opus decoder exists, but `libopus` is required for high-quality Opus **encoding** and WebRTC/VoIP low-latency frames. | **ADOPT** (link into FFmpeg `--enable-libopus` + `AudioConverter`). |
| **`libFLAC`** (`xiph/flac` 1.4.3) / **`libogg`** + **`libvorbis`** | `BSD-3-Clause` | FFmpeg LGPL already includes native FLAC decode/encode and Vorbis decode; adding `libogg` + `libvorbis` (BSD-3-Clause) only if Vorbis encoding is needed. | **DEFER `libFLAC`/`libvorbis`** (already covered by shared LGPL FFmpeg `libavcodec.dylib` without extra vendoring). |
| **`dr_libs`** (`dr_wav`, `dr_flac`, `dr_mp3`) | `MIT-0` | Redundant with shared LGPL FFmpeg `libavformat`/`libavcodec` + native WAV/AIFF/CAF parser in `AudioFile.c`. | **SKIP** (avoid duplicate codec code). |
| **Apple `macosforge/alac`** | `Apache-2.0` | Already built in `tools/build-math-media-upstream.sh` and wrapped by `ALACBridge.cpp`. | **KEEP** (already clean, permissive). |
| **`FFmpeg n7.1.2`** (`libavformat`, `libavcodec`, `libswresample`, `libswscale`, `libavutil`) | `LGPL-2.1+` (`--disable-gpl --disable-nonfree --disable-version3`) | Already built in `tools/build-math-media-upstream.sh`, verified `CONFIG_GPL=0`. Must switch from `.a` static to **`.dylib` shared** (`/usr/lib/lib{avutil,swresample,swscale,avcodec,avformat}.dylib`) so `AudioToolbox`, `VideoToolbox`, and `AVFoundation` share one copy cleanly under LGPL §6. | **ADOPT (Shared `.dylib` Backbone)** for container demux/mux (MP4/MOV/WebM/MKV/MP3/AAC/FLAC/OGG/WAV/AIFF/CAF) and codecs. |

### 3.2 Video Decode / Encode & GPU Acceleration

| Candidate | License | Technical Evaluation | Verdict |
| :--- | :--- | :--- | :--- |
| **`dav1d`** (`videolan/dav1d` 1.5.0) | `BSD-2-Clause` | Fastest AV1 software decoder in existence (hand-tuned ARM64 NEON + x86-64 SSSE3/AVX2 assembly, multi-threaded tile/frame threading). Standard upstream decoder used by Firefox, Chrome, VLC, and FFmpeg (`--enable-libdav1d`). | **ADOPT** (integrated via FFmpeg `--enable-libdav1d` and directly usable by `VideoToolbox` for AV1). |
| **`OpenH264`** (`cisco/openh264` 2.5.0) | `BSD-2-Clause` | Permissively licensed H.264 **encoder** (and fallback decoder) — critical because `x264` is GPL-2.0 (strictly forbidden!). Enables `VTCompressionSession` H.264 encoding (screen recording, WebRTC, `AVAssetWriter`) with zero GPL. | **ADOPT** (integrated via FFmpeg `--enable-libopenh264` for `VTCompressionSession` H.264 encode). |
| **LGPL `FFmpeg` Software Video Decoders** (`h264`, `hevc`, `vp8`, `vp9`, `mjpeg`, `prores`) | `LGPL-2.1+` | FFmpeg's native H.264, HEVC, VP8, VP9, MJPEG, and ProRes decoders are **100% LGPL-2.1+** (zero GPL). Combined with custom `get_buffer2` into `CVPixelBufferPool` `IOSurface`s, they achieve zero-copy output to GPU YCbCr shaders. | **ADOPT** (via shared `libavcodec.dylib`). |
| **Vulkan Video (`VK_KHR_video_decode_queue`)** | `LGPL-2.1+` (FFmpeg `hwaccel`) / `MIT` (Mesa) | FFmpeg 7.1 includes native Vulkan Video decode (`h264_vulkan`, `hevc_vulkan`, `av1_vulkan`) over `VK_KHR_video_decode_queue`. Automatically activates on bare-metal GPUs (Mesa RADV/ANV) and Mesa Venus when host supports Vulkan Video, with seamless runtime fallback to `dav1d`/FFmpeg software decode on Lavapipe/HVF without Vulkan Video. | **ADOPT (Runtime-Probed Fast Path)** wired into `P8-GPU-2` Vulkan 1.3 ICD. |

### 3.3 Virtual & Bare-Metal Audio Hardware (`arm64` + `amd64`)

| Driver | QEMU Device / Bare Metal | Technical Evaluation | Verdict |
| :--- | :--- | :--- | :--- |
| **`IOVirtIOSound` (`virtio-snd`, VirtIO 1.2 §5.14)** | `-device virtio-sound-pci,audiodev=...` (QEMU 8.2+ on both `arm64` `virt` and `amd64` `q35`) | Purpose-built paravirtualized audio device over `IOVirtIOFamily` (PCI modern transport, MSI-X interrupts, 4 virtqueues: `controlq`, `eventq`, `txq`, `rxq`). Supports **4–10 ms period sizes** with zero emulated HDA register-polling overhead, clean duplex playback + capture, native 16/24/32-bit float PCM, and exact completion interrupts per period buffer for low-jitter `mach_absolute_time()` timestamping. | **ADOPT (Primary QEMU Driver on `arm64` + `amd64`)** alongside `EdenIntelHDA`. |
| **`EdenIntelHDA`** | `-device intel-hda -device hda-duplex` + Bare-Metal x86/ARM PCIe HDA | Essential for bare-metal x86_64/ARM64 PCs and older QEMU configs. Must be fixed in `P8-MEDIA-1`: drop interrupt-disabled 30 ms spin, add `GET_CONN_LIST` widget graph walker + jack-sense unsolicited IRQs, reduce period size to 256 frames (5.33 ms @ 48 kHz), add LPIB backpressure + ISR `mach_absolute_time()` stamping. | **RETAIN & FIX** for bare-metal HDA and QEMU fallback. |
| **USB Audio Class 2.0 (Future)** | Bare-metal USB DACs / interfaces | Plugging `IOAudioFamily` multi-instance support (`/dev/edenaudioN`) + `coreaudiod` hot-plug guarantees that a future `IOUSBHostAudio` driver works automatically with zero CoreAudio/daemon rewrites. | **ENABLE VIA MULTI-INSTANCE `IOAudioFamily`**. |

### 3.4 Audio Daemon Architecture: `coreaudiod` (Mach IPC) vs `PipeWire` vs `cubeb`

- **Why NOT `PipeWire` (`MIT`)?** While PipeWire's license is permissive, its core loop, SPA plugins, and IPC protocol are deeply coupled to Linux-specific kernel primitives (`epoll`, `eventfd`, `timerfd`, `memfd_create`, `SCM_RIGHTS` Unix domain sockets, `libdbus`/`udev`, `ALSA`). Porting PipeWire to XNU Mach would require maintaining a heavy Linux-emulation shim layer and then wrapping a *second* translation daemon to expose Apple's `AudioObject` / `AudioServerPlugIn` / `AudioTimeStamp` / `os_workgroup` semantics — adding latency, jitter, and maintenance burden.
- **Why NOT `cubeb` (`ISC`)?** `cubeb` is a **client-side** audio backend abstraction library (like `miniaudio` / `SDL_audio`), **not** a multi-client mixing daemon. On macOS, `cubeb` *calls* `AudioUnit` / `CoreAudio` (`cubeb_audiounit.cpp`) — so it sits *above* the layer EdenOS needs to provide.
- **Why a Lean, Lock-Free Mach-IPC `coreaudiod` + `AudioServerPlugIn` + `speexdsp`/`libsamplerate` Wins:**
  - Directly matches Apple's exact ABI (`AudioHardware.h`, `AudioServerPlugIn.h`, `AudioTimeStamp`, `os_workgroup_interval`, `THREAD_TIME_CONSTRAINT_POLICY`).
  - Zero Linux-shim impedance mismatch: uses native XNU Mach ports, `mach_vm_remap` shared pages, Mach semaphores, and `mach_absolute_time()`.
  - Keeps custom code small and auditable (~2,500–3,500 lines of clean C11 for IPC, lock-free SPSC ring mixing, and PLL clock tracking) while delegating **all** complex DSP math (resampling, codecs, demuxing) to battle-tested permissive upstream libraries (`speexdsp`, `libsamplerate`, `FFmpeg`, `dav1d`, `OpenH264`, `libopus`, `alac`).

---

## 4. Concrete Dual-Arch (`arm64` + `amd64`) Architecture & Implementation Blueprint

### 4.1 End-to-End Component & IPC Diagram

```text
+---------------------------------------------------------------------------------------------------+
|                             Unmodified macOS Applications (arm64 / amd64)                         |
|           (Browsers, DAWs, Media Players, Video Conferencing, Games, Stock-SDK Probes)            |
+---------------------------------+-----------------------------------+-----------------------------+
                                  |                                   |
          Audio APIs              |           Media / Video APIs      |        Display / GPU
  +-------------------------------v---+   +---------------------------v--------------------------+
  | AVFoundation (AVAudioEngine,      |   | AVFoundation (AVURLAsset, AVPlayer, AVPlayerLayer,   |
  |   AVAudioPlayer, AVCaptureSession)|   |   AVPlayerItemVideoOutput, AVAssetReader)            |
  +-------------------------------+---+   +-------------+-------------------------+--------------+
                                  |                     |                         |
  +-------------------------------v---+   +-------------v---------+   +-----------v--------------+
  | AudioToolbox.framework (MPL-2.0)  |   | CoreMedia.framework   |   | VideoToolbox.framework   |
  | - AudioUnit / AUGraph (RT-safe)   |   | - CMClock/CMAudioClock|   | - VTDecompressionSession |
  | - AudioQueue (lock-free SPSC)     |   | - CMTimebase (A/Vsync)|   | - VTCompressionSession   |
  | - AudioConverter (speexdsp +      |   | - CMSampleBuffer +    |   | - Shared FFmpeg .dylibs  |
  |   libsamplerate + libopus + alac) |   |   SampleAttachments   |   |   + dav1d + OpenH264     |
  | - Streaming FFmpegBridge (.dylib) |   +-----------+-----------+   |   + Vulkan Video hwaccel |
  +-------------------------------+---+               |               +-----------+--------------+
                                  |                   |                           |
  +-------------------------------v---+               |               +-----------v--------------+
  | CoreAudio.framework (MPL-2.0)     |               |               | CoreVideo.framework      |
  | - AudioHardware (AudioObject API) |               |               | - CVPixelBufferPool      |
  | - Lock-free SPSC SHM Client Ring  |               |               | - Planar NV12 ('420v')   |
  | - Mach RT Thread + os_workgroup   |               |               |   IOSurface backing      |
  +---+---------------------------+---+               |               | - CVDisplayLink (vsync)  |
      | Mach IPC (control)        | SHM SPSC Ring     |               +-----------+--------------+
      | ("com.apple.audio.        | + Mach Semaphore  |                           | IOSurface ID
      |   audiohald")             | + Clock Snapshot  |                           | (Zero-Copy)
  +---v---------------------------v---+               |               +-----------v--------------+
  | coreaudiod (LaunchDaemon)         |<--------------+               | SkyLightServer + Metal   |
  | - RT Mixer Thread (XNU RT policy) |  CMAudioClock                 | (P8-GPU-1..4 / WP1..WP4) |
  | - Hardware PLL (mRateScalar)      |  SHM Snapshot                 | - VK_KHR_sampler_ycbcr   |
  | - speexdsp drift-comp resampler   |                               | - Zero-copy NV12 -> GPU  |
  | - AudioServerPlugIn C-COM Host    |                               | - Present-fence vblank   |
  | - Aggregate/Default Device Router |                               +--------------------------+
  +---+---------------------------+---+
      | ioctl (control)           | mmap() DMA Ring + kqueue/Mach IRQ wakeup + (LPIB, mach_abs_time)
  +---v---------------------------v--------------------------------------------------------------+
  | XNU Kernel: IOAudioFamily (Multi-Instance /dev/edenaudio0..N, ISR Timestamps, mmap Rings)    |
  |   +-- IOVirtIOSound (virtio-snd, VirtIO 1.2 §5.14 over IOVirtIOFamily — primary QEMU)        |
  |   +-- EdenIntelHDA  (fixed: no IRQ-off spin, widget graph walker, 256f period — bare metal)  |
  +----------------------------------------------------------------------------------------------+
```

### 4.2 Complete Upstream Dependency & License Audit Table

All upstream libraries are built out-of-tree in `tools/build-math-media-upstream.sh` into `../build/third_party/math-media-{arm64,amd64}` and staged into sysroot `/usr/lib/` (zero duplicate copies in `Libraries/` or `contrib/`):

| Upstream Library | Source Repo / Version | SPDX License | Link Mode | Key Build Flags (`arm64` + `amd64`) | GPL Check |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **FFmpeg** (`libavutil`, `libswresample`, `libswscale`, `libavcodec`, `libavformat`) | `FFmpeg/FFmpeg` `n7.1.2` | `LGPL-2.1-or-later` | **Dynamic `.dylib`** (`/usr/lib/lib*.dylib`) | `--disable-gpl --disable-nonfree --disable-version3 --enable-shared --disable-static --enable-swscale --enable-libdav1d --enable-libopenh264 --enable-libopus --enable-demuxer=mov,matroska,mp3,flac,wav,aiff,caf,aac,ogg --enable-decoder=h264,hevc,vp8,vp9,av1,mjpeg,prores,aac,mp3,flac,alac,opus,vorbis,pcm_* --enable-vulkan` (when Vulkan headers present); `amd64`: `-mno-avx -mno-avx2 --cpu=core2` | **ZERO GPL** (`CONFIG_GPL=0` asserted in build gate; dynamic `.dylib` satisfies LGPL §6) |
| **`speexdsp`** | `xiph/speexdsp` `1.2.1` | `BSD-3-Clause` | Static `.a` or `.dylib` | `--enable-neon` (`arm64`), `--enable-sse2` (`amd64`), `--disable-examples` | **ZERO GPL** |
| **`libsamplerate`** | `libsndfile/libsamplerate` `0.2.2` | `BSD-2-Clause` | Static `.a` or `.dylib` | `-DBUILD_TESTING=OFF -DLIBSAMPLERATE_EXAMPLES=OFF` | **ZERO GPL** |
| **`dav1d`** | `videolan/dav1d` `1.5.0` | `BSD-2-Clause` | Dynamic `.dylib` | Meson cross-file (`enable_tools=false`, `enable_tests=false`, NEON on `arm64`, SSSE3/no-AVX on `amd64` TCG) | **ZERO GPL** |
| **`OpenH264`** | `cisco/openh264` `2.5.0` | `BSD-2-Clause` | Dynamic `.dylib` | `OS=darwin ARCH=arm64/x86_64` (`USE_ASM=Yes` on `arm64`, `HAVE_AVX2=No` on `amd64`) | **ZERO GPL** |
| **`libopus`** | `xiph/opus` `1.5.2` | `BSD-3-Clause` | Dynamic `.dylib` | `-DOPUS_BUILD_PROGRAMS=OFF -DOPUS_BUILD_TESTING=OFF` (`float-approx` off, NEON on `arm64`) | **ZERO GPL** |
| **Apple `alac`** | `macosforge/alac` | `Apache-2.0` | Static `.a` (existing) | Existing build in `tools/build-math-media-upstream.sh` | **ZERO GPL** |

### 4.3 Four Disjoint Work Packages (`P8-MEDIA-1` .. `P8-MEDIA-4`)

Each work package owns strictly disjoint files so independent agents can execute and verify them without merge conflicts.

#### `P8-MEDIA-1`: Multi-Instance `IOAudioFamily`, `IOVirtIOSound` (`virtio-snd`), and Hardened `EdenIntelHDA`
- **Owned Paths:**
  - `Kernel/Extensions/IOAudioFamily/`
  - `Kernel/Extensions/IOVirtIOSound/` (new)
  - `Kernel/Extensions/EdenIntelHDA/`
  - `tools/tests/P8-MEDIA-1-kernel-audio-gate.sh` (new)
- **Concrete Scope:**
  1. Refactor `IOAudioFamily` from single `gPrimaryEngine` to an indexed registry (`/dev/edenaudio0..N`, `/dev/edenaudioctl`), add `mmap`able DMA/ring buffers, `kqueue`/`EVFILT_READ` period notifications, format negotiation (16/24/32-bit float, 1–8 ch, 8–192 kHz), and **ISR-captured `(dma_frame_pos, mach_absolute_time())`** in `eden_audio_status_t`.
  2. Implement `IOVirtIOSound` over `IOVirtIOFamily` (VirtIO 1.2 §5.14: `VIRTIO_SND_R_PCM_INFO/SET_PARAMS/PREPARE/START/STOP/RELEASE`, `txq` playback + `rxq` capture, 256-frame / 5.33 ms periods @ 48 kHz, MSI-X period IRQs).
  3. Fix `EdenIntelHDA`: remove 30 ms interrupt-disabled spin in `startStreams()`/`programStream()`, add `GET_CONN_LIST` widget graph traversal, add LPIB backpressure + underrun/overrun counters, and drop period size to 256 frames.
- **Dual-Arch Verification Gate (`arm64` + `amd64`):**
  - Boot QEMU with `-device virtio-sound-pci` (and a second pass with `-device intel-hda -device hda-duplex`): verify `/dev/edenaudio0` enumerates, `mmap` ring + period IRQ wakeup fires at 48 kHz / 256-frame cadence (`5.33 ms ± 1.0 ms` on HVF), ISR `mach_absolute_time()` timestamps are strictly monotonic with `< 50 ppm` jitter, and 0 kernel panics or DMA overwrites over 10 s sustained full-duplex stress.

#### `P8-MEDIA-2`: Multi-Client `coreaudiod` Daemon, Mach IPC HAL, & `AudioServerPlugIn` Host
- **Owned Paths:**
  - `Services/coreaudiod/` (new LaunchDaemon + plist in `System/Library/LaunchDaemons/com.apple.audio.coreaudiod.plist`)
  - `Frameworks/CoreAudio/`
  - `tools/tests/P8-MEDIA-2-coreaudiod-gate.sh` (new)
- **Concrete Scope:**
  1. Build `coreaudiod` with exclusive `/dev/edenaudio*` ownership, XNU `THREAD_TIME_CONSTRAINT_POLICY` + `os_workgroup_interval` RT mixing thread, 2nd-order PLL hardware clock tracker (`mHostTime`, `mSampleTime`, `mRateScalar`), and `speexdsp` (BSD-3-Clause) real-time SRC for rate/drift adaptation.
  2. Implement Mach IPC control plane (`com.apple.audio.audiohald`) + `mach_vm_remap` lock-free SPSC client audio rings + Mach semaphore wakeups + shared `CoreAudioClockSnapshot` page.
  3. Refactor `CoreAudio.framework` (`AudioHardware.c`, `HALEngine.c`) to talk exclusively to `coreaudiod` (deleting direct `/dev/edenaudio0` access and the 20 ms polling `/var/run/eden_audio_mixer.bin` hack). Implement dynamic `AudioObject` property listeners, default/system-output/input hot-switching, Aggregate Devices, duplex input/output `AudioDeviceIOProcID`, and `AudioServerPlugIn` C-COM bundle loading.
- **Dual-Arch Verification Gate (`arm64` + `amd64`):**
  - Launch **3 concurrent unmodified stock-SDK client processes** simultaneously outputting 440 Hz (48 kHz), 660 Hz (44.1 kHz), and 880 Hz (48 kHz) sine waves via `AudioDeviceCreateIOProcID`: verify mixed output contains all 3 spectral peaks (FFT check), **0 xruns**, end-to-end buffer latency **`< 15 ms` on HVF** (256-frame period + 1-period ring), and zero `malloc`/`pthread_mutex_lock` calls on the RT IOProc thread (verified via RT-audit instrumentation).

#### `P8-MEDIA-3`: Shared LGPL FFmpeg `.dylib`s, Lock-Free `AudioToolbox`, `CoreMedia` Sync, & Real `AVAudioEngine`
- **Owned Paths:**
  - `tools/build-math-media-upstream.sh` (switch FFmpeg to `--enable-shared`, add `speexdsp`, `libsamplerate`, `dav1d`, `OpenH264`, `libopus`)
  - `Frameworks/AudioToolbox/`
  - `Frameworks/CoreMedia/`
  - `Frameworks/AVFoundation/AVAudio.m` and `Frameworks/AVFoundation/AVAudio*.h`
  - `tools/tests/P8-MEDIA-3-audiotoolbox-gate.sh` (new)
- **Concrete Scope:**
  1. Convert FFmpeg `n7.1.2` to shared `.dylib`s installed in `/usr/lib/` (asserting `CONFIG_GPL=0` and zero static `libav*.a` linkage across all frameworks) and add `speexdsp`, `libsamplerate`, `dav1d`, `OpenH264`, `libopus`.
  2. Upgrade `AudioToolbox`:
     - Replace hand-rolled Lanczos SRC in `AudioConverter.c` with `speexdsp` (RT) + `libsamplerate` (High/Max); add AAC/Opus/FLAC encoding.
     - Eliminate RT `realloc()` in `AudioUnit.c`; add `AUConverter`, `AUGenericOutput`, `AUVarispeed`, `AUGraph`, and smooth atomic parameter ramping.
     - Make `AudioQueue.c` lock-free on the CoreAudio IOProc, support compressed packets, add `AudioQueueNewInput`, and wire `AudioConverter` SRC.
     - Refactor `FFmpegBridge.c` from whole-file RAM buffering to chunked streaming demux with seekable `AVIOContext`.
  3. Complete `CoreMedia`: implement `CMTimebase` (`CreateWithMasterClock`, `SetRate`, `SetTime`, `SetAnchorTime`, `GetTime`), `CMAudioClockCreate` (reading `coreaudiod`'s SHM clock snapshot), `CMSyncGetRelativeRate`, and `CMSampleBufferGetSampleAttachmentsArray`.
  4. Fix `AVFoundation` audio: replace silent `AVAudioPlayer` render callback with streaming ring playback; wire `AVAudioEngine` / `AVAudioPlayerNode` / `AVAudioInputNode` / `installTapOnBus:` to real `AUGraph` + lock-free buffer queues with accurate post-render `completionHandler` dispatch.
- **Dual-Arch Verification Gate (`arm64` + `amd64`):**
  - Verify `otool -L` on `AudioToolbox.framework` shows dynamic `/usr/lib/libav*.dylib` (zero static LGPL duplication); run unmodified stock-SDK `AVAudioEngine` + `AVAudioPlayer` + `AudioQueue` + `AudioConverter` probe verifying real non-zero mixed PCM output, >95 dB SRC stopband attenuation on 44.1→48 kHz sweep, streaming 100 MB file open with `< 4 MB` RSS overhead, and `CMAudioClock` / `CMTimebase` drift `< 2 ms` over 30 s.

#### `P8-MEDIA-4`: `VideoToolbox.framework`, Planar `CVPixelBufferPool`, & Zero-Copy `AVPlayer` / `AVPlayerLayer`
- **Owned Paths:**
  - `Frameworks/VideoToolbox/` (new)
  - `Frameworks/CoreVideo/`
  - `Frameworks/AVFoundation/AVAssetPlayer.m`, `AVPlayer.h`, `AVPlayerLayer.{h,m}` (new), `AVAssetReader.{h,m}` (new)
  - `tools/tests/P8-MEDIA-4-avplayer-videotoolbox-gate.sh` (new)
- **Concrete Scope:**
  1. Upgrade `CoreVideo`: fix `CVPixelBufferCreateWithIOSurface` to support multi-planar `'420v'`/`'420f'`/`'y420'` surfaces; implement `CVPixelBufferPool`; phase-lock `CVDisplayLink` to `SkyLightServer` (`P8-GPU-4`) present-fence vblank notifications (with monotonic timer fallback in headless mode).
  2. Implement `VideoToolbox.framework`: `VTDecompressionSession` (H.264, HEVC, VP8, VP9 via shared `libavcodec.dylib`; AV1 via `dav1d`; runtime-probed **Vulkan Video `VK_KHR_video_decode_queue`** fast path over `P8-GPU-2`), decoding directly via custom `get_buffer2` into `IOSurface`-backed `CVPixelBufferPool` NV12 frames. Implement `VTCompressionSession` (H.264 via `OpenH264`, ProRes/MJPEG via FFmpeg).
  3. Complete `AVFoundation` video playback: multi-track `AVURLAsset` (audio + video via streaming `libavformat.dylib`), `AVAssetReader`, `AVPlayerItemVideoOutput`, `AVPlayer` master-clock sync (`CMAudioClock` → `CMTimebase` → `CVDisplayLink` frame pacing), and `AVPlayerLayer` committing `IOSurface`-backed NV12 frames directly to `SkyLightServer` (`VK_KHR_sampler_ycbcr_conversion`, zero CPU YUV→RGB copy).
- **Dual-Arch Verification Gate (`arm64` + `amd64`):**
  - Run unmodified stock-SDK `AVPlayer` + `AVPlayerLayer` + `VTDecompressionSession` test binary on both `arm64` and `amd64` playing (a) real `1080p30 MP4 (H.264 + AAC)` and (b) real `720p30 WebM (VP9 + Opus)` + AV1 decode fixture:
    - Decoded `CVPixelBuffer`s are `IOSurface`-backed (`CVPixelBufferGetIOSurface(pb) != NULL`) with `'420v'` planar layout and zero CPU YUV→RGB staging buffers.
    - Measured A/V sync drift (`|video_present_time - audio_clock_time|`) stays **`< 20 ms`** across 15 s playback and across mid-stream `seekToTime:`.
    - `AVPlayerLayer` renders live video frames into `SkyLightServer` compositor with verified non-black frame checksums matching reference keyframes.
