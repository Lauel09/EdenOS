# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-26, after sprint 8 merge)
- **Build:** merged `bmake -j6 world` PASS; `run-tests.sh` ALL PASSED. After
  world also run `w4-build-skylight.sh`, `A8-build-cf.sh`, `w1-build-ws.sh`,
  `w1-build-appkit.sh`, `bmake windowserver-app`, `A1-build-demo.sh`,
  `X4-build-commoncrypto.sh` (`coord/s8/merge-build.sh`).
- **Boot:** qcow2 + snapshot is the default (`--raw` opts out); savevm
  checkpoints (`--checkpoint`/`--from-checkpoint`). Floor PASS incl. phase
  gate (21 s to `BSD root:`, 26 s to `login:`).
- **GUI:** **M5-3 real Cocoa app PASS** (standard NSColors = SDK fixed values).
  AppKit loads `.clr` catalogs; scroll + cursor-over-window gates PASS.
  SkyLight ABI matches Apple per `Docs/specs/skylight-abi-audit.md`.
- **Libraries:** Apple Citrus `libiconv.2` (v7), `libxml2.2`, bzip2 1.0.8,
  liblzma 5.4.3 (v6.3); libarchive links them (shims gone except
  CommonCrypto). CommonCrypto clean-room: random, HMAC, PBKDF2, CCCrypt.
  libquarantine: all 49 exports (clean-room spec). featureflags; dyld
  `dyld_process_snapshot_*`. Export gap 4456 -> 4346.
- **Foundation/locale:** `NSTemporaryDirectory` via confstr; parity 71/71.
  `en_US.UTF-8` data staged (behaviour 4/21 fields = host).

## Sprint 8 (merged 2026-11-24, gates 2026-11-26)
C0-C8, C10 + RE specs + IMPL1 merged, no conflicts; C9 (xkb) abandoned at the
cap (WIP in `coord/s8/C9-wip/`). All gates PASS after merge fixes. Clean-room
RE pair: specs in `Docs/specs/`, log in `coord/RE-LOG.md`. `coord/s8-MERGED`.

## Open defects / decisions (priority order)
1. Locale behaviour parity: apply/finish C8 `setlocale` patch (4/21 fields).
2. libxkbcommon real build + WSInput keymaps (resume `coord/s8/C9-wip/`).
3. NSColor: return sRGB / genericGamma22 color-space objects (values done).
4. libarchive CommonCrypto shim: switch to the clean-room CommonCrypto.
5. SkyLight: spec §4 uncertain rows and §5 unaudited functions; RE more.
6. `A3-cursor-probe` segfaults after `A3CURSOR-BEGIN` (pre-existing).
7. Stage `usr/share/i18n` for Citrus data paths (C2 request).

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
- zsh does not word-split `$var`: use `eval` or a sh script for command lists.
- Boot: `tools/xnu-boot.sh [--boot-args -s] --serial-input F --out out/X`;
  `tools/tests/Y4-regfloor.sh` runs the regression floor.

## Next steps
1. M5-3 compositing (defect 1), then the real Cocoa app end to end.
2. Port CommonCrypto/libxml2/iconv and upgrade bzip2/liblzma; drop shims.
3. Drop the NSColor fallback; Foundation temp dir via `confstr`.
4. Make `--qcow2 --snapshot` the default; phase gate in CI.

## Pointers
`Docs/DarwinBoot.md` · `Docs/ErrorReporting.md` ·
`Docs/archive/DarwinBoot-log.md` · `Docs/PROGRESS-archive.md` (sprint 4-7 detail).
