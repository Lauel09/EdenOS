#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""P1-LIVE-67 CPU desktop drawing frame-time & app launch timing harness.

Parses SkyLightServer ``NEON-CA perf`` lines across the 5 required scenarios
(``window_drag``, ``window_resize``, ``dock_sweep``, ``menu_open``,
``scrolling``), computes per-scenario frame-time metrics (supporting both
cumulative-counter deltas between scenario markers and per-scenario reset
counters), aggregates across 3 runs by median, enforces P1-LIVE-67 budgets
(``avg <= 8.0 ms``, ``p99 <= 16.7 ms``), guards against busy hosts
(``NOT MEASURED``), supports ``EDEN_GUI_BREAK=frame_budget`` fault injection,
and records Dock-click-to-first-drawn-window app launch latencies for
``System Settings``, ``Filer``, and ``Alacritty``.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import statistics
import sys
from pathlib import Path
from typing import Any, Dict, Iterable, List, Optional, Sequence, Tuple

SCENARIOS: Tuple[str, ...] = (
    "window_drag",
    "window_resize",
    "dock_sweep",
    "menu_open",
    "scrolling",
)

LAUNCH_APPS: Tuple[str, ...] = (
    "System Settings",
    "Filer",
    "Alacritty",
)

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

# Scenario markers (Slice 1 host-injected markers and Slice 2 reset markers).
SCENARIO_BEGIN_RE = re.compile(
    r"(?:P1-LIVE-67\s+SCENARIO\s+BEGIN|NEON-CA\s+scenario-begin)\s+(?P<name>[A-Za-z0-9_-]+)"
)
SCENARIO_END_RE = re.compile(
    r"(?:P1-LIVE-67\s+SCENARIO\s+END|NEON-CA\s+scenario-end)\s+(?P<name>[A-Za-z0-9_-]+)"
)
SCENARIO_RESET_RE = re.compile(
    r"(?:P1-LIVE-67\s+SCENARIO\s+RESET|NEON-CA\s+perf-reset)\s+(?:scenario=)?(?P<name>[A-Za-z0-9_-]+)"
)

# App launch timing markers (Dock-click-to-first-drawn-window).
# Form 1 (direct):  P1-LIVE-67 LAUNCH app="System Settings" ms=412.5
# Form 2 (paired):  P1-LIVE-67 LAUNCH CLICK app="System Settings" ts_ms=1000.0
#                   P1-LIVE-67 LAUNCH FIRST_FRAME app="System Settings" ts_ms=1412.5
LAUNCH_DIRECT_RE = re.compile(
    r'P1-LIVE-67\s+LAUNCH\s+app=(?:"(?P<qapp>[^"]+)"|(?P<app>\S+))\s+ms=(?P<ms>[0-9]+(?:\.[0-9]+)?)'
)
LAUNCH_EVENT_RE = re.compile(
    r'P1-LIVE-67\s+LAUNCH\s+(?P<kind>CLICK|FIRST_FRAME)\s+app=(?:"(?P<qapp>[^"]+)"|(?P<app>\S+))\s+ts_ms=(?P<ts>[0-9]+(?:\.[0-9]+)?)'
)


def parse_broken_flags(env_value: Optional[str] = None) -> set:
    """Return the set of active ``EDEN_GUI_BREAK`` tokens."""
    raw = os.environ.get("EDEN_GUI_BREAK", "") if env_value is None else env_value
    return {tok.strip() for tok in raw.split(",") if tok.strip()}


def is_frame_budget_broken(env_value: Optional[str] = None) -> bool:
    """True when ``EDEN_GUI_BREAK`` requests ``frame_budget`` fault injection."""
    return "frame_budget" in parse_broken_flags(env_value)


def app_slug(app_name: str) -> str:
    """Convert an app display name into a lowercase CHECK key slug."""
    return re.sub(r"[^a-z0-9]+", "-", app_name.lower()).strip("-")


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


