#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Single-boot multi-app apptrace runner for EdenOS (arm64 HVF).

Extends qmp_driver.py and app_score_driver.py (reusing QMPDriver, SerialWatcher,
terminate_qemu, and build_uid501_launchagent_plist without copying them):
  1. Boots EdenOS ONCE with --share <out_dir>.
  2. Mounts /mnt/hostshare via /sbin/mount_virtiofs edenhost /mnt/hostshare.
  3. Optionally verifies existing EdenOS diagnostic tools (--verify-tools).
  4. Optionally runs all 13 synthetic fault cases + attach/summary/export/--deep
     inside the guest and validates every report on the Mac (--self-tests).
  5. Runs /usr/bin/apptrace on each requested app in turn WITHOUT rebooting the
     VM between apps, copying each finished report folder to the Mac through
     /mnt/hostshare/<app_id> and recording command-to-report timing.
"""

from __future__ import annotations

import argparse
import atexit
import hashlib
import json
import os
import re
import shlex
import signal
import subprocess
import sys
import time
import zipfile
from pathlib import Path
from typing import Dict, List, Optional, Tuple

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from app_score_driver import build_uid501_launchagent_plist  # noqa: E402
from qmp_driver import QMPDriver, SerialWatcher, terminate_qemu  # noqa: E402


def _check(cond: bool, msg: str) -> None:
    if not cond:
        raise AssertionError(msg)


def _load_report(report_dir: Path) -> Tuple[dict, str]:
    rj = json.loads((report_dir / "report.json").read_text(encoding="utf-8", errors="replace"))
    st = (report_dir / "summary.txt").read_text(encoding="utf-8", errors="replace")
    return rj, st


def _sha256_file(path: Path) -> str:
    if not path.is_file():
        return ""
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def _git_head(repo_root: Path) -> Tuple[str, str]:
    try:
        full = subprocess.check_output(
            ["git", "-C", str(repo_root), "rev-parse", "HEAD"],
            text=True,
            stderr=subprocess.DEVNULL,
        ).strip()
        short = subprocess.check_output(
            ["git", "-C", str(repo_root), "rev-parse", "--short=12", "HEAD"],
            text=True,
            stderr=subprocess.DEVNULL,
        ).strip()
        return full, short
    except Exception:
        return "", ""


_WIN_LINE_RE = re.compile(
    r"^WIN\s+wid=(\d+)\s+pid=(-?\d+)\s+onscreen=(\d+)\s+w=(-?\d+)\s+h=(-?\d+)\s+app=(.*?)\s+title=(.*)$"
)
_SYSTEM_WINDOW_APPS = {
    "Dock",
    "SystemUIServer",
    "loginwindow",
    "SkyLightServer",
    "WindowServer",
}


def parse_window_list_output(
    output: str,
    tracked_pids: Optional[set] = None,
    baseline_pids: Optional[set] = None,
) -> List[dict]:
    """Parse apptrace-winlist output and return visible windows belonging to the traced app."""
    wins: List[dict] = []
    seen_wids = set()
    for raw in output.splitlines():
        m = _WIN_LINE_RE.match(raw.strip())
        if not m:
            continue
        wid = int(m.group(1))
        pid = int(m.group(2))
        onscreen = int(m.group(3)) != 0
        w = int(m.group(4))
        h = int(m.group(5))
        app_name = m.group(6).strip()
        title = m.group(7).strip()
        if not onscreen or w <= 0 or h <= 0:
            continue
        if tracked_pids:
            if pid not in tracked_pids:
                continue
        else:
            if baseline_pids and pid in baseline_pids:
                continue
            if app_name in _SYSTEM_WINDOW_APPS:
                continue
        if wid in seen_wids:
            continue
        seen_wids.add(wid)
        wins.append(
            {
                "wid": wid,
                "pid": pid,
                "onscreen": onscreen,
                "w": w,
                "h": h,
                "app": app_name,
                "title": title,
            }
        )
    return wins


def evaluate_screenshots(
    desktop_png: Optional[Path],
    mid_png: Optional[Path],
    end_png: Optional[Path],
) -> dict:
    """Compare app screenshots against the empty-desktop baseline and flag identical captures."""
    desktop_sha = _sha256_file(desktop_png) if desktop_png else ""
    mid_sha = _sha256_file(mid_png) if mid_png else ""
    end_sha = _sha256_file(end_png) if end_png else ""
    captured = [s for s in (mid_sha, end_sha) if s]
    identical: Optional[bool]
    if not desktop_sha or not captured:
        identical = None
    else:
        identical = all(s == desktop_sha for s in captured)
    return {
        "desktop_sha256": desktop_sha,
        "mid_sha256": mid_sha,
        "end_sha256": end_sha,
        "mid_identical_to_desktop": bool(desktop_sha and mid_sha and mid_sha == desktop_sha),
        "end_identical_to_desktop": bool(desktop_sha and end_sha and end_sha == desktop_sha),
        "screenshot_identical_to_desktop": identical,
    }


def _collect_guest_pids(run_guest) -> set:
    out = run_guest("ps -axo pid= 2>/dev/null || true", wait_s=15.0)
    pids = set()
    for tok in out.split():
        if tok.isdigit():
            pids.add(int(tok))
    return pids


def reset_vm_state_between_apps(run_guest, baseline_pids: set) -> None:
    """Reset per-app guest state without rebooting or altering /Users/eden ownership/modes."""
    # Kill any leftover uid 501 user processes not part of the baseline desktop session.
    ps_out = run_guest("ps -axo pid=,uid=,comm= 2>/dev/null || true", wait_s=15.0)
    kill_pids: List[int] = []
    for ln in ps_out.splitlines():
        parts = ln.strip().split(None, 2)
        if len(parts) < 3 or not parts[0].isdigit() or not parts[1].isdigit():
            continue
        pid = int(parts[0])
        uid = int(parts[1])
        comm = os.path.basename(parts[2].strip())
        if uid != 501 or pid <= 1 or pid in baseline_pids:
            continue
        if comm in _SYSTEM_WINDOW_APPS or comm in ("cfprefsd", "hidd", "launchd", "sh", "zsh", "bash"):
            continue
        kill_pids.append(pid)
    if kill_pids:
        pids_str = " ".join(str(p) for p in kill_pids)
        run_guest(f"kill -9 {pids_str} 2>/dev/null || true", wait_s=15.0)

    # Clear crash reports, temp apptrace output, and app-created data under /Users/eden
    # while leaving /Users/eden and its standard macOS directories (and their ownership/modes) intact.
    reset_cmd = (
        "rm -f /Library/Logs/DiagnosticReports/*.ips "
        "/Users/eden/Library/Logs/DiagnosticReports/*.ips 2>/dev/null || true; "
        "rm -rf /tmp/apptrace-out/* /tmp/apptrace-agent-*.plist /tmp/apptrace-agent-*.log 2>/dev/null || true; "
        "if [ -d /Users/eden ]; then "
        "  rm -rf /Users/eden/Library/Preferences/* "
        "         '/Users/eden/Library/Application Support/'* "
        "         /Users/eden/Library/Caches/* "
        "         '/Users/eden/Library/Saved Application State/'* "
        "         /Users/eden/.vscode-oss /Users/eden/.config /Users/eden/.cache "
        "         /Users/eden/.mozilla /Users/eden/.local 2>/dev/null || true; "
        "fi; "
        "killall cfprefsd 2>/dev/null || true; "
        "echo RESET_OK"
    )
    run_guest(reset_cmd, wait_s=20.0)


def _sanitize_label(raw: str) -> str:
    return re.sub(r"[^A-Za-z0-9._-]+", "-", raw).strip("-") or "app"


def _copy_guest_dir_to_share(run_guest, guest_dir: str, share_rel: str) -> str:
    dest = f"/mnt/hostshare/{share_rel}"
    return run_guest(
        f"mkdir -p {shlex.quote(os.path.dirname(dest))} && "
        f"rm -rf {shlex.quote(dest)} && "
        f"cp -R {shlex.quote(guest_dir)} {shlex.quote(dest)} && sync && echo COPY_OK",
        wait_s=45.0,
    )


def run_tool_checks(run_guest, out_dir: Path, has_self_tests: bool) -> Dict[str, dict]:
    """Verify every reused EdenOS tool inside the live VM."""
    results: Dict[str, dict] = {}
    lines: List[str] = ["=== EdenOS Existing Tool Verification ==="]

    def record(name: str, ok: bool, detail: str) -> None:
        results[name] = {"ok": ok, "detail": detail}
        status = "OK" if ok else "BROKEN"
        lines.append(f"[{status}] {name}: {detail}")
        print(f"  [tool-check] {status:6s} {name}: {detail}", flush=True)

    # 1. [EDEN-UNIMPL]
    if has_self_tests:
        out = run_guest(
            "/var/tmp/apptrace-tests/t_unimpl 2>&1; echo RC=$?",
            wait_s=20.0,
        )
        ok = "[EDEN-UNIMPL]" in out and "libApptraceTest::fake_unimplemented_alpha" in out
        record("eden_unimpl", ok, out.replace("\n", " | ")[:240])
    else:
        record("eden_unimpl", True, "header-only macro (skipped live binary probe; pass --self-tests)")

    # 2. /usr/bin/log + logd
    out_log = run_guest(
        "echo LOGD=$(ps -axo comm= | grep -E '(^|/)logd$' | head -n 1); "
        "ls -l /usr/bin/log 2>&1; "
        "/usr/bin/log show --last 2m --json 2>&1 | head -n 10; "
        "echo LOG_SHOW_RC=$?; "
        "/usr/bin/log show --process 1 --last 2m --json 2>&1 | head -n 5; "
        "echo LOG_PROC_RC=$?",
        wait_s=25.0,
    )
    has_logd = "LOGD=logd" in out_log or "/logd" in out_log
    show_ok = "LOG_SHOW_RC=0" in out_log and "LOG_PROC_RC=0" in out_log
    record(
        "log_and_logd",
        has_logd and show_ok,
        f"logd_running={has_logd}, show_rc_ok={show_ok}, sample={out_log.replace(chr(10), ' | ')[:260]}",
    )

    # 3. CoreServices/ReportCrash (.ips generation)
    out_rc = run_guest(
        "echo RC_PROC=$(ps -axo comm= | grep -E 'ReportCrash' | head -n 1); "
        "before=$(ls /Library/Logs/DiagnosticReports/*.ips /Users/eden/Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' '); "
        "(/bin/sh -c 'kill -ABRT $$' >/dev/null 2>&1); "
        "sleep 3; "
        "after=$(ls /Library/Logs/DiagnosticReports/*.ips /Users/eden/Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' '); "
        "newest=$(ls -t /Library/Logs/DiagnosticReports/*.ips /Users/eden/Library/Logs/DiagnosticReports/*.ips 2>/dev/null | head -n 2 | tr '\\n' ' '); "
        "echo BEFORE=$before AFTER=$after NEWEST=$newest",
        wait_s=25.0,
    )
    m_b = re.search(r"BEFORE=(\d+)", out_rc)
    m_a = re.search(r"AFTER=(\d+)", out_rc)
    b_cnt = int(m_b.group(1)) if m_b else 0
    a_cnt = int(m_a.group(1)) if m_a else 0
    ips_ok = a_cnt > b_cnt
    record(
        "ReportCrash",
        ips_ok,
        f"ips_before={b_cnt} ips_after={a_cnt} detail={out_rc.replace(chr(10), ' | ')[:240]}",
    )

    # 4. /usr/bin/spindump
    out_sd = run_guest(
        "rm -f /tmp/toolcheck.spin; "
        "/bin/sleep 8 >/dev/null 2>&1 & SPID=$!; "
        "/usr/bin/spindump $SPID 1 50 -o /tmp/toolcheck.spin >/tmp/toolcheck.spin.out 2>&1; "
        "SD_RC=$?; kill -9 $SPID 2>/dev/null || true; wait $SPID 2>/dev/null || true; "
        "SZ=$(wc -c < /tmp/toolcheck.spin 2>/dev/null | tr -d ' '); "
        "echo SD_RC=$SD_RC SZ=${SZ:-0}; "
        "head -n 8 /tmp/toolcheck.spin 2>/dev/null || cat /tmp/toolcheck.spin.out 2>/dev/null",
        wait_s=25.0,
    )
    m_sz = re.search(r"SZ=(\d+)", out_sd)
    sd_sz = int(m_sz.group(1)) if m_sz else 0
    sd_ok = "SD_RC=0" in out_sd and sd_sz > 32
    record(
        "spindump",
        sd_ok,
        f"size={sd_sz}B detail={out_sd.replace(chr(10), ' | ')[:240]}",
    )

    # 5. BSD/bin/open
    out_open = run_guest(
        "which open 2>&1; ls -l /bin/open /usr/bin/open 2>&1; echo OPEN_CHK_DONE",
        wait_s=15.0,
    )
    open_ok = "/open" in out_open and "No such file" not in out_open and "not found" not in out_open
    record("open", open_ok, out_open.replace("\n", " | ")[:240])

    # 6. dyld DYLD_PRINT_*
    out_dyld = run_guest(
        "DYLD_PRINT_LIBRARIES=1 /bin/echo dyld_ok 2>&1 | head -n 12",
        wait_s=20.0,
    )
    dyld_ok = "dyld:" in out_dyld or "libSystem" in out_dyld
    record("dyld_print", dyld_ok, out_dyld.replace("\n", " | ")[:240])

    (out_dir / "tool-checks.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    return results


def run_guest_self_tests(run_guest, out_dir: Path) -> Tuple[List[str], List[Tuple[str, str]]]:
    """Run all 13 synthetic fault cases + attach/summary/export/--deep inside the VM
    and validate the reports copied to the Mac shared folder."""
    passed: List[str] = []
    failed: List[Tuple[str, str]] = []
    host_base = out_dir / "self-tests"
    host_base.mkdir(parents=True, exist_ok=True)
    run_guest("rm -rf /tmp/apptrace-selftest && mkdir -p /tmp/apptrace-selftest", wait_s=15.0)

    def exec_case(name: str, guest_cmd: str, validator, wait_s: float = 45.0) -> None:
        t0 = time.monotonic()
        guest_out = f"/tmp/apptrace-selftest/{name}"
        share_rel = f"self-tests/{name}"
        try:
            cmd_out = run_guest(
                f"rm -rf {guest_out}; {guest_cmd}; echo __CASE_RC=$?",
                wait_s=wait_s,
            )
            cp_out = _copy_guest_dir_to_share(run_guest, guest_out, share_rel)
            _check("COPY_OK" in cp_out, f"failed to copy report to hostshare: {cp_out!r}")
            validator(host_base / name, cmd_out)
            dt = time.monotonic() - t0
            print(f"  [self-test] PASS  {name:26s} ({dt:.2f}s)", flush=True)
            passed.append(name)
        except Exception as exc:
            dt = time.monotonic() - t0
            print(f"  [self-test] FAIL  {name:26s} ({dt:.2f}s): {exc}", flush=True)
            failed.append((name, str(exc)))

    B = "/var/tmp/apptrace-tests"

    # 1. Normal exit + stdout/stderr separation + secret env redaction + clean run lists no problems
    def v_normal(d: Path, _out: str) -> None:
        rj, st = _load_report(d)
        _check(rj["result"] == "exited", f"expected exited, got {rj['result']}")
        _check(rj.get("exited_on_its_own") is True, f"expected exited_on_its_own=True: {rj}")
        _check(rj.get("exited_within_timeout") is True, f"expected exited_within_timeout=True: {rj}")
        _check("exited on its own within 10s timeout" in st, f"summary missing self-exit note:\n{st}")
        _check(rj["first_failure"] is None, f"unexpected failure: {rj['first_failure']}")
        _check(rj.get("possible_problems") == [], f"clean run listed problems: {rj.get('possible_problems')}")
        _check("Possible problems" not in st, f"clean run printed Possible problems:\n{st}")
        _check("No failure found." in st, "summary missing 'No failure found.'")
        _check("EDEN_UNIMPL_LOG" in st, "summary missing EDEN_UNIMPL_LOG limitation")
        out_txt = (d / "stdout.log").read_text(errors="replace")
        err_txt = (d / "stderr.log").read_text(errors="replace")
        _check("normal stdout line 1" in out_txt and "normal stderr" not in out_txt, "stdout/stderr mixed")
        _check("normal stderr line 1" in err_txt and "normal stdout" not in err_txt, "stderr/stdout mixed")
        for p in d.rglob("*"):
            if p.is_file():
                t = p.read_text(encoding="utf-8", errors="replace")
                _check("supersecret_token_999" not in t, f"token leaked into {p}")
                _check("hunter2_secret_value" not in t, f"password leaked into {p}")
        _check("TEST_API_TOKEN" in rj.get("env_redacted_keys", []), "TEST_API_TOKEN not listed as redacted")

    exec_case(
        "01_normal_exit",
        f"TEST_API_TOKEN=supersecret_token_999 USER_PASSWORD=hunter2_secret_value "
        f"/usr/bin/apptrace run --timeout 10 --out /tmp/apptrace-selftest/01_normal_exit {B}/t_normal_exit",
        v_normal,
    )

    # 2. Error exit code
    def v_error_exit(d: Path, _out: str) -> None:
        rj, _ = _load_report(d)
        _check(rj["result"] == "exited", f"got {rj['result']}")
        _check(rj["first_failure"] and rj["first_failure"]["kind"] == "nonzero_exit", f"got {rj['first_failure']}")
        _check("42" in rj["first_failure"]["detail"], f"42 missing: {rj['first_failure']}")
        _check(rj["likely_cause"] is None, "should not guess likely_cause")

    exec_case(
        "02_error_exit",
        f"/usr/bin/apptrace run --out /tmp/apptrace-selftest/02_error_exit {B}/t_error_exit",
        v_error_exit,
    )

    # 3. Abort
    def v_abort(d: Path, _out: str) -> None:
        rj, _ = _load_report(d)
        _check(rj["result"] == "crashed", f"got {rj['result']}")
        _check(rj["first_failure"] and rj["first_failure"]["kind"] == "crash_signal", f"got {rj['first_failure']}")
        _check("SIGABRT" in (rj["first_failure"]["key"] + rj["first_failure"]["detail"]), f"got {rj['first_failure']}")

    exec_case(
        "03_abort",
        f"/usr/bin/apptrace run --out /tmp/apptrace-selftest/03_abort {B}/t_abort",
        v_abort,
    )

    # 4. Bad memory access
    def v_segfault(d: Path, _out: str) -> None:
        rj, _ = _load_report(d)
        _check(rj["result"] == "crashed", f"got {rj['result']}")
        _check(rj["first_failure"] and rj["first_failure"]["kind"] == "crash_signal", f"got {rj['first_failure']}")
        s = rj["first_failure"]["key"] + rj["first_failure"]["detail"]
        _check("SIGSEGV" in s or "SIGBUS" in s, f"got {rj['first_failure']}")

    exec_case(
        "04_segfault",
        f"/usr/bin/apptrace run --out /tmp/apptrace-selftest/04_segfault {B}/t_segfault",
        v_segfault,
    )

    # 5. Objective-C exception
    def v_objc_exc(d: Path, _out: str) -> None:
        rj, _ = _load_report(d)
        _check(rj["result"] == "crashed", f"got {rj['result']}")
        _check(rj["first_failure"] and rj["first_failure"]["kind"] == "objc_exception", f"got {rj['first_failure']}")
        _check("ApptraceTestException" in rj["first_failure"]["detail"], f"got {rj['first_failure']}")

    exec_case(
        "05_objc_exception",
        f"/usr/bin/apptrace run --out /tmp/apptrace-selftest/05_objc_exception {B}/t_objc_exception",
        v_objc_exc,
    )

    # 6. Unrecognized selector
    def v_unrec_sel(d: Path, _out: str) -> None:
        rj, _ = _load_report(d)
        _check(rj["result"] == "crashed", f"got {rj['result']}")
        _check(
            rj["first_failure"] and rj["first_failure"]["kind"] == "unrecognized_selector",
            f"got {rj['first_failure']}",
        )
        _check("apptraceNonexistentControlTint" in rj["first_failure"]["key"], f"got {rj['first_failure']}")
        _check(
            rj["likely_cause"] and "apptraceNonexistentControlTint" in rj["likely_cause"],
            f"likely_cause={rj['likely_cause']}",
        )

    exec_case(
        "06_unrecognized_selector",
        f"/usr/bin/apptrace run --out /tmp/apptrace-selftest/06_unrecognized_selector {B}/t_unrecognized_selector",
        v_unrec_sel,
    )

    # 7. Missing symbol
    def v_missing_sym(d: Path, _out: str) -> None:
        rj, _ = _load_report(d)
        _check(rj["result"] == "crashed", f"got {rj['result']}")
        _check(
            rj["first_failure"] and rj["first_failure"]["kind"] == "missing_symbol",
            f"got {rj['first_failure']}",
        )
        _check("apptrace_missing_test_symbol" in rj["first_failure"]["key"], f"got {rj['first_failure']}")

    exec_case(
        "07_missing_symbol",
        f"/usr/bin/apptrace run --out /tmp/apptrace-selftest/07_missing_symbol {B}/t_missing_symbol",
        v_missing_sym,
    )

    # 8. Missing library
    def v_missing_lib(d: Path, _out: str) -> None:
        rj, _ = _load_report(d)
        _check(rj["result"] == "crashed", f"got {rj['result']}")
        _check(
            rj["first_failure"] and rj["first_failure"]["kind"] == "missing_library",
            f"got {rj['first_failure']}",
        )
        _check("libapptrace_missing.dylib" in rj["first_failure"]["key"], f"got {rj['first_failure']}")

    exec_case(
        "08_missing_library",
        f"/usr/bin/apptrace run --out /tmp/apptrace-selftest/08_missing_library {B}/t_missing_library",
        v_missing_lib,
    )

    # 9. Unfinished function
    def v_unimpl(d: Path, _out: str) -> None:
        rj, st = _load_report(d)
        _check(
            rj["first_failure"] and rj["first_failure"]["kind"] == "unfinished_function",
            f"got {rj['first_failure']}",
        )
        _check(
            "libApptraceTest::fake_unimplemented_alpha" in rj["first_failure"]["key"],
            f"got {rj['first_failure']}",
        )
        _check(
            any(g["key"] == "libApptraceTest::fake_unimplemented_beta" for g in rj.get("other_failures", [])),
            f"second unimpl site missing: {rj.get('other_failures')}",
        )
        _check("EDEN_UNIMPL_LOG" in st, "missing EDEN_UNIMPL_LOG limitation note")

    exec_case(
        "09_unimpl",
        f"/usr/bin/apptrace run --out /tmp/apptrace-selftest/09_unimpl {B}/t_unimpl",
        v_unimpl,
    )

    # 10. Hang (timeout -> spindump)
    def v_hang(d: Path, _out: str) -> None:
        rj, _ = _load_report(d)
        _check(rj["result"] == "hung", f"expected hung, got {rj['result']}")
        _check(
            rj["first_failure"] and rj["first_failure"]["kind"] == "hang_timeout",
            f"got {rj['first_failure']}",
        )
        _check(len(rj.get("spindumps", [])) >= 1, "expected at least one spindump")
        sp_file = d / rj["spindumps"][0]["file"]
        _check(sp_file.is_file() and sp_file.stat().st_size > 0, f"spindump missing/empty: {sp_file}")

    exec_case(
        "10_hang",
        f"/usr/bin/apptrace run --timeout 3 --out /tmp/apptrace-selftest/10_hang {B}/t_hang",
        v_hang,
        wait_s=45.0,
    )

    # 11. Child process that crashes
    def v_child_crash(d: Path, _out: str) -> None:
        rj, _ = _load_report(d)
        _check(rj["result"] == "crashed", f"expected crashed, got {rj['result']}")
        _check(len(rj.get("processes", [])) >= 2, f"expected >=2 procs, got {rj.get('processes')}")
        crashed_kids = [p for p in rj["processes"] if (not p["is_root"]) and p["exit_signal"] in (11, 10, 6)]
        _check(len(crashed_kids) >= 1, f"child crash signal not recorded: {rj['processes']}")

    exec_case(
        "11_child_crash",
        f"/usr/bin/apptrace run --out /tmp/apptrace-selftest/11_child_crash {B}/t_child_crash",
        v_child_crash,
    )

    # 12. 50 MB output (non-blocking, ordered, size limit reported)
    def v_50mb(d: Path, _out: str) -> None:
        rj, st = _load_report(d)
        _check(rj["result"] == "exited", f"got {rj['result']}")
        streams = rj["streams"]
        _check(streams["stdout_bytes_total"] >= 50 * 1024 * 1024, f"total bytes < 50MB: {streams}")
        _check(streams["stdout_truncated"] is True, f"expected truncated: {streams}")
        _check(streams["stdout_bytes_dropped"] > 0, f"expected dropped > 0: {streams}")
        _check("size limit" in st.lower() and "truncated" in st.lower(), "summary missing size limit notice")
        _check((d / "stdout.log").stat().st_size < 4 * 1024 * 1024, "stdout.log exceeded cap")
        prev_num = 0
        with (d / "stdout.log").open(encoding="utf-8", errors="replace") as f:
            for line in f:
                idx = line.find("LINE ")
                if idx >= 0:
                    num = int(line[idx + 5 : idx + 12])
                    _check(num == prev_num + 1, f"out-of-order line: prev={prev_num} cur={num}")
                    prev_num = num
        _check(prev_num > 1000, f"too few lines saved before limit: {prev_num}")

    exec_case(
        "12_50mb_output",
        f"/usr/bin/apptrace run --max-output-mb 1 --out /tmp/apptrace-selftest/12_50mb_output {B}/t_output_50mb",
        v_50mb,
        wait_s=60.0,
    )

    # 13. apptrace killed in the middle -> summary recovers from disk
    def v_killed(d: Path, out: str) -> None:
        _check((d / "meta.json").is_file(), "meta.json missing after SIGKILL")
        _check((d / "stdout.log").is_file() and (d / "stdout.log").stat().st_size > 0, "stdout.log empty")
        _check((d / "processes.jsonl").is_file(), "processes.jsonl missing after SIGKILL")
        _check("HANG_READY" in (d / "stdout.log").read_text(errors="replace"), "HANG_READY not flushed before kill")
        _check("Result: still running" in out, f"summary did not report still running: {out[:300]!r}")

    exec_case(
        "13_killed_midrun",
        f"/usr/bin/apptrace run --timeout 30 --out /tmp/apptrace-selftest/13_killed_midrun {B}/t_hang "
        f">/tmp/apptrace-selftest/13.out 2>&1 & APID=$!; "
        f"sleep 2; kill -9 $APID 2>/dev/null || true; wait $APID 2>/dev/null || true; "
        f"/usr/bin/apptrace summary /tmp/apptrace-selftest/13_killed_midrun; "
        f"killall -9 t_hang 2>/dev/null || true",
        v_killed,
        wait_s=45.0,
    )

    # 14. attach + summary + export (with privacy warning)
    def v_attach_export(d: Path, out: str) -> None:
        rj, st = _load_report(d)
        _check(rj["mode"] == "attach", f"expected attach, got {rj['mode']}")
        _check("not available" in st.lower() and "before attach" in st.lower(), "attach summary missing earlier-output note")
        _check("file names and personal data" in out.lower(), f"export missing privacy warning: {out!r}")
        zp = d / "export.zip"
        _check(zp.is_file(), "export.zip missing")
        with zipfile.ZipFile(zp, "r") as zf:
            names = zf.namelist()
            _check(any(n.endswith("summary.txt") for n in names), f"summary.txt missing in zip: {names}")
            _check(any(n.endswith("report.json") for n in names), f"report.json missing in zip: {names}")

    exec_case(
        "14_attach_and_export",
        f"{B}/t_hang >/dev/null 2>&1 & TPID=$!; sleep 1; "
        f"/usr/bin/apptrace attach --timeout 2 --out /tmp/apptrace-selftest/14_attach_and_export $TPID; "
        f"kill -9 $TPID 2>/dev/null || true; wait $TPID 2>/dev/null || true; "
        f"/usr/bin/apptrace export /tmp/apptrace-selftest/14_attach_and_export "
        f"/tmp/apptrace-selftest/14_attach_and_export/export.zip 2>&1",
        v_attach_export,
        wait_s=45.0,
    )

    # 15. --deep dyld tracing
    def v_deep(d: Path, _out: str) -> None:
        rj, _ = _load_report(d)
        _check(rj["deep"] is True, "deep flag not recorded")
        err_txt = (d / "stderr.log").read_text(errors="replace")
        _check("dyld:" in err_txt or "libSystem" in err_txt, "no dyld lines captured in --deep mode")

    exec_case(
        "15_deep_dyld",
        f"/usr/bin/apptrace run --deep --out /tmp/apptrace-selftest/15_deep_dyld {B}/t_normal_exit",
        v_deep,
    )

    # 16. Generic error lines on stdout/stderr with exit 0 within timeout
    def v_possible_problems(d: Path, _out: str) -> None:
        rj, st = _load_report(d)
        _check(rj["result"] == "exited", f"expected exited, got {rj['result']}")
        _check(rj.get("exited_on_its_own") is True, "expected exited_on_its_own=True")
        _check(rj.get("exited_within_timeout") is True, "expected exited_within_timeout=True")
        _check("exited on its own within 10s timeout" in st, f"missing self-exit note:\n{st}")
        _check(rj["first_failure"] is None, f"expected no confirmed first_failure: {rj['first_failure']}")
        probs = rj.get("possible_problems", [])
        _check(len(probs) >= 3, f"expected >=3 possible_problems: {probs}")
        _check("Possible problems (unconfirmed):" in st, f"missing Possible problems section:\n{st}")
        _check("stdout.log:2" in st and "stderr.log:4" in st, f"missing file:line citations:\n{st}")

    exec_case(
        "16_possible_problems_exit0",
        f"/usr/bin/apptrace run --timeout 10 --out /tmp/apptrace-selftest/16_possible_problems_exit0 "
        f"{B}/t_generic_error_exit0",
        v_possible_problems,
    )

    return passed, failed


def run_single_app(
    run_guest,
    watcher: SerialWatcher,
    qmp: Optional[QMPDriver],
    app: dict,
    out_dir: Path,
    timeout_s: int,
    deep: bool,
    baseline_pids: Optional[set] = None,
) -> dict:
    """Run /usr/bin/apptrace on one unmodified app inside the already-running VM
    via gui/501 (uniformly for every app, zero app-specific code)."""
    app_id = app["id"]
    guest_app_path = app["guest_path"]
    safe_id = _sanitize_label(app_id)
    label = f"com.eden.apptrace.{safe_id}"
    plist_path = f"/tmp/apptrace-agent-{safe_id}.plist"
    agent_log = f"/tmp/apptrace-agent-{safe_id}.log"
    guest_out = f"/tmp/apptrace-out/{safe_id}"
    done_file = f"/tmp/apptrace-out/{safe_id}.rc"
    eden_home = "/Users/eden"

    t0 = time.monotonic()

    deep_flag = " --deep" if deep else ""
    shell_cmd = (
        f"/usr/bin/apptrace run --timeout {timeout_s}{deep_flag} "
        f"--out {shlex.quote(guest_out)} {shlex.quote(guest_app_path)}; "
        f"printf '%d\\n' $? > {shlex.quote(done_file)}"
    )
    plist_raw = build_uid501_launchagent_plist(
        label=label,
        program_args=["/bin/sh", "-c", shell_cmd],
        home_dir=eden_home,
        log_path=agent_log,
    ).decode("utf-8")
    # Collapse tabs/newlines so interactive serial /bin/sh never triggers tab-completion
    plist_xml = " ".join(ln.strip() for ln in plist_raw.splitlines() if ln.strip())

    boot_out = run_guest(
        f"mkdir -p /tmp/apptrace-out; "
        f"chmod 0777 /tmp/apptrace-out 2>/dev/null || true; "
        f"rm -rf {shlex.quote(guest_out)} {shlex.quote(done_file)} {shlex.quote(agent_log)}; "
        f": > {shlex.quote(agent_log)}; chmod 0666 {shlex.quote(agent_log)}; "
        f"printf '%s' {shlex.quote(plist_xml)} > {shlex.quote(plist_path)}; "
        f"chmod 0644 {shlex.quote(plist_path)}; "
        f"/bin/launchctl bootout gui/501/{label} 2>/dev/null || true; "
        f"/bin/launchctl bootstrap gui/501 {shlex.quote(plist_path)} 2>&1; echo BOOT_RC=$?",
        wait_s=20.0,
    )
    print(f"  [{app_id}] launched via gui/501 ({guest_app_path}): {boot_out.strip()}", flush=True)

    # Poll until apptrace writes its completion exit code (allow headroom for spindump + syslog)
    poll_deadline = time.monotonic() + timeout_s + 55.0
    apptrace_rc: Optional[int] = None
    captured_mid_shot = False
    mid_png = out_dir / f"{app_id}-mid.png"
    end_png = out_dir / f"{app_id}-end.png"
    winlist_samples: List[str] = []
    while time.monotonic() < poll_deadline:
        watcher.pump(1.5)
        if not captured_mid_shot and (time.monotonic() - t0) >= min(4.0, max(2.0, timeout_s / 5.0)):
            if qmp is not None:
                try:
                    qmp.screendump(mid_png, as_png=True)
                except Exception:
                    pass
            wl_out = run_guest(
                "test -x /usr/local/bin/apptrace-winlist && /usr/local/bin/apptrace-winlist 2>&1 || true",
                wait_s=15.0,
            )
            if wl_out:
                winlist_samples.append(wl_out)
            captured_mid_shot = True
        st = run_guest(
            f"test -f {shlex.quote(done_file)} && cat {shlex.quote(done_file)} || echo __WAIT__",
            wait_s=15.0,
        )
        if "__WAIT__" not in st and st.strip():
            m = re.search(r"(-?\d+)", st)
            apptrace_rc = int(m.group(1)) if m else -1
            break

    wl_end = run_guest(
        "test -x /usr/local/bin/apptrace-winlist && /usr/local/bin/apptrace-winlist 2>&1 || true",
        wait_s=15.0,
    )
    if wl_end:
        winlist_samples.append(wl_end)

    if qmp is not None:
        try:
            qmp.screendump(end_png, as_png=True)
        except Exception:
            pass

    # Clean up LaunchAgent and ensure report exists even if apptrace hung past deadline
    run_guest(f"/bin/launchctl bootout gui/501/{label} 2>/dev/null || true", wait_s=15.0)
    if apptrace_rc is None:
        run_guest(f"/usr/bin/apptrace summary {shlex.quote(guest_out)} >/dev/null 2>&1 || true", wait_s=20.0)

    # Copy report folder + agent stdout/stderr to Mac shared folder
    cp_out = _copy_guest_dir_to_share(run_guest, guest_out, app_id)
    run_guest(
        f"cp {shlex.quote(agent_log)} /mnt/hostshare/{shlex.quote(app_id)}/agent.log 2>/dev/null || true; sync",
        wait_s=15.0,
    )

    elapsed_s = time.monotonic() - t0

    # Clean up any lingering tracked processes between apps WITHOUT rebooting
    host_report_dir = out_dir / app_id
    lingering_pids: List[int] = []
    procs_file = host_report_dir / "processes.jsonl"
    if procs_file.is_file():
        for ln in procs_file.read_text(encoding="utf-8", errors="replace").splitlines():
            try:
                obj = json.loads(ln)
                pid = int(obj.get("pid", 0))
                if pid > 1 and pid not in lingering_pids:
                    lingering_pids.append(pid)
            except Exception:
                pass
    if lingering_pids:
        pids_str = " ".join(str(p) for p in lingering_pids)
        run_guest(f"kill -9 {pids_str} 2>/dev/null || true", wait_s=10.0)

    tracked_pid_set = set(lingering_pids)
    combined_winlist = "\n".join(winlist_samples)
    matched_windows = parse_window_list_output(
        combined_winlist,
        tracked_pids=tracked_pid_set if tracked_pid_set else None,
        baseline_pids=baseline_pids,
    )
    window_shown = len(matched_windows) > 0
    shot_info = evaluate_screenshots(out_dir / "01-desktop.png", mid_png, end_png)
    screenshot_identical = shot_info["screenshot_identical_to_desktop"]

    summary_path = host_report_dir / "summary.txt"
    report_json_path = host_report_dir / "report.json"
    summary_text = summary_path.read_text(encoding="utf-8", errors="replace") if summary_path.is_file() else ""
    report_obj = {}
    if report_json_path.is_file():
        try:
            report_obj = json.loads(report_json_path.read_text(encoding="utf-8", errors="replace"))
        except Exception:
            pass

    print(
        f"\n--- [{app_id}] command-to-report: {elapsed_s:.2f}s "
        f"(apptrace_rc={apptrace_rc}, copy={'OK' if 'COPY_OK' in cp_out else 'FAIL'}, "
        f"window_shown={window_shown}, windows={len(matched_windows)}) ---",
        flush=True,
    )
    if screenshot_identical is True:
        print(
            f"  [FLAG] [{app_id}] screenshot is identical to the empty desktop (01-desktop.png)",
            flush=True,
        )
    if summary_text:
        print(summary_text.rstrip(), flush=True)
    else:
        print(f"  WARNING: summary.txt missing at {summary_path}", flush=True)
    print(f"--- end [{app_id}] ---\n", flush=True)

    return {
        "app_id": app_id,
        "guest_path": guest_app_path,
        "report_dir": str(host_report_dir),
        "elapsed_s": round(elapsed_s, 3),
        "apptrace_rc": apptrace_rc,
        "copy_ok": "COPY_OK" in cp_out,
        "result": report_obj.get("result", ""),
        "first_failure": report_obj.get("first_failure"),
        "likely_cause": report_obj.get("likely_cause"),
        "window_shown": window_shown,
        "windows": matched_windows,
        "screenshot_identical_to_desktop": screenshot_identical,
        "screenshots": shot_info,
    }


def main() -> int:
    ap = argparse.ArgumentParser(description="Single-boot multi-app apptrace runner for EdenOS")
    ap.add_argument("--repo-root", required=True)
    ap.add_argument("--sysroot", default="")
    ap.add_argument("--arch", default="arm64")
    ap.add_argument("--img-dir", required=True)
    ap.add_argument("--qmp-pipe", required=True)
    ap.add_argument("--out-dir", required=True)
    ap.add_argument("--apps-spec", required=True)
    ap.add_argument("--timeout-s", type=int, default=30)
    ap.add_argument("--deep", action="store_true")
    ap.add_argument("--verify-tools", action="store_true")
    ap.add_argument("--self-tests", action="store_true")
    args = ap.parse_args()

    out_dir = Path(args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    apps = json.loads(Path(args.apps_spec).read_text(encoding="utf-8")).get("apps", [])

    qemu_cmd = [
        "/bin/sh",
        str(Path(args.repo_root) / "tools" / "qemu" / "eden-desktop.sh"),
        "--arch",
        args.arch,
        "--autologin",
        "--headless",
        "--preset",
        "1280x800",
        "--hidpi",
        "1",
        "--reuse-img",
        "--img-dir",
        str(args.img_dir),
        "--qmp",
        f"pipe:{args.qmp_pipe}",
        "--share",
        str(out_dir),
    ]

    qemu_err = open(out_dir / "qemu.stderr", "wb")
    for _s in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(_s, lambda *_: sys.exit(143))

    boot_t0 = time.monotonic()
    proc = subprocess.Popen(
        qemu_cmd,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=qemu_err,
        bufsize=0,
        start_new_session=True,
    )
    atexit.register(lambda: proc.poll() is None and os.killpg(proc.pid, signal.SIGKILL))
    watcher = SerialWatcher(proc, out_dir / "serial.log")
    qmp: Optional[QMPDriver] = None
    seq = 0

    def run_guest(cmd: str, wait_s: float = 30.0) -> str:
        nonlocal seq
        seq += 1
        bmark = f"__AT_B_{seq}__"
        emark = f"__AT_E_{seq}__"
        start_pos = len(watcher.buf)
        payload = f"printf '\\n__AT_''B_{seq}__\\n'; {cmd}; printf '\\n__AT_''E_{seq}__\\n'"
        raw = ("\n" + payload + "\n").encode("utf-8")
        for i in range(0, len(raw), 40):
            proc.stdin.write(raw[i : i + 40])
            proc.stdin.flush()
            watcher.pump(0.015)
        m = watcher.wait_for(re.escape(emark), wait_s, lookback=max(0, len(watcher.buf) - start_pos))
        if not m:
            return ""
        txt = watcher.text(start_pos)
        ei = txt.rfind(emark)
        bi = txt.rfind(bmark, 0, ei)
        if bi < 0 or ei <= bi:
            return ""
        return txt[bi + len(bmark) : ei].strip()

    git_full, git_short = _git_head(Path(args.repo_root))
    sysroot_path = Path(args.sysroot) if args.sysroot else None
    host_sls_sha = (
        _sha256_file(sysroot_path / "System/Library/CoreServices/SkyLightServer")
        if sysroot_path
        else ""
    )
    host_ak_sha = (
        _sha256_file(sysroot_path / "System/Library/Frameworks/AppKit.framework/Versions/C/AppKit")
        if sysroot_path
        else ""
    )

    manifest: Dict[str, object] = {
        "vm_boots": 1,
        "git_commit": git_full,
        "git_commit_short": git_short,
        "arch": args.arch,
        "timeout_s": args.timeout_s,
        "deep": args.deep,
        "out_dir": str(out_dir),
        "checksums": {
            "host_skylight_server_sha256": host_sls_sha,
            "host_appkit_sha256": host_ak_sha,
            "guest_skylight_server_sha256": "",
            "guest_appkit_sha256": "",
        },
        "reports_unreliable": False,
        "unreliable_reason": "",
        "tool_checks": {},
        "self_tests": {"passed": [], "failed": []},
        "apps": [],
    }
    overall_ok = True

    try:
        qmp = QMPDriver.connect_pipe(args.qmp_pipe, slow_mode=False)
        hmp_status = qmp.human_monitor_command("info status").strip()
        print(f"[apptrace-run] QMP connected ({hmp_status})", flush=True)

        # 1. Serial login -> /bin/sh
        if not watcher.wait_for(r"login:", 120, lookback=8192):
            raise RuntimeError("timed out waiting for serial login:")
        watcher.send_command("root")
        if not watcher.wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30, lookback=8192):
            raise RuntimeError("timed out waiting for root shell prompt")
        watcher.send_command("exec /bin/sh")
        watcher.send_command("echo APPTRACE_SH_OK")
        if not watcher.wait_for(r"(?:^|\n)APPTRACE_SH_OK(?:\r?\n|$)", 20):
            raise RuntimeError("timed out switching to /bin/sh")

        # 2. Wait for desktop session readiness
        dl = time.monotonic() + 45.0
        desk_ready = False
        while time.monotonic() < dl:
            st = run_guest(
                "test -f /tmp/systemuiserver.ready && test -f /tmp/dock.ready && echo DESK_READY || echo WAIT",
                wait_s=15.0,
            )
            if "DESK_READY" in st:
                desk_ready = True
                break
            watcher.pump(1.5)
        if not desk_ready:
            run_guest(
                "ps -axo comm | grep -q '[h]idd' || (/usr/libexec/hidd >/tmp/hidd.log 2>&1 </dev/null &); "
                "ps -axo comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 </dev/null &)",
                wait_s=20.0,
            )
            watcher.pump(2.0)
            run_guest(
                "ps -axo comm | grep -q '[S]ystemUIServer' || (/System/Library/CoreServices/SystemUIServer >/tmp/sui.log 2>&1 </dev/null &); "
                "ps -axo comm | grep -q '[D]ock' || (/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock >/tmp/dock.log 2>&1 </dev/null &)",
                wait_s=20.0,
            )
            watcher.pump(3.0)

        run_guest("killall -9 alacritty 2>/dev/null || true", wait_s=15.0)
        watcher.pump(0.5)
        baseline_pids = _collect_guest_pids(run_guest)

        # Capture baseline desktop screenshot and verify in-guest binary checksums
        if qmp is not None:
            try:
                qmp.screendump(out_dir / "01-desktop.png", as_png=True)
            except Exception:
                pass
        guest_sums = run_guest(
            "shasum -a 256 /System/Library/CoreServices/SkyLightServer "
            "/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit 2>&1 || true",
            wait_s=15.0,
        )
        for ln in guest_sums.splitlines():
            parts = ln.strip().split()
            if len(parts) >= 2 and len(parts[0]) == 64:
                if parts[1].endswith("SkyLightServer"):
                    manifest["checksums"]["guest_skylight_server_sha256"] = parts[0]
                elif parts[1].endswith("AppKit"):
                    manifest["checksums"]["guest_appkit_sha256"] = parts[0]
        print(
            f"[apptrace-run] commit={git_short} "
            f"SkyLightServer={manifest['checksums']['guest_skylight_server_sha256'] or host_sls_sha} "
            f"AppKit={manifest['checksums']['guest_appkit_sha256'] or host_ak_sha}",
            flush=True,
        )

        # 3. Mount host shared folder inside guest
        mnt_out = run_guest(
            "mkdir -p /mnt/hostshare && /sbin/mount_virtiofs edenhost /mnt/hostshare 2>&1; "
            "echo MNT_RC=$?; "
            "printf 'guest-ready\\n' > /mnt/hostshare/.guest-ready 2>&1; sync",
            wait_s=20.0,
        )
        guest_ready_file = out_dir / ".guest-ready"
        if not guest_ready_file.is_file():
            raise RuntimeError(f"virtio-9p shared folder mount failed: {mnt_out}")
        guest_ready_file.unlink(missing_ok=True)
        boot_s = time.monotonic() - boot_t0
        manifest["boot_s"] = round(boot_s, 3)
        print(f"[apptrace-run] VM ready + hostshare mounted in {boot_s:.2f}s (single boot)", flush=True)

        # 4. Optional existing-tool verification
        if args.verify_tools:
            manifest["tool_checks"] = run_tool_checks(run_guest, out_dir, has_self_tests=args.self_tests)

        # 5. Optional 13 synthetic fault tests + attach/export/--deep inside guest
        unreliable = False
        unreliable_reason = ""
        if args.self_tests:
            p_list, f_list = run_guest_self_tests(run_guest, out_dir)
            manifest["self_tests"] = {"passed": p_list, "failed": f_list}
            print(
                f"[apptrace-run] guest self-tests: {len(p_list)} passed, {len(f_list)} failed",
                flush=True,
            )
            if f_list:
                overall_ok = False
                unreliable = True
                unreliable_reason = "guest self-tests failed: " + ", ".join(n for n, _ in f_list)
                manifest["reports_unreliable"] = True
                manifest["unreliable_reason"] = unreliable_reason
                print(
                    f"[apptrace-run] WARNING: {unreliable_reason}; "
                    f"still collecting app reports, marked UNRELIABLE.",
                    flush=True,
                )

        # 6. Run apptrace on every chosen app IN TURN inside the same running VM
        app_results: List[dict] = []
        for idx, app in enumerate(apps, 1):
            reset_vm_state_between_apps(run_guest, baseline_pids)
            app_timeout = int(app.get("timeout_s") or args.timeout_s)
            print(
                f"[apptrace-run] ({idx}/{len(apps)}) tracing {app['id']} "
                f"(timeout={app_timeout}s) in live VM (clean state, no reboot)...",
                flush=True,
            )
            res = run_single_app(
                run_guest=run_guest,
                watcher=watcher,
                qmp=qmp,
                app=app,
                out_dir=out_dir,
                timeout_s=app_timeout,
                deep=args.deep,
                baseline_pids=baseline_pids,
            )
            res["timeout_s"] = app_timeout
            res["unreliable"] = unreliable
            if unreliable:
                res["unreliable_reason"] = unreliable_reason
                try:
                    (Path(res["report_dir"]) / "UNRELIABLE.txt").write_text(
                        f"WARNING: App report marked UNRELIABLE ({unreliable_reason}).\n",
                        encoding="utf-8",
                    )
                except Exception:
                    pass
            app_results.append(res)
            if not res["copy_ok"]:
                overall_ok = False
        manifest["apps"] = app_results

        panics, _ = watcher.check_panics_and_crashes()
        manifest["kernel_panics"] = panics
        if panics:
            print(f"[apptrace-run] WARNING: kernel panic detected: {panics}", flush=True)
            overall_ok = False

        watcher.send_command("sync; halt -q")
        watcher.pump(1.5)

    except Exception as exc:
        print(f"[apptrace-run] ERROR: {exc}", flush=True)
        manifest["error"] = str(exc)
        overall_ok = False
    finally:
        terminate_qemu(proc, qmp)
        watcher.close()
        qemu_err.close()

    (out_dir / "run-manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )
    print(f"[apptrace-run] Done. Reports saved in: {out_dir}", flush=True)
    return 0 if overall_ok else 1


if __name__ == "__main__":
    sys.exit(main())
