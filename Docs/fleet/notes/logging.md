---
name: logging
description: All new EdenOS daemons, frameworks, and apps must log through unified Denim logd via os_log/elog
metadata:
  type: policy
---
EdenOS ships a unified strict-Denim kernel-to-GUI journaling daemon (`/usr/libexec/logd`, `CoreServices/logd/`, `/usr/bin/log`) backed by `libsystem_trace` (`Libraries/Libsystem/libsystem_trace/logd_client.c`) and XNU `/dev/klog`.
**Why:** user ruling (2026-12-17) — keep one structured, queryable, crash-safe timeline from kernel through daemons, frameworks, and GUI apps (`log show` / `log stream` / future `Console.app`) instead of unstructured stderr/serial dumps.
**How to apply:**
- **C / Objective-C / Swift daemons, frameworks, and apps:** Use `os_log_create("com.apple.<component>", "<category>")` (or `"com.eden.<component>"`) with `os_log` / `os_log_info` / `os_log_error` / `os_signpost` / `NSLog` rather than raw `fprintf(stderr, ...)` for lifecycle and diagnostic events.
- **Early-boot daemons:** Never block Mach checkin waiting for `/var/run/logd.sock`; `libsystem_trace` falls back cleanly, and early-boot daemons may defer their ready log until `logd` is reachable (keep any existing gate-expected serial markers intact).
- **Denim daemons/tools:** Emit structured records via `CoreServices/logd/elog` to `/var/run/logd.sock` (or `os_log` via libc/libsystem_trace).
