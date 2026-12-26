# Metal API surface facts (EdenOS reference measurements)

Clean-room record of facts measured on 2026-12-14 on the FreeBSD VM (lavapipe) with the macOS 26.7.2 Metal framework and the Vulkan-backed Eden Metal driver, compared with the same programs on macOS 26.7.2.

## Measurement method

- A scanner runs on the target: loads a framework from cache, reads the selectors an image references (`__objc_selrefs`), matches them against the methods of Metal protocols, and reports whether the class implements each one. A reference is an upper bound: the image can send it but may not.
- `--queries` asks the device every `max...`, `supports...` and size question; results are compared between macOS and EdenOS.
- `EDEN_METAL_MISSING=1` logs each selector sent to a driver object that implements nothing.
- `EDEN_METAL_DUMP=DIR` writes the IOSurfaces each command buffer used.

## Surface before that round

Public and SPI methods together:

| protocol | implemented | inherited from Apple base | missing |
|---|---|---|---|
| MTLDevice | 33 | 551 | 40 |
| MTLCommandQueue | 14 | 0 | 44 |
| MTLCommandBuffer | 30 | 0 | 62 |
| MTLRenderCommandEncoder | 47 | 0 | 140 |
| MTLComputeCommandEncoder | 23 | 0 | 52 |
| MTLBlitCommandEncoder | 15 | 0 | 31 |
| MTLBuffer | 21 | 0 | 28 |
| MTLTexture | 39 | 0 | 47 |
| MTLLibrary / MTLFunction | 10 / 11 | 0 | 17 / 25 |
| MTLRenderPipelineState / MTLComputePipelineState | 7 / 8 | 0 | 20 / 11 |
| MTLHeap, MTLFence, MTLEvent, MTLSharedEvent, MTLArgumentEncoder, MTLParallelRenderCommandEncoder, MTLIndirectCommandBuffer, MTLDynamicLibrary, MTLBinaryArchive, MTLVisibleFunctionTable | no class | | all |

Implemented counts included empty methods. After that round: MTLDevice 35/549/40, MTLCommandBuffer 31/0/61, MTLRenderCommandEncoder 48/0/139, MTLBlitCommandEncoder 19/0/27.

## Observed program behaviour

- SwiftUI `Canvas` + `drawingGroup` drew nothing: RenderBox commits with `commitAndWaitUntilSubmitted`, which returned 0 without committing.
- SwiftUI gradients with 3 or more stops (linear, radial, angular, elliptical) were black: `newBufferWithBytesNoCopy:` created a buffer the helper never saw.
- On screen, Canvas, drawingGroup and the five gradients appeared at the same places as macOS after three server-side fixes and one driver fix. The app's own layer tree already matched macOS, including 0 x 0 surface layers.
- Calculator stopped with SIGILL in SwiftUICore because `+[SFSCoreGlyphsBundle public]` answered nil: the SFSymbols framework lacked Resources link and Info.plist for NSBundle. With them it runs.
- RenderBox aborts at start when `RenderBox.framework/Resources/default.metallib` is absent.

## Gaps found, in priority order

1. `commitAndWaitUntilSubmitted` — QuartzCore/RenderBox — done.
2. `newBufferWithBytesNoCopy:` — RenderBox gradients — done.
3. Render state silently dropped (depth/stencil state, stencil reference, blend colour, fill mode, depth bias, depth clip; compute `setBufferOffset:atIndex:`) — RenderBox — done; depth bias/fill mode/depth clip covered by raster tests matching macOS lines.
4. Blit: texture-to-texture in three forms, `generateMipmapsForTexture:` — CoreImage/MetalKit/QuartzCore/RenderBox — done; mipmaps and slice/level copy match macOS lines.
5. `maxBufferLength` returned 0; `currentAllocatedSize` crashed — CoreImage/MetalKit — done.
6. Show what was rendered:
   - WindowServer read `set_colorspace` / `GradientLayer` with a wrong length (`unknown command 0x40`);
   - the surface arrived as a port the CA render client did not resolve;
   - WindowServer did not paint a layer with 0 x 0 bounds (macOS sends `contentsGravity bottomLeft` + `contentsRect`);
   - the server read a surface before the GPU finished; `commitAndWaitUntilSubmitted` now waits when the buffer writes an IOSurface.
   Covered on the GPU VM with the GL compositor for Canvas, drawingGroup and gradients.
