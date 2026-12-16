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
- **`BREW-GATE` final 0-warning confirmation (`HB-brew6` in progress on `BULKTEST3`):**
  - `HB-brew5` (`BULKTEST3 cold`, 23 artifacts) passed `curl-https-cacert`, `curl-https-default`, `git-https-clone`, `brew-install`, and all 6 bottles + execution checks (`ripgrep`, `jq`, `git`, `neovim`, `python@3.15` w/ `import ssl, json`, `node`) with **0 `ca-certificates` / `/usr/bin/security` / Denim tool warnings** after restoring HTTPS-enabled `/usr/lib/libcurl.4.8.0.dylib` (`SecureTransport`, `c78908fa`) and promoting `/usr/sbin/chown` + `/usr/bin/chgrp` (`67abacac`).
  - The only warnings in `HB-brew5` were Homebrew's `Warning: Sandbox unavailable: running post-install without sandboxing!` (x2) due to missing `/usr/bin/sandbox-exec`. Implemented FREEDOM-policy `BSD/usr.bin/sandbox-exec/sandbox-exec.c`, promoted `/usr/bin/sandbox-exec` (`2dd13947`), and submitted `../fleet/test-requests/HB-brew6.md` (actively running on `BULKTEST3`). Remove this blocker once `../fleet/test-results/HB-brew6.md` reports `PASS`.

## Phase 4 — Display Stack
- **Pillar B (Real IOSurface cross-process Mach ports, W8): PASS** (`BULKTEST cold HB-phase4-iosurface r1 PASS`, 3/3 probes: `HB-phase4-iosurface-probe`, `P4-iosurface-portlife`, `W8-iosurface`). Fixed `IOSurfaceRoot::mLookupMachPort` (`kIOReturnNotFound` on non-token ports), `Z2LookupFromMachPort` (kext-first + 64-bit scalar arg), and `Z2Wrapper`/`Z2Adopt` kernel refcounting; promoted `IOSurface.framework`, `IOSurfaceRoot.kext`, and `kernelcache` (`2d24538e`).

