# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-27, after sprint 11 merge)
- **Build:** merged `bmake -j6 world` PASS after AppKit SRCS fix (D1/D2
  sources were helper-only); `run-tests.sh` ALL PASSED. `coord/s11/merge-build.sh`.
- **Boot:** floor PASS. `L1-laptop` PASS (USB image to `login:`, 4 CPUs
  reported, no-serial GUI). Loader black box: `\ravyn\loader.log` on the ESP
  (`D3-blackbox` PASS). First real-laptop stick written from this tree.
- **Kernel:** `hw.ncpu=4` from MADT (ACPICPU glue). AP bring-up reverted at
  merge (`81f0d36203`): with 4 APs, notifyd crash-loops before getty.
  IOACPIFamily: `getACPITableData`, RSDP/XSDT checksums (D6).
- **GUI:** compiled nibs load from host `.nib` (D1, 4 gates + fuzz);
  `Assets.car` + `.icns` images at host pixel parity (D2).
- **Libraries:** CommonCrypto RSA full, EC P-256/384/521, DH, `CCBigNum*`;
  products in `.OBJDIR` (D4). 62 unmodified host-built binaries match host (D5).
- **Userland:** 61-tool strict parity gate PASS (D7).
- **Specs:** SkyLight tier 2, CoreUI catalog gaps, nib version tags, M10-1.

## Sprint 11 (merged 2026-11-27)
8 relay lanes + P1 study, no conflicts; 72/78 gates PASS. `coord/s11-MERGED`.

## Open defects / decisions (priority order)
1. notifyd crash/respawn loop in multi-user with 4 APs online; blocks the
   AP bring-up commit (re-apply `5d6c00eaff` after the fix).
2. No guest `/dev/disk*` under `rd=md0`: kernel log cannot reach the stick.
3. `D3-ncpu-gate` FAIL post-merge ("probe never completed"); L1 shows ncpu=4.
4. `SLSStatusBarGetRequiredSpace` host-state dependent (IMPL1-sls line 61).
5. D2 KPI gates hard-code paths outside the tree; `kextstat` gate hangs.
6. `D1-nibgraph.host.txt`: host top-level object order not stable.
7. Kernel crypto clean room (corecrypto steps 2-4); no Xcode for `actool`.

## Gotchas (each cost hours)
- Kernel-only rebuild: see the commands in `Kernel/AGENTS.md`.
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

## Next steps (sprint 12, core first)
Bare-metal stick results (loader.log) · notifyd SMP fix + AP bring-up ·
guest disk nodes · kernel crypto clean room · Catalina-era KPI parity.
Launcher must start each session inside its worktree.

## Pointers
`Docs/DarwinBoot.md` · `Docs/ErrorReporting.md` ·
`Docs/archive/DarwinBoot-log.md` · `Docs/PROGRESS-archive.md` (sprint 4-7 detail).
