---
name: windowserver-compositing
description: Clean-room facts for WindowServer region serialization, blur, shadows, software and GL compositing
metadata:
  type: spec
---

# WindowServer compositing, region, blur and shadow — clean-room spec

Facts only. No implementation code, pseudocode, copied comments, internal names or code-structure description.

## Sources and evidence

Source copy: `/Users/ariya/eden-os/WindowServer` (pearOS-bsd WindowServer drop, no `.git` history; each file identified below by its own SHA-256). Only the files below and the headers they need were read. `glass_gpu.c` was not read. The glass portions of `blur.c` and `compositor_gl.c` were excluded and nothing from them is used here.

| Source file | SHA-256 |
|---|---|
| `WindowServer/src/blur.c` | `a767ca77bb1ec2126fe549d95fda5c256188fc82656ad3e6fc04aec2c3f869a0` |
| `WindowServer/src/region.c` | `662b614126960b528fcd38e9026bec9394165ad3d09b7ff97022b43141262485` |
| `WindowServer/src/shadow.c` | `362ad5bd767f01006764f67098e087582b1222553077a3db8c5f7563cbd71832` |
| `WindowServer/src/compositor_sw.c` | `53dcd91eef0a77e3aa2ad9247b6f9fb476ceb21e8f0064291a6316e82480b60c` |
| `WindowServer/src/compositor_gl.c` | `3811b6ea13dd4c3054a7a804748394dc0c7c546a3a1d982e4aea6ffb867adce0` |

Headers and design note consulted (hashes recorded for traceability):

| File | SHA-256 |
|---|---|
| `WindowServer/include/ws.h` | `2bf699a95e2d8b441ca0b84e4dbb85642738c3cbff0aa85c0852768a522bbc33` |
| `WindowServer/include/ws_region.h` | `339cdf92618baf94af18ba112acae149b3ab9d4f7aabb7c7001871e4f5490996` |
| `WindowServer/include/ws_buffer.h` | `26f5f1434298af9e982a7c35286d3a0da74ab941063e0aac84f227fb99bf7021` |
| `WindowServer/include/ws_gl.h` | `092debf6f1773f596cdc313561fc07868cbf091092f15f3615fd3c32247e3208` |
| `WindowServer/include/ws_backend.h` | `34f203d1450696de29910cde49d42da7e616699ec00081d9b938529bde94ba13` |
| `WindowServer/include/ca_scene.h` | `e2920901ca1418c2eddd2ef1d72023768b9fa4523e8db4e63aa191f32b7ac72d` |
| `WindowServer/docs/DESIGN.md` | `28e731262085b1f0123e7702e346c434d7d08de39c2cec4269fee0b7f8dd3df1` |

Evidence tags used on facts:

- `[S]` deterministic source constant, formula or edge case; required behavior, read directly from the hashed source.
- `[H]` independently confirmed by our own probe on the macOS host on 2026-12-25: macOS 26.0 (25A354), arm64.
- `INFO_NEEDED` unproven on this host and not to be implemented as an established macOS fact until checked. The graphical session was locked (`CGSessionScreenIsLocked=1`); screen capture and live window pixel capture returned black/zero. Probe log: `/Users/ariya/eden-os/build/evidence/windowserver-compositing-host-probe.log` (external, not committed).

---

## 1. Region serialization

### 1.1 Wire framing `[S][H]`

- Unit: a stream of little-endian 32-bit signed words (host probe confirmed little-endian word order; source copies native 32-bit words). Coordinates and sizes are signed 32-bit integers, so negative coordinates are valid (`[H]` negative rectangle `-20,-5` width `10`, height `10` serialised as `ffffffec, fffffffb, ...`).
- Header: word 0 = `0x80000000`; word 1 = version `2`.
- Empty region: `[0x80000000, 2, 0x7fffffff]`, exactly 12 bytes. `[H]` four-byte word 2 `0x7fffffff`.
- Non-empty region: after the header comes a starting y coordinate, then repeated bands. A band is: rectangle-pair count `C`, then `(C-2)/2` pairs `(x0, x1)` with `x0 < x1`, then the next band's start y, or `0x7fffffff` to end. The end marker is written with count `2`: `2, 0x7fffffff`. `[S]`
- Serialized examples confirmed by host probe `[H]`: one rectangle `(0,0,10,10)` = 9 words / 36 bytes; two adjacent x rectangles `(0,0,10,10)+(10,0,10,10)` merge to the same 9 words; a vertical touch `(0,0,10,10)+(0,10,10,10)` also merges to one 36-byte band; a 10-pixel horizontal gap produces two x pairs in one band (11 words / 44 bytes); two stacked overlapping bands produce 13 words / 52 bytes; three-band scatter produces 17 words / 68 bytes.

### 1.2 Parsing rules and edge cases `[S]`

- Reject when byte length is less than 12 or not a multiple of 4.
- Reject when word 0 is not `0x80000000` or word 1 is not `2`.
- If word 2 is `0x7fffffff`: valid empty region only when the stream is exactly 3 words; any extra word is rejected. Host probe confirms a 3-word empty stream is accepted and malformed forms are rejected (`[H]`).
- For each band: count must be at least 2 and even; count-1 words must remain after the count; `y` must strictly increase (`next y > y`); each `x1 > x0`.
- A band with count 2 and end marker terminates the stream and must reach the end of the byte buffer; trailing bytes are rejected. A count-2 band with a non-end y is an empty band that only advances y; it does not add rectangles, and a region that ends with zero rectangles is rejected.
- Parsed zero-size or malformed rectangles are rejected; rectangle dimensions in output are `(x1 - x0)` and `(next y - y)`.
- Output on success: a list of rectangles expanded from each `(x0, x1, y, next y)` run, a rectangle count, and bounds equal to the union: minimum x, minimum y (first start y), maximum x, maximum y (final next y). An empty valid region returns success with zero rectangles, no rectangle list, and zero bounds.
- Source cap: parsing stops and reports failure if the number of produced rectangles would exceed 4096. `[S]` Host probe of `CGRegionCreateWithBytes` measured a different input-size ceiling: one band with 510 x-runs (1027 words, 4108 bytes) accepted, while 511 x-runs (1029 words, 4116 bytes) rejected; `INFO_NEEDED` whether the 4096 cap or this ~510-run ceiling is the real macOS general limit (sources tried: CoreGraphics region byte import on one band).

