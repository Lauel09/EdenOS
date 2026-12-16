# Hard Blockers (For Smarter Models)

Maintained by COORD. Free-model lanes leave hard architectural/kernel/multi-component blockers here so the user can hand them directly to a smarter model (Carbon/Opus) without asking. Remove items once committed and verified on `main`.

## Phase 0 — Harness
- None currently open (H-harness hardening landed in `7c5f45608`).

## Phase 1 — XNU / Mach / dyld / libSystem
- **Live-sysroot R1–R9 ladder refresh cadence:** keep `../build/sysroot-arm64-good` refreshed whenever kernel/core-lib promotions accumulate significantly (last refresh `2026-12-15 22:23`; new arm64 kernel `7a6fbdf73466010e` + kernelcache `e2c407c9e8f66529` + `tzdata` + `/usr/bin/security` promoted in `../build/sysroot-arm64`).
- **XNU kernel parity batch (remaining `known_outoflane` diffs in `Docs/compat/libsystem_kernel.md`, `C233`):** `HB-kern1` cold boot (`BULKTEST3 r1 PASS`, 7/7) landed and verified `aio` `lio_wait_none`, `MAP_32BIT`, `MADV_ZERO`, `mnotify NULL`, `ptrace` `PT_ATTACH`, and `SA_ONSTACK`. Remaining:
  - **VM / Memory:** `mprotect` unmapped range validation (`vm_map_protect`), `CONFIG_EMBEDDED` `map_rwx` (check FREEDOM policy before restricting W^X)
  - **Signals / Process / IPC:** `killpg(-1)`, `proc_info` VM flavors, `pcblist64`, `ipc_pset_remove` extract (`kr=12`)
  - **VFS / Net syscalls:** `utimensat` nanosecond precision on HFS, `exchangedata`, `RTM_CHANGE` `ESRCH`, `127/8` loopback route, `if_mib` tag6
- **`launchd` `bootstrap_check_in`:** multi-component `launchd` + Mach bootstrap / `libxpc` service check-in parity (Phase 1 handover; also unblocks Phase 4 `SkyLight` and `com.apple.iohideventsystem`).
- **`libsystem_c` / `libsystem_platform` hard gaps:**
  - `printf` `%y` / `%q` format specifiers (`malloc_printf` / `_simple_vdprintf` text parity)
  - `tzdata` (`/private/var/db/timezone/zoneinfo` + `/usr/share/zoneinfo` symlink) wired into `../build/sysroot-arm64` and verified in `HB-kern1` (`tzdata_ny PASS off=-18000`).

## Phase 2 — Networking, Security, Brew, Xcode CLT
- **`BREW-GATE` final `ca-certificates` post-install (`/usr/bin/security`):** `/usr/bin/security` (`find-certificate -a -p`, `verify-cert -l -L -c ... -p ... -R offline`, `.keychain`/`.keychain-db` -> `/etc/ssl/cert.pem`) is implemented in `BSD/usr.bin/security/security.c`, warm-verified (`BULKTEST3 HB-security r1 PASS`, 14/14 checks), and promoted to `../build/sysroot-arm64/usr/bin/security` (`c689352f82d3667e`). Remaining: re-run online `tools/tests/HB-brew-gate.sh` for 0-warning `BREW-GATE-PASS` once `github.com` DNS is reachable and `HB-brew` stage artifacts (`HB-runas`, `git-stage.tar`, `install.sh`, `bash`) are re-staged.
