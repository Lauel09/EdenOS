# SkyLight software compositor and shadow model facts

Clean-room facts from the reference server's design notes (macOS 27.0 observations). Covers the software compositing pipeline and the shadow model parameters.

## Server and compositor structure

- `WindowServer` is a small launcher; the server lives in SkyLight (~20,801 procedures). Client requests are MIG routines named `__X*`; 744 exist across Window (190), Display (135), Space (82), Event (42), Key (41), Surface (33), Cursor (32), Connection (29), Session (26).
- Three compositors share one interface: `CompositorMetal` (GPU), `CompositorSW` (CPU), `CompositorNoop`.
- `CompositorSW` works on BGRA IOSurfaces and exposes `FillSurface`, `CopySurface`, `CompositeLayersToDestination`, `CreateShadowFromMask/Layers`, `CreateCaptureSurface`, `CreateDisplayStreamState`. Per-pixel work runs in a block inside `CompositeLayersToDestination`.

## Software compositing pipeline

`CompositorSW::CompositeLayersToDestination`:

1. Kernel selected from destination bitmap format: 8-bit formats use `_layer_blit_byte`; float formats use `_layer_blit_float`; others log "not supported on this architecture" / "Unsupported destination".
2. `layer_tile_traverse` / `layer_tile_cut` split layers into tiles, skip layers with opacity below `0.0001`, and cache colour-conversion LUTs per (source, destination) colour space.
3. `layer_tile_walk` builds a work queue (`CGBlitWorkQueueEntry`); up to 8 entries run concurrently, otherwise serially.
4. `layer_blit_entry` processes the tile in horizontal bands sized so per-layer scratch fits 16 KiB, fetches each layer (`_CGLayerKitFetch` through a CoreGraphics software context, `_RenderAffineSW`, `_RenderMeshSW`, or a direct pointer with 8.8 fixed-point sub-pixel offsets), then calls the kernel.
5. `_layer_blit_byte` selects solid-fill and same-format-copy fast paths, `_sample` when scaled, `_ANY` generic, and specialised kernels for 2 or 3 stacked layers (`ARGB8_RGB8`, `ARGB8_ARGB8_RGB8`, `S8_*`, `RGBA_*`, `*_colormatch`).
6. Blend arithmetic (`_layer_blit_byte_ARGB8_RGB8`): premultiplied source; destination scaled by `(255 - src alpha)`; floor division by 255 via `(t + 1 + (t >> 8)) >> 8`; saturating add. Opacity is 8.8 fixed point applied as `(x * o) >> 8`. The `(255 - alpha)` multiplier is inferred, not confirmed.
7. Not yet recovered in the reference: `_layer_blit_float`, `S8` mask kernels, `_RenderAffineSW`, colour-match LUT code, and the shadow blur (`create_shadow_texture_from_vImage_with_description`).

## Shadow model

Recovered from SkyLight strings `ShadowVerticalBlurRGBA.template`, `Shadow.mm`, `WindowShadow.cc`.

- Per-pixel inputs: `W` window alpha, `S` shadow alpha (gaussian of the window shape, sampled with a vertical offset), `R` outer-rim alpha, `G` inner glow.
- Output (premultiplied):
  - `rim = R * rimDensity * (1 - W)`; `out += rimColor * rim`
  - `out.a += S * density * (1 - W) * (1 - rim)` — rim and diffuse shadow never stack
  - `out += innerRimColor * G * innerRimDensity * W` — white inner rim lies inside the window edge
- Parameters per set: `stdev`, `density`, `rimDensity`, `rimRadius`, `innerRimDensity`, `innerRimRadius`, `verticalOffset`, `rimStyle`, `rimColor`, `innerRimColor`, `clipTop`, `contentAware`.
- Separate Active and Inactive sets exist; a per-field override mask merges the AppKit and WindowManager layers.
- `radius = (int)(stdev * 2.8)`, maximum stdev 128.
- A mask is "nine-partable" when it can be sliced into corners, edges and centre (used by the cache).
- Shadows render above their window (`WSWindowShadowWantsRenderAbove`).
- The exact blur kernel is not recovered: vImage on the software path; a template-generated gaussian in Metal.

## Observable shadow numbers

The reference notes state that the concrete default numbers (stdev 19 / offset 18 / density 0.665 active, 7 / 7 / 0.39 inactive, and rim values) are not in SkyLight itself: AppKit and WindowManager pass them at run time, and the reference values come from earlier measurements or estimates.