### 1.3 Serialising rules and edge cases `[S][H]`

- Input: a list of rectangles with signed integer coordinates and sizes. Rectangles with non-positive width or height are ignored. If no rectangle remains, output is the 12-byte empty region. Probe confirms a zero-size rectangle serialises to 12 bytes `[H]`.
- Collect all unique y boundaries from each live rectangle's top y and bottom y, sorted ascending.
- For each vertical slab `[y_k, y_{k+1})`, take every live rectangle covering the whole slab, form its x interval `[x, x+w)`, sort by start x, and merge intervals that overlap or touch (`next x0 <= current x1`). Result is a sorted list of disjoint x runs.
- Empty slabs are skipped. Consecutive slabs with identical x-run lists are merged into one band; a new band starts only when the x-run list changes. Each band records its start y, run count `C = 2 + 2R`, the `R` x pairs, and the next boundary y; the final band is followed by count `2` and `0x7fffffff`.
- Serialisation writes nothing and returns 0 if the supplied byte capacity is too small for any word. It has no explicit 4096-rectangle output cap. `[S]`
- Host probe confirmed the above merging and slab behaviour on adjacent, touching, gapped, overlapping, multi-band and scattered rectangle unions, and round-tripped serialised bytes back to identical bytes `[H]`.
- Round-trip input bytes for a multi-band region produce the same band decomposition; malformed samples rejected by host probe included 13-byte length, 8-byte length, odd count, count larger than remaining words, non-increasing y, `x1 <= x0`, trailing word after terminator, and missing end marker `[H]`.

### 1.4 Visible meaning `[S][H]`

- The serialised region denotes the point-set union of its input rectangles. Serialisation is canonical band-compressed output: horizontal touching/overlap merged, empty slabs omitted, identical consecutive slabs merged. Parsing reconstructs equivalent rectangles within the union; membership order of reconstruction is top-to-bottom bands, left-to-right runs.

---

## 2. Backdrop blur (non-glass portion of `blur.c`)

### 2.1 Inputs, sigma and clipping `[S]`

- Input image: 8-bit BGRA, premultiplied alpha, row stride in bytes, width and height.
- Window-radius conversion: Gaussian sigma = 0.5 × radius (radius in points/pixels). `[S]` The source calls this relation an estimate. `INFO_NEEDED`: exact WindowServer relation between background-blur radius and Gaussian sigma on this macOS host (sources tried: CoreGraphics `CGContextSetShadowWithColor` probe measured shadow blur parameter to Gaussian sigma ratio 0.453–0.481 for blur parameters 8, 16, 20, 40 — 3.80, 7.70, 9.40, 18.10 pixels — but that is the CoreGraphics shadow API, not the WindowServer window-background-blur API).
- Blur is a no-op if sigma < 0.3. `[S]`
- Read rectangle is clamped to the image bounds (negative origin shifts width/height; overshoot clipped). Target write rectangle is clamped to image bounds and to the read rectangle's bounds; only the intersection of target write rectangle and clipped read rectangle is replaced. `[S]`

### 2.2 Kernel and arithmetic `[S]`

- Separable approximation of a Gaussian by three successive box blurs on each axis (horizontal then vertical per pass, six 1-D passes total).
- Box widths for sigma with n = 3: ideal width = square root of `12·sigma²/n + 1`. Lower odd width `wl` = largest odd integer not above ideal (if even, subtract 1); upper width `wu = wl + 2`. Count `m = round((12·sigma² - n·wl² - 4·n·wl - 3·n) / (-4·wl - 4))`. The three passes use width `wl` for the first `m` passes and `wu` for the remaining passes. Each pass uses box radius `(width - 1)/2`. `[S]`
- Example from this formula at sigma 14: widths 27, 27, 29 (radii 13, 13, 14). `[S]`
- At the boundary of the read rectangle, samples outside are replaced by the nearest edge pixel (edge replication, no wrap); source pixels outside the read rectangle are not read. `[S]`
- Each 1-D box pass uses a sliding sum per channel and divides by the box width using a 24-bit fixed-point reciprocal: `inv = floor(2^24 / width) + 1`, result = `floor((sum·inv + 2^23) / 2^24)` as an 8-bit channel value. `[S]`
- All four premultiplied BGRA channels are blurred independently and identically. `[S]`
- Pixels outside the write intersection remain unchanged; pixels in the read rectangle but outside the write rectangle are unchanged. `[S]`
- Deterministic result; internal memoisation does not change output pixels. `[S]`

### 2.3 Visible behavior and host checks

- Visual effect: Gaussian-like blur of the backdrop, edges clamped so no dark/transparent bleed comes from beyond the sampled region; only the requested write area changes. `[S]`
- Host probe of CoreGraphics offscreen shadow blur on the same host confirmed a Gaussian half-plane profile with fitted sigma 3.80 / 7.70 / 9.40 / 18.10 px for blur parameters 8 / 16 / 20 / 40 (ratio ~0.47), fitted vertical offset 18 px and fit amplitude ~1.00, residual RMSE ≤ 0.005 in alpha (≈1.3 levels of 255). `[H]`
- `INFO_NEEDED`: direct measurement of live macOS WindowServer backdrop blur kernel/radius on this host (sources tried: graphical capture blocked by locked session; public CoreGraphics shadow blur only confirms the general Gaussian/offset model).

---

## 3. Window shadows (non-glass portion of `shadow.c`)

### 3.1 Source default parameters `[S]` — source marks these as earlier captures/fits, rim values as estimates

| Parameter | Active (`key`) | Inactive (`not key`) |
|---|---|---|
| Gaussian sigma | 19.0 | 19.0 |
| Diffuse density | 0.72 | 0.41 |
| Vertical offset | 19.0 px down | 18.0 px down |
| Outer rim density | 0.95 | 0.95 |
| Outer rim radius | 1.0 | 1.0 |
| Inner rim density | 0.10 | 0.10 |
| Inner rim radius | 1.0 | 1.0 |
| Outer rim colour | black (0) | black (0) |
| Inner rim colour | white | white |

`INFO_NEEDED`: these source default numbers are not confirmed on this host and differ from the AppKit values measured below (§3.2); they are source estimates/fits, not host-verified defaults. Rim values are explicitly called estimates in the source.