def _compute_scenario_metrics(
    samples: Sequence[Dict[str, Any]],
    baseline: Optional[Dict[str, Any]],
    explicit_reset: bool,
) -> Dict[str, Any]:
    """Compute per-scenario avg/p99/max ms and frame count from perf samples."""
    if not samples:
        return {
            "frames": 0,
            "avg_ms": 0.0,
            "p99_ms": 0.0,
            "max_ms": 0.0,
            "rects": 0,
            "backend": "unknown",
            "mode": "missing",
        }

    first = samples[0]
    last = samples[-1]
    counter_reset = explicit_reset or bool(first.get("reset"))
    if not counter_reset and baseline is not None and last["frames"] < baseline["frames"]:
        counter_reset = True

    if counter_reset or baseline is None:
        frames = int(last["frames"])
        avg_us = float(last["avg_us"])
        p99_us = float(max(s["p99_us"] for s in samples))
        max_us = float(max(s["max_us"] for s in samples))
        mode = "reset" if counter_reset else "direct"
    else:
        delta_frames = int(last["frames"]) - int(baseline["frames"])
        if delta_frames <= 0:
            frames = 0
            avg_us = 0.0
            p99_us = 0.0
            max_us = 0.0
        else:
            prev_total_us = int(baseline["frames"]) * int(baseline["avg_us"])
            curr_total_us = int(last["frames"]) * int(last["avg_us"])
            delta_total_us = max(0, curr_total_us - prev_total_us)
            frames = delta_frames
            avg_us = float(delta_total_us) / float(delta_frames)
            # Without Slice 2 per-scenario ring reset, take the scenario's
            # observed rolling p99_us and max_us from samples in the window.
            p99_us = float(max(s["p99_us"] for s in samples))
            max_us = float(max(s["max_us"] for s in samples))
        mode = "delta"

    return {
        "frames": frames,
        "avg_ms": round(avg_us / 1000.0, 3),
        "p99_ms": round(p99_us / 1000.0, 3),
        "max_ms": round(max_us / 1000.0, 3),
        "rects": int(last.get("rects", 0)),
        "backend": str(last.get("backend", "unknown")),
        "mode": mode,
    }


def parse_run_log(log_text: str) -> Dict[str, Any]:
    """Parse one run's serial log into per-scenario frame metrics & app launches."""
    scenarios_samples: Dict[str, List[Dict[str, Any]]] = {}
    scenarios_baseline: Dict[str, Optional[Dict[str, Any]]] = {}
    scenarios_reset: Dict[str, bool] = {}

    active_scenario: Optional[str] = None
    last_perf: Optional[Dict[str, Any]] = None

    launch_click_ts: Dict[str, float] = {}
    launch_ms: Dict[str, float] = {}

    for line in log_text.splitlines():
        m_reset = SCENARIO_RESET_RE.search(line)
        if m_reset:
            name = m_reset.group("name")
            scenarios_reset[name] = True
            scenarios_baseline[name] = None
            active_scenario = name
            scenarios_samples.setdefault(name, [])
            continue

        m_begin = SCENARIO_BEGIN_RE.search(line)
        if m_begin:
            name = m_begin.group("name")
            active_scenario = name
            scenarios_samples.setdefault(name, [])
            if name not in scenarios_reset:
                scenarios_baseline[name] = last_perf
            continue

        m_end = SCENARIO_END_RE.search(line)
        if m_end:
            name = m_end.group("name")
            if active_scenario == name:
                active_scenario = None
            continue

        perf = parse_perf_line(line)
        if perf is not None:
            tagged = perf.get("scenario")
            target = tagged if isinstance(tagged, str) else active_scenario
            if target is not None:
                scenarios_samples.setdefault(target, [])
                if target not in scenarios_baseline and not scenarios_reset.get(target, False):
                    scenarios_baseline[target] = last_perf
                if perf.get("reset"):
                    scenarios_reset[target] = True
                scenarios_samples[target].append(perf)
            last_perf = perf
            continue

        m_ld = LAUNCH_DIRECT_RE.search(line)
        if m_ld:
            app = m_ld.group("qapp") or m_ld.group("app")
            launch_ms[app] = round(float(m_ld.group("ms")), 3)
            continue

        m_le = LAUNCH_EVENT_RE.search(line)
        if m_le:
            kind = m_le.group("kind")
            app = m_le.group("qapp") or m_le.group("app")
            ts = float(m_le.group("ts"))
            if kind == "CLICK":
                launch_click_ts[app] = ts
            elif kind == "FIRST_FRAME" and app in launch_click_ts:
                delta = max(0.0, ts - launch_click_ts[app])
                launch_ms[app] = round(delta, 3)

    scenario_results: Dict[str, Dict[str, Any]] = {}
    for name in SCENARIOS:
        samples = scenarios_samples.get(name, [])
        scenario_results[name] = _compute_scenario_metrics(
            samples=samples,
            baseline=scenarios_baseline.get(name),
            explicit_reset=scenarios_reset.get(name, False),
        )

    return {
        "scenarios": scenario_results,
        "app_launch_ms": launch_ms,
    }


