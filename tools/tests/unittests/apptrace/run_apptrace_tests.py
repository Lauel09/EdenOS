#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""
run_apptrace_tests.py -- Verify all 13 synthetic fault cases + attach/summary/export/privacy
against `apptrace` (runs both natively on macOS host and inside EdenOS VM).
"""

import argparse
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import zipfile
from pathlib import Path


def run_cmd(cmd, env=None, timeout=60, cwd=None):
    return subprocess.run(
        cmd,
        env=env,
        cwd=cwd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        timeout=timeout,
    )


def load_report(report_dir: Path):
    rjson = json.loads((report_dir / "report.json").read_text(encoding="utf-8", errors="replace"))
    summary = (report_dir / "summary.txt").read_text(encoding="utf-8", errors="replace")
    return rjson, summary


def check(cond: bool, msg: str):
    if not cond:
        raise AssertionError(msg)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--apptrace", required=True, help="Path to apptrace binary")
    ap.add_argument("--bindir", required=True, help="Directory with compiled t_* fault binaries")
    ap.add_argument("--workdir", default="", help="Optional output directory for test reports")
    args = ap.parse_args()

    apptrace = str(Path(args.apptrace).resolve())
    bindir = Path(args.bindir).resolve()
    work = Path(args.workdir) if args.workdir else Path(tempfile.mkdtemp(prefix="apptrace-suite-"))
    work.mkdir(parents=True, exist_ok=True)
    # Keep synthetic crash tests fast when macOS does not generate a .ips;
    # case 17 explicitly overrides APPTRACE_IPS_WAIT_MS to test delayed/missing .ips.
    os.environ.setdefault("APPTRACE_IPS_WAIT_MS", "300")

    passed = []
    failed = []

    def run_case(name, fn):
        t0 = time.monotonic()
        try:
            fn(work / name)
            dt = time.monotonic() - t0
            print(f"PASS  {name:28s} ({dt:.2f}s)")
            passed.append(name)
        except Exception as exc:
            dt = time.monotonic() - t0
            print(f"FAIL  {name:28s} ({dt:.2f}s): {exc}")
            failed.append((name, str(exc)))

    # 1. Normal exit + stdout/stderr separation + secret env redaction + clean run lists no problems
    def case_normal_exit(out: Path):
        env = os.environ.copy()
        env["TEST_API_TOKEN"] = "supersecret_token_999"
        env["USER_PASSWORD"] = "hunter2_secret_value"
        r = run_cmd([apptrace, "run", "--timeout", "10", "--out", str(out),
                     str(bindir / "t_normal_exit")], env=env)
        check(r.returncode == 0, f"apptrace exit {r.returncode}: {r.stderr}")
        rj, st = load_report(out)
        check(rj["result"] == "exited", f"expected exited, got {rj['result']}")
        check(rj.get("exited_on_its_own") is True, f"expected exited_on_its_own=True: {rj}")
        check(rj.get("exited_within_timeout") is True, f"expected exited_within_timeout=True: {rj}")
        check("exited on its own within 10s timeout" in st,
              f"summary did not state self-exit within timeout:\n{st}")
        check(rj["first_failure"] is None, f"unexpected failure: {rj['first_failure']}")
        check(rj["likely_cause"] is None, f"unexpected likely_cause: {rj['likely_cause']}")
        check(rj.get("possible_problems") == [],
              f"clean run must list no possible_problems, got {rj.get('possible_problems')}")
        check("Possible problems" not in st,
              f"clean run must not print Possible problems section:\n{st}")
        check("No failure found." in st, "summary missing 'No failure found.'")
        check("EDEN_UNIMPL_LOG" in st, "summary missing EDEN_UNIMPL_LOG limitation")
        stdout_log = (out / "stdout.log").read_text()
        stderr_log = (out / "stderr.log").read_text()
        check("normal stdout line 1" in stdout_log and "normal stderr" not in stdout_log,
              "stdout/stderr not kept separate")
        check("normal stderr line 1" in stderr_log and "normal stdout" not in stderr_log,
              "stderr/stdout not kept separate")
        # Secret env values must never appear anywhere in report folder
        for p in out.rglob("*"):
            if p.is_file():
                txt = p.read_text(encoding="utf-8", errors="replace")
                check("supersecret_token_999" not in txt, f"secret token leaked into {p}")
                check("hunter2_secret_value" not in txt, f"password leaked into {p}")
        check("TEST_API_TOKEN" in rj["env_redacted_keys"], "TEST_API_TOKEN not listed in env_redacted_keys")

    # 2. Error exit code
    def case_error_exit(out: Path):
        r = run_cmd([apptrace, "run", "--out", str(out), str(bindir / "t_error_exit")])
        check(r.returncode == 0, f"apptrace exit {r.returncode}")
        rj, st = load_report(out)
        check(rj["result"] == "exited", f"expected exited, got {rj['result']}")
        check(rj["first_failure"] is not None, "expected first_failure")
        check(rj["first_failure"]["kind"] == "nonzero_exit", f"wrong kind: {rj['first_failure']}")
        check("42" in rj["first_failure"]["detail"], f"exit code 42 missing: {rj['first_failure']}")
        check(rj["likely_cause"] is None, "should not guess likely_cause on generic nonzero exit")

    # 3. Abort
    def case_abort(out: Path):
        r = run_cmd([apptrace, "run", "--out", str(out), str(bindir / "t_abort")])
        check(r.returncode == 0, f"apptrace exit {r.returncode}")
        rj, _ = load_report(out)
        check(rj["result"] == "crashed", f"expected crashed, got {rj['result']}")
        check(rj["first_failure"]["kind"] == "crash_signal", f"wrong kind: {rj['first_failure']}")
        check("SIGABRT" in rj["first_failure"]["detail"] or "SIGABRT" in rj["first_failure"]["key"],
              f"SIGABRT missing: {rj['first_failure']}")

    # 4. Bad memory access
    def case_segfault(out: Path):
        r = run_cmd([apptrace, "run", "--out", str(out), str(bindir / "t_segfault")])
        check(r.returncode == 0, f"apptrace exit {r.returncode}")
        rj, _ = load_report(out)
        check(rj["result"] == "crashed", f"expected crashed, got {rj['result']}")
        check(rj["first_failure"]["kind"] == "crash_signal", f"wrong kind: {rj['first_failure']}")
        sig_ok = any(s in (rj["first_failure"]["key"] + rj["first_failure"]["detail"])
                     for s in ("SIGSEGV", "SIGBUS"))
        check(sig_ok, f"expected SIGSEGV/SIGBUS: {rj['first_failure']}")

    # 5. Objective-C exception
    def case_objc_exception(out: Path):
        r = run_cmd([apptrace, "run", "--out", str(out), str(bindir / "t_objc_exception")])
        check(r.returncode == 0, f"apptrace exit {r.returncode}")
        rj, _ = load_report(out)
        check(rj["result"] == "crashed", f"expected crashed, got {rj['result']}")
        check(rj["first_failure"]["kind"] == "objc_exception", f"wrong kind: {rj['first_failure']}")
        check("ApptraceTestException" in rj["first_failure"]["detail"],
              f"exception name missing: {rj['first_failure']}")

    # 6. Unrecognized selector
    def case_unrecognized_selector(out: Path):
        r = run_cmd([apptrace, "run", "--out", str(out), str(bindir / "t_unrecognized_selector")])
        check(r.returncode == 0, f"apptrace exit {r.returncode}")
        rj, _ = load_report(out)
        check(rj["result"] == "crashed", f"expected crashed, got {rj['result']}")
        check(rj["first_failure"]["kind"] == "unrecognized_selector",
              f"expected unrecognized_selector first, got {rj['first_failure']}")
        check("apptraceNonexistentControlTint" in rj["first_failure"]["key"],
              f"selector missing from key: {rj['first_failure']}")
        check(rj["likely_cause"] is not None and "apptraceNonexistentControlTint" in rj["likely_cause"],
              f"likely_cause missing selector: {rj['likely_cause']}")

    # 7. Missing symbol
    def case_missing_symbol(out: Path):
        r = run_cmd([apptrace, "run", "--out", str(out), str(bindir / "t_missing_symbol")])
        check(r.returncode == 0, f"apptrace exit {r.returncode}")
        rj, _ = load_report(out)
        check(rj["result"] == "crashed", f"expected crashed, got {rj['result']}")
        check(rj["first_failure"]["kind"] == "missing_symbol",
              f"expected missing_symbol first, got {rj['first_failure']}")
        check("apptrace_missing_test_symbol" in rj["first_failure"]["key"],
              f"symbol missing: {rj['first_failure']}")

    # 8. Missing library
    def case_missing_library(out: Path):
        r = run_cmd([apptrace, "run", "--out", str(out), str(bindir / "t_missing_library")])
        check(r.returncode == 0, f"apptrace exit {r.returncode}")
        rj, _ = load_report(out)
        check(rj["result"] == "crashed", f"expected crashed, got {rj['result']}")
        check(rj["first_failure"]["kind"] == "missing_library",
              f"expected missing_library first, got {rj['first_failure']}")
        check("libapptrace_missing.dylib" in rj["first_failure"]["key"],
              f"library missing: {rj['first_failure']}")

    # 9. Unfinished function ([EDEN-UNIMPL])
    def case_unimpl(out: Path):
        r = run_cmd([apptrace, "run", "--out", str(out), str(bindir / "t_unimpl")])
        check(r.returncode == 0, f"apptrace exit {r.returncode}")
        rj, st = load_report(out)
        check(rj["first_failure"] is not None, "expected unfinished_function failure")
        check(rj["first_failure"]["kind"] == "unfinished_function",
              f"wrong kind: {rj['first_failure']}")
        check("libApptraceTest::fake_unimplemented_alpha" in rj["first_failure"]["key"],
              f"wrong key: {rj['first_failure']}")
        check(any(g["key"] == "libApptraceTest::fake_unimplemented_beta"
                  for g in rj["other_failures"]),
              f"second unimpl site missing: {rj['other_failures']}")
        check("EDEN_UNIMPL_LOG" in st, "missing EDEN_UNIMPL_LOG limitation note")

    # 10. Hang + timeout + spindump
    def case_hang(out: Path):
        r = run_cmd([apptrace, "run", "--timeout", "2", "--out", str(out), str(bindir / "t_hang")],
                    timeout=30)
        check(r.returncode == 0, f"apptrace exit {r.returncode}")
        rj, _ = load_report(out)
        check(rj["result"] == "hung", f"expected hung, got {rj['result']}")
        check(rj["first_failure"]["kind"] == "hang_timeout", f"wrong kind: {rj['first_failure']}")
        check(len(rj["spindumps"]) >= 1, f"expected >= 1 spindump, got {rj['spindumps']}")
        sp_path = out / rj["spindumps"][0]["file"]
        check(sp_path.is_file() and sp_path.stat().st_size > 0, f"spindump missing/empty: {sp_path}")

    # 11. Child process that crashes
    def case_child_crash(out: Path):
        r = run_cmd([apptrace, "run", "--out", str(out), str(bindir / "t_child_crash")])
        check(r.returncode == 0, f"apptrace exit {r.returncode}")
        rj, _ = load_report(out)
        check(len(rj["processes"]) >= 2, f"expected >= 2 processes, got {rj['processes']}")
        children = [p for p in rj["processes"] if not p["is_root"]]
        check(any(p["exit_signal"] in (signal.SIGSEGV, signal.SIGBUS) for p in children),
              f"child crash signal not recorded: {children}")
        check(rj["result"] == "crashed", f"expected crashed, got {rj['result']}")
        check(rj["first_failure"]["kind"] == "crash_signal", f"wrong kind: {rj['first_failure']}")

    # 12. 50 MB of output (non-blocking, ordered, size limit reported)
    def case_output_50mb(out: Path):
        t0 = time.monotonic()
        r = run_cmd([apptrace, "run", "--max-output-mb", "4", "--out", str(out),
                     str(bindir / "t_output_50mb")], timeout=30)
        elapsed = time.monotonic() - t0
        check(r.returncode == 0, f"apptrace exit {r.returncode}")
        check(elapsed < 20.0, f"50 MB stream took too long ({elapsed:.2f}s)")
        rj, st = load_report(out)
        check(rj["result"] == "exited", f"expected exited, got {rj['result']}")
        check(rj["streams"]["stdout_truncated"] is True, "stdout_truncated should be true")
        check(rj["streams"]["stdout_bytes_total"] >= 50 * 1024 * 1024,
              f"expected >= 50MB drained, got {rj['streams']['stdout_bytes_total']}")
        check(rj["streams"]["stdout_bytes_dropped"] > 40 * 1024 * 1024,
              f"expected >40MB dropped, got {rj['streams']['stdout_bytes_dropped']}")
        check("size limit" in st.lower() and "truncated" in st.lower(),
              "summary does not report truncation")
        # Verify strict line order for saved lines
        prev_num = 0
        with (out / "stdout.log").open() as f:
            for line in f:
                idx = line.find("LINE ")
                if idx >= 0:
                    num = int(line[idx + 5 : idx + 12])
                    check(num == prev_num + 1, f"out-of-order or lost line: prev={prev_num} cur={num}")
                    prev_num = num
        check(prev_num > 10000, f"too few lines saved before limit: {prev_num}")

    # 13. apptrace killed mid-run (SIGKILL) -> report survives + `apptrace summary` works
    def case_killed_midrun(out: Path):
        proc = subprocess.Popen(
            [apptrace, "run", "--out", str(out), str(bindir / "t_hang")],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        child_pid = None
        try:
            # Wait until HANG_READY is flushed into stdout.log on disk
            deadline = time.monotonic() + 5.0
            while time.monotonic() < deadline:
                slog = out / "stdout.log"
                if slog.is_file():
                    txt = slog.read_text(encoding="utf-8", errors="replace")
                    if "HANG_READY pid=" in txt:
                        for tok in txt.split():
                            if tok.startswith("pid="):
                                child_pid = int(tok.split("=", 1)[1])
                        break
                time.sleep(0.05)
            check(child_pid is not None, "t_hang did not flush HANG_READY to disk before kill")
            proc.send_signal(signal.SIGKILL)
            proc.wait(timeout=5)
        finally:
            if child_pid:
                try:
                    os.kill(child_pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
        check((out / "meta.json").is_file(), "meta.json missing after SIGKILL")
        check((out / "stdout.log").is_file(), "stdout.log missing after SIGKILL")
        check((out / "processes.jsonl").is_file(), "processes.jsonl missing after SIGKILL")

        # `apptrace summary` must reconstruct/print cleanly with "still running"
        rs = run_cmd([apptrace, "summary", str(out)])
        check(rs.returncode == 0, f"apptrace summary failed: {rs.stderr}")
        check("Result: still running" in rs.stdout, f"expected 'still running':\n{rs.stdout}")

    # 14. attach + summary + export + --deep
    def case_attach_and_export(out: Path):
        target = subprocess.Popen([str(bindir / "t_hang")],
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            time.sleep(0.2)
            r = run_cmd([apptrace, "attach", "--timeout", "2", "--out", str(out), str(target.pid)],
                        timeout=30)
            check(r.returncode == 0, f"apptrace attach failed: {r.stderr}")
            rj, st = load_report(out)
            check(rj["mode"] == "attach", f"expected attach mode, got {rj['mode']}")
            check("earlier stdout, stderr, and startup output before attach are not available" in st,
                  "attach summary missing earlier-output warning")
            check(len(rj["spindumps"]) >= 1, "attach timeout did not capture spindump")
            # Target process must still be alive after attach detaches
            check(target.poll() is None, "attach killed target process")
        finally:
            target.kill()
            target.wait()

        # Test `apptrace export`
        zpath = out.with_suffix(".zip")
        re = run_cmd([apptrace, "export", str(out), str(zpath)])
        check(re.returncode == 0, f"apptrace export failed: {re.stderr}")
        check("file names and personal data" in re.stderr.lower(),
              f"export missing privacy warning: {re.stderr}")
        check(zpath.is_file() and zpath.stat().st_size > 0, "zip missing or empty")
        with zipfile.ZipFile(zpath, "r") as zf:
            bad = zf.testzip()
            check(bad is None, f"corrupt zip member: {bad}")
            names = zf.namelist()
            check(any(n.endswith("/summary.txt") for n in names), f"summary.txt missing in zip: {names}")
            check(any(n.endswith("/report.json") for n in names), f"report.json missing in zip: {names}")

    # 15. --deep dyld tracing
    def case_deep_flag(out: Path):
        r = run_cmd([apptrace, "run", "--deep", "--out", str(out), str(bindir / "t_normal_exit")])
        check(r.returncode == 0, f"apptrace --deep failed: {r.returncode}")
        rj, _ = load_report(out)
        check(rj["deep"] is True, "deep should be true")
        keys = [e["key"] for e in rj["env_changes"]]
        check("DYLD_PRINT_LIBRARIES" in keys, f"DYLD_PRINT_LIBRARIES missing: {keys}")
        stderr_log = (out / "stderr.log").read_text(encoding="utf-8", errors="replace")
        check("dyld" in stderr_log.lower(), f"expected dyld trace in stderr.log:\n{stderr_log[:400]}")

    # 16. Generic error lines on stdout/stderr with exit 0 within timeout -> Possible problems (unconfirmed)
    def case_possible_problems_exit0(out: Path):
        r = run_cmd([apptrace, "run", "--timeout", "10", "--out", str(out),
                     str(bindir / "t_generic_error_exit0")])
        check(r.returncode == 0, f"apptrace exit {r.returncode}: {r.stderr}")
        rj, st = load_report(out)
        check(rj["result"] == "exited", f"expected exited, got {rj['result']}")
        check(rj.get("exited_on_its_own") is True, "expected exited_on_its_own=True")
        check(rj.get("exited_within_timeout") is True, "expected exited_within_timeout=True")
        check("exited on its own within 10s timeout" in st,
              f"summary missing self-exit within timeout note:\n{st}")
        check(rj["first_failure"] is None, f"expected no confirmed first_failure, got {rj['first_failure']}")
        check(rj["likely_cause"] is None, "must not guess likely_cause for unconfirmed problems")
        probs = rj.get("possible_problems", [])
        check(len(probs) >= 3, f"expected >= 3 possible_problems, got {probs}")
        check(all(p.get("confirmed") is False for p in probs), f"problems must be confirmed=False: {probs}")
        check("Possible problems (unconfirmed):" in st, f"summary missing Possible problems section:\n{st}")
        check(any(p["source_file"] == "stdout.log" and p["source_line"] == 2
                  and "worker error:" in p["line"] for p in probs),
              f"stdout.log:2 error missing: {probs}")
        check(any(p["source_file"] == "stderr.log" and p["source_line"] == 2
                  and p["count"] == 2 and "Could not find asset" in p["line"] for p in probs),
              f"deduplicated stderr.log:2 asset error missing: {probs}")
        check(any(p["source_file"] == "stderr.log" and p["source_line"] == 4
                  and "loading graphical frontend failed" in p["line"] for p in probs),
              f"stderr.log:4 frontend error missing: {probs}")
        check("stdout.log:2" in st and "stderr.log:4" in st,
              f"summary missing file:line citations:\n{st}")

    # 17. Delayed .ips (> 1.5s, e.g. ~2.3s like CotEditor) is collected, and missing .ips is reported
    def case_delayed_and_missing_ips(out: Path):
        # Part A: delayed .ips written ~2.2s after crash (older 1.5s loop missed this).
        # Also place a decoy .ips in HOME/Library/Logs/DiagnosticReports to prove
        # APPTRACE_DIAG_DIR replaces all default DiagnosticReports folders.
        fake_home = out / "home_delayed"
        home_diag = fake_home / "Library" / "Logs" / "DiagnosticReports"
        home_diag.mkdir(parents=True, exist_ok=True)
        override_diag = out / "override_diag_delayed"
        override_diag.mkdir(parents=True, exist_ok=True)
        run_a = out / "delayed"

        env_a = os.environ.copy()
        env_a["HOME"] = str(fake_home)
        env_a["APPTRACE_DIAG_DIR"] = str(override_diag)
        env_a["APPTRACE_IPS_WAIT_MS"] = "6000"

        proc = subprocess.Popen(
            [apptrace, "run", "--out", str(run_a), str(bindir / "t_abort")],
            env=env_a,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        crashed_pid = None
        deadline = time.monotonic() + 4.0
        while time.monotonic() < deadline:
            plog = run_a / "processes.jsonl"
            if plog.is_file():
                for ln in plog.read_text(encoding="utf-8", errors="replace").splitlines():
                    if '"event":"exit"' in ln:
                        try:
                            obj = json.loads(ln)
                            crashed_pid = int(obj["pid"])
                        except Exception:
                            pass
                        break
            if crashed_pid:
                break
            time.sleep(0.05)
        check(crashed_pid is not None, "failed to observe t_abort exit in processes.jsonl")
        # Immediately drop a decoy .ips in HOME's DiagnosticReports (must be ignored)
        decoy_body = {
            "pid": crashed_pid,
            "procName": "t_abort",
            "captureTime": "2026-12-26 14:50:47.0000 +0000",
            "exception": {"type": "EXC_CRASH", "signal": "SIGABRT"},
        }
        (home_diag / "t_abort-2026-12-26-home-decoy.ips").write_text(
            json.dumps({"app_name": "t_abort", "bug_type": "309"}) + "\n" + json.dumps(decoy_body) + "\n",
            encoding="utf-8",
        )
        # Wait 2.2s (> old 1.5s timeout) before dropping the fake .ips in APPTRACE_DIAG_DIR
        time.sleep(2.2)
        fake_name = "t_abort-2026-12-26-fake-delayed.ips"
        ips_body = {
            "pid": crashed_pid,
            "procName": "t_abort",
            "captureTime": "2026-12-26 14:50:49.0000 +0000",
            "exception": {"type": "EXC_CRASH", "signal": "SIGABRT"},
        }
        ips_path = override_diag / fake_name
        ips_path.write_text(
            json.dumps({"app_name": "t_abort", "bug_type": "309"}) + "\n" + json.dumps(ips_body) + "\n",
            encoding="utf-8",
        )
        _, err_a = proc.communicate(timeout=15)
        check(proc.returncode == 0, f"delayed ips run failed: {err_a}")
        rj_a, st_a = load_report(run_a)
        check(len(rj_a["crashes"]) == 1,
              f"expected delayed .ips to be collected, got {rj_a['crashes']}\n{st_a}")
        check(rj_a["crashes"][0].get("file") == f"crashes/{fake_name}",
              f"expected fake delayed .ips (crashes/{fake_name}), got {rj_a['crashes'][0]}\n{st_a}")
        check(rj_a.get("missing_crash_reports") == [],
              f"expected no missing_crash_reports, got {rj_a.get('missing_crash_reports')}")

        # Part B: crashed process whose .ips never arrives in APPTRACE_DIAG_DIR -> reported clearly
        fake_home_b = out / "home_missing"
        home_diag_b = fake_home_b / "Library" / "Logs" / "DiagnosticReports"
        home_diag_b.mkdir(parents=True, exist_ok=True)
        override_diag_b = out / "override_diag_missing"
        override_diag_b.mkdir(parents=True, exist_ok=True)
        run_b = out / "missing"
        env_b = os.environ.copy()
        env_b["HOME"] = str(fake_home_b)
        env_b["APPTRACE_DIAG_DIR"] = str(override_diag_b)
        env_b["APPTRACE_IPS_WAIT_MS"] = "600"
        r_b = run_cmd([apptrace, "run", "--out", str(run_b), str(bindir / "t_abort")], env=env_b)
        check(r_b.returncode == 0, f"missing ips run failed: {r_b.stderr}")
        rj_b, st_b = load_report(run_b)
        missing = rj_b.get("missing_crash_reports", [])
        check(len(missing) == 1, f"expected 1 missing crash report, got {missing}")
        check("no .ips crash report" in st_b.lower() or "missing report" in st_b.lower(),
              f"summary did not mention missing .ips report:\n{st_b}")

    # 18. Idle-in-event-loop timeout (VLC spindump fixture) -> "still running", NOT "hung"
    def case_vlc_idle_still_running(out: Path):
        out.mkdir(parents=True, exist_ok=True)
        (out / "spindumps").mkdir(parents=True, exist_ok=True)
        (out / "stdout.log").write_text("", encoding="utf-8")
        # Include 143 unsatisfiable constraint lines (real VLC stderr pattern)
        vlc_lines = [
            f"2026-12-26T14:20:24.{i:03d}Z +4.{i:03d}s CoreAutoLayout: unsatisfiable constraint 0x100{i:x} (priority=1000)"
            for i in range(143)
        ]
        (out / "stderr.log").write_text("\n".join(vlc_lines) + "\n", encoding="utf-8")
        (out / "syslog.ndjson").write_text("", encoding="utf-8")
        (out / "processes.jsonl").write_text(
            '{"event":"start","pid":58,"ppid":56,"is_root":true,"path":"/Applications/VLC.app/Contents/MacOS/VLC","start_time":"2026-12-26T14:20:19.679Z","start_wall_ms":1798294819679}\n'
            '{"event":"exit","pid":58,"ppid":56,"is_root":true,"path":"/Applications/VLC.app/Contents/MacOS/VLC","end_time":"2026-12-26T14:21:00.157Z","end_wall_ms":1798294860157,"has_exit_status":true,"exit_code":-1,"exit_signal":15,"signal_name":"SIGTERM"}\n',
            encoding="utf-8",
        )
        # Real VLC timeout spindump main thread waiting in CFRunLoopServiceMachPort -> mach_msg_trap
        (out / "spindumps" / "spindump-58-timeout-1.txt").write_text(
            "Date/Time:        2026-12-26 14:20:54.000 +0000\n"
            "Command:          VLC\n"
            "Process:          VLC [58]\n"
            "\n"
            "  Thread 0x185    82 samples (1-82)    priority 46 (base 46)\n"
            "  82  start + 24 (VLC + 16000) [0x100003e80]\n"
            "    82  -[NSApplication run] + 188 (AppKit + 868620) [0x1055a810c]\n"
            "      82  -[NSApplication nextEventMatchingMask:untilDate:inMode:dequeue:] + 88 (AppKit + 872288) [0x1055a8f60]\n"
            "        82  -[NSRunLoop runMode:beforeDate:] + 104 (Foundation + 1489660) [0x1061bbafc]\n"
            "          82  CFRunLoopRunSpecific + 276 (CoreFoundation + 139224) [0x105e15fd8]\n"
            "            82  __CFRunLoopRun + 332 (CoreFoundation + 135616) [0x105e151c0]\n"
            "              82  __CFRunLoopServiceMachPort + 68 (CoreFoundation + 134796) [0x105e14e8c]\n"
            "                82  mach_msg + 184 (libsystem_kernel.dylib + 41284) [0x102e46144]\n"
            "                  82  mach_msg_trap + 8 (libsystem_kernel.dylib + 102244) [0x102e54f64]\n",
            encoding="utf-8",
        )
        (out / "meta.json").write_text(
            json.dumps({
                "schema_version": 1,
                "mode": "run",
                "deep": False,
                "timeout_sec": 35,
                "max_stream_bytes": 16777216,
                "finished": True,
                "interrupted": False,
                "timed_out": True,
                "exec_errno": 0,
                "system": {"product": "macOS", "version": "26.3.1", "build": "25D2128", "commit": "test", "arch": "arm64", "uname": "Darwin"},
                "app": {"name": "VLC", "path": "/Applications/VLC.app", "executable": "/Applications/VLC.app/Contents/MacOS/VLC", "bundle_id": "org.videolan.vlc", "short_version": "3.0.24", "bundle_version": ""},
                "cwd": "/",
                "start_time": "2026-12-26T14:20:19.679Z",
                "start_wall_ms": 1798294819679,
                "end_time": "2026-12-26T14:21:00.157Z",
                "end_wall_ms": 1798294860157,
            }),
            encoding="utf-8",
        )
        r = run_cmd([apptrace, "summary", "--reanalyze", str(out)])
        check(r.returncode == 0, f"summary --reanalyze failed: {r.stderr}")
        rj, st = load_report(out)
        check(rj["result"] == "still running",
              f"idle VLC at timeout must be 'still running', got {rj['result']}\n{st}")
        check(rj["first_failure"] is None,
              f"idle VLC must not report hang_timeout as first_failure: {rj['first_failure']}")
        check(rj["likely_cause"] is None,
              f"idle VLC must not guess likely_cause: {rj['likely_cause']}")
        # Item 6: 143 unsatisfiable constraint warnings counted separately, not in possible_problems
        lw = rj.get("layout_warnings", {})
        check(lw.get("unsatisfiable_constraints") == 143,
              f"expected 143 unsatisfiable_constraints, got {lw}")
        check("143" in st and "unsatisfiable constraint" in st.lower(),
              f"summary missing separate unsatisfiable constraint count:\n{st}")
        check(rj.get("possible_problems") == [],
              f"unsatisfiable constraints must not pollute possible_problems: {rj.get('possible_problems')}")

        # Part B: synchronous IPC reply inside NSApplication run -> sendEvent: -> SLSCopyWindowProperty
        # -> mach_msg -> mach_msg_trap MUST be classified as "hung", NOT "still running"
        ipc_out = out / "sync_ipc_hang"
        ipc_out.mkdir(parents=True, exist_ok=True)
        (ipc_out / "spindumps").mkdir(parents=True, exist_ok=True)
        (ipc_out / "stdout.log").write_text("", encoding="utf-8")
        (ipc_out / "stderr.log").write_text("", encoding="utf-8")
        (ipc_out / "syslog.ndjson").write_text("", encoding="utf-8")
        (ipc_out / "processes.jsonl").write_text(
            (out / "processes.jsonl").read_text(encoding="utf-8"), encoding="utf-8"
        )
        (ipc_out / "meta.json").write_text(
            (out / "meta.json").read_text(encoding="utf-8"), encoding="utf-8"
        )
        (ipc_out / "spindumps" / "spindump-58-timeout-1.txt").write_text(
            "Date/Time:        2026-12-26 14:20:54.000 +0000\n"
            "Command:          VLC\n"
            "Process:          VLC [58]\n"
            "\n"
            "  Thread 0x185    82 samples (1-82)    priority 46 (base 46)\n"
            "  82  start + 24 (VLC + 16000) [0x100003e80]\n"
            "    82  -[NSApplication run] + 188 (AppKit + 868620) [0x1055a810c]\n"
            "      82  -[NSApplication sendEvent:] + 120 (AppKit + 873000) [0x1055a9228]\n"
            "        82  SLSCopyWindowProperty + 96 (SkyLight + 41200) [0x10600a0f0]\n"
            "          82  mach_msg + 184 (libsystem_kernel.dylib + 41284) [0x102e46144]\n"
            "            82  mach_msg_trap + 8 (libsystem_kernel.dylib + 102244) [0x102e54f64]\n",
            encoding="utf-8",
        )
        r_ipc = run_cmd([apptrace, "summary", "--reanalyze", str(ipc_out)])
        check(r_ipc.returncode == 0, f"sync_ipc summary --reanalyze failed: {r_ipc.stderr}")
        rj_ipc, st_ipc = load_report(ipc_out)
        check(rj_ipc["result"] == "hung",
              f"sync IPC reply wait must be 'hung', got {rj_ipc['result']}\n{st_ipc}")

        # Part C: function name merely containing 'poll' or 'select' as substring must NOT match idle
        sub_out = out / "substring_poll_hang"
        sub_out.mkdir(parents=True, exist_ok=True)
        (sub_out / "spindumps").mkdir(parents=True, exist_ok=True)
        (sub_out / "stdout.log").write_text("", encoding="utf-8")
        (sub_out / "stderr.log").write_text("", encoding="utf-8")
        (sub_out / "syslog.ndjson").write_text("", encoding="utf-8")
        (sub_out / "processes.jsonl").write_text(
            (out / "processes.jsonl").read_text(encoding="utf-8"), encoding="utf-8"
        )
        (sub_out / "meta.json").write_text(
            (out / "meta.json").read_text(encoding="utf-8"), encoding="utf-8"
        )
        (sub_out / "spindumps" / "spindump-58-timeout-1.txt").write_text(
            "Date/Time:        2026-12-26 14:20:54.000 +0000\n"
            "Command:          VLC\n"
            "Process:          VLC [58]\n"
            "\n"
            "  Thread 0x185    82 samples (1-82)    priority 46 (base 46)\n"
            "  82  start + 24 (VLC + 16000) [0x100003e80]\n"
            "    82  -[NSApplication run] + 188 (AppKit + 868620) [0x1055a810c]\n"
            "      82  __CFRunLoopRun + 332 (CoreFoundation + 135616) [0x105e151c0]\n"
            "        82  select_window_item + 44 (VLC + 99200) [0x100018380]\n",
            encoding="utf-8",
        )
        r_sub = run_cmd([apptrace, "summary", "--reanalyze", str(sub_out)])
        check(r_sub.returncode == 0, f"substring_poll summary --reanalyze failed: {r_sub.stderr}")
        rj_sub, st_sub = load_report(sub_out)
        check(rj_sub["result"] == "hung",
              f"substring 'select_window_item' must be 'hung', got {rj_sub['result']}\n{st_sub}")

    # 19. Chromium FATAL + Check failed (VSCodium fixture) -> first_failure at stderr.log:20
    def case_chromium_fatal_check_failed(out: Path):
        out.mkdir(parents=True, exist_ok=True)
        (out / "stdout.log").write_text("", encoding="utf-8")
        (out / "stderr.log").write_text(
            "2026-12-26T17:52:31.150Z +2.984s some info line\n"
            "2026-12-26T17:52:31.153Z +2.987s [58:1226/175231.153049:FATAL:content/browser/sandbox_parameters_mac.mm:72] Check failed: . : Input/output error (5)\n",
            encoding="utf-8",
        )
        (out / "syslog.ndjson").write_text("", encoding="utf-8")
        (out / "processes.jsonl").write_text(
            '{"event":"start","pid":58,"ppid":56,"is_root":true,"path":"/Applications/VSCodium.app/Contents/MacOS/VSCodium","start_time":"2026-12-26T17:52:28.166Z","start_wall_ms":1798307548166}\n'
            '{"event":"exit","pid":58,"ppid":56,"is_root":true,"path":"/Applications/VSCodium.app/Contents/MacOS/VSCodium","end_time":"2026-12-26T17:52:31.154Z","end_wall_ms":1798307551154,"has_exit_status":true,"exit_code":-1,"exit_signal":5,"signal_name":"SIGTRAP"}\n',
            encoding="utf-8",
        )
        (out / "meta.json").write_text(
            json.dumps({
                "schema_version": 1,
                "mode": "run",
                "deep": False,
                "timeout_sec": 35,
                "max_stream_bytes": 16777216,
                "finished": True,
                "interrupted": False,
                "timed_out": False,
                "exec_errno": 0,
                "system": {"product": "macOS", "version": "26.3.1", "build": "25D2128", "commit": "test", "arch": "arm64", "uname": "Darwin"},
                "app": {"name": "VSCodium", "path": "/Applications/VSCodium.app", "executable": "/Applications/VSCodium.app/Contents/MacOS/VSCodium", "bundle_id": "com.vscodium", "short_version": "1.143.17232", "bundle_version": ""},
                "cwd": "/",
                "start_time": "2026-12-26T17:52:28.166Z",
                "start_wall_ms": 1798307548166,
                "end_time": "2026-12-26T17:52:31.706Z",
                "end_wall_ms": 1798307551706,
            }),
            encoding="utf-8",
        )
        r = run_cmd([apptrace, "summary", "--reanalyze", str(out)])
        check(r.returncode == 0, f"summary --reanalyze failed: {r.stderr}")
        rj, st = load_report(out)
        check(rj["result"] == "crashed", f"expected crashed, got {rj['result']}")
        ff = rj["first_failure"]
        check(ff is not None and ff["kind"] == "fatal_log",
              f"expected first_failure kind=fatal_log, got {ff}\n{st}")
        check(ff["source_file"] == "stderr.log" and ff["source_line"] == 2,
              f"wrong source location: {ff}")
        check("sandbox_parameters_mac.mm:72" in ff["detail"] and "Check failed" in ff["detail"],
              f"fatal detail missing: {ff}")

        # Part B: V8 "# Fatal " line (e.g. VSCodium CodeRange OOM) -> fatal_log + likely_cause
        v8_out = out / "v8_fatal"
        v8_out.mkdir(parents=True, exist_ok=True)
        (v8_out / "stdout.log").write_text("", encoding="utf-8")
        (v8_out / "stderr.log").write_text(
            "2026-12-26T17:52:31.100Z +2.934s # Fatal process out of memory: Failed to reserve virtual memory for CodeRange\n",
            encoding="utf-8",
        )
        (v8_out / "syslog.ndjson").write_text("", encoding="utf-8")
        (v8_out / "processes.jsonl").write_text(
            (out / "processes.jsonl").read_text(encoding="utf-8"), encoding="utf-8"
        )
        (v8_out / "meta.json").write_text(
            (out / "meta.json").read_text(encoding="utf-8"), encoding="utf-8"
        )
        r_v8 = run_cmd([apptrace, "summary", "--reanalyze", str(v8_out)])
        check(r_v8.returncode == 0, f"v8_fatal summary --reanalyze failed: {r_v8.stderr}")
        rj_v8, st_v8 = load_report(v8_out)
        ff_v8 = rj_v8["first_failure"]
        check(ff_v8 is not None and ff_v8["kind"] == "fatal_log",
              f"expected V8 '# Fatal ' to be kind=fatal_log, got {ff_v8}\n{st_v8}")
        check(rj_v8["likely_cause"] is not None and "CodeRange" in rj_v8["likely_cause"],
              f"expected likely_cause for V8 fatal log, got {rj_v8['likely_cause']}\n{st_v8}")

    # 20. Pre-crash error line (Firefox "Sandbox error:" right before [EDEN-FATAL] SIGSEGV)
    def case_pre_crash_error(out: Path):
        out.mkdir(parents=True, exist_ok=True)
        (out / "stdout.log").write_text("", encoding="utf-8")
        (out / "stderr.log").write_text(
            "2026-12-26T14:03:49.857Z +3.512s Sandbox error: \n"
            "2026-12-26T14:03:49.857Z +3.512s [EDEN-FATAL] signal=SIGSEGV(11) addr=0x0\n",
            encoding="utf-8",
        )
        (out / "syslog.ndjson").write_text("", encoding="utf-8")
        (out / "processes.jsonl").write_text(
            '{"event":"start","pid":60,"ppid":58,"is_root":true,"path":"/Applications/Firefox.app/Contents/MacOS/firefox","start_time":"2026-12-26T14:03:46.345Z","start_wall_ms":1798293826345}\n'
            '{"event":"exit","pid":60,"ppid":58,"is_root":true,"path":"/Applications/Firefox.app/Contents/MacOS/firefox","end_time":"2026-12-26T14:03:49.900Z","end_wall_ms":1798293829900,"has_exit_status":true,"exit_code":-1,"exit_signal":11,"signal_name":"SIGSEGV"}\n',
            encoding="utf-8",
        )
        (out / "meta.json").write_text(
            json.dumps({
                "schema_version": 1,
                "mode": "run",
                "deep": False,
                "timeout_sec": 35,
                "max_stream_bytes": 16777216,
                "finished": True,
                "interrupted": False,
                "timed_out": False,
                "exec_errno": 0,
                "system": {"product": "macOS", "version": "26.3.1", "build": "25D2128", "commit": "test", "arch": "arm64", "uname": "Darwin"},
                "app": {"name": "Firefox", "path": "/Applications/Firefox.app", "executable": "/Applications/Firefox.app/Contents/MacOS/firefox", "bundle_id": "org.mozilla.firefox", "short_version": "162.0.1", "bundle_version": ""},
                "cwd": "/",
                "start_time": "2026-12-26T14:03:46.345Z",
                "start_wall_ms": 1798293826345,
                "end_time": "2026-12-26T14:03:50.000Z",
                "end_wall_ms": 1798293830000,
            }),
            encoding="utf-8",
        )
        r = run_cmd([apptrace, "summary", "--reanalyze", str(out)])
        check(r.returncode == 0, f"summary --reanalyze failed: {r.stderr}")
        rj, st = load_report(out)
        check(rj["result"] == "crashed", f"expected crashed, got {rj['result']}")
        ff = rj["first_failure"]
        check(ff is not None and ff["kind"] == "pre_crash_error",
              f"expected first_failure kind=pre_crash_error, got {ff}\n{st}")
        check(ff["source_file"] == "stderr.log" and ff["source_line"] == 1,
              f"wrong source location: {ff}")
        check("Sandbox error:" in ff["detail"], f"Sandbox error missing: {ff}")

    # 21. Empty syslog.ndjson clearly states why (logd unavailable vs reachable with 0 entries)
    def case_syslog_status_reporting(out: Path):
        out.mkdir(parents=True, exist_ok=True)
        # Fake /usr/bin/log that fails to connect to logd
        fake_log = out / "fake_log_fail.sh"
        fake_log.write_text("#!/bin/sh\necho 'log stream: cannot connect to logd' >&2\nexit 1\n", encoding="utf-8")
        fake_log.chmod(0o755)
        run_fail = out / "run_fail"
        env = os.environ.copy()
        env["APPTRACE_LOG_BIN"] = str(fake_log)
        r = run_cmd([apptrace, "run", "--out", str(run_fail), str(bindir / "t_normal_exit")], env=env)
        check(r.returncode == 0, f"run with failing log binary failed: {r.stderr}")
        rj, st = load_report(run_fail)
        sstat = rj["streams"].get("syslog_status", "")
        check("cannot connect to logd" in sstat.lower() or "unavailable" in sstat.lower(),
              f"expected syslog_status to explain logd failure, got {sstat!r}\n{st}")
        check("cannot connect to logd" in st.lower() or "unavailable" in st.lower(),
              f"summary did not explain why syslog.ndjson is empty:\n{st}")

    # 22. Mostly-idle main thread (MacVim fixture: 74/83 samples in mach_msg, 9 deeper samples busy) -> "still running"
    def case_mostly_idle_still_running(out: Path):
        out.mkdir(parents=True, exist_ok=True)
        (out / "spindumps").mkdir(parents=True, exist_ok=True)
        (out / "stdout.log").write_text("", encoding="utf-8")
        (out / "stderr.log").write_text("", encoding="utf-8")
        (out / "syslog.ndjson").write_text("", encoding="utf-8")
        (out / "processes.jsonl").write_text(
            '{"event":"start","pid":291,"ppid":289,"is_root":true,"path":"/Applications/MacVim.app/Contents/MacOS/MacVim","start_time":"2026-12-27T04:54:00.000Z","start_wall_ms":1798347240000}\n'
            '{"event":"exit","pid":291,"ppid":289,"is_root":true,"path":"/Applications/MacVim.app/Contents/MacOS/MacVim","end_time":"2026-12-27T04:54:35.000Z","end_wall_ms":1798347275000,"has_exit_status":true,"exit_code":-1,"exit_signal":15,"signal_name":"SIGTERM"}\n',
            encoding="utf-8",
        )
        (out / "spindumps" / "spindump-291-timeout-1.txt").write_text(
            "Date/Time:        2026-12-27 04:54:30 +0000\n"
            "Process:          MacVim [291]\n"
            "\n"
            "  Thread 0x374    83 samples (1-83)\n"
            "    83  start + 4 (libdyld.dylib + 12964) [0x1031ef2a4]\n"
            "      83  NSApplicationMain + 1584 (AppKit + 168808) [0x101bc1368]\n"
            "        83  -[NSApplication run] + 460 (AppKit + 142452) [0x101bbac74]\n"
            "          83  -[NSRunLoop _runMode:beforeDate:] + 448 (Foundation + 1566424) [0x100f7e6d8]\n"
            "            74  CFRunLoopRunSpecific + 576 (CoreFoundation + 912708) [0x1022c6d44]\n"
            "              74  __CFRunLoopRun + 1688 (CoreFoundation + 915696) [0x1022c78f0]\n"
            "                74  __CFRunLoopServiceMachPort + 280 (CoreFoundation + 950540) [0x1022d010c]\n"
            "                  74  mach_msg + 80 (libsystem_kernel.dylib + 98832) [0x103080210]\n"
            "                    74  mach_msg_trap + 8 (libsystem_kernel.dylib + 104436) [0x1030817f4]\n"
            "            9  -[NSRunLoop _orderedPerforms] + 560 (Foundation + 1564496) [0x100f7df50]\n"
            "              9  -[NSWindow displayIfNeeded] + 548 (AppKit + 1977884) [0x101d7ae1c]\n"
            "                9  -[NSView displayRect:] + 288 (AppKit + 1863256) [0x101d5ee58]\n"
            "                  9  -[MMCoreTextView drawRect:] + 700 (MacVim + 164268) [0x1006f81ac]\n"
            "                    9  free + 816 (libsystem_malloc.dylib + 180040) [0x102fa3f48]\n"
            "                      9  szone_free_definite_size + 272 (libsystem_malloc.dylib + 38128) [0x102f814f0]\n",
            encoding="utf-8",
        )
        (out / "meta.json").write_text(
            json.dumps({
                "schema_version": 1, "mode": "run", "deep": False, "timeout_sec": 30,
                "max_stream_bytes": 16777216, "finished": True, "interrupted": False,
                "timed_out": True, "exec_errno": 0,
                "system": {"product": "macOS", "version": "26.3.1", "build": "25D2128", "commit": "test", "arch": "arm64", "uname": "Darwin"},
                "app": {"name": "MacVim", "path": "/Applications/MacVim.app", "executable": "/Applications/MacVim.app/Contents/MacOS/MacVim", "bundle_id": "org.vim.MacVim", "short_version": "9.1", "bundle_version": ""},
                "cwd": "/",
                "start_time": "2026-12-27T04:54:00.000Z", "start_wall_ms": 1798347240000,
                "end_time": "2026-12-27T04:54:35.000Z", "end_wall_ms": 1798347275000,
            }),
            encoding="utf-8",
        )
        r = run_cmd([apptrace, "summary", "--reanalyze", str(out)])
        check(r.returncode == 0, f"summary --reanalyze failed: {r.stderr}")
        rj, st = load_report(out)
        check(rj["result"] == "still running",
              f"74/83 idle samples must be 'still running', got {rj['result']}\n{st}")
        check(rj["first_failure"] is None, f"mostly idle must not report hang_timeout: {rj['first_failure']}")

        # Part B: mostly busy (9 idle / 74 busy) must still be "hung"
        busy_out = out / "mostly_busy"
        busy_out.mkdir(parents=True, exist_ok=True)
        (busy_out / "spindumps").mkdir(parents=True, exist_ok=True)
        (busy_out / "stdout.log").write_text("", encoding="utf-8")
        (busy_out / "stderr.log").write_text("", encoding="utf-8")
        (busy_out / "syslog.ndjson").write_text("", encoding="utf-8")
        (busy_out / "processes.jsonl").write_text((out / "processes.jsonl").read_text(), encoding="utf-8")
        (busy_out / "meta.json").write_text((out / "meta.json").read_text(), encoding="utf-8")
        (busy_out / "spindumps" / "spindump-291-timeout-1.txt").write_text(
            "Date/Time:        2026-12-27 04:54:30 +0000\n"
            "Process:          MacVim [291]\n"
            "\n"
            "  Thread 0x374    83 samples (1-83)\n"
            "    83  start + 4 (libdyld.dylib + 12964) [0x1031ef2a4]\n"
            "      83  -[NSApplication run] + 460 (AppKit + 142452) [0x101bbac74]\n"
            "        9  CFRunLoopRunSpecific + 576 (CoreFoundation + 912708) [0x1022c6d44]\n"
            "          9  __CFRunLoopServiceMachPort + 280 (CoreFoundation + 950540) [0x1022d010c]\n"
            "            9  mach_msg + 80 (libsystem_kernel.dylib + 98832) [0x103080210]\n"
            "              9  mach_msg_trap + 8 (libsystem_kernel.dylib + 104436) [0x1030817f4]\n"
            "        74  -[MMCoreTextView drawRect:] + 700 (MacVim + 164268) [0x1006f81ac]\n"
            "          74  busy_spin_loop + 16 (MacVim + 170000) [0x1006f9810]\n",
            encoding="utf-8",
        )
        r_b = run_cmd([apptrace, "summary", "--reanalyze", str(busy_out)])
        check(r_b.returncode == 0, f"busy summary --reanalyze failed: {r_b.stderr}")
        rj_b, st_b = load_report(busy_out)
        check(rj_b["result"] == "hung",
              f"9/83 idle samples must be 'hung', got {rj_b['result']}\n{st_b}")

    # 23. Full crash stacks (not truncated to 1 or 12 frames) in report.json and summary.txt
    def case_full_crash_stack_frames(out: Path):
        out.mkdir(parents=True, exist_ok=True)
        (out / "crashes").mkdir(parents=True, exist_ok=True)
        (out / "stdout.log").write_text("", encoding="utf-8")
        (out / "stderr.log").write_text("", encoding="utf-8")
        (out / "syslog.ndjson").write_text("", encoding="utf-8")
        (out / "processes.jsonl").write_text(
            '{"event":"start","pid":965,"ppid":963,"is_root":true,"path":"/Applications/CotEditor.app/Contents/MacOS/CotEditor","start_time":"2026-12-27T04:58:31.398Z","start_wall_ms":1798347511398}\n'
            '{"event":"exit","pid":965,"ppid":963,"is_root":true,"path":"/Applications/CotEditor.app/Contents/MacOS/CotEditor","end_time":"2026-12-27T04:58:32.575Z","end_wall_ms":1798347512575,"has_exit_status":true,"exit_code":-1,"exit_signal":11,"signal_name":"SIGSEGV"}\n',
            encoding="utf-8",
        )
        frames = [
            {"imageOffset": 1000 + i * 16, "imageIndex": i % 2, "symbol": f"test_frame_fn_{i}", "symbolLocation": i * 4}
            for i in range(20)
        ]
        ips_body = {
            "pid": 965,
            "procName": "CotEditor",
            "captureTime": "2026-12-27 04:58:32.0000 +0000",
            "exception": {"type": "EXC_BAD_ACCESS", "signal": "SIGSEGV"},
            "faultingThread": 0,
            "threads": [
                {"id": 2471, "triggered": True, "frames": frames},
            ],
            "usedImages": [
                {"name": "CotEditor", "path": "/Applications/CotEditor.app/Contents/MacOS/CotEditor"},
                {"name": "AppKit", "path": "/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"},
            ],
        }
        (out / "crashes" / "CotEditor-2026-12-27-045832.ips").write_text(
            json.dumps({"app_name": "CotEditor", "bug_type": "309"}) + "\n" + json.dumps(ips_body) + "\n",
            encoding="utf-8",
        )
        (out / "meta.json").write_text(
            json.dumps({
                "schema_version": 1, "mode": "run", "deep": False, "timeout_sec": 30,
                "max_stream_bytes": 16777216, "finished": True, "interrupted": False,
                "timed_out": False, "exec_errno": 0,
                "system": {"product": "macOS", "version": "26.3.1", "build": "25D2128", "commit": "test", "arch": "arm64", "uname": "Darwin"},
                "app": {"name": "CotEditor", "path": "/Applications/CotEditor.app", "executable": "/Applications/CotEditor.app/Contents/MacOS/CotEditor", "bundle_id": "com.coteditor.CotEditor", "short_version": "7.2.1", "bundle_version": "863"},
                "cwd": "/",
                "start_time": "2026-12-27T04:58:31.398Z", "start_wall_ms": 1798347511398,
                "end_time": "2026-12-27T04:58:33.139Z", "end_wall_ms": 1798347513139,
            }),
            encoding="utf-8",
        )
        r = run_cmd([apptrace, "summary", "--reanalyze", str(out)])
        check(r.returncode == 0, f"summary --reanalyze failed: {r.stderr}")
        rj, st = load_report(out)
        check(len(rj["crashes"]) == 1, f"expected 1 crash, got {rj['crashes']}")
        cframes = rj["crashes"][0].get("frames", [])
        check(len(cframes) == 20, f"expected all 20 crash frames, got {len(cframes)}: {cframes}")
        check("test_frame_fn_0" in cframes[0] and "test_frame_fn_19" in cframes[19],
              f"expected first and last frames in report.json: {cframes[0]} .. {cframes[-1]}")
        check("test_frame_fn_19" in st, f"expected full crash stack (frame 19) in summary.txt:\n{st}")

    # 24. Crash ranks above missing-image warning (CotEditor fixture)
    def case_crash_ranks_above_missing_image(out: Path):
        out.mkdir(parents=True, exist_ok=True)
        (out / "stdout.log").write_text("", encoding="utf-8")
        (out / "stderr.log").write_text(
            "2026-12-27T04:58:32.064Z +0.666s 2026-12-27 04:58:32.064 CotEditor[965:2471] Could not find image named 'gear'\n"
            "2026-12-27T04:58:32.127Z +0.729s 2026-12-27 04:58:32.127 CotEditor[965:2471] Could not find image named 'applescript.fill'\n"
            "2026-12-27T04:58:32.574Z +1.176s [EDEN-FATAL] signal=SIGSEGV(11) addr=0x0\n"
            "2026-12-27T04:58:32.574Z +1.176s [EDEN-FATAL] frame 0 SwiftUI+0x5198\n",
            encoding="utf-8",
        )
        (out / "syslog.ndjson").write_text("", encoding="utf-8")
        (out / "processes.jsonl").write_text(
            '{"event":"start","pid":965,"ppid":963,"is_root":true,"path":"/Applications/CotEditor.app/Contents/MacOS/CotEditor","start_time":"2026-12-27T04:58:31.398Z","start_wall_ms":1798347511398}\n'
            '{"event":"exit","pid":965,"ppid":963,"is_root":true,"path":"/Applications/CotEditor.app/Contents/MacOS/CotEditor","end_time":"2026-12-27T04:58:32.575Z","end_wall_ms":1798347512575,"has_exit_status":true,"exit_code":-1,"exit_signal":11,"signal_name":"SIGSEGV"}\n',
            encoding="utf-8",
        )
        (out / "meta.json").write_text(
            json.dumps({
                "schema_version": 1, "mode": "run", "deep": False, "timeout_sec": 30,
                "max_stream_bytes": 16777216, "finished": True, "interrupted": False,
                "timed_out": False, "exec_errno": 0,
                "system": {"product": "macOS", "version": "26.3.1", "build": "25D2128", "commit": "test", "arch": "arm64", "uname": "Darwin"},
                "app": {"name": "CotEditor", "path": "/Applications/CotEditor.app", "executable": "/Applications/CotEditor.app/Contents/MacOS/CotEditor", "bundle_id": "com.coteditor.CotEditor", "short_version": "7.2.1", "bundle_version": "863"},
                "cwd": "/",
                "start_time": "2026-12-27T04:58:31.398Z", "start_wall_ms": 1798347511398,
                "end_time": "2026-12-27T04:58:33.139Z", "end_wall_ms": 1798347513139,
            }),
            encoding="utf-8",
        )
        r = run_cmd([apptrace, "summary", "--reanalyze", str(out)])
        check(r.returncode == 0, f"summary --reanalyze failed: {r.stderr}")
        rj, st = load_report(out)
        check(rj["result"] == "crashed", f"expected crashed, got {rj['result']}")
        ff = rj["first_failure"]
        check(ff is not None and ff["kind"] == "crash_signal",
              f"crash must rank above missing-image warning, got {ff}\n{st}")
        check("Could not find image" not in ff["detail"],
              f"missing-image warning must not be first_failure: {ff}")

    # 25. Runner helpers: window-list parsing, identical-desktop screenshot flag, no /Users/eden chmod
    def case_runner_window_list_and_desktop_flag(out: Path):
        out.mkdir(parents=True, exist_ok=True)
        e2e_dir = Path(__file__).resolve().parents[2] / "desktop-e2e"
        if str(e2e_dir) not in sys.path:
            sys.path.insert(0, str(e2e_dir))
        import apptrace_runner as ar  # type: ignore

        sample_wl = (
            "WIN wid=1 pid=18 onscreen=1 w=1280 h=24 app=SystemUIServer title=MenuBar\n"
            "WIN wid=2 pid=19 onscreen=1 w=600 h=64 app=Dock title=Dock\n"
            "WIN wid=263 pid=81 onscreen=1 w=800 h=628 app=sublime_text title=hello.txt\n"
            "WIN wid=264 pid=81 onscreen=0 w=800 h=628 app=sublime_text title=hidden\n"
            "WIN wid=265 pid=81 onscreen=1 w=0 h=0 app=sublime_text title=zero\n"
            "WINDOWS=5\n"
        )
        matched = ar.parse_window_list_output(sample_wl, tracked_pids={81})
        check(len(matched) == 1 and matched[0]["wid"] == 263 and matched[0]["app"] == "sublime_text",
              f"expected single visible app window wid=263, got {matched}")
        unmatched = ar.parse_window_list_output(sample_wl, tracked_pids={999})
        check(unmatched == [], f"expected no windows for pid 999, got {unmatched}")

        desk = out / "01-desktop.png"
        mid = out / "app-mid.png"
        end = out / "app-end.png"
        desk.write_bytes(b"PNG-DESKTOP-BASELINE-BYTES")
        mid.write_bytes(b"PNG-DESKTOP-BASELINE-BYTES")
        end.write_bytes(b"PNG-DESKTOP-BASELINE-BYTES")
        same = ar.evaluate_screenshots(desk, mid, end)
        check(same["screenshot_identical_to_desktop"] is True,
              f"expected identical desktop screenshot to be flagged True: {same}")

        end.write_bytes(b"PNG-APP-WINDOW-DRAWN-BYTES")
        diff = ar.evaluate_screenshots(desk, mid, end)
        check(diff["screenshot_identical_to_desktop"] is False,
              f"expected changed screenshot to be False: {diff}")

        runner_src = (e2e_dir / "apptrace_runner.py").read_text(encoding="utf-8")
        check("chmod 0777 {shlex.quote(eden_home)}" not in runner_src
              and "chmod 0777 /Users/eden" not in runner_src,
              "apptrace_runner.py must not chmod 0777 /Users/eden")

    # 26. #133: default report dir falls back to ~/Library/Logs/apptrace when cwd is unwritable
    def case_unwritable_cwd_fallback(out: Path):
        out.mkdir(parents=True, exist_ok=True)
        if hasattr(os, "geteuid") and os.geteuid() == 0:
            return
        ro = out / "readonly"
        home = out / "home"
        ro.mkdir()
        home.mkdir()
        os.chmod(ro, 0o555)
        try:
            env = os.environ.copy()
            env["HOME"] = str(home)
            r = run_cmd([apptrace, "run", "--timeout", "10", str(bindir / "t_normal_exit")],
                        env=env, cwd=str(ro))
            check(r.returncode == 0, f"apptrace exit {r.returncode}: {r.stderr}")
            log_root = home / "Library" / "Logs" / "apptrace"
            reports = list(log_root.glob("apptrace-*"))
            check(len(reports) == 1 and reports[0].is_dir(),
                  f"expected fallback report under {log_root}, got {reports}; stderr={r.stderr}")
            check((reports[0] / "report.json").is_file(),
                  f"fallback report missing report.json: {reports[0]}")
        finally:
            os.chmod(ro, 0o755)

    run_case("01_normal_exit", case_normal_exit)
    run_case("02_error_exit", case_error_exit)
    run_case("03_abort", case_abort)
    run_case("04_segfault", case_segfault)
    run_case("05_objc_exception", case_objc_exception)
    run_case("06_unrecognized_selector", case_unrecognized_selector)
    run_case("07_missing_symbol", case_missing_symbol)
    run_case("08_missing_library", case_missing_library)
    run_case("09_unimpl", case_unimpl)
    run_case("10_hang", case_hang)
    run_case("11_child_crash", case_child_crash)
    run_case("12_output_50mb", case_output_50mb)
    run_case("13_killed_midrun", case_killed_midrun)
    run_case("14_attach_and_export", case_attach_and_export)
    run_case("15_deep_dyld", case_deep_flag)
    run_case("16_possible_problems_exit0", case_possible_problems_exit0)
    run_case("17_delayed_and_missing_ips", case_delayed_and_missing_ips)
    run_case("18_vlc_idle_still_running", case_vlc_idle_still_running)
    run_case("19_chromium_fatal_check_failed", case_chromium_fatal_check_failed)
    run_case("20_pre_crash_error", case_pre_crash_error)
    run_case("21_syslog_status_reporting", case_syslog_status_reporting)
    run_case("22_mostly_idle_still_running", case_mostly_idle_still_running)
    run_case("23_full_crash_stack_frames", case_full_crash_stack_frames)
    run_case("24_crash_ranks_above_missing_image", case_crash_ranks_above_missing_image)
    run_case("25_runner_window_list_and_desktop_flag", case_runner_window_list_and_desktop_flag)
    run_case("26_unwritable_cwd_fallback", case_unwritable_cwd_fallback)

    print(f"\nSUMMARY: {len(passed)} passed, {len(failed)} failed (workdir: {work})")
    if failed:
        for name, err in failed:
            print(f"  FAIL {name}: {err}")
        sys.exit(1)


if __name__ == "__main__":
    main()
