<!-- SPDX-License-Identifier: MPL-2.0 -->
# Bringing `SwiftUI.framework`, `Combine.framework`, and `AttributeGraph.framework` to EdenOS (`arm64` + `amd64`)

**Track:** Slot #6 — Dedicated Research Track (Read-Only Audit & Architecture Blueprint)  
**Target Repository:** `/Users/ariya/eden-os/EdenOS`  
**Architectures:** `arm64` (Apple Silicon HVF) + `amd64` (`x86_64` TCG, `-mno-avx -mno-avx2`)  
**Date:** 2026-12-20

---

## Executive Recommendation

Adopt an **upstream-first, permissively licensed, two-speed architecture**:

1. **Immediate Unmodified Binary ABI Parity** for `Observation` (Apple OSS `swift/stdlib/public/Observation`, **Apache-2.0 WITH LLVM-exception**, already present in `../build/swift-src/swift/`) and `Combine.framework` (`OpenCombine/OpenCombine`, **MIT**, compiled with `-module-name Combine -enable-library-evolution`). Both have compact, stable symbol surfaces (8 core symbols for `Observation` in real macOS apps; ~2,129 symbols total in `Combine.tbd`) and can run unmodified Xcode-built macOS binaries immediately.
2. **Source-Level Compilation First, Curated Binary ABI Second** for `AttributeGraph.framework` (`OpenSwiftUIProject/OpenAttributeGraph`, **MIT**, C++/Swift) and `SwiftUICore.framework` + `SwiftUI.framework` (`OpenSwiftUIProject/OpenSwiftUI`, **MIT**, bridged to EdenOS's existing `AppKit`, `QuartzCore`, `Onyx2D`, `CoreText`, `CoreUI`, and `SkyLight` design system). Host `MacOSX.sdk` `.tbd` measurements prove `SwiftUI` + `SwiftUICore` export **~64,366 symbols** combined, and a single native macOS app (`Calculator.app`) imports **1,882 distinct `SwiftUI` symbols**. Full unmodified-binary ABI parity for arbitrary macOS SwiftUI apps is a multi-quarter endeavor; **source-level compilation** against `EdenOS.sdk` (`import SwiftUI`) delivers native, Retina, Light/Dark, SkyLight-vibrant SwiftUI apps on both architectures in 4 disjoint work packages, while laying the exact `-enable-library-evolution` foundation for incremental Tier-1 binary ABI parity (~470 shared core symbols).
3. **Hard Rejections:** Strictly reject `OpenSwiftUIProject/DarwinPrivateFrameworks` (redistributes proprietary Apple `.xcframework`/interface artifacts despite its MIT repo label), `rule-forks/OpenCombine-OpenCombine` (**AGPL-3.0**), `TokamakUI/Tokamak` (archived Jan 28, 2026; WebAssembly/DOM-only), `skiptools/skip-ui` (Android Jetpack Compose transpiler), and `moreSwift/swift-cross-ui` (divergent "SwiftUI-inspired" API with no `AttributeGraph` or binary ABI path).

---

## Section 1 — Audit of Current EdenOS Swift 6.2 Runtime, Overlays & AppKit/QuartzCore Readiness

### 1.1 Swift 6.2 Runtime & Concurrency Staging (`arm64` + `amd64`)

Host toolchain verification (`swiftc --version`):
- **Host compiler:** `Apple Swift version 6.2 (swiftlang-6.2.0.19.9 clang-1700.3.19.1)`, targeting `arm64-apple-macos15.0` and `x86_64-apple-macos15.0`.
- **Staged runtime & overlays:** Both `../build/sysroot-arm64/usr/lib/swift/` and `../build/sysroot-amd64/usr/lib/swift/` currently stage **19 identical dylibs** per architecture:
  - Core & Concurrency: `libswiftCore.dylib` (7.46 MB arm64 / 7.63 MB amd64), `libswift_Concurrency.dylib` (881 KB / 890 KB), `libswift_StringProcessing.dylib`, `libswiftDarwin.dylib`, `libswift_errno.dylib`, `libswiftCompatibilitySpan.dylib`, `libswiftSwiftOnoneSupport.dylib`, `libswiftos.dylib`.
  - P7 Darwin & GUI Overlays (built by `tools/build-swift-overlays.sh:1-580` from `Libraries/SwiftOverlays/*`): `libswiftObjectiveC.dylib`, `libswiftCoreGraphics.dylib`, `libswiftDispatch.dylib`, `libswiftFoundation.dylib` (4.42 MB / 5.37 MB, relinked with `FoundationEssentials.o` + ObjC bridge), `libswiftCoreFoundation.dylib` (hosts `CGFloat` matching macOS 13+ ABI, `Libraries/SwiftOverlays/CoreFoundation/CGFloat.swift:1-5`), `libswiftIOKit.dylib`, `libswiftQuartzCore.dylib`, `libswiftXPC.dylib`, `libswiftUniformTypeIdentifiers.dylib`, `libswiftMetal.dylib`, `libswiftAppKit.dylib`.
- **Verification Gates:** Note that `tools/tests/HB-L2-swift6-*` does not exist in the repository; Swift 6 verification is implemented by:
  - `tools/tests/HB-phase5-swift-gate.sh:131,283-301` (compiles `HB-phase5-swift-probe.swift` for `arm64-apple-macos13.0` and `x86_64-apple-macos13.0` and boots cold QEMU).
  - `tools/tests/HB-P7-swift-overlays-gate.sh` + `HB-P7-swift-overlays-probe.swift:3` (exercises `Dispatch`, `ObjectiveC`, `CoreGraphics`, `Foundation`).
  - `tools/tests/HB-P7-swift-gui-overlays-gate.sh:9-11,121,284-302` + `HB-P7-swift-gui-overlays-probe.swift:4` (compiles unmodified stock-SDK binaries for `arm64-apple-macos15.0` and `x86_64-apple-macos15.0`, boots `arm64` HVF + `amd64` TCG, verifies `FAILS=0`, `0` panics, `0` crash corpses).
- **Critical Staging Gap #1 — `libswiftObservation.dylib` is MISSING:** Neither `sysroot-arm64/usr/lib/swift/` nor `sysroot-amd64/usr/lib/swift/` contains `libswiftObservation.dylib`. Yet Apple's official open-source Swift 6.2 `Observation` sources are **already checked out locally** at `../build/swift-src/swift/stdlib/public/Observation/Sources/Observation/` (`Observable.swift`, `ObservationRegistrar.swift`, `ObservationTracking.swift`, `Observations.swift`, `Locking.cpp/.swift`, `ThreadLocal.cpp/.swift`). Every modern macOS SwiftUI binary (`Calculator.app`, `Clock.app`, `Weather.app`) hard-links `/usr/lib/swift/libswiftObservation.dylib`.
- **Critical Staging Gap #2 — Weak-Linked Auxiliary Overlays:** Unmodified macOS SwiftUI apps also weak-link `libswift_Builtin_float.dylib`, `libswiftsimd.dylib`, `libswiftOSLog.dylib`, `libswiftSpatial.dylib`, and `libswiftCoreImage.dylib`. Weak imports tolerate absence at `dyld` load time only if not referenced at runtime; `libswift_Builtin_float` and `libswiftsimd` should be tracked if `SwiftUI` vector math or `OpenRenderBox` triggers them.

### 1.2 Host-vs-Guest ABI, Library Evolution & Runtime Hooks

- **Resilient ABI (`-enable-library-evolution`) Already Enforced:** Every overlay in `tools/build-swift-overlays.sh` compiles with `-parse-as-library -enable-library-evolution -module-name <Mod> -import-underlying-module` (e.g., `ObjectiveC` at `:157-159`, `CoreGraphics` at `:182-184`, `Dispatch` at `:206-208`, `Foundation` at `:230-238`, `AppKit` at `:462-464`).
- **TCG-Safe `amd64` Codegen:** `tools/build-swift-overlays.sh:139-140` enforces `cc_extra="-mno-avx -mno-avx2"` and `swift_extra="-Xcc -mno-avx -Xcc -mno-avx2"` on `x86_64`, preventing illegal-instruction traps under QEMU TCG.
- **Install-Name & Linkage Hygiene:** `rewrite_swift_deps()` (`tools/build-swift-overlays.sh:76-100`) rewrites `@rpath/libswift*.dylib` to `/usr/lib/swift/libswift*.dylib`, and `verify_dylib()` (`:102-117`) hard-fails if any dylib leaks `/opt/homebrew`, `/usr/local`, `@rpath`, `/Users/`, `/Library/Developer`, or `/Applications/Xcode`.
- **Swift Runtime & `dyld` Interop Hooks Verified Present:**
  - `nm -gU ../build/sysroot-arm64/usr/lib/swift/libswiftCore.dylib` confirms full presence of resilient runtime lookup hooks: `_swift_getTypeByMangledName`, `_swift_getTypeByMangledNameInContext`, `_swift_getTypeByMangledNameInContext2`, `_swift_getTypeByMangledNameInContextInMetadataState2`, `_swift_conformsToProtocol`, `_swift_conformsToProtocol2`, `_swift_getWitnessTable`, `_swift_getAssociatedTypeWitness`, `_swift_getForeignTypeMetadata`, and `_swift_dynamicCast*`.
  - `Libraries/dyld/dyld3/APIs.cpp:1843` already registers Swift 5+ metadata sections (`"__swift5_protos"`, `"__swift5_proto"`, `"__swift5_types"`, `"__swift5_replace"`), and `Libraries/dyld/dyld3/APIs.cpp:1488-1496` provides `_dyld_for_each_objc_class` and `_dyld_for_each_objc_protocol`.
- **Critical SDK Gap — Zero `.swiftmodule` / `.swiftinterface` Files in Sysroot:** Searching `../build/sysroot-arm64/usr/lib/swift/` and `../build/sysroot-arm64/System/Library/Frameworks/` returns **0** `.swiftmodule`, `.swiftinterface`, or `.tbd` files. Currently, `tools/build-swift-overlays.sh:56` compiles against the host macOS SDK (`SDK=$(xcrun --show-sdk-path)`) and emits only `.dylib`s without `-emit-module-interface`. For `SwiftUI` and `Combine` (and especially for building SwiftUI apps cleanly against EdenOS's exact API surface without accidentally importing unimplemented macOS 26 symbols), EdenOS must emit `.swiftinterface` + `.tbd` artifacts into an `EdenOS.sdk` overlay directory.

### 1.3 AppKit & QuartzCore Hosting Surface Audit

An audit of `Frameworks/AppKit/` and `Frameworks/QuartzCore/` reveals strong foundational plumbing alongside specific hosting gaps required by `NSHostingView` and `SwiftUI` animations:

| Component | EdenOS Status (`file:line`) | Readiness for SwiftUI Hosting |
|---|---|---|
| **`NSView` Layer-Backing** | `Frameworks/AppKit/NSView.m:104` sets `NSViewLayersEnabled = YES` by default; `wantsLayer` (`:1577`), `setWantsLayer:` (`:1660`), `makeBackingLayer` (`:1602`), `setLayer:` (`:1675`), `clipsToBounds` (`:1583`) are implemented; `_createLayerContextIfNeeded` (`:1613`) composites directly into the window `CGContext` via `CATransaction`/`CARenderServer`. | **Ready** for layer-hosted `CALayer` trees (`NSHostingView` sets `wantsLayer = true`). |
| **`NSView` Layout & Sizing** | `Frameworks/AppKit/NSView.h:70-408` and `NSView.m` **lack** modern Auto Layout / SwiftUI sizing hooks: no `fittingSize`, no `intrinsicContentSize`, no `layout` override contract, no `viewDidChangeEffectiveAppearance` notification hook (`effectiveAppearance` exists at `NSView.m:2239` and `NSAppearance.h:48`). | **Gap (WP2):** Must add `layout`, `needsLayout`, `setNeedsLayout:`, `layoutSubtreeIfNeeded`, `fittingSize`, `intrinsicContentSize`, `invalidateIntrinsicContentSize`, and `viewDidChangeEffectiveAppearance`. |
| **`NSViewController`** | `Frameworks/AppKit/NSViewController.h:5`, `NSViewController.m:12-100` implements `initWithNibName:bundle:`, `view`, `loadView`, `viewDidLoad`, `title`, `representedObject`. | **Gap (WP2):** Needs `preferredContentSize`, `viewWillLayout`, `viewDidLayout`, `addChildViewController:` / `childViewControllers` for `NSHostingController` and `NavigationSplitView`. |
| **`NSWindow` & `NSApplication`** | `Frameworks/AppKit/NSWindow.m:186` (`windowWithContentViewController:`), `:631-652` (`contentViewController` + `viewWillAppear`/`viewDidAppear`), `:465-524` (`backingScaleFactor` for `2x` Retina). `NSApplication.h:88` conforms to `NSAppearanceCustomization`; `Libraries/SwiftOverlays/AppKit/AppKit.swift:8-15` exposes `NSApplicationMain`. | **Mostly Ready** for `WindowGroup` and `App.main()`. Needs `NSWindow.toolbar` / `titlebarAppearsTransparent` polish for macOS-grade `NavigationSplitView` chrome. |
| **Visual Design System (`NSAppearance`, `NSVisualEffectView`, `CoreUI`)** | `Frameworks/AppKit/NSAppearance.h:13-20` defines `Aqua`, `DarkAqua`, `VibrantLight`, `VibrantDark`. `Frameworks/AppKit/NSVisualEffectView.h:15-34` defines all 19 macOS `NSVisualEffectMaterial` cases; `NSVisualEffectView.m:4,17,185-217` drives real `SkyLight` compositor backdrop blur. `Frameworks/AppKit/NSImage.m:204-211,273,446-477,1181-1182` routes `imageWithSystemSymbolName:` directly to CoreUI (`CUICopySystemSymbolImage` / `CUICopyTintedSystemSymbolImage` at `2.0x`). | **Strong Asset:** SwiftUI `.material`, semantic `Color`, and `Image(systemName:)` can map 1:1 to native EdenOS design-system primitives with zero flat fallbacks. |
| **`QuartzCore` (`CALayer`, `CATransaction`, `CADisplayLink`)** | `Frameworks/QuartzCore/CALayer.h:25-90` exposes `sublayers`, `position`, `bounds`, `frame`, `opacity`, `contents`, `backgroundColor`, `cornerRadius`, `borderWidth`, `borderColor`, `masksToBounds`, `zPosition`, `contentsScale`, `transform`, `sublayerTransform`. `CATransaction.m:15-120` implements thread-local transaction stack, `begin`/`commit`, `disableActions`, `animationDuration`, `completionBlock`. **However, `CADisplayLink` does NOT exist in `Frameworks/QuartzCore/`.** Only `CVDisplayLink` exists in `Frameworks/CoreVideo/CVDisplayLink.m:2,64-152` (60 Hz serial dispatch timer). | **Gap (WP2):** Must add `CADisplayLink` (and `NSView.displayLink(target:selector:)`) in `QuartzCore`/`AppKit` backed by `CVDisplayLink` to drive SwiftUI's `Transaction`/animation frame loop. |

### 1.4 License Hygiene Audit

- **All 25 files** in `Libraries/SwiftOverlays/*` (`AppKit`, `CoreFoundation`, `CoreGraphics`, `Dispatch`, `Foundation`, `IOKit`, `Metal`, `ObjectiveC`, `QuartzCore`, `UniformTypeIdentifiers`, `XPC`) carry explicit `// SPDX-License-Identifier: MPL-2.0` headers (verified via `head -n 5 Libraries/SwiftOverlays/*/*`).
- `../build/swift-src/swift/` (`libswiftCore`, `libswift_Concurrency`, `Observation`) carries Apple's **Apache-2.0 WITH LLVM-exception** (`../build/swift-src/swift/LICENSE.txt`).
- `Libraries/_PROVENANCE` records clean **APSL-2.0** (`Libsystem`, `dyld-1066.8`) and **Unicode-3.0** (`ICU 78.3`).
- **Verdict:** 100% license-clean; zero GPL/LGPL/AGPL or proprietary binary contamination.

---

## Section 2 — First-Principles Analysis of Apple's `SwiftUI` / `Combine` / `AttributeGraph` Architecture

### 2.1 Reactive Data-Flow Graph (`AttributeGraph.framework` / `AG`)

Apple's `SwiftUI` is **not** a React-style virtual DOM tree differ. Its core engine is `AttributeGraph.framework` (`AG`), a C++ incremental computation engine with a thin Swift projection:

1. **Typed Attribute Nodes (`AGAttribute`):** Every piece of view state (`@State` box), environment value (`EnvironmentValues`), view body (`DynamicBody`), layout trait (`LayoutComputer`), geometry (`ViewGeometry`), and display output (`DisplayList`) is an immutable-ID node in a persistent directed acyclic graph (DAG) backed by slab/arena-allocated typed storage (`AGTypeID` carrying Swift value witness tables for copy/destroy/equality).
2. **Dynamic Dependency Tracking & Topological Evaluation:** While node $B$ executes its update function (`AGAttributeBody`), reading node $A$ via `AGGraphGetValue(A)` dynamically records an incoming edge $A \to B$ in the thread-local evaluation context. When $A$ mutates, `AG` marks $A$ dirty and propagates a **pending-dirty bit** downstream along outgoing edges in $O(\text{affected})$ time without immediately recomputing. On the next display-link tick (`CATransaction` / `CADisplayLink`), `AGGraphUpdate` evaluates dirty nodes in topological order; if an intermediate node's new value compares equal (via `Equatable` or POD `memcmp` witness) to its previous value, **cutoff propagation stops immediately** and downstream subtrees are untouched.
3. **`Subgraph` Lifetime & Invalidation:** Dynamic branches (`if/else`, `switch`, `ForEach` rows) allocate child `AGSubgraph` arenas. When a branch disappears, invalidating its `Subgraph` deterministically tears down all owned attributes, `AnyCancellable` subscriptions, `Observation` registrations, and `NSViewRepresentable` coordinators in one pass—preventing leaks.
4. **Why Naive Tree-Diffing Fails on macOS:** Complex macOS apps (`NavigationSplitView` + 1,000-row `List` + toolbar + inspector + live 60 Hz animations) would re-allocate and diff thousands of `View` structs per frame under naive tree-diffing. `AttributeGraph` isolates a counter increment or slider drag to the 3–5 attributes that actually depend on it.

### 2.2 State & Observation (`Combine.framework` + `Observation.framework`)

SwiftUI bridges two generations of reactive state into `AttributeGraph`:

- **Combine (`ObservableObject` / `@Published` / `AnyCancellable`):** `@ObservedObject` and `@StateObject` subscribe to `object.objectWillChange` (`ObservableObjectPublisher`). Any `@Published` property mutation fires `objectWillChange.send()` *before* storage changes, which marks the subscribing `AttributeGraph` attribute dirty. Granularity is **object-wide** (any property change invalidates all views observing that object).
- **Swift 5.9+ Observation (`@Observable` / `ObservationRegistrar`):** The `@Observable` macro synthesizes `registrar.access(self, keyPath:)` in every getter and `registrar.withMutation(of: self, keyPath:)` (`willSet`/`didSet`) in every setter. `SwiftUI` wraps `View.body` evaluation in `withObservationTracking { ... } onChange: { ... }` (via `libswiftObservation.dylib`), registering per-property callbacks that invalidate only the exact `AttributeGraph` node that read that specific `KeyPath`.

### 2.3 Layout, ViewGraph & Platform Hosting (`SwiftUICore` + `SwiftUI` + `AppKit`)

Since macOS 15, Apple split SwiftUI into platform-agnostic **`SwiftUICore.framework`** (view graph, layout engine, `Text`/`Color`/`Shape`/`DisplayList`, animations) and platform-specific **`SwiftUI.framework`** (which re-exports `SwiftUICore` and implements AppKit/UIKit hosting):

1. **`View` → `ViewList` → `Layout`:** `_makeView(view:inputs:)` and `_makeViewList(view:inputs:)` lower declarative `View` structs into `AttributeGraph` nodes. Layout runs a single-pass negotiation protocol (`Layout.sizeThatFits(proposal:subviews:cache:)` and `placeSubviews(in:proposal:subviews:cache:)`) using `ProposedViewSize` (`nil` = ideal, `0` = min, `.infinity` = max).
2. **`DisplayList` & Rendering (`RenderBox` vs. `QuartzCore`/`Onyx2D`):** `SwiftUICore` produces a flat, z-ordered `DisplayList` of drawing primitives (solid/gradient fills, vector `Path`s, `Text` glyph runs, `Image`s, backdrop `Material`s, platform `NSView` representables, clip/opacity/transform effects). On Apple macOS, `SwiftUI` renders `DisplayList` through private `RenderBox.framework` (Metal-backed display lists) + `CALayer` sublayers. On EdenOS, **`DisplayList` can render directly into layer-backed `CALayer` + `Onyx2D`/`CoreText` + `NSVisualEffectView` (`SkyLight`)**, avoiding any dependency on Apple's private `RenderBox` while preserving `2x` Retina crispness and hardware-composited translucency.
3. **AppKit Hosting:** `NSHostingView<Content>` subclasses `NSView` (`wantsLayer = true`), owns a `ViewGraph`, pumps `AGGraphUpdate` on `CADisplayLink`/`CATransaction`, forwards `NSEvent` mouse/keyboard/scroll events into SwiftUI's gesture/responder hit-testing graph, and embeds `NSViewRepresentable` children as real `NSView` subviews. `App.main()` bootstraps `NSApplication.shared`, creates `NSWindow`s for `WindowGroup`/`Settings`, populates `NSApp.mainMenu` from `Commands`, and runs `[NSApp run]`.

### 2.4 Source Compatibility vs. Unmodified Binary ABI Compatibility (Brutal Honesty)

Direct inspection of the host `MacOSX.sdk` `.tbd` files and real unmodified macOS SwiftUI apps (`nm -u -m` on `/System/Applications/Calculator.app` and `Tips.app`) exposes the exact engineering reality:

| Framework / Dylib | Host `MacOSX.sdk` `.tbd` Size | Exported Symbol Tokens (`$s` / `_`) | Imported by `Calculator.app` | Imported by `Tips.app` | Unmodified Binary ABI Reality |
|---|---:|---:|---:|---:|---|
| **`libswiftObservation.dylib`** | (in stdlib) | ~120 | **16** (8 unique) | **0** | **100% Achievable Now** (build directly from `build/swift-src/swift/stdlib/public/Observation`). |
| **`Combine.framework`** | 183 KB (1,596 lines) | **~2,129** | **4** (2 unique) | **48** | **95%+ Achievable Now** (`OpenCombine` compiled with `-module-name Combine -enable-library-evolution`). |
| **`AttributeGraph.framework`** | 51 KB (490 lines) | **~575** | **0** (private; used by `SwiftUICore`) | **0** | **Not Directly Imported by Apps**; internal to `SwiftUICore` (`OpenAttributeGraph` covers it cleanly). |
| **`SwiftUI.framework`** | 1.72 MB (14,761 lines) | **~19,459** | **1,882** | **1,508** | **Hard for Arbitrary Binaries:** Re-exports `SwiftUICore`; uses `$ld$previous$` relocation directives. |
| **`SwiftUICore.framework`** | 9.09 MB (62,640 lines) | **~44,907** | **0** (re-exported via `SwiftUI`) | **0** | **Combined `SwiftUI`+`SwiftUICore` = ~64,366 symbols.** |

**Key Takeaway:**
- **470 `SwiftUI` symbols** are shared in the intersection of `Calculator.app` and `Tips.app` (union: 1,225 unique symbols). Every single one of those symbols is a Swift resilient mangled name (`_$s7SwiftUI4ViewMp`, `_$s7SwiftUI6VStackVMn`, `_$s7SwiftUI5StateV12wrappedValueACyxGx_tcfC`, protocol witness descriptors, associated type descriptors `PTl`, nominal type descriptors `Mn`, and type metadata accessors `Ma`).
- In Swift's resilient ABI, even a minor difference in generic constraints, default-argument thunk signatures, `@frozen` layout, or module ownership (`SwiftUI` vs `SwiftUICore` without matching `$ld$previous$` aliases) causes `dyld` symbol-not-found crashes at launch.
- **Honest Verdict:**
  - **Source-level compatibility** (`import SwiftUI`, `import Combine`, `import Observation` compiled against `EdenOS.sdk`) is **practical, clean, and achievable immediately**.
  - **Unmodified macOS binary ABI compatibility** is **immediately achievable for `Observation` and `Combine`**, and **incrementally achievable for a curated Tier-1 subset of `SwiftUI` apps** (e.g., stock-SDK probes and simple third-party SwiftUI utilities) once `OpenSwiftUI` is compiled with `-module-name SwiftUI -enable-library-evolution` and verified against a symbol-parity audit script—but arbitrary complex macOS 15+/26 apps (like `Calculator.app` with 1,882 `SwiftUI` imports + `_AppIntents_SwiftUI`) will require staged symbol expansion over time.

---

## Section 3 — Upstream-First Open-Source Evaluation (Permissive Licenses ONLY)

Every candidate below was audited for repository health, SPDX license, Swift 6.2 compatibility, and dual-arch (`arm64` + `amd64`) portability:

### 3.1 `OpenSwiftUIProject/OpenSwiftUI` — **RECOMMENDED (Primary Upstream)**
- **Repo:** `https://github.com/OpenSwiftUIProject/OpenSwiftUI` (2.6k stars, actively maintained by `@Kyle-Ye` and `@Mx-Iris`).
- **License:** **MIT** (clean, permissive).
- **Architecture:** Mirrors Apple's exact split: `OpenSwiftUI` (AppKit/UIKit hosting including `NSHostingView`), `OpenSwiftUICore` (layout, `ViewGraph`, `DisplayList`, `Text`, `Color`, `Image`, `Path`, animations, gestures), and `OpenSwiftUI_SPI`. Supports `-enable-library-evolution` (`Scripts/build_swiftinterface.sh`) and has CI for macOS and Ubuntu Linux (`arm64` + `x86_64`).
- **Critical Gotcha (Swift 6.2 vs. 6.3):** Upstream `main` recently bumped its suggested toolchain to **Swift 6.3.3 / Xcode 26.6** (`Package.swift` declares `swift-tools-version: 6.3`, which Swift 6.2 rejects). **Mitigation:** EdenOS builds frameworks via deterministic `swiftc` shell/Makefile invocations (like `tools/build-swift-overlays.sh`), not SwiftPM—so WP3 should pin the latest Swift 6.2-compatible tag/commit of `OpenSwiftUI` (or compile its `.swift` sources directly with `swiftc -swift-version 6` and patch any 6.3-only syntax) until EdenOS upgrades its toolchain to Swift 6.3.
- **Honest Gaps:** AppKit `Commands`, `Settings`, `MenuBarExtra`, `NavigationSplitView`, and `NSVisualEffectView` material integration are partial or rely on Apple private APIs on stock macOS; EdenOS will write a clean, thin `AppKit`/`Onyx2D`/`CoreText`/`SkyLight` bridge layer instead of calling private macOS APIs.

### 3.2 `OpenSwiftUIProject/OpenAttributeGraph` — **RECOMMENDED (Primary Engine)**
- **Repo:** `https://github.com/OpenSwiftUIProject/OpenAttributeGraph` (actively committed weekly).
- **License:** **MIT** (clean, permissive).
- **Architecture:** C++ core (`OpenAttributeGraphCxx`, `Utilities`, `Platform`) + Swift projection (`OpenAttributeGraph`, `OpenAttributeGraphShims`). Implements `AGGraph`, `AGSubgraph`, typed attribute storage, and incremental dependency evaluation without Apple's private binary.
- **Portability & Gotchas:** Clean C++20 + Swift C++ interop (`-cxx-interoperability-mode=default`), portable to both `arm64` and `x86_64` (with `-mno-avx -mno-avx2` on `amd64`). Requires Swift runtime headers (`swift/Runtime/Metadata.h`, already available in `../build/swift-src/swift/include/`). By default on Darwin, `OpenAttributeGraphShims` tries to bind Apple's private `AttributeGraph`; on EdenOS we configure the build flag so `OpenAttributeGraphShims` **always** binds `OpenAttributeGraph` (the MIT C++ engine).

### 3.3 `OpenSwiftUIProject/OpenRenderBox`, `OpenCoreGraphics`, and `DarwinPrivateFrameworks`
- **`OpenSwiftUIProject/OpenRenderBox` (MIT, active):** Clean C++/Swift reimplementation of `RenderBox` paths/display-list primitives. **Optional / Phase 2:** EdenOS does *not* need `OpenRenderBox` for Phase 1 because `Onyx2D` + `CoreText` + `CALayer` + `SkyLight` already provide hardware-composited `2x` Retina rendering. Adopt `OpenRenderBox` only later if Metal-accelerated `Canvas`/shader effects are needed.
- **`OpenSwiftUIProject/OpenCoreGraphics` (MIT):** Unnecessary on EdenOS—EdenOS already ships native `Frameworks/CoreGraphics` (`Onyx2D`) and `libswiftCoreGraphics.dylib`.
- **`OpenSwiftUIProject/DarwinPrivateFrameworks` — HARD REJECT (LICENSE/IP VIOLATION):** Although the GitHub repo carries an MIT `LICENSE` file, its payload consists of extracted Apple proprietary private frameworks (`AttributeGraph`, `RenderBox`, `CoreUI`, `CoreMaterial`, `SFSymbols`) as `.xcframework`/interface artifacts. An MIT label cannot grant rights to Apple's proprietary binaries/headers. **NEVER vendor, link, or reference `DarwinPrivateFrameworks` anywhere in EdenOS.**

### 3.4 `OpenCombine/OpenCombine` & Apple's `swiftlang/swift` `Observation` — **RECOMMENDED**
- **`OpenCombine/OpenCombine`** (`https://github.com/OpenCombine/OpenCombine`, 2.8k stars):
  - **License:** **MIT**.
  - **Scope:** Zero-dependency core (`OpenCombine`), `OpenCombineDispatch`, `OpenCombineFoundation`, and `COpenCombineHelpers` (C atomic/lock shims). Implements `Publisher`, `Subscriber`, `Subscription`, `Subject`, `CurrentValueSubject`, `PassthroughSubject`, `ObservableObject`, `@Published`, `AnyCancellable`, `AnyPublisher`, and the standard operator suite.
  - **Swift 6.2 Notes:** Upstream is mature/low-churn (`0.14.x`); minor Swift 6 strict-concurrency annotations (`@unchecked Sendable` on internal lock/subscription classes) are trivial to patch in EdenOS's overlay build.
  - **HARD REJECT:** Do **not** use `rule-forks/OpenCombine-OpenCombine`, whose additions are licensed under **AGPL-3.0**.
- **Apple's `swiftlang/swift` `Observation`** (`../build/swift-src/swift/stdlib/public/Observation/`):
  - **License:** **Apache-2.0 WITH LLVM-exception**.
  - **Scope:** Canonical upstream source of `libswiftObservation.dylib` (`Observable`, `ObservationRegistrar`, `withObservationTracking`, `Observations`). Zero third-party vendoring needed—it is already in `../build/swift-src/swift/`. (`OpenSwiftUIProject/OpenObservation` is MIT and only needed if macro compiler-plugin fallback is ever desired outside host `swiftc`).

### 3.5 Alternative Frameworks Evaluated & Rejected

| Candidate | SPDX License | Status | Verdict & Technical Rationale |
|---|---|---|---|
| **`TokamakUI/Tokamak`** | Apache-2.0 | **Archived** (Jan 28, 2026) | **REJECT.** Dead upstream; built around WebAssembly/DOM/CSS with no AppKit backend and no `AttributeGraph`. |
| **`moreSwift/swift-cross-ui`** | MIT | Active (2.1k stars) | **REJECT as `SwiftUI.framework`.** "SwiftUI-inspired" DSL with divergent APIs (`import SwiftCrossUI`, different view/modifier signatures), no `AttributeGraph` DAG, and zero path to macOS binary ABI compatibility. Only useful as a minor reference for AppKit control wrapping. |
| **`skiptools/skip` / `skip-ui`** | MPL-2.0 / OSS | Active | **REJECT.** Targets Android Jetpack Compose via Kotlin transpilation/JNI bridging; architecturally irrelevant to Darwin/AppKit. |
| **Custom AppKit Declarative Wrapper** | MPL-2.0 (in-house) | N/A | **REJECT.** Violates EdenOS's Upstream-First rule, lacks incremental DAG evaluation, and creates unsustainable maintenance debt. |

---

## Section 4 — Concrete Architectural Specification & Dual-Arch Integration Blueprint

### 4.1 Framework & Module Topology (Avoiding `Open*` Naming Collisions)

To support both `import SwiftUI` / `import Combine` / `import Observation` in source-compiled apps **and** binary-ABI linkage for unmodified macOS binaries, EdenOS compiles the MIT upstream sources **directly under Apple's canonical module names and install paths** (never exposing `OpenSwiftUI` or `OpenCombine` as the public module name in sysroot):

| Install Path in `sysroot-{arm64,amd64}` | Upstream Source | `-module-name` | Re-exports / Dependencies |
|---|---|---|---|
| `/usr/lib/swift/libswiftObservation.dylib` | `../build/swift-src/swift/stdlib/public/Observation` | `Observation` | `libswiftCore`, `libswift_Concurrency` |
| `/System/Library/Frameworks/Combine.framework/Versions/A/Combine` | `OpenCombine/OpenCombine` (+ Dispatch/Foundation shims) | `Combine` | `libswiftCore`, `libswiftDispatch`, `libswiftFoundation`, `libswift_Concurrency` |
| `/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph` | `OpenSwiftUIProject/OpenAttributeGraph` (`OpenAttributeGraphCxx` + Swift) | `AttributeGraph` | `libswiftCore`, `libc++`, `CoreFoundation` |
| `/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore` | `OpenSwiftUIProject/OpenSwiftUI` (`OpenSwiftUICore` target) | `SwiftUICore` | `AttributeGraph`, `Combine`, `libswiftObservation`, `CoreGraphics`, `CoreText`, `QuartzCore` |
| `/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI` | `OpenSwiftUIProject/OpenSwiftUI` (`OpenSwiftUI` target + EdenOS AppKit bridge) | `SwiftUI` | `-Wl,-reexport_framework,SwiftUICore`, `AppKit`, `SkyLight`, `CoreUI`, `QuartzCore`, `Combine`, `libswiftObservation` |

- **Collision Avoidance:** Upstream source files that say `import OpenAttributeGraph` or `import OpenCombine` are mapped cleanly via thin internal shim modules (or `#if EDEN_CANONICAL_NAMES` / module-alias flag `-module-alias OpenCombine=Combine -module-alias OpenAttributeGraph=AttributeGraph -module-alias OpenSwiftUICore=SwiftUICore -module-alias OpenSwiftUI=SwiftUI` supported natively by Swift 5.7+/6.2 `swiftc`!). **Using Swift 6.2's built-in `-module-alias` flag eliminates invasive source forks** while emitting canonical `_$s7Combine*`, `_$s14AttributeGraph*`, and `_$s7SwiftUI*` mangled symbols!
- **SDK Interface Staging:** Emit `.swiftinterface` + `.swiftmodule` + `.tbd` into `../build/sdk-edenos-{arm64,amd64}/` so `swiftc -sdk $EDEN_SDK` compiles SwiftUI apps strictly against EdenOS's implemented API surface.

### 4.2 Build & Toolchain Integration (`arm64` + `amd64`)

Extending the proven pattern in `tools/build-swift-overlays.sh`:

1. **Target & TCG Flags:**
   - `arm64`: `-target arm64-apple-macos15.0`
   - `amd64`: `-target x86_64-apple-macos15.0 -Xcc -mno-avx -Xcc -mno-avx2` (and `-mno-avx -mno-avx2` for `clang++` on `OpenAttributeGraphCxx`).
2. **Resilient ABI & Interface Flags:**
   ```sh
   xcrun swiftc -O -parse-as-library -enable-library-evolution \
     -emit-module -emit-module-interface-path "$mod_iface" \
     -module-name SwiftUI \
     -module-alias OpenSwiftUI=SwiftUI \
     -module-alias OpenSwiftUICore=SwiftUICore \
     -module-alias OpenAttributeGraph=AttributeGraph \
     -module-alias OpenCombine=Combine \
     -cxx-interoperability-mode=default \
     -target "$target" -sdk "$SDK" $swift_extra ...
   ```
3. **C++ Interop (`OpenAttributeGraphCxx`):** Compile C++20 sources with `clang++ -std=c++20 -arch $slice_arch -mmacosx-version-min=15.0` pointing `-I $SWIFT_SRC/swift/include` for Swift ABI metadata headers (`Metadata.h`), archive into `libOpenAttributeGraphCxx.a`, and link into `AttributeGraph.framework` alongside the Swift `AttributeGraph` overlay.
4. **Linkage Gate:** Run `rewrite_swift_deps()` and `verify_dylib()` (`tools/build-swift-overlays.sh:76-117`) on every produced framework binary to guarantee zero `/opt/homebrew`, `@rpath`, or host-SDK path leaks and exact single-arch `lipo -archs` isolation.

### 4.3 `AppKit` + `SkyLight` Visual Fidelity Integration (Zero Flat Fallbacks)

Every SwiftUI visual primitive must route through EdenOS's shared Phase 7.0 AppKit + SkyLight design system:

| SwiftUI Primitive | EdenOS Backing Mechanism | Visual Fidelity Guarantee |
|---|---|---|
| **`.ultraThinMaterial`, `.thinMaterial`, `.regularMaterial`, `.thickMaterial`, `.bar`** | Host an `NSVisualEffectView` (`Frameworks/AppKit/NSVisualEffectView.m:185-217`) with matching `NSVisualEffectMaterial` (`HUDWindow`, `Sidebar`, `Popover`, `WindowBackground`, `HeaderView`). | Real `SkyLight` compositor Gaussian backdrop blur and vibrancy—never flat alpha-tinted rectangles. |
| **Semantic `Color` (`.primary`, `.secondary`, `.accentColor`, `Color(nsColor:)`) & `.preferredColorScheme`** | Resolve dynamically against `NSView.effectiveAppearance` (`NSAppearanceNameAqua` vs `NSAppearanceNameDarkAqua`, `Frameworks/AppKit/NSAppearance.h:13-14`). Trigger `AttributeGraph` environment invalidation in `viewDidChangeEffectiveAppearance`. | Instant, live Light/Dark switching across all SwiftUI views and hosted controls. |
| **`Image(systemName:)`** | Route directly to `NSImage.imageWithSystemSymbolName:accessibilityDescription:` (`Frameworks/AppKit/NSImage.m:446-477`), which resolves via CoreUI (`CUICopySystemSymbolImage` / `CUICopyTintedSystemSymbolImage` at `2.0x`). | Crisp vector SF-compatible system symbols tinted to foreground style at `2x` Retina. |
| **`Text` & Typography (`.title`, `.headline`, `.body`, `.caption`)** | Layout and rasterize via `CoreText` (`CTFramesetter` / `CTLine`) + `Onyx2D` into `CALayer` with `contentsScale = window.backingScaleFactor` (`NSWindow.m:465`). | Subpixel-clean `2x` Retina font rendering matching native AppKit controls. |
| **Animations & `withAnimation`** | Drive `AGGraphUpdate` via new `CADisplayLink` (backed by `Frameworks/CoreVideo/CVDisplayLink.m:2,64-152` 60 Hz timer) synchronized with `CATransaction` (`Frameworks/QuartzCore/CATransaction.m:107-120`). | Smooth 60 Hz interpolated springs/eases without busy-looping or main-thread stalls. |
| **Native Controls (`Button`, `Toggle`, `TextField`, `Slider`, `List`, `NavigationSplitView`)** | Bridge via `NSViewRepresentable` to real AppKit controls (`NSButton`, `NSSwitch`, `NSTextField`, `NSSlider`, `NSTableView`, `NSSplitViewController`) for macOS-idiomatic chrome, focus rings, and keyboard navigation. | Indistinguishable from native AppKit apps; inherits all Phase 7.0 control polish automatically. |

### 4.4 Phased Binary-Compatibility Strategy & Top Imported Symbols

- **Phase A (Immediate Binary ABI):** `libswiftObservation.dylib` + `Combine.framework` run unmodified macOS binaries out of the box.
- **Phase B (Source-Level SwiftUI Apps):** Compile real SwiftUI apps (`NSHostingView`, `WindowGroup`, `NavigationSplitView`, `List`, `@State`, `@Binding`, `@Observable`, `@Published`, `.material`, `Image(systemName:)`) against `EdenOS.sdk` and run them natively on `arm64` + `amd64`.
- **Phase C (Curated Tier-1 Binary ABI Parity):** Export exact mangled symbols matching the 470 shared core symbols observed in `Calculator.app ∩ Tips.app`, verified by an automated `nm -u` symbol-coverage audit script. Top 20 representative symbols from our host audit:
  1. `_$s11Observation10ObservableMp` (`protocol descriptor for Observation.Observable`)
  2. `_$s11Observation0A9RegistrarV6access_7keyPathyx_s03KeyE0Cyxq_GtAA10ObservableRzr0_lF`
  3. `_$s11Observation0A9RegistrarV12withMutation2of7keyPath_q0_x_s03KeyG0Cyxq_Gq0_yKXEtKAA10ObservableRzr1_lF`
  4. `_$s7Combine14AnyCancellableCMn` (`nominal type descriptor for Combine.AnyCancellable`)
  5. `_$s7Combine18PassthroughSubjectCMn` (`nominal type descriptor for Combine.PassthroughSubject`)
  6. `_$s7Combine11CancellableP6cancelyyFTj` (`dispatch thunk of Combine.Cancellable.cancel()`)
  7. `_$s25ObjectWillChangePublisher7Combine010ObservableA0PTl`
  8. `_$s7SwiftUI4ViewMp` (`protocol descriptor for SwiftUI.View`)
  9. `_$s4Body7SwiftUI4ViewPTl` (`associated type descriptor for SwiftUI.View.Body`)
  10. `_$s7SwiftUI3AppMp` (`protocol descriptor for SwiftUI.App`)
  11. `_$s4Body7SwiftUI3AppPTl` (`associated type descriptor for SwiftUI.App.Body`)
  12. `_$s7SwiftUI5SceneMp` (`protocol descriptor for SwiftUI.Scene`)
  13. `_$s7SwiftUI6VStackVMn` / `_$s7SwiftUI6HStackVMn`
  14. `_$s7SwiftUI5StateV12wrappedValueACyxGx_tcfC`
  15. `_$s7SwiftUI11EnvironmentV7ContentOMn`
  16. `_$s7SwiftUI12ViewModifierMp`
  17. `_$s7SwiftUI19NSViewRepresentableMp`
  18. `_$s7SwiftUI5ColorV02nsC0ACSo7NSColorC_tcfC`
  19. `_$s7SwiftUI5ImageV10systemNameACSS_tcfC`
  20. `_$s7SwiftUI6ButtonV4role6action5labelACyxGAA0C4RoleVSg_yycxyXEtcfC`

---

## Section 5 — Proposed Disjoint Build-Slot Work Packages & Objective Dual-Arch Verification Gates

The rollout decomposes into **4 strictly disjoint work packages** (`WP1` and `WP2` execute in parallel; `WP3` depends on `WP1+WP2`; `WP4` depends on `WP3`):

```
WP1 (Observation + Combine) ──┐
                              ├──▶ WP3 (SwiftUICore + SwiftUI + AppKit/SkyLight Bridge) ──▶ WP4 (SDK + Visual & Binary-ABI Gates)
WP2 (AttributeGraph + AppKit/CA Hosting) ──┘
```

### WP1 — `libswiftObservation.dylib` & `Combine.framework` (Full Unmodified Binary ABI)
- **Disjoint Owned Paths:**
  - `Libraries/SwiftOverlays/Observation/` (build glue for `../build/swift-src/swift/stdlib/public/Observation`)
  - `Frameworks/Combine/` (vendored `OpenCombine/OpenCombine` MIT + `_PROVENANCE`)
  - `tools/build-combine-observation.sh`
  - `tools/tests/HB-P7-combine-observation-gate.sh` + `HB-P7-combine-observation-probe.swift`
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG):**
  - Compile `HB-P7-combine-observation-probe.swift` **unmodified against stock `MacOSX.sdk`** (no EdenOS SDK flags) exercising `@Observable`, `withObservationTracking`, `ObservableObject`, `@Published`, `PassthroughSubject`, `CurrentValueSubject`, `map`/`debounce`/`receive(on: DispatchQueue.main)`, and `AnyCancellable`.
  - Pass criteria: Host golden `FAILS=0`; cold QEMU `arm64` + `amd64` boot `FAILS=0`, `0` panics, `0` crash corpses, `verify_dylib` clean, `nm -gU` confirms all 8 `Observation` symbols + all 24 `Combine` symbols from `Calculator.app ∪ Tips.app`.

### WP2 — `AttributeGraph.framework` + AppKit/QuartzCore Hosting Primitives
- **Disjoint Owned Paths:**
  - `Frameworks/AttributeGraph/` (vendored `OpenSwiftUIProject/OpenAttributeGraph` MIT + `_PROVENANCE`)
  - `Frameworks/QuartzCore/CADisplayLink.{h,m}` (backed by `CVDisplayLink`)
  - `Frameworks/AppKit/NSView+LayoutHosting.{h,m}` (`layout`, `needsLayout`, `setNeedsLayout:`, `layoutSubtreeIfNeeded`, `fittingSize`, `intrinsicContentSize`, `viewDidChangeEffectiveAppearance`)
  - `Frameworks/AppKit/NSViewController+Hosting.{h,m}` (`preferredContentSize`, `viewWillLayout`, `viewDidLayout`, child VC containment)
  - `tools/build-attributegraph.sh`
  - `tools/tests/HB-P7-attributegraph-gate.sh` + `HB-P7-attributegraph-probe.swift`
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG):**
  - Build DAG with 100 attributes and 2 branches (`Subgraph` A/B); mutate 1 leaf attribute and assert **only** its 3 downstream dependents recompute (evaluation count delta == 3, proving zero full-tree thrash); invalidate `Subgraph` B and assert deterministic teardown with zero leaks; verify `CADisplayLink` fires $\ge 30$ ticks/sec on both `arm64` HVF and `amd64` TCG.

