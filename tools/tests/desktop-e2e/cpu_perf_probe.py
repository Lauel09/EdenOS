#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""P1-LIVE-67 CPU desktop drawing frame-time harness (mouse-free).

A program inside EdenOS (the AppKit dirty-rect helper) redraws a 64x64 pt area
at 60 Hz while SkyLightServer logs ``NEON-CA perf`` lines for the
``appkit_dirty_rect`` scenario; this module parses those lines and enforces the
P1-LIVE-67 budgets (``avg <= 8.0 ms``, ``p99 <= 16.7 ms``). It also guards
against a busy host (``NOT MEASURED``), supports ``EDEN_GUI_BREAK=frame_budget``
fault injection, and exposes a deterministic host-only self-test. No mouse, no
keyboard, no screenshots.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import statistics
import sys
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence

SCENARIOS: tuple = ("appkit_dirty_rect",)

AVG_BUDGET_MS: float = 8.0
P99_BUDGET_MS: float = 16.7
DEFAULT_RUNS: int = 3
DEFAULT_SMP: int = 4

EXIT_PASS: int = 0
EXIT_FAIL: int = 1
EXIT_NOT_MEASURED: int = 2

# Matches CARenderServerCore.c:
#   NEON-CA perf frames=<N> avg_us=<A> p99_us=<P> max_us=<M> rects=<R> ... backend=<B> ...
PERF_LINE_RE = re.compile(r"NEON-CA perf\s+(?P<fields>[^\r\n]+)")
KV_RE = re.compile(r"([A-Za-z0-9_]+)=([^\s]+)")


def parse_broken_flags(env_value: Optional[str] = None) -> set:
    """Return the set of active ``EDEN_GUI_BREAK`` tokens."""
    raw = os.environ.get("EDEN_GUI_BREAK", "") if env_value is None else env_value
    return {tok.strip() for tok in raw.split(",") if tok.strip()}


def is_frame_budget_broken(env_value: Optional[str] = None) -> bool:
    """True when ``EDEN_GUI_BREAK`` requests ``frame_budget`` fault injection."""
    return "frame_budget" in parse_broken_flags(env_value)


def compute_host_load_limit(cpu_count: int) -> float:
    """Return the maximum 1-minute load average allowed for an idle host."""
    return max(2.0, float(max(1, cpu_count)) * 0.5)


def check_host_load(
    smp: int = DEFAULT_SMP,
    *,
    load1_override: Optional[float] = None,
    cpu_count_override: Optional[int] = None,
    simulate_busy_override: Optional[bool] = None,
    max_load_override: Optional[float] = None,
) -> Dict[str, Any]:
    """Inspect host 1-minute load average and CPU count; flag busy hosts."""
    if cpu_count_override is not None:
        cpu_count = max(1, int(cpu_count_override))
    else:
        cpu_count = max(1, int(os.cpu_count() or 1))

    if load1_override is not None:
        load1 = float(load1_override)
    else:
        try:
            load1 = float(os.getloadavg()[0])
        except (AttributeError, OSError):
            load1 = 0.0

    limit = (
        float(max_load_override)
        if max_load_override is not None
        else compute_host_load_limit(cpu_count)
    )

    if simulate_busy_override is not None:
        simulated_busy = bool(simulate_busy_override)
    else:
        simulated_busy = os.environ.get("EDEN_PERF_SIMULATE_BUSY", "").strip() == "1"

    busy = simulated_busy or (load1 > limit)
    return {
        "load1": round(load1, 3),
        "cpu_count": cpu_count,
        "load_limit": round(limit, 3),
        "smp": int(smp),
        "simulated_busy": simulated_busy,
        "busy": busy,
    }


def parse_perf_line(line: str) -> Optional[Dict[str, Any]]:
    """Parse a single ``NEON-CA perf ...`` line into a structured dict."""
    m = PERF_LINE_RE.search(line)
    if not m:
        return None
    kv = dict(KV_RE.findall(m.group("fields")))
    required = ("frames", "avg_us", "p99_us", "max_us")
    if not all(k in kv for k in required):
        return None
    try:
        parsed: Dict[str, Any] = {
            "frames": int(kv["frames"]),
            "avg_us": int(kv["avg_us"]),
            "p99_us": int(kv["p99_us"]),
            "max_us": int(kv["max_us"]),
            "rects": int(kv.get("rects", "0")),
            "backend": kv.get("backend", "unknown"),
            "reset": kv.get("reset", "0") in ("1", "true", "yes"),
        }
        if "scenario" in kv:
            parsed["scenario"] = kv["scenario"]
        return parsed
    except ValueError:
        return None


SCENARIO_RESET_RE = re.compile(
    r"(?:P1-LIVE-67\s+SCENARIO\s+RESET|NEON-CA\s+perf-reset)\s+(?:scenario=)?(?P<name>[A-Za-z0-9_-]+)"
)


