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
  console is not reopened after the `-s` shell exits; 86 lazy symaudit gaps
  (IOKit/CF internals).

## Handoff — error reporting audit (2026-11-11)
Session 1 audited the six boot faults. No code or kernel changes. Full table,
ranked gaps and per-layer fix sessions: `Docs/ErrorReporting.md`; serial
evidence in `out/audit/logs/`.

Findings: kernel `printf` goes to `msgbuf`, but `/dev/klog` reads the ASL
buffer and there is no `dmesg`, so boot/crash kernel output never reaches
`system.log`. launchd queues its own records and syslogd never drains them, so
job crashes, exit codes and bad plists are invisible there; only
`launchctl list` shows `-11`/`-6`. Missing-dylib text is discarded with child
stderr. The panic path is already good: symbolized backtrace, process name and
kext list on the console.

Session 2 should start at the kernel layer: stage `dmesg` (existing
`proc_kmsgbuf`), enlarge `msgbuf`, and make `/dev/klog` expose `msgbuf`.
**Ask before any kernel edit.** Then fix launchd→syslogd draining, malformed
plist reporting and dyld stderr capture.

## Next steps
1. **Error reporting session 2:** kernel `dmesg`/klog first (ask before
   kernel changes), then launchd/syslogd forwarding.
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
- 2026-11-11: D12 GATE PASSED — msun libm, setjmp, CF retain of ObjC
  objects, RTC calendar, Foundation alloc/NSCFString/exception fixes
  (`a80d73547d` … `0246a7c38e`).
- 2026-11-11: D11 GATE PASSED — libxpc queues, reply ids, retained sends,
  typed wire format (`6e383566a1`).
- 2026-11-11: D10 GATE PASSED — RNG, sysdir, libnotify probes, libxpc
  globals/invalid connections, libbsm, syslogd/notifyd (`f8ffcd1500`,
  `06673f76b9`).
- 2026-11-11: D9b GATE PASSED — bootstrap_port, IOKit `_gIOHIDDebugConfig`,
  launchd WNOWAIT spin, CF static-instance isa, liblaunch double free
  (`d222386cb1` … `4bba8fcc68`); symaudit fails on load-time gaps.
- 2026-11-09: D9b partial — Apple launchctl builds, init.c removed, symaudit
  clean (`b465a5e817`); QEMU CPU/heat controls (`78bd574eab`). Gate blocked:
  `com.apple.launchctl.System` exits 1 before exec.
