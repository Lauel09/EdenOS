<!-- SPDX-License-Identifier: MPL-2.0 -->
# Research Track #35: High-Level 2D/3D Graphics, Asset I/O & Physics (`ModelIO` / `MTKMesh`, `SceneKit`, `SpriteKit`, `GLKit` & `GameplayKit`) over `Metal` / `VulkanMetal` for EdenOS

- **Track:** Research-Only Track #35 (Slot #6 — Architecture & Upstream Evaluation)
- **Date:** 2026-12-21
- **Target Tree:** `/Users/ariya/eden-os/EdenOS` (`arm64` HVF + `amd64` TCG dual-arch parity)
- **Policies:** Upstream-First (zero GPL/AGPL/LGPL in-tree, zero duplicate vendoring), EdenOS FREEDOM Policy (unsigned 2D/3D apps, shaders, and `.usdz`/`.scn`/`.sks` assets execute freely), Harmony Design System (`2x` Retina Light + Dark), Strictly File-Disjoint Work Packages (`P8-3D-1`..`P8-3D-4`)
- **Status:** Research Complete — Ready for Director Review & Roadmap Promotion

---

## 1. Executive Summary & Architectural Diagram

EdenOS has landed its **Stage 2 GPU (`P8-GPU-1..4`)** foundation: `Metal.framework` over upstream Darling **Indium + Iridium (`0BSD`)** (`libeden_vkmetal.dylib`), Vulkan 1.3 via Mesa **Venus / Lavapipe / SwiftShader**, `OpenGL.framework` via Mesa 24.3.4 **Zink**, `CAMetalLayer` with a 3-surface `IOSurface` swapchain ring, `CADisplayLink` (`QuartzCore`), `ImageIO` (PNG/JPEG/WebP/AVIF/OpenEXR/TIFF), and `CoreText` (`CTLine`/`CTFramesetter`).

However, **five high-level macOS graphics and game frameworks do not exist in `Frameworks/`** (`ModelIO`, `SpriteKit`, `SceneKit`, `GLKit`, `GameplayKit`), and **`MetalKit.framework` is currently a 156-line stub** where `MTKView` subclasses `NSObject` (not `NSView`), lacks depth/stencil/MSAA/display-link integration, `MTKTextureLoader` assumes raw square RGBA8 bytes without `ImageIO` decoding, and `MTKMesh` / `MDLAsset` bridging is completely absent. Furthermore, while upstream Darling `Indium` (`contrib/indium/`) already implements cubemaps, mipmaps, MSAA, full blend factors, stencil state, cull mode, depth bias, and `generateMipmapsForTexture:`, **`Libraries/VulkanMetal/eden_vkmetal.h` and `indium_bridge.cpp` do not yet expose those Indium APIs to `Metal.framework`**, and `msl_to_spirv.cpp` cannot lower helper functions, cubemaps, depth textures, or PBR shader variants.

This memo specifies an **upstream-first, 100% permissive (MIT / Apache-2.0 / BSD-3-Clause / Zlib / 0BSD)** architecture across all five frameworks, closing the `Metal`/`VulkanMetal`/`MetalKit` prerequisites in `P8-3D-1` and building cleanly into `P8-GAME-3` (spatial audio), `P8-SUI` (`SceneView`/`SpriteView`), and `P8-DOC` (3D QuickLook `.usdz`/`.obj`/`.gltf`/`.stl` previews).

```
┌──────────────────────────────────────────────────────────────────────────────────────────┐
│  Unmodified macOS Apps • 2D/3D Games • SwiftUI (SceneView/SpriteView) • QuickLook 3D     │
│  (.usdz / .usd / .obj / .gltf / .glb / .stl / .dae / .ply / .scn / .sks / .metallib)     │
└───────────────┬───────────────────┬───────────────────┬──────────────────┬───────────────┘
                │                   │                   │                  │
                ▼                   ▼                   ▼                  ▼
┌───────────────────────┐ ┌───────────────────┐ ┌──────────────────┐ ┌─────────────────────┐
│  SceneKit.framework   │ │SpriteKit.framework│ │ GLKit.framework  │ │GameplayKit.framework│
│  • SCNView/SCNRenderer│ │• SKView/SKRenderer│ │• GLKMath (ABI)   │ │• GKRandomSource     │
│  • PBR Metal Renderer │ │• Batched 2D Metal │ │• GLKBaseEffect   │ │• GKNoise            │
│  • SCNSkinner/Morpher │ │• SKLabelNode      │ │• GLKSkyboxEffect │ │• GKGraph (A*)       │
│  • SCNPhysicsWorld    │ │• SKPhysicsWorld   │ │• GLKTextureLoader│ │• GKStateMachine/ECS │
│  • SCNAudioSource     │ │• SKAudioNode      │ │• GLKMesh         │ │• GKAgent2D/3D       │
└───────────┬───────────┘ └─────────┬─────────┘ └────────┬─────────┘ └──────────┬──────────┘
            │                       │                    │                      │
            ├───────────────────────┼────────────────────┤                      │
            ▼                       ▼                    ▼                      ▼
┌─────────────────────────────────────────────┐  ┌──────────────────┐  ┌───────────────────┐
│  ModelIO.framework + MetalKit (MTKMesh)     │  │ Upstream Engines │  │ Upstream Noise    │
│  • MDLAsset / MDLMesh / MDLMaterial / PBR   │  │ • Box2D v3.1 (MIT│  │ • FastNoiseLite   │
│  • TinyUSDZ (Apache-2.0) : USD/USDA/USDC/Z  │  │   C17) -> SKPhys │  │   (MIT)           │
│  • cgltf v1.15 (MIT)     : glTF 2.0 / GLB   │  │ • JoltPhysics    │  └───────────────────┘
│  • tinyobjloader (MIT)   : OBJ / MTL        │  │   v5.6 (MIT)     │
│  • Assimp (BSD-3-Clause) : DAE/STL/PLY/FBX  │  │   -> SCNPhysics  │
│  • meshoptimizer (MIT) + MikkTSpace (Zlib)  │  └──────────────────┘
└──────────────────────┬──────────────────────┘
                       │  MTKMesh / MTKTextureLoader / GLKTextureLoader
                       ▼
┌──────────────────────────────────────────────────────────────────────────────────────────┐
│  Landed EdenOS Lower Graphics, Media & Text Substrate                                    │
│  • Metal.framework + MetalKit.framework (NSView MTKView + ImageIO/KTX MTKTextureLoader)  │
│  • Libraries/VulkanMetal (Darling Indium + Iridium 0BSD + glslang) — extended C ABI      │
│  • Vulkan 1.3 ICDs: Mesa Venus (arm64 HVF) | Lavapipe / SwiftShader (amd64 TCG / CI)     │
│  • OpenGL.framework (Mesa 24.3.4 Zink over Vulkan 1.3)                                   │
│  • QuartzCore (CAMetalLayer 3-slot IOSurface ring + CADisplayLink)                       │
│  • ImageIO (PNG/JPEG/WebP/AVIF/EXR/TIFF) • CoreText (CTLine/CTFont) • AVAudioEnvironment │
└──────────────────────────────────────────────────────────────────────────────────────────┘
```

---

## 2. Current EdenOS Inventory & Gap Audit (`file:line` Verified)

Every finding below was verified directly via read-only inspection of `/Users/ariya/eden-os/EdenOS` on `2026-12-21`.

### 2.1 `Metal.framework` & `Libraries/VulkanMetal/` (Indium + Iridium + `msl_to_spirv.cpp`)

