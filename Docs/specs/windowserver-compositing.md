---
name: windowserver-compositing
description: Host-probed clean-room facts for WindowServer region serialization, shadows, backdrop blur, menu bar and compositing
metadata:
  type: spec
---

# WindowServer compositing, region, shadow and blur — clean-room spec

Only facts confirmed by our own probes on the macOS host are recorded here. Anything not probed is listed as `INFO_NEEDED` with no source values or formulas. Every `[H]` fact below is reproduced by a probe in the evidence log.

Colour-space note: the main display's colour space is `kCGColorSpaceROMMRGB`. WindowServer blends in the display space, and our captures were converted to sRGB. Therefore every captured sRGB pixel value and every fitted D derived from captured pixels in this spec is distorted by that display→sRGB conversion and must not be implemented as a required parameter. Sent radius (as sigma, in points), density and vertical offset are used as sent; see §2.2 and the conversion probe.

## Sources and evidence

Source files read (each identified by its SHA-256):

| Source file | SHA-256 |
|---|---|
| `WindowServer/src/blur.c` | `a767ca77bb1ec2126fe549d95fda5c256188fc82656ad3e6fc04aec2c3f869a0` |
| `WindowServer/src/region.c` | `662b614126960b528fcd38e9026bec9394165ad3d09b7ff97022b43141262485` |
| `WindowServer/src/shadow.c` | `362ad5bd767f01006764f67098e087582b1222553077a3db8c5f7563cbd71832` |
| `WindowServer/src/compositor_sw.c` | `53dcd91eef0a77e3aa2ad9247b6f9fb476ceb21e8f0064291a6316e82480b60c` |
| `WindowServer/src/compositor_gl.c` | `3811b6ea13dd4c3054a7a804748394dc0c7c546a3a1d982e4aea6ffb867adce0` |

Host evidence (2026-12-25):

- Combined probe log: `/Users/ariya/eden-os/build/evidence/windowserver-compositing-probe.log`
- Raw probe outputs: `/Users/ariya/eden-os/build/evidence/windowserver-compositing-raw/`
- Probe sources: `/Users/ariya/eden-os/build/evidence/windowserver-compositing-src/`

Host: macOS 26.0 (25A354), arm64. Session unlocked (`CGSSessionScreenIsLocked` absent, console session). Main display: 1920×1080 points, backing scale 2.0 (2 physical pixels per point). Only 2× measurements were available; no 1× display measurement was taken. Screen recording permission was not requested. Captures contain only our own test windows and our own plain background; the menu-bar probe captured only the top 50-point strip of our own full-screen solid test window behind the system menu bar. Test windows were closed when each probe exited.

All pixel values below are 8-bit sRGB values from captures converted to sRGB, unless stated otherwise. "pt" means screen points; "px" means physical pixels at 2×.

---

## 1. Region serialization `[H]`

Probe: CoreGraphics region API (`CGRegionCreateWithRect`, `CGRegionCreateUnionWithRegion`, `CGRegionCreateWithBytes`, `CGRegionGetDataBytePtr`, `CGRegionGetDataLength`).

### 1.1 Header and empty region

- The stream is little-endian 32-bit words; coordinates are signed 32-bit, so negative coordinates are accepted. Probe: rectangle `(-20,-5,10,10)` serialized with signed words `ffffffec fffffffb ...` and parsed successfully.
- Word 0 = `0x80000000`, word 1 = `2`.
- Empty region = exactly three words / 12 bytes: `80000000 2 7fffffff`.
- A zero-size rectangle `(0,0,0,0)` serializes to the same 12-byte empty stream. A 3-word empty stream parses successfully.
- Non-empty stream layout: after the header comes a starting y, then repeated bands. A band carries a count, zero or more `(x0,x1)` pairs, and the next y. The stream ends with count `2` and next y `0x7fffffff`.
- An empty band has count `2`: it carries no x pairs and only advances y to the next band's start y.

### 1.2 Measured encodings

Hex words are shown little-endian as 32-bit integers.

| Input rectangles | Output bytes | Exact words |
|---|---:|---|
| `(0,0,10,10)` | 36 | `80000000 2 0 4 0 10 10 2 7fffffff` |
| `(0,0,10,10)` + `(10,0,10,10)` (adjacent x) | 36 | `80000000 2 0 4 0 20 10 2 7fffffff` |
| `(0,0,10,10)` + `(0,10,10,10)` (vertical touch) | 36 | `80000000 2 0 4 0 10 20 2 7fffffff` |
| `(0,0,10,10)` + `(0,5,20,10)` (overlap) | 52 | `80000000 2 0 4 0 10 5 4 0 20 15 2 7fffffff` |
| `(0,0,10,10)` + `(20,0,10,10)` (horizontal gap 10) | 44 | `80000000 2 0 6 0 10 20 30 10 2 7fffffff` |
| `(0,0,10,10)` + `(0,20,10,10)` (vertical gap 10, empty band) | 60 | `80000000 2 0 4 0 10 10 2 20 4 0 10 30 2 7fffffff` |

