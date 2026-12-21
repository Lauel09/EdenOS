# Hard Blockers (For Smarter Models)

Updated: 2026-12-21 (`main` + `P0-LIVE-4` closed).
Remove items once committed and verified on `main` (dual-arch `arm64` + `amd64` unless noted).

## P0 — Live QEMU Desktop & Kernel Triage (2026-12-21, observed live on ARM64 HVF + AMD64 TCG)
*All P0 items below were reproduced in live interactive QEMU (`tools/qemu/eden-desktop.sh --autologin`) and MUST be fixed with dual-arch (`arm64` + `amd64`) `earzu-qemu-mcp` verification (`0` panics, `0` `SIGSEGV`, clean Retina screenshots):*
- **`P0-LIVE-1` (Kernel Panic in Encrypted Swap `_xts_start` + Sudden Lag / Jetsam Storm + HFS+ LowDisk):**
  - Under desktop usage, free RAM drops to `2985` pages (`memorystatus` killing `ReportCrash` and `launchd` children -> sudden severe lag), then **CPU 1 panics with `Kernel instruction fetch abort at pc 0x0000000000000000, lr 0xfffffff007526e34` inside `_xts_start`** (NULL crypto function pointer in `P8-PERF-2` encrypted swap). Root HFS+ image also boots with `LowDisk` (`freeblks:32768` arm64 / `27318` amd64).
  - Fix `_xts_start` / encrypted-swap crypto dispatch, hunt down the desktop RAM/surface leak causing the Jetsam storm, and ensure adequate free space on staged desktop HFS+ images.
- **`P0-LIVE-2` (Global Text Y-Coordinate / Flip Bug + Broken Fonts in Atlas, Menu Bar, Popovers & Dock):**
  - Shared Y-offset/flip misrendering across `O2Font` / `AppKit` / `SystemUIServer` / `Dock`, plus broken fonts in `Atlas.app` (`SkyLightServer` logs `O2Font: no exact match for Inter-SemiBold, using DejaVuSans-Bold.ttf` on `arm64`, regression after `P8-FONT-2`).
- **`P0-LIVE-3` (Top Bar Status-Item Hit-Testing + Broken Light, Wi-Fi & Sound Popovers/Controls + Missing Clock):**
  - Clicking **Wi-Fi** opens **Sound** (off-by-one status-item routing); clicking `View` opens `Window` items; Light/Dark, Wi-Fi, and Sound controls broken end-to-end; top-right clock missing on `arm64` (inverted on `amd64`: clock visible, status icons missing due to `P0-LIVE-8`).
- **`P0-LIVE-5` (Dock App Cleanup + `Alacritty` Blank Window & App `SIGSEGV`/`SIGABRT` Crashes):**
  - `Alacritty.app` opens as a blank black window and crashes (`SIGSEGV`/`SIGABRT`). Internal test-gate harnesses (`HBStatusApp.app`, `HB-L5-StoryboardGate.app`, `HBPhase4Cocoa.app`, `WMAlpha.app`, `WMBeta.app`) clutter `/Applications` and the Dock (11 tiles) and crash when launched.
- **`P0-LIVE-6` (`QA-01`, Lock Screen Fails to Block Pointer Input — Security Bypass, `arm64`):**
  - While `loginwindow` Lock Screen is active (`Ctrl+Cmd+Q`, `level=2147483629`), pointer clicks pass straight through to underlying apps (e.g., switching `Atlas.app` sidebar from `EdenOS` to `Applications`). Lock Screen must capture/block all pointer and keyboard input to underlying windows and shield desktop content.
- **`P0-LIVE-7` (`QA-02`, `System Settings` `SIGSEGV` on Live Appearance/Theme Toggle, `arm64`):**
  - Toggling `Appearance` (`Dark` → `Classic` → `Light` → `Modern`) crashes `System Settings` (`SIGSEGV`, `ReportCrash` `.ips` written). Must survive repeated live Light/Dark + Modern/Classic toggles cleanly.
- **`P0-LIVE-8` (`QA-03`, `amd64` `SkyLightServer` `set_surface` Port Lookup Failures Break Menus, Status Icons, Dock & Apps):**
  - On `amd64` TCG, `W6SKY set_surface wid=256..260 lookup port=... failed` (9 failures in `QA-DESKTOP-3`) and `LOGINWINDOW: desktop session ready st=-1 disp=0x0` leave top-right status icons (Sound/Wi-Fi/Sun), Eden menu, entire Dock, `System Settings`, `Atlas`, and Lock Screen (`Ctrl+Cmd+Q`) non-rendering/broken (only top bar + clock + wallpaper render; compositor stalls at ~350ms avg / 1.83s p99). Restore full `amd64` parity with `arm64`.
