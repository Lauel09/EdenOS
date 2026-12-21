# Hard Blockers (For Smarter Models)

Updated: 2026-12-21 (`main` @ `2787a72cc`).
Remove items once committed and verified on `main` (dual-arch `arm64` + `amd64` unless noted).

## P0 — Urgent Infrastructure
- **`P8-IMG-3` — Finish `ImageIO.framework` Codecs (`perf.jpeg_idct_thumbnail`) & Dual-Arch Gate:**
  - **Current state (uncommitted in working tree):** Host macOS reference **24/24 PASS**; `arm64` guest **23/24 PASS** (`crash_corpses=0`, binary hygiene clean). All codec/EXIF/IPTC/XMP/WebP/AVIF/EXR fixes are already in place across `Frameworks/ImageIO/{CGImageAnimation.m,CGImageDestination.m,CGImageSource.m,Makefile,IIOCodecs.{h,m},IIOExifParser.{h,m},IIOIptcParser.{h,m},IIOXmpMetadata.{h,m}}`, `Frameworks/Onyx2D/Makefile`, `contrib/{libavif,libwebp,tinyexr}/`, `tools/build-imageio-codecs.sh`, and `tools/tests/HB-P8-IMG-3-*`.
  - **Only remaining failure:** `perf.jpeg_idct_thumbnail` (`thumb=192x256`, `full=123.0ms`, `thumb=59.3ms`, `speedup=2.08x` vs required `>= 4.0x`).
  - **Root-cause hint:** `tools/build-imageio-codecs.sh` builds `BSD/lib/libjpeg` (`libjpeg-turbo`) with `-DWITH_SIMD=OFF` (so `sysroot/usr/lib/libjpeg.a` has no `jsimd_*` symbols, unlike `Onyx2D`'s SIMD `libjpeg.a`). Profile where the 59ms goes inside `_iio_jpeg_decode_idct_thumbnail` / `CGImageSourceCreateThumbnailAtIndex` and enable SIMD (`-DWITH_SIMD=ON` or reuse SIMD `libjpeg`) / optimize the thumbnail path so speedup hits `>= 4.0x`.
  - **Gate:** `SKIP_UPSTREAM=1 sh tools/tests/HB-P8-IMG-3-imageio-codecs-gate.sh --arch both` (`arm64` + `amd64`, 24/24 PASS, `crash_corpses=0`).
- **`P0-INFRA-QEMU-MCP` — Integrate `EarzuChan/EarzuQemuMcp` for Agent-Driven Interactive GUI Testing:**
  - **Why:** Scripted QMP gates missed `P0-DESK-1..4` (triangle cursor, blurry scaling, dead drags, click-to-crash apps). `EarzuChan/EarzuQemuMcp` (MIT, fork of `0xmortuex/qemu-mcp`) provides pixel-accurate `qemu_click`, interpolated `qemu_drag`, `qemu_scroll`, `qemu_screenshot` (PNG/JPEG crop+scale + `wait_stable`), `qemu_wait_serial`/`qemu_serial`, and `qemu_qmp`.
  - **Required Work & Gate:** Follow `Docs/fleet/notes/qemu-mcp-integration.md` — install `earzu-qemu-mcp` in an isolated tool env, wire it into Antigravity (`agy`) / fleet MCP config, add a `tools/qemu/eden-desktop.sh` helper outputting exact `qemu_boot` args (`auto_tablet=false` with EdenOS `virtio-tablet-pci`, `max_runtime_s` guard) for both `arm64` HVF and `amd64`, and pass an end-to-end interactive boot → screenshot → click → drag → serial-check → clean-stop smoke test.

## Open — Upstream-First Cleanup Debt
- **`CLEANUP-upstream-opengl` (Upstream-first refactor):** Replace custom GL 3.3 software rasterizer (`Frameworks/OpenGL/glstubs.c`) with clean, reusable **Mesa (`zink` over existing Vulkan 1.3 + SwiftShader, or `llvmpipe`) / ANGLE** behind Apple `OpenGL.framework` ABI (`arm64` + `amd64`, Alacritty + GL gates green).
- **`CLEANUP-upstream-auth-dir` (Upstream-first refactor):** Replace hand-rolled `Frameworks/{Kerberos,GSS,LDAP}` (`kerberos_krb5.c`, `gss_core.c`, `ber.c`, `ldap.c`) with upstream **Heimdal** + **OpenLDAP** behind exact Apple `.tbd` ABI (`arm64` + `amd64`, unmodified Homebrew `curl` + KDC/LDAP gates green).
- **`CLEANUP-upstream-webkit` (Upstream-first refactor):** Replace hand-rolled `Frameworks/WebKit/{WKHTMLDOM,WKLayoutRender,WKJSBridge}.m` with a real upstream web engine backend behind Apple `WKWebView` ABI (`arm64` + `amd64`).
- **`CLEANUP-upstream-math-media-dedup` (Upstream-first refactor):** Back `Frameworks/Accelerate` with **OpenBLAS** + **PocketFFT/KissFFT**, back `AudioToolbox`/`CoreMedia`/`AVFoundation` codecs with Apple Apache-2.0 `macosforge/alac` + **FFmpeg**, and deduplicate `Frameworks/CoreText/{libxml2,libiconv}` to link shared `Libraries/{libxml2,libiconv}` (`arm64` + `amd64`).

## Maintenance
- **Upstream-first replacement debt (see `ROADMAP.md`):** Never accept new from-scratch reimplementations of commodity protocols/engines/codecs.
- **Live-sysroot R1–R9 refresh:** Periodically refresh `../build/sysroot-arm64-good` (and `amd64` baseline) after major kernel/core-lib promotions so warm-boot regression gates stay current.
- **`git push origin main`:** Push accumulated local commits whenever network/host permissions are available.

## Recently Closed (2026-12-17 → 2026-12-21, verified on `main`)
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