| Area | Exact `file:line` Evidence | Supported Today | Concrete Gaps Blocking `SceneKit` / `SpriteKit` / `ModelIO` |
| :--- | :--- | :--- | :--- |
| **Shader Pipeline (`.metallib` AIR)** | `Libraries/VulkanMetal/Makefile:32-36, 134-142`; `indium_bridge.cpp:458-482`; `Metal.m:1429-1455` | Upstream **Darling Iridium (`0BSD`)** (`contrib/indium/src/iridium/`) statically linked with LLVM 17.0.6 (`-DINDIUM_STATIC_LLVM`) translates Apple `MTLB`/AIR LLVM bitcode to SPIR-V 1.6 with SHA-256 disk/memory cache (`Indium::TranslationStore`). | Works for precompiled `.metallib` binaries, but EdenOS's own built-in `SceneKit`/`SpriteKit` shaders cannot depend on host-only `xcrun metal` at runtime or build time! Built-in shaders need either precompiled SPIR-V + Indium reflection (compiled offline via `glslangValidator` during EdenOS build) OR a richer MSL/GLSL compiler path. |
| **Shader Pipeline (Runtime MSL)** | `Libraries/VulkanMetal/msl_to_indium.hpp:1-28`; `msl_to_spirv.cpp:1-664` | Lowers simple MSL vertex/fragment/kernel entry functions to Vulkan 1.3 GLSL 450 (`GL_EXT_buffer_reference` at binding 0 + separate `texture2D`/`sampler`) and compiles via Khronos `glslang` (`libglslang.a`, `libSPIRV.a`). | Regex/string-scanner (`msl_to_spirv.cpp:414-620`) does **not** support helper functions, `texturecube`, `depth2d`, `texture2d_array`, `sample(s, uv, level(lod))`, `sample_compare`, `#define` preprocessor macros, `[[color(1)]]`, or `SCNShaderModifiers` injection. |
| **Textures (Cubemaps, Mipmaps, MSAA, Arrays)** | `Frameworks/Metal/MTLTexture.h:12-65`; `Metal.m:119-130, 789-838, 1295-1340`; `eden_vkmetal.h:174-188`; `indium_bridge.cpp:321-390` | `MTLTextureDescriptor` declares `textureType` (`Cube`, `2DArray`, `2DMultisample`, `3D`), `mipmapLevelCount`, `sampleCount`, `arrayLength`. **Upstream `contrib/indium/include/indium/texture.hpp:13-85` already implements all of them!** | `Metal.m:123` ignores `mipmapped:` (`(void)mipmapped;`). `indium_bridge.cpp:330` hardcodes `texture2DDescriptor(pfmt, width, height, false)` (2D, 1 mip, 1 sample, 1 slice only!). `Metal.m:792, 818` ignores `mipmapLevel:` (`(void)level;`) and lacks `replaceRegion:mipmapLevel:slice:withBytes:bytesPerRow:bytesPerImage:`. `BlitCommandEncoder` (`eden_vkmetal.h:320-335`, `Metal.m:1113-1143`) omits `generateMipmapsForTexture:` even though `contrib/indium/include/indium/blit-command-encoder.hpp:33` implements it! |
| **Render Pipeline State (Blend, Stencil, MRT, MSAA)** | `Frameworks/Metal/MTLCommandBuffer.h:99-119`; `eden_vkmetal.h:133-143`; `indium_bridge.cpp:587-646`; `Metal.m:1503-1556` | Supports single color attachment, depth attachment (`Depth32Float`, `Depth24Unorm_Stencil8`), vertex descriptors (`MTLVertexDescriptor` with `PerVertex`/`PerInstance` step), and a single `blend_enable` boolean. | `indium_bridge.cpp:601-606` hardcodes `SourceAlpha`/`OneMinusSourceAlpha` blending — **blocks `SpriteKit` `SKBlendModeAdd`/`Subtract`/`Multiply`/`Screen`/`Replace` and `SceneKit` additive/premultiplied materials**. `MTLRenderPipelineColorAttachmentDescriptor` (`MTLCommandBuffer.h:99-102`) lacks `rgbBlendOperation`, `alphaBlendOperation`, `sourceRGBBlendFactor`, `destinationRGBBlendFactor`, `sourceAlphaBlendFactor`, `destinationAlphaBlendFactor`, `writeMask`. `MTLRenderPipelineDescriptor` lacks `stencilAttachmentPixelFormat`. **Upstream `contrib/indium/include/indium/render-pipeline.hpp:18-48` already supports all of these.** |
| **Render Command Encoder (Culling, Depth Bias, Stencil, Vertex Textures)** | `Frameworks/Metal/MTLCommandBuffer.h:142-158`; `eden_vkmetal.h:270-303`; `indium_bridge.cpp:718-817` | Supports `setRenderPipelineState`, `setDepthStencilState`, `setViewport`, `setScissorRect`, vertex/fragment buffers & bytes, fragment textures & samplers, `drawPrimitives` & `drawIndexedPrimitives` (including `instanceCount`). | Missing `setCullMode:`, `setFrontFacingWinding:`, `setDepthBias:slopeScale:clamp:` (essential for shadow maps!), `setTriangleFillMode:` (wireframe), `setStencilReferenceValue:` (essential for `SKCropNode`), `setVertexTexture:atIndex:`, `setVertexSamplerState:atIndex:`, and `MTLRenderPassDescriptor.stencilAttachment` / `resolveTexture` (MSAA) / slice+level target selection (for cubemap/shadow cascade rendering). **Upstream `contrib/indium/include/indium/render-command-encoder.hpp:40-96` already implements all of them!** |
| **Samplers & Depth-Stencil** | `Frameworks/Metal/MTLCommandBuffer.h:85-92`; `MTLDepthStencil.h:10-33`; `indium_bridge.cpp:393-431` | Basic min/mag filter (`Nearest`/`Linear`), `ClampToEdge`/`Repeat`, `normalizedCoordinates`, depth compare + write enable. | Missing `mipFilter` (trilinear mipmapping), `maxAnisotropy`, `compareFunction` (hardware PCF shadow sampling), `rAddressMode`, `borderColor`, and `MTLStencilDescriptor` (`frontFaceStencil`/`backFaceStencil`). **Upstream `contrib/indium/include/indium/sampler.hpp:13-27` and `depth-stencil.hpp:10-25` already implement all of them!** |
| **Compute, Heaps & Argument Buffers** | `Frameworks/Metal/MTLHeap.h`; `MTLArgumentEncoder.h`; `indium_bridge.cpp:434-584, 820-875` | `MTLComputePipelineState`, `MTLComputeCommandEncoder` (`dispatchThreadgroups`/`dispatchThreads`), `MTLHeap`, and `MTLArgumentEncoder` are wired and working via Indium. | Compute shaders can already drive GPU skeletal skinning (`SCNSkinner`), IBL cubemap prefiltering, and particle updates once texture array/cubemap/mipmap bindings are exposed. |
| **Dual-Arch (`arm64` HVF vs `amd64` TCG) Quirks** | `Frameworks/Metal/Makefile:32-38`; `Libraries/VulkanMetal/Makefile:14-24` | `arm64` targets `aarch64-apple-darwin19` (native NEON, Mesa Venus over VirtIO-GPU 3D on HVF). `amd64` strictly enforces `-mno-avx -mno-avx2` (`Libraries/VulkanMetal/Makefile:23`, `Frameworks/Metal/Makefile:36-37`) and runs over Mesa Lavapipe / SwiftShader under QEMU TCG. | Every new upstream C/C++ library (`Box2D`, `JoltPhysics`, `TinyUSDZ`, `Assimp`, `meshoptimizer`) MUST strictly obey `-mno-avx -mno-avx2` on `amd64` (SSE2 baseline only) or QEMU TCG will SIGILL immediately. Also note `Metal.m:1935` currently triggers `syncToIOSurface` CPU readback on `present` until `P8-GAME-4` lands zero-copy VirtIO blob export. |

### 2.2 `MetalKit.framework` Audit

| File (`file:line`) | Current Implementation | Missing / Broken for 2D/3D Stack |
| :--- | :--- | :--- |
| `Frameworks/MetalKit/MTKView.h:18-39` | `@interface MTKView : NSObject` — **not an `NSView` subclass!** Declares `delegate`, `device`, `frame`, `drawableSize`, `colorPixelFormat`, `depthStencilPixelFormat`, `clearColor`, `clearDepth`, `preferredFramesPerSecond`, `paused`, `enableSetNeedsDisplay`, `framebufferOnly`. | Must inherit from `NSView` (`wantsLayer = YES`, `makeBackingLayer` returning `CAMetalLayer`). Missing `sampleCount`, `depthStencilTexture`, `multisampleColorTexture`, `clearStencil`, `autoResizeDrawable`, `colorspace`. |
| `Frameworks/MetalKit/MetalKit.m:35-118` | Allocates an orphan `CAMetalLayer`, calls `[_metalLayer nextDrawable]` in `_ensureDrawable`, and `currentRenderPassDescriptor` (`lines 97-106`) populates **only** `colorAttachments[0]`. | Ignores `_depthStencilPixelFormat` and `_clearDepth` completely (no depth/stencil texture allocated or attached!). No `CADisplayLink` timer loop for `preferredFramesPerSecond` / `paused` / `enableSetNeedsDisplay`. Never notifies `delegate mtkView:drawableSizeWillChange:` on view resize or `2x` Retina `backingScaleFactor` change. |
| `Frameworks/MetalKit/MTKTextureLoader.h:1-22`; `MetalKit.m:121-155` | Declares only 3 option keys (`AllocateMipmaps`, `GenerateMipmaps`, `SRGB`) and a single method `newTextureWithData:options:error:`. | `MetalKit.m:134-154` ignores `options`, treats `data` as raw RGBA8 pixels in a forced square `side = floor(sqrt(len/4))`, does **not** decode PNG/JPEG/WebP/AVIF/EXR via `ImageIO`, does **not** parse KTX/DDS/PVR, does **not** generate mipmaps, and omits `newTextureWithContentsOfURL:`, `newTextureWithCGImage:`, `newTextureWithMDLTexture:`, `newTextureWithName:`, and async completion-handler variants. |
| `Frameworks/MetalKit/MetalKit.h:1-10`; `Makefile:1-34` | Umbrella header imports only `Metal.h`, `MTKView.h`, `MTKTextureLoader.h`. Links only `-framework Metal -framework Foundation -framework CoreFoundation`. | Completely missing `MTKModel.h` (`MTKMesh`, `MTKSubmesh`, `MTKMeshBuffer`, `MTKMeshBufferAllocator`, `MTKMetalVertexDescriptorFromModelIO`, `MTKModelIOVertexDescriptorFromMetal`, `MTKMetalVertexFormatFromModelIO`, `MTKModelIOVertexFormatFromMetal`). Must also link `AppKit`, `QuartzCore`, `ImageIO`, `CoreGraphics`, and `ModelIO`. |

### 2.3 Supporting Landed Frameworks (`QuartzCore`, `ImageIO`, `CoreText`, `OpenGL`)

- **`QuartzCore` (`CADisplayLink` & `CALayer`):** `Frameworks/QuartzCore/CADisplayLink.h:1-51` and `CADisplayLink.m:1-391` are **already landed and production-ready**, backed by `CVDisplayLink` (vblank-paced by `SkyLightServer`) with `preferredFramesPerSecond`, `preferredFrameRateRange`, `timestamp`, `duration`, `targetTimestamp`, and thread-safe `NSRunLoop`/`CFRunLoop` delivery. `MTKView`, `SKView`, and `SCNView` can drive their 60/120 Hz render/physics ticks directly off `CADisplayLink`.
- **`ImageIO` (`CGImageSource` & Codecs):** `Frameworks/ImageIO/CGImageSource.h:1-76` and `IIOCodecs.h:1-55` already provide full decode support for PNG, JPEG (`libjpeg-turbo`), WebP (`libwebp 1.6.0`), AVIF (`libavif 1.4.2` + `dav1d`), **OpenEXR (`TinyEXR 1.0.13` linear HDR float RGBA)**, TIFF, GIF, and ICNS. Having native OpenEXR HDR decoding already landed in `ImageIO` directly accelerates `SceneKit` HDR equirectangular IBL environment maps and `MTKTextureLoader` `RGBA16Float`/`RGBA32Float` uploads!
- **`CoreText` (`CTLine` / `CTFramesetter` / `CTFont`):** `Frameworks/CoreText/CTLine.h:1-75` provides full glyph shaping (`KTShaping`), `CTLineCreateWithAttributedString`, `CTLineGetTypographicBounds`, `CTLineGetImageBounds`, and `CTLineDraw` into a `CGContext` bitmap — ready to power `SKLabelNode` (2D sprites) and `SCNText` (glyph outline `CTFontCreatePathForGlyph` → extruded 3D mesh).
- **`OpenGL.framework` (`Frameworks/OpenGL/OpenGL.c:1-570`):** Thin Apple CGL wrapper over vendored **Mesa 24.3.4 EGL surfaceless + Gallium Zink** (`OpenGL.c:1-12, 95-120`) over Vulkan 1.3 (Venus → Lavapipe → SwiftShader) with automatic `softpipe` fallback, supporting OpenGL 2.1, 3.3 Core, and 4.1 Core profiles (`OpenGL.c:299-330`) plus zero-copy VirtIO-GPU `IOSurface` import (`OpenGL.c:432-490`). Ready to host `GLKit` (`GLKTextureLoader`, `GLKBaseEffect`, `GLKSkyboxEffect`).

### 2.4 Cross-Track Dependencies (`P8-GAME`, `P8-SUI`, `P8-DOC`)

