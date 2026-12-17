<!-- SPDX-License-Identifier: MPL-2.0 -->
# EdenOS Bottom-Up Fleet Roadmap (2026-12-17)

Supersedes breadth-driven lane scheduling under `Docs/CANON.md`. Every layer is hardened bottom-up under **real unmodified macOS binaries and real workloads** — never synthetic probe line-count targets.

## 0. Fleet Audit, Concurrency & Anti-Churn Charter

### Candid Fleet Diagnosis
- **Metric gaming in `../fleet/phase-status.py`:** Phase 1 (`95%`), Phase 2 (`100%`), and Phase 3 (`90%`) award up to `55%` of a phase's score from `count_done("C"|"B"|"F")`. Combined with `KEEP THE FLEET FULL` at `../fleet/max = 17` (13 concurrent worker slots), COORD kept slots full by spawning self-replicating `"<subsystem> breadth N"` chains (`C1..C332`, `F1..F169`, `B1..B124`).
- **Synthetic test bloat:** `tools/tests/` has grown to **80 MB / 4,325 files**. Recent commits added 18k–28k lines of copy-pasted probe C and golden text for 2–5 lines of library edits (`C322`: +28,510/-2; `C320`: +19,675/-2; 10 consecutive `B115..B124` commits churning on `nc`/net-CLI goldens). Dozens of stale per-lane `Docs/compat/{B,C,F}*.md` files remain in `Docs/compat/`.
- **Dirty shared-tree hazard:** The main checkout currently holds uncommitted edits across 10 `Frameworks/AppKit/*` files (+819/-746 lines) and `Libraries/dyld/src/ImageLoaderMachOCompressed.cpp` (+26 lines), plus untracked `HB-phase4-cocoa-*`, `HB-phase5-swift-*`, and `usr/` artifacts. **Prerequisite 0:** audit, verify, and either commit or revert shared-tree `AppKit` and `dyld` changes before queueing any lane touching `Frameworks/AppKit` or `Libraries/dyld`.

### Non-Negotiable Anti-Churn Rules
1. **Ban synthetic breadth passes permanently:** `C<n>` lanes, `"Foundation breadth N"`, `"ImageIO breadth N"`, `"CoreText shaping N"` open-ended surveys, and `"networking CLI N"` flag-golden loops are **BANNED**. Drain currently running `C325`, `C327–C332`, `F168`, `F169` without killing mid-step; commit **only** if a lane fixes a real product-code bug, and queue **zero** breadth successors.
2. **Product-code & probe-size gate:** COORD MUST reject any lane diff that (a) makes zero behavioral fixes in product directories (`Kernel/`, `Libraries/`, `BSD/`, `Frameworks/`, `PrivateFrameworks/`, `CoreServices/`, `SysApps/`, `tools/{clt,image,symaudit}`), or (b) adds `>600` LoC of probe source in `tools/tests/` without testing a real unmodified macOS binary.
3. **Hard track budgets & stop conditions:** Every free-model track below has a fixed **max commit budget (1–3 commits)** and an **explicit stop condition**. Once met, COORD marks the track `[DONE]` in `Docs/fleet/STATE.md` and never spawns `N+1`. Any lane failing 2 `BULKTEST` rounds on a cross-component or kernel/ABI obstacle is parked and escalated in 3 bullets to `Docs/fleet/HARD-BLOCKERS.md`.
4. **Right-sized concurrency (`../fleet/max = 8`, idle slots required):**
   - Set `../fleet/max` to **`8`** (`1 COORD` + `2 BULKTEST` + **at most `5` concurrent free-model worker lanes**; use `9` only when keeping `BULKTEST3` dedicated to smarter-model cold-boot `HB-*` gates, keeping worker lanes capped at `<= 5`).
   - Why `<= 5` workers: at any bottom-up phase there are only 4–5 genuinely disjoint single-directory tracks suitable for free models (`subq-savant-1.4-free` / `muse-ember-1.1-free`), and `>5` workers contend on `../coord/buildlock` and starve `BULKTEST` QEMU HVF slots.
   - **Idle-slot rule:** When fewer than 5 unblocked tracks remain in the active layer, **leave excess slots idle**. Never invent filler work to keep slots occupied.

---

## Layer 1 — Solid Kernel & Boot
*Scope: XNU ARM64/amd64 (`xnu-6153.141.1` base), VM, VFS/HFS+, Mach IPC, kexts, virtio drivers, SMP stability under load, crash/panic hygiene.*

### Candid State Today
- **Solid:** Single-vCPU ARM64 HVF boot (`RELEASE_ARM64_QEMU_VIRT`), `iig` kext C++ ABI symbolsets without export filters (`K11`–`K13`), `HB-kern1/2/3` routing-socket/loopback/rlimit/fd parity, `launchd` `bootstrap_check_in` hardening, `RavynVirtIOConsole`, `RavynVirtIOHID`, `RavynVirtIONet`, and `IOSurfaceRoot.kext`.
- **Weak / Fragile / Missing:**
  - **Uniprocessor-only (`-smp 1`):** `tools/warmvm/run` (`-smp 1 -m 2G`) and `BULKTEST` never test `-smp 4`. SMP IPIs, pmap TLB shootdowns, Mach turnstile/voucher locking, and parallel `fork`/`posix_spawn`/`mmap` under multi-core contention are unverified.
  - **Emulated AHCI root I/O & HFS+ durability:** Root HFS+ mounts over synchronous emulated IDE/AHCI (`RavynAHCIPort.kext` + `ide-hd`) instead of `IOVirtIOBlock.kext`, making cold `BREW-GATE` runs take ~1,900–2,300s. No `virtio-9p`/`virtio-fs` host share exists (warmvm copies overlays over `virtio-console`). Dirty-journal HFS+ recovery (`fsck_hfs`) after hard power-off under write load is unverified.
  - **Crash, PTY & kqueue gaps:** Every guest fatal signal logs `Failed to send exception EXC_CORPSE_NOTIFY. error code: 5` (seen in `HB-phase4-cocoa-gate`). `libsystem_kernel/c62_kernel.c` still holds 311 `EDEN_UNIMPL` shims (`GAPS.md` lists 342 missing host `libsystem_kernel` exports across `proc_pidfdinfo`, workloop/kevent_qos, `mach_vm_*`), and PTY controlling-terminal / `SIGWINCH` / job-control edge cases have not been stressed under real TUI multiplexers (`tmux`, `nvim`).
  - **amd64 drift & `xnu-12377` limbo:** `../build/ninja-x86_64` has not been built since 2026-12-13; `xnu-12377.121.6` (`K1`–`K6`) sits half-ported in `../build/` and must stay frozen so kernel effort does not split.