- **Vertical gap correction:** the 60-byte stream above contains an empty band `2 20` between the `0..10` band and the `20..30` band. Empty vertical gaps are therefore not omitted from the wire stream. The union of `(0,0,10,10)` and `(0,20,10,10)` and the explicit 60-byte stream both produced the exact words above; parsing the explicit stream returned the same 60 bytes.
- Scattered rectangles `(20,10,10,10)`, `(0,0,10,10)`, `(5,20,10,10)` produced 68 bytes: `80000000 2 0 4 0 10 10 4 20 30 20 4 5 15 30 2 7fffffff`.
- Overlapping `(0,0,10,10)` + `(5,5,10,10)` produced 68 bytes: `80000000 2 0 4 0 10 5 4 0 15 10 4 5 15 15 2 7fffffff`.
- Reverse-order input still produced sorted bands; identical consecutive y-slabs were merged; touching/overlapping x intervals were merged into one run.

### 1.3 Parsing acceptance and rejection

- Accepted and round-tripped with unchanged bytes: the valid examples above, a multi-band overlap example (52 bytes), the vertical-gap empty-band stream (60 bytes), and negative coordinates.
- **Leading empty band accepted:** `80000000 2 0 2 10 4 0 10 20 2 7fffffff` (44 bytes) parsed successfully and returned identical bytes. This is an empty band `0..10` followed by a `10..20` rectangle band.
- **Trailing empty band accepted:** `80000000 2 0 4 0 10 10 2 20 2 7fffffff` (44 bytes) parsed successfully and returned identical bytes. This is a `0..10` rectangle band followed by an empty band `10..20`.
- **Leading and trailing empty bands accepted:** `80000000 2 0 2 10 4 0 10 20 2 30 2 7fffffff` (52 bytes) parsed successfully and returned identical bytes.
- Rejected (returned NULL): byte length 13; byte length 8; odd count; count larger than remaining words; `yNext == y` (including an empty band whose next y equals its start y); `x1 == x0`; a trailing extra word after the terminator; empty terminator followed by another word; missing end marker; wrong magic word; wrong version word. An empty band with count 2 and a strictly advancing y is not itself a rejection reason: the leading-empty-band stream in §1.3 is accepted.

### 1.4 Observed capacity limits

- **One band:** 510 x-runs (band count `1022`, 1027 words, 4108 bytes) accepted; 511 x-runs (band count `1024`, 1029 words, 4116 bytes) rejected (NULL). Tested counts 500, 505, 508, 509, 510 accepted; 511, 512, 513, 600, 800, 900 rejected. The observed 510-run ceiling applies to the number of runs in one band.
- **Many bands:** a 2,000-band region with one run per band, y advancing by 1 each band, total 8,005 words / 32,020 bytes, parsed successfully; returned length 32,020 and returned bytes were identical to the input. Therefore the 510-run one-band ceiling does not limit a 2,000-band region to that size.
- `INFO_NEEDED`: exact maximum band count, behaviour on regions above 2,000 bands, whether multiple bands near 510 runs each can coexist at larger sizes, and the precise acceptance rule for empty bands in positions other than the probed leading/trailing/middle forms. Do not treat 510 runs or 2,000 bands as absolute general macOS limits beyond these measurements.

### 1.5 Visible meaning

- A serialized region represents the union of its input rectangles as sorted, merged horizontal runs per vertical band; vertical gaps are explicit empty bands. Re-importing a valid stream yields the same region bytes for the tested inputs.

---

## 2. Window shadows `[H]`

Probe: own solid-fill test windows over a full-screen solid grey-128 own background window; capture of each own window plus 120 pt of surrounding own background; fit in sRGB pixel values. Window size 320×220 pt (640×440 px at 2×), positions chosen so no other content was in the capture rectangle.

### 2.1 AppKit shadow properties sent to WindowServer

Measured by interposing on the shadow-property transaction from AppKit to WindowServer for our own windows (property dictionary values as sent; ineligible/no-shadow cases send zero properties):

| Property | Titled NSWindow active | Titled NSWindow inactive | Borderless hasShadow=YES | Borderless hasShadow=NO | NSPanel utility |
|---|---:|---:|---:|---:|---:|
| Radius | 20 | 12 | 8 | 0 | 8 |
| Density | 0.70 | 0.45 | 0.30 | 0 | 0.30 |
| Vertical offset | 18 | 8 | 4 | 0 | 4 |
| Outer rim density | 0.95 | 0.85 | 0.85 | 0 | 0.85 |
| Outer rim radius | 2 | 2 | 2 | 0 | 2 |
| Inner rim density | 0.20 | 0.18 | 0.20 | 0 | 0.20 |
| Inner rim radius | 3 | 3 | 3 | 0 | 3 |
| Outer rim white-style flag | 0 | 0 | 0 | 0 | 0 |
| Inner rim white-style flag | 1 | 1 | 1 | 0 | 1 |
| Rim hard-style flag | 1 | 1 | 1 | 0 | 1 |
| Content-aware flag | 1 | 1 | 1 | 1 | 1 |

