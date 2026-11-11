# Error reporting audit (2026-11-11)

Boots used `tools/xnu-boot.sh --boot-args -s` (loader adds `-v debug=0x8 serial=3 keepsyms=1`). Faults were staged under `out/audit/`; serial logs are kept in `out/audit/logs/`. No kernel or userland code was changed.

## What is visible today

| Injected fault | Serial console | msgbuf / `/dev/klog` | `/var/log/system.log` | Other |
|---|---|---|---|---|
| none (boot OK) | loader, kernel and launchd lines, then `#`; no single verdict | `proc_kmsgbuf()` gives 336 lines/16 KB; earliest boot lines already evicted; `/dev/klog` returns `EAGAIN` | only `bootlog[0]: BOOT_TIME` | `launchctl list` |
| segfaulting job | raw `thread d5 …` register/stack dump and `Failed to send exception EXC_CORPSE_NOTIFY … pid 7`; no job name or signal; launchd says `Job exited cleanly` | same dump, but no reader | nothing | `launchctl list` status `-11` |
| missing dylib | same raw dump; no `Library not loaded` text | same | nothing | status `-6` (SIGABRT) |
| abort() | same raw dump; signal name absent | same | nothing | status `-6` |
| crash-looping job | `Exited with code: 42` repeats; no throttle or limit warning | nothing (launchd output is not kernel log) | nothing | status; PID changes |
| bad plist | `launchctl: no plist was returned …` when loaded by hand; silently skipped at boot | nothing | nothing | job absent |
| kernel panic | `panic(…): "userspace panic: …"`, symbolized backtrace, `BSD process name: kpanic`, kext list, NVRAM commit | full panic log | n/a (syslogd not running) | best path today |
| syslog probe | n/a | n/a | `audit[6]: AUDIT-SYSLOG-CHANNEL` | proves the socket/daemon works |

`dmesg` does not exist in the staged userland, and no tool calls `proc_kmsgbuf()`. `system.log` receives syslogd's own `BOOT_TIME` plus explicit `syslog(3)` clients; launchd and kernel `printf` records are absent.

## Gaps, ranked

1. **P0 — Kernel log is unreachable.** `printf` goes to `msgbuf` (`subr_log.c:1146`), but `/dev/klog` reads `aslbuf` unless `ATM_ENABLE_LEGACY_LOGGING` is set (`subr_log.c:259-266`), which is what syslogd opens (`klog_in.c:98`). There is no `dmesg`; the default 16 KB ring also evicts early boot.
2. **P0 — launchd logs never reach syslogd.** launchd queues records (`log.c:105`) and waits for `_vprocmgr_log_drain` (`libvproc.c:758`); syslogd has no caller, so crash/exit/parse records are lost.
3. **P1 — Job crash cause is absent from the console.** `Job appears to have crashed` is `LOG_WARNING` without `LOG_CONSOLE` (`core.c:3824`), and gap P0-2 drops it; only `launchctl list` shows `-11`/`-6`, while the kernel dump has no pid or name.
4. **P1 — dyld errors are discarded.** A missing dylib prints nothing because child stderr is not wired to the console by default; `StandardErrorPath` is the existing way to capture it.
5. **P1 — Malformed plists are silent.** At boot launchd skips them with no path or reason; `launchctl` only says `no plist was returned`.
6. **P2 — No layer verdict or severity.** Boot has markers but no `BOOT OK/FAILED <layer>`; kernel lines such as `Error unserializing built-in personalities` and `vm_swap_create_file failed` carry no layer or consequence, and syslogd starts only at multi-user.
7. **P2 — Non-panic exceptions are developer-only** (`task.c:2113-2150`): registers plus an `EXC_CORPSE_NOTIFY` error, with no process identity, signal, or `os_reason`.

## One fix session per layer

| Layer | Session | Acceptance |
|---|---|---|
| Kernel | Stage a `dmesg` using `proc_kmsgbuf`; enlarge `msgbuf`; make `/dev/klog` expose `msgbuf` (kernel change → ask first); add pid/name/signal to the exception line | `dmesg` shows the failed boot; its tail names the crashed job |
| launchd | Drain launchd's queue from syslogd (`_vprocmgr_log_drain`); log plist parse errors with path; echo crash records to console | a segfault job leaves a labelled `Job … crashed: SIGSEGV` on console and in system.log |
| Job/app | Capture dyld/stderr through the existing `StandardErrorPath`; report exit status and `os_reason` in the launchd record | a missing dylib names the dylib on console and in system.log |
| syslogd | Start syslogd before daemons in the multi-user bootstrap; keep the klog source and rotation | boot-time kernel lines are in system.log, not only in the 16 KB ring |
| Loader | On any load/kext/handoff failure print stage, file and reason; keep the current `RAVYNOS-*` markers | a bad kernel/kext names the failing file and stage |

## Session 2 result (2026-11-11)

Both P0 gaps are closed without kernel source changes:

- Loader defaults add `atm_diagnostic_config=0x20000000`, enabling legacy ATM logging so `/dev/klog` serves `msgbuf`.
- `/sbin/dmesg` (`BSD/sbin/dmesg`) reads the buffer with `proc_kmsgbuf()`.
- syslogd loops `_vprocmgr_log_drain(..., launchd_callback)`; launchd returns an empty reply when its queue is empty so later records are still delivered.

Gate: multi-user boot with the segfaulting job. `system.log` contained the kernel exception lines and:

```
com.apple.launchd[1] (org.audit.segv[6]): Job appears to have crashed: Segmentation fault: 11
kernel[0]: Failed to send exception EXC_CORPSE_NOTIFY. error code: 5 for pid 6
```

`/sbin/dmesg` printed the boot log and the same exception. Evidence: `out/audit2/logs/boot5-serial.log`. Remaining: P1/P2 gaps above (dyld stderr, malformed plists, non-panic identity, boot verdict).
