# CoreAnimation (`QuartzCore.framework`) Scene Graph, Animation Engine, Layer Subclasses & Out-of-Process Compositing Architecture (Track #46)

- **Status:** Research-Only Architecture Memo (No code, Makefile, or `ROADMAP.md` edits)
- **Target Architectures:** `arm64` (HVF) + `amd64` (TCG)
- **Framework Install Name:** `/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore`
- **Core Policies:** Upstream-First (0 GPL/LGPL, reuse in-tree `PlutoVG`/`Onyx2D`/`CoreText`/`Vulkan 1.3`), FREEDOM & Privacy-by-Default (0 entitlement gates on `CAContext`/`CALayerHost`, `EnableBackdropBlur=false` default, `ReduceMotion` honored), 0 Hz Idle CPU Wakeups, Dual-Arch Parity & `>= 2`-Pass `2x` Retina Light/Dark QMP PNG Visual Critique.

---

## Executive Summary

EdenOS already has a working `QuartzCore.framework` scaffold (73 files, 6,484 lines), a vblank-synced `CADisplayLink` (`P8-PERF-3`), a 3-surface `IOSurface` `CAMetalLayer` swapchain (`Frameworks/Metal/Metal.m`), and a 5-mode SDF `SLVulkanCompositor` (`CoreServices/SkyLightServer/`). However, a line-by-line audit reveals five structural gaps that block real macOS AppKit/SwiftUI/Electron apps from rendering and animating faithfully:

1. **No Model/Presentation Tree or Full `CATransaction` Lifecycle:** `CALayer` lacks `presentationLayer`/`modelLayer`, `cornerCurve` (Apple continuous squircle), `maskedCorners`, shadows, `mask`, `contentsGravity`/`contentsRect`/`contentsCenter`, `actions`/`style`/`+defaultActionForKey:`, and 3D `zPosition` sorting. `CATransaction` flushes via `NSDefaultRunLoopMode` instead of a `CFRunLoopObserver` on `kCFRunLoopBeforeWaiting` (`kCFRunLoopCommonModes`) and fires `completionBlock` immediately rather than on animation completion.
2. **Broken & Incomplete Animation Engine:** `CAMediaTimingFunction` has no cubic-Bézier root solver (`CARenderer.m:73` literally comments `// this is wrong`); `CASpringAnimation` does not exist; `CAKeyframeAnimation`, `CAAnimationGroup`, and `CATransition` are empty data holders; `CALayerContext.m:132` runs an infinite 60 Hz `NSTimer` that never stops when idle; and `CATransform3DTranslate` (`CATransform3D.m:45`) mutates `m41..m43` instead of pre-multiplying.
3. **Partial `CALayer` Subclasses & Missing GPU Fast Paths:** `CAShapeLayer` uses parametric element trimming (`F21TrimPath`) instead of arc-length subdivision; `CATextLayer` ignores `contentsScale`; `CAReplicatorLayer` ignores `instanceDelay` and color offsets; `CATiledLayer`, `CATransformLayer`, `CAEmitterLayer`, `CAEmitterCell`, and `CABackdropLayer` are absent.
4. **Lossy Cross-Process Tree Serialization & Post-Readback CPU Overlay:** `CARenderServer.m` serializes a 64-byte `ca_layer_node_t` capped at 512 nodes that drops transforms, borders, shadows, squircles, masks, and remote host IDs. On the server side, `CARenderServerCore.c:1578` calls `ca_damage_mark_full()` unconditionally, `CARenderServerCore.c:2679` polls `kill(pid, 0)` instead of `MACH_NOTIFY_DEAD_NAME`, and `CARenderServerCore.c:2959` composites `g_contexts[]` on the CPU *after* Vulkan Pass-4 readback instead of inside `SLVulkanCompositor`.
5. **Missing AppKit Animation Bridges:** `NSAnimationContext` (`NSAnimation/NSAnimationContext.m:12-38`) and `-[NSView animator]` (`NSView.m:2335-2346`) are `NSUnimplementedMethod()`, and `NSWorkspace.accessibilityDisplayShouldReduceMotion` is not yet wired to `SL_HARMONY_PREF_REDUCE_MOTION` (`CARenderProto.h:83`).

This memo specifies a 100% permissive, upstream-first architecture reusing in-tree `Libraries/PlutoSVG/plutovg` (MIT), `Onyx2D`, `CoreText`, `CADisplayLink`, and `SLVulkanCompositor`, organized into **4 file-disjoint work packages (`P8-CA-1..4`)** with zero overlap against Stages 3.6, 4, 12, 14, 15, 40, and 44.

---

## 1. Mandatory Codebase Audit (Exact `file:line` Inventory)

### 1.1 `Frameworks/QuartzCore/**` Complete Audit (73 files, 6,484 LOC)

