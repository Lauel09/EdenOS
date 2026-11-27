# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-27, after sprint 10 merge)
- **Build:** merged `bmake -j6 world` PASS (libmacho `-j` race fixed);
  `run-tests.sh` ALL PASSED. Post-world helpers: `coord/s10/merge-build.sh`.
- **Boot:** floor PASS. **No-UART boots work** (loader stops ConOut mirroring
  before EBS; `serial=3` only with a UART): `D2-nouart`, `L1-laptop` PASS.
  PrivateFrameworks staged; SkyLight lives only there. HFS symlinks 0755.
- **GUI/input:** right Alt/Ctrl, E0 keys, F-keys and keypad host-identical
  (46 tuples). NSColorSpace: `NSCustomColorSpace` per SDK,
  `availableColorSpacesWithModel:`, ICC facts (182 host facts).
- **Libraries:** CommonCrypto 96/223 `_CC*` (HMAC SPIs, RC4, KDF, RSA public
  side); dyld `mach-o/utils.h` family; export gap 4188.
- **Userland:** `md5` 14/14, shasum sweep, mandoc UTF-8 typography = host.
- **Specs (clean room):** responsibility, libcache hash, private XPC,
  xpc event publisher, SkyLight missing-1 re-probe + `SLPS*`; new formats:
  `nib-archive`, `nib-appkit-keys`, `coreui-car`, `icns`, `loctable`,
  `app-bundle-survey`.

## Sprint 10 (merged 2026-11-27)
8 D lanes + 4 host-only RE lanes, no conflicts, 66/69 gates first pass;
A2 expectation fixed per host, C7 flaky in parallel. `coord/s10-MERGED`.

## Open defects / decisions (priority order)
1. `SLSStatusBarGetRequiredSpace` returns a copied host constant; the host
   value depends on host state (IMPL1-sls line 61 FAIL). RE request M10-1.
2. `hw.ncpu=1` with 4 ACPI CPUs: `max_cpus` is 1; setter in binary-only
   AppleAPIC (D0 s11 step 1).
3. `X4-build-commoncrypto.sh` links products into the source dir.
4. `w3-build.sh` export block; `B3-build-mandoc.sh` stale `config.h` check.
5. CommonCrypto RSA private/EC/DH missing; RSA fuzz only 20 cases.
6. No Xcode on the host: `Assets.car` gaps needing `actool` stay open.

## Gotchas (each cost hours)
- Kernel-only rebuild: `bmake -f tools/kbuild-safe.mk kseq`.
- Never run `bmake world`/`Libraries`/`Kernel` in a worktree (rebuilds LLVM).
- bmake does not rebuild on header or CFLAGS changes: delete the component's
  objects (objc4 after `NSObject.h`, hfs after flags).
- Build products in a **source** dir (e.g. from a helper run in the main
  tree) are found via `.PATH` and break `world` links: delete them.
- Gate scripts must work from both the main tree and `wt/<ID>/ravynos`.
- Phase timing: boots on an idle host run under `taskpolicy -b` (E-cores,
  ~6x slower on the M4); timed boots must use `--fast`.
- A library staged into `SYSROOT_DIR` by two components: last writer wins
  (CoreText vs Apple libiconv/liblzma, s8). Check `otool -L` versions.
- Never parallel-gate while another gate writes into the sysroot: the image
  stamp changes and drops savevm snapshots (C7 checkpoint). Probes go to
  `/usr/local/bin`, never Apple paths.
- Fuzz clean-room crypto against the host with chunked input; vectors miss it.
- zsh does not word-split `$var`: use `eval` or a sh script for command lists.
- Boot: `tools/xnu-boot.sh [--boot-args -s] --serial-input F --out out/X`;
  `tools/tests/Y4-regfloor.sh` runs the regression floor.

## Next steps (sprint 11: one milestone per lane, two relay legs)
D0 RE facts · D1 compiled nibs load · D2 `Assets.car` images · D3 USB black
box + SMP · D4 RSA/EC/DH · D5 host-built binaries run · D6 CG pixel parity ·
D7 40-tool userland parity. Lane files: `coord/s11/`.

## Pointers
`Docs/DarwinBoot.md` · `Docs/ErrorReporting.md` ·
`Docs/archive/DarwinBoot-log.md` · `Docs/PROGRESS-archive.md` (sprint 4-7 detail).
