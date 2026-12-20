<!-- SPDX-License-Identifier: MPL-2.0 -->
# EdenOS Bottom-Up Fleet Roadmap (Updated 2026-12-19)

Supersedes breadth-driven lane scheduling under `Docs/CANON.md`. Every layer is hardened bottom-up under **real unmodified macOS binaries and real workloads** across **both `arm64` and `amd64`** — never synthetic probe line-count targets and never custom end-user GUI apps (`Docs/fleet/notes/os-scope-no-custom-apps.md`).

> **Snapshot (2026-12-19, `main` @ `eee8c59a3`):** **91% overall** in `../fleet/phase-status.py`.
> Layers 1, 2, and 4 are **100% DONE**. Only **5 binary gates** remain across Layers 3, 5, and 6 (2 actively running in the 5-slot Neon pool + 3 queued), followed immediately by **Phase 7 — macOS-Grade Polished Desktop Experience**.

---

## 0. Non-Negotiable Anti-Churn & Execution Rules
1. **No synthetic breadth passes:** Open-ended `C<n>`, `Foundation/ImageIO/CoreText breadth N`, and net-CLI golden loops remain permanently banned.
2. **Product-code & real-binary gate:** Every landing must make real behavioral fixes in product directories (`Kernel/`, `Libraries/`, `BSD/`, `Frameworks/`, `PrivateFrameworks/`, `CoreServices/`, `tools/{clt,image,symaudit}`) and pass a real-binary or dual-arch (`arm64` + `amd64`) guest gate.
3. **No custom end-user GUI apps:** Core OS shell surfaces (`loginwindow`, `Dock.app`, `SystemUIServer`, `System Settings.app`, `DiskImageMounter.app`, `Installer.app`) are in scope; end-user apps (terminal, editor, browser, etc.) must be **unmodified upstream macOS binaries** (`Docs/fleet/notes/os-scope-no-custom-apps.md`).
4. **Disjoint ownership & bounded budgets:** Parallel slots must own strictly disjoint paths, stage clean dual-arch sysroots (`../build/sysroot-arm64` and `../build/sysroot-amd64`), and close permanently once their gate passes.
5. **Upstream-first (NEVER reinvent commodity subsystems):** Never write from-scratch reimplementations of complex protocols, engines, codecs, math/DSP libraries, or graphics stacks (HTML/CSS/WebKit, OpenGL rasterizers, Kerberos/GSS/LDAP/BER, BLAS/FFT, audio/video codecs, etc.) when a battle-tested, permissively licensed upstream library exists (Apple OSS, Heimdal, OpenLDAP, Mesa/Zink/ANGLE, WebKit, OpenBLAS, FFmpeg, `quickjs-ng`, SwiftShader, etc.). Always port/wrap upstream for both `arm64` and `amd64` instead of writing toy subsets to pass synthetic gates, and never vendor duplicate copies of libraries already in `Libraries/` or `contrib/`. Existing shortcuts (`WebKit`, `OpenGL/glstubs.c`, `Kerberos`/`GSS`/`LDAP`, `Accelerate`/`ALACDecoder.c`, duplicate `CoreText/{libxml2,libiconv}`) are tracked in `ROADMAP.md` for upstream replacement.
6. **Visual craft & mandatory Vision-Critique Loop (all GUI / shell work):**
   - **Split plumbing from polish:** Never combine OS backend plumbing and flagship visual UI in the same task. Land the backend + functional gate first, then run a dedicated UI-only polish pass.
   - **Zero blind UI landings:** Exit-code / non-black-pixel bash gates are necessary for regressions, but **never sufficient** for visual quality. Every GUI polish task MUST boot QEMU, capture `2x` Retina QMP PNG screenshots (Light + Dark mode), inspect those PNGs with vision alongside `/Users/ariya/eden-os/desktop-mockup.jpeg` (and macOS visual standards), list the top concrete visual flaws (alignment, padding, contrast, blur, shadows, typography, icons), and run at least **2 critique-and-fix passes** before reporting DONE.
   - **One shared Design System:** All OS apps must use shared `AppKit` + `SkyLight` materials (`NSVisualEffectView`), semantic `NSColor`/`NSAppearance` tokens, upgraded stock controls, and system symbols — never ad-hoc per-app flat opaque `drawRect:` themes.

---

## Layer 1 — Kernel & Boot `[DONE — 100%]`
*Scope: XNU ARM64/amd64 (`xnu-6153.141.1`), VM, VFS/HFS+, Mach IPC, kexts, virtio drivers, SMP stability, crash/PTY hygiene.*

- `[DONE]` ARM64 cold boot R1–R9 baseline + `HB-kern1/2/3` XNU & `launchd` `bootstrap_check_in` parity.
- `[DONE]` `HB-L1-smp4-stress` (`50ee8b789`): cold `-smp 4` dual-arch stress gate PASS.
- `[DONE]` `HB-L1-virtioblk-root` (`7acf3389f`): `IOVirtIOBlock` root HFS+ + barrier/flush + journal replay dual-arch PASS.
- `[DONE]` `HB-L1-corpse-pty-procinfo` (`e0f762b74`): `ReportCrash` `EXC_CORPSE_NOTIFY` + PTY/procinfo dual-arch PASS.
- `[DONE]` `B-fs-recovery` + `HB-L1-amd64-milestone`: HFS+ dirty-journal replay & `amd64` q35 parity PASS.

---

## Layer 2 — Userland & Runtime `[DONE — 100%]`
*Scope: `dyld`, `libSystem`, `launchd`, core daemons, POSIX/BSD CLI corpus, CLT, Swift/ObjC/C++ runtimes.*

- `[DONE]` `libSystem`, `libc++`, `libobjc`, `libxpc`, `libdispatch`, `tzdata`, 12/12 strict-Denim image tools, `xcrun`/`xcode-select`.
- `[DONE]` `D-cctools-finish` (`869cd006a`): `otool`, `strip`, `strings`, `ar` staged in `/usr/bin`.
- `[DONE]` `B-macos-userland-clis` (`bf568762a`): `pbcopy`/`pbpaste`, `defaults`, `ditto`/archives, `file`, `vm_stat`.
- `[DONE]` `B-corpus-cli-100` (`446d6b212`): 100/100 unmodified macOS/Homebrew CLI binaries PASS (`CORPUS-CLI-100-PASS`).
- `[DONE]` `HB-L2-swift6-dyld` (`1808604c5`, `0c86193c6`): Swift 6.2 runtime + `dyld` Foundation overlay dual-arch PASS.
- `[DONE]` `HB-L2-sdk-selfhost` (`f28fb96dd`): `cfprefsd`/`distnoted`/`lsd` + dual-arch guest `MacOSX.sdk` C11/C++20/ObjC-ARC selfhost PASS.
- `[DONE]` `HB-L2` macOS 26 ABI (`654e8803a`): `LDAP.framework`, `liblzma 5.8.3`, `libsystem_voucher`/`libsystem_oslog` dual-arch PASS.

---

## Layer 3 — Network & Security `[75% — 2 Gates Open]`
*Scope: BSD sockets, DHCP/DNS, `SystemConfiguration`, `Network.framework`, `CFNetwork`/`NSURLSession` TLS, OpenSSH, `Security`/Kerberos/GSS.*

- `[DONE]` `BREW-GATE` 0-warning PASS (`virtio-net`, DHCP, `curl`/`git` HTTPS, 6 Homebrew bottles).
- `[DONE]` `SystemConfiguration.framework` staged; `Network.framework` + `NSURLSession` TLS 1.3 + `SecTrust` dual-arch PASS (`a0cbcd551`).
- `[OPEN]` **`B-openssh-loopback`**: stage `sshd` + `ssh`/`scp`/`sftp`/`ssh-keygen` and pass dual-arch loopback Ed25519 + transfer gate.
- `[IN PROGRESS — Slot 4]` **`HB-L3-kerberos-gss-sec-crypto`**: `Kerberos.framework` (14 GSS-API symbols unblocking unmodified Homebrew `curl`), `GSS.framework`, `SecKey` ECDSA/RSA, and `SecureTransport` (`SSLContext`) dual-arch PASS.

---

## Layer 4 — Core Frameworks `[DONE — 100%]`
*Scope: `CoreFoundation`, `Foundation`, `CoreGraphics`/`Onyx2D`, `CoreText`, `ImageIO`, `ColorSync`, `UniformTypeIdentifiers`, `CoreAudio`/`AudioToolbox`, `CoreVideo`/`Accelerate`, `CoreMedia`/`AVFoundation`, `FSEvents`/`IOVirtIOFS`, `LaunchServices`/`pboard`.*

- `[DONE]` `F-system-fonts`, `F-colorsync`, `F-uniformtypeidentifiers` (`30c3b7b7d`), `F-audio-stack` (`2e3ad87db`), `F-corevideo-accelerate` (`8d240a31f`).
- `[DONE]` `HB-L6-audio` (`9ff83f697`): `IOAudioFamily` + `EdenIntelHDA` + `CoreAudio` HAL + `AudioQueue` dual-arch PASS.
- `[DONE]` `HB-L4` FSEvents + `IOVirtIOFS` (`c8dc0ab9a`): live multi-process FSEvents + dual-protocol host-guest shared fs dual-arch PASS.
- `[DONE]` `HB-L4` `CoreMedia.framework` + `AVFoundation.framework` (`ba8a4f6c4`): dual-arch PASS.
- `[DONE]` `CoreUI`, `UIFoundation`, `CoreAutoLayout` PrivateFrameworks staged.

---

## Layer 5 — Display & Cocoa `[85% — 1 Gate Open]`
*Scope: `SkyLightServer`, `CARenderServer`, `IOHID`/`hidd`, `IOSurface`, `QuartzCore`, `AppKit`, `Metal` (Vulkan/SwiftShader), stock-SDK Cocoa parity.*

- `[DONE]` `VirtIO HID` → `hidd`, cross-process `IOSurface` Mach ports, `SkyLightServer` WM + 60Hz compositor + HiDPI dual-arch (`55c951014`, `b99626f01`).
- `[DONE]` `HB-L5-unmodified-cocoa-gate` (`5804687f1`) + `W10` `W-appkit-widgets` (`6ec7a5c2b`): unmodified Cocoa click/menu/typing/widgets PASS.
- `[DONE]` `HB-L6` real 3D & Compute `Metal.framework` over Vulkan 1.3 (SwiftShader + glslang) & `IOVirtIOGPU` 3D dual-arch (`1af3416b6`).
- `[IN PROGRESS — Slot 1]` **`HB-L5-storyboard-autolayout-calayer`**: compiled `.nib`/`.storyboardc`, `NSViewController`/`NSWindowController`, Auto Layout pass, layer-backed `NSView` (`CALayer` → `CARenderServer`), and `NSPasteboard` dual-arch PASS.

---

## Layer 6 — Hardware Drivers, Desktop Shell & Real App Ecosystem `[85% — 2 Gates Open]`
*Scope: Storage/USB/Net/GPU drivers, `loginwindow` + `Dock.app` + `SystemUIServer`, `.dmg`/`.pkg` installers, unmodified TUI & GUI macOS app corpus.*