### Smarter-Model Hard Blockers (`Docs/fleet/HARD-BLOCKERS.md`)
- **`HB-L1-smp4-stress`:** Boot ARM64 HVF with `-smp 4 -m 4G`; pass a 60s concurrent stress gate (16-way `posix_spawn`/`fork` + `mmap`/`munmap` + Mach port/XPC churn + `kqueue` + parallel HFS+ file writes) with 0 panics, 0 stuck `U`-state tasks, and clean `fsck_hfs -n` post-sync; promote `-smp 2` or `-smp 4` as default in `warmvm` and `BULKTEST`.
- **`HB-L1-virtioblk-root`:** Boot root HFS+ directly over `IOVirtIOBlock.kext` (keeping `RavynAHCIPort` tested on a secondary image), cutting cold disk I/O latency and verifying barrier/flush semantics + dirty-reboot journal replay.
- **`HB-L1-corpse-pty-procinfo`:** Fix or cleanly silence `EXC_CORPSE_NOTIFY` (`kr=5`) with symbolicated crash reports in `/Library/Logs/DiagnosticReports`, close `proc_pidinfo`/`proc_pidfdinfo` gaps needed by `lsof`/activity monitors, and verify PTY session-leader/`TIOCSCTTY`/`TIOCGWINSZ`/`SIGWINCH` delivery under nested PTYs.
- **`HB-L1-amd64-milestone`:** Full `x86_64` world + kernel compile and single `x86-boot-allowed` login smoke boot at Phase 4 and Phase 5 exit milestones.

### Free-Model Fleet Lanes
- *Kernel/libsystem_kernel C-lanes remain permanently banned.*
- **`B-fs-recovery` (Owner: `BSD/sbin/{fsck_hfs,newfs_hfs,mount,mount_hfs}`, `BSD/bin/df` | Max budget: 2 commits):**
  - **Goal:** Verify and fix `newfs_hfs` → populate → simulated dirty header/journal → `fsck_hfs -fy` → `mount_hfs` + `df`/`statfs` block-accounting parity against macOS `hdiutil`/`fsck_hfs` fixtures.
  - **Gate:** `<2s` warm guest image roundtrip + corruption-repair probe (`0` unrecovered catalog errors, `fsck_hfs -n` exit `0`).
  - **Stop condition:** Clean journal/catalog repair probe passes once in guest; track closes permanently.

---

## Layer 2 — Solid Userland & Runtime
*Scope: `dyld`, `libSystem`, `launchd`, core system daemons, POSIX/BSD CLI corpus, shells/dev tools, Swift/ObjC/C++ runtimes.*

### Candid State Today
- **Solid:** `libSystem` C/POSIX/malloc/pthread/dispatch/xpc core, `libc++`, `libobjc.A.dylib`, 6 prebuilt Homebrew arm64 bottles (`ripgrep`, `jq`, `git`, `neovim`, `python@3.15`, `node`), 12/12 strict-Denim image tools, and strict-Denim `xcrun`, `xcode-select`, `lipo`, `install_name_tool`, `codesign`, `size`, `nm`, `plutil`, `lsbom`, `xar`.
- **Weak / Fragile / Missing:**
  - **Swift 6.2 runtime cold-boot FAILURE (`HB-phase5-swift` r1 FAIL):** `sysroot-arm64/usr/lib/swift/` has 9 `libswift*.dylib` libraries built, *but* `HB-phase5-swift` failed cold boot (`gate rc=1`, `<no output>`) overlaying `usr/lib/dyld` + `libdyld.dylib` (with uncommitted `ImageLoaderMachOCompressed.cpp` in the shared tree). Until this passes, **zero** Swift CLI or Cocoa apps run.
  - **Unstaged CoreServices daemons & early-boot `notifyd` race:** `CoreServices/cfprefsd` (2,000 LoC), `CoreServices/distnoted` (900 LoC), and `CoreServices/lsd` (2,300 LoC) exist in source, **but none has a binary in `sysroot-arm64/usr/libexec` or a `.plist` in `sysroot-arm64/System/Library/LaunchDaemons`!** Boot serial logs `[EDEN-UNIMPL] pid=1 libsystem_notify::notifyd_unreachable`, and dead `org.ravyn.d16ws-app.plist` is still installed in `LaunchDaemons`.
  - **`libSystem` umbrella & `os_log` gaps (`GAPS.md`):** 6 `libsystem_*.dylib` entries (`oslog`, `sysctl`, `telemetry`, `trust`, `util`, `voucher`) report `ABSENT` in `compat_audit.py` install-name checks, and `libsystem_trace` (`_os_log_impl`, `os_signpost_*`) misses 166 exports heavily imported by modern Apple/Swift binaries.
  - **`CORPUS-CLI-100` never executed & missing everyday macOS CLIs:** Phase 1's canonical `100 unmodified macOS arm64 CLI binaries` gate was never assembled. `sysroot-arm64/usr/bin` lacks standard macOS utilities expected by scripts and developers: `pbcopy`/`pbpaste`, `defaults`, `plutil`/`otool`/`strip`/`strings`/`ar` promoted to `/usr/bin`, `tar`/`gzip`/`bzip2`/`xz`/`unzip`/`ditto`, `file`, `less`, `vm_stat`, `lsof`.
  - **In-guest native SDK compilation unverified:** `clang-17` and `ld64` sit in `Library/Developer/CommandLineTools/usr/bin`, but in-guest compilation (`xcrun clang hello.c` / `xcrun clang -framework Foundation`) against an installed guest `MacOSX.sdk` has no gate.