### WP3 — `SwiftUICore.framework` + `SwiftUI.framework` (EdenOS AppKit/SkyLight Bridge)
- **Disjoint Owned Paths:**
  - `Frameworks/SwiftUICore/` (vendored `OpenSwiftUIProject/OpenSwiftUI` `OpenSwiftUICore` MIT + `_PROVENANCE`)
  - `Frameworks/SwiftUI/` (`OpenSwiftUI` MIT + EdenOS `NSHostingView`, `NSHostingController`, `WindowGroup`, `NSVisualEffectView` material bridge, `NSAppearance` semantic color bridge, `CoreUI` `Image(systemName:)` bridge, `Onyx2D`/`CoreText` `DisplayList` renderer)
  - `tools/build-swiftui.sh`
- **Dependencies:** `WP1` + `WP2`.
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG):**
  - Build and launch a multi-view SwiftUI app (`WindowGroup` + `NavigationSplitView` + `List` + `@State` + `@Observable` + `@Published` + `.regularMaterial` + `Image(systemName:)` + `Button`/`Toggle`/`TextField`) on both `arm64` and `amd64`, verifying state mutation updates only affected views via `AttributeGraph` and live Light/Dark switching updates semantic colors and backdrop materials.

### WP4 — `EdenOS.sdk` Packaging, `2x` Retina Visual Parity Gate & Binary-ABI Symbol Audit
- **Disjoint Owned Paths:**
  - `tools/build-eden-swift-sdk.sh` (packages `.swiftinterface`, `.swiftmodule`, `.tbd` into `../build/sdk-edenos-{arm64,amd64}/`)
  - `tools/tests/HB-P7-swiftui-visual-gate.sh` + `HB-P7-swiftui-demo-app.swift`
  - `tools/tests/HB-P7-swiftui-abi-audit.py` (audits EdenOS `SwiftUI.framework` exports against stock `MacOSX.sdk` / `Calculator.app ∩ Tips.app` Tier-1 symbol list)
