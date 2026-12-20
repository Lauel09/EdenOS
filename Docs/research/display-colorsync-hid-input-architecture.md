<!-- SPDX-License-Identifier: MPL-2.0 -->
# Multi-Monitor Mixed-HiDPI Display, ColorSync ICC Wide-Gamut Color Management & `IOHIDSystem` / Trackpad Gesture & Input Architecture for EdenOS (`arm64` + `amd64`)

**Track:** Slot #6 — Dedicated Research Track (Read-Only Architectural Specification)
**Target Architectures:** `arm64` (QEMU HVF on Apple Silicon + bare-metal Apple Silicon / ARM64) and `amd64` (QEMU TCG / KVM + bare-metal x86_64)
**License Policy:** Strictly permissive upstream dependencies ONLY (`MIT`, `0BSD`, `BSD-2/3-Clause`, `Apache-2.0`, `MPL-2.0`, `ISC`). Zero `GPL`/`LGPL`/`AGPL`, zero proprietary Apple binaries, zero duplicate vendoring.
**Companion Specifications:** Integrates directly with `P8-GPU-1..4` (`Docs/research/gpu-compositor-and-metal-architecture.md`), `P8-FONT-1..4`, `P8-SUI-1..4`, `P8-MEDIA-1..4`, and `P8-WEB-1..4`.

---

## Executive Summary

With EdenOS's architectural blueprints complete for Fonts, GPU Compositing/Metal, SwiftUI, Media, and WebKit, three foundational user-experience pillars still run on single-display, uncalibrated, linear-mouse bring-up code:

1. **ColorSync & Wide-Gamut Color Management:** `Frameworks/ColorSync/` ships a 1,915-LOC hand-rolled ICC parser/transformer (`ColorSyncICC.c`, `ColorSyncTransform.c`) with severe correctness bugs (out-of-bounds `mft2` LUT reads, broken ICC v4 `mAB `/`mBA ` CLUT offsets, ARGB alpha-as-red channel corruption, missing Bradford chromatic adaptation and black-point compensation, scalar 60-iteration binary-search pixel loops). `CGDisplayCopyColorSpace` unconditionally returns `DeviceRGB`, `CGSetDisplayTransferByTable` has a pointer-to-pointer + use-after-free bug, `NSWindow.colorSpace` is unimplemented, and `ImageIO/CGImageSource.m` ignores PNG `cICP` chunks that `CGImageDestination.m` itself writes.
2. **Multi-Monitor Mixed-HiDPI Displays:** `IOVirtIOGPU` negotiates `VIRTIO_GPU_F_EDID` and reads `fNumScanouts` (up to 16), yet hardcodes scanout `0` across `fBackingMem`, `cmdGetDisplayInfoLocked`, `cmdGetEdidLocked`, `setupScanoutLocked`, and hardware cursor commands, with no hot-plug event handler. `SkyLight.c`, `CARenderServerCore.c`, and `SkyLightServer.c` assume a single global framebuffer and single global `backing_scale`. `NSScreen.m` derives `backingScaleFactor` from an environment variable (`_edenEnvBackingScale()`), and `NSWindow.m` / `NSView.m` emit zero `NSWindowDidChangeBackingPropertiesNotification` or `NSWindowDidChangeScreenNotification` events.
3. **macOS-Grade Input, Inertial Trackpad & `CGEventTap`:** `EdenVirtIOHID.cpp` drops all scroll wheels (`REL_WHEEL`/`REL_HWHEEL`/`REL_WHEEL_HI_RES`) and all multi-touch slots (`ABS_MT_*`), polling at 100 Hz. `eden-hidd.c` applies a flat linear multiplier (`x * mouseAccel`) instead of a velocity-dependent acceleration curve and synthesizes zero inertial momentum or multi-touch gestures. `SkyLightServer.c` ignores `kIOHIDEventTypeScroll` and all gesture/digitizer events in `hid_event_cb`. `CGEventTapCreate` / `CGEventPost` are empty stubs, `NSEvent` hardcodes `hasPreciseScrollingDeltas = NO` and `momentumPhase = NSEventPhaseNone`, `NSResponder`/`NSView` lack `magnifyWithEvent:` / `rotateWithEvent:` / `swipeWithEvent:`, and `UCKeyTranslate` is a US-QWERTY ASCII table with zero dead-key or international layout support.

**Recommended Upstream-First Architecture (100% Permissive, Zero GPL):**
- **Color Management:** Replace hand-rolled `ColorSyncICC.c` + `ColorSyncTransform.c` internals with **`LittleCMS 2` (`lcms2` 2.19/2.20, `MIT`)** for full ICC v2/v4.4 conformance, Bradford adaptation, black-point compensation, extended-range FP16/FP32, and **33³ 3D LUT / 3×3 matrix extraction** directly into `SkyLightServer`'s `P8-GPU-4` Vulkan compositor fragment shader (zero CPU pixel conversion overhead).
- **Display & EDID:** Adopt **`libdisplay-info` (`0.3.0`, `MIT`)** to parse EDID 1.4, CTA-861-H HDR/colorimetry blocks, and DisplayID 2.0 from `IOVirtIOGPU` multi-scanout (`max_outputs=2..4`) and bare-metal GOP/KMS displays, driving per-display `CGColorSpace`, `backingScaleFactor`, physical dimensions, and localized names.
- **HID, Gestures, Layouts & `CGEventTap`:** Keep EdenOS's native Mach-native **`eden-hidd` (`IOHIDEventSystem`, `MPL-2.0`)** daemon (avoiding `libinput`'s heavy Linux `evdev`/`udev` coupling), selectively porting/adapting **`libinput` (`MIT`)** pointer-acceleration, palm-rejection, and multi-touch gesture state machines alongside an exact macOS piecewise/sigmoid acceleration curve and exponential-decay inertial scroll synthesizer (`NSEventPhase` + `momentumPhase` + instant tap-to-stop). Adopt **`libxkbcommon` (`1.13.1`, `MIT`)** behind `UCKeyTranslate` / `TISInputSource` for full international keyboard layouts and dead-key composition. Implement `CGEventTapCreate` / `CGEventPost` in `SkyLightServer` + `hidd` honoring EdenOS's **FREEDOM policy** (zero TCC/Accessibility nag blocks).

---

## 1. Current EdenOS Display, ColorSync & HID Input Codebase Audit

### 1.1 Pillar 1: ColorSync & Wide-Gamut Color Pipeline

#### `Frameworks/ColorSync/` (1,915 LOC hand-rolled CMM)
- **Build & Dependencies (`Frameworks/ColorSync/Makefile`):** Links only `-lSystem -framework CoreFoundation` with no external CMM library. Ships `ColorSync.c` (113 LOC), `ColorSyncICC.c` (420 LOC), `ColorSyncProfile.c` (411 LOC), `ColorSyncTransform.c` (668 LOC), `ColorSync.h` (165 LOC), `ColorSyncInternal.h` (138 LOC), plus a 401 KB `ColorSyncBuiltins.inc`.
- **Ignored Transform Options & 2-Profile Limit (`ColorSyncTransform.c:114-121`):** `ColorSyncTransformCreate` explicitly casts `(void)options;` (silently ignoring `kColorSyncBlackPointCompensation`, `kColorSyncExtendedRange`, and `kColorSyncConvertQuality`) and rejects `count > 2` (blocking abstract, proofing, and 3-profile device-link chains).
- **Out-of-Bounds `mft2` LUT Read (`ColorSyncICC.c:331` + `ColorSyncTransform.c:309-319`):** `ColorSyncICC.c:331` parses `mft2` (16-bit LUT) assuming 256 entries per input/output channel instead of reading the ICC header's `numInputEntries` / `numOutputEntries` at bytes 48–50. `applyTable1D` (`ColorSyncTransform.c:309-319`) hardcodes `count = (entryBytes == 1) ? 256 : 65536`, causing out-of-bounds memory reads on standard `mft2` profiles.
- **Corrupted ICC v4 `mAB `/`mBA ` CLUT Parsing (`ColorSyncICC.c:361-364` + `ColorSyncTransform.c:383, 404`):** Hardcodes `entryBytes = 1` and `grid = clut[0]` (ignoring the 16-byte per-axis grid array `clut[0..15]` and precision byte at `clut[16]`), and passes `lut->clut + 1` instead of `lut->clut + 20` (skipping the 20-byte ICC v4 CLUT header). Every ICC v4 CLUT profile produces corrupted colors.
- **Pixel Layout, Alpha & Extended-Range Defects (`ColorSyncTransform.c:454-545`):**
  - `readComponent`/`writeComponent` ignore `kColorSyncByteOrderMask` and omit `kColorSync16BitFloat` (`depth == 4` returns `0`) and `kColorSync10BitInteger` (`depth == 8`).
  - `ColorSyncTransformConvert` (`:525-545`) reads source components at indices `0..srcComponents-1` **without advancing past byte 0 when `srcAlpha == 0` (`kColorSyncAlphaFirst` / `kColorSyncAlphaPremultipliedFirst`)**—treating the Alpha channel of `ARGB`/`XRGB` buffers as Red!
  - Performs no alpha unpremultiplication before matrix/LUT transforms and no repremultiplication on output; clamps all 8/16-bit outputs to `[0, 1]`.
  - Parses `kColorSyncRenderingIntentAbsolute` (`:71`) and never applies Bradford chromatic adaptation or black-point compensation; lacks `cicp` tag support.
  - Executes scalar `double` pixel loops calling a 60-iteration binary search (`ColorSyncICC.c:238`, `CSCurveInvert`) per channel per pixel.
