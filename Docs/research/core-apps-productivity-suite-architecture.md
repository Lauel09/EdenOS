<!-- SPDX-License-Identifier: MPL-2.0 -->
# Research Track #17: Core First-Party Productivity & System Utilities Suite Architecture for EdenOS (`Harmony` DE, Dual-Arch `arm64` + `amd64`)

**Status:** Read-Only Architectural Blueprint (Slot #6)  
**Target Environment:** EdenOS (`Harmony` Desktop Environment, `arm64` + `amd64` dual-arch, macOS-compatible AppKit/Foundation/XNU ABI)  
**License Policy:** Strictly Permissive (`MIT` / `BSD-2-Clause` / `BSD-3-Clause` / `Apache-2.0` / `MPL-2.0` / `0BSD` / `ISC` / `Zlib`) — **Zero GPL/AGPL**, zero duplicate vendoring of `Libraries/` or `contrib/`.

---

## 1. Current Codebase Audit (`file:line`)

A read-only audit of `/Users/ariya/eden-os/EdenOS` across `CoreServices/`, `SysApps/`, `Applications/`, `Frameworks/`, `Libraries/`, `contrib/`, and `Kernel/xnu/` shows that the desktop shell foundation (`Atlas`/`Filer`, `SystemSettings`, `Dock`, `SystemUIServer`, `loginwindow`) is wired to the **Harmony Design System (`P8-HARM-1..4`)**, while user-facing productivity apps and shared document/preview plumbing are either missing, stubbed, or blocked by a legacy GPL dependency.

### 1.1 Desktop Shells & Existing Core Services (`CoreServices/`)
- **`CoreServices/Filer/` (Atlas):**
  - Already adopts Harmony appearance and vector symbols (`FLBrowserController.m:165,286` `FLSystemSymbolImage`; `FLBrowserController.m:463` `FLIsDarkMode()`/`FLApplyAppearance()`), with zero `NSTimer` polling loops.
  - **Gap — No QuickLook / Spacebar Preview:** `FLFileTableView.keyDown:` (`CoreServices/Filer/FLBrowserController.m:102-125`) handles only `Return` (open) and `Cmd+Delete` (trash). There are **0 references** to `QuickLook`, `QLPreviewPanel`, or thumbnail generation anywhere in `CoreServices/Filer/`.
- **`CoreServices/SystemUIServer/SystemUIServer.m`:**
  - Consumes Harmony theme tokens (`SystemUIServer.m:415` `CUIHarmonyThemeGetAccentColor`; `SystemUIServer.m:487` `SLSGetHarmonyPreferences`; `SystemUIServer.m:1038` `notify_register_check("org.edenos.harmony.themeChanged")`).
  - **Gap — No Beacon Search Item / Hotkey:** The right menu strip (`SUI_STRIP_W = 540`) hosts Clock, Appearance toggle, Wi-Fi, Sound, and third-party `NSStatusItem`s, with no Beacon magnifier trigger or `Cmd+Space` global overlay hook.
  - **Gap — Runloop Polling:** The main loop (`SystemUIServer.m:1068-1075`) ticks `CFRunLoopRunInMode(..., 0.25, false)` with a 10 s network poll rather than pure event-driven `dispatch_source` + minute-boundary clock timer.
- **`CoreServices/SystemSettings/SSTheme.h` vs `SysApps/Prefs/SysPrefs.m`:**
  - `CoreServices/SystemSettings/SSTheme.h` already exposes `harmonyThemeFamily` (`Modern`/`Classic`), `harmonyAccentColor`, and `isBackdropBlurEnabled` (default `NO`).
  - `SysApps/Prefs/SysPrefs.m:1-152` is a legacy ravynOS `.prefPane` stub whose `openPane:` (`SysPrefs.m:149-151`) only calls `NSLog`. It is superseded by `CoreServices/SystemSettings/` and should be retired.
- **`CoreServices/Dock/` & `CoreServices/loginwindow/`:**
  - `CoreServices/Dock/` (`Dock.m`, `DockItem.m`, `DesktopWindow.m`, `main.m`) and `CoreServices/loginwindow/` (`loginwindow.c`, `lw_render.c`) are active Harmony shell components; `Dock` currently pins only core shell items because `Applications/` contains zero first-party user productivity apps (`Applications/` holds only `A1-Demo` and `Y9-HostApp.app`).
- **`CoreServices/logd/` & `Libraries/Libsystem/libsystem_oslog/`:**
  - `CoreServices/logd/` (`src/main.den`, `src/engine.den`, `elog/src/codec.den`, `c/os_kqueue.c`) implements a Denim ring-buffer + persistent journal daemon ingesting `klog`, `os_log`, `signpost`, and `syslog` (`engine_dump_ring`, `engine_dump_stats`).
  - `Libraries/Libsystem/libsystem_oslog/stubs.c:1-7` confirms `libsystem_oslog` re-exports `libsystem_trace`, which holds the `os_log` client ABI. No `Console.app` GUI exists.

### 1.2 `SysApps/` Audit — Critical GPL Violation & Minimal Utilities
- **`SysApps/EdenTerminal/` (CRITICAL LICENSE + ARCHITECTURE BLOCKER):**
  - **GPL Violation:** `SysApps/EdenTerminal/VERSION:1-10` vendors unmodified **GNUstep Prompt** (`https://github.com/nu-gap/apps-prompt`, commit `88ed7f1ced8a3a125d4d9dc0904f0c15710ee5c9`), licensed under **GPL-2.0-or-later** (`COPYING`, 17,984 B) and **GPL-3.0-or-later** (`COPYING.engine`, 35,149 B; `TerminalParser_VT100.m:8-14`). This directly violates EdenOS's zero-GPL/AGPL policy and must be retired and replaced.
  - **VT Emulation Gaps:**
    - `TerminalParser_VT100.m:319-330`: Truncates Unicode codepoints `> 0xFFFF` to `0xFFFD` inside 16-bit `unichar screen_char_t.ch` (breaks astral plane emoji, CJK Ext-B, Nerd Font symbols).
    - `TerminalParser_VT100.m:484-520`: Uses a naive east-asian width check and a fixed 6-codepoint combining array — no Unicode UAX #29 grapheme cluster segmentation (ZWJ sequences and skin-tone modifiers break).
    - `TerminalParser_VT100.m:688-719` vs `L307-335`: Parses SGR 256-color (`38;5;n`) and TrueColor (`38;2;r;g;b`), but legacy `displayGlyph:` paths still down-map to 16-color BGR bitfields.
    - `TerminalParser_VT100.m:890-942` (`finishString`): Handles only OSC 0/1/2/4. **Missing:** OSC-52 clipboard, OSC-8 hyperlinks, OSC-133 semantic shell prompts, Kitty keyboard protocol (`CSI > u`), DEC synchronized output (`mode 2026`), and Sixel/Kitty graphics.
  - **Rendering & Idle CPU Gaps:**
    - `TerminalView.m:1626,1668,1700` draws cells via slow per-run AppKit `NSString drawAtPoint:` instead of batched `O2GlyphCache` (`P8-FONT-1`) / `CGContextShowGlyphsAtPositions`.
    - `TerminalView.h:58-59`, `TerminalView.m:1048,1281` runs a **50 Hz (`0.02 s`) polling `NSTimer`** (`poll:`) instead of event-driven `kqueue`/`dispatch_source` on the PTY master fd, violating the `0%` idle CPU budget.
- **`SysApps/grabscr.m`:**
  - `SysApps/grabscr.m:1-102` is a minimal CLI (`grabscr [-l] [-d display] filename.png`) calling `CGGetActiveDisplayList` (`L35`), `CGDisplayCreateImage` (`L92`), and `NSBitmapImageRep` PNG export (`L93-95`).
  - **Missing:** Interactive region marquee, single-window capture (`CGWindowListCreateImage` from `P8-APP-3`), countdown timer, clipboard copy (`NSPasteboard`), cursor toggle, and Harmony floating capture HUD (`Cmd+Shift+3/4/5`).

### 1.3 Framework Gaps (`Frameworks/`)
- **`NSDocument` & `NSDocumentController` (`Frameworks/AppKit/`):**
  - `Frameworks/AppKit/NSDocument.m` has **10 `NSUnimplementedMethod()` stubs**: `hasUnautosavedChanges` (`L287`), `updateChangeCount:` for `NSChangeReadOtherContents`/`NSChangeAutosaved` (`L396`), `autosaveDocumentWithDelegate:` (`L528`), `fileNameExtensionWasHiddenInLastRunSavePanel` (`L574`), `fileTypeFromLastRunSavePanel` (`L579`), `runModalPrintOperation:` (`L789`), `fileNameFromRunningSavePanelForSaveOperation:` (`L985`), `runModalSavePanel:withAccessoryView:` (`L1098`), `writeToFile:ofType:originalFile:saveOperation:` (`L1153`), and `writeToURL:ofType:` (`L1158`). Additionally, `NSDocument.m:593-597` disables `setAllowedFileTypes:` under `#if 0`.
  - `Frameworks/AppKit/NSDocumentController.m` stubs `setAutosavingDelay:` (`L142-146`), `reopenDocumentForURL:` (`L324-327`), `reviewUnsavedDocumentsWithAlertTitle:` (`L364-366`), and `closeAllDocuments` (`L520`). It also contains **three active bugs**:
    1. `NSDocumentController.m:196-204`: `hasEditedDocuments` iterates with `while(--count)` and skips document index `0`!
    2. `NSDocumentController.m:210-218`: `typeForContentsOfURL:error:` inspects only `pathExtension` (`CFBundleTypeExtensions`), ignoring `LSItemContentTypes`/`UTType`.
    3. `NSDocumentController.m:227-232`: `makeDocumentWithContentsOfURL:ofType:error:` delegates to deprecated `initWithContentsOfURL:ofType:`, silently discarding `NSError **`.
  - **Completely Missing in `AppKit`:** `+autosavesInPlace`, `+preservesVersions`, block-based `openDocumentWithContentsOfURL:display:completionHandler:`, `NSFileVersion`, and `NSWindowRestoration` (0 matches across `Frameworks/AppKit/`).
- **`NSAttributedString` (`Frameworks/AppKit/NSAttributedString.m`):**
  - Implements basic RTF via `NSRichTextReader` (`L86-93`) and `NSRichTextWriter` (`L293-295`), but `initWithData:options:documentAttributes:error:` (`L53`), `initWithHTML:*` (`L63-75`), `initWithRTFD:*` (`L95-103`), `dataFromRange:documentAttributes:error:` (`L298`), and `boundingRectWithSize:options:` (`L334`) all invoke `NSUnimplementedMethod()`.
- **`LaunchServices` & `UniformTypeIdentifiers`:**
  - `Frameworks/CoreServices/LaunchServices/LSRegistry.c:269-287` parses only `CFBundleDocumentTypes` → `CFBundleTypeExtensions`, completely ignoring `LSItemContentTypes`, `LSHandlerRank` (`Owner`/`Default`/`Alternate`/`None`), and `CFBundleTypeRole`, and selects the *first* matching app in array order (`L463-470, 560-570`) with no rank sorting. `LSRegistry.c:615-630` hardcodes a 12-entry `kUTIMap[]` instead of delegating to `Frameworks/UniformTypeIdentifiers/UTTypeTable.m` (creating a split-brain with `LaunchServices.mm:363` and `LSAppRecord.mm:122`).
- **`QuickLook` Frameworks (Completely Absent):**
  - `Frameworks/UniformTypeIdentifiers/UTTypeTable.m:119,262,404` and `UTCoreTypes.h:333-334` declare `UTTypeQuickLookGenerator`, but **no `QuickLook.framework`, `QuickLookThumbnailing.framework`, `QuickLookUI.framework`, or `quicklookd` daemon exists** in `Frameworks/`, `PrivateFrameworks/`, or `Services/`.
- **Missing First-Party Productivity & Utility Apps:**
  - Zero implementations exist for **Pulse** (System Monitor), **Beacon** (Global Search & Launcher UI), **Preview**, **TextEdit**, **Archive Utility**, **Disk Utility** (GUI), **Calculator**, **Screenshot** (HUD/GUI), and **Console** (GUI).

### 1.4 Existing In-Tree Kernel KPIs & Reusable Libraries Verified
- **XNU Kernel & `libproc` Telemetry KPIs (Ready for `Pulse.app`):**
  - `Kernel/xnu/bsd/kern/proc_info.c:158,848,1867,2092` & `sys/proc_info.h:732`: `proc_pidinfo` (`PROC_PIDTASKINFO`, `PROC_PIDTBSDINFO`, `PROC_PIDTASKALLINFO`, `PROC_PIDLISTFDS`).
  - `Kernel/xnu/libsyscall/wrappers/libproc/` (`libproc.c`, `libproc.h`, `proc_listpidspath.c`): userland `libproc` wrappers already in-tree.
  - `Kernel/xnu/osfmk/kern/host.c:807,810,953` & `mach_host.defs:242-244`: `host_statistics64` (`HOST_VM_INFO64`, `HOST_CPU_LOAD_INFO`).
  - `Kernel/xnu/osfmk/vm/vm_user.c:1681,1811` & `mach_vm.defs:415,437`: `mach_vm_region` & `mach_vm_region_recurse`.
- **In-Tree Permissive Libraries (DO NOT RE-VENDOR):**
  - `contrib/libarchive/libarchive/archive.h:39,144`: **`libarchive 3.7.4`** (`BSD-2-Clause`) — full zip/tar/pax/7z/cpio/xar/iso9660/rar5/gz/bz2/xz/lz4/zstd + encryption.
  - `contrib/sqlite3/`, `contrib/lcms2/` (`MIT`), `contrib/curl/` (`curl`), `Libraries/zlib/` (`Zlib`), `Libraries/liblzma/` (`5.8.3`, `0BSD`), `Libraries/libxml2/` (`MIT`), `Libraries/ICU/` (`78.3`, `Unicode-3.0`), `Libraries/PlutoSVG/` (`MIT`).

---

## 2. Unified Harmony App Platform & Performance Budget

Every first-party app in `P8-APPS-*` must conform to a single **Harmony App Contract** so the entire suite shares one visual grammar, one icon pipeline, one document/window lifecycle, and strict memory/CPU ceilings.

### 2.1 Shared Harmony App Contract
1. **Zero Ad-Hoc Colors — Semantic AppKit / `HarmonyTheme` Tokens Only:**
   - All chrome, surfaces, strokes, text, and selection states read exclusively from `NSColor` semantic tokens backed by `PrivateFrameworks/CoreUI` (`HarmonyTheme.car`, `P8-HARM-1`) and dynamically respond to `org.edenos.harmony.themeChanged` (`notify_register_dispatch`) without restart.
   - **Warm Eden Palette (Light / Dark):**
     - Primary Accent (Eden Sage): `#1F7A63` (Light) / `#34B391` (Dark)
     - Semantic Status Tokens: Warm Amber Warning `#C88A2E`, Slate Info `#4A6FA5`, Muted Crimson Destructive `#C94A4A`
     - Canvas & Surface Ground: Warm Alabaster `#F6F5F1` (Light) / Deep Slate-Charcoal `#141716` (Dark)
2. **Dual Theme Family Support (Mandatory Toggle):**
   - **Harmony Modern (Default):** Crisp flat-elevated surfaces, 1 px hairline dividers, generous spacing, refined rounded controls (`8 pt` cards / `6 pt` buttons).
   - **Harmony Classic (Opt-In via `SystemSettings`):** Classic high-contrast tactile borders, subtle vertical control gradients, tighter information density — automatically switched by AppKit/`CoreUI` without app-level forks.
3. **Backdrop Blur Policy (Performance-First):**
   - **Backdrop blur is OFF by default** across all first-party apps (solid semantic surfaces on `F6F5F1`/`141716` with subtle elevation borders, avoiding expensive full-window Gaussian passes on software/TCG and low-VRAM VirtIO-GPU).
   - When the user explicitly enables `isBackdropBlurEnabled` (`SSTheme.h`) in `SystemSettings`, `NSVisualEffectView` opts in cleanly via `SkyLightServer` blur material.
4. **Vector Iconography, Window Controls, Brand Hygiene & Clean-Room Parity:**
   - **Phosphor Icons (`@phosphor-icons/core`, MIT)** rendered via in-tree `PlutoSVG` (`P8-HARM-1`) at exact `1x`/`2x` Retina scale and tinted with semantic foreground tokens.
   - **Window Buttons:** Round red, yellow, and green window buttons are allowed in both **Harmony Modern** and **Harmony Classic** via shared chrome/theme tokens.
   - **Brand & Artwork Bans:** Apple logos, Apple app icons, and SF Symbols artwork stay banned. Apple brand names take Eden names (`Finder` -> **Atlas**, `Spotlight` -> **Beacon**, `QuickLook` -> **Glance** in UI and documents while keeping `QuickLook` API/framework and `quicklookd` daemon names unchanged for Mac app compatibility, `Activity Monitor` -> **Pulse**; list any other name that needs a decision rather than inventing one). Generic names (`Preview`, `Archive Utility`, `Calculator`, `Screenshot`, `Terminal`, `Calendar`, `Contacts`, `Mail`, `Installer`, `DiskImageMounter`) stay as-is.
   - **Approved Generic-Name First-Party Apps & Clean-Room Rule:** **Disk Utility**, **System Information**, **Console**, **TextEdit**, and **Journal** are in scope and keep these generic names. Their layout, menus, shortcuts, sheets, states, and behaviour must match the macOS apps as closely as possible as clean-room rewrites. *Allowed:* using the host macOS app, screenshots (never committed), measurements, the accessibility tree, public documentation and SDK headers, and host comparison. *Not allowed:* disassembly, decompiling, leaked source, or copying nibs, artwork, icons, sounds, or help text from Apple's apps.

### 2.2 Per-App Idle RAM & CPU Performance Budgets

| App / Service | Idle RSS Ceiling | Active Peak RSS Ceiling | Idle CPU | Event-Driven Wake Mechanism (No Polling Timers) |
| :--- | :---: | :---: | :---: | :--- |
| **Calculator** | `< 14 MB` | `< 20 MB` | `0.0%` | Pure `NSEvent` / `CFRunLoop` wait |
| **Screenshot HUD** | `< 16 MB` | `< 35 MB` (4K frame) | `0.0%` | On-demand spawn via `SystemUIServer` hotkey; exits after capture |
| **Archive Utility** | `< 15 MB` | `< 45 MB` (zstd/xz window) | `0.0%` | Headless/sheet-only on `LSOpen`; auto-exits 5 s after last job |
| **TextEdit** | `< 20 MB` | `< 45 MB` | `0.0%` | `NSEvent` + coalesced `dispatch_after` autosave (only when dirty) |
| **Disk Utility** | `< 22 MB` | `< 40 MB` | `0.0%` | `DiskArbitration` callbacks (`DARegisterDiskAppearedCallback`) |
| **Console** | `< 22 MB` | `< 55 MB` (100k ring) | `0.0%` (paused) | `kqueue` / XPC stream from `CoreServices/logd` |
| **Terminal** | `< 24 MB` | `< 60 MB` (50k scrollback) | `0.0%` | `DISPATCH_SOURCE_TYPE_READ` on PTY master fd + `CVDisplayLink` (only while dirty) |
| **Pulse** | `< 25 MB` | `< 45 MB` | `0.0%` (minimized) | `dispatch_source` timer active *only* when window is visible & unoccluded (1 s/2 s/5 s configurable) |
| **Beacon** | `< 22 MB` (resident) | `< 45 MB` | `0.0%` (hidden) | `Cmd+Space` Mach/XPC trigger; debounced 40 ms FTS5 query |
| **Preview** | `< 25 MB` (idle) | `< 95 MB` (large PDF/RAW) | `0.0%` | `NSEvent` + bounded LRU page-tile cache (max 4 decoded pages) |
| **`quicklookd` (XPC)** | `< 12 MB` | `< 60 MB` (sandboxed worker) | `0.0%` | On-demand `launchd` XPC service; jetsam-evictable after 30 s idle |

### 2.3 Shared `LaunchServices` UTI Registration & `NSDocument` / `NSWindowRestoration` Plumbing
1. **`LaunchServices` UTI & Handler Ranking (`LSRegistry.c` + `UniformTypeIdentifiers`):**
   - Replace the 12-entry `kUTIMap[]` in `LSRegistry.c:615-630` with direct lookup into `UniformTypeIdentifiers` (`UTTypeTable.m`) so UTI conformance trees (`public.plain-text` → `public.text` → `public.data`, `net.daringfireball.markdown` → `public.plain-text`) resolve uniformly.
   - Parse `LSItemContentTypes`, `CFBundleTypeRole` (`Editor`/`Viewer`/`Shell`/`None`), and `LSHandlerRank` (`Owner` = 4, `Default` = 3, `Alternate` = 2, `None` = 1) inside `LSRegistry.c:269-287`, sorting candidate handlers deterministically by `(userOverride, LSHandlerRank, exactUTIMatch vs conformedMatch, bundleVersion)`.
   - Unify `LSRegistry.c`, `LaunchServices.mm`, and `LSAppRecord.mm` onto one shared handler-ranking table so `Atlas`, `Beacon`, and `NSDocumentController` agree 100% on default apps.
2. **`NSDocument` / `NSDocumentController` / `NSWindowRestoration` Completion:**
   - Fix the 3 bugs in `NSDocumentController.m` (`L196-204` off-by-one loop, `L210-218` UTI resolution, `L227-232` error forwarding).
   - Implement atomic safe-save (`writeToURL:ofType:forSaveOperation:originalContentsURL:error:` via temp file + `rename(2)` / `exchangedata`), `+autosavesInPlace`, coalesced dirty-only autosave (`setAutosavingDelay:` backed by `dispatch_source`), `NSFileVersion` (lightweight SQLite/content-addressed delta store under `~/.local/state/edenos/versions/`), and `NSWindowRestoration` (`restorable`/`restorationClass` persisting frame + open document URLs to `~/Library/Saved Application State/<bundleID>.savedState/windows.plist`).

---

## 3. Upstream-First Engine & Architecture Analysis per Core App

### 3.1 Terminal (`Applications/Terminal.app` — Replacing GPL `SysApps/EdenTerminal`)
**macOS Internal Mechanism:** `Terminal.app` uses a private VT100/xterm state machine over BSD `forkpty(3)` + CoreText glyph drawing + Metal/Quartz layer backing.

**Upstream Permissive Engine Comparison:**

| Engine | Upstream Repo | Version | SPDX | Lang / Build Toolchain | Compiled Size | VT / Modern Feature Coverage | Dual-Arch (`arm64`+`amd64`) Fit |
| :--- | :--- | :---: | :---: | :--- | :---: | :--- | :--- |
| **`libvterm`** | `https://www.leonerd.org.uk/code/libvterm/` | `0.3.3` | `MIT` | Pure C99, zero deps | `~75 KB` | VT100/VT220/xterm-256/TrueColor, UTF-8 + combining cells, alt-screen, mouse, bracketed paste, reflower hooks. Needs thin C layer (~400 LOC) for OSC-52/8/133, Kitty keyboard, DEC 2026, UAX #29 via in-tree ICU 78.3. | **Immediate native C99** with existing Clang/LLD CLT; zero new build deps. |
| **`libghostty-vt`** | `https://github.com/ghostty-org/ghostty` | `1.0.2` | `MIT` | Zig `0.17` (exports C ABI) | `~420 KB` | Full VT100/xterm-256/TrueColor, SIMD UTF-8, UAX #29 grapheme clusters (mode 2027), Kitty keyboard, OSC-8/52/133, DEC 2026, Kitty graphics. | Requires exact **Zig 0.17** host compiler (not in EdenOS CLT); cross-compiles cleanly to `aarch64-macos`/`x86_64-macos` static `.a`. |
| **`alacritty_terminal`** | `https://github.com/alacritty/alacritty` | `0.26.0` | `Apache-2.0` | Rust `>= 1.85` | `~900 KB` | Full xterm/TrueColor/vi-mode/scrollback/OSC-52/8/Kitty keyboard. | Heavy: adds Rust toolchain + `cbindgen` FFI wrapper + larger RSS/binary footprint. |

**Recommendation:**
- **Primary Engine (`P8-APPS-2`):** Adopt **`libvterm 0.3.3` (`MIT`)** in `contrib/libvterm/` behind a clean internal C ABI (`EdenVTGrid` / `EdenVTEngine`), augmented with:
  1. In-tree **ICU 78.3** (`ubrk_open(UBRK_CHARACTER)` + `u_getIntPropertyValue(UCHAR_EAST_ASIAN_WIDTH)`) for exact UAX #29 grapheme clusters and astral-plane emoji/CJK widths (fixing `TerminalParser_VT100.m:319-330,484-520`).
  2. Lightweight C handlers (`~350 LOC`) on `vterm_state_set_unrecognised_fallbacks` for **OSC-52** (clipboard via `pboard`, opt-in write), **OSC-8** (clickable hyperlinks), **OSC-133** (semantic prompt jumping), **DEC 2026** (synchronized frame commit), and **Kitty keyboard protocol (`CSI > u`)**.
  3. **Optional Future Upgrade Path:** Because `Terminal.app` talks only to `EdenVTEngine`, `libghostty-vt 1.0.2` (`MIT`) can be dropped in as an alternative backend once Zig is standardized in the host toolchain, with zero UI rewrite.
- **Zero-Polling PTY + `O2GlyphCache` Renderer:**
  - Replace the 50 Hz `NSTimer` (`TerminalView.m:1048`) with a `DISPATCH_SOURCE_TYPE_READ` on the PTY master fd (`forkpty(3)`) feeding `vterm_input_write()` on a dedicated serial queue, coalescing dirty row damage bitmasks into a single `CVDisplayLink` / main-thread flush (`0%` idle CPU).
  - Render cells via **`O2GlyphCache` (`P8-FONT-1`)** (`CGContextShowGlyphsAtPositions` batched per background-color/style run) using the system monospace font with TrueColor 24-bit foreground/background, eliminating `NSString drawAtPoint:`.
  - **Retire `SysApps/EdenTerminal/`** completely in the same milestone to remove the GPLv2+/GPLv3+ GNUstep Prompt code from the repository.

### 3.2 Preview (`Applications/Preview.app`) & **Glance** (`QuickLookThumbnailing` / `QuickLookUI`)
**User-Facing Name vs. Compatibility ABI:** In UI and documents the Spacebar preview panel is named **Glance**. Apple's public API, framework (`QuickLook`, `QuickLookThumbnailing`, `QuickLookUI`), and daemon (`quicklookd`) names stay unchanged because unmodified Mac apps link and invoke them.
**macOS Internal Mechanism:** `QuickLook` splits into two public frameworks (`QuickLookThumbnailing.framework` for async raster thumbnails, `QuickLookUI.framework` for `QLPreviewPanel`/`QLPreviewView`) backed by out-of-process sandboxed XPC generator workers (`quicklookd`) so corrupt PDFs/images never crash Finder/Spotlight/Preview.

**Architecture on EdenOS:**
- **Out-of-Process XPC Service (`Services/quicklookd/`, over `P8-APP-2` `NSXPCConnection`):**
  - Exposes `QLThumbnailGenerationRequest` → `CGImageRef`/`IOSurfaceRef` (zero-copy cross-process transfer) and `QLPreviewReply` (PDF/Image/Text/Markdown/Archive listing).
  - Disk-backed LRU thumbnail cache in `~/Library/Caches/org.edenos.quicklookd/` keyed by `(inode, mtime_ns, size, pixelSize, scaleFactor)` using `FSEvents` (`P8-FS-3`) invalidation.
  - Built-in permissively licensed providers (zero duplicate codecs):
    - **PDF:** `PDFKit.framework` / `PDFium` (`P8-IMG-1`, `BSD-3-Clause` / `Apache-2.0`).
    - **Raster & Vector Images:** `ImageIO` (`P8-IMG-1`: PNG/JPEG/WebP/AVIF/EXR/JPEG2000) + `ColorSync` (`P8-UX-1`, `lcms2` `MIT`) for ICC profile conversion to display sRGB/P3 + `PlutoSVG` (`MIT`) for `.svg`.
    - **Text / Code / Markdown:** `NSAttributedString` + `md4c` (`MIT`) preview renderer.
    - **Archives:** `libarchive 3.7.4` (`contrib/libarchive`, `BSD-2-Clause`) TOC summary without extraction.
- **Shared Consumers:**
  - **Atlas (`CoreServices/Filer`):** Wire Spacebar in `FLFileTableView.keyDown:` (`FLBrowserController.m:102-125`) to `[[QLPreviewPanel sharedPreviewPanel] makeKeyAndOrderFront:nil]` and icon/column views to `QLThumbnailGenerator`.
  - **Beacon (`CoreServices/Beacon`):** Embeds `QLPreviewView` directly in its right split-pane.
  - **Preview (`Applications/Preview.app`):** Full `NSDocument`-based viewer with sidebar thumbnail strip, zoom/rotate/fit, PDF outline & text search (via `PDFium` `FPDFText_*`), basic non-destructive annotations (highlight, rectangle, arrow, text note saved as standard PDF annotation dictionaries), and export (`ImageIO` PNG/JPEG/WebP/PDF).

### 3.3 Pulse (`Applications/Pulse.app` — System Monitor)
**macOS Internal Mechanism:** `Activity Monitor.app` uses a privileged/unprivileged `sysmond` + `libproc`/`Mach`/`IOKit` counters for live CPU, Memory, Energy, Disk, and Network tabs.

**Exact EdenOS XNU KPIs (Zero External Deps Required):**
- **Process Enumeration & Per-PID Telemetry:** `proc_listpids(PROC_ALL_PIDS, ...)` + `proc_pidinfo(pid, PROC_PIDTASKALLINFO, ...)` (`Kernel/xnu/bsd/kern/proc_info.c:158,848,1867`, `libsyscall/wrappers/libproc/libproc.c`) + `proc_pidpath()` for CPU user/system time deltas, resident memory (`pti_resident_size`), thread count, parent PID (`pbi_ppid` for process tree), UID, and open fd count (`PROC_PIDLISTFDS`).
- **System-Wide CPU & Memory Pressure:** `host_statistics64(mach_host_self(), HOST_CPU_LOAD_INFO, ...)` and `HOST_VM_INFO64` (`Kernel/xnu/osfmk/kern/host.c:807,810,953`) for active/inactive/wired/compressed/free pages and `sysctlbyname("hw.memsize" / "hw.logicalcpu" / "vm.swapusage")`.
- **Per-Process Virtual Memory Map (Inspector):** `mach_vm_region_recurse` (`Kernel/xnu/osfmk/vm/vm_user.c:1811`) for owned processes (or authorized via `P8-SEC` `authd` for root processes).
- **Disk, Network & GPU Counters:**
  - Disk I/O: `IOKit` `IOBlockStorageDriver` statistics dictionary (`Bytes (Read)`, `Bytes (Write)`, `Operations`) + `getfsstat(2)`.
  - Network I/O: `sysctl` `NET_RT_IFLIST2` (`if_msghdr2` `ifi_ibytes`/`ifi_obytes`/`ifi_ipackets`/`ifi_opackets`).
  - GPU Utilization: Read `IOVirtIOGPU` / `Metal` driver IOKit properties when exposed by `P8-GPU-1`, gracefully displaying "N/A (Software)" on TCG fallback.
- **UI & Safe Actions:** 5 Harmony tabs (CPU, Memory, Disk, Network, Energy/Wakeups), live sparkline graphs rendered with `CoreGraphics` in Eden Sage (`#1F7A63`/`#34B391`) & Slate (`#4A6FA5`), search/filter bar, hierarchical process tree toggle, and safe actions (`SIGTERM`, `SIGKILL`, `SIGSTOP`/`SIGCONT` with confirmation sheet for system UIDs `0`/`<500`, plus stack sample via `thread_get_state` / `backtrace`). Timer suspends completely when occluded or minimized (`0%` idle CPU).

### 3.4 Beacon (`CoreServices/Beacon/` — Global Search & Launcher UI)
**macOS Internal Mechanism:** `Spotlight.app` renders a floating borderless `NSPanel` (`Cmd+Space`) querying `mds` (`MDQuery`) + `LaunchServices` + built-in calculator/converter plugins + `QuickLook` preview.

**`< 50 ms` Overlay Architecture:**
- **Activation:** Resident lightweight agent (`< 22 MB` RSS, `0%` idle CPU) registered with `SystemUIServer` (adds Phosphor `magnifying-glass` menu bar icon and global `Cmd+Space` hotkey via `SkyLightServer`). Panel pre-warms its layer tree once at login; subsequent `Cmd+Space` toggles visibility in `< 8 ms`.
- **Parallel Sub-50 ms Query Pipeline (3 Concurrent Providers on `dispatch_group`):**
  1. **Applications & System Settings Index (`< 3 ms`):** In-memory prefix/trigram index built from `LaunchServices` (`LSRegistry`) + `SystemSettings` panes, refreshed only on `lsd` / `FSEvents` notifications.
  2. **File & Content Index (`< 30 ms`):** Async query to `CoreServices/mds` (`P8-FS-4`, SQLite FTS5) capped at top 25 ranked hits with 40 ms typing debounce.
  3. **Inline Expression & Unit Evaluator (`< 1 ms`):** Powered by **`mpdecimal 4.0.1` (`BSD-2-Clause`)** (exact decimal arithmetic) + **`tinyexpr 1.1.1` (`Zlib`)** (scientific functions `sin`/`cos`/`sqrt`/`log`/`pow`, hex/bin `0x`/`0b`) + lightweight static unit conversion table (length/mass/temp/data).
- **Split-Pane Layout:** Left column groups top hits (Top Hit, Applications, Calculator, Documents, Folders, System Settings); right column embeds `QLPreviewView` (`QuickLookUI`) rendering live thumbnails/snippets on selection. `Return` opens via `LSOpenCFURLRef`, `Cmd+Return` reveals in Atlas (`Filer`).

### 3.5 TextEdit (`Applications/TextEdit.app`) & Lightweight Notes
**macOS Internal Mechanism:** `TextEdit.app` wraps `NSTextView` / `NSLayoutManager` / `NSTextStorage` (`NSAttributedString`) + `NSDocument` with Plain Text, RTF, and HTML modes.

**Upstream Markdown Engine Comparison:**

| Engine | Upstream Repo | Version | SPDX | Footprint | Capabilities |
| :--- | :--- | :---: | :---: | :---: | :--- |
| **`md4c`** | `https://github.com/mity/md4c` | `0.5.2` | `MIT` | `~35 KB` (2 files: `md4c.c`, `md4c.h`) | CommonMark 0.31 + GFM tables, tasklists, strikethrough, autolinks, LaTeX math; zero-alloc SAX callback (`md_parse()`) directly into `NSMutableAttributedString`. |
| **`cmark-gfm`** | `https://github.com/github/cmark-gfm` | `0.29.0.gfm.14` | `BSD-2-Clause` | `~140 KB` | Full DOM/AST + GFM extensions + HTML/XML/man/LaTeX renderers. |

**Recommendation:**
- Adopt **`md4c 0.5.2` (`MIT`)** in `contrib/md4c/` for both **TextEdit** (live Markdown preview/render mode) and **`quicklookd`** (Markdown QuickLook previews). Its SAX-style callback streams directly into `NSMutableAttributedString` without building an intermediate DOM, keeping TextEdit under `< 20 MB` idle RSS.
- Complete `NSAttributedString` `initWithData:options:documentAttributes:error:` and `dataFromRange:documentAttributes:error:` (`Frameworks/AppKit/NSAttributedString.m:53,298`) for `NSPlainTextDocumentType`, `NSRTFTextDocumentType` (wrapping existing `NSRichTextReader`/`NSRichTextWriter`), and `EdenMarkdownDocumentType` (via `md4c`).
- Built on `NSDocument` (`+autosavesInPlace = YES`, `+preservesVersions = YES`) with Find & Replace bar, word/character count status footer, and optional lightweight Notes sidebar folder (`~/Documents/Notes/` synced as plain `.md` files — zero proprietary lock-in).

### 3.6 System Utilities Suite
All five utilities are thin, event-driven Harmony AppKit front-ends over existing in-tree daemons/libraries (zero protocol reimplementation):

1. **Archive Utility (`Applications/ArchiveUtility.app`):**
   - Wraps in-tree **`contrib/libarchive` (`3.7.4`, `BSD-2-Clause`)** — zero new dependencies.
   - Registers `Owner` handler in `LaunchServices` for `.zip`, `.tar`, `.tar.gz`/`.tgz`, `.tar.bz2`, `.tar.xz`, `.tar.zst`, `.7z`, `.cpio`, `.xar`.
   - Extracts safely with **Zip-Slip path traversal protection** (rejecting `..` components and symlinks escaping destination root), auto-creates a containing folder when an archive has `> 1` root entry, displays a compact Harmony progress sheet with Cancel, and supports Atlas right-click *"Compress..."* (`.zip` / `.tar.zst`).
2. **Disk Utility (`Applications/DiskUtility.app`):**
   - Wraps `CoreServices/diskarbitrationd` + `Frameworks/DiskArbitration` + `diskutil` (`P8-FS-2`), plus `CoreServices/DiskImageMounter` for `.dmg`/`.iso` attach/detach.
   - Displays physical disks, partitions, APFS/HFS+/FAT32/ExFAT/VirtIOFS mounts, capacity bar (Eden Sage / Amber / Crimson thresholds), Mount/Unmount/Eject, First Aid (`fsck`), and Erase (confirmation sheet + `authd` privilege elevation for destructive ops).
3. **Screenshot (`Applications/Screenshot.app` + `SysApps/grabscr.m` upgrade):**
   - Upgrades `SysApps/grabscr.m:1-102` into a dual-mode tool: CLI (`grabscr`) preserves full backwards compatibility for automated tests, while `Screenshot.app` (`Cmd+Shift+3/4/5`) presents a compact floating Harmony bottom HUD toolbar: Capture Entire Screen (`CGDisplayCreateImage`), Capture Selected Window (`CGWindowListCreateImage`, `P8-APP-3`), Capture Selected Region (crosshair marquee overlay), 5 s / 10 s timer, Save to Desktop/Pictures or Copy to `NSPasteboard` (`pboard`), and Show/Hide Cursor.
4. **Calculator (`Applications/Calculator.app`):**
   - Powered by **`mpdecimal 4.0.1` (`BSD-2-Clause`)** in `contrib/mpdecimal/` (exact IEEE 754-2008 decimal floating-point — eliminates `0.1 + 0.2 = 0.30000000000000004` binary float artifacts) + **`tinyexpr 1.1.1` (`Zlib`)** for expression/scientific parsing.
   - Three toggleable Harmony modes: **Basic**, **Scientific** (trig/log/powers/constants), and **Programmer** (64-bit `HEX`/`DEC`/`OCT`/`BIN`, bitwise ops, bit-toggle strip) + scrollable tape history.
5. **Console (`Applications/Console.app`):**
   - Connects directly to **`CoreServices/logd`** (`src/engine.den`, `engine_dump_ring`) and `libsystem_trace`/`os_log` stream via read-only XPC/socket subscription.
   - Virtualized `NSTableView` (`100,000` ring entries in `< 55 MB` RSS) with subsystem/category/process/level (`Fault`/`Error`/`Default`/`Info`/`Debug`) filter pills, pause/resume streaming, live search, and `.log`/JSON export.

### 3.7 Optional Phase 9+ Personal Information Apps (Deferred / Future Scope)
> **Scope Boundary:** Explicitly **deferred to Phase 9+** (`P9-PIM-*`). Not part of `P8-APPS-*`. Listed here solely to lock permissive upstream selections early and prevent GPL drift.

- **Calendar (`Calendar.app`):** `libical 4.1` (`https://github.com/libical/libical`, dual-licensed `MPL-2.0 OR LGPL-2.1-only` — select **`MPL-2.0`**; exclude GPL-2.0 `vzic` host build helper) for RFC 5545 iCalendar + RRULE recurrence expansion, CalDAV (RFC 4791) over `P8-NET-4` `NSURLSession`, local SQLite WAL cache (`contrib/sqlite3`).
- **Contacts (`Contacts.app`):** vCard 3.0/4.0 (RFC 6350) + CardDAV (RFC 6352) over `NSURLSession`, stored in SQLite WAL with FTS5 prefix search (shared with `Beacon`).
- **Mail (`Mail.app`):** IMAP4rev2 (RFC 9051) / SMTP (RFC 5321) / JMAP (RFC 8620) over `P8-NET-4` `Network.framework` TLS + `NSURLSession`; MIME parsing via `gmime` (**REJECT — LGPL**) → instead use **in-house RFC 5322/2045 MIME parser or `libetpan` (`BSD-3-Clause`)** + `WebKit` (`P8-WEB-2`) sandboxed HTML rendering with remote-image blocking + SQLite FTS5 mail store.

---

## 4. Upstream Dependency & SPDX License Audit Table

All dependencies below are strictly permissive (**zero GPL/AGPL**), verified against `Libraries/` and `contrib/` to prevent duplicate vendoring, and build cleanly for both `arm64` and `amd64`.

| Component | Upstream Repo | Version | SPDX License | GPL / AGPL? | Duplicate Check (`Libraries/` & `contrib/`) | Dual-Arch (`arm64` + `amd64`) Build Notes |
| :--- | :--- | :---: | :---: | :---: | :--- | :--- |
| **`libvterm`** (Terminal VT engine) | `https://www.leonerd.org.uk/code/libvterm/` | `0.3.3` | `MIT` | **No** | Not present in `Libraries/` or `contrib/`. **Replaces GPLv2+/v3+ `SysApps/EdenTerminal/third_party/gnustep-prompt/`.** | Pure C99, zero external deps; single `Makefile` compiles 11 `.c` files directly with EdenOS Clang (`-arch arm64` / `-arch x86_64`). |
| **`md4c`** (Markdown parser for TextEdit & QuickLook) | `https://github.com/mity/md4c` | `0.5.2` | `MIT` | **No** | Not present in `Libraries/` or `contrib/`. | Pure C99, 2 source files (`md4c.c`, `md4c.h`), zero deps; compiles cleanly on both `arm64` and `amd64`. |
| **`mpdecimal`** (`libmpdec` exact decimal math for Calculator & Beacon) | `https://www.bytereef.org/mpdecimal/` | `4.0.1` | `BSD-2-Clause` | **No** | Not present in `Libraries/` or `contrib/`. | Pure C99; uses native `__uint128_t` (`CONFIG_64`) on both `arm64` and `amd64` with zero assembly required. |
| **`tinyexpr`** (Expression parser for Beacon & Calculator) | `https://github.com/codeplea/tinyexpr` | `1.1.1` | `Zlib` | **No** | Not present in `Libraries/` or `contrib/`. | Pure ANSI C, 2 files (`tinyexpr.c`, `tinyexpr.h`), links only `libm`; zero arch-specific code. |
| **`libarchive`** (Archive Utility & QuickLook archive preview) | `https://github.com/libarchive/libarchive` | `3.7.4` | `BSD-2-Clause` | **No** | **ALREADY IN-TREE** at `contrib/libarchive/` (`archive.h:39,144`). **Link existing; do NOT re-vendor.** | Already cross-built in-tree with `Libraries/zlib` & `Libraries/liblzma` for both arches. |
| **`PDFium`** (Preview & QuickLook PDF) | `https://pdfium.googlesource.com/pdfium` | `P8-IMG-1` pin | `BSD-3-Clause` / `Apache-2.0` | **No** | **Owned by `P8-IMG-1`** (`contrib/pdfium/`, `Frameworks/PDFKit/`). **Consume via `PDFKit`; do NOT re-vendor.** | Dual-arch build handled by `P8-IMG-1`/`P8-IMG-2`. |
| **`PlutoSVG` + `@phosphor-icons/core`** (Icons) | `https://github.com/sammycage/plutosvg` / `https://github.com/phosphor-icons/core` | `0.0.8` / `2.1.1` | `MIT` | **No** | **ALREADY IN-TREE** (`Libraries/PlutoSVG/`, `P8-HARM-1`). **Reuse via `CoreUI`; do NOT re-vendor.** | Already dual-arch in `P8-HARM-1`. |
| **`SQLite3`** (Versions DB, Beacon FTS5) | `https://www.sqlite.org/` | In-tree | `blessing` (Public Domain) | **No** | **ALREADY IN-TREE** at `contrib/sqlite3/`. **Link existing; do NOT re-vendor.** | Already dual-arch in-tree. |
| **`ICU`** (UAX #29 graphemes for Terminal) | `https://github.com/unicode-org/icu` | `78.3` | `Unicode-3.0` | **No** | **ALREADY IN-TREE** at `Libraries/ICU/`. **Link existing; do NOT re-vendor.** | Already dual-arch in-tree. |
| **`lcms2`** (ColorSync ICC for Preview) | `https://github.com/mm2/Little-CMS` | In-tree | `MIT` | **No** | **ALREADY IN-TREE** at `contrib/lcms2/`. **Consume via `ColorSync`; do NOT re-vendor.** | Already dual-arch in-tree (`P8-UX-1`). |
| **`libghostty-vt`** *(Optional future VT upgrade)* | `https://github.com/ghostty-org/ghostty` | `1.0.2` | `MIT` | **No** | Not present; optional Phase 9 backend swap behind `EdenVTEngine`. | Requires Zig `0.17` host toolchain (`-Dtarget=aarch64-macos` / `x86_64-macos`). Deferred until Zig is in CLT. |
| **`libical`** *(Deferred Phase 9+ Calendar)* | `https://github.com/libical/libical` | `4.1` | `MPL-2.0` (dual w/ LGPL-2.1; select `MPL-2.0`) | **No** (exclude `vzic` build tool) | Not present; deferred to `P9-PIM`. | Standard C99/CMake; disable `vzic` and link system `ICU` + `zoneinfo`. |

**Mandatory License Remediation Item:** Delete `SysApps/EdenTerminal/` (GPLv2+/GPLv3+ GNUstep Prompt) upon landing `P8-APPS-2` (`Applications/Terminal.app` over `libvterm 0.3.3` MIT).

---

## 5. Phased, File-Disjoint Rollout Plan (`P8-APPS-1`..`P8-APPS-7`)

This rollout strictly separates **backend plumbing** (`P8-APPS-1`, `P8-APPS-2`, `P8-APPS-3`) from **app UI & polish** (`P8-APPS-4`..`P8-APPS-7`), and maintains **zero file-path overlap** with active Phase 8 tracks (`P8-FONT`, `P8-GPU`, `P8-SUI`, `P8-MEDIA`, `P8-WEB`, `P8-UX`, `P8-NET`, `P8-FS`, `P8-DEV`, `P8-DSK`, `P8-HARM`, `P8-HW`, `P8-IMG`, `P8-APP`, `P8-SEC`, `P8-VIRT`).

### 5.1 Milestone Sequence & Disjoint File Ownership

| Milestone | Layer | Scope & Deliverables | Exclusive Owned Paths (Zero Overlap w/ Other `P8-*`) | Upstream Dependencies |
| :--- | :---: | :--- | :--- | :--- |
| **`P8-APPS-1`** | **Backend Plumbing** | Fix `NSDocumentController.m` bugs (`L196,210,227`), complete `NSDocument.m` atomic save/autosave/`NSFileVersion`, add `NSWindowRestoration`, complete `NSAttributedString.m` data/RTF/Markdown loaders, unify `LSRegistry.c` `LSHandlerRank` + `UniformTypeIdentifiers` table, vendor `contrib/md4c/`, `contrib/mpdecimal/`, `contrib/tinyexpr/`. | `Frameworks/AppKit/{NSDocument.*,NSDocumentController.*,NSWindowRestoration.*,NSFileVersion.*,NSAttributedString.m}` *(sequenced after `P8-HARM-2`)*, `Frameworks/CoreServices/LaunchServices/LSRegistry.c`, `contrib/{md4c,mpdecimal,tinyexpr}/**`, `tools/tests/HB-P8-APPS-1.sh` | `P8-HARM-1`, `P8-HARM-2` |
| **`P8-APPS-2`** | **Backend + Core App** | Vendor `contrib/libvterm/` (`0.3.3` MIT); build `EdenVTEngine` (ICU UAX #29 graphemes, OSC-52/8/133, DEC 2026, Kitty keyboard); build `Applications/Terminal.app` (event-driven `kqueue`/`dispatch_source` PTY + `O2GlyphCache` renderer + Harmony Modern/Classic themes); **retire GPL `SysApps/EdenTerminal/`**. | `contrib/libvterm/**`, `Applications/Terminal/**`, removal of `SysApps/EdenTerminal/**`, `tools/tests/HB-P8-APPS-2.sh` | `P8-FONT-1`, `P8-HARM-2` |
| **`P8-APPS-3`** | **Backend Plumbing** | Build `Frameworks/QuickLookThumbnailing/**`, `Frameworks/QuickLookUI/**`, and out-of-process XPC daemon `Services/quicklookd/**` (PDF via `PDFKit`, Images via `ImageIO`+`ColorSync`, SVG via `PlutoSVG`, Text/Markdown via `md4c`, Archives via `libarchive`, LRU disk cache). | `Frameworks/QuickLookThumbnailing/**`, `Frameworks/QuickLookUI/**`, `Services/quicklookd/**`, `tools/tests/HB-P8-APPS-3.sh` | `P8-APP-2`, `P8-IMG-1`, `P8-IMG-2`, `P8-UX-1`, `P8-APPS-1` |
| **`P8-APPS-4`** | **UI App** | Build `Applications/Preview.app` (PDF/Image/SVG viewer, sidebar thumbnails, PDF text search, non-destructive annotations, export) + wire Spacebar `QLPreviewPanel` & thumbnails into `Atlas` (`CoreServices/Filer/FLBrowserController.m` — sequenced after `P8-HARM-3`). | `Applications/Preview/**`, targeted Spacebar hook in `CoreServices/Filer/FLBrowserController.m` *(post-`P8-HARM-3`)*, `tools/tests/HB-P8-APPS-4.sh` | `P8-APPS-3`, `P8-HARM-3` |
| **`P8-APPS-5`** | **UI Apps** | Build `Applications/Pulse.app` (System Monitor over XNU `libproc`/`host_statistics64`/`mach_vm_region`/`IOKit`) + `Applications/Console.app` (live virtualized viewer over `CoreServices/logd`). | `Applications/Pulse/**`, `Applications/Console/**`, `tools/tests/HB-P8-APPS-5.sh` | `P8-HARM-2`, `P8-GPU-1` (optional GPU stat) |
| **`P8-APPS-6`** | **UI App (Shell Overlay)** | Build `CoreServices/Beacon/**` (`< 50 ms` `Cmd+Space` floating launcher/search over `P8-FS-4` `mds` FTS5 + `LaunchServices` + `mpdecimal`/`tinyexpr` inline math + `QLPreviewView` split-pane) + add Beacon magnifier trigger in `SystemUIServer` *(post-`P8-HARM-4`)*. | `CoreServices/Beacon/**`, targeted menu-item hook in `CoreServices/SystemUIServer/SystemUIServer.m` *(post-`P8-HARM-4`)*, `tools/tests/HB-P8-APPS-6.sh` | `P8-FS-4`, `P8-APPS-1`, `P8-APPS-3`, `P8-HARM-4` |
| **`P8-APPS-7`** | **UI Apps (Utilities)** | Build `Applications/TextEdit.app` (Plain/RTF/Markdown + Notes folder + `NSDocument` autosave/versions), `Applications/ArchiveUtility.app` (`libarchive` + Zip-Slip guard), `Applications/DiskUtility.app` (`DiskArbitration`/`diskutil`), `Applications/Calculator.app` (`mpdecimal` Basic/Sci/Prog), `Applications/Screenshot.app` (Harmony HUD over `grabscr` + `CGWindowListCreateImage`), and retire legacy `SysApps/Prefs/`. | `Applications/{TextEdit,ArchiveUtility,DiskUtility,Calculator,Screenshot}/**`, `SysApps/grabscr.m`, removal of `SysApps/Prefs/**`, `tools/tests/HB-P8-APPS-7.sh` | `P8-APPS-1`, `P8-FS-2`, `P8-APP-3`, `P8-HARM-2` |

### 5.2 Dual-Arch Functional & Visual Verification Gates (Non-Negotiable)
Every `P8-APPS-N` build slot must pass **all** gates below on both **`arm64` (HVF)** and **`amd64` (TCG)** before reporting PASS (`FAILS=0`, `0` kernel panics, `0` CrashReporter corpses):

1. **Automated Functional Headless Tests (`tools/tests/HB-P8-APPS-N.sh`):**
   - `P8-APPS-1`: `NSDocument` atomic save/autosave/version restore, `hasEditedDocuments` index-0 regression test, `LSRegistry` `LSHandlerRank` precedence, `md4c` GFM parse, `mpdecimal` exact `0.1 + 0.2 == 0.3`.
   - `P8-APPS-2`: PTY round-trip (`ls`, `vim`, `htop` SGR TrueColor, astral emoji ZWJ clusters, OSC-52/8/133, Kitty keyboard), **idle CPU check `< 0.5%` over 5 s** (verifying zero 50 Hz polling), `Terminal` idle RSS `< 24 MB`, and `grep` verification that zero GPL files remain in `SysApps/EdenTerminal`.
   - `P8-APPS-3`: `quicklookd` XPC thumbnail generation for PDF, PNG, SVG, Markdown, and `.tar.zst`; crash-isolation test (killing worker respawns cleanly without crashing caller).
   - `P8-APPS-4`: `Preview.app` opens multi-page PDF + ICC-tagged PNG + SVG, searches PDF text, exports annotated PDF; Atlas Spacebar opens `QLPreviewPanel`.
   - `P8-APPS-5`: `Pulse.app` enumerates all PIDs via `proc_pidinfo`, displays non-zero CPU/RAM deltas, safely sends `SIGTERM` to a test child; `Console.app` streams live `os_log` messages from `logd`.
   - `P8-APPS-6`: `Beacon` cold/warm `Cmd+Space` latency `< 50 ms`, returns `Terminal.app` on `"term"`, evaluates `"sqrt(144) + 0.1 + 0.2"` → `"12.3"`, returns `mds` FTS5 document hit with live `QLPreviewView`.
   - `P8-APPS-7`: `TextEdit` autosave + reload; `ArchiveUtility` compresses & extracts `.zip`/`.tar.zst` and rejects Zip-Slip `../evil`; `DiskUtility` lists mounted volumes; `Calculator` passes Basic/Sci/Programmer assertions; `Screenshot` captures full/window/region PNG.
2. **2x Retina Light & Dark (Harmony Modern + Classic) Visual Inspection Gate:**
   - Boot QEMU on both `arm64` (HVF) and `amd64` (TCG), capture `2x` Retina QMP PNG screenshots for **all 4 theme permutations**:
     1. **Harmony Modern — Light** (`#F6F5F1` ground, `#1F7A63` Sage accent, backdrop blur OFF)
     2. **Harmony Modern — Dark** (`#141716` ground, `#34B391` Sage accent, backdrop blur OFF)
     3. **Harmony Classic — Light**
     4. **Harmony Classic — Dark**
   - Visually inspect every screenshot against Harmony standards: crisp Retina typography, Phosphor vector icons (zero blurry bitmaps), zero clipping/overlap, zero Apple logos/app icons/SF Symbols artwork (round red/yellow/green window buttons are allowed in Modern and Classic), and at least **2 critique-and-fix passes** on any UI defect before sign-off.
3. **Resource & License Audit Gate:**
   - Measure idle RSS (`ps -o rss=`) and 5-second idle CPU (`%cpu == 0.0`) for each launched app against the Section 2.2 budget table.
   - Verify `SPDX-License-Identifier` headers and zero GPL/AGPL symbols across all new `contrib/` and `Applications/` targets.