- `[DONE]` Dual-arch drivers (`0b42217bb`): NVMe 1.4, USB 3.0 xHCI HID/MSC, PCIe Ethernet (`e1000e`/`RTL8169`), Wi-Fi (`IO80211Family` + `airportd` + `CoreWLAN`), VirtIO-GPU 2D/3D (`1af3416b6`).
- `[DONE]` `HB-L6-macos-desktop-shell` (`5695f7c1d`, `b99626f01`): graphical `loginwindow`, `Dock.app`, `SystemUIServer`, interactive QEMU launcher dual-arch PASS.
- `[DONE]` `D23` `D-dmg-pkg-installer` (`9a56b3d14`): strict-Denim `.dmg` & `pkgutil` extractors PASS.
- `[DONE]` `W4` `CORPUS-TUI-10` (`eee8c59a3`): 10 real interactive TUI apps (`nvim`, `tmux`, `zsh`, `python3`, `node`, `sqlite3`, `less`, `top`, `git`, `nc`) + dual-arch `ncurses`/`libedit`/`terminfo` (`NCURSES60`) PASS.
- `[PARTIAL]` **`HB-L6-alacritty-terminal`**: unmodified `Alacritty v0.17.0` PASS on `arm64` (`2a184d71f`); **`amd64` gate + Dock pinning still open**.
- `[OPEN]` **`W-real-app-corpus` (`CORPUS-APP-10`)**: 10 real unmodified stock-SDK macOS `.app` bundles (mixed ObjC, Rust/C, Swift, unpacked via `dmg`/`pkgutil`) dual-arch PASS.

---

## Days 1–2 Execution Sequence: Close 91% → 100% of the 6-Layer Roadmap

### Step 1A: Drain & Land the 5 Currently In-Flight Neon Slots (Day 1 Morning/Midday)
Before committing any slot, verify `lipo -archs` (`arm64` only in `../build/sysroot-arm64`, `x86_64` only in `../build/sysroot-amd64`) and `otool -D`, stage **only** that slot's owned paths, and enforce exact `../fleet/phase-status.py` commit-subject tokens:

1. **Slot #1 — `HB-L5-storyboard-autolayout-calayer` (Layer 5: 85% → 100%)**
   - *Owned:* `PrivateFrameworks/{UIFoundation,CoreAutoLayout,CoreUI}/`, `Frameworks/QuartzCore/`, `Frameworks/AppKit/`, `tools/tests/HB-L5-storyboard-gate*`.
   - *Gate & Subject:* `tools/tests/HB-L5-storyboard-gate.sh --arch both` PASS; subject must include `HB-L5-storyboard`. Unblocks `HB-L6-alacritty` `amd64`, `CORPUS-APP-10`, and Phase 7 `AppKit` tracks.
2. **Slot #4 — `HB-L3-kerberos-gss-sec-crypto` (Layer 3: 75% → 90%)**
   - *Owned:* `Frameworks/Kerberos/`, `Frameworks/GSS/`, `Frameworks/Security/`, `tools/tests/HB-L3-kerberos-sec-gate.*`.
   - *Gate & Subject:* Dual-arch GSS/Kerberos (14 symbols for unmodified Homebrew `curl`), `SecKey` ECDSA/RSA, and `SecureTransport` (`SSLContext`) PASS; subject must match `HB-L3.*kerberos`.
3. **Slot #5 — `HB-L2-wave23-amd64-parity` (Waves 2–3 `amd64` Sysroot Closure)**
   - *Owned:* `Frameworks/Accelerate/Makefile`, `tools/clt/{macho-tools,pkgutil}/`, `tools/tests/corpus-cli-100/`, `tools/tests/HB-L2-wave23-amd64-parity-gate.sh` (plus cleanup of stray `tools/tests/HB-L4-fsevents-virtiofs-probe.c`).
4. **Slot #3 — `HB-L4-diskarbitration` (Phase 7 `.dmg` Volume Mount Foundation)**
   - *Owned:* `Frameworks/DiskArbitration/`, `CoreServices/diskarbitrationd/`, `BSD/usr.sbin/diskutil/`, `tools/tests/HB-L4-diskarbitration-*`.
   - *Gate:* `HB-L4-diskarbitration-gate.sh --arch both` secondary HFS+ probe/mount/unmount PASS.
5. **Slot #2 — `HB-L4-javascriptcore` (Park Browser Track Post-Commit)**
   - *Owned:* `Frameworks/JavaScriptCore/`, `tools/tests/HB-L4-jsc-*`. **Priority Ruling:** Once committed, **do not** chain into `WebKit.framework`; redirect 100% of freed slots into 6-Layer 100% closure and Phase 7 Desktop Polish.

