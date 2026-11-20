# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-20, after sprint 1 merge)
- **Build:** `bmake world` builds toolchain, XNU+kexts, Libsystem, dyld, ICU,
  CoreFoundation, Foundation, Onyx2D, CoreGraphics, OpenGL(stub), CoreText,
  CoreData, QuartzCore, AppKit, BSD userland; `bmake zsh` cross-builds `/bin/zsh`.
  GL/CGL and `CGSOrderedWindowNumbers` are allowed undefined *by name*.
- **Boot:** single-user (`-s`) works through D12; D15 non-`-s` passes fsck/mount;
  multi-user getty/login reaches zsh (`ZSH-MU-VERIFIED`, out/final-zsh2).
- **Graphics:** `/dev/fb` (GOP 1280x800) maps; AppKit loads (`D16-APPKIT-OK`).
  **Draw proven:** `tools/tests/drawshot.sh` boots `-s`, runs `d14drawtest`,
  screendumps at `D14-DRAW-FB-OK`, and `fbcheck --expect` passes on the red
  rect + blue background (out/drawshot-1: 99.99% non-black, `DRAW-EXIT=0`).
  A `RV_DRAW_PROOF` magenta rect + `D16WS-DRAW-OK` marker is staged in
  WindowServer for a future compositor-specific assertion.
- **Input:** kernel `/dev/input/event0-1` evdev driver added (identity/capability
  ioctls, no synthetic events), wired into MASTER/conf.files; guest `ls /dev/input`
  lists both (out/verify-1). libevdev/libinput/quirks source fixes rebuilt into
  WindowServer.app.

## Open defects (priority order)
1. **Compositor pixels unproven.** WindowServer SIGBUS is FIXED (W1: 525 KiB
   stack frame on the 512 KiB service thread; buffers moved to heap). Merged
   tree: WS alive >70 s under launchd, 0 SIGBUS (out/merge-ws). Next: run
   `wsdrawshot.sh` (`D16WS-DRAW-OK` + magenta readback) and `w1-appkitwin`.
2. **Input:** PS/2 -> evdev works (W2) but the console keyboard owns IRQ1, so
   QMP keys never reach evdev; needs per-vector IRQs in `pe_interrupt.c`.
   Apple-faithful IOHIDFamily plan: `Docs/PROGRESS-archive.md` sprint 1.
3. 133 lazy symaudit gaps (`tools/abidiff.py` tracks Apple exports); plist
   reader parse error; launchd.db and swap-file dirs missing; `fonts.conf` staged; getty spawn `assertion failed 0x16`.

## Gotchas (each cost hours)
- Kernel-only rebuild: `bmake -f tools/kbuild-safe.mk kseq` (no installhdrs/SDK
  sync); regenerate `kbuild-safe.sh` if Kernel/Makefile changes.
- Never run `bmake Kernel`/`darwin-gate.sh` casually, or edit
  `Developer/ravynOS.sdk`: it re-syncs seed headers over Libsystem's and breaks
  all compiles; recover with `bmake Libraries`, check `#include <grp.h>`.
- Boot audit rejects `usr/local/bin/crashp2dyld` (deliberate missing dylib):
  xnu-boot moves it aside for staging, restores after.
- `SUBDIR=<dir>` as an *env var* leaks into child makes: sub-Makefiles need
  `SUBDIR =`. Link frameworks with `-F${SYSROOT_DIR}/System/Library/Frameworks`
  first; never `-undefined dynamic_lookup`.
- `--stop-on` must not match the echoed command line; check exit markers.
- Run `xnu-boot.sh` via its `/bin/sh` shebang, not `$SHELL` (zsh breaks its
  word splitting of the audit roots).

## Next steps
1. Compositor draw: `wsdrawshot.sh`, then `w1-appkitwin` (first NSWindow).
2. Per-vector IRQs so `w2-inputgate.sh` passes; wire `w2-keymap.h` kVK codes
   into `NSEvent.keyCode`. 3. Clean boot: stage launchd.db and /private/var/vm,
   fix the plist reader, tighten `w5-cleanboot.allow`. 4. G1: SkyLight/CGS
   boundary measured by `abidiff.py`.

## Handoff — sprint 1 merged (2026-11-20)
W1–W5 merged (details: `Docs/PROGRESS-archive.md`). Merged kernel builds
(`kseq`), `run-tests.sh` passes, multi-user boot reaches zsh with WindowServer
alive. Libsystem was not rebuilt after W4's corecrypto change: run
`bmake Libraries` before trusting symaudit counts.

## Key commands
- Build: `bmake world` / `tools/macbuild.sh --target-arch x86_64`; kernel-only:
  `bmake -f tools/kbuild-safe.mk kseq`
- Kernel stacks: `--gdbstub`, then `tools/kstacks.py` (see its header)
- Multi-user boot: add `--serial-expect 'login: '` to `tools/xnu-boot.sh`
- Boot: `tools/xnu-boot.sh [--boot-args -s] --serial-input F --test-job P --out out/X`
- Draw proof: `--screendump out/X/draw.ppm@D16WS-DRAW-OK`; then `tools/fbcheck.py`
- Audit: `python3 -I tools/symaudit.py ../build/sysroot ROOT...`

## Pointers
`Docs/DarwinBoot.md` (rules, gates) · `Docs/ErrorReporting.md` (error-reporting
design) · `Docs/PostD7Plan.md` (risk register) · `Docs/archive/DarwinBoot-log.md`
(full run logs) · `Docs/PROGRESS-archive.md` (history, old handoffs).
