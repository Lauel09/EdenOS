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
- **D9b passed (2026-11-11):** Apple's `launchctl` is the system
  bootstrapper; `-s` gives the shell; `launchctl load` of a plist runs the job
  (`D9B-PLIST-OK`, `launchctl list` shows it with status 0). launchd's spin
  thread is gone.
- **D10 passed (2026-11-11):** kernel-seeded entropy (`EFI_RNG_PROTOCOL`),
  `syslogd` and `notifyd` start from launchd plists in the multi-user
  bootstrap and stay up.
- **D11 passed (2026-11-11):** an XPC client and a launchd-started server
  exchange request/reply messages over Mach with the public API.
- **D12 passed (2026-11-11):** Foundation and CoreServices build; `fdntest`
  (strings, collections, files, plists, dates, exceptions) and `mathtest`
  pass in the guest; the clock comes from the RTC.
- **Deferred:** Foundation and the remaining Frameworks; kernelcache,
  `boot-uuid`, GPT root, shared cache.
- **Open defects:** no `fsck`/`mount` (non-`-s` boot halts); launchd's
  console is not reopened after the `-s` shell exits; a job doing
  `kill -SEGV $$` stops the multi-user bootstrap; 86 lazy symaudit gaps
  (IOKit/CF internals).

## Handoff — error reporting session 3 (2026-11-11)
launchd → syslogd delivery now uses Apple's parked drain reply.
- libxpc honours `MIG_NO_REPLY` (`025cc828a4`).
- launchd's `LOG_CONSOLE` was the SDK's `0x02`, which rewrote priorities
  (DEBUG→NOTICE, ERR→ALERT) and fed debug records into a drain loop that
  kept syslogd at 100% CPU (`c022fdd5b0`).
- Polling workaround reverted (`05164782a5`).

Gate: `tools/tests/logdrain-serial.txt` + `org.ravyn.logdrain.*`; late
records arrive, syslogd idle, system.log 20 lines. D10/D11 pass. Details:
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
3. **Root tooling:** Apple `fsck`/`mount`/`fsck_hfs` for a non-`-s` boot.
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
