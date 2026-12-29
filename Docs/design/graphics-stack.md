<!-- SPDX-License-Identifier: MPL-2.0 -->
# EdenOS Graphics Stack Design and Plan

**Status:** Accepted design and PR plan (tracks #447, #448, #449, #450, #451).
**Goal:** Run the desktop, backdrop blur, Metal and OpenGL apps, games, and video on the GPU—first in QEMU (Venus), then on the Acer Aspire 5 (Intel Ice Lake `8086:8A56`)—at 60 Hz without tearing or flicker, with automatic fallback to CPU drawing and `IOGOPFramebuffer` if a GPU driver fails.
**Rules:** Upstream-first; C, C++, Objective-C, Swift, Denim, and shaders only (**no Rust**); no GPL-only or non-commercial code in EdenOS; macOS defines API and timing behavior; access checks are part of this work.

## 1. Current State on `main`

- **Display and compositor:** `IOVirtIOGPU` already negotiates `RESOURCE_BLOB`, `CONTEXT_INIT`, `MAP_BLOB`, `SET_SCANOUT_BLOB`, 4 MiB SG `SUBMIT_3D`, and up to `3840x2160` scanout, and `SkyLightServer` suppresses its 20 Hz refresh timer. However, `SLVulkanCompositor` never invokes `SET_SCANOUT_BLOB`: it copies every visible window on CPU each frame, reads the composited image back to CPU, and presents through single-buffered `/dev/fb` + per-rect `TRANSFER_TO_HOST_2D`/`RESOURCE_FLUSH` (with an extra workloop hop per flush and polling on `cursorq`). On physical hardware, `IOGOPFramebuffer` provides single-buffered EFI GOP scanout.
- **CPU path bottlenecks:** Opaque occlusion culling is disabled globally when blur is on (`CARenderServerCore.c`); the 16 MB blur cache overflows at `2560x1600`; AppKit `NSWindow` is single-buffered and sends full-window flushes with two sync Mach RPCs; `CVDisplayLink` reads `/tmp/.eden_display_vblank` without a seqlock and does not adapt phase or refresh period.
- **Vulkan, OpenGL, and `IOSurface`:** Mesa `24.3.4` builds `libvulkan_virtio.dylib` (`vn_renderer_eden.c`) alongside `SwiftShader`, `Zink`, and `softpipe`, but `libvulkan.1.dylib`, `SkyLightServer`, and `OpenGL.c` only recognize `"venus"` as a hardware driver. `IOSurface`↔Vulkan sharing is not wired: `vn_renderer_eden.c` disables external memory/sync, `eden_vk_iosurface.c` allocates private memory, and `OpenGL.c` uses a mismatched symbol name. Stock Homebrew QEMU on macOS lacks `virtio-gpu-gl-pci` and `virglrenderer`.
- **Metal:** `Metal.framework` already runs on `darlinghq/indium` (`894df8d`) + Iridium (`.metallib` AIR), with a 3-slot `CAMetalLayer` ring, but `origin/main` still uses text rewriters for runtime MSL, drops several render/stencil/blit states, retires `CAMetalLayer` slots prematurely, and leaves `encodeWaitForEvent:value:` empty (#364). Branch `track/metal` holds an Indium `08a9a88` update, MRT/function-constant fixes, and WIP `darlinghq/mslc` (`37d93724`).
- **Video:** `AVSampleBufferDisplayLayer` ignores timestamps (#362) and drops non-IOSurface or compressed samples (#363). `VideoToolbox` defaults to `'420v'` (NV12) with single-threaded FFmpeg decode, while `CALayer` and `SkyLightServer` expect 32-bit BGRA (`bytesPerRow >= width * 4`) and skip NV12 frames.
- **Intel laptop:** PR #437 (`EdenIntelBacklight` for `8086:8A56`) is open and goes first after physical hardware verification. No kernel DRM or Intel Vulkan driver is in-tree yet.

## 2. Architecture and Ownership

```
AppKit/CG  | Metal (Indium+Iridium+mslc) | OpenGL (Zink) | AVF / VideoToolbox
    |                     |                      |                  |
    | Mach port IOSurface +----------------------+------------------+
    | + EdenSyncObj       v
    |         libvulkan.1.dylib (ONE driver selector via IORegistry)
    |           Venus (VM) | ANV (Intel) | [future NVK/HK] | SwiftShader
    v                     |
SkyLightServer (SLVulkanCompositor + CPU fallback + SLDisplayBackend)
========================== Kernel (XNU / IOKit) =============================
EdenGPUCore: IOSurfaceRoot + EdenGPUBuffer | EdenSyncObj | EdenDisplay
  IOVirtIOGPU (VM)  |  EdenIntelDRM (i915 + LinuxKPI + WTL BSD shim)  |  GOP
```

### One Owner Per Fact
- **Display (`EdenDisplay` / `SLDisplayBackend`):** One interface for modesetting, atomic page-flip/present, VBlank delivery, and hardware cursor (brightness belongs to `IODisplay` only). Backed by `IOVirtIOGPU`, `EdenIntelDRM`, `IOGOPFramebuffer`, and designed to fit future Nvidia and Apple GPUs without planning those drivers here. Reuse `SLDisplayBackend` from `58f5064490` refactored per review (do not copy `42c09bf383`); drop `EdenIntelGfx`.
- **GPU memory (`IOSurfaceRoot` + `EdenGPUBuffer`):** One 16 KiB-aligned physical backing object shared across CPU `IOSurface`, Vulkan (`Venus`/`ANV`/`SwiftShader`), Metal (`Indium`), OpenGL (`Zink`), `VideoToolbox`, and display scanout. Cross-process sharing uses Mach send rights (`IOSurfaceCreateMachPort`).
- **Synchronization (`EdenSyncObj`):** One timeline fence primitive shared across `MTLEvent`/`MTLSharedEvent`, Vulkan semaphores, `CAMetalLayer`, and `SkyLightServer`. Buffers stay pinned until all holders release their references and active GPU fences retire.
- **Driver selection (`libvulkan.1.dylib`):** One place querying `IORegistry` `EdenGPUAccelerator` properties (`VulkanICDPath`, `IsHardware`); `SkyLightServer`, `Metal`, `OpenGL`, and `VideoToolbox` query the loader rather than checking `"venus"`.
- **Access control:** Access checks are part of this work.

### Video Split
- **CPU decode:** AV1 (`dav1d` — Gen11 Ice Lake lacks fixed-function AV1 hardware), VP9 (stays on CPU by maintainer decision), VP8, MJPEG, and ProRes (multi-threaded FFmpeg).
- **Hardware decode (Gen11):** H.264 and HEVC (8/10-bit) via Mesa `ANV` Vulkan Video (`VK_KHR_video_decode_h264`/`h265`) over `i915` `VCS0` execlists (no GuC/HuC needed for decode), outputting zero-copy NV12 `IOSurface`s sampled by `SLVulkanCompositor` (`VkSamplerYcbcrConversion`).

## 3. Fallback, Laptop Safety, and Recovery

- **Boot-time safety:** `EdenIntelDRM` omits `OSBundleRequired = Safe Boot` (so `-x` skips it) and checks `eden_gpu=off` / `eden_intel_gfx=0` in `probe()`. `IOGOPFramebuffer` stays active in Base OS until `EdenIntelDRM` completes a verified modeset and first page-flip.
- **Runtime recovery:** Kernel command watchdogs reset a wedged GPU/context, ban the offending context (`VK_ERROR_DEVICE_LOST`), and signal pending `EdenSyncObj` fences with an error so waiters unblock. If `SkyLightServer` loses the GPU device twice in 10 s (or fails modeset), it reverts to `IOGOPFramebuffer` / 2D scanout and CPU compositing automatically; `libvulkan.1.dylib` falls back to `SwiftShader`.
- **Readable laptop logs:** Early `ravyn_klog()` writes to the kernel ring buffer; `org.edenos.laptop-log` flushes `kernel.log`, `devices.log`, and `current_boot.log` to `RAVYNUSB:/ravyn/logs/` without touching internal NVMe.

## 4. Ordered PR Plan (<= 3,000 LOC Own Code per PR; Imports in Separate Commits)

0. **Step 8a — macOS Venus QEMU small Vulkan proof (#450, PR #9)** *(Can start now; needs nothing from PR 6 or PR 7; no `SkyLightServer`)*
   - Result: Proves whether host-GPU Vulkan works inside QEMU on macOS before investing in the guest zero-copy bridge.
   - Scope: Build the special Venus-capable QEMU on macOS (approved for this proof only) and run a small standalone Vulkan test program inside the VM. If it does not pass after a short, fixed effort, stop and report.
   - Test: Standalone VM Vulkan triangle/compute proof passes under Venus QEMU.

1. **PR 1 — CPU desktop smoothness (#447)** *(Touches `SkyLightServer`; coordinate with Dock work)*
   - Result: Measurably smoother CPU desktop on VM and laptop.
   - Scope: Cull hidden windows outside blur regions; size blur cache for screen resolution; double-buffer AppKit windows and send changed rects; remove extra workloop wait on suppressed VirtIO flushes and `cursorq` polling. Measure before/after at 1x and 2x (do not assume a CPU 60 Hz limit beforehand).
   - Files: `CARenderServerCore.c`, `SLBackdropBlur.c`, `NSWindow.m`, `IOVirtIOGPU.cpp`.
   - Test: `HB-P1-LIVE-149` 1x & 2x drag/resize/blur/scroll before/after timing + 0 stale-trail diffs.

2. **PR 2 — `CVDisplayLink` timing (#447)** *(Parallel with PR 1, 3, 5, 6; no `SkyLightServer` UI churn)*
   - Result: Accurate monotonic display timestamps and pacing for apps and video.
   - Scope: Seqlock `/tmp/.eden_display_vblank` reads, refresh-period propagation, phase tracking.
   - Files: `Frameworks/CoreVideo/CVDisplayLink.m`, `Frameworks/QuartzCore/CADisplayLink.m`, `CARenderServerCore.c` (seqlock writer).
   - Test: Concurrent vblank update stress test verifying monotonic `hostTime`/`videoTime` and period tracking.

3. **PR 3 — Mach-port `IOSurface` migration (#447)** *(High-risk split part 1; touches `SkyLightServer`)*
   - Result: Desktop services share surfaces exclusively through Mach ports with no visual regression.
   - Scope: Move `SkyLightServer`, `SystemUIServer`, and `WebKit` to `IOSurfaceCreateMachPort` / `IOSurfaceLookupFromMachPort`.
   - Test: Full desktop + WebKit gate passes with zero legacy lookup calls from migrated services.

4. **PR 4 — Retire legacy surface route (#447)** *(High-risk split part 2; depends on PR 3; no `SkyLightServer`)*
   - Result: Legacy surface route removed with no regressions; access checks are part of this work.
   - Scope: Close the legacy surface lookup route and add VirtIO timeout recovery; access checks are part of this work.
   - Files: `IOSurfaceRoot.cpp`, `IOVirtIOGPU.cpp`.
   - Test: Full desktop and app regression suite passes after the legacy route is removed.

5. **PR 5 — Video timing, formats, and NV12 display (#448, #362, #363)** *(Parallel; minimal NV12 blit in `SkyLightServer`)*
   - Result: H.264, HEVC, VP9, and AV1 videos play on screen at correct frame rate and A/V timing.
   - Scope: Fix `#362` (PTS/timebase + backpressure) and `#363` (heap `CVPixelBuffer` + `VideoToolbox` decode); multi-threaded FFmpeg decode; BT.709 color & `dav1d` PTS/10-bit fixes; NV12 rendering in `CALayer.m` and `CARenderServerCore.c`.
   - Test: Enqueue 60 H.264/NV12 frames at 30 fps; verify visible pixels match CRC and span `2.0 s +/- 0.1 s`.

6. **PR 6 — Metal for real Mac apps (#449, #364, `track/metal`)** *(Parallel; no `SkyLightServer`)*
   - Result: Unmodified `.metallib` apps (iTerm2, Ghostty) and runtime-MSL apps (Firefox/VSCodium ANGLE) render cleanly.
   - Scope: Vendor `darlinghq/indium` `08a9a88` and `darlinghq/mslc` `37d93724` (separate commits); fix `mslc` `DrawParameters` on SwiftShader; wire `#364` (`encodeWaitForEvent:value:`) to Indium timeline semaphores; forward missing render/stencil/blit state; fix `CAMetalLayer` retirement.
   - Test: 47 ANGLE MSL stages + iTerm2 `.metallib` pixel parity + 50/50 multi-queue `#364` event sync test.

7. **PR 7 — Driver-neutral GPU & display KPI (#450, #451)** *(Depends on PR 4; no `SkyLightServer` switch yet)*
   - Result: Single display/memory/sync contract and hardware-agnostic Vulkan ICD selection.
   - Scope: Add `EdenGPUCore` (`EdenGPUBuffer`, `EdenSyncObj`, `EdenDisplay`; do not copy `42c09bf383`); cherry-pick `SLDisplayBackend.{h,c}` + `gpu6_display_backend_test.c` from `58f5064490` (drop `EdenIntelGfx`) and refactor per review: IORegistry `EdenDisplay`/`EdenGPUPriority` discovery (no hardcoded service names), remove `raw_conn()` and brightness (owned by `IODisplay` only), add page-flip/VBlank/capability gating/negative-origin rect clipping/flush error return/wired runtime fallback; remove hardcoded `"venus"` checks in `libvulkan.1.dylib` and `OpenGL.c`; add `eden_gpu=off`; update `SkyLightServer/Makefile` and `HB-P2-LIVE-*` gate scripts.
   - Test: Mock `EdenGPUAccelerator` + updated `SLDisplayBackend` host tests verify priority discovery, clipping, fallback, non-Venus HW ICD selection, and `eden_gpu=off`.

8. **PR 8b — Zero-copy `IOSurface`↔Vulkan/Metal/OpenGL bridge (#450, PR #9)** *(Depends on Step 8a, PR 6, PR 7; no `SkyLightServer`)*
   - Result: Hardware Vulkan in the VM shares `IOSurface` buffers zero-copy across Metal, OpenGL, and Vulkan.
   - Scope: Wire `EdenGPUBuffer` & timeline `sync_ops` in `vn_renderer_eden.c`, `eden_vk_iosurface.c`, `OpenGL.c`, and `indium_bridge.cpp`.
   - Test: Cross-process `IOSurface` Metal/GL→Vulkan CRC test passes under Venus QEMU with 0 CPU pixel copies.

9. **PR 9 — Zero-copy Vulkan compositor & `#31` parity (#450, PR #9, #31)** *(Depends on PR 5, 7, 8; touches `SkyLightServer` — coordinate with Dock/theme)*
   - Result: Locked 60 Hz tear-free GPU desktop in the VM with Dual-Kawase blur (incl. menu bar), GPU NV12 video, `#31` parity, and automatic CPU fallback. Access checks are part of this work.
   - Scope: Route `SkyLightServer` display calls through `SLDisplayBackend`; enable `SET_SCANOUT_BLOB` page-flip; drop CPU readback & per-frame window copies; fix `#31` (corner rims, resize anchoring, fenced titlebar cache, disjoint-clip scissor).
   - Test: `HB-P8-skylight-gpu-compositor-gate` passes on Venus (`<= 2` channel diff vs CPU on corners) and passes forced `VK_ERROR_DEVICE_LOST` CPU fallback.

10. **Prereq (already open) — PR #437 (`EdenIntelBacklight`) (#451)** *(Goes first for the laptop after hardware test)*
    - Result: Working Aspire 5 brightness control + `eden_gpu=off` guard + BAR0/VBT/PCH log on `RAVYNUSB`.

11. **PR 10 — License-audited `drm-kmod` + FreeBSD LinuxKPI + WTL BSD-2/MIT shim (#451, PR #8)** *(Depends on PR 7; parallel with PR 8–9; no `SkyLightServer`)*
    - Result: Clean `x86_64` XNU DRM/LinuxKPI library compiling and passing host unit tests (0 GPL-only, 0 PolyForm, 0 Rust).
    - Scope: Separate vendor commits; start the Ice Lake check at `WTLIntelGfx` `shim/src/fbsd/xg_dma.c` (already has a Gen11 ID list). Exclude PolyForm Noncommercial `WTLIntelGfx` paths (`kexts/XeGfxAccel`, `XeGfxAGDC`, `NMIntelFB`, `plugin`, NullMoth `nmx_*` dma-buf files, `*-macos.patch`) and LGPL/Rust `translator/`.
    - Test: Host XNU link check + LinuxKPI unit suite + SPDX/license audit passes.

12. **PR 11 — Ice Lake (`8086:8A56`) GT bring-up (`display=0`) — Route B Decision Gate (#451, PR #8)** *(Depends on PR #437, PR 10; no `SkyLightServer`)*
    - Result: First real Intel GPU batch executes on Aspire 5 with GOP desktop intact.
    - Scope: Separate vendor commit for `drm-kmod` `i915` GT/GEM/execlists (`enable_guc=0`, zero firmware) + `EdenIntelDRM` glue.
    - **Tests that must pass to stay on `drm-kmod` (otherwise pivot to OpenBSD `drm`):**
      1. Clean `x86_64` XNU compile/link with 0 GPL-only, PolyForm, or Rust files.
      2. LinuxKPI host unit tests pass (locks, waitqueues, `dma_fence`, `dma_buf`, `sync_file`).
      3. Aspire 5 USB boot reaches usable `IOGOPFramebuffer` desktop with `8086:8A56` attached (`display=0`) and logs on `RAVYNUSB`.
      4. `MI_STORE_DWORD_IMM` executes on `RCS0` via execlists, completes on MSI IRQ, and CPU reads back the expected dword.
      5. `eden_intel_gfx=0`, `eden_gpu=off`, and Safe Boot (`-x`) each disable attach cleanly with GOP intact.
      6. Simulated GPU hang triggers reset and unblocks waiters without panicking or losing GOP.

13. **PR 12 — Mesa Intel `ANV` (`amd64`, zero Rust) (#451)** *(Depends on PR 7, 11; no `SkyLightServer`)*
    - Result: Vulkan, Metal, and OpenGL run on Ice Lake `8086:8A56` hardware.
    - Scope: Build `-Dvulkan-drivers=virtio,intel` via `tools/build-upstream-opengl.sh` (host `mesa_clc`, C++ only) + EdenOS `i915` transport.
    - Test: `vulkaninfo` reports Ice Lake `ANV`; Metal + `Zink` zero-copy `IOSurface` gate passes on Aspire 5.

14. **PR 13 — Ice Lake display (`i915/display/`), VBlank page-flip & atomic GOP handover (#451)** *(Depends on PR 9, 11; parallel with PR 12; no `SkyLightServer`)*
    - Result: Native 60 Hz tear-free GPU desktop on Aspire 5 with HW cursor and automatic GOP fallback.
    - Scope: Separate vendor commit for `i915/display/` + FreeBSD `linux_i2c`/`linux_acpi` wired to `EdenDisplay` (`SLDisplayBackend`); optional `icl_dmc_ver1_09.bin` post-install.
    - Test: Native EDID over DP AUX + 60 consecutive VBlank page-flips + simulated modeset fault (`eden_intel_fail_modeset=1`) reverts cleanly to GOP + CPU with log on `RAVYNUSB`.

15. **PR 14 — Gen11 hardware H.264/HEVC decode via ANV Vulkan Video (`VCS0`) (#448, #451)** *(Depends on PR 5, 9, 12; no `SkyLightServer`)*
    - Result: Hardware-accelerated 1080p60/4K H.264 and HEVC playback on Aspire 5 (VP9 and AV1 stay on CPU).
    - Scope: Expose `VCS0` execlist ring in `i915`; wire `VK_KHR_video_decode_h264`/`h265` in `VideoToolbox.c` to zero-copy NV12 `IOSurface`s.
    - Test: `P8-MEDIA-4` reports hardware decode active with 0 drops over 300 H.264/HEVC frames and CPU fallback on AV1/VP9.

## 5. Frame-Time Targets and Measurement

GPU p95 composite+present targets at 60 Hz (`16.67 ms` budget); CPU path targets are set only after PR 1 measures real 1x (`1280x800` / `1920x1080`) and 2x (`2560x1600`) baselines:
- **Window drag (opaque + shadow):** GPU `<= 4.0 ms` (1x), `<= 6.5 ms` (2x).
- **Live window resize:** GPU `<= 8.0 ms` (1x), `<= 12.0 ms` (2x), 0 stale-trail pixels.
- **Backdrop blur (2 glass windows + menu bar moving):** GPU `<= 6.0 ms` (1x), `<= 10.0 ms` (2x).
- **Scrolling (60 Hz text/web):** GPU `<= 5.0 ms` (1x), `<= 8.5 ms` (2x), `CVDisplayLink` jitter `< 1.5 ms`.
- **Video playback (1080p60 H.264; 1080p30 AV1):** GPU `<= 4.0 ms` (1x), `<= 7.0 ms` (2x), `|present - pts| <= 8.3 ms`, 0 drops / 300 frames.
- **Measurement:** `tools/tests/desktop-e2e/cpu_perf_probe.py` (`HB-P1-LIVE-149`), SkyLightServer per-frame `mach_absolute_time` histograms, `vkCmdWriteTimestamp`, and `AVSampleBufferDisplayLayer`/`AVPlayer` PTS-delta telemetry.

## 6. Top Three Risks and Stop/Pivot Points

1. **LinuxKPI / WTL shim mismatch on EdenOS XNU or Gen11 execlists:** Stop at **PR 11** if any of the six Route B gate tests fail to converge; pivot PR 10–13 to OpenBSD `drm` (`856edbc`). PR 1–9 and PR 12 (Mesa `ANV`) stay intact behind `EdenGPUCore`.
2. **Ice Lake eDP display handover (`i915/display/`, DP AUX, OpRegion/VBT) causes black screen:** Stop at **PR 13**. Keep `i915` display behind `eden_intel_display=1` until 10 consecutive cold boots pass on Aspire 5; PR 12 (ANV) still works over `IOGOPFramebuffer` + PR #437 backlight.
3. **macOS Venus QEMU host stack (`virglrenderer` + `KosmicKrisp`/`MoltenVK` + 16 KiB pages):** Stop at **Step 8a** (standalone VM Vulkan proof, which runs first with no dependencies on PR 6 or PR 7) and report if it does not pass after a short, fixed effort. Fallback options: switch host ICD (`KosmicKrisp` ↔ `MoltenVK`) or use `BLOB_MEM_GUEST` in VM while keeping `EdenGPUBuffer` unchanged for bare metal.

## 7. Upstream Sources, Pinned Commits, and Licenses

- **Mesa:** `mesa-24.3.4` (`MIT`, vendored in `build/third_party/mesa-24.3.4`) — `virtio` Venus, `intel` ANV (incl. Gen11 H.264/H.265 Vulkan Video), `zink`, `softpipe`. Verified in `meson.build:772-788`: **no Rust** required for these drivers.
- **Darling `Indium` & `Iridium`:** `darlinghq/indium` `08a9a88` (`0BSD`).
- **Darling `mslc`:** `darlinghq/mslc` `37d93724` (`MIT`, C++17, zero Rust; **approved**).
- **SwiftShader (CPU Vulkan fallback):** `8c473a111d30c193683b93600b6f571940800d08` (`Apache-2.0`, `tools/build-swiftshader.sh`).
- **FreeBSD `drm-kmod`:** `freebsd/drm-kmod` `649a5d1` (`MIT` / `BSD`, GPL-only files excluded; verify full 40-char SHA before import).
- **FreeBSD LinuxKPI:** `freebsd/freebsd-src` `23ad750` (`BSD-2/3-Clause`; verify full 40-char SHA before import).
- **OpenBSD `drm` (stubs & Route A fallback):** `openbsd/src` `856edbc` (`MIT` / `ISC` / PD; verify full 40-char SHA before import).
- **`WTLIntelGfx` (BSD-2 & MIT parts only):** `watchthelight-labs/WTLIntelGfx` `ae3cc3e` (`BSD-2` / `MIT`; verify full 40-char SHA before import). **Strictly excluded:** `kexts/XeGfxAccel`, `XeGfxAGDC`, `NMIntelFB`, `plugin`, NullMoth `nmx_*` `dma-buf` files, `*-macos.patch` (all PolyForm Noncommercial), and `translator/` (LGPL-3.0 / Rust).
- **Media (already vendored):** FFmpeg `n7.1.2` (dynamic `LGPL-2.1+`), `dav1d` `1.5.0` (`BSD-2`), `openh264` `2.5.0` (`BSD-2`).
- **Host-only macOS VM test tools (not shipped in EdenOS; approved for Step 8a proof only):** `QEMU` (`GPL-2.0` host), `virglrenderer` (`MIT`), `ANGLE` (`BSD-3`), `libepoxy` (`MIT`), `KosmicKrisp` (`MIT`) / `MoltenVK` (`Apache-2.0`); pin exact SHAs in Step 8a.