- **Non-Conformant Profile MD5 & Missing Device Registry (`ColorSyncProfile.c:139-151, 295-307`, `ColorSync.h`):**
  - `ColorSyncProfileGetMD5` hashes raw profile bytes without zeroing bytes 44–47 (header flags), 64–67 (rendering intent), and 84–99 (profile ID) as mandated by ICC.1-2022 §7.2.18.
  - `ColorSyncProfileVerify` only checks `CSICCComponentCount != 0`.
  - `ColorSync.h` lacks `ColorSyncProfileCreateWithDisplayID`, `ColorSyncDeviceCopyDeviceInfo`, `ColorSyncRegisterDevice`, `ColorSyncDeviceSetCustomProfiles`, and GPU 3D-LUT export helpers.

#### `Frameworks/CoreGraphics/`, `Frameworks/Onyx2D/` & `Frameworks/ImageIO/`
- **`CGDirectDisplay.m:528-531`:** `CGDisplayCopyColorSpace` has `// FIXME: implement this properly`, unconditionally returns `CGColorSpaceCreateDeviceRGB()`, and leaks an extra `CGColorSpaceRetain`.
- **`CGDirectDisplay.m:891-997`:** `CGSetDisplayTransferByTable` (`:891-931`) and `CGSetDisplayTransferByByteTable` (`:958-997`) pass `&data` (pointer-to-pointer) instead of `data` to `_windowServerRPC` and **call `free(data)` before reading `base->val1` (use-after-free)**. `CGGetDisplayTransferByTable` (`:934-955`) advances `vals += sizeof(CGGammaValue) * 3` (pointer arithmetic bug advancing by `12 × sizeof(*vals)` instead of `3`).
- **`CGColorConversionInfo.m:46-54`:** `CGColorConversionInfoConvertData` is an unimplemented stub logging `[EDEN-UNIMPL]` and returning `false`.
- **`CGColorSpace.m:20-26, 286-306, 746-870`:** Named spaces map onto device spaces with a tiny `O2ColorSpaceProfile` enum (`sRGB`, `DisplayP3`, `LinearSRGB`, `LinearDisplayP3`, `Gray`, `GrayGamma22`, `LinearGray`), leaving PQ/HLG/Rec.2020/AdobeRGB/ROMM/ACEScg as `kO2ColorSpaceProfileUnknown`. `CGColorSpaceCreateWithColorSyncProfile` (`:786-795`) ignores `options` (`kCGColorSpaceExtendedRange`).
- **`Frameworks/Onyx2D/O2ColorSpace.m:18-24, 270-277`:** Uses a fixed 256-entry global `sProfileEntries[256]` side table (silently dropping profiles past 256) and converts CMYK→RGB with naive `(1-C)(1-K)` math instead of ICC LUTs.
- **`Frameworks/ImageIO/CGImageSource.m:387-468, 793-846` vs `CGImageDestination.m:527-577, 1020-1036`:** `CGImageDestination.m:565-577` writes PNG `cICP` chunks (plus `iCCP` at `:527, 560` and JPEG APP2 `ICC_PROFILE\0` at `:1020-1036`), but **`CGImageSource.m:468` only parses `iCCP` and completely ignores `cICP`**. Any modern Display P3, Rec.2020, PQ, or HLG PNG encoded with `cICP`—including images written by EdenOS itself—loses its color space on decode.

### 1.2 Pillar 2: Multi-Monitor & Mixed-HiDPI Displays

- **`Kernel/Extensions/IOVirtIOGPU/IOVirtIOGPU.cpp`:**
  - Negotiates `VIRTIO_GPU_F_EDID` (`:217, 233`) and reads `fNumScanouts` from `VIRTIO_GPU_CFG_NUM_SCANOUTS` (`:250-252`, up to `VIRTIO_GPU_MAX_SCANOUTS = 16`).
  - **Single-scanout hardcoding:** Allocates only ONE `fBackingMem` (`:304`), `cmdGetDisplayInfoLocked()` (`:867-875`) returns immediately on the FIRST enabled scanout, `cmdGetEdidLocked(0)` (`:352`) queries only scanout `0` and publishes a single `IODisplayEDID` (`:401`), `setupScanoutLocked()` (`:1067, 1185`) hardcodes `cmdSetScanoutLocked(0, ...)`, and cursor commands (`:1572, 1595`) hardcode `cmd.pos.scanout_id = 0`. No VirtIO config-change interrupt handler exists for `VIRTIO_GPU_EVENT_DISPLAY` hot-plug.
  - **Bright spot:** `setScanoutBlob(scanoutId, ...)` (`:2299-2326`) already accepts `scanoutId < fNumScanouts`, providing a clean hook for multi-scanout presentation.
- **`Frameworks/SkyLight/SkyLight.c:1417-1525, 1980-2040`:**
  - Explicitly comments `/* The guest framebuffer is a single display. */` (`:1417`), caching one `struct sls_display_geom sls_geom` (`:1426-1431`).
  - `SLSGetDisplayList` / `SLSGetActiveDisplayList` / `SLSGetOnlineDisplayList` (`:1495-1525`) only ever return `SLS_GUEST_DISPLAY_ID` (`0xf07f0a10u`).
  - `SLDisplayVendorNumber`/`ModelNumber`/`SerialNumber`/`ScreenSize` (`:1714-1731`) return hardcoded constants (`7789`, `23709`, `552298`, `338.7×211.7 mm`) instead of EDID-derived values.
  - `SLConfigureDisplayOrigin`, `SLConfigureDisplayMode`, and `SLConfigureDisplayMirrorOfDisplay` (`:1994-2003`) are empty no-ops.
- **`CoreServices/SkyLightServer/CARenderServerCore.c:61-114` & `SkyLightServer.c:137-177, 1281-1305, 3075-3085`:**
  - `CARenderServerCore.c:61-114` stores one global `struct ca_display_state g_disp` with a single `fbfd`, `comp_surface`, and `backing_scale`.
  - `SkyLightServer.c:1281-1305` broadcasts one global scale (`sls_broadcast_scale_change`) to all connections instead of per-display/per-window scale.
  - `SkyLightServer.c:3075-3085` clamps dragged windows to `[0, disp_w) × [CA_MENUBAR_HEIGHT, disp_h)` of a single display; `struct swin` (`:137-177`) has no display-affinity or `CGColorSpace` tag.
