# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-23, after sprint 7 merge)
- **Build:** merged `bmake -j6 world` PASS; `run-tests.sh` ALL PASSED. After
  world also run `w4-build-skylight.sh`, `A8-build-cf.sh`, `w1-build-ws.sh`,
  `w1-build-appkit.sh`, `bmake windowserver-app`, `A1-build-demo.sh`.
- **Boot:** `-s` and multi-user login; floor PASS. Optional `--qcow2`
  `--snapshot` boots never mutate the base image. `B4-phase-gate.sh` flags a
  >20% regression (now 21 s to `BSD root:`, 26 s to `login:`). root.img holds
  `System/Library/Colors` and `usr/share/man`.
- **ObjC ABI:** libobjc `NSObject` is isa-only (8 bytes, = host); Foundation
  no longer writes a CF header into plain objects; CF-bridged `NSCFString`
  carries it in its own layout. Apple-clang `A1-cocoa-min4` (ARC and non-ARC)
  runs. Foundation parity 71/71.
- **Desktop/GUI:** cursor + desktop; A1-Demo menu bar and controls; Cmd+Q.
  AppKit routes `NSScrollWheel` to views with SDK 10.7 scroll API; SLS cursor
  hide/show/warp/location reach WS; background apps may hide the cursor (host).
- **Userland:** `/usr/bin/tar` is Apple's libarchive 3.7.4 bsdtar
  (`/usr/lib/libarchive.2.dylib`, 181 exports = SDK); `man` uses real mandoc
  1.14.6. Parity table 38/38.
- **Libsystem:** `confstr` DIR/TEMP/CACHE via Apple Libc dirhelper
  (`/var/folders/XX/<hash>/{0,T,C}/`, 0700); export gap 4445; `os_log` real.
- **Kernel/Services/Foundation:** unchanged from sprint 6 (FIFO, 538/539,
  kqueue parity; launchd host/osversion, WatchPaths; binary keyed archives).

## Sprint 7 (merged 2026-11-23)
B1–B5 all DONE despite a power cut mid-sprint (B1/B2 resumed). No conflicts;
14 gates PASS on the merged tree. Details in the archive.

## Open defects / decisions (priority order)
1. **M5-3 real Cocoa app:** launches and makes its window now, but green
   NSView pixels are absent at `Y9APP-WINDOW-OK` (`A1-gate34.sh`, dominant
   `#1a2942`): AppKit/SkyLight compositing.
2. libarchive compat shims (`contrib/libarchive/compat/`) stand in for
   CommonCrypto, libxml2, iconv; bzip2 1.0.6 / liblzma 5.8.3 differ from
   Apple's 1.0.8 / 5.4.3 (version strings are shimmed).
3. AppKit still has the in-process NSColor fallback; Colors are now staged.
4. libxkbcommon is an SDK stub; WSInput uses its own tables.
5. Foundation `NSPlatform_posix.m` hardcodes `/tmp` for temporaryDirectory;
   use `confstr` now.
6. Top export gaps: `__os_feature_enabled_impl`, `__qtn_file_*`; dyld
   `dyld_process_snapshot_*` SPIs.

## Gotchas (each cost hours)
- Kernel-only rebuild: `bmake -f tools/kbuild-safe.mk kseq`.
- Never run `bmake world`/`Libraries`/`Kernel` in a worktree (rebuilds LLVM).
- bmake does not rebuild on header or CFLAGS changes: delete the component's
  objects (objc4 after `NSObject.h`, hfs after flags).
- Build products in a **source** dir (e.g. from a helper run in the main
  tree) are found via `.PATH` and break `world` links: delete them.
- Gate scripts must work from both the main tree and `wt/<ID>/ravynos`.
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