- `NSPanel` with utility-window style sends the same 8 / 0.30 / 4 / rim 0.85 radius 2 / inner 0.20 radius 3 dictionary as a borderless window, not the titled-window 20/12 dictionary (confirmed both by the dictionary and by the visual fit below).
- Titled+resizable+closable also sends the titled 20/12 dictionary.
- **Sent radius (as Gaussian sigma, in points), density and vertical offset are used as sent.** The measured shadow parameters in display space are the AppKit sent values: titled active radius 20 pt / density 0.70 / vertical offset 18 pt; titled inactive radius 12 pt / density 0.45 / vertical offset 8 pt; borderless and utility NSPanel radius 8 pt / density 0.30 / vertical offset 4 pt.

### 2.2 Fitted Gaussian shadow size, density and offset

**Conversion-distorted measurements:** every fitted D and every captured pixel value in this section and in §2.3–§2.4 is an sRGB-capture value distorted by the display-space (`kCGColorSpaceROMMRGB`) → sRGB conversion. They are evidence of the rendered capture, not implementation parameters; do not implement the fitted D values as densities.

Fit method (as captured in sRGB): outside each window edge, shadow darkening as an 8-bit sRGB fraction `a = (128 - V) / 128` on the grey-128 background; `V` is the captured channel value. For distance `d` px outside the edge, the diffuse tail was fitted with `a(d) = D * 0.5 * erfc((d - o) / (sigma*sqrt(2)))` for the bottom edge, with `d + o` for the top edge, and with `o = 0` for left/right edges; fit uses pixels at `d >= 8` px, all four sides jointly. `D` is fitted effective density, `o` is fitted downward offset, `sigma` is fitted Gaussian sigma, `rmse` is in alpha units.

| Window | Sent radius (sigma) pt / density / offset pt | Fitted D (sRGB capture, distorted — do not implement) | Fitted sigma, px (pt) | Fitted offset, px (pt) | Fit rmse | Samples |
|---|---|---|---:|---:|---:|---:|
| Titled active, dark fill (0) or white fill (255) | 20 / 0.70 / 18 | 0.6177 | 38.60 (19.30) | 35.85 (17.92) | 0.00249 | 927 |
| Titled inactive, dark fill | 12 / 0.45 / 8 | 0.3839 | 23.75 (11.88) | 15.95 (7.98) | 0.00149 | 928 |
| Borderless, app active, dark or white fill | 8 / 0.30 / 4 | 0.2615 | 15.35 (7.68) | 7.90 (3.95) | 0.00091 | 928 |
| NSPanel utility active, dark or white fill | 8 / 0.30 / 4 | 0.2581 | 15.75 (7.88) | 7.80 (3.90) | 0.00105 | 928 |

- **Radius acts as Gaussian sigma in points and is used as sent:** sent radius 20 acts as 20 pt sigma, 12 as 12 pt sigma, 8 as 8 pt sigma; at 2× backing scale the rendered sizes are designed to be 40 px, 24 px, 16 px. The sRGB-capture fit returns 19.30 pt, 11.88 pt and 7.68–7.88 pt; the small differences are from capture conversion/model residual, not a different sent value.
- **Offset is used as sent in points:** sent 18/8/4 pt renders at 18/8/4 pt downward; sRGB-capture fit returns 17.92/7.98/3.90–3.95 pt.
- **Density is used as sent in display space; the apparent gap is capture conversion:** the sent densities are 0.70 (active), 0.45 (inactive), 0.30 (borderless/panel). Converting those sent display-space values through the same `kCGColorSpaceROMMRGB` → sRGB conversion gives fitted D **0.621 / 0.386 / 0.255**, close to the measured captured fits 0.6177 / 0.3839 / 0.2581. The conversion probe (`colorspace_probe`) shows: main display `kCGColorSpaceROMMRGB`; 50% black over sRGB 128 in display space converts to sRGB **70.4** (measured captured interior centre 70 at window alpha 0.5); 20% white inner rim over black in display space converts to sRGB **66.4** (measured captured inner rim 66). Fitted D values and captured pixel values are therefore conversion-distorted and not to be implemented.
- Shadow fit is identical for dark and white window fill; the fill changes only how rims and window contents appear.
- Left and right fits agree with each other and with the top/bottom fit within rounding of the captured pixels (raw per-side profiles in the log).