### Smarter-Model Hard Blockers (`Docs/fleet/HARD-BLOCKERS.md`)
- **`HB-L2-swift6-dyld`:** Clean up shared-tree `dyld` edits, root-cause `HB-phase5-swift` cold-boot failure (`dyld` Swift metadata sections / `_dyld_register_for_bulk_image_loads` / protocol conformance descriptors), and pass `HB-phase5-swift` cold `BULKTEST` (generics, witnesses, `Codable`, `TaskGroup`/`actor` concurrency, `Regex`, `Foundation` bridging) with R1–R9 ladder green.
- **`HB-L2-core-daemons-umbrella`:** Build and stage `cfprefsd`, `distnoted`, and `lsd` into `sysroot-arm64/usr/libexec` + `System/Library/LaunchDaemons`, remove `org.ravyn.d16ws-app.plist`, fix PID 1/2 `notifyd_unreachable` bootstrap ordering, and resolve the 6 `ABSENT` `libsystem_*` install-name re-exports + `libsystem_trace` (`os_log`) ABI entrypoints.
- **`HB-L2-guest-sdk-selfhost`:** Stage a complete `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk` (headers + `.tbd` stubs matching sysroot dylibs/frameworks) so native in-guest `xcrun clang` (C11), `xcrun clang++` (C++20), and `xcrun clang -fobjc-arc -framework Foundation -framework CoreGraphics` compile, link, and run inside EdenOS.

### Free-Model Fleet Lanes
- **`D-cctools-finish` (Owner: `tools/clt/macho-tools/{otool,strip,strings,ar}` | Max budget: 2 commits after `D20`):**
  - **Goal:** Finish strict-Denim (`unproved = "error"`) `otool` (`-hv`, `-L`, `-l`, `-tV`/section dumps), `strip`, `strings`, and `ar`/`ranlib`; stage all 9 Denim Mach-O/plist/bom/xar tools into `/usr/bin` and `/Library/Developer/CommandLineTools/usr/bin`.
  - **Gate:** `<2s` differential output + exit-code parity vs `/usr/bin/{otool,strip,strings,ar}` on real fat + arm64 Mach-O dylibs/executables.
  - **Stop condition:** All 9 cctools binaries staged in sysroot `/usr/bin` and passing guest differential gate; **freeze `D-cctools` permanently**.
- **`B-macos-userland-clis` (Owner: `BSD/usr.bin/` new subdirs only | Max budget: 3 commits):**
  - **Goal:** Commit 1: `pbcopy`/`pbpaste` (wired to `/usr/libexec/pboard`) + `defaults` CLI (`read`/`write`/`delete`/`domains` wired to `CFPreferences`/`NSUserDefaults`). Commit 2: archive utilities (`tar` → `bsdtar`, `gzip`/`gunzip`, `bzip2`, `xz`, `unzip`, `ditto` preserving permissions/symlinks/rsrc). Commit 3: `file` (magic detection for Mach-O/fat/scripts/archives/images) + `vm_stat` (Mach `host_statistics64`).
  - **Gate:** `<2s` real shell-pipeline and binary roundtrip probe per commit in warm guest.
  - **Stop condition:** All listed utilities exist in `sysroot-arm64/usr/bin` and pass roundtrip gates (`<= 3` commits total).
- **`B-corpus-cli-100` (Owner: `tools/tests/corpus-cli-100/` | Max budget: 2 commits):**
  - **Goal:** Assemble and run an automated `<30s` warm-guest harness executing **100 real, unmodified macOS/Homebrew arm64 CLI binaries** (core `/bin` & `/usr/bin` host copies + Homebrew `rg`, `jq`, `git`, `python3`, `node`, `sqlite3`, `zstd`, `fd`, `bat`, `curl`, `openssl`) on non-trivial workloads (pipes, regex, JSON, SQLite transactions, subshells, signal handling). Do not fake fixes with stubs: fix simple userland env/path issues in-lane and file kernel/dyld symbol failures to `HARD-BLOCKERS.md`.
  - **Gate:** `100/100` unmodified arm64 CLI binaries exit `0` with exact expected stdout/file outputs, writing `tools/tests/CORPUS-CLI-100-PASS`.
  - **Stop condition:** `100/100` PASS achieved and wired into `phase-status.py`.

---

## Layer 3 — Solid Network & Security Layer
*Scope: BSD sockets, routing/DNS/DHCP, `SystemConfiguration`, `Network.framework`, `CFNetwork`/`NSURLSession` TLS, network daemons/clients (`sshd`/`ssh`), clean `Security`/Keychain boundaries.*

### Candid State Today
- **Solid:** `virtio-net` + DHCP (`ravyn-ipconfigd`) + `mDNSResponder` unicast DNS + `/etc/ssl/cert.pem` + `curl`/`git` HTTPS (`BREW-GATE` 0-warning PASS) + isolated `Security.framework` keychain-db, CMS, and `security verify-cert` (`HB-security-final`).
- **Weak / Fragile / Missing:**
  - **Zero `Network.framework` & 0-export `libsystem_network.dylib` (`GAPS.md` row 59):** Modern macOS binaries (macOS 10.14–26 CLIs, daemons, Swift packages, Cocoa apps) use `nw_connection_*` / `nw_path_monitor_*` instead of raw BSD sockets. Both `Network.framework` and `libnetwork`/`libsystem_network` exports are completely absent.
  - **`SystemConfiguration.framework` missing from `sysroot-arm64/System/Library/Frameworks`:** Source exists in `Frameworks/SystemConfiguration/`, and `configd`/`scutil` run, *but* the framework bundle is not staged in `sysroot-arm64/System/Library/Frameworks`, breaking unmodified binaries linking `SCNetworkReachability` or `SCDynamicStore`.
  - **`CFNetwork` & `Foundation` `NSURLSession` native TLS unverified:** `curl` in `BREW-GATE` uses its own bundled TLS library, masking Apple-stack TLS! `Foundation/NSURLSession.m` (2,403 LoC over `NSURLConnection`) and `CFNetwork` `CFSocketStream` have not been gated against real TLS 1.2/1.3 handshakes + `SecTrustEvaluateWithError` X.509 validation (valid chain vs expired/wrong-SAN/untrusted CA).
  - **Missing guest `sshd` & multicast `.local` verification:** `BSD/usr.sbin/sshd` exists in source but is absent from `sysroot-arm64/usr/sbin/`.
  - **Crypto/Security boundary:** `libcorecrypto` still logs ~1,038 `EDEN_UNIMPL` entrypoints; `Security.framework` lacks `SecKey` ECDSA/Ed25519 generation/signing and `SecureTransport` (`SSLContext`) used by older macOS frameworks (while host Keychain probes remain banned for free lanes to prevent host popup regressions).

