# Hard Blockers (For Smarter Models)

Maintained by COORD. Free-model lanes leave hard architectural/kernel/multi-component blockers here so the user can hand them directly to a smarter model (Carbon/Opus) without asking. Remove items once committed and verified on `main`.

## Phase 0 — Harness
- None currently open (H-harness hardening landed in `7c5f45608`).

## Phase 1 — XNU / Mach / dyld / libSystem
- **Live-sysroot R1–R9 ladder refresh cadence:** keep `../build/sysroot-arm64-good` refreshed whenever kernel/core-lib promotions accumulate significantly (last refresh `2026-12-16 19:21 IST` after `HB-kern3` cold `BULKTEST` PASS: arm64 kernel `f6f865ced2d00c2c`, kernelcache `6a3ce6a7a9de1b6f`, `sbin/launchd` `0a03177adcf6a02f`, `usr/local/bin/HB-kern3-probe` `6bc5bac77071e502`).
- **XNU kernel parity batch (`Docs/compat/libsystem_kernel.md`, `C233`):** Closed across `HB-kern1` (`BULKTEST3 cold r1 PASS`, 7/7), `HB-kern2` (`BULKTEST3 cold r1 PASS`, 8/8, `wall=144s`), and `HB-kern3` (`BULKTEST cold r1 PASS`, 10/10, `wall=280s`). `HB-kern3` landed and cold-boot verified:
  - `RTM_CHANGE` / `RTM_LOCK` without `RTAX_NETMASK` rejects non-host fallback matches with `ESRCH` (`Kernel/xnu/bsd/net/rtsock.c`).
  - `127.0.0.0/8` loopback cloning subnet route (`RTF_UP|RTF_CLONING|RTF_STATIC`, `flags=0x941` on `lo0`) installed in `in_ifinit` (`Kernel/xnu/bsd/netinet/in.c`).
  - `if_mib` tag 6 (`IFDATA_LINKHEURISTICS`, 144-byte `struct if_linkheuristics`) implemented in `Kernel/xnu/bsd/net/if_mib.{h,c}` with `USER_ADDR_NULL` size-probe support.
  - **Documented HFS+-vs-APFS VFS boundary (not kernel bugs):** `utimensat` 1-second resolution (`tv_nsec == 0`) is inherent to HFS+ on-disk 32-bit catalog timestamps (`Kernel/Extensions/hfs/core/hfs_vnops.c`, vs APFS 64-bit ns); `exchangedata(2)` returns `0` and swaps on HFS+ (`VNOP_EXCHANGE` / `hfs_vnop_exchange`) whereas macOS APFS intentionally returns `ENOTSUP` (`errno=45`, deprecated in favor of `renamex_np(..., RENAME_SWAP)`).
  - Policy/env-exempt (not kernel bugs): `map_rwx` (FREEDOM policy forbids W^X enforcement), `killpg(-1)` and `proc2.pid0` (guest uid 0 vs host uid 501).
- **`launchd` `bootstrap_check_in` parity (CLOSED in `HB-kern3`):** `job_mig_check_in2` in `BSD/sbin/launchd/core.c` (and synced `BSD/old-launchd/src/core.c`) removed the legacy `machservice_new` dynamic-creation fallback. Unmanaged/anonymous check-ins and hijack attempts return `BOOTSTRAP_NOT_PRIVILEGED` (`1100`, matching macOS host), undeclared daemon check-ins return `BOOTSTRAP_UNKNOWN_SERVICE` (`1102`), duplicate check-ins return `BOOTSTRAP_SERVICE_ACTIVE` (`1103`), and registered LaunchDaemon/XPC Mach services (`syslogd`, `notifyd`, Phase 4 `SkyLight`, `com.apple.iohideventsystem`) check in and look up cleanly. Cold-boot verified via `tools/tests/HB-kern3-probe.c` (`10/10` PASS, `0 failures`).
- **`libsystem_c` / `libsystem_platform` hard gaps:**
  - `printf` `%y` / `%q` audited: macOS `malloc_printf` / `_simple_vdprintf` already matches `Libraries/Libsystem/libsystem_platform/simple/string_io.c` (`%y` formats 32-bit `unsigned int` as `b`/`KB`/`MB`; `%q` emits literal `q`).
  - `tzdata` (`/private/var/db/timezone/zoneinfo` + `/usr/share/zoneinfo` symlink) wired into `../build/sysroot-arm64` and verified in `HB-kern1` (`tzdata_ny PASS off=-18000`).

## Phase 2 — Networking, Security, Brew, Xcode CLT
- **`BREW-GATE` final 0-warning confirmation (`HB-brew6` `mtime=1797435597` finishing final bottle `node` on `BULKTEST3`):**
  - Diagnosed prior `HB-brew6` failure: `/usr/bin/sandbox-exec` had `minos 15.0`/`LC_DYLD_CHAINED_FIXUPS`, and Homebrew `Sandbox.inherited_sandbox?` raised `RuntimeError: Inherited sandbox permits writes to /opt/homebrew/bin/brew` under FREEDOM `sandbox-exec`. Fixed `BSD/usr.bin/sandbox-exec/sandbox-exec.c` (`minos 11.0`, `LC_DYLD_INFO_ONLY`, `6b996f4f`) and `tools/tests/HB-brew-gate.sh` (`chmod 555 $PREFIX/bin/brew`, `87e3108f`).
  - Current `HB-brew6` run on `BULKTEST3` has already passed `curl-https-cacert`, `curl-https-default`, `git-https-clone`, `sandbox-exec-smoke`, `brew-install`, and 5/6 bottles (`ripgrep`, `jq`, `git`, `neovim`, `python@3.15` + `ca-certificates`) with `node` pouring; clear once `../fleet/test-results/HB-brew6.md` logs `PASS`.

