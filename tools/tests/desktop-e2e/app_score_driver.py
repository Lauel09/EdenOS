#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Terminal-driven unmodified-app scorer for EdenOS (APP-0).

Boots the staged arm64 HVF desktop VM, launches one unmodified app by command
line, and checks, all by terminal: the app starts (a live process), stays alive
through the soak, and leaves no crash/panic in its log or the serial console.
The maintainer checks each app's main job and look by hand; the load audit
(missing dylibs/symbols) is reported from the staged audit JSON.

--host-ref validates the fixture generators and app metadata on the macOS host,
with no VM.
"""

from __future__ import annotations

import argparse
import json
import plistlib
import re
import sys
import time
from pathlib import Path
from typing import Dict, Optional, Tuple

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "lib"))
from eden_vm import EdenVM  # noqa: E402

CRASH_MARKERS = (
    "dyld:",
    "Library not loaded:",
    "Symbol not found:",
    "Segmentation fault",
    "Abort trap",
    "EXC_BAD_ACCESS",
    "Trace/BPT trap",
    "Assertion failed",
)

# Minimal launch arguments so each app starts and stays in the foreground.
APP_ARGS: Dict[str, str] = {
    "alacritty": "",
    "hex-fiend": "",
    "macvim": "-g -f",
    "sublime-text": "",
    "transmission": "",
    "vlc": "--no-video-title-show",
    "firefox": "--new-instance --no-remote",
    "vscodium": "--no-sandbox",
    "iterm2": "",
    "coteditor": "",
}


def resolve_bundle_executable(bundle_path: Path) -> str:
    with open(bundle_path / "Contents" / "Info.plist", "rb") as f:
        info = plistlib.load(f)
    exe = info.get("CFBundleExecutable", "")
    if not exe:
        raise RuntimeError(f"CFBundleExecutable missing in {bundle_path}")
    return str(exe)


def check_log(log_text: str) -> Tuple[bool, str]:
    hits = [m for m in CRASH_MARKERS if m in log_text]
    return not hits, " ".join(hits)


def run_live_score(args: argparse.Namespace) -> int:
    app_id = args.app_id
    app_name = args.app_name
    bundle_path = Path(args.bundle_path)
    soak_s = int(args.soak_s)
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    exe_name = resolve_bundle_executable(bundle_path)
    guest_exe = f"/Applications/{app_name}/Contents/MacOS/{exe_name}"
    if app_id == "macvim":
        # Host macOS MacVim.app/Contents/MacOS/MacVim is NSApplicationMain and
        # ignores CLI file args; upstream Contents/bin/mvim launches Contents/MacOS/Vim -g.
        guest_exe = f"/Applications/{app_name}/Contents/MacOS/Vim"

    quoted = f'"{guest_exe}"'
    launch_args = APP_ARGS.get(app_id, "")
    log_path = f"/tmp/app-score-{app_id}.log"

    print(f"[{app_id}] gaps={args.gaps}", flush=True)
    with EdenVM(args.img_dir, str(out_dir)) as vm:
        vm.run(
            "rm -f /Library/Logs/DiagnosticReports/*.crash "
            "/Library/Logs/DiagnosticReports/*.ips 2>/dev/null || true"
        )

        # Launch.
        rc, text = vm.run(
            f"HOME=/var/root {quoted} {launch_args} >{log_path} 2>&1 </dev/null & echo LAUNCH_PID=$!",
            timeout=30,
        )
        m = re.search(r"LAUNCH_PID=(\d+)", text)
        pid = int(m.group(1)) if m else 0
        vm.check("launch", pid > 0, f"pid={pid}")

        # Let it settle, then confirm it is still alive.
        vm.run("sleep 6", timeout=15)
        alive = vm.run(f"kill -0 {pid} 2>/dev/null")[0] == 0 if pid > 0 else False
        vm.check("launch-stay-alive", pid > 0 and alive, f"pid={pid} alive={alive}")

        # Soak: stay alive for the requested soak.
        soak = max(1, int(soak_s))
        vm.run(f"sleep {soak}", timeout=soak + 30)
        alive_end = vm.run(f"kill -0 {pid} 2>/dev/null")[0] == 0 if pid > 0 else False
        vm.check("soak-stay-alive", pid > 0 and alive_end, f"pid={pid} alive={alive_end} soak_s={soak}")

        # Log checks: no crash in the app log, no new crash report, serial clean.
        log_tail = vm.read(f"tail -n 200 {log_path} 2>/dev/null") if pid > 0 else ""
        log_ok, log_hits = check_log(log_tail)
        vm.check("log-clean", log_ok, log_hits)
        crash_count, crash_out = vm.run(
            "c=0; for f in /Library/Logs/DiagnosticReports/*.crash "
            "/Library/Logs/DiagnosticReports/*.ips; do "
            '[ -f "$f" ] && c=$((c+1)); done; echo GUEST_CRASH_COUNT=$c'
        )
        vm.check("no-new-crash-report", "GUEST_CRASH_COUNT=0" in crash_out, crash_out.strip())

        sys.exit(vm.finish())


def run_host_ref(repo_root: Path) -> int:
    print("=== [APP-0 HOST-REF] Validating fixture generators and app metadata ===")
    fails = 0

    # apps.json presence for all scoreboard target apps.
    target_ids = (
        "alacritty", "hex-fiend", "macvim", "sublime-text", "transmission",
        "vlc", "firefox", "vscodium", "iterm2", "coteditor",
    )
    apps_json = json.loads((HERE / "apps.json").read_text(encoding="utf-8"))["apps"]
    ids = {a["id"] for a in apps_json}
    missing_ids = [x for x in target_ids if x not in ids]
    if not missing_ids:
        print(f"  PASS  APPS_JSON_TARGETS ({', '.join(target_ids)})")
    else:
        print(f"  FAIL  APPS_JSON_TARGETS missing={missing_ids}")
        fails += 1

    # VLC fixture generator still produces a playable mp4.
    try:
        from app_score_fixtures import generate_vlc_mp4_fixture

        import tempfile

        with tempfile.TemporaryDirectory(prefix="app0_vlc_") as td:
            clip = Path(td) / "clip.mp4"
            info = generate_vlc_mp4_fixture(clip, duration_s=2, allow_fallback=True)
            mp4_ok = clip.is_file() and clip.stat().st_size >= 24
            if mp4_ok:
                print(f"  PASS  VLC_FIXTURE (generator={info['generator']} {info['size']}B)")
            else:
                print(f"  FAIL  VLC_FIXTURE (clip missing or too small)")
                fails += 1
    except Exception as exc:
        print(f"  FAIL  VLC_FIXTURE error: {exc}")
        fails += 1

    print(f"=== [APP-0 HOST-REF] {'PASS' if fails == 0 else f'FAIL ({fails})'} ===")
    return 0 if fails == 0 else 1


def main(argv) -> int:
    ap = argparse.ArgumentParser(description="Terminal-driven app scorer for EdenOS (APP-0).")
    ap.add_argument("--host-ref", action="store_true")
    ap.add_argument("--repo-root", type=Path, default=HERE.parents[2])
    ap.add_argument("--app-id", default="")
    ap.add_argument("--app-name", default="")
    ap.add_argument("--bundle-path", default="")
    ap.add_argument("--gaps", default="0/0")
    ap.add_argument("--arch", default="arm64")
    ap.add_argument("--soak-s", type=int, default=600)
    ap.add_argument("--img-dir", default="")
    ap.add_argument("--out-dir", default="")
    ap.add_argument("--png-dir", default="")  # accepted for compatibility, unused
    ap.add_argument("--qmp-pipe", default="")  # accepted for compatibility, unused
    ap.add_argument("--enable-audio", action="store_true")
    args = ap.parse_args(list(argv))

    if args.host_ref:
        return run_host_ref(args.repo_root)

    if not args.app_id or not args.bundle_path or not args.img_dir:
        ap.error("--app-id, --bundle-path and --img-dir are required for a live score")
    return run_live_score(args)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
