# Track: Stabilize the OS

Branch `track/stability`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Removes the boot failure, returns the nightly test suite to green and makes a clean build work.

## Current defects
- One of three boots of `desktop-fleet-20261224` stopped with `cannot mount root, errno = 19` (`P1-LIVE-41`).
- The nightly arm64 suite is red: 90 gates failed in the initial 2026-12-24 run (74 failing across 221 completed `*_arm64.log` files inspected on 2026-12-24; 42 manifest `tier1` gates not yet in that log snapshot).
- A fresh clone cannot build SwiftUI or the full desktop, because some Swift overlay sources and objects are not in the repository (`P1-LIVE-71`).

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `P1-LIVE-41` | The root file system sometimes fails to mount | Find the cause, fix it and run at least 20 consecutive cold boots with the desktop device set | WAITING (current work on `main`) |
| 2 | `STAB-1` | Nightly arm64 gates fail (74 failing in 2026-12-24 log snapshot) | Group the failures by cause, separate system faults from test faults and list the result in the log | REVIEW PASSED |
| 3a | `STAB-2a` | `Kernel/xnu`: `kern.maxfiles`/`maxfilesperproc` and `RLIMIT_NOFILE` capped at `10240` (`APP-FIREFOX-5-rlimit-nofile`) | Raise kernel `maxfiles`/`maxfilesperproc` and `setrlimit(RLIMIT_NOFILE)` limits to match macOS (`>=122880`/`>=61440`, `32768` soft limit) | READY FOR REVIEW |
| 3b | `STAB-2b` | `CoreServices/fseventsd` & `FSEvents`: missing delete/subdir/symlink/exclusion/CFType events and bad flush lifecycle (`APP-VSCODIUM-FSEVENTS-1`, `APP-VSCODIUM-ITERM2-FSEVENTS-2`) | Fix `fseventsd` event delivery, exclusion filtering, CFType/runloop dispatch, and pre-start/post-stop flush no-op behavior | READY FOR REVIEW |
| 3c | `STAB-2c` | `Libraries/SwiftOverlays/AppKit`: `NSEvent.SpecialKey` PUA `0xF700..0xF8FF` parity failures and Swift AppKit guest timeout (`APP-COTEDITOR-SWIFT-APPKIT-3`, `APP-COTEDITOR-SWIFT-APPKIT-1`) | Fix `NSEvent.SpecialKey` PUA range acceptance in `libswiftAppKit` and resolve the 180s hang in `APP-COTEDITOR-SWIFT-APPKIT-1` | READY FOR REVIEW |
| 3d | `STAB-2d` | `Frameworks/Foundation`: `NSURL initWithString:relativeToURL:` nil handling SIGABRT / guest timeout (`APP-TRANSMISSION-11`) | Fix `-[NSURL initWithString:relativeToURL:]` nil-string handling and guest hang in `APP-TRANSMISSION-11` | READY FOR REVIEW |
| 3e | `STAB-2e` | `CoreServices/ReportCrash`: uninitialized `pcs[i]` (`ReportCrash.c:989`) and missing `MachServices` key in `com.apple.ReportCrash.plist` (`APP-SUBLIME-VSCODIUM-REPORTCRASH-1`) | Initialize `pcs` in `ReportCrash.c:989` to satisfy `verify-code.sh` (`cppcheck`) and stage `MachServices` in `com.apple.ReportCrash.plist` | READY FOR REVIEW |
| 3f | `STAB-2f` | `Frameworks/Metal` / ANGLE EGL: `SIGABRT` (`rc=134`) after `egl_dlopen` (`APP-FIREFOX-1-angle-metal`) | Populate track `../build/app-corpus`, reproduce `rc=134` after `egl_dlopen`, and fix ANGLE/Metal EGL init | READY FOR REVIEW |
| 3g | `STAB-2g` | `Kernel/xnu` PTY / `iTermServer`: `two_tab_independent_io` failure (`APP-ITERM2-1-server`) | Populate track `../build/app-corpus`, reproduce `two_tab_independent_io` failure, and fix multi-tab PTY isolation | OPEN |
| 3h | `STAB-2h` | `CoreServices/SkyLightServer` & `loginwindow`: intermittent boot-time `SIGSEGV` (`FND-IOKIT-1`, `P1-LIVE-3a-pulse`) | Stress-reproduce boot-time `SkyLightServer`/`loginwindow` `SIGSEGV`, capture `.ips`/LLDB backtrace, and fix the race | BLOCKED (slot #4, round 1/3: 0/33 arm64 HVF boots reproduced SIGSEGV; stress harness + `SKYLIGHT-boot-crash` gate ready) |
| 3i | `STAB-2i` | `Applications/Pulse` resize occlusion (`P2-LIVE-59-62-63-dock-pulse`); Atlas zoom & `GUI-INTERACT` (`P2-LIVE-31-44-atlas`, `GUI-INTERACT`, cross-track with desktop) | Fix `PULSE_RESIZE_NO_OCCLUSION_OK=0` in Pulse; coordinate `P2-LIVE-31-44-atlas` and `GUI-INTERACT` with the desktop track | READY FOR REVIEW (Pulse part: slot #11 proved `CHECK PULSE_RESIZE_NO_OCCLUSION_OK: 1` on arm64 HVF; Atlas & `GUI-INTERACT` stay cross-track OPEN) |
| 3j | `STAB-2j` | Test/harness: 17 host-macOS differential oracles fail or hang (`Terminated: 15`) when nightly runs without an Aqua session | Fix `diff-oracle.sh` / nightly runner to execute under an Aqua session or use cached host oracle references without weakening checks | OPEN |
| 3k | `STAB-2k` | Test/harness: `--arch arm64` gates unconditionally link `amd64` targets (`HB-P2-LIVE-63-focus-notify-gate.sh:102`, `HB-P2-LIVE-59-62-63-dock-pulse-gate.sh`) | Respect `--arch` in gate build loops so `--arch arm64` does not fail on `amd64` SDK mismatches | READY FOR REVIEW (folded into `BUILD-AUDIT-504`) |
| 3l | `STAB-2l` | Test/harness: nightly runs share mutable `../build/sysroot-arm64`, causing 38 transient `verify-bin` / `ATS.framework` ENOENT failures during concurrent builds | Snapshot `sysroot-arm64` via `slot-sysroot.sh` before nightly runs and clean `/tmp` between gates to prevent HFS+ `ENOSPC` | OPEN |
| 4 | `P1-LIVE-71` | A fresh clone does not build the desktop | Add the missing sources, generate the missing objects and remove the circular dependency | WAITING (current work on `main`) |
| 5 | `STAB-3` | No long-run test of the complete desktop | Add a one-hour run that checks crashes, memory growth and zombie processes | OPEN |
| 6 | `BUILD-AUDIT-515` | Build-system & clean-clone portability audit (1-in-10) | Audit last 25 commits + build wiring for hardcoded paths / literal sysroots, fix highest-value findings, and add reusable portability gate | READY FOR REVIEW |
| 7 | `BUILD-AUDIT-540` | Build-system & clean-clone portability audit (1-in-10) | Audit last 25 commits (`dc6a390ae`, `51c58e3e7`, `8a5bc62cd`, `024bb82e0`) + build wiring, parameterize `ReportCrash`/`fseventsd`/`usernoted`/`libfuse` Makefiles, and expand portability gate | READY FOR REVIEW |
| 8 | `BUILD-AUDIT-521` | Build-system & clean-clone portability sweep (round 2/3) | Parameterize remaining 5 Makefiles (`eden-modeld`, `Installer`, `DiskImageMounter`, `SystemSettings`, `eden-ai-ctl`) for `ARCH_TAG`/`EDEN_BUILD_DIR`/`EDEN_SYSROOT`, keep outputs out-of-tree, and register them in the portability gate | READY FOR REVIEW except `SystemSettings` Makefile: full gui gate blocked by open `P1-LIVE-72` checks (see below) |
| 9 | `BUILD-AUDIT-555` | Build-system & clean-clone portability audit (1-in-10, rounds 1–2/3) | Parameterize `VulkanMetal`, `FoundationModels`, `libedentelemetry`, `ktrace` (round 1) and `libapfs`, `ServiceManagement`, `UserNotifications`, `CoreSymbolication` (round 2) Makefiles for `ARCH_TAG`/`EDEN_BUILD_DIR`/`EDEN_SYSROOT`/`EDEN_SDKROOT` + clean-clone `amd64` SDK fallback, verify dual-arch builds + `verify-bin.sh`, and register in `HB-BUILD-AUDIT-515-portability-gate.sh` | READY FOR REVIEW |

## Out of scope
- Desktop defects listed in "Refine the desktop"
- New features

## Acceptance criteria
- 20 consecutive cold boots without a failure.
- Three consecutive green nightly runs, without weakened or removed gates.
- A fresh clone builds `--target desktop` and the image starts.

## Dependencies
The clean build uses the published prebuilt packages.

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.

### `STAB-1` — Triage of 2026-12-24 nightly `arm64` regression failures (`REVIEW PASSED`)
- **Date / Commit:** 2026-12-24, branch `track/stability`, `HEAD=56d1d1acd` (triage only; no production code edits).
- **Scope scanned:** `/Users/ariya/eden-os/build/regress-logs/*_arm64.log` (221 `arm64` logs present; 147 passing, **74 failing**, 0 uncategorized; 21 `*_host.log` all passing; 42 manifest `tier1` gates not yet present in that log snapshot).
- **Summary counts:** **14 System faults** (9 distinct root causes: `STAB-2a`..`STAB-2i`), **18 Test/harness faults** (2 distinct root causes: `STAB-2j`..`STAB-2k`), **42 Already passing / transient on `track/stability`** (38 concurrent sysroot-rebuild race covered by `STAB-2l` + 4 already-fixed/transient `/tmp` ENOSPC).

| Group | Class | Count | Subsystem / Root cause | Representative `track/stability` `arm64` repro | Gate IDs |
|---|---|---:|---|---|---|
| `STAB-2a` | System fault | 1 | `Kernel/xnu`: `kern.maxfiles`/`maxfilesperproc` below macOS floor; `setrlimit(RLIMIT_NOFILE, 16384/32768)` returns `-1` (capped at `10240`) | FAIL (`rc=1`, 16/22 matched, 6 mismatches) | `APP-FIREFOX-5-rlimit-nofile` |
| `STAB-2b` | System fault | 2 | `CoreServices/fseventsd` & `FSEvents`: missing delete/subdir/symlink/exclusion/CFType+runloop events (`FAILS=9`) and flush-before-start/after-stop no-op (`FAILS=4`) | FAIL (`rc=1`, `FAILS=9`) | `APP-VSCODIUM-FSEVENTS-1`, `APP-VSCODIUM-ITERM2-FSEVENTS-2` |
| `STAB-2c` | System fault | 2 | `Libraries/SwiftOverlays/AppKit`: `NSEvent.SpecialKey` PUA `0xF700..0xF8FF` checks fail (`FAILS=3`) and 180s guest timeout | FAIL (`rc=1`, `FAILS=3`) | `APP-COTEDITOR-SWIFT-APPKIT-1`, `APP-COTEDITOR-SWIFT-APPKIT-3` |
| `STAB-2d` | System fault | 1 | `Frameworks/Foundation`: `-[NSURL initWithString:relativeToURL:] string == nil` `SIGABRT` (`rc=134`) in nightly; 150s guest timeout (`rc=124`) on `track/stability` | FAIL (`rc=124`, guest timeout) | `APP-TRANSMISSION-11` |
| `STAB-2e` | System fault | 1 | `CoreServices/ReportCrash`: `ReportCrash.c:989` uninitialized `pcs[i]` (`cppcheck` error) and missing `MachServices` key in `com.apple.ReportCrash.plist` | FAIL (`rc=1`, `verify-code.sh` error) | `APP-SUBLIME-VSCODIUM-REPORTCRASH-1` |
| `STAB-2f` | System fault | 1 | `Frameworks/Metal` / ANGLE EGL: `SIGABRT` (`rc=134`) after `CHECK egl_dlopen: PASS` | FAIL (`rc=1`, track `../build/app-corpus` unpopulated) | `APP-FIREFOX-1-angle-metal` |
| `STAB-2g` | System fault | 1 | `Kernel/xnu` PTY / `iTermServer`: `CHECK two_tab_independent_io: FAIL` (`rc=1`) | FAIL (`rc=1`, track `../build/app-corpus` unpopulated) | `APP-ITERM2-1-server` |
| `STAB-2h` | System fault | 2 | `CoreServices/SkyLightServer` & `loginwindow`: intermittent boot-time `SIGSEGV` killing `SkyLightServer`/`loginwindow`/`Pulse` | Intermittent PASS (`FND-IOKIT-1` PASS 71s, 31/31) | `FND-IOKIT-1`, `P1-LIVE-3a-pulse` |
| `STAB-2i` | System fault | 3 | `Applications/Pulse` (`PULSE_RESIZE_NO_OCCLUSION_OK=0`), `Atlas` zoom (`P2_LIVE_44_ZOOM_IN`/`UNZOOM_NO_DRAG`), `GUI-INTERACT` (`settle-slider@2x`, Settings titlebar@1x; cross-track with desktop) | FAIL (`P2-LIVE-59-62-63-dock-pulse` `rc=1` at `amd64` link step) | `P2-LIVE-59-62-63-dock-pulse`, `P2-LIVE-31-44-atlas`, `GUI-INTERACT` |
| `STAB-2j` | Test/harness fault | 17 | `tools/tests/diff-oracle.sh` / headless nightly session: 13 host macOS oracle failures + 4 hangs (`Terminated: 15`) when run outside an Aqua session | PASS in Aqua (`APP-FF-COREMIDI-1` 42/42, `APP-VLC-1` 33/33, `APP-SHARED-UTTYPE-1` 102/102) | `APP-FF-COREMIDI-1`, `APP-ITERM2-AVFOUNDATION-1`, `APP-ITERM2-AVKIT-DEVICECHECK-1`, `APP-ITERM2-COTEDITOR-SWIFTUI-ABI-1`, `APP-ITERM2-METALKIT-1`, `APP-MACVIM-7`, `APP-SHARED-OPENGL-1`, `APP-SHARED-UTTYPE-1`, `APP-VLC-1`, `APP-VLC-5-au-channel-layout`, `APP-VLC-ADDRESSBOOK-1`, `APP-VLC-SCRIPTINGBRIDGE-1`, `APP-VSCODIUM-COREBLUETOOTH`, `APP-VSCODIUM-MEDIAACCESSIBILITY-1`, `APP-VSCODIUM-USERNOTIF-1`, `FND-IOBLUETOOTH-1`, `P2-LIVE-65-hexfiend-render` |
| `STAB-2k` | Test/harness fault | 1 | `tools/tests/HB-P2-LIVE-63-focus-notify-gate.sh:102` (and `HB-P2-LIVE-59-62-63-dock-pulse-gate.sh`) unconditionally loops `for _a in arm64 amd64` during `--arch arm64` runs, failing `x86_64` link | FAIL (`rc=1`, `amd64` `SkyLight.framework` link error) | `P2-LIVE-63-focus-notify` |
| `STAB-2l` (Transient sysroot race) | Already passing / transient | 38 | Concurrent `main` sysroot rebuild during 03:54–04:15 window: 36 `verify-bin` ENOENT (all 36 files present now) + 1 `ATS.framework` link ENOENT + 1 `APP-MACVIM-1-coreservices` mid-run | PASS (`APP-FF-ACCELERATE-1` 65s 38/38; `P1-LIVE-50-transient-blanking` 103s `FAILS=0`) | `APP-FF-ACCELERATE-1`, `APP-FF-AUDIOTOOLBOX`, `APP-FF-AVFOUNDATION-1`, `APP-FF-CORESERVICES`, `APP-FF-MEDIAPLAYER-1`, `APP-FF-METAL`, `APP-FF-PRINTCORE-1`, `APP-HF-CORETEXT-1`, `APP-MACVIM-1-connection`, `APP-MACVIM-1-coreservices`, `APP-MACVIM-2`, `APP-MACVIM-QL-quicklook`, `APP-SUBLIME-1-opendirectory`, `APP-SUBLIME-2-quartzcore`, `APP-SUBLIME-3-opengl`, `APP-SUBLIME-4-carbon`, `APP-TRANSMISSION-QLUI`, `APP-VLC-AUDIOUNIT`, `APP-VLC-AVFOUNDATION`, `APP-VLC-COREGRAPHICS`, `APP-VLC-COREMEDIA`, `APP-VLC-CORESERVICES`, `APP-VLC-cfnetwork`, `FND-ACCESSIBILITY-1`, `FND-CARBON-1`, `FND-COREAUDIO-1`, `FND-COREIMAGE-1`, `FND-CORELOCATION-1`, `FND-CORESERVICES-AE-2`, `FND-CORESERVICES-LS-1`, `FND-COREVIDEO-1`, `FND-FOUNDATION-1`, `FND-HISERVICES-proc-ax`, `FND-LOCALAUTH-1`, `FND-QUARTZCORE-1`, `FND-VIDEOTOOLBOX-1`, `P0-LIVE-21-net-boot`, `P1-LIVE-50-transient-blanking` |
| Already fixed / `/tmp` ENOSPC | Already passing / transient | 4 | `P8-FND-5a/5b` (nightly `rc=139`), `APP-SUBLIME-TEXT-11-urlconn` (nightly `FAILS=3`), `P2-LIVE-27-scroll-wheel` (nightly HFS+ `ENOSPC`) all pass cleanly on `track/stability` | PASS (`P8-FND-5a` 117s 39/39; `APP-SUBLIME-TEXT-11-urlconn` 70s 20/20; `P2-LIVE-27-scroll-wheel` 142s 46/46) | `P8-FND-5a-task-opqueue-cache`, `P8-FND-5b-bundle-fm-url`, `APP-SUBLIME-TEXT-11-urlconn`, `P2-LIVE-27-scroll-wheel` |

- **Evidence logs (pre-fix baselines for `STAB-2*` and pass verifications on `track/stability` `HEAD=56d1d1acd`):**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/triage-summary.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-FIREFOX-5-rlimit-nofile_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-VSCODIUM-FSEVENTS-1_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-COTEDITOR-SWIFT-APPKIT-3_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-TRANSMISSION-11_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-SUBLIME-VSCODIUM-REPORTCRASH-1_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-FIREFOX-1-angle-metal_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-ITERM2-1-server_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/P2-LIVE-59-62-63-dock-pulse_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/P2-LIVE-63-focus-notify_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/FND-IOKIT-1_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-FF-ACCELERATE-1_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-FF-COREMIDI-1_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-VLC-1_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-SHARED-UTTYPE-1_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/P1-LIVE-50-transient-blanking_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/P2-LIVE-27-scroll-wheel_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/P8-FND-5a-task-opqueue-cache_arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/APP-SUBLIME-TEXT-11-urlconn_arm64.log`
- **Review result:** REVIEW PASSED (`478f6d155..e764d0173`, no findings).

### `STAB-2a` — `APP-FIREFOX-5-rlimit-nofile` (`READY FOR REVIEW`)
- **Date / Branch / Commit:** 2026-12-24, branch `track/stability`, code commit `d1539013c`.
- **Gate:** `APP-FIREFOX-5-rlimit-nofile` (`tools/tests/HB-APP-firefox-5-rlimit-nofile-gate.sh`, registered in `tools/tests/regress-manifest.txt:270`).
- **Root cause:** `../build/sysroot-arm64/sbin/launchd` was stale (Dec 23 15:04, predating commit `1197b5ae6` that added `sysctl_raise_int_min()` to `BSD/sbin/launchd/sysinit.c`), so PID 1 never raised `kern.maxfiles`/`kern.maxfilesperproc` above `12288`/`10240`. `HB-APP-firefox-5-rlimit-nofile-gate.sh` did not rebuild stale `/sbin/launchd` from `BSD/sbin/launchd/*`, and `BSD/sbin/launchd/Makefile` lacked `-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system` before `-lSystem` (breaking `amd64` links when `EdenOS.sdk` points to `ravynOS-arm64.sdk`).
- **Changed files:** `BSD/sbin/launchd/Makefile`, `tools/tests/HB-APP-firefox-5-rlimit-nofile-gate.sh`, `Docs/fleet/tracks/stability.md`.
- **Verification:** Dual-arch `/sbin/launchd` rebuilt and verified (`verify-bin.sh` PASS on `arm64` and `amd64`: 0 leaks, 0 AVX); `verify-code.sh` PASS (0 warnings); `check-format.sh` PASS; `macbuild-audit.py --host-portability` PASS (0 findings); `HB-APP-firefox-5-rlimit-nofile-gate.sh --arch arm64` PASS (`22/22` host-vs-Eden parity match, `FAILS=0`, `crashes=0`, `0` panics/`SIGSEGV`/corpses).
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2a-before-arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2a-after-arm64.log`
- **Review result:** Pending independent review.

### `STAB-2c` — `APP-COTEDITOR-SWIFT-APPKIT-3` & `APP-COTEDITOR-SWIFT-APPKIT-1` (`READY FOR REVIEW`)
- **Date / Branch:** 2026-12-24, branch `track/stability`, slice 1 commit `e5317a7f2`, slice 2 pending commit (uncommitted per slot rules).
- **Gates claimed:**
  - `APP-COTEDITOR-SWIFT-APPKIT-3` (`tools/tests/HB-APP-coteditor-swift-appkit-3-gate.sh`, `regress-manifest.txt:249`)
  - `APP-COTEDITOR-SWIFT-APPKIT-1` (`tools/tests/HB-APP-coteditor-swift-appkit-gate.sh`, `regress-manifest.txt:201`)
- **Root cause:** (1) Slice 1 (`APP-COTEDITOR-SWIFT-APPKIT-3`): stale staged `libswiftAppKit.dylib` predated `8d015892a` (`0xF700..0xF8FF` PUA accept range, verified exact 522/522 BMP parity against macOS host); fixed by rebuilding stale overlay in `-3-gate.sh` and staging `DeveloperToolsSupport.framework` in `build-swift-appkit-overlay.sh`. (2) Slice 2 (`APP-COTEDITOR-SWIFT-APPKIT-1` 180s guest timeout): `run_qemu_probe` only matched `"login:" in text[-500:]`, which missed the `login:` prompt whenever `usernoted`/`ReportCrash`/`LOGINWINDOW`/`W4SKY` boot logs burst >500 bytes in the same `os.read(8192)` chunk, hanging until the 180s timeout; additionally `-gate.sh` lacked `ensure_fresh_swift_appkit_overlay`, sent the guest command and `END_RC` echo as two racing writes, and waited the full 180s on `cannot mount root`/`panic(`. Fixed both gate scripts to match `login:` across the full serial buffer, nudge on stalled post-login prompt, send a single compound `--guest; echo ...END_RC=$?` command, fail fast on `cannot mount root`/`panic(`, and auto-rebuild stale `libswiftAppKit.dylib` in `-gate.sh`.
- **Changed files:** Slice 1: `tools/tests/HB-APP-coteditor-swift-appkit-3-gate.sh`, `tools/build-swift-appkit-overlay.sh`; Slice 2: `tools/tests/HB-APP-coteditor-swift-appkit-gate.sh`, `tools/tests/HB-APP-coteditor-swift-appkit-3-gate.sh`, `Docs/fleet/tracks/stability.md`.
- **Verification:** Dual-arch `tools/build-swift-appkit-overlay.sh --arch arm64` & `--arch x86_64` PASS (19/19 symbols); `verify-bin.sh` PASS on `arm64` and `amd64` (0 leaks, 0 AVX); `verify-code.sh --git-diff`, `sh -n`, and `macbuild-audit.py --path tools --host-portability` PASS (0 findings); macOS host BMP oracle verified (522/522 scalars: 512 PUA `0xF700..0xF8FF` + 10 non-PUA); `HB-APP-coteditor-swift-appkit-3-gate.sh --arch arm64` PASS (14/14, `FAILS=0`, `crashes=0`); `HB-APP-coteditor-swift-appkit-gate.sh --arch arm64` PASS (23/23, `FAILS=0`, `crashes=0`).
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2c-before.log` (macOS host reference + baseline gate runs)
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2c-before-timeout.log` (3-run non-reproduction on unfixed `HEAD` under idle host load: 3/3 passed; original intermittent `GUEST_TIMEOUT` recorded at `/Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/triage-summary.log:35`)
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2c-login-detect-old.log` (deterministic host probe: old `"login:" in text[-500:]` returns `False` on 1040B post-`login:` daemon burst)
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2c-login-detect-new.log` (deterministic host probe: new full-buffer regex detects `login:` immediately)
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2c-after.log` (both gates `FAILS=0` on fixed code)
- **Review result:** `READY FOR REVIEW`.

### `STAB-2b` — `APP-VSCODIUM-FSEVENTS-1` & `APP-VSCODIUM-ITERM2-FSEVENTS-2` (`READY FOR REVIEW`)
- **Date / Branch / Commit:** 2026-12-24, branch `track/stability`, commit `c5e7ce1c8`.
- **Gates:** `APP-VSCODIUM-FSEVENTS-1` (`tools/tests/HB-APP-vscodium-fsevents-1-gate.sh`, `regress-manifest.txt:262`), `APP-VSCODIUM-ITERM2-FSEVENTS-2` (`tools/tests/HB-APP-vscodium-iterm2-fsevents-2-gate.sh`, `regress-manifest.txt:271`).
- **Root cause:** `../build/sysroot-{arm64,amd64}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/FSEvents.framework/Versions/A/FSEvents` was stale (pre-`2b191629b`/`90a65b4e5`, lacking `_CFRunLoopSourceCreate`, macOS `FSEventStreamCopyDescription`, and `FSEventStreamFlushAsync` return ID), causing `CFRunLoopRun()` to exit immediately (`FAILS=9`) and flush/description checks to fail (`FAILS=4`). Neither gate rebuilt stale `fseventsd`/`FSEvents.framework`, and `HB-APP-vscodium-iterm2-fsevents-2-gate.sh` lacked the Seatbelt-sandboxed host-oracle fallback already present in `HB-APP-vscodium-fsevents-1-gate.sh`.
- **Changed files:** `tools/tests/HB-APP-vscodium-fsevents-1-gate.sh`, `tools/tests/HB-APP-vscodium-iterm2-fsevents-2-gate.sh`, `Docs/fleet/tracks/stability.md`.
- **Verification:** Rebuilt `fseventsd` and `FSEvents.framework` for both `arm64` and `amd64` (`verify-bin.sh` PASS: 0 leaks, 0 AVX); `verify-code.sh` PASS (0 warnings); `check-format.sh --staged` PASS; `macbuild-audit.py` clean; `HB-APP-vscodium-fsevents-1-gate.sh --arch arm64` PASS (`15/15` matched, `FAILS=0`, `crashes=0`); `HB-APP-vscodium-iterm2-fsevents-2-gate.sh --arch arm64` PASS (`12/12` matched, `FAILS=0`, `crashes=0`).
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2b/APP-VSCODIUM-FSEVENTS-1_before-arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2b/APP-VSCODIUM-ITERM2-FSEVENTS-2_before-arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2b/APP-VSCODIUM-FSEVENTS-1_after-arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2b/APP-VSCODIUM-ITERM2-FSEVENTS-2_after-arm64.log`
- **Review result:** Pending independent review.

### `BUILD-AUDIT-504` — Build-system & clean-clone portability audit + `STAB-2k` (`READY FOR REVIEW`)
- **Date / Branch:** 2026-12-24, branch `track/stability`; slice 1 commit `d405e6e19`, slice 2 commit `44a185e86`, slice 3 commit `9b5919bf1`.
- **Scope audited:** Recent `STAB-2a`/`2b`/`2c` & `P1-LIVE-71` commits, `tools/build*.sh`, `tools/mkimage.sh`, `tools/cold-build-gate.sh`, top-level `Makefile` & `CMakeLists.txt`, `cmake/targets/60-desktop-stack.cmake`, `Libraries/SwiftOverlays/`, full `python3 tools/macbuild-audit.py` scan, and `STAB-2k` (`BUILD-AUDIT-490` not present on branch; `STAB-2k` was still `OPEN` and folded into this audit).
- **Bugs found & fixed:**
  1. **Clean-clone / isolated-sysroot `DeveloperToolsSupport.framework` wiring:** `tools/build-developertoolssupport.sh:109` ignored `EDEN_SYSROOT` (always staging into `$BUILD/sysroot-$_arch`) and invoked bare `clang`; `tools/build-swift-appkit-overlay.sh:208` did not forward `EDEN_SYSROOT`/`EDEN_BUILDLOCK`/`SDK`/`SWIFTC_BIN` and omitted `mkdir -p` in `acquire_lock`; `tools/build-swift-overlays.sh:580` silently built a degraded `libswiftAppKit.dylib` without `EdenAppKitCotEditor2P8.swift` when `DeveloperToolsSupport.framework` was absent; both overlay scripts rejected `--arch x86_64`.
  2. **`STAB-2k` arch-parameterization:** `tools/tests/HB-P2-LIVE-63-focus-notify-gate.sh:102,178` and `tools/tests/HB-P2-LIVE-59-62-63-dock-pulse-gate.sh:86,167,175` unconditionally looped `for _a in arm64 amd64` (and `make -C Applications/Pulse stage`) during `--arch arm64` runs, and placed `-L"$_sdk/usr/lib/system"` ahead of `-L"$_sys/usr/lib/system"`.
- **Files changed:** `tools/build-developertoolssupport.sh`, `tools/build-swift-appkit-overlay.sh`, `tools/build-swift-overlays.sh`, `tools/tests/HB-P2-LIVE-63-focus-notify-gate.sh`, `tools/tests/HB-P2-LIVE-59-62-63-dock-pulse-gate.sh`, `Docs/fleet/tracks/stability.md`.
- **Verification:** `sh -n` and `macbuild-audit.py --host-portability` PASS (0 findings) on all 5 scripts; isolated `EDEN_SYSROOT` without `DeveloperToolsSupport.framework` failed (`rc=1`) before and passes (`rc=0`, stages both `DeveloperToolsSupport.framework` and `libswiftAppKit.dylib`) after; `HB-P2-LIVE-63-focus-notify-gate.sh --arch arm64 --host-only` failed (`rc=1`, `amd64` link error) before and passes (`rc=0`) after; `HB-P2-LIVE-59-62-63-dock-pulse-gate.sh --arch arm64 --host-only` passes (`rc=0`); dual-arch `build-developertoolssupport.sh --arch both`, `build-swift-appkit-overlay.sh --arch both` & `--arch x86_64`, and `verify-bin.sh` PASS on `arm64` and `amd64` (0 leaks, 0 AVX).
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-504-before.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-504-after.log`
- **Remaining gaps (outside slices 1–3):**
  - `Developer/Default.xctoolchain/bmake/os.sh:37,186` & 50 `low` `shell-portability` findings in upstream `BSD/`/`GNU/`/`Kernel/`/`Libraries/` (upstream vendor scripts).
  - Pre-existing prebuilt `../build/sysroot-amd64/usr/lib/libpdfium.dylib` AVX finding (untouched prebuilt archive; out of scope for slices 2–3).
- **Slice 2 (2026-12-24, continuation of `d405e6e19`, commit `44a185e86`, `READY FOR REVIEW`):**
  - **Bug fixed:** `tools/build-attributegraph.sh:117,126`, `tools/build-eden-swift-sdk.sh:151,157`, and `tools/build-pdfium-upstream.sh:142,150` hardcoded `$BUILD/sysroot-arm64` / `$BUILD/sysroot-amd64` inside arch branches and ignored `EDEN_SYSROOT`. All three now honor `EDEN_SYSROOT` for single-arch invocations and fall back to `$BUILD/sysroot-$arch` (or `$BUILD_ROOT/sysroot-$arch`); `build-attributegraph.sh` also adds `mkdir -p "$(dirname "$LOCK")"` in `acquire_lock`, and `build-pdfium-upstream.sh` honors `EDEN_BUILD_DIR` and mirrors prebuilt-restored libs/headers into `$EDEN_SYSROOT` when it differs from `$BUILD_ROOT/sysroot-$ARCHES`.
  - **Files changed (slice 2):** `tools/build-attributegraph.sh`, `tools/build-eden-swift-sdk.sh`, `tools/build-pdfium-upstream.sh`, `Docs/fleet/tracks/stability.md`.
  - **Verification (slice 2):** `sh -n` (plus `bash -n` on `build-pdfium-upstream.sh`) and `macbuild-audit.py --host-portability` PASS (0 findings) on all 3 scripts; literal `sysroot-arm64`/`sysroot-amd64` hits dropped from 6 to 0; isolated `EDEN_BUILD_DIR` + explicit `EDEN_SYSROOT` run of `tools/build-eden-swift-sdk.sh --arch arm64` failed (`rc=1`, looked in literal `$BUILD/sysroot-arm64`) before and passes (`rc=0`, isolated SDK staged + smoke compile PASS) after; dual-arch `tools/build-eden-swift-sdk.sh --arch both` PASS (`arm64` + `amd64`, 0 host leaks, 0 AVX); `verify-bin.sh` PASS on `arm64` and `amd64` for `AttributeGraph`, `Combine`, `SwiftUICore`, `SwiftUI`, and `libswiftObservation` (0 leaks, 0 AVX). (`../build/swift-src/swift/include` is absent on `track/stability`, so `build-attributegraph.sh` and `build-pdfium-upstream.sh` were verified via wiring check + staged `verify-bin.sh`, no from-source build; note pre-existing prebuilt `../build/sysroot-amd64/usr/lib/libpdfium.dylib` triggers `verify-bin.sh` AVX check — untouched prebuilt archive, logged as remaining gap).
  - **Evidence logs (slice 2):**
    - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-504-s2-before.log`
    - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-504-s2-after.log`
- **Slice 3 (2026-12-24, commit `9b5919bf1`, `REVIEW PASSED`):**
  - **Bugs fixed:** (1) Replaced `stat -f %m` / `stat -c %Y` in `tools/fleet/clean.sh:63` (`file_mtime`) with portable `python3` `os.path.getmtime` (eliminating `high gnu-only-flag` + `medium bsd-only-flag` audit findings with identical epoch output and `0` fallback); (2) Parameterized unguarded `/opt/homebrew/bin/qemu-system-*`, `/opt/homebrew/share/qemu/edk2-*.fd`, `PATH` setup, and literal `sysroot-arm64`/`sysroot-amd64` paths in `tools/tests/HB-P8-DEV-1-clt-sdk-gate.sh`, `tools/tests/HB-P8-RT-2-objc-swift6-gate.sh`, and `tools/tests/HB-P8-NET-2-configd-bonjour-gate.sh` via `EDEN_QEMU_BIN`/`EDEN_EDK2_FD`/`LADDER_FW`/`OVMF_CODE`/`EDEN_SYSROOT` and `PATH` + prefix-relative share lookup.
  - **Files changed (slice 3):** `tools/fleet/clean.sh`, `tools/tests/HB-P8-DEV-1-clt-sdk-gate.sh`, `tools/tests/HB-P8-RT-2-objc-swift6-gate.sh`, `tools/tests/HB-P8-NET-2-configd-bonjour-gate.sh` (committed in `9b5919bf1`), `Docs/fleet/tracks/stability.md`.
  - **Verification (slice 3, no VM booted):** `bash -n` / `sh -n` PASS on all 4 files; `macbuild-audit.py --path tools/fleet` dropped from 2 findings (`rc=1`) to 0 findings (`rc=0`); `macbuild-audit.py --path tools/tests` (3 P8 gates) and `--host-portability` PASS (0 findings); literal `sysroot-arm64|sysroot-amd64|/opt/homebrew/bin/qemu|/opt/homebrew/share/qemu` hits dropped from 22 to 0; `DRY=1 bash tools/fleet/clean.sh --quick` identical (`rc=0`) and `file_mtime` parity verified; all 3 P8 gates `--help` unchanged and `resolve_qemu_and_edk2` verified for both `arm64`/`amd64` default PATH resolution and `EDEN_QEMU_BIN`/`EDEN_EDK2_FD` overrides (none of the 3 P8 gates implement a `--build-only`/`--host-only` CLI flag).
  - **Evidence logs (slice 3):**
    - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-504-s3-before.log`
    - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-504-s3-after.log`
- **Review result (slice 3):** `REVIEW PASSED` (independent review of `9b5919bf1..9862fb2e2` on `track/stability`, 2026-12-24; no findings — portable `file_mtime`, parameterized `EDEN_QEMU_BIN`/`EDEN_EDK2_FD`/sysroot wiring in the three P8 gates, and the docs commit all check out). Slices 1 and 2 remain `READY FOR REVIEW`.

### `BUILD-AUDIT-515` — Build-system & clean-clone portability audit (`READY FOR REVIEW`)
- **Date / Branch:** 2026-12-24, branch `track/stability` (uncommitted per slot rules).
- **Scope audited:** Last 25 commits (`git log -n 25 --stat`, verifying wiring of `build-swift-overlays.sh`, `build-swift-foundation-overlay.sh`, `build-swift-appkit-overlay.sh`, `build-developertoolssupport.sh`, and recent `STAB-2a`/`2b`/`2c` & `P1-LIVE-71` gates), full `python3 tools/macbuild-audit.py` + `--host-portability`, and repo-wide scans for hardcoded `/Users/`|`/home/`|`/opt/homebrew`|`/usr/local/opt` and literal `sysroot-arm64`|`sysroot-amd64`.
- **Findings fixed (12 findings across 6 files):**
  1. `BSD/share/terminfo/Makefile:5-6`: unguarded `/opt/homebrew/opt/ncurses/bin/{tic,infocmp}` replaced with portable `brew --prefix ncurses` / `PATH` / `/usr/bin` lookup.
  2. `Frameworks/AudioToolbox/CMakeLists.txt:23,27`: literal `${CMAKE_SOURCE_DIR}/../build/sysroot-{amd64,arm64}` replaced with `EDEN_BUILD_DIR` + `EDEN_SYSROOT` parameterization.
  3. `Services/securityd/Makefile:8,13,18,25`: non-overridable `:=` literal `sysroot-{arm64,amd64}` and `BUILD_ROOT` replaced with `EDEN_BUILD_DIR` + `EDEN_SYSROOT` overrides.
  4. `tools/tests/lib/gate-common.sh:20,85,125,132`: unguarded `export PATH="/opt/homebrew/bin:..."` replaced with directory-guarded `PATH` loop; `GATE_BUILD`/`GATE_COORD`/`GATE_LOCK` honor `EDEN_BUILD_DIR`/`EDEN_COORD_DIR`/`EDEN_BUILDLOCK`; `GATE_REQUIRE_TC=0` allows clean-clone host-only gates without pre-built toolchain; `EDEN_SYSROOT` parameterized via `sysroot-${EDEN_ARCH}` + `GATE_SYSROOT_*`.
  5. `tools/tests/HB-APP-coteditor-swift-appkit-gate.sh:265` & `tools/tests/HB-APP-coteditor-swift-appkit-3-gate.sh:265`: `_audit_json` used `$GATE_ROOT/../build` bypassing `$GATE_BUILD`; both gates now use `$GATE_BUILD` and honor `EDEN_QEMU_BIN` / `EDEN_EDK2_FD` / `LADDER_FW`.
- **New reusable gate:** `tools/tests/HB-BUILD-AUDIT-515-portability-gate.sh` (registered as `tier0 | BUILD-AUDIT-515-portability | host` in `tools/tests/regress-manifest.txt`), fails on pre-fix tree (`FINDINGS=12`, `rc=1`) and passes post-fix (`FINDINGS=0`, `rc=0`), including with a nonexistent `EDEN_BUILD_DIR`.
- **Verification:** `sh -n` PASS on all 4 shell scripts; `bmake -C BSD/share/terminfo` isolated install PASS; `make -C Services/securityd ARCH=arm64` & `ARCH=amd64` PASS; `verify-bin.sh` PASS on `arm64` + `amd64` (0 leaks, 0 AVX) for `securityd` and `AudioToolbox`; `python3 tools/macbuild-audit.py --host-portability` PASS (0 findings); `HB-BUILD-AUDIT-515-portability-gate.sh --host-only` PASS (`0` findings).
- **Remaining gaps (outside this slice):** Hardcoded `/Users/ariya/eden-os/fleet` / `x86-boot-allowed` in ~20 older `HB-P7-*`/`HB-P8-*` gates, `/Users/ariya/eden-os/EdenOS/SystemLibrary/Fonts/TTF/` in `tools/tests/HB-P8-FONT-3-coretext-harfbuzz-probe.m`, `/Users/ariya/denim/...` in `tools/tests/HB-logd-build.sh`, `/Users/ariya/eden-os/build/denim-tools/host` in `tools/tests/HB-denim-tools-probe.sh`, unguarded `/opt/homebrew` in `tools/tests/F74/F74-build.sh` and `HB-P8-NLP-3-modeld-fm-gate.sh`, and `:=` literal `sysroot-{arm64,amd64}` in `CoreServices/eden-modeld/Makefile`, `BSD/usr.bin/eden-ai-ctl/Makefile`, `Frameworks/FoundationModels/Makefile`, `Libraries/libedentelemetry/Makefile`, `PrivateFrameworks/ktrace/Makefile`, `Libraries/libapfs/Makefile`, `Libraries/libfuse/Makefile`.
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-515-before.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-515-after.log`

### `STAB-2d` — `APP-TRANSMISSION-11` / `-[NSURL initWithString:relativeToURL:]` (`READY FOR REVIEW`)
- **Date / Slot / Branch:** 2026-12-24, slot #4, branch `track/stability` (uncommitted per slot rules).
- **Gates:** `STAB-2d-nsurl-nil` (`tools/tests/HB-STAB-2d-nsurl-nil-gate.sh`, registered in `tools/tests/regress-manifest.txt:324`), `APP-TRANSMISSION-11` (`tools/tests/HB-APP-transmission-11-urlrequest-gate.sh`).
- **Root cause:** (1) On macOS host Foundation, `+[NSURL URLWithString:]` and `+[NSURL URLWithString:relativeToURL:]` return `nil` on `string == nil` without throwing, while `-[NSURL initWithString:relativeToURL:]` raises `NSInvalidArgumentException`. EdenOS `NSURL.m` forwarded `URLWithString:nil` directly into `initWithString:relativeToURL:`, aborting (`SIGABRT`, `rc=134`) on nil input; `-[NSURL initWithCoder:]` also passed nil `NS.relative` into `initWithString:relativeToURL:` and ignored the initializer return value; and `-[NSURL initWithString:relativeToURL:]` leaked `self` before raising. (2) `HB-APP-transmission-11-urlrequest-gate.sh` matched `"login:" in text[-500:]`, missing `login:` on daemon boot bursts and timing out.
- **Changed files:** `Frameworks/Foundation/NSURL/NSURL.m`, `tools/tests/apitests/foundation/stab_2d_nsurl_nil_test.m`, `tools/tests/HB-STAB-2d-nsurl-nil-gate.sh`, `tools/tests/HB-APP-transmission-11-urlrequest-gate.sh`, `tools/tests/regress-manifest.txt`, `Docs/fleet/tracks/stability.md`.
- **Verification:** Dual-arch `Foundation` built (`arm64` + `x86_64`) and verified (`verify-bin.sh` PASS on `arm64` and `amd64`: 0 leaks, 0 AVX); `verify-code.sh` PASS (0 warnings); `check-format.sh --staged` PASS; `sh -n` and `macbuild-audit.py --host-portability` PASS (0 findings); host macOS `34/34` PASS -> pre-fix Eden `arm64` HVF FAIL (`rc=134`, `SIGABRT`) -> post-fix `HB-STAB-2d-nsurl-nil-gate.sh --arch arm64` PASS (`DIFF-ORACLE 34/34`, `FAILS=0`, `crashes=0`, `10.2s`) and `HB-APP-transmission-11-urlrequest-gate.sh --arch arm64` PASS (`DIFF-ORACLE 70/70`, `FAILS=0`, `crashes=0`, `10.2s`).
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2d-before-arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2d-after-arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2d-app-transmission-11-after-arm64.log`
- **Review result:** Pending independent review.

### `STAB-2e` — `APP-SUBLIME-VSCODIUM-REPORTCRASH-1` / `CoreServices/ReportCrash` (`READY FOR REVIEW`)
- **Date / Slot / Branch:** 2026-12-24, slot #4, commit `dc6a390ae` on `track/stability`.
- **Gates:** `STAB-2e-reportcrash` (`tools/tests/HB-STAB-2e-reportcrash-gate.sh`, registered in `tools/tests/regress-manifest.txt:325`).
- **Root cause:** (1) `CoreServices/ReportCrash/ReportCrash.c:911` left `uint64_t pcs[MAX_FRAMES]` uninitialized, failing `verify-code.sh` (`cppcheck` `[error:legacyUninitvar]` at `:989`). (2) `CoreServices/ReportCrash/com.apple.ReportCrash.plist` already advertised `<key>MachServices</key><dict><key>com.apple.ReportCrash</key><true/></dict>` matching macOS `/System/Library/LaunchAgents/com.apple.ReportCrash.plist` (Sequoia splits `LaunchAgents/com.apple.ReportCrash.plist` and `LaunchDaemons/com.apple.ReportCrash.Root.plist`; EdenOS intentionally unifies them as a single LaunchDaemon with boolean `<true/>` per `launchd.plist.5`). (3) `CoreServices/ReportCrash/Makefile` placed `-L$(SDK_DIR)/usr/lib` ahead of `-L$(SYSROOT_DIR)/usr/lib`, breaking `cmake --build --preset x86_64 --target eden-reportcrash` when `EdenOS.sdk` points to `ravynOS-arm64.sdk`.
- **Changed files:** `CoreServices/ReportCrash/ReportCrash.c`, `CoreServices/ReportCrash/Makefile`, `tools/tests/HB-STAB-2e-reportcrash-gate.sh`, `tools/tests/regress-manifest.txt`, `Docs/fleet/tracks/stability.md`.
- **Verification:** Dual-arch `cmake --build --preset arm64 --target eden-reportcrash` & `--preset x86_64 --target eden-reportcrash` PASS; `verify-bin.sh` PASS on `arm64` and `amd64` (0 leaks, 0 AVX); `verify-code.sh` PASS (0 warnings); `check-format.sh` PASS; `sh -n` and `macbuild-audit.py --host-portability` PASS (0 findings); pre-fix `before-unmodified.log` FAIL (`legacyUninitvar` at `:989` + `diff-oracle` mismatch `5/6`); post-fix `HB-STAB-2e-reportcrash-gate.sh --arch arm64` PASS (`DIFF-ORACLE 6/6`, `FAILS=0`, arm64 HVF `ReportCrash` `2405->2505` handoff + `ips=1`, `0` panics/`SIGSEGV`).
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2e/before-unmodified.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2e/host-oracle.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2e/after-arm64.log`
- **Review result:** Pending independent review.

### `BUILD-AUDIT-540` — Build-system & clean-clone portability audit (`READY FOR REVIEW`)
- **Date / Slot / Branch:** 2026-12-24, slot #4, branch `track/stability` (uncommitted per slot rules).
- **Scope audited:** Last 25 commits on `track/stability` (`478f6d155..5e0d553c6`, including `dc6a390ae` ReportCrash, `51c58e3e7` NSURL nil-string, `8a5bc62cd` gate exec bit, `024bb82e0` portability gate), `tools/build*.sh`, `tools/mkimage.sh`, `tools/cold-build-gate.sh`, `CMakeLists.txt`, `CMakePresets.json`, `cmake/*.cmake`, component `Makefile`s, `python3 tools/macbuild-audit.py` + `--host-portability`, and hardcoded-path / literal-sysroot scans across `tools`, `CMakeLists.txt`, `cmake`, `CoreServices`, `BSD`, `Libraries`, `Applications`.
- **Before-fix failure (`before-check.log`):** Static scan found `FINDINGS=15` (`STATIC_RC=1`) across 4 dual-arch Makefiles (`CoreServices/ReportCrash/Makefile`, `CoreServices/fseventsd/Makefile`, `CoreServices/usernoted/Makefile`, `Libraries/libfuse/Makefile`) for literal `sysroot-arm64`/`sysroot-amd64` paths and ignored `EDEN_SYSROOT`/`EDEN_BUILD_DIR`; clean-clone `git archive` isolated `EDEN_BUILD_DIR`+`EDEN_SYSROOT` build failed all 4 probes (`ISO_FAILS=4`, `ReportCrash` failed to build when `../build` was absent and wrote `ReportCrash.<arch>` into the source tree; `fseventsd`, `usernoted`, `libfuse` ignored `EDEN_SYSROOT`).
- **Changes made (5 build/test files + doc):**
  1. `CoreServices/ReportCrash/Makefile`: honor `EDEN_BUILD_DIR` and `EDEN_SYSROOT`, normalize `ARCH_TAG` (`arm64`/`amd64`/`x86_64`), eliminate literal `sysroot-{arm64,amd64}`, and move `OUT_BIN` to `$(BUILD)/obj/ReportCrash-$(ARCH_TAG)/ReportCrash` so builds never pollute the source directory.
  2. `CoreServices/fseventsd/Makefile` & `CoreServices/usernoted/Makefile`: normalize `ARCH_TAG`, honor `EDEN_SYSROOT`, and replace 6 literal `sysroot-{arm64,amd64}` assignments with `$(BUILD_DIR)/sysroot-$(ARCH_TAG)`.
  3. `Libraries/libfuse/Makefile`: normalize `ARCH_TAG`, honor `EDEN_SYSROOT`/`SYSROOT_DIR` via `?=` instead of non-overridable `=` literal `sysroot-{arm64,amd64}`.
  4. `tools/tests/HB-BUILD-AUDIT-515-portability-gate.sh`: add all 4 Makefiles and recent `STAB-2d`/`STAB-2e` gates (`HB-APP-transmission-11-urlrequest-gate.sh`, `HB-STAB-2d-nsurl-nil-gate.sh`, `HB-STAB-2e-reportcrash-gate.sh`) to static scan + `macbuild-audit --host-portability` checks (59 scanned files).
- **Verification (post-edit):** `after-check.log` PASS (`FINDINGS=0`, `ISO_FAILS=0`, `HB-BUILD-AUDIT-515-portability-gate.sh --host-only` PASS on 59 files); dual-arch `cmake --build --preset arm64` & `--preset x86_64` for `eden-reportcrash`, `eden-fseventsd`, `eden-usernoted` + dual-arch `make -C Libraries/libfuse` PASS; `verify-bin.sh` PASS on `arm64` and `amd64` for all 4 binaries (0 host leaks, 0 AVX); `macbuild-audit.py --host-portability` PASS (0 findings); `verify-code.sh`, `check-format.sh`, `sh -n`, and `HB-STAB-2e-reportcrash-gate.sh --host-only` regression guard (`DIFF-ORACLE 6/6`, no boot) all PASS.
- **Remaining gaps (outside this slice):** Active-slot files (`Frameworks/AppKit/NSWorkspace.m`, `Frameworks/Foundation/Headers/Foundation/NSOperationQueue.h`, `Frameworks/Foundation/NSOperation/NSOperationQueue.m`, `CoreServices/SkyLightServer/SkyLightServer.c`) scanned clean (0 hardcoded-path hits). Remaining non-slice gaps: literal `sysroot-{arm64,amd64}` in `CoreServices/eden-modeld/Makefile`, `CoreServices/Installer/Makefile`, `CoreServices/DiskImageMounter/Makefile`, `CoreServices/SystemSettings/Makefile`, `BSD/usr.bin/eden-ai-ctl/Makefile`, `Libraries/VulkanMetal/Makefile`; `CoreServices/loginwindow/lw_render.c` mockup path comments; `Developer/Default.xctoolchain/bmake/os.sh` (`uname -m`) and 50 upstream `shell-portability` warnings in `BSD/`/`GNU/`/`Kernel/`/`Libraries/`.
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-540/before-check.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-540/after-check.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-540/dual-arch-build-verify.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-540/macbuild-audit-and-guards.log`
- **Review result:** Pending independent review.

### `BUILD-AUDIT-521` — Clean-clone portability sweep for remaining 5 Makefiles (`READY FOR REVIEW`)
- **Date / Slot / Branch / Base Commit:** 2026-12-24, slot #4 (round 2/3), branch `track/stability`, base `HEAD=430de2c79` (uncommitted per slot rules).
- **Before-fix failure (`before-check.log`):** Static scan found `FINDINGS=20` (`STATIC_RC=1`) across the 5 remaining Makefiles (`CoreServices/eden-modeld/Makefile`, `CoreServices/Installer/Makefile`, `CoreServices/DiskImageMounter/Makefile`, `CoreServices/SystemSettings/Makefile`, `BSD/usr.bin/eden-ai-ctl/Makefile`) for literal `sysroot-arm64`/`sysroot-amd64` assignments and ignored `EDEN_SYSROOT`/`EDEN_BUILD_DIR`; isolated clean-clone `git archive HEAD` probe failed all 5 (`ISO_FAILS=5`, including `SystemSettings` writing in-tree to `out/system-settings`).
- **Changes made (6 build/test files + doc):**
  1. `CoreServices/eden-modeld/Makefile` & `BSD/usr.bin/eden-ai-ctl/Makefile`: added `ARCH_TAG` normalization (`x86_64` -> `amd64`), `BUILD_DIR := $(if $(EDEN_BUILD_DIR),...)`, `SYSROOT_DIR ?= $(if $(EDEN_SYSROOT),...)`, `OBJ_DIR := $(BUILD_DIR)/obj/<name>-$(ARCH_TAG)`, `EDEN_SDKROOT` override, and clean-clone `amd64` header fallbacks (`c++/v1` + `usr/include` from `SDK_ARM64` when `out/amd64-sdk` is absent).
  2. `CoreServices/Installer/Makefile` & `CoreServices/DiskImageMounter/Makefile`: added `ARCH`/`ARCH_TAG`, `SYSROOT_DIR ?= $(if $(EDEN_SYSROOT),...)`, and `_sysroot_for` helper for `SYSROOT_ARM64`/`SYSROOT_AMD64` (`?=`) eliminating all literal `sysroot-{arm64,amd64}` strings while preserving all existing targets.
  3. `CoreServices/SystemSettings/Makefile`: added `ARCH`/`ARCH_TAG`, `BUILD_ROOT ?= $(if $(EDEN_BUILD_DIR),...)`, `SYSROOT_DIR`/`_sysroot_for`, moved `OUT_DIR` out of the source tree to `$(BUILD_ROOT)/obj/system-settings`, and added `-march=penryn -mno-avx -mno-avx2 -mno-fma` to `AMD64_FLAGS`.
  4. `tools/tests/HB-BUILD-AUDIT-515-portability-gate.sh`: registered all 5 Makefiles in both `build_wiring_globs` and `sysroot_param_files` (now scanning `64` files).
- **Verification (post-edit, no VM booted):** `after-check.log` PASS (`FINDINGS=0`, `ISO_FAILS=0` across all 5 clean-clone isolated `EDEN_BUILD_DIR`/`EDEN_SYSROOT` builds with zero in-tree `out/` pollution, `HB-BUILD-AUDIT-515-portability-gate.sh --host-only` PASS `SCANNED_FILES=64`, `fails=0`); dual-arch builds + `verify-bin.sh` PASS on `arm64` and `amd64` for all 5 binaries (`0 leaks, 0 AVX`); `macbuild-audit.py --host-portability`, `sh -n`, `verify-code.sh`, and `check-format.sh` all PASS (0 findings).
- **Remaining gaps (outside owned paths):** `Libraries/VulkanMetal/Makefile` (owned by Metal slot, untouched), `Developer/Default.xctoolchain/bmake/os.sh`, and 50 upstream `shell-portability` warnings.
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-521/before-check.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-521/after-check.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-521/dual-arch-build-verify.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-521/macbuild-audit-and-guards.log`
- **Review result:** Pending independent review.
- **Round 3 audit result (2026-12-24): BLOCKED on the shared desktop gate, not on this ticket's tests.** The portability evidence is complete and real (`before-check.log`: `BUILD-AUDIT-521-CHECK: FAIL (static_rc=1 iso_fails=5)` -> `after-check.log`: `BUILD-AUDIT-521-CHECK: PASS (static_rc=0 iso_fails=0 gate_fails=0)`, plus dual-arch builds + `verify-bin.sh` PASS), but the full `sh tools/tests/HB-GUI-interact-gate.sh --arch arm64` pass required by `pre-commit` for `CoreServices/SystemSettings/Makefile` failed on two checks unrelated to this Makefile (`../build/evidence/slot4-1224-2145-build-audit-521-gui-gate.log` / `tracks/stability/build/evidence/build-audit-521/gui-gate.log`):
  - `CHECK pointer-release-flick@2x: FAIL zoomed=False`
  - `CHECK run-to-end@1x: FAIL Settings title bar does not respond to the pointer`
  - The identical `run-to-end@1x` failure appears in the desktop track's own gate log `../build/evidence/slot7-1224-1113-evidence-p1-live-62-gui-interact-arm64.log` (2026-12-24 11:13), so both failures are pre-existing. Both are symptoms of open `P1-LIVE-72` (stale/shifted window click targets after resize; "Close and Zoom are a coin flip after a resize"). `../build/gui-gate/paused` does not exist, so a `--build-only` pass cannot substitute.
- **Left to finish `BUILD-AUDIT-521` (uncommitted in this tree, not discarded):** `CoreServices/SystemSettings/Makefile` (last unparameterized of the 5), `tools/tests/HB-BUILD-AUDIT-515-portability-gate.sh` (registers the 5 Makefiles), and the docs hunk above. Commit all three together on `track/stability` once a full `HB-GUI-interact-gate.sh --arch arm64` pass exists for exactly this tree (i.e. after `P1-LIVE-72` is fixed on the desktop track, or the user pauses the gui gate), then push. Do not commit the gate script alone: its scan list already names `CoreServices/SystemSettings/Makefile`, which is still unparameterized on this branch, so the gate would fail in nightly runs.

### `STAB-2i` — Pulse resize occlusion gate proof (`READY FOR REVIEW`, Pulse part)
- **Date / Slot / Branch:** 2026-12-24, slot #11 (round 1/3), branch `track/stability`.
- **Problem:** the tier1 gate `tools/tests/HB-P2-LIVE-59-62-63-dock-pulse-gate.sh` passed without asserting or emitting `CHECK PULSE_RESIZE_NO_OCCLUSION_OK: 1`, so the nightly log carried no direct proof of the Pulse resize-occlusion behavior (`P2-LIVE-59-62-63-dock-pulse`); the historical stab-1 arm64 failure (`LaunchServices build failed (amd64)`) was already resolved by `BUILD-AUDIT-504` (`STAB-2k`) plus the Pulse post-tile sync.
- **Change:** gate-only, no Pulse source edits — added an explicit `grep -q "CHECK PULSE_RESIZE_NO_OCCLUSION_OK: 1"` assertion on the guest serial log and included `CHECK PULSE_` lines in the gate's stdout summary. `tools/tests/regress-manifest.txt:220` already registers the gate (`tier1`, `arm64`); unchanged.
- **Verification:** `--arch arm64 --host-only` PASS; full arm64 HVF run PASS (`CHECK PULSE_RESIZE_NO_OCCLUSION_OK: 1`, `dock_reap spawned=5 reaped=5 zombies_left=0`, `CORPSES=0`, `FAILS=0`, `GATE-OK`); `verify-bin.sh` PASS on arm64 (LaunchServices, Dock, Pulse: 0 leaks, 0 AVX) and amd64 compile-only + `verify-bin.sh` PASS (no VM booted); `verify-code.sh`, `check-format.sh`, `sh -n`, `macbuild-audit.py --host-portability` PASS.
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/P2-LIVE-59-62-63-dock-pulse_arm64.log` (historical GATE-FAIL)
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2i-before-arm64.log` (arm64 HVF GATE-OK without any `CHECK PULSE_*` line — the fault shown before the gate fix)
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2i-after-arm64.log` (arm64 HVF GATE-OK with `CHECK PULSE_RESIZE_NO_OCCLUSION_OK: 1`)
- **Out of scope / still open:** `P2-LIVE-31-44-atlas` and `GUI-INTERACT` remain cross-track with the desktop track.
- **Review result:** Pending independent review.

### `BUILD-AUDIT-555` — Build-system & clean-clone portability audit (1-in-10, round 1/3) (`READY FOR REVIEW`)
- **Date / Slot / Branch / Base Commit:** 2026-12-24, slot #4 (round 1/3), branch `track/stability`, commit `a34c9356d` (base `d60313697`); the held `BUILD-AUDIT-521` hunks stay uncommitted.
- **Scope audited:** Last 25 commits (`git log -n 25 --stat`), `tools/build/eden-toolchain.mk`, `tools/tests/HB-BUILD-AUDIT-515-portability-gate.sh`, `tools/macbuild-audit.py --host-portability`, `tools/build*.sh`, `tools/mkimage.sh`, `tools/cold-build-gate.sh`, root `CMakeLists.txt`/`Makefile`, `Developer/Default.xctoolchain/bmake/os.sh`, and component Makefiles across `Libraries/`, `Frameworks/`, `PrivateFrameworks/`, `CoreServices/`, `BSD/`, `Applications/`, `Services/`.
- **Before-fix failure (`before-check.log`):** Static check found `FINDINGS=16` (`STATIC_RC=1`) across `Libraries/VulkanMetal/Makefile`, `Frameworks/FoundationModels/Makefile`, `Libraries/libedentelemetry/Makefile`, and `PrivateFrameworks/ktrace/Makefile` for literal `sysroot-arm64`/`sysroot-amd64` paths and ignored `EDEN_SYSROOT`/`EDEN_BUILD_DIR`; isolated clean-clone `git archive HEAD` probe failed all 4 (`ISO_FAILS=4`).
- **Changes made (4 Makefiles + additive gate registration + doc):**
  1. `Libraries/VulkanMetal/Makefile`: normalized `ARCH_TAG` (`x86_64` -> `amd64`), parameterized `BUILD_ROOT`/`BUILD` via `EDEN_BUILD_DIR` and `SYSROOT_DIR`/`SYSROOT` via `EDEN_SYSROOT`/`$(BUILD)/sysroot-$(ARCH_TAG)` (zero literal sysroot strings), and added `-march=penryn` to `amd64` `ARCH_CAPS`.
  2. `Frameworks/FoundationModels/Makefile`: normalized `ARCH_TAG`, deduplicated `amd64`/`x86_64`, honored `EDEN_BUILD_DIR`/`EDEN_SYSROOT`/`EDEN_SDKROOT`, added `SYSROOT_DIR` + `-isystem $(SDK_ARM64)/usr/include` clean-clone `amd64` fallback, and isolated `STAGE_DIRS` when `EDEN_SYSROOT` is set.
  3. `Libraries/libedentelemetry/Makefile` & `PrivateFrameworks/ktrace/Makefile`: normalized `ARCH_TAG`, honored `EDEN_BUILD_DIR`/`EDEN_SYSROOT`/`EDEN_SDKROOT`, added `-march=penryn -mno-avx -mno-avx2 -mno-fma` and clean-clone `amd64` `SYSROOT_DIR` + `SDK_ARM64` header/framework fallbacks, ordered `-L$(SYSROOT_DIR)/usr/lib` ahead of `-L$(SDK_DIR)/usr/lib`, and guarded SDK header staging in `libedentelemetry` when `EDEN_SYSROOT` is set.
  4. `tools/tests/HB-BUILD-AUDIT-515-portability-gate.sh`: appended all 4 Makefiles to `build_wiring_globs` and `sysroot_param_files` (the committed gate scans `63` files; `SystemSettings` registration stays with the held `BUILD-AUDIT-521` work until its full gui gate pass).
- **Verification (post-edit, no VM booted):** `after-check.log` PASS (`FINDINGS=0`, `ISO_FAILS=0`, `HB-BUILD-AUDIT-515-portability-gate.sh --host-only` PASS `SCANNED_FILES=68` `fails=0`, `macbuild-audit.py --host-portability` PASS `0` findings); `sh -n` and `make -n` (`arm64`/`amd64`/`x86_64`) PASS on all 4 Makefiles; dual-arch builds + `verify-bin.sh` PASS (`0 leaks, 0 AVX`) for `FoundationModels`, `libedentelemetry`, and `ktrace`; staged `libeden_vkmetal.dylib` passes `verify-bin.sh arm64` (`0 leaks, 0 AVX`; `../build/vk-{arm64,x86_64}` absent in track build, and pre-existing staged `../build/sysroot-amd64/usr/lib/libeden_vkmetal.dylib` from Dec 21 has pre-existing AVX2 instructions).
- **Remaining gaps (outside this 4-file cap / vendored):** `Developer/Default.xctoolchain/bmake/os.sh:37,186,257` (vendored bmake host-detection/UnixWare/echo-probe false positives, zero hardcoded paths, untouched); literal `sysroot-{arm64,amd64}` in `Libraries/libapfs/Makefile:17,23`, `Frameworks/ServiceManagement/Makefile:12,18`, `Frameworks/UserNotifications/Makefile:10,17`, `PrivateFrameworks/CoreSymbolication/Makefile:71,78`; pre-existing AVX2 in staged `../build/sysroot-amd64/usr/lib/libeden_vkmetal.dylib`.
- **Evidence logs (round 1):**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-555/before-check.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-555/after-check.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-555/dual-arch-build-verify.log`
- **Round 2 (2026-12-24, slot #4, base `78a1e5b50`):**
  - **Before-fix failure (`round2/before-check.log`):** Static check found `FINDINGS=14` (`STATIC_RC=1`) across `Libraries/libapfs/Makefile`, `Frameworks/ServiceManagement/Makefile`, `Frameworks/UserNotifications/Makefile`, and `PrivateFrameworks/CoreSymbolication/Makefile` for literal `sysroot-arm64`/`sysroot-amd64` strings and ignored `EDEN_SYSROOT`/`EDEN_BUILD_DIR`; isolated clean-clone `git archive HEAD` probe failed all 4 (`ISO_FAILS=4`, `SCANNED_FILES=68`).
  - **Changes made (4 Makefiles + append-only gate registration + doc):** Applied the round-1 `ktrace` pattern (`ARCH_TAG` normalization, `EDEN_BUILD_DIR`/`EDEN_SYSROOT`/`EDEN_SDKROOT` overrides, clean-clone `amd64` `SYSROOT_DIR` + `SDK_ARM64` header/framework fallbacks, `-march=penryn -mno-avx -mno-avx2 -mno-fma` on `amd64`, sysroot-first `-L$(SYSROOT_DIR)/usr/lib` before `-L$(SDK_DIR)/usr/lib`, guarded SDK staging when `EDEN_SYSROOT` is set) to `Libraries/libapfs/Makefile`, `Frameworks/ServiceManagement/Makefile`, `Frameworks/UserNotifications/Makefile`, and `PrivateFrameworks/CoreSymbolication/Makefile`, and appended all 4 paths to `build_wiring_globs` and `sysroot_param_files` in `tools/tests/HB-BUILD-AUDIT-515-portability-gate.sh` (held `BUILD-AUDIT-521` hunks untouched).
  - **Verification (post-edit, no VM booted):** `round2/after-check.log` PASS (`FINDINGS=0`, `ISO_FAILS=0`, `HB-BUILD-AUDIT-515-portability-gate.sh --host-only` PASS `SCANNED_FILES=72` `fails=0`, `macbuild-audit.py --host-portability` PASS `0` findings); `sh -n` and `make -n` (`arm64`/`amd64`/`x86_64`) PASS on all 4 Makefiles; dual-arch builds + `verify-bin.sh` PASS (`0 leaks, 0 AVX`) for `libapfs` (`test_libapfs`), `ServiceManagement`, and `UserNotifications`. `PrivateFrameworks/CoreSymbolication` cannot build standalone because `../build/llvm-symbolize-arm64/lib/libLLVMSymbolize.a` and `../build/llvm-symbolize-amd64/lib/libLLVMSymbolize.a` are absent in the track build tree; staged `arm64` and `amd64` `CoreSymbolication` binaries pass `verify-bin.sh` (`0 leaks, 0 AVX`).
  - **Evidence logs (round 2):**
    - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-555/round2/before-check.log`
    - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-555/round2/after-check.log`
    - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/build-audit-555/round2/dual-arch-build-verify.log`
- **Review result:** Pending independent review.

### `STAB-2h` — Intermittent boot-time `SIGSEGV` in `SkyLightServer` / `loginwindow` (`BLOCKED` — not reproduced in 33 boots)
- **Date / Slot / Branch:** 2026-12-24, slot #4 (round 1/3), branch `track/stability`.
- **Claimed nightly gate:** `HB-SKYLIGHT-boot-crash-gate.sh` (manifest id `SKYLIGHT-boot-crash`, `tier1`, `arm64`, registered at `tools/tests/regress-manifest.txt:326`), backed by `tools/tests/skylight-boot-stress.sh`.
- **Mined prior crash samples:**
  - `/Users/ariya/eden-os/build/evidence/slot11-1224-1110-p1-live-3b-beacon-P1-LIVE-3b-beacon_arm64.log` (Dec 24 11:10, no `.ips`/backtrace saved): `L10` `pid 12 (SkyLightServer) killed by signal 11 (SIGSEGV)`, `L11` `pid 7 (loginwindow) killed by signal 11 (SIGSEGV)`, `L12` `Job com.apple.WindowServer crashed: SIGSEGV`, `L14` `Job com.apple.loginwindow crashed: SIGSEGV`, `L16` `pid 23 (Beacon) killed by signal 11 (SIGSEGV)` — 3 independent processes died within 9 serial lines (`424-433`), pointing to either a shared lower-layer fault (kernel VM/Mach IPC/dyld/libSystem outside Owned Paths) or a rare (<1/33 boots) race.
  - `/Users/ariya/eden-os/tracks/stability/build/evidence/stab-1/triage-summary.log:23,41,42`: recorded `FND-IOKIT-1` and `P1-LIVE-3a-pulse` `GUEST_CRASH_SIGSEGV_OR_PANIC` (original 03:54–04:15 nightly logs overwritten by later PASS runs); 0 `.ips` files exist for `SkyLightServer` or `loginwindow` in any evidence tree.
- **Reproduction attempt (33 real `arm64` HVF cold boots across 7 configs — `STRESS-CRASHES=0`):**
  - `autologin=1, hidpi=1, smp=2` (5 boots): `0` crashes.
  - `--boots 6 --no-autologin` (`hidpi=1, smp=2`): `STRESS-CRASHES=0`.
  - `--boots 6 --hidpi 2 --restart-lw` (`autologin=1, smp=2`): `STRESS-CRASHES=0`.
  - `--boots 8 --smp 4 --settle 6` (`autologin=1, hidpi=1`): `STRESS-CRASHES=0`.
  - `--boots 6 --smp 1 --no-autologin --settle 6` (`hidpi=1`): `STRESS-CRASHES=0`.
  - `HB-FND-iokit-compat-gate.sh --arch arm64` (no GPU, `smp=1`): PASS (`31/31`, `0` crashes).
  - `HB-P1-LIVE-3b-beacon-gate.sh --arch arm64` (exact Dec 24 11:10 gate): PASS (`0` crashes).
- **Code-level races audited in Owned Paths (NOT patched without a BEFORE `SIGSEGV`/`.ips` repro per test-first rule):**
  - `CoreServices/SkyLightServer/SkyLightServer.c:4990-5007`: `main()` checks in and calls `spawn_serve()` for all 9 Mach services (including `com.apple.CARenderServer`) before `sls_load_harmony_prefs_startup()` and `ca_render_server_init()` finish (confirmed live in `hidpi2-restartlw/serial/boot-2.serial.log:399-431`: `loginwindow` completes `CA_MSG_DESKTOP_CONTROL` before `W4SKY ready`).
  - `CoreServices/SkyLightServer/CARenderServerCore.c:772-815,985-1010`: `ca_render_server_hw_cursor_*` functions access `g_disp.hw_cursor_*` and `g_disp.gpu_conn` without `g_ca_lock`.
- **Deliverables ready (zero C edits):** `tools/tests/skylight-boot-stress.sh`, `tools/tests/HB-SKYLIGHT-boot-crash-gate.sh` (extracts guest `.ips`/`.crash` over serial on any future crash; `sh -n` + `macbuild-audit.py --host-portability` PASS `0` findings), `tools/tests/regress-manifest.txt` (`SKYLIGHT-boot-crash`), `Docs/fleet/tracks/stability.md`.
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2h/stress-before-noautologin.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2h/stress-before-hidpi2-restartlw.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2h/stress-before-smp4.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2h/stress-before-smp1.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2h/probe-fnd-iokit-arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2h/probe-beacon-arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2h/boot-crash-arm64.log`

### `STAB-2j` — Default host-oracle cache reuse in headless nightly runs (`READY FOR REVIEW` — slot #4, round 1)
- **Date / Slot / Branch:** 2026-12-24, slot #4 (round 1), branch `track/stability`.
- **Claimed gate:** `DIFFORACLE-headless-cache-reuse` (`tools/tests/HB-DIFFORACLE-headless-cache-reuse-gate.sh`, `tier0 | host`, registered in `tools/tests/regress-manifest.txt`).
- **Changes made (shell-only, 3 scripts + manifest + doc):**
  1. `tools/tests/diff-oracle.sh`: in `run-host`, derive a stable default SHA-256 cache key from the canonical probe command line when `--cache-key` is omitted (and add `cache-key` subcommand + `.swift` host compiler support + colon-optional `CHECK` line validation); enforce the exact existing hash-validated cache path outside Aqua (`HOST-ORACLE-CACHE MISS key=<derived>` + nonzero exit on miss, plus `STALE`/`CORRUPT` rejection); in Aqua, also index the derived key when `--cache-key <id>` is given so consumer gates without `--cache-key` reuse warmed entries automatically.
  2. `tools/tests/oracle-cache-warmup.sh`: Aqua-only warm-up runner (refuses to run outside Aqua) covering the STAB-2j host oracles via `run-host --cache-key <id>` (`WARM <id>: OK|FAIL`; `ok=16 fail=0`, excluding `APP-SHARED-UTTYPE-1` which invokes `clang` directly with its own Seatbelt `lsd` fallback).
  3. `tools/tests/HB-DIFFORACLE-headless-cache-reuse-gate.sh`: host-only `tier0` gate proving (a) warm-up refuses headless and fills entries in Aqua, (b) headless `run-host` without `--cache-key` reuses warmed entries PASS and fails loudly on miss, (c) tampering with the derived cache log or probe hash fails loudly.
- **Verification:** `sh -n` and `python3 tools/macbuild-audit.py --host-portability` PASS (`0` findings) on all 3 scripts; 0 hardcoded `/Users/...`, `/opt/homebrew`, or literal sysroot paths; BEFORE headless CoreMIDI probe without `--cache-key` bypassed cache (`CHECK headless_default_cache_enforced: 0`); AFTER `oracle-cache-warmup.sh` (`16/16 OK`), headless CoreMIDI probe without `--cache-key` reused cache (`DIFF-ORACLE [host-cache]: reused`), `HB-DIFFORACLE-headless-cache-reuse-gate.sh` PASS (`FAILS=0`), `eden-regress.sh --tier tier0 --arch arm64 --filter DIFFORACLE` PASS (`1/1`), `eden-regress.sh --tier tier1 --arch arm64 --filter STAB-2j` PASS (`1/1`, 54s), and headless `HB-APP-FF-coremidi-gate.sh --arch arm64` PASS end-to-end on arm64 HVF (`42/42`, `FAILS=0`, `0` panics/corpses).
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2j/before-headless.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2j/after-warmup-and-gate.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2j/after-eden-regress-stab2j.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2j/after-coremidi-arm64.log`

### `STAB-2f` — `APP-FIREFOX-1-angle-metal` / `Frameworks/Metal` ANGLE EGL `SIGABRT` (`READY FOR REVIEW`)
- **Date / Slot / Branch:** 2026-12-25, slot #4 (round 1), branch `track/stability` (uncommitted per slot rules).
- **Gate:** `APP-FIREFOX-1-angle-metal` (`tools/tests/HB-APP-firefox-1-angle-metal-gate.sh`).
- **Root cause:** After populating `../build/app-corpus/apps/firefox` with the unmodified Firefox corpus, the arm64 HVF gate reproduced `SIGABRT` (`rc=134`) immediately after `CHECK egl_dlopen: PASS` with `-[EdenMTLDevice supportsFamily:]: unrecognized selector sent to instance`. `../build/sysroot-arm64/System/Library/Frameworks/Metal.framework/Versions/A/Metal` was stale (Dec 23 00:55, predating commit `30a1f4d2c` which added `-[EdenMTLDevice supportsFamily:]` and ANGLE Metal MSL updates in `Frameworks/Metal/`), and `HB-APP-firefox-1-angle-metal-gate.sh` did not check or rebuild a stale `Metal.framework` before staging and booting the image (and matched `"login:" in text[-500:]`).
- **Changed files:** `tools/tests/HB-APP-firefox-1-angle-metal-gate.sh` (added `ensure_fresh_metal_framework` to auto-rebuild stale `Metal.framework` via `cmake --build --preset <preset> --target Metal` under `gate_acquire_lock`, plus full-buffer `login:` detection), `Docs/fleet/tracks/stability.md`.
- **Verification:** Dual-arch `cmake --build --preset arm64 --target Metal` & `--preset x86_64 --target Metal` PASS; `verify-bin.sh` PASS on `arm64` and `amd64` (`0 leaks, 0 AVX`); `sh -n`, `macbuild-audit.py --host-portability` (`0` findings), `verify-code.sh --git-diff`, and `check-format.sh --staged` PASS; host probe PASS; post-fix `HB-APP-firefox-1-angle-metal-gate.sh --arch arm64` PASS (`DIFF-ORACLE matched=9/9 freedom=0 mismatches=0`, `FAILS=0`, `crashes=0`, `14.6s`).
- **Evidence logs:**
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2f/host-before.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2f/before-arm64.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2f/before-serial.clean.log`
  - `EVIDENCE: /Users/ariya/eden-os/tracks/stability/build/evidence/stab-2f/after-arm64.log`
- **Review result:** Pending independent review.


## Code review `b05e93e7b..35af3421e` — 2026-12-25 — REVIEW PASSED

One finding was reported against `tools/build-swift-appkit-overlay.sh:208` (the DeveloperToolsSupport auto-staging call not forwarding `EDEN_SYSROOT`, so the fallback staged into the default build-tree sysroot while the isolated-sysroot check still failed). The finding was correct at `35af3421e`, but commit `d405e6e19` ("Honor EDEN_SYSROOT in DeveloperToolsSupport staging and respect --arch in gate build loops") already fixed it: the current call forwards `EDEN_SYSROOT="$_sysroot"` (`tools/build-swift-appkit-overlay.sh:212`) and `tools/build-developertoolssupport.sh` honors `EDEN_SYSROOT` when selecting the staging target (`tools/build-developertoolssupport.sh:112-115`). Nothing to file; no tickets opened or changed.
