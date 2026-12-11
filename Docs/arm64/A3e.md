# Lane A3e — interactive login + shell on arm64 (ladder R11/R12)

Successor frontier after A1f (R8/R9 launchd→login:) and A2g (R10 SMP).
Owner: userland (BSD/, Libraries/ userland bits, login/getty/shell configs,
image staging in mkimage), ladder R11/R12 rungs, this file. Not owned:
kernel (osfmk/bsd kernel/iokit/pexpert), loader, IOPCIFamily, QEMU_VIRT
users (X2). Boots: BULKTEST only (`fleet/test-requests/A3e.md`).

## Start state

arm64 boots to `login:` on `-smp 1` and `-smp 4` (R1–R10 PASS, A2g cycle299).
Nobody has typed at the prompt: the ladder serial was `-serial file:` (output
only) and stops at R9/R10. Current staged pair when this lane started:
kernel `1c53c5cf…` (10881104 B) + kernelcache `00a4dfb6…` (14696448 B) in
`../build/sysroot-arm64`.

## Host audit: the login path as staged (no boot needed)

- **Credentials**: `BSD/etc/master.passwd`: `root::0:0::…:/var/root:/bin/zsh`
  (empty password field, staged mode 600 by mkimage `stage_minimal_root`).
  `BSD/usr.bin/login/login.c:147` only calls `getpass()` when the field is
  non-empty, so a correct flow is `login:` → type `root` → shell, **no**
  `Password:` prompt. The driver treats a `Password:` prompt as a visible
  anomaly (answers empty line once, WARN line kept) rather than hiding it.
- **getty**: launchd job `com.apple.getty` (`/usr/libexec/getty std.115200 -`,
  stdio = `/dev/console`). `getname()` (`BSD/libexec/getty/main.c`) reads the
  name byte-wise in cbreak mode (echoes itself), then
  `execle(LO, "login", "-p", name)` (:419). Its prompt is gettytab `lm=`
  (`login: `), already ladder R9.
- **login → shell**: `getpwnam` (libsystem_info file module reads
  master.passwd directly, A3d), `chdir(/var/root)` (mkimage creates
  `private/var/root`; `/var/run` exists for the utmpx best-effort record),
  sets `PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin`, `TERM=xterm`,
  then `execl(shell, "-zsh")` (`login.c:190`). zsh login+interactive reads
  `/etc/zprofile` + `/etc/zshrc`: `path_helper -s`, `ravyn-loadagents`
  (launchctl asuser/load, output discarded), `ravyn-userdirs` (mkdir
  /var/folders/…), prompt `%n@%m %1~ %# ` → `root@localhost ~ # `.
- **R12 binaries** all present arm64 in sysroot-arm64 (host `file` verified):
  `bin/ls cat echo ps launchctl date sh zsh`, `usr/bin/uname id tr`,
  `sbin/mount`, `usr/sbin/sysctl`, `usr/bin/login`, `usr/libexec/getty
  path_helper`, scripts `ravyn-loadagents ravyn-userdirs`. `/etc/hosts`
  staged verbatim from `BSD/etc/hosts` (127.0.0.1, broadcasthost, ::1).
- **x86_64 interactive precedent** (the reference mechanism): `tools/xnu-boot.sh`
  socket chardev + QEMU `logfile=` (:1011) with a feeder that waits for
  `--serial-expect 'login: '` then sends `tools/tests/mu-login-serial.txt`
  (`root`, `mount`, `ls /dev`, `launchctl list`, computed echo sentinels).
  R11/R12 mirror this on the arm64 ladder, stricter: expect-style per-command
  waits instead of fire-and-forget.

## Root cause: typed input could never reach getty (host-verified, pre-boot)

Output worked on arm64 because early console writes the PL011 directly, but
**input requires the `serial=` boot-arg**, which the arm64 loader omits:

| fact | evidence |
|---|---|
| `serial=N`: bit0 OUTPUT, bit1 INPUT, bit2 SYNCDRAIN | `osfmk/console/serial_protos.h:49-51` |
| parsed identically both arches; default 0 | `osfmk/arm/arm_init.c:507-527`; `osfmk/i386/i386_init.c:752-770` |
| poll thread starts only under INPUT | `osfmk/console/serial_general.c:52,57` (`serial_keyboard_init`, called `osfmk/kern/startup.c:706`); prints `Serial keyboard started` |
| x86_64 loader default includes `serial=3` (UART-gated) | `tools/bootloader/uefi_stub.c:3048` |
| arm64 loader default is only `-v debug=0x8` | `tools/bootloader/uefi_stub_arm64.c:961` |
| consequence seen in every arm64 ladder serial | `Serial keyboard started` count 0 (checked `out/arm64-bulktest/ladder-A2g-r*/serial.log`); typed bytes would sit in the UART unread |