- **`Frameworks/AppKit/{NSScreen.m,NSWindow.m,NSView.m}`:**
  - `NSScreen.m:35-55`: `_backingScaleFactor = _edenEnvBackingScale()` reads `EDEN_BACKING_SCALE`/`EDEN_HIDPI_SCALE` instead of querying per-display SkyLight scale. `:94` hardcodes `NSDeviceResolution` to `100×100` (`FIXME`), `:100` hardcodes `_localizedName = @"Display name not available"` (`FIXME think we need EDID`), and `:159` `canRepresentDisplayGamut:` unconditionally returns `YES` (`FIXME`).
  - `NSWindow.m:259-278`: `_slsScreenHeight` and `initWithContentRect:` always anchor to `[NSScreen mainScreen]` / `SLMainDisplayID()`.
  - `NSWindow.m:551`: `createCGContextIfNeeded` hardcodes `O2ColorSpaceCreateDeviceRGB()` and never tags `_ioSurface` with `kIOSurfaceColorSpace`.
  - `NSWindow.m:1621-1627`: `colorSpace` and `setColorSpace:` call `NSUnimplementedMethod()`.
  - **Zero Backing/Screen Change Notifications:** `NSWindow.m`, `NSScreen.m`, and `NSView.m` have **0 occurrences** of `NSWindowDidChangeBackingPropertiesNotification`, `NSWindowDidChangeScreenNotification`, or `viewDidChangeBackingProperties`.

### 1.3 Pillar 3: HID, Pointer Acceleration, Inertial Trackpad & `CGEventTap`

- **`Kernel/Extensions/EdenVirtIOHID/EdenVirtIOHID.cpp`:**
  - Polled at 100 Hz (`POLL_INTERVAL_US = 10000`, `:81`) instead of interrupt-driven.
  - `:96-103, 878-892`: Handles only `EV_KEY`, `EV_ABS` (`ABS_X`/`ABS_Y` only—**no `ABS_MT_SLOT`, `ABS_MT_TRACKING_ID`, `ABS_MT_POSITION_X/Y`** multi-touch), and `EV_REL` (`REL_X`/`REL_Y` only—**drops `REL_WHEEL`, `REL_HWHEEL`, `REL_WHEEL_HI_RES`, and `REL_HWHEEL_HI_RES`**).
  - `:134-141`: Partial hardcoded US `evdev_to_kvk` table with a gap at `0x0a`.
- **`Kernel/Extensions/EdenXHCIPort/EdenXHCIHID.cpp:203-312, 589-632` & `ApplePS2Controller/ApplePS2MouseDevice.cpp`:**
  - `EdenXHCIHID.cpp` parses Generic Desktop `X`, `Y`, `Buttons`, and `Wheel` (`:280-310`, `:631-632`), but **does not parse HID Digitizer page (`0x0D`) / Microsoft Precision Touchpad (PTP) contact collections or horizontal `AC Pan` (`0x0C:0x0238`)**.
  - `ApplePS2MouseDevice.cpp` (123 LOC) is a pure transport nub; PS/2 mouse decoding lacks Synaptics/Elan/ALPS multi-touch and high-res wheel synthesis.
- **`Kernel/Extensions/IOHIDFamily/hidd/eden-hidd.c:117-127, 338-368`:**
  - Persists `HIDMouseAcceleration`, `HIDPointerResolution`, and `com.apple.swipescrolldirection`, and coalesces pure pointer motion (`:425-465`).
  - **Linear "Acceleration" (`:353-366`):** Multiplies raw `x, y` by a constant scalar (`sx = (double)x * gHidSettings.mouseAccel`)—**zero velocity-dependent acceleration curve**, zero sub-pixel remainder accumulation, zero inertial scroll momentum engine, and zero multi-touch gesture recognizer.
- **`CoreServices/SkyLightServer/SkyLightServer.c:2691-2715, 2848-3335`:**
  - `hid_event_cb` (`:2848-3335`) handles only `kIOHIDEventTypePointer` (`:2860`) and `kIOHIDEventTypeKeyboard` (`:3178`). **Completely drops `kIOHIDEventTypeScroll`, `kIOHIDEventTypeDigitizer`, `kIOHIDEventTypeZoom`, `kIOHIDEventTypeRotation`, and `kIOHIDEventTypeNavigationSwipe`** (falls through to `deliver_event_target(NULL)` at `:3334`).
  - Relative pointer updates (`:2892-2899`) do raw integer addition (`nx = g_cursor_x + (int32_t)llround(rx)`).
  - Event dispatch (`:2691-2715`) sends a 24-byte header-only wakeup (`msgh_id = 0`) with **no `CGEventTap` interception pipeline**.
- **`Frameworks/CoreGraphics/CGEvent.m:184-189, 321-357, 384-403`:**
  - `CGEventTapCreate`, `CGEventTapCreateForPSN`, `CGEventTapEnable`, `CGEventTapIsEnabled`, `CGEventTapPostEvent`, `CGEventPost`, and `CGEventPostToPSN` (`:329-357`) are all empty stubs returning `NULL`/`false`; `CGGetEventTapList` returns count `0`.
  - `CGEventSourceButtonState`, `KeyState`, `FlagsState`, `SecondsSinceLastEventType`, and `CounterForEventType` (`:384-403`) are stubs returning `false`/`0`/`-1.0`.
  - `CGEventKeyboardGetUnicodeString`/`SetUnicodeString` (`:184-189`) and `CGEventCreateData`/`CreateFromData` (`:321-327`) are stubs.
- **`Frameworks/AppKit/NSEvent.subproj/` & `NSWindow.m` / `NSResponder.m` / `CoreServices.c`:**
  - `NSEvent.m:121-140` & `NSEvent_mouse.m:68-89`: Hardcode `hasPreciseScrollingDeltas = NO`, `phase = NSEventPhaseNone`, `momentumPhase = NSEventPhaseNone`; `scrollingDeltaX/Y` cast `_deltaX/_deltaY`. Missing: `magnification`, `rotation`, `isDirectionInvertedFromDevice`, `touchesMatchingPhase:inView:`, `NSEventTypeMagnify`/`Rotate`/`Swipe`/`SmartMagnify`.
  - `NSWindow.m:2440-2508`: `sendEvent:` hits `NSUnimplementedMethod()` for all gesture event types; `NSView.m` and `NSResponder.m` have **0 implementations** of `magnifyWithEvent:`, `rotateWithEvent:`, `swipeWithEvent:`, or `smartMagnifyWithEvent:`.
  - `Frameworks/CoreServices/CoreServices.c:32-99` (`UCKeyTranslate`) & `Frameworks/Carbon/Carbon.c:30-41` (`TISCopyCurrentKeyboardLayoutInputSource`): Hardcoded US-QWERTY ASCII arrays (`s_vk_lower`/`s_vk_upper`), unconditionally zeroing `*deadKeyState = 0` (`:75`)—zero dead-key composition or international keyboard layout support.

### 1.4 Concrete Defect & Gap Summary Matrix