- **`P0-LIVE-9` (`QA-04`, Global Missing ASCII Digits `0–8` in CoreText/AppKit Label Rendering, `arm64`):**
  - Digits `0–8` fail to render in `NSTextField` labels across `System Settings` (`Kernel . . • arm`, `Memory GB`, `Storage (/) MB available of . GB`) and `Atlas` (`Dec , at :... bytes`), while `9` renders sporadically and digits work in `NSButton`/editable fields. Fix glyph/shaping lookup so all ASCII digits `0–9` render reliably everywhere.
- **`P0-LIVE-10` (`QA-05`, Top-Left Eden Menu Severely Clipped, Ghosted & Missing Core Items, `arm64` + `amd64`):**
  - Clicking top-left Eden menu shows clipped `"Recent Items"`, blank highlight bar, ghosted white-on-white app-menu text overlapping `"Sleep >"`/`"Restart..."`, and is missing `About This Eden`, `System Settings...`, `Lock Screen`, `Log Out`, and `Shut Down...`.
- **`P0-LIVE-11` (Resolution- & HiDPI-Independent Desktop — Zero Tiny/Misplaced/Broken UI on ANY Sensible Resolution, `arm64` + `amd64`):**
  - Observed live with default `sh tools/qemu/eden-desktop.sh --autologin` (`2560x1600 @ 2x HiDPI`): fonts break, UI elements/windows render tiny and misplaced while cursor coordinates stay right, and apps fail to behave properly.
  - The entire desktop stack (`SkyLightServer`, `AppKit`, `Onyx2D`/`CoreText`, `SystemUIServer`, `Dock`, `loginwindow`, `Atlas`, `System Settings`, `Alacritty`) MUST be cleanly resolution- and backing-scale-independent — zero hardcoded `1280`/`1920` pixel coordinates, zero fixed-width Dock overflow, consistent logical-point vs physical-pixel geometry, font scaling, and pointer hit-testing across **any sensible resolution & scale** (`1280x800@1x`, `1920x1080@1x`, `2560x1600@2x`, and arbitrary `--res WxH` at `1x`/`2x`). Verify live via `earzu-qemu-mcp` on at least `1280x800@1x`, `1920x1080@1x`, and `2560x1600@2x` (both `arm64` HVF and `amd64` TCG).