def apply_frame_budget_fault(
    parsed_runs: List[Dict[str, Any]],
    target_scenario: str = "window_drag",
) -> List[Dict[str, Any]]:
    """Inject a synthetic slow frame (> 8.0 ms avg and > 16.7 ms p99) into runs."""
    injected: List[Dict[str, Any]] = []
    for run in parsed_runs:
        sc_copy = {k: dict(v) for k, v in run["scenarios"].items()}
        entry = dict(sc_copy.get(target_scenario, {}))
        entry["frames"] = max(int(entry.get("frames", 0)), 30)
        entry["avg_ms"] = max(float(entry.get("avg_ms", 0.0)), 12.5)
        entry["p99_ms"] = max(float(entry.get("p99_ms", 0.0)), 24.4)
        entry["max_ms"] = max(float(entry.get("max_ms", 0.0)), 31.0)
        entry["backend"] = entry.get("backend", "cpu")
        entry["mode"] = "fault_injected"
        sc_copy[target_scenario] = entry
        injected.append(
            {
                "scenarios": sc_copy,
                "app_launch_ms": dict(run.get("app_launch_ms", {})),
            }
        )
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
) -> Dict[str, Any]:
    """Parse multiple runs, compute median-of-N, enforce budgets & host guard."""
    host = check_host_load(
        smp=smp,
        load1_override=load1_override,
        cpu_count_override=cpu_count_override,
        simulate_busy_override=simulate_busy_override,
        max_load_override=max_load_override,
    )
    fault_active = is_frame_budget_broken() if inject_fault is None else bool(inject_fault)

    parsed_runs = [parse_run_log(text) for text in run_logs]
    if fault_active:
        parsed_runs = apply_frame_budget_fault(parsed_runs, target_scenario="window_drag")

    aggregated_scenarios: Dict[str, Dict[str, Any]] = {}
    failing_scenarios: List[str] = []

    for name in SCENARIOS:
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

        aggregated_scenarios[name] = {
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

    # App launch timing (baseline recording, never hard-fails per P1-LIVE-67 step 4).
    app_launch: Dict[str, Dict[str, Any]] = {}
    for app in LAUNCH_APPS:
        vals = [
            float(r["app_launch_ms"][app])
            for r in parsed_runs
            if app in r.get("app_launch_ms", {})
        ]
        app_launch[app] = {
            "recorded": len(vals) > 0,
            "median_ms": round(float(statistics.median(vals)), 3) if vals else None,
            "runs_ms": vals,
        }

    # Verdict precedence:
    #   1. Busy host -> NOT MEASURED (never PASS, exit 2).
    #   2. Fault injection active or any scenario over budget -> FAIL (exit 1).
    #   3. Otherwise -> PASS (exit 0).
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
        "budgets": {
            "avg_ms": avg_budget_ms,
            "p99_ms": p99_budget_ms,
        },
        "host": host,
        "scenarios": aggregated_scenarios,
        "failing_scenarios": failing_scenarios,
        "app_launch": app_launch,
    }