- **Dependencies:** `WP3`.
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG):**
  - Boot cold QEMU (`arm64` HVF + `amd64` TCG), capture **`2x` Retina Light and Dark QMP PNG screenshots** of `HB-P7-swiftui-demo-app`, visually inspect against `/Users/ariya/eden-os/desktop-mockup.jpeg` and macOS SwiftUI controls (verifying translucent `SkyLight` sidebar blur, crisp `2x` CoreText typography, sharp CoreUI system symbols, zero clipping/overlap, and >= 2 critique-and-fix passes).
  - Run `HB-P7-swiftui-abi-audit.py`: assert 100% symbol coverage for `Observation` (8/8) and `Combine` (24/24) and report exact coverage percentage of the 470 Tier-1 `SwiftUI` symbols.

---

## Section 6 — Executive Decision Matrix

| Architecture Option | Source Compat (`import SwiftUI`) | Unmodified Binary ABI Reality | Rendering Fidelity (EdenOS Design System) | Dual-Arch (`arm64`+`amd64`) | Maintenance Cost | SPDX License | Verdict |
|---|---|---|---|---|---|---|---|
| **Recommended:** `OpenSwiftUI` + `OpenAttributeGraph` + `OpenCombine` + Apple OSS `Observation` on EdenOS `AppKit`/`SkyLight` | **High** (canonical module names via `-module-alias`) | **Full** for `Observation` + `Combine`; **Staged Tier-1** for `SwiftUI` | **Native macOS-grade** (`NSVisualEffectView` blur, `NSAppearance`, CoreUI symbols, `2x` `Onyx2D`/`CoreText`) | **Full** (C++20 + Swift 6.2, `-mno-avx` on amd64) | **Medium** (upstream tracks Apple SwiftUI; thin EdenOS bridge) | **MIT** + **Apache-2.0 WITH LLVM-exception** + **MPL-2.0** glue | **PROMOTE (WP1–WP4)** |
| **`moreSwift/swift-cross-ui`** (`AppKitBackend`) | **Low** (divergent DSL, not `import SwiftUI`) | **None (0%)** | Moderate (AppKit widgets only, no `DisplayList`/materials) | Full | Medium-High (divergent ecosystem) | MIT | **REJECT** |
| **`TokamakUI/Tokamak`** | Low-Medium | **None (0%)** | Poor (WebAssembly/DOM-only) | N/A (Wasm) | Unmaintained (**archived Jan 2026**) | Apache-2.0 | **REJECT** |
| **`skiptools/skip-ui`** | Android-only | **None (0%)** | N/A (Jetpack Compose / Kotlin) | N/A | N/A | MPL-2.0 | **REJECT** |
| **Custom In-House AppKit Wrapper** | Low | **None (0%)** | Moderate (no DAG invalidation) | Full | **Very High** (violates Upstream-First) | MPL-2.0 | **REJECT** |
| **`OpenSwiftUIProject/DarwinPrivateFrameworks`** | N/A | Proprietary Apple artifacts | N/A | N/A | Legal/IP blocker | **CONTAMINATED** (Apple proprietary binaries under MIT label) | **HARD REJECT** |