The input path itself exists end-to-end once the thread runs: PL011 poll
(`pexpert/arm/pe_serial.c` `pl011_rr0/rd0`, FR_RXFE/DR) →
`_serial_getc` → `cons_cinput` (`bsd/dev/arm/km.c:439` → `l_rint` into
`km_tty[0]`), woken every 16 ms (`serial_general.c:92`).

**Fix in this lane (no kernel/loader edit)**: ladder interactive mode
appends `serial=3` through the existing `LADDER_BOOT_ARGS` → mkimage
ESP `\boot-args` path (arm64 loader appends the file after its default,
`uefi_stub_arm64.c:961`ff; `PE_parse_boot_argn("serial")` then yields 3).
This is the documented XNU mechanism, identical on x86_64 — not a QEMU
hack. Finding for the loader lane (proposal only, see below): mirror the
x86 default (`serial=3` when a PL011 exists in the DT) so plain arm64
boots are interactive-capable too.

PL011 note for the kernel lane: `pl011_uart_init` (`pe_serial.c:192-198`)
writes LCRH `0x70` with comment "FIFOs off", but bit4 (FEN) of `0x70` is 1
(RX FIFO enabled). Either the comment or the value is wrong; behaviour
under the 16 ms poll is what R11 measures. Driver paces input 30 ms/char
regardless, so it is safe under either truth.

## Ladder R11/R12 design (`tools/tests/A64-ladder.sh`, `A64-interactive.py`)

Opt-in `LADDER_INTERACTIVE=1` (default 0 = R1–R10 byte-identical behaviour):
socket chardev `server=on,wait=off,logfile=$SERIAL` (QEMU still owns the
transcript the rungs grep), driver in background, boot poll no longer stops
at `login:` but at driver done-file / driver death / fast-fail / silence /
deadline. `LADDER_INTERACTIVE_TIMEOUT_S` (default 240) bounds the session.

Driver (`tools/tests/A64-interactive.py`, stdlib only): connects to the
socket, polls the logfile, sends lines paced 30 ms/char (16 ms poll thread;
burst input can overrun a 1-deep holding register), waits per command for a
**computed terminator** (`echo A3E-END-X-$((9*9))` → `…-81`): input echo
shows the literal expression, only execution prints the value — the same
sentinel discipline as `mu-login-serial.txt`. Per-check verdicts to
`interactive.log`, `R11/R12 PASS|FAIL` done-file last.

- **R11 PASS** iff all of: `Serial mode specified: 00000003` in transcript
  (INPUT requested, `arm_init.c:511`), driver `shell-alive PASS`, and
  transcript contains executed `A3E-R11-ALIVE-42` (typed input arriving
  at all proves the `serial_keyboard_init` poll thread ran; the literal
  `Serial keyboard started` string is evidence only — garble-able on
  -smp 4, see round 1/2 below).
- **R12 PASS** iff every subcheck passes: `uname -m` line `arm64` +
  `Darwin`; `id` → `uid=0(root)`; `ls /` → `etc`+`bin`; `echo` → 56;
  `cat /etc/hosts` → 127.0.0.1+broadcasthost; `launchctl list` →
  `com.apple.getty` and `ps -ax` → zsh+launchd; `mount` → hfs on `/`;
  `sysctl hw.ncpu` → exactly the ladder `-smp` value; `date` → weekday;
  pipe+redirect (`tr` → file → `cat`) → `A3E-PIPE-MAGIC`; `exit` → fresh
  `login:` (getty KeepAlive respawn) → second shell answers 36. Ladder
  re-greps terminators/values in the transcript independently of the
  driver verdict (R10-style belt and braces). A wedged command triggers
  Ctrl-C + recover probe so later checks still run (and still fail/pass
  on their own evidence).

Host verification before any boot: `sh -n` ladder OK, `py_compile` driver
OK, and a mock socket-server run (fake getty/shell transcript, arithmetic
evaluated) exercised connect/pacing/waits/exit+relogin/done-file:
R11 PASS, R12 PASS, all 18 ladder grep patterns matched the mock
transcript. Mock was scratch (`out/arm64-A3e/mock*`, deleted after use);
it validates driver logic only, never guest behaviour.

## Portability

