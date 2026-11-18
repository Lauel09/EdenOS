# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-18)
- **Build:** `bmake world` builds toolchain, XNU+kexts, Libsystem, dyld, ICU,
  CoreFoundation, Foundation, Onyx2D, CoreGraphics, OpenGL(stub), CoreText
  (+fontconfig), CoreData, QuartzCore, AppKit, BSD userland. GL/CGL and
  `CGSOrderedWindowNumbers` are allowed undefined *by name*.
- **Boot:** single-user (`-s`) works through D12 (launchctl, syslogd, notifyd, XPC,
  Foundation). D15: non-`-s` boot passes fsck/mount, syslogd/notifyd up.
  Error P1: `Job X crashed: SIGSEGV` line on console + system.log; dyld load
  errors and malformed-plist errors reach the console.
- **Console fix** `e875942a9a` (launchd re-arms NOTE_REVOKE on /dev/console);
  gate `org.ravyn.cn.plist` (`CN-REPORT-2`) **not yet boot-verified**.
- **Graphics:** `/dev/fb` (GOP 1280x800) maps; `d14drawtest` draws via
  CoreGraphics; AppKit loads (`D16-APPKIT-OK`); WindowServer builds
  (`windowserver`, `windowserver-app` bundle), checks in, maps fb, stays alive.
  **Not proven that it draws.**

## Open defects (priority order)
1. **No working multi-user login**: no getty/login job; in non-`-s` boots
   `--serial-input` times out (no `#` prompt). Gate: boot without `-s` reaches
   `login:`, root login gives a shell, `/` rw, syslogd/notifyd up, 60 s stable.
2. **Process exit hangs when `/dev/fb` is mapped** (`d14fbtest`, `d14drawtest`
   print OK then never return). Suspect device-pager teardown of the private-page
   object in `fbdev_mmap` (`Kernel/xnu/bsd/dev/fbdev.c`). Use `--gdbstub` +
   `tools/kstacks.py`. Blocks pixel-readback proof (`tools/tests/d16fbprobe.c`).
3. **libinput sees no devices**: libudev stub monitor fd is -1; no
   `/dev/input/event*`, no PS/2 mouse driver; libevdev `_IOC_READ`=2 must be
   `IOC_OUT`. Plan: `bsd/dev/evdev.c` + udev stub entries. `quirks.c` Darwin DMI
   fix is untested (rebuild WindowServer).
4. 155 lazy symaudit gaps; `fonts.conf` not staged in guest; TIOCSCTTY /
   CONS_MOUSECTL return ENOTTY on `/dev/vtty*` (logged only).

## Gotchas (each cost hours)
- **Never run `bmake Kernel`/`darwin-gate.sh` casually, or edit
  `Developer/ravynOS.sdk`**: it re-syncs seed headers over Libsystem's and breaks
  all compiles; recover with `bmake Libraries`, check `#include <grp.h>`.
- Boot audit rejects `usr/local/bin/crashp2dyld` (deliberate missing dylib):
  move it aside for the staging step, restore after.
- `SUBDIR=<dir>` as an *env var* leaks into child makes: sub-Makefiles need
  `SUBDIR =`. Link frameworks with `-F${SYSROOT_DIR}/System/Library/Frameworks`
  first (Apple stub `.tbd`s bind wrong); never `-undefined dynamic_lookup`.
- `--stop-on` must not match the echoed command line; check exit markers.
- Guest has no `wc`, `grep`, `ps`-class helpers beyond BSD/bin builds.

## Next steps
1. Multi-user boot to login (defect 1). 2. fb exit hang (2). 3. evdev input (3),
then WindowServer draw proof and WindowServer-in-launchd gate.

## Key commands
- Build: `bmake world` / `tools/macbuild.sh --target-arch x86_64`
- One component: `MAKESYSPATH=$PWD/BSD/share/mk SUBDIR=<dir> bmake all`
- Boot: `tools/xnu-boot.sh [--boot-args -s] --serial-input F --test-job P --out out/X`
- Audit: `python3 -I tools/symaudit.py ../build/sysroot ROOT...`

## Pointers
`Docs/DarwinBoot.md` (rules, gates) · `Docs/ErrorReporting.md` (error-reporting
design) · `Docs/PostD7Plan.md` (risk register) · `Docs/archive/DarwinBoot-log.md`
(full run logs) · `Docs/PROGRESS-archive.md` (history, old handoffs).
