# Hard Blockers (For Smarter Models)

Updated: 2026-12-19 (`main` @ `ba8a4f6c4`, 90% overall in `../fleet/phase-status.py`).
Remove items once committed and verified on `main` (dual-arch `arm64` + `amd64` unless noted).

## Open — Active in Parallel Neon Pool
- **`HB-L5-storyboard-autolayout-calayer` (Slot 1 — RUNNING):** Wire compiled `.nib`/`.storyboardc` (`UIFoundation`), `NSViewController`/`NSWindowController`, Auto Layout (`CoreAutoLayout` pass before display), layer-backed `NSView` (`CALayer` → `CARenderServer`), and `NSPasteboard` ↔ `/usr/libexec/pboard`; pass dual-arch `HB-L5-storyboard-gate.sh --arch both`.
- **`HB-L3-kerberos-gss-sec-crypto` (Slot 4 — RUNNING):** Add `Kerberos.framework` (14 GSS-API symbols needed by unmodified Homebrew `curl` after `LDAP.framework` landed in `654e8803a`), `GSS.framework`, `SecKey` (ECDSA/RSA), and `SecureTransport` (`SSLContext`); pass dual-arch gate.
- **`CORPUS-TUI-10` (Slot 3 — RUNNING):** Validate 10 real interactive TUI apps (`nvim`, `tmux`, `zsh`, `python3`, `node`, `sqlite3`, `less`, `top`, `git`, `nc`) dual-arch (`arm64` + `amd64`).
- **`JavaScriptCore.framework` (Slot 2 — RUNNING, Phase 7 lead-in):** Dual-arch `JavaScriptCore.framework` implementation and gate.
- **Waves 2–3 Dual-Arch Parity Closure (Slot 5 — RUNNING):** Close remaining `amd64` staging/gate deltas from Waves 2–3.

## Open — Queued Next
- **`HB-L6-alacritty-terminal` (`amd64` gate + Dock pinning):** `arm64` PASS landed in `2a184d71f`. Run and stabilize `tools/tests/HB-L6-alacritty-gate.sh --arch amd64` and pin `/Applications/Alacritty.app` in `Dock.app`.
- **`B-openssh-loopback`:** Stage `sshd` + OpenSSH client tools (`ssh`/`scp`/`sftp`/`ssh-keygen`) and pass dual-arch Ed25519 loopback + binary transfer gate.
- **`W-real-app-corpus` (`CORPUS-APP-10`):** Run 10 real unmodified stock-SDK macOS `.app` bundles (ObjC, Rust/C, Swift, unpacked via `dmg`/`pkgutil`) dual-arch with 0 crashes (`CORPUS-APP-10-PASS`).
- **`CLEANUP-upstream-opengl` (Upstream-first refactor):** Replace custom GL 3.3 software rasterizer (`Frameworks/OpenGL/glstubs.c`) with clean, reusable **Mesa (`zink` over existing Vulkan 1.3 + SwiftShader, or `llvmpipe`) / ANGLE** behind Apple `OpenGL.framework` ABI (`arm64` + `amd64`, Alacritty + GL gates green).
- **`CLEANUP-upstream-auth-dir` (Upstream-first refactor):** Replace hand-rolled `Frameworks/{Kerberos,GSS,LDAP}` (`kerberos_krb5.c`, `gss_core.c`, `ber.c`, `ldap.c`) with upstream **Heimdal** + **OpenLDAP** behind exact Apple `.tbd` ABI (`arm64` + `amd64`, unmodified Homebrew `curl` + KDC/LDAP gates green).
- **`CLEANUP-upstream-webkit` (Upstream-first refactor):** Replace hand-rolled `Frameworks/WebKit/{WKHTMLDOM,WKLayoutRender,WKJSBridge}.m` with a real upstream web engine backend behind Apple `WKWebView` ABI (`arm64` + `amd64`).
- **`CLEANUP-upstream-math-media-dedup` (Upstream-first refactor):** Back `Frameworks/Accelerate` with **OpenBLAS** + **PocketFFT/KissFFT**, back `AudioToolbox`/`CoreMedia`/`AVFoundation` codecs with Apple Apache-2.0 `macosforge/alac` + **FFmpeg**, and deduplicate `Frameworks/CoreText/{libxml2,libiconv}` to link shared `Libraries/{libxml2,libiconv}` (`arm64` + `amd64`).

## Maintenance
- **Upstream-first replacement debt (see `ROADMAP.md`):** Replace hand-rolled shortcuts with real upstream libraries (`WebKit`, `OpenGL` → Mesa/Zink or ANGLE, `Kerberos`/`GSS`/`LDAP` → Heimdal + OpenLDAP, `Accelerate`/`AudioToolbox` codecs → OpenBLAS + PocketFFT + `macosforge/alac`/FFmpeg, deduplicate `CoreText/{libxml2,libiconv}`). **Never** accept new from-scratch reimplementations of commodity protocols/engines/codecs.
- **Live-sysroot R1–R9 refresh:** Periodically refresh `../build/sysroot-arm64-good` (and `amd64` baseline) after major kernel/core-lib promotions so warm-boot regression gates stay current.
- **`git push origin main`:** Push accumulated local commits whenever network/host permissions are available.

## Recently Closed (2026-12-17 → 2026-12-19, verified on `main`)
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