def parse_run_log(log_text: str, scenarios: Sequence[str] = SCENARIOS) -> Dict[str, Any]:
    """Parse one run's serial log into per-scenario frame metrics."""
    scenarios_samples: Dict[str, List[Dict[str, Any]]] = {}
    scenarios_reset: Dict[str, bool] = {}

    for line in log_text.splitlines():
        m_reset = SCENARIO_RESET_RE.search(line)
        if m_reset:
            name = m_reset.group("name")
            if name in scenarios:
                scenarios_reset[name] = True
                scenarios_samples.setdefault(name, [])
            continue
        perf = parse_perf_line(line)
        if perf is not None:
            target = perf.get("scenario")
            if isinstance(target, str) and target in scenarios:
                scenarios_samples.setdefault(target, [])
                if perf.get("reset"):
                    scenarios_reset[target] = True
                scenarios_samples[target].append(perf)

    scenario_results: Dict[str, Dict[str, Any]] = {}
    for name in scenarios:
        samples = scenarios_samples.get(name, [])
        if not samples:
            scenario_results[name] = {
                "frames": 0, "avg_ms": 0.0, "p99_ms": 0.0, "max_ms": 0.0,
                "backend": "unknown", "mode": "missing",
            }
            continue
        last = samples[-1]
        scenario_results[name] = {
            "frames": int(last["frames"]),
            "avg_ms": round(float(last["avg_us"]) / 1000.0, 3),
            "p99_ms": round(float(max(s["p99_us"] for s in samples)) / 1000.0, 3),
            "max_ms": round(float(max(s["max_us"] for s in samples)) / 1000.0, 3),
            "rects": int(last.get("rects", 0)),
            "backend": str(last.get("backend", "unknown")),
            "mode": "reset" if scenarios_reset.get(name) else "direct",
        }

    return {"scenarios": scenario_results}


def apply_frame_budget_fault(
    parsed_runs: List[Dict[str, Any]],
    target_scenario: str = "appkit_dirty_rect",
) -> List[Dict[str, Any]]:
    """Inject a synthetic slow frame (> 8.0 ms avg and > 16.7 ms p99) into runs."""
    injected: List[Dict[str, Any]] = []
    for run in parsed_runs:
        sc_copy = {k: dict(v) for k, v in run["scenarios"].items()}
        entry = dict(sc_copy.get(target_scenario, {}))
        entry["frames"] = max(int(entry.get("frames", 0)), 60)
        entry["avg_ms"] = max(float(entry.get("avg_ms", 0.0)), 12.5)
        entry["p99_ms"] = max(float(entry.get("p99_ms", 0.0)), 24.4)
        entry["max_ms"] = max(float(entry.get("max_ms", 0.0)), 31.0)
        entry["backend"] = entry.get("backend", "cpu")
        entry["mode"] = "fault_injected"
        sc_copy[target_scenario] = entry
        injected.append({"scenarios": sc_copy})
    return injected