### Smarter-Model Hard Blockers (`Docs/fleet/HARD-BLOCKERS.md`)
- **`HB-L3-network-framework`:** Implement and stage `Network.framework` + `libsystem_network.dylib` (`nw_endpoint`, `nw_parameters`, `nw_connection` TCP/UDP/TLS over `libdispatch` + `kqueue` + LibreSSL/BoringSSL + `SecTrust`, `nw_listener`, `nw_path_monitor`), gated by an unmodified macOS arm64 binary compiled with `-framework Network` performing live TCP + TLS 1.3 requests.
- **`HB-L3-urlsession-tls-sectrust`:** Wire real TLS 1.2/1.3 + `SecTrustEvaluateWithError` (backed by `/etc/ssl/cert.pem` — FREEDOM policy bypasses code-signing/Gatekeeper only, **never** X.509 TLS validation!) + `SecKey` ECDSA/RSA verification into `CFNetwork` and `NSURLSession`, verified against an in-guest local HTTPS test server (valid cert `200 OK`; wrong-host, expired, and untrusted-root certs rejected with exact `NSURLErrorServerCertificate*` codes).

### Free-Model Fleet Lanes
- *`B115..B124`-style net-CLI flag/golden breadth lanes (`nc`, `ping`, `arp`, `ndp`, `netstat`) are frozen permanently.*
- **`F-sysconfig-framework` (Owner: `Frameworks/SystemConfiguration/`, `SysApps/configd/` | Max budget: 1 commit):**
  - **Goal:** Build and stage `SystemConfiguration.framework` into `sysroot-arm64/System/Library/Frameworks/` with working `SCNetworkReachabilityCreateWithName`/`Address`, `SCNetworkReachabilityGetFlags`, `SCDynamicStoreCopyValue` (`State:/Network/Global/DNS`, `IPv4`), and `SCDynamicStoreCopyComputerName`/`LocalHostName`.
  - **Gate:** Unmodified host-compiled arm64 binary linking `-framework SystemConfiguration` passes `<2s` reachability + DNS/interface store probe in guest.
  - **Stop condition:** 1 PASS commit staged in sysroot.
- **`B-openssh-loopback` (Owner: `BSD/usr.sbin/sshd/`, `BSD/usr.bin/{ssh,scp,sftp,ssh-keygen,ssh-agent}` | Max budget: 1 commit):**
  - **Goal:** Build and stage `sshd` + OpenSSH client tools into `sysroot-arm64`, add host-key generation + localhost test harness, and verify Ed25519 keypair auth (`ssh`, `scp`, `sftp`, `-L` local port forward) in guest.
  - **Gate:** `<5s` guest loopback `ssh-keygen` → `sshd` → `ssh`/`scp`/`sftp` roundtrip binary transfer with SHA-256 match.
  - **Stop condition:** 1 PASS commit staged in sysroot.

---

## Layer 4 — Solid Core Frameworks
*Scope: `CoreFoundation`, `Foundation`, `CoreGraphics`/`Onyx2D`, `CoreText`, `ImageIO`, `ColorSync`, `UniformTypeIdentifiers`, `CoreUI`/`UIFoundation`/`CoreAutoLayout`, `CoreAudio`/`AudioToolbox`, `CoreVideo`/`Accelerate`, `LaunchServices`, `pboard`, `FSEvents`.*

### Candid State Today
- **Solid:** `CoreFoundation`, `Foundation` value/collection/archiving core, `ImageIO` PNG/JPEG/TIFF/GIF/BMP codecs, `IOSurface` Mach ports, `LaunchServices` registry, and `/usr/libexec/pboard` Mach daemon.
- **Weak / Fragile / Missing:**
  - **Almost zero fonts in guest (`sysroot-arm64/System/Library/Fonts/` has ONLY `SFHebrew.ttf`!):** There are **no Latin Sans/Serif/Mono fonts** installed in the guest sysroot! This directly caused `F147` to skip CoreGraphics text parity and caused `HBPhase4Cocoa` to log `convertFont:toHaveTrait: failed, Inter Regular 2`.
  - **`ColorSync.framework` is a 3-line empty stub (`Frameworks/ColorSync/ColorSync.c`):** Blocks CMYK/DisplayP3/ICC profile transforms in `CoreGraphics` (`F147` `csCmykOnRgb`) and `ImageIO`.
  - **`CoreUI`, `UIFoundation`, and `CoreAutoLayout` (~7,300 LoC in `PrivateFrameworks/`) are NOT staged in `sysroot-arm64/System/Library/PrivateFrameworks/`:** Only `SkyLight.framework` is staged in `PrivateFrameworks`. Stock macOS binaries linking `UIFoundation` (TextKit / `NIBArchive`), `CoreAutoLayout` (`NSLayoutConstraint`), or `CoreUI` (`Assets.car`) fail dynamic linking or miss core layout/asset classes.
  - **Missing `UniformTypeIdentifiers.framework`, unstaged `CoreAudio`/`AudioToolbox`, no `Accelerate`:** Almost all macOS 11+ apps link `UniformTypeIdentifiers` (`UTType`); `Frameworks/CoreAudio` and `Frameworks/AudioToolbox` exist in tree but are absent from `sysroot-arm64/System/Library/Frameworks/` with no null/clocked HAL output device; `Accelerate.framework` (`vImage`/`vDSP`/`BLAS`) is absent.
  - **Disconnected framework IPC:** `Foundation` still has 329 `NSUnimplementedMethod()` traps; `NSUserDefaults` is not wired live to `cfprefsd`, `NSDistributedNotificationCenter` is not wired to `distnoted`, and `FSEvents` lacks verified multi-process `kqueue`/vnode stream delivery.

### Smarter-Model Hard Blockers (`Docs/fleet/HARD-BLOCKERS.md`)
- **`HB-L4-privateframeworks-wiring`:** Build and stage `CoreUI.framework`, `UIFoundation.framework`, and `CoreAutoLayout.framework` into `/System/Library/PrivateFrameworks` with exact macOS install names and umbrella re-exports from `AppKit`/`Foundation`, wiring `Assets.car` (`CUICatalog`), `NIBArchive`, and Cassowary `NSLayoutConstraint` solving into `AppKit`.
- **`HB-L4-ipc-defaults-distnoted-fsevents`:** Connect `CFPreferences`/`NSUserDefaults` ↔ `cfprefsd`, `CFNotificationCenterGetDistributedCenter`/`NSDistributedNotificationCenter` ↔ `distnoted`, and `FSEventStream` ↔ XNU `EVFILT_VNODE`/directory watcher across separate guest processes.

