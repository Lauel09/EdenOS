# Research Track #40: EdenOS System Performance, Cold-Boot Latency (`< 3s`), Low-RAM (`< 256 MiB`), XNU `vm_compressor`/Jetsam & Zero-Copy Compositor Architecture

**Status:** Research Architecture Memo (Read-Only Audit)  
**Target Architectures:** `arm64` (HVF / Apple Silicon / ARM64 hardware) & `amd64` (TCG / x86_64 hardware)  
**Target Budgets:** Cold boot `< 3.0 s` (arm64 HVF/bare-metal), Idle RSS `< 256 MiB`, Idle CPU `< 1%` (`< 10 wakeups/s`), Warm app launch `< 150–300 ms`, Frame pacing `60 Hz` (`<= 16.6 ms`, zero tearing, zero jetsam kills on 2 GiB guests).  
**Dependencies:** `P8-APP-5` (`dyld_shared_cache`), `P8-HARM-1..4` (Harmony design system & opt-in blur), `P8-GPU-1..4` (Vulkan compositor), `P8-OBS-4` (`kdebug`/`ktrace`/`powermetrics`).

---

## Executive Summary

With 38+ Phase 8 subsystems landed (`SkyLightServer`, `Harmony`, `AppKit`, `CoreAudio`, `logd`, `ReportCrash`, `CoreSymbolication`, `PackageKit`, `Accelerate`, `Spotlight`, `DiskArbitration`, etc.), an end-to-end read-only codebase audit reveals **five high-leverage performance defects** currently preventing EdenOS from hitting macOS-grade snappiness on 2 GiB–16 GiB dual-arch systems:

1. **Unconditional `sleep(1)` in PID 1 + Eager 21-Daemon Boot Storm:** `BSD/sbin/launchd/launchd.c:324` executes an unconditional `sleep(1)` (1,000 ms — one-third of the entire 3.0 s boot budget) before entering `launchd_runtime()`. Immediately afterward, **21 of 22 staged LaunchDaemons** launch eagerly (`RunAtLoad = true`, 20 `KeepAlive = true`), with zero `JetsamProperties` and only 1 plist setting `ProcessType`.
2. **Severe `arm64` vs. `amd64` XNU VM/Jetsam Asymmetry:** `Kernel/xnu/config/MASTER.arm64.qemu_virt` builds as `xsmall config_embedded jetsam freeze` with **no `encrypted_swap`**, `CONFIG_VNODES=1024`, `vm_compressor_mode = VM_PAGER_FREEZER_DEFAULT`, and `max_kill_priority = JETSAM_PRIORITY_MAX` (`kern_memorystatus.c:880`) — causing aggressive foreground kills and kernel panics (`no victim!`) under transient memory spikes. Conversely, `MASTER.x86_64` builds as `medium` with `encrypted_swap`, `VM_PAGER_COMPRESSOR_WITH_SWAP`, and **no `jetsam`**.
3. **GUI Frameworks Are Completely Missing from `dyld_shared_cache`:** Both staged caches (`dyld_shared_cache_arm64`: 115.4 MiB / 127 dylibs; `dyld_shared_cache_x86_64`: 101.5 MiB / 111 dylibs) contain **only 16 frameworks** (`Accelerate`, `ApplicationServices` sub-frameworks, `CoreServices` sub-frameworks, `Kerberos`, `LDAP`, `Tcl`). **`CoreFoundation`, `Foundation`, `AppKit`, `CoreGraphics`, `QuartzCore`, `SkyLight`, `CoreText`, `Onyx2D`, `SwiftUI`, `Metal`, `IOSurface`, `CoreAudio`, `Security`, and `WebKit` are all absent**, forcing cold `open`/`mmap`/rebase/ObjC realization on every app launch.
4. **Double CPU Copy + Union-BBox Readback in Compositor & Zero Glyph Cache in AppKit:** While `CARenderServerCore.c:3274` already uses an idle-blocking `kevent` loop and `SkyLightServer.c:237` keeps heavy blur OFF by default (`0 bytes`), `SLVulkanCompositor.c:1637-1686` collapses up to 8 dirty rects into a single union bounding box, stalls on `vkWaitForFences`, `memcpy`s to `comp_surface`, and `CARenderServerCore.c:1370-1376` performs a **second** `memcpy` into `/dev/fb`. Meanwhile, `Frameworks/AppKit/O2Context_builtin_FT.m:115-166` re-rasterizes every glyph via FreeType (`FT_Load_Glyph` + `FT_Render_Glyph`) on every draw call with **zero glyph bitmap cache**.
5. **Uncached Full-File Font Scanning on Every `CoreText` Query:** `Frameworks/CoreText/CTFontManager.m:316-387` (`collectInstalled()`) calls `opendir`/`readdir` across 4 font directories and reads the **entire contents of every `.ttf`/`.otf`/`.ttc` file into RAM** (`[[NSData alloc] initWithContentsOfFile:path]` at line 335) with zero persistent font-index cache and zero in-process memoization.

---

## 1. Current EdenOS Codebase Audit (Evidence-Backed `file:line` Citations)

### 1.1 Pillar 1 — Boot Critical Path & `launchd` Daemon Activation

#### A. PID 1 `launchd` Hardcoded Delays & Activation Infrastructure
Note that `launchd` resides in `BSD/sbin/launchd/` (not `CoreServices/launchd/`), and `ISO/raminit.c:148` hands off directly via `execl("/sbin/launchd", "launchd", ...)` with no legacy `BSD/etc/rc*` shell script chain.

| Finding | Exact `file:line` | Impact |
|---|---|---|
| **Unconditional 1.0 s boot stall** | `BSD/sbin/launchd/launchd.c:322-325` (`jobmgr_init(sflag); launchd_runtime_init2(); sleep(1); launchd_runtime();`) | Wastes **1,000 ms** on every cold boot before the first Mach/job event is dispatched. |
| **20 s spawn-failure stall** | `BSD/sbin/launchd/core.c:5002-5004` (`posix_spawn` error followed by `sleep(20)`) | Blocks child error exit / respawn telemetry for 20 s on any misconfigured plist. |
| **Mach/Socket/WatchPaths already exist** | `BSD/sbin/launchd/runtime.c:242` (`EVFILT_MACHPORT` on `demand_port_set`), `core.c:514,829,3129-3174` (`WatchPaths`/`QueueDirectories`), `core.c:6202` (`Sockets`) | On-demand activation primitives are **already implemented** in `launchd`, but unused by staged plists. |
| **JetsamProperties parsed but unused** | `BSD/sbin/launchd/core.c:729-732,2878-2885` (`jetsam_properties`, `jetsam_property_setup`) | `launchd` supports `JetsamProperties`, yet **0 of 22** staged daemons declare it. |

