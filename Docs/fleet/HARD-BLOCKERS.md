# Hard Blockers (For Smarter Models)

Maintained by COORD. Free-model lanes leave hard architectural/kernel/multi-component blockers here so the user can hand them directly to a smarter model (Carbon/Opus) without asking. Remove items once committed and verified on `main`.

## Phase 0 — Harness
- None currently open (H-harness hardening landed in `7c5f45608`).

## Phase 1 — XNU / Mach / dyld / libSystem
- **Live-sysroot R1–R9 ladder refresh cadence:** keep `../build/sysroot-arm64-good` refreshed whenever kernel/core-lib promotions accumulate significantly (last refresh `2026-12-15 22:23`; many dylibs have promoted since).
- **XNU kernel parity batch (65 `known_outoflane` diffs in `Docs/compat/libsystem_kernel.md`, `C233`):** requires XNU kernel edits, cold QEMU boots, and R1–R9 regression verification:
  - **VM / Memory:** `MAP_32BIT`, `mprotect` range validation, `MADV_ZERO` (`madvise`), `CONFIG_EMBEDDED` `map_rwx`
  - **Signals / Process / IPC:** `SA_ONSTACK` signal delivery, `killpg(-1)`, `ptrace` attach, `proc_info` VM flavors, `pcblist64`, `ipc_pset_remove` extract (`kr=12`)
  - **VFS / Net syscalls:** `utimensat` nanosecond precision on HFS, `exchangedata`, `RTM_CHANGE` `ESRCH`, `127/8` loopback route, `if_mib` tag6, `mnotify NULL`
- **`launchd` `bootstrap_check_in`:** multi-component `launchd` + Mach bootstrap / `libxpc` service check-in parity (Phase 1 handover; also unblocks Phase 4 `SkyLight` and `com.apple.iohideventsystem`).
- **`libsystem_c` hard gaps:**
  - `aio` `lio_wait_none` (`lio_listio` async completion)
  - `printf` `%y` / `%q` format specifiers
  - Wire `tzdata` (`/var/db/timezone/zoneinfo`) into `sysroot-arm64` to eliminate the `tzdata SKIP` class in libc probes.

## Phase 2 — Networking, Security, Brew, Xcode CLT
- **`BREW-GATE` final `ca-certificates` post-install (`/usr/bin/security`):** `/usr/bin/security` (`find-certificate -a -p`, `verify-cert -l -L -c ... -p ... -R offline`, `.keychain`/`.keychain-db` -> `/etc/ssl/cert.pem`) is implemented in `BSD/usr.bin/security/security.c`, warm-verified (`BULKTEST3 HB-security r1 PASS`, 14/14 checks), and promoted to `../build/sysroot-arm64/usr/bin/security` (`c689352f82d3667e`). Remaining: re-run online `tools/tests/HB-brew-gate.sh` for 0-warning `BREW-GATE-PASS` once `github.com` DNS is reachable and `HB-brew` stage artifacts (`HB-runas`, `git-stage.tar`, `install.sh`, `bash`) are re-staged.
- **Audit `D8` (`48832d8ce`) Denim `xcrun`/`xcode-select`:** verify both implement genuine internal logic (full toolchain/platform/SDK/cache resolution in `xcrun`; real archive download/extract/version management in `xcode-select`) with no bare wrapper shortcuts.