`serial=3`, socket chardev, pacing, sentinels and every R12 command are
arch-neutral (same values/paths on x86_64; x86 mu-login already types this
way). No QEMU-virt addresses/IRQs/counts hardcoded: UART base and CPU
count come from the DT (kernel), `hw.ncpu` expectation is the ladder's own
`-smp` argument. Remaining machine assumptions: (1) PL011/COM polled input
needs `serial=` INPUT — loader-default parity proposed below; (2) guest
clock for `date` (QEMU RTC≈host; check is weekday-pattern + terminator,
not an exact timestamp).

## Findings for other lanes (filed here, not edited here)

1. **Loader (A2)**: consider mirroring `uefi_stub.c:3048` in
   `uefi_stub_arm64.c` — append `serial=3` to the default cmdline when the
   DT has a PL011 (`arm,pl011`) node. Until then only `LADDER_INTERACTIVE`
   boots (and explicit `LADDER_BOOT_ARGS=serial=3`) accept typed input.
2. **Kernel (iokit) — BLOCKS R12 `uname`**: override
   `RavynDTPlatformExpert::getMachineName` to return `"arm64"`
   (loader DT root has no `model`, so inherited
   `IODTPlatformExpert::getMachineName` returns false and
   `HW_MACHINE`/`uname()` fail EINVAL; full chain + host-mac evidence
   in the round-1 section below). Mirror of
   `ACPIPlatformExpert::getMachineName` returning `"x86"`.
3. **Kernel/pexpert**: `pl011_uart_init` LCRH comment vs value (FEN bit) —
   `pe_serial.c:192-198`. If R11 still fails with the poll thread up, next
   suspects in order: `_serial_getc` wait/raw semantics
   (`serial_general.c` poll loop), `cons_cinput`→`l_rint` queueing
   (`km.c:439`), getty termios `set_flags(1)` cbreak echo path.

## BULKTEST rounds

Round 1 filed (`fleet/test-requests/A3e.md`): interactive `-smp 1` + `-smp 4`
on the current sysroot pair, `LADDER_TIMEOUT_S=600
LADDER_INTERACTIVE_TIMEOUT_S=300 LADDER_SILENCE_S=120`.

### Round 1 result (cycle309, `fleet/test-results/A3e.md`)

Interactive login+shell **works** on both boots: `login: root` (no
`Password:`/`Login incorrect`), zsh prompt, computed sentinels execute,
every command except uname runs (id/ls/echo/hosts/launchctl/mount/
ncpu=1|4/date/pipe+redir/exit+relogin all PASS), no panic. Ladder:
smp1 R1–R9+R11 PASS, R12 FAIL; smp4 R10 FAIL (cpu3 garble, A2g class),
R11 FAIL on the literal-string criterion only, R12 FAIL (same uname).

1. **`uname` EINVAL — kernel/loader-owned, exact chain (host-verified).**
   Guest verbatim (both boots): `uname -m` and `uname -a` each print
   `uname: uname: Invalid argument`. Chain: libsystem `uname()`
   (`Libraries/Libsystem/libsystem_c/gen/uname.c:82-86`) sysctls
   `HW_MACHINE` last; `sysctl_hw_generic` (`Kernel/xnu/bsd/kern/kern_mib.c:297-303`)
   returns `EINVAL` when `PEGetMachineName` fails;
   `PEGetMachineName` (`iokit/Kernel/IOPlatformExpert.cpp:886-894`) calls
   `gIOPlatform->getMachineName`; the arm64 expert is
   `RavynDTPlatformExpert : IODTPlatformExpert`
   (`iokit/Kernel/RavynDTPlatformExpert.h:33`), whose inherited
   `IODTPlatformExpert::getMachineName` (`IOPlatformExpert.cpp:1663-1677`)
   reads the DT root `model` property (`gIODTModelKey`,
   `IODeviceTreeSupport.cpp:116`) and returns false when absent. The
   arm64 loader DT root (`tools/bootloader/uefi_stub_arm64.c:753-756`)
   publishes only `name`+`compatible` (`qemu-virt`) — no `model` — so
   `hw.machine` is EINVAL and `uname()` fails. x86_64 reference: 
   `ACPIPlatformExpert::getMachineName`
   (`Kernel/Extensions/IOACPIFamily/ACPIPlatformExpert.cpp:1313-1316`)
   hardcodes the arch token `"x86"` and returns true. Host Mac probe:
   `hw.machine: arm64`, `hw.model: Mac16,13` (DT `model` = Mac16,13) —
   so on Apple arm64 the platform expert overrides `getMachineName` to
   return the arch token, NOT the DT model. **Fix for the kernel lane
   (not edited here): override `getMachineName` in
   `RavynDTPlatformExpert` (ravyn-owned, arm64-only file) to return
   `"arm64"`; a loader `model` property alone would wrongly make
   `hw.machine`/`uname -m` the model string.** Round-2 driver adds
   non-gating per-sysctl diagnostics (`kern.ostype`, `kern.hostname`,
   `kern.osrelease`, `kern.version`, `hw.machine` — the five `uname()`
   sysctls) so the guest evidence names the failing one.