#### B. Staged `LaunchDaemons` & `LaunchAgents` Activation Catalog
Audit of `/Users/ariya/eden-os/build/sysroot-arm64/System/Library/LaunchDaemons/` (22 plists) and `LaunchAgents/` (2 plists) reveals **21 of 22 LaunchDaemons** launch eagerly at boot (`RunAtLoad = true`), and **20** are permanently pinned with `KeepAlive = true`. Critically, even daemons whose component-level plists are correctly lazy (`CoreServices/cfprefsd/com.apple.cfprefsd.xpc.daemon.plist` and `CoreServices/lsd/com.apple.lsd.daemon.plist` set `RunAtLoad = false, KeepAlive = false`) are **overridden** during staging by `SystemLibrary/LaunchDaemons/com.apple.{cfprefsd.xpc.daemon,distnoted.xpc.daemon,lsd,notifyd}.plist` with `RunAtLoad = true, KeepAlive = true`.

| Plist (`System/Library/LaunchDaemons` & `LaunchAgents`) | Current State | `MachServices` Count | Target Activation Policy | Target `ProcessType` & Jetsam Tier |
|---|---|---:|---|---|
| `com.apple.logd.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 0 (needs `/var/run/logd.sock`) | **Keep Eager** (or Socket-activated early) | `Background`, `ActiveSoft=16 MiB` |
| `com.apple.notifyd.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 1 | **Keep Eager** (lightweight, universal) | `Background`, `ActiveSoft=8 MiB` |
| `com.apple.WindowServer.plist` | Eager (`RunAtLoad`, `KeepAlive=false`) | 9 | **Keep Eager** (boot critical path) | `Interactive`, `Critical` (no jetsam) |
| `com.apple.hidd.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 1 | **Keep Eager** (input critical path) | `Interactive`, `ActiveSoft=16 MiB` |
| `com.apple.loginwindow.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 1 | **Keep Eager** (launches Harmony) | `Interactive`, `ActiveSoft=24 MiB` |
| `com.apple.Dock.agent.plist` (Agent) | `KeepAlive=true` | 1 | **Keep Eager** (Harmony shell) | `Interactive`, `ActiveSoft=48 MiB` |
| `com.apple.SystemUIServer.plist` (Agent) | `KeepAlive=true` | 1 | **Keep Eager** (Harmony menu bar) | `Interactive`, `ActiveSoft=32 MiB` |
| `com.apple.cfprefsd.xpc.daemon.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 2 | **Lazy `MachServices`** (on first pref read) | `Background`, `ActiveSoft=16 MiB` |
| `com.apple.distnoted.xpc.daemon.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 3 | **Lazy `MachServices`** | `Background`, `ActiveSoft=12 MiB` |
| `com.apple.lsd.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 4 | **Lazy `MachServices`** (on first app open) | `Background`, `ActiveSoft=24 MiB` |
| `com.apple.pboard.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 1 | **Lazy `MachServices`** (on first copy/paste) | `Background`, `ActiveSoft=16 MiB` |
| `com.apple.usernoted.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 2 | **Lazy `MachServices`** | `Background`, `ActiveSoft=16 MiB` |
| `com.apple.audio.coreaudiod.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 2 | **Lazy `MachServices`** (on first audio client) | `Adaptive`, `ActiveSoft=32 MiB` |
| `com.apple.diskarbitrationd.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 1 | **Lazy `MachServices` / IOKit event** | `Background`, `ActiveSoft=16 MiB` |
| `com.apple.ReportCrash.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 0 (add Mach exc port) | **Lazy `MachServices`** (on crash exception) | `Background`, `ActiveSoft=24 MiB` |
| `com.apple.SystemConfiguration.configd.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 1 | **Lazy `MachServices` / async post-UI** | `Background`, `ActiveSoft=16 MiB` |
| `com.apple.mDNSResponder.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 0 (add `/var/run/mDNSResponder` Socket) | **Lazy `Sockets`** | `Background`, `ActiveSoft=16 MiB` |
| `com.apple.securityd.plist` | Eager (`RunAtLoad`, `KeepAlive`, `Interactive`) | 0 (add Mach service) | **Lazy `MachServices`**, fix `ProcessType=Adaptive` | `Adaptive`, `ActiveSoft=24 MiB` |
| `com.apple.fseventsd.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 0 | **Deferred post-boot / `WatchPaths`** | `Background`, `ActiveSoft=16 MiB` |
| `com.apple.airportd.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 0 | **Hardware-gated / Lazy `MachServices`** (skip on VirtIO-only VMs) | `Background`, `ActiveSoft=16 MiB` |
| `org.eden.ipconfigd.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 0 | **Async post-UI** (non-blocking DHCP) | `Background`, `ActiveSoft=12 MiB` |
| `org.ravyn.ifnamer.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 0 | **One-shot (`KeepAlive=false`)** after NIC rename | `Background`, exits cleanly |
| `com.apple.getty.plist` | Eager (`RunAtLoad`, `KeepAlive`) | 0 | **Serial-console gated** (disable in release GUI profile) | `Background`, `ActiveSoft=8 MiB` |
| `com.apple.syslogd.plist` | Lazy (`RunAtLoad=false`) | 0 | Keep Lazy (superseded by `logd`) | `Background` |

Converting the 13 lazy/deferred daemons cuts boot-time process spawns from **23 processes to 7** before Harmony first paint, saving ~60–90 MiB of idle RSS and ~400–800 ms of fork/exec/dyld contention on `arm64` HVF (and several seconds on `amd64` TCG).