- **`P8-GAME-3` (`Docs/research/gaming-gamecontroller-corehaptics-spatial-audio-architecture.md`):** Adds `AVAudioEnvironmentNode` + `AVAudio3DMixing` backed by `ValveSoftware/steam-audio` (`Apache-2.0`) + `libmysofa` (`BSD-3-Clause`). `SceneKit`'s `SCNAudioSource` / `SCNAudioPlayer` (`SCNNode.audioPlayers`) and `SpriteKit`'s `SKAudioNode` (`SKScene.listener`) will bind directly to `AVAudioEnvironmentNode` (with graceful stereo fallback if `P8-GAME-3` is not yet active).
- **`P8-SUI` (`Docs/research/swiftui-combine-attributegraph-architecture.md`):** Compiles `OpenSwiftUI` (`MIT`) under canonical `-module-name SwiftUI -enable-library-evolution` using `NSViewRepresentable` for AppKit hosting. `SceneView` and `SpriteView` will be implemented as thin Swift overlay adapters (`SwiftUI` overlays in `Libraries/SwiftOverlays/`) wrapping `SCNView` and `SKView` via `NSViewRepresentable` (zero coupling inside ObjC `SceneKit`/`SpriteKit`).
- **`P8-DOC-3` / `P8-DOC-4` (`Docs/research/quicklook-launchservices-uttype-document-architecture.md`):** `quicklookd` + `quicklookd-worker` (crash-isolated child with `RLIMIT_AS`/`RLIMIT_CPU`) and `QLPreviewPanel`/`QLPreviewView` route previews by `UTType` (`public.3d-content`, `com.pixar.universal-scene-description`, `com.pixar.universal-scene-description-mobile`, `public.geometry-definition-format`, `org.khronos.gltf`, `public.standard-tesselated-geometry-format`, `org.khronos.collada.digital-asset-exchange`). `ModelIO` + headless `SCNRenderer` plug directly into `quicklookd-worker` for 3D thumbnails and into `QLPreviewView` (`SCNView` with `allowsCameraControl = YES`) for interactive orbit previews!

---

## 3. Detailed Technical Design (Pillars 1–5)

### Pillar 1: `ModelIO.framework` + `MetalKit` (`MTKMesh`, `MTKView`, `MTKTextureLoader`)

