#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Minimal zero-dependency stdio MCP server exposing EdenOS tools/fleet to
external agentic planners (Raven, Hermes, etc.).

Read tools:
  - fleet_status: running/queued/done lanes, max cap, disk free, clean.log tail
  - fleet_read_state: Docs/fleet/STATE.md, QUESTIONS.md, CANON.md
  - fleet_test_results: tail of test-results/SUMMARY.md or a specific lane's result
  - fleet_lane_progress: tail of progress/<lane>.md or reports/<lane>-report.md

Write tools (safe, non-destructive — never kills running lanes or touches buildlock):
  - fleet_queue_lane: queue a new lane (.txt + .env) using wt.sh + free/specified model pool
  - fleet_set_max: read or update ../fleet/max (bounded 1..20)
"""

import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(os.environ.get("EDEN_REPO", Path(__file__).resolve().parents[2]))
PARENT = REPO.parent
FLEET = Path(os.environ.get("FLEET", PARENT / "fleet"))
WT = PARENT / "wt"

LANE_RE = re.compile(r"^[A-Za-z][A-Za-z0-9._-]{0,23}$")
MODEL_POOLS = {
    "free": "$FLEET/models.txt",
    "coord": "$FLEET/models-coord.txt",
    "pd": "$FLEET/models-pd.txt",
}


def _tail(path: Path, n: int = 40) -> str:
    if not path.is_file():
        return f"(missing: {path})"
    lines = path.read_text(errors="replace").splitlines()
    return "\n".join(lines[-n:])


def _list_basenames(d: Path, suffix: str) -> list[str]:
    if not d.is_dir():
        return []
    return sorted(p.name[: -len(suffix)] for p in d.glob(f"*{suffix}"))


def tool_fleet_status(_args: dict) -> str:
    running = _list_basenames(FLEET / "running", ".pid")
    queued = _list_basenames(FLEET / "queue", ".txt")
    done_cnt = len(list((FLEET / "done").glob("*.txt"))) if (FLEET / "done").is_dir() else 0
    max_cap = (FLEET / "max").read_text().strip() if (FLEET / "max").is_file() else "?"
    stop_exists = (FLEET / "stop").exists()
    usage = shutil.disk_usage(PARENT)
    free_gb = round(usage.free / (1024**3), 1)
    total_gb = round(usage.total / (1024**3), 1)
    head = subprocess.run(
        ["git", "-C", str(REPO), "log", "-n", "5", "--oneline"],
        capture_output=True, text=True, timeout=10,
    ).stdout.strip()
    return json.dumps({
        "max": max_cap,
        "stop_file": stop_exists,
        "running_count": len(running),
        "running": running,
        "queued_count": len(queued),
        "queued": queued,
        "done_count": done_cnt,
        "disk_free_gb": free_gb,
        "disk_total_gb": total_gb,
        "recent_commits": head.splitlines(),
        "fleet_log_tail": _tail(FLEET / "fleet.log", 12).splitlines(),
    }, indent=2)


def tool_fleet_read_state(args: dict) -> str:
    which = args.get("doc", "state")
    mapping = {
        "state": REPO / "Docs/fleet/STATE.md",
        "questions": REPO / "Docs/fleet/QUESTIONS.md",
        "canon": REPO / "Docs/CANON.md",
        "operations": REPO / "Docs/fleet/notes/fleet-operations.md",
    }
    p = mapping.get(which)
    if not p:
        return f"error: unknown doc '{which}' (choose from: {', '.join(mapping)})"
    if not p.is_file():
        return f"(missing: {p})"
    return p.read_text(errors="replace")


def tool_fleet_test_results(args: dict) -> str:
    lane = args.get("lane", "").strip()
    lines = int(args.get("lines", 25))
    if not lane:
        return _tail(FLEET / "test-results/SUMMARY.md", lines)
    if not LANE_RE.match(lane):
        return f"error: invalid lane name '{lane}'"
    return _tail(FLEET / f"test-results/{lane}.md", lines)


def tool_fleet_lane_progress(args: dict) -> str:
    lane = args.get("lane", "").strip()
    kind = args.get("kind", "progress")
    lines = int(args.get("lines", 35))
    if not LANE_RE.match(lane):
        return f"error: invalid lane name '{lane}'"
    if kind == "report":
        return _tail(FLEET / f"reports/{lane}-report.md", lines)
    return _tail(FLEET / f"progress/{lane}.md", lines)


def tool_fleet_queue_lane(args: dict) -> str:
    lane = args.get("lane", "").strip()
    prompt = args.get("prompt", "").strip()
    pool = args.get("model_pool", "free")
    create_wt = bool(args.get("worktree", True))
    if not LANE_RE.match(lane):
        return f"error: invalid lane name '{lane}'"
    if lane in ("COORD", "BULKTEST", "BULKTEST2", "BULKTEST3"):
        return f"error: reserved lane '{lane}'"
    if not prompt:
        return "error: prompt is required"
    if pool not in MODEL_POOLS:
        return f"error: unknown model_pool '{pool}' (use: {', '.join(MODEL_POOLS)})"
    if (FLEET / f"running/{lane}.pid").exists() or (FLEET / f"queue/{lane}.txt").exists():
        return f"error: lane '{lane}' is already running or queued"

    wt_out = ""
    if create_wt and not (WT / lane).is_dir():
        r = subprocess.run(
            ["sh", str(REPO / "tools/fleet/wt.sh"), "create", lane, "--from", "HEAD", "--sparse", "auto"],
            cwd=str(REPO), capture_output=True, text=True, timeout=300,
        )
        if r.returncode != 0:
            return f"error: wt.sh create {lane} failed (rc={r.returncode}): {r.stderr[-400:]}"
        wt_out = f"created worktree {WT / lane}; "

    env_path = FLEET / f"queue/{lane}.env"
    txt_path = FLEET / f"queue/{lane}.txt"
    env_path.write_text(
        f"LANE_TOOL_STALL_S=7200\n"
        f"LANE_MIN_S=10800\n"
        f"LANE_MODELS_FILE={MODEL_POOLS[pool]}\n"
        f"LANE_CTX_MAX=300000\n"
        f"LANE_WORKTREE={'1' if create_wt else '0'}\n"
    )
    txt_path.write_text(prompt + "\n")
    return f"OK: {wt_out}queued {lane} (pool={pool}) at {txt_path}"


def tool_fleet_set_max(args: dict) -> str:
    val = args.get("max")
    if val is None:
        return (FLEET / "max").read_text().strip() if (FLEET / "max").is_file() else "?"
    n = int(val)
    if not (1 <= n <= 20):
        return "error: max must be between 1 and 20"
    (FLEET / "max").write_text(f"{n}\n")
    return f"OK: ../fleet/max set to {n}"


TOOLS = [
    {
        "name": "fleet_status",
        "description": "Get live EdenOS fleet status: running/queued/done lanes, max cap, disk free, recent commits, and fleet.log tail.",
        "inputSchema": {"type": "object", "properties": {}},
    },
    {
        "name": "fleet_read_state",
        "description": "Read EdenOS fleet coordination docs: 'state' (STATE.md), 'questions' (QUESTIONS.md), 'canon' (CANON.md), or 'operations' (fleet-operations.md).",
        "inputSchema": {
            "type": "object",
            "properties": {
                "doc": {"type": "string", "enum": ["state", "questions", "canon", "operations"], "default": "state"},
            },
        },
    },
    {
        "name": "fleet_test_results",
        "description": "Read tail of BULKTEST test-results/SUMMARY.md (when lane omitted) or a specific lane's test-results/<lane>.md.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "lane": {"type": "string", "description": "Optional lane name (e.g. B34, PD1). Omit for SUMMARY.md."},
                "lines": {"type": "integer", "default": 25},
            },
        },
    },
    {
        "name": "fleet_lane_progress",
        "description": "Read tail of a lane's progress file (progress/<lane>.md) or final report (reports/<lane>-report.md).",
        "inputSchema": {
            "type": "object",
            "properties": {
                "lane": {"type": "string"},
                "kind": {"type": "string", "enum": ["progress", "report"], "default": "progress"},
                "lines": {"type": "integer", "default": 35},
            },
            "required": ["lane"],
        },
    },
    {
        "name": "fleet_queue_lane",
        "description": "Create an isolated worktree (wt.sh) and queue a new EdenOS worker lane into ../fleet/queue/. Uses free model pool by default.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "lane": {"type": "string", "description": "Unique lane ID (e.g. PD4, W9, F47, X9)."},
                "prompt": {"type": "string", "description": "Full lane prompt (GOAL, READ, OWNERSHIP, TASKS, MUST NOT end, RULES, REPORT)."},
                "model_pool": {"type": "string", "enum": ["free", "coord", "pd"], "default": "free"},
                "worktree": {"type": "boolean", "default": True},
            },
            "required": ["lane", "prompt"],
        },
    },
    {
        "name": "fleet_set_max",
        "description": "Read or update ../fleet/max lane cap (1..20).",
        "inputSchema": {
            "type": "object",
            "properties": {"max": {"type": "integer", "minimum": 1, "maximum": 20}},
        },
    },
]

DISPATCH = {
    "fleet_status": tool_fleet_status,
    "fleet_read_state": tool_fleet_read_state,
    "fleet_test_results": tool_fleet_test_results,
    "fleet_lane_progress": tool_fleet_lane_progress,
    "fleet_queue_lane": tool_fleet_queue_lane,
    "fleet_set_max": tool_fleet_set_max,
}


def _send(obj: dict) -> None:
    sys.stdout.write(json.dumps(obj) + "\n")
    sys.stdout.flush()


def main() -> None:
    if len(sys.argv) > 1 and sys.argv[1] == "--self-test":
        print(tool_fleet_status({}))
        return
    for raw in sys.stdin:
        raw = raw.strip()
        if not raw:
            continue
        try:
            msg = json.loads(raw)
        except json.JSONDecodeError:
            continue
        mid = msg.get("id")
        method = msg.get("method", "")
        params = msg.get("params") or {}
        if method == "initialize":
            _send({
                "jsonrpc": "2.0",
                "id": mid,
                "result": {
                    "protocolVersion": "2024-11-05",
                    "capabilities": {"tools": {}},
                    "serverInfo": {"name": "eden-fleet-mcp", "version": "1.0.0"},
                },
            })
        elif method == "notifications/initialized":
            continue
        elif method == "tools/list":
            _send({"jsonrpc": "2.0", "id": mid, "result": {"tools": TOOLS}})
        elif method == "tools/call":
            name = params.get("name", "")
            fn = DISPATCH.get(name)
            if not fn:
                _send({"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": f"unknown tool: {name}"}})
                continue
            try:
                text = fn(params.get("arguments") or {})
                _send({"jsonrpc": "2.0", "id": mid, "result": {"content": [{"type": "text", "text": text}]}})
            except Exception as e:
                _send({"jsonrpc": "2.0", "id": mid, "result": {"isError": True, "content": [{"type": "text", "text": f"error: {e}"}]}})
        elif mid is not None:
            _send({"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": f"unknown method: {method}"}})


if __name__ == "__main__":
    main()
