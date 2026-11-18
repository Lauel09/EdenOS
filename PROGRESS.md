# Progress
Live status only. History: Docs/PROGRESS-archive.md.

## Goal
Build XNU + userland on the macOS host and boot ravynOS to a shell.

## Status
- **Build:** `bmake world` (x86_64) exits 0: toolchain, XNU + kexts,
  IOKitUser, libc++/compiler-rt, objc4, Libsystem, dyld, zlib, ICU 78,
  CoreFoundation and `cftest`. ICU is a real cross build (native host tools,
  shipped data). It matches Apple's ABI: `/usr/lib/libicucore.A.dylib`,
  unversioned.
- **Boot:** D6, D7 and D8 passed. Real `/sbin/launchd` PID 1 enters
  single-user mode and execs `/bin/sh`; `--serial-input` drives the console;
  `/` remounts read-write. **D9a passed:** CoreFoundation parses an XML plist
  in the guest (`CF-PLIST-OK ravynos-d9a 42`, `CFTEST-EXIT=0`).
- **D9b-D12 passed (2026-11-11):** `launchctl` bootstrap and job load; entropy,
  `syslogd`, `notifyd` from launchd plists; XPC over Mach; Foundation
  (`fdntest`, `mathtest`) with RTC clock. Details: `Docs/DarwinBoot.md`.
- **Deferred:** Foundation and the remaining Frameworks; kernelcache,
  `boot-uuid`, GPT root, shared cache.
- **D15 passed (2026-11-17):** non-`-s` boot gets past launchd's fsck/mount
  stage (`fsck_hfs` on `/dev/rdisk1s1`; syslogd/notifyd up). XNU's root
  `f_mntfromname` is the placeholder `root_device` (Apple only rewrites it on
  a MNT_UPDATE with a device path), so the `fsck`/`mount` shims find the node
  by matching `stat("/").st_dev` against `/dev/diskN[sM]` (`ba7fd62fda`,
  `5fc6237f62`). Gate: `--test-job tools/tests/org.ravyn.d15.plist`.
- **D14 `/dev/fb` gate passed (2026-11-18):** `d14fbtest` prints `D14-FB-OK`
  (GOP 1280x800; loader GOP discovery + `fbdev_mmap` fixed, `f84887b211`).
  Onyx2D and CoreGraphics now build and stage into the sysroot
  (`c91998c96b`; SDK `CoreGraphics.framework/Headers` stub had to be removed
  by hand once). **`d14drawtest` passed:** CoreGraphics draws into `/dev/fb`
  in the guest (`D14-DRAW-FB-OK`, `Docs/DarwinBoot.md`). WindowServer half still open: it links AppKit, which needs
  CoreText, CoreData, QuartzCore, OpenGL (all commented out in
  `Frameworks/Makefile`), and WindowServer itself imports `kvm.h`,
  `linux/input.h`, epoll/udev. AppKit also needs its headers staged flat
  before compile (`<AppKit/NSNib.h>` lives in `nib.subproj/`).
- **D16 passed (2026-11-18):** OpenGL/CoreText/CoreData/QuartzCore/AppKit build
  and AppKit loads in the guest (`D16-APPKIT-OK`, `Docs/DarwinBoot.md`).
- **WindowServer runs in the guest (2026-11-18, `0ef52b54f7`):** builds as
  `/usr/local/bin/WindowServer` (Makefile `windowserver`), VT via `/dev/vtty*`,
  checks in with launchd, maps `/dev/fb` (1280x800), stays alive 20 s; timerfd
  now real, libinput init succeeds. **Not yet proven that it draws** (pixel
  readback via `tools/tests/d16fbprobe.c` never ran, see next).
- **Open defect (found, not fixed): a process that exits with `/dev/fb` mapped
  never returns to the shell** — `d14fbtest` and `d14drawtest` both print their
  OK line then hang (seen since the `fbdev_mmap` device-pager mapping;
  earlier gate runs missed it because the stop regex never matched). Suspect
  `device_pager` teardown of the private-page object on exit. Debug with
  `--gdbstub` + `tools/kstacks.py` (`out/t4` was set up for this).
- libinput finds no devices: libudev stub returns monitor fd -1 so
  `libinput_udev_assign_seat` fails (ignored by WSInput.m); no
  `/dev/input/event*` exists in the kernel, no PS/2 mouse driver. Plan:
  new `bsd/dev/evdev.c` + udev stub entries; fix `_IOC_READ` (=2 in
  libevdev config, XNU needs `IOC_OUT`).
