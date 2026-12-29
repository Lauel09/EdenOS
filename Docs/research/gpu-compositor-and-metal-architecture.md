<!-- SPDX-License-Identifier: MPL-2.0 -->
# Historical Research Note: macOS Graphics Architecture & Blur/Vulkan Math

> **Superseded as design and plan by [`Docs/design/graphics-stack.md`](../design/graphics-stack.md).**
>
> The original Phase-8 current-state audit, Clang-based MSL proposal, WP1–WP4 rollout plan, and decision matrix in this file were overtaken by `main` (`P8-GPU-1`..`P8-GPU-4` landed) and by `Docs/design/graphics-stack.md` (which adopts `darlinghq/mslc` for runtime MSL, adds `EdenGPUCore` / `SLDisplayBackend`, defers CPU frame-rate limits to measurement, and sequences PR 1–14 across `#447`–`#451`). Those outdated sections were removed so there is only one authoritative answer in the tree.
>
> What remains below is non-conflicting reference material: macOS `WindowServer` / `Metal` invariants, Dual-Kawase blur math, and permissive license audit notes.

---

## 1. Apple/macOS Graphics Invariants

### 1.1 `WindowServer` / `CoreAnimation` (`CARenderServer`) GPU Pipeline

macOS achieves tear-free compositing with translucent frosted-glass windows (`NSVisualEffectView`) through five invariants:

1. **Zero-Copy `IOSurface` -> GPU Texture Binding:** Every client window (`NSWindow` backing store, `CAMetalLayer` drawable, `CGL` offscreen buffer, `VideoToolbox` decoded frame) lives in a kernel-managed `IOSurface` backed by GPU-accessible pages. The app renders directly into that `IOSurface` and passes a Mach port + damage rect + fence to the compositor, which samples the same backing without CPU pixel copies.
2. **Dirty-Rect GPU Compositing:** The compositor maintains a damage union across visible layers and clips rendering to dirty rects, expanding intermediate backdrop reads by the blur halo radius `R` for intersecting `NSVisualEffectView` regions while keeping final output tightly scissored.
3. **Hardware Dual-Kawase Backdrop Blur:** Replace multi-pass full-resolution Gaussian blur with a 2-stage Dual-Kawase pyramid (hardware bilinear downsample chain + tent-filter upsample chain):
   - **Downsample (half-res -> quarter-res):** 5-tap bilinear downsample:
     $$C_{\text{down}}(u,v) = \frac{1}{2} C(u,v) + \frac{1}{8}\sum_{s_x, s_y \in \{\pm 1\}} C(u + s_x \Delta x, v + s_y \Delta y)$$
   - **Upsample (quarter-res -> half-res):** 8-tap tent filter (4 cardinal taps at weight `1/12`, 4 diagonal taps at weight `1/6`), fused with saturation (`sat = 1.8` Light / `1.6` Dark) and material tint in the composite pass.
   - **Halo expansion:** For `k = 3` levels, expand intermediate backdrop reads by `H = 2^k * 2 = 16` logical px (`32` physical px at `2x`).
4. **Premultiplied Alpha & Color Space Management:** `IOSurface`s carry premultiplied BGRA8 (`VK_FORMAT_B8G8R8A8_UNORM` / `SRGB`) or 10-bit/FP16 for Display P3 / EDR. Blending uses premultiplied `SrcOver` (`VK_BLEND_FACTOR_ONE`, `VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA`).
5. **Hardware Cursor Plane & VBlank Pacing:** Cursor motion updates an independent hardware cursor plane decoupled from compositor damage, and `CVDisplayLink` / `CADisplayLink` pace off display present/VBlank retirement.

### 1.2 Analytical SDF Rounded-Corner Window, Shadow & Rim Math

In the GPU composite pass, evaluate the signed distance field per window in physical pixels:

$$d(p) = \|\max(|p| - b, 0)\|_2 + \min(\max(p_x - b_x, p_y - b_y), 0) - r$$

Use `smoothstep(0.5, -0.5, d)` for analytical 1 px anti-aliasing, approximate the two-layer drop shadow over `d(p)`, and composite the 1 px outer hairline and 1 px inner specular rim with premultiplied `SrcOver`.

### 1.3 `Metal.framework` Binary Compatibility & Coordinate Conventions

Shipping macOS apps require both precompiled `.metallib` (`AIR` LLVM bitcode, translated by Darling `Iridium`) and runtime MSL (`newLibraryWithSource:`, compiled by `darlinghq/mslc`; see `Docs/design/graphics-stack.md`).

Key Metal -> Vulkan 1.3 conventions:
- **NDC Y-Axis:** Metal NDC is Y-up (`-1` bottom, `+1` top); Vulkan is Y-down. Use core Vulkan 1.1+ negative viewport height (`viewport.y = height; viewport.height = -height;`) with matching `VkFrontFace` handling so no shader Y-flip rewrites are needed.
- **Depth Range:** Both Metal and Vulkan use `[0.0, 1.0]`.
- **2D Texture Origin:** Both Metal and Vulkan use top-left `(0, 0)`.
- **Resource Bindings:** Metal flat stage slots (`buffer(0..30)`, `texture(0..127)`, `sampler(0..15)`) map to Vulkan descriptor sets; `set*Bytes:` maps to push constants or ring-buffered dynamic UBOs; argument buffers map to descriptor indexing + `VK_KHR_buffer_device_address`.

---

## 2. Permissive License Notes (Rejected Candidates)

The active upstream sources and pinned commits live in `Docs/design/graphics-stack.md`. The following candidates were evaluated and **rejected**:
- **VirtIO-GPU `VirGL` (`CAPSET_VIRGL=1/2`):** OpenGL-only, no Vulkan support (superseded by Venus + Zink).
- **VirtIO-GPU DRM Native Context:** Couples guest to Linux host DRM drivers; unavailable on macOS hosts.
- **Apple `Metal Shader Converter` (`metal-irconverter`):** Proprietary SLA and wrong direction (DXIL -> AIR).
- **`steelbrain/metal2vulkan`:** GPL-2.0+ / LGPL-3.0+ (incompatible with EdenOS license policy).
- **`DXMT` `airconv`:** Wrong direction (DXBC/DXIL -> AIR) and post-v0.80 license change.
- **`Naga` / `SPIRV-Cross` / `Tint`:** Output-only for MSL; none implement an MSL input frontend.
- **`Skia` / `Zink/GLES` for `SkyLightServer`:** Unnecessary bloat or extra translation layer compared to a direct Vulkan compositor backend.