### Free-Model Fleet Lanes
- *Drain `F147` (CoreGraphics 1x stroke math), `F164` (CoreText), `F168` (Foundation), and `F169` (ImageIO); spawn **zero** further breadth/shaping survey lanes.*
- **`F-system-fonts` (Owner: `SystemLibrary/Fonts/` or font staging in `Makefile`, `Frameworks/CoreText/`, `Frameworks/Onyx2D/` | Max budget: 1 commit):**
  - **Goal:** Stage permissive Latin UI Sans (`Inter`), Monospace (`JetBrains Mono` / `Liberation Mono`), and Serif (`Liberation Serif`) TTF families (Regular, Bold, Italic, BoldItalic) into `sysroot-arm64/System/Library/Fonts/`, map macOS system font aliases (`.AppleSystemUIFont`, `SF Pro`, `Helvetica`, `Helvetica Neue`, `Menlo`, `Monaco`, `Times`, `Courier`) in `CoreText`/`Onyx2D`/`AppKit`, and make `CTFontCreateCopyWithSymbolicTraits` / `-[NSFontManager convertFont:toHaveTrait:]` resolve Bold/Italic cleanly.
  - **Gate:** Unmodified host-compiled `CoreText`/`CoreGraphics` binary renders multi-weight Latin + UTF-8 text offscreen to non-blank anti-aliased PNGs in guest with 0 font-lookup warnings.
  - **Stop condition:** 1 PASS commit staged in sysroot.
- **`F-colorsync` (Owner: `Frameworks/ColorSync/`, `Frameworks/CoreGraphics/CGColorSpace.m` | Max budget: 1 commit):**
  - **Goal:** Replace 3-line `ColorSync.c` with real ICC v2/v4 header/tag parser + built-in sRGB, Display P3, Generic Gray, and Generic CMYK profiles + `ColorSyncTransformCreate`/`ColorSyncTransformConvert`, wiring `CGColorSpace` CMYK→RGB conversions.
  - **Gate:** `<2s` host-vs-guest pixel transform probe (`sRGB ↔ DisplayP3`, `GenericCMYK → sRGB`) within `±1` LSB.
  - **Stop condition:** 1 PASS commit staged in sysroot.
- **`F-uniformtypeidentifiers` (Owner: `Frameworks/UniformTypeIdentifiers/` | Max budget: 1 commit):**
  - **Goal:** Implement and stage `UniformTypeIdentifiers.framework` (`UTType` ObjC class + standard `UTType*` constants backed by `LaunchServices` UTI table: `typeWithIdentifier:`, `typeWithFilenameExtension:`, `typeWithMIMEType:`, `conformsToType:`, `preferredFilenameExtension`, `preferredMIMEType`).
  - **Gate:** Unmodified host-compiled arm64 binary linking `-framework UniformTypeIdentifiers` passes `<2s` differential probe vs macOS host.
  - **Stop condition:** 1 PASS commit staged in sysroot.
- **`F-audio-stack` (Owner: `Frameworks/CoreAudio/`, `Frameworks/AudioToolbox/` | Max budget: 2 commits):**
  - **Goal:** Stage `CoreAudio.framework` and `AudioToolbox.framework` into `sysroot-arm64/System/Library/Frameworks/`; provide a clock-paced Null/Loopback default `AudioDeviceID` in `HALEngine.c` so `AudioObjectGetPropertyData(kAudioHardwarePropertyDefaultOutputDevice)` and `AudioQueue`/`AudioUnit` render callbacks run deterministically without hanging; verify WAV/AIFF/ALAC `AudioFile` + `ExtAudioFile` + `AudioConverter` PCM decode.
  - **Gate:** Unmodified host-compiled binary linking `-framework CoreAudio -framework AudioToolbox` decodes WAV/ALAC and renders 100ms of clocked audio callbacks in `<2s`.
  - **Stop condition:** 2 commits max; both frameworks staged and passing guest binary gate.
- **`F-corevideo-accelerate` (Owner: `Frameworks/CoreVideo/`, `Frameworks/Accelerate/` | Max budget: 2 commits):**
  - **Goal:** Commit 1: complete `CoreVideo.framework` `CVPixelBuffer` (`IOSurface`-backed + planar/BGRA lock/baseAddress) and `CVDisplayLink` 60 Hz dispatch timer. Commit 2: build and stage `Accelerate.framework` (`vDSP`, `vImage` BGRA/lanczos/unpremultiply, and `cblas_sgemm`/`dgemm` clean C/NEON subset).
  - **Gate:** Unmodified host-compiled binary linking `-framework CoreVideo -framework Accelerate` passes `<2s` host-vs-guest numerical & `IOSurface` pixel-buffer probe.
  - **Stop condition:** 2 commits max; staged in sysroot.

---

## Layer 5 — Solid Display & Cocoa Layer
*Scope: `SkyLightServer`, `CARenderServer`, `IOHID`/`hidd`, `IOSurface`, `QuartzCore`, `AppKit`, `Metal` fallback, unmodified stock-SDK Cocoa `.app` parity.*