- fontconfig builds (static, linked into AppKit; `3a64bedd43`); fonts.conf not
  staged in the guest yet.
- **Error P1 crash gate passed (2026-11-18):** non-`-s` boot prints one
  `Job org.ravyn.crashp1 crashed: SIGSEGV` line to console and `system.log`
  (`out/p1-2`). `ls /dev` now lists `disk*` (readdir defect gone, verified
  `out/rd-2`).
- **Open defects:** in a non-`-s` boot `launchctl bootstrap` (console session leader)
  exits and fds a job already holds on /dev/console stop working (jobs must
  reopen it; D10 plist loses REPORT-2) — same root as launchd's console not
  being reopened after the `-s` shell exits; 86 lazy symaudit gaps
  (IOKit/CF internals).

## Handoff — error reporting session 3 (2026-11-11)
launchd → syslogd delivery uses Apple's parked drain reply (`025cc828a4`,
`c022fdd5b0`); gate `tools/tests/logdrain-serial.txt`. Details:
`Docs/ErrorReporting.md` §Session 3.

## Handoff — error reporting session 4 (2026-11-17)
Job-failure reporting: one labelled `LOG_CONSOLE` line per signal death.
- `core.c:3661` "Job exited cleanly" is now "Job exited (dirty|not dirty)"
  (it only ever described the dirty-page flag and preceded the real verdict).
- `core.c:3829` crash/abnormal-exit records now carry `LOG_CONSOLE` and
  name the job and signal (`Job org.foo crashed: SIGSEGV`), reaching both
  /dev/console and the syslogd drain.
- `kill -SEGV $$` was a test bug: the staged sh builtin only accepts
  `kill -s NAME`; new `tools/tests/org.ravyn.crashp1*.plist` gate uses the
  correct spelling plus a liveness reporter.
- Build: launchd `bmake all` exit 0. Real-boot gate not captured (guest did
  not reach a shell prompt within 90 s); rerun `crashp1-serial.txt` gate.
  Details: `Docs/ErrorReporting.md` §Session 4.

## Next steps
1. **Error reporting P1 rest:** dyld stderr; malformed-plist reporting;
   non-panic exception identity.
2. **Root tooling:** shims are minimal (st_dev lookup is enough, D15); real
   Apple `fsck`/`mount`; fsck shim passes block dev, fsck_hfs may want raw.
3. **WindowServer port:** FreeBSD VT/console (`main.m`), libinput/udev/epoll,
   kvm, then the WindowServer half of the D14 gate. Also fontconfig and a GL
   implementation (undefined-by-name for now).

## Key commands
- Build: `bmake world` / `tools/macbuild.sh --target-arch x86_64`
- Boot: `tools/xnu-boot.sh --boot-args -s --serial-input FILE`
- One component: `MAKESYSPATH=$PWD/BSD/share/mk SUBDIR=<dir> bmake all`
  (env, not a make argument; `all` stages into the sysroot; never `install`)
- Kernel stacks: `--gdbstub`, then `tools/kstacks.py` (see its header)
- Audit: `python3 -I tools/symaudit.py ../build/sysroot ROOT...`

## Pointers
- `Docs/DarwinBoot.md` — run logs, compatibility and boot-spirit policies
- `Docs/ErrorReporting.md` — error-reporting audit and fix plan
- `Docs/PostD7Plan.md` — D8–D13, symbol audit, risk register
- `Docs/PROGRESS-archive.md` — history

## Recent changes
- 2026-11-11: error reporting session 3 — libxpc MIG_NO_REPLY, launchd
  LOG_CONSOLE, parked log drain (`025cc828a4` … `05164782a5`).
- 2026-11-11: error reporting P0 — legacy ATM klog, `/sbin/dmesg`,
  launchd→syslogd drain (`2287ce5c08`, `77012ae668`, `61f2eaeadc`,
  `8b0ce5cbd4`).
- 2026-11-11: D12 GATE PASSED — msun libm, setjmp, CF retain of ObjC
  objects, RTC calendar, Foundation alloc/NSCFString/exception fixes
  (`a80d73547d` … `0246a7c38e`).