#### C. Kernel & Driver Boot Probes / Delays
- `Kernel/Extensions/IOVirtIOFamily/IOVirtIOTransport.cpp:236,252`: `IODelay(100)` busy-waits during VirtIO device reset/init; lines `547-552` spin-poll with `IODelay(1)` (with an explicit comment noting `IOSleep(1)` sleeps a full scheduler tick under emulation).
- `Kernel/Extensions/IOVirtIOBlock/IOVirtIOBlock.cpp:414,835,942`: `IODelay(20)` and `IODelay(100)` polling paths in block I/O completion/drain.
- `Kernel/xnu/bsd/kern/bsd_init.c:979-1029`: `vfs_mountroot()` retries with `IOSleep(i * 60 * 1000)` on root-mount failure (safe on happy path, catastrophic if root UUID probe races VirtIO-blk attach).
- `CoreServices/SkyLightServer/SkyLightServer.c:47-62`: `sky_ready_oslog_thread` polls `access("/var/run/logd.sock", F_OK)` via `usleep(50000)` (up to 200 loops = 10 s) + `usleep(20000)` instead of `kevent` `EVFILT_VNODE` or socket activation.

---

### 1.2 Pillar 2 — XNU Memory Management, `vm_compressor` & Jetsam

#### A. Critical `arm64` vs. `amd64` XNU Configuration Divergence
Comparing `Kernel/xnu/config/MASTER.arm64.qemu_virt` against `Kernel/xnu/config/MASTER.x86_64` exposes a fundamental architectural split: `arm64` is configured like an **iOS/embedded phone** (`xsmall config_embedded jetsam freeze`, no swap), while `amd64` is configured like a **macOS desktop** (`medium`, `encrypted_swap`, no jetsam):

| XNU Config Parameter | `arm64` (`MASTER.arm64.qemu_virt`) | `amd64` (`MASTER.x86_64`) | Exact `file:line` & Runtime Consequence |
|---|---|---|---|
| Base profile | `xsmall config_embedded` (`:17`) | `intel medium` (`:17`) | `MASTER:217-225,475-483`: `arm64` caps `CONFIG_VNODES=1024` (vs. `263168`), `CONFIG_TASK_MAX=512` (vs. `1024`), `CONFIG_THREAD_MAX=1536` (vs. `2560`), `CONFIG_TCBHASHSIZE=128` (vs. `4096`). |
| VM options | `jetsam freeze memorystatus` — **NO `encrypted_swap`** (`:67`) | `memorystatus encrypted_swap` — **NO `jetsam`, NO `freeze`** (`:57`) | Asymmetric OOM behavior across architectures. |
| Default `vm_compressor_mode` | `VM_PAGER_FREEZER_DEFAULT` (`vm_compressor.c:117`), `vm_scale = 1` (`:128`) | `VM_PAGER_COMPRESSOR_WITH_SWAP` (`vm_compressor.c:131`), `vm_scale = 16` (`:132`) | On `arm64`, `vm_compressor_backing_store.c:496` skips `/private/var/vm/swapfile0` creation because `vm_compressor_mode != VM_PAGER_COMPRESSOR_WITH_SWAP` (despite `tools/mkimage.sh:424` preparing `/private/var/vm`). |
| Default compressor codec | `CMODE_HYB` (Hybrid `WKdm` + `LZ4`, `lz4_threshold=12288` for 16 KiB pages) (`vm_compressor_algorithms.c:432-437`) | `VM_COMPRESSOR_DEFAULT_CODEC` (`WKdm` software/AVX) (`vm_compressor_algorithms.c:430`) | `arm64` gets hybrid WKdm/LZ4; both accept `vm_compressor=` (`vm_fault.c:265-282`) and `vm_compressor_codec=` (`vm_compressor_algorithms.c:440`). |
| Jetsam `max_kill_priority` | `JETSAM_PRIORITY_MAX` (`kern_memorystatus.c:880`) | `JETSAM_PRIORITY_IDLE` (`kern_memorystatus.c:888`) | On `arm64`, Jetsam kills **any** process up to `JETSAM_PRIORITY_MAX` when `memorystatus_available_pages_critical` (`kern_memorystatus.c:1469-1472,6320`) is breached, and **panics** (`kern_memorystatus.c:4066`) if no victim exists! |

#### B. Root Cause of `P0-DESK-3/4` 324 MB/s Clip-Surface Jetsam Storm
Commit `fb29cf60e` (`appkit(P0-DESK-3)`) diagnosed and patched the immediate AppKit trigger:
- In `Frameworks/AppKit/NSView.m:2135-2195`, every recursive `displayRectIgnoringOpacity:` call unconditionally invoked `CGContextClipToRect(graphicsPort, rect)` even when `rect == visibleRect`, allocating a full-window backing clip surface per view without an inner `NSAutoreleasePool` drain.
- That produced **324 MB/s** of transient anonymous memory churn. On `arm64` 2 GiB guests, because:
  1. `vm_compressor_mode` was `VM_PAGER_FREEZER_DEFAULT` (no swap spillover, `vm_scale = 1`),
  2. `CONFIG_JETSAM` set `max_kill_priority = JETSAM_PRIORITY_MAX`, and
  3. Zero LaunchDaemons declared `JetsamProperties` (so background daemons sat in the same/default band as GUI apps rather than `JETSAM_PRIORITY_IDLE`),
  the spike immediately tripped `memorystatus_available_pages_critical` and killed active desktop apps instead of compressing/swapping cold pages or shedding idle background daemons first.

---

### 1.3 Pillar 3 — `WindowServer` / `SkyLightServer` / `QuartzCore` / `AppKit` Compositor & Idle CPU

The active compositor is `CoreServices/SkyLightServer/` (`CoreServices/WindowServer/` is the legacy Objective-C compositor). Several strong architectural foundations are **already landed**:
- **Idle-blocking event loop:** `CoreServices/SkyLightServer/CARenderServerCore.c:3260-3277` sleeps unconditionally in `kevent(kq, NULL, 0, &ev, 1, NULL)` (`:3274`) when `next_deadline == 0` (no pending damage or animation), delivering **0 wakeups/s** from the main compositor thread at idle.
- **Multi-rect damage tracking:** `CARenderServerCore.c:177-291` maintains up to `CA_MAX_DIRTY_RECTS = 8` rectangles with least-area-increase merging (`:256`).
- **Heavy Gaussian blur OFF by default:** `CoreServices/SkyLightServer/SkyLightServer.c:237` sets `g_harmony_backdrop_blur = 0`; `SLBackdropBlur.c:293-312` frees all 16 cache slots when disabled, and `SLVulkanCompositor.c:330-358` lazily allocates the half/quarter Dual-Kawase pyramid (`blur_buffer_bytes = 0` when OFF).

