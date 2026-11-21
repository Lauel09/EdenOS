# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-21, after sprint 4 merge)
- **Build:** merged `bmake -j6 world` PASS; `run-tests.sh` ALL TESTS PASSED;
  WindowServer, AppKit and `w1-appkitwin` rebuilt. CommonCrypto clients built
  with `MK_WERROR=no` (Apple builds without -Werror).
- **Boot:** `-s` and multi-user login to zsh; fsck_hfs clean; loopback,
  CommonCrypto, swap; merged regression floor (drawshot, wsdrawshot, mu-login)
  PASS.
- **Windows (Y0):** titled window/signpost fixes, system-font title text,
  close/key/main/move/resize operations all gated PASS; `WSDisplay._ID` set,
  `CGMainDisplayID` stable.
- **Input (Y1):** kVK keyCodes, mouse clicks with correct `locationInWindow`,
  CGEvent public surface 17/17 host lines.
- **SkyLight/CoreGraphics (Y2):** `CGFloat=double` on LP64 (14/14 probe),
  region/title/spaces APIs, SkyLight 50→95 exports. **Merger must rebuild
  SkyLight (`w4-build-skylight.sh`); world does not.**
- **Foundation (Y3):** parity 44/60 → 56/60; new 30-row probe 29/30
  (notifications/KVO, URL/bundle, task/process, errors).
- **Userland (Y4):** gzcat fix (gzip `.PHONY`), harness normalization,
  CommonCrypto `md5`/`shasum`/`sort`, Apple `kill -l`/`ps aux` formats, `ed`;
  digest/process gate 13/13 PASS.
- **Services (Y5):** launchctl GETJOB parity, LaunchAgents, syslog/logger,
  notifyd. **Kernel (Y6):** sysctl 56/56, libproc, limits/time probes.
  **LibSystem (Y7):** lazy-gap triage 0 disallowed, os_log/signpost ABI fix,
  libdispatch/libmalloc probes, unmodified host binary runs in guest.
  **Pipeline (Y8):** floor 4/4, boot-flake fix, seed audit, real-image GUI.
  **Real apps (Y9):** host-built Mach-O binaries run in the guest.

## Open defects (priority order)
1. Post-merge `w1-check-appkitwin` green-pixel check FAILS: the app creates a
   window (`W1-APPKIT-WIN-OK`, exit 0) but only ~112 green pixels appear versus
   60112 on Y0's branch. Likely a `CGFloat` ABI/rebuild interaction between
   Y0's window geometry and Y2's CoreGraphics change; needs design judgement.
2. `mkfifo` returns EOPNOTSUPP (HFS `mknod` has no FIFO support) — request to Y6.
3. `hostname` prints empty (kernel hostname never initialized at boot) —
   request to Y5/Y6.
4. Foundation 4/60 parity gap; 126 lazy symaudit gaps are all allowed.

## Gotchas (each cost hours)
- Kernel-only rebuild: `bmake -f tools/kbuild-safe.mk kseq`.
- Never run `bmake world`/`Libraries`/`Kernel` in a worktree (rebuilds LLVM).
- `SUBDIR=<dir>` leaks into child makes; link frameworks with
  `-F${SYSROOT_DIR}/System/Library/Frameworks` first.
- The cmdparity harness uses a 2-line marker protocol; a 51-row table overruns
  the guest tty under load — split long tables.
- Boot: `tools/xnu-boot.sh [--boot-args -s] --serial-input F --out out/X`;
  `tools/tests/Y4-regfloor.sh` runs the three regression-floor boots.

## Next steps
Fix the post-merge appkitwin green-pixel regression; add HFS FIFO and boot
hostname; re-run the 38-row userland table for 38/38; port pgrep/pkill and
bsdtar.

## Pointers
`Docs/DarwinBoot.md` · `Docs/ErrorReporting.md` ·
`Docs/archive/DarwinBoot-log.md` · `Docs/PROGRESS-archive.md` (sprint 4 detail).
