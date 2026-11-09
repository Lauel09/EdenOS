# Progress
Live status only. History: Docs/PROGRESS-archive.md.

## Goal
Build XNU + userland on the macOS host and boot ravynOS to a shell.

## Status
- **Build:** `bmake world` (x86_64) exits 0: toolchain, XNU + kexts,
  IOKitUser, libc++/compiler-rt, objc4, Libsystem, dyld, zlib, ICU 78,
  CoreFoundation and `cftest`. ICU is a real cross build (native host tools,
  shipped data). It matches Apple's ABI: `/usr/lib/libicucore.A.dylib`,
  unversioned.
- **Boot:** D6, D7 and D8 passed. Real `/sbin/launchd` PID 1 enters
  single-user mode and execs `/bin/sh`; `--serial-input` drives the console;
  `/` remounts read-write. **D9a passed:** CoreFoundation parses an XML plist
  in the guest (`CF-PLIST-OK ravynos-d9a 42`, `CFTEST-EXIT=0`).
- **Deferred:** Foundation and the remaining Frameworks; kernelcache,
  `boot-uuid`, GPT root, shared cache.
- **Open defects:** `_ccrng` zero-fills and `_ccrng_uniform` returns 0 (real
  RNG before D10). libdyld `_cc*` and `_bootstrap_parent` remain the only
  symaudit unresolved entries; MISSING LIBS is empty.

## Next steps
1. **D9b:** build Apple's `support/launchctl.c`, make
   `launchctl bootstrap -S System -s` produce the shell, disable
   `init_pre_kevent()`, and load jobs from plists. JSON launchctl and
   jansson are dropped.
2. **Real entropy** before D10 daemons.
3. **Root tooling:** `fsck_hfs`, `newfs_hfs`, generic `mount`/`fsck`.

## Key commands
- Build: `bmake world` / `tools/macbuild.sh --target-arch x86_64`
- Boot: `tools/xnu-boot.sh --boot-args -s --serial-input FILE`
- Audit: `python3 -I tools/symaudit.py ../build/sysroot ROOT...`

## Pointers
- `Docs/DarwinBoot.md` — run logs, compatibility and boot-spirit policies
- `Docs/PostD7Plan.md` — D8–D13, symbol audit, risk register
- `Docs/PROGRESS-archive.md` — history

## Recent changes
- 2026-11-09: D9a GATE PASSED — ICU 78 + CoreFoundation build for x86_64,
  ABI checked with `nm -gU`, plist test in the guest. One boot; commit
  `e1a5b4b623`.
- 2026-11-09: D8 GATE PASSED — socket serial + `--serial-input`, full userland
  staging, writable root (`182ecaed70`, `03829677e3`, `30df9b3187`).
- 2026-11-09: D7 GATE PASSED — launchd single-user → real `/bin/sh`
  (`b9bbed58c7` … `f4d468b0e6`).
