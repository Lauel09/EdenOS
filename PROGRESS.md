# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-21, after sprint 3 merge)
- **Build:** `bmake -j6 world` passes on the merged tree (out/s3merge-world6);
  `run-tests.sh` ALL PASSED. Seed/ordering/-j fixes (2026-11-20) plus sprint-3
  Apple ports built without -Werror (as Apple does), usr.bin `c99` -> `gnu17`.
- **Boot:** `-s` and multi-user login to zsh; Apple `fsck_hfs` clean; loopback
  networking, CommonCrypto, swap on a writable volume (sprint 3, X4).
- **Graphics:** AppKit windows composite with Aqua title-bar art; two-process
  stacking; `w1-check-appkitwin.sh` PASS on merged tree (out/s3g-appkitwin2).
- **Input:** QMP keys/mouse -> i8042 -> evdev -> libinput -> WS. **Cursor
  moves** (`w2-cursorgate.sh` PASS, out/s3g-cursor); console typing without
  duplicate keys (`w2-consolegate.sh` PASS, out/s3g-console).
- **Userland:** Apple file_cmds/text_cmds ports (wc, tr, awk, stat, du, ...);
  host parity 33/38 on the merged tree (out/W3-s3g2).
- **SkyLight:** ~50 CGS/SLS entry points + display services; host probes match.
- **Foundation:** host parity 44/60 (strings good; dates/numbers weak).
- Merged-tree gates: drawshot, wsdrawshot, mulogin, appkitwin, cursor, console PASS.

## Open defects (priority order)
1. `CGFloat` is `float`; Apple uses `double` on 64-bit (breaks real-app ABI).
2. Titled windows crash AppKit; `WSDisplay._ID` unset (`CGMainDisplayID` garbage).
3. Clicks/keys don't reach apps yet; windows can't be dragged/closed.
4. Parity DIFFs: `gzcat` regressed under `world`, `mkfifo` EOPNOTSUPP, hostname
   empty, `uname -a`/sed-i harness normalization.
5. Foundation dates/numbers (ICU patterns); 133 lazy symaudit gaps.

## Gotchas (each cost hours)
- Kernel-only rebuild: `bmake -f tools/kbuild-safe.mk kseq`.
- The SDK seed (`Developer/ravynOS.sdk`) only fills in missing headers; after
  editing a seed header, delete it from the built SDK so it is re-seeded. Never
  run `bmake world`/`Libraries`/`Kernel` in a worktree (rebuilds LLVM).
- `SUBDIR=<dir>` as an env var leaks into child makes; link frameworks with
  `-F${SYSROOT_DIR}/System/Library/Frameworks` first; never `-undefined dynamic_lookup`.
- `--stop-on` must not match the echoed command line; check exit markers.
- Under worker load pass `--secs 600+`; bootslots are shared. Gate scripts find
  `coord/` with `tools/find-rt.sh` (works from main tree and worktrees).
- Cloned builds key objdirs by the original source path; `hfs_encodings.kext`
  fallback fixed in xnu-boot.sh (commit 3ba73e7cc9).

## Next steps
Sprint 4 (Y0-Y9, `coord/s4/`): CGFloat=double, usable windows, input into apps,
SkyLight 3, Foundation 2, userland 3, services, kernel/libSystem parity,
pipeline health, and running unmodified host-built Mac binaries (M5).

## Key commands
- Build: `bmake world` / kernel-only `bmake -f tools/kbuild-safe.mk kseq`
- Boot: `tools/xnu-boot.sh [--boot-args -s] --serial-input F --test-job P --out out/X`
- Gates: `tools/tests/w1-{check-appkitwin,check-stack,regfloor}.sh`,
  `w3-cmdparity.sh`, `w4-cgs-probe.sh`, `w5-cleanboot.sh`
- Audit: `python3 -I tools/symaudit.py ../build/sysroot ROOT...`

## Pointers
`Docs/DarwinBoot.md` · `Docs/ErrorReporting.md` · `Docs/PostD7Plan.md` ·
`Docs/archive/DarwinBoot-log.md` · `Docs/PROGRESS-archive.md` (sprint 2 detail).