Bottom-centre outside profiles over grey 128 (captured sRGB pixel values distorted by display→sRGB conversion — not to be implemented; pixel `d = 0` is the first pixel outside the window bottom edge; physical pixels):
- Titled active dark, d=0..20: `1 62 63 65 64 64 65 66 66 68 69 69 70 70 70 72 72 73 75 76 76`.
- Titled inactive dark, d=0..20: `11 91 92 93 93 95 96 97 99 98 99 100 101 101 101 103 104 105 106 106 107`.
- Borderless, d=0..20: `15 90 107 108 109 110 111 111 112 113 114 114 115 116 117 118 118 119 120 120 121`.
- NSPanel utility, d=0..20: `15 106 107 108 109 109 111 111 112 113 115 114 115 116 117 118 118 119 120 120 121`.

Top and left/right measured profiles (same d numbering; d=0 first outside pixel):
- Titled active: top `2 115 115 116 116 117 ...`; left and right `2 90 92 91 92 93 95 ...`; bottom above.
- Titled inactive: top `18 117 117 118 118 119 119 ...`; left and right `15 105 105 106 107 108 109 ...`; bottom above.
- Borderless: top `18 102 120 120 121 122 ...`; left and right `16 97 114 114 115 116 ...`; bottom above.
- NSPanel utility: top `18 119 119 120 121 122 ...`; left `16 113 115 114 115 116 ...`; right `16 113 113 114 115 116 ...`; bottom above.

Corner diagonals, bottom-left outward at 45° (pixel sequence k=0..9 starting at the first outside pixel diagonally down-left):
- Titled active dark: `99 99 100 101 102 103 104 105 106 106`; top-right diagonal outward: `122 122 123 123 123 124 124 124 124 125`.
- Titled inactive dark: bottom-left `113 114 116 115 116 117 118 119 119 120`; top-right `124 124 125 125 125 125 126 126 126 126`.
- Borderless active: bottom-left `43 118 119 120 121 121 122 122 123 124`; top-right `47 124 125 125 125 126 126 126 127 127`.
- NSPanel utility active: bottom-left `120 121 122 122 123 124 124 125 126 126`; top-right `125 125 126 126 126 127 127 127 127 128`.

### 2.3 Measured rim pixel widths and values

**Captured sRGB pixel values here are distorted by display-space (`kCGColorSpaceROMMRGB`) → sRGB conversion and must not be implemented as target pixel values.** Pixel numbering: `in k=1` is the first pixel inside the window from that edge; `out d=0` is the first pixel outside. Values shown for dark window fill (black) and white fill (white); background grey 128.

| Window / fill (captured sRGB values, conversion-distorted — do not implement) | Inside from edge (k=1...) | Outside from edge (d=0...) |
|---|---|---|
| Titled active dark, left/right/bottom | `66 66 0 0 0 ...` | left/right d0..5 = `2 90 92 91 92 93`; bottom = `1 62 63 65 64 64` |
| Titled active dark, top | `111 90 0 0 ...` | top = `2 115 115 116 116 117` |
| Titled active white, left/right/bottom/top | `255` for all k | identical outside values to dark active: left/right `2 90 92 ...`; bottom `1 62 63 ...`; top `2 115 115 ...` |
| Titled inactive dark, left/right/bottom | `61 61 0 0 ...` | left/right `15 105 105 106 107 108`; bottom `11 91 92 93 93 95` |
| Titled inactive dark, top | `107 85 0 0 ...` | top `18 117 117 118 118 119` |
| Borderless dark, all four edges | `66 66 10 0 0 ...` | left/right `16 97 114 114 115 116`; bottom `15 90 107 108 109 110`; top `18 102 120 120 121 122` |
| Borderless white | `255` for all k | identical outside values to borderless dark |
| NSPanel utility dark, left/right/bottom | `66 66 0 0 ...` | left `16 113 115 114 115 116`; right `16 113 113 114 115 116`; bottom `15 106 107 108 109 109` |
| NSPanel utility dark, top | `111 90 0 0 ...` | top `18 119 119 120 121 122` |
| NSPanel utility white | `255` for all k | identical outside values to panel dark |

- **Outer rim:** a 1-physical-pixel (0.5 pt at 2×) near-black line immediately outside the window edge on every edge. Value on grey 128 is 1–2 for active titled, 11–18 for inactive titled, 15–18 for borderless and panel. The next pixel jumps to the diffuse shadow level.
- **Inner rim:** on a black-filled window the first 2 physical pixels (1.0 pt at 2×) inside the edge are bright white-mixed pixels: value 66 on left/right/bottom and 111 then 90 on top for titled/panel styles; borderless has `66 66 10` (two full pixels plus a third at 10) on all four edges. On a white-filled window the inner rim is invisible because the inside stays 255. On inactive titled dark the inner rim is `61 61` on sides/bottom and `107 85` on top.
- `INFO_NEEDED`: 1× pixel widths; shadow/rim behavior for window shapes without a rectangular solid fill or for other window levels/styles; whether the top-edge inner-rim difference is due to titlebar style beyond the tested full-size transparent titlebar setup.

