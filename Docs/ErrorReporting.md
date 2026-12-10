# Error reporting (compacted 2026-11-18)
Original audit with the full fault-injection table and per-session root causes:
`Docs/archive/ErrorReporting-full.md`. Evidence logs under `out/audit*/`, `out/err*/`, `out/p1-2/`, `out/p2-3/` (untracked).

## Goal
A failed boot, daemon or job names its layer, cause and (for jobs) signal, on the
console AND in `/var/log/system.log`, with no manual kernel-debugging.

## Gap status
| Gap | Status | How |
|---|---|---|
| P0 kernel log unreachable | **closed** | loader adds `atm_diagnostic_config=0x20000000` so `/dev/klog` serves `msgbuf`; `/sbin/dmesg` (`BSD/sbin/dmesg`) uses `proc_kmsgbuf()` |
| P0 launchd logs never reach syslogd | **closed** | syslogd loops `_vprocmgr_log_drain`; launchd keeps Apple's parked reply; libxpc no longer drops `MIG_NO_REPLY` (`025cc828a4`); `LOG_CONSOLE` fixed to `1<<31` (`c022fdd5b0`) |
| P1 job crash cause absent | **closed** | `core.c`: one `Job <label> crashed: <SIGNAME>` (`LOG_WARNING\|LOG_CONSOLE`); "Job exited cleanly" → "Job exited (dirty\|not dirty)". Gate real-boot verified (`out/p1-2`) |
| P1 dyld errors discarded | **closed** | dyld `halt()` echoes fatal load errors to `/dev/console` (`82a4fdfe49`); gate `crashp2dyld` |
| P1 malformed plists silent | **partly closed** | `launchctl load` prints `<file>: <reason>`, exits 1 (`e844a6118d`); boot-time launchd skip still untested |
| P2 no layer verdict (`BOOT OK/FAILED <layer>`), kernel lines lack layer/severity | open | |
| P2 non-panic exceptions: no pid/name/signal/`os_reason` in the kernel line (`task.c:~2113-2150`) | open | |

## Gates (all in `tools/tests/`)
- `logdrain-serial.txt`, `org.ravyn.logdrain.*.plist`: record 15 s after boot reaches `system.log`; syslogd CPU stays low.
- `crashp1-serial.txt`, `org.ravyn.crashp1*.plist`: one crash line on console + `system.log`, bootstrap not stalled. (Use `kill -s SEGV $$`: the staged `sh` builtin rejects `-SEGV`.)
- `org.ravyn.crashp2dyld.plist` (job linked to a missing dylib), `org.ravyn.crashp2bad.plist`/`crashp2report.plist` (invalid plist tag → `CRASH-P2-LOAD-EXIT=1`).
Run with `tools/xnu-boot.sh [...] --serial-input F --test-job P --out out/X --stop-on MARKER`; non-`-s` boots need ~25 s for fsck.

## Remaining plan
1. Boot verdict line per layer (loader → kernel → launchd → daemons).
2. Kernel exception line with pid, process name, signal (kernel change: ask first).
3. launchd crash-loop throttle warning; boot-time plist-parse error with path.
4. Start syslogd before other daemons in the multi-user bootstrap (boot-time kernel lines land in `system.log`, not only the 16 KB ring).
