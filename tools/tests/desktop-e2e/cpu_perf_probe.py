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
    "appkit_dirty_rect",
)

# GitHub #149 desktop responsiveness scenarios (theme/blur switching, live
# resize, real zoom, and Dock hover) measured with the same frame budgets.
DESKTOP_PERF_SCENARIOS: Tuple[str, ...] = (
    "theme_switch",
    "blur_switch",
    "window_resize",
    "atlas_zoom",
    "dock_hover",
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


def parse_run_log(
    log_text: str, scenarios: Sequence[str] = SCENARIOS
) -> Dict[str, Any]:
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
    for name in scenarios:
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
    scenarios: Sequence[str] = SCENARIOS,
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

    parsed_runs = [parse_run_log(text, scenarios=scenarios) for text in run_logs]
    if fault_active:
        target_fault = "window_drag" if "window_drag" in scenarios else scenarios[0]
        parsed_runs = apply_frame_budget_fault(parsed_runs, target_scenario=target_fault)

    aggregated_scenarios: Dict[str, Dict[str, Any]] = {}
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
        "ticket": "P1-LIVE-67" if tuple(scenarios) == tuple(SCENARIOS) else "P1-LIVE-149",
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


def evaluate_desktop_runs(
    run_logs: Sequence[str],
    **kwargs: Any,
) -> Dict[str, Any]:
    """Evaluate GitHub #149 desktop scenarios with the shared frame budgets."""
    report = evaluate_runs(run_logs, scenarios=DESKTOP_PERF_SCENARIOS, **kwargs)
    report["ticket"] = "P1-LIVE-149"
    return report


def format_desktop_check_lines(report: Dict[str, Any]) -> List[str]:
    return format_check_lines(
        report, prefix="desktop-perf", scenarios=DESKTOP_PERF_SCENARIOS
    )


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
        "appkit_dirty_rect": (60, 1200, 3200, 4400),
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


DRAG_DAMAGE_SCENARIO: str = "drag_damage"
DRAG_DAMAGE_MIN_STEPS: int = 8
DRAG_DAMAGE_AA_TOLERANCE: int = 2


def is_drag_damage_broken(env_value: Optional[str] = None) -> bool:
    """True when ``EDEN_GUI_BREAK`` requests ``drag_damage`` stale-pixel fault injection."""
    return "drag_damage" in parse_broken_flags(env_value)


def read_ppm_rgb(path: Path) -> Tuple[int, int, bytes]:
    """Read a binary P6 PPM file and return ``(width, height, rgb_bytes)``."""
    data = path.read_bytes()
    if not data.startswith(b"P6"):
        raise ValueError(f"Unsupported PPM magic in {path}")
    idx = 2
    n = len(data)
    tokens: List[bytes] = []
    while len(tokens) < 3 and idx < n:
        while idx < n and data[idx] in b" \t\r\n":
            idx += 1
        if idx < n and data[idx] == ord("#"):
            while idx < n and data[idx] != ord("\n"):
                idx += 1
            continue
        start = idx
        while idx < n and data[idx] not in b" \t\r\n#":
            idx += 1
        if idx > start:
            tokens.append(data[start:idx])
    if len(tokens) < 3:
        raise ValueError(f"Incomplete PPM header in {path}")
    width = int(tokens[0])
    height = int(tokens[1])
    maxval = int(tokens[2])
    if maxval != 255:
        raise ValueError(f"Unsupported PPM maxval={maxval} in {path}")
    if idx < n and data[idx] in b" \t\r\n":
        idx += 1
    expected = width * height * 3
    rgb = data[idx : idx + expected]
    if len(rgb) != expected:
        raise ValueError(
            f"Truncated PPM raster in {path}: got {len(rgb)} bytes, expected {expected}"
        )
    return width, height, rgb


def write_ppm_rgb(path: Path, width: int, height: int, rgb: bytes) -> None:
    """Write a binary P6 PPM file."""
    header = f"P6\n{width} {height}\n255\n".encode("ascii")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(header + rgb)


def _clamp_rect(
    rect: Sequence[int], x_min: int, y_min: int, x_max: int, y_max: int
) -> Optional[Tuple[int, int, int, int]]:
    x0 = max(x_min, int(rect[0]))
    y0 = max(y_min, int(rect[1]))
    x1 = min(x_max, int(rect[2]))
    y1 = min(y_max, int(rect[3]))
    if x0 >= x1 or y0 >= y1:
        return None
    return (x0, y0, x1, y1)


def rect_subtract(
    base: Tuple[int, int, int, int], cut: Optional[Tuple[int, int, int, int]]
) -> List[Tuple[int, int, int, int]]:
    """Return up to 4 non-overlapping rectangles covering ``base \\ cut``."""
    bx0, by0, bx1, by1 = base
    if bx0 >= bx1 or by0 >= by1:
        return []
    if cut is None:
        return [base]
    cx0 = max(bx0, cut[0])
    cy0 = max(by0, cut[1])
    cx1 = min(bx1, cut[2])
    cy1 = min(by1, cut[3])
    if cx0 >= cx1 or cy0 >= cy1:
        return [base]
    out: List[Tuple[int, int, int, int]] = []
    if by0 < cy0:
        out.append((bx0, by0, bx1, cy0))
    if cy1 < by1:
        out.append((bx0, cy1, bx1, by1))
    if bx0 < cx0:
        out.append((bx0, cy0, cx0, cy1))
    if cx1 < bx1:
        out.append((cx1, cy0, bx1, cy1))
    return out


def compare_uncovered_region(
    step_rgb: bytes,
    ref_rgb: bytes,
    width: int,
    height: int,
    old_rect: Sequence[int],
    new_rect: Sequence[int],
    *,
    menubar_h: int = 0,
    dock_top: Optional[int] = None,
    cursor_rect: Optional[Sequence[int]] = None,
    aa_tolerance: int = DRAG_DAMAGE_AA_TOLERANCE,
) -> Dict[str, Any]:
    """Compare uncovered old-frame pixels (``old_rect \\ new_rect``) against ``ref_rgb``."""
    y_min = max(0, int(menubar_h))
    y_max = height if dock_top is None else min(height, int(dock_top))
    old_c = _clamp_rect(old_rect, 0, y_min, width, y_max)
    new_c = _clamp_rect(new_rect, 0, y_min, width, y_max)
    cur_c = _clamp_rect(cursor_rect, 0, y_min, width, y_max) if cursor_rect is not None else None

    if old_c is None:
        return {
            "checked_pixels": 0,
            "mismatched_pixels": 0,
            "max_channel_diff": 0,
            "uncovered_rects": [],
            "samples": [],
        }

    strips = rect_subtract(old_c, new_c)
    if cur_c is not None:
        filtered: List[Tuple[int, int, int, int]] = []
        for s in strips:
            filtered.extend(rect_subtract(s, cur_c))
        strips = filtered

    row_stride = width * 3
    checked = 0
    mismatched = 0
    max_diff = 0
    samples: List[Dict[str, Any]] = []

    for rx0, ry0, rx1, ry1 in strips:
        span_px = rx1 - rx0
        checked += span_px * (ry1 - ry0)
        off0 = rx0 * 3
        off1 = rx1 * 3
        for y in range(ry0, ry1):
            base_off = y * row_stride
            s_row = step_rgb[base_off + off0 : base_off + off1]
            r_row = ref_rgb[base_off + off0 : base_off + off1]
            if s_row == r_row:
                continue
            for i in range(0, len(s_row), 3):
                dr = abs(s_row[i] - r_row[i])
                dg = abs(s_row[i + 1] - r_row[i + 1])
                db = abs(s_row[i + 2] - r_row[i + 2])
                d = dr if dr >= dg and dr >= db else (dg if dg >= db else db)
                if d > max_diff:
                    max_diff = d
                if d > aa_tolerance:
                    mismatched += 1
                    if len(samples) < 8:
                        samples.append(
                            {
                                "x": rx0 + i // 3,
                                "y": y,
                                "actual": [s_row[i], s_row[i + 1], s_row[i + 2]],
                                "ref": [r_row[i], r_row[i + 1], r_row[i + 2]],
                                "diff": d,
                            }
                        )

    return {
        "checked_pixels": checked,
        "mismatched_pixels": mismatched,
        "max_channel_diff": max_diff,
        "uncovered_rects": [list(r) for r in strips],
        "samples": samples,
    }


def _parse_single_scenario_perf(log_text: str, scenario_name: str) -> Dict[str, Any]:
    """Parse ``NEON-CA perf`` samples for an arbitrary named scenario."""
    samples: List[Dict[str, Any]] = []
    baseline: Optional[Dict[str, Any]] = None
    explicit_reset = False
    active: Optional[str] = None
    last_perf: Optional[Dict[str, Any]] = None

    for line in log_text.splitlines():
        m_reset = SCENARIO_RESET_RE.search(line)
        if m_reset:
            name = m_reset.group("name")
            active = name
            if name == scenario_name:
                explicit_reset = True
                baseline = None
                samples = []
            continue
        m_begin = SCENARIO_BEGIN_RE.search(line)
        if m_begin:
            name = m_begin.group("name")
            active = name
            if name == scenario_name and not explicit_reset:
                baseline = last_perf
            continue
        m_end = SCENARIO_END_RE.search(line)
        if m_end:
            if active == m_end.group("name"):
                active = None
            continue
        perf = parse_perf_line(line)
        if perf is not None:
            tagged = perf.get("scenario")
            target = tagged if isinstance(tagged, str) else active
            if target == scenario_name:
                if baseline is None and not explicit_reset:
                    baseline = last_perf
                if perf.get("reset"):
                    explicit_reset = True
                samples.append(perf)
            last_perf = perf

    return _compute_scenario_metrics(samples, baseline, explicit_reset)


def _inject_stale_pixels_into_rgb(
    rgb: bytes,
    width: int,
    height: int,
    old_rect: Sequence[int],
    new_rect: Sequence[int],
    menubar_h: int = 0,
    dock_top: Optional[int] = None,
) -> bytes:
    """Stamp a visible stale-window patch into the first uncovered strip."""
    y_min = max(0, int(menubar_h))
    y_max = height if dock_top is None else min(height, int(dock_top))
    old_c = _clamp_rect(old_rect, 0, y_min, width, y_max)
    new_c = _clamp_rect(new_rect, 0, y_min, width, y_max)
    if old_c is None:
        return rgb
    strips = rect_subtract(old_c, new_c)
    if not strips:
        return rgb
    sx0, sy0, sx1, sy1 = strips[0]
    pw = min(16, sx1 - sx0)
    ph = min(16, sy1 - sy0)
    buf = bytearray(rgb)
    row_stride = width * 3
    for y in range(sy0, sy0 + ph):
        base = y * row_stride
        for x in range(sx0, sx0 + pw):
            off = base + x * 3
            buf[off] = 255 - buf[off]
            buf[off + 1] = 255 - buf[off + 1]
            buf[off + 2] = 255 - buf[off + 2]
    return bytes(buf)


def evaluate_drag_damage(
    manifest: Dict[str, Any],
    *,
    smp: int = DEFAULT_SMP,
    avg_budget_ms: float = AVG_BUDGET_MS,
    p99_budget_ms: float = P99_BUDGET_MS,
    inject_stale_pixel: Optional[bool] = None,
    inject_frame_fault: Optional[bool] = None,
    load1_override: Optional[float] = None,
    cpu_count_override: Optional[int] = None,
    simulate_busy_override: Optional[bool] = None,
    max_load_override: Optional[float] = None,
) -> Dict[str, Any]:
    """Evaluate a multi-step ``drag_damage`` capture manifest."""
    host = check_host_load(
        smp=smp,
        load1_override=load1_override,
        cpu_count_override=cpu_count_override,
        simulate_busy_override=simulate_busy_override,
        max_load_override=max_load_override,
    )
    stale_fault = (
        is_drag_damage_broken() if inject_stale_pixel is None else bool(inject_stale_pixel)
    )
    frame_fault = (
        is_frame_budget_broken() if inject_frame_fault is None else bool(inject_frame_fault)
    )

    ref_path = Path(manifest["reference_ppm"])
    ref_w, ref_h, ref_rgb = read_ppm_rgb(ref_path)
    menubar_h = int(manifest.get("menubar_h", 0))
    dock_top = manifest.get("dock_top", None)
    aa_tol = int(manifest.get("aa_tolerance", DRAG_DAMAGE_AA_TOLERANCE))
    min_steps = int(manifest.get("min_steps", DRAG_DAMAGE_MIN_STEPS))
    raw_steps = list(manifest.get("steps", []))

    step_reports: List[Dict[str, Any]] = []
    failing_steps: List[int] = []
    total_mismatched = 0
    total_checked = 0
    max_diff_all = 0

    for idx, st in enumerate(raw_steps):
        step_num = int(st.get("step", idx + 1))
        sw, sh, step_rgb = read_ppm_rgb(Path(st["ppm"]))
        if sw != ref_w or sh != ref_h:
            raise ValueError(
                f"Step {step_num} PPM dimensions {sw}x{sh} != reference {ref_w}x{ref_h}"
            )
        old_rect = st["old_rect"]
        new_rect = st["new_rect"]
        cursor_rect = st.get("cursor_rect")
        if stale_fault and idx == min(2, len(raw_steps) - 1):
            step_rgb = _inject_stale_pixels_into_rgb(
                step_rgb, sw, sh, old_rect, new_rect, menubar_h=menubar_h, dock_top=dock_top
            )
        cmp = compare_uncovered_region(
            step_rgb,
            ref_rgb,
            sw,
            sh,
            old_rect,
            new_rect,
            menubar_h=menubar_h,
            dock_top=dock_top,
            cursor_rect=cursor_rect,
            aa_tolerance=aa_tol,
        )
        step_ms = st.get("step_frame_ms")
        step_ok = cmp["checked_pixels"] > 0 and cmp["mismatched_pixels"] == 0
        if not step_ok:
            failing_steps.append(step_num)
        total_checked += cmp["checked_pixels"]
        total_mismatched += cmp["mismatched_pixels"]
        if cmp["max_channel_diff"] > max_diff_all:
            max_diff_all = cmp["max_channel_diff"]
        step_reports.append(
            {
                "step": step_num,
                "old_rect": list(old_rect),
                "new_rect": list(new_rect),
                "checked_pixels": cmp["checked_pixels"],
                "mismatched_pixels": cmp["mismatched_pixels"],
                "max_channel_diff": cmp["max_channel_diff"],
                "step_frame_ms": step_ms,
                "samples": cmp["samples"],
                "pass": step_ok,
            }
        )

    serial_log_path = manifest.get("serial_log")
    if serial_log_path:
        log_text = Path(serial_log_path).read_text(encoding="utf-8", errors="replace")
        perf = _parse_single_scenario_perf(log_text, DRAG_DAMAGE_SCENARIO)
    elif "perf_override" in manifest:
        perf = dict(manifest["perf_override"])
    else:
        perf = {
            "frames": 0,
            "avg_ms": 0.0,
            "p99_ms": 0.0,
            "max_ms": 0.0,
            "rects": 0,
            "backend": "unknown",
            "mode": "missing",
        }

    if frame_fault:
        perf = dict(perf)
        perf["frames"] = max(int(perf.get("frames", 0)), 30)
        perf["avg_ms"] = max(float(perf.get("avg_ms", 0.0)), 12.5)
        perf["p99_ms"] = max(float(perf.get("p99_ms", 0.0)), 24.4)
        perf["max_ms"] = max(float(perf.get("max_ms", 0.0)), 31.0)
        perf["mode"] = "fault_injected"

    steps_ok = len(step_reports) >= min_steps and len(failing_steps) == 0
    perf_ok = (
        int(perf.get("frames", 0)) > 0
        and float(perf.get("avg_ms", 0.0)) <= avg_budget_ms
        and float(perf.get("p99_ms", 0.0)) <= p99_budget_ms
    )

    fails = len(failing_steps)
    if len(step_reports) < min_steps:
        fails += 1
    if not perf_ok:
        fails += 1

    if host["busy"]:
        verdict = "NOT MEASURED"
        exit_code = EXIT_NOT_MEASURED
    elif stale_fault or frame_fault or not steps_ok or not perf_ok:
        verdict = "FAIL"
        exit_code = EXIT_FAIL
    else:
        verdict = "PASS"
        exit_code = EXIT_PASS

    return {
        "scenario": DRAG_DAMAGE_SCENARIO,
        "verdict": verdict,
        "exit_code": exit_code,
        "fails": fails,
        "min_steps": min_steps,
        "steps_count": len(step_reports),
        "failing_steps": failing_steps,
        "total_checked_pixels": total_checked,
        "total_mismatched_pixels": total_mismatched,
        "max_channel_diff": max_diff_all,
        "aa_tolerance": aa_tol,
        "stale_fault_injected": stale_fault,
        "frame_fault_injected": frame_fault,
        "budgets": {
            "avg_ms": avg_budget_ms,
            "p99_ms": p99_budget_ms,
        },
        "perf": perf,
        "perf_pass": perf_ok,
        "host": host,
        "steps": step_reports,
    }


def format_drag_damage_lines(report: Dict[str, Any], prefix: str = "drag-damage") -> List[str]:
    """Render machine-parseable CHECK lines and FAILS summary for ``drag_damage``."""
    lines: List[str] = []
    host = report["host"]
    host_status = "NOT MEASURED" if host["busy"] else "PASS"
    lines.append(
        f"CHECK {prefix}-host-load: {host_status} "
        f"load1={host['load1']:.3f} limit={host['load_limit']:.3f} "
        f"cpus={host['cpu_count']} smp={host['smp']}"
    )
    for st in report["steps"]:
        status = "PASS" if st["pass"] else "FAIL"
        ms_str = f"{st['step_frame_ms']:.3f}" if st["step_frame_ms"] is not None else "n/a"
        sample_str = ""
        if st["samples"]:
            s0 = st["samples"][0]
            sample_str = (
                f" first_mismatch=({s0['x']},{s0['y']})"
                f" actual={s0['actual']} ref={s0['ref']} diff={s0['diff']}"
            )
        lines.append(
            f"CHECK {prefix}-step-{st['step']:02d}: {status} "
            f"mismatched={st['mismatched_pixels']} checked={st['checked_pixels']} "
            f"max_diff={st['max_channel_diff']} tol={report['aa_tolerance']} "
            f"step_ms={ms_str}{sample_str}"
        )

    perf = report["perf"]
    budgets = report["budgets"]
    perf_st = "NOT MEASURED" if host["busy"] else ("PASS" if report["perf_pass"] else "FAIL")
    lines.append(
        f"CHECK {prefix}-frame-budget: {perf_st} "
        f"avg_ms={perf['avg_ms']:.3f} (budget<={budgets['avg_ms']:.1f}) "
        f"p99_ms={perf['p99_ms']:.3f} (budget<={budgets['p99_ms']:.1f}) "
        f"max_ms={perf['max_ms']:.3f} frames={perf['frames']} "
        f"backend={perf.get('backend', 'unknown')} mode={perf.get('mode', 'missing')}"
    )
    lines.append(
        f"CHECK {prefix}-verdict: {report['verdict']} "
        f"FAILS={report['fails']} steps={report['steps_count']} "
        f"total_mismatched={report['total_mismatched_pixels']} "
        f"max_diff={report['max_channel_diff']} "
        f"stale_fault={int(report['stale_fault_injected'])} "
        f"frame_fault={int(report['frame_fault_injected'])}"
    )
    return lines


def _render_synthetic_frame(
    bg: bytes, width: int, height: int, win_rect: Tuple[int, int, int, int]
) -> bytes:
    """Render a synthetic window onto a copy of ``bg`` for host self-testing."""
    buf = bytearray(bg)
    x0, y0, x1, y1 = win_rect
    row_stride = width * 3
    for y in range(max(0, y0), min(height, y1)):
        base = y * row_stride
        is_tb = (y - y0) < 12
        for x in range(max(0, x0), min(width, x1)):
            off = base + x * 3
            if is_tb:
                buf[off] = 235
                buf[off + 1] = 232
                buf[off + 2] = 226
            else:
                buf[off] = 248
                buf[off + 1] = 247
                buf[off + 2] = 244
    return bytes(buf)


def run_drag_damage_self_test(json_out: Optional[Path] = None, smp: int = DEFAULT_SMP) -> int:
    """Deterministic host-only baseline for ``drag_damage`` (clean PASS + fault FAIL)."""
    import tempfile

    w, h = 256, 192
    bg = bytearray(w * h * 3)
    for y in range(h):
        for x in range(w):
            off = (y * w + x) * 3
            bg[off] = (30 + (x * 120) // w) & 0xFF
            bg[off + 1] = (48 + (y * 110) // h) & 0xFF
            bg[off + 2] = (96 + ((x + y) * 60) // (w + h)) & 0xFF
    bg_bytes = bytes(bg)

    positions = [(20 + i * 16, 28 + (i % 3) * 10) for i in range(9)]
    win_w, win_h = 84, 56
    perf_log = (
        "NEON-CA perf-reset scenario=drag_damage\n"
        "NEON-CA perf frames=48 avg_us=4100 p99_us=9200 max_us=11800 rects=2 "
        "max_rects=3 full=0 backend=cpu scenario=drag_damage\n"
        "NEON-CA perf-reset scenario=end\n"
    )

    with tempfile.TemporaryDirectory(prefix="eden-drag-dmg-selftest-") as td:
        tdir = Path(td)
        ref_ppm = tdir / "ref_bg.ppm"
        write_ppm_rgb(ref_ppm, w, h, bg_bytes)
        ser_log = tdir / "serial.log"
        ser_log.write_text(perf_log, encoding="utf-8")

        steps = []
        for idx in range(1, len(positions)):
            ox, oy = positions[idx - 1]
            nx, ny = positions[idx]
            old_r = [ox, oy, ox + win_w, oy + win_h]
            new_r = [nx, ny, nx + win_w, ny + win_h]
            ppm = tdir / f"step_{idx:02d}.ppm"
            write_ppm_rgb(ppm, w, h, _render_synthetic_frame(bg_bytes, w, h, tuple(new_r)))
            steps.append(
                {
                    "step": idx,
                    "old_rect": old_r,
                    "new_rect": new_r,
                    "ppm": str(ppm),
                    "step_frame_ms": 4.1 + (idx % 3) * 0.4,
                }
            )

        manifest = {
            "width": w,
            "height": h,
            "scale": 1,
            "reference_ppm": str(ref_ppm),
            "serial_log": str(ser_log),
            "menubar_h": 12,
            "dock_top": 180,
            "aa_tolerance": DRAG_DAMAGE_AA_TOLERANCE,
            "min_steps": DRAG_DAMAGE_MIN_STEPS,
            "steps": steps,
        }

        clean = evaluate_drag_damage(
            manifest,
            smp=smp,
            inject_stale_pixel=False,
            inject_frame_fault=False,
            load1_override=0.5,
            cpu_count_override=8,
            simulate_busy_override=False,
        )
        for line in format_drag_damage_lines(clean, prefix="selftest-drag-clean"):
            print(line)
        clean_ok = (
            clean["verdict"] == "PASS"
            and clean["exit_code"] == EXIT_PASS
            and clean["fails"] == 0
            and clean["steps_count"] >= DRAG_DAMAGE_MIN_STEPS
            and clean["total_mismatched_pixels"] == 0
            and clean["perf_pass"] is True
        )

        # Fault-injection 1: stale-pixel mismatch via EDEN_GUI_BREAK=drag_damage
        prev_break = os.environ.get("EDEN_GUI_BREAK")
        try:
            os.environ["EDEN_GUI_BREAK"] = "drag_damage"
            stale = evaluate_drag_damage(
                manifest,
                smp=smp,
                inject_stale_pixel=None,
                inject_frame_fault=False,
                load1_override=0.5,
                cpu_count_override=8,
                simulate_busy_override=False,
            )
        finally:
            if prev_break is None:
                os.environ.pop("EDEN_GUI_BREAK", None)
            else:
                os.environ["EDEN_GUI_BREAK"] = prev_break

        for line in format_drag_damage_lines(stale, prefix="selftest-drag-stale-fault"):
            print(line)
        stale_ok = (
            stale["verdict"] == "FAIL"
            and stale["exit_code"] == EXIT_FAIL
            and stale["stale_fault_injected"] is True
            and stale["total_mismatched_pixels"] > 0
            and stale["fails"] > 0
        )

        # Fault-injection 2: slow frame budget via EDEN_GUI_BREAK=frame_budget
        slow = evaluate_drag_damage(
            manifest,
            smp=smp,
            inject_stale_pixel=False,
            inject_frame_fault=True,
            load1_override=0.5,
            cpu_count_override=8,
            simulate_busy_override=False,
        )
        slow_ok = (
            slow["verdict"] == "FAIL"
            and slow["exit_code"] == EXIT_FAIL
            and slow["perf_pass"] is False
        )
        print(
            f"CHECK selftest-drag-frame-fault: {'PASS' if slow_ok else 'FAIL'} "
            f"verdict={slow['verdict']} avg_ms={slow['perf']['avg_ms']:.3f} "
            f"p99_ms={slow['perf']['p99_ms']:.3f}"
        )

    all_ok = clean_ok and stale_ok and slow_ok
    summary = {
        "scenario": DRAG_DAMAGE_SCENARIO,
        "mode": "self-test",
        "verdict": "PASS" if all_ok else "FAIL",
        "clean_pass": clean_ok,
        "stale_fault_detected": stale_ok,
        "frame_fault_detected": slow_ok,
        "clean_report": clean,
        "stale_fault_report": stale,
        "frame_fault_report": slow,
    }
    if json_out is not None:
        json_out.parent.mkdir(parents=True, exist_ok=True)
        json_out.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(f"CHECK drag-damage-self-test: {'PASS' if all_ok else 'FAIL'} FAILS={0 if all_ok else 1}")
    return EXIT_PASS if all_ok else EXIT_FAIL


def run_desktop_self_test(
    json_out: Optional[Path] = None, smp: int = DEFAULT_SMP
) -> int:
    """Host-only self-test for GitHub #149 desktop scenarios + fault injection."""
    ok_all = True
    summary: Dict[str, Any] = {"ticket": "P1-LIVE-149", "mode": "self-test", "cases": {}}
    lines: List[str] = []
    for idx, name in enumerate(DESKTOP_PERF_SCENARIOS):
        avg_u = 3200 + idx * 250
        p99_u = 7200 + idx * 400
        max_u = p99_u + 1500
        lines += [
            f"NEON-CA perf-reset scenario={name}",
            f"NEON-CA perf frames=45 avg_us={avg_u} p99_us={p99_u} max_us={max_u} "
            "rects=1 max_rects=2 full=1 cursor_avg_us=500 last_dirty=960x640 "
            "backend=cpu blur_buf_bytes=0",
        ]
    lines.append("NEON-CA perf-reset scenario=end")
    log = "\n".join(lines) + "\n"
    clean = evaluate_desktop_runs(
        [log],
        smp=smp,
        inject_fault=False,
        load1_override=0.5,
        cpu_count_override=8,
        simulate_busy_override=False,
    )
    for line in format_desktop_check_lines(clean):
        print(line)
    clean_ok = (
        clean["verdict"] == "PASS"
        and all(clean["scenarios"][n]["pass"] for n in DESKTOP_PERF_SCENARIOS)
        and all(clean["scenarios"][n]["median_frames"] == 45 for n in DESKTOP_PERF_SCENARIOS)
    )
    broken = evaluate_desktop_runs(
        [log],
        smp=smp,
        inject_fault=True,
        load1_override=0.5,
        cpu_count_override=8,
        simulate_busy_override=False,
    )
    broken_ok = (
        broken["verdict"] == "FAIL"
        and broken["ticket"] == "P1-LIVE-149"
        and "theme_switch" in broken["failing_scenarios"]
    )
    print(
        f"CHECK desktop-perf-self-test: {'PASS' if clean_ok and broken_ok else 'FAIL'} "
        f"clean={clean['verdict']} fault={broken['verdict']}"
    )
    summary["cases"]["desktop_clean_pass"] = {"pass": clean_ok, "report": clean}
    summary["cases"]["desktop_fault_detect"] = {"pass": broken_ok, "report": broken}
    ok_all = clean_ok and broken_ok
    summary["verdict"] = "PASS" if ok_all else "FAIL"
    if json_out is not None:
        json_out.parent.mkdir(parents=True, exist_ok=True)
        json_out.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    return EXIT_PASS if ok_all else EXIT_FAIL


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
        "--desktop-self-test",
        action="store_true",
        help="Run host-only self-test for GitHub #149 desktop scenarios.",
    )
    parser.add_argument(
        "--desktop-scenarios",
        action="store_true",
        help="Evaluate GitHub #149 desktop scenario set from --run-log files.",
    )
    parser.add_argument(
        "--drag-damage-self-test",
        action="store_true",
        help="Run deterministic host-only drag_damage baseline + stale-pixel fault injection.",
    )
    parser.add_argument(
        "--drag-damage-eval",
        type=Path,
        default=None,
        help="Evaluate a captured drag_damage manifest JSON (pixel diffs + frame budgets).",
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

    if args.desktop_self_test:
        return run_desktop_self_test(json_out=args.json_out, smp=args.smp)

    if args.drag_damage_self_test:
        return run_drag_damage_self_test(json_out=args.json_out, smp=args.smp)

    if args.drag_damage_eval is not None:
        manifest = json.loads(args.drag_damage_eval.read_text(encoding="utf-8"))
        report = evaluate_drag_damage(
            manifest,
            smp=args.smp,
            avg_budget_ms=args.avg_budget_ms,
            p99_budget_ms=args.p99_budget_ms,
            max_load_override=args.max_load,
        )
        for line in format_drag_damage_lines(report):
            print(line)
        if args.json_out is not None:
            args.json_out.parent.mkdir(parents=True, exist_ok=True)
            args.json_out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        return int(report["exit_code"])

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
        parser.error(
            "Provide --self-test, --drag-damage-self-test, --drag-damage-eval, "
            "--check-host-busy, or at least one --run-log <path>"
        )

    logs = [Path(p).read_text(encoding="utf-8", errors="replace") for p in args.run_log]
    if args.desktop_scenarios:
        report = evaluate_desktop_runs(
            logs,
            smp=args.smp,
            avg_budget_ms=args.avg_budget_ms,
            p99_budget_ms=args.p99_budget_ms,
            max_load_override=args.max_load,
        )
        for line in format_desktop_check_lines(report):
            print(line)
    else:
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