### 2.4 Shadow at window alpha 1.0 and 0.5

Titled active dark window, same frame/position, captured at two window alpha values. Captured sRGB values and fitted D below are conversion-distorted and not to be implemented:

| Window alpha | Captured interior centre (sRGB, distorted) | Fitted D (sRGB capture, distorted) | Fitted sigma px (pt) | Fitted offset px (pt) | Fit rmse |
|---:|---:|---:|---:|---:|---:|
| 1.0 | 0 | 0.6177 | 38.60 (19.30) | 35.85 (17.92) | 0.00249 |
| 0.5 | 70 | 0.3016 | 39.40 (19.70) | 35.80 (17.90) | 0.00161 |

- Shadow scales with window alpha: at window alpha 0.5 the display-space sent shadow density is 0.35 (half of 0.70), which the conversion probe predicts as captured sRGB fitted D about half the alpha-1 value; captured fitted D is 0.3016 vs 0.6177 (0.488×). Fitted sigma and offset stay within 0.4 pt.
- Bottom outside profile d=0..24 (captured sRGB values, conversion-distorted — do not implement): alpha 1.0 = `1 62 63 65 64 64 65 66 66 68 69 69 70 70 70 72 72 73 75 76 76 77 78 78 79`; alpha 0.5 = `71 97 97 98 98 98 98 99 99 99 99 100 100 101 101 101 102 102 102 103 103 103 104 104 104`.
- Window interior darkens from 0 to 70 (captured sRGB; conversion-distorted; display-space prediction 70.4 for 50% black over 128) at alpha 0.5; shadow darkening outside is roughly halved.

---

## 3. Backdrop blur `[H]`

Probe: own full-screen background window with a sharp vertical step black (0) on the left to white (255) on the right at screen x = 960 pt; baseline capture without effect window showed exact step at capture pixel x = 320 (value 0 at x=319, 255 at x=320). An own borderless effect window at (760,300) size 400×240 pt contained an NSVisualEffectView with `blendingMode = BehindWindow`, `state = Active`; captured interior rect (800,340) size 320×160 pt = 640×320 px at 2×. Row profile was averaged over 80 pixel rows centred vertically and saved every 4 px across the step (−200..+200 px relative to background step, 101 samples, 0.1-level resolution).

Colour correction and refit: the saved sRGB-captured row profile was converted sample-by-sample from sRGB back to the main display space (`kCGColorSpaceROMMRGB`) with CoreGraphics colour matching, then refitted with the same erfc step model `y(x) = lo + (hi - lo) * 0.5 * erfc((x0 - x) / (sigma*sqrt(2)))` in display-space components. No new captures were taken; `blur_display_refit` reads the saved profile from the raw log. The original captured sRGB plateaus and profiles are conversion-distorted and are not to be implemented; the display-space refit below is the usable measurement.

| Material / appearance | Display-space plateau lo → hi (ROMM components) | Display-space 10–90% width px (pt) | Display-space fitted sigma px (pt) | Fit centre minus step px | Fit rmse (display components) |
|---|---:|---:|---:|---:|---:|
| Menu, DarkAqua | 0.09231 → 0.37877 | 139.43 (69.72) | 54.40 (27.20) | +1.10 | 0.00249 |
| Menu, Aqua (light) | 0.69061 → 0.91402 | 114.44 (57.22) | 44.65 (22.32) | −17.20 | 0.00411 |
| HUDWindow, DarkAqua | 0.05904 → 0.64497 | 144.17 (72.09) | 56.25 (28.12) | +0.80 | 0.00333 |
| Popover, DarkAqua | 0.07817 → 0.47004 | 145.97 (72.98) | 56.95 (28.47) | +1.10 | 0.00258 |
| Sidebar, DarkAqua | 0.10450 → 0.29191 | 135.33 (67.67) | 52.80 (26.40) | +2.95 | 0.00184 |
| UnderWindowBackground, DarkAqua | 0.10450 → 0.29191 | 135.33 (67.67) | 52.80 (26.40) | +2.95 | 0.00184 |
| WindowBackground, DarkAqua | flat 0.08951 | no transition | no fit | — | 0 |
| ContentBackground, DarkAqua | flat 0.08951 | no transition | no fit | — | 0 |

