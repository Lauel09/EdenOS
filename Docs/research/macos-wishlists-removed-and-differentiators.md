# macOS Wishlists, Beloved Removed Features & Freedom Differentiators for EdenOS

**Date:** 2026-12-21  
**Target Architectures:** `arm64` + `amd64` (dual-arch parity)  
**Scope:** Product, technical, upstream-licensing, and legal-hygiene research defining how EdenOS becomes *genuinely better than macOS* — not merely a compatible clone — while staying 100% clean-room, permissively licensed, and ABI-faithful.

---

## 1. Executive Summary

Binary compatibility with macOS gets EdenOS to the starting line; **owner sovereignty and fixing fifteen years of Apple's desktop neglect** are what make power users, developers, and engineers *choose* EdenOS over macOS.

Across Hacker News, `r/MacOS`, `r/apple`, MacRumors, TidBITS, Daring Fireball, Eclectic Light Company, and Michael Tsai's blog (2020–2026), user frustration with macOS converges on a single structural diagnosis: **Apple increasingly treats macOS as a locked-down iOS accessory and services funnel rather than a general-purpose workstation.** That strategic drift has created three high-leverage openings for EdenOS:

1. **Restore workstation ergonomics Apple broke or deleted:** Classic scannable grid-based Settings (vs. Ventura+ System Settings' narrow iOS sidebar), fast block-level disk recovery (vs. Apple Silicon's slow single-volume SMB Share Disk), dependable disk/network diagnostics, and bootable OS rollback (which Apple Silicon's Sealed System Volume killed for classic clones).
2. **Ship the "day-one tax" utilities every macOS power user currently pays third parties to install:** Per-app volume mixing (`SoundSource`), per-window `Alt-Tab` + real keyboard tiling (`AltTab`, `Rectangle`, `AeroSpace`), arbitrary HiDPI scaling + DDC/CI monitor control (`BetterDisplay`, `MonitorControl`), independent mouse/trackpad scroll & acceleration (`LinearMouse`), cross-OS filesystems (`Paragon NTFS/extFS`), and fast local clipboard history (`Maccy`/`Paste`).
3. **Deliver genuine owner freedom Apple will never ship for business/lock-in reasons:** Zero Gatekeeper/notarization blocking, zero monthly TCC screen-recording nags, zero unremovable 30 GB+ AI model downloads (macOS 27 Golden Gate), zero iCloud/Apple Account nagging, native Vulkan 1.3 + open eGPU support, and open-standard local device sharing (`LocalSend`) instead of walled-garden protocols.

**The Sharpest EdenOS Thesis:**  
> *Run your macOS apps natively without asking Apple's permission, without paying a $150 third-party utility tax to fix basic desktop ergonomics, without 30 GB of mandatory AI bloat, and without surrendering root control of your own hardware.*

Every shortlisted feature below passes **five mandatory vetting gates**: (1) 100% legal/trademark/clean-room safe, (2) zero macOS ABI/AppKit/SwiftUI breakage, (3) owner-first freedom with privacy/network/GPU features **OFF by default**, (4) strictly permissive upstream-first libraries (**zero GPL/AGPL/LGPL**), and (5) **dual-arch (`arm64` + `amd64`) parity**.

---

## 2. Evidence-Backed Findings (3 Community Buckets)

### Bucket 1: Beloved Features macOS Had and Removed

Community sentiment cleanly separates **workflow regressions** (high-value targets for EdenOS) from **pure nostalgia** (low-priority or optional).

| Removed / Degraded Feature | Cutoff / Era | Recurring Community Evidence & Workflow Impact | Verdict |
| :--- | :--- | :--- | :--- |
| **Classic System Preferences** | Replaced by System Settings in macOS 13 Ventura (2022); window-resizing further restricted behind a flag in macOS 27 Golden Gate (2026) | Fixed-width iOS-style scrolling sidebar never shows all panes at once; lost customizable pane hiding, instant search focus on open, keyboard navigation in Notification lists, Energy Saver shutdown/wake scheduling GUI (forcing `pmset`), and Login Items "Hide" checkbox; proliferated modal sub-sheets ([Michael Tsai 2022](https://mjtsai.com/blog/2022/06/08/system-settings/), [Hidden Login Items](https://mjtsai.com/blog/2022/11/07/hidden-login-items-on-ventura/), [macOS 27 Golden Gate](https://mjtsai.com/blog/2026/09/14/macos-27-golden-gate/)). | **High-Value Workflow** |
| **Target Disk Mode (Block-Level)** | Replaced by Share Disk on Apple Silicon | Apple Silicon's Share Disk requires booting into Recovery → Utilities → Share Disk, serves over **SMB** (slow on small files), shares only **one volume at a time**, and fails completely if Recovery won't boot; Apple restricts DFU data-recovery tooling to AASPs ([Eclectic Light 2026](https://eclecticlight.co/2026/03/10/recover-files-from-a-sick-mac/), [Eclectic Light 2023](https://eclecticlight.co/2023/08/18/how-to-recover-files-from-a-near-dead-mac/)). | **High-Value Workflow** |
| **Bootable External Clones** | Effectively broken by Apple Silicon SSV (macOS 11+) | Sealed/Signed System Volume boot requirements ended simple instant-rollback external clones (`SuperDuper!`, `Carbon Copy Cloner`). Howard Oakley notes *"bootable clones are a thing of the past"* for most Mac users ([Eclectic Light 2021](https://eclecticlight.co/2021/05/25/can-you-create-an-external-bootable-disk-by-cloning-an-m1-mac/), [Eclectic Light 2025](https://eclecticlight.co/2025/03/31/external-boot-disks-structure-and-problems/)). | **High-Value Workflow** (solved better via atomic snapshots) |
| **Classic Disk Utility & Network Utility** | Disk Utility rewritten in El Capitan (2015); Network Utility removed; AFP/Time Capsule dropped in macOS 27 (2026) | Disk Utility still suffers partition-sizing locks, unformatted disk detection bugs, and Recovery-only backup checks in Dec 2026 ([Michael Tsai Dec 2026](https://mjtsai.com/blog/2026/12/07/disk-utility-needs-loving-care-and-attention/), [May 2022](https://mjtsai.com/blog/2022/05/26/will-disk-utility-ever-work-properly/)). Network Utility's removal spawned third-party replacements like **Neo Network Utility 2.0** and **DerPinger** ([Michael Tsai 2025](https://mjtsai.com/blog/2025/10/14/neo-network-utility-2-0/), [2023](https://mjtsai.com/blog/2023/12/11/where-have-the-network-tools-gone/)). *(Note: "Repair Permissions" itself is technically obsolete under modern UNIX/packaging; [Eclectic Light 2025](https://eclecticlight.co/2025/10/27/should-you-repair-permissions/).)* | **High-Value Workflow** (minus Repair Permissions) |
| **Launchpad (Spatial App Grid)** | Removed in macOS 26 Tahoe (June 2025) | Replaced with an auto-populated Spotlight "Apps" view; users lost manual spatial folders/pages for muscle memory, while Tahoe Spotlight suffered slowness/crashes. Apple even blocked App Store updates to third-party replacement **AppGrid** under Guideline 5.2.5 ([Michael Tsai 2025](https://mjtsai.com/blog/2025/06/10/macos-tahoe-26-announced/), [AppGrid Blocked 2026](https://mjtsai.com/blog/2026/03/24/appgrid-updates-blocked-from-app-store/), [r/apple](https://www.reddit.com/r/apple/comments/1lzmgpo/you_can_bring_back_launchpad_in_macos_26_but_you/)). | **Mixed** (opt-in spatial grid is cheap to offer) |
| **Cover Flow (Visual 3D Media Flip)** | Removed from iTunes 11 (2012) & Finder | Polarizing on HN: some call it a gimmick, others still miss flipping rapidly through image/album folders and call Finder's Gallery View a *"poor substitute"* ([TidBITS 2012](https://tidbits.com/2012/12/04/itunes-11-the-features-apple-removed-and-alternatives/), [HN 2023](https://news.ycombinator.com/item?id=37875193)). | **Mostly Nostalgia / Niche Visual Utility** (opt-in view mode only) |
| **32-bit App Longevity** | Dropped in macOS 10.15 Catalina (2019) | Permanently broke legacy utilities, scientific tools, and vintage games ([Michael Tsai 2020](https://mjtsai.com/blog/2020/11/09/updating-to-catalina-finally/), [HN 2026](https://news.ycombinator.com/item?id=48137145)). | **Preservation** (constrained by ARM64 silicon lacking AArch32 EL0) |
| **Classic Dashboard** | Removed in Catalina (2019) | Missed by a vocal niche for a one-key ephemeral overlay (calculators, scratchpads, unit converters) that stays off the desktop ([HN 2023](https://news.ycombinator.com/item?id=37875193)). | **Mixed / Niche** (defer to post-Phase 8) |

---

### Bucket 2: Features macOS Should Have Had / Users Still Beg For Today

The strongest empirical signal of unmet macOS demand is the **thriving ecosystem of paid and open-source utilities** users install on day one of every fresh Mac setup:

1. **Native Per-App Volume Mixer & Device Routing:** macOS still lacks per-app volume sliders and per-app output/input device selection. Users routinely pay for **SoundSource** or wrestle with **Background Music** ([HN 2026 – SoundSource](https://news.ycombinator.com/item?id=47843665), [HN 2026 – Audio Redirection](https://news.ycombinator.com/item?id=47840958), [HN – Background Music](https://news.ycombinator.com/item?id=11514281)).
2. **Per-Window `Alt-Tab` Switcher & Real Tiling Window Management:** Native `Cmd-Tab` switches *apps*, not windows, ignores minimized windows, and won't open a window for windowless apps. Even after macOS 15 Sequoia added basic snapping, users call it *"primitive"* compared to automatic tiling, keyboard workspace jumping (`Meta+<#>`), and focus-follows-mouse—keeping **AltTab**, **Rectangle**, **Magnet**, **AeroSpace**, **yabai**, and **Amethyst** indispensable ([HN 2026](https://news.ycombinator.com/item?id=47474967), [HN 2025/2026 – AeroSpace vs Sequoia](https://news.ycombinator.com/item?id=46213747), [HN 2024 – AltTab & Rectangle](https://news.ycombinator.com/item?id=40429010)).
3. **Arbitrary HiDPI / Fractional Display Scaling & DDC/CI Hardware Control:** macOS assumes 2x Apple Retina displays; 1080p/1440p and non-integer 4K setups suffer blurry text or wasteful oversized framebuffer downscaling, and in 2026 users reported new M4/M5 HiDPI restrictions on 4K displays. Built-in Mac HDMI ports also frequently break DDC/CI hardware brightness/volume via internal converters—driving huge adoption of **BetterDisplay**, **Lunar**, and **MonitorControl** ([HN 2026 – M4/M5 HiDPI 4K Limitation](https://news.ycombinator.com/item?id=47569502), [HN 2026 – Coding Resolutions](https://news.ycombinator.com/item?id=47570223), [HN 2024 – Sub-4K on Apple Silicon](https://news.ycombinator.com/item?id=41987359), [HN 2022 – HDMI/DDC](https://news.ycombinator.com/item?id=31828755)).
4. **Native Read/Write Linux & Windows Filesystems (`ext4`, `NTFS`):** NTFS remains read-only; `ext4`/Btrfs/XFS have zero native support. Users resent exFAT corruption risks, paying for flaky **Paragon NTFS/extFS**, or weakening Apple Silicon boot security to load **macFUSE** kexts ([HN 2026 – No Cross-OS FS](https://news.ycombinator.com/item?id=46532011), [HN 2023 – Paragon extFS](https://news.ycombinator.com/item?id=37663532), [HN 2025 – FSKit](https://news.ycombinator.com/item?id=44259974)).
5. **Independent Mouse vs. Trackpad Scroll Direction & Acceleration:** System Settings displays *separate* Mouse and Trackpad "Natural Scrolling" toggles that secretly flip each other, while non-Apple mouse wheels exhibit erratic scroll acceleration—driving users to **LinearMouse**, **Mos**, **Scroll Reverser**, and **SteerMouse** ([HN 2021 – LinearMouse](https://news.ycombinator.com/item?id=27485051), [HN 2022 – Mouse Acceleration](https://news.ycombinator.com/item?id=31168270)).
6. **Fast Local Clipboard History:** Even after macOS 26 Tahoe introduced Spotlight Clipboard History, MacRumors users report slow performance and missing items, sticking with **Maccy**, **Paste**, **Raycast**, **Alfred**, and **CopyQ** ([HN 2024](https://news.ycombinator.com/item?id=40648404), [HN 2022 – Maccy](https://news.ycombinator.com/item?id=31867121), [MacRumors 2026](https://forums.macrumors.com/threads/does-anyone-know-how-spotlight-clipboard-history-is-stored-internally.2483728/)).
7. **Finder Quality-of-Life Gaps:** No native `Cmd+X` cut for files (only hidden `Cmd+Opt+V`), destructive folder *Replace* instead of predictable *Merge* when dragging/moving folders, no dual-pane view, and cramped filename truncation—sustaining **Command X**, **Path Finder**, and **Commander One** ([r/MacOS 2026 – Cmd+X](https://www.reddit.com/r/MacOS/comments/1s27gay/if_mac_allows_to_cut_command_x_and_paste_text_why/), [r/MacOS 2025 – Merge Folder](https://www.reddit.com/r/MacOS/comments/1idxma6/is_there_any_way_to_always_show_merge_folder/), [r/MacOS 2024 – Moving Folder Merge](https://www.reddit.com/r/MacOS/comments/1b2y8i6/moving_a_folder_over_a_folder_with_the_same_name/), [HN 2021](https://news.ycombinator.com/item?id=28084159)).
8. **Multi-Monitor Dock & Spaces Sanity:** The Dock jumps uncontrollably between stacked/side-by-side monitors with no "Pin Dock to Primary Display" toggle, and toggling "Displays have separate Spaces" causes unwanted Menu Bar/Dock side effects ([HN 2026 – Dock Jumping](https://news.ycombinator.com/item?id=47000363), [HN 2025 – DockFlow](https://news.ycombinator.com/item?id=44064057), [HN 2024](https://news.ycombinator.com/item?id=40166268)).

---

### Bucket 3: High-Value Power-User & Freedom Features Apple Refuses to Ship

These are not engineering limitations—they are deliberate platform-control and ecosystem-lock-in choices:

- **Freedom from Gatekeeper, Notarization & Quarantine Friction:** macOS 15 Sequoia removed the `Control-click → Open` override for unsigned apps, making independent distribution without a paid Apple Developer account *"virtually impossible"* ([Michael Tsai 2024](https://mjtsai.com/blog/2024/07/05/sequoia-removes-gatekeeper-contextual-menu-override/)). macOS 15.4 extended Gatekeeper blocks even to unrecognized document extensions ([Michael Tsai 2025](https://mjtsai.com/blog/2025/07/15/gatekeeper-change-in-macos-15-4/)), and notarization has been used for non-malware policy revocations ([Michael Tsai – Notarization](https://mjtsai.com/blog/tag/notarization/)).
- **Freedom from TCC Nag Fatigue:** Sequoia's recurring monthly screen-recording re-authorization prompts (initially weekly/per-reboot) and Local Network Privacy popups punish everyday power-user apps (`Keyboard Maestro`, `Bartender`, `xScope`, `Default Folder X`) with no permanent user-facing opt-out ([Michael Tsai 2024 – Screen Recording](https://mjtsai.com/blog/2024/08/08/sequoia-screen-recording-prompts-and-the-persistent-content-capture-entitlement/), [Local Network Privacy](https://mjtsai.com/blog/2024/10/02/local-network-privacy-on-sequoia/), [Eclectic Light – TCC 2025](https://eclecticlight.co/2025/11/08/explainer-permissions-privacy-and-tcc/)).
- **Zero Telemetry, Zero iCloud Nagging & Zero Forced AI Downloads:** Users declining iCloud face persistent red Settings badges and background `accountsd` phone-home traffic ([HN 2024 – No iCloud](https://news.ycombinator.com/item?id=40641125), [HN – Little Snitch](https://news.ycombinator.com/item?id=40637094)). Worse, **macOS 27 Golden Gate (2026)** removed the UI toggle to disable Apple Intelligence and auto-downloads **30 GB+** of local AI models, forcing enterprises to block the OS or use Recovery/SIP-disabled CLI deletion scripts ([Daring Fireball Oct 2026](https://daringfireball.net/linked/2026/10/06/cli-tool-removes-apple-intelligence-from-macos-27), [r/apple Sept 2026](https://www.reddit.com/r/apple/comments/1woedh5/apple_intelligence_taking_up_30gb_on_some_macs/)).
- **GPU & Hardware Freedom (Native Vulkan + eGPU):** Apple deprecated OpenGL, refused native Vulkan (forcing `MoltenVK` translation gaps), and blocked eGPUs on Apple Silicon—forcing enthusiasts to tunnel RTX 5090s into Linux VMs just to get discrete GPU compute ([HN 2026 – RTX 5090 & M4 Air](https://news.ycombinator.com/item?id=48137145), [HN 2019 – eGPU & Vulkan](https://news.ycombinator.com/item?id=20339478)).
- **Open Cross-Platform Local Sharing:** AirDrop locks file sharing to Apple hardware and proprietary AWDL/BLE protocols. Users overwhelmingly adopt **LocalSend** (Apache-2.0, HTTPS/REST over LAN) to share seamlessly across macOS, Linux, Windows, Android, and iOS ([HN 2026 – LocalSend](https://news.ycombinator.com/item?id=47933208), [HN 2023](https://news.ycombinator.com/item?id=37938183)).

---

## 3. The Vetted Top 14 Shortlist (Ranked)

All 14 candidates below are ranked by **user impact × differentiation × feasibility** and have passed all five vetting gates (legal/IP, macOS ABI compatibility, freedom/opt-in, permissive upstream-first, and `arm64` + `amd64` parity).

### #1. Owner Sovereignty & Zero-Nag Policy (`Owner Policy`)
- **Bucket:** Freedom
- **Why users want it:** Eliminates the single biggest 2024–2026 macOS pain point: Gatekeeper unsigned-app blocks, notarization dependency, monthly TCC screen-recording nags, SIP/SSV root lockouts, iCloud badges, `accountsd` phone-home, and unremovable 30 GB+ AI downloads.
- **Compatibility impact:** Zero breakage. Standard UNIX users/groups/permissions, `root`, OpenPAM, full-disk encryption, and `pf` firewall remain intact. Apps querying TCC/SecAssessment APIs receive clean "authorized by owner" responses rather than failing or crashing.
- **Legal / IP check:** 100% Green. Pure OS security policy; zero Apple trademarks or proprietary code.
- **Upstream-first path:** Existing EdenOS `FREEDOM` policy + OpenPAM (BSD-3-Clause), OpenSSH (BSD), `pf` (ISC/BSD), and clean-room `Security.framework` / `TCC` compatibility shims (`Kernel`, `Frameworks/Security`, `Services`).
- **Dual-arch (`arm64` + `amd64`):** Identical behavior across both architectures; UEFI Secure Boot enrollment is user-owned (custom MOK/keys or disabled), never vendor-locked.
- **Default state:** **ON by default** (foundational OS invariant; zero telemetry, zero cloud accounts, zero silent background downloads).
- **Complexity tier:** **Quick Win** (already codified in `AGENTS.md` + `GEMINI.md`; enforced across security & OOBE tracks).

---

### #2. Native Per-App Volume Mixer & Audio Router (`AudioStage`)
- **Bucket:** Wanted Now
- **Why users want it:** Genuine daily workstation differentiator—silences noisy browser tabs, lowers Slack/Zoom relative to music, and routes specific apps to headphones vs. studio monitors without paying for SoundSource or installing fragile virtual loopback drivers.
- **Compatibility impact:** 100% compatible. Unmodified macOS apps continue using standard `CoreAudio` / `AudioUnit` / `AVAudioEngine` / `AUHAL` APIs; gain scaling and output routing happen transparently per client Mach connection (PID + bundle ID) inside `coreaudiod` before final hardware mixdown.
- **Legal / IP check:** 100% Green. Original name (`AudioStage`); rejects GPL `BlackHole` (GPL-3.0) and `Background Music` (GPL-2.0 + Apple Sample Code).
- **Upstream-first path:** Implement per-client node gain/routing graph directly inside EdenOS's clean-room `coreaudiod` mixing engine, drawing architectural inspiration from **PipeWire**'s MIT graph model (explicitly excluding LGPL `libspa-alsa.so` and GPL `libjackserver.so`) or OpenBSD/FreeBSD **`sndio`** (ISC), with **`miniaudio`** (MIT-0/Unlicense) or **`cubeb`** (ISC) for backend helpers (`CoreServices/coreaudiod`, `Frameworks/CoreAudio`, `SysApps/SystemUIServer` menu bar popover).
- **Dual-arch (`arm64` + `amd64`):** Identical user-space float32 DSP gain/pan mixing (NEON on `arm64`, SSE2 on `amd64`, zero AVX); works identically over VirtIO-Sound, USB Audio Class 2.0, and HDA/I2S.
- **Default state:** **ON by default** (zero overhead when all app sliders are at 100%; menu bar popover on click).
- **Complexity tier:** **Medium**.

---

### #3. Unified Window Tiling, Per-Window Switcher & Dock Pinning (`Eden Tiling` & `Window Deck`)
- **Bucket:** Wanted Now
- **Why users want it:** Solves macOS's three worst windowing complaints at once: (1) real keyboard-driven tiling/snapping + workspaces (replacing Rectangle/AeroSpace/yabai), (2) thumbnail **per-window** switcher alongside `Cmd-Tab` (replacing AltTab), and (3) **Pin Dock to Display** so the Dock never jumps across multi-monitor setups (replacing DockFlow).
- **Compatibility impact:** 100% compatible. Standard `Cmd-Tab` app-switching and floating window behavior remain intact by default; tiling resizes windows via standard `SkyLightServer` / `NSWindow` frame geometry (the same path `AXUIElement` / user drag uses) so AppKit/SwiftUI/Electron apps reflow normally.
- **Legal / IP check:** 100% Green. Original names (`Eden Tiling`, `Window Deck`); avoids Apple's `Mission Control` and `Stage Manager` trademarks and avoids copying macOS chrome.
- **Upstream-first path:** Build directly into **`SkyLightServer`** (compositor-native window geometry, zero Accessibility-API polling lag) + **`Dock.app`** (explicit display-pin preference) + clean-room binary-space-partitioning (BSP) / column layout engine in C/Swift (`CoreServices/SkyLightServer`, `SysApps/Dock.app`, `SysApps/Settings.app`), aligning directly with Stage 44 (`P8-WM-1..4`, `window-management-spaces-tiling-hotkeys-lifecycle-architecture.md`).
- **Dual-arch (`arm64` + `amd64`):** Fully architecture-neutral compositor logic; thumbnail previews reuse existing `IOSurface` window backing textures via Vulkan/Metal on both arches.
- **Default state:** Standard macOS `Cmd-Tab`, drag-to-edge snap, and Dock pinning **ON**; automatic BSP tiling, focus-follows-mouse, and `Alt-Tab` per-window override **OFF by default (opt-in)**.
- **Complexity tier:** **Medium**.

---

### #4. Arbitrary HiDPI Fractional Scaling & Hardware Monitor Control (`Display Scale Engine` & `Monitor Bridge`)
- **Bucket:** Wanted Now
- **Why users want it:** Makes non-Apple 1080p, 1440p, and 4K monitors look razor-sharp instead of blurry or artificially restricted (e.g., 2026 M4/M5 4K HiDPI limits), and lets users control real external monitor brightness, contrast, volume, and input switching from keyboard media keys (replacing BetterDisplay, Lunar, and MonitorControl).
- **Compatibility impact:** 100% compatible. Apps query standard `NSScreen.backingScaleFactor` and `CGDisplayMode` virtual resolutions; `SkyLightServer` renders backing stores at the chosen supersampled scale and performs a clean GPU Lanczos/bilinear scanout pass.
- **Legal / IP check:** 100% Green. Rejects `ddcutil` (GPL-2.0) completely.
- **Upstream-first path:** **`libdisplay-info`** (MIT) for fuzzed EDID/DisplayID parsing + **`ddc-rs` / `ddc-hi-rs`** (MIT) and **`MonitorControl`** (MIT reference) for DDC/CI over DisplayPort/HDMI I2C (`IOKit` / `SkyLightServer` / `SysApps/Settings.app`).
- **Dual-arch (`arm64` + `amd64`):** Compositor fractional scaling is identical on both arches. For DDC/CI, `amd64` DisplayPort/HDMI I2C buses expose standard DRM/I2C AUX channels; on `arm64` boards/SoCs, expose I2C-over-DP-AUX uniformly in the display driver and gracefully fall back to software gamma/dimming where HDMI converter chips block DDC/CI.
- **Default state:** Native integer/EDID HiDPI **ON**; arbitrary fractional supersampling and DDC/CI hardware bus writes **Opt-in per external display** (protects quirky monitors from DDC hangs).
- **Complexity tier:** **Medium**.

---

### #5. Classic Grid-First Settings & Restored Power Controls (`Eden Settings — Grid Mode`)
- **Bucket:** Removed
- **Why users want it:** Restores the fast, full-width, instant-search category grid that macOS power users have mourned since Ventura (2022), plus removed practical controls: Energy/Sleep/Wake scheduling GUI, Login Items "Hide" toggle, full keyboard navigation, and zero narrow scrolling sidebar fatigue.
- **Compatibility impact:** 100% compatible. Reads/writes the exact same `NSUserDefaults` / `CFPreferences` / `pmset` / `launchd` domains expected by macOS apps and CLI tools.
- **Legal / IP check:** 100% Green. Uses EdenOS Harmony design system tokens and vector icons (`harmony-design-system-theming-icons-brand-architecture.md`); no copied Apple System Preferences icons or trademarks.
- **Upstream-first path:** Native SwiftUI/AppKit layout inside `SysApps/Settings.app` using Harmony design tokens, with an optional user toggle between **Grid Mode (default)** and **Sidebar Mode** (`SysApps/Settings.app`, `CoreServices`).
- **Dual-arch (`arm64` + `amd64`):** 100% architecture-neutral Swift/AppKit UI; power-scheduling backend maps cleanly to ACPI RTC wake (`amd64`) and UEFI/SoC RTC wake (`arm64`).
- **Default state:** **ON by default** (Grid Mode as the default view of `Settings.app`).
- **Complexity tier:** **Quick Win**.

---

### #6. Atomic Bootable Snapshots & Instant OS Rollback (`Boot Vault`)
- **Bucket:** Wanted Now + Removed (Bootable Clones)
- **Why users want it:** Delivers what macOS Time Machine never could and what Apple Silicon SSV broke: instant, zero-fear OS upgrades with one-click/boot-menu rollback to a known-good system state in seconds, plus encrypted, deduplicated user backups.
- **Compatibility impact:** 100% compatible. Presented as standard POSIX/APFS-compatible mount hierarchy to all apps; rollback operates at the block/rootfs-slot + UEFI boot-loader layer beneath userland.
- **Legal / IP check:** 100% Green. Original name (`Boot Vault` — never `Time Machine`). Explicitly rejects `OSTree` (LGPL-2.0+). Notes OpenZFS (`CDDL`) explicitly as a file-level copyleft option requiring governance sign-off; provides a 100% permissive alternative.
- **Upstream-first path:**
  - *Pure-permissive baseline (zero CDDL):* Atomic **A/B rootfs partitions** + clean-room UEFI boot-slot selector (UEFI NVRAM / ESP pointer) + **`restic`** (BSD-2-Clause) or **`kopia`** (Apache-2.0) for encrypted deduplicated user snapshots; optionally evaluate **HAMMER2** (BSD-3-Clause) for native CoW snapshots.
  - *If CDDL file-level exception is approved (FreeBSD model):* **OpenZFS** (CDDL) + FreeBSD **`bectl` / `libbe`** (BSD-2-Clause) for instant ZFS Boot Environments.
  - Aligns directly with `backup-snapshots-timemachine-recovery-migration-architecture.md` and `baremetal-boot-installer-oobe-ota-architecture.md`.
  - Layers: `Kernel`, `ISO/UEFI Bootloader`, `Services`, `SysApps/Settings.app`.
- **Dual-arch (`arm64` + `amd64`):** UEFI boot variables and GPT A/B partition UUIDs work identically on `arm64` UEFI and `amd64` UEFI.
- **Default state:** Pre-update A/B atomic rollback **ON by default**; periodic background user-data snapshot daemon **OFF by default (opt-in)** to avoid surprise disk I/O or battery drain.
- **Complexity tier:** **Major Milestone**.

---

### #7. Native Cross-OS Filesystem Stack (`CrossFS`: `ext4`, `NTFS`, `exFAT`)
- **Bucket:** Wanted Now
- **Why users want it:** Plug in a Linux drive or Windows external SSD and read/write cleanly without exFAT corruption, without paying for flaky Paragon drivers, and without lowering boot security for `macFUSE`.
- **Compatibility impact:** 100% compatible. Mounts cleanly through `DiskArbitration` + XNU VFS / `EdenFUSE` with standard POSIX semantics and Finder/Atlas volume visibility.
- **Legal / IP check:** 100% Green **only if GPL traps are strictly avoided**. Rejects `ntfs-3g` (GPL-2.0), `fuse-ext2` (GPL-2.0), `ext4fuse` (GPL-2.0), `FUSE-T` (proprietary non-commercial + LGPL), and `macFUSE` `libfuse` (GPL/LGPL).
- **Upstream-first path:**
  - **`ext4`:** Port **FreeBSD `ext2fs`** (BSD-2-Clause, active upstream) into XNU VFS, or run **GPL-file-stripped `lwext4`** (BSD-3-Clause core after mandatory audit removing GPLv2 files) / **`ext4-view`** (MIT/Apache-2.0, production R/O) over `EdenFUSE`.
  - **`NTFS`:** **`ColinFinck/ntfs`** (MIT/Apache-2.0) or NetBSD/FreeBSD `ntfs` (BSD) for rock-solid **read-only** Day-1 mounting; build clean-room **write** support incrementally on top of `ColinFinck/ntfs` (candidly: no mature permissive R/W NTFS library exists today).
  - **`exFAT` / `FAT32`:** Permissive BSD/APSL drivers already standard in Darwin/FreeBSD.
  - Layers: `Kernel/VFS`, `Services/EdenFUSE`, `Frameworks/DiskArbitration`.
- **Dual-arch (`arm64` + `amd64`):** Both targets are little-endian 64-bit, matching on-disk ext4/NTFS/exFAT layouts cleanly; enforce aligned reads on `arm64` for strict-alignment safety.
- **Default state:** Mount-on-demand **ON** (zero background cost when no external volume is attached); experimental NTFS write mode **Opt-in OFF** until soak-tested.
- **Complexity tier:** **Medium** (R/W `ext4` + R/O `NTFS`), **Major Milestone** (production R/W `NTFS`).

---

### #8. Independent Per-Device Input & Scroll Control (`Input Lab`)
- **Bucket:** Wanted Now
- **Why users want it:** Eliminates one of the most universally mocked macOS bugs: separate Mouse and Trackpad "Natural Scrolling" toggles that secretly override each other, plus uncustomizable mouse scroll/pointer acceleration curves (replacing LinearMouse, Mos, Scroll Reverser, and SteerMouse).
- **Compatibility impact:** 100% compatible. Operates cleanly inside `IOHIDSystem` / `SkyLightServer` event dispatch before emitting standard `CGEvent` / `NSEvent` records; macOS apps simply see normal scroll deltas and cursor coordinates.
- **Legal / IP check:** 100% Green. Zero patents, zero Apple trademarks.
- **Upstream-first path:** Extend EdenOS `IOHIDSystem` / `SkyLightServer` HID event pipeline with per-device VID/PID profiles (trackpad vs. USB/Bluetooth mouse), linear pointer curve option, discrete-detent wheel scaling, and button-4/5 remapping (`Kernel/IOHIDFamily`, `CoreServices/SkyLightServer`, `SysApps/Settings.app`).
- **Dual-arch (`arm64` + `amd64`):** Identical USB/Bluetooth/VirtIO-Input HID event stream on both architectures.
- **Default state:** macOS-standard trackpad/mouse defaults **ON**; per-device reverse-scroll, linear acceleration, and button remapping **Opt-in in Settings**.
- **Complexity tier:** **Quick Win**.

---

### #9. First-Class Vulkan 1.3, OpenGL & Open eGPU Support (`Eden Graphics Stack`)
- **Bucket:** Wanted Now + Freedom
- **Why users want it:** Unlocks native Vulkan 1.3 games, emulators, CAD, and local GPU compute without Apple's Metal-only lock-in, restores living OpenGL support, and lets users attach discrete AMD/Intel/NVIDIA eGPUs over USB4/Thunderbolt—something Apple blocks on Apple Silicon.
- **Compatibility impact:** 100% compatible. `Metal.framework` (already layered on Vulkan via `Indium`/`Iridium` 0BSD in Stage 2 `P8-GPU-1..4`) stays first-class for macOS apps, while Vulkan and OpenGL apps speak directly to the underlying Mesa/Vulkan ICD without double-translation overhead.
- **Legal / IP check:** 100% Green. All Khronos/Mesa open standards and permissive licenses.
- **Upstream-first path:** **Mesa** (MIT — including **Venus**, **Zink** for OpenGL-on-Vulkan, and **RADV/ANV** bare-metal drivers), **ANGLE** (BSD-3-Clause for OpenGL ES/WebGL), and **MoltenVK** (Apache-2.0) where needed (`Kernel/IOKit/PCI`, `Frameworks/Metal`, `Libraries/Vulkan`).
- **Dual-arch (`arm64` + `amd64`):** **Critical hardware nuance:** `amd64` platforms provide mature ACPI PCIe root windows, Thunderbolt/USB4 tunneling, and Resizable BAR. On `arm64`, eGPU support depends on the board/SoC exposing 64-bit prefetchable PCIe MMIO BAR windows via ACPI `_CRS` or Device Tree and proper SMMU/IOMMU DMA mapping; document supported `arm64` PCIe/USB4 boards explicitly rather than promising universal ARM SoC eGPU support.
- **Default state:** Native Vulkan 1.3 & Zink OpenGL **ON by default**; eGPU hotplug/PCIe-tunneling driver active when hardware is present (opt-in GPU preference per app).
- **Complexity tier:** **Major Milestone** (eGPU bare-metal PCIe/USB4 bring-up; Vulkan 1.3 ICD already landed in Stage 2 `P8-GPU-1..4`).

---

### #10. Local-First Encrypted Clipboard History (`Clip Vault`)
- **Bucket:** Wanted Now
- **Why users want it:** Eliminates repetitive copy-switch-paste loops with an instant, searchable, keyboard-first history of text, code, and images—faster and more reliable than macOS 26 Tahoe's buggy Spotlight Clipboard History (replacing Maccy, Paste, and Raycast clipboard).
- **Compatibility impact:** 100% compatible. Passively observes `pboard` (`NSPasteboard`) change counts without altering pasteboard UTIs or breaking apps. Strictly honors `org.nspasteboard.ConcealedType`, `org.nspasteboard.TransientType`, and `org.nspasteboard.AutoGeneratedType` so password managers (1Password, KeePassXC, Bitwarden) are **never** recorded.
- **Legal / IP check:** 100% Green. Original name (`Clip Vault`); zero Apple trademarks or third-party code.
- **Upstream-first path:** Lightweight daemon hooked into `pboard` backed by **SQLite** (Public Domain) with optional local key encryption and TTL auto-purge (`CoreServices/pboard`, `Services`, `SysApps/SystemUIServer`).
- **Dual-arch (`arm64` + `amd64`):** 100% architecture-neutral C/Swift + SQLite.
- **Default state:** **OFF by default (strict opt-in)** — clipboard contents are high-sensitivity privacy data and must never be persisted without explicit user consent.
- **Complexity tier:** **Quick Win**.

---

### #11. Power-User File Manager Upgrades in `Atlas` (`Atlas Pro Actions` & `Gallery Flip`)
- **Bucket:** Wanted Now + Removed (Visual Media Browsing)
- **Why users want it:** Fixes decades of Finder paper cuts inside EdenOS's native file manager (`Atlas`, replacing `Filer.app`): true `Cmd+X` file cut/move, predictable **Merge** option whenever copying/moving folders with matching names (never silently nuking destination folders), optional dual-pane split view, editable breadcrumb path bar, and an optional GPU-accelerated 3D card-flip gallery view (**`Gallery Flip`**) for visual media folders.
- **Compatibility impact:** 100% compatible. Operates purely inside `Atlas.app` using standard `NSFileManager` / POSIX / `NSPasteboard` file-URL conventions; third-party apps invoking standard open/save panels (`NSOpenPanel`/`NSSavePanel`) remain untouched.
- **Legal / IP check:** 100% Green. **Critical trademark rule:** Never use **"Finder"** or **"Cover Flow"** (`COVER FLOW®` is an active renewed Apple trademark, US Reg. `3297109`). The underlying Mirror Worlds patent (`US6006227A`) expired in **June 2016** (family member Sept 2019), so an independently engineered 3D card-flip view under an original name (`Gallery Flip`) is patent- and trademark-clean.
- **Upstream-first path:** Native Swift/AppKit implementation in `SysApps/Atlas.app` leveraging `CoreAnimation`/`Metal` for optional `Gallery Flip` (`SysApps/Atlas.app`, `Frameworks/AppKit`).
- **Dual-arch (`arm64` + `amd64`):** 100% architecture-neutral; `Gallery Flip` uses the shared `CARenderServer` / `Metal` pipeline.
- **Default state:** Safe folder **Merge** prompt and editable path bar **ON**; `Cmd+X` file-cut mode, dual-pane layout, and GPU-heavy `Gallery Flip` view **Opt-in OFF by default** (so muscle-memory Mac switchers aren't surprised and low-spec machines stay light).
- **Complexity tier:** **Quick Win** (Merge, `Cmd+X`, editable path bar) / **Medium** (dual-pane + `Gallery Flip`).

---

### #12. Open-Standard Local Device Sharing (`Eden Drop`)
- **Bucket:** Freedom
- **Why users want it:** Instant, zero-account, offline-LAN file and text sharing between EdenOS, Linux, Windows, Android, iOS, and macOS—solving the cross-platform gap AirDrop intentionally refuses to bridge.
- **Compatibility impact:** Zero impact on macOS apps; integrates cleanly as an optional `NSSharingService` provider so any macOS app's Share menu can send files over `Eden Drop`.
- **Legal / IP check:** 100% Green. Original name (`Eden Drop` — never `AirDrop`). Uses open HTTPS/REST/mDNS protocols; strictly rejects `OpenDrop` (GPL-3.0 + AWDL), `KDE Connect` (GPL), and `UxPlay` (GPL-3.0+).
- **Upstream-first path:** Implement or wrap the open **LocalSend** protocol (**Apache-2.0**, REST/HTTPS + mDNS/multicast discovery) with optional **`croc`** (**MIT**) CLI integration for NAT/cross-subnet encrypted transfers (`Services`, `Frameworks/AppKit` `NSSharingService`, `SysApps`).
- **Dual-arch (`arm64` + `amd64`):** Identical networking/TLS/mDNS stack on both arches (LocalSend & `croc` both ship native `arm64` + `amd64` builds).
- **Default state:** **OFF by default (strict opt-in)** — never open a local network listener or advertise mDNS presence until the user explicitly enables receiving.
- **Complexity tier:** **Quick Win**.

---

### #13. Boot-Time Block-Level Disk Export (`Direct Disk Mode`)
- **Bucket:** Removed (Target Disk Mode)
- **Why users want it:** Restores fast, reliable, block-level recovery and machine-to-machine migration from a machine whose main OS won't boot—without Apple Silicon's slow single-volume SMB Share Disk bottleneck or AASP-only DFU locks.
- **Compatibility impact:** Zero impact on running macOS apps (operates strictly in a minimal pre-boot/recovery environment).
- **Legal / IP check:** 100% Green. Original name (`Direct Disk Mode` — never `Target Disk Mode`). Rejects Linux `ksmbd` (GPL-2.0).
- **Upstream-first path:** Minimal recovery initramfs/boot mode exporting raw NVMe/partitions via:
  1. **FreeBSD `ctld`** (**BSD-2-Clause**) iSCSI target (or NVMe-oF) over USB4/Thunderbolt IP networking or Gigabit/10GbE Ethernet — works universally on `arm64` + `amd64`.
  2. **USB-C Mass Storage Gadget** where hardware supports USB Dual-Role Device (DRD) mode.
  - Layers: `ISO/Recovery`, `Kernel/Storage`, `BSD/ctld`.
- **Dual-arch (`arm64` + `amd64`):** USB DRD gadget hardware is common on `arm64` SoCs/laptops and rarer on `amd64` desktops; shipping **iSCSI (`ctld`) over USB4/Ethernet as the universal primary transport** guarantees 100% dual-arch parity, with USB Mass Storage Gadget as an automatic bonus where DRD silicon exists.
- **Default state:** **OFF by default** (explicit boot-menu / Recovery opt-in with physical confirmation).
- **Complexity tier:** **Medium**.

---

### #14. Classic Power Utilities: Diagnostics, Disk Control & Optional App Grid (`NetProbe`, `Disk Forge`, `App Shelf`)
- **Bucket:** Removed (Network Utility, Classic Disk Utility, Launchpad)
- **Why users want it:** Restores high-signal, zero-bloat power-user utilities Apple stripped or degraded: (1) **`NetProbe`** GUI for ping, traceroute, DNS/RDAP lookup, whois, and interface stats (replacing discontinued Network Utility), (2) **`Disk Forge`** full-power disk/partition/RAID/S.M.A.R.T. utility that never hides partition math or refuses unformatted drives, and (3) **`App Shelf`**, a lightweight optional spatial app-grid launcher for visual users displaced by macOS 26 Tahoe's Launchpad removal.
- **Compatibility impact:** Zero breakage; thin UI front-ends over standard Darwin/BSD CLI tools (`ping`, `traceroute`, `dig`/`drill`, `diskutil`, `smartctl`-style NVMe/ATA ioctls) and `/Applications` bundle metadata.
- **Legal / IP check:** 100% Green. Original names (`NetProbe`, `Disk Forge`, `App Shelf` — never `Launchpad`, `Network Utility`, or `AirPort Utility`). *(Note: for S.M.A.R.T. health, use BSD/Darwin `IOBlockStorageDevice` / NVMe `Get Log Page` ioctls directly rather than GPL `smartmontools`!)*
- **Upstream-first path:** Native SwiftUI/AppKit wrappers in `SysApps/` using Harmony tokens + BSD networking utilities (`BSD/`) and `DiskArbitration` (`Frameworks/DiskArbitration`).
- **Dual-arch (`arm64` + `amd64`):** 100% architecture-neutral.
- **Default state:** On-demand apps with **zero background daemons** (`App Shelf` opt-in shortcut, never hijacking `Cmd+Space` `Beacon` search).
- **Complexity tier:** **Quick Win**.

---

## 4. "Do NOT Touch" — Legal, Patent, License & Bloat Traps

Equally important to what EdenOS builds is what it **explicitly refuses to touch**:

| Rejected Request / Upstream | Trap Category | Why EdenOS Must Reject or Defer It |
| :--- | :--- | :--- |
| **iMessage / APNs Client** (e.g., Beeper Mini / `pypush`) | Legal / Adversarial Protocol | Apple actively blocks reverse-engineered iMessage registrations (killing Beeper Mini in Dec 2023; [HN](https://news.ycombinator.com/item?id=38747482)). High ToS/CFAA risk and endless cat-and-mouse breakage. Use open standards (RCS, Matrix, XMPP, Email). |
| **AirDrop / AWDL Protocol** (e.g., `OpenDrop`) | Proprietary Wireless + GPLv3 | Requires proprietary Apple Wireless Direct Link (AWDL), undocumented BLE wake packets, and Apple-signed TLS certs. `OpenDrop` is GPL-3.0 and explicitly warns it cannot wake Apple devices reliably ([GitHub](https://github.com/seemoo-lab/opendrop)). Replaced by **`Eden Drop`** (LocalSend Apache-2.0). |
| **Find My Network** (e.g., `OpenHaystack`) | Private API / Entitlement Abuse | Relied on disabling Gatekeeper and injecting plugins into Apple Mail to hijack private entitlements; actively patched/hardened by Apple ([OpenHaystack](https://github.com/seemoo-lab/openhaystack), [USENIX '25](https://www.usenix.org/system/files/conference/usenixsecurity25/sec25cycle1-prepub-1266-chen-junming.pdf)). |
| **FairPlay DRM, iCloud Private APIs, Continuity / Handoff / Sidecar** | DMCA §1201 & Proprietary Cloud | Reverse-engineering FairPlay (`CoreFP`/`fairplayd`) triggers immediate DMCA anti-circumvention liability ([HN](https://news.ycombinator.com/item?id=37307653)). Continuity/Handoff/Sidecar rely on encrypted Apple Account keychains and proprietary BLE/AWDL state machines. |
| **Apple Trademarks & Copied UI Chrome** | Trademark / Trade Dress | Active Apple trademarks (`AirDrop®`, `AirPlay®`, `COVER FLOW®` Reg. `3297109`, `Spotlight`, `Time Machine`, `Target Disk Mode`, `Finder`, `Launchpad`, `Mission Control`, `Stage Manager`) must **never** appear as user-facing EdenOS feature names ([Apple Trademark List](https://www.apple.com/legal/intellectual-property/trademark/appletmlist.html), [Justia 77107545](https://trademarks.justia.com/771/07/cover-77107545.html)). Keep Apple framework names (`CoreAudio`, `AppKit`, `Metal`) strictly for technical ABI compatibility. |
| **GPL / LGPL / Proprietary Upstream Traps** | License Contamination | **Hard ban** under EdenOS zero-GPL/AGPL policy: `BlackHole` (GPL-3.0), `Background Music` (GPL-2.0 + Apple Sample Code), `ntfs-3g` (GPL-2.0), `fuse-ext2` & `ext4fuse` (GPL-2.0), `FUSE-T` (proprietary non-commercial + LGPL), `macFUSE` `libfuse`/`MFMount` (GPL/LGPL + closed kext), `ddcutil` (GPL-2.0), `OSTree` (LGPL-2.0+), `UxPlay` (GPL-3.0+), `KDE Connect` (GPL-2/3), `Sunshine`/`Moonlight` (GPL-3.0), `QEMU` (GPL-2.0), `Darling` (GPL-3.0), Linux `ksmbd` (GPL-2.0), and `smartmontools` (GPL-2.0). Also audit `lwext4` (remove GPLv2 files before BSD-3 use) and `Shairport Sync` (per-file audit required before any adoption). |
| **Mandatory On-Device AI Bloat** (Apple Intelligence style) | Storage/RAM Bloat & Anti-Freedom | macOS 27 Golden Gate's unremovable 30 GB+ model downloads sparked enterprise blocks and removal scripts ([Daring Fireball Oct 2026](https://daringfireball.net/linked/2026/10/06/cli-tool-removes-apple-intelligence-from-macos-27)). EdenOS provides clean `CoreML`/`Vision` APIs (`P8-IMG`) for apps that want them, with **zero** bundled multi-GB models or forced AI daemons. |
| **Touch Bar Emulation, Stage Manager Clone, Front Row, Optical Burn, Repair Permissions** | Low-ROI Gimmicks / Obsolete | Touch Bar was widely reviled ([HN 2026](https://news.ycombinator.com/item?id=49314630)); Stage Manager is widely criticized as clunky bloat ([Michael Tsai](https://mjtsai.com/blog/2022/10/25/stage-manager-in-macos-13-0/)); Repair Permissions is technically obsolete; Front Row & optical burning add maintenance burden for near-zero 2026 demand. |
| **In-Kernel 32-bit ABI (`i386` / `AArch32`)** | Dual-Arch Hardware Mismatch | ARMv9 / Apple Silicon `arm64` cores dropped AArch32 EL0 hardware execution, making kernel-level 32-bit parity impossible on `arm64`. **Defer** legacy 32-bit x86 preservation to optional post-Phase 8 userspace MIT emulators (**`FEX-Emu`** MIT or **`Box64`/`Box32`** MIT) rather than bloating the kernel. |

---

## 5. Roadmap & Handoff Integration Map (Reconciled with Live Phase 8 State)

Stages 2 (`P8-GPU`), 5 (`P8-MEDIA`), 7 (`P8-NET`), 8 (`P8-FS`), and 12 (`P8-HARM`) are already **100% DONE**, and Stage 42 (`P8-SYNC`), Stage 44 (`P8-WM-1..4`, `window-management-spaces-tiling-hotkeys-lifecycle-architecture.md`), Stage 45 (`P8-TEXT-1..5`), and `backup-snapshots-timemachine-recovery-migration-architecture.md` are already promoted. To avoid mutating closed tickets or duplicating existing tracks, the 14 differentiators promote cleanly into **`Docs/fleet/ROADMAP.md` as Stage 46 (`P8-DIFF-1..6`)** plus targeted tie-ins to active/planned tracks:

| Rank | EdenOS Feature | Existing `Docs/research/` Alignment | Live `ROADMAP.md` Slot | Default State | Complexity |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **1** | **Owner Policy** (Zero-Nag / FREEDOM) | `networking-bonjour-security-keychain-architecture.md`, `security-auth-pam-fde-firewall-architecture.md` | **Already codified** (`AGENTS.md` + `GEMINI.md`); invariant across `P8-PKG-3`, `P8-SEC`, & `P8-HW-3` (OOBE) | ON | Quick Win |
| **2** | **AudioStage** (Per-App Volume & Router) | `coreaudio-avfoundation-media-architecture.md` (Stage 5 DONE) | **`P8-DIFF-1`** (Stage 46: `coreaudiod` per-client gain/routing graph + menu bar popover) | ON | Medium |
| **3** | **Eden Tiling & Window Deck** (+ Dock Pinning) | `window-management-spaces-tiling-hotkeys-lifecycle-architecture.md` (Stage 44 `P8-WM-1..4`) | **Folded into Stage 44 (`P8-WM-3..4`)** (add per-window `Alt-Tab` Window Deck + explicit Dock display-pinning) | Tiling/Alt-Tab Opt-in OFF; Pinning ON | Medium |
| **4** | **Display Scale Engine & Monitor Bridge** (HiDPI + DDC/CI) | `display-colorsync-hid-input-architecture.md` | **`P8-DIFF-2`** (Stage 46: fractional HiDPI + `libdisplay-info` MIT + `ddc-rs`/`ddc-hi-rs` MIT) | Fractional/DDC Opt-in per display | Medium |
| **5** | **Eden Settings — Grid Mode** (+ Power/Login Controls) | `harmony-design-system-theming-icons-brand-architecture.md` (Stage 12 DONE), `desktop-services-pboard-notifications-a11y-cups-power-architecture.md` | **`P8-DIFF-3`** (Stage 46: `Settings.app` Grid default + Energy/Wake/Login-Hide) | ON (Grid default) | Quick Win |
| **6** | **Boot Vault** (Atomic Rollback & Snapshots) | `backup-snapshots-timemachine-recovery-migration-architecture.md`, `baremetal-boot-installer-oobe-ota-architecture.md` | **`P8-DIFF-6`** (Stage 46: UEFI A/B boot-slot selector + `restic`/`kopia` snapshots; HAMMER2 vs. OpenZFS governance decision) | A/B Rollback ON; Auto-Backup Opt-in OFF | Major Milestone |
| **7** | **CrossFS** (`ext4`, `NTFS`, `exFAT`) | `storage-fsevents-spotlight-architecture.md` (Stage 8 DONE) | **`P8-DIFF-5`** (Stage 46: FreeBSD `ext2fs` / GPL-stripped `lwext4` + `ColinFinck/ntfs` R/O & clean-room write roadmap) | Mount-on-demand ON; NTFS-W Opt-in OFF | Medium / Major |
| **8** | **Input Lab** (Per-Device Scroll & Accel) | `display-colorsync-hid-input-architecture.md` | **`P8-DIFF-2`** (Stage 46: independent Mouse vs. Trackpad scroll & linear curves in `IOHIDSystem`) | Overrides Opt-in OFF | Quick Win |
| **9** | **Eden Graphics Stack** (Vulkan 1.3, Zink OpenGL, eGPU) | `gpu-compositor-and-metal-architecture.md` (Stage 2 DONE), `baremetal-boot-installer-oobe-ota-architecture.md` | Vulkan/Metal DONE in Stage 2; bare-metal eGPU PCIe/USB4 maps to **`P8-HW`** / Post-P8 hardware track | Vulkan/GL ON; eGPU hardware-detected | Major Milestone |
| **10** | **Clip Vault** (Local Encrypted Clipboard History) | `desktop-services-pboard-notifications-a11y-cups-power-architecture.md` | **`P8-DIFF-3`** (Stage 46: opt-in SQLite `pboard` history honoring `ConcealedType`/`TransientType`) | **OFF (Strict Opt-in)** | Quick Win |
| **11** | **Atlas Pro Actions & Gallery Flip** | `harmony-design-system-theming-icons-brand-architecture.md` (Stage 12 DONE) | **`P8-DIFF-3`** (Stage 46: `Atlas.app` Merge, opt-in `Cmd+X`, dual-pane, editable path bar, opt-in `Gallery Flip`) | Merge ON; `Cmd+X`/Dual-Pane/Flip Opt-in | Quick Win / Medium |
| **12** | **Eden Drop** (Open LocalSend LAN Sharing) | `cloudkit-ubiquity-multipeer-continuity-architecture.md` (Stage 42 `P8-SYNC`), `networking-bonjour-security-keychain-architecture.md` (Stage 7 DONE) | **`P8-DIFF-4`** (Stage 46, extends `P8-SYNC`: opt-in LocalSend Apache-2.0 + `croc` MIT + `NSSharingService`) | **OFF (Strict Opt-in)** | Quick Win |
| **13** | **Direct Disk Mode** (Boot-Time iSCSI/USB Export) | `baremetal-boot-installer-oobe-ota-architecture.md` | **`P8-DIFF-6`** (Stage 46: FreeBSD `ctld` BSD-2 iSCSI over USB4/Ethernet + USB-C DRD Mass Storage Gadget) | **OFF (Boot-Menu Opt-in)** | Medium |
| **14** | **NetProbe, Disk Forge & App Shelf** | `networking-bonjour-security-keychain-architecture.md`, `storage-fsevents-spotlight-architecture.md`, `harmony-design-system-theming-icons-brand-architecture.md` | **`P8-DIFF-4`** (Stage 46: zero-daemon `SysApps` polish batch using native NVMe/ATA ioctls, zero GPL `smartmontools`) | On-demand apps (0 daemons) | Quick Win |