### Candid State Today
- **Solid:** `RavynVirtIOHID` → `hidd` (`com.apple.iohideventsystem`), cross-process `IOSurface` Mach ports, `SkyLightServer` + `CARenderServerCore` NEON multi-window alpha compositor, live cursor, window titlebar drag/close, top menu bar, `loginwindow`, and initial stock-SDK window rendering + first button click receipt (`COCOA-BUTTON-CLICKED count=1`).
- **Weak / Fragile / Missing:**
  - **Post-click `SIGSEGV` in `AppKit` (`HB-phase4-cocoa-gate` FAIL) + dirty shared tree:** Immediately after `COCOA-BUTTON-CLICKED count=1`, `HBPhase4Cocoa` dies with `SIGSEGV` (`libobjc.A.dylib+0x93b0` ← `AppKit+0xcac4` ← `AppKit+0xc328`), leaving `menu=0 txt=0`, while 10 `Frameworks/AppKit/*` files sit uncommitted in the main checkout. `-[NSDisplay cursorWithName:]` is also unimplemented (`NSDisplay.m:209`).
  - **Real Xcode `.app` bundle gap (440 `NSUnimplementedMethod` sites in `AppKit`, 2,389 missing ObjC classes in `GAPS.md`):** Real macOS apps load compiled `.nib`/`.storyboardc` archives, `Assets.car` icons, Auto Layout constraints (`NSLayoutConstraint`/`NSStackView`), layer-backed views (`wantsLayer = YES` committing `CALayer` trees to `CARenderServer`), `NSViewController`/`NSWindowController`, and `NSPasteboard` (`Cmd+C`/`Cmd+V`).
  - **Compositor & display limits:** `SkyLightServer` continuously blits full `800x600@32bpp` frames even when idle (`seq=54..59` with unchanged CRC), lacks dirty-rect event-paced sleeping, lacks `1280x800`+ / 2x HiDPI `backingScaleFactor`, and has no `Metal.framework` dylib (causing dyld load failure on any stock Cocoa/Swift app linking `-framework Metal`).

### Smarter-Model Hard Blockers (`Docs/fleet/HARD-BLOCKERS.md`)
- **`HB-L5-unmodified-cocoa-gate`:** Reconcile and commit/clean the shared-tree `Frameworks/AppKit` diff, symbolize and fix the post-click `AppKit+0xcac4` `SIGSEGV`, complete top-menu click dispatch (`menu=1`) and `NSTextField` key-window first-responder typing (`txt=1`), and pass `UNMODIFIED-COCOA-GATE` cold `BULKTEST` (`ready=1 btn=1 menu=1 txt=1`, 0 crashes).
- **`HB-L5-storyboard-autolayout-calayer`:** Wire compiled `.nib`/`.storyboardc` (`UIFoundation` `nibarchive.c` + `NSNib`/`NSStoryboard`), `NSViewController`/`NSWindowController`, Auto Layout (`CoreAutoLayout` layout pass before display), layer-backed `NSView` (`CALayer` → `CARenderServer`), and `NSPasteboard` ↔ `/usr/libexec/pboard` so standard Xcode template Cocoa apps (Objective-C and Swift, once `HB-L2-swift6-dyld` passes) run unmodified.
- **`HB-L5-skylight-damage-modeset`:** Make `SkyLightServer` damage-driven (0 frame blits when no surface or cursor moved), support `1280x800` default desktop resolution + 2x Retina backing-scale negotiation, and harden multi-process window z-order, active-app menu bar switching, and clean client-crash teardown.

### Free-Model Fleet Lanes
- *Do NOT touch `Frameworks/AppKit` until `HB-L5-unmodified-cocoa-gate` lands and clears the shared-tree `AppKit` diff.*
- **`W-metal-shim` (Owner: `Frameworks/Metal/`, `Frameworks/MetalKit/` | Max budget: 1 commit, can run immediately):**
  - **Goal:** Build and stage `Metal.framework` and `MetalKit.framework` into `sysroot-arm64/System/Library/Frameworks/` exporting standard public C functions (`MTLCreateSystemDefaultDevice()`, `MTLCopyAllDevices()` returning `nil` / empty `NSArray` cleanly, matching headless/VM macOS without Metal GPU) and stub ObjC class symbols (`MTKView`, `MTLRenderPassDescriptor`, `MTLCompileOptions`) with `EDEN_UNIMPL_LOG` so stock apps linking Metal load via `dyld` and take their CoreGraphics/software fallback path.
  - **Gate:** Unmodified host-compiled Cocoa/CLI binary linking `-framework Metal -framework MetalKit` launches in guest without dyld missing-library/symbol errors and matches macOS headless no-GPU return semantics.
  - **Stop condition:** 1 PASS commit staged in sysroot.
- **`W-appkit-widgets` (Owner: scoped `Frameworks/AppKit/` subdirs, **UNLOCKED ONLY AFTER `HB-L5-unmodified-cocoa-gate`** | Max budget: 3 sequential commits):**
  - **Goal:** Commit 1: `NSCursor` / `-[NSDisplay cursorWithName:]` + standard arrow/IBeam/resize cursor bitmaps sent to `SkyLightServer`. Commit 2: `NSScrollView` + `NSTableView` / `NSOutlineView` data-source rendering, mouse wheel scrolling, and row selection. Commit 3: `NSAlert` + `NSOpenPanel` / `NSSavePanel` directory browser sheet + `NSTextView` selection & `Cmd+X/C/V/A` pasteboard actions.
  - **Gate:** Unmodified host-compiled stock-SDK Cocoa test `.app` per commit driven via QMP mouse/keyboard events with screenshot pixel/CRC + serial state assertions.
  - **Stop condition:** 3 commits max; all 3 stock-SDK control `.app` gates pass on cold/warm GUI guest.

---

## Layer 6 — Solid Desktop & Real App Ecosystem
*Scope: `loginwindow` desktop session, `Dock`/Launcher, `Terminal.app`, `Filer.app`, `.dmg`/`.pkg` app installation, real macOS CLI/TUI/GUI app corpus.*

### Candid State Today
- **Solid:** `LaunchServices` `.app` discovery + `LSOpen`, `pboard` daemon, basic 142-line `loginwindow` + `SkyLightServer` menu bar.
- **Weak / Fragile / Missing:**
  - **Legacy desktop code is dead pre-SkyLight debt:** `CoreServices/Dock`, `CoreServices/Filer` (94 lines), `SysApps/RavynDesktop`, `SysApps/RavynTerminal`, and `SysApps/grabscr` (`gnustep-2.0` flags in `SysApps/Makefile`) target the frozen legacy WindowServer path and are not staged in `sysroot-arm64/Applications/` (which currently contains only `HBPhase4Cocoa.app`).
  - **No native SkyLight `Terminal.app`:** There is no graphical terminal emulator connecting `AppKit`/`SkyLight` + `/dev/ptmx` + `/bin/zsh` + `CoreText` monospace rendering.
  - **No `.dmg` / `.pkg` installer workflow & no real third-party `.app` corpus:** Real macOS software ships as `.dmg` or `.pkg` archives and expects `Dock`, `Filer`, `Terminal`, and `SystemUIServer` in a coherent desktop session.