However, **six concrete compositor & AppKit bottlenecks** remain:

| Bottleneck | Exact `file:line` | Cost / Impact |
|---|---|---|
| **1. Double CPU `memcpy` on every present** | `SLVulkanCompositor.c:1658-1686` (`vkCmdCopyImageToBuffer` -> `memcpy` to `comp_surface`) **+** `CARenderServerCore.c:1366-1378` (`memcpy` from `comp_surface` to `g_disp.fb_map`) | A full `2560x1600@32bpp` (16.4 MiB) frame incurs **32.8 MiB** of CPU memory bandwidth per frame instead of zero-copy scanout or single-copy direct `/dev/fb` write. |
| **2. Union bounding-box readback defeats multi-rect damage** | `SLVulkanCompositor.c:1316,1637-1686` | Collapses all `<= 8` dirty rects into one `dirty_union` box for Pass 4 readback. Updating a 32x32 menu-bar clock + 32x32 dock badge triggers a full-screen `2560x1600` GPU->CPU readback & `memcpy`. |
| **3. Synchronous GPU pipeline stalls** | `SLVulkanCompositor.c:561,908,1209,1678` (single fence `vkWaitForFences(..., UINT64_MAX)`) and `:1176,1221,1250,1291,1702,1716` (`vkDeviceWaitIdle`) | CPU and GPU cannot overlap frame N+1 encoding with frame N execution; resize/reconfigure stalls the entire Vulkan queue. |
| **4. Uncoalesced `usleep` threads in `SkyLightServer`** | `SkyLightServer.c:457-475` (`min_anim_thread_main` loops `usleep(16667)`) and `:47-62` (`sky_ready_oslog_thread` polls `usleep(50000)`) | Extra threads & timer wakeups drifting out of phase with compositor vblank. |
| **5. Zero glyph bitmap cache in AppKit/Onyx2D** | `Frameworks/AppKit/O2Context_builtin_FT.m:115-166` (`FT_Load_Glyph` + `FT_Render_Glyph` inside `showGlyphs:`) | Every text draw call re-rasterizes every glyph from TrueType outlines on the CPU, dominating CPU time during scrolling, terminal output, and Settings repaints. |
| **6. Hardcoded 60 Hz `CADisplayLink` & over-damage** | `Frameworks/QuartzCore/CADisplayLink.m:94,328,490` (fixed `1.0/60.0`, no compositor vblank sync); `SkyLightServer.c:848` (`ca_damage_mark_rect(0, 0, 8192, menubar_h)`) | App animations cannot coalesce with compositor `vblank_publish_present_locked` (`CARenderServerCore.c:73`), causing beat-frequency jitter; cursor/icon uploads in `Frameworks/SkyLight/SkyLight.c:2188` copy raw RGBA inline over Mach IPC instead of `IOSurface`. |

---

### 1.4 Pillar 4 — Dynamic Linking (`dyld_shared_cache`), `CoreText` & `cfprefsd` Launch Overhead

#### A. Critical Audit of Staged `dyld_shared_cache_{arm64,x86_64}`
Inspecting `/Users/ariya/eden-os/build/sysroot-arm64/System/Library/dyld/dyld_shared_cache_arm64.map` (`121,028,608 B`, 127 dylibs) and `dyld_shared_cache_x86_64.map` (`106,471,424 B`, 111 dylibs) reveals a major gap in `P8-APP-5`:
- **Packed (16 frameworks + `/usr/lib/*`):** `libSystem.B.dylib`, `libobjc-trampolines.dylib`, `Accelerate`, `ApplicationServices` sub-frameworks (`ATS`, `ATSUI`, `ColorSyncLegacy`, `PrintCore`, `QD`, `SpeechSynthesis`), `CoreServices` sub-frameworks (`AE`, `DictionaryServices`, `Metadata`, `OSServices`, `SearchKit`, `SharedFileList`), `Kerberos`, `LDAP`, `Tcl`.
- **COMPLETELY MISSING from both caches:** `CoreFoundation`, `Foundation`, `AppKit`, `CoreGraphics`, `QuartzCore`, `SkyLight`, `CoreText`, `Onyx2D`, `SwiftUI`, `Metal`, `IOSurface`, `CoreAudio`, `Security`, `WebKit`.
- **Build pipeline gap:** `tools/mkimage.sh` does **not** invoke `Libraries/dyld/update_dyld_shared_cache_tool` or `cachebuilder` at image-build time, and `tools/tests/HB-P8-APP-5-dyld-cache-gate.sh:97-108` only verifies file existence and magic bytes (`dyld_v1`), not GUI framework membership.
- **Consequence:** Every GUI app launch (`Harmony`, `Alacritty`, `Atlas`, `Settings`) pays cold `open()`/`stat()`/`mmap()`, chained-fixup rebasing, ObjC selector uniquing, and non-shared dirty `__DATA_CONST` pages across 15+ standalone frameworks (~180–450 ms launch tax + ~25–40 MiB duplicated dirty pages across running apps).

#### B. `CoreText` Cold Font Full-File Read Storm
In `Frameworks/CoreText/CTFontManager.m:316-387`:
- `_EdenCopyInstalledFontPaths()` (`:316-330`) runs `opendir`/`readdir` across 4 directories (`/System/Library/Fonts`, `CoreText.framework/Resources/Fonts`, `/Library/Fonts`, `~/Library/Fonts`).
- `collectInstalled()` (`:333-351`) then executes `NSData *data = [[NSData alloc] initWithContentsOfFile:path];` (`:335`) for **every single font file on disk**, parsing TTC/OTF/TTF `name` tables from scratch on every call to `CTFontManagerCopyAvailableFontFamilyNames()` (`:371`) or `CTFontManagerCopyAvailablePostScriptNames()` (`:353`), with **zero disk cache** and **zero in-process memoization**.

#### C. `cfprefsd` Launch I/O
- `CoreServices/cfprefsd/main.c:127-129` already returns `CFPreferencesShmemIndex` and `CFPreferencesGeneration` for shared-memory fast reads, and `Frameworks/CoreFoundation/CFPrefsdClient.c:43-88` caches a single `g_cfpd_conn` XPC connection.
- Remaining optimization: Pre-map a read-only global-domain shmem page (`NSGlobalDomain` + `com.apple.universalaccess` + Harmony appearance/blur keys) so app startup reads theme/font/locale prefs with **0 XPC round-trips** and **0 disk `stat()` calls** unless the generation counter changes.