- With the standard Menu material in dark appearance, the saved profile converted back to display space is 139.43 px (69.72 pt) wide between 10% and 90% of its display-space output range (0.09231 to 0.37877), with fitted Gaussian sigma 54.40 px (27.20 pt), centre 1.10 px right of the background step, display-component residual 0.00249.
- Menu light appearance display-space range is narrower (0.69061 to 0.91402); refit is 114.44 px (57.22 pt) wide, sigma 44.65 px (22.32 pt), centre 17.20 px left of the background step.
- HUDWindow, Popover, Sidebar and UnderWindowBackground dark also redistribute the backdrop between the recorded display-space plateaus and blur the step over 135–146 px (68–73 pt); WindowBackground and ContentBackground showed a flat display-space value 0.08951 across the entire 320 pt captured width (no step response observed).
- Raw saved sRGB average profiles (conversion-distorted, not to be implemented) and the converted display-space profile printed by `blur_display_refit` are in the log.
- `INFO_NEEDED`: exact WindowServer blur kernel (Gaussian is a fitted observation, not a proven implementation); 1× display measurements; other materials, appearances, window styles and non-vertical/non-black-white backdrop patterns; how material tint/plateaus map to arbitrary colors. The saved profile sampling (4 px spacing, 0.1-level rounding) leaves precision below roughly 0.2 pt in width/sigma; exact kernel constants remain unmeasured.

---

## 4. Menu bar background `[H]`

Probe: own full-screen borderless solid window at desktop window level behind the system menu bar (no wallpaper change); solid sRGB backgrounds 240 (light), 128 (mid), 32 (dark); captured only the top 1920×50 pt strip (3840×100 px at 2×). Captured pixel values below are sRGB captures, therefore distorted by display→sRGB conversion per the global colour-space note and not to be implemented as target values.

| Test window background | Background pixel values measured in menu-bar strip (rows 0–80 px = 0–40 pt) | Median across x=600–3000 px at sampled rows y=0..96 px | Text/icon pixels |
|---:|---|---|---|
| 240 | (240,240,240) at clean column x=2000 px for every row y=0..80 px step 4 | (240,240,240) at every sampled row y=0..96 px step 4 | rows y≈16–44 px range 220–255; e.g. clean-column all 240 |
| 128 | (128,128,128) at clean column x=2000 px for every row y=0..80 px step 4 | (128,128,128) at every sampled row y=0..96 px step 4 | rows y≈16–44 px range 118–255 |
| 32 | (32,32,32) at clean column x=2000 px for every row y=0..80 px step 4 | (32,32,32) at every sampled row y=0..96 px step 4 | rows y≈16–44 px range 27–255 |

- Measured menu-bar darkening over the light (240), mid (128) and dark (32) solid full-screen test window is **0**: background pixels in the entire captured menu-bar strip equal the underlying test-window colour exactly, and only menu text/icon pixels differ. No background darkening was observed in this configuration on macOS 26.0.
- `INFO_NEEDED`: menu-bar darkening when the background behind it is the actual desktop wallpaper rather than a desktop-level full-screen test window (wallpaper was not changed); menu-bar rendering with other appearances/configurations; 1× measurement.

---

## 5. Software compositing host probes `[H]`

**Scope:** this section describes CoreGraphics 8-bit bitmap contexts, not WindowServer's screen output. These are measured CoreGraphics API outputs only; they do not establish WindowServer compositing on screen.

### 5.1 Premultiplied fill quantisation

Filling straight sRGB colors at the stated alpha in a CoreGraphics premultiplied bitmap produced (R,G,B,A) bytes:

| Straight colour, alpha | Measured (R,G,B,A) |
|---|---|
| (R0.5, G0.2, B0.8), alpha 1.0 | (128, 51, 204, 255) |
| (R0.5, G0.2, B0.8), alpha 0.5 | (64, 26, 102, 128) |
| (R0.5, G0.2, B0.8), alpha 0.25 | (32, 13, 51, 64) |
| (R0.8, G0.4, B0.1), alpha 0.665 | (136, 68, 17, 170) |

(Values match straightforward rounding of channel×alpha to 8 bits with clamp; measured byte-exact.)

### 5.2 Source-over and alpha behavior

- Drawing a 1×1 premultiplied source over an opaque CoreGraphics bitmap context: destination (R200,G100,B50,A255) with source (R0,G0,B35,A35) gave CoreGraphics output (R173,G86,B78,A255).
- Destination alpha is combined, not forced opaque: CoreGraphics drawing premultiplied source (R100,G50,B20,A128) over destination (R64,G32,B16,A128) produced (R132,G66,B28,A192).
- CoreGraphics opacity sweep over white produced pixel outputs: opacity 0.25 → (R230,G218,B210), 0.5 → (R205,G180,B165), 0.665 → (R189,G155,B135), 0.75 → (R180,G142,B120), 1.0 → (R155,G105,B75) for the tested source (source R100,G50,B20,A200).
- `INFO_NEEDED`: WindowServer's own software/GL blending behavior for arbitrary compositing operations; these CoreGraphics bitmap probes do not measure WindowServer screen output; GL compositor-specific rendering (window borders, transforms and other GL window effects) was not probed on this host.