| File(s) | LOC | Current State & Exact Findings (`file:line`) | Key Gaps |
| :--- | ---: | :--- | :--- |
| `Makefile` | 110 | Builds `QuartzCore.framework`, `compat=1.2` (`Makefile:86`), `-Wl,-reexport-lobjc` (`Makefile:85`), `GL_UNDEFINED` allows 42 undefined `CGL*`/`gl*` symbols (`Makefile:75-78`). | Missing `-Wl,-reexport_framework,CoreImage` and `-Wl,-reexport_framework,CoreVideo` (required by host `QuartzCore.tbd`); missing `CAMetalLayer` re-export (owned by `P8-APP-3`). |
| `CALayer.{h,m}` | 970 | Basic ivars (`CALayer.h:22-56`): geometry, `opacity`, `opaque`, `contents`, `transform`, `sublayerTransform`, `backgroundColor`, `hidden`, `cornerRadius`, `borderWidth`/`Color`, `masksToBounds`, `zPosition`, `contentsScale`, `name`, `_remoteClientId`, `CAMediaTiming`. Implicit actions only in `setPosition:`, `setBounds:`, `setOpacity:` (`CALayer.m:85-106,158-167`). `display` has `#if 0 #warning create bitmap context` (`CALayer.m:489-504`); `displayIfNeeded` is empty (`CALayer.m:506-507`). `_createRoundedPathForRect:radius:` uses circular `CGPathAddArc` (`CALayer.m:562-575`). `_renderSublayer:inContext:` flattens `CATransform3D` to 2D affine (`CALayer.m:657-670`); `_renderSublayersInContext:` ignores `zPosition` (`CALayer.m:688-694`). `addAnimation:forKey:` calls `[_context startTimerIfNeeded]` (`CALayer.m:716-720`). `valueForKey:` only handles `bounds`/`frame` (`CALayer.m:776-785`). `actionForKey:` only checks delegate (`CALayer.m:787-796`). | Missing `presentationLayer`/`modelLayer`, `cornerCurve`/`maskedCorners`, `shadow*`, `mask`, `contentsGravity`/`Rect`/`Center`, `allowsGroupOpacity`, `shouldRasterize`, `filters`/`backgroundFilters`, `actions`/`style`/`+defaultActionForKey:`, `needsLayout`/`layoutSublayers`, `hitTest:`/`containsPoint:`/`convertPoint:fromLayer:`. |
| `CATransaction.{h,m}`, `CATransactionGroup.{h,m}` | 212 | Thread-local stack in `[NSCurrentThread() sharedDictionary]` (`CATransaction.m:17-27`). Implicit commit via `performSelector:@selector(commit) ... modes:@[NSDefaultRunLoopMode]` (`CATransaction.m:39`). `commit` fires `completionBlock` immediately on next runloop tick (`CATransaction.m:113-128`). `lock`/`unlock` are empty no-ops (`CATransaction.m:134-139`). | Misses `NSEventTrackingRunLoopMode`/`NSModalPanelRunLoopMode`; must use `CFRunLoopObserver` on `kCFRunLoopBeforeWaiting` (`kCFRunLoopCommonModes`); `completionBlock` must fire after transaction animations finish. |
| `CAAction.h` | 5 | Literally `@protocol CAAction @end` (`CAAction.h:3-5`). | Missing `-runActionForKey:object:arguments:`. |
| `CAMediaTiming.h`, `CAMediaTimingFunction.{h,m}` | 145 | Exact Apple control points stored (`Linear`: `0,0,1,1`; `EaseIn`: `0.42,0,1,1`; `EaseOut`: `0,0,0.58,1`; `EaseInEaseOut`: `0.42,0,0.58,1`; `Default`: `0.25,0.1,0.25,1` at `CAMediaTimingFunction.m:24-35`). | Missing cubic-Bézier root solver (`_solveForInput:`). |
| `CAAnimation.{h,m}`, `CAPropertyAnimation.{h,m}`, `CABasicAnimation.{h,m}`, `CAKeyframeAnimation.{h,m}`, `CAAnimationGroup.{h,m}`, `CATransition.{h,m}`, `CAValueFunction.{h,m}` | 584 | Pure Objective-C property/data-holder classes only. | Zero animation evaluation engine, zero delegate callbacks (`animationDidStart:`/`animationDidStop:finished:`), zero `CASpringAnimation` class. |
| `CATransform3D.{h,m}` | 162 | **BUG:** `CATransform3DTranslate` mutates `t.m41 += tx; t.m42 += ty; t.m43 += tz;` (`CATransform3D.m:45-49`) instead of pre-multiplying `CATransform3DConcat(MakeTranslation, t)`. | Missing `CATransform3DRotate`, `CATransform3DMakeRotation`, `CATransform3DInvert` (full 4×4 adjugate), `CATransform3DEqualToTransform`. |
| `CARenderer.{h,m}`, `CALayerContext.{h,m}`, `CAWindowOpenGLContext.{h,m}` | 762 | Legacy Cocotron OpenGL renderer. `CARenderer.m:73-84` (`applyMediaTimingFunction`) has `// this is wrong` — evaluates $B_y(t)$ directly instead of solving $B_x(u)=t$. `CARenderer.m:102-194` only interpolates `CABasicAnimation` float/point/rect. `CALayerContext.m:132-135` spawns an infinite `1.0/60.0` `NSTimer` that never stops. | Broken timing curve, missing keyframe/spring/group/transition/color/3D/path interpolation, permanent 60 Hz idle wakeup leak. |
| `CADisplayLink.{h,m}` | 295 | Implemented by `P8-PERF-3`. Reads `/tmp/.eden_display_vblank` (`EDEN_DISPLAY_VBLANK_MAGIC`, `CADisplayLink.m:22-104`), backs onto `CVDisplayLink`, stops cleanly when `_paused || _regCount == 0 || _invalidated` (`CADisplayLink.m:222-233`). | Ready to serve as the 0-Hz-idle animation ticker clock. |
| `CAShapeLayer.{h,m}` | 435 | CPU `CGContext` fill/stroke + `F21TrimPath` parametric element trimming (`CAShapeLayer.m:1-385`). | Parametric trim is non-uniform along Bézier curves; lacks arc-length subdivision and animated `strokeStart`/`strokeEnd`/`path` morphing. |
| `CAGradientLayer.{h,m}` | 184 | CPU `CGContextDrawLinear/Radial/ConicGradient` (`CAGradientLayer.m:1-152`). | No GPU fragment shader fast path in `SLVulkanCompositor`. |
| `CATextLayer.{h,m}` | 360 | CoreText `CTLine`, manual binary-search wrapping/truncation (`CATextLayer.m:1-318`). | Ignores `contentsScale` (blurry at `2x` Retina) and `kCAAlignmentJustified`. |
| `CAReplicatorLayer.{h,m}` | 132 | CPU sublayer loop (`CAReplicatorLayer.m:1-105`). | Ignores `instanceDelay`, `instanceColor`, `instanceRed/Green/Blue/AlphaOffset`, `preservesDepth`. |
| `CAScrollLayer.{h,m}` | 136 | Working bounds-origin scrolling (`CAScrollLayer.m:1-116`). | Missing implicit animation integration on `scrollToPoint:`/`scrollToRect:`. |
| `CAContext.h`, `CARemoteLayerServer.h`, `CARemoteLayerClient.h`, `CARenderServer.{h,m}` | 890 | `ca_serialize_layer_rec` serializes up to `CA_MAX_TREE_NODES` (512) 64-byte `ca_layer_node_t` structs via Mach OOL (`CA_MSG_COMMIT_TREE = 50103`, `CARenderServer.m:142-220`), uploading `O2Image` to a temporary global `IOSurface` every commit. `CAContext` (`CARenderServer.m:604-662`) has `remoteContextWithOptions:`/`localContextWithOptions:`, `contextId`, `layer`, `level`, `invalidate`. | Drops `transform`, `sublayerTransform`, `border*`, `shadow*`, `cornerCurve`, `maskedCorners`, `contentsGravity`/`Rect`/`Center`, `mask`, and `_remoteClientId`. Missing `contextWithCGSConnection:options:`, `createFencePort`/`setFencePort:commitHandler:`, `CAFenceHandle`, `CALayerHost`, `orderAbove:`/`orderBelow:`. |
| `CI*.{h,m}` (9 classes), `CoreAnimation.h`, `QuartzCore.h`, `CABase.{h,m}` | 616 | Legacy stubbed `CI*` classes (`CIBoxBlur.m` 5 LOC, `CILinearGradient.m` 5 LOC, `CIContext.m` 101 LOC). | Replaced/extracted to standalone `CoreImage.framework` by `P8-IMG-4` (do not duplicate). |

**Missing classes from `Frameworks/QuartzCore/`:** `CASpringAnimation`, `CALayerHost` (scheduled in `P8-APP-3`), `CATiledLayer`, `CATransformLayer`, `CAEmitterLayer`, `CAEmitterCell`, `CABackdropLayer`, `CAFenceHandle`.

### 1.2 `Frameworks/AppKit/` & `Frameworks/Metal/` Audit

- **`Frameworks/AppKit/NSView.m:1499-1657` & `NSViewBackingLayer.{h,m}`:** `wantsLayer` creates an `NSViewBackingLayer` (currently an empty `CALayer` subclass) and syncs geometry in `configureLayerGeometry` (`NSView.m:281-297`). `_createLayerContextIfNeeded` (`NSView.m:1532-1535`) is a no-op comment. `displayRectIgnoringOpacity:` (`NSView.m:2010-2094`) renders `_layer` inline into the window's `CGContext` via `[_layer _renderSelfInContext:]` and non-subview sublayers via `[_layer _renderSublayer:inContext:]`, then flushes `[CATransaction flush]` (`NSView.m:2092-2094`).
- **`Frameworks/AppKit/NSView.m:2335-2346` & `NSAnimation/NSAnimationContext.m:12-38`:** `-[NSView animator]`, `+[NSView defaultAnimationForKey:]`, and all `NSAnimationContext` methods (`beginGrouping`, `endGrouping`, `currentContext`, `setDuration:`, `duration`) are `NSUnimplementedMethod()`.
- **`Frameworks/AppKit/NSWindow.m`:** Zero references to `CALayer`, `CATransaction`, or `NSViewBackingLayer`; windows present via SkyLight `IOSurface` backing stores.
- **Reduce Motion Gap:** Zero references to `accessibilityDisplayShouldReduceMotion` in `Frameworks/AppKit/`, even though `CoreServices/SkyLightServer/CARenderProto.h:83,444` already defines `SL_HARMONY_PREF_REDUCE_MOTION` and `ca_msg_harmony_prefs_rep_t.reduce_motion`.
- **`Frameworks/Metal/Metal.m:1873-2040`:** `CAMetalLayer` implements a 3-surface `IOSurface` swapchain ring and sets `_layer.contents = (id)_texture->_iosurface` on present (owned by `P8-GPU-3`).

### 1.3 `CoreServices/SkyLightServer/` Audit