#### 1.1 `Metal` / `VulkanMetal` Thin Prerequisite Extensions (Unlocking Landed Indium Features)
Before `SceneKit`/`SpriteKit` render a single frame, `P8-3D-1` extends `Libraries/VulkanMetal/eden_vkmetal.h`, `indium_bridge.cpp`, and `Frameworks/Metal/Metal.m` to expose features **already implemented inside `contrib/indium/`** (zero new Vulkan backend engineering):
1. **Textures (`indium_bridge.cpp:321-390`):** Add `eden_vkm_texture_create_ex(...)` accepting `texture_type` (`2D`, `Cube`, `2DArray`, `2DMultisample`, `3D`), `depth`, `mipmap_levels`, `sample_count`, `array_length`, and add `level`/`slice`/`bytes_per_image` parameters to `eden_vkm_texture_upload`/`readback`. Wire `MTLTextureDescriptor.textureCubeDescriptorWithPixelFormat:size:mipmapped:` and `MTLBlitCommandEncoder.generateMipmapsForTexture:` (`Indium::BlitCommandEncoder::generateMipmapsForTexture`).
2. **Pipelines & Blending (`indium_bridge.cpp:587-646`):** Replace single `blend_enable` with per-attachment `eden_vkm_color_att_desc_t` (up to 4 MRTs) carrying `MTLBlendFactor` (RGB/Alpha src/dst), `MTLBlendOperation` (`Add`, `Subtract`, `ReverseSubtract`, `Min`, `Max`), and `MTLColorWriteMask`, plus `stencil_fmt` and `sample_count`.
3. **Render Encoder & Samplers (`indium_bridge.cpp:393-431, 718-817`):** Expose `setCullMode`, `setFrontFacingWinding`, `setDepthBias`, `setTriangleFillMode`, `setStencilReferenceValue`, `setVertexTexture`, `setVertexSamplerState`, `stencilAttachment` + `resolveTexture` + `level`/`slice` on `MTLRenderPassDescriptor`, `MTLStencilDescriptor` on `MTLDepthStencilDescriptor`, and `mipFilter`/`maxAnisotropy`/`compareFunction`/`rAddressMode` on `MTLSamplerDescriptor`.
4. **Built-In Shader Strategy (Zero Runtime `xcrun metal` Dependency):**
   - **Built-in `SpriteKit` & `SceneKit` shaders** are authored in clean **Vulkan 1.3 GLSL 450** (using Indium's exact `GL_EXT_buffer_reference` binding-0 address block + separate `texture2D`/`textureCube`/`sampler`/`samplerShadow` convention) and **precompiled at EdenOS build time** via Khronos `glslangValidator` into embedded SPIR-V 1.6 bytecode + reflection tables loaded directly into `Indium::Device::newLibrary(spirv, len, reflection)`. Zero runtime shader compilation stalls, 100% deterministic across `arm64` and `amd64`, zero host `xcrun metal` dependency!
   - **Dynamic `SCNShaderModifiers` & `SKShader`:** Compile user MSL/GLSL snippets at runtime using an upgraded `msl_to_spirv.cpp` (supporting `#define`, helper functions, `texturecube`, `depth2d`, and `sampler::sample(..., level(lod))`) through the already-linked `libglslang.a`, cached by SHA-256 in `Indium::TranslationStore`.

#### 1.2 `MetalKit.framework` Upgrade (`MTKView`, `MTKTextureLoader`, `MTKMesh`)
- **`MTKView : NSView` (`Frameworks/MetalKit/MTKView.h`, `MTKView.m`):**
  - Re-parent `MTKView` from `NSObject` to `NSView` (`wantsLayer = YES`; `makeBackingLayer` returns `CAMetalLayer`).
  - Automatically observe `frame`/`bounds` and `window.backingScaleFactor` (`2.0` on Retina) when `autoResizeDrawable == YES`, updating `_metalLayer.drawableSize` and invoking `[delegate mtkView:self drawableSizeWillChange:drawableSize]`.
  - Lazily allocate and resize `_depthStencilTexture` (`MTLStorageModePrivate`, `MTLTextureUsageRenderTarget`) whenever `depthStencilPixelFormat != MTLPixelFormatInvalid`, and `_multisampleColorTexture` whenever `sampleCount > 1`, attaching both (plus `resolveTexture` for MSAA) in `currentRenderPassDescriptor`.
  - Wire a `CADisplayLink` (`QuartzCore/CADisplayLink.h`) respecting `paused`, `preferredFramesPerSecond`, and `enableSetNeedsDisplay` (when `YES`, only draws inside `drawRect:` / `setNeedsDisplay:`).
- **`MTKTextureLoader` (`Frameworks/MetalKit/MTKTextureLoader.m`):**
  - Implement `newTextureWithData:options:error:`, `newTextureWithContentsOfURL:options:error:`, `newTextureWithCGImage:options:error:`, `newTextureWithMDLTexture:options:error:`, `newTextureWithName:scaleFactor:bundle:options:error:`, and async `completionHandler:` variants.
  - **Decode pipeline:**
    1. Sniff magic bytes for **KTX1 / KTX2** (`\xABKTX `) and **DDS** (`DDS `) for pre-mipmapped/cubemap/BCn/ASTC textures (minimal clean-room parser ~350 LOC).
    2. Otherwise decode via **`ImageIO`** (`CGImageSourceCreateWithData` → `CGImageRef`), preserving linear float HDR (`RGBA16Float`/`RGBA32Float`) for OpenEXR (`TinyEXR`) and converting SDR images to premultiplied or straight RGBA8 (`MTLPixelFormatRGBA8Unorm` or `RGBA8Unorm_sRGB` per `MTKTextureLoaderOptionSRGB`).
    3. Honor `MTKTextureLoaderOptionOrigin` (`TopLeft`/`BottomLeft` Y-flip), `MTKTextureLoaderOptionTextureUsage`, `MTKTextureLoaderOptionTextureStorageMode`, `MTKTextureLoaderOptionAllocateMipmaps`, and `MTKTextureLoaderOptionGenerateMipmaps` (encoding `generateMipmapsForTexture:` on a transient command buffer).
- **`MTKMesh` / `MTKSubmesh` / `MTKMeshBufferAllocator` (`Frameworks/MetalKit/MTKModel.h`, `MTKModel.m`):**
  - `MTKMeshBufferAllocator : NSObject <MDLMeshBufferAllocator>`: allocates `MTKMeshBuffer : NSObject <MDLMeshBuffer>` backed directly by `id<MTLBuffer>` (`MTLResourceStorageModeShared`).
  - `MTKMesh`: `+newMeshesFromAsset:device:sourceMeshes:error:` and `-initWithMesh:device:error:`, converting `MDLMesh` vertex buffers, `MDLVertexDescriptor`, and `MDLSubmesh` index buffers (`MTLPrimitiveType`, `MTLIndexType`, `indexCount`, `indexBuffer`, `indexBufferOffset`) with zero redundant copies when the `MDLAsset` was loaded using `MTKMeshBufferAllocator`.
  - `MTKMetalVertexDescriptorFromModelIO(MDLVertexDescriptor *)`, `MTKModelIOVertexDescriptorFromMetal(MTLVertexDescriptor *)`, `MTKMetalVertexFormatFromModelIO(MDLVertexFormat)`, `MTKModelIOVertexFormatFromMetal(MTLVertexFormat)` — exact 1:1 Apple enum mapping.

#### 1.3 `ModelIO.framework` Architecture & Asset Format Routing
- **Exact macOS ABI (`Frameworks/ModelIO/`):**
  - Core graph: `MDLObject`, `MDLObjectContainer`, `MDLTransform` (`<MDLTransformComponent>` with 4×4 `simd_float4x4` matrix, translation/rotation/scale, keyframed time-sampled evaluation), `MDLAsset` (`initWithURL:vertexDescriptor:bufferAllocator:`, `canImportFileExtension:`, `canExportFileExtension:`, `exportAssetToURL:error:`, `loadTextures`, `boundingBox`, `childObjectsOfClass:`).
  - Geometry: `MDLMesh` (plus procedural factories: `newBoxWithDimensions:segments:geometryType:inwardNormals:allocator:`, `newEllipsoidWithRadii:...`, `newCylinderWithHeight:...`, `newConeWithHeight:...`, `newPlaneWithDimensions:...`, `newIcosahedronWithRadius:...`, `addNormalsWithAttributeNamed:creaseThreshold:`, `addTangentBasisForTextureCoordinateAttributeNamed:normalAttributeNamed:tangentAttributeNamed:` via **MikkTSpace** `Zlib`), `MDLSubmesh`, `MDLVertexDescriptor`, `MDLVertexAttribute` (`MDLVertexAttributePosition`, `Normal`, `TextureCoordinate`, `Tangent`, `Bitangent`, `Color`, `JointIndices`, `JointWeights`, `OcclusionValue`), `MDLMeshBufferDataAllocator`.
  - Materials & Textures: `MDLMaterial`, `MDLMaterialProperty` (`MDLMaterialSemanticBaseColor`, `Metallic`, `Roughness`, `Emission`, `AmbientOcclusion`, `TangentSpaceNormal`, `Opacity`, `Specular`, `Subsurface`), `MDLScatteringFunction` / `MDLPhysicallyPlausibleScatteringFunction`, `MDLTexture`, `MDLURLTexture`, `MDLSkyCubeTexture` (Hosek-Wilkie procedural sky), `MDLNoiseTexture`, `MDLColorSwatchTexture`.
  - Cameras, Lights & Voxels: `MDLCamera`, `MDLPhysicallyPlausibleLight` / `MDLAreaLight` / `MDLPhotometricLight`, `MDLVoxelArray`.
- **Format Parser Architecture (Lean Upstream-First Routing — Zero Heavyweight Bloat):**

| Format(s) | Selected Upstream Parser | License | Why Chosen Over Alternatives |
| :--- | :--- | :--- | :--- |
| **USD / USDA / USDC / USDZ** (`.usd`, `.usda`, `.usdc`, `.usdz`) | **`lighttransport/tinyusdz`** (`v0.9.4+`, C++17, zero external deps, Tydra render-scene converter) | **`Apache-2.0`** | **~3–5 MB** dylib, zero Boost/TBB/Python dependencies, parses binary Crate (`.usdc`), ASCII (`.usda`), and uncompressed ZIP archives (`.usdz`) including `UsdPreviewSurface` PBR materials and `UsdSkel` skeletons. Contrast with Pixar **`OpenUSD`** (`TOST-1.0` modified Apache-2.0): requires TBB, Boost/Python, OpenSubdiv, >150 MB binaries and 45+ min dual-arch cross-build. |
| **glTF 2.0 / GLB** (`.gltf`, `.glb`) | **`jkuhlmann/cgltf`** (`v1.15`, single-header C99, ~200 KB) | **`MIT`** | Industry standard (used by Filament, bgfx, raylib); supports PBR metallic-roughness, skins, morph targets, `KHR_materials_unlit`, `EXT_meshopt_compression`, `KHR_texture_transform`, and `cgltf_write.h` for export. Zero C++ ABI overhead. |
| **Wavefront OBJ / MTL** (`.obj`, `.mtl`) | **`tinyobjloader/tinyobjloader`** (`v2.0.0rc13`, single-header C++) | **`MIT`** | Tiny (~100 KB), fast, handles arbitrary polygon triangulation (`earcut`), PBR `.mtl` extensions (`Pm`/`Pr`/`Ke`/`norm`), and vertex deduplication. |
| **COLLADA (`.dae`), STL (`.stl`), PLY (`.ply`), FBX, 3DS** | **`assimp/assimp`** (trimmed CMake build: `-DASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT=OFF -DASSIMP_BUILD_COLLADA_IMPORTER=ON -DASSIMP_BUILD_STL_IMPORTER=ON -DASSIMP_BUILD_PLY_IMPORTER=ON -DASSIMP_BUILD_FBX_IMPORTER=ON`) | **`BSD-3-Clause`** | Trimming Assimp to only the formats not handled by TinyUSDZ/cgltf/tinyobjloader cuts binary size from ~28 MB down to **~4–5 MB** while reusing in-tree `Libraries/zlib` (zero duplicate zlib!). Note: **Alembic (`.abc`)** is deferred to optional Phase 2 (requires Imath/HDF5/Ogawa) unless an app specifically demands it. |
| **Mesh Optimization & Tangent Space** | **`zeux/meshoptimizer`** (`v1.3`, `MIT`) + **`mmikk/MikkTSpace`** (`Zlib`) | **`MIT` / `Zlib`** | `meshoptimizer` provides vertex-cache/overdraw/fetch optimization, LOD simplification, and `EXT_meshopt_compression` decoding. `MikkTSpace` provides Apple/Blender/glTF-identical tangent basis generation for `MDLMesh.addTangentBasis...`. |

- **Dataflow (`Asset → MDLAsset → MTKMesh → SCNGeometry`):**
  1. `MDLAsset` dispatches by extension/magic to `TinyUSDZ` / `cgltf` / `tinyobjloader` / `Assimp`.
  2. Parsed vertices are deduplicated & cache-optimized (`meshoptimizer`), normals/tangents generated if absent (`MikkTSpace`), and packed directly into `MDLMeshBufferAllocator` (`MTKMeshBufferAllocator` → shared `id<MTLBuffer>`).
  3. `SCNSceneSource` / `SCNNode(mdlObject:)` / `SCNGeometry(mdlMesh:)` consumes `MDLAsset` directly, mapping `MDLMaterialProperty` PBR semantics 1:1 to `SCNMaterial` (`diffuse`/`metalness`/`roughness`/`normal`/`ambientOcclusion`/`emission`).

---

### Pillar 2: `SpriteKit.framework` (2D Scene Graph, Batched Metal Renderer & 2D Physics)

#### 2.1 Exact macOS ABI Surface (`Frameworks/SpriteKit/`)
- **View & Renderer:** `SKView : NSView` (backed by `CAMetalLayer` + `CADisplayLink`; `presentScene:`, `presentScene:transition:`, `showsFPS`, `showsNodeCount`, `showsDrawCount`, `showsPhysics`, `ignoresSiblingOrder`, `preferredFramesPerSecond`, `paused`, `textureFromNode:`, `textureFromNode:crop:`), `SKRenderer` (headless / external `MTLRenderCommandEncoder` rendering: `rendererWithDevice:`, `updateAtTime:`, `renderWithViewport:commandBuffer:renderPassDescriptor:`), `SKScene : SKEffectNode` (`size`, `scaleMode`, `anchorPoint`, `backgroundColor`, `camera`, `physicsWorld`, `listener`, `update:`, `didEvaluateActions`, `didSimulatePhysics`, `didApplyConstraints`, `didFinishUpdate`, `convertPointFromView:`, `convertPointToView:`).
- **Node Hierarchy:** `SKNode` (`position`, `zPosition`, `zRotation`, `xScale`, `yScale`, `alpha`, `hidden`, `speed`, `paused`, `name`, `userData`, `physicsBody`, `constraints`, `runAction:`, `childNodeWithName:`, `enumerateChildNodesWithName:usingBlock:`, `nodesAtPoint:`, `calculateAccumulatedFrame`), `SKSpriteNode` (`texture`, `color`, `colorBlendFactor`, `size`, `anchorPoint`, `centerRect` 9-slice, `blendMode`, `shader`, `lightingBitMask`, `shadowCastBitMask`, `normalTexture`), `SKLabelNode` (`text`, `attributedText`, `fontName`, `fontSize`, `fontColor`, `horizontalAlignmentMode`, `verticalAlignmentMode`, `lineBreakMode`, `numberOfLines`, `preferredMaxLayoutWidth` — rasterized via **`CoreText`** `CTFramesetter`/`CTLine` into cached `2x` Retina `SKTexture`!), `SKShapeNode` (`path` `CGPathRef`, `fillColor`, `strokeColor`, `lineWidth`, `glowWidth`, `lineCap`, `lineJoin` — tessellated via `CGPathApply` + earcut/stroke extrusion or `Onyx2D` bitmap cache), `SKCropNode` (stencil buffer mask via `MTLStencilDescriptor`), `SKEffectNode` (offscreen `MTLTexture` + `CIFilter`/`SKShader`), `SKEmitterNode` (CPU/GPU ring-buffered particle emitter with birthRate, lifetime, speed, emissionAngle, color/scale/alpha keyframes), `SKTileMapNode` / `SKTileSet` / `SKTileGroup`, `SKCameraNode`, `SKLightNode`, `SKAudioNode`.
- **Textures, Actions & Transitions:** `SKTexture` (`textureWithImageNamed:`, `textureWithCGImage:`, `textureWithData:size:`, `textureWithRect:inTexture:`, `filteringMode`, `usesMipmaps`), `SKTextureAtlas` (reads `.atlas` folders and SpriteKit `.atlasc` plists), `SKAction` (move/rotate/scale/fade/colorize/animateWithTextures/resize/followPath/sequence/group/repeat/repeatForever/wait/runBlock/removeFromParent/playSoundFileNamed + `SKActionTimingMode` & custom `timingFunction`), `SKTransition` (`crossFade`, `fadeWithColor`, `pushWithDirection`, `moveInWithDirection`, `revealWithDirection`, `doorsOpenHorizontal`), `SKShader` / `SKUniform`.
- **2D Physics & Fields:** `SKPhysicsWorld` (`gravity`, `speed`, `contactDelegate`, `addJoint:`, `removeJoint:`, `bodyAtPoint:`, `bodyInRect:`, `bodyAlongRayStart:end:`, `enumerateBodies...`), `SKPhysicsBody` (`bodyWithCircleOfRadius:`, `bodyWithRectangleOfSize:`, `bodyWithPolygonFromPath:`, `bodyWithEdgeLoopFromRect:`, `bodyWithEdgeChainFromPath:`, `bodyWithTexture:alphaThreshold:size:`, `bodyWithBodies:`, `dynamic`, `affectedByGravity`, `allowsRotation`, `pinned`, `mass`, `density`, `area`, `friction`, `restitution`, `linearDamping`, `angularDamping`, `velocity`, `angularVelocity`, `categoryBitMask`, `collisionBitMask`, `contactTestBitMask`, `fieldBitMask`, `usesPreciseCollisionDetection`, `applyForce:`, `applyImpulse:`, `applyTorque:`), `SKPhysicsJointPin` / `Fixed` / `Sliding` / `Spring` / `Limit`, `SKFieldNode` (radialGravity, linearGravity, drag, vortex, spring, noise, turbulence).

#### 2.2 Upstream 2D Physics Evaluation: `Box2D` v3.1+ vs. `Chipmunk2D`
- **Historical & Semantic Fact:** Apple's own `SpriteKit` (`PhysicsKit.framework`) wraps **Box2D** (using a fixed `150.0` points-per-meter `PTM_RATIO` scaling factor).
- **Comparison:**
  - **`erincatto/box2d` (`v3.1.1` / `v3.2`, `MIT`, portable C17):** Rewritten in clean C17 with Soft Step solver, continuous collision detection (CCD for `usesPreciseCollisionDetection`), island-based sleeping, deterministic cross-platform simulation, SSE2 default on `x86_64` (AVX2 opt-in, disabled on EdenOS `amd64` TCG!) + NEON on `arm64`, `b2Shape_SetFilter` supporting 64-bit `categoryBits`/`maskBits`, revolute/prismatic/distance/weld/motor joints, and zero C++ STL/exception bloat (~180 KB static library).
  - **`slembcke/Chipmunk2D` (`MIT`, C99):** Mature and small, but less active upstream, lacks Box2D v3's Soft Step solver stability and CCD parity with Apple's `SKPhysicsBody`, and has different damping/restitution mixing behavior.
- **Verdict:** **Adopt `Box2D` v3.1.1+ (`MIT`)**.
  - **Exact `SKPhysicsBody` Mapping:**
    - Unit conversion: `1 meter = 150.0 pt` (`kSKPointsPerMeter = 150.0f`).
    - Bitmask mapping: `Box2D` `b2Filter.categoryBits = body.categoryBitMask`, `b2Filter.maskBits = body.collisionBitMask | body.contactTestBitMask`. In `b2World_SetPreSolveCallback`, if `(A.category & B.collision) == 0 && (B.category & A.collision) == 0`, return `false` (contact event still fires for `contactTestBitMask`, zero physical impulse applied — exact Apple `SpriteKit` semantics!).
    - Alpha-mask body (`bodyWithTexture:alphaThreshold:size:`): Extract contour via Marching Squares → Douglas-Peucker simplification → convex decomposition (earcut) → compound `b2Polygon` shapes.
    - Fixed-timestep accumulator (`dt = 1.0 / 60.0`, max 4 substeps) inside `SKRenderer.updateAtTime:` ensuring bit-identical physics replay across `arm64` and `amd64`.

#### 2.3 Batched Metal 2D Renderer
- **Traversal & Sorting:** Walk the `SKScene` tree computing world affine transforms and effective alpha. When `ignoresSiblingOrder == NO`, emit in strict tree order grouped by `zPosition`; when `ignoresSiblingOrder == YES`, sort by `(zPosition, blendMode, textureID)` to maximize batching.
- **Dynamic Quad Batcher:** Pack sprite/label/particle quads into a ring-buffered `MTLBuffer` (`SKVertex { float2 pos; float2 uv; float4 color; float colorBlend; }`), flushing a single `drawIndexedPrimitives:` call per `(pipelineState/blendMode, texture, shader)` state change.
- **Blend Modes:** Pre-built `MTLRenderPipelineState` variants for all 6 `SKBlendMode`s (`Alpha`, `Add`, `Subtract`, `Multiply`, `Screen`, `Replace`) using the extended `eden_vkm_color_att_desc_t` blend factors/ops from `P8-3D-1`.
- **Offscreen & Headless CI:** `SKView.textureFromNode:` and `SKRenderer` render directly into an offscreen `MTLTexture` (`BGRA8Unorm`), enabling deterministic pixel-checksum CI gates on both `arm64` HVF and `amd64` TCG without requiring a live desktop window.

---

### Pillar 3: `SceneKit.framework` (3D Scene Graph, PBR Metal Renderer, Skeletal Animation & 3D Physics)

#### 3.1 Exact macOS ABI Surface (`Frameworks/SceneKit/`)
- **View & Renderer:** `SCNView : NSView` (`scene`, `pointOfView`, `allowsCameraControl` with orbit/pan/zoom trackball controller, `autoenablesDefaultLighting`, `antialiasingMode`, `showsStatistics`, `preferredFramesPerSecond`, `playing`, `loops`, `rendersContinuously`, `snapshot`, `hitTest:options:`, `projectPoint:`, `unprojectPoint:`), `SCNRenderer` (`rendererWithDevice:options:`, `renderAtTime:viewport:commandBuffer:passDescriptor:`, `snapshotAtTime:withSize:antialiasingMode:`), `SCNScene` (`rootNode`, `background`, `lightingEnvironment`, `physicsWorld`, `fogStartDistance`/`fogEndDistance`/`fogColor`, `sceneNamed:`, `sceneWithURL:options:error:`, `sceneWithMDLAsset:`).
- **Node & Geometry:** `SCNNode` (`position`, `eulerAngles`, `orientation` quaternion, `rotation` axis-angle, `scale`, `transform` `SCNMatrix4`, `worldTransform`, `presentationNode`, `geometry`, `camera`, `light`, `skinner`, `morpher`, `physicsBody`, `particleSystems`, `audioPlayers`, `constraints`, `filters`, `runAction:`, `hitTestWithSegmentFromPoint:toPoint:options:`, `nodeWithMDLObject:`), `SCNGeometry`, `SCNGeometrySource` (Vertex, Normal, Color, Texcoord, Tangent, BoneWeights, BoneIndices), `SCNGeometryElement` (Triangles, TriangleStrip, Line, Point), built-in primitives (`SCNBox`, `SCNSphere`, `SCNCylinder`, `SCNCone`, `SCNTorus`, `SCNPlane`, `SCNFloor`, `SCNCapsule`, `SCNTube`, `SCNPyramid`, `SCNText` via `CoreText` glyph path extrusion, `SCNShape`).
- **Materials, Lights & Camera:** `SCNMaterial` (`lightingModelName`: `SCNLightingModelPhysicallyBased`, `Blinn`, `Phong`, `Lambert`, `Constant`; `SCNMaterialProperty` slots: `diffuse`, `metalness`, `roughness`, `normal`, `ambientOcclusion`, `emission`, `specular`, `transparent`, `multiply`, `selfIllumination`, `clearCoat`, `clearCoatRoughness`; `doubleSided`, `cullMode`, `transparencyMode`, `blendMode`, `writesToDepthBuffer`, `readsFromDepthBuffer`), `SCNLight` (`Ambient`, `Omni`, `Directional`, `Spot`, `Probe`, `Area`; `color`, `intensity`, `temperature`, `castsShadow`, `shadowRadius`, `shadowMapSize`, `shadowSampleCount`, `shadowBias`, `attenuationStartDistance`/`EndDistance`/`FalloffExponent`), `SCNCamera` (`fieldOfView`, `zNear`, `zFar`, `usesOrthographicProjection`, `orthographicScale`, `wantsHDR`, `exposureOffset`, `bloomIntensity`, `bloomThreshold`).
- **Animation, Skinning & Shaders:** `SCNAction`, `CAAnimation` / `SCNAnimationPlayer` (keyframe tracks for node transforms, skeletal joints, and morph weights), `SCNSkinner` (skeleton root, `bones`, `boneInverseBindTransforms`, GPU linear-blend skinning up to 128 joints/mesh in vertex shader), `SCNMorpher` (blend shapes), `SCNParticleSystem`, `SCNShadable` (`SCNProgram`, `SCNShaderModifiers`: `Geometry`, `Surface`, `LightingModel`, `Fragment` entry points).
- **3D Physics & Picking:** `SCNPhysicsWorld` (`gravity`, `speed`, `timeStep`, `contactDelegate`, `addBehavior:`, `rayTestWithSegmentFromPoint:toPoint:options:`, `convexSweepTestWithShape:fromTransform:toTransform:options:`, `contactTestBetweenBody:andBody:options:`), `SCNPhysicsBody` (`Static`, `Dynamic`, `Kinematic`, `mass`, `friction`, `rollingFriction`, `restitution`, `damping`, `angularDamping`, `velocity`, `angularVelocity`, `categoryBitMask`, `collisionBitMask`, `contactTestBitMask`, `applyForce:impulse:`, `applyTorque:impulse:`), `SCNPhysicsShape` (Box, Sphere, Cylinder, Capsule, ConvexHull, ConcavePolyhedron, Compound), `SCNPhysicsHingeJoint` / `BallSocketJoint` / `SliderJoint` / `Vehicle`, `SCNHitTestResult`.

#### 3.2 Metal PBR & Shadow Rendering Pipeline
Each frame (`SCNRenderer.renderAtTime:viewport:commandBuffer:passDescriptor:`):
1. **Scene Update & Culling:** Advance `SCNAction` / `SCNAnimationPlayer` / `SCNPhysicsWorld`, compute world transforms + `presentationNode` snapshots, extract camera frustum planes, frustum-cull `SCNNode` AABBs, and partition drawables into **Opaque** (sorted front-to-back by material/pipeline) and **Transparent** (sorted back-to-front by view-space depth).
2. **IBL Prefiltering Pass (On `lightingEnvironment.contents` Change):**
   - If `lightingEnvironment.contents` is an equirectangular HDR texture (e.g. OpenEXR decoded via `ImageIO`), a one-time Metal compute/render pass converts it to a `MTLTextureTypeCube` (`RGBA16Float`), generates a diffuse irradiance cubemap (cosine-weighted hemisphere convolution), generates a GGX prefiltered specular mip-chain (`roughness = mip / (maxMip - 1)`), and computes a 256×256 `RG16Float` split-sum BRDF integration LUT (cached globally per `MTLDevice`).
3. **Shadow Map Pass(es):**
   - For each shadow-casting `Directional` or `Spot` light (up to 4 active shadow maps), render opaque casters into a `MTLPixelFormatDepth32Float` shadow texture (`shadowMapSize`, default 1024×1024) with `setDepthBias:slopeScale:clamp:` and front-face culling to eliminate shadow acne.
4. **Main Forward PBR Pass (`RGBA16Float` HDR target when `wantsHDR`, else `BGRA8Unorm` + `Depth32Float`):**
   - **Vertex Stage:** Applies optional GPU linear-blend skinning (`SCNSkinner` bone matrix palette in `buffer(2)`) and morph targets (`SCNMorpher`), outputs world position, world normal, tangent-bitangent-normal (TBN) frame, UVs, and light-space shadow coordinates.
   - **Fragment Stage (Cook-Torrance GGX Microfacet PBR):**
     - Trowbridge-Reitz GGX normal distribution $D(\mathbf{n}, \mathbf{h}, \alpha)$, Smith-GGX height-correlated visibility $V(\mathbf{n}, \mathbf{v}, \mathbf{l}, \alpha)$, Schlick Fresnel $F(\mathbf{v}, \mathbf{h}, F_0)$ where $F_0 = \text{mix}(0.04, \text{albedo}, \text{metallic})$.
     - Direct lighting loop over up to 8 active lights (Directional/Omni/Spot) modulated by 3×3 PCF shadow visibility (`sample_compare` or manual depth PCF).
     - Indirect IBL lighting: diffuse irradiance + roughness-mipmapped specular reflection × split-sum BRDF LUT, modulated by `ambientOcclusion`, plus `emission`.
     - Legacy `Blinn`/`Phong`/`Lambert`/`Constant` lighting models implemented as clean shader permutations in the same uber-pipeline.
5. **Post-Process Pass (Optional HDR Tone-Mapping & Bloom):**
   - When `camera.wantsHDR == YES`, apply ACES filmic tone-mapping + sRGB OETF (and optional Dual-Kawase bloom when `bloomIntensity > 0`) into the swapchain drawable.
6. **Shader Compilation (Zero `xcrun metal` Dependency):**
   - Built-in PBR / Blinn / Shadow / Skybox / IBL / Skinning shaders are precompiled at EdenOS build time from Vulkan 1.3 GLSL 450 → SPIR-V 1.6 via `glslangValidator` and embedded in `SceneKit.framework`.
   - User `SCNShaderModifiers` inject user GLSL/MSL snippets at the 4 Apple entry-point hooks (`_geometry`, `_surface`, `_lightingContribution`, `_output`) and compile at runtime via `libeden_vkmetal`'s `glslang` pipeline (SHA-256 cached).

#### 3.3 Upstream 3D Physics Evaluation: `JoltPhysics` v5.6 vs. `Bullet3`

| Criterion | **`jrouwe/JoltPhysics`** (`v5.6.0`, `MIT`) | **`bulletphysics/bullet3`** (`v3.25`, `Zlib`) |
| :--- | :--- | :--- |
| **License** | **`MIT`** (zero copyleft) | **`Zlib`** (core; note `Extras/` has mixed licenses — must exclude) |
| **Determinism (`arm64` vs `amd64`)** | **First-class `-DCROSS_PLATFORM_DETERMINISTIC=ON`** (replaces `std::sin`/`cos`/`sort` with bit-identical cross-platform implementations; ~8% overhead, ideal for dual-arch CI parity!). | No built-in cross-platform determinism across ARM64 NEON vs x86_64 SSE2. |
| **SIMD & `amd64` TCG Safety** | Explicit CMake flags: on `amd64` set `-DUSE_SSE4_1=OFF -DUSE_SSE4_2=OFF -DUSE_AVX=OFF -DUSE_AVX2=OFF -DUSE_AVX512=OFF -DUSE_F16C=OFF -DUSE_LZCNT=OFF -DUSE_TZCNT=OFF -DUSE_FMADD=OFF` (pure **SSE2** baseline — 100% safe under QEMU TCG!). On `arm64`, uses native Armv8-A **NEON**. | Uses scalar/SSE2 by default, but legacy codebase has fewer explicit ISA guards. |
| **Feature Parity with `SCNPhysicsWorld`** | Static/Dynamic/Kinematic bodies, Box/Sphere/Cylinder/Capsule/ConvexHull/Mesh/Compound shapes, Ray/Shape sweeps, Hinge/Point/Slider/SixDOF constraints, `VehicleConstraint` (wheeled vehicle for `SCNPhysicsVehicle`), lock-free multi-threaded job graph, zero RTTI, zero C++ exceptions! | Full feature parity including `btRaycastVehicle`, but single-threaded default solver and aging C++03/11 architecture. |
| **Binary Footprint** | **~1.8–2.5 MB** static library (with `JPH_USE_VK/MTL/DX12=OFF`). | ~3.0–4.0 MB static library. |

- **Verdict:** **Adopt `JoltPhysics` v5.6 (`MIT`)** with `-DCROSS_PLATFORM_DETERMINISTIC=ON` and strict SSE2-only flags on `amd64` (native NEON on `arm64`). Its lock-free job system, `VehicleConstraint`, zero-exception C++17 build, and bit-identical cross-arch determinism make it the clear modern winner over `Bullet3` (which remains a clean `Zlib` fallback if any niche `SCNPhysicsField` edge case arises).

---

### Pillar 4: `GLKit.framework` & `GameplayKit.framework`

#### 4.1 `GLKit.framework` (`Frameworks/GLKit/`)
- **`GLKMath` (`GLKVector2/3/4`, `GLKMatrix2/3/4`, `GLKQuaternion`, `GLKMatrixStack`):**
  - Exact Apple C union/struct ABI (`GLKVector3 { struct { float x, y, z; }; float v[3]; }`, 16-byte aligned `GLKVector4`/`GLKMatrix4`/`GLKQuaternion`), both `static __inline__` headers AND exported non-inline symbols in `GLKit.framework` (`GLKMatrix4Invert`, `GLKMatrix4InvertAndTranspose`, `GLKMatrix3Invert`, `GLKQuaternionSlerp`, `GLKMatrixStackCreate`, etc.) so unmodified macOS binaries linking `GLKit` resolve every symbol on both `arm64` and `amd64`.
- **`GLKTextureLoader`:**
  - Decodes PNG/JPEG/WebP/EXR/TIFF via **`ImageIO`** (`CGImageSource`) and KTX/DDS via the shared `ModelIO`/`MetalKit` texture helper, then uploads into the current `CGLContextObj` (`Frameworks/OpenGL/OpenGL.c`, Mesa 24.3.4 Zink) via `glGenTextures`, `glTexImage2D` / `GL_TEXTURE_CUBE_MAP`, and `glGenerateMipmap` (honoring `GLKTextureLoaderOriginBottomLeft`, `GLKTextureLoaderGenerateMipmaps`, `GLKTextureLoaderSRGB`).
- **`GLKBaseEffect` & `GLKSkyboxEffect`:**
  - Implements Apple's fixed-function-style OpenGL ES/Core shader wrapper (`transform` modelview/projection, `light0..2` Phong/Blinn lighting, `material`, `texture2d0..1`, `fog`, `useConstantColor`) by generating/caching GLSL 330 Core shaders compiled directly by Mesa Zink (`OpenGL.framework`) and binding uniforms on `prepareToDraw`.
- **`GLKMesh` / `GLKSubmesh` / `GLKMeshBufferAllocator`:**
  - Thin bridge to `ModelIO` (`MDLAsset`/`MDLMesh`), allocating `GL_ARRAY_BUFFER` / `GL_ELEMENT_ARRAY_BUFFER` VBOs in the active OpenGL context (`+newMeshesFromAsset:sourceMeshes:error:`).

#### 4.2 `GameplayKit.framework` (`Frameworks/GameplayKit/`)
Pure deterministic C++/ObjC algorithms with zero GPU dependency (ideal for game AI, procedural generation, and headless server/CI simulations):
- **`GKRandomSource` (`GKRandom` protocol):**
  - `GKARC4RandomSource` (RC4 keystream with exact seedable state + `dropValuesWithCount:`), `GKLinearCongruentialRandomSource` (64-bit LCG: `state = state * 6364136223846793005ULL + 1442695040888963407ULL`), `GKMersenneTwisterRandomSource` (standard `std::mt19937_64`), `GKRandomDistribution` / `GKGaussianDistribution` / `GKShuffledDistribution`.
- **`GKNoise` / `GKNoiseSource` / `GKNoiseMap`:**
  - Powered by **`Auburn/FastNoiseLite`** (`MIT`, single-header C/C++, ~40 KB, zero external deps!) providing Perlin (`GKPerlinNoiseSource`), Billow (`GKBillowNoiseSource`), Ridged (`GKRidgedNoiseSource`), Voronoi (`GKVoronoiNoiseSource`), Cylinders, Spheres, Checkerboard, and Constant sources, plus combinators (`noiseWithComponentNoises:selectionNoise:`, `remapValuesToCurveWithControlPoints:`, `turbulence`, `moveBy:`, `rotateBy:`, `scaleBy:`) and `GKNoiseMap` 2D sampling (`valueAtPosition:`, `interpolatedValueAtPosition:`) — directly feeding `SKTexture(noiseMap:)` and `MDLNoiseTexture`!
- **`GKGraph` / `GKGridGraph` / `GKObstacleGraph` / `GKMeshGraph`:**
  - Generic A* shortest-path (`findPathFromNode:toNode:` with virtual `costToNode:` / `estimatedCostToNode:`), 4/8-way `GKGridGraph`, and 2D polygon obstacle visibility graph (`GKObstacleGraph` with `GKPolygonObstacle`).
- **`GKStateMachine` / `GKState`:** Deterministic finite state machine (`enterState:`, `canEnterState:`, `updateWithDeltaTime:`).
- **`GKEntity` / `GKComponent` / `GKComponentSystem`:** Entity-Component architecture with per-component-class update loops.
- **`GKAgent2D` / `GKAgent3D` / `GKGoal` / `GKBehavior`:** Craig Reynolds steering behaviors (`goalToSeekAgent:`, `goalToFleeAgent:`, `goalToAvoidObstacles:maxPredictionTime:`, `goalToSeparateFromAgents:`, `goalToAlignWithAgents:`, `goalToCohereWithAgents:`, `goalToWander:`, `goalToFollowPath:maxPredictionTime:forward:`).
- **`GKMinmaxStrategist` & `GKMonteCarloStrategist`:** Alpha-beta pruning minimax tree search and UCT Monte Carlo Tree Search over `GKGameModel` / `GKGameModelPlayer` / `GKGameModelUpdate`.

---

### Pillar 5: Cross-Framework Bridges (`SwiftUI`, `QuickLook` 3D, Spatial Audio)

1. **`SwiftUI` `SceneView` & `SpriteView` (`P8-SUI` Integration):**
   - Implemented as thin Swift overlay modules (`Libraries/SwiftOverlays/SceneKit/` & `Libraries/SwiftOverlays/SpriteKit/`, compiled with `-enable-library-evolution` matching `tools/build-swift-overlays.sh`) providing:
     - `SceneView(scene:pointOfView:options:preferredFramesPerSecond:antialiasingMode:delegate:technique:)` as an `NSViewRepresentable` wrapping `SCNView` (mapping `.allowsCameraControl`, `.autoenablesDefaultLighting`, `.rendersContinuously`, `.temporalAntialiasingEnabled`).
     - `SpriteView(scene:transition:isPaused:preferredFramesPerSecond:options:debugOptions:shouldRender:)` as an `NSViewRepresentable` wrapping `SKView` (forwarding `showsFPS`, `showsNodeCount`, `showsPhysics`, `ignoresSiblingOrder`).
   - Respects `NSAppearance` Light/Dark mode (`SCNScene.background` / transparent view backing over Harmony surfaces).
2. **`QuickLook` 3D Preview & Thumbnailing (`P8-DOC-3` / `P8-DOC-4` Integration):**
   - **Thumbnails (`quicklookd-worker`):** Register a built-in 3D generator in `quicklookd` for UTIs conforming to `public.3d-content` (`.usdz`, `.usd`, `.usda`, `.usdc`, `.obj`, `.gltf`, `.glb`, `.stl`, `.ply`, `.dae`). Inside the crash-isolated worker (`RLIMIT_AS=512 MiB`, `watchdog=8s`), load the file via `MDLAsset`, frame the camera automatically to `boundingBox` at a 3/4 isometric hero angle (`yaw=35°, pitch=22°`) with default studio 3-point + IBL lighting, and render one frame via headless `SCNRenderer` → `MTLTexture` → `IOSurface`/PNG (`2x` Retina `512×512`).
   - **Interactive Preview (`QLPreviewPanel` / `QLPreviewView`):** When the user presses Spacebar on a `.usdz`/`.obj`/`.gltf`/`.stl` file in Atlas (`Filer.app`), `QLPreviewView` embeds an `SCNView` with `allowsCameraControl = YES` (smooth mouse orbit/zoom/pan), Harmony Light/Dark studio backdrop, and auto-framed hero camera.
3. **Spatial Audio & Game Controller Hookup (`P8-GAME-2` / `P8-GAME-3` Integration):**
   - `SCNAudioSource` / `SCNAudioPlayer` (attached to `SCNNode`) and `SKAudioNode` (with `SKScene.listener`) lazily instantiate an `AVAudioEngine` + `AVAudioPlayerNode` → `AVAudioEnvironmentNode` (`P8-GAME-3`, Steam Audio HRTF), updating 3D source/listener transforms every frame inside `SCNRenderer`/`SKRenderer` `updateAtTime:`.
   - `GCController` (`P8-GAME-2`) works automatically inside `SKScene.update:` and `SCNSceneRendererDelegate.renderer:updateAtTime:` via standard `GCController.controllers` polling and handlers.

---

## 4. Upstream-First, License & Dual-Arch ISA Audit Table

**Zero GPL / AGPL / LGPL Policy:** Every selected upstream library below is strictly permissive (`MIT`, `Apache-2.0`, `BSD-3-Clause`, `Zlib`, `0BSD`). Zero duplicate copies of `Libraries/zlib` or `contrib/indium`.

| Component | Upstream Repository & Verified Version | SPDX License | Build System & Approx. Size | `arm64` (HVF) ISA | `amd64` (TCG) ISA Flags (`-mno-avx -mno-avx2`) | Verdict |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **USD / USDZ Loader** | `lighttransport/tinyusdz` (`v0.9.4+`) | **`Apache-2.0`** | CMake / C++17 (~3.5–5 MB dylib) | Native `arm64` NEON | `-mno-avx -mno-avx2` (pure scalar/SSE2, zero AVX) | **ADOPT** (`contrib/tinyusdz`) |
| **glTF 2.0 / GLB Loader** | `jkuhlmann/cgltf` (`v1.15`) | **`MIT`** | Single-header C99 (~200 KB) | Native `arm64` | Pure C99, zero SIMD | **ADOPT** (`contrib/cgltf`) |
| **OBJ / MTL Loader** | `tinyobjloader/tinyobjloader` (`v2.0.0rc13`) | **`MIT`** | Single-header C++ (~100 KB) | Native `arm64` | Pure C++, zero SIMD | **ADOPT** (`contrib/tinyobjloader`) |
| **DAE / STL / PLY / FBX Loader** | `assimp/assimp` (`v5.4.x`, trimmed importers, system `Libraries/zlib`) | **`BSD-3-Clause`** | CMake / C++17 (~4.5 MB trimmed) | Native `arm64` | `-mno-avx -mno-avx2 -DASSIMP_BUILD_ZLIB=OFF` | **ADOPT** (`contrib/assimp`, trimmed) |
| **Mesh Optimization** | `zeux/meshoptimizer` (`v1.3`) | **`MIT`** | CMake / C++11 (~250 KB) | Native `arm64` NEON | `-mno-avx -mno-avx2` (auto-selects SSE2) | **ADOPT** (`contrib/meshoptimizer`) |
| **Tangent Basis** | `mmikk/MikkTSpace` (`v1.0`) | **`Zlib`** | 2 C files (`mikktspace.{c,h}`, ~20 KB) | Native `arm64` | Pure C89, zero SIMD | **ADOPT** (`contrib/mikktspace`) |
| **2D Physics (`SpriteKit`)** | `erincatto/box2d` (`v3.1.1` / `v3.2`) | **`MIT`** | CMake / C17 (~180 KB) | Native `arm64` NEON | `-DBOX2D_AVX2=OFF -mno-avx -mno-avx2` (SSE2 default in v3.1+!) | **ADOPT** (`contrib/box2d`) |
| **3D Physics (`SceneKit`)** | `jrouwe/JoltPhysics` (`v5.6.0`) | **`MIT`** | CMake / C++17 (~2.0 MB, no RTTI/exceptions) | Native `arm64` NEON + `CROSS_PLATFORM_DETERMINISTIC=ON` | `-DUSE_SSE4_1=OFF -DUSE_SSE4_2=OFF -DUSE_AVX=OFF -DUSE_AVX2=OFF -DUSE_AVX512=OFF -DUSE_F16C=OFF -DUSE_LZCNT=OFF -DUSE_TZCNT=OFF -DUSE_FMADD=OFF -DCROSS_PLATFORM_DETERMINISTIC=ON -DJPH_USE_VK=OFF -DJPH_USE_MTL=OFF` | **ADOPT** (`contrib/joltphysics`) |
| **Procedural Noise (`GameplayKit`)** | `Auburn/FastNoiseLite` (`v1.1.1`) | **`MIT`** | Single-header C/C++ (~40 KB) | Native `arm64` | Pure C/C++, zero AVX | **ADOPT** (`contrib/fastnoiselite`) |
| **3D Physics (Alternative)** | `bulletphysics/bullet3` (`v3.25`) | **`Zlib`** (core only) | CMake / C++ (~3.5 MB) | Native `arm64` | Scalar/SSE2 | **DEFER / BACKUP** (JoltPhysics wins on determinism, MT, and modern C++17) |
| **2D Physics (Alternative)** | `slembcke/Chipmunk2D` (`v7.0.3`) | **`MIT`** | CMake / C99 (~120 KB) | Native `arm64` | Pure C99 | **REJECT** (Box2D matches Apple `SpriteKit` semantics & Soft Step CCD) |
| **Full Pixar OpenUSD** | `PixarAnimationStudios/OpenUSD` | `TOST-1.0` | Heavy CMake (>150 MB, TBB/Boost/Python) | Heavy | Heavy cross-build | **REJECT** (Too heavy for base OS; `TinyUSDZ` covers 95%+ of `.usdz`/`.usd` assets at 3% the size) |
| **NVIDIA PhysX / ODE / Open3D** | Upstream repos | Proprietary/BSD-3 with GPL/LGPL optional deps | Heavy / non-portable | Partial | AVX/CUDA assumptions | **REJECT** (License/portability/bloat) |
| **GPL/LGPL Engines (Irrlicht/Ogre/Blender/CGAL/OpenSceneGraph)** | Upstream repos | `GPL` / `LGPL` / `OSGPL` | N/A | N/A | N/A | **HARD REJECT** (Zero-GPL/AGPL/LGPL policy) |

### FREEDOM Policy Guarantee
- Unsigned or ad-hoc-signed macOS 2D/3D apps, runtime-compiled `SKShader`/`SCNShaderModifiers`/`MTLLibrary` code, and user-created `.usdz`/`.gltf`/`.obj`/`.scn`/`.sks` assets load and execute with **zero** code-signing, entitlement, Gatekeeper, or quarantine blocks.
- Crash isolation for untrusted QuickLook 3D files is enforced purely for stability inside `quicklookd-worker` (`RLIMIT_AS`/`RLIMIT_CPU` watchdog), never as a signing/DRM gate.

---

## 5. Proposed Staged Implementation Plan (`P8-3D-1`..`P8-3D-4`)

All four work packages have **strictly disjoint file ownership**, clean dependency ordering, and mandatory dual-arch (`arm64` HVF + `amd64` TCG) verification gates.

```
P8-GPU-3/4 (Landed) ──► P8-3D-1 (Metal/VulkanMetal Extensions + MetalKit + ModelIO)
                              │
              ┌───────────────┴───────────────┐
              ▼                               ▼
P8-3D-2 (SpriteKit + Box2D +          P8-3D-3 (SceneKit PBR + JoltPhysics +
         GameplayKit + FastNoiseLite)          GLKit over OpenGL/Zink)
              │                               │
              └───────────────┬───────────────┘
                              ▼
                  P8-3D-4 (SwiftUI SceneView/SpriteView + QuickLook 3D +
                           Spatial Audio Hookup + 2x Retina Visual Parity Gate)
```

| WP ID | Dependencies | Strictly Owned File Paths (File-Disjoint) | Concrete Deliverables | Mandatory Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG) |
| :--- | :--- | :--- | :--- | :--- |
| **`P8-3D-1`**<br>Metal 3D Extensions, Full `MetalKit` & `ModelIO` | `P8-GPU-3`, `P8-GPU-4` (landed) | `Libraries/VulkanMetal/{eden_vkmetal.h,indium_bridge.cpp,msl_to_spirv.cpp}`<br>`Frameworks/Metal/{Metal.m,MTLCommandBuffer.h,MTLTexture.h,MTLDepthStencil.h,MTLRenderPass.h}`<br>`Frameworks/MetalKit/**`<br>`Frameworks/ModelIO/**`<br>`contrib/{tinyusdz,cgltf,tinyobjloader,assimp,meshoptimizer,mikktspace}/**`<br>`tools/tests/HB-P8-3d-1-modelio-metalkit-gate.sh` | 1. Expose Indium cubemaps, mipmaps, MSAA, full blend factors/ops, stencil, cull mode, depth bias, `generateMipmapsForTexture:`, and sampler `mipFilter`/`compareFunction` through `eden_vkmetal.h` + `Metal.m`.<br>2. Upgrade `MTKView` to `NSView` + `CADisplayLink` + depth/stencil/MSAA; upgrade `MTKTextureLoader` with `ImageIO` (including OpenEXR HDR) + KTX/DDS + mipmaps; implement `MTKMesh`/`MTKSubmesh`/`MTKMeshBufferAllocator`.<br>3. Vendor permissive parsers and implement `ModelIO.framework` (`MDLAsset`, `MDLMesh`, procedural shapes, `MDLMaterial` PBR, `MDLTexture`, `MikkTSpace` tangents). | **`HB-P8-3d-1-modelio-metalkit-gate.sh`:** Boot `arm64` HVF + `amd64` TCG:<br>(a) Load `.usdz`, `.gltf`/`.glb`, `.obj`, `.stl`, and `.dae` fixtures into `MDLAsset` → `MTKMesh` (zero SIGILL on `amd64` TCG!), assert exact vertex/index counts, bounding boxes, normals, and MikkTSpace tangents match host golden.<br>(b) Load PNG, JPEG, and OpenEXR HDR textures via `MTKTextureLoader` with `GenerateMipmaps=YES`, verify mip levels > 1 and pixel readback CRC.<br>(c) Render textured depth-tested `MTKMesh` cube offscreen & in live `MTKView` (`NSView` + `CADisplayLink`), assert exact golden pixel CRC and 0 leaks. |
| **`P8-3D-2`**<br>`SpriteKit.framework` (`Box2D` v3) & `GameplayKit.framework` (`FastNoiseLite`) | `P8-3D-1` | `contrib/box2d/**`<br>`contrib/fastnoiselite/**`<br>`Frameworks/SpriteKit/**`<br>`Frameworks/GameplayKit/**`<br>`tools/tests/HB-P8-3d-2-spritekit-gameplaykit-gate.sh` | 1. Cross-build `Box2D` v3.1.1+ (`MIT`, `-DBOX2D_AVX2=OFF` on `amd64`, NEON on `arm64`) and `FastNoiseLite` (`MIT`).<br>2. Implement `SpriteKit.framework`: `SKView`/`SKRenderer`, `SKScene`, `SKSpriteNode`, `SKLabelNode` (`CoreText` `2x` Retina), `SKShapeNode`, `SKCropNode` (stencil), `SKEmitterNode`, `SKTileMapNode`, `SKCameraNode`, `SKAction`, `SKTransition`, batched Metal 2D renderer (all 6 `SKBlendMode`s), and `SKPhysicsWorld`/`SKPhysicsBody`/`SKPhysicsJoint*` over `Box2D`.<br>3. Implement `GameplayKit.framework`: `GKRandomSource`, `GKNoise`/`GKNoiseMap`, `GKGraph`/`GKGridGraph` A*, `GKStateMachine`, `GKEntity`/`GKComponent`, `GKAgent2D/3D`, `GKMinmaxStrategist`. | **`HB-P8-3d-2-spritekit-gameplaykit-gate.sh`:** Boot `arm64` HVF + `amd64` TCG:<br>(a) **Physics Determinism:** Step a 50-body `SKPhysicsWorld` (boxes, circles, edge-loop, pin/spring joints, `categoryBitMask`/`contactTestBitMask`) for 300 fixed ticks; assert final body `(x, y, angle)` and contact callback count match within `1e-4` between `arm64` and `amd64`.<br>(b) **Offscreen Render Parity:** Render a multi-layer `SKScene` (sprites, `SKBlendModeAdd`/`Multiply`, `SKCropNode` stencil mask, `SKLabelNode` CoreText, `SKEmitterNode`) via `SKRenderer` → PNG; assert golden pixel assertions pass on both arches.<br>(c) **GameplayKit Parity:** Verify identical PRNG sequences, `GKNoiseMap` checksums, A* shortest-path node lists, and `GKMinmaxStrategist` optimal move on host, `arm64`, and `amd64`. |
| **`P8-3D-3`**<br>`SceneKit.framework` (PBR Metal + `JoltPhysics`) & `GLKit.framework` | `P8-3D-1` | `contrib/joltphysics/**`<br>`Frameworks/SceneKit/**`<br>`Frameworks/GLKit/**`<br>`tools/tests/HB-P8-3d-3-scenekit-glkit-gate.sh` | 1. Cross-build `JoltPhysics` v5.6 (`MIT`, `CROSS_PLATFORM_DETERMINISTIC=ON`, SSE2-only on `amd64`, NEON on `arm64`).<br>2. Implement `SceneKit.framework`: `SCNView`/`SCNRenderer` (orbit trackball camera), `SCNScene`/`SCNNode`, built-in primitives + `SCNText`, precompiled SPIR-V Cook-Torrance GGX PBR + IBL + PCF shadow-map Metal renderer, `SCNSkinner` (GPU skinning), `SCNMorpher`, `SCNAction`, `SCNShaderModifiers`, `SCNSceneSource` (`MDLAsset` bridge), `SCNPhysicsWorld`/`SCNPhysicsBody`/`SCNPhysicsVehicle` over `JoltPhysics`, and ray/hit-testing.<br>3. Implement `GLKit.framework`: `GLKMath` (headers + exported symbols), `GLKTextureLoader` (`ImageIO` + `OpenGL`/Zink), `GLKBaseEffect`/`GLKSkyboxEffect`, `GLKMesh`. | **`HB-P8-3d-3-scenekit-glkit-gate.sh`:** Boot `arm64` HVF + `amd64` TCG:<br>(a) **PBR + Shadow + Skinning Offscreen Parity:** Render a `.gltf`/`.usdz` PBR metallic-roughness sphere grid + shadow-casting directional light + skinned mesh via headless `SCNRenderer` → PNG; assert non-black metallic/roughness luminance gradients, shadow umbra attenuation, and cross-arch pixel similarity (`PSNR >= 35 dB` across Venus vs Lavapipe/SwiftShader).<br>(b) **3D Physics Determinism:** Step a 30-body `SCNPhysicsWorld` rigid-body stack + raycast + hinge joint for 240 ticks; assert bit-identical / `< 1e-4` parity across `arm64` and `amd64`.<br>(c) **`GLKit` Parity:** Verify `GLKMath` matrix/quaternion ABI tests + `GLKBaseEffect` textured cube rendered over Mesa Zink (`OpenGL.framework`) matches golden pixel CRC. |
| **`P8-3D-4`**<br>Cross-Framework Bridges (`SwiftUI`, `QuickLook` 3D, Spatial Audio) & `2x` Retina Visual Gate | `P8-3D-2`, `P8-3D-3`, `P8-SUI`, `P8-DOC-3/4`, `P8-GAME-3` (soft) | `Libraries/SwiftOverlays/SceneKit/**`<br>`Libraries/SwiftOverlays/SpriteKit/**`<br>`CoreServices/quicklookd/generators/QL3DGenerator.{h,m}`<br>`Frameworks/QuickLookUI/QLPreview3DView.{h,m}`<br>`Frameworks/SceneKit/SCNAudioPlayer+Spatial.m`<br>`Frameworks/SpriteKit/SKAudioNode+Spatial.m`<br>`tools/tests/HB-P8-3d-4-visual-e2e-gate.sh` | 1. Ship SwiftUI `SceneView` and `SpriteView` `NSViewRepresentable` overlays (`-enable-library-evolution`).<br>2. Register 3D QuickLook thumbnail generator (`.usdz`/`.obj`/`.gltf`/`.stl` via `ModelIO` + headless `SCNRenderer` in crash-isolated `quicklookd-worker`) and interactive `SCNView` orbit preview in `QLPreviewPanel`.<br>3. Wire `SCNAudioPlayer`/`SKAudioNode` to `AVAudioEnvironmentNode` (`P8-GAME-3`, with graceful stereo fallback). | **`HB-P8-3d-4-visual-e2e-gate.sh`:** Boot `arm64` HVF + `amd64` TCG:<br>(a) `qlmanage -t -s 256 -f 2 sample.usdz` generates valid `512×512` 3D thumbnail; Spacebar in Atlas opens interactive `QLPreviewPanel` 3D orbit view; corrupt `.usdz` crashes only worker.<br>(b) Launch SwiftUI demo hosting live `SceneView` + `SpriteView` side-by-side in Harmony Light & Dark modes.<br>(c) **Mandatory Visual Critique Gate:** Capture `2x` Retina Light + Dark QMP PNG screenshots of `SCNView`, `SKView`, and QuickLook 3D HUD; visually inspect against `/Users/ariya/eden-os/desktop-mockup.jpeg` with ≥ 2 critique-and-fix passes, 0 crashes, 0 leaks. |