---

## 2. First-Principles Apple macOS Mechanics & Permissive Upstream Audit

### 2.1 How Apple macOS Achieves Sub-3s Boot, `< 256 MiB` Idle & 60 Hz Snappiness

1. **`launchd` On-Demand Activation & QoS Tiers:**
   - macOS `launchd` creates Mach receive rights (`MachServices`), listening sockets (`Sockets`), and `kqueue` `EVFILT_VNODE` watches (`WatchPaths`) at boot **without spawning the daemon**. Daemons spawn only when the first client sends a Mach message or connects to a socket, and exit cleanly on idle when `EnablePressuredExit = true` / `POSIXSpawnType = Adaptive`.
   - `ProcessType = Background` applies `PRIO_DARWIN_BG` (throttled CPU + disk I/O) and places the process in `JETSAM_PRIORITY_IDLE` (`0`) or `JETSAM_PRIORITY_BACKGROUND` (`3`), ensuring foreground GUI apps (`JETSAM_PRIORITY_FOREGROUND` = `100`) and `WindowServer` (`JETSAM_PRIORITY_CRITICAL` = `190`) are never sacrificed first.
2. **XNU `vm_compressor` (`WKdm` / `LZ4` Hybrid) + Desktop `memorystatus`:**
   - Instead of killing apps under pressure (iOS `CONFIG_JETSAM` mode), macOS runs `vm_compressor_mode = VM_PAGER_COMPRESSOR_WITH_SWAP` (`4`) or `VM_PAGER_COMPRESSOR_NO_SWAP` (`2` on diskless/tiny-RAM setups), compressing inactive anonymous pages in-RAM at ~2.5–3.5:1 ratio using `WKdm` (zero-heavy/pointer-heavy pages) and `LZ4` (dense data pages), spilling only the oldest compressed segments (`c_seg`) to `/private/var/vm/swapfile0` when the compressor pool exceeds its watermark.
   - `memorystatus` notifies apps via `DISPATCH_SOURCE_TYPE_MEMORYPRESSURE` (`WARN` -> `CRITICAL`) to purge caches (glyph atlases, decoded images, WebKit caches) **before** Jetsam ever considers terminating an `IdleExit`-eligible background daemon.