- **`CARenderProto.h:22-65, 158-171`:** Mach opcodes `50101..50140` (plus `50141..50156` & `50320..50323` reserved by Stage 44 `P8-WM-1`/`P8-WM-4`). `ca_layer_node_t` is 64 bytes (`CA_MAX_TREE_NODES = 512`), encoding only `x, y, w, h, opacity, z_position, corner_radius, flags, bg_rgba, iosurface_id, content_w/h`.
- **`CARenderServerCore.c:1242-1298, 1578, 2679-2700, 2959-2964`:**
  - `composite_node_rec` (`1242-1298`) performs CPU-only `fill_rect_bgra`/`blit_iosurface_bgra` and ignores `corner_radius`.
  - `handle_commit_tree` (`1578`) calls `ca_damage_mark_full()` unconditionally on every commit.
  - `ca_render_server_reap_dead_contexts` (`2679-2700`) polls `kill(pid, 0)` instead of `MACH_NOTIFY_DEAD_NAME` — even though `SkyLightServer.c:1105-1135` already implements `MACH_NOTIFY_NO_SENDERS` + `MACH_NOTIFY_DEAD_NAME` for window connections.
  - When `SLVulkanCompositor` is active, `CARenderServerCore.c:2959-2964` still composites `g_contexts[]` on the CPU *after* Vulkan Pass-4 readback instead of inside the Vulkan pass.
- **`SLVulkanCompositor.{h,c}` & `shaders/blit_sdf.frag`:** Already implements a 5-mode SDF fragment shader (mode 0: textured blit; mode 1: rounded-corner SDF textured blit; mode 2: Blur-OFF rounded tint; mode 3: analytical two-layer drop shadow; mode 4: 1px hairline + specular rim), Dual-Kawase blur pyramid (`EnableBackdropBlur=false` by default = 0 blur bytes), 64-slot `EdenVkIOSurfaceImage` LRU cache (`eden_vk_iosurface_import_by_id`), double-buffered command buffers/fences, and per-dirty-rect `vkCmdCopyImageToBuffer` readback.

### 1.4 Cross-Stage Zero-Overlap Matrix (`Docs/fleet/ROADMAP.md`)

| Existing Stage / WP | Owned Files & Scope | Track #46 (`P8-CA-1..4`) Boundary (Zero Overlap) |
| :--- | :--- | :--- |
| **`HB-L5-storyboard-autolayout-calayer`** (In Progress) | `PrivateFrameworks/{UIFoundation,CoreAutoLayout,CoreUI}/`, basic `CALayer` → `CARenderServer` gate | `P8-CA-1` depends on `HB-L5` landing first; never races on `CALayer.m`. |
| **Stage 3.6 (`P8-GPU-3`, `P8-GPU-4`)** | `P8-GPU-3`: `Frameworks/Metal/**` (`CAMetalLayer` swapchain). `P8-GPU-4`: `SLVulkanCompositor.c` base 5-mode SDF & Dual-Kawase blur. | `P8-CA-*` never touches `Frameworks/Metal/**`; `P8-CA-4` extends `SLVulkanCompositor` *after* `P8-GPU-4` & `P8-PERF-3` land (adding gradient/squircle/3D-quad modes + GPU `g_contexts[]` pass). |
| **Stage 4 (`P8-SUI-2`, `P8-SUI-3`)** | `P8-SUI-2`: `AttributeGraph`, `CADisplayLink.{h,m}`. `P8-SUI-3`: `SwiftUI` `DisplayList` → `CALayer`. | `P8-CA-*` treats `CADisplayLink.{h,m}` as read-only dependency and exposes standard `CALayer`/`CASpringAnimation`/`CAShapeLayer`/`CAGradientLayer` ABI for `OpenSwiftUI`. |
| **Stage 12 (`P8-HARM-3`)** | `SLSSetHarmonyPreferences` (`EnableBackdropBlur=false`, `ReduceMotion`), `SLChromeRender.c`. | `P8-CA-2` reads `SL_HARMONY_PREF_REDUCE_MOTION` via existing IPC; `P8-CA-3` honors `EnableBackdropBlur=false` strictly. |
| **Stage 14 (`P8-IMG-4`)** | Standalone `CoreImage.framework`, `Frameworks/QuartzCore/CIContext.m`, `CALayer.filters` CI DAG hook. | `P8-CA-*` never touches `CI*.m` or `CoreImage`; `P8-CA-1` defines `CALayer.filters`/`backgroundFilters` property storage and delegates evaluation cleanly to `P8-IMG-4`'s `CoreImage` hook. |
| **Stage 15 (`P8-APP-3`, `P8-APP-4`)** | `P8-APP-3`: `CALayerHost.*`, `CARenderProto` v2 (`host_context_id`, `CATransform3D`, `contentsScale`, `CA_MAX_TREE_NODES=4096`, `MACH_NOTIFY_DEAD_NAME`), `CAMetalLayer` re-export. `P8-APP-4`: `NSWorkspace` core. | `P8-CA-4` depends on `P8-APP-3` and builds *on top* of `CARenderProto` v2 (adding `CAFenceHandle`/`createFencePort`/`setFencePort:commitHandler:`, `contextWithCGSConnection:options:`, per-node dirty-rect diffing, and moving `g_contexts[]` into `SLVulkanCompositor` Pass 1–3). |
| **Stage 40 (`P8-PERF-3`)** | Per-rect `vkCmdCopyImageToBuffer`, `kevent` vblank stepping, `CADisplayLink.m` vblank sync. | `P8-CA-2` subscribes to `P8-PERF-3`'s `CADisplayLink` only while active animations > 0 (`0 Hz` idle). |
| **Stage 44 (`P8-WM-1`, `P8-WM-2`)** | Spaces (`50141..50148`, `50320..50323`), `SLOverviewLayout.{h,c}`, `SLTiling.{h,c}`. | `P8-CA-4` uses non-overlapping opcodes `50160..50165` for fence ports & remote context ordering; never touches `SLSpaces`/`SLOverviewLayout`/`SLTiling`. |

---

## 2. Apple `QuartzCore.framework` ABI, Scene Graph & Model/Presentation Tree Semantics

### 2.1 Exact Host macOS 14–26 `QuartzCore.tbd` ABI Parity

Parsed directly from `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore.tbd` (739 lines):

- **Install Name:** `/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore`
- **Versioning:** `current-version: 1193.18.35`, `compatibility-version: 1.2` (matches `Frameworks/QuartzCore/Makefile:86`).
- **Re-exported Libraries:**
  - `/System/Library/Frameworks/CoreImage.framework/Versions/A/CoreImage`
  - `/System/Library/Frameworks/CoreVideo.framework/Versions/A/CoreVideo`
  - `/usr/lib/libobjc.A.dylib`
  - *Action (`P8-CA-1`):* Add `-Wl,-reexport_framework,CoreVideo` (and `-Wl,-reexport_framework,CoreImage` once `P8-IMG-4` lands) to `Frameworks/QuartzCore/Makefile:85` so stock macOS binaries linked with two-level namespaces resolve `CVDisplayLink*` and `CI*` through `QuartzCore`.
- **Exported Surface:** `103` Objective-C classes and `1,581` C/ObjC symbols, including:
  - `_kCACornerCurveCircular`, `_kCACornerCurveContinuous`
  - `_kCAGravityCenter`, `Top`, `Bottom`, `Left`, `Right`, `TopLeft`, `TopRight`, `BottomLeft`, `BottomRight`, `Resize`, `ResizeAspect`, `ResizeAspectFill` (12)
  - `_kCAFillModeForwards`, `Backwards`, `Both`, `Removed`, `Frozen` (5)
  - `_kCAAnimationLinear`, `Discrete`, `Paced`, `Cubic`, `CubicPaced`, `RotateAuto`, `RotateAutoReverse`
  - `_kCATransitionFade`, `MoveIn`, `Push`, `Reveal`, `FromRight`, `FromLeft`, `FromTop`, `FromBottom`
  - `_kCAMediaTimingFunctionLinear`, `EaseIn`, `EaseOut`, `EaseInEaseOut`, `Default`
  - `_CAFrameRateRangeDefault`, `CAFrameRateRangeMake`, `CAFrameRateRangeIsEqualToRange`
  - `_CATransform3DIdentity` + 41 `CATransform3D*` / `NSValue(CATransform3D)` symbols.