## Phase 4 — Display Stack & GUI Stabilization
- **Pillar B (Real IOSurface cross-process Mach ports, W8): PASS** (`BULKTEST cold HB-phase4-iosurface r1 PASS`, 3/3 probes: `HB-phase4-iosurface-probe`, `P4-iosurface-portlife`, `W8-iosurface`). Fixed `IOSurfaceRoot::mLookupMachPort` (`kIOReturnNotFound` on non-token ports), `Z2LookupFromMachPort` (kext-first + 64-bit scalar arg), and `Z2Wrapper`/`Z2Adopt` kernel refcounting; promoted `IOSurface.framework`, `IOSurfaceRoot.kext`, and `kernelcache` (`2d24538e`).
- **`HB-L5-unmodified-cocoa-gate` (CLOSED in `5804687f1`, dual-arch `arm64` + `amd64` built & staged; arm64 cold interactive gate PASS):** Fixed `NSTextView`/`NSUndoTextOperation` `SIGBUS` (`registerUndoWithTarget:selector:object:`), `NSApplication` post-click `SIGPIPE`, and `NSDisplay` runloop lost-wakeup hang; reconciled all shared-tree `Frameworks/AppKit/*` edits.

## Phase 5 — Swift 6 Runtime, Unmodified Default Terminal, App Corpus
- **LaunchServices & `pboard` Mach Pasteboard Daemon (CLOSED in `HB-phase5-ls-pboard`):** Cold `BULKTEST` r1 PASS `12/12` (`PHASE5-LS-PBOARD-PASS`, `wall=222s`). Promoted `LaunchServices.framework` (`57585982`), `/usr/libexec/pboard` (`8df9822f`), `/System/Library/LaunchDaemons/com.apple.pboard.plist` (`22dab21b`), and `/usr/local/bin/HB-phase5-ls-pboard-probe` (`705ea908`).
- **`HB-L2-swift6-dyld` (CLOSED in `1808604c5`, dual-arch `arm64` + `amd64`):** `dyld` Foundation Swift overlay symbol redirection + `libswiftos.dylib` `os_log` symbols + full 9-dylib `x86_64` Swift 6.2 runtime staged and verified.
- **`HB-L1-smp4-stress` (CLOSED in `50ee8b789`, dual-arch `arm64` + `amd64`):** Cold `-smp 4` boot + 8-thread fork/exec, Mach IPC, mmap/mprotect TLB shootdown, and HFS+ SHA-256 stress PASS on both arches.
- **`HB-L6-audio` (CLOSED in `9ff83f697`, dual-arch `arm64` + `amd64`):** `IOAudioFamily.kext` + `EdenIntelHDA.kext` + `CoreAudio` HAL + `AudioToolbox` AudioQueue PASS cold on both arches.
- **`HB-L5-skylight-wm` (ACTIVE — Priority 1, dual-arch `arm64` + `amd64`):** Harden `SkyLightServer` as a full macOS-compatible window manager: damage-driven compositing, `1280x800` default resolution + 2x HiDPI backing-scale negotiation, macOS window chrome (traffic-light close/minimize/zoom, resize handles), multi-process z-order & click-to-focus, active-app top menu bar switching, `Cmd+Tab` app switcher, and clean client-crash teardown.
- **`HB-L6-macos-desktop-shell` (ACTIVE — Priority 2, dual-arch `arm64` + `amd64`):** Implement the core macOS `CoreServices` desktop shell so apps interact with authentic macOS UI surfaces:
  - `loginwindow` graphical login screen (user/password auth + session handoff, with auto-login boot flag for headless CI gates).
  - `/System/Library/CoreServices/Dock.app` (macOS-style bottom Dock: pinned + running apps via `LaunchServices`, click to launch/focus/unminimize, `NSDockTile` support).
  - `/System/Library/CoreServices/SystemUIServer` (top-right menu bar clock, network/Wi-Fi, audio volume, and `NSStatusBar`/`NSStatusItem` host for unmodified apps).
- **`HB-L6-alacritty-terminal` (ACTIVE — Priority 3 / parallel once `SkyLight` is ready, dual-arch `arm64` + `amd64`):** Ship unmodified upstream **`Alacritty.app`** in `/Applications/Alacritty.app` (pinned in the Dock) as the default interactive terminal, stabilize `AppKit`/`CoreText`/`OpenGL`/`QuartzCore`/`/dev/ptmx`/`pboard` against it, and gate cold on `arm64` + `amd64`.


## B129 CORPUS-CLI-100 findings (2026-12-17, BULKTEST2 r1)
- **`LDAP.framework` missing:** Homebrew `curl` (`libcurl.4.dylib`) links `/System/Library/Frameworks/LDAP.framework/Versions/A/LDAP`; the guest has no LDAP.framework anywhere (`find $SYSROOT -iname '*ldap*'` finds only perl modules), and the host framework directory holds no LDAP binary (dyld shared cache only) so it cannot be staged. Guest error: `dyld: Library not loaded: /System/Library/Frameworks/LDAP.framework/Versions/A/LDAP ... no such file`. Needs a real LDAP.framework in ravynOS; the B129 corpus runs core `/usr/bin/curl` instead.
- **`/usr/lib/liblzma.5.dylib` older than macOS 26's:** the guest copy lacks `_lzma_mt_block_size`, so a macOS 26 binary linking it dies with `dyld: Symbol not found: _lzma_mt_block_size ... Expected in: /usr/lib/liblzma.5.dylib`. B129 works around it by staging Homebrew's liblzma at its literal Cellar path.
