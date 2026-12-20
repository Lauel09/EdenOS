<!-- SPDX-License-Identifier: MPL-2.0 -->
# Real `WebKit.framework` (`WKWebView`) & `JavaScriptCore.framework` Browser Engine Architecture for EdenOS (`arm64` + `amd64`)

**Track:** Research Track #5 (Slot #6 — Read-Only Codebase Audit & Engineering Architecture Memo)  
**Target Architectures:** Dual-arch `arm64` (`arm64-apple-macos`) and `amd64` (`x86_64-apple-macos`)  
**License Policy:** Permissive (`MIT`, `BSD-2/3-Clause`, `Apache-2.0`, `MPL-2.0`, `Zlib`, `Unicode-3.0`) and `LGPL-2.1` **dynamically linked (`.dylib`) ONLY**. Zero `GPL` / `AGPL` or proprietary Apple binaries.

---

## Executive Summary

EdenOS currently ships a 5,693-line placeholder `Frameworks/WebKit/` backed by static `litehtml` (`BSD-3-Clause`) + `gumbo-parser` (`Apache-2.0`) and a 4,522-line `Frameworks/JavaScriptCore/` wrapper over static `quickjs-ng` (`MIT`). While that stack unblocked Layer 4 bring-up, our `file:line` audit confirms it cannot run real macOS `WKWebView` workloads (Tauri/Wry apps, OAuth login sheets, documentation viewers, modern web apps, or a desktop browser): rendering is synchronous CPU-only `CGContext` drawing with zero scrolling or input handlers, JavaScript lacks JIT/WebAssembly and runs against a 190-line hand-rolled DOM shim missing `fetch`/`XHR`/WebSockets/timers/storage/Canvas/WebGL/media, and `WKHTTPCookieStore`, `WKWebsiteDataStore`, and `WKContentRuleListStore` are in-memory stubs.

**Recommended Architecture (Upstream-First, Two-Stage WebKit Cutover):**
1. **Replace `quickjs-ng` with Upstream Standalone `JavaScriptCore` (`WebKit/Source/JavaScriptCore`, `-DPORT=JSCOnly`, `BSD-2-Clause` + `LGPL-2.1` dynamic `.dylib`)** in `P8-WEB-1`. This reuses EdenOS's existing `Libraries/ICU/` (ICU 78.3) with zero duplicate vendoring, delivers full 4-tier execution (**LLInt + Baseline + DFG + FTL/B3 JIT + BBQ/OMG WebAssembly**) under EdenOS's FREEDOM `MAP_JIT` policy on both `arm64` and `amd64`, and gives 100% binary-exact Apple C API parity while keeping our thin MPL-2.0 ObjC bridge (`JSContext`/`JSValue`/`JSExport`).
2. **Replace `litehtml` + `gumbo-parser` with Upstream `WPE WebKit` 2.54+ (`-DPORT=WPE`, `BSD-2-Clause` + `LGPL-2.1` dynamic `.dylib`)** wrapped in a thin MPL-2.0 `WPEPlatform-Eden` + `WKWPEBridge.mm` layer behind `WebKit.framework` (`P8-WEB-2..4`).
   - **Why WPE WebKit 2.54+ wins cleanly over every alternative:**
     - **Apple Darwin/Cocoa WebKit port — REJECTED:** Hard-coupled to hundreds of undocumented private Apple SPIs (`WebCore/PAL/pal/spi/cocoa/{CoreGraphicsSPI,QuartzCoreSPI,CoreTextSPI,AppKitSPI,CFNetworkSPI,CoreMediaSPI}.h`, `RunningBoardServices`, `WebKitSystemInterface`) and Xcode-only build pipelines. Maintaining reverse-engineered private-SPI shims is a permanent rebase treadmill.
     - **WPE WebKit 2.54+ — RECOMMENDED:** In 2025–2026 (2.48→2.54), WPE WebKit **removed Cairo** and consolidated 100% on **Skia** (threaded CPU + GPU worker rendering), **HarfBuzz + FreeType + ICU 70.1+** (exact alignment with `P8-FONT-*`), **ANGLE** (Vulkan 1.3 / GLES — plugs directly into `P8-GPU-*` Mesa Venus/Lavapipe), **libxml2 + SQLite + zlib** (all already in EdenOS!), and **WPEPlatform** (headless compositor C API designed for custom surface/buffer export to `IOSurface` → `CALayer` → `SkyLightServer`). It shares the exact same `WebCore` and `JavaScriptCore` engine as Safari, yielding full HTML5/CSS3/JS/Canvas/WebGL/DevTools parity with zero proprietary SPIs.
     - **Chromium / `CEF` (`BSD-3-Clause`) — REJECTED as system `WebKit.framework`:** ~40 GB checkout, 120–150 GB build footprint, 383 MB installed binary size, 400–800 MB+ baseline RAM in 2–4 GB QEMU guests, massive duplicate vendoring (ICU, BoringSSL, Skia, FFmpeg, HarfBuzz, FreeType, SQLite), and uses V8 rather than `JavaScriptCore`.
     - **Ladybird (`LibWeb` + `LibJS`, `BSD-2-Clause`) — DEFERRED / WATCH:** Reached public alpha in Nov 2026 with strong WPT numbers (2.18M subtests), but migrated `LibJS`, `LibWasm`, CSS style, Canvas2D, WebGL, and IndexedDB to **Rust** in late 2026, remains alpha software ("no security promises yet", no x86_64 macOS upstream support), lacks a stable C/ObjC embedding API, and does not provide `JavaScriptCore.framework`.
     - **Servo (`MPL-2.0`) — REJECTED:** Real-world web compatibility (forms, editing, selection, media, DevTools) lags far behind WebKit/Blink, requires both Rust and SpiderMonkey cross-builds, and does not provide `JavaScriptCore.framework`.