---

## 6. Open Questions & Risks for Director Review

1. **Software Vulkan PBR Latency on `amd64` TCG (`Lavapipe` / `SwiftShader`):** Full 1024×1024 PCF shadow maps + `RGBA16Float` IBL + 4× MSAA in `SceneKit` can drop below 5 fps on emulated `amd64` TCG. **Mitigation:** Automatically detect software Vulkan ICDs (`Lavapipe` / `SwiftShader` via `MTLDevice.name`) in `SCNRenderer` to default `antialiasingMode` to `SCNAntialiasingModeNone`, cap auto-generated shadow maps at `512×512`, and run IBL prefiltering at `64×64` cubemap resolution while preserving full quality on `arm64` HVF (Venus) and bare-metal GPUs.
2. **Apple `.scn` / `.sks` Binary Archive (`NSKeyedArchiver`) Compatibility:** Shipping Xcode apps frequently load `.scn` and `.sks` files serialized with `NSKeyedArchiver` (`SCNScene` / `SKScene` `NSSecureCoding` keys like `rootNode`, `geometries`, `materials`, `_children`, `_position`). **Risk:** Undocumented private archive keys in complex Xcode Scene Editor files can partially fail to decode. **Recommendation:** Implement full `NSSecureCoding` for all public `SCN*`/`SK*` keys in `P8-3D-2`/`P8-3D-3` and add an `NSKeyedUnarchiver` round-trip fixture generated on host macOS to each gate, logging unknown keys cleanly without crashing.
3. **`TinyUSDZ` vs. Complex Pixar USD Features:** `TinyUSDZ` handles 95%+ of macOS/QuickLook `.usdz` assets (`UsdGeomMesh`, `UsdPreviewSurface`, `UsdSkel`, transforms), but does not evaluate arbitrary Python/Hydra plugins or complex USD composition arcs (deep multi-file `payload`/`variantSet` overrides). **Decision Needed:** Confirm `TinyUSDZ` (`Apache-2.0`, ~4 MB) is the approved base-OS USD loader for Phase 8, deferring full `OpenUSD` to an optional developer/Homebrew package (`P8-DEV`).
4. **`msl_to_spirv.cpp` vs. Clang-AIR Path (`P8-GPU-3` Follow-Up):** Built-in `SceneKit`/`SpriteKit` shaders are insulated by precompiled SPIR-V 1.6, so `P8-3D-1..4` are **not** blocked on a full Clang MSL frontend. However, third-party apps injecting complex C++14 MSL into `SCNShaderModifiers` or `SKShader` will benefit if `P8-GPU-3`'s planned Clang-MSL→AIR→Iridium frontend lands later; `P8-3D-1` will keep `msl_to_spirv.cpp` clean and modular so swapping in Clang-AIR is drop-in.
5. **Dual-Arch `CROSS_PLATFORM_DETERMINISTIC` Overhead in `JoltPhysics`:** Enabling `CROSS_PLATFORM_DETERMINISTIC=ON` incurs ~8% CPU cost in exchange for bit-identical physics across `arm64` NEON and `amd64` SSE2. **Recommendation:** Keep it **ON** for Phase 8 so dual-arch CI physics gates remain deterministic and flake-free.