def format_check_lines(report: Dict[str, Any], prefix: str = "cpu-perf") -> List[str]:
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
    for name in SCENARIOS:
        sc = report["scenarios"][name]
        if host["busy"]:
            st = "NOT MEASURED"
        else:
            st = "PASS" if sc["pass"] else "FAIL"
        backend = ",".join(sc["backends"]) if sc["backends"] else "none"
        mode = ",".join(sc["modes"]) if sc["modes"] else "none"
        lines.append(
            f"CHECK {prefix}-{name}: {st} "
            f"median_avg_ms={sc['median_avg_ms']:.3f} (budget<={budgets['avg_ms']:.1f}) "
            f"median_p99_ms={sc['median_p99_ms']:.3f} (budget<={budgets['p99_ms']:.1f}) "
            f"median_max_ms={sc['median_max_ms']:.3f} "
            f"frames={sc['median_frames']} backend={backend} mode={mode}"
        )

    for app in LAUNCH_APPS:
        info = report["app_launch"][app]
        slug = app_slug(app)
        if info["recorded"] and info["median_ms"] is not None:
            lines.append(
                f"CHECK app-launch-{slug}: RECORDED "
                f"median_ms={info['median_ms']:.3f} runs={info['runs_ms']}"
            )
        else:
            lines.append(f"CHECK app-launch-{slug}: NOT_RECORDED runs=[]")

    failing = ",".join(report["failing_scenarios"]) if report["failing_scenarios"] else "none"
    lines.append(
        f"CHECK {prefix}-verdict: {report['verdict']} "
        f"runs={report['runs_count']} fault_injected={int(report['fault_injected'])} "
        f"failing={failing} smp={host['smp']}"
    )
    return lines


def _build_synthetic_run_log(
    run_index: int,
    *,
    use_reset_markers: bool = False,
) -> str:
    """Build a realistic deterministic serial log matching CARenderServerCore.c."""
    # Vary slightly across runs 0, 1, 2 so median-of-3 is genuinely exercised.
    # Run 0 = fast, Run 1 = middle (median), Run 2 = slightly higher (still within budget).
    jitter_us = (0, 350, 700)[run_index % 3]
    base_profiles = {
        "window_drag": (60, 4200, 9800, 12100),
        "window_resize": (45, 5100, 11400, 13900),
        "dock_sweep": (40, 3100, 7400, 9200),
        "menu_open": (30, 2600, 6200, 8100),
        "scrolling": (55, 4600, 10500, 13200),
    }
    launch_profiles = {
        "System Settings": 385.0 + run_index * 18.5,
        "Filer": 240.0 + run_index * 12.0,
        "Alacritty": 310.0 + run_index * 15.0,
    }

    lines: List[str] = []
    total_frames = 30
    total_us = 30 * 3000
    running_max = 6000
    lines.append(
        f"NEON-CA perf frames={total_frames} avg_us={total_us // total_frames} "
        f"p99_us=5200 max_us={running_max} rects=1 max_rects=2 full=1 "
        f"cursor_avg_us=1200 last_dirty=2560x1600 backend=cpu hw_cursor_moves=4 blur_buf_bytes=0"
    )

    for name in SCENARIOS:
        n_frames, avg_u, p99_u, max_u = base_profiles[name]
        avg_u += jitter_us
        p99_u += jitter_us
        max_u += jitter_us
        if use_reset_markers:
            lines.append(f"NEON-CA perf-reset scenario={name}")
            lines.append(f"P1-LIVE-67 SCENARIO BEGIN {name}")
            lines.append(
                f"NEON-CA perf frames={n_frames} avg_us={avg_u} p99_us={p99_u} "
                f"max_us={max_u} rects=2 max_rects=3 full=1 cursor_avg_us=900 "
                f"last_dirty=960x640 backend=cpu hw_cursor_moves=20 blur_buf_bytes=0"
            )
            lines.append(f"P1-LIVE-67 SCENARIO END {name}")
        else:
            lines.append(f"P1-LIVE-67 SCENARIO BEGIN {name}")
            total_frames += n_frames
            total_us += n_frames * avg_u
            running_max = max(running_max, max_u)
            cum_avg = total_us // total_frames
            lines.append(
                f"NEON-CA perf frames={total_frames} avg_us={cum_avg} p99_us={p99_u} "
                f"max_us={running_max} rects=2 max_rects=3 full=1 cursor_avg_us=900 "
                f"last_dirty=960x640 backend=cpu hw_cursor_moves=20 blur_buf_bytes=0"
            )
            lines.append(f"P1-LIVE-67 SCENARIO END {name}")

    ts = 10000.0 + run_index * 5000.0
    for idx, app in enumerate(LAUNCH_APPS):
        lat = launch_profiles[app]
        if idx == 0:
            # Exercise paired CLICK -> FIRST_FRAME parsing.
            lines.append(f'P1-LIVE-67 LAUNCH CLICK app="{app}" ts_ms={ts:.1f}')
            lines.append(f'P1-LIVE-67 LAUNCH FIRST_FRAME app="{app}" ts_ms={ts + lat:.1f}')
        else:
            # Exercise direct ms= parsing.
            lines.append(f'P1-LIVE-67 LAUNCH app="{app}" ms={lat:.1f}')
        ts += 1000.0

    return "\n".join(lines) + "\n"