---

## 6. Consolidated INFO_NEEDED

Items not established by our probes and not to be implemented as macOS facts without further measurement:

1. 1× display measurements (only 2× was available; display mode was not changed).
2. Region limits beyond those probed: more than 2,000 bands; many bands near the 510-run one-band ceiling; empty-band acceptance in untested positions; exact general maximum geometry.
3. Shadow and rim pixel geometry for non-rectangular/solid window contents, other window styles/levels, 1× displays, and whether the titled top-edge inner-rim values generalise beyond this full-size transparent-titlebar setup.
4. Exact WindowServer backdrop blur kernel; 1× measurements; other materials/appearances/patterns; relation between material tint plateaus and input colours.
5. Menu-bar darkening over the user's actual wallpaper (not changed) and other menu-bar configurations.
6. WindowServer software/GL compositor behavior; CoreGraphics bitmap probes in §5 are not WindowServer screen output; all GL-specific window rendering features.

---

## 7. Sent values and macOS measurements vs EdenOS `track/ref-upgrade` at `d40bc1a31`

EdenOS values are measurements from our own host probes of `track/ref-upgrade` commit `d40bc1a31` (compiled probe drivers; outputs in the same evidence log). No source column is used. macOS shadow parameters are compared using the **sent display-space values** (radius as sigma in points, density, offset in points); captured sRGB fitted D and captured sRGB pixel values are conversion-distorted and are shown only as such where relevant.

| Measurement | macOS 26.0 (25A354) measured | EdenOS `track/ref-upgrade` d40bc1a31 measured |
|---|---|---|
| Active titled shadow parameters | Sent: radius 20 pt as sigma (40 px at 2×), density 0.70, vertical offset 18 pt (36 px); captured sRGB fit 0.6177 / 19.30 pt / 17.92 pt is conversion-distorted, not for implementation | Measured surface fit: D 0.6745, sigma 19.65 pt (39.30 px), offset 17.97 pt (35.95 px), rmse 0.00221 |
| Inactive titled shadow parameters | Sent: radius 12 pt as sigma (24 px at 2×), density 0.45, vertical offset 8 pt (16 px); captured sRGB fit 0.3839 / 11.88 pt / 7.98 pt is conversion-distorted, not for implementation | Measured surface fit: D 0.3990, sigma 7.38 pt (14.75 px), offset 6.98 pt (13.95 px), rmse 0.00104 |
| Borderless / panel shadow parameters | Sent for both borderless hasShadow=YES and utility NSPanel: radius 8 pt as sigma (16 px at 2×), density 0.30, vertical offset 4 pt (8 px); captured sRGB fits 0.2615/0.2581, 7.68–7.88 pt, 3.90–3.95 pt are conversion-distorted | No distinct borderless or panel shadow measured; measured active/inactive titled values above |
| Shadow at window alpha 0.5 vs 1.0 | Sent density scales by window alpha: 0.70 at alpha 1.0, 0.35 at alpha 0.5; sigma 20 pt, offset 18 pt unchanged. Captured sRGB fitted D 0.6177 → 0.3016 and interior centre 0 → 70 are conversion-distorted (display-space prediction for 50% black over 128 is 70.4) | D 0.6745 at both alpha 1.0 and 0.5, sigma 19.65 pt, offset 17.97 pt; shadow probe grey at y205/y220 = 64/89 for both alpha values (unchanged) |
| Active bottom outside profile, d=0..20 px at 2× (captured sRGB, conversion-distorted — do not implement) | `1 62 63 65 64 64 65 66 66 68 69 69 70 70 70 72 72 73 75 76 76` | `34 38 43 48 53 58 61 62 62 63 64 64 65 66 67 67 68 69 70 71 71` |
| Active left outside profile, d=0..10 px at 2× (captured sRGB, conversion-distorted — do not implement) | `2 90 92 91 92 93 95 96 96 97 98` | `50 57 64 71 79 86 91 91 92 93 94` |
| Active dark edge rim pixels at 2× (macOS captured sRGB, conversion-distorted — do not implement) | outer dark line 1 px wide, captured value 1–2 on grey 128; inner bright rim 2 px inside edge, captured value 66 (sides/bottom) and 111/90 (top); white fill: inside 255, outside identical | shadow layer at left edge: no near-black outside pixel; outside d0=50 (active)/78 (inactive); inside cutout k=1..5 = 189 171 154 136 128 (active); window content was not drawn in this probe |
| Backdrop blur step 0→255, standard Menu material (macOS display-space refit from saved profile) | Menu DarkAqua: display-space width 139.43 px (69.72 pt), fitted sigma 54.40 px (27.20 pt), display-space plateaus 0.09231 → 0.37877; Menu Aqua: width 114.44 px (57.22 pt), sigma 44.65 px (22.32 pt), plateaus 0.69061 → 0.91402 | preset radius 28 fullscreen UI dark, tint 0 (1×, 128×64): width 57.50 px (57.50 pt), fitted sigma 22.25 px (22.25 pt), plateaus 0 → 235; backdrop blur default enabled measured 0 |
| Other macOS material blur widths (display-space refit) | HUDWindow 144.17 px (72.09 pt); Popover 145.97 px (72.98 pt); Sidebar / UnderWindowBackground 135.33 px (67.67 pt); WindowBackground / ContentBackground flat display value 0.08951 (no transition) | not measured for separate material presets |
| Menu-bar darkening over solid full-screen test window 240 / 128 / 32 (captured sRGB, conversion-distorted — do not implement) | captured background pixels unchanged in all three cases (darkening 0); only text/icon pixels differ | not measured on host |
| Region wire format, vertical gap, empty bands, many bands | vertical gap stream 60 bytes with explicit empty band; leading/trailing empty bands accepted; 510 runs accepted / 511 rejected in one band; 2,000-band 32,020-byte stream accepted identically | not measured by a host probe in this review |
| CoreGraphics bitmap source-over (not WindowServer screen output): premultiplied source (R100,G50,B20,A128) over destination (R64,G32,B16,A128) | CoreGraphics bitmap produced (R132,G66,B28,A192) (alpha combined) | EdenOS surface measured (R131,G65,B27,A255) (alpha forced 255) |
| CoreGraphics bitmap source-over (not WindowServer screen output): destination (R200,G100,B50,A255) with source (R0,G0,B35,A35) | CoreGraphics bitmap produced (R173,G86,B78,A255) | EdenOS surface measured (R172,G86,B78,A255) |
| CoreGraphics bitmap source-over at opacity 0.665 (not WindowServer screen output): source (R100,G50,B20,A200) over white | CoreGraphics bitmap produced (R189,G155,B135) | EdenOS surface measured (R189,G156,B136,A255) |