### 2.2 C/ObjC Geometry, `CATransform3D` Fixes & Continuous Squircle Math

1. **`CATransform3D` Bug Fixes (`CATransform3D.m`):**
   - Fix `CATransform3DTranslate(t, tx, ty, tz)` to return `CATransform3DConcat(CATransform3DMakeTranslation(tx, ty, tz), t)` (pre-multiply in column-vector / row-major CoreAnimation convention where `[x y z 1] * M`).
   - Add `CATransform3DMakeRotation(angle, x, y, z)` and `CATransform3DRotate(t, angle, x, y, z)` using Rodrigues' rotation formula on unit axis $\hat{u} = (u_x, u_y, u_z)$ (returning identity if $\|\vec{u}\| < 10^{-12}$):
     $$R(\hat{u}, \theta) = (\cos\theta)I + (1 - \cos\theta)(\hat{u}\hat{u}^T) + (\sin\theta)[\hat{u}]_\times$$
   - Add full 4×4 adjugate `CATransform3DInvert(t)` (returning `t` unchanged if $|\det(t)| < 10^{-12}$) and `CAPoint3D` struct `{ CGFloat x, y, z; }`.

2. **Apple Continuous Squircle (`kCACornerCurveContinuous`) & `CACornerMask`:**
   - Support `CACornerMask` bitmask (`kCALayerMinXMinYCorner` = `1<<0`, `MaxXMinY` = `1<<1`, `MinXMaxY` = `1<<2`, `MaxXMaxY` = `1<<3`; default `0xF`).
   - Clamp effective radius per corner: $r_{\text{eff}} = \min(r, \frac{1}{2}\min(W, H))$.
   - **CPU / Path (`CGPath` & `PlutoVG`):** Apple's `kCACornerCurveContinuous` replaces the circular quarter-arc of radius $r$ with a $G^2$-continuous composite curve starting at distance $d = \min(1.528665 \cdot r, \frac{1}{2}\min(W,H))$ from the corner vertex along each straight edge, using a symmetric pair of cubic Bézier segments flanking a central circular arc (the exact PaintCode/Apple UIBezierPath continuous-corner constants: straight-to-cubic transition at $1.528665 r$, control points at $1.088493 r$, $0.868407 r$, $0.631494 r$, $0.372824 r$, $0.169060 r$, $0.074911 r$), eliminating the curvature discontinuity jump at the straight-edge tangent.
   - **GPU (`SLVulkanCompositor` `blit_sdf.frag`):** Evaluate a superellipse ($n \approx 4.6$ matched to Apple's continuous corner, or piecewise exact $G^2$ squircle SDF) in the fragment shader when `node->flags & CA_NODE_CORNER_CONTINUOUS` is set, with per-corner radius vector `vec4 corner_radii` derived from `maskedCorners`.

### 2.3 Model Tree vs. Presentation Tree & `CATransaction` / `CAAction` Semantics

```
App Thread Mutation (e.g. layer.opacity = 0.2)
  │
  ├─► 1. CATransaction ensureImplicitTransaction()
  │        └─ registers CFRunLoopObserver (kCFRunLoopBeforeWaiting, kCFRunLoopCommonModes, order=2000000)
  ├─► 2. If ![CATransaction disableActions]:
  │        └─ CAAction resolution order:
  │             (a) [layer.delegate actionForLayer:layer forKey:key]
  │             (b) layer.actions[key]
  │             (c) layer.style[@"actions"][key]
  │             (d) [[layer class] defaultActionForKey:key]
  │           • [NSNull null] at ANY step → STOP (suppress animation)
  │           • nil → fall through to next step
  │           • id<CAAction> → [action runActionForKey:key object:layer arguments:nil]
  ├─► 3. Model Tree updated immediately (layer.opacity == 0.2)
  └─► 4. RunLoop kCFRunLoopBeforeWaiting → [CATransaction flush]
           ├─ layoutSublayers / displayIfNeeded pass
           ├─ Snapshot active animations + bind transaction completion token
           └─ Commit Render Tree to CARenderServer / SkyLightServer
```

- **Model Tree vs. Presentation Tree:**
  - Every `CALayer` maintains a `_modelLayer` pointer (`nil` on model layers; points to the owning model layer on presentation copies) and a `_isPresentationLayer` flag.
  - `-[CALayer presentationLayer]` returns an autoreleased shallow copy of the layer tree at `CACurrentMediaTime()` with all active `CAAnimation`s evaluated onto its properties (applying `fromValue`/`toValue`/`byValue`, `additive`, `cumulative`, and `fillMode`). If the layer has never been committed and has no active animations, returns `nil` (matching Apple).
  - `-[CALayer modelLayer]` returns `_modelLayer ? _modelLayer : self`.
- **`CATransaction` Completion & Locking:**
  - Each transaction frame allocates a lightweight `CATransactionCompletionToken` (atomic refcount + `void (^completionBlock)(void)`).
  - Any `CAAnimation` added while that transaction is on top of the thread-local stack retains the token; when the animation stops (or immediately on `commit` if 0 animations were added), it decrements the refcount and dispatches `completionBlock` on the main queue when the count hits 0.
  - `[CATransaction lock]` / `[CATransaction unlock]` back onto a recursive `pthread_mutex_t` protecting cross-thread layer tree access.
- **Exact `CALayer` Visual Properties:**
  - **Geometry:** `frame` is strictly computed from `bounds`, `position`, `anchorPoint`, and `transform` (bounding box of the 4 transformed corners of `bounds` relative to `anchorPoint`).
  - **3D & Depth Sorting:** `sublayerTransform` applies around the layer's center before each sublayer's `position`/`transform`; `m34 = -1.0 / d` yields perspective projection. Sublayers are rendered in **stable ascending `zPosition` order** (preserving array order on ties). `doubleSided = NO` culls layers whose transformed normal $N_z < 0$.
  - **Borders & Shadows:** `borderWidth`/`borderColor` render inset inside the `cornerRadius`/`cornerCurve` contour. `shadowColor`/`shadowOpacity`/`shadowRadius`/`shadowOffset`/`shadowPath` render behind the layer; when `shadowPath == nil` and `masksToBounds` or opaque rect, use `SLVulkanCompositor` Mode 3 analytical two-layer SDF shadow; when an arbitrary `shadowPath` is set, rasterize once to an A8 shadow cache surface (invalidated only on `shadowPath`/`shadowRadius` change).
  - **Contents & 9-Slice:** Support all 12 `contentsGravity` modes, normalized `contentsRect` (default `{0,0,1,1}`), `contentsCenter` 9-slice grid stretching, and `contentsScale` (`2.0` on Retina).
  - **Group Opacity, Masks & Rasterization:** When `opacity < 1.0 && allowsGroupOpacity && sublayers.count > 0` (or `mask != nil` or `shouldRasterize == YES`), render the subtree into an offscreen Vulkan/CG layer target at `rasterizationScale` (or `contentsScale`), then composite once with `opacity` / `mask` alpha.

---

## 3. Physics & Keyframe Animation Engine (Zero Idle Wakeups)

### 3.1 `CAMediaTiming` Time-Space Mapping

Given parent time $t_p$ (from `CACurrentMediaTime()` at the root layer) and a `CAMediaTiming` object with `beginTime` ($t_b$, where $0$ resolves to the layer's commit time $t_0$), `timeOffset` ($t_{\text{off}}$), `speed` ($s$), `duration` ($D$, default $0.25\text{ s}$ for animations), `repeatCount` ($R_c$), `repeatDuration` ($R_d$), and `autoreverses` ($A$):

1. **Local Time:** $t_l = (t_p - t_b) \cdot s + t_{\text{off}}$ (if $s = 0$, $t_l = t_{\text{off}}$).
2. **Total Active Duration:** $D_{\text{total}} = (R_d > 0) ? R_d : (R_c > 0 ? R_c \cdot D : D)$. If $A$ is true and $R_c$ is not explicitly fractional, each cycle spans $2D$ in active time (or $R_c$ half-cycles matching Apple's `CAAnimation` semantics).
3. **Fill-Mode Clamping:**
   - Before active range ($t_l < 0$): active only if `fillMode` is `kCAFillModeBackwards` or `kCAFillModeBoth` (clamped to $t_l = 0$); otherwise inactive.
   - After active range ($t_l > D_{\text{total}}$): active only if `fillMode` is `kCAFillModeForwards` or `kCAFillModeBoth` (clamped to $t_l = D_{\text{total}}$); otherwise animation completes (`animationDidStop:finished:YES` and removed if `removedOnCompletion == YES`).
4. **Cycle Phase $u \in [0, 1]$:**
   - Cycle index $k = \lfloor t_l / D \rfloor$, fractional phase $f = (t_l - kD) / D$.
   - If `autoreverses` and $(k \bmod 2 == 1)$, $u = 1 - f$; else $u = f$.
5. **`convertTime:fromLayer:`:** Walk up to the lowest common ancestor in the layer tree, inverting `speed`/`beginTime`/`timeOffset` upward and applying downward.

### 3.2 `CAMediaTimingFunction` Cubic-Bézier Solver

For control points $P_0=(0,0)$, $P_1=(c_{1x}, c_{1y})$, $P_2=(c_{2x}, c_{2y})$, $P_3=(1,1)$ with $c_{1x}, c_{2x} \in [0, 1]$:

$$B_x(u) = ((a_x u + b_x) u + c_x) u, \quad a_x = 1 - 3c_{2x} + 3c_{1x},\; b_x = 3c_{2x} - 6c_{1x},\; c_x = 3c_{1x}$$

To evaluate timing output $y(t)$ for input $t \in [0, 1]$:
- **Fast path:** if $t \le 0$ return $0$; if $t \ge 1$ return $1$; if linear ($c_{1x}=c_{1y}$ and $c_{2x}=c_{2y}$) return $t$.
- **Newton-Raphson (8 iterations):** Starting from $u = t$, iterate $u \leftarrow u - \frac{B_x(u) - t}{B_x'(u)}$ until $|B_x(u) - t| < 10^{-6}$ (stopping early if $|B_x'(u)| < 10^{-6}$).
- **Bisection Fallback:** If Newton-Raphson did not converge, bisect on $[0, 1]$ for up to 20 iterations until $|B_x(u) - t| < 10^{-6}$.
- **Output:** Return $B_y(u)$ (allowing overshoot outside $[0, 1]$ when $c_{1y}$ or $c_{2y}$ is outside $[0, 1]$).

### 3.3 `CABasicAnimation` Interpolation & Matrix Decomposition

- **Value Resolution (Apple's 6 Rules):**
  1. `from` & `to`: interpolate `from` → `to`.
  2. `from` & `by`: interpolate `from` → `from + by`.
  3. `by` & `to`: interpolate `to - by` → `to`.
  4. `from` only: interpolate `from` → current model value.
  5. `to` only: interpolate current presentation value → `to`.
  6. `by` only: interpolate current presentation value → `presentation + by`.
- **`additive` & `cumulative`:** When `additive == YES`, add `(interpolated - fromValue)` onto the underlying presentation value (essential for interruptible SwiftUI/AppKit springs!). When `cumulative == YES`, add `cycleIndex * (toValue - fromValue)`.
- **Type-Specific Interpolators:**
  - Scalars (`CGFloat`, `double`), `CGPoint`, `CGSize`, `CGRect`: component-wise lerp.
  - `CGColor`: convert both endpoints to extended sRGB (or linear sRGB when `CA_LINEAR_COLOR_INTERP` is active), lerp `(r, g, b, a)`.
  - `CATransform3D`: 4×4 polar/affine decomposition (W3C CSS Transforms Level 2 / Thomas 1991: extract perspective, translation, scale, shear, and unit quaternion $q$), lerp translation/scale/shear/perspective and **SLERP** unit quaternions (shortest-arc: flip $q_2$ if $q_1 \cdot q_2 < 0$), then recompose.
  - `CGPath`: if both paths have identical element-type sequences (`MoveTo`/`LineTo`/`QuadCurveTo`/`CurveTo`/`CloseSubpath`), linearly interpolate every control/endpoint coordinate; otherwise snap at $t = 0.5$.

### 3.4 `CASpringAnimation` Exact Damped Harmonic Oscillator + macOS 14 API

Model the normalized displacement $y(t) = x(t) - 1$ (where $x(0) = 0$ is `fromValue`, $x(\infty) = 1$ is `toValue`, and initial velocity is $v_0 = \text{initialVelocity}$):

$$m\ddot{y} + c\dot{y} + ky = 0, \quad y(0) = -1, \quad \dot{y}(0) = v_0$$

With natural frequency $\omega_0 = \sqrt{k / m}$ and damping ratio $\zeta = c / (2\sqrt{mk})$:

1. **Underdamped ($\zeta < 1$):** $\omega_d = \omega_0 \sqrt{1 - \zeta^2}$, $A = -1$, $B = \frac{v_0 + \zeta\omega_0 A}{\omega_d}$:
   $$x(t) = 1 + e^{-\zeta\omega_0 t}\big(A\cos(\omega_d t) + B\sin(\omega_d t)\big)$$
2. **Critically Damped ($|\zeta - 1| < 10^{-6}$):** $A = -1$, $B = v_0 + \omega_0 A$:
   $$x(t) = 1 + e^{-\omega_0 t}(A + Bt)$$
3. **Overdamped ($\zeta > 1$):** $r_{1,2} = -\omega_0(\zeta \mp \sqrt{\zeta^2 - 1})$, $c_1 = \frac{v_0 - r_2 A}{r_1 - r_2}$, $c_2 = A - c_1$:
   $$x(t) = 1 + c_1 e^{r_1 t} + c_2 e^{r_2 t}$$

- **`settlingDuration`:** Computed analytically as an upper bound then refined via binary search for the smallest $t \ge 0$ such that for all $\tau \ge t$, $|x(\tau) - 1| < 10^{-3}$ and $|\dot{x}(\tau)| < 10^{-3}$ (clamped to `[0.01, 30.0]` s to prevent runaway springs).
- **macOS 14 `allowsOverdamping` & `perceptualDuration`/`bounce`:**
  - `allowsOverdamping` (default `NO`): when `NO`, clamp $c \le 2\sqrt{mk}$ ($\zeta \le 1$) if `perceptualDuration` init is used; when `YES`, permit $\zeta > 1$ (`bounce < 0`).
  - `initWithPerceptualDuration:(CFTimeInterval)perceptualDuration bounce:(CGFloat)bounce` (exact Apple SwiftUI/QuartzCore formulas, $m = 1$, $b \in [-1, 1]$):
    $$\omega_0 = \frac{2\pi}{T_p}, \quad k = \omega_0^2, \quad c = \begin{cases} \dfrac{4\pi(1 - b)}{T_p} & b \ge 0 \\[6pt] \dfrac{4\pi}{T_p(1 + b)} & b < 0 \end{cases}$$

### 3.5 `CAKeyframeAnimation`, `CAAnimationGroup` & `CATransition`

- **`CAKeyframeAnimation`:**
  - `values` + `keyTimes` (defaults to uniform $i/(N-1)$) + per-segment `timingFunctions`.
  - `calculationMode`: `kCAAnimationLinear` (segment lerp), `kCAAnimationDiscrete` (step), `kCAAnimationPaced` (recompute `keyTimes` proportional to Euclidean/arc-length segment distances), `kCAAnimationCubic` (Catmull-Rom spline with `tensionValues`/`continuityValues`/`biasValues` Kochanek-Bartels support), `kCAAnimationCubicPaced` (arc-length parameterized spline).
  - `path` + `rotationMode`: flatten `CGPath` via in-tree `PlutoVG`, build cumulative arc-length table for $O(\log N)$ lookup of position & tangent angle; apply `kCAAnimationRotateAuto` ($\theta$) or `kCAAnimationRotateAutoReverse` ($\theta + \pi$) to `transform.rotation.z`.
- **`CAAnimationGroup`:** Evaluates child `animations` in the group's local `CAMediaTiming` time space (clipping child duration to group `duration`).
- **`CATransition`:** Captures pre-commit layer snapshot (`IOSurface`/image) and composites old vs. new backing store over `duration` using `kCATransitionFade` (crossfade), `MoveIn`, `Push`, or `Reveal` along `FromLeft`/`FromRight`/`FromTop`/`FromBottom`.

### 3.6 Zero-Idle-Wakeup Ticker & `ReduceMotion` Policy

- **`CAAnimationTicker` Singleton (replaces `CALayerContext.m:132` infinite `NSTimer`):**
  - Maintains a thread-safe set of layers with active animations (plus active `CAEmitterLayer`s).
  - Subscribes a single `CADisplayLink` (`P8-PERF-3`, synced to `/tmp/.eden_display_vblank`) **only when `activeCount` transitions `0 -> 1`**.
  - On each vblank tick: evaluates active animations, fires `animationDidStart:` / `animationDidStop:finished:`, marks dirty layers, and triggers one batched `[CATransaction flush]`.
  - **Immediately pauses/invalidates `CADisplayLink` when `activeCount` transitions `1 -> 0`**, guaranteeing **strictly `0 Hz` idle CPU wakeups**.
- **`NSWorkspace.accessibilityDisplayShouldReduceMotion`:**
  - Wired to `SL_HARMONY_PREF_REDUCE_MOTION` (`CARenderProto.h:83`, cached in-process and refreshed on Harmony preference change).
  - When `YES`: `CASpringAnimation` and geometry/transform `CABasicAnimation`s clamp duration to `0.0` (instant state change) or `0.15s` opacity crossfade for `CATransition`, eliminating motion sickness while preserving `completionBlock` and delegate callback ordering.

---

## 4. `CALayer` Subclasses & Upstream-First Vector/GPU Strategy (ZERO GPL/LGPL)

### 4.1 Upstream-First Library Evaluation (Zero New Vendoring Required)

| Candidate | License | Already In-Tree? | Verdict & Role |
| :--- | :--- | :---: | :--- |
| **`Libraries/PlutoSVG/plutovg`** | **MIT** | **Yes** | **SELECTED** for `CAShapeLayer` path flattening, arc-length `strokeStart`/`strokeEnd` subdivision, caps/joins/miter/dash stroking, and non-zero/even-odd rasterization. Zero new vendoring. |
| **`Onyx2D` (`Frameworks/Onyx2D`)** | **MIT** | **Yes** | **SELECTED** for `CGContext`/`CGImage`/`CGPath` bridge and `2x` Retina bitmap backing stores. |
| **`CoreText` (`Frameworks/CoreText`)** | **MIT/Apache-2.0** | **Yes** | **SELECTED** for `CATextLayer` (`CTTypesetter`/`CTLine`) shaping, wrapping, and truncation. |
| **`SLVulkanCompositor` (Vulkan 1.3)** | **EdenOS / Apache-2.0** | **Yes** | **SELECTED** for GPU-native `CAGradientLayer` (`axial`/`radial`/`conic`), `kCACornerCurveContinuous` squircle SDF, analytical drop shadows, and 3D perspective quads. |
| `Skia` / `Cairo` / `librsvg` | BSD / **LGPL** | No | **REJECTED** — `Cairo`/`librsvg` violate zero-LGPL; `Skia` duplicates `Onyx2D`+`PlutoVG`+`FreeType` at >50 MB footprint. |

### 4.2 Subclass Implementation Architecture

1. **`CAShapeLayer`:** Replace `F21TrimPath` parametric trimming (`CAShapeLayer.m`) with exact arc-length polyline subdivision using `PlutoVG`'s adaptive cubic/quadratic flattener (tolerance `0.25 / contentsScale` px). Compute cumulative arc length $L$, slice `[strokeStart * L, strokeEnd * L]` cleanly across subpaths, and rasterize fill (`nonZero`/`evenOdd`) + stroke (`lineWidth`, `lineCap`, `lineJoin`, `miterLimit`, `lineDashPattern`, `lineDashPhase`) into a dirty-tracked `IOSurface` at `contentsScale`.
2. **`CAGradientLayer`:** Add **Mode 5 (`axial`), Mode 6 (`radial`), Mode 7 (`conic`)** to `SLVulkanCompositor` (`shaders/blit_sdf.frag`) with a compact gradient UBO (up to 16 stops `(vec4 rgba, float loc)`, `startPoint`, `endPoint`, rounded-corner SDF mask). Keep the existing CPU `CGContextDraw*Gradient` path (`CAGradientLayer.m`) as fallback for `EDEN_COMP_BACKEND=cpu` / TCG or >16 stops.
3. **`CATextLayer`:** Back onto `CTTypesetterCreateWithAttributedString` + `CTTypesetterSuggestLineBreak` for proper word wrapping, `CTLineCreateTruncatedLine` for `start`/`middle`/`end` truncation, `kCAAlignmentJustified` via `CTLineCreateJustifiedLine`, and rasterize at `bounds.size * contentsScale` (`2x` Retina crisp glyphs).
4. **`CAReplicatorLayer`:** Render `instanceCount` copies with accumulated `instanceTransform`, per-instance color modulation (`instanceColor` + `i * (R,G,B,A)Offset` clamped to `[0,1]`), and `instanceDelay` time-shifted animation evaluation (`t - i * instanceDelay`). Honor `preservesDepth` when composing 3D transforms.
5. **`CATiledLayer`:** Partition `bounds` into `tileSize` (default `256×256` px) cells across `levelsOfDetail` / `levelsOfDetailBias`, dispatch tile `drawLayer:inContext:` work onto a bounded concurrent GCD queue, store rendered tiles in an LRU cache (evicted under `DISPATCH_SOURCE_TYPE_MEMORYPRESSURE`), and fade in newly completed tiles over `fadeDuration` (`0.25s`, `0s` when Reduce Motion is ON).
6. **`CAScrollLayer`:** Keep existing bounds-origin implementation (`CAScrollLayer.m:1-116`) and route `scrollToPoint:`/`scrollToRect:` through `bounds` implicit `CATransaction` actions.
7. **`CATransformLayer`:** Override rendering/serialization to pass child `CATransform3D`s directly into the parent 3D space without flattening to a 2D offscreen plane (ignoring `backgroundColor`, `border*`, `contents`, `masksToBounds`, matching Apple).
8. **`CAEmitterLayer` & `CAEmitterCell`:** Fixed-capacity particle ring buffer (default cap 4,096 particles/layer) stepped by `CAAnimationTicker` only while `birthRate > 0 && !hidden` (`0 Hz` when idle/hidden). Supports `emitterShape` (`point`/`line`/`rectangle`/`circle`/`cuboid`), `emitterMode`, and `CAEmitterCell` (`birthRate`, `lifetime`, `velocity`, `emissionLongitude`/`Range`, `xAcceleration`/`yAcceleration`, `spin`, `scale`/`scaleSpeed`, `color`/`RGBA speed`, `contents`).

### 4.3 Heavy Blur / Filter Policy (NON-NEGOTIABLE)

- Expose `CALayer.filters`, `CALayer.backgroundFilters`, `CALayer.compositingFilter`, and `CABackdropLayer` for full macOS binary/API compatibility (delegating `CIFilter` DAG evaluation to `P8-IMG-4`'s `CoreImage.framework`).
- **Strictly honor `EnableBackdropBlur=false` by default** (from `P8-HARM-3` & `P8-PERF-3`): `CABackdropLayer` and `backgroundFilters` with blur kernels allocate **0 blur buffer bytes** and render crisp Harmony tinted elevated surfaces (`SLVulkanCompositor` Mode 2) unless the user explicitly opts into backdrop blur in System Settings.

---

## 5. Out-of-Process `CAContext` / `CALayerHost` / `CARemoteLayerServer` & `SkyLightServer` Integration

### 5.1 Mach IPC Protocol (`CARenderProto` v2 + Fence Extensions)

Building cleanly on `P8-APP-3`'s `CARenderProto` v2 (`CA_MAX_TREE_NODES = 4096`, `host_context_id`, `CATransform3D`, `contentsScale`, `MACH_NOTIFY_DEAD_NAME`) without colliding with Stage 44 (`50141..50156`, `50320..50323`):

| Opcode | Message | Purpose |
| :--- | :--- | :--- |
| `50160` | `CA_MSG_CREATE_FENCE` | Allocates a Mach send-once/send fence right bound to the current `CAContext` commit transaction (`-[CAContext createFencePort]`). |
| `50161` | `CA_MSG_SET_FENCE` | Attaches an incoming fence port (`-[CAContext setFencePort:commitHandler:]`) so `SkyLightServer` atomically holds presentation of both host and child `CAContext` trees until both commit (eliminating split-frame resize flicker in Chromium/Electron/WebKit/`NSRemoteView`). |
| `50162` | `CA_MSG_ORDER_CONTEXT` | Implements `-[CAContext orderAbove:]` / `orderBelow:` / `level` ordering. |
| `50163` | `CA_MSG_COMMIT_GRADIENT` | Optional compact OOL gradient stop table referenced by `node->gradient_idx` for GPU-native `CAGradientLayer`. |

**Extended `ca_layer_node_v2_t` (128 bytes, 16-byte aligned):**
- Retains `P8-APP-3`'s `host_context_id`, `CATransform3D` (16 floats -> 64B or packed affine/3D index), `contentsScale`, `iosurface_id`, `bg_rgba`, `corner_radius`.
- Adds `border_width`, `border_rgba`, `shadow_rgba`, `shadow_radius`, `shadow_offset_x/y`, `masked_corners` (4 bits) + `corner_curve` (1 bit) + `blend/gradient/mask` flags, `contents_rect` (4 `uint16_t` UNORM), `contents_center` (4 `uint16_t` UNORM), and `mask_node_idx` (`int16_t`).

### 5.2 Single-Pass Zero-Copy Vulkan Compositing & Dirty-Rect Culling

1. **Retire CPU Post-Readback Overlay (`CARenderServerCore.c:2959-2964`):**
   - Feed `g_contexts[]` directly into `SLVulkanCompositor` during Pass 1–3 alongside window surfaces.
   - When traversing a layer node with `host_context_id != 0` (`CALayerHost`), look up the child `CAContext` by `context_id` in $O(1)$ hash table, push the host node's clip rect + `CATransform3D` + opacity onto the compositor matrix stack, and recurse into the child's layer tree (with cycle guard `max_depth = 16`).
   - Every layer with `iosurface_id != 0` resolves through `SLVulkanCompositor`'s existing 64-slot `EdenVkIOSurfaceImage` LRU cache (`eden_vk_iosurface_import_by_id`) — **0 CPU readbacks** across process boundaries (Chromium GPU process → `CALayerHost` → AppKit window → scanout in one Vulkan render pass).
2. **Tight Per-Node Dirty-Rect Culling (Retire `CARenderServerCore.c:1578`):**
   - Retain the previous committed `ca_layer_node_v2_t[]` array per `CAContext`.
   - On `CA_MSG_COMMIT_TREE`, diff old vs. new nodes by `layer_id` and mark only the union of old + new screen-space bounding boxes of changed/added/removed nodes via `ca_damage_add_rect()`, rather than `ca_damage_mark_full()`.
3. **Crash Resilience (`MACH_NOTIFY_DEAD_NAME`):**
   - Replace `kill(pid, 0)` polling (`CARenderServerCore.c:2679-2700`) with `mach_port_request_notification(..., MACH_NOTIFY_DEAD_NAME, ...)` on each `CAContext`'s client death port (reusing the exact pattern proven in `SkyLightServer.c:1105-1135`). When a child process (e.g., Chromium renderer/GPU helper) crashes, `SkyLightServer` immediately tears down its `CAContext`, releases its `IOSurface` references, and damages only the host `CALayerHost` rect.
4. **FREEDOM Policy (Zero Entitlement Gating):**
   - `CAContext`, `CALayerHost`, `CARemoteLayerServer`, `CARemoteLayerClient`, and `CARenderServer` enforce **zero Apple private entitlements** (no `com.apple.quartzcore.global-capture`, `com.apple.private.skylight`, or sandbox blocks). Any user-installed app, browser, or tool can create remote contexts and host cross-process layers freely.

---

## 6. Concrete, File-Disjoint Work-Package Breakdown (`P8-CA-1..4`)

All 4 work packages are strictly file-disjoint with each other and with Stages 3.6, 4, 12, 14, 15, 40, and 44:

### `P8-CA-1` — Scene Graph, Model/Presentation Trees, `CATransaction`, `CAAction` & `CATransform3D` ABI
- **Dependencies:** `HB-L5-storyboard-autolayout-calayer`
- **Owned Files:**
  - `Frameworks/QuartzCore/{CALayer.{h,m},CATransaction.{h,m},CATransactionGroup.{h,m},CAAction.h,CATransform3D.{h,m},Makefile}`
  - `Frameworks/AppKit/{NSViewBackingLayer.{h,m},NSAnimation/NSAnimationContext.m}`
  - `tools/tests/HB-P8-CA-1-scenegraph-transaction-gate.sh`
- **Scope:** Model vs. presentation layer trees (`presentationLayer`/`modelLayer`); `CFRunLoopObserver` (`kCFRunLoopBeforeWaiting`, `kCFRunLoopCommonModes`) implicit `CATransaction` + animation-bound `completionBlock` + mutex `lock`/`unlock`; full 4-step `CAAction` resolution (`delegate` → `actions` → `style` → `+defaultActionForKey:`); `CATransform3DTranslate` bug fix + `CATransform3DRotate`/`Invert`; `cornerCurve` (`kCACornerCurveContinuous` squircle) + `maskedCorners` + `shadow*` + `mask` + `contentsGravity`/`Rect`/`Center` + `zPosition` stable sort; `NSAnimationContext` + `NSViewBackingLayer` wiring; `-Wl,-reexport_framework,CoreVideo` in `Makefile`.
- **Verification Gate (`--arch both`):** Dual-arch (`arm64` HVF + `amd64` TCG) ABI/symbol audit against host `QuartzCore.tbd`, `CATransform3D` matrix parity (`max_abs_err < 1e-6`), `CATransaction` nesting & `CAAction` precedence unit suite, `NSAnimationContext` grouping test (`FAILS=0`).

### `P8-CA-2` — Physics & Keyframe Animation Engine (`CASpringAnimation`, `CAMediaTimingFunction`, `CAKeyframeAnimation`, `CAAnimationGroup`, `CATransition`) + 0 Hz Idle Ticker
- **Dependencies:** `P8-CA-1`, `P8-PERF-3` (for `CADisplayLink`)
- **Owned Files:**
  - `Frameworks/QuartzCore/{CAMediaTiming.h,CAMediaTimingFunction.{h,m},CAAnimation.{h,m},CAPropertyAnimation.{h,m},CABasicAnimation.{h,m},CASpringAnimation.{h,m},CAKeyframeAnimation.{h,m},CAAnimationGroup.{h,m},CATransition.{h,m},CAAnimationTicker.{h,m},CALayerContext.m,CARenderer.m}`
  - `Frameworks/AppKit/NSView+Animator.m` (or `NSView.m` animator hooks post-`HB-L5`)
  - `tools/tests/HB-P8-CA-2-animation-physics-gate.sh`
- **Scope:** Exact cubic-Bézier Newton-Raphson+bisection solver; `CABasicAnimation` 6-rule + `additive`/`cumulative` + quaternion SLERP `CATransform3D` + `CGColor` + `CGPath` interpolation; `CASpringAnimation` (underdamped/critical/overdamped + `settlingDuration` + macOS 14 `allowsOverdamping` & `perceptualDuration`/`bounce`); `CAKeyframeAnimation` (`values`/`path`/`keyTimes`/`calculationMode`/`rotationMode`); `CAAnimationGroup` & `CATransition`; `CAAnimationTicker` subscribed to `CADisplayLink` *only* while `activeCount > 0` (retiring `CALayerContext.m:132` infinite timer); `SL_HARMONY_PREF_REDUCE_MOTION` / `NSWorkspace.accessibilityDisplayShouldReduceMotion` integration.
- **Verification Gate (`--arch both`):** Host macOS vs. EdenOS (`arm64` + `amd64`) numerical parity probe sampling `CAMediaTimingFunction` (all 5 presets, 101 points, `max_abs_err < 1e-4`) and `CASpringAnimation` (underdamped/critical/overdamped + `perceptualDuration`/`bounce`, `max_abs_err < 5e-4`, `settlingDuration` within `2%`); **0 Hz idle wakeup verification** (confirm `CADisplayLink` pauses within 1 frame of animation completion and `0` timer wakeups over a 3-second idle window); Reduce Motion instant/crossfade test (`FAILS=0`).

### `P8-CA-3` — `CALayer` Subclasses (`CAShapeLayer`, `CAGradientLayer`, `CATextLayer`, `CAReplicatorLayer`, `CATiledLayer`, `CAScrollLayer`, `CATransformLayer`, `CAEmitterLayer`, `CABackdropLayer`)
- **Dependencies:** `P8-CA-1`, `P8-CA-2`
- **Owned Files:**
  - `Frameworks/QuartzCore/{CAShapeLayer.{h,m},CAGradientLayer.{h,m},CATextLayer.{h,m},CAReplicatorLayer.{h,m},CATiledLayer.{h,m},CAScrollLayer.{h,m},CATransformLayer.{h,m},CAEmitterLayer.{h,m},CAEmitterCell.{h,m},CABackdropLayer.{h,m}}`
  - `tools/tests/HB-P8-CA-3-layer-subclasses-gate.sh`
- **Scope:** `CAShapeLayer` arc-length `strokeStart`/`strokeEnd` subdivision via in-tree `Libraries/PlutoSVG/plutovg` (MIT); `CATextLayer` `2x` Retina `contentsScale` + `CTTypesetter` wrapping/truncation/justification; `CAReplicatorLayer` `instanceDelay` + RGBA offsets + `preservesDepth`; `CATiledLayer` async GCD LRU tile cache; `CATransformLayer` 3D passthrough; `CAEmitterLayer` + `CAEmitterCell` (`0 Hz` when `birthRate == 0 || hidden`); `CABackdropLayer` API surface honoring `EnableBackdropBlur=false` (`0` blur bytes default).
- **Verification Gate (`--arch both`):** Functional + memory-pressure eviction tests for all 9 subclasses + mandatory **`>= 2`-pass `2x` Retina Light + Dark QMP PNG visual critique** rendering a CoreAnimation Showcase gallery (`CAShapeLayer` dashed/trimmed paths, `CAGradientLayer` axial/radial/conic, `CATextLayer` Retina typography, `CAReplicatorLayer` color-shifted ring, `CALayer` continuous squircles, shadows, and `m34` 3D perspective cards).

### `P8-CA-4` — Out-of-Process `CAContext` Fences, Per-Node Dirty-Rect Diffing & Single-Pass `SLVulkanCompositor` Integration
- **Dependencies:** `P8-CA-1`, `P8-CA-3`, `P8-APP-3`, `P8-GPU-4`, `P8-PERF-3`
- **Owned Files:**
  - `Frameworks/QuartzCore/{CAContext.{h,m},CAFenceHandle.{h,m},CARenderServer.m}`
  - `CoreServices/SkyLightServer/{CARenderProto.h,CARenderServerCore.c,SLVulkanCompositor.{h,c},shaders/blit_sdf.frag}`
  - `tools/tests/HB-P8-CA-4-remote-compositor-gate.sh`
- **Scope:** Mach opcodes `50160..50163` (`CAFenceHandle`, `createFencePort`/`setFencePort:commitHandler:`, `orderAbove:`/`orderBelow:`, `contextWithCGSConnection:options:`); extended `ca_layer_node_v2_t` (borders, shadows, squircle flag, `maskedCorners`, `contentsRect`/`Center`, `mask_node_idx`); move `g_contexts[]` + `CALayerHost` recursion into `SLVulkanCompositor` Pass 1–3 (0 CPU readbacks, retiring `CARenderServerCore.c:2959-2964` CPU overlay); add GPU `blit_sdf.frag` squircle SDF + Modes 5–7 (`axial`/`radial`/`conic` gradients); per-node dirty-rect diffing (retiring `CARenderServerCore.c:1578` `ca_damage_mark_full()`); `MACH_NOTIFY_DEAD_NAME` reaping (retiring `kill(pid, 0)` at `CARenderServerCore.c:2679-2700`); zero entitlement gating.
- **Verification Gate (`--arch both`):** Two-process `CAContext`/`CALayerHost` IPC + fence synchronization test (child writes `IOSurface` → host composites with `0` CPU readbacks → `SIGKILL` child → verify `MACH_NOTIFY_DEAD_NAME` reaps context within `< 50 ms` and damages only the host rect); `>= 2`-pass `2x` Retina Light + Dark QMP PNG visual critique comparing Vulkan vs. `EDEN_COMP_BACKEND=cpu` parity (`FAILS=0`).

---

## 7. Director Decisions Needed

1. **`P8-APP-3` vs. `P8-CA-4` `CARenderProto` v2 Struct Coordination:**
   - *Decision:* Should `P8-APP-3` land the final 128-byte `ca_layer_node_v2_t` struct layout (with reserved fields for borders/shadows/squircles/gradients) upfront so `P8-CA-4` never changes wire ABI?
   - *Recommendation:* **Yes** — define the 128-byte `ca_layer_node_v2_t` header once in `P8-APP-3` (with zero-initialized fields for `P8-CA-4`) to avoid a v3 protocol bump.
2. **Legacy OpenGL `CARenderer` / `CAWindowOpenGLContext` (`GL_UNDEFINED` in `Makefile:75-78`):**
   - *Decision:* Keep the legacy Cocotron OpenGL `CARenderer` symbols stubbed behind `-Wl,-U` for binary compatibility, or route `CARenderer` to `Onyx2D`/`SLVulkanCompositor`?
   - *Recommendation:* **Keep symbols exported** (avoid breaking legacy binaries) while routing `CARenderer` evaluation through the new `CAAnimationTicker`/scene-graph engine and deprecating `CALayerContext`'s 60 Hz `NSTimer`.
3. **`CAShapeLayer` Vector Backend (`PlutoVG` vs. GPU Tessellation):**
   - *Decision:* Use in-tree `Libraries/PlutoSVG/plutovg` (MIT) to rasterize `CAShapeLayer` into cached `IOSurface`s at `contentsScale`, or add a GPU triangle tessellator (`earcut.hpp`) in `SLVulkanCompositor`?
   - *Recommendation:* **In-tree `PlutoVG` -> `IOSurface`** — zero new vendoring, exact anti-aliased strokes/dashes/joins/even-odd rules on both `arm64` HVF and `amd64` TCG, and `0` per-frame CPU cost once cached.
4. **CoreImage Re-Export Ordering (`QuartzCore/Makefile`):**
   - *Decision:* Add `-Wl,-reexport_framework,CoreVideo` in `P8-CA-1` now and defer `-Wl,-reexport_framework,CoreImage` to `P8-IMG-4` (when standalone `CoreImage.framework` is extracted)?
   - *Recommendation:* **Yes** — avoids circular build dependencies until `P8-IMG-4` extracts `CoreImage.framework` out of `QuartzCore`.