### 3.2 macOS 26.0 host measurement of AppKit shadow properties `[H]`

Our host probe intercepted the shadow-property dictionary AppKit sends to the WindowServer when creating windows on macOS 26.0 (25A354), arm64:

| Property (AppKit key) | Titled NSWindow active | Titled NSWindow inactive | Borderless / NSPanel active = inactive | `hasShadow=NO` |
|---|---:|---:|---:|---:|
| Radius (treated as sigma by shadow model) | 20 | 12 | 8 | 0 |
| Density | 0.70 | 0.45 | 0.30 | 0 |
| Vertical offset | 18 | 8 | 4 | 0 |
| Rim density | 0.95 | 0.85 | 0.85 | 0 |
| Rim radius | 2 | 2 | 2 | — |
| Inner-rim density | 0.20 | 0.18 | 0.20 | — |
| Inner-rim radius | 3 | 3 | 3 | — |
| Rim style white (outer) | 0 | 0 | 0 | — |
| Inner-rim style white | 1 | 1 | 1 | — |
| Rim style hard | 1 | 1 | 1 | — |
| Content aware | 1 | 1 | 1 | — |
| Window alpha/density/radius fallback | — | — | — | all zero |

- Also `[H]`: title-bar style mask with resizable/closable sends the same 20/12 active/inactive dictionary as plain titled windows; borderless with shadow enabled and NSPanel send the 8/8, density 0.30, offset 4 dictionary; borderless with `hasShadow=NO` sends one dictionary with density/radius/rim/offset zero.
- `INFO_NEEDED`: live rendered window shadow pixels on this host (sources tried: locked screen; `CGWindowListCreateImage` and `screencapture` returned all-zero images; AppKit payload and offscreen CoreGraphics shadow were measurable). Whether WindowServer applies any further scale/transform to the AppKit `Radius` value before blurring is unproven.

### 3.3 Shadow geometry `[S]`

- Window shape: rounded rectangle of width w, height h, corner radius cr, coverage per pixel = clamp(0.5 − signed distance, 0, 1). Signed distance for point `(x,y)` relative to shape centre with half-extents `(w/2,h/2)` and radius r: let `qx = |x − w/2| − (w/2 − r)`, `qy = |y − h/2| − (h/2 − r)`, `ox = max(qx,0)`, `oy = max(qy,0)`; signed distance = `sqrt(ox² + oy²) + min(max(qx,qy),0) − r`. `[S]`
- Margin around the window: `m = max(floor(2.8·σ), floor(outer-rim radius), floor(inner-rim radius)) + ceil(|vertical offset|) + 1`. Output surface size = `(w + 2·m)` by `(h + 2·m)`; window shape sits at `(m, m)`. `[S]`
- Example source defaults: active margin 73 (surface grows by 146 each dimension; 200×120 window → 346×266), inactive margin 72 (→ 344×264). `[S]`
- Shadow is shifted down by `round(vertical offset)` pixels: the vertical blur is sampled at `y − round(offset)` relative to output row y. Positive offset moves shadow down. `[H]` CoreGraphics offscreen shadow with offset −18 fitted offset 18 px down.
- Shadow is drawn above the window at `(window.x − m, window.y − m)`; the window shape area `w` is cut out of the diffuse/outer-rim contribution and carries the inner rim. `[S]`

### 3.4 Blur masks, rims and pixel formula `[S]`

- Gaussian kernel: weights `exp(−i²/(2σ²))` for integer i from `−floor(2.8σ)` to `+floor(2.8σ)`, normalised to sum 1; separable horizontal then vertical; samples outside the padded plane are zero (no edge clamp). `[S]`
- Let `w` be window coverage (0..1), `s` diffuse shadow mask (Gaussian of window coverage with sigma = shadow sigma), `r` outer-rim mask, `g` inner-rim mask.
- Outer rim mask: Gaussian of window coverage with sigma = outer-rim radius / 2.8. If outer-rim radius <= 1.0, replace it with a crisp 1-pixel ring outside the shape: coverage of the shape expanded by 1 pixel each side (width w+2, height h+2, radius cr+1) minus window coverage, clamped to 0..1.
- Inner rim mask: Gaussian of inverse window coverage (1 − w) with sigma = inner-rim radius / 2.8. If inner-rim radius <= 1.0, replace it with a crisp 1-pixel ring inside the shape: window coverage minus coverage of the shape shrunk by 1 pixel each side (width w−2, height h−2, radius max(cr−1,0)), clamped to 0..1.
- Per-pixel outputs, all premultiplied and computed in 0..1 then quantised to 8-bit by `round(255·v)` with clamp:
  - outer rim amount = `r · outer-rim density · (1 − w)`.
  - diffuse amount = `s · diffuse density · (1 − w) · (1 − outer rim amount)` (outer rim and diffuse do not stack).
  - inner rim amount = `g · inner-rim density · w`.
  - outer rim colour is `(rc,rc,rc,1)` with rc = 1 if outer-rim colour is white, 0 if black, so premultiplied colour contribution is `(rc·rim, rc·rim, rc·rim, rim)`.
  - inner rim colour is white (1,1,1,1), premultiplied contribution `(inner, inner, inner, inner)`.
  - output alpha = `outer rim + inner rim + diffuse`; output BGRA channels = sum of premultiplied colour contributions; all clamped to 0..255.
- Edge cases: window width <= 0, height <= 0, or sigma <= 0 yields no shadow; allocation failure yields no shadow. Small windows must produce the same per-pixel formula; no seams are allowed at any window size. `[S]`
- `INFO_NEEDED`: the exact outer/inner rim compositing formula is not directly verified on this host's live WindowServer pixels (sources tried: locked session prevented window capture; only AppKit parameter payload and generic CoreGraphics shadow profile were measurable). Source states the model is a model of SkyLight's observed shadow output.

### 3.5 Corner-radius measurement from a mask `[S][H]`

