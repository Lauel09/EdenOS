# Logging: one channel, one format (all layers)

Goal: a log/error line from any layer (host tool, UEFI loader, kernel, launchd,
daemons, login/shell) is readable the same way on the serial console, in
`serial.log`, and in `/var/log/system.log`, and `tools/bootlog.py` can classify it
without guessing.

## Wire format (everything *we author*)
```
[layer] LEVEL: message
```
- One line, no embedded newlines, ASCII, <= 200 chars. No timestamp on the wire
  (serial lines carry none early in boot; syslog and the host logger add their own).
- `layer` (lowercase, exactly one of): `host` `firmware` `loader` `kernel` `launchd`
  `daemon` `getty` `shell` `app`.
- `LEVEL` (uppercase): `DEBUG` `INFO` `NOTE` (good outcome) `WARN` `ERROR` `FATAL`.
- Examples:
  `[loader] INFO: staged 30 kexts (4313088 bytes)`
  `[kernel] ERROR: vm_swap_create_file failed @ 212 secs`
  `[launchd] ERROR: Job org.ravyn.x crashed: SIGSEGV`
  `[getty] NOTE: login prompt on /dev/console`
- Raw lines from XNU/IOKit/third-party code keep their own text; `bootlog.py`
  falls back to heuristics for them. A tagged line always wins over a heuristic.

## Per-layer rules
| layer | emit via | notes |
|---|---|---|
| host | `tools/lib/log.sh` (`log_info`...) | host format is `HH:MM:SS LEVEL component msg`; also mirrored to `$OUT/host.log` |
| loader | `loader_log(level, fmt...)` in `uefi_stub.c` | serial + screen; replaces ad-hoc `serial_puts("loader: ...")` |
| kernel | `ravyn_klog(level, fmt, ...)` | thin wrapper over `printf` that adds the tag; for *our* code (handoff markers, crash/exception line), not a rewrite of XNU printfs |
| launchd/daemons/userland | `rvlog LEVEL layer msg...` CLI (`/bin/rvlog`) and `syslog(3)` | `rvlog` writes the tagged line to `/dev/console` and to syslog; launchd's existing `LOG_CONSOLE` lines are tagged `[launchd]` |
| getty/login/shell | `rvlog`; `/etc/profile` + `/etc/zshrc` define `rvlog` helper only if the binary is absent | |

## Verdict
`tools/bootlog.py` prints a milestone table and one verdict line:
`BOOT OK` / `BOOT DEGRADED` / `BOOT FAILED at <layer>`. `tools/xnu-boot.sh`
calls it after every run; exit status 1 on FAILED.

## Compatibility
Existing gate markers (`CN-REPORT-1`, `MU-STAY-UP`, `login: `, `crashed:`,
`RAVYNOS-ENTRY`...) must keep appearing verbatim: tests and `--stop-on` match
them. Tagging adds a prefix; it never renames a marker. Where a marker is
matched with `^`, emit the untagged marker line as well.