---

## 1. Current EdenOS `WebKit.framework` & `JavaScriptCore.framework` Audit

### 1.1 `Frameworks/WebKit/` Audit (5,693 Lines Across 40 Files)

| File | Lines | Exact Audited Implementation & Limitations (`file:line`) |
| --- | ---: | --- |
| `Frameworks/WebKit/Makefile` | 101 | Links out-of-tree static `${LITEHTML_PREFIX}/lib/liblitehtml.a` (`BSD-3-Clause`) + `libgumbo.a` (`Apache-2.0`) (`Makefile:53-77`) against `JavaScriptCore`, `AppKit`, `CoreGraphics`, `CoreText`, `ImageIO`, `CFNetwork`, `Foundation`, `CoreFoundation` (`Makefile:78-86`). `amd64` adds `-mno-avx -mno-avx2` (`Makefile:48`). |
| `Frameworks/WebKit/WKWebView.m` | 628 | **Synchronous single-process pipeline:** `_commitAndFinishHTML:` (`WKWebView.m:142-199`) parses HTML once into `WKLiteHTMLDocument`, builds a fresh `WKJSPageContext`, executes `<script>` tags inline once, lays out with `litehtml`, and marks `readyState = @"complete"`. **CPU-only rendering:** `drawRect:` (`WKWebView.m:486-499`) draws synchronously into `[[NSGraphicsContext currentContext] graphicsPort]` (`CGContextRef`) with flipped CTM; zero `IOSurface`, zero `CALayer`, zero GPU. **Zero interactivity:** no `mouseDown:`, `mouseMoved:`, `keyDown:`, `scrollWheel:`, `cursorUpdate:`, selection, or editing overrides anywhere in the file. **Ignored parameters:** `loadFileURL:allowingReadAccessToURL:` ignores `readAccessURL` (`WKWebView.m:350-355`), `loadData:MIMEType:characterEncodingName:baseURL:` ignores `MIMEType` and `characterEncodingName` (`WKWebView.m:372-384`), and `evaluateJavaScript:inFrame:inContentWorld:completionHandler:` ignores `frame` and `contentWorld` (`WKWebView.m:461-466`). |
| `Frameworks/WebKit/WKLiteHTMLContainer.mm` | 840 | **Blocking main-thread subresource fetches:** `fetchResourceSync:` (`WKLiteHTMLContainer.mm:604-662`) blocks the main thread up to 3 s via `dispatch_semaphore_wait` for HTTP/HTTPS (`WKLiteHTMLContainer.mm:650-659`) and spins `NSRunLoop` up to 2 s for `WKURLSchemeHandler` (`WKLiteHTMLContainer.mm:631-647`). **No-op interaction & clipping callbacks:** `link()`, `on_anchor_click()`, `on_mouse_event()`, `set_cursor()`, `set_clip()`, and `del_clip()` are empty stubs (`WKLiteHTMLContainer.mm:758-803`). **Rendering shortcuts:** `draw_conic_gradient()` falls back to solid fill (`WKLiteHTMLContainer.mm:504-510`); `get_media_features()` hardcodes `96` DPI (`1x`, no Retina `devicePixelRatio` awareness) and `en-US` (`WKLiteHTMLContainer.mm:825-839`). |
| `Frameworks/WebKit/WKLiteHTMLDocument.mm` | 814 | **Minimal layout & CSSOM:** `WKLHDisplayString()` (`WKLiteHTMLDocument.mm:108-127`) has no CSS Grid (`grid`/`inline-grid`); `computedStyleProperty:` (`WKLiteHTMLDocument.mm:708-762`) only supports 9 hardcoded properties (`color`, `background-color`, `display`, `font-size`, `flex-direction`, `width`, `height`, `visibility`, `text-align`) and falls back to raw inline styles. `removeAttributeNamed:` (`WKLiteHTMLDocument.mm:650-657`) fakes removal via a side-table `_removedAttrs` and sets `""`. `renderInContext:` (`WKLiteHTMLDocument.mm:777-812`) always paints an opaque white background and calls `_doc->draw(..., 0, 0, &clip)` with fixed `(0, 0)` scroll offset. |
| `Frameworks/WebKit/WKJSBridge.m` | 479 | **Hand-rolled 190-line JS DOM shim (`kWKDOMBootstrapJS`, `WKJSBridge.m:62-254`):** Bridges JS to `WKLiteHTMLDocument` via a single `__edenDOM` host callback (`WKJSBridge.m:274-397`). `console.{log,warn,error,info}` are literal no-ops (`WKJSBridge.m:251`), `Event.prototype.stopPropagation` is a no-op (`WKJSBridge.m:95`), and `dispatchEvent` performs neither capture nor bubbling (`WKJSBridge.m:136-148`). **Completely absent Web Platform APIs:** `fetch`, `XMLHttpRequest`, `WebSocket`, `setTimeout`/`setInterval`/`requestAnimationFrame`, `localStorage`/`sessionStorage`/`IndexedDB`/`document.cookie`, `MutationObserver`/`ResizeObserver`/`IntersectionObserver`, `CanvasRenderingContext2D`, `WebGLRenderingContext`, `<video>`/`<audio>`/WebAudio, Shadow DOM / Custom Elements, `History` (`pushState`), `URL`/`URLSearchParams`, `FormData`, `Blob`/`FileReader`, `AbortController`, `crypto.subtle`, and `WebAssembly`. |
| `Frameworks/WebKit/WKTypes.m` | 905 | `WKHTTPCookieStore` (`WKTypes.m:470-541`) stores cookies in a disconnected in-memory `NSMutableArray`, never wired to `NSURLSession`/`CFNetwork` or JS `document.cookie`. `WKWebsiteDataStore` (`WKTypes.m:547-625`) returns `@[]` from `fetchDataRecordsOfTypes:` (`WKTypes.m:602-607`) and no-ops `removeDataOfTypes:` (`WKTypes.m:609-623`). `WKProcessPool` (`WKTypes.m:778`) is an empty class. |
| `Frameworks/WebKit/WebView.m` | 263 | Legacy WebKit1 wrapper delegating to `WKWebView` (`WebView.m:72-97`). `stringByEvaluatingJavaScriptFromString:` (`WebView.m:227-247`) spins `NSRunLoop` up to 2 s synchronously. Only forwards `webView:didFinishLoadForFrame:` (`WebView.m:251-262`); omits `WebPolicyDelegate`, `WebUIDelegate`, `WebResourceLoadDelegate`, `WebScriptObject`, `DOMDocument`, and `WebHistory`. |
| `Frameworks/WebKit/WKContentRuleListStore.m` | 178 | Parses JSON array and writes raw JSON to `/tmp/EdenWebKitContentRuleLists` (`WKContentRuleListStore.m:35-42, 82-119`), **never compiling or enforcing** any content-blocking rules against network loads or CSS hiding. |