- Input: a one-byte-per-pixel coverage mask of width w and height h (row stride w), values 0..255. If mask absent, w < 2, or h < 2, result 0.
- Sum uncovered coverage over the upper-left quadrant: `a = Σ(1 − mask_pixel/255)` for x in `[0, w/2)`, y in `[0, h/2)`.
- Radius = `round(sqrt(a / (1 − π/4)))`, capped at `floor(min(w,h)/2)`.
- Host probe on antialiased CoreGraphics rounded-rect masks confirmed: r=12 in 64×64 → 12; r=10 in 64×64 → 10; r=8 in 40×30 → 8; r=20 in 64×64 → 20; r=0 → 0; r=10 in 16×10 → 5 (capped); invalid width 1 → 0. `[H]`

### 3.6 Menu-bar scrim formula `[S]`

- Default enabled; can be turned on/off. Applies only for vertical coordinate y < 60 px from the top. `[S]`
- Fade: let `t = (y − 6)/54`. If `y <= 6`, fade = 1; if `y >= 60`, fade = 0; otherwise fade = `((1.781·t − 2.781)·t + 0.008)·t + 0.992`.
- Darkening amount: `min(0.64·(luma − 0.392), 0.2235)`, clamped to >= 0, where luma is in 0..1; final amount = fade × amount if both positive, else 0. Same amount is subtracted from all three colour channels.
- Example values from formula: luma 0.588 (150/255) at y=0 → 0.1256, y=60 → 0; luma 0.745 (190/255) at y=0 → 0.2235 (cap); luma 0.392 (100/255) → ~0.0001.
- `INFO_NEEDED`: current-host pixel confirmation of the scrim constants (sources tried: locked session blocks desktop/menu-bar capture; source coefficients come from an earlier host fit).

---

## 4. Software compositor (`compositor_sw.c`)

### 4.1 Surfaces and fill `[S][H]`

- Pixel format everywhere: 32-bit BGRA, premultiplied alpha; row stride = width × 4 bytes. `[S]`
- Fill operation: takes straight red, green, blue in 0..1 and alpha in 0..1, clipped to surface bounds. Each channel is quantised as `clamp(round(v·255), 0, 255)` where `round(x) = floor(x + 0.5)`; stored bytes are B = q(blue·alpha), G = q(green·alpha), R = q(red·alpha), A = q(alpha). Ignored compositor parameter. `[S]`
- Host probe of CoreGraphics 8-bit premultiplied bitmap fill matched the formula byte-for-byte for (0.5,0.2,0.8) at alpha 1/0.5/0.25 and (0.8,0.4,0.1) at alpha 0.665: got (128,51,204,255), (64,26,102,128), (32,13,51,64), (136,68,17,170). `[H]`

### 4.2 Source-over blending `[S]`

- Inputs: destination surface, source surface, destination top-left `(dx,dy)`, opacity in 0..1, clip rectangle. Both surfaces premultiplied BGRA.
- Clip: destination bounds ∩ clip rectangle ∩ source rectangle translated by `(dx,dy)`. GPU-only surfaces with no CPU pixels are skipped.
- Opacity quantised to 8.8 fixed point: `o = floor(opacity·256 + 0.5)`; if `o <= 0` no-op; if `o > 256`, use 256. For opacity < 1, every source channel (including alpha) is scaled `s' = floor(s·o / 256)`.
- For each pixel, if source (scaled) alpha is 0, skip. If source alpha is 255, replace all four destination bytes with source bytes. Otherwise with `inv = 255 − src_alpha`:
  - `div255(t) = floor((t + 1 + floor(t / 256)) / 256)`, which equals floor(t/255) for the used range.
  - each destination channel = clamp(`src_channel + div255(dst_channel·inv)`, 0, 255), for all four B, G, R and A channels.
- Full-opacity fast path (opacity quantised to 256) skips scaling; opaque source pixels copy all four bytes; transparent source pixels skip; translucent pixels use the formula above.
- Source alpha 0/255 and opacity 0/no-op edge cases behave identically for all channels.
- Host probe against CoreGraphics 8-bit bitmap drawing: fill quantisation matched exactly; rounded-rect source-over formula structure matched, but CoreGraphics rounds `t/255` to nearest while this floor formula can differ by 1 on 309 of 363 sampled opaque-destination cases (max delta 1; e.g., destination blue 200, source alpha 35, source blue 0: this formula 172, CoreGraphics 173). CoreGraphics opacity also differs by up to 1 level (e.g., opacity 0.665, source premul 100/50/20/200 over white: floor/8.8 formula gives 189,156,136; CoreGraphics gave 189,155,135). `[H]`
- Alpha channel behavior `[H]`: source-over formula preserves and combines destination alpha; host CoreGraphics confirmed premultiplied source (100,50,20,128) over destination (64,32,16,128) gives (132,66,28,192), matching source formula including alpha. The source compositor writes all four channels.

### 4.3 Copy and PPM output `[S]`

- Copy operation: raw row-wise pixel copy from source rectangle to destination at `(dx,dy)`, clipped to source bounds and destination bounds; no blending, all four bytes copied.
- PPM writer: writes binary P6 header `P6\n<width> <height>\n255\n`, then RGB pixel bytes ignoring alpha (surface order B,G,R,A becomes output order R,G,B); returns result of closing file.

---

## 5. GL compositor (non-glass portion of `compositor_gl.c`)

### 5.1 Frame, format and blending `[S]`

- Target: RGBA8 framebuffer/texture, row 0 at top of screen; coordinate conversion maps top-left pixels to normalized device coordinates with y increasing downward in pixel space.
- Frame start: clear target to desktop colour (RGB 0..1) with alpha 1.0; depth/cull/scissor disabled; premultiplied blending enabled with source factor ONE and destination factor ONE_MINUS_SRC_ALPHA.
- Windows are visited bottom-to-top via server walk; only on-screen windows; after drawing, textures unseen in the frame are deleted; frame ends with `glFinish` and clears server damage. `[S]`
- Window content path: if a registered dma-buf buffer has an imported EGLImage texture, sample it directly; otherwise upload CPU pixels to a per-window RGBA texture (BGRA bytes uploaded as RGBA and swapped in shader). Upload full image on first use/size change/buffer change/full-damage; otherwise upload only damaged rectangle. Cap 192 texture slots per table (windows, shadows, imports); failure to get a slot logs once per kind and draws without that content/shadow (first 20 messages). `[S]`
- Import path requires `EGL_EXT_image_dma_buf_import`, `GL_OES_EGL_image`, and function pointers; import of a dma-buf creates an EGLImage alias, cleanup deletes texture and image. `[S]`
- Target export uses `EGL_MESA_image_dma_buf_export` single-plane query/export. Read-back converts RGBA to BGRA rows. `[S]`