def run_self_test(json_out: Optional[Path] = None, smp: int = DEFAULT_SMP) -> int:
    """Run deterministic host-only unit suite (no VM) for all 4 required checks."""
    all_ok = True
    summary: Dict[str, Any] = {
        "ticket": "P1-LIVE-67",
        "mode": "self-test",
        "live_host_snapshot": check_host_load(smp=smp, simulate_busy_override=False),
        "cases": {},
    }

    # Case 1a: Clean 3-run median PASS using cumulative delta-between-markers.
    delta_logs = [_build_synthetic_run_log(i, use_reset_markers=False) for i in range(3)]
    clean_report = evaluate_runs(
        delta_logs,
        smp=smp,
        inject_fault=False,
        load1_override=0.75,
        cpu_count_override=8,
        simulate_busy_override=False,
    )
    for line in format_check_lines(clean_report, prefix="selftest-clean"):
        print(line)
    clean_ok = (
        clean_report["verdict"] == "PASS"
        and clean_report["exit_code"] == EXIT_PASS
        and len(clean_report["failing_scenarios"]) == 0
        and clean_report["host"]["smp"] == smp
        and all(
            clean_report["scenarios"][s]["median_avg_ms"] <= AVG_BUDGET_MS
            and clean_report["scenarios"][s]["median_p99_ms"] <= P99_BUDGET_MS
            and clean_report["scenarios"][s]["median_frames"] > 0
            for s in SCENARIOS
        )
    )
    # Also verify Slice 2 per-scenario reset marker parsing gives matching medians.
    reset_logs = [_build_synthetic_run_log(i, use_reset_markers=True) for i in range(3)]
    reset_report = evaluate_runs(
        reset_logs,
        smp=smp,
        inject_fault=False,
        load1_override=0.75,
        cpu_count_override=8,
        simulate_busy_override=False,
    )
    reset_ok = (
        reset_report["verdict"] == "PASS"
        and all(
            abs(
                reset_report["scenarios"][s]["median_avg_ms"]
                - clean_report["scenarios"][s]["median_avg_ms"]
            )
            <= 0.05
            and reset_report["scenarios"][s]["modes"] == ["reset"]
            for s in SCENARIOS
        )
    )
    # Verify reset-only logs with trailing untagged perf after scenario=end do not pollute window_drag.
    reset_end_log = (
        "NEON-CA perf-reset scenario=window_drag\n"
        "NEON-CA perf frames=40 avg_us=4200 p99_us=9800 max_us=12100 rects=1 backend=cpu scenario=window_drag\n"
        "NEON-CA perf-reset scenario=scrolling\n"
        "NEON-CA perf frames=133 avg_us=6900 p99_us=27580 max_us=27580 rects=1 backend=cpu scenario=scrolling\n"
        "NEON-CA perf-reset scenario=end\n"
        "NEON-CA perf frames=135 avg_us=6899 p99_us=29958 max_us=31164 rects=1 backend=cpu\n"
    )
    reset_end_parsed = parse_run_log(reset_end_log)
    reset_isolation_ok = (
        reset_end_parsed["scenarios"]["window_drag"]["frames"] == 40
        and reset_end_parsed["scenarios"]["window_drag"]["avg_ms"] == 4.2
        and reset_end_parsed["scenarios"]["scrolling"]["frames"] == 133
    )
    case1_ok = clean_ok and reset_ok and reset_isolation_ok
    print(
        f"CHECK selftest-case1-clean-median-pass: {'PASS' if case1_ok else 'FAIL'} "
        f"verdict={clean_report['verdict']} reset_parity={int(reset_ok)} "
        f"reset_isolation={int(reset_isolation_ok)} "
        f"load1={clean_report['host']['load1']} smp={clean_report['host']['smp']}"
    )
    summary["cases"]["clean_median_pass"] = {
        "pass": case1_ok,
        "report": clean_report,
        "reset_parity": reset_ok,
        "reset_isolation": reset_isolation_ok,
    }
    all_ok = all_ok and case1_ok

    # Case 2: Slow-frame FAIL via EDEN_GUI_BREAK=frame_budget.
    prev_break = os.environ.get("EDEN_GUI_BREAK")
    try:
        os.environ["EDEN_GUI_BREAK"] = "frame_budget"
        fault_report = evaluate_runs(
            delta_logs,
            smp=smp,
            inject_fault=None,  # read from EDEN_GUI_BREAK
            load1_override=0.75,
            cpu_count_override=8,
            simulate_busy_override=False,
        )
    finally:
        if prev_break is None:
            os.environ.pop("EDEN_GUI_BREAK", None)
        else:
            os.environ["EDEN_GUI_BREAK"] = prev_break

    for line in format_check_lines(fault_report, prefix="selftest-fault"):
        print(line)
    case2_ok = (
        fault_report["verdict"] == "FAIL"
        and fault_report["exit_code"] == EXIT_FAIL
        and fault_report["fault_injected"] is True
        and "window_drag" in fault_report["failing_scenarios"]
    )
    print(
        f"CHECK selftest-case2-frame-budget-break: {'PASS' if case2_ok else 'FAIL'} "
        f"verdict={fault_report['verdict']} rc={fault_report['exit_code']} "
        f"failing={','.join(fault_report['failing_scenarios'])}"
    )
    summary["cases"]["frame_budget_break"] = {
        "pass": case2_ok,
        "report": fault_report,
    }
    all_ok = all_ok and case2_ok

    # Case 3: Busy-host NOT MEASURED via EDEN_PERF_SIMULATE_BUSY=1 AND high load1.
    prev_busy = os.environ.get("EDEN_PERF_SIMULATE_BUSY")
    try:
        os.environ["EDEN_PERF_SIMULATE_BUSY"] = "1"
        sim_busy_report = evaluate_runs(
            delta_logs,
            smp=smp,
            inject_fault=False,
            load1_override=0.50,
            cpu_count_override=8,
            simulate_busy_override=None,  # read from EDEN_PERF_SIMULATE_BUSY
        )
    finally:
        if prev_busy is None:
            os.environ.pop("EDEN_PERF_SIMULATE_BUSY", None)
        else:
            os.environ["EDEN_PERF_SIMULATE_BUSY"] = prev_busy

    high_load_report = evaluate_runs(
        delta_logs,
        smp=smp,
        inject_fault=False,
        load1_override=6.50,
        cpu_count_override=8,
        simulate_busy_override=False,
    )
    for line in format_check_lines(sim_busy_report, prefix="selftest-busy"):
        print(line)
    case3_ok = (
        sim_busy_report["verdict"] == "NOT MEASURED"
        and sim_busy_report["exit_code"] == EXIT_NOT_MEASURED
        and sim_busy_report["verdict"] != "PASS"
        and high_load_report["verdict"] == "NOT MEASURED"
        and high_load_report["exit_code"] == EXIT_NOT_MEASURED
    )
    print(
        f"CHECK selftest-case3-busy-host-not-measured: {'PASS' if case3_ok else 'FAIL'} "
        f"sim_verdict={sim_busy_report['verdict']} sim_rc={sim_busy_report['exit_code']} "
        f"load_verdict={high_load_report['verdict']} load_rc={high_load_report['exit_code']}"
    )
    summary["cases"]["busy_host_not_measured"] = {
        "pass": case3_ok,
        "sim_report": sim_busy_report,
        "high_load_report": high_load_report,
    }
    all_ok = all_ok and case3_ok

    # Case 4: App launch timing (System Settings, Filer, Alacritty) parsed & recorded in ms.
    launch = clean_report["app_launch"]
    case4_ok = all(
        launch[app]["recorded"]
        and launch[app]["median_ms"] is not None
        and launch[app]["median_ms"] > 0.0
        and len(launch[app]["runs_ms"]) == 3
        for app in LAUNCH_APPS
    )
    launch_summary = " ".join(
        f"{app_slug(app)}={launch[app]['median_ms']:.1f}ms" for app in LAUNCH_APPS
    )
    print(
        f"CHECK selftest-case4-app-launch-timing: {'PASS' if case4_ok else 'FAIL'} "
        f"{launch_summary}"
    )
    summary["cases"]["app_launch_timing"] = {
        "pass": case4_ok,
        "app_launch": launch,
    }
    all_ok = all_ok and case4_ok

    summary["verdict"] = "PASS" if all_ok else "FAIL"
    if json_out is not None:
        json_out.parent.mkdir(parents=True, exist_ok=True)
        json_out.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(f"CHECK selftest-json-artifact: PASS path={json_out}")

    print(f"CHECK P1-LIVE-67-self-test: {'PASS' if all_ok else 'FAIL'}")
    return EXIT_PASS if all_ok else EXIT_FAIL


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description="P1-LIVE-67 CPU desktop drawing frame-time & app launch timing probe."
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="Run deterministic host-only unit suite (no VM).",
    )
    parser.add_argument(
        "--check-host-busy",
        action="store_true",
        help="Check host load average only; exit 2 (NOT MEASURED) if busy, 0 if idle.",
    )
    parser.add_argument(
        "--run-log",
        action="append",
        default=[],
        help="Path to a serial log file for one run (pass 3 times for median-of-3).",
    )
    parser.add_argument(
        "--smp",
        type=int,
        default=int(os.environ.get("EDEN_PERF_SMP", str(DEFAULT_SMP))),
        help="Guest --smp vCPU count to record in output JSON/logs.",
    )
    parser.add_argument(
        "--avg-budget-ms",
        type=float,
        default=AVG_BUDGET_MS,
        help="Per-scenario median average frame-time budget in ms (default: 8.0).",
    )
    parser.add_argument(
        "--p99-budget-ms",
        type=float,
        default=P99_BUDGET_MS,
        help="Per-scenario median p99 frame-time budget in ms (default: 16.7).",
    )
    parser.add_argument(
        "--max-load",
        type=float,
        default=None,
        help="Override busy-host 1-minute load average threshold.",
    )
    parser.add_argument(
        "--json-out",
        type=Path,
        default=None,
        help="Optional path to write machine-readable JSON summary.",
    )
    args = parser.parse_args(argv)

    if args.self_test:
        return run_self_test(json_out=args.json_out, smp=args.smp)

    if args.check_host_busy:
        host = check_host_load(smp=args.smp, max_load_override=args.max_load)
        status = "NOT MEASURED" if host["busy"] else "PASS"
        print(
            f"CHECK cpu-perf-host-load: {status} "
            f"load1={host['load1']:.3f} limit={host['load_limit']:.3f} "
            f"cpus={host['cpu_count']} smp={host['smp']} "
            f"simulated_busy={int(host['simulated_busy'])}"
        )
        return EXIT_NOT_MEASURED if host["busy"] else EXIT_PASS

    if not args.run_log:
        parser.error("Provide --self-test, --check-host-busy, or at least one --run-log <path>")

    logs = [Path(p).read_text(encoding="utf-8", errors="replace") for p in args.run_log]
    report = evaluate_runs(
        logs,
        smp=args.smp,
        avg_budget_ms=args.avg_budget_ms,
        p99_budget_ms=args.p99_budget_ms,
        max_load_override=args.max_load,
    )
    for line in format_check_lines(report):
        print(line)
    if args.json_out is not None:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return int(report["exit_code"])


if __name__ == "__main__":
    sys.exit(main())