Measured differences, largest visible effect first:

1. **Inactive shadow size:** macOS sent sigma is 12 pt vs EdenOS measured 7.38 pt (4.62 pt narrower on EdenOS; 38.5% smaller); macOS sent offset 8 pt vs EdenOS 6.98 pt; macOS sent density 0.45 vs EdenOS 0.3990. Active is close: macOS sent sigma 20 pt vs EdenOS 19.65 pt; sent offset 18 pt vs 17.97 pt; sent density 0.70 vs EdenOS measured 0.6745. All macOS fitted-D and captured pixel numbers are conversion-distorted and not for implementation.
2. **Edge rim and near-edge shadow profile:** macOS captured sRGB shows a 1-px near-black outer line (value 1–2 on grey 128) and a 2-px inner bright rim (value 66 on black fill) at 2×; captured bottom profile jumps to 62 at d=1 while EdenOS starts at 34 and rises slowly; captured left outside is 2,90,92... vs EdenOS 50,57,64... No near-black 1-px outside line was measured in EdenOS's shadow-layer probe. macOS captured values are conversion-distorted; the width/profile difference is the measurable relative observation.
3. **Shadow scaling with window alpha:** macOS sent density scales 0.70 → 0.35 and captured sRGB fitted D scales 0.6177 → 0.3016 (conversion-distorted); EdenOS measured D unchanged at 0.6745 for both alpha 1.0 and 0.5.
4. **Borderless/panel shadow:** macOS sent sigma 8 pt, density 0.30, offset 4 pt for both; EdenOS exposes only its measured active/inactive titled shadow values (no separate borderless/panel measurement).
5. **Backdrop blur width (display-space refit):** macOS Menu dark is 69.72 pt wide (sigma 27.20 pt) vs EdenOS 57.50 pt (sigma 22.25 pt), 12.22 pt (21.2%) wider on macOS; macOS Menu light is 57.22 pt (sigma 22.32 pt), close to EdenOS's 57.50 pt (sigma 22.25 pt). Captured sRGB peak-to-peak contrast is conversion-distorted; compare display-space plateaus in the table. macOS effect windows always blurred in the probe; EdenOS blur enabled default measured 0.
6. **Alpha handling in software bitmap compositing:** CoreGraphics bitmaps (not WindowServer screen output) preserved/combined alpha to 192 in the same premultiplied source-over test where EdenOS measured alpha 255; RGB channels differed by 1 level.
7. **Menu-bar darkening:** captured darkening 0 on macOS over light/mid/dark solid full-screen test windows (captured sRGB values conversion-distorted); EdenOS host value not measured.
