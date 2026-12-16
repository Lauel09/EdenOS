# Hard Blockers (For Smarter Models)

Maintained by COORD. Free-model lanes leave hard architectural/kernel/multi-component blockers here so the user can hand them directly to a smarter model (Carbon/Opus) without asking. Remove items once committed and verified on `main`.

## Phase 0 — Harness
- None currently open (H-harness hardening landed in `7c5f45608`).

## Phase 1 — XNU / Mach / dyld / libSystem
- **Live-sysroot R1–R9 ladder refresh cadence:** keep `../build/sysroot-arm64-good` refreshed whenever kernel/core-lib promotions accumulate significantly (last refresh `2026-12-15 22:23`; new arm64 kernel `b427f0d8e9469fe5` + kernelcache `47dc40b5f5775b30` + `libsystem_kernel.dylib` `a54145f508b3595e` + `tzdata` + `/usr/bin/security` promoted in `../build/sysroot-arm64`).
- **XNU kernel parity batch (remaining `known_outoflane` diffs in `Docs/compat/libsystem_kernel.md`, `C233`):** `HB-kern1` (`BULKTEST3 cold r1 PASS`, 7/7) and `HB-kern2` (`BULKTEST3 cold r1 PASS`, 8/8, `wall=144s`) landed and verified `aio` `lio_wait_none`, `MAP_32BIT`, `MADV_ZERO`, `mnotify NULL`, `ptrace` `PT_ATTACH`, `SA_ONSTACK`, `TASK_VM_INFO` rev6+rev7 (93), `HOST_VM_INFO64` rev2 (40), `proc_pidfdinfo` `PROC_PIDFDSOCKETINFO` -> `ENOTSOCK`, `pcblist64` sysctls (`local.{stream,dgram}`, `inet.{tcp,udp,raw}`), `vm_copy` -> `mach_vm_copy` 64-bit wrapper, `waitq_unlink_cb` multi-pset `mach_port_extract_member` (`kr=0` then `12`), and confirmed `vm_map_protect` returns `ENOMEM` on genuinely unmapped pages. Policy/env-exempt (not kernel bugs): `map_rwx` (FREEDOM policy forbids W^X enforcement), `killpg(-1)` and `proc2.pid0` (guest uid 0 vs host uid 501). Remaining:
  - **VFS / Net syscalls:** `utimensat` nanosecond precision on HFS (HFS+ 1s on-disk resolution), `exchangedata` (HFS vs host APFS `ENOTSUP`), `RTM_CHANGE` `ESRCH`, `127/8` loopback route, `if_mib` tag6
- **`launchd` `bootstrap_check_in`:** multi-component `launchd` + Mach bootstrap / `libxpc` service check-in parity (`BSD/old-launchd/src/core.c:8899` `job_mig_check_in2` dynamically creates unregistered services when `!BOOTSTRAP_STRICT_CHECKIN`; Phase 1 handover; also unblocks Phase 4 `SkyLight` and `com.apple.iohideventsystem`).
- **`libsystem_c` / `libsystem_platform` hard gaps:**
  - `printf` `%y` / `%q` audited: macOS `malloc_printf` / `_simple_vdprintf` already matches `Libraries/Libsystem/libsystem_platform/simple/string_io.c` (`%y` formats 32-bit `unsigned int` as `b`/`KB`/`MB`; `%q` emits literal `q`).
  - `tzdata` (`/private/var/db/timezone/zoneinfo` + `/usr/share/zoneinfo` symlink) wired into `../build/sysroot-arm64` and verified in `HB-kern1` (`tzdata_ny PASS off=-18000`).

## Phase 2 — Networking, Security, Brew, Xcode CLT
- **`BREW-GATE` final `ca-certificates` post-install (`/usr/bin/security`):** `/usr/bin/security` (`find-certificate -a -p`, `verify-cert -l -L -c ... -p ... -R offline`, `.keychain`/`.keychain-db` -> `/etc/ssl/cert.pem`) is implemented in `BSD/usr.bin/security/security.c`, warm-verified (`BULKTEST3 HB-security r1 PASS`, 14/14 checks), and promoted to `../build/sysroot-arm64/usr/bin/security` (`c689352f82d3667e`). Remaining: re-run online `tools/tests/HB-brew-gate.sh` for 0-warning `BREW-GATE-PASS` once `github.com` DNS is reachable and `HB-brew` stage artifacts (`HB-runas`, `git-stage.tar`, `install.sh`, `bash`) are re-staged.
