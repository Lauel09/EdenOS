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
- **Open defects:** `readdir(3)` on `/dev` stops after ~190 entries (before
  `disk*`); in a non-`-s` boot `launchctl bootstrap` (console session leader)
  exits and fds a job already holds on /dev/console stop working (jobs must
  reopen it; D10 plist loses REPORT-2) — same root as launchd's console not
  being reopened after the `-s` shell exits; a job doing
  `kill -SEGV $$` stops the multi-user bootstrap; 86 lazy symaudit gaps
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
1. **Error reporting P1:** capture the crashp1 real-boot gate; dyld stderr;
   malformed-plist reporting; non-panic exception identity.
2. **Toll-free bridging:** Apple's CF_IS_OBJC predicate and returning
   dispatch results (CF functions on Foundation objects).
3. **Root tooling:** shims are minimal; real Apple `fsck`/`mount`; check `mount -uw /` result in a non-`-s` boot.
4. **D13 graphics:** CoreGraphics (Onyx2D, OpenGL), CFNetwork, WindowServer.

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

## Handoff — error reporting session 4 (2026-11-18)
crashp1 real-boot gate captured in out/p1-2/ (non-`-s` multi-user boot):
  tools/xnu-boot.sh --serial-input tools/tests/crashp1-serial.txt
    --test-job tools/tests/org.ravyn.crashp1.plist
    --test-job tools/tests/org.ravyn.crashp1.report.plist --out out/p1-2
    --stop-on CRASH-P1-GATE --secs 300 --no-build
Diagnosis: serial-input times out in a non-`-s` boot (no `#` console prompt
in multi-user — expected); jobs run via RunAtLoad, so the timeout is not a
blocker. fsck is slow (~25 s); out/p1-1 was killed at 90 s mid-fsck,
out/p1-2 ran long enough.
Gate result: exactly one console line
  com.apple.launchd[1] org.ravyn.crashp1[7] Job org.ravyn.crashp1 crashed: SIGSEGV
and the same record in /var/log/system.log via the syslogd drain. No
"Job exited cleanly" precedes it. CRASH-P1-BOOT-ALIVE and CRASH-P1-GATE both
emitted; bootstrap not stalled (syslogd, notifyd up; crashp1 status -11).
Evidence: out/p1-2/serial.log console line 443, system.log line 509.
Files touched: none (session-4 launchd fix already committed). Only
out/p1-1/ and out/p1-2/ under out/; other out/ dirs untouched.
Not yet done (stretch goals, in order): dyld stderr to the console;
malformed-plist reporting in launchctl. Each: one-file fix,
`MAKESYSPATH=$PWD/BSD/share/mk SUBDIR=<dir> bmake all`, reboot verify,
commit. Scope: launchd, launchctl, dyld, tools/tests/*crashp1*,
Docs/ErrorReporting.md.