def evaluate_runs(
    run_logs: Sequence[str],
    *,
    smp: int = DEFAULT_SMP,
    avg_budget_ms: float = AVG_BUDGET_MS,
    p99_budget_ms: float = P99_BUDGET_MS,
    inject_fault: Optional[bool] = None,
    load1_override: Optional[float] = None,
    cpu_count_override: Optional[int] = None,
    simulate_busy_override: Optional[bool] = None,
    max_load_override: Optional[float] = None,
    scenarios: Sequence[str] = SCENARIOS,
) -> Dict[str, Any]:
    """Parse runs, compute median-of-N, enforce budgets & host guard."""
    host = check_host_load(
        smp=smp,
        load1_override=load1_override,
        cpu_count_override=cpu_count_override,
        simulate_busy_override=simulate_busy_override,
        max_load_override=max_load_override,
    )
    fault_active = is_frame_budget_broken() if inject_fault is None else bool(inject_fault)

    parsed_runs = [parse_run_log(text, scenarios=scenarios) for text in run_logs]
    if fault_active:
        target_fault = scenarios[0]
        parsed_runs = apply_frame_budget_fault(parsed_runs, target_scenario=target_fault)

    aggregated: Dict[str, Dict[str, Any]] = {}
    failing_scenarios: List[str] = []
    for name in scenarios:
        per_run = [r["scenarios"][name] for r in parsed_runs] if parsed_runs else []
        frames_list = [int(x["frames"]) for x in per_run]
        avg_list = [float(x["avg_ms"]) for x in per_run]
        p99_list = [float(x["p99_ms"]) for x in per_run]
        max_list = [float(x["max_ms"]) for x in per_run]
        backends = sorted({str(x.get("backend", "unknown")) for x in per_run if x.get("frames", 0) > 0})
        modes = sorted({str(x.get("mode", "missing")) for x in per_run})

        if per_run:
            med_frames = int(statistics.median(frames_list))
            med_avg = round(float(statistics.median(avg_list)), 3)
            med_p99 = round(float(statistics.median(p99_list)), 3)
            med_max = round(float(statistics.median(max_list)), 3)
        else:
            med_frames, med_avg, med_p99, med_max = 0, 0.0, 0.0, 0.0

        ok = (
            len(parsed_runs) > 0
            and med_frames > 0
            and med_avg <= avg_budget_ms
            and med_p99 <= p99_budget_ms
        )
        if not ok:
            failing_scenarios.append(name)

        aggregated[name] = {
            "median_frames": med_frames,
            "median_avg_ms": med_avg,
            "median_p99_ms": med_p99,
            "median_max_ms": med_max,
            "runs_avg_ms": avg_list,
            "runs_p99_ms": p99_list,
            "runs_max_ms": max_list,
            "runs_frames": frames_list,
            "backends": backends,
            "modes": modes,
            "pass": ok,
        }

    if host["busy"]:
        verdict = "NOT MEASURED"
        exit_code = EXIT_NOT_MEASURED
    elif fault_active or failing_scenarios:
        verdict = "FAIL"
        exit_code = EXIT_FAIL
    else:
        verdict = "PASS"
        exit_code = EXIT_PASS

    return {
        "ticket": "P1-LIVE-67",
        "verdict": verdict,
        "exit_code": exit_code,
        "runs_count": len(parsed_runs),
        "fault_injected": fault_active,
        "budgets": {"avg_ms": avg_budget_ms, "p99_ms": p99_budget_ms},
        "host": host,
        "scenarios": aggregated,
        "failing_scenarios": failing_scenarios,
    }


def format_check_lines(
    report: Dict[str, Any], prefix: str = "cpu-perf", scenarios: Sequence[str] = SCENARIOS
) -> List[str]:
    """Render machine-parseable ``CHECK <key>: <val>`` lines from a report."""
    lines: List[str] = []
    host = report["host"]
    host_status = "NOT MEASURED" if host["busy"] else "PASS"
    lines.append(
        f"CHECK {prefix}-host-load: {host_status} "
        f"load1={host['load1']:.3f} limit={host['load_limit']:.3f} "
        f"cpus={host['cpu_count']} smp={host['smp']} "
        f"simulated_busy={int(host['simulated_busy'])}"
    )
    budgets = report["budgets"]
    for name in scenarios:
        sc = report["scenarios"][name]
        st = "NOT MEASURED" if host["busy"] else ("PASS" if sc["pass"] else "FAIL")
        backend = ",".join(sc["backends"]) if sc["backends"] else "none"
        mode = ",".join(sc["modes"]) if sc["modes"] else "none"
        lines.append(
            f"CHECK {prefix}-{name}: {st} "
            f"median_avg_ms={sc['median_avg_ms']:.3f} (budget<={budgets['avg_ms']:.1f}) "
            f"median_p99_ms={sc['median_p99_ms']:.3f} (budget<={budgets['p99_ms']:.1f}) "
            f"median_max_ms={sc['median_max_ms']:.3f} "
            f"frames={sc['median_frames']} backend={backend} mode={mode}"
        )
    failing = ",".join(report["failing_scenarios"]) if report["failing_scenarios"] else "none"
    lines.append(
        f"CHECK {prefix}-verdict: {report['verdict']} "
        f"runs={report['runs_count']} fault_injected={int(report['fault_injected'])} "
        f"failing={failing} smp={host['smp']}"
    )
    return lines


def _build_synthetic_run_log(run_index: int) -> str:
    """Build a realistic deterministic serial log for appkit_dirty_rect."""
    jitter_us = (0, 120, 240)[run_index % 3]
    n_frames = 60
    avg_u = 1200 + jitter_us
    p99_u = 3200 + jitter_us
    max_u = 4400 + jitter_us
    return (
        f"NEON-CA perf-reset scenario=appkit_dirty_rect\n"
        f"NEON-CA perf frames={n_frames} avg_us={avg_u} p99_us={p99_u} "
        f"max_us={max_u} rects=2 max_rects=3 full=0 cursor_avg_us=900 "
        f"last_dirty=64x64 backend=cpu scenario=appkit_dirty_rect\n"
        "NEON-CA perf-reset scenario=end\n"
    )