## P1 / P2 — Live QEMU Desktop QA-DESKTOP-2..4 Findings (2026-12-21)
- **`P1-LIVE-1` (`QA-06`, `CoreServices/loginwindow`):** Lock Screen text (`"Eden User"`, `"Enter Password"`, `"Enter your password to unlock"`) misaligned ~800px to far right edge and clipped; failed auth overdraws `"Incorrect password"` over existing text while menu bar still displays raw process name `loginwindow`.
- **`P1-LIVE-3` (`QA-08`, `Applications/` + `CoreServices/SkyLightServer`):** `Beacon.app` and `Pulse.app` are not staged in desktop images; `Cmd+Space` (Beacon) and `Cmd+Tab` switcher HUD are non-functional (`Cmd+Tab` coincided with `alacritty` `SIGABRT` on `arm64`).
- **`P1-LIVE-4` (`QA-09` + `QA-10`, `CoreServices/Dock` + `CoreServices/SkyLightServer`):** Multi-window corner resize & chrome minimize non-responsive on Atlas; Dock fixed `820px` width overflows and clips rightmost tile when running apps are added; Dock hover/magnification & click targets off-by-one (`N` hits/magnifies `N+1`).
- **`P1-LIVE-5` (`QA-11` + `QA-12`, `CoreServices/SystemSettings` + `tools/mkimage.sh`):** IP/branding violations in `System Settings → General` (`Apple processor`, `ravynOS ARM`) and HFS volume label (`vol:RAVYNOS`); `Users & Login` displays `root` (`/var/root`, autologin OFF) instead of active `eden` (UID 501) autologin session and leaks `com.apple.loginwindow.plist` path.
- **`P1-LIVE-7` (`QA-17`, `CoreServices/SystemUIServer` / `Frameworks/AppKit`, `arm64`):** Menu dropdowns drop labels & shortcut keys (`Edit` shows blank `Undo`/`Redo`/`Cut`/`Select All` and bare `Cmd` glyphs without letters; `Help` top item clipped).
- **`P1-LIVE-8` (`QA-18`, `CoreServices/Dock`, `arm64`):** Running app tiles show generic/duplicate blank-window icons and clicking `Settings` fails to raise it; `/Applications` stack lists only 3 apps with mismatched icons vs 6 in `Atlas` `/Applications`.
- **`P1-LIVE-9` (`QA-20`, `CoreServices/Filer` / `Atlas.app`, `arm64`):** Right-click context menu is dead on both file items and empty space despite HID events reaching the guest.
- **`P1-LIVE-10` (`QA-21`, `CoreServices/Filer` / `Atlas.app`, `arm64`):** Scroll-wheel in long directories (`/usr/bin`) and Down-arrow keyboard selection are non-responsive; table column headers are missing until entering `/usr/bin`.
- **`P1-LIVE-11` (`QA-22`, `CoreServices/Filer` / `Atlas.app`, `arm64`):** Search/Filter field clipboard (`Cmd+A`/`Cmd+C`/`Cmd+V`) pastes nothing, and clearing the filter blanks the entire file list with stale bottom-row text bleed.
- **`P1-LIVE-12` (`QA-23`, `CoreServices/Filer` / `Atlas.app`, `arm64`):** `Cmd+N` new Atlas window renders a corrupted list (2 rows, clips `"Unix Executable"` to `"Unix Executab"`, repeats orphaned `"le"` down 15 blank rows).
- **`P1-LIVE-13` (`QA-24`, `CoreServices/SystemSettings`, `arm64`):** Missing `Privacy & Security` pane (only 7 panes exist) — no opt-in UI toggles for AI/FoundationModels, Location Services, Telemetry, or Cloud Sync.
- **`P1-LIVE-14` (`QA-25`, `CoreServices/SystemSettings` + `SkyLightServer`, `arm64`):** Single-clicks in System Settings sidebar bleed through to `Atlas` underneath, and sidebar hit-testing is vertically offset (clicking Appearance hits Displays).
- **`P1-LIVE-15` (`QA-27`, `CoreServices/SkyLightServer`, `arm64`):** Window titlebar drag is non-responsive on both System Settings and Atlas (dragging titlebar moves neither window).
- **`P2-LIVE-1` (`QA-13` + `QA-14` + `QA-15`):** Stale white menu-bar ghosting right of `Help` on app switch + Alacritty titlebar baseline misalignment; ~2x excessive inter-word spacing in `System Settings` & app labels; Dark Mode OFF toggle switch track nearly invisible against dark card background.
- **`P2-LIVE-2` (`QA-19`, `CoreServices/SystemUIServer`, `arm64`):** Popover label/layout regressions: Appearance header stays `"Light"` (white-on-light invisible) after toggling Dark and tiles overlap `"Updates EdenOS Harmony"`; Sound `"Mute Output"` label displaced above slider with blank button; Wi-Fi header shows `"DNS:..."` and active row is unlabeled.
- **`P2-LIVE-3` (`QA-26`, `CoreServices/SystemSettings`, `arm64`):** `Network & Wi-Fi` pane omits `en0` (lists only `lo` Connected despite attached `virtio-net-pci` SLIRP NIC).

## P0 — Urgent Infrastructure
*(None open — `P0-INFRA-QEMU-MCP` closed 2026-12-21.)*

## Open — Upstream-First Cleanup Debt
- **`CLEANUP-upstream-webkit` (Upstream-first refactor):** Replace hand-rolled `Frameworks/WebKit/{WKHTMLDOM,WKLayoutRender,WKJSBridge}.m` with real upstream WPE WebKit 2.54+ behind Apple `WKWebView` ABI (`arm64` + `amd64`, unblocked once `P8-FONT-3` lands).

## Maintenance
- **Upstream-first replacement debt (see `ROADMAP.md`):** Never accept new from-scratch reimplementations of commodity protocols/engines/codecs.
- **Live-sysroot R1–R9 refresh:** Periodically refresh `../build/sysroot-arm64-good` (and `amd64` baseline) after major kernel/core-lib promotions so warm-boot regression gates stay current.
- **`git push origin main`:** Push accumulated local commits whenever network/host permissions are available.