### 1.2 `Frameworks/JavaScriptCore/` Audit (4,522 Lines Across 19 Files)

| File | Lines | Exact Audited Implementation & Limitations (`file:line`) |
| --- | ---: | --- |
| `Frameworks/JavaScriptCore/Makefile` | 59 | Links static `${QJS_LIB_DIR}/libqjs.a` (`quickjs-ng`, `MIT`) (`Makefile:29-48`) against `Foundation` and `CoreFoundation`. |
| `Frameworks/JavaScriptCore/JSCoreCBridge.c` | 2,260 | Wraps `JS_NewRuntime()` (`JSCoreCBridge.c:1026`) and `JS_Eval`/`JS_EvalThis` (`JSCoreCBridge.c:1190-1215`) in a `JSCValueBox` heap-allocated doubly-linked list (`JSCoreCBridge.c:55-64`). **Engine ceiling:** pure bytecode interpreter — **zero JIT** (no LLInt/Baseline/DFG/FTL), **zero WebAssembly**, and **no multi-tier speculative optimization** (~10–50× slower than Apple JSC on JS-heavy apps). |
| `Frameworks/JavaScriptCore/JSCoreObjC.m` | 1,547 | Implements `JSVirtualMachine` (`JSCoreObjC.m:806`), `JSContext` (`JSCoreObjC.m:858`), `JSValue` (`JSCoreObjC.m:1016`), `JSManagedValue` (`JSCoreObjC.m:1519`), and `JSExport` protocol bridging (`JSCoreObjC.m:580-790`). |
| `Frameworks/JavaScriptCore/JSCInternal.h` | 37 | Private EdenOS hooks (`_JSCMakeCallbackFunctionWithUserData`, `_JSCDefineAccessorProperty`, `_JSCDrainMicrotasks`, `_JSCObjectGetClass`) used only by `JSCoreObjC.m` and `WKJSBridge.m`. |

### 1.3 Binary ABI Symbol Gaps vs. Stock `MacOSX.sdk`

- **`WebKit.framework` missing public ABI (`Frameworks/WebKit/WKWebView.h:1-83`):** `callAsyncJavaScript:arguments:inFrame:inContentWorld:completionHandler:`, `findString:withConfiguration:completionHandler:`, `createPDFWithConfiguration:completionHandler:`, `createWebArchiveDataWithCompletionHandler:`, `isInspectable`, `mediaType`, `interactionState`, `fullscreenState`, `themeColor`, `underPageBackgroundColor`, `WKDownload` / `WKDownloadDelegate`, `WKScriptMessageHandlerWithReply`, `WKFindConfiguration` / `WKFindResult`, `WKPDFConfiguration`, `WKUIDelegate` (alert/confirm/prompt/open-panel/new-window/context-menu), `NSPrintOperation` (`printOperationWithPrintInfo:`), and `NSAccessibility`.
- **`JavaScriptCore.framework` missing public ABI:** `JSObjectMakeDeferredPromise`, `JSValueIsSymbol` / `JSValueMakeSymbol`, `JSValueIsBigInt` / `JSBigIntCreateWith*`, `JSObjectGetPropertyForKey` / `JSObjectSetPropertyForKey` (Symbol keys), `JSStringCreateWithCFString` / `JSStringCopyCFString` (`JSStringRefCF.h`), `JSGlobalContextCopyName` / `JSGlobalContextSetName`, `JSContext.isInspectable`, `JSValue` Promise/Symbol/BigInt ObjC helpers, and complete `JSExport` constructor/static-property/C-struct marshaling.

### 1.4 Existing EdenOS Tree & Sysroot Libraries (Zero Duplicate Vendoring)

Every core browser dependency below is **already present in EdenOS** and MUST be linked dynamically/reused directly — never re-vendored:

| Dependency | Exact EdenOS Path | Audited Version | License | Reuse Role in Browser Engine |
| --- | --- | --- | --- | --- |
| **ICU** | `Libraries/ICU/` (`uvernum.h`) | **78.3** | `Unicode-3.0` | Exceeds WPE WebKit's ICU 70.1 minimum; powers JSC Unicode/Intl, WebCore BiDi/line-breaking/IDNA. |
| **libxml2** | `Libraries/libxml2/VERSION` | **2.9.13** | `MIT` | XML/XHTML/SVG/XSLT parsing in WebCore. |
| **zlib** | `Libraries/zlib/zlib.h` | **1.3.2** | `Zlib` | HTTP gzip/deflate, PNG, WOFF, Compression Streams. |
| **libiconv** | `Libraries/libiconv/VERSION` | FreeBSD Citrus | `BSD-2-Clause` | Legacy character set transcoding. |
| **SQLite** | `contrib/sqlite3/sqlite3.h` | **3.46.0** | `Public Domain` | IndexedDB, localStorage, HTTP disk cache, persistent cookies, HSTS. |
| **libcurl** | `contrib/curl/` (`curlver.h`) | **8.7.1** | `curl` (MIT-like) | Already in sysroot; available for auxiliary tools/CFNetwork. |
| **OpenSSL** | `../build/third_party/openssl-3.0.18` | **3.0.18** | `Apache-2.0` | TLS 1.3 / X.509 via `glib-networking` OpenSSL backend (no GnuTLS needed). |
| **HarfBuzz + FreeType** | `P8-FONT-2..3` (`Libraries/HarfBuzz/` + `Onyx2D`) | **14.4.x** / **2.14.3** | `MIT` / `FTL` | WebCore complex script shaping, variable fonts, COLRv1 emoji, Retina glyph rasterization. |
| **Mesa Vulkan 1.3** | `../build/third_party/mesa-24.3.4` (`P8-GPU-2`) | **24.3.4** (`Venus` + `Lavapipe`) | `MIT` | Vulkan 1.3 backend for ANGLE (WebGL 1/2 + Skia Ganesh/Graphite GPU compositing). |
| **FFmpeg + Codecs** | `../build/third_party/ffmpeg-n7.1.2` (`P8-MEDIA-3`) | **n7.1.2** (shared `.dylib`) + `dav1d`/`OpenH264`/`libopus` | `LGPL-2.1` + `BSD-2/3-Clause` | Shared codec backbone for `<video>`/`<audio>`/MSE via `gst-libav` + `VideoToolbox`. |

---

## 2. First-Principles Analysis of Apple/macOS `WebKit` & `WKWebView` Architecture

### 2.1 Multi-Process Architecture (`WebKit2` IPC) & EdenOS Bring-Up Strategy

Apple's macOS `WebKit.framework` (`WebKit2`) isolates untrusted web content across four process roles:
1. **`UIProcess` (Host App):** Owns `WKWebView` (`NSView` + `CALayer` host), AppKit event dispatch, `WKNavigationDelegate` / `WKUIDelegate` / `WKScriptMessageHandler` callbacks, and composites remote layer trees into the app's window.
2. **`WebContent` (`com.apple.WebKit.WebContent`):** Runs `WebCore` (HTML/CSS/DOM/Layout) + `JavaScriptCore` (LLInt/Baseline/DFG/FTL JIT + Wasm). Paints into shared `IOSurface` tiles (`RemoteLayerTreeDrawingArea`) and sends Mach/XPC IPC updates to `UIProcess`.
3. **`Networking` (`com.apple.WebKit.Networking`):** Centralizes HTTP/2/3, TLS, `WKHTTPCookieStore`, `WKWebsiteDataStore` (IndexedDB, localStorage, disk cache), and `WKURLSchemeHandler` bridging across all tabs/webviews in a data store.
4. **`GPU` (`com.apple.WebKit.GPU`):** Isolates WebGL/Canvas2D GPU command streams and `VideoToolbox`/`CoreAudio` media decoding, returning `IOSurface` IDs over Mach IPC.

**What EdenOS Already Has vs. Incremental Bring-Up Path:**
- **Already present in EdenOS:** `Libraries/Libsystem/libxpc/` has real Mach and UNIX-socket transports (`Libraries/Libsystem/libxpc/transports/mach.c`, `unix.c`, `xpc_connection.c`, `xpc_pipe.c`), `Frameworks/IOSurface/` + `IOSurfaceRoot` provide cross-process `IOSurfaceID` sharing (`P8-GPU-1`), and `SkyLightServer` composites `IOSurface`-backed `CALayer`s.
- **Pragmatic Bring-Up Strategy (Zero Blocking on `launchd` XPC Sandbox):**
  - WPE WebKit's native `WebKit2` multi-process IPC uses **UNIX `socketpair()` + `SCM_RIGHTS` FD passing** (which works out-of-the-box on EdenOS XNU BSD sockets!) between `UIProcess` (linked inside `WebKit.framework`), `WPEWebProcess`, and `WPENetworkProcess` spawned via `posix_spawn()`.
  - Therefore, **Day-1 bring-up already gets real 3-process isolation (`UIProcess` + `WPEWebProcess` + `WPENetworkProcess`)** without waiting for macOS `xpcservice` bundle sandboxing or `RunningBoardServices`! Cross-process frame handoff uses `IOSurfaceID` (sent as a 32-bit integer over the WPEPlatform IPC channel) backed by `IOSurfaceCreate()` / `IOSurfaceLookup()`, achieving **zero-copy GPU/compositor presentation** into `WKWebView`'s `CALayer` → `SkyLightServer`.

### 2.2 Exact Cocoa/macOS ABI Surface Required by Unmodified Binaries

To run unmodified macOS `WKWebView` binaries (Tauri/Wry, Electron-free Markdown/doc viewers, OAuth web sheets, native browsers) and `JavaScriptCore` consumers:
- **Modern `WebKit.framework` (`WK*`):** `WKWebView`, `WKWebViewConfiguration`, `WKUserContentController`, `WKUserScript`, `WKScriptMessage`, `WKScriptMessageHandler`, `WKScriptMessageHandlerWithReply`, `WKContentWorld`, `WKNavigation`, `WKNavigationAction`, `WKNavigationResponse`, `WKNavigationDelegate`, `WKUIDelegate`, `WKURLSchemeHandler`, `WKURLSchemeTask`, `WKHTTPCookieStore`, `WKWebsiteDataStore`, `WKWebsiteDataRecord`, `WKPreferences`, `WKWebpagePreferences`, `WKBackForwardList`, `WKBackForwardListItem`, `WKContentRuleListStore`, `WKContentRuleList`, `WKSnapshotConfiguration`, `WKFindConfiguration`, `WKPDFConfiguration`, `WKDownload`, `WKProcessPool`, `WKErrorDomain`.
- **Legacy `WebKitLegacy` (`WebView`):** `WebView`, `WebFrame`, `WebPreferences` (thin delegation onto `WKWebView` with `WebFrameLoadDelegate` / `WebPolicyDelegate` / `WebUIDelegate` forwarding).
- **`JavaScriptCore.framework`:** Full C API (`JSContextGroupRef`, `JSGlobalContextRef`, `JSContextRef`, `JSValueRef`, `JSObjectRef`, `JSStringRef`, `JSClassRef`, `JSTypedArray`, Promises, Symbols, BigInt, `JSStringRefCF`) + ObjC API (`JSVirtualMachine`, `JSContext`, `JSValue`, `JSManagedValue`, `JSExport`).