3. **`WindowServer` Zero-Copy `IOSurface` + Per-Rect Damage + `CVDisplayLink`:**
   - Clients render into `IOSurface`-backed `CALayer`s and pass only Mach port handles (`IOSurfaceCreateMachPort`). `WindowServer` samples client `IOSurface` textures directly on the GPU, clips rendering and display scanout strictly to per-rect damage regions (never collapsing disjoint rects into a full-screen union), uses double/triple-buffered command buffers (`MTLSharedEvent` / Vulkan timeline semaphores) to avoid `vkDeviceWaitIdle`, and broadcasts hardware vblank timestamps to `CADisplayLink`/`CVDisplayLink` clients so all animations phase-lock to a single 16.6 ms cadence.
   - `CoreText` / `CoreGraphics` maintain a bounded LRU glyph bitmap atlas (e.g., 4–8 MiB per process or shared read-only system font atlas) and a pre-built binary font descriptor index (`mmap`'d read-only in `< 0.5 ms`).
4. **`dyld_shared_cache` & Prelinked Objective-C Metadata:**
   - Packing all system frameworks (`CoreFoundation`, `Foundation`, `AppKit`, `CoreGraphics`, `QuartzCore`, `SkyLight`, `CoreText`, `SwiftUI`, `Metal`, etc.) into a single contiguous `dyld_shared_cache_{arm64,x86_64}` allows XNU (`shared_region_map_and_slide_2_np`) to map the entire framework stack once in physical RAM across all processes, pre-unique ObjC selectors, pre-build method lists, and eliminate 95%+ of per-process dynamic-linker page faults and `open()` syscalls.

### 2.2 Permissive Upstream Audit (STRICTLY ZERO GPL/LGPL — Zero Duplication)

| Capability | In-Tree Asset (Reuse — DO NOT Duplicate) | License | External Permissive Option (Only Where Needed) | License | Recommendation |
|---|---|---|---|---|---|
| **In-RAM VM Compression** | `Kernel/xnu/osfmk/vm/{lz4.c,WKdm_new.h,vm_compressor*.c}` | APSL-2.0 / BSD-2-Clause | None needed | — | **Use in-tree XNU `CMODE_HYB` (`WKdm`+`LZ4`)** on both `arm64` and `amd64`. |
| **Userspace Compression** | `Libraries/libcompression`, `contrib/lzfse`, `Libraries/zlib`, `Libraries/liblzma` | APSL-2.0 / BSD-3-Clause / Zlib / PD | None needed | — | **Use in-tree**; never vendor another `lz4`/`zstd`. |
| **Shared Cache Builder** | `Libraries/dyld/{cachebuilder,update_dyld_shared_cache_tool,dyld_shared_cache_util}` | APSL-2.0 | None needed | — | **Extend in-tree `cachebuilder` invocation** to pack all GUI frameworks. |
| **Kernel & Frame Tracing** | `PrivateFrameworks/ktrace`, `BSD/usr.bin/vm_stat`, XNU `kdebug` (`P8-OBS-4`) | APSL-2.0 | Optional: `Tracy` client header (dev-only) or zero-dep Chrome Trace JSON emitter | BSD-3-Clause | **Use in-tree `kdebug`/`ktrace`** + zero-dep JSON trace export for CI. |
| **Software 2D Blit / Composite (TCG fallback)** | `CoreServices/SkyLightServer/CARenderServerCore.c` | EdenOS / BSD | `pixman` (NEON + SSE2/AVX2 SIMD alpha-blend & rect-copy) | **MIT** | **Optional in `P8-PERF-3`** only if `amd64` TCG / software-compositor blits exceed budget; otherwise keep tight NEON/SSE2 rect loops. |
| **Glyph Rasterization** | FreeType (`O2Context_builtin_FT.m`) | FTL (BSD-style) | None needed | — | **Add bounded LRU glyph atlas** directly in `O2Context_builtin_FT.m` (zero new deps). |
| **Fast Hashing (Font Index / Damage)** | FNV-1a (`CARenderServerCore.c:332`) | Public Domain | `xxHash` (optional) | BSD-2-Clause | **Use in-tree FNV-1a / SHA-256** (zero new deps). |

**GPL/LGPL Audit Result:** 0 GPL, 0 LGPL, 0 AGPL components recommended.

---

## 3. Dual-Arch (`arm64` HVF + `amd64` TCG) Performance Budget & Regression Harness Design

Because `amd64` runs under QEMU TCG (software binary translation, ~10–25x slower wall-clock than `arm64` HVF), **wall-clock thresholds alone are noisy and invalid on TCG**. Every gate below pairs `arm64` HVF wall-clock budgets with **architecture-invariant deterministic counters** (process spawn count, wakeups/sec, dirty-rect pixels copied, compressed pages, `dyld_shared_cache` hit ratio, `stat()`/`open()` count) that MUST match identically on both `arm64` and `amd64`.

### 3.1 Quantitative Performance Budgets

| Metric / Milestone | `arm64` (HVF / Bare-Metal) Budget | `amd64` (TCG) Parity Budget | Deterministic Counter (Both Arches) |
|---|---|---|---|
| **M1: Kernel Entry -> `launchd` PID 1** | `<= 600 ms` | `<= 8.0 s` | `0` root-mount retries; `0` driver spin timeouts |
| **M2: `launchd` -> `SkyLightServer` Ready** | `<= 1,400 ms` | `<= 16.0 s` | `<= 7` processes spawned before first present; `0 ms` `launchd` `sleep()` |
| **M3: Cold Boot -> Interactive `Harmony` Desktop** | **`< 3,000 ms`** | `<= 28.0 s` | `<= 9` total running processes at idle desktop |
| **Idle Guest RSS (Total: Kernel + Daemons + Harmony)** | **`< 256 MiB`** (Kernel `<= 90`, `SkyLightServer` `<= 48`, `Harmony` `<= 64`, Daemons `<= 54`) | **`< 256 MiB`** (identical breakdown) | Measured via `vm_stat` + `proc_pidinfo(PROC_PIDTASKINFO)` |
| **Idle CPU & Wakeups/sec (30 s quiescent soak)** | `< 1.0%` guest CPU | `< 2.0%` guest CPU | **`< 10 wakeups/s`** total across userspace; **`0` compositor frames/s** at idle |
| **Damage-Rect Zero-Copy Efficiency (32x32 cursor/clock)** | `<= 1.0 ms` frame time | `<= 15 ms` frame time | Pixels composited & copied **`<= 8,192 px`** (vs. `4,096,000 px` full `2560x1600`: **> 99.8% reduction**); `blur_buffer_bytes == 0` when Blur OFF |
| **Frame Pacing (60 Hz drag / scroll)** | `<= 16.6 ms` p95 frame time (`0` dropped vblanks) | `<= 1` copy pass per dirty rect | `0` `vkDeviceWaitIdle` calls during steady-state framing; `<= 1` `memcpy` pass |
| **`vm_compressor` + Jetsam Stress (2 GiB guest, 1.5 GiB alloc)** | `0` panics, `0` foreground/WindowServer kills | `0` panics, `0` foreground/WindowServer kills | `vm.compressor_mode == 4` (or `2`), compressed pages `> 50,000`, background idle daemon exits cleanly before foreground impacted |
| **Warm App Launch (`Alacritty` / `Atlas` / `Settings`)** | **`< 150–300 ms`** (first frame presented) | `<= 3.0 s` | `>= 90%` system framework dylibs resolved from `dyld_shared_cache`; `<= 2` font file `open()`s via font-index cache; `<= 1` `cfprefsd` XPC on startup |

### 3.2 Regression Harness Architecture (`tools/perf/eden-perf-bench.sh`)
- **Instrumentation (Zero-Overhead via `kdebug` + `CA_MSG_COMP_STATS`):**
  - Emit `kdebug` tracepoints (`P8-OBS-4`) at: `bsd_init` complete, `launchd` main entry, `SkyLightServer` first present, `Harmony` first frame, and app `NSApplicationDidFinishLaunching`.
  - Query existing `CA_MSG_COMP_STATS` (`CARenderServerCore.c:3280-3286`) extended with `dirty_pixels_copied`, `readback_rects_count`, `full_repaints`, `vk_wait_idle_count`, and `blur_buffer_bytes`.
  - Query `vm_stat` / `sysctl vm.compressor_mode`, `kern.memorystatus_available_pages`, and per-PID RSS via `proc_pidinfo`.
- **Machine-Readable Output:** Emits `perf-summary-{arm64,amd64}.json` + Chrome Trace JSON (`boot-trace-{arm64,amd64}.json`) so CI gates assert exact pass/fail thresholds (`FAILS=0`, `0` panics, `0` crash corpses in `/Library/Logs/DiagnosticReports`).

---

## 4. Proposed Strictly File-Disjoint Work Packages (`P8-PERF-1` .. `P8-PERF-4`)

### 4.1 Work Package Definitions

#### `P8-PERF-1`: Boot Critical Path & On-Demand `launchd` Activation (`< 3.0 s` Cold Boot)
- **Scope:**
  1. Remove unconditional `sleep(1)` in `BSD/sbin/launchd/launchd.c:324` and replace `sleep(20)` in `BSD/sbin/launchd/core.c:5004` with bounded immediate error exit + throttle.
  2. Enforce `ProcessType` (`Interactive` / `Adaptive` / `Background`) and `JetsamProperties` (`JetsamPriority`, `JetsamMemoryLimit`) in `BSD/sbin/launchd/core.c` via `memorystatus_control()` on `posix_spawn`.
  3. Convert 13 non-critical LaunchDaemons in `SystemLibrary/LaunchDaemons/*.plist` (`cfprefsd`, `distnoted`, `lsd`, `pboard`, `usernoted`, `coreaudiod`, `diskarbitrationd`, `ReportCrash`, `configd`, `mDNSResponder`, `securityd`, `fseventsd`, `airportd`) to lazy `MachServices`/`Sockets`/`WatchPaths` activation + `ProcessType` + `JetsamProperties`; make `ifnamer` one-shot (`KeepAlive=false`).
  4. Replace `IOVirtIOTransport.cpp` / `IOVirtIOBlock.cpp` hot-path `IODelay(100)` polling during boot with interrupt-driven wait + short exponential backoff.
- **Dependencies:** None (can execute immediately).
- **Gate (`tools/tests/HB-P8-PERF-1-boot-latency-gate.sh`):** Dual-arch (`arm64` HVF + `amd64` TCG). Asserts `arm64` cold boot `< 3.0 s`, `<= 9` idle processes at desktop, lazy daemon (`pboard`, `lsd`, `cfprefsd`) spawns on first Mach lookup, `0` panics, `0` crash corpses, `FAILS=0`.

#### `P8-PERF-2`: Dual-Arch XNU `vm_compressor`, Swap & Jetsam Priority Parity (`< 256 MiB` Idle / Zero Spurious Jetsam)
- **Scope:**
  1. Harmonize `Kernel/xnu/config/MASTER.arm64.qemu_virt` and `Kernel/xnu/config/MASTER.x86_64`:
     - Add `encrypted_swap` to `arm64` `VM_BASE`, raise `arm64` `CONFIG_VNODES` (`1024 -> 16384`), `CONFIG_TASK_MAX` (`512 -> 1024`), `CONFIG_THREAD_MAX` (`1536 -> 2560`), `CONFIG_TCBHASHSIZE` (`128 -> 1024`) to desktop-lean values without bloating kernel RSS.
     - Unify `vm_compressor_mode` default to `VM_PAGER_COMPRESSOR_WITH_SWAP` (`4`) with `CMODE_HYB` (`WKdm`+`LZ4`) on both `arm64` and `amd64` (falling back cleanly to `VM_PAGER_COMPRESSOR_NO_SWAP` (`2`) if `/private/var/vm` is read-only/live-ISO).
  2. Tune `Kernel/xnu/bsd/kern/kern_memorystatus.c` desktop Jetsam policy: cap default `max_kill_priority` at `JETSAM_PRIORITY_BACKGROUND` (`3`) on desktop profiles so `WindowServer` and foreground apps are protected, while idle/background daemons receive `DISPATCH_SOURCE_TYPE_MEMORYPRESSURE` and exit gracefully under pressure; never panic (`no victim!`) when swap/compressor headroom exists.
- **Dependencies:** `P8-PERF-1` (for `JetsamProperties` bands on daemons).
- **Gate (`tools/tests/HB-P8-PERF-2-vm-jetsam-gate.sh`):** Dual-arch (`arm64` + `amd64`). Boots 2 GiB guest, asserts idle RSS `< 256 MiB`, verifies `vm.compressor_mode` parity, runs 1.5 GiB anonymous memory pressure stress test alongside a foreground GUI app, asserts `compressed_pages > 50,000`, `0` foreground/WindowServer kills, `0` panics, `FAILS=0`.

#### `P8-PERF-3`: Zero-Copy Damage-Rect Compositor, Idle-Zero Wakeups & AppKit Glyph Atlas
- **Scope:**
  1. **Per-rect Pass-4 readback & single-copy present (`SLVulkanCompositor.c`, `CARenderServerCore.c`):** Replace `dirty_union` single-box readback (`SLVulkanCompositor.c:1637-1686`) with per-rect `vkCmdCopyImageToBuffer` loops over `clips[0..n-1]`; write directly to `g_disp.fb_map` (eliminating the redundant `comp_surface -> fb_map` copy when no screenshot/capture client is attached) and add double-buffered command buffers + fences (zero `vkDeviceWaitIdle` in steady state).
  2. **Zero-polling `SkyLightServer` (`SkyLightServer.c`):** Replace `min_anim_thread_main` (`usleep(16667)` at `:461`) with compositor vblank-driven animation stepping and replace `sky_ready_oslog_thread` (`usleep(50000)` at `:57`) with `kevent` `EVFILT_VNODE` on `/var/run`. Keep `g_harmony_backdrop_blur = 0` OFF by default (`0 bytes` blur RAM).
  3. **Vblank-coalesced `CADisplayLink` (`Frameworks/QuartzCore/CADisplayLink.m`):** Subscribe to `SkyLightServer` vblank notifications instead of independent 60 Hz timers.
  4. **AppKit Bounded LRU Glyph Atlas (`Frameworks/AppKit/O2Context_builtin_FT.m`):** Cache rasterized FreeType glyph bitmaps keyed by `(font_id, glyph_id, point_size_q6, scale_factor)` in a bounded 4 MiB LRU cache, purging automatically on `DISPATCH_SOURCE_TYPE_MEMORYPRESSURE`.
- **Dependencies:** `P8-GPU-1..4`, `P8-HARM-3` (all landed).
- **Gate (`tools/tests/HB-P8-PERF-3-compositor-idle-gate.sh`):** Dual-arch (`arm64` + `amd64`). Asserts `< 10 wakeups/s` and `0` compositor frames over 30 s idle soak; moves cursor + updates 32x32 clock and asserts `dirty_pixels_copied <= 8,192 px` (no full-screen composite) and `blur_buffer_bytes == 0`; runs 10,000-glyph text benchmark asserting `>= 5x` speedup / `>= 95%` glyph cache hit rate; `FAILS=0`.

#### `P8-PERF-4`: Full-Stack `dyld_shared_cache` Packing, `CoreText` Font Index Cache & Perf Regression Harness
- **Scope:**
  1. **Full GUI Framework Shared Cache (`tools/build_dyld_shared_cache.sh`, `tools/mkimage.sh`):** Invoke `Libraries/dyld/update_dyld_shared_cache_tool` / `cachebuilder` during image build to pack `CoreFoundation`, `Foundation`, `AppKit`, `CoreGraphics`, `QuartzCore`, `SkyLight`, `CoreText`, `Onyx2D`, `SwiftUI`, `Metal`, `IOSurface`, `CoreAudio`, `Security`, and `WebKit` into `dyld_shared_cache_{arm64,x86_64}`, with strict verification that all target frameworks appear in `.map`.
  2. **Persistent `mmap` Font Index Cache (`Frameworks/CoreText/CTFontManager.m`):** Pre-generate (or lazily build once) a compact binary font index (`/var/db/eden/font-index.bin`, validated by directory `mtime` + FNV-1a hash) + in-process `dispatch_once` cache so `CTFontManagerCopyAvailableFontFamilyNames()` / `PostScriptNames()` perform **0 full-file font reads** on app launch.
  3. **Unified Perf Harness (`tools/perf/eden-perf-bench.sh`, `tools/tests/HB-P8-PERF-4-app-launch-gate.sh`):** Measures warm launch latency (`Alacritty`, `Atlas`, `Settings`), verifies `>= 90%` framework shared-cache hit rate via `_dyld_image_header_containing_address` / `dyld_shared_cache` range check, and emits `perf-summary-{arm64,amd64}.json`.
- **Dependencies:** `P8-APP-5` (landed), `P8-OBS-4` (optional for `kdebug` trace export; falls back to `mach_absolute_time()` timestamps).
- **Gate (`tools/tests/HB-P8-PERF-4-app-launch-gate.sh`):** Dual-arch (`arm64` HVF + `amd64` TCG). Asserts all 14 core GUI frameworks present in `dyld_shared_cache_{arm64,x86_64}.map`, warm app launch `< 300 ms` on `arm64` HVF (`<= 3.0 s` on `amd64` TCG), `<= 2` font file `open()`s per launch, `FAILS=0`.

---

### 4.2 Strict File-Disjoint Boundary Matrix (Zero Overlap Across `P8-PERF-1..4` & `ROADMAP.md` Stages 1–39)

| Work Package | Strictly Owned Files | Disjointness Verification vs. Active `ROADMAP.md` Stages 1–39 |
|---|---|---|
| **`P8-PERF-1`** | `BSD/sbin/launchd/{launchd.c,core.c}`, `SystemLibrary/LaunchDaemons/*.plist`, `SystemLibrary/LaunchAgents/*.plist`, `Kernel/Extensions/IOVirtIOFamily/IOVirtIOTransport.cpp`, `Kernel/Extensions/IOVirtIOBlock/IOVirtIOBlock.cpp`, `tools/tests/HB-P8-PERF-1-boot-latency-gate.sh` | Zero overlap with `P8-PERF-2..4`; does not touch `SwiftUI` (Stage 27), `WebKit` (Stage 32), `APFS` (Stage 39), `DMG` (Stage 38), or `DEXT` (Stage 37). |
| **`P8-PERF-2`** | `Kernel/xnu/config/{MASTER.arm64.qemu_virt,MASTER.x86_64}`, `Kernel/xnu/osfmk/vm/vm_compressor.c`, `Kernel/xnu/bsd/kern/kern_memorystatus.c`, `tools/tests/HB-P8-PERF-2-vm-jetsam-gate.sh` | Zero overlap with `P8-PERF-1,3,4`; `P8-APFS` owns `Kernel/xnu/bsd/apfs/` (disjoint from `osfmk/vm/` & `kern_memorystatus.c`); `P8-OBS-4` owns `kdebug`/`ktrace` (disjoint). |
| **`P8-PERF-3`** | `CoreServices/SkyLightServer/{CARenderServerCore.c,SLVulkanCompositor.c,SkyLightServer.c}`, `Frameworks/QuartzCore/CADisplayLink.m`, `Frameworks/AppKit/O2Context_builtin_FT.m`, `tools/tests/HB-P8-PERF-3-compositor-idle-gate.sh` | Zero overlap with `P8-PERF-1,2,4`; `P8-HARM-1..4` and `P8-GPU-1..4` are already landed; `P8-SWIFTUI` owns `Frameworks/SwiftUI/` (disjoint from `O2Context_builtin_FT.m`). |
| **`P8-PERF-4`** | `tools/build_dyld_shared_cache.sh`, `tools/mkimage.sh` (cache step only), `Frameworks/CoreText/CTFontManager.m`, `tools/perf/eden-perf-bench.sh`, `tools/tests/HB-P8-PERF-4-app-launch-gate.sh` | Zero overlap with `P8-PERF-1..3`; `P8-APP-5` is already landed; `CoreText/CTFontManager.m` is untouched by Stages 36–39. |

---

## 5. Open Architectural Trade-Offs for Director Review

1. **Swapfile on Live ISO vs. Installed Disk (`P8-PERF-2`):** Should `arm64` default to `VM_PAGER_COMPRESSOR_WITH_SWAP` (`4`) globally (auto-degrading to `VM_PAGER_COMPRESSOR_NO_SWAP` (`2`) when `/private/var/vm` is on a read-only ISO/tmpfs), or keep `NO_SWAP` (`2`) on `< 4 GiB` QEMU test images to avoid disk I/O variance in CI? **Recommendation:** Default to `4` with automatic fallback to `2` when root/swap is read-only — matching real macOS Recovery vs. Installed behavior.
2. **Direct `/dev/fb` Scanout vs. `comp_surface` Readback (`P8-PERF-3`):** Bypassing `comp_surface` eliminates a 16.4 MiB copy per full frame, but QMP screenshot / screen-capture tools that read `comp_surface` (`IOSurface`) need a lazy-copy flag (`g_capture_clients > 0`). **Recommendation:** Default to direct `/dev/fb` write for zero-overhead presentation, enabling `comp_surface` mirror only while a screen-capture/recording client is attached.
3. **`dyld_shared_cache` Size vs. Image Footprint (`P8-PERF-4`):** Packing `WebKit` (~60–90 MiB) into `dyld_shared_cache` speeds up `Atlas` browser launch, but increases the ISO/disk image size by ~70 MiB per arch. **Recommendation:** Pack the 13 universal GUI/system frameworks (`CoreFoundation` through `SwiftUI`/`Metal`/`Security`, ~45 MiB delta) into `dyld_shared_cache` immediately, and evaluate `WebKit` inclusion once `Stage 32` stabilizes.
4. **Software Compositor SIMD (`pixman` MIT) vs. Native C Loops (`P8-PERF-3`):** On `arm64` HVF (Vulkan/Metal path), `pixman` is unnecessary. On `amd64` TCG (no host GPU), `pixman`'s SSE2/AVX2 paths can accelerate non-Vulkan software compositing 3–5x, at the cost of one small MIT dependency. **Recommendation:** Land per-rect damage + single-copy present first; vendor `pixman` (MIT) only if `amd64` TCG software-compositor gate fails its frame budget.