7. Device queries answered by Apple's base class (some crashed) — done for what tests exercise: 64-bit integers, SIMD groups, argument buffers tier 2, resource heaps, indirect work, read-write textures, `recommendedMaxWorkingSetSize`, `sharedMemorySize`, `maxBufferLength`, `currentAllocatedSize`. Other queries stay as the base class answers.
8. `MTLHeap`, `newTextureWithBytesNoCopy:length:descriptor:deallocator:` — QuartzCore/RenderBox — done. Heaps account their size; resources have independent memory; no-copy textures pack rows at width x bytes per pixel; a width whose row is not a multiple of 16 bytes answers nil (macOS answers a texture).
9. Events, shared events, fences — QuartzCore/RenderBox — done inside one process (CPU/GPU signal/wait, listeners, two queues; a command buffer is cut at signals/waits). Not across processes (`newSharedEventHandle` answers nil).
10. Texture views and general resource queries — CoreImage/QuartzCore — done for views of a type, levels, slices, swizzle, parent and buffer properties, resource ids. Open: `newTextureViewWithDescriptor:`, shared texture handles.
11. Compute textures/samplers, indirect dispatch/draws, `useResource`/`useHeap`, line width — CoreImage/QuartzCore/RenderBox — done. Open: tile shading and imageblocks.
12. Argument encoders, visible function tables, function handles, binary archives, dynamic libraries, `newLibraryWithSource:` — CoreImage/RenderBox — argument encoders and source compilation done; binary archives done in the driver (serialized archives hold pipeline names, not GPU code, so they do not travel); visible function tables, handles and stages not implemented (Apple's paravirtual device also lacks function pointers); dynamic libraries largely done in the mslc + runtime path (see `metal-msl-facts.md`).
13. Parallel render encoders, indirect command buffers, counters, ray tracing, mesh shaders — parallel encoders and indirect command buffers done in the driver; command-buffer times use host time; Apple's paravirtual device also has no counter sets; visibility results done; ray tracing and mesh shaders answer no.
14. Drawable presented from a scheduled handler — Chess/MetalKit samples — done (present is held until the buffer completes while scheduled handlers run).

## State of merge notes (2026-12-14)

- Rows 7 to 12 were on both the driver branch and the helper branch of the same name and require each other.
- Checked on the VM with seven test programs and SwiftUI on screen; on the GPU VM the full run passed 15/15, but a tiling run of menu input could not be passed on that run.
- Metal default: `wsbsd_metal_enable="NO"` in the image rc.conf though the rc script defaults to YES. Turning it on makes every AppKit program find a device and draw through Vulkan (lavapipe/CPU in a VM). Measurements did not justify switching the default.
- Metal ON started sessions normally (idle CPU low); repeats on a 16 GB / 8 CPU GPU VM were still needed for a release decision.

## Not done

- Visible/intersection function tables, function handles, dynamic libraries read from files, stitched libraries.
- Tile shaders, imageblocks, residency sets, ray tracing, mesh shaders, tessellation, MTL4 types.
- Cross-process shared events and shared texture handles.
- Nested argument encoders.

## Host GPU notes

- The helper asks Vulkan for its default device, preferring discrete, then integrated, virtual and CPU.
- Real hardware needs DRM drivers (`i915kms`/`amdgpu` of `drm-61-kmod`), Mesa ANV/RADV and the Vulkan loader; not verified on hardware whether drivers accept imports of shared memory and IOSurface memory as buffers (`VK_EXT_external_memory_host`).
- QEMU virgl gives OpenGL only, not Metal. The route is Venus (Vulkan over virtio-gpu), missing all three parts: host QEMU with venus/blob support, guest virtio blob/context init, and Mesa's virtio Vulkan driver.

## Known kept differences from macOS

- `newBufferWithBytesNoCopy:` answers nil for a pointer or length that is not whole pages; the measured macOS virtual GPU answered a buffer.
- `commitAndWaitUntilSubmitted` waits for completion when the command buffer uses an IOSurface; macOS returns at submission.
- Two simultaneous no-copy buffers over the same pages are refused; the measured macOS VM answered a buffer.
- `currentAllocatedSize` counts live buffers and textures; the macOS VM answered 0.