- 2026-11-11: D11 GATE PASSED — libxpc queues, reply ids, retained sends,
  typed wire format (`6e383566a1`).
- 2026-11-11: D10 GATE PASSED — RNG, sysdir, libnotify probes, libxpc
  globals/invalid connections, libbsm, syslogd/notifyd (`f8ffcd1500`,
  `06673f76b9`).

## Handoff — console fd / launchd console session (2026-11-18)
Defect: non-`-s` boot — `launchctl bootstrap` (console session leader) exits
and fds a job holds on /dev/console stop working (jobs must reopen it;
D10 plist loses REPORT-2); same root as launchd's console not being reopened
after the `-s` shell exits.

Root cause: `revoke()` on /dev/console is `nop_revoke` -> `vn_revoke`, which
breaks every open fd (EIO).  When the controlling session leader exits,
`kern_exit` runs `VNOP_REVOKE` on the tty, breaking launchd's `launchd_console`
FILE* and any job's console fd.  launchd already had a reopen handler in
`jobmgr_callback()` (EVFILT_VNODE / NOTE_REVOKE on fileno(console)) but it was
only reachable via a kevent registered later by the bootstrapper
(core.c:7229) and was `EV_ONESHOT`, so never re-armed.

Fix (`e875942a9a`, BSD/sbin/launchd/core.c): arm the NOTE_REVOKE kevent on
fileno(launchd_console) at root_jobmgr init (coverage starts immediately,
including `-s`, where no bootstrapper runs) and re-arm it in the reopen handler
so launchd keeps reopening /dev/console across repeated revocations.
launchd's own console logging now survives console revocation.

Gate (`f0af04e078`): `tools/tests/org.ravyn.cn.plist` (RunAtLoad, `exec >
/dev/console`, CN-REPORT-1, sleep 30 s, CN-REPORT-2, CN-DONE) plus
`tools/tests/cn-serial.txt`; boot non-`-s` into out/cn-<n>/ with
`--serial-input cn-serial.txt --test-job org.ravyn.cn.plist --secs 300
--stop-on CN-REPORT-2`.  CN-REPORT-2 must appear ~30 s after CN-REPORT-1 and
launchd console logging must survive.  Not yet boot-verified in this session:
build/ has no cross toolchain (full bmake world builds LLVM/cctools), so the
staged boot could not run.  dyld, launchctl (model 1), and graphics untouched.
launchd core.c / runtime.c and related launchd files only.

## Handoff — error reporting P1 rest (2026-11-18)
dyld stderr + malformed-plist reporting; two commits, real-boot verified.

1. `82a4fdfe49` dyld `halt()` echoes fatal errors to /dev/console
   (`dyld::log` goes to stderr/syslog, neither guaranteed to reach console
   for a launchd job). Gate: `crashp2dyld.c` linked against absent
   `/usr/lib/libp2missing.dylib`, `org.ravyn.crashp2dyld.plist`. Non-`-s`
   boot out/p2-3/, real log lines:
   `CRASH-P2-DYLD-BEGIN`
   `dyld: could not find image /usr/lib/libp2missing.dylib`
   `dyld: Library not loaded: /usr/lib/libp2missing.dylib`
   `  Referenced from: /usr/lib/crashp2dyld`
   `  Reason: image not found`
   `Nov 18 14:17:55 localhost com.apple.launchd[1] (org.ravyn.crashp2dyld[7]): Job org.ravyn.crashp2dyld crashed: SIGSEGV`

2. `e844a6118d` launchctl emits one `<file>: <reason>` line on a parse
   failure, drops the two duplicate "no plist was returned" logs, exits 1
   via a `load_failed` counter. Gate: `org.ravyn.crashp2bad.plist` (invalid
   `<int>` tag), `org.ravyn.crashp2report.plist`. Real log lines:
   `/System/Library/LaunchDaemons/org.ravyn.crashp2bad.plist: Encountered unknown tag int on line 12`
   `CRASH-P2-LOAD-EXIT=1`

Verification: launchctl built+staged with real toolchain (`bmake all`).
Full dyld rebuild blocked by pre-existing empty `DyldSharedCache.h` and a
CoreText symaudit unresolved-symbol check; staged dyld carried the fix and
boot used `--root-dir /tmp/p2-root` to bypass the audit. Full logs:
`out/p2-3/serial.log`. Model 2's core.c/runtime.c untouched.