### 2.3 Integration with EdenOS `P8-*` Subsystems & FREEDOM `MAP_JIT` Policy

- **Text & Shaping (`P8-FONT-*`):** WPE WebKit's Skia text backend uses `HarfBuzz` + `FreeType` + `ICU` directly — sharing the exact `HarfBuzz 14.4.x`, `FreeType 2.14.3`, `ICU 78.3`, and `/System/Library/Fonts/` (`Inter`, `JetBrains Mono`, `Source Serif 4`, `Noto Color Emoji COLRv1`) stack specified in `Docs/research/macos-font-rendering-architecture.md`.
- **Compositing, Canvas2D & WebGL (`P8-GPU-*`):** `WPEPlatform-Eden` exports `IOSurface`-backed `BGRA8` (`2x` Retina) textures from `WPEWebProcess` to `WKWebView`'s `CALayer`, composited by `SkyLightServer` via `P8-GPU-2` Vulkan 1.3 (`Mesa Venus` on QEMU HVF/KVM, `Lavapipe` software fallback). WebGL 1/2 and GPU-accelerated Skia run over upstream `ANGLE` (`BSD-3-Clause`) → Vulkan 1.3.
- **Networking & TLS:** `WPENetworkProcess` uses `libsoup 3` (`LGPL-2.1`) + `libnghttp2` (`MIT`) + `glib-networking` (`LGPL-2.1`, OpenSSL backend linking EdenOS's `OpenSSL 3.0.18` and system CA bundle `/etc/ssl/cert.pem`), with `WKURLSchemeHandler` bridged to `webkit_web_context_register_uri_scheme()` and `WKHTTPCookieStore` synced to `WebKitCookieManager`.
- **Audio & Video (`P8-MEDIA-*`):** HTML5 `<video>`, `<audio>`, MSE, and WebAudio plug into `P8-MEDIA-3`'s shared LGPL `FFmpeg n7.1.2` + `dav1d` + `OpenH264` + `libopus` via minimal LGPL-2.1 `GStreamer` (`gst-libav`) with two thin MPL-2.0 plugins: `gst-edenaudio` (outputting to `coreaudiod` / `AudioQueue`) and `gst-edenvideo` (decoding NV12/BGRA directly into `IOSurface` via `VideoToolbox`).
- **FREEDOM Policy & `MAP_JIT` (`arm64` + `amd64`):** Audited in `Kernel/xnu/bsd/kern/kern_mman.c:237-255` (`MAP_JIT` `0x0800` is accepted for `MAP_ANON`), `Libraries/Libsystem/libsystem_pthread/c29_pthread.c:10-48` (EdenOS enforces **no SIP/AMFI/hardened-runtime/JIT-entitlement blocking**; `pthread_jit_write_protect_np` is a no-op and `pthread_jit_write_with_callback_np` executes directly), and `d7_pthread.c:15-23` (`pthread_jit_write_protect_supported_np()` returns `1` on `arm64`, `0` on `amd64`). Thus upstream `JavaScriptCore` JIT (`ENABLE_JIT=ON`, `ENABLE_DFG_JIT=ON`, `ENABLE_FTL_JIT=ON`, `ENABLE_WEBASSEMBLY=ON`) runs unblocked on both architectures (requiring only verified `sys_icache_invalidate()` on `arm64` after JIT code emission).

---

## 3. Upstream-First Engine Comparison (Permissive / LGPL-Dynamic ONLY)

| Criterion | **WebKit (Cocoa/Darwin Port)** | **WebKit (`JSCOnly` + `WPE WebKit 2.54+`)** | **Chromium / `CEF`** | **Ladybird (`LibWeb` + `LibJS`)** | **Servo (`servo/servo`)** |
| --- | --- | --- | --- | --- | --- |
| **License** | `BSD-2-Clause` + `LGPL-2.1` | `BSD-2-Clause` + `LGPL-2.1` (dynamic `.dylib`) | `BSD-3-Clause` | `BSD-2-Clause` | `MPL-2.0` |
| **Apple Private SPI Burden** | **FATAL** (hundreds of private `CoreGraphics`/`QuartzCore`/`AppKit`/`CFNetwork`/`RunningBoard` SPIs) | **ZERO** (pure POSIX + C/C++ WPEPlatform + thin MPL-2.0 Cocoa wrapper) | Low (Chromium macOS port still uses some Cocoa/IOSurface glue) | Low (custom macOS/Linux UI) | Low (winit/surfman) |
| **Provides `JavaScriptCore.framework`?** | Yes | **Yes — exact upstream Apple JSC (4-tier JIT + Wasm)** | **No** (V8) | **No** (Rust LibJS) | **No** (SpiderMonkey) |
| **2026 Web Compat (WPT / Real Sites)** | Safari 18–26 parity | **Safari 18–26 parity** (same `WebCore` + `JSC`, full DevTools) | Highest (Blink + V8) | Alpha (Nov 2026; 2.18M WPT, rough edges/crashes, no security guarantees) | Partial (forms/editing/media/DevTools lag) |
| **Build Footprint & Dual-Arch (`arm64`+`amd64`)** | Xcode-only, broken off-macOS | **CMake + Ninja**, ~6 GB checkout, clean cross-compile | **~40 GB checkout, 120–150 GB build, 4+ hr/arch** (`gn`/`depot_tools`) | CMake + **Rust (`rustc`/`cargo`)** cross-build; x86_64 macOS unsupported upstream | **Rust + SpiderMonkey C++** cross-build |
| **Guest RAM / Disk Footprint (2–4 GB QEMU)** | ~150–250 MB RAM | **~80–160 MB RAM**, ~55 MB `.dylib`s | **~400–800 MB+ RAM**, ~383 MB installed | ~150–300 MB RAM | ~120–250 MB RAM |
| **EdenOS Tree Reuse (Zero Duplicate Vendoring)** | Partial | **High** (`ICU 78.3`, `libxml2`, `zlib`, `SQLite`, `OpenSSL`, `HarfBuzz`, `FreeType`, `FFmpeg`, `Mesa Vulkan`) | **Very Low** (vendors private copies of ICU, BoringSSL, Skia, FFmpeg, SQLite, HarfBuzz) | High (Skia, ICU, HarfBuzz, curl, custom MP4) | Low (vendors Rust crates + SpiderMonkey) |
| **Time to First Real `WKWebView`** | Unbounded (multi-year SPI chase) | **Fastest (~4–6 weeks across 4 disjoint WPs)** | High (porting Chromium build + separate JSC engine) | High (Rust sysroot + unstable C API + separate JSC) | High (Rust sysroot + web compat gaps + separate JSC) |
| **Verdict** | **REJECT** | **SELECT (Primary Architecture)** | **REJECT** (future user-space port only) | **DEFER / WATCH** | **REJECT** |

### Why Two-Stage `JSCOnly` → `WPE WebKit 2.54+` Is Strictly Optimal
1. **Zero Throwaway Work:** Building `JavaScriptCore` (`JSCOnly`) in `P8-WEB-1` immediately upgrades `JavaScriptCore.framework` for all macOS apps and provides the exact `libJavaScriptCore.dylib` linked by `WPE WebKit` in `P8-WEB-2`.
2. **Skia Consolidation Eliminates Cairo:** WPE WebKit 2.54 (Sept 2026) dropped Cairo completely and uses Skia for both 2D painting and compositing with threaded tile rendering — avoiding an entire legacy graphics stack.
3. **Clean LGPL-2.1 Dynamic Boundary:** Shipping `libJavaScriptCore.dylib`, `libWPEWebKit-2.0.dylib`, `libglib-2.0.dylib`, `libsoup-3.0.dylib`, and `libgstreamer-1.0.dylib` as standard dynamic libraries in `/System/Library/PrivateFrameworks/WebKitEngine.framework/` (or `/usr/lib/`) preserves 100% LGPL-2.1 relinking compliance while keeping `Frameworks/WebKit/` and `Frameworks/JavaScriptCore/` clean MPL-2.0.

---

## 4. Concrete Dual-Arch (`arm64` + `amd64`) Implementation Blueprint

### 4.1 End-to-End Architecture, Process Isolation & `2x` Retina `IOSurface` Pipeline

```text
+---------------------------------------------------------------------------------+
| Host macOS App Process (UIProcess)                                              |
|  Unmodified Binary / Tauri / Browser                                            |
|   -> Frameworks/WebKit.framework (MPL-2.0 ObjC ABI)                             |
|       WKWebView (NSView + CALayer) / WebView (legacy)                           |
|       WKWPEBridge.mm  <--->  libWPEWebKit-2.0.dylib (UIProcess C API)           |
|       WPEPlatform-Eden (MPL-2.0: WPEDisplay / WPEView / Input / Clipboard)      |
|         |-- AppKit NSEvent (mouse/scroll/key/IME) ---> WPEEvent ---> socketpair |
|         +-- IOSurfaceLookup(surfaceID) ---> CALayer.contents ---> SkyLightServer|
|                                               (2x Retina HiDPI, zero-copy)      |
+-----------------------------+---------------------------+-----------------------+
                              | UNIX socketpair +         | UNIX socketpair +
                              | IOSurfaceID (32-bit)      | WPE IPC
                              v                           v
+--------------------------------------------+  +---------------------------------+
| WPEWebProcess (Isolated per-tab/webview)   |  | WPENetworkProcess (Per Store)   |
|  WebCore (HTML5/CSS3/DOM/Layout/SVG/WPT)   |  |  libsoup 3 (HTTP/1.1, HTTP/2,   |
|  libJavaScriptCore.dylib (4-tier JIT+Wasm) |  |   WebSockets) + libnghttp2      |
|  Skia 2D + Threaded Tile Compositor        |  |  glib-networking -> OpenSSL 3.0 |
|  HarfBuzz 14.4 + FreeType 2.14 + ICU 78.3  |  |  SQLite 3.46 (Cookies, Cache,   |
|  ANGLE (BSD-3) -> Mesa Venus/Lavapipe Vk1.3|  |   IndexedDB, localStorage)      |
|  GStreamer (LGPL) -> FFmpeg n7.1.2 + dav1d |  |  WKURLSchemeHandler bridge      |
|    -> gst-edenaudio -> coreaudiod (P8-MED) |  +---------------------------------+
|    -> gst-edenvideo -> IOSurface (VT)      |
|  Frame Commit -> IOSurfaceCreate(BGRA8 2x) |
+--------------------------------------------+
```

**Retina `2x` HiDPI & Damage-Rect Contract:**
- `WKWebView` queries `self.window.backingScaleFactor` (default `2.0` on EdenOS Retina displays) and passes `wpe_view_set_scale(view, scale)` + logical viewport size `(W, H)` to `WPEPlatform-Eden`.
- `WPEWebProcess` allocates a triple-buffered ring of `IOSurface`s (`pixelWidth = W * 2`, `pixelHeight = H * 2`, `kCVPixelFormatType_32BGRA`, `kIOSurfaceBytesPerElement = 4`), renders Skia/ANGLE tiles directly into the back `IOSurface`, and sends `(surfaceID, damageRects[])` over the WPEPlatform IPC socket.
- `UIProcess` looks up `IOSurfaceLookup(surfaceID)` once per ring slot, attaches it to `WKWebView.layer.contents` inside a `CATransaction`, marks dirty rects, and signals frame-done back to `WPEWebProcess` for vsync-paced 60 fps presentation through `SkyLightServer` (`P8-GPU-3`).

### 4.2 Complete Upstream Dependency & SPDX License Audit Table

| Component | Version / Source | SPDX License | Link Mode | Vendoring Status |
| --- | --- | --- | --- | --- |
| `JavaScriptCore` (`WebKit/Source/{WTF,bmalloc,JavaScriptCore}`) | WebKit 2.54+ (`JSCOnly`) | `BSD-2-Clause` + `LGPL-2.1` | Dynamic `.dylib` | **New upstream build** (replaces `quickjs-ng`) |
| `WPE WebKit` (`WebKit/Source/{WebCore,WebKit,WPEPlatform}`) | WebKit 2.54+ (`-DPORT=WPE`) | `BSD-2-Clause` + `LGPL-2.1` | Dynamic `.dylib` | **New upstream build** (replaces `litehtml`+`gumbo`) |
| `Skia` (in-tree WPE WebKit third-party) | Bundled w/ WPE 2.54 | `BSD-3-Clause` | Static inside `libWPEWebKit` | Part of WPE WebKit |
| `ANGLE` (in-tree WPE WebKit third-party) | Bundled w/ WPE 2.54 | `BSD-3-Clause` | Dynamic `.dylib` | Part of WPE WebKit (targets `P8-GPU-2` Vulkan 1.3) |
| `GLib` / `GIO` + `libffi` + `pcre2` | GLib 2.82+ | `LGPL-2.1` / `MIT` / `BSD-3-Clause` | Dynamic `.dylib` | **New minimal runtime dep** |
| `libsoup 3` + `libnghttp2` + `glib-networking` (OpenSSL) | libsoup 3.6+ / nghttp2 1.64+ | `LGPL-2.1` / `MIT` | Dynamic `.dylib` | **New minimal network dep** (uses EdenOS OpenSSL) |
| `GStreamer` (`gstreamer`, `base`, `good`, `gst-libav` — **NO `ugly`**, **NO GPL**) | GStreamer 1.24+ (Stage 4) | `LGPL-2.1` | Dynamic `.dylib` | **New Stage 4 media glue** (links `P8-MEDIA-3` FFmpeg) |
| `ICU`, `libxml2`, `zlib`, `libiconv`, `SQLite`, `OpenSSL`, `HarfBuzz`, `FreeType`, `FFmpeg`, `dav1d`, `libopus`, `Mesa` | **Existing EdenOS tree / `P8-*`** | Permissive + `LGPL-2.1` (FFmpeg) | Dynamic `.dylib` | **ZERO duplicate vendoring — linked from sysroot** |
| `Frameworks/WebKit/` + `Frameworks/JavaScriptCore/` ObjC ABI + `WPEPlatform-Eden` | EdenOS first-party | `MPL-2.0` | Framework `.dylib` | In-repo |

*Zero GPL/AGPL components exist anywhere in the graph.*

### 4.3 Four Strictly Disjoint Work Packages (`P8-WEB-1` .. `P8-WEB-4`)

#### `P8-WEB-1`: Upstream `JavaScriptCore.framework` (`JSCOnly` 4-Tier JIT + Wasm)
- **Owned Paths:** `Frameworks/JavaScriptCore/**`, `tools/build-jsc-upstream.sh` (new), `tools/tests/P8-WEB-1-jsc-gate.sh` (new).
- **Scope:**
  - Build upstream `WebKit/Source/{WTF,bmalloc,JavaScriptCore}` (`-DPORT=JSCOnly`, `-DENABLE_JIT=ON`, `-DENABLE_DFG_JIT=ON`, `-DENABLE_FTL_JIT=ON`, `-DENABLE_WEBASSEMBLY=ON`, `-DUSE_SYSTEM_MALLOC=OFF`) for `arm64` and `amd64`, linking `Libraries/ICU/` (ICU 78.3).
  - Verify `MAP_JIT` + `sys_icache_invalidate()` on `arm64` and `amd64` under EdenOS FREEDOM policy.
  - Re-export upstream JSC C API (`JSBase`, `JSContextRef`, `JSValueRef`, `JSObjectRef`, `JSStringRef`, `JSStringRefCF`, `JSTypedArray`, Promises, Symbols, BigInt) directly from `JavaScriptCore.framework`, retarget `JSCoreObjC.m` (`JSContext`/`JSValue`/`JSExport`/`JSVirtualMachine`/`JSManagedValue`) onto upstream JSC, and retire `quickjs-ng` + `JSCoreCBridge.c`.
- **Dual-Arch Verification Gate (`arm64` + `amd64`):**
  - `nm -gU` ABI parity check against `MacOSX.sdk` `JavaScriptCore.tbd` (all core C + ObjC symbols present).
  - Run `jsc` + ObjC `JSContext`/`JSExport` test suite inside QEMU on both `arm64` and `amd64`: ES2024 features, Promises/microtasks, `JSExport` marshaling, WebAssembly module execution (Fibonacci/SHA-256 Wasm), and JIT tier-up proof (hot loop ≥ 10× faster than `--useJIT=false`).

#### `P8-WEB-2`: `WPE WebKit 2.54+` Core Engine, Minimal Runtime Stack & `WPEPlatform-Eden`
- **Owned Paths:** `Libraries/WebKitEngine/**` (new build recipes + `WPEPlatform-Eden/`), `tools/build-wpewebkit.sh` (new), `tools/tests/P8-WEB-2-wpe-engine-gate.sh` (new).
- **Scope:**
  - Cross-build `GLib/GIO`, `libsoup 3`, `glib-networking` (OpenSSL), `libnghttp2`, and `WPE WebKit 2.54+` (`-DPORT=WPE`, Skia backend, `ENABLE_BUBBLEWRAP_SANDBOX=OFF`, `ENABLE_VIDEO=OFF`, `ENABLE_WEBGL=OFF` for Stage 2 bring-up) as dynamic `.dylib`s linking `P8-WEB-1` `JavaScriptCore`, `ICU 78.3`, `libxml2 2.9.13`, `zlib 1.3.2`, `SQLite 3.46.0`, `OpenSSL 3.0.18`, `HarfBuzz 14.4.x`, and `FreeType 2.14.3`.
  - Implement `WPEPlatform-Eden` (`WPEDisplayEden`, `WPEViewEden`, `WPEBufferIOSurface`) exporting `2x` Retina `BGRA8` `IOSurface` frames from `WPEWebProcess` to `UIProcess` over UNIX `socketpair()`.
- **Dual-Arch Verification Gate (`arm64` + `amd64`):**
  - Headless `wpe-smoke` binary boots in QEMU (`arm64` + `amd64`), spawns `WPEWebProcess` + `WPENetworkProcess`, loads a local HTML5 + CSS Grid + Flexbox + `fetch()` + JS DOM mutation page, and commits a non-blank `2x` Retina `IOSurface` PNG with verified pixel hashes and zero process crashes.

#### `P8-WEB-3`: Real `WebKit.framework` (`WKWebView` + Legacy `WebView`), AppKit Input, Retina Compositing & DevTools
- **Owned Paths:** `Frameworks/WebKit/**`, `tools/tests/P8-WEB-3-wkwebview-gate.sh` (new).
- **Scope:**
  - Replace `WKLiteHTMLContainer.mm`, `WKLiteHTMLDocument.mm`, and `WKJSBridge.m` (retiring `litehtml` + `gumbo-parser`) with `WKWPEBridge.mm` binding `WKWebView` directly to `libWPEWebKit-2.0.dylib` + `WPEPlatform-Eden`.
  - Composite `IOSurface` frames onto `WKWebView.layer` at `2x` Retina HiDPI (`SkyLightServer`).
  - Implement full AppKit input (`mouseDown:`/`mouseDragged:`/`mouseMoved:`/`scrollWheel:`/`keyDown:`/`NSTextInputClient`/clipboard/cursor/context menu), `WKScriptMessageHandler` + `WKScriptMessageHandlerWithReply`, isolated `WKContentWorld`, `WKURLSchemeHandler`, `WKHTTPCookieStore` (wired to `WebKitCookieManager`), `WKWebsiteDataStore` (real persistent/ephemeral storage + `fetchDataRecordsOfTypes:`/`removeDataOfTypes:`), `WKContentRuleListStore` (real `WebKitUserContentFilterStore` enforcement), `WKUIDelegate` (alert/confirm/prompt/open-panel), `createPDFWithConfiguration:`, `findString:`, `isInspectable` (Remote Web Inspector), and legacy `WebView` delegate forwarding.
- **Dual-Arch Verification Gate (`arm64` + `amd64`):**
  - Unmodified Cocoa `WKWebView` test harness + Tauri-style custom-scheme app run in QEMU (`arm64` + `amd64`): CSS Grid/Flexbox layout, live JS DOM mutation, HTTPS `fetch()`, `window.webkit.messageHandlers.*.postMessage()`, cookie persistence, content rule blocking, keyboard/mouse/scroll interaction, and `2x` Retina Light + Dark QMP PNG visual verification.

#### `P8-WEB-4`: GPU Acceleration (`ANGLE` → `P8-GPU` Vulkan 1.3), HTML5 Media (`P8-MEDIA` FFmpeg/CoreAudio/VideoToolbox) & Browser Validation
- **Owned Paths:** `Libraries/WebKitEngine/media-plugins/**` (new `gst-edenaudio` + `gst-edenvideo`), `Libraries/WebKitEngine/angle-vulkan/**`, `tools/tests/P8-WEB-4-webgl-media-gate.sh` (new).
- **Scope:**
  - Enable `ENABLE_WEBGL=ON` + `ANGLE` Vulkan backend targeting `P8-GPU-2` Mesa `Venus`/`Lavapipe` Vulkan 1.3, plus Skia GPU worker threads (`WEBKIT_SKIA_ENABLE_CPU_RENDERING=0` when Vulkan hardware/Venus is present, automatic CPU Skia fallback otherwise).
  - Enable `ENABLE_VIDEO=ON`, `ENABLE_WEB_AUDIO=ON`, `ENABLE_MEDIA_SOURCE=ON` via minimal LGPL-2.1 `GStreamer` (`gstreamer`, `base`, `good`, `gst-libav` linking `P8-MEDIA-3` shared `FFmpeg n7.1.2` + `dav1d` + `libopus`) with `gst-edenaudio` (`coreaudiod`) and `gst-edenvideo` (`VideoToolbox` → `IOSurface`).
- **Dual-Arch Verification Gate (`arm64` + `amd64`):**
  - WebGL 1/2 spinning-cube + Canvas2D benchmark renders into `2x` Retina `IOSurface` (QMP PNG visual verification); HTML5 `<video>` (H.264/AV1 MP4) + `<audio>` (Opus/AAC) + WebAudio oscillator play synchronized frames/samples with zero A/V underruns on both `arm64` and `amd64`.