### 5.2 Window fragment behavior `[S]`

- Rounded rectangle signed distance: `p = (uv − 0.5) × size`; `q = |p| − (0.5·size − radius)`; `d = length(max(q,0)) + min(max(q.x,q.y),0) − radius`; coverage = clamp(0.5 − d, 0, 1). Coverage multiplies texture sample.
- Border: if `corner_radius > 0` and no-stroke flag is false, a 1-pixel ring just inside the edge with ring factor `clamp(1 − |d + 0.5|, 0, 1)` adds premultiplied white at 0.2 times ring and cover, blended over the window sample: result = b + c·(1 − b.alpha). `INFO_NEEDED`: the source's claimed earlier host observations (dark fill 42 → 85 on side rows, 102 top row; invisible on light fill; older black 0.16 stroke darkened edge to 214) were not re-probed on this locked host.
- Texture sampling: linear filter, clamp-to-edge. If uploaded as BGRA, sample is swapped to BGRA. Brightness multiplies RGB and clamps each to alpha (`rgb = min(rgb·brightness, alpha)`). Invert replaces RGB with `alpha − rgb` keeping alpha.
- Opacity: final premultiplied output = window colour × cover × window alpha. Window with alpha <= 0 is not drawn.
- Transform: with an affine transform, translation-only (a=1,d=1,b=0,c=0 within 0.001, tx/ty nonzero or small rotation/scale threshold) rounds tx/ty to integer frame offsets; otherwise vertex positions are transformed about rect centre with translation in device pixels. A window considered moved by transform does not draw its shadow at its frame.
- Warp mesh: if present with at least 2×2 control points, each cell is subdivided into 6×6 bilinear pieces, emitted as triangles; destination coordinates map y up, texture coordinates y down.

### 5.3 GL backdrop blur `[S]`

- Triggered before drawing a window if blur radius > 0 and transform is not a non-translation affine; ignored if blur program unavailable. `S`
- Sigma = 0.5 × blur radius; reach = ceil(3·sigma), capped at 45 pixels; tap step 1 pixel; separable 2-pass: horizontal pass into temporary texture over window x-range (clipped to screen) and y-range = window y ± reach (clipped), then vertical pass back into frame over window rect (clipped at screen bottom).
- Each 1-D pass sums taps i = −45..+45, skipping |i| > reach, weight = exp(−i²/(2σ²)), normalised by sum of weights; samples source at `uv + direction·i·step/screen`. Blending is disabled during both passes; program returns to normal window program with blend re-enabled.

### 5.4 GL shadows `[S]`

- Shadow texture is per window, re-uploaded full when generation, width, or height changes; sampled as RGBA with BGRA swap.
- Drawn after the window, above it, at `(shadow_x, shadow_y)` with size of shadow surface, alpha = window alpha, corner radius 0, border 0, only if window has shadow, window alpha > 0, and window is not moved by transform. Missing shadow texture slot skips shadow after logging.
- Shadow surface itself is premultiplied BGRA with the window shape cut out for outer rim/diffuse and inner rim inside the window coverage; normal premultiplied blend applies.

---

## 6. Host-check summary and INFO_NEEDED

Confirmed on macOS 26.0 (25A354), arm64, 2026-12-25, with our own host probes (log path above):

- `[H]` CoreGraphics region serialisation words, band layout, merging/touching rules, empty 12-byte encoding, negative coordinates, malformed rejection, roundtrip; host CGRegionCreateWithBytes single-band ceiling between 510 and 511 runs.
- `[H]` AppKit active/inactive/borderless/panel/hasShadow-off shadow parameter dictionaries sent to WindowServer; active titled values radius 20, density 0.70, offset 18; inactive radius 12, density 0.45, offset 8; rim and inner-rim numbers in §3.2.
- `[H]` CoreGraphics offscreen shadow: Gaussian half-plane falloff with fitted sigma ratios ~0.45–0.48 of blur parameter, offset −18 fitted as 18 px downward, residual RMSE ≤ 0.005 alpha.
- `[H]` CoreGraphics 8-bit fill premultiplication exact; source-over formula structure, 1-LSB rounding differences, alpha-channel preservation (132,66,28,192).
- `[H]` Corner-mask radius formula on antialiased rounded rectangles: 12→12, 10→10, 8→8, 20→20, 0→0, 16×10 r10→5, invalid→0.

Marked `INFO_NEEDED` (not implemented as established macOS fact until probed):

1. Source shadow default values in §3.1: source itself calls rim values estimates and earlier fits; our host AppKit 26.0 probe measured different active/inactive numbers (§3.2). Confirm whether macOS 27 or another style supplies the source's 19/0.72/19 and 19/0.41/18 values; do not use them as host facts on 26.0.
2. Live WindowServer rendered shadow pixel geometry/rim compositing, inner rim, source shadow-layer equivalence and window-opacity interaction: host session locked; window image capture returned all zero.
3. WindowServer backdrop-blur radius-to-sigma relation and exact backdrop kernel on this host: source calls sigma = radius/2 an estimate; public CoreGraphics shadow blur only confirms the general Gaussian/offset model.
4. Menu-bar scrim formula/constants against current host desktop pixels: capture blocked by locked session.
5. GL 1px white 0.2 border appearance and its source-comment macOS measurements: capture blocked by locked session.
6. General macOS region byte-import rectangle ceiling (observed 510 x-runs per band accepted, 511 rejected) versus source cap 4096 rectangles.
7. Whether `WindowShadowRadius` AppKit value is applied directly as Gaussian sigma by WindowServer, or scaled further before rendering, on this host (AppKit payload and offscreen CG shadow only).

---

## 7. Comparison with EdenOS `track/ref-upgrade` at `d40bc1a31`

Reference: EdenOS commit `d40bc1a3134347fc6b420cc8d8dd35a6535bd50d` (`[SKYLIGHT] Port reference compositor arithmetic and shadow model (P1-LIVE-80)`), files `CoreServices/SkyLightServer/CARenderServerCore.c/.h`, `SLBackdropBlur.c/.h`, `include/eden/HarmonyMetrics.h`, `Frameworks/SkyLight/SkyLight.c`, `CoreServices/SkyLightServer/SkyLightServer.c`. Statuses compare each fact in this spec with what that commit does on `track/ref-upgrade`; measured numbers come from host probes of both implementations unless noted.