| Area | Exact `file:line` | Concrete Defect vs. Real macOS | Severity |
|---|---|---|---|
| **ColorSync LUTs** | `ColorSyncICC.c:331,361-364`, `ColorSyncTransform.c:309-319,383,404` | `mft2` OOB read; ICC v4 `mAB `/`mBA ` CLUT offset off by 19 bytes (`+1` vs `+20`) & precision ignored | **Critical** |
| **ColorSync Alpha & Options** | `ColorSyncTransform.c:114-121,454-545` | `ARGB` reads Alpha as Red; ignores `options` (BPC, extended range), FP16/10-bit, Bradford adaptation | **Critical** |
| **Display Gamma RPC** | `CGDirectDisplay.m:891-997` | `&data` ptr-to-ptr bug + use-after-free on `CGSetDisplayTransferByTable`; `CGDisplayCopyColorSpace` returns `DeviceRGB` | **High** |
| **ImageIO `cICP` Read** | `CGImageSource.m:468` vs `CGImageDestination.m:565-577` | Writes PNG `cICP` chunks but drops them on decode (breaks Display P3 / HDR PNG round-trip) | **High** |
| **Multi-Scanout GPU** | `IOVirtIOGPU.cpp:304,352,867-875,1067,1572` | Hardcodes scanout `0` everywhere; ignores `max_outputs > 1` & `VIRTIO_GPU_EVENT_DISPLAY` hot-plug | **Critical** |
| **Multi-Display Compositor** | `SkyLight.c:1417-1525`, `CARenderServerCore.c:61-114`, `SkyLightServer.c:1281,3075` | Single global `g_disp` & `backing_scale`; window drag clamped to 1 screen; no per-screen color space | **Critical** |
| **AppKit Mixed-HiDPI** | `NSScreen.m:35-55,94,100,159`, `NSWindow.m:551,1621` | Env-var scale factor; `NSWindow.colorSpace` unimplemented; zero `BackingProperties`/`Screen` change notifications | **High** |
| **VirtIO/USB Scroll & MT** | `EdenVirtIOHID.cpp:96-103,878-892`, `EdenXHCIHID.cpp:203-312` | VirtIO drops all scroll wheels & MT slots; USB HID lacks Digitizer/PTP multitouch & `AC Pan` | **Critical** |
| **hidd & SkyLight Input** | `eden-hidd.c:353-366`, `SkyLightServer.c:2848-3335` | Flat linear mouse scaling; `SkyLightServer` drops `kIOHIDEventTypeScroll` and all gesture/digitizer events | **Critical** |
| **`CGEventTap` & Gestures** | `CGEvent.m:329-357`, `NSEvent.m:121-140`, `NSWindow.m:2440-2508` | `CGEventTap*` / `CGEventPost` stubs; zero inertial `momentumPhase`, zero pinch/rotate/swipe dispatch | **High** |
| **Dead Keys / Layouts** | `CoreServices.c:32-99`, `Carbon.c:30-41` | Hardcoded US-QWERTY ASCII table; `*deadKeyState = 0`; no international layouts | **Medium** |

---

## 2. First-Principles Analysis of Apple/macOS Mechanisms

### 2.1 End-to-End Color Management (Display P3 / sRGB / Extended Linear / HDR / ICC v2+v4)

Real macOS maintains visual consistency across sRGB apps, wide-gamut Display P3 photography, and EDR/HDR video through a strict **tag-once, convert-at-composite** pipeline:

1. **Per-Surface & Per-Window Color Tagging:**
   - Every `IOSurface` carries a `kIOSurfaceColorSpace` property (serialized `CFDataRef` ICC profile or named `CGColorSpaceRef` key: `kCGColorSpaceSRGB`, `kCGColorSpaceDisplayP3`, `kCGColorSpaceExtendedLinearSRGB`, `kCGColorSpaceITUR_2100_PQ`, etc.).
   - `NSWindow.colorSpace` defaults to the owning `NSScreen.colorSpace` (derived from the monitor's EDID chromaticity/gamma or user-assigned ColorSync display profile) and propagates into the window's backing `IOSurface` and `CAMetalLayer.colorspace`.
   - `CGImage` retains its source `CGColorSpaceRef` from PNG `iCCP`/`cICP`, JPEG `APP2`, or TIFF ICC tags without prematurely baking pixels into `DeviceRGB`.
2. **ICC v2/v4.4 Transform Mathematics (`ColorSync`):**
   - **Profile Connection Space (PCS):** Every ICC transform maps $\text{Source} \xrightarrow{\text{AToB / TRC+Matrix}} \text{PCS (CIE XYZ D50 or CIELAB D50)} \xrightarrow{\text{BToA / InvMatrix+InvTRC}} \text{Destination}$.
   - **Chromatic Adaptation (Bradford Matrix):** Because sRGB, Display P3, and Rec.2020 use a **D65** white point ($X_n=0.95047, Y_n=1.0, Z_n=1.08883$) while ICC PCS uses **D50** ($X_n=0.96422, Y_n=1.0, Z_n=0.82521$), accurate conversion applies the linearized Bradford cone-response matrix:
     $$M_{\text{adapt}} = M_{\text{BFD}}^{-1} \cdot \operatorname{diag}\!\left(\frac{\rho_d}{\rho_s}, \frac{\gamma_d}{\gamma_s}, \frac{\beta_d}{\beta_s}\right) \cdot M_{\text{BFD}}$$
   - **Rendering Intents & Black-Point Compensation (BPC):** Supports all 4 ICC intents (`Perceptual`, `RelativeColorimetric`, `Saturation`, `AbsoluteColorimetric`). With BPC enabled (macOS default for relative colorimetric), source black $Y_{\text{src,min}}$ is linearly scaled in XYZ to match destination black $Y_{\text{dst,min}}$, preventing crushed shadows on non-ideal displays.
3. **Zero-CPU-Overhead GPU Linear-Light Compositing (Integrated with `P8-GPU-4` `SLVulkanCompositor`):**
   - **Fast Path (Matrix + Parametric TRC — covers >98% of windows: sRGB, Display P3, Rec.709, Rec.2020, Linear, Extended FP16):**
     In the `SLVulkanCompositor` fragment shader (Pass 3 of `P8-GPU-4`), each window uniform carries a compact `ColorTransformUBO`:
     1. Unpremultiply alpha: `rgb = (a > 1e-5) ? (rgb / a) : vec3(0.0)`.
     2. Apply exact source EOTF (sRGB piecewise, gamma 2.2, linear pass-through, PQ ST.2084, or HLG) → linear light.
     3. Multiply by precomputed `mat3 srcToDstLinear` (combining $\text{SrcRGB}\to\text{XYZ}_{D50}\to\text{DstRGB}$ via Bradford adaptation, computed once by `lcms2` when the window's or display's color space changes!).
     4. Perform alpha blending and Dual-Kawase backdrop blur in **linear light** (eliminating dark sRGB gamma-blending halos around text and glass vibrancy).
     5. Apply destination display OETF (or pass linear to an `sRGB` swapchain attachment with hardware OETF).
   - **General ICC Path (CMYK, Lab, custom calibrated monitor CLUTs):** `ColorSync` invokes `lcms2` **once per (source profile, display profile, intent) pair** to bake a hardware-sampled **$33 \times 33 \times 33$ `VK_FORMAT_R16G16B16A16_SFLOAT` 3D LUT** (`sampler3D` with hardware trilinear interpolation, ~288 KB VRAM, cached by profile MD5 pair). The compositor shader samples `texture(lut3d, rgb * (32.0/33.0) + (0.5/33.0))` in a single GPU texture fetch—**zero CPU pixel conversion overhead**.
4. **Night Shift / True Tone & `CGSetDisplayTransferByTable`:**
   - Implemented as a final per-display post-pass in `SLVulkanCompositor` (or 1D 256/1024-entry `sampler1D` RGB gamma ramp texture + 3×3 white-point adaptation matrix derived from Correlated Color Temperature `2700K..6500K` via Planckian locus + Bradford matrix). Calling `CGSetDisplayTransferByTable` updates the display's 1D LUT texture atomically without re-rasterizing any client windows.

### 2.2 Multi-Monitor Mixed-HiDPI Virtual Desktop

1. **Global Logical-Point Coordinate Space:**
   - macOS represents the virtual desktop in **logical points** (`CGPoint`/`CGRect`), decoupled from physical pixels.
   - The **primary display** (carrying the default menu bar origin) has logical origin `(0, 0)` with bounds `(0, 0, W_0 / s_0, H_0 / s_0)`.
   - **Secondary displays** sit at arbitrary signed logical offsets `(ox_i, oy_i)` (e.g., `(-1920, 0)` to the left of primary, or `(1280, 0)` to the right of a `2x` `2560×1600` Retina primary).
   - Each display $i \in [0, N-1]$ owns an independent `CGDirectDisplayID`, `backingScaleFactor` $s_i \in \{1.0, 2.0\}$ (auto-detected from EDID physical width/height DPI $\ge 180\text{ PPI}$ or explicit mode flag, overridable per display), `CGDisplayMode` list, `CGColorSpaceRef`, and VirtIO-GPU `scanout_id` $i$.
2. **Dynamic `NSWindow` Backing Store Transitions (`1x` ↔ `2x` Drag):**
   - A window's **owning screen** is the display containing the largest intersection area of `[window frame]` (tie-breaking to the display containing the cursor during active drag).
   - When the owning screen changes from display $A$ ($s_A = 1.0$) to display $B$ ($s_B = 2.0$):
     1. `SkyLightServer` sends a targeted per-window `CA_MSG_WIN_BACKING_CHANGED` event carrying `{ new_display_id, new_scale, new_colorspace_md5 }`.
     2. `NSWindow` updates its cached `_backingScaleFactor` and `_screen`, reallocates its backing `IOSurface` at `(logical_w * s_B, logical_h * s_B)` tagged with display $B$'s `kIOSurfaceColorSpace`, triggers `viewDidChangeBackingProperties` across its `NSView` hierarchy, marks all views dirty, and posts `NSWindowDidChangeBackingPropertiesNotification` (with `NSBackingPropertyOldScaleFactorKey` and `NSBackingPropertyOldColorSpaceKey`) + `NSWindowDidChangeScreenNotification`.
     3. **Zero-torn-frame handoff:** `SkyLightServer` continues compositing the previous `IOSurface` (scaled smoothly by GPU bilinear/Lanczos sampling) until the client commits the new `2x` `IOSurface` atomically via `SLSSetWindowSurface` + `SLSFlushWindow`.
3. **Straddling-Window Multi-Scanout Compositing:**
   - When a window spans across the seam between a `2x` Retina primary (`(0,0)–(1280,800)` logical, `2560×1600` physical) and a `1x` external secondary (`(1280,0)–(3200,1080)` logical, `1920×1080` physical):
     - `SLVulkanCompositor` runs one render pass **per active scanout $i$** into scanout $i$'s dedicated swapchain `VkImage` (`w_i × h_i` physical pixels).
     - For each visible window intersecting display $i$'s logical rect, the vertex transform maps window logical rect $(x_w - ox_i, y_w - oy_i, w_w, h_w) \times s_i$ into scanout $i$'s physical viewport, sampling the window's single `IOSurface` with GPU linear filtering (`2x`→`1x` clean hardware downscale on the `1x` monitor; `1x`→`2x` crisp upscale until ownership flips) AND applying display $i$'s own color-space transform in the fragment shader.
     - Hardware cursor plane (`VIRTIO_GPU_CMD_MOVE_CURSOR`) is updated exclusively on the scanout currently containing `(cursor_x, cursor_y)` and hidden on all other scanouts.

### 2.3 macOS-Grade HID, Pointer Acceleration, Inertial Trackpad & `CGEventTap`

1. **Unified `hidd` (`IOHIDEventSystem`) Processing Pipeline:**
   - Raw kernel drivers (`IOVirtIOHID`, `EdenXHCIHID`, `ApplePS2Controller`, bare-metal I2C/SPI trackpads) publish normalized `IOHIDEvent` packets into lock-free `IOSharedDataQueue` rings.
   - `eden-hidd` drains all queues on a dedicated real-time-priority thread, runs device-class filters (**Pointer Acceleration**, **Scroll & Inertial Momentum**, **Multi-Touch Gesture & Palm Rejection**, **Keyboard Repeat & Layout State**), and forwards enriched events to `SkyLightServer`.
2. **macOS Non-Linear Pointer Acceleration Curve:**
   - Raw 1:1 mouse movement feels sluggish across wide multi-monitor desktops at high speed and jittery on 1-pixel UI targets at low speed. macOS solves this with a smooth, monotonically increasing **velocity-dependent gain curve** $G(v)$ (where $v = \frac{\sqrt{\Delta x^2 + \Delta y^2}}{\Delta t}$ in normalized device counts/ms, normalized by device DPI / 1000 CPI):
     $$G(v) = G_{\min} + (G_{\max} - G_{\min}) \cdot \left(1 - \frac{1}{1 + (v / v_0)^{\alpha}}\right)$$
     with user-configurable `HIDMouseAcceleration` parameter $p \in [0.0, 3.0]$ scaling $G_{\max}$ (default $p = 0.875$: $G_{\min} \approx 0.45$ for sub-pixel precision below $v < 0.08\text{ counts/ms}$, smooth knee around $v_0 \approx 0.65\text{ counts/ms}$, $\alpha \approx 1.8$, plateauing at $G_{\max} \approx 2.8\text{–}3.6\times$ for fast cross-monitor flicks; $p = 0.0$ disables acceleration for raw gaming/CAD input).
   - **Sub-Pixel Remainder Accumulation:** `hidd` retains floating-point fractional remainders `(rem_x, rem_y)` across packets so slow micro-movements never truncate to zero.
3. **High-Resolution Smooth Scroll & Inertial Momentum (`momentumPhase`):**
   - **Active Scroll Phase:** Precision trackpads and high-resolution mouse wheels (`REL_WHEEL_HI_RES`, 120 units/detent) emit `hasPreciseScrollingDeltas = YES` with `phase = NSEventPhaseBegan` → `NSEventPhaseChanged` → `NSEventPhaseEnded` (applying `com.apple.swipescrolldirection` natural-scroll inversion in `hidd`).
   - **Inertial Decay Curve (The #1 Driver of macOS "Silky" Feel):**
     - During `Changed`, `hidd` tracks an exponentially weighted moving average (EWMA) velocity $\vec{v}_0$ over the last 40–60 ms of finger contact.
     - Upon finger lift (`NSEventPhaseEnded`), if $\|\vec{v}_0\| > v_{\text{thresh}}$ (e.g., `15 pt/s`), `hidd` starts a display-synced 60/120 Hz momentum timer (`dispatch_source` / `mach_wait_until`) emitting `NSEventTypeScrollWheel` with `phase = NSEventPhaseNone` and `momentumPhase = NSEventPhaseBegan` → `Changed` → `Ended`:
       $$\vec{v}(t) = \vec{v}_0 \cdot e^{-t / \tau}, \qquad \Delta\vec{s}(t_k) = \vec{v}(t_k)\cdot \Delta t_k$$
       where $\tau \approx 0.325\text{ s}$ (matching Apple's `UIScrollViewDecelerationRateNormal` $0.998^{\text{ms}} \implies \tau = -1 / (1000 \ln 0.998) \approx 0.50\text{ s}$ for long flicks, blended to $0.32\text{ s}$ for medium flicks), terminating cleanly with `momentumPhase = NSEventPhaseEnded` once $\|\vec{v}(t)\| < 0.5\text{ pt/frame}$.
     - **Instant Tap-to-Stop Cancellation:** The instant any finger touches the trackpad (`contact_count > 0`) or a mouse button/key is pressed while momentum is active, `hidd` immediately cancels the timer and emits a single `momentumPhase = NSEventPhaseCancelled` event—zero "runaway scroll" when catching a page mid-glide.
4. **Multi-Touch Gestures & Palm Rejection:**
   - **Palm Rejection:** Suppresses touches in left/right edge exclusion zones (10% of pad width) during or within 250 ms of keyboard activity (Disable-While-Typing, DWT) or when reported contact area/major-axis exceeds thumb/palm threshold.
   - **Gesture State Machine (2/3/4-Finger):**
     - **2-Finger Scroll:** Parallel motion (`dot(d1, d2) > 0.7`, centroid delta exceeds deadzone).
     - **2-Finger Pinch (`NSEventTypeMagnify`):** Inter-finger distance ratio change $\Delta m = \frac{d_k - d_{k-1}}{d_{k-1}}$ once $|\sum \Delta m| > 0.03$, emitting `NSEventPhaseBegan`/`Changed`/`Ended` → `NSResponder -magnifyWithEvent:`.
     - **2-Finger Twist (`NSEventTypeRotate`):** Inter-finger angle delta $\Delta \theta = \operatorname{atan2}(\Delta y, \Delta x)$ in degrees (counter-clockwise positive per AppKit spec) once $|\sum \Delta \theta| > 4^\circ$ → `NSResponder -rotateWithEvent:`.
     - **2-Finger Double-Tap (`NSEventTypeSmartMagnify`):** → `NSResponder -smartMagnifyWithEvent:`.
     - **3-Finger / 4-Finger Swipe (`NSEventTypeSwipe` & System Gestures):** 3-finger horizontal swipe emits `swipeWithEvent:` (Back/Forward in browsers/Finder) or switches Spaces; 3/4-finger swipe up/down triggers Mission Control / App Exposé inside `SkyLightServer`.
     - **Tap-to-Click:** Single finger down+up within `< 180 ms` and `< 2 mm` travel synthesizes left-click; 2-finger tap synthesizes right-click.
5. **International Keyboard Layouts & Dead Keys (`UCKeyTranslate` / `TIS`):**
   - Maps physical USB HID / evdev scan codes through XKB keymaps (`libxkbcommon`, supporting US, UK, DE, FR, ES, JP, Colemak, Dvorak, etc.) and XKB compose tables (`xkb_compose_state`) to maintain real `deadKeyState` across keystrokes (e.g., `Option+e` followed by `e` → `é`), feeding `UCKeyTranslate`, `CGEventKeyboardGetUnicodeString`, and `NSEvent -characters` / `-charactersIgnoringModifiers`.
6. **`CGEventTapCreate` / `CGEventPost` (Honoring EdenOS FREEDOM Policy):**
   - `SkyLightServer` maintains an ordered list of active taps at `kCGHIDEventTap` (pre-window-routing), `kCGSessionEventTap` (post-hotkey, pre-app), and `kCGAnnotatedSessionEventTap` (post-hit-test), supporting both `kCGEventTapOptionListenOnly` (non-blocking async Mach send) and `kCGEventTapOptionDefault` (synchronous filter with 1.0 s `SLSGetEventTapTimeout()` watchdog that auto-disables hung taps with `kCGEventTapDisabledByTimeout` so a buggy client can never freeze the desktop).
   - **Zero TCC / Accessibility Nag Blocks:** Per EdenOS's FREEDOM policy, any user process calling `CGEventTapCreate` or `CGEventPost` succeeds immediately without modal Privacy/Accessibility permission popups, enabling Rectangle, Karabiner-style remappers, Vim-mode tools, and automated QA harnesses out of the box.

---

## 3. Upstream-First Evaluation (Permissive Licenses ONLY — Zero GPL)

### 3.1 Color Management & EDID Parsing

| Library | Version / License | Capabilities & Technical Fit | Verdict |
|---|---|---|---|
| **`LittleCMS 2` (`mm2/Little-CMS`)** | `2.19` / `2.20` — **MIT** | Full ISO 15076-1 / **ICC v2 + v4.4** implementation (`mft1`/`mft2`/`mAB `/`mBA `, Lab, XYZ, CMYK, Display P3, Rec.2020, `cicp`, abstract & device-link chains, black-point compensation, Bradford chromatic adaptation, unbounded FP32/FP16, thread-safe `cmsContext`, `fast_float` plugin, clean C99 with zero external deps, ~500 KB compiled). Exports exact 3×3 matrices or samples arbitrary $N^3$ 3D LUTs directly into Vulkan `VK_FORMAT_R16G16B16A16_SFLOAT` textures. | **RECOMMENDED** — Replaces hand-rolled `ColorSyncICC.c` + `ColorSyncTransform.c` core. |
| **`skcms`** (Google Skia) | Rolling — **BSD-3-Clause** | Fast SIMD RGB/CMYK ICC parser, but **lacks ICC v4 `mAB `/`mBA ` multi-process element completeness, device-link/abstract profile creation, ICC profile serialization/MD5, and black-point compensation APIs** needed for full `ColorSync.framework` parity. | **REJECTED** (Too narrow for full `ColorSync.framework` API) |
| **`qcms`** (Mozilla) | Rolling — **MIT** | Lightweight browser-oriented CMM; lacks full ICC v4 writing/verification, multi-profile chaining, and unbounded HDR float pipelines. | **REJECTED** (Superseded by `lcms2`) |
| **`libdisplay-info`** (`emersion/libdisplay-info`) | `0.3.0` — **MIT** | Industry-standard, fuzzed C library (used by Wayland `wlroots`, `KWin`, `Weston`, `Mesa`) parsing **EDID 1.3/1.4, CTA-861-H (HDR static metadata, colorimetry, BT.2020/P3), and DisplayID 2.0**. Extracts manufacturer PNP ID, monitor name, serial, physical size (mm), chromaticity primaries & white point, gamma, and detailed timings. Zero runtime deps (`hwdata` PNP table is build-time only). | **RECOMMENDED** — Drives `NSScreen` localized name, DPI/HiDPI auto-detection, and EDID-derived `CGColorSpace`. |

### 3.2 HID, Pointer Acceleration, Gestures & Keyboard Layouts

| Library / Approach | Version / License | Technical Evaluation | Verdict |
|---|---|---|---|
| **Native `eden-hidd` + Ported `libinput` Math/FSMs** | `libinput` — **MIT**; `eden-hidd` — **MPL-2.0** | Direct porting of full `libinput` is messy because `libinput` is tightly coupled to Linux `libevdev`, `libudev`, `/dev/input/event*` epoll loops, and systemd/seatd. **However**, `libinput`'s core algorithms (`filter-mouse.c`, `evdev-mt-touchpad-gestures.c`, `evdev-mt-touchpad-tap.c`, palm-rejection DWT heuristics) are clean, MIT-licensed, self-contained C state machines (~2,500 LOC total). Extracting and adapting those state machines directly into `eden-hidd` (feeding off `IOHIDEventService` `IOSharedDataQueue`) gives battle-tested palm rejection, tap-to-click, and 2/3/4-finger gesture accuracy with **zero Linux `udev`/`evdev` emulation debt**. | **RECOMMENDED** (Native `eden-hidd` + MIT-derived accel/gesture/palm FSMs) |
| **`libxkbcommon`** (`xkbcommon/libxkbcommon`) | `1.13.1` — **MIT** | Pure C library (zero X11/Wayland runtime dependency when built with `-Denable-x11=false -Denable-wayland=false`) implementing full XKB keymap compilation, modifier/group state tracking, Unicode keysym translation, and **dead-key compose tables (`xkb_compose_table` / `xkb_compose_state`)**. Pairs with `xkeyboard-config` data (`MIT`) to power `UCKeyTranslate`, `TISCopyCurrentKeyboardLayoutInputSource`, and `CGEventKeyboardGetUnicodeString` across 100+ international layouts. | **RECOMMENDED** — Replaces US-QWERTY lookup table in `CoreServices.c:32-99`. |
| **USB HID Multitouch (Microsoft PTP + Apple Magic Trackpad) & VirtIO-Input MT/Hi-Res Wheel** | Native `MPL-2.0` (`EdenXHCIHID.cpp`, `EdenVirtIOHID.cpp`) | Extend `EdenXHCIHID.cpp`'s existing HID report descriptor parser (`:203-312`) to recognize Usage Page `0x0D` (Digitizer: `0x05` Touch Pad, `0x22` Finger, `0x42` Tip Switch, `0x51` Contact ID, `0x54` Contact Count, `0x48/0x49` Width/Height) + Consumer Page `0x0C:0x0238` (`AC Pan` horizontal scroll) + Apple Vendor Page `0xFF00` Magic Trackpad reports. Extend `EdenVirtIOHID.cpp` to handle `REL_WHEEL` (`0x08`), `REL_HWHEEL` (`0x06`), `REL_WHEEL_HI_RES` (`0x0b`), `REL_HWHEEL_HI_RES` (`0x0c`), and Linux MT Type B slots (`ABS_MT_SLOT` `0x2f`, `ABS_MT_TRACKING_ID` `0x39`, `ABS_MT_POSITION_X/Y` `0x35/0x36`), plus interrupt-driven virtqueue completion (replacing the 100 Hz poll timer). | **RECOMMENDED** — Works identically on QEMU `arm64` + `amd64` and real USB/laptop hardware. |

### 3.3 Multi-Monitor Hardware Portability (QEMU + Bare Metal)

- **QEMU Dual/Quad-Monitor (`arm64` HVF & `amd64` TCG/KVM):** QEMU's `virtio-gpu-pci` and `virtio-gpu-gl-pci` natively support `max_outputs=2` (up to `16`) and per-scanout EDID blobs (`edid=on`, `xres`, `yres`). `IOVirtIOGPU` already reads `fNumScanouts` (`:250-252`) and implements `setScanoutBlob(scanoutId, ...)` (`:2299-2326`), making multi-scanout enablement a clean extension rather than a rewrite.
- **Bare-Metal Portability:** Abstracting per-display scanouts in `SkyLightServer` behind a `sl_display_output_t` struct (`display_id`, `scanout_id`, `logical_rect`, `pixel_w/h`, `backing_scale`, `edid_bytes`, `cg_colorspace`, `vk_swapchain`, `gamma_lut_tex`) allows `IOVirtIOGPU`, UEFI GOP single-display fallback, and future bare-metal DRM/KMS (`RADV`/`ANV`/`Honeykrisp`) outputs to plug into the exact same compositor and `NSScreen` pipeline.

---

## 4. Concrete, Phased Implementation Blueprint & Disjoint Work Packages

### 4.1 End-to-End Architecture Diagrams

#### (A) Multi-Monitor Mixed-HiDPI & ColorSync Wide-Gamut Pipeline
```
  [Hardware / QEMU]
   IOVirtIOGPU (max_outputs=2..4, GET_DISPLAY_INFO, GET_EDID[0..N-1], EVENT_DISPLAY hot-plug)
        │
        ▼ (EDID 1.4 / DisplayID 2.0 blobs + per-scanout modes)
  [libdisplay-info (MIT)] ──► Per-Display Model: { displayID, logicalRect, pixelSize,
        │                                          scale (1x/2x), primaries/whitepoint, name }
        ▼
  [ColorSync.framework + LittleCMS 2 (MIT)]
   • Parses ICC v2/v4.4 & PNG iCCP/cICP / JPEG APP2 (ImageIO)
   • Generates per-display ICC profile from EDID primaries & gamma
   • Compiles (Window CS → Display_i CS) into:
       ├─ Fast Path: EOTF enum + Bradford 3×3 linear matrix UBO
       └─ LUT Path:  33×33×33 FP16 3D LUT (cached by MD5 pair)
   • Night Shift / CGSetDisplayTransferByTable → 1D RGB LUT + White-Point 3×3 matrix
        │
        ▼
  [SkyLightServer / SLVulkanCompositor (P8-GPU-4)]
   • Per-scanout Vulkan render pass (i = 0..N-1):
       1. Clip visible windows to display_i logical bounds
       2. Sample window IOSurface (GPU linear filter for straddling 1x↔2x seams)
       3. Fragment shader: Unpremul → Src EOTF → 3×3/3D-LUT → Linear Blend/Blur → Dst OETF → Night Shift
       4. Present scanout_i via SET_SCANOUT_BLOB + hardware MOVE_CURSOR on active scanout only
        │
        ▼ (Mach: CA_MSG_WIN_BACKING_CHANGED on 1x↔2x screen transition)
  [AppKit: NSScreen / NSWindow / NSView]
   • Per-display [NSScreen screens], backingScaleFactor, colorSpace, localizedName
   • Reallocates IOSurface at new scale/CS → fires NSWindowDidChangeBackingPropertiesNotification
```

#### (B) `IOHIDSystem`, Inertial Trackpad, International Layouts & `CGEventTap` Pipeline
```
  [Kernel HID Drivers (Interrupt-Driven → IOSharedDataQueue)]
   ├─ EdenVirtIOHID.cpp  (EV_KEY, EV_REL incl. REL_WHEEL_HI_RES/HWHEEL, EV_ABS + ABS_MT_* slots)
   ├─ EdenXHCIHID.cpp    (USB Keyboard, Mouse + AC Pan, Digitizer/PTP Multitouch, Apple Trackpad)
   └─ ApplePS2Controller (PS/2 Keyboard & IntelliMouse/Trackpad)
        │
        ▼
  [CoreServices / hidd (eden-hidd, MPL-2.0 + MIT accel/gesture/palm FSMs)]
   ├─ Pointer Filter:   macOS piecewise/sigmoid velocity curve + sub-pixel accumulator
   ├─ Scroll Engine:    Natural scroll + high-res deltas + 60/120Hz exponential-decay momentum
   │                    (NSEventPhaseBegan→Changed→Ended + momentumPhase + instant tap-to-stop)
   ├─ Gesture Engine:   Palm rejection (DWT + edge zone), tap-to-click, 2F pinch/rotate, 3F/4F swipe
   └─ Keyboard Engine:  libxkbcommon (MIT) keymap + dead-key compose (UCKeyTranslate / TIS)
        │
        ▼ (Mach: com.apple.iohideventsystem)
  [SkyLightServer Event Router & CGEventTap Pipeline]
   ├─ Stage 1: kCGHIDEventTap        (Global taps, 1.0s watchdog, FREEDOM policy: zero TCC nags)
   ├─ Stage 2: Global Hotkeys & 3F/4F System Gestures (Cmd+Tab, Mission Control, Expose)
   ├─ Stage 3: kCGSessionEventTap    (Session taps + CGEventPost synthetic injection)
   └─ Stage 4: Hit-Test across Multi-Monitor Virtual Desktop → Annotated Tap → Client Event Port
        │
        ▼
  [CoreGraphics CGEvent + AppKit NSEvent / NSWindow / NSResponder]
   • CGEventTapCreate/Enable/Post, CGEventSource*State, CGEventKeyboardGetUnicodeString
   • NSEvent: hasPreciseScrollingDeltas, phase, momentumPhase, magnification, rotation
   • NSWindow.sendEvent: → NSResponder magnifyWithEvent: / rotateWithEvent: / swipeWithEvent:
```

### 4.2 Complete Upstream Dependency & SPDX License Audit

| Dependency | Version | Upstream Source | SPDX License | Vendoring Target | Duplicate Check (`Libraries/` & `contrib/`) |
|---|---|---|---|---|---|
| **`LittleCMS 2` (`lcms2`)** | `2.19` / `2.20` | `github.com/mm2/Little-CMS` | **MIT** | `contrib/lcms2/` | Verified absent from `Libraries/` and `contrib/` |
| **`libdisplay-info`** | `0.3.0` | `gitlab.freedesktop.org/emersion/libdisplay-info` | **MIT** | `contrib/libdisplay-info/` | Verified absent from `Libraries/` and `contrib/` |
| **`libxkbcommon`** | `1.13.1` | `github.com/xkbcommon/libxkbcommon` | **MIT** | `contrib/libxkbcommon/` | Verified absent from `Libraries/` and `contrib/` |
| **`xkeyboard-config`** (keymap data) | `2.43+` | `gitlab.freedesktop.org/xkeyboard-config/xkeyboard-config` | **MIT** | `contrib/xkeyboard-config/` | Verified absent from `Libraries/` and `contrib/` |
| **`libinput` accel/gesture/palm FSM extracts** | `1.27+` | `gitlab.freedesktop.org/libinput/libinput` | **MIT** | `Kernel/Extensions/IOHIDFamily/hidd/` | Clean MIT attribution header; zero `libudev`/`libevdev` pulled in |
| **EdenOS native glue** | — | In-tree | **MPL-2.0** | `Frameworks/*`, `CoreServices/*`, `Kernel/Extensions/*` | Existing project license |

**License Audit Result:** 100% permissive (`MIT` + `MPL-2.0`). Zero `GPL`, zero `LGPL`, zero `AGPL`, zero proprietary Apple code, zero duplicate vendoring.

### 4.3 Proposed Strictly Disjoint Work Packages (`P8-UX-1..4`)

| WP ID | Title | Owned Paths (Strictly Disjoint) | Dependencies | Key Deliverables (Dual-Arch `arm64` + `amd64`) |
|---|---|---|---|---|
| **`P8-UX-1`** | **ColorSync `lcms2` Engine, ImageIO `cICP` & CoreGraphics Color Fixes** | `contrib/lcms2/*`, `Frameworks/ColorSync/*`, `Frameworks/CoreGraphics/{CGColorSpace.m,CGColorConversionInfo.m,CGDirectDisplay.m}`, `Frameworks/Onyx2D/O2ColorSpace.m`, `Frameworks/ImageIO/CGImageSource.m` | None | Vendor `lcms2` (`MIT`); replace `ColorSyncICC.c`/`ColorSyncTransform.c` internals (fixing `mft2`, v4 `mAB `/`mBA `, `ARGB` alpha offset, BPC, Bradford adaptation, FP16/10-bit, profile MD5); add 3×3 matrix & 33³ FP16 3D LUT export API; implement `CGColorConversionInfoConvertData`, `CGDisplayCopyColorSpace`, and fix `CGSetDisplayTransferByTable` UAF/pointer bugs; remove 256-entry `O2ColorSpace` cap; add PNG `cICP` decode in `CGImageSource.m`. |
| **`P8-UX-2`** | **Multi-Monitor `IOVirtIOGPU` Scanouts, `libdisplay-info` EDID & Mixed-HiDPI Compositor** | `contrib/libdisplay-info/*`, `Kernel/Extensions/IOVirtIOGPU/*`, `Frameworks/SkyLight/*`, `CoreServices/SkyLightServer/{CARenderServerCore.c,SLVulkanCompositor.*,SkyLightServer.c}` (display/color-shader sections), `Frameworks/AppKit/{NSScreen.m,NSWindow.m,NSView.m}` | `P8-UX-1`, `P8-GPU-4` (or CPU fallback) | Vendor `libdisplay-info` (`MIT`); upgrade `IOVirtIOGPU` to multi-scanout (`max_outputs=2..4`), per-scanout EDID, `VIRTIO_GPU_EVENT_DISPLAY` hot-plug, and per-scanout hardware cursor; add multi-display logical desktop (`sl_display_output_t[]`), per-display `backing_scale` + `CGColorSpace`, linear-light Vulkan color-management shader (3×3 + 33³ 3D LUT + Night Shift 1D LUT), and straddling-window clipping; wire `[NSScreen screens]`, EDID names/DPI, `NSWindow.colorSpace`, and live `NSWindowDidChangeBackingPropertiesNotification` / `NSWindowDidChangeScreenNotification` on `1x`↔`2x` drag. |
| **`P8-UX-3`** | **Interrupt-Driven Multitouch/Hi-Res HID, `eden-hidd` Accel/Inertia/Gestures & `libxkbcommon`** | `contrib/libxkbcommon/*`, `contrib/xkeyboard-config/*`, `Kernel/Extensions/EdenVirtIOHID/*`, `Kernel/Extensions/EdenXHCIPort/EdenXHCIHID.cpp`, `Kernel/Extensions/IOHIDFamily/hidd/*`, `Frameworks/CoreServices/CoreServices.c`, `Frameworks/Carbon/Carbon.c` | None (parallel with `P8-UX-1`) | Switch `EdenVirtIOHID` to interrupt-driven completion + add `REL_WHEEL`/`HWHEEL`/`REL_WHEEL_HI_RES` + `ABS_MT_*` Type B slots; add USB HID Digitizer/PTP multitouch & `AC Pan` to `EdenXHCIHID.cpp`; add macOS velocity-dependent pointer acceleration + sub-pixel accumulator, 60/120 Hz exponential-decay inertial scroll + tap-to-stop, and MIT-derived palm-rejection + 2F/3F/4F gesture FSMs to `eden-hidd`; wire `libxkbcommon` (`MIT`) behind `UCKeyTranslate` and `TISInputSource` for international layouts & dead keys. |
| **`P8-UX-4`** | **`CGEventTap`, Multi-Touch `NSEvent` Dispatch & Gesture AppKit Wiring** | `Frameworks/CoreGraphics/CGEvent.m`, `Frameworks/AppKit/NSEvent.subproj/*`, `Frameworks/AppKit/NSResponder.m`, `CoreServices/SkyLightServer/SkyLightServer.c` (event-router / tap hook) | `P8-UX-3` | Implement `CGEventTapCreate`/`Enable`/`Post` + `CGEventPost` + `CGEventSource*State` + `CGEventKeyboardGetUnicodeString` in `SkyLightServer` & `CGEvent.m` (1.0 s timeout watchdog, zero TCC/Accessibility nag blocks); route `kIOHIDEventTypeScroll`, `Zoom`, `Rotation`, and `NavigationSwipe` in `SkyLightServer.c`; populate `NSEvent` `hasPreciseScrollingDeltas`, `phase`, `momentumPhase`, `magnification`, `rotation`, and dispatch `magnifyWithEvent:` / `rotateWithEvent:` / `swipeWithEvent:` / `smartMagnifyWithEvent:` through `NSWindow.sendEvent:` → `NSResponder`. |

### 4.4 Dual-Arch (`arm64` + `amd64`) Verification Gates & Measurable Pass Criteria

1. **`HB-P8-colorsync-gamut-gate.sh` (`P8-UX-1`, `arm64` + `amd64`):**
   - Runs a ColorSync conformance suite comparing EdenOS `ColorSyncTransformConvert` and `CGColorConversionInfoConvertData` against pre-recorded macOS host `ColorSync` golden vectors across sRGB ↔ Display P3, AdobeRGB, Rec.2020, CMYK `mAB ` v4 CLUT, `ARGB` premultiplied-first, and FP16 extended linear.
   - **Pass Criteria:** Maximum CIE $\Delta E_{2000} < 0.5$ across all 24 Macbeth ColorChecker + wide-gamut P3 primaries vs. macOS host `ColorSync`; PNG `cICP` Display P3 + HDR PQ encode→decode round-trip preserves exact `CGColorSpace` name; `CGSetDisplayTransferByTable` passes ASan/UBSan with 0 UAF/memory errors; `FAILS=0` on both `arm64` and `amd64`.
2. **`HB-P8-multimonitor-hidpi-gate.sh` (`P8-UX-2`, `arm64` + `amd64`):**
   - Boots QEMU with `-device virtio-gpu-pci,max_outputs=2,edid=on` configuring Display 0 (`2560×1600`, `2x` Retina, Display P3) and Display 1 (`1920×1080`, `1x`, sRGB) side-by-side. Launches an AppKit test window on Display 0, programmatically drags it across the seam onto Display 1 (capturing a straddling midpoint frame) and back.
   - **Pass Criteria:** `[NSScreen screens].count == 2` with distinct EDID names, `backingScaleFactor` (`2.0` vs `1.0`), and `CGColorSpace`; straddling frame renders cleanly on both scanouts with 0 torn/black frames; `NSWindowDidChangeBackingPropertiesNotification` and `NSWindowDidChangeScreenNotification` fire with exact old/new scale and color space; Display P3 red `(1,0,0)` on Display 0 converts cleanly into sRGB gamut on Display 1 in GPU shader with 0 CPU conversion stalls; `FAILS=0` on both `arm64` and `amd64`.
3. **`HB-P8-hid-gestures-eventtap-gate.sh` (`P8-UX-3` + `P8-UX-4`, `arm64` + `amd64`):**
   - Injects synthetic `IOHIDEvent` streams (relative mouse sweeps at slow/fast velocities, 2-finger scroll flick + mid-momentum finger touch, 2-finger pinch & twist, dead-key sequence `Option+e` + `e` under `US`/`DE` layouts) and installs a `kCGHIDEventTap` filter + `CGEventPost` injector.
   - **Pass Criteria:** Pointer acceleration gain ratio $G(v_{\text{fast}}) / G(v_{\text{slow}}) \ge 3.0$ with zero sub-pixel drift; inertial scroll emits `NSEventPhaseBegan` → `Changed` → `Ended` followed by monotonically decaying `momentumPhase` deltas matching $e^{-t/\tau}$ within $\pm 5\%$ and cancels within `< 20 ms` on tap-to-stop (`NSEventPhaseCancelled`); `magnifyWithEvent:` and `rotateWithEvent:` deliver exact cumulative scale/angle to `NSView`; `UCKeyTranslate` outputs `é` (`U+00E9`) on dead-key compose; `CGEventTapCreate` intercepts, mutates, and drops events with zero TCC prompts and auto-disables a deliberately hung tap after `1.0 s`; `FAILS=0` on both `arm64` and `amd64`.