### Smarter-Model Hard Blockers (`Docs/fleet/HARD-BLOCKERS.md`)
- **`HB-L6-terminal-app`:** Build a rock-solid native Cocoa/SkyLight `/Applications/Utilities/Terminal.app` (real `/dev/ptmx` PTY forkpty, `kqueue` non-blocking master read, xterm-256color/truecolor VT parser, `CoreText` monospace cell renderer, live `TIOCSWINSZ`/`SIGWINCH` resize, scrollback buffer, `Cmd+C`/`Cmd+V` via `pboard`, multi-tab/multi-window), gated by launching `Terminal.app` on cold boot and running interactive `zsh`, `nvim`, and `brew --version` via QMP keystrokes.
- **`HB-L6-desktop-session`:** Upgrade `loginwindow` into a complete desktop session manager launching `SystemUIServer` (top-right clock, network & memory status in menu bar), `Dock.app`, and desktop background surface, with `Cmd+Tab` window/app switching via `SkyLightServer` + `LaunchServices` and crash isolation (restarting a crashed desktop agent without dropping user apps).

### Free-Model Fleet Lanes (Unlocked progressively: `D-dmg-pkg` now; GUI lanes after Layer 5 `UNMODIFIED-COCOA-GATE`)
- **`D-dmg-pkg-installer` (Owner: `tools/image/dmg/`, `tools/clt/pkgutil/` | Max budget: 2 commits, can run immediately after `D-cctools-finish`):**
  - **Goal:** Build pure strict-Denim (`unproved = "error"`) hostile-format readers/extractors: Commit 1: `dmg` tool parsing UDIF `koly` trailer, XML plist `blkx` run tables (raw/zero/zlib/lzfse/adc), GPT/Apple_HFS partition extraction into directory or `.hfs` image. Commit 2: `pkgutil` (`--expand`, `--Bom`, payload `cpio`/`pbzx` extraction using `xar`+`lsbom` logic) to unpack real macOS `.pkg` and `.dmg` distributions directly into `/Applications` inside EdenOS.
  - **Gate:** `<2s` host-vs-guest extraction + SHA-256 tree verification on real macOS `.dmg` (zlib + lzfse `blkx`) and `.pkg` fixtures.
  - **Stop condition:** 2 commits max; both tools staged in `/usr/bin` and verified on real `.dmg`/`.pkg` fixtures.
- **`W-eden-dock` (Owner: `CoreServices/Dock/` rewrite on Cocoa/SkyLight | Max budget: 2 commits, post-Layer 5):**
  - **Goal:** Minimalist, vibrant Eden-themed `Dock.app` (no botanical/green clichés; clean Sanctuary Fig Leaf accent palette) discovering `/Applications` & `/Applications/Utilities` via `LaunchServices`, displaying pinned + running app icons, launching via `LSOpen`, and focusing/unminimizing windows via `SkyLight`.
  - **Gate:** Cold boot desktop screenshot + QMP click on `Dock` icon launches and focuses target `.app`.
  - **Stop condition:** 2 commits max.
- **`W-eden-filer` (Owner: `CoreServices/Filer/` rewrite on Cocoa/SkyLight | Max budget: 2 commits, post-Layer 5):**
  - **Goal:** Fast, minimalist Miller-column `Filer.app` using `AppKit` + `UniformTypeIdentifiers` + `LaunchServices` (navigate volumes/folders, create folder, copy/move/rename/delete, double-click `.app` to launch or text file to open).
  - **Gate:** Cold/warm GUI guest QMP navigation in `Filer.app` into `/Applications` + double-click launch verified via screenshot & `LaunchServices` active-app state.
  - **Stop condition:** 2 commits max.
- **`W-real-app-corpus` (Owner: `tools/tests/corpus-apps/` | Max budget: 2 commits, post-`HB-L6-terminal-app`):**
  - **Goal:** Commit 1 (`CORPUS-TUI-10`): run 10 real interactive TUI apps (`nvim`, `tmux`, `zsh` line-editor, `python3` REPL, `node` REPL, `sqlite3`, `less`, `top`, `git log -p`, `nc` chat) inside PTY/`Terminal.app` with scripted keystrokes. Commit 2 (`CORPUS-APP-10`): run 10 real unmodified stock-SDK macOS arm64 `.app` bundles (mixed Objective-C & Swift: calculator, text editor, image viewer, plist/JSON inspector, multi-window preferences app, and real open-source macOS `.app` releases unpacked via `dmg`/`pkgutil`) verifying launch, rendering, click/key dispatch, pasteboard, and clean `Cmd+Q`.
  - **Gate:** `10/10` TUI and `10/10` unmodified `.app` bundles pass with `0` crashes (`CORPUS-APP-10-PASS`).
  - **Stop condition:** Both corpus gates green and wired into `phase-status.py`.

---

## Execution Order & `phase-status.py` Re-Calibration

### Strict Wave Ordering for Free-Model Fleet (`<= 5` concurrent worker lanes)
1. **Wave 1 (Immediate — while smarter model resolves `HB-L5-unmodified-cocoa-gate` & `HB-L2-swift6-dyld`):**
   - `D-cctools-finish` (`otool`, `strip`, `strings`, `ar` -> `/usr/bin`)
   - `F-system-fonts` (stage Latin Sans/Mono/Serif fonts + system font alias table)
   - `F-colorsync` (real sRGB/P3/CMYK ICC transform replacing 3-line stub)
   - `F-sysconfig-framework` (stage `SystemConfiguration.framework` in sysroot)
   - `W-metal-shim` (stage clean `Metal.framework` / `MetalKit.framework` no-GPU fallback)
2. **Wave 2 (As Wave 1 slots close — no breadth filler):**
   - `B-macos-userland-clis` (`pbcopy`/`pbpaste`+`defaults`; archive tools; `file`+`vm_stat`)
   - `B-openssh-loopback` (`sshd` + `ssh`/`scp`/`sftp` loopback gate)
   - `F-uniformtypeidentifiers` (`UniformTypeIdentifiers.framework`)
   - `F-audio-stack` (`CoreAudio` + `AudioToolbox` staged + clocked Null HAL)
   - `D-dmg-pkg-installer` (strict-Denim `dmg` & `pkgutil` extractors)