2. **`ps` pid1 omission — driver semantics bug, fixed (userland).**
   Round-1 driver ran plain `ps`, which lists only same-tty processes:
   `BSD/bin/ps/ps.c:650-654` (`xkeep==0` filter drops `e_tdev==NODEV` /
   no `P_CONTROLT`); launchd (pid1) has no controlling tty and is
   correctly excluded — identical to host macOS plain `ps`. Kernel
   `KERN_PROC_ALL` (`bsd/kern/kern_sysctl.c:837,860`) iterates
   `PROC_ALLPROCLIST`, so pid1 is enumerable. Driver now runs
   `ps -ax` (all users, even without tty) and its verdict evidence
   names which of zsh/launchd is missing, with an `A3E-DIAG ps-ax`
   line dump. Round 2 will prove pid1 appears (or escalate).
3. **R11 smp4 literal-string garble — ladder criterion fixed (userland).**
   `Serial keyboard started` (`osfmk/console/serial_general.c:61`) was
   absent from the smp4 serial (count 0; `bsd_init: done` likewise
   garbled) while typed input demonstrably worked — concurrent
   secondary-CPU kprintf byte-interleave (same class as R10 cpu3).
   Ladder R11 now gates on `Serial mode specified: 00000003`
   (`arm_init.c:511`, printed single-CPU before SMP, bits OUTPUT|INPUT)
   **and** executed `A3E-R11-ALIVE-42` **and** driver shell-alive PASS;
   the literal keyboard string is reported as evidence only. Typed
   input arriving at all proves the poll thread (`serial_general.c:52-65`)
   ran, which is stronger than the garble-able print.

Round 2 filed: same pair (kernel `1c53c5cf…`, kc `00a4dfb6…` — re-verify
at stage; boot whatever pair is staged and record SHAs), interactive
smp1+smp4. Prediction: R11 PASS both; R12 fails only `uname` (missing
arm64-line/Darwin) until the kernel-lane `getMachineName` override
lands, with `A3E-DIAG hw.machine` naming the EINVAL in-guest.

### Round 2 result (cycle310, `fleet/test-results/A3e.md` ROUND 2)

Prediction matched exactly, both boots (same pair, verified):
R1–R9 PASS, R10 PASS (smp4 intact this boot), **R11 PASS both** —
smp4 again has zero `Serial keyboard started` literal (count 0 vs smp1
count 1) yet gates PASS on mode-3 + alive42 + driver, as designed.
**procs-ps PASS**: `ps -ax` verbatim includes `1 ?? /sbin/launchd`
(plus launchctl.System, a second launchd, `-zsh`, `ps -ax`) — pid1
enumerable, confirming the r1 plain-`ps` omission was correct BSD
xkeep semantics, not a kernel enumeration bug. All other R12 subchecks
PASS. **R12 FAIL on `uname` only**, both boots.

In-guest uname bisect (driver `A3E-DIAG`, verbatim): `kern.ostype:
Darwin`, `kern.hostname: localhost`, `kern.osrelease: 19.6.0`,
`kern.version: Darwin Kernel Version 19.6.0: … RELEASE_ARM64_BCM2837`
— the first four of `uname()`'s five sysctls are correct; only
`hw.machine` fails. Guest `sysctl hw.machine` prints **nothing** (no
value, no error): that is the BSD sysctl tool's silent-failure path —
`show_var` returns 1 without printing when the sysctl fails or returns
len 0 (`BSD/usr.sbin/sysctl/sysctl.c:806-810`), and `parse` then prints
no newline either (:250) — i.e. empty output is exactly the kernel
`HW_MACHINE` EINVAL from `kern_mib.c:299-301`, not an empty-string
value. (Driver diag label for this case now reads
`<no output line: sysctl failed silently>`; host mock-verified against
a silent-hw.machine fake shell.)

Remaining to full R12 PASS: the kernel-lane override in finding (1)
above (`RavynDTPlatformExpert::getMachineName` → `"arm64"`), a kernel/
kernelcache rebuild, then one interactive smp1+smp4 re-run — filed as
ROUND 3 in `fleet/test-requests/A3e.md`, **conditional on the sysroot
kernel SHA differing from `1c53c5cf…`** (booting the unchanged pair
would only re-prove the same single failure). No other userland item
is outstanding: R11 is PASS on both configs and every R12 subcheck
except the kernel-owned `uname`/`hw.machine` passes in-guest.