### 7.1 Region facts

| Fact | Status | EdenOS `track/ref-upgrade` d40bc1a31 and measurements |
|---|---|---|
| R1 header magic `0x80000000`, version 2, terminator `0x7fffffff`, empty 12 bytes, little-endian signed words | different | Same 3-word header and 12-byte empty encoding in single-rect serializer; multi-band wire encoding is missing: serialiser collapses any region to bounds one-rect sequence `[magic,2,y0,4,x0,x1,y1,2,END]` (host examples 36 bytes for any nonempty vs source/host 36/44/52/68 depending on shape). |
| R2 band layout with y, count, x-runs, next y; canonical merging of touching/overlapping x and identical adjacent slabs | missing | No banded multi-run/multi-band serialisation; bounds-only one rectangle. Host CGRegion outputs with 2–3 bands (52/68 bytes) cannot be produced or parsed by ref-upgrade paths. |
| R3 parse validation (length multiple of 4, magic/version, count parity/size, y increasing, x0<x1, exact terminator, trailing bytes) | missing | Server region-from-message path checks only `magic==0x80000000` and message OOL size ≥36, then reads words 2,4,5,6; no version/count/run/termination validation. Malformed host CGRegion rejected cases are not rejected by that parser. |
| R4 parsed rectangle list/bounds and 4096-rect cap | different | Ref-upgrade region representation uses rectangle list with arbitrary count and no 4096 cap observed; host CGRegionCreateWithBytes measured accepted 510 runs/band (4108-byte payload) and rejected 511 runs/band (4116 bytes); source cap 4096 is absent in ref-upgrade. |
| R5 serialise ignores non-positive rectangles and returns 0 on insufficient capacity | different | Ref-upgrade serialiser returns 0 only if capacity <3 words (empty) or <9 words (nonempty); does not filter/merge arbitrary rectangle lists and uses bounds for multi-rect. |
| R6 round-trip and structural equality of multi-band region | missing | Ref-upgrade roundtrip only one-rect/bounds; multi-band structural equality absent. |

### 7.2 Blur facts

| Fact | Status | EdenOS `track/ref-upgrade` d40bc1a31 and measurements |
|---|---|---|
| B1 sigma = 0.5 × radius; no-op sigma < 0.3; read/write clipping | different | Ref-upgrade blur uses radius (clamped `2..64` × scale) with 4× downsampling and box radius `round(blur_r·0.22)` per pass, not direct sigma = radius/2. On a 0→255 vertical step with preset radius 28, tint 0, dark mode: 10–90 % transition width measured ≈58 px (x≈34 to x≈92) vs source formula sigma 14, three box widths [27,27,29] transition width 36 px (x 46 to 82). Ref-upgrade blur is also OFF by default (environment opt-in); source has no off switch. |
| B2 three box passes per axis, widths-from-Gaussian construction, fixed-point division, edge replication | different | Ref-upgrade uses 2-pass separable box blur per axis (H,V,H,V) after 4× box downsample of RGB; for radius 28 the quarter-resolution box radius is round(28·0.22) = 6, box width 13 quarter-res pixels (≈52 full-res px) applied twice per axis, vs source widths [27,27,29] full-res for sigma 14. Edge clamping exists in both (source at supplied read rect; ref-upgrade padded ROI clamped to framebuffer). |
| B3 blur all four premultiplied BGRA channels | different | Ref-upgrade downsample and blur use packed RGB (3 bytes/px), discarding alpha; final scene blend is straight-color tint over framebuffer. Source blurs premultiplied B,G,R,A together. |
| B4 only write intersection replaced; no tint/rounded-corner mask in blur | different | Ref-upgrade writes AA SDF-clipped rounded rectangle and applies material tint/saturation/dark or light calibration; no plain 4-channel blur-only mode. Measured menu material 4-px checkerboard 20/240 center became 196/198/200 from input 20 (tint+saturation included); full-screen preset corner pixel altered by SDF coverage. Source blur leaves all pixels outside write intersection untouched and has no tint or SDF clip. |
| B5 deterministic visible result despite internal caching | same | Both give deterministic output; ref-upgrade adds 16-slot LRU cache (16 MB cap, sampled ROI hash) vs source 24-slot cache with pixel hash; not visible when caches miss/hit. |
| B6 host check blur radius/sigma relation | different | Host CoreGraphics shadow measured sigma/blur 0.453–0.481 (3.80/7.70/9.40/18.10 at blur 8/16/20/40); ref-upgrade effective width for radius 28 is ~1.6× source sigma=14; direct WindowServer backdrop relation remains INFO_NEEDED. |

### 7.3 Shadow facts

Active defaults comparison (source §3.1 vs macOS 26.0 host probe §3.2 vs EdenOS ref-upgrade defaults read from its shadow-parameter query):

