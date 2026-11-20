# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-19)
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
1. **WindowServer SIGBUS:** dies after `fb geometry` in the mach-service pthread
   while dispatching an RPC (out/wscrumb-1..6). The kernel amplifier (unprobed
   frame walk in `task.c`) is fixed with `copyinmap()`: no more panic, boot
   DEGRADED (out/wsfix-1, out/wsfinal). An autorelease pool was added to both
   service threads; the userland fault persists, blocking compositor draw.
   `fp_drop`/evdev are not involved (out/wscontrol, out/wsold-1).
2. **Input fidelity:** evdev reports capabilities only; no real QEMU/PS-2 event
   source, so libinput sees devices but no motion/keys. TIOCSCTTY/CONS_MOUSECTL
   ENOTTY logged only.
3. 155 lazy symaudit gaps; `fonts.conf` staged; getty spawn `assertion failed 0x16`.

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
1. Finish the WindowServer userland SIGBUS (breadcrumbs staged in
   `-init`/`main`/`run`; kernel amplifier in `task.c` already fixed and verified)
   and remove the breadcrumbs. 2. Prove input with `inputgate.sh` (QMP ->
   i8042 -> evdev) and `evdevtest`. 3. Prove compositor pixels with
   `wsdrawshot.sh` once WS survives. 4. Close M2: `bootcheck --profile real`
   loads the kernel + kexts; finish the login gate with `reallogin.sh`.

## Handoff — zsh login, fb-exit fix, evdev (2026-11-19)
zsh login shell, logging tags, 64 MiB HFS margin, standalone launchctl flags
landed. `symaudit.py` ignores names with no dyld fixup. `kstacks.py` traced
d14fbtest's close() hang to a missing `fp_drop()` in `kern_mman.c`; fixed
(`D14FB-EXIT=0`). Added `evdev.c`, `ps2.c`, the WindowServer draw marker and
`wsdrawshot.sh`. `drawshot.sh` proves low-level fb pixels; WindowServer still
SIGBUSes (isolated next). Kernel user-frame walk in `task.c` now uses
`copyinmap()` so a user crash no longer panics the kernel.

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