### Step 1B: Close Final 3 Open Gates & Harden `phase-status.py` (Day 1 Afternoon → Day 2)
1. **`B-openssh-loopback` (Layer 3: 90% → 100%):** Stage `/usr/sbin/sshd` (+ LaunchDaemon plist) and `/usr/bin/{ssh,scp,sftp,ssh-keygen}` in both sysroots; pass `tools/tests/B-openssh-loopback-gate.sh --arch both` (Ed25519 localhost auth + 4 MiB `scp`/`sftp` SHA-256 roundtrip); write `fleet/test-results/B-openssh-loopback.md` + commit subject `B-openssh-loopback PASS`.
2. **`HB-L6-alacritty-amd64-dock` (Layer 6: 85% → 95%, starts after Slot #1 lands):** Stabilize `Frameworks/OpenGL/` software rasterizer → `IOSurface` blit on `x86_64`, pin `/Applications/Alacritty.app` in `Dock.app` defaults, pass `tools/tests/HB-L6-alacritty-gate.sh --arch both`, and commit with subject matching `HB-L6.*Alacritty.*dual-arch`.
3. **`W-real-app-corpus` (`CORPUS-APP-10`) + `phase-status.py` Upgrade (Layer 6: 95% → 100%; Overall: 100%):** Run 10 unmodified stock-SDK macOS `.app` bundles (ObjC, Swift 6.2, Rust/C unpacked via `dmg`/`pkgutil`) across cold `arm64` HVF and `amd64` TCG with `0` `ReportCrash` corpses (`W-real-app-corpus PASS`). Simultaneously update `../fleet/phase-status.py` to upgrade remaining `staged_arm64(...)` checks in Layers 2–4 to `staged_both(...)`, add the **Phase 7 Desktop Polish** gate rubric, and prune closed items from `Docs/fleet/HARD-BLOCKERS.md`.

---

## Phase 7 (Days 2–7) — macOS-Grade Polished Desktop Experience `[NORTH STAR]`

*Goal: A tear-free 60Hz, visually authentic, daily-usable macOS desktop across `arm64` and `amd64` — crisp HiDPI fonts, polished Dock, interactive menu bar & `SystemUIServer`, functional `System Settings`, full `loginwindow` login/logout/lock/power lifecycle, smooth traffic-light window management, seamless GUI `.dmg`/`.pkg` app install, and real unmodified macOS GUI apps.*

### 7.0 Visual Foundation & Unified macOS Design System (`P7-VF1` .. `P7-VF6`) `[REQUIRED FOR NON-TOY UI]`
*Why this comes first: 80% of macOS's visual quality comes from `SkyLight` + `AppKit` materials, controls, typography, and icons — not per-app hacks. Break visual craft into small, single-concern tasks so models focus 100% on visual fidelity, verified via mandatory QMP PNG vision-critique rounds against `/Users/ariya/eden-os/desktop-mockup.jpeg`.*

- **`P7-VF1` — Compositor Backdrop Blur, Multi-Layer Shadows & Specular Rims (`PrivateFrameworks/SkyLight/` + `CoreServices/SkyLightServer/`):**
  - Implement real separable Gaussian/Kawase backdrop blur behind translucent surfaces (`SLSWindowSetBackdropMaterial` for Menu Bar, Dock, sidebars, popovers, HUDs, Lock Screen), two-layer soft window drop shadows (wide ambient + tight contact), crisp `1px` specular inner rim highlight (`rgba(255,255,255,0.12)` Dark / `rgba(0,0,0,0.08)` Light), and anti-aliased rounded corners (`10–12pt` windows, `16pt` Dock/popovers).
- **`P7-VF2` — Real `NSVisualEffectView` & Canonical `NSAppearance` Design Tokens (`Frameworks/AppKit/`):**
  - Implement `NSVisualEffectView` (`NSVisualEffectMaterialSidebar`, `Menu`, `Popover`, `HUDWindow`, `Titlebar`, `HeaderView`) wired to `P7-VF1` backdrop blur, plus one unified Light/Dark semantic token table (`windowBackgroundColor`, `controlBackgroundColor`, `underPageBackgroundColor`, `selectedContentBackgroundColor`, `separatorColor`, `labelColor`, `secondaryLabelColor`, `controlAccentColor`, standard spacing/corner-radius constants).
- **`P7-VF3` — Built-In System Symbol Pack (`NSImage +imageWithSystemSymbolName:`):**
  - Bundle a clean permissive icon set (MIT **Lucide** / **Phosphor**, `@1x`/`@2x`, template-tintable) and wire `[NSImage imageWithSystemSymbolName:accessibilityDescription:]` so every CoreServices app gets crisp macOS-grade monochrome & multicolor icons automatically (zero crude hand-drawn shapes or text-only buttons).
- **`P7-VF4` — Modern macOS `AppKit` Stock Controls (`Frameworks/AppKit/`):**
  - Upgrade legacy Cocotron flat beveled controls to modern macOS visuals: pill `NSSwitch`, primary/secondary/borderless `NSButtonCell` with hover/pressed states, thin-track `NSSliderCell` with shadowed knob, `NSSegmentedControl`, clean `NSTextField`/search pills with rounded accent focus rings, and inset rounded `NSTableView`/`NSOutlineView` sidebar selection pills.
- **`P7-VF5` — Typography Hierarchy & Visual Showcase Verification (`CoreText` + `AppKit`):**
  - Lock down consistent type hierarchy (`11pt` caption, `13pt` body/control, `15pt` section, `20pt` semibold header; weights 400/500/600/700, `2x` Retina crispness, Dark-mode stem darkening) and build a small `VisualShowcase.app` gallery rendering every control, blur material, shadow, font weight, and symbol in Light + Dark mode; iterate via QMP PNG vision critique until indistinguishable from native macOS controls.
- **`P7-VF6` — Dedicated Per-Surface UI-Only Polish Passes (1 Surface / Task, Mandatory Vision Critique Loop):**
  - After `P7-VF1..VF5` land, run focused UI-only passes (zero backend churn; each pass captures Light + Dark `2x` QMP PNGs, compares against `/Users/ariya/eden-os/desktop-mockup.jpeg`, and performs >= 2 critique-and-fix rounds):
    - `P7-VF6a`: Wallpaper + Top Menu Bar + Popovers (`SystemUIServer`)
    - `P7-VF6b`: Frosted Dock + Magnification + Stacks + Desktop Icons (`Dock.app`)
    - `P7-VF6c`: Window Chrome + Traffic Lights + `Cmd+Tab` HUD (`SkyLightServer`)
    - `P7-VF6d`: `loginwindow` + Lock Screen (`loginwindow`)
    - `P7-VF6e`: `System Settings.app` (replace ad-hoc flat `SSTheme` fills with `NSVisualEffectView` sidebar + `P7-VF3` symbols + `P7-VF4` controls)
    - `P7-VF6f`: `DiskImageMounter.app` + `Installer.app`

### 7.1 Typography & Font Polish (`P7-T1`, `P7-T3`, `P7-T16`)
- **Full System Font Stack (`/System/Library/Fonts/` & `Frameworks/CoreText/`):** Metric-matched Apple UI font role mappings (`CTFontCreateUIFontForLanguage` / `NSFont`) for **UI Sans** (`.AppleSystemUIFont` / `SF Pro` Regular 400, Medium 500, Semibold 600, Bold 700 with optical tracking curve), **UI Mono** (`.AppleSystemUIFontMonospaced` / `SF Mono` & `Menlo` with complete `U+2500..U+259F` box/block glyphs for `Alacritty.app`), **UI Serif** (`New York`/`Times`), and **Symbols + Color Emoji** (`⌘ ⌥ ⌃ ⇧ ⌫ ⏎ ⎋ ✓ • ▸` + Unicode emoji `COLR`/`sbix`), backed by a deterministic global cascade list (`0` `.notdef` tofu boxes).
- **HiDPI (`2x` Retina) & Subpixel Metrics (`CoreGraphics` + `CoreText` + `AppKit`):** Plumb `backingScaleFactor` (`1.0` and `2.0`) through `CGContext` text matrices for native `2x` glyph rasterization (never upscaled `1x` bitmaps), `1/4-px` horizontal subpixel positioning, linear-light sRGB/gamma stem darkening on Dark Mode backgrounds, and exact `ascender`/`descender`/`capHeight` vertical centering across menu bar, window titlebars, Dock tooltips, and AppKit controls (`0` clipped `g`/`j`/`p`/`q`/`y` descenders).
- **Gate:** `tools/tests/HB-P7-typography-hidpi-gate.sh --arch both` (`0` `.notdef` glyphs, `<= 1px` baseline centering, `2x` Sobel edge sharpness `>= 1.7x` vs upscaled `1x`).

### 7.2 Smooth 60Hz Compositor & Window Chrome (`P7-T2`, `P7-T4`, `P7-T14`, `P7-T22`)
- **Damage-Driven 60Hz Engine (`PrivateFrameworks/SkyLight/` + `CoreServices/WindowServer/` + `IOVirtIOGPU`):** Monotonic 16.67ms frame pacing (`mach_wait_until`) flushing strictly unioned dirty rectangles (`<= 8` rects/frame, zero full-screen `memcpy`), decoupled hardware cursor plane (`VIRTIO_GPU_CMD_UPDATE_CURSOR`/`MOVE_CURSOR`) with standard macOS cursor shapes (`arrow`, `IBeam`, `pointingHand`, 4 resize cursors), and pre-baked 9-slice Gaussian drop shadows + `10pt` (`20px @ 2x`) AA rounded-corner alpha masks.
- **Authentic Chrome, Traffic Lights & Shortcuts:** Active/inactive titlebar material states; `#FF5F57` Close, `#FEBC2E` Minimize, `#28C840` Zoom traffic lights with simultaneous cluster-hover `× − +` glyph reveal; live titlebar drag; coalesced `1-per-frame` 8-edge/corner live resize (32ms prior-surface pin for zero black flash); 200ms cubic-bezier Minimize-to-Dock transition; Zoom to `visibleFrame` (respecting 24pt menu bar and `SLSSetDockRect`); `Cmd+Tab` frosted MRU switcher HUD + `Cmd+\`` + `Cmd+Q/W/M/H`; instant `<16ms` `MACH_NOTIFY_DEAD_NAME` client-crash teardown.
- **Gate:** `tools/tests/HB-P7-wm-chrome-gate.sh --arch both` (QMP hover glyph check, Minimize/Restore/Zoom/Close, 60-frame live drag/resize `p99 < 20ms` on HVF & `0` torn/black frames, `Cmd+Tab`, `SIGKILL` client ghost-free teardown `<100ms`).

### 7.3 Dock Polish (`P7-T5`, `P7-T8`, `P7-T19`)
- **Authentic macOS Bottom Dock (`CoreServices/Dock/` + `ImageIO` + `CoreUI`):** Translucent frosted pill with `1px` specular border; high-res `.icns` (`ic07`–`ic14`) **and** compiled Xcode `Assets.car` `AppIcon` decoding; `[Pinned + Running Apps] │ [Minimized Window Thumbnails] [Applications Stack] [Downloads Stack] [Trash]`; `4pt` running indicator dots; hover tooltip pills + smooth parabolic magnification; launch bounce animation; `NSDockTile` badge labels; left-click launch/focus/unminimize; right-click context menu (`Open`, `Hide`, `Keep in Dock`/`Remove from Dock` persisted in `~/Library/Preferences/com.apple.dock.plist` via `cfprefsd`, `Quit`/`Force Quit`); plus `~/Desktop` icon backdrop (`64pt` icons for `.dmg`/`.pkg`/mounted volumes with double-click `LSOpenCFURLRef`).
- **Gate:** `tools/tests/HB-P7-dock-gate.sh --arch both`.

### 7.4 Menu Bar & `SystemUIServer` (`P7-T9`, `P7-T19`)
- **24pt Frosted Top Menu Bar (`CoreServices/SystemUIServer/` + `SkyLight` + `AppKit`):** Far-left Apple/System menu (`About This Mac`, `System Settings…`, `Lock Screen` `⌃⌘Q`, `Log Out…` `⇧⌘Q`, `Restart…`, `Shut Down…`); live active-app bold menu + serialized `NSApplication.mainMenu` hierarchy (`File`, `Edit`, `View`, `Window`, `Help`) supporting click-open, pointer hover-scrub, submenus, checkmarks, and shortcut dispatch.
- **Interactive Status Items & `NSStatusBar`:** Built-in interactive popovers for **Wi-Fi** (`CoreWLAN` scan/RSSI/join), **Sound** (`CoreAudio` HAL master slider/mute), **Appearance Quick-Toggle**, and **Clock/Date**; plus cross-process `SLSStatusItem` `IOSurface` hosting so unmodified apps using `NSStatusBar.systemStatusBar` / `NSStatusItem` render and receive clicks on the right menu bar.
- **Gate:** `tools/tests/HB-P7-menubar-statusitem-gate.sh --arch both`.

### 7.5 System Settings (OS Control Surface) (`P7-T7`, `P7-T11`, `P7-T20`)
- **Split-View `System Settings.app` (`/System/Applications/System Settings.app`):** Sidebar + search + 7 live panes wired to real OS backends:
  1. **General → About:** Live `sysctl` CPU/arch/SMP cores, RAM, `Metal`/`VirtIO-GPU` renderer, OS build, root disk capacity/free space.
  2. **Wallpaper & Appearance:** Live **Light / Dark** toggle (`AppleInterfaceStyle` + `AppleInterfaceThemeChangedNotification` re-theming Menu Bar, Dock, Chrome, and running `AppKit` apps in `<100ms`) + crisp built-in wallpapers.
  3. **Displays:** `IOVirtIOGPU`/`SkyLight` resolution picker (`1280x800`..`2560x1600`) + **HiDPI Retina (`2x`)** toggle with live modeset and 15s revert confirmation.
  4. **Sound:** `CoreAudio` HAL output volume, mute, device list, and alert test chime.
  5. **Network & Wi-Fi:** Live Ethernet (`en0`) IPv4/router/editable DNS (`SystemConfiguration`) + Wi-Fi scan/connect (`CoreWLAN`).
  6. **Keyboard & Mouse/Trackpad:** Live key-repeat rate/delay, pointer speed, and **Natural Scrolling** pushed directly to `hidd`.
  7. **Users & Login Options:** User profile/avatar, password update, and **Automatic Login** plist toggle (preserving `eden.autologin=1` boot-arg override for CI).
- **Gate:** `tools/tests/HB-P7-system-settings-gate.sh --arch both`.

### 7.6 Full Login / Logout / Lock / Power Lifecycle (`P7-T6`, `P7-T10`, `P7-T20`)
- **Polished `loginwindow`:** Full-bleed wallpaper, large centered lock clock/date, circular avatar, password pill with real local password auth, horizontal spring-shake animation on bad password, and smooth desktop handoff.
- **Graceful Zero-Reboot Log Out:** Confirmation sheet → `NSApplication.terminate:` broadcast (3s grace) → `launchctl bootout gui/<uid>` (`SIGTERM` → `500ms` → `SIGKILL` sweep leaving `0` orphan user processes) → `SkyLightServer` display session reset → clean `loginwindow` respawn in `<1.5s`, supporting repeatable re-login cycles.
- **Lock Screen & Power:** Modal `kCGShieldingWindowLevel` `Lock Screen` (`⌃⌘Q`) with HID grab keeping apps alive underneath; clean VFS HFS+ unmount on `Restart` and ACPI `Shut Down`.
- **Gate:** `tools/tests/HB-P7-login-logout-lifecycle-gate.sh --arch both` (2 consecutive full login/logout cycles + lock/unlock + clean poweroff).

### 7.7 Seamless GUI App Install (`.dmg` / `.pkg`) (`P7-T12`, `P7-T13`, `P7-T18`)
- **`DiskImageMounter.app` (`/System/Library/CoreServices/DiskImageMounter.app`):** Double-click `.dmg` on `~/Desktop` or Dock `~/Downloads` stack → mounts via strict-Denim `dmg` + `DiskArbitration` → presents `[<App>.app ▸ Applications]` drag-and-drop / one-click install window with live byte progress bar, Mach-O arch validation, nested-`.pkg` handoff, immediate `LSRegisterURL` (`lsd`), Dock `/Applications` stack refresh, and clean unmount.
- **`Installer.app` (`/System/Library/CoreServices/Installer.app`):** Double-click `.pkg` → standard 4-step macOS wizard (`Introduction` → `Destination` → `Installation` progress bar over strict-Denim `xar`/`pkgutil`/`lsbom` + postinstall → `Summary`) + immediate `LSRegisterURL`. Honors FREEDOM policy (zero Gatekeeper/quarantine nagging).
- **Gate:** `tools/tests/HB-P7-gui-app-install-gate.sh --arch both`.

### 7.8 Real Unmodified macOS GUI App Verification (`P7-T15`, `P7-T17`, `P7-T21`, `P7-GM1`)
- **Verified Unmodified Upstream Workloads (`arm64` + `amd64`):** `Alacritty.app v0.17.0` (OpenGL/CoreText terminal), `Hex Fiend.app` (official universal `.dmg`, `NSDocument`/60Hz custom `NSView`/menus/clipboard), `CotEditor.app` / `MacVim.app` (universal `.dmg`, Storyboard/`Assets.car`/`NSTextView`/Preferences), and all 10 `CORPUS-APP-10` bundles inside the live desktop.
- **Master Gold Gate:** `tools/tests/HB-P7-macos-desktop-gold-gate.sh --arch both` (8 golden QMP PNG checkpoints across full login → `.dmg` install → multi-app clipboard workflow → Menu Bar → System Settings Dark/HiDPI → Lock → Logout → Re-Login → Shut Down; `0` crash corpses, `0` zombies).

---

## Daily Parallel Wave Schedule (5 Strictly Disjoint Slots / Day)

### Wave D0 — Currently In-Flight Neon Pool (Drain & Commit Day 1 Morning)

| Slot | Track ID | Owned Paths (Strictly Disjoint) | Dual-Arch Exit Gate (arm64 + amd64) | Dependencies & Fallback |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `HB-L5-storyboard-autolayout-calayer` | `PrivateFrameworks/{UIFoundation,CoreAutoLayout,CoreUI}/`, `Frameworks/QuartzCore/`, `Frameworks/AppKit/`, `tools/tests/HB-L5-storyboard-gate*` | `HB-L5-storyboard-gate.sh --arch both` PASS (Layer 5 → 100%) | Blocks downstream `AppKit` edits until committed |
| 2 | `HB-L4-javascriptcore` | `Frameworks/JavaScriptCore/`, `tools/tests/HB-L4-jsc-*` | Dual-arch `JavaScriptCore` gate PASS | Park WebKit after commit; redirect slot to `B-openssh-loopback` |
| 3 | `HB-L4-diskarbitration` | `Frameworks/DiskArbitration/`, `CoreServices/diskarbitrationd/`, `BSD/usr.sbin/diskutil/`, `tools/tests/HB-L4-diskarbitration-*` | `HB-L4-diskarbitration-gate.sh --arch both` PASS | Unblocks Day 4 `DiskImageMounter.app` |
| 4 | `HB-L3-kerberos-gss-sec-crypto` | `Frameworks/Kerberos/`, `Frameworks/GSS/`, `Frameworks/Security/`, `tools/tests/HB-L3-kerberos-sec-gate.*` | GSS/Kerberos/SecKey/SecureTransport + Homebrew `curl` PASS (Layer 3 → 90%) | Unblocks network-linked apps in `CORPUS-APP-10` |
| 5 | `HB-L2-wave23-amd64-parity` | `Frameworks/Accelerate/Makefile`, `tools/clt/{macho-tools,pkgutil}/`, `tools/tests/corpus-cli-100/`, `tools/tests/HB-L2-wave23-amd64-parity-gate.sh` | Waves 2–3 `amd64` sysroot & `CORPUS-CLI-100` `amd64` PASS | Clean stray `HB-L4-fsevents-virtiofs-probe.c` on landing |

### Days 1–2 (Wave D1–D2) — Close 6-Layer Roadmap to 100% + Phase 7 Engine Kickoff

| Slot | Track ID | Owned Paths (Strictly Disjoint) | Dual-Arch Exit Gate (arm64 + amd64) | Dependencies & Fallback |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `HB-L6-alacritty-amd64-dock` | `Frameworks/OpenGL/`, `CoreServices/Dock/DockDefaults*`, `tools/tests/HB-L6-alacritty-gate.sh` | Unmodified `Alacritty v0.17.0` cold dual-arch PASS + Dock pin (Layer 6 → 95%) | Starts after D0 Slot 1 commits |
| 2 | `B-openssh-loopback` | `BSD/openssh/` (or `BSD/usr.bin/ssh/`, `BSD/usr.sbin/sshd/`), `etc/ssh/`, `tools/tests/B-openssh-loopback-gate.sh` | `sshd` + Ed25519 localhost `ssh`/`scp`/`sftp` SHA-256 gate PASS (Layer 3 → 100%) | Starts after D0 Slot 2/4 commits |
| 3 | `W-real-app-corpus` + `phase-status-100` | `tools/tests/corpus-app-10/`, `tools/tests/W-real-app-corpus-gate.sh`, `Docs/fleet/{ROADMAP.md,HARD-BLOCKERS.md,STATE.md}`, `../fleet/phase-status.py` | `CORPUS-APP-10` dual-arch PASS (`0` corpses); `phase-status.py` = **100%** L1–L6 | Starts after D0 Slots 1, 4, 5 commit; upgrades checks to `staged_both` |
| 4 | `P7-T1-font-stack-coretext` | `Frameworks/CoreText/`, `Frameworks/CoreGraphics/{CGFont*,Onyx2D/O2Font*}`, `Fonts/`, `tools/tests/HB-P7-typography-*` | Full Sans/Mono/Serif/Symbol/Emoji stack + cascade (`0` `.notdef`) + `2x` raster PASS | Starts immediately on first freed slot |
| 5 | `P7-T2-compositor-60hz-cursor` | `PrivateFrameworks/SkyLight/`, `CoreServices/WindowServer/`, `Kernel/Extensions/IOVirtIOGPU/`, `tools/tests/HB-P7-compositor-60hz-*` | 60Hz dirty-rect compositor + HW cursor plane + cached 9-slice shadows PASS | Starts immediately; SW cursor fallback if TCG cursor lags |

### Day 3 (Wave D3) — Window Chrome, AppKit HiDPI/Appearance, Icons, Session & Settings Backends

| Slot | Track ID | Owned Paths (Strictly Disjoint) | Dual-Arch Exit Gate (arm64 + amd64) | Dependencies & Fallback |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `P7-T3-appkit-hidpi-appearance-shortcuts` | `Frameworks/AppKit/`, `tools/tests/HB-P7-appkit-appearance-gate*` | `2x` HiDPI backing, baseline metrics, live Light/Dark `NSAppearance`, `NSStatusBar` client API & `Cmd+Q/W/M/H` PASS | Depends on `P7-T1` |
| 2 | `P7-T4-window-chrome-wm-cmdtab` | `PrivateFrameworks/SkyLight/`, `tools/tests/HB-P7-wm-chrome-gate*` | AA titlebars, hover-glyph traffic lights (Close/Min/Zoom), coalesced live resize, `Cmd+Tab` HUD, dead-port cleanup PASS | Depends on `P7-T2`; 32ms old-surface pin avoids black flash |
| 3 | `P7-T5-icns-assetscar-icon-decoder` | `Frameworks/ImageIO/`, `PrivateFrameworks/CoreUI/`, `Frameworks/CoreServices/LaunchServices/`, `tools/tests/HB-P7-icon-assets-gate*` | `.icns` (`ic07`–`ic14`) + compiled `Assets.car` `AppIcon` decode & `LS` icon cache PASS | Independent |
| 4 | `P7-T6-session-pam-launchd-teardown` | `BSD/sbin/{launchd,reboot}/`, `BSD/pam/`, `tools/tests/HB-P7-session-teardown-gate*` | Local auth check, `launchctl bootout gui/<uid>` zero-zombie sweep, clean HFS+ unmount reboot/poweroff PASS | Bounded `500ms` `SIGTERM`→`SIGKILL` prevents hang |
| 5 | `P7-T7-settings-backends-hid-audio-net` | `CoreServices/hidd/`, `Frameworks/CoreAudio/`, `Frameworks/SystemConfiguration/`, `tools/tests/HB-P7-settings-backends-gate*` | Live `hidd` key-repeat/pointer/natural-scroll, `CoreAudio` master gain/mute, and `SCDynamicStore` DNS/Wi-Fi mutators PASS | Independent; feeds Day 4 Settings & `SystemUIServer` |

### Day 4 (Wave D4) — CoreServices Desktop Shell Buildout

| Slot | Track ID | Owned Paths (Strictly Disjoint) | Dual-Arch Exit Gate (arm64 + amd64) | Dependencies & Fallback |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `P7-T8-dock-polish-stacks` | `CoreServices/Dock/`, `tools/tests/HB-P7-dock-gate*` | Frosted Dock, `.icns`/`Assets.car` icons, dots, hover/magnify, minimize tiles, right-click `Keep in Dock`/`Quit`, stacks + `~/Desktop` icons PASS | Depends on `P7-T4`, `P7-T5` |
| 2 | `P7-T9-menubar-systemuiserver` | `CoreServices/SystemUIServer/`, `tools/tests/HB-P7-menubar-statusitem-gate*` | 24pt menu bar, Apple Menu, active-app `mainMenu` switching & scrub, Wi-Fi/Sound/Appearance/Clock popovers, `NSStatusItem` host PASS | Depends on `P7-T3`, `P7-T4`, `P7-T7` |
| 3 | `P7-T10-loginwindow-lock-power` | `CoreServices/loginwindow/`, `tools/tests/HB-P7-login-logout-lifecycle-gate*` | Polished `loginwindow` (clock, avatar, auth, bad-password shake), `Lock Screen` (`⌃⌘Q`), zero-reboot `Log Out` loop, `eden.autologin=1` CI flag PASS | Depends on `P7-T4`, `P7-T6` |
| 4 | `P7-T11-system-settings-app` | `CoreServices/SystemSettings/`, `Resources/Wallpapers/`, `tools/tests/HB-P7-system-settings-gate*` | Split-view `System Settings.app` (Displays/HiDPI, Light/Dark & Wallpapers, Sound, Network/Wi-Fi, Keyboard/Mouse, Users/Auto-Login, About) PASS | Depends on `P7-T3`, `P7-T7`; 15s modeset revert timer |
| 5 | `P7-T12-dmg-mounter-gui` | `CoreServices/DiskImageMounter/`, `tools/clt/dmg/`, `tools/tests/HB-P7-dmg-mounter-gate*` | `DiskImageMounter.app` mounts `.dmg`, shows `[App ▸ Applications]` drag/one-click progress UI, copies to `/Applications`, registers in `lsd`, unmounts PASS | Depends on D0 Slot 3 (`DiskArbitration`) & `P7-T5` |

### Day 5 (Wave D5) — `.pkg` GUI Installer, Cross-Surface Choreography, AppKit Panels & Real-App Staging

| Slot | Track ID | Owned Paths (Strictly Disjoint) | Dual-Arch Exit Gate (arm64 + amd64) | Dependencies & Fallback |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `P7-T13-pkg-installer-gui` | `CoreServices/Installer/`, `tools/tests/HB-P7-pkg-installer-gate*` | 4-step `Installer.app` wizard extracts real `.pkg` via `xar`/`pkgutil`/`lsbom` with progress bar + `LSRegisterURL` PASS | Depends on D0 Slot 5 (`pkgutil` dual-arch) |
| 2 | `P7-T14-skylight-shell-choreography` | `PrivateFrameworks/SkyLight/`, `tools/tests/HB-P7-skylight-choreography-gate*` | Smooth 200ms minimize animation, lock-screen HID shield audit, tear-free live `1x ↔ 2x` HiDPI relayout, zero-flicker logout reset PASS | Depends on Wave D4 shell surfaces |
| 3 | `P7-T15-appkit-document-menus-sheets` | `Frameworks/AppKit/`, `CoreServices/pboard/`, `tools/tests/HB-P7-appkit-panels-pasteboard-gate*` | Polished `NSOpenPanel`/`NSSavePanel`, sheets, and UTF-8/RTF `NSPasteboard` `Cmd+C`/`Cmd+V` between `Alacritty.app` & Cocoa apps PASS | Depends on `P7-T3` |
| 4 | `P7-T16-coretext-hidpi-audit-fixups` | `Frameworks/CoreText/`, `Frameworks/CoreGraphics/`, `tools/tests/HB-P7-font-visual-diff-gate*` | Light & Dark mode `1x`/`2x` HiDPI kerning & stem-darkening audit across Menu Bar, Dock, Settings, and `Alacritty` (`0` clipped/blurry text) PASS | Depends on Wave D4 UI surfaces |
| 5 | `P7-T17-real-app-e2e-harness` | `tools/tests/desktop-e2e/` | Stages unmodified universal `Hex Fiend.dmg`, `CotEditor.dmg`/`MacVim.dmg`, `.pkg` fixture, QMP input driver, and PNG/frame-time verifier | Zero product dir overlap; preps Days 6–7 |

### Day 6 (Wave D6) — End-to-End Real-App Integration, Stress Soak & Dual-Arch Bug-Fix Wave

| Slot | Track ID | Owned Paths (Strictly Disjoint) | Dual-Arch Exit Gate (arm64 + amd64) | Dependencies & Fallback |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `P7-T18-gui-install-e2e-gate` | `CoreServices/{DiskImageMounter,Installer}/`, `tools/tests/HB-P7-gui-app-install-gate.sh` | QMP double-clicks `.dmg` & `.pkg` on `~/Desktop` → installs into `/Applications` → launches from Dock `/Applications` stack dual-arch PASS | Depends on `P7-T8`, `P7-T12`, `P7-T13`, `P7-T17` |
| 2 | `P7-T19-dock-menubar-ux-bugfix` | `CoreServices/{Dock,SystemUIServer}/`, `tools/tests/HB-P7-shell-ux-regression-gate.sh` | Zero-flicker menu scrub, outside-click popover dismissal, `NSStatusItem` multi-icon packing, Dock stack responsiveness dual-arch PASS | Depends on Wave D4–D5 |
| 3 | `P7-T20-settings-login-2cycle-stress` | `CoreServices/{loginwindow,SystemSettings}/`, `tools/tests/HB-P7-session-settings-stress-gate.sh` | 2 consecutive `login → Settings live mutations → Lock/Unlock → Log Out` cycles + clean `Shut Down` (`0` zombies, `0` leaked daemons) PASS | Depends on `P7-T10`, `P7-T11`, `P7-T14` |
| 4 | `P7-T21-real-apps-compat-fixes` | `Frameworks/{AppKit,Foundation}/`, `tools/tests/HB-P7-real-apps-compat-gate.sh` | Unmodified `Alacritty.app`, `Hex Fiend.app`, `CotEditor.app`, and `CORPUS-APP-10` run concurrently in desktop (`0` corpses) PASS | Strictly real-app-driven bug fixes |
| 5 | `P7-T22-gpu-compositor-pacing-amd64` | `PrivateFrameworks/SkyLight/`, `Kernel/Extensions/IOVirtIOGPU/`, `tools/tests/HB-P7-compositor-soak-gate.sh` | 500-frame multi-window drag/resize/minimize soak: `0` leaked `IOSurface` ports, `p99 < 20ms` HVF, tear-free damage rects TCG PASS | Auto-disable shadow animation on TCG if frame > 33ms |

### Day 7 (Wave D7) — Gold Master Sign-Off, Interactive Launcher & Baseline Lock

| Slot | Track ID | Owned Paths (Strictly Disjoint) | Dual-Arch Exit Gate (arm64 + amd64) | Dependencies & Fallback |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `P7-GM1-gold-desktop-choreography` | `tools/tests/desktop-e2e/`, `tools/tests/HB-P7-macos-desktop-gold-gate.sh` | Master 8-checkpoint `loginwindow → .dmg install → Alacritty + Hex Fiend + CotEditor → Menu Bar → Settings Dark/HiDPI → Lock → Logout → Re-Login → Shut Down` PASS | Release gate; blocks sign-off until `0` regressions |
| 2 | `P7-GM2-interactive-launcher-ux` | `tools/qemu/`, `Docs/DESKTOP-QUICKSTART.md` | One-command interactive QEMU desktop launcher (`1920x1080` & `2560x1600@2x` Retina, smooth pointer, IntelHDA audio, `VirtIO-FS` `Downloads` share) verified | Human daily-driver ergonomic polish |
| 3 | `P7-GM3-sysroot-hygiene-symaudit` | `tools/symaudit/`, `../coord/good.txt` | `lipo -archs` clean across both sysroots, `symaudit` `0` missing symbols across CoreServices & target apps, refresh `-good` baselines | Prevents warm-boot baseline drift |
| 4 | `P7-GM4-dashboard-roadmap-lock` | `../fleet/phase-status.py`, `Docs/fleet/{ROADMAP.md,HARD-BLOCKERS.md,STATE.md}` | `phase-status.py` reports **100% 6-Layer + 100% Phase 7 Desktop Gold**; `HARD-BLOCKERS.md` empty | Final dashboard & doc lock |
| 5 | `IDLE / Hotfix Reserve` | Unassigned unless `P7-GM1` surfaces an isolated defect | Stay idle when Slots 1–4 are green | Never invent filler breadth work |

---

## Top 5 Desktop-Polish Risks & Explicit "Do NOT Build" List

### Top 5 Risks & Mitigations
1. **Compositor Stutter from Full-Screen Copies & Per-Frame Blur:** Bake 9-slice shadow and rounded-corner masks once per scale factor, decouple the hardware cursor plane (`VIRTIO_GPU_CMD_MOVE_CURSOR`), and flush strictly unioned dirty rectangles rather than full `2560x1600` framebuffers.
2. **Synchronous `AppKit` ↔ `SkyLightServer` Mach IPC Deadlocks:** Keep all `SkyLightServer` → client notifications strictly asynchronous/one-way with bounded `32ms` compositor timeouts (pinning prior `IOSurface` during resize rather than blocking the 60Hz loop).
3. **Logout Zombie Processes & Leaked Bootstrap Ports on Re-Login:** Confine per-user services (`Dock`, `SystemUIServer`, `pboard`, `cfprefsd`) to `launchd` `gui/<uid>` so `bootout` + bounded `SIGTERM`→`SIGKILL` sweep + kernel `MACH_NOTIFY_DEAD_NAME` port cleanup guarantee clean cycle-2/cycle-3 logins.
4. **HiDPI (`2x`) Logical-vs-Physical Coordinate Confusion & Blurry Upscaling:** Keep all `SkyLight`/`hidd` window and hit-test coordinates in logical points; apply `backingScaleFactor` (`2.0`) strictly at `IOSurface` allocation, `CGContext` base CTM setup, and `@2x` `.icns`/`Assets.car` rendition lookup.
5. **Headless CI Breakage & `amd64` TCG Timing Flakiness:** Preserve `eden.autologin=1` boot-arg override for headless Layer 1–6 gates while exercising interactive `loginwindow` auth in dedicated QMP gates driven by polled readiness signals rather than fixed `sleep` delays.

### Explicit "Do NOT Build" List (Deferred Until Post-Phase 7)
- **NO Custom End-User GUI Apps:** No custom Terminal, custom multi-pane Finder/Filer file manager, custom TextEdit, custom Browser, or custom Activity Monitor.
- **NO WebKit / Browser Engine Work During Phase 7:** Park WebKit immediately after Slot #2 `JavaScriptCore.framework` commits until Phase 7 Desktop Gold reaches 100%.
- **NO Window-Manager Feature Sprawl:** Defer Mission Control/Exposé, virtual Spaces, Stage Manager, Notification Center/Widgets, Spotlight indexing, and Siri/VoiceOver.
- **NO Gatekeeper / Quarantine / TCC Nag Dialogs:** Keep `.dmg`/`.pkg` installs frictionless under EdenOS's FREEDOM policy.
- **NO Synthetic Breadth Passes:** Zero open-ended framework stubbing or standalone probes detached from real desktop defects.

---

## Post-Phase 7 (Phase 8) — Swift Toolchain, Swift+AppKit Essential Apps & SwiftUI Track
*Queued for fleet / smarter-model execution after Phase 7 Desktop Gold reaches 100% (dual-arch `arm64` + `amd64`). Note: `HB-L2-swift6-dyld` (Swift 6.2 runtime + `dyld` Foundation overlay) is already DONE.*

1. **Stage 1 — Swift 6.x Compiler & Stdlib (`swiftc` + `libswiftCore` / `libswift_Concurrency`):**
   - Build host/target `swiftc` atop our vendored `swiftlang/llvm-project` and stage full Swift runtime/stdlib + `swift-foundation` in `../build/sysroot-arm64` and `../build/sysroot-amd64`.
   - **Exit gate:** Swift CLI + `async/await` Concurrency binary compiles and runs cleanly on both `arm64` and `amd64`.
2. **Stage 2 — Darwin / ObjC / Foundation / AppKit SDK Overlays:**
   - Complete Clang `module.modulemap` coverage across `EdenOS.sdk` and stage Swift overlays (`Darwin`, `ObjectiveC`, `Dispatch`, `Foundation`, `CoreGraphics`, `QuartzCore`, `AppKit`).
   - **Exit gate:** Swift + AppKit GUI app compiles against `EdenOS.sdk` and renders cleanly on both `arm64` and `amd64`.
3. **Stage 3 — Essential Native OS Apps (Objective-C / Swift + AppKit, No SwiftUI Required):**
   - Once Stages 1–2 and Phase 7 basics are green, build/modernize **only** the core macOS-grade OS apps where no permissive pure-AppKit upstream exists (dual-arch `arm64` + `amd64`), while staying **upstream-first** everywhere a real upstream app exists (Terminal → `Alacritty.app`, Text/Code Editor → `CotEditor.app`/`MacVim.app`, Hex Editor → `Hex Fiend.app`, PDF Viewer → BSD ObjC/AppKit `Skim.app`, Archive Extraction → evaluate upstream `The Unarchiver`/`XADMaster`, plus upstream media/browser engines):
     - **`Filer.app` (`/System/Library/CoreServices/Filer.app` — macOS Finder equivalent):** Expand the 94-line `CoreServices/Filer/FilerMain.m` stub into a full native AppKit file manager (`NSSplitView` Favorites/Volumes sidebar, List `NSTableView` + Icon grid + Column `NSBrowser` views, back/forward/path bar, live search filter, `NSFileManager` copy/move/rename/Trash, `NSWorkspace` launch/"Open With", `NSPasteboard` drag-and-drop, `.dmg`/`.pkg` handoff, Get Info). *(Built natively because MIT Swift file managers require SwiftUI, `GWorkspace`/`Nimble Commander` are GPL, and `ravynOS Filer` is Qt/C++.)*
     - **`Activity Monitor.app` (`/System/Applications/Utilities/Activity Monitor.app`):** Live CPU/Memory/Disk/Network process inspector (`NSTableView` sortable by PID/User/%CPU/RSS, sparkline graphs, `SIGTERM`/`SIGKILL` quit & force-quit, process inspect) backed by EdenOS `libproc`/`sysctl`/`mach_task_info`.
     - **`Disk Utility.app` (`/System/Applications/Utilities/Disk Utility.app`):** Physical disks, partitions, and mounted volumes/DMGs sidebar; mount/unmount/eject, format/erase, First Aid (`fsck`), and disk image creation — thin AppKit shell over `DiskArbitration.framework` + `diskutil` + strict-Denim `dmg`.
     - **`Console.app` (`/System/Applications/Utilities/Console.app`):** Live streaming log & crash-report viewer (`NSTableView` with subsystem/level/process filters + `DiagnosticReports` browser) backed directly by EdenOS `logd` (`libsystem_oslog`) and `ReportCrash`.
     - **Modernize Phase 7 shell utilities** (`System Settings.app`, `DiskImageMounter.app`, `Installer.app`) and run unmodified MIT/Apache/BSD AppKit macOS apps (`CotEditor.app`, `Skim.app`, etc.).
4. **Stage 3.5 — macOS-Grade Font Rendering Architecture & License Hygiene (`P8-FONT-1`..`P8-FONT-4`, Spec: `Docs/research/macos-font-rendering-architecture.md`):**
   - Eliminates the legacy Cocotron `AppKit` `_FT` split-brain hijack (`O2Context_builtin_FT` / `KTFont_FT` / `O2Font_FT`), fixes `NSVisualEffectView` (`d.a == 0` / `< 255`) frosted-glass gamma/premultiplied blending, enables anisotropic TrueType stem darkening + `1/4-px` subpixel positioning, replaces the hand-rolled 2,215-LoC `KTShaping.m` + `fontconfig` + GPLv3 `gperf` with upstream **HarfBuzz 14.4 (`MIT`)** + existing **ICU 78.3 (`libicucore`)**, and removes **35 AGPL-3.0 `(URW)++` base35 fonts** + `27.5 MB` duplicate static `Inter` files in favor of a pure permissive OFL/Vera variable + `Noto-COLRv1.ttf` font stack:
     - **`P8-FONT-1` (`Frameworks/Onyx2D/**`, `Frameworks/CoreGraphics/**`):** Upgrade FreeType to `2.14.3+` (`FTL`), 4-way `4096`-slot (`32 MiB`-capped) `O2GlyphCache` with monotonic `_uniqueFontID` + per-face lock, `FT_LOAD_NO_HINTING` + anisotropic TrueType `FT_Outline_EmboldenXY`, 256-entry integer `SkMaskGamma`-style (`BSD-3-Clause`) dual-polarity opaque + frosted-glass LUT blitter, `CGContextSetFontSmoothingBackgroundColor`, batched `O2ContextShowGlyphsAtPositions`, drop `@"O2Context_builtin_FT"` from `O2Context.m`.
     - **`P8-FONT-2` (`SystemLibrary/Fonts/**`, `tools/stage-p7-fonts.py`, `LICENSES.md`, parallel with `P8-FONT-1`):** Remove 35 AGPL-3.0 `(URW)++` fonts + redundant static `Inter*.ttf`/`Inter.ttc`; stage pure permissive `InterVariable`, `JetBrainsMono[wght]`, `DejaVuSansMono`, `SourceSerif4Variable`, `Liberation{Sans,Serif,Mono}`, `DejaVuSans`, `NotoSansSymbols2`, and `Noto-COLRv1.ttf` identically on `arm64` & `amd64`.
     - **`P8-FONT-3` (`Libraries/HarfBuzz/**`, `Frameworks/CoreText/**`, depends on `P8-FONT-1` + `P8-FONT-2`):** Amalgamated HarfBuzz 14.4 (`MIT`) + `-licucore` (`ubidi`/`ubrk`/`uscript`); delete 2,215-LoC `KTShaping.m`, `fontconfig`, and GPLv3 `CoreText/gperf`; wire `KTFont -setVariation:` -> `CGFontCreateCopyWithVariations`, Apple `SFNS`-calibrated `opsz`+`trak` UI font table, and `hb_font_paint_glyph` `COLRv1` rendering.
     - **`P8-FONT-4` (`Frameworks/AppKit/**`, `tools/tests/HB-P7-macos-typography-gate.sh`, depends on `P8-FONT-1..3`):** Delete `AppKit/{KTFont_FT,O2Font_FT,O2Context_builtin_FT}.*`, route `NSWindow` -> `O2Context_builtin`, derive `NSScreen._backingScaleFactor` from `CGDisplayMode`, pass `NSAppearance` smoothing background color for frosted glass, fix `13pt` macOS `NSFont` defaults, wire CoreText-backed `NSStringDrawing`/`NSLayoutManager`, and pass `HB-P7-macos-typography-gate.sh --arch both` (`arm64` + `amd64` Light/Dark/Glass FWHM symmetry, `<= 0.20 px` subpixel spacing, `0` `.notdef`, chromatic `COLRv1` emoji, real-app regression `FAILS=0`).
5. **Stage 3.6 — GPU Compositor, `Metal.framework` (`AIR`/MSL) & `IOVirtIOGPU` 3D (`Venus`) (`P8-GPU-1`..`P8-GPU-4`, Spec: `Docs/research/gpu-compositor-and-metal-architecture.md`):**
   - Replaces CPU-only compositing (`~230–280 MB/frame` at `2x` Retina `2560×1600`), fixed `1920×1080` scanout DMA, and stub `SwiftShader`-only `Metal` (which cannot parse real `.metallib` AIR bitcode) with a single unified **Vulkan 1.3+ substrate** (`VirtIO-GPU Venus` on QEMU HVF/KVM, `Lavapipe`/`SwiftShader` fallback on `amd64` TCG/CI, and mainline Mesa `RADV`/`ANV`/`Honeykrisp` on bare metal — 100% permissive `MIT`/`0BSD`/`Apache-2.0`/`MPL-2.0`):
     - **`P8-GPU-1` (`Kernel/Extensions/{IOVirtIOGPU,IOSurface}/**`, `Frameworks/IOSurface/**`):** Negotiate `VIRTIO_GPU_F_RESOURCE_BLOB` + `CONTEXT_INIT` + `RESOURCE_UUID`; implement `GET_CAPSET`, `RESOURCE_CREATE_BLOB`, `SET_SCANOUT_BLOB`, `RESOURCE_MAP_BLOB`, scatter-gather `SUBMIT_3D`, and interrupt-driven fences; support dynamic `2560×1600`+ (`2x` Retina) scanout; attach VirtIO `resource_id`/`blob_id` + fence to `IOSurfaceKernelSurface`; decouple hardware `MOVE_CURSOR` plane (`arm64` + `amd64`).
     - **`P8-GPU-2` (Mesa `Venus` build scripts, `Libraries/VulkanLoader/**`, `Frameworks/OpenGL/**`, depends on `P8-GPU-1`):** Add thin `vn_renderer_eden.c` over `IOVirtIOGPUAccelUserClient` (no Linux DRM ioctl emulation); rebuild vendored `Mesa 24.3.4` dual-arch with `vulkan-drivers=['virtio']` + auto-fallback to `Lavapipe`/`SwiftShader`; wire `OpenGL.c` (`Zink`) `CGLTexImageIOSurface2D`/`CGLCopyContextFramebufferBGRA` to zero-copy Vulkan external memory; pass `HB-P8-virtio-gpu-3d-gate.sh --arch both`.
     - **`P8-GPU-3` (`Libraries/VulkanMetal/**`, `Frameworks/Metal/**`, `contrib/indium/**`, depends on `P8-GPU-1` + `P8-GPU-2`):** Vendor Darling `Indium` + `Iridium` (`mtl2spv`, `0BSD`) for Vulkan 1.3 dynamic rendering, timeline semaphores, argument buffers, and real precompiled `.metallib` (`AIR` LLVM bitcode) -> SPIR-V; add Clang MSL-IR frontend -> `Iridium` for runtime `newLibraryWithSource:`; implement 3-surface `CAMetalLayer` `IOSurface` swapchain ring; pass `HB-P8-metal-vulkan-gate.sh --arch both`.
     - **`P8-GPU-4` (`CoreServices/SkyLightServer/**`, `Frameworks/{QuartzCore,CoreVideo}/**`, depends on `P8-GPU-1` + `P8-GPU-2`):** Add direct lightweight Vulkan compositor backend (`SLVulkanCompositor.c`) with dirty-rect scissored passes, 2-pass GPU Dual-Kawase backdrop blur, analytical SDF rounded-corner/shadow/rim shaders, `SET_SCANOUT_BLOB` zero-copy present, decoupled `MOVE_CURSOR`, and `CVDisplayLink` fence pacing (preserving `EDEN_COMP_BACKEND=cpu` fallback for TCG/CI); pass `HB-P8-skylight-gpu-compositor-gate.sh --arch both` (`p99 <= 16.67 ms` @ `2x` Retina HVF, `>= 2`-pass Light/Dark visual inspection).
6. **Stage 4 — SwiftUI, `Combine`, `Observation` & `AttributeGraph` Layer (`P8-SUI-1`..`P8-SUI-4`, Spec: `Docs/research/swiftui-combine-attributegraph-architecture.md`):**
   - Two-speed, upstream-first, 100% permissive (`Apache-2.0 WITH LLVM-exception` + `MIT` + `MPL-2.0` glue; **strictly forbidding** `DarwinPrivateFrameworks` proprietary artifacts and `AGPL-3.0` forks): immediate unmodified binary ABI parity for `Observation` + `Combine`, and source-level compilation first + curated Tier-1 binary ABI parity second for `AttributeGraph` + `SwiftUICore` + `SwiftUI` compiled under canonical module names via Swift 6.2 `-module-alias` + `-enable-library-evolution`, bridged directly to EdenOS `AppKit`/`SkyLight`/`NSVisualEffectView`/`NSAppearance`/`CoreUI`/`Onyx2D`/`CoreText` (zero flat fallbacks):
     - **`P8-SUI-1` (`Libraries/SwiftOverlays/Observation/**`, `Frameworks/Combine/**`, `tools/build-combine-observation.sh`, parallel with `P8-SUI-2`):** Stage `libswiftObservation.dylib` from existing `../build/swift-src/swift/stdlib/public/Observation` (`Apache-2.0 WITH LLVM-exception`) and `Combine.framework` from `OpenCombine/OpenCombine` (`MIT`, `-module-name Combine -enable-library-evolution`, `-mno-avx -mno-avx2` on `amd64`); pass `HB-P8-combine-observation-gate.sh --arch both` using an **unmodified stock-`MacOSX.sdk` binary** (`FAILS=0`, 8/8 `Observation` + 24/24 `Combine` symbols).
     - **`P8-SUI-2` (`Frameworks/AttributeGraph/**`, `Frameworks/QuartzCore/CADisplayLink.{h,m}`, `Frameworks/AppKit/{NSView+LayoutHosting,NSViewController+Hosting}.{h,m}`, `tools/build-attributegraph.sh`, parallel with `P8-SUI-1`):** Vendor `OpenSwiftUIProject/OpenAttributeGraph` (`MIT`, C++20 + Swift, bound exclusively to the MIT C++ engine) as `AttributeGraph.framework`; add `CADisplayLink` backed by `CVDisplayLink` and AppKit hosting/layout hooks (`layout`, `fittingSize`, `intrinsicContentSize`, `viewDidChangeEffectiveAppearance`, `preferredContentSize`); pass `HB-P8-attributegraph-gate.sh --arch both` (incremental DAG recomputation delta == affected nodes only, deterministic `Subgraph` teardown, `CADisplayLink >= 30 Hz`).
     - **`P8-SUI-3` (`Frameworks/SwiftUICore/**`, `Frameworks/SwiftUI/**`, `tools/build-swiftui.sh`, depends on `P8-SUI-1` + `P8-SUI-2`):** Vendor Swift 6.2-compatible `OpenSwiftUIProject/OpenSwiftUI` (`MIT`) as `SwiftUICore.framework` + `SwiftUI.framework` via `-module-alias`; bridge `NSHostingView`/`NSHostingController`/`WindowGroup`, `.material` -> `NSVisualEffectView`/`SkyLight`, semantic `Color` -> `NSAppearance`, `Image(systemName:)` -> `CoreUI`, and `DisplayList`/`Text` -> `CALayer`/`Onyx2D`/`CoreText` (`arm64` + `amd64`).
     - **`P8-SUI-4` (`tools/build-eden-swift-sdk.sh`, `tools/tests/HB-P8-swiftui-visual-gate.sh`, `tools/tests/HB-P8-swiftui-abi-audit.py`, depends on `P8-SUI-3`):** Stage `.swiftinterface`/`.swiftmodule`/`.tbd` into `../build/sdk-edenos-{arm64,amd64}/`; pass `HB-P8-swiftui-visual-gate.sh --arch both` (`2x` Retina Light + Dark QMP PNG visual critique `>= 2` passes) and run automated Tier-1 binary-ABI symbol audit against the 470 shared core symbols.
7. **Stage 5 — Low-Latency CoreAudio (`coreaudiod` / Audio HAL / `AudioUnit`) & `AVFoundation` / `CoreMedia` / `VideoToolbox` Media Stack (`P8-MEDIA-1`..`P8-MEDIA-4`, Spec: `Docs/research/coreaudio-avfoundation-media-architecture.md`):**
   - Replaces single-client `/dev/edenaudio0` lockouts, non-RT mutex/`realloc` audio callbacks, silent `AVAudioPlayer`/`AVPlayer` stubs, missing `VideoToolbox.framework`, and static LGPL FFmpeg linkage in `AudioToolbox/Makefile` with a real-time multi-client Mach-IPC audio daemon + zero-copy `IOSurface`/Vulkan video pipeline across `arm64` + `amd64` (100% zero-GPL: `BSD` `speexdsp`/`libsamplerate`/`dav1d`/`OpenH264`/`libopus`, `Apache-2.0` `alac`, dynamic `.dylib` `LGPL-2.1+` `FFmpeg n7.1.2` `--disable-gpl --disable-nonfree --disable-version3`):
     - **`P8-MEDIA-1` (`Kernel/Extensions/{IOAudioFamily,IOVirtIOSound,EdenIntelHDA}/**`, `tools/tests/P8-MEDIA-1-kernel-audio-gate.sh`):** Multi-instance `IOAudioFamily` (`/dev/edenaudio0..N`, `mmap` DMA rings, `kqueue` period wakeups, ISR `mach_absolute_time()` timestamps, 16/24/32-bit float); new `IOVirtIOSound` (`virtio-snd`, VirtIO 1.2 §5.14) over `IOVirtIOFamily`; fix `EdenIntelHDA` (remove 30 ms IRQ-off spin, add `GET_CONN_LIST` widget graph traversal, LPIB backpressure, 256-frame periods).
     - **`P8-MEDIA-2` (`Services/coreaudiod/**`, `Frameworks/CoreAudio/**`, `tools/tests/P8-MEDIA-2-coreaudiod-gate.sh`, depends on `P8-MEDIA-1`):** Multi-client `coreaudiod` LaunchDaemon (XNU `THREAD_TIME_CONSTRAINT_POLICY`, lock-free SPSC `mach_vm_remap` client rings, 2nd-order PLL clock tracker, `speexdsp` drift SRC, `AudioServerPlugIn` C-COM host); refactor `CoreAudio.framework` to Mach IPC (`com.apple.audio.audiohald`) with `< 15 ms` HVF latency and 3-client simultaneous mix (`0` xruns).
     - **`P8-MEDIA-3` (`tools/build-math-media-upstream.sh`, `Frameworks/{AudioToolbox,CoreMedia}/**`, `Frameworks/AVFoundation/AVAudio*`, `tools/tests/P8-MEDIA-3-audiotoolbox-gate.sh`, depends on `P8-MEDIA-2`):** Switch `FFmpeg n7.1.2` to shared `/usr/lib/lib{avutil,swresample,swscale,avcodec,avformat}.dylib` (LGPL §6 hygiene, `CONFIG_GPL=0`) and stage `speexdsp`, `libsamplerate`, `dav1d`, `OpenH264`, `libopus`; make `AudioUnit`/`AUGraph`/`AudioQueue` lock-free & RT-safe; streaming `FFmpegBridge`; implement `CMTimebase`/`CMAudioClock`/`CMSampleBufferGetSampleAttachmentsArray`; wire real `AVAudioPlayer` & `AVAudioEngine`.
     - **`P8-MEDIA-4` (`Frameworks/{VideoToolbox,CoreVideo}/**`, `Frameworks/AVFoundation/{AVAssetPlayer.m,AVPlayer*,AVAssetReader*}`, `tools/tests/P8-MEDIA-4-avplayer-videotoolbox-gate.sh`, depends on `P8-MEDIA-3` + `P8-GPU-1..4`):** New `VideoToolbox.framework` (`VTDecompressionSession` via shared `libavcodec` + `dav1d` + runtime-probed `VK_KHR_video_decode_queue`, `VTCompressionSession` via `OpenH264`); planar `'420v'` `IOSurface` `CVPixelBufferPool` + vblank-locked `CVDisplayLink`; zero-copy `AVPlayer`/`AVPlayerLayer` (`VK_KHR_sampler_ycbcr_conversion` in `SkyLightServer`, `< 20 ms` A/V sync drift on real MP4/H.264+AAC & WebM/VP9+Opus).
8. **Stage 6 — Real `WebKit.framework` (`WKWebView`) & `JavaScriptCore.framework` Browser Engine (`P8-WEB-1`..`P8-WEB-4`, Spec: `Docs/research/webkit-wkwebview-architecture.md`):**
   - Replaces the synchronous CPU-only `litehtml`/`gumbo-parser` `WebKit.framework` placeholder and interpreter-only `quickjs-ng` `JavaScriptCore.framework` with a two-stage upstream WebKit cutover (**standalone `JavaScriptCore` `JSCOnly` 4-tier JIT + Wasm** → **`WPE WebKit 2.54+` Skia + `WPEPlatform-Eden` `IOSurface` 3-process isolation**), zero GPL, zero proprietary Apple SPIs, and zero duplicate vendoring (reusing EdenOS `ICU 78.3`, `libxml2`, `zlib`, `SQLite 3.46`, `OpenSSL 3.0.18`, `HarfBuzz`, `FreeType`, `Mesa Vulkan 1.3`, `FFmpeg n7.1.2`):
     - **`P8-WEB-1` (`Frameworks/JavaScriptCore/**`, `tools/build-jsc-upstream.sh`, `tools/tests/P8-WEB-1-jsc-gate.sh`):** Cross-build upstream `WebKit/Source/{WTF,bmalloc,JavaScriptCore}` (`-DPORT=JSCOnly`, LLInt/Baseline/DFG/FTL JIT + Wasm under FREEDOM `MAP_JIT`, linking `Libraries/ICU/`); re-export full Apple C API (`Promises`/`Symbols`/`BigInt`/`JSStringRefCF`), retarget `JSCoreObjC.m` (`JSContext`/`JSValue`/`JSExport`), and retire `quickjs-ng` (`arm64` + `amd64`, JIT tier-up `>= 10x` vs `--useJIT=false`).
     - **`P8-WEB-2` (`Libraries/WebKitEngine/**`, `tools/build-wpewebkit.sh`, `tools/tests/P8-WEB-2-wpe-engine-gate.sh`, depends on `P8-WEB-1` + `P8-FONT-1..3`):** Cross-build minimal dynamic `LGPL-2.1` runtime (`GLib/GIO`, `libsoup 3`, `glib-networking` OpenSSL, `libnghttp2`) + `WPE WebKit 2.54+` (`-DPORT=WPE`, Skia backend, 3-process `UIProcess`/`WPEWebProcess`/`WPENetworkProcess` over UNIX `socketpair()`); implement `WPEPlatform-Eden` exporting `2x` Retina `BGRA8` `IOSurface` frames (`arm64` + `amd64`).
     - **`P8-WEB-3` (`Frameworks/WebKit/**`, `tools/tests/P8-WEB-3-wkwebview-gate.sh`, depends on `P8-WEB-2`):** Replace `WKLiteHTMLContainer`/`WKLiteHTMLDocument`/`WKJSBridge` with `WKWPEBridge.mm`; composite `2x` Retina `IOSurface` frames onto `WKWebView.layer`; wire full AppKit mouse/scroll/keyboard/IME/clipboard/cursor input, `WKScriptMessageHandler`(+`WithReply`), `WKURLSchemeHandler`, real `WKHTTPCookieStore`/`WKWebsiteDataStore`/`WKContentRuleListStore`, `WKUIDelegate`, PDF/Find/Web Inspector, and legacy `WebView` (`arm64` + `amd64` + Light/Dark QMP PNG verification).
     - **`P8-WEB-4` (`Libraries/WebKitEngine/{media-plugins,angle-vulkan}/**`, `tools/tests/P8-WEB-4-webgl-media-gate.sh`, depends on `P8-WEB-3` + `P8-GPU-1..4` + `P8-MEDIA-1..4`):** Enable `ANGLE` Vulkan 1.3 (`WebGL 1/2` + GPU Skia over `P8-GPU-2` Mesa `Venus`/`Lavapipe`) and HTML5 `<video>`/`<audio>`/MSE/WebAudio via minimal `LGPL-2.1` `GStreamer`/`gst-libav` (linking `P8-MEDIA-3` shared `FFmpeg n7.1.2`) + `gst-edenaudio` (`coreaudiod`) & `gst-edenvideo` (`VideoToolbox` → `IOSurface`), verified dual-arch (`arm64` + `amd64`).
9. **Stage 7 — Multi-Monitor Mixed-HiDPI Displays, ColorSync Wide-Gamut Pipeline & `IOHIDSystem` / Trackpad / `CGEventTap` Input (`P8-UX-1`..`P8-UX-4`, Spec: `Docs/research/display-colorsync-hid-input-architecture.md`):**
   - Replaces the buggy 1,915-LoC hand-rolled `ColorSync` CMM (`mft2` OOB read, ICC v4 `mAB `/`mBA ` CLUT offset bug, `ARGB` alpha-as-red corruption, `CGSetDisplayTransferByTable` UAF, missing PNG `cICP` decode), single-scanout `IOVirtIOGPU`/compositor hardcoding, env-var `NSScreen` scale, flat linear mouse scaling, dropped scroll/multitouch events, and stubbed `CGEventTap` with a 100% permissive upstream-first stack (`LittleCMS 2` `MIT`, `libdisplay-info` `MIT`, `libxkbcommon` + `xkeyboard-config` `MIT`, selective `libinput` `MIT` accel/gesture/palm FSM extracts + native `MPL-2.0` `eden-hidd`, zero GPL/LGPL, zero TCC/Accessibility blocks under FREEDOM policy):
     - **`P8-UX-1` (`contrib/lcms2/**`, `Frameworks/ColorSync/**`, `Frameworks/CoreGraphics/{CGColorSpace.m,CGColorConversionInfo.m,CGDirectDisplay.m}`, `Frameworks/Onyx2D/O2ColorSpace.m`, `Frameworks/ImageIO/CGImageSource.m`, `tools/tests/HB-P8-colorsync-gamut-gate.sh`):** Vendor `LittleCMS 2` (`MIT`); replace `ColorSyncICC.c`/`ColorSyncTransform.c` internals (fixing `mft2`, v4 `mAB `/`mBA `, `ARGB` alpha offset, BPC, Bradford adaptation, FP16/10-bit, profile MD5) with 3×3 linear matrix + 33³ FP16 3D LUT GPU export; implement `CGColorConversionInfoConvertData`, `CGDisplayCopyColorSpace`, and fix `CGSetDisplayTransferByTable` ptr/UAF bugs; remove 256-entry `O2ColorSpace` cap; add PNG `cICP` decode in `CGImageSource.m` (`arm64` + `amd64`, max $\Delta E_{2000} < 0.5$ vs macOS host).
     - **`P8-UX-2` (`contrib/libdisplay-info/**`, `Kernel/Extensions/IOVirtIOGPU/**`, `Frameworks/SkyLight/**`, `CoreServices/SkyLightServer/**`, `Frameworks/AppKit/{NSScreen.m,NSWindow.m,NSView.m}`, `tools/tests/HB-P8-multimonitor-hidpi-gate.sh`, depends on `P8-UX-1` + `P8-GPU-4`):** Vendor `libdisplay-info` (`MIT`); enable `IOVirtIOGPU` multi-scanout (`max_outputs=2..4`), per-scanout EDID, `VIRTIO_GPU_EVENT_DISPLAY` hot-plug, and active-scanout hardware cursor; add multi-display logical desktop (`sl_display_output_t[]`), per-display `backing_scale` + `CGColorSpace`, linear-light Vulkan color-management + Night Shift 1D LUT shader, and straddling-window compositing; wire `[NSScreen screens]`, EDID names/DPI, `NSWindow.colorSpace`, and live `NSWindowDidChangeBackingPropertiesNotification`/`NSWindowDidChangeScreenNotification` on `1x`↔`2x` drag (`arm64` + `amd64`, 0 torn frames).
     - **`P8-UX-3` (`contrib/libxkbcommon/**`, `contrib/xkeyboard-config/**`, `Kernel/Extensions/EdenVirtIOHID/**`, `Kernel/Extensions/EdenXHCIPort/EdenXHCIHID.cpp`, `Kernel/Extensions/IOHIDFamily/hidd/**`, `Frameworks/CoreServices/CoreServices.c`, `Frameworks/Carbon/Carbon.c`, parallel with `P8-UX-1`):** Switch `EdenVirtIOHID` to interrupt-driven completion + add `REL_WHEEL`/`HWHEEL`/`REL_WHEEL_HI_RES` + `ABS_MT_*` Type B slots; add USB HID Digitizer/PTP multitouch & `AC Pan` to `EdenXHCIHID.cpp`; add macOS velocity-dependent pointer acceleration + sub-pixel accumulator, 60/120 Hz exponential-decay inertial scroll + instant tap-to-stop, and MIT-derived palm-rejection + 2F/3F/4F gesture FSMs to `eden-hidd`; wire `libxkbcommon` (`MIT`) behind `UCKeyTranslate`/`TISInputSource` for international layouts & dead keys (`arm64` + `amd64`).
     - **`P8-UX-4` (`Frameworks/CoreGraphics/CGEvent.m`, `Frameworks/AppKit/{NSEvent.subproj/**,NSResponder.m}`, `CoreServices/SkyLightServer/SkyLightServer.c`, `tools/tests/HB-P8-hid-gestures-eventtap-gate.sh`, depends on `P8-UX-3`):** Implement `CGEventTapCreate`/`Enable`/`Post` + `CGEventPost` + `CGEventSource*State` + `CGEventKeyboardGetUnicodeString` in `SkyLightServer` & `CGEvent.m` (1.0 s timeout watchdog, zero TCC/Accessibility blocks under FREEDOM policy); route `kIOHIDEventTypeScroll`/`Zoom`/`Rotation`/`NavigationSwipe` in `SkyLightServer.c`; populate `NSEvent` `hasPreciseScrollingDeltas`/`phase`/`momentumPhase`/`magnification`/`rotation` and dispatch `magnifyWithEvent:`/`rotateWithEvent:`/`swipeWithEvent:`/`smartMagnifyWithEvent:` through `NSWindow.sendEvent:` → `NSResponder` (`arm64` + `amd64`, `FAILS=0`).
10. **Stage 8 — Unified Networking (`Network.framework` / `CFNetwork` / `NSURLSession` / `configd`), Bonjour (`mDNSResponder`) & `Security.framework` (`securityd` Keychain, `SecTrust` & OpenSSL 3.5 TLS 1.3) (`P8-NET-1`..`P8-NET-4`, Spec: `Docs/research/networking-bonjour-security-keychain-architecture.md`):**
   - Eliminates three-way TLS fragmentation (hand-rolled non-constant-time `SecEdenTLS.c`, mismatched `/usr/local/lib` `dlopen` in `nw_tls_bridge.c`, EOL static OpenSSL 3.0.18 in `libcurl`), dropped HTTP request headers (`extra_headers = NULL` in `EdenHTTPSURLProtocol.m`/`CFNetworkEden.c`), stubbed `NSHTTPCookieStorage`/`NSURLCredentialStorage`, split-brain `SystemConfiguration` (`EdenSC.c` 20 ms plist polling vs Mach MIG `configd`), always-online `nw_path_monitor`, broken `NSNetService`/`CFNetServices` + `.local` unicast stalls, and plaintext `EDENKC01` Keychain files — replacing them with **one shared OpenSSL 3.5 LTS (`Apache-2.0`)** engine + `nghttp2`/`ngtcp2`/`nghttp3`/`c-ares` (`MIT`) + upgraded `libcurl` H2/H3 + Mozilla `cacert.pem` (`MPL-2.0`) + in-tree `mDNSResponder`/`SQLite3` + native `securityd`/`configd` (`MPL-2.0`, 0 GPL/AGPL, 0 duplicate vendoring, FREEDOM-policy seamless login unlock):
     - **`P8-NET-1` (`tools/build-net-crypto-upstream.sh`, `Frameworks/Security/**`, `Services/securityd/**`, `tools/tests/HB-P8-NET-1-security-keychain-gate.sh`, parallel with `P8-NET-2`):** Stage shared OpenSSL 3.5 LTS (`lib{crypto,ssl}.3.dylib`), `nghttp2`, `ngtcp2`+`libngtcp2_crypto_ossl`, `nghttp3`, `c-ares`, and Mozilla `cacert.pem` (`/etc/ssl/cert.pem`) dual-arch; replace hand-rolled `SecEdenTLS.c`/`SecEdenRSA.c`/`SecEdenEC.c` with OpenSSL 3.5 (TLS 1.3 X25519/ChaCha20/ALPN/mTLS/Ed25519); wire `SecTrust` to OpenSSL `X509_STORE` + user/admin `SecTrustSettings` + IDNA/IPv6 SAN + OCSP; implement encrypted `securityd` over in-tree `SQLite3` + AES-256-GCM/PBKDF2 (auto-unlocked on login per FREEDOM policy, zero plaintext `.keychain-db` or `.pw` files); `FAILS=0` on `arm64` + `amd64`.
     - **`P8-NET-2` (`SysApps/{configd,ipconfigd,mDNSResponder}/**`, `BSD/usr.sbin/mDNSResponder/**`, `Frameworks/SystemConfiguration/**`, `Libraries/Libsystem/libsystem_info/lookup.subproj/{search_module.c,mdns_module.c}`, `Frameworks/Foundation/NSNetService/**`, `tools/tests/HB-P8-NET-2-configd-bonjour-gate.sh`, parallel with `P8-NET-1`):** Switch `configd` to `PF_ROUTE` event loop publishing IPv4/IPv6/DNS/Proxies with Mach notifications; migrate `SystemConfiguration` (`EdenSC.c`) from plist polling to Mach MIG `configd` + live `SCNetworkReachability` callbacks & `SCPreferences*`; upgrade `ipconfigd` to multi-NIC `PF_ROUTE` DHCPv4/IPv6 publishing to `configd`; drop `mDNSResponder` privileges to non-root & strip `-debug`; route `.local` directly to `mdns` ahead of `edenresolv`; wire `NSNetService`/`NSNetServiceBrowser` to `libdns_sd` (`arm64` + `amd64`, `FAILS=0`).
     - **`P8-NET-3` (`Frameworks/Network/**`, `Libraries/Libsystem/libsystem_network/**`, `tools/tests/HB-P8-NET-3-network-framework-gate.sh`, depends on `P8-NET-1` + `P8-NET-2`, parallel with `P8-NET-4`):** Link `libsystem_network` directly to sysroot OpenSSL 3.5 + `c-ares` + `ngtcp2` + `libdns_sd` (removing `/usr/local/lib`/`/opt/homebrew` `dlopen`); implement RFC 8305 Happy Eyeballs v2, OpenSSL 3.5 TLS 1.3 + ALPN/mTLS/OCSP/resumption, `nw_protocol_ws`, `nw_protocol_quic`, `nw_browser_*`, dual-stack `nw_listener` + Bonjour advertise; fix `nw_path_monitor` to exclude `IFF_LOOPBACK` and require a valid route (`arm64` + `amd64`, `FAILS=0`).
     - **`P8-NET-4` (`tools/build-sysroot-pcre-curl.sh`, `Frameworks/CFNetwork/**`, `Frameworks/Foundation/{NSURLSession.m,NSURL/**,NSHTTPCookie/**}`, `tools/tests/HB-P8-NET-4-urlsession-gate.sh`, depends on `P8-NET-1` + `P8-NET-2`, parallel with `P8-NET-3`):** Rebuild `libcurl.4.dylib` with OpenSSL 3.5 + `nghttp2` + `ngtcp2` + `nghttp3` + `c-ares` + `zstd`; re-architect `NSURLSession` (`dataTask`/`downloadTask`/`uploadTask`) over `curl_multi` + `libdispatch` (real connection pooling, H2/H3, full headers, redirects, `NSURLAuthenticationChallenge`, cancel) and `StreamTask`/`WebSocketTask` over `Network.framework`; implement SQLite `NSHTTPCookieStorage`, Keychain-backed `NSURLCredentialStorage`, and RFC 9111 `NSURLCache`; enable in-tree Apple OSS `CFNetServices.c` and `CFNetworkCopySystemProxySettings`/PAC (`arm64` + `amd64`, `FAILS=0`).