| Fact | Status | Ref-upgrade value / measured detail |
|---|---|---|
| S1a active sigma | same | Source 19; ref-upgrade 19.0; host AppKit measured 20. |
| S1b active density | different | Source 0.72; ref-upgrade 0.665; host AppKit 0.70. |
| S1c active vertical offset | different | Source 19 px; ref-upgrade 18 px; host AppKit 18. |
| S1d active rim density | different | Source 0.95; ref-upgrade 0.450; host AppKit 0.95. |
| S1e active rim radius | different | Source 1.0 (crisp ring path); ref-upgrade 3.0; host AppKit 2. |
| S1f active inner-rim density | different | Source 0.10; ref-upgrade 0.550; host AppKit 0.20. |
| S1g active inner-rim radius | different | Source 1.0; ref-upgrade 2.0; host AppKit 3. |
| S1h active rim colours (black outer, white inner) | same | Source outer black/inner white; ref-upgrade `0x000000`/`0xFFFFFF`; host AppKit rimStyleWhite=0, innerStyleWhite=1. |
| S1i inactive sigma | different | Source 19; ref-upgrade 7.0; host AppKit 12. |
| S1j inactive density | different | Source 0.41; ref-upgrade 0.390; host AppKit 0.45. |
| S1k inactive vertical offset | different | Source 18 px; ref-upgrade 7 px; host AppKit 8. |
| S1l inactive rim density | different | Source 0.95; ref-upgrade 0.280; host AppKit 0.85. |
| S1m inactive rim radius | different | Source 1.0; ref-upgrade 2.0; host AppKit 2. |
| S1n inactive inner-rim density | different | Source 0.10; ref-upgrade 0.300; host AppKit 0.18. |
| S1o inactive inner-rim radius | different | Source 1.0; ref-upgrade 1.5; host AppKit 3. |
| S2 host AppKit hard/white/content-aware flags and borderless/panel variants | missing | Ref-upgrade defaults only cover sigma/density/offset/rim and inner-rim fields and rim colours; no default content-aware/hard flags, no borderless/panel 8/8 density .30/offset4 preset, no dynamic AppKit dictionary path. |
| S3a padding/margins | different | Source pad active 73 / inactive 72 (surface 346×266 / 344×264 for 200×120 window). Ref-upgrade margins active l/r61, top61, bottom79; inactive l/r26, top26, bottom33; active at scale2 l/r122, top122, bottom158. `radius` values measured 53 (active1), 19 (inactive1), 106 (active2), 0 (sigma0/negative), 358 (sigma200 clamped to 128). |
| S3b shadow shifted down by rounded vertical offset | same | Both shift down by rounded/lround offset; host CoreGraphics fitted down 18 px for offset −18. Ref-upgrade uses `oy` directly in SDF sample shift; direction same. |
| S3c shadow cut out of window shape; inner rim inside; drawn above window | same | Both compute window coverage and suppress diffuse/outer rim inside shape while adding inner rim; both draw shadow above window content. |
| S3d shadow layer opacity follows window alpha | different | Source GL draws shadow with window alpha (measured shadow layer alpha at y205 ≈0.555; at window alpha 0.5 it becomes ≈0.277, gray ≈92 over gray 128). Ref-upgrade active shadow measured gray 64 at y205 and 89 at y220 for both window_alpha 1.0 and 0.5 — outer shadow does not scale with window alpha, only `W` inside coverage changes. |
| S4a shadow kernel Gaussian of shape shifted down | different | Source uses separable truncated discrete Gaussian `exp(−i²/(2σ²))` radius floor(2.8σ), zero outside its padded plane; ref-upgrade evaluates an analytic complementary-error-function falloff `0.5·erfc(SDF/(σ√2))` per sample on SDF distance. Host CG shadow profile fitted Gaussian RMSE ≤0.005 alpha (sigma 3.80…18.10 for blur 8…40); straight-edge equivalent, rounded-corner shape differs in computation. |
| S4b outer rim mask: Gaussian sigma rim_radius/2.8 or crisp 1-px ring when radius ≤1 | different | Ref-upgrade uses linear falloff `clamp(1 − d/rim_radius,0,1)` for d>0 on SDF distance, radius 3/2 px; no Gaussian ring or crisp 1-px ring. |
| S4c inner rim mask: Gaussian of inverse coverage sigma inner_radius/2.8 or crisp 1-px ring when radius ≤1 | different | Ref-upgrade uses linear falloff `clamp(1 + d/inner_radius,0,1)·coverage` for d<0, radii 2/1.5 px; no blur of inverse mask nor crisp ring. |
| S4d rim/diffuse non-stacking `(1 − rim)` factor | same | Formula identical: diffuse multiplied by (1 − outer rim amount). |
| S4e outer rim colour boolean vs arbitrary RGB; inner white | different | Source outer rim only black/white and inner always white; ref-upgrade supports 24-bit outer and inner colours, default black/white; flags can disable rim/inner rim. |
| S4f 8-bit quantisation round to nearest clamp | same | Both round/cap to 0..255. |
| S6 maximum sigma cap and pixel scale multiplier | different | Source has no maximum-sigma clamp and no scale parameter; ref-upgrade clamps effective sigma to 128 px (`sigma 200 → margin 358`, active at scale 2 → margin 106) and scales offsets/radii; source margin scales directly with sigma/offset. |
| S7 corner-radius from mask formula | missing | No equivalent corner-mask area formula found in ref-upgrade region/compositor files; host probe confirmed source formula values 12→12, 10→10, 8→8, 20→20, 0→0, 16×10 r10→5. |
| S8 menu-bar scrim formula | missing | No equivalent formula in ref-upgrade region/compositor files; host visual verification blocked by locked session. |

Rendered shadow profile measured on host for the same 200×120 window at (100,80), corner 10, on gray 128, bottom centre x=200 rows y=200..245 step 5 (lower value = darker shadow; gray 128 = no shadow):

- Active (`window_alpha=1`): source shadow generator `2,57,65,75,84,94,102,110,116,120`; EdenOS ref-upgrade `36,64,72,80,89,98,106,112,117,121`.
- Inactive: source `4,88,93,98,104,109,114,118,121,123`; EdenOS ref-upgrade `68,98,112,122,126,128,128,128,128,128` (inactive tail ends much earlier because sigma 7 vs source 19; host AppKit inactive radius 12 in between).
- Top centre y=79 down step 5: source active `5,118,122,124,126,127,128,128,128,128`; ref-upgrade active `71,118,122,124,125,126,127,128,128,128`.
- Left centre y=140 x=99 down step 5: source active `4,92,101,109,115,119,123,125`; ref-upgrade active `82,117,124,127,128,128,128,128` (outer-rim/falloff difference visible at first 5 pixels).
- Note: source defaults are estimates, not host-verified; host AppKit 26.0 parameters are in §3.2.

### 7.4 Software compositor facts