3. **Wave 3 (Corpus & Media Closure):**
   - `B-fs-recovery` (`fsck_hfs` dirty-image repair gate)
   - `F-corevideo-accelerate` (`CoreVideo` IOSurface pixel buffers + `Accelerate` C/NEON subset)
   - `B-corpus-cli-100` (100 unmodified macOS arm64 CLI binaries gate)
4. **Wave 4 (Unlocked after `HB-L5-unmodified-cocoa-gate` & `HB-L6-terminal-app`):**
   - `W-appkit-widgets` (`NSCursor`, `NSScrollView`/`NSTableView`, `NSOpenPanel`/`NSTextView`)
   - `W-eden-dock` & `W-eden-filer`
   - `W-real-app-corpus` (`CORPUS-TUI-10` + `CORPUS-APP-10`)

### `../fleet/phase-status.py` Re-Calibration Targets
Replace `count_done("C"|"B"|"F")` completion inflation in `../fleet/phase-status.py` with binary workload gates:
- **Layer 1 (Kernel & Boot):** R1–R9 ladder + `HB-L1-smp4-stress` + `HB-L1-virtioblk-root` + `B-fs-recovery` + `HB-L1-amd64-milestone`.
- **Layer 2 (Userland & Runtime):** `HB-L2-core-daemons-umbrella` + `HB-L2-swift6-dyld` + `D-cctools-finish` + `HB-L2-guest-sdk-selfhost` + `CORPUS-CLI-100-PASS`.
- **Layer 3 (Network & Security):** `BREW-GATE` + `F-sysconfig-framework` + `B-openssh-loopback` + `HB-L3-network-framework` + `HB-L3-urlsession-tls-sectrust`.
- **Layer 4 (Core Frameworks):** `F-system-fonts` + `F-colorsync` + `F-uniformtypeidentifiers` + `F-audio-stack` + `F-corevideo-accelerate` + `HB-L4-privateframeworks-wiring` + `HB-L4-ipc-defaults-distnoted-fsevents`.
- **Layer 5 (Display & Cocoa):** `HB-phase4-iohid` + `HB-phase4-iosurface` + `HB-phase4-skylight` + `W-metal-shim` + `HB-L5-unmodified-cocoa-gate` + `HB-L5-storyboard-autolayout-calayer` + `W-appkit-widgets`.
- **Layer 6 (Desktop & App Ecosystem):** `D-dmg-pkg-installer` + `HB-L6-terminal-app` + `HB-L6-desktop-session` + `W-eden-dock` + `W-eden-filer` + `CORPUS-APP-10-PASS`.

---

## Appendix — Matching `../fleet/coord.txt` Priority & Anti-Churn Block (Draft)

Set `../fleet/max` to `8` (1 COORD + 2 BULKTEST + up to 5 workers; or `9` if keeping `BULKTEST3` active for cold `HB-*` gates, still capping writing worker lanes at `<= 5`), and replace the `KEEP THE FLEET FULL` and `COMMIT GATE` paragraphs in `../fleet/coord.txt` with:

> CAP CONCURRENCY & OBEY `Docs/fleet/ROADMAP.md` (supersedes `KEEP THE FLEET FULL`, user 2026-12-17):
> - `Docs/fleet/ROADMAP.md` is now the authoritative work queue alongside `Docs/CANON.md` invariants. Read `Docs/fleet/ROADMAP.md` and `Docs/fleet/HARD-BLOCKERS.md` every run.
> - Cap concurrent writing worker lanes at `<= 5` (`running + queued <= $(cat ../fleet/max) - 1`). NEVER invent filler work to fill empty slots: if fewer than 5 unblocked free-model tracks remain in the active wave of `Docs/fleet/ROADMAP.md`, leave excess slots IDLE.
> - PERMANENTLY BANNED LANE TYPES: NEVER create, resume, or queue successors for ANY synthetic breadth/survey pass — including `C<n>` (`libsystem_*`/`libresolv`/`libxpc`), `"Foundation breadth N"`, `"ImageIO breadth N"`, open-ended `"CoreText shaping N"`, `"networking CLI N"` (`nc`/`ping`/`arp`/`netstat` flag-golden loops), `Security` breadth (`B113+`), `brew --build-from-source`, ravynOS legacy `WindowServer`/`rpc.h`/`RavynDesktop`, `.sh`-to-Denim ports, or `return 0` stub generators. Let already-running legacy breadth lanes finish their current turn without killing mid-step, commit ONLY if they contain a real behavioral bug fix in product code, and spawn ZERO breadth successors.
> - BOUNDED ROADMAP TRACKS ONLY: Only queue free-model tracks explicitly listed in `Docs/fleet/ROADMAP.md` Waves 1–4, strictly respecting prerequisites (do NOT queue `Frameworks/AppKit` or `Libraries/dyld` lanes while shared-tree uncommitted edits exist or before `HB-L5-unmodified-cocoa-gate` / `HB-L2-swift6-dyld` land), single-directory ownership, and each track's **Max budget** and **Stop condition**. Record completed track IDs and commit counts in `Docs/fleet/STATE.md`; once a track hits its stop condition or max commit budget, close it permanently. If a lane fails 2 real `BULKTEST` rounds on a kernel/ABI/multi-component blocker, park it and add a concise 3-bullet entry to `Docs/fleet/HARD-BLOCKERS.md` instead of looping.
>
> COMMIT GATE (anti-churn enforced):
> - Commit atomically to `main` ONLY when: (1) the lane's guest/real-binary gate PASSES in `../fleet/test-results/<L>.md` and R1–R9 regression floor is green, (2) the diff contains a real behavioral implementation or bug fix in product directories (`BSD/`, `Frameworks/`, `PrivateFrameworks/`, `CoreServices/`, `tools/{clt,image,symaudit}`) — NEVER commit probe-only / zero-product-code-change diffs, and (3) `tools/tests/` additions are `<= 600` LoC (excluding compact binary/corpus manifests) and zero per-lane `Docs/compat/<LANE>.md` files were created. Stage only lane-owned paths + 1-line `CHANGELOG.md` entry, commit `"<lane>: <track/gate> PASS"` (no `Co-Authored-By` or AI signatures), and push if origin is reachable. Never commit `Docs/fleet/STATE.md`.