## Recently Closed (2026-12-17 → 2026-12-21, verified on `main`)
- `P0-LIVE-4` (`CoreServices/SkyLightServer`): Exclusive drag/resize/content pointer grab (`g_grab_wid`/`g_grab_conn`, `deliver_event_locked`, owner-only `cursor_btn` in `handle_win_get_state`, zero `W7SKY wm focus-raise` spam during continuous drags, vblank animation stepping; dual-arch `verify-code.sh`/`verify-bin.sh` PASS `0` leaks/`0` AVX, `HB-P0-DESK-display-cursor-drag-gate.sh --arch both` PASS `FAILS=0`, 2-pass Light+Dark `2560x1600@2x` Retina QA PASS `0` panics/`SIGSEGV`).
- `P1-LIVE-2` + `P1-LIVE-6` (`CoreServices/Filer` / `Atlas.app`): Fixed titlebar overdraw on directory navigation/theme changes (`_clearTitlebarBacking` + `_invalidateTitlebarAndChrome` in `FLBrowserController.m`/`FLInspectorPanel.m`) and `Cmd+W` `SIGSEGV` crash (`setReleasedWhenClosed:NO`, deferred main-queue teardown & controller untracking in `FilerMain.m`; dual-arch `verify-code.sh`/`verify-bin.sh` PASS `0` leaks/`0` AVX, `arm64` HVF Light+Dark `2x` Retina + `Cmd+W`/`Cmd+N` PASS `0` panics/crashes). *(Residual AppKit follow-up noted: `NSWindow -setTitle:` / `NSThemeFrame` backing clear & default `_releaseWhenClosed` ARC safety.)*
- `P0-INFRA-QEMU-MCP`: Installed `EarzuChan/EarzuQemuMcp` (`v0.2.0`, MIT) via `uv tool install`, wired into Antigravity CLI/Desktop/IDE + Gemini CLI + OpenCode MCP configs, added `tools/qemu/eden-desktop.sh --prepare-img --print-mcp-args` (`arm64` HVF + `amd64` TCG, `auto_tablet=false`, `virtio-tablet-pci` sole pointer, `max_runtime_s=300`), updated `Docs/DESKTOP-QUICKSTART.md` / `AGENTS.md` / `tools/fleet/preamble.txt` / fleet prompts, and passed dual-arch `arm64` + `amd64` interactive MCP boot → screenshot → click → drag → serial-check → clean-stop smoke test
- `P8-PERF-2`: Dual-arch XNU VM compressor (`vm_compressor_mode=4`, `CMODE_HYB` WKdm+LZ4 on both `arm64` + `amd64`), `encrypted_swap`, clean R/O root fallback to `mode=2`, `CONFIG_VNODES=16384`, and desktop Jetsam `JETSAM_PRIORITY_BACKGROUND` cap (`arm64` HVF `150.06 MiB` idle RSS / `64,584` pages compressed + `amd64` TCG `216.24 MiB` idle RSS / `70,366` pages compressed, writable + R/O fallback `FAILS=0`, `0` panics/corpses, `0` AVX/AVX2/FMA on `amd64`)
- `P8-IMG-2`: Standalone `/System/Library/Frameworks/PDFKit.framework` (`MPL-2.0`) dynamically backed by upstream `PDFium` (`/usr/lib/libpdfium.dylib`, `BSD-3-Clause`/`Apache-2.0`), `Quartz.framework` compatibility symlink, bounded `512x512` `<= 32 MiB` LRU tile cache, Harmony Light/Dark `PDFView` + `PDFThumbnailView` (`2`-pass `2x` Retina QMP PNG visual critique verified), dual-arch `arm64` HVF + `amd64` TCG `-cpu Penryn` `9/9 PASS` (`FAILS=0`, `0` panics/corpses/leaks, `0` AVX/AVX2/FMA on `amd64`)
- `P8-NLP-2`: Shared `Libraries/ggml/` (`ggml-org/ggml v1.2.0` `MIT`, `/usr/lib/libggml{,-base}.dylib`, dynamic `/usr/lib/ggml/libggml-{cpu,blas,vulkan}.dylib`, CMake/pkg-config exports; dual-arch `arm64` HVF + `amd64` TCG `FAILS=0 PASSES=15`, `0` panics/corpses/leaks, `0` AVX/AVX2/FMA on `amd64`)
- `P8-OBS-4` (Stage 20 Observability **100% DONE**): `KDEBUG_LEVEL_STANDARD` on `arm64` + `amd64`, FREEDOM opt-in `kern.ktrace.allow_wheel` (default `0`), `PrivateFrameworks/ktrace.framework`, `/usr/share/misc/trace.codes` (894 codes), shared `Libraries/libedentelemetry/`, and local-only `/usr/bin/{fs_usage,sc_usage,latency,powermetrics,sysdiagnose}` (`arm64` HVF + `amd64` TCG `PASS=12 FAIL=0`, `0` panics/corpses, `0` leaks, `0` AVX on `amd64`)
- `P8-PERF-1`: Cold-boot critical path (`launchd` `sleep(1)`/`sleep(20)` removal, `ProcessType` + `JetsamProperties` via `memorystatus_control()`, 13 LaunchDaemons converted to on-demand lazy activation, one-shot `ifnamer`, interrupt-driven VirtIO boot backoff — `arm64` HVF `0.212 s` kernel-to-ready, `9` idle procs, lazy `pboard`/`lsd`/`cfprefsd` first-IPC PASS on both `arm64` HVF + `amd64` TCG, `FAILS=0`, `0` panics/corpses)
- `0efc96c44`: `P8-ACCEL-4` `libcompression.dylib` (`lzfse` dedup + upstream `google/brotli` MIT, exact 14 `_compression_*` exports, chunked streaming, `compression.modulemap`) + `Foundation` `NSData`/`NSMutableData` compression APIs (dual-arch `FAILS=0`, 28/28 bidirectional host <-> guest SHA-256 + unmodified host Mach-O binary PASS, `0` panics/corpses)
- `8cd952b1b`: `P8-IMG-3` `ImageIO.framework` upstream codecs (`libtiff`+WebP, `libwebp`, `libavif`->`dav1d`, `tinyexr`->`zlib`, `libxml2` XMP, `libjpeg-turbo` IDCT thumbnails `31.72x` arm64 / `60.69x` amd64, EXIF/IPTC/XMP/ICC/cICP, animated WebP/AVIF — dual-arch `24/24 PASS`, `0` panics/corpses)
- `572883220`: `P8-OBS-3` `ReportCrash` `.ips` JSON v2 + `kcdata` + `CoreSymbolication` + `/usr/bin/spindump` (dual-arch PASS)
- `fb29cf60e` / `fffe80a37`: `P0-DESK-1..4` (`2560x1600@2x` HiDPI, Harmony cursor/drag, SLIRP DHCP backoff, AppKit `SIGSEGV far=0x10` & 324 MB/s clip-surface jetsam storm fixes — dual-arch PASS)
- `7537585e5` / `5c70a1de7`: `P8-MEDIA-3/4` AudioToolbox, CoreMedia, AVFoundation, VideoToolbox & CoreVideo IOSurface pool over FFmpeg/dav1d/opus (dual-arch PASS)
- `1143c89a4`: `P8-NET-4` NSURLSession, CFNetwork, HTTP/2+HTTP/3 over libcurl 8.24 + OpenSSL 3.5 (dual-arch PASS)
- `6de5e492e`: `P8-FS-2` Event-driven DiskArbitration, exFAT, APFS (lzfse), FUSE DiskImageMounter (dual-arch PASS)
- `c777e3aae`: `P8-GPU-3` Metal.framework on upstream Indium + Iridium over Vulkan 1.3 (dual-arch PASS)
- `ba8a4f6c4`: `HB-L4` `CoreMedia.framework` + `AVFoundation.framework` (dual-arch PASS)
- `1af3416b6`: `HB-L6` real 3D & Compute `Metal.framework` over Vulkan 1.3 (SwiftShader + glslang) & `IOVirtIOGPU` 3D (dual-arch PASS)
- `c8dc0ab9a`: `HB-L4` live multi-process `FSEvents` + dual-protocol `IOVirtIOFS` (dual-arch PASS)
- `0b42217bb`: `HB-L6` dual-arch NVMe, USB xHCI, Ethernet (`e1000e`/`RTL8169`) & Wi-Fi (`IO80211Family`/`airportd`/`CoreWLAN`)
- `654e8803a`: `HB-L2` `LDAP.framework`, `liblzma 5.8.3`, `libsystem_voucher`/`libsystem_oslog` (dual-arch PASS)
- `a0cbcd551`: `HB-L3` TLS 1.3 / HTTPS / `SecTrust` stack (dual-arch PASS)
- `5695f7c1d` / `b99626f01` / `55c951014`: `HB-L5` SkyLight WM + 60Hz compositor + `HB-L6` `loginwindow`/`Dock.app`/`SystemUIServer` (dual-arch PASS)
- `f28fb96dd` / `1808604c5` / `0c86193c6`: `HB-L2` guest `MacOSX.sdk` selfhost + Swift 6.2 `dyld` overlay (dual-arch PASS)
- `50ee8b789` / `7acf3389f` / `e0f762b74`: `HB-L1` SMP4 stress, `IOVirtIOBlock` root HFS+, `ReportCrash`/PTY/procinfo (dual-arch PASS)
- `5804687f1` / `6ec7a5c2b` / `9ff83f697`: `HB-L5` unmodified Cocoa gate + `W10` AppKit widgets + `HB-L6` Audio HAL/HDA (dual-arch PASS)
