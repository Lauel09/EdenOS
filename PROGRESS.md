# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-22, after sprint 6 merge)
- **Build:** merged `bmake -j6 world` PASS; `run-tests.sh` ALL PASSED. After
  world the merger must also run `w4-build-skylight.sh`, **`A8-build-cf.sh`**
  (CF re-exports NSArray/NSDictionary; world cannot), `w1-build-ws.sh`,
  `w1-build-appkit.sh`, `bmake windowserver-app`, `A1-build-demo.sh`.
- **Boot:** `-s` and multi-user login; regression floor PASS. root.img is now
  **reused by default** when a metadata stamp of every staged input is
  unchanged (`--no-reuse-image` forces a rebuild); `xnu-boot.sh` writes
  `$OUT/phase.table`; `--quick-input` cuts serial gaps (floor 232 s → 190 s).
- **Desktop/GUI:** visible arrow cursor (procedural, black + white outline) on
  a dark blue-gray desktop; CG cursor hide/warp/show reach WS. Green-pixel
  appkitwin gate PASS (69981 px). Long-running `A1-Demo` (menu bar, 7 controls)
  stays up 60 s; Cmd+Q quits it (NSMenuItem default Command mask).
- **Input:** keys reach the focused app with Apple keyCodes and all four
  modifier flags; PS/2 IntelliMouse wheel → `NSScrollWheel` at WS/CGEvent.
- **Graphics:** CGFloat↔O2Float arrays converted at the Onyx2D boundary;
  PNG alpha/JPEG encode fixed; CGGradient creation; SkyLight missing 1969.
- **Kernel:** FIFO in hfs.kext, syscalls 538/539, kqueue host parity.
- **Libsystem:** `os_log` is a real os_object, lines land in system.log;
  built-in UTF-8 locale (11/11 host); export gap 4449.
- **Services:** launchd sets hostname/osversion at PID 1; per-user
  `/var/folders` + TMPDIR; `WatchPaths`/`QueueDirectories`.
- **Foundation:** parity 71/71; binary keyed archives; host CF-only binaries run.
- **Userland:** 38/38 parity table; `/usr/bin/tar`, `man`, `logger`, `notifyutil`.

## Sprint 6 (merged 2026-11-22)
A0-A9 all DONE in 2 h, no conflicts, every claimed gate re-run PASS on the
merged tree (list in the archive). Merge fixes: two gate helpers only worked
from a `wt/<ID>` worktree.

## Open defects / decisions (priority order)
1. **Cocoa app (M5-3) blocked:** Apple-clang-built apps SIGSEGV
   (`CR2=0x500`) in `objc_retain` from a synthesized `strong` property setter;
   the same source built with the ravyn toolchain works. Likely libobjc
   non-fragile ivar / property ABI. Repro `tools/tests/A1-cocoa-min4.m`.
2. **Fidelity call:** A9's `tar` and `mandoc` are ravyn-written minimal tools,
   not ports of Apple's libarchive bsdtar / mandoc (both open source).
3. App-level scroll: AppKit `NSApplication.m` lacks `case NSScrollWheel`
   (WS delivers type 22).
4. libxkbcommon is an SDK stub; WSInput uses its own tables.
5. SLS cursor functions are stubs; WS restricts cursor hide/show to the
   frontmost app (host allows the probe).
6. `confstr` DIR/CACHE empty (no dirhelper); boot root.img lacks
   `usr/share/man`, `System/Library/Colors`.
7. Snapshot boot needs a qcow2 root image.

## Gotchas (each cost hours)
- Kernel-only rebuild: `bmake -f tools/kbuild-safe.mk kseq`.
- Never run `bmake world`/`Libraries`/`Kernel` in a worktree (rebuilds LLVM).
- bmake does not rebuild on CFLAGS changes: delete stale objects (hfs).
- Gate scripts must work from both the main tree and `wt/<ID>/ravynos`.
- zsh does not word-split `$var`: use `eval` or a sh script for command lists.
- Boot: `tools/xnu-boot.sh [--boot-args -s] --serial-input F --out out/X`;
  `tools/tests/Y4-regfloor.sh` runs the regression floor.

## Next steps
1. libobjc ABI fix for Apple-clang apps (defect 1), then the real Cocoa app.
2. Decide defect 2 (port libarchive bsdtar / mandoc vs keep).
3. AppKit scroll + real libxkbcommon; stage man pages and color lists.
4. qcow2 root image + snapshot boot; phase table in CI.

## Pointers
`Docs/DarwinBoot.md` · `Docs/ErrorReporting.md` ·
`Docs/archive/DarwinBoot-log.md` · `Docs/PROGRESS-archive.md` (sprint 4-6 detail).
