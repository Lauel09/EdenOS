# Darwin Boot — rules, recipe, gates

Goal: boot real XNU (built from `Kernel/xnu`) + Apple-faithful userland on QEMU/OVMF
on the macOS host. Full per-session run logs (D1 build iterations, every gate
transcript) live in `Docs/archive/DarwinBoot-log.md` — search it by gate name
(`rg -n 'D12 GATE' Docs/archive/DarwinBoot-log.md`), do not read it whole.

## Rules
1. Milestones in order; **done only when real gate output is pasted** (a log
   line from `serial.log`, not "should work"). Check the stop regex really
   matches (a gate that only prints its OK line can still hang afterwards).
2. Never invent a symbol, struct field, constant or path: `rg` it and cite
   `file:line`. If grep finds nothing, it does not exist.
3. Same error after 3 attempts: stop, log it, move on.
4. Long builds go to a log file; read only the first error
   (`sed 's/\x1b\[[0-9;]*m//g' LOG | rg -m5 ' error: |Error code|^ld:'`).
5. macOS-host-specific changes stay `.MAKE.OS`/`uname`-guarded.
6. No new tooling or docs outside the task. Docs stay small: see "Doc hygiene".

## Boot recipe
`tools/xnu-boot.sh [--boot-args -s] [--serial-input FILE] [--test-job PLIST]
[--secs N] [--stop-on REGEX] [--out DIR]` stages `../build/sysroot` into an HFS+
root image, boots QEMU, writes `DIR/serial.log`. Single-user: `--boot-args -s`
(shell over serial, `--serial-input` types lines after the `#` prompt). Multi-user:
omit `-s` (fsck ~25 s, no prompt; jobs start via `--test-job` plists).
Stage audit rejects binaries with missing dylibs (`symaudit`). Kernel stacks:
`--gdbstub` + `tools/kstacks.py`. Component build:
`MAKESYSPATH=$PWD/BSD/share/mk SUBDIR=<dir> bmake all` (env var, not a make arg).

## Gate index (details: archive log, `Docs/PostD7Plan.md`)
| Gate | What it proves | Test/tool |
|---|---|---|
| D1–D3,D5,D6 | kernel builds, loads, boots to `StartIOKit` | `tools/darwin-gate.sh` |
| D7 | launchd PID 1 → single-user `/bin/sh` (`-s`) | `xnu-boot.sh -s` |
| D8 | serial input, `ls /`, rw root | `d8-serial-input.txt` |
| D9a | ICU + CoreFoundation parse a plist | `cftest` |
| D9b | Apple launchctl loads a plist job | `org.ravyn.d9b.plist` |
| D10 | entropy, syslogd, notifyd from plists | `org.ravyn.d10*.plist` |
| D11 | XPC client/server over Mach | `xpctest` |
| D12 | Foundation tool runs in guest | `fdntest`, `mathtest` |
| D14 | `/dev/fb` GOP mmap; CoreGraphics draws into it (**process exit hangs**, see PROGRESS) | `d14fbtest`, `d14drawtest` |
| D15 | non-`-s` boot passes fsck/mount | `org.ravyn.d15.plist` |
| D16 | AppKit loads in guest; WindowServer runs (draw unproven) | `d16appkit`, `org.ravyn.d16ws*.plist` |
| Err P1 | one labelled crash line per failed job; dyld/launchctl errors reach console | `org.ravyn.crashp1/p2*.plist` |
Test inputs live in `tools/tests/`.

## Regression suite (`tools/tests/gates.sh`)
`tools/tests/gates.sh [--list] [--only d12,d15,mu,draw] [--out PREFIX] [--recheck]`
boots the key gates in order (each into `PREFIX-NAME`, default `out/gates-NAME`,
own timeout), checks line-anchored markers in the cleaned `serial.log`, and
prints a PASS/FAIL table (exit 1 on any FAIL). `panic` and `crashed:` fail a
gate; `assertion failed` only warns. Gates: `d12` (single-user: XPC, rng, libm,
Foundation, syslogd/notifyd), `d15` (non-`-s` fsck/mount), `mu` (mu-7 login),
`draw` (`d14drawtest`; stops at its OK line because exit hangs). Inputs are in
`tools/tests/gates/`; `--recheck` re-judges existing logs without booting;
`GATES_BOOT_WRAP` prefixes each boot (e.g. a lock script).

## Policies (permanent)
- **Boot spirit:** Apple's own mechanisms only: `/usr/lib/dyld` loading real
  images, `/sbin/launchd` PID 1, single-user via `boot-args=-s`. No static init,
  busybox, or sh-as-init. Known departures to converge on later: Darwin
  prelinked kernelcache, `boot-uuid`, GPT root, dyld shared cache.
- **Compatibility:** Apple's observable behavior is the spec (symbols, install
  names, struct layouts, syscall numbers, Mach message formats, paths, plists).
  Use Apple open source where it exists; else write our own to the same
  interface. No fake success: a gap returns a real error, is logged, and gets a
  milestone. Prove compatibility with the same tests on macOS and ravynOS.
  Reverse engineering only for a specific gap, clean-room, with legal review.
- **Baseline:** x86_64 PC, macOS 10.15 ABI (XNU 19.6); keep arch code behind
  `TARGET_ARCH`. Open violations: `Docs/PostD7Plan.md` "Open policy conflicts".

## Doc hygiene (every model, every session)
- `PROGRESS.md` is live status only, **≤600 words**. Add your handoff as ONE
  section of **<300 words**; when you add one, move the previous handoffs to
  `Docs/PROGRESS-archive.md` (append) and delete them from PROGRESS.md.
- Put run logs and long evidence in `out/<name>/` (untracked, never commit) or the archive;
  paste only the 3–6 key log lines in a handoff.
- Don't add new top-level docs; extend an existing one in <300 words.