def run_self_test(json_out: Optional[Path] = None, smp: int = DEFAULT_SMP) -> int:
    """Run a deterministic host-only unit suite (no VM)."""
    all_ok = True
    summary: Dict[str, Any] = {
        "ticket": "P1-LIVE-67",
        "mode": "self-test",
        "cases": {},
    }

    logs = [_build_synthetic_run_log(i) for i in range(3)]
    clean = evaluate_runs(
        logs, smp=smp, inject_fault=False,
        load1_override=0.5, cpu_count_override=8, simulate_busy_override=False,
    )
    for line in format_check_lines(clean, prefix="selftest-clean"):
        print(line)
    case1_ok = (
        clean["verdict"] == "PASS"
        and clean["exit_code"] == EXIT_PASS
        and len(clean["failing_scenarios"]) == 0
        and clean["scenarios"]["appkit_dirty_rect"]["median_frames"] > 0
    )
    print(f"CHECK selftest-case1-clean-median-pass: {'PASS' if case1_ok else 'FAIL'} verdict={clean['verdict']}")
    summary["cases"]["clean_pass"] = {"pass": case1_ok, "report": clean}
    all_ok = all_ok and case1_ok

    prev_break = os.environ.get("EDEN_GUI_BREAK")
    try:
        os.environ["EDEN_GUI_BREAK"] = "frame_budget"
        fault = evaluate_runs(
            logs, smp=smp, inject_fault=None,
            load1_override=0.5, cpu_count_override=8, simulate_busy_override=False,
        )
    finally:
        if prev_break is None:
            os.environ.pop("EDEN_GUI_BREAK", None)
        else:
            os.environ["EDEN_GUI_BREAK"] = prev_break
    for line in format_check_lines(fault, prefix="selftest-fault"):
        print(line)
    case2_ok = (
        fault["verdict"] == "FAIL"
        and fault["exit_code"] == EXIT_FAIL
        and fault["fault_injected"] is True
        and "appkit_dirty_rect" in fault["failing_scenarios"]
    )
    print(f"CHECK selftest-case2-frame-budget-break: {'PASS' if case2_ok else 'FAIL'} verdict={fault['verdict']}")
    summary["cases"]["frame_budget_break"] = {"pass": case2_ok, "report": fault}
    all_ok = all_ok and case2_ok

    sim_busy = evaluate_runs(
        logs, smp=smp, inject_fault=False,
        load1_override=0.5, cpu_count_override=8, simulate_busy_override=True,
    )
    for line in format_check_lines(sim_busy, prefix="selftest-busy"):
        print(line)
    case3_ok = (
        sim_busy["verdict"] == "NOT MEASURED"
        and sim_busy["exit_code"] == EXIT_NOT_MEASURED
        and sim_busy["verdict"] != "PASS"
    )
    print(f"CHECK selftest-case3-busy-host-not-measured: {'PASS' if case3_ok else 'FAIL'} verdict={sim_busy['verdict']}")
    summary["cases"]["busy_host_not_measured"] = {"pass": case3_ok, "report": sim_busy}
    all_ok = all_ok and case3_ok

    summary["verdict"] = "PASS" if all_ok else "FAIL"
    if json_out is not None:
        json_out.parent.mkdir(parents=True, exist_ok=True)
        json_out.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(f"CHECK selftest-json-artifact: PASS path={json_out}")

    print(f"CHECK P1-LIVE-67-self-test: {'PASS' if all_ok else 'FAIL'}")
    return EXIT_PASS if all_ok else EXIT_FAIL


def main(argv: Sequence[str]) -> int:
    parser = argparse.ArgumentParser(description="P1-LIVE-67 CPU frame-time harness (mouse-free).")
    parser.add_argument("--self-test", action="store_true", help="Run the host-only unit suite")
    parser.add_argument("--check-host-busy", action="store_true", help="Report host load; exit 2 if busy, 0 if idle")
    parser.add_argument("--smp", type=int, default=DEFAULT_SMP)
    parser.add_argument("--max-load", type=float, default=None)
    parser.add_argument("--run-log", action="append", default=[], help="A serial run log to evaluate")
    parser.add_argument("--json-out", type=Path, default=None)
    args = parser.parse_args(list(argv))

    if args.self_test:
        return run_self_test(args.json_out, smp=args.smp)

    if args.check_host_busy:
        host = check_host_load(smp=args.smp, max_load_override=args.max_load)
        print(
            f"CHECK cpu-perf-host-load: {'NOT MEASURED' if host['busy'] else 'PASS'} "
            f"load1={host['load1']:.3f} limit={host['load_limit']:.3f} "
            f"cpus={host['cpu_count']} smp={host['smp']}"
        )
        return EXIT_NOT_MEASURED if host["busy"] else EXIT_PASS

    if not args.run_log:
        parser.error("one of --self-test, --check-host-busy, or --run-log is required")

    run_logs = [Path(p).read_text(encoding="utf-8", errors="replace") for p in args.run_log]
    report = evaluate_runs(run_logs, smp=args.smp, max_load_override=args.max_load)
    for line in format_check_lines(report):
        print(line)
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return report["exit_code"]


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
