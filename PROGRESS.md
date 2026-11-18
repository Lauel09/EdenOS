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
- **Multi-user login (2026-11-18):** a non-`-s` boot reaches getty on
  `/dev/console`, root logs in, `/` is read-write, and the console survives
  `launchctl.System` exiting. See the handoff below.
- **Graphics:** `/dev/fb` (GOP 1280x800) maps; `d14drawtest` draws via
  CoreGraphics; AppKit loads (`D16-APPKIT-OK`); WindowServer builds
  (`windowserver`, `windowserver-app` bundle), checks in, maps fb, stays alive.
  **Not proven that it draws.**

## Open defects (priority order)
1. **Process exit hangs when `/dev/fb` is mapped** (`d14fbtest`, `d14drawtest`
   print OK then never return). Suspect device-pager teardown of the private-page
   object in `fbdev_mmap` (`Kernel/xnu/bsd/dev/fbdev.c`). Use `--gdbstub` +
   `tools/kstacks.py`. Blocks pixel-readback proof (`tools/tests/d16fbprobe.c`).
3. **libinput sees no devices**: libudev stub monitor fd is -1; no
   `/dev/input/event*`, no PS/2 mouse driver; libevdev `_IOC_READ`=2 must be
   `IOC_OUT`. Plan: `bsd/dev/evdev.c` + udev stub entries. `quirks.c` Darwin DMI
   fix is untested (rebuild WindowServer).
4. 155 lazy symaudit gaps; `fonts.conf` not staged in guest; TIOCSCTTY /
   CONS_MOUSECTL return ENOTTY on `/dev/vtty*` (logged only). launchd logs one
   `com.apple.getty: assertion failed ... 0x16` at spawn (getty still runs).

## Gotchas (each cost hours)
- Kernel-only rebuild (no installhdrs/SDK sync, ~20 s incremental):
  `bmake -f tools/kbuild-safe.mk kseq` (includes the top Makefile for its env).
  Regenerate `tools/kbuild-safe.sh` from `bmake -n Kernel` minus installhdrs if Kernel/Makefile changes.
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
1. fb exit hang (1). 2. evdev input (2), then WindowServer draw proof.
3. Vendor FreeBSD `login`+`login_cap`/PAM for utmp; remove the getty spawn
assertion.

## Handoff — multi-user login (2026-11-18)
Files: `BSD/libexec/getty/` (FreeBSD getty ported: libSystem `login_tty`,
local `cfmakesane`; `com.apple.getty.plist`), `BSD/usr.bin/login` (small BSD
login, no PAM/utmp), `BSD/etc/master.passwd` (root empty password),
`BSD/sbin/mount` (no-arg listing), `tools/xnu-boot.sh` (`--serial-expect`),
`BSD/Makefile` (`consolelogin`), kernel console fix.

Gate `out/mu-7` (`--serial-expect 'login: '`, jobs `org.ravyn.cn`+`org.ravyn.mu`):
```
CN-REPORT-1
login: root
CN-REPORT-2
MU-STAY-UP
MU-LATE-UP
MU-SHELL-LATE-56
```
`mount`: `/dev/disk0s1 on / (hfs, read-write)`; `ls /dev` lists `disk1s1`;
`launchctl list`: `10 - com.apple.getty`, `9 - com.apple.syslogd`, `11 -
com.apple.notifyd`, `- 0 com.apple.launchctl.System`. CN 30 s, MU 65/95 s,
login shell 100 s, no `crashed`/panic.

Root cause fixed: launchctl.System waits 60 s then exits as console session
leader; `VNOP_REVOKE` broke all console fds and devfs could not reopen it
(`getty: ttyname: Bad file descriptor`, `tcgetattr ... ENOTTY`). `kern_exit`
skips revoke for rdev (0,0); `open` no longer implies ctty for it.

## Key commands
- Build: `bmake world` / `tools/macbuild.sh --target-arch x86_64`
- One component: `MAKESYSPATH=$PWD/BSD/share/mk SUBDIR=<dir> bmake all`
- Multi-user boot: add `--serial-expect 'login: '` to `tools/xnu-boot.sh`
- Boot: `tools/xnu-boot.sh [--boot-args -s] --serial-input F --test-job P --out out/X`
- Audit: `python3 -I tools/symaudit.py ../build/sysroot ROOT...`

## Pointers
`Docs/DarwinBoot.md` (rules, gates) · `Docs/ErrorReporting.md` (error-reporting
design) · `Docs/PostD7Plan.md` (risk register) · `Docs/archive/DarwinBoot-log.md`
(full run logs) · `Docs/PROGRESS-archive.md` (history, old handoffs).