| Fact | Status | EdenOS `track/ref-upgrade` d40bc1a31 and measurements |
|---|---|---|
| C1 BGRA premultiplied 8-bit, stride w×4, fill quantisation q(v·255) | same | Same format and same round/clamp premultiplication (`clamp_u8(v*255+0.5)` for RGB×alpha); host CoreGraphics fill matched exact bytes for 4 tested colours. |
| C2a source-over RGB formula with exact floor div255 and 8.8 opacity | same | Ref-upgrade uses identical `(t+1+(t>>8))>>8` divide-by-255 and 8.8 opacity (`lroundf(opacity*256)` clamped 0..256); measured opacity values 0→0, .25→64, .5→128, .665→170, .75→192, 1→256, 2→256, −1→0; div255(44000)=172, div255(65025)=255. Host CoreGraphics rounding differs by ≤1 on 309/363 samples. |
| C2b destination alpha preserved/combined by source-over | different | Source formula updates all four channels; host CoreGraphics preserves alpha (measured premul (100,50,20,128) over (64,32,16,128) → (132,66,28,192)). Ref-upgrade source-over path forces output alpha byte to 255 for every pixel and ignores destination alpha. |
| C2c opacity 0/skip, alpha 0 skip, alpha 255 copy, clipping and saturation edges | same | Same rules in ref-upgrade (opacity 0 returns dst, source alpha 0 skip, alpha 255 copies RGB/opaque, add saturates 255, clipping to destination/source). Ref-upgrade adds force-opaque flag for opaque windows and 2-/3-layer span kernels. |
| C3 raw copy and PPM output | missing | No equivalent raw clipped four-channel copy or P6 PPM writer found in ref-upgrade SkyLightServer; blit paths apply alpha rounding/force-opaque/rounded clip. |

### 7.5 GL compositor facts

| Fact | Status | EdenOS `track/ref-upgrade` d40bc1a31 and measurements |
|---|---|---|
| G1 RGBA8 target, premult blend ONE/ONE_MINUS_SRC_ALPHA, clear opaque desktop, bottom-to-top, glFinish, 192 texture slots, dma-buf import/export | missing | Ref-upgrade compositor in scope is CPU BGRA software; no EGL/GLES2 target, FBO, EGLImage dma-buf import or 192-slot GL texture table in these files. Premultiplied source-over concept is same (see C2). GL path itself is FreeBSD-targeted and not host-runnable on macOS. |
| G2a SDF rounded-rect clip coverage clamp(0.5−d) | same | Ref-upgrade uses identical rounded-rect SDF and coverage clamp in blit and backdrop corner bands; corner-mask LUTs also pre-baked with same formula. |
| G2b 1-px white 0.2 inner border ring | different | Ref-upgrade draws separate specular rim: measured/source constants dark focused top 0.34, side 0.18, outer hairline 0.46; light focused top 0.72, side 0.42, outer 0.18; nonfocused dark .20/.11/.30, light .48/.28/.12; width 1.0 px at 1×, 1.5 px at ≥1.5× Retina. Source GL border is white 0.2 fixed 1-px ring; host visual comparison INFO_NEEDED (locked screen). |
| G2c brightness clamp to alpha, CIColorInvert (alpha−rgb), opacity multiply, BGRA swap | missing | No brightness, invert, or BGRA-swap shader path found in ref-upgrade SkyLightServer; CPU blit does not implement these filters. |
| G2d transform translation/affine and 6×6 mesh warp | missing | No window transform or warp mesh handling found in ref-upgrade compositor files. |
| G3 separable 45-tap Gaussian backdrop blur, sigma=radius/2, reach ≤45, horizontal full ±reach then vertical window rect | different | Ref-upgrade blur is 4× downsampled 2-pass box RGB with tint/saturation (see B1–B4); no 45-tap separable Gaussian, no full-res RGBA blur, no cast to 45-px reach; measured effective edge width ~58 px vs source Gaussian sigma 14 width 36 px at radius 28 preset. |
| G4 shadow texture drawn above window with window alpha, skipped on transformed window; texture refresh on generation/size | different | Ref-upgrade draws analytic SDF/erf shadow directly per dirty pixel above window; texture upload/cache and skip-on-transform absent because transforms absent. Shadow order above window same; window-alpha behavior differs (measured shadow unchanged at alpha 0.5: gray 64 both, vs source layer scaling). |
| G5 damage-only window texture upload, eviction of unseen textures, read-back RGBA→BGRA | missing | No GL texture upload/damage/eviction or RGBA→BGRA read-back path in ref-upgrade SkyLightServer; CPU path reads IOSurface/backing directly. |

### 7.6 Largest visible differences first

1. **Shadow defaults and shape**: inactive shadow uses sigma 7 / density 0.39 / offset 7 in ref-upgrade vs source 19/0.41/18 and host AppKit 12/0.45/8; active density/offset/rims also differ (source 0.72/19; ref-upgrade 0.665/18; host 0.70/18). Rendered bottom-edge profile differs substantially (active gray row values source 2,57,65,75… vs ref-upgrade 36,64,72,80…; inactive source 4,88,93,98… vs ref-upgrade 68,98,112,122,126,128…). Also ref-upgrade outer shadow does not scale with window alpha (64 at alpha 1 and 0.5; source scales layer by window alpha).
2. **Backdrop blur**: ref-upgrade downsampled RGB 2-pass box blur + material tint/saturation, OFF by default, effectively wider than source's full-res premultiplied 3-pass Gaussian approximation (radius 28 step transition ~58 px vs 36 px); source has no tint/saturation/off switch and blurs alpha.
3. **Outer/inner rim appearance**: source crisp 1-px 0.95-density black outer ring + blurred/1-px white inner rim; ref-upgrade linear falloff rims with density 0.45/0.28 and radii 3/2 px active, 2/1.5 inactive; source GL border white 0.2 vs ref-upgrade specular rim top/side/outer alphas.
4. **Region serialisation**: ref-upgrade handles only bounds/one rectangle; multi-band canonical region wire format, validation and slab merging missing; host cap 510 runs/band observed vs source 4096 cap.
5. **Alpha handling in compositing/shadow**: ref-upgrade forces opaque output alpha 255 and ignores destination alpha (source preserves/combines; host CG example (132,66,28,192)); shadow outer alpha independent of window alpha.
6. **GL-specific features missing in ref-upgrade**: EGL/GLES2 render target, dma-buf import/export, 192-slot texture cache, brightness/invert filters, transforms, warp meshes, 45-tap separable Gaussian blur, border white 0.2.
7. **Source menu-bar scrim and mask-radius helper missing in ref-upgrade**; scrim host pixels remain INFO_NEEDED due locked session.
8. **Software source-over arithmetic**: floor divide-by-255 matched ref-upgrade exactly (same as source); host CoreGraphics differs by ≤1 LSB on many samples due rounding; ref-upgrade keeps source floor formula.
