#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Live unmodified-app scorer driver for EdenOS (APP-0).

Drives an isolated arm64 HVF desktop VM via eden-desktop.sh + QMP to score
one unmodified upstream macOS app from apps.json across:
  - Launch: visible window (non-blank PNG diff) + responds to click + 0 crashes
  - Job:    real input via QMP + artifact/result verification on disk/screen
  - Soak:   sustained liveness, responsiveness, bounded RSS, 0 panics/crashes

Also provides --host-ref to validate all fixture, job-assertion, PNG-verify,
and HB-P7-real-apps-compat-gate.sh zero-gap detector logic on the macOS host.
"""

from __future__ import annotations

import argparse
import atexit
import json
import os
import plistlib
import re
import shlex
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Dict, List, Optional, Tuple

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from app_score_fixtures import (  # noqa: E402
    FIREFOX_FORM_TOKEN,
    LoopbackBitTorrentSeeder,
    LoopbackWebFixtureServer,
    TRANSMISSION_PAYLOAD_NAME,
    download_from_local_seeder,
    exercise_web_fixture,
    generate_vlc_mp4_fixture,
)
from png_verify import FrameImage, run_self_test as png_self_test, write_checkpoint  # noqa: E402
import render_review  # noqa: E402
from qmp_driver import QMPDriver, QMPError, SerialWatcher, terminate_qemu  # noqa: E402

ALACRITTY_MARKER_PATH = "/tmp/app-score-alacritty-marker.txt"
ALACRITTY_MARKER_TEXT = "EDEN_ALACRITTY_JOB_OK"

HEXFIEND_FIXTURE_PATH = "/tmp/app-score-hexfiend.bin"
HEXFIEND_ORIG_BYTES = b"EDEN_HEX_000000\n"

MACVIM_FIXTURE_PATH = "/tmp/app-score-macvim.txt"
MACVIM_ORIG_TEXT = "EDEN_MACVIM_ORIG\n"
MACVIM_EDIT_TOKEN = "EDEN_MACVIM_EDITED"

SUBLIME_DIR = "/tmp/app-score-sublime"
SUBLIME_FILE = "/tmp/app-score-sublime/hello.txt"
SUBLIME_SIBLING_FILE = "/tmp/app-score-sublime/sibling.txt"
SUBLIME_ORIG_TEXT = "EDEN_SUBLIME_ORIG\n"
SUBLIME_EDIT_TOKEN = "EDEN_SUBLIME_EDITED"

TRANSMISSION_DIR = "/tmp/app-score-transmission"
TRANSMISSION_TORRENT_PATH = "/tmp/app-score-transmission/fixture.torrent"
TRANSMISSION_OUT_DIR = "/tmp/app-score-transmission/out"

VLC_STAGED_CLIP = "/var/tmp/app-score-vlc/clip.mp4"
VLC_DIR = "/tmp/app-score-vlc"
VLC_CLIP_PATH = "/tmp/app-score-vlc/clip.mp4"
VLC_AGENT_LABEL = "com.eden.appscore.vlc"
VLC_AGENT_PLIST = "/tmp/app-score-vlc-agent.plist"

FIREFOX_PROFILE_DIR = "/tmp/app-score-firefox-profile"

VSCODIUM_DIR = "/tmp/app-score-vscodium"
VSCODIUM_FILE = "/tmp/app-score-vscodium/hello.txt"
VSCODIUM_SIBLING_FILE = "/tmp/app-score-vscodium/sibling.txt"
VSCODIUM_USER_DATA_DIR = "/tmp/app-score-vscodium-ud"
VSCODIUM_ORIG_TEXT = "EDEN_VSCODIUM_ORIG\n"
VSCODIUM_EDIT_TOKEN = "EDEN_VSCODIUM_EDITED"
VSCODIUM_TERM_MARKER_PATH = "/tmp/app-score-vscodium-term.txt"
VSCODIUM_TERM_MARKER_TEXT = "EDEN_VSCODIUM_TERM_OK"

ITERM2_TAB1_MARKER_PATH = "/tmp/app-score-iterm2-tab1.txt"
ITERM2_TAB2_MARKER_PATH = "/tmp/app-score-iterm2-tab2.txt"
ITERM2_TOKEN = "EDEN_ITERM2_CLIP_OK"

COTEDITOR_FIXTURE_PATH = "/tmp/app-score-coteditor.c"
COTEDITOR_ORIG_TEXT = "int main(void) { return 0; }\n"
COTEDITOR_EDIT_TOKEN = "/* EDEN_COTEDITOR_EDITED */"


# ---------------------------------------------------------------------------
# Pure job verification helpers (shared between --host-ref and live VM runs)
# ---------------------------------------------------------------------------

def verify_alacritty_job_result(
    marker_content: Optional[str],
    before_scroll: FrameImage,
    after_scroll: FrameImage,
    min_scroll_diff: float = 0.001,
) -> Tuple[bool, str]:
    if marker_content is None:
        return False, f"marker file {ALACRITTY_MARKER_PATH} not created"
    if ALACRITTY_MARKER_TEXT not in marker_content:
        return False, f"marker mismatch: got {marker_content!r}, expected {ALACRITTY_MARKER_TEXT!r}"
    diff = before_scroll.diff_ratio(after_scroll, step=2)["diff_ratio"]
    if diff < min_scroll_diff:
        return False, f"scrolled screen diff too small ({diff:.6f} < {min_scroll_diff})"
    return True, f"marker verified + scroll diff={diff:.4f}"


def verify_hexfiend_job_result(
    orig_bytes: bytes,
    saved_bytes: Optional[bytes],
    reopened_ok: bool,
) -> Tuple[bool, str]:
    if saved_bytes is None:
        return False, f"binary fixture {HEXFIEND_FIXTURE_PATH} missing after save"
    if saved_bytes == orig_bytes:
        return False, "binary fixture bytes unchanged after edit+save"
    if not reopened_ok:
        return False, "reopen after save failed to render visible window"
    return True, f"bytes modified ({len(orig_bytes)}B -> {len(saved_bytes)}B) + reopened"


# Text that must be readable in a job screenshot, for apps that show it when the shot is taken.
RENDER_EXPECT = {
    "macvim": {"04-job-reopen.png": MACVIM_EDIT_TOKEN},
    "sublime-text": {"03-job-saved.png": SUBLIME_EDIT_TOKEN},
}


def resolve_app_reference_dir(
    repo_root: Path,
    app_id: str,
    explicit_dir: Optional[str] = None,
) -> Tuple[Optional[Path], Optional[str]]:
    """Resolve optional macOS reference screenshot dir (explicit or auto-discovered)."""
    if explicit_dir:
        p = Path(explicit_dir)
        if not p.is_dir():
            return None, f"reference directory does not exist: {p}"
        return p.resolve(), None
    auto_dir = repo_root.parent / "build" / "app-corpus" / "macos-ref" / app_id
    if auto_dir.is_dir():
        return auto_dir.resolve(), None
    return None, None


def review_render(
    app_id: str,
    png_dir: Path,
    out_dir: Path,
    started: float,
    repo_root: Optional[Path] = None,
    reference_dir: Optional[str] = None,
) -> str:
    """Have the screenshots of this run judged by eye (render_review.py)."""
    root = repo_root or HERE.parents[2]
    ref_dir, ref_err = resolve_app_reference_dir(root, app_id, reference_dir)
    if ref_err:
        outcome = {
            "render": "ERROR",
            "problems": [ref_err],
            "images": {},
            "controls": {},
            "reference_dir": str(reference_dir),
        }
        (out_dir / "render.json").write_text(json.dumps(outcome, indent=2) + "\n", encoding="utf-8")
        render_review.report(outcome, prefix=f"  [{app_id}] ")
        return outcome["render"]

    shots = [p for p in sorted(png_dir.glob("0[2-5]-*.png")) if p.stat().st_mtime >= started]
    references: Dict[str, Path] = {}
    if ref_dir is not None:
        try:
            references = render_review.resolve_references(shots, reference_dir=ref_dir)
        except render_review.ReviewError as exc:
            outcome = {
                "render": "ERROR",
                "problems": [str(exc)],
                "images": {},
                "controls": {},
                "reference_dir": str(ref_dir),
            }
            (out_dir / "render.json").write_text(json.dumps(outcome, indent=2) + "\n", encoding="utf-8")
            render_review.report(outcome, prefix=f"  [{app_id}] ")
            return outcome["render"]
    ref_note = f" (refs={len(references)} from {ref_dir})" if ref_dir is not None else ""
    print(f"  [{app_id}] RENDER reviewing {len(shots)} screenshots{ref_note}", flush=True)
    outcome = render_review.review(shots, RENDER_EXPECT.get(app_id), references=references)
    if ref_dir is not None:
        outcome["reference_dir"] = str(ref_dir)
    (out_dir / "render.json").write_text(json.dumps(outcome, indent=2) + "\n", encoding="utf-8")
    render_review.report(outcome, prefix=f"  [{app_id}] ")
    return outcome["render"]


def verify_macvim_job_result(
    orig_text: str,
    saved_text: Optional[str],
    reopened_ok: bool,
) -> Tuple[bool, str]:
    if saved_text is None:
        return False, f"text fixture {MACVIM_FIXTURE_PATH} missing after save"
    if MACVIM_EDIT_TOKEN not in saved_text:
        return False, f"edited token {MACVIM_EDIT_TOKEN!r} missing from saved text ({saved_text!r})"
    if saved_text == orig_text:
        return False, "text fixture unchanged after edit+save"
    if not reopened_ok:
        return False, "reopen after save failed to render visible window"
    return True, f"text modified with {MACVIM_EDIT_TOKEN!r} + reopened"


def verify_sublime_job_result(
    orig_text: str,
    saved_text: Optional[str],
    window_visible: bool,
) -> Tuple[bool, str]:
    if not window_visible:
        return False, "Sublime Text window not visible"
    if saved_text is None:
        return False, f"fixture file {SUBLIME_FILE} missing after save"
    if saved_text == orig_text:
        return False, "fixture file unchanged after edit+Cmd+S"
    if SUBLIME_EDIT_TOKEN not in saved_text:
        return False, f"edited token {SUBLIME_EDIT_TOKEN!r} missing from saved file ({saved_text!r})"
    return True, f"folder file edited with {SUBLIME_EDIT_TOKEN!r} and persisted on disk"


_SAFE_PRINTF_BYTES = frozenset(b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz._:/=<>- ")


def encode_posix_printf_bytes(data: bytes) -> str:
    """Encode arbitrary bytes as a POSIX sh printf format string without base64."""
    out: List[str] = []
    for b in data:
        if b in _SAFE_PRINTF_BYTES:
            out.append(chr(b))
        else:
            out.append(f"\\{b:03o}")
    return "".join(out)


def build_guest_write_bytes_cmd(dest_path: str, data: bytes, chunk_size: int = 64) -> str:
    """Build a POSIX sh command that writes arbitrary bytes using only builtin printf."""
    qdest = shlex.quote(dest_path)
    parts = [f": > {qdest}"]
    for off in range(0, len(data), chunk_size):
        fmt = encode_posix_printf_bytes(data[off : off + chunk_size])
        parts.append(f"printf '{fmt}' >> {qdest}")
    return "; ".join(parts)


def verify_transmission_job_result(
    expected_sha256: str,
    actual_sha256: Optional[str],
    expected_size: int,
    actual_size: Optional[int],
    window_visible: bool,
) -> Tuple[bool, str]:
    if not window_visible:
        return False, "Transmission window not visible"
    if actual_size is None or actual_sha256 is None:
        return False, "downloaded torrent payload file missing on disk"
    if actual_size != expected_size:
        return False, f"payload size mismatch (got {actual_size}B, expected {expected_size}B)"
    if actual_sha256.lower() != expected_sha256.lower():
        return False, f"payload SHA-256 mismatch (got {actual_sha256}, expected {expected_sha256})"
    return True, f"transferred {actual_size}B matching SHA-256 {actual_sha256[:12]}..."


def resolve_launch_click_plan(
    app_id: str,
    sw: float,
    sh: float,
    modal: Optional[str] = None,
) -> Tuple[float, float, str]:
    """Resolve the normalized launch-phase click target (x, y, label) for an app."""
    if app_id == "macvim":
        return sw * 0.25, sh * 0.25, "macvim:window"
    if app_id == "vlc" and modal == "VLCFirstRun":
        # VLCFirstRun modal ("Check for album art and metadata?") — "No, Thanks" button at (608, 483) on 1280x800.
        return sw * (608.0 / 1280.0), sh * (483.0 / 800.0), "VLCFirstRun:No, Thanks"
    return sw * 0.5, sh * 0.5, f"{app_id}:center"


def extract_vlc_resize_events(vlc_log: str) -> List[str]:
    """Extract VoutDisplayEvent 'resize' WxH dimensions in order from VLC verbose output."""
    return re.findall(r"VoutDisplayEvent 'resize' (\d+x\d+)", vlc_log)


def measure_changed_window_bbox(
    desktop: FrameImage,
    frame: FrameImage,
    min_y: int = 26,
    threshold: int = 12,
) -> Optional[Tuple[int, int, int, int]]:
    """Return (x0, y0, width, height) of pixels changed vs desktop below the menu bar."""
    if desktop.width != frame.width or desktop.height != frame.height:
        return None
    w, h = frame.width, frame.height
    d_rgb, f_rgb = desktop.rgb, frame.rgb
    min_x, max_x = w, -1
    min_yy, max_yy = h, -1
    for y in range(min_y, h):
        row_off = y * w * 3
        for x in range(w):
            i = row_off + x * 3
            if (
                abs(d_rgb[i] - f_rgb[i]) > threshold
                or abs(d_rgb[i + 1] - f_rgb[i + 1]) > threshold
                or abs(d_rgb[i + 2] - f_rgb[i + 2]) > threshold
            ):
                if x < min_x:
                    min_x = x
                if x > max_x:
                    max_x = x
                if y < min_yy:
                    min_yy = y
                if y > max_yy:
                    max_yy = y
    if max_x < min_x or max_yy < min_yy:
        return None
    return (min_x, min_yy, max_x - min_x + 1, max_yy - min_yy + 1)


def verify_vlc_job_result(
    frame1: Optional[FrameImage],
    frame2: Optional[FrameImage],
    window_visible: bool,
    audio_active: bool,
    audio_detail: str = "",
    min_frame_diff: float = 0.002,
) -> Tuple[bool, str]:
    if not window_visible:
        return False, "VLC window not visible"
    if frame1 is None or frame2 is None:
        return False, "missing video frame captures"
    diff = frame1.diff_ratio(frame2, step=2)["diff_ratio"]
    if diff < min_frame_diff:
        return False, f"video frames static (diff={diff:.6f} < {min_frame_diff})"
    if not audio_active:
        return False, f"audio playback inactive ({audio_detail or 'coreaudiod inactive'})"
    return True, f"video frame_diff={diff:.4f} + audio active ({audio_detail or 'coreaudiod'})"


def build_uid501_launchagent_plist(
    label: str,
    program_args: List[str],
    home_dir: str,
    log_path: str,
) -> bytes:
    """Build a LaunchAgent plist for launching an app in gui/501 as UID 501."""
    payload = {
        "Label": label,
        "ProgramArguments": list(program_args),
        "RunAtLoad": True,
        "StandardOutPath": log_path,
        "StandardErrorPath": log_path,
        "EnvironmentVariables": {
            "HOME": home_dir,
            "USER": "eden",
            "LOGNAME": "eden",
        },
    }
    return plistlib.dumps(payload, fmt=plistlib.FMT_XML)


def verify_firefox_job_result(
    start_loads: int,
    form_loads: int,
    submissions: List[str],
    expected_token: str,
    window_visible: bool,
) -> Tuple[bool, str]:
    if not window_visible:
        return False, "Firefox window not visible"
    if start_loads < 1:
        return False, "start page (/) was never loaded"
    if form_loads < 1:
        return False, "link navigation to /form never occurred"
    if expected_token not in submissions:
        return False, f"expected form token {expected_token!r} not submitted (got {submissions!r})"
    return True, f"start={start_loads} form={form_loads} submitted={expected_token!r}"


def verify_vscodium_job_result(
    orig_text: str,
    saved_text: Optional[str],
    term_marker: Optional[str],
    window_visible: bool,
) -> Tuple[bool, str]:
    if not window_visible:
        return False, "VSCodium window not visible"
    if saved_text is None:
        return False, f"fixture file {VSCODIUM_FILE} missing after save"
    if saved_text == orig_text:
        return False, "fixture file unchanged after edit+Cmd+S"
    if VSCODIUM_EDIT_TOKEN not in saved_text:
        return False, f"edited token {VSCODIUM_EDIT_TOKEN!r} missing from saved file ({saved_text!r})"
    if term_marker is None or VSCODIUM_TERM_MARKER_TEXT not in term_marker:
        return False, f"integrated terminal marker missing or mismatched ({term_marker!r})"
    return True, f"file edited ({VSCODIUM_EDIT_TOKEN!r}) + integrated terminal verified"


def verify_iterm2_job_result(
    tab1_marker: Optional[str],
    tab2_marker: Optional[str],
    window_visible: bool,
) -> Tuple[bool, str]:
    if not window_visible:
        return False, "iTerm2 window not visible"
    if tab1_marker is None or ITERM2_TOKEN not in tab1_marker:
        return False, f"tab 1 marker missing or mismatched ({tab1_marker!r})"
    if tab2_marker is None or ITERM2_TOKEN not in tab2_marker:
        return False, f"tab 2 pasted marker missing or mismatched ({tab2_marker!r})"
    return True, f"tab1 + tab2 copy/paste verified ({ITERM2_TOKEN!r})"


def verify_coteditor_job_result(
    orig_text: str,
    saved_text: Optional[str],
    reopened_ok: bool,
) -> Tuple[bool, str]:
    if saved_text is None:
        return False, f"source fixture {COTEDITOR_FIXTURE_PATH} missing after save"
    if saved_text == orig_text:
        return False, "source fixture unchanged after edit+Cmd+S"
    if COTEDITOR_EDIT_TOKEN not in saved_text:
        return False, f"edited token {COTEDITOR_EDIT_TOKEN!r} missing from saved source ({saved_text!r})"
    if not reopened_ok:
        return False, "reopen after save failed to render visible window"
    return True, f"source file edited ({COTEDITOR_EDIT_TOKEN!r}) + reopened"


def extract_ips_filenames(crash_output: str) -> List[str]:
    names: List[str] = []
    for ln in crash_output.splitlines():
        if ln.startswith("CRASH_FILE="):
            raw = ln.split("=", 1)[1].strip()
            if raw:
                names.append(Path(raw).name)
    return names


def tail_lines(text: str, max_lines: int = 12) -> str:
    lines = [ln for ln in text.splitlines() if ln.strip()]
    if not lines:
        return ""
    return " | ".join(lines[-max_lines:])


def build_structured_failure(
    phase: str,
    reason: str,
    ips_files: List[str],
    stderr_tail: str,
) -> Dict[str, object]:
    return {
        "phase": phase,
        "reason": reason,
        "ips_files": list(ips_files),
        "stderr_tail": stderr_tail,
    }


# ---------------------------------------------------------------------------
# Host-first reference check (--host-ref)
# ---------------------------------------------------------------------------

def _extract_hb_p7_gap_checker(gate_script: Path) -> str:
    """Extract the inline AUDIT_ZERO_GAPS Python snippet from HB-P7-real-apps-compat-gate.sh."""
    text = gate_script.read_text(encoding="utf-8")
    m = re.search(
        r'"\$PY"\s+-\s+"\$CACHE_DIR"\s+\$ARCHES\s+<<\'PY\'.*?\n(.*?)\nPY\n',
        text,
        re.DOTALL,
    )
    if not m:
        raise RuntimeError(f"Could not locate AUDIT_ZERO_GAPS python block in {gate_script}")
    return m.group(1)


def run_host_ref(repo_root: Path) -> int:
    print("=== [APP-0 HOST-REF] Verifying gap detector, png_verify, and job assertions ===")
    fails = 0

    # 1. png_verify self-test
    if png_self_test() != 0:
        print("  FAIL  PNG_VERIFY_SELF_TEST")
        fails += 1
    else:
        print("  PASS  PNG_VERIFY_SELF_TEST")

    # 1b. render_review rules (offline, no model)
    if render_review.self_test() != 0:
        fails += 1

    # 2. HB-P7-real-apps-compat-gate.sh zero-gap check unit tests
    gate_script = repo_root / "tools" / "tests" / "HB-P7-real-apps-compat-gate.sh"
    py_snippet = _extract_hb_p7_gap_checker(gate_script)

    def _run_gap_case(label: str, apps_payload: List[dict], expect_rc: int) -> None:
        nonlocal fails
        with tempfile.TemporaryDirectory(prefix="app0_gap_test_") as td:
            p = Path(td) / "symbol-audit-arm64.json"
            p.write_text(json.dumps({"apps": apps_payload}), encoding="utf-8")
            res = subprocess.run(
                [sys.executable, "-c", py_snippet, td, "arm64"],
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
            )
            if res.returncode == expect_rc:
                print(f"  PASS  HB_P7_GAP_CHECK[{label}] (rc={res.returncode})")
            else:
                print(
                    f"  FAIL  HB_P7_GAP_CHECK[{label}] (got rc={res.returncode}, expected {expect_rc})\n"
                    f"        stdout={res.stdout.strip()} stderr={res.stderr.strip()}"
                )
                fails += 1

    def _clean_app(name: str) -> dict:
        return {
            "name": name,
            "total_imports": 100,
            "missing_dylibs": [],
            "missing_symbols_by_framework": {},
            "arch_mismatch_dylibs": [],
        }

    # Clean case -> rc=0
    _run_gap_case(
        "zero-gaps",
        [_clean_app("Alacritty"), _clean_app("Hex Fiend"), _clean_app("MacVim")],
        expect_rc=0,
    )
    # Synthetic missing_symbols_by_framework -> MUST fail (rc=1)
    bad_sym = _clean_app("Hex Fiend")
    bad_sym["missing_symbols_by_framework"] = {"AppKit": ["_OBJC_CLASS_$_NSMissing"]}
    _run_gap_case(
        "missing-symbols-by-framework",
        [_clean_app("Alacritty"), bad_sym, _clean_app("MacVim")],
        expect_rc=1,
    )
    # Synthetic arch_mismatch_dylibs -> MUST fail (rc=1)
    bad_arch = _clean_app("MacVim")
    bad_arch["arch_mismatch_dylibs"] = [{"dylib": "/usr/lib/libfoo.dylib", "archs": ["x86_64"]}]
    _run_gap_case(
        "arch-mismatch-dylibs",
        [_clean_app("Alacritty"), _clean_app("Hex Fiend"), bad_arch],
        expect_rc=1,
    )
    # Synthetic missing_dylibs -> MUST fail (rc=1)
    bad_lib = _clean_app("Alacritty")
    bad_lib["missing_dylibs"] = ["/System/Library/Frameworks/Missing.framework/Missing"]
    _run_gap_case(
        "missing-dylibs",
        [bad_lib, _clean_app("Hex Fiend"), _clean_app("MacVim")],
        expect_rc=1,
    )
    # Missing required JSON key -> MUST fail loudly (rc=1)
    bad_schema = {"name": "Alacritty", "missing_dylibs": []}
    _run_gap_case(
        "missing-schema-keys",
        [bad_schema, _clean_app("Hex Fiend"), _clean_app("MacVim")],
        expect_rc=1,
    )

    # 3. Job verification logic checks (positive + negative) for all 3 apps
    w, h = 64, 48
    frame_a = FrameImage(w, h, bytes([20, 20, 20] * (w * h)))
    buf_b = bytearray(frame_a.rgb)
    for i in range(0, 64 * 10 * 3, 3):
        buf_b[i : i + 3] = bytes((220, 220, 220))
    frame_b = FrameImage(w, h, bytes(buf_b))

    with tempfile.TemporaryDirectory(prefix="app0_job_ref_") as td:
        tdir = Path(td)
        # Alacritty
        ok1, msg1 = verify_alacritty_job_result(ALACRITTY_MARKER_TEXT + "\n", frame_a, frame_b)
        bad1, _ = verify_alacritty_job_result(ALACRITTY_MARKER_TEXT + "\n", frame_a, frame_a)
        bad1b, _ = verify_alacritty_job_result(None, frame_a, frame_b)
        if ok1 and not bad1 and not bad1b:
            print(f"  PASS  HOST_REF_JOB[alacritty] ({msg1})")
        else:
            print(f"  FAIL  HOST_REF_JOB[alacritty] ok={ok1} bad_scroll={bad1} bad_marker={bad1b}")
            fails += 1

        # Hex Fiend
        hf = tdir / "hexfiend.bin"
        hf.write_bytes(HEXFIEND_ORIG_BYTES)
        orig_hf = hf.read_bytes()
        hf.write_bytes(b"AB" + orig_hf[2:])
        ok2, msg2 = verify_hexfiend_job_result(orig_hf, hf.read_bytes(), reopened_ok=True)
        bad2, _ = verify_hexfiend_job_result(orig_hf, orig_hf, reopened_ok=True)
        bad2b, _ = verify_hexfiend_job_result(orig_hf, hf.read_bytes(), reopened_ok=False)
        if ok2 and not bad2 and not bad2b:
            print(f"  PASS  HOST_REF_JOB[hex-fiend] ({msg2})")
        else:
            print(f"  FAIL  HOST_REF_JOB[hex-fiend] ok={ok2} bad_unchanged={bad2} bad_reopen={bad2b}")
            fails += 1

        # MacVim
        mv = tdir / "macvim.txt"
        mv.write_text(MACVIM_ORIG_TEXT, encoding="utf-8")
        orig_mv = mv.read_text(encoding="utf-8")
        mv.write_text(orig_mv + MACVIM_EDIT_TOKEN + "\n", encoding="utf-8")
        ok3, msg3 = verify_macvim_job_result(orig_mv, mv.read_text(encoding="utf-8"), reopened_ok=True)
        bad3, _ = verify_macvim_job_result(orig_mv, orig_mv, reopened_ok=True)
        bad3b, _ = verify_macvim_job_result(orig_mv, mv.read_text(encoding="utf-8"), reopened_ok=False)
        if ok3 and not bad3 and not bad3b:
            print(f"  PASS  HOST_REF_JOB[macvim] ({msg3})")
        else:
            print(f"  FAIL  HOST_REF_JOB[macvim] ok={ok3} bad_unchanged={bad3} bad_reopen={bad3b}")
            fails += 1

        # Sublime Text (folder + edit + save; negative: unchanged, missing file, missing window)
        st_dir = tdir / "sublime"
        st_dir.mkdir()
        st_file = st_dir / "hello.txt"
        st_file.write_text(SUBLIME_ORIG_TEXT, encoding="utf-8")
        orig_st = st_file.read_text(encoding="utf-8")
        st_file.write_text(orig_st + SUBLIME_EDIT_TOKEN + "\n", encoding="utf-8")
        ok4, msg4 = verify_sublime_job_result(orig_st, st_file.read_text(encoding="utf-8"), window_visible=True)
        bad4_unch, _ = verify_sublime_job_result(orig_st, orig_st, window_visible=True)
        bad4_miss, _ = verify_sublime_job_result(orig_st, None, window_visible=True)
        bad4_win, _ = verify_sublime_job_result(orig_st, st_file.read_text(encoding="utf-8"), window_visible=False)
        if ok4 and not bad4_unch and not bad4_miss and not bad4_win:
            print(f"  PASS  HOST_REF_JOB[sublime-text] ({msg4})")
        else:
            print(
                f"  FAIL  HOST_REF_JOB[sublime-text] ok={ok4} unch={bad4_unch} miss={bad4_miss} win={bad4_win}"
            )
            fails += 1

        # Transmission (live 127.0.0.1 loopback tracker + BitTorrent peer transfer + SHA-256;
        # falls back to AF_UNIX socketpair if host sandbox blocks AF_INET loopback bind)
        try:
            dl_path = tdir / "transmission_out" / TRANSMISSION_PAYLOAD_NAME
            transport = "tcp-127.0.0.1"
            seeder = LoopbackBitTorrentSeeder(bind_host="127.0.0.1", announce_host="127.0.0.1")
            try:
                seeder.start()
                _, got_sha = download_from_local_seeder(seeder.torrent_bytes, dl_path, timeout_s=5.0)
            except PermissionError:
                seeder.stop()
                transport = "socketpair"
                _, got_sha = seeder.self_test_socketpair(dl_path, timeout_s=5.0)
            finally:
                seeder.stop()
            got_size = dl_path.stat().st_size
            ok5, msg5 = verify_transmission_job_result(
                seeder.payload_sha256, got_sha, len(seeder.payload), got_size, window_visible=True
            )
            bad5_sha, _ = verify_transmission_job_result(
                seeder.payload_sha256, "0" * 64, len(seeder.payload), got_size, window_visible=True
            )
            bad5_sz, _ = verify_transmission_job_result(
                seeder.payload_sha256, got_sha, len(seeder.payload), got_size - 1, window_visible=True
            )
            bad5_win, _ = verify_transmission_job_result(
                seeder.payload_sha256, got_sha, len(seeder.payload), got_size, window_visible=False
            )
            # Verify POSIX printf binary writer round-trips torrent bytes without base64
            rt_torrent = tdir / "roundtrip.torrent"
            rt_cmd = build_guest_write_bytes_cmd(str(rt_torrent), seeder.torrent_bytes)
            rt_res = subprocess.run(["/bin/sh", "-c", rt_cmd], check=False)
            rt_ok = rt_res.returncode == 0 and rt_torrent.is_file() and rt_torrent.read_bytes() == seeder.torrent_bytes
            seeder_ok = seeder.announces >= 1 and seeder.handshakes >= 1 and seeder.pieces_served >= 1
            if ok5 and seeder_ok and rt_ok and not bad5_sha and not bad5_sz and not bad5_win:
                print(
                    f"  PASS  HOST_REF_JOB[transmission] ({msg5}, pieces={seeder.pieces_served}, via={transport}, printf_rt=ok)"
                )
            else:
                print(
                    f"  FAIL  HOST_REF_JOB[transmission] ok={ok5} seeder={seeder_ok} rt={rt_ok} "
                    f"bad_sha={bad5_sha} bad_sz={bad5_sz} bad_win={bad5_win}"
                )
                fails += 1
        except Exception as exc:
            print(f"  FAIL  HOST_REF_JOB[transmission] loopback transfer error: {exc}")
            fails += 1

        # VLC (deterministic .mp4 fixture + frame delta + audio activity + UID-501 plist checks)
        vlc_clip = tdir / "vlc" / "clip.mp4"
        vlc_info = generate_vlc_mp4_fixture(vlc_clip, duration_s=2, allow_fallback=True)
        vlc_bytes = vlc_clip.read_bytes() if vlc_clip.is_file() else b""
        mp4_ok = len(vlc_bytes) >= 24 and b"ftyp" in vlc_bytes[:32]
        vlc_plist = plistlib.loads(
            build_uid501_launchagent_plist(
                VLC_AGENT_LABEL,
                ["/Applications/VLC.app/Contents/MacOS/VLC", "--loop", VLC_CLIP_PATH],
                "/var/tmp/eden-home",
                "/tmp/app-score-vlc.log",
            )
        )
        vlc_plist_ok = (
            vlc_plist.get("Label") == VLC_AGENT_LABEL
            and vlc_plist.get("RunAtLoad") is True
            and vlc_plist.get("EnvironmentVariables", {}).get("USER") == "eden"
            and vlc_plist.get("EnvironmentVariables", {}).get("HOME") == "/var/tmp/eden-home"
        )
        ok6, msg6 = verify_vlc_job_result(
            frame_a, frame_b, window_visible=True, audio_active=True, audio_detail="coreaudiod pid=42"
        )
        bad6_static, _ = verify_vlc_job_result(
            frame_a, frame_a, window_visible=True, audio_active=True, audio_detail="coreaudiod pid=42"
        )
        bad6_audio, _ = verify_vlc_job_result(
            frame_a, frame_b, window_visible=True, audio_active=False, audio_detail="coreaudiod stopped"
        )
        bad6_win, _ = verify_vlc_job_result(
            frame_a, frame_b, window_visible=False, audio_active=True, audio_detail="coreaudiod pid=42"
        )
        vlc_cx, vlc_cy, vlc_lbl = resolve_launch_click_plan("vlc", 1280.0, 800.0, modal="VLCFirstRun")
        mv_cx, mv_cy, mv_lbl = resolve_launch_click_plan("macvim", 1280.0, 800.0)
        def_cx, def_cy, def_lbl = resolve_launch_click_plan("alacritty", 1280.0, 800.0)
        click_plan_ok = (
            vlc_cx == 608.0
            and vlc_cy == 483.0
            and vlc_lbl == "VLCFirstRun:No, Thanks"
            and mv_cx == 320.0
            and mv_cy == 200.0
            and mv_lbl == "macvim:window"
            and def_cx == 640.0
            and def_cy == 400.0
            and def_lbl == "alacritty:center"
        )
        resize_sample = (
            "macosx debug: VoutDisplayEvent 'resize' 320x240\n"
            "macosx debug: VoutDisplayEvent 'resize' 1x1\n"
        )
        resize_ok = extract_vlc_resize_events(resize_sample) == ["320x240", "1x1"]
        if click_plan_ok and resize_ok:
            print(
                f"  PASS  HOST_REF_CLICK_PLAN[vlc] (target={vlc_lbl} coords=({vlc_cx:.1f},{vlc_cy:.1f}) on 1280x800, resize_parser=ok)"
            )
        else:
            print(
                f"  FAIL  HOST_REF_CLICK_PLAN[vlc] vlc=({vlc_cx},{vlc_cy},{vlc_lbl}) "
                f"mv=({mv_cx},{mv_cy},{mv_lbl}) def=({def_cx},{def_cy},{def_lbl}) resize_ok={resize_ok}"
            )
            fails += 1

        if mp4_ok and vlc_plist_ok and ok6 and not bad6_static and not bad6_audio and not bad6_win:
            print(
                f"  PASS  HOST_REF_JOB[vlc] ({msg6}, mp4={vlc_info['generator']} {vlc_info['size']}B, uid501_plist=ok)"
            )
        else:
            print(
                f"  FAIL  HOST_REF_JOB[vlc] mp4={mp4_ok} plist={vlc_plist_ok} ok={ok6} "
                f"static={bad6_static} audio={bad6_audio} win={bad6_win}"
            )
            fails += 1

        # Firefox (loopback HTTPS/HTTP fixture server + link navigation + form submission)
        try:
            web_srv = LoopbackWebFixtureServer(bind_host="127.0.0.1", announce_host="127.0.0.1", use_tls=True)
            try:
                web_srv.start()
                web_via = exercise_web_fixture(web_srv.start_url, FIREFOX_FORM_TOKEN, timeout_s=5.0)
            except PermissionError:
                web_srv.stop()
                web_via = web_srv.self_test_socketpair(FIREFOX_FORM_TOKEN, timeout_s=5.0)
            finally:
                web_srv.stop()
            ok7, msg7 = verify_firefox_job_result(
                web_srv.start_loads, web_srv.form_loads, web_srv.submissions, FIREFOX_FORM_TOKEN, window_visible=True
            )
            bad7_start, _ = verify_firefox_job_result(
                0, web_srv.form_loads, web_srv.submissions, FIREFOX_FORM_TOKEN, window_visible=True
            )
            bad7_form, _ = verify_firefox_job_result(
                web_srv.start_loads, 0, web_srv.submissions, FIREFOX_FORM_TOKEN, window_visible=True
            )
            bad7_tok, _ = verify_firefox_job_result(
                web_srv.start_loads, web_srv.form_loads, ["WRONG"], FIREFOX_FORM_TOKEN, window_visible=True
            )
            bad7_win, _ = verify_firefox_job_result(
                web_srv.start_loads, web_srv.form_loads, web_srv.submissions, FIREFOX_FORM_TOKEN, window_visible=False
            )
            if ok7 and not bad7_start and not bad7_form and not bad7_tok and not bad7_win:
                print(f"  PASS  HOST_REF_JOB[firefox] ({msg7}, via={web_via})")
            else:
                print(
                    f"  FAIL  HOST_REF_JOB[firefox] ok={ok7} start={bad7_start} "
                    f"form={bad7_form} tok={bad7_tok} win={bad7_win}"
                )
                fails += 1
        except Exception as exc:
            print(f"  FAIL  HOST_REF_JOB[firefox] loopback web fixture error: {exc}")
            fails += 1

        # VSCodium (folder + file edit/save + integrated terminal marker)
        vc_dir = tdir / "vscodium"
        vc_dir.mkdir()
        vc_file = vc_dir / "hello.txt"
        vc_file.write_text(VSCODIUM_ORIG_TEXT, encoding="utf-8")
        orig_vc = vc_file.read_text(encoding="utf-8")
        vc_file.write_text(orig_vc + VSCODIUM_EDIT_TOKEN + "\n", encoding="utf-8")
        ok8, msg8 = verify_vscodium_job_result(
            orig_vc, vc_file.read_text(encoding="utf-8"), VSCODIUM_TERM_MARKER_TEXT + "\n", window_visible=True
        )
        bad8_unch, _ = verify_vscodium_job_result(
            orig_vc, orig_vc, VSCODIUM_TERM_MARKER_TEXT + "\n", window_visible=True
        )
        bad8_term, _ = verify_vscodium_job_result(
            orig_vc, vc_file.read_text(encoding="utf-8"), None, window_visible=True
        )
        bad8_win, _ = verify_vscodium_job_result(
            orig_vc, vc_file.read_text(encoding="utf-8"), VSCODIUM_TERM_MARKER_TEXT + "\n", window_visible=False
        )
        if ok8 and not bad8_unch and not bad8_term and not bad8_win:
            print(f"  PASS  HOST_REF_JOB[vscodium] ({msg8})")
        else:
            print(f"  FAIL  HOST_REF_JOB[vscodium] ok={ok8} unch={bad8_unch} term={bad8_term} win={bad8_win}")
            fails += 1

        # iTerm2 (tab 1 command + tab 2 copy/paste marker)
        ok9, msg9 = verify_iterm2_job_result(ITERM2_TOKEN + "\n", ITERM2_TOKEN + "\n", window_visible=True)
        bad9_t1, _ = verify_iterm2_job_result(None, ITERM2_TOKEN + "\n", window_visible=True)
        bad9_t2, _ = verify_iterm2_job_result(ITERM2_TOKEN + "\n", "WRONG\n", window_visible=True)
        bad9_win, _ = verify_iterm2_job_result(ITERM2_TOKEN + "\n", ITERM2_TOKEN + "\n", window_visible=False)
        if ok9 and not bad9_t1 and not bad9_t2 and not bad9_win:
            print(f"  PASS  HOST_REF_JOB[iterm2] ({msg9})")
        else:
            print(f"  FAIL  HOST_REF_JOB[iterm2] ok={ok9} t1={bad9_t1} t2={bad9_t2} win={bad9_win}")
            fails += 1

        # CotEditor (open source file + edit + save + reopen)
        ce_file = tdir / "coteditor.c"
        ce_file.write_text(COTEDITOR_ORIG_TEXT, encoding="utf-8")
        orig_ce = ce_file.read_text(encoding="utf-8")
        ce_file.write_text(orig_ce + COTEDITOR_EDIT_TOKEN + "\n", encoding="utf-8")
        ok10, msg10 = verify_coteditor_job_result(orig_ce, ce_file.read_text(encoding="utf-8"), reopened_ok=True)
        bad10_unch, _ = verify_coteditor_job_result(orig_ce, orig_ce, reopened_ok=True)
        bad10_miss, _ = verify_coteditor_job_result(orig_ce, None, reopened_ok=True)
        bad10_reop, _ = verify_coteditor_job_result(orig_ce, ce_file.read_text(encoding="utf-8"), reopened_ok=False)
        if ok10 and not bad10_unch and not bad10_miss and not bad10_reop:
            print(f"  PASS  HOST_REF_JOB[coteditor] ({msg10})")
        else:
            print(
                f"  FAIL  HOST_REF_JOB[coteditor] ok={ok10} unch={bad10_unch} miss={bad10_miss} reop={bad10_reop}"
            )
            fails += 1

    # 4. Structured failure reporting helper check
    sample_crash = (
        "CRASH_FILE=/Library/Logs/DiagnosticReports/Sublime Text-2026-12-23-130000.ips\n"
        "GUEST_CRASH_COUNT=1\n"
    )
    ips_names = extract_ips_filenames(sample_crash)
    sf = build_structured_failure("launch", "process exited", ips_names, tail_lines("line1\nNSInvalidArgumentException\n"))
    if ips_names == ["Sublime Text-2026-12-23-130000.ips"] and "NSInvalidArgumentException" in str(sf["stderr_tail"]):
        print("  PASS  HOST_REF_STRUCTURED_FAILURE (ips + stderr_tail)")
    else:
        print(f"  FAIL  HOST_REF_STRUCTURED_FAILURE got={sf}")
        fails += 1

    # 5. apps.json presence for all 10 scoreboard target apps
    target_ids = (
        "alacritty",
        "hex-fiend",
        "macvim",
        "sublime-text",
        "transmission",
        "vlc",
        "firefox",
        "vscodium",
        "iterm2",
        "coteditor",
    )
    apps_json = json.loads((HERE / "apps.json").read_text(encoding="utf-8"))["apps"]
    ids = {a["id"] for a in apps_json}
    missing_ids = [x for x in target_ids if x not in ids]
    if not missing_ids:
        print(f"  PASS  APPS_JSON_TARGETS ({', '.join(target_ids)})")
    else:
        print(f"  FAIL  APPS_JSON_TARGETS missing={missing_ids}")
        fails += 1

    # 6. Side-by-side --reference-dir resolution, auto-discovery, pairing & missing-ref ERROR
    with tempfile.TemporaryDirectory(prefix="app0_ref_dir_") as td:
        tdir = Path(td)
        fake_repo = tdir / "EdenOS"
        fake_repo.mkdir()
        auto_ref = tdir / "build" / "app-corpus" / "macos-ref" / "alacritty"
        auto_ref.mkdir(parents=True)
        (auto_ref / "02-launch.png").write_bytes(b"\x89PNG\r\n\x1a\n")

        got_auto, err_auto = resolve_app_reference_dir(fake_repo, "alacritty")
        got_none, err_none = resolve_app_reference_dir(fake_repo, "macvim")
        got_miss, err_miss = resolve_app_reference_dir(fake_repo, "alacritty", str(tdir / "no-such-ref-dir"))
        png_dir = tdir / "pngs"
        out_dir = tdir / "out"
        png_dir.mkdir()
        out_dir.mkdir()
        s1 = png_dir / "02-launch.png"
        s2 = png_dir / "05-soak-end.png"
        s1.write_bytes(b"\x89PNG\r\n\x1a\n")
        s2.write_bytes(b"\x89PNG\r\n\x1a\n")
        paired = render_review.resolve_references([s1, s2], reference_dir=got_auto)
        err_render = review_render(
            "alacritty",
            png_dir,
            out_dir,
            started=0.0,
            repo_root=fake_repo,
            reference_dir=str(tdir / "no-such-ref-dir"),
        )
        err_json = json.loads((out_dir / "render.json").read_text(encoding="utf-8"))
        ref_checks_ok = (
            got_auto == auto_ref.resolve()
            and err_auto is None
            and got_none is None
            and err_none is None
            and got_miss is None
            and bool(err_miss)
            and list(paired.keys()) == ["02-launch.png"]
            and err_render == "ERROR"
            and err_json.get("render") == "ERROR"
        )
        if ref_checks_ok:
            print("  PASS  HOST_REF_RENDER_REFERENCE_DIR (auto-discover + pairing + missing-dir ERROR)")
        else:
            print(
                f"  FAIL  HOST_REF_RENDER_REFERENCE_DIR auto={got_auto} none={got_none} "
                f"miss_err={err_miss} paired={paired} err_render={err_render}"
            )
            fails += 1

    print(f"=== [APP-0 HOST-REF] {'PASS' if fails == 0 else f'FAIL ({fails})'} ===")
    return 0 if fails == 0 else 1


# ---------------------------------------------------------------------------
# Live VM scorer
# ---------------------------------------------------------------------------

def resolve_bundle_executable(bundle_path: Path) -> str:
    plist_path = bundle_path / "Contents" / "Info.plist"
    with open(plist_path, "rb") as f:
        info = plistlib.load(f)
    exe = info.get("CFBundleExecutable", "")
    if not exe:
        raise RuntimeError(f"CFBundleExecutable missing in {plist_path}")
    return str(exe)


def run_live_score(args: argparse.Namespace) -> int:
    app_id = args.app_id
    app_name = args.app_name
    gaps_str = args.gaps
    soak_s = args.soak_s
    out_dir = Path(args.out_dir)
    png_dir = Path(args.png_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    png_dir.mkdir(parents=True, exist_ok=True)
    qb = Path(args.qmp_pipe)

    exe_name = resolve_bundle_executable(Path(args.bundle_path))
    guest_exe = f"/Applications/{app_name}/Contents/MacOS/{exe_name}"
    if app_id == "macvim":
        # Host macOS MacVim.app/Contents/MacOS/MacVim is NSApplicationMain and ignores
        # CLI file args; upstream Contents/bin/mvim launches Contents/MacOS/Vim -g.
        guest_exe = f"/Applications/{app_name}/Contents/MacOS/Vim"

    run_started = time.time()  # screenshots older than this belong to an earlier run
    launch_ok = False
    job_ok = False
    soak_ok = False
    fail_reasons: List[str] = []
    structured_failures: List[Dict[str, object]] = []
    captured_ips: List[str] = []
    last_stderr_tail = ""
    bt_seeder: Optional[LoopbackBitTorrentSeeder] = None
    web_server: Optional[LoopbackWebFixtureServer] = None

    enable_audio = bool(getattr(args, "enable_audio", False) or app_id == "vlc")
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
    ]
    if not enable_audio:
        qemu_cmd.append("--no-audio")
    qemu_cmd.extend(
        [
            "--reuse-img",
            "--img-dir",
            str(args.img_dir),
            "--qmp",
            f"pipe:{qb}",
        ]
    )

    qemu_err = open(out_dir / "qemu.stderr", "wb")
    for _s in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(_s, lambda *_: sys.exit(143))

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

    def run_guest(cmd: str, wait_s: float = 30.0, flush_tty: bool = False) -> str:
        nonlocal seq
        seq += 1
        bmark = f"__APP0_B_{seq}__"
        emark = f"__APP0_E_{seq}__"
        start_pos = len(watcher.buf)
        payload = f"printf '\\n__APP0_''B_{seq}__\\n'; {cmd}; printf '\\n__APP0_''E_{seq}__\\n'"
        prefix = b"\x03\n" if flush_tty else b"\n"
        raw = prefix + (payload + "\n").encode("utf-8")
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

    def check_guest_crashes() -> Tuple[int, List[str], str]:
        out = run_guest(
            "c=0; for f in /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips; do "
            '[ -f "$f" ] && { c=$((c+1)); echo "CRASH_FILE=$f"; head -n 40 "$f"; }; done; '
            'echo "GUEST_CRASH_COUNT=$c"',
            wait_s=20.0,
        )
        m = re.search(r"GUEST_CRASH_COUNT=(\d+)", out)
        ips_list = extract_ips_filenames(out)
        for name in ips_list:
            if name not in captured_ips:
                captured_ips.append(name)
        return (int(m.group(1)) if m else -1), ips_list, out

    def record_failure(phase: str, reason: str, ips_list: List[str], log_text: str) -> None:
        nonlocal last_stderr_tail
        stail = tail_lines(log_text, max_lines=10)
        if stail:
            last_stderr_tail = stail
        fail_reasons.append(f"{phase}: {reason}")
        structured_failures.append(build_structured_failure(phase, reason, ips_list, stail))

    def launch_and_settle(
        launch_args: str,
        img_ref: FrameImage,
        png_name: str,
        log_path: str,
        settle_s: float = 18.0,
        run_as_uid501: bool = False,
    ) -> Tuple[int, bool, Optional[FrameImage], float, str]:
        pid = 0
        if run_as_uid501:
            eden_home = os.path.join(os.sep, "Users", "eden")
            prog_args = [guest_exe] + shlex.split(launch_args)
            plist_raw = build_uid501_launchagent_plist(
                VLC_AGENT_LABEL, prog_args, eden_home, log_path
            ).decode("utf-8")
            # Collapse tabs/newlines so interactive serial /bin/sh never triggers tab-completion
            plist_xml = " ".join(ln.strip() for ln in plist_raw.splitlines() if ln.strip())
            plist_quoted = shlex.quote(plist_xml)
            boot_out = run_guest(
                f'mkdir -p "{eden_home}"; chmod 0777 "{eden_home}" 2>/dev/null || true; '
                f": > {log_path}; chmod 0666 {log_path}; "
                f"printf '%s' {plist_quoted} > {VLC_AGENT_PLIST}; "
                f"chmod 0644 {VLC_AGENT_PLIST}; "
                f"/bin/launchctl bootout gui/501/{VLC_AGENT_LABEL} 2>/dev/null || true; "
                f"/bin/launchctl bootstrap gui/501 {VLC_AGENT_PLIST} 2>&1; echo BOOT_RC=$?",
                wait_s=20.0,
            )
            print(
                f"  [{app_id}] uid501 launchctl bootstrap (HOME={eden_home}): {tail_lines(boot_out, 4)}",
                flush=True,
            )
            # Poll briefly for UID-501 process PID
            pid_dl = time.monotonic() + 5.0
            while time.monotonic() < pid_dl and pid <= 0:
                watcher.pump(0.4)
                out_pid = run_guest(
                    f"ps -axo pid=,uid=,comm= | awk -v exe='{exe_name}' "
                    "'$2==501 && index($3, exe)>0 {print \"LAUNCH_PID=\"$1\" LAUNCH_UID=\"$2; exit}'",
                    wait_s=15.0,
                )
                m_pid = re.search(r"LAUNCH_PID=(\d+)", out_pid)
                if m_pid:
                    pid = int(m_pid.group(1))
                    print(f"  [{app_id}] observed uid501 process: {out_pid.strip()}", flush=True)
                    break
        else:
            out_pid = run_guest(
                f'HOME=/var/root "{guest_exe}" {launch_args} >{log_path} 2>&1 </dev/null & echo LAUNCH_PID=$!',
                wait_s=20.0,
            )
            m_pid = re.search(r"LAUNCH_PID=(\d+)", out_pid)
            pid = int(m_pid.group(1)) if m_pid else 0

        dl = time.monotonic() + settle_s
        alive = False
        app_img: Optional[FrameImage] = None
        diff_val = 0.0
        while time.monotonic() < dl:
            watcher.pump(2.0)
            if pid > 0:
                st = run_guest(f"kill -0 {pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0", wait_s=15.0)
                alive = "ALIVE=1" in st
            else:
                alive = False
            _, app_img = qmp.screendump(png_dir / png_name, as_png=True)
            diff_val = img_ref.diff_ratio(app_img, step=2)["diff_ratio"]
            if not alive or diff_val > 0.005:
                break
        log_out = run_guest(f"tail -n 60 {log_path} 2>/dev/null || true", wait_s=15.0)
        if pid > 0:
            st2 = run_guest(f"kill -0 {pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0", wait_s=15.0)
            alive = "ALIVE=1" in st2
        if app_img is not None:
            write_checkpoint(
                app_img,
                png_dir / png_name,
                meta={"app": app_id, "step": png_name, "alive": alive, "diff": diff_val},
            )
        return pid, alive, app_img, diff_val, log_out

    try:
        qmp = QMPDriver.connect_pipe(qb, slow_mode=False)
        hmp_status = qmp.human_monitor_command("info status").strip()
        print(f"  [{app_id}] QMP connected ({hmp_status})", flush=True)

        # 1. Serial login -> /bin/sh
        if not watcher.wait_for(r"login:", 120, lookback=8192):
            raise RuntimeError("timed out waiting for serial login:")
        watcher.send_command("root")
        if not watcher.wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30, lookback=8192):
            raise RuntimeError("timed out waiting for root shell prompt")
        watcher.send_command("exec /bin/sh")
        watcher.send_command("echo APP0_SH_OK")
        if not watcher.wait_for(r"(?:^|\n)APP0_SH_OK(?:\r?\n|$)", 20):
            raise RuntimeError("timed out switching to /bin/sh")

        # 2. Ensure desktop session is up and clean
        run_guest(
            "rm -f /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips "
            "/tmp/app-score-*.log /tmp/app-score-*",
            wait_s=20.0,
        )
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
            # Fallback: start desktop daemons if autologin hasn't brought them up yet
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

        # Close loginwindow's auto-launched Alacritty so it cannot race with
        # 01-desktop.png or falsely satisfy diff_launch > 0.005 before the
        # scored app finishes rendering its window.
        run_guest("killall -9 alacritty 2>/dev/null || true", wait_s=15.0)
        watcher.pump(0.5)

        _, img_desk = qmp.screendump(png_dir / "01-desktop.png", as_png=True)
        vb_desk = img_desk.variance_and_non_blank(step=2)
        write_checkpoint(img_desk, png_dir / "01-desktop.png", meta={"app": app_id, "step": "desktop"})
        print(
            f"  [{app_id}] desktop {img_desk.width}x{img_desk.height} "
            f"non_blank={vb_desk['is_non_blank']} var={vb_desk['variance']:.1f}",
            flush=True,
        )
        if not vb_desk["is_non_blank"]:
            raise RuntimeError("desktop framebuffer is blank before app launch")

        # 3. Prepare per-app fixtures inside guest
        launch_args = ""
        if app_id == "alacritty":
            run_guest(
                f"rm -f {ALACRITTY_MARKER_PATH}; mkdir -p /var/root/.config/alacritty; "
                'printf \'[window]\\ntitle = "Alacritty Score"\\n\' > /var/root/.config/alacritty/alacritty.toml',
                wait_s=15.0,
            )
        elif app_id == "hex-fiend":
            run_guest(
                f"printf 'EDEN_HEX_000000\\n' > {HEXFIEND_FIXTURE_PATH}",
                wait_s=15.0,
            )
            launch_args = HEXFIEND_FIXTURE_PATH
        elif app_id == "macvim":
            run_guest(
                f"printf 'EDEN_MACVIM_ORIG\\n' > {MACVIM_FIXTURE_PATH}",
                wait_s=15.0,
            )
            launch_args = f"-g -f {MACVIM_FIXTURE_PATH}"
        elif app_id == "sublime-text":
            run_guest(
                f"rm -rf {SUBLIME_DIR}; mkdir -p {SUBLIME_DIR}; "
                f"printf 'EDEN_SUBLIME_ORIG\\n' > {SUBLIME_FILE}; "
                f"printf 'EDEN_SUBLIME_SIBLING\\n' > {SUBLIME_SIBLING_FILE}",
                wait_s=15.0,
            )
            launch_args = f'"{SUBLIME_DIR}" "{SUBLIME_FILE}"'
        elif app_id == "transmission":
            bt_seeder = LoopbackBitTorrentSeeder(
                bind_host="127.0.0.1",
                announce_host="10.0.2.2",
            ).start()
            plist_xml = (
                '<?xml version="1.0" encoding="UTF-8"?> '
                '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" '
                '"http://www.apple.com/DTDs/PropertyList-1.0.dtd"> '
                '<plist version="1.0"><dict>'
                '<key>AutoStartDownload</key><true/>'
                '<key>DownloadAsk</key><false/>'
                '<key>DownloadAskManual</key><false/>'
                '<key>DownloadAskMulti</key><false/>'
                f'<key>DownloadFolder</key><string>{TRANSMISSION_OUT_DIR}</string>'
                '<key>DownloadLocationConstant</key><true/>'
                '<key>SUEnableAutomaticChecks</key><false/>'
                '<key>UseIncompleteDownloadFolder</key><false/>'
                '<key>WarningLegal</key><false/>'
                '</dict></plist>'
            )
            plist_dest = "/var/root/Library/Preferences/org.m0k.transmission.plist"
            write_torrent_cmd = build_guest_write_bytes_cmd(TRANSMISSION_TORRENT_PATH, bt_seeder.torrent_bytes)
            prep_out = run_guest(
                f"rm -rf {TRANSMISSION_DIR}; mkdir -p {TRANSMISSION_OUT_DIR} /var/root/Library/Preferences; "
                f"{write_torrent_cmd}; "
                f"printf '%s\n' {shlex.quote(plist_xml)} > {plist_dest}; "
                f"printf 'TORRENT_BYTES=%s PLIST_BYTES=%s\n' $(wc -c < {TRANSMISSION_TORRENT_PATH}) $(wc -c < {plist_dest})",
                wait_s=25.0,
            )
            print(
                f"  [{app_id}] loopback seeder ready tracker=127.0.0.1:{bt_seeder.tracker_port} "
                f"peer=127.0.0.1:{bt_seeder.peer_port} sha256={bt_seeder.payload_sha256[:12]}... "
                f"staged=({tail_lines(prep_out, 2)})",
                flush=True,
            )
            launch_args = TRANSMISSION_TORRENT_PATH
        elif app_id == "vlc":
            run_guest(
                f"rm -rf {VLC_DIR}; mkdir -p {VLC_DIR}; "
                f"test -f {VLC_STAGED_CLIP} && cp {VLC_STAGED_CLIP} {VLC_CLIP_PATH} || true; "
                f"chmod -R a+rwX {VLC_DIR} 2>/dev/null || true; "
                "ps -axo comm | grep -q '[c]oreaudiod' || (/usr/sbin/coreaudiod >/tmp/coreaudiod.log 2>&1 </dev/null &)",
                wait_s=20.0,
            )
            watcher.pump(0.5)
            launch_args = f"-vv --no-video-title-show --loop {VLC_CLIP_PATH}"
        elif app_id == "firefox":
            web_server = LoopbackWebFixtureServer(
                bind_host="127.0.0.1",
                announce_host="10.0.2.2",
                use_tls=True,
            ).start()
            run_guest(f"rm -rf {FIREFOX_PROFILE_DIR}; mkdir -p {FIREFOX_PROFILE_DIR}", wait_s=15.0)
            print(
                f"  [{app_id}] loopback web fixture ready url={web_server.start_url} scheme={web_server.scheme}",
                flush=True,
            )
            launch_args = f'--new-instance --profile {FIREFOX_PROFILE_DIR} "{web_server.start_url}"'
        elif app_id == "vscodium":
            run_guest(
                f"rm -rf {VSCODIUM_DIR} {VSCODIUM_USER_DATA_DIR} {VSCODIUM_TERM_MARKER_PATH}; "
                f"mkdir -p {VSCODIUM_DIR} {VSCODIUM_USER_DATA_DIR}; "
                f"printf 'EDEN_VSCODIUM_ORIG\\n' > {VSCODIUM_FILE}; "
                f"printf 'EDEN_VSCODIUM_SIBLING\\n' > {VSCODIUM_SIBLING_FILE}",
                wait_s=15.0,
            )
            launch_args = (
                f'--no-sandbox --user-data-dir "{VSCODIUM_USER_DATA_DIR}" '
                f'"{VSCODIUM_DIR}" "{VSCODIUM_FILE}"'
            )
        elif app_id == "iterm2":
            run_guest(
                f"rm -f {ITERM2_TAB1_MARKER_PATH} {ITERM2_TAB2_MARKER_PATH}",
                wait_s=15.0,
            )
        elif app_id == "coteditor":
            run_guest(
                f"printf '%s' 'int main(void) {{ return 0; }}\\n' > {COTEDITOR_FIXTURE_PATH}",
                wait_s=15.0,
            )
            launch_args = COTEDITOR_FIXTURE_PATH

        # 4. LAUNCH phase
        app_log = f"/tmp/app-score-{app_id}.log"
        pid, alive, img_launch, diff_launch, log_out = launch_and_settle(
            launch_args,
            img_desk,
            "02-launch.png",
            app_log,
            settle_s=18.0,
            run_as_uid501=(app_id == "vlc"),
        )
        if log_out:
            for ln in log_out.splitlines()[:15]:
                print(f"    [{app_id}:log] {ln}", flush=True)

        dyld_m = re.search(r"(dyld:.*|Library not loaded:.*|Symbol not found:.*)", log_out)
        vb_launch = img_launch.variance_and_non_blank(step=2) if img_launch else {"is_non_blank": False}
        sw = float(img_launch.width) if img_launch else 1280.0
        sh = float(img_launch.height) if img_launch else 800.0

        click_alive = False
        if alive and pid > 0 and img_launch is not None and diff_launch > 0.005:
            launch_modal = "VLCFirstRun" if app_id == "vlc" else None
            cx, cy, click_target = resolve_launch_click_plan(app_id, sw, sh, modal=launch_modal)
            print(
                f"  [{app_id}] launch click target={click_target} at ({cx:.1f},{cy:.1f}) on {int(sw)}x{int(sh)}",
                flush=True,
            )
            qmp.click(cx, cy, sw=sw, sh=sh)
            watcher.pump(3.5 if app_id == "vlc" else 1.5)
            st_c = run_guest(f"kill -0 {pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0", wait_s=15.0)
            click_alive = "ALIVE=1" in st_c

        guest_crashes, launch_ips, _ = check_guest_crashes()
        panics, serial_crashes = watcher.check_panics_and_crashes()

        if dyld_m:
            record_failure("launch", f"dyld error: {dyld_m.group(1).strip()}", launch_ips, log_out)
        elif pid <= 0 or not alive:
            first_err = next((ln.strip() for ln in log_out.splitlines() if ln.strip()), "process exited immediately")
            record_failure("launch", f"process exited (pid={pid}): {first_err}", launch_ips, log_out)
        elif not vb_launch["is_non_blank"] or diff_launch <= 0.005:
            record_failure("launch", f"window not visible (diff_vs_desktop={diff_launch:.4f})", launch_ips, log_out)
        elif not click_alive:
            record_failure("launch", "process died after click", launch_ips, log_out)
        elif guest_crashes != 0 or serial_crashes or panics:
            record_failure(
                "launch",
                f"crash/panic detected (guest_crashes={guest_crashes}, serial={serial_crashes}, panics={panics})",
                launch_ips,
                log_out,
            )
        else:
            launch_ok = True

        launch_extra = ""
        if not launch_ok:
            launch_extra = f" ips={launch_ips} stderr_tail={tail_lines(log_out, 6)!r}"
        print(
            f"  [{app_id}] LAUNCH={'PASS' if launch_ok else 'FAIL'} "
            f"(pid={pid} alive={alive} diff={diff_launch:.4f} click_alive={click_alive} crashes={guest_crashes})"
            f"{launch_extra}",
            flush=True,
        )

        # 5. JOB phase (only if launch succeeded)
        if launch_ok:
            if app_id == "alacritty":
                qmp.click(sw * 0.5, sh * 0.5, sw=sw, sh=sh)
                watcher.pump(0.5)
                qmp.type_text(
                    f"echo {ALACRITTY_MARKER_TEXT} > {ALACRITTY_MARKER_PATH}; "
                    "i=1; while [ $i -le 80 ]; do echo $i; i=$((i+1)); done"
                )
                qmp.press_return()
                # Poll up to 12s for marker file
                marker_content: Optional[str] = None
                m_dl = time.monotonic() + 12.0
                while time.monotonic() < m_dl:
                    watcher.pump(1.0)
                    out_m = run_guest(
                        f"test -f {ALACRITTY_MARKER_PATH} && cat {ALACRITTY_MARKER_PATH} || echo __MISSING__",
                        wait_s=15.0,
                    )
                    if "__MISSING__" not in out_m and out_m:
                        marker_content = out_m
                        break
                _, img_before = qmp.screendump(png_dir / "03-job-before-scroll.png", as_png=True)
                write_checkpoint(img_before, png_dir / "03-job-before-scroll.png", meta={"step": "before_scroll"})
                # Scroll up via Shift+PageUp
                for _ in range(3):
                    qmp.chord(["shift"], "pgup")
                    watcher.pump(0.4)
                watcher.pump(0.8)
                _, img_after = qmp.screendump(png_dir / "04-job-after-scroll.png", as_png=True)
                write_checkpoint(img_after, png_dir / "04-job-after-scroll.png", meta={"step": "after_scroll"})
                job_ok, job_msg = verify_alacritty_job_result(marker_content, img_before, img_after)
                if not job_ok:
                    fail_reasons.append(f"job(alacritty): {job_msg}")
                print(f"  [{app_id}] JOB={'PASS' if job_ok else 'FAIL'} ({job_msg})", flush=True)

            elif app_id == "hex-fiend":
                # Inside the hex column both where the window opens now (y=265) and where it used to (y=26).
                qmp.click(sw * 0.16, sh * 0.39, sw=sw, sh=sh)
                watcher.pump(2.0)
                qmp.type_text("4142")
                watcher.pump(3.0)
                qmp.chord(["cmd"], "s")
                save_dl = time.monotonic() + 12.0
                while time.monotonic() < save_dl:
                    watcher.pump(1.0)
                    cur_hex = run_guest(
                        f"test -f {HEXFIEND_FIXTURE_PATH} && od -An -tx1 {HEXFIEND_FIXTURE_PATH} | tr -d ' \\n' || echo __MISSING__",
                        wait_s=15.0,
                    )
                    if cur_hex and "__MISSING__" not in cur_hex and bytes.fromhex(cur_hex) != HEXFIEND_ORIG_BYTES:
                        break
                qmp.cmd_q()
                quit_dl = time.monotonic() + 8.0
                while time.monotonic() < quit_dl:
                    watcher.pump(1.0)
                    st_q = run_guest(f"kill -0 {pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0", wait_s=15.0)
                    if "ALIVE=0" in st_q:
                        break
                run_guest(f"kill -0 {pid} 2>/dev/null && kill {pid} 2>/dev/null || true", wait_s=15.0)
                hex_out = run_guest(
                    f"test -f {HEXFIEND_FIXTURE_PATH} && od -An -tx1 {HEXFIEND_FIXTURE_PATH} | tr -d ' \\n' || echo __MISSING__",
                    wait_s=15.0,
                )
                saved_bytes = None if "__MISSING__" in hex_out or not hex_out else bytes.fromhex(hex_out)
                # Reopen to verify persistence and reload
                pid, alive2, img_reopen, diff_reopen, _ = launch_and_settle(
                    launch_args, img_desk, "04-job-reopen.png", app_log, settle_s=15.0
                )
                reopened_ok = bool(alive2 and img_reopen is not None and diff_reopen > 0.005)
                job_ok, job_msg = verify_hexfiend_job_result(HEXFIEND_ORIG_BYTES, saved_bytes, reopened_ok)
                if not job_ok:
                    fail_reasons.append(f"job(hex-fiend): {job_msg}")
                print(f"  [{app_id}] JOB={'PASS' if job_ok else 'FAIL'} ({job_msg})", flush=True)

            elif app_id == "macvim":
                qmp.click(sw * 0.25, sh * 0.25, sw=sw, sh=sh)
                watcher.pump(0.8)
                qmp.press_esc()
                watcher.pump(0.4)
                qmp.type_text(f"o{MACVIM_EDIT_TOKEN}")
                watcher.pump(0.4)
                qmp.press_esc()
                watcher.pump(0.4)
                qmp.type_text(":wq")
                qmp.press_return()
                save_dl = time.monotonic() + 12.0
                while time.monotonic() < save_dl:
                    watcher.pump(1.0)
                    cur_txt = run_guest(
                        f"test -f {MACVIM_FIXTURE_PATH} && cat {MACVIM_FIXTURE_PATH} || echo __MISSING__",
                        wait_s=15.0,
                    )
                    st_q = run_guest(f"kill -0 {pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0", wait_s=15.0)
                    if "__MISSING__" not in cur_txt and MACVIM_EDIT_TOKEN in cur_txt and "ALIVE=0" in st_q:
                        break
                run_guest(f"kill -0 {pid} 2>/dev/null && kill {pid} 2>/dev/null || true", wait_s=15.0)
                txt_out = run_guest(
                    f"test -f {MACVIM_FIXTURE_PATH} && cat {MACVIM_FIXTURE_PATH} || echo __MISSING__",
                    wait_s=15.0,
                )
                saved_text = None if "__MISSING__" in txt_out else txt_out
                # Reopen to verify saved text loads cleanly
                pid, alive2, img_reopen, diff_reopen, _ = launch_and_settle(
                    launch_args, img_desk, "04-job-reopen.png", app_log, settle_s=15.0
                )
                reopened_ok = bool(alive2 and img_reopen is not None and diff_reopen > 0.005)
                job_ok, job_msg = verify_macvim_job_result(MACVIM_ORIG_TEXT, saved_text, reopened_ok)
                if not job_ok:
                    _, job_ips, _ = check_guest_crashes()
                    job_log = run_guest(f"tail -n 30 {app_log} 2>/dev/null || true", wait_s=15.0)
                    record_failure("job", f"macvim: {job_msg}", job_ips, job_log)
                print(f"  [{app_id}] JOB={'PASS' if job_ok else 'FAIL'} ({job_msg})", flush=True)

            elif app_id == "sublime-text":
                # Click editor pane (right of sidebar), type token, Cmd+S
                qmp.click(sw * 0.55, sh * 0.45, sw=sw, sh=sh)
                watcher.pump(1.0)
                qmp.press_return()
                watcher.pump(0.3)
                qmp.type_text(SUBLIME_EDIT_TOKEN)
                watcher.pump(0.5)
                qmp.chord(["cmd"], "s")
                saved_text: Optional[str] = None
                save_dl = time.monotonic() + 12.0
                while time.monotonic() < save_dl:
                    watcher.pump(1.0)
                    cur_txt = run_guest(
                        f"test -f {SUBLIME_FILE} && cat {SUBLIME_FILE} || echo __MISSING__",
                        wait_s=15.0,
                    )
                    if "__MISSING__" not in cur_txt:
                        saved_text = cur_txt
                        if SUBLIME_EDIT_TOKEN in cur_txt:
                            break
                _, img_after = qmp.screendump(png_dir / "03-job-saved.png", as_png=True)
                write_checkpoint(img_after, png_dir / "03-job-saved.png", meta={"app": app_id, "step": "saved"})
                win_vis = img_desk.diff_ratio(img_after, step=2)["diff_ratio"] > 0.005
                job_ok, job_msg = verify_sublime_job_result(SUBLIME_ORIG_TEXT, saved_text, window_visible=win_vis)
                if not job_ok:
                    _, job_ips, _ = check_guest_crashes()
                    job_log = run_guest(f"tail -n 30 {app_log} 2>/dev/null || true", wait_s=15.0)
                    record_failure("job", f"sublime-text: {job_msg}", job_ips, job_log)
                    print(
                        f"  [{app_id}] JOB=FAIL ({job_msg}) ips={job_ips} stderr_tail={tail_lines(job_log, 6)!r}",
                        flush=True,
                    )
                else:
                    print(f"  [{app_id}] JOB=PASS ({job_msg})", flush=True)

            elif app_id == "transmission":
                assert bt_seeder is not None
                expected_size = len(bt_seeder.payload)
                expected_sha = bt_seeder.payload_sha256
                actual_size: Optional[int] = None
                actual_sha: Optional[str] = None
                dl_deadline = time.monotonic() + 30.0
                cand_paths = (
                    f"{TRANSMISSION_OUT_DIR}/{TRANSMISSION_PAYLOAD_NAME}",
                    f"/var/root/Downloads/{TRANSMISSION_PAYLOAD_NAME}",
                )
                while time.monotonic() < dl_deadline:
                    watcher.pump(2.0)
                    probe_cmd = " ; ".join(
                        f'if [ -f "{p}" ]; then echo FOUND={p}; wc -c < "{p}"; /usr/bin/shasum -a 256 "{p}"; fi'
                        for p in cand_paths
                    )
                    out_t = run_guest(probe_cmd, wait_s=15.0)
                    if "FOUND=" in out_t:
                        m_sz = re.search(r"FOUND=.*\n\s*(\d+)", out_t)
                        m_sh = re.search(r"([0-9a-fA-F]{64})\s+", out_t)
                        if m_sz:
                            actual_size = int(m_sz.group(1))
                        if m_sh:
                            actual_sha = m_sh.group(1).lower()
                        if actual_size == expected_size and actual_sha == expected_sha:
                            break
                _, img_tr = qmp.screendump(png_dir / "03-job-transfer.png", as_png=True)
                write_checkpoint(img_tr, png_dir / "03-job-transfer.png", meta={"app": app_id, "step": "transfer"})
                win_vis = img_desk.diff_ratio(img_tr, step=2)["diff_ratio"] > 0.005
                job_ok, job_msg = verify_transmission_job_result(
                    expected_sha, actual_sha, expected_size, actual_size, window_visible=win_vis
                )
                seeder_summary = (
                    f"announces={bt_seeder.announces} handshakes={bt_seeder.handshakes} "
                    f"pieces={bt_seeder.pieces_served} bytes={bt_seeder.bytes_served}"
                )
                if not job_ok:
                    _, job_ips, _ = check_guest_crashes()
                    job_log = run_guest(f"tail -n 30 {app_log} 2>/dev/null || true", wait_s=15.0)
                    record_failure("job", f"transmission: {job_msg} ({seeder_summary})", job_ips, job_log)
                    print(
                        f"  [{app_id}] JOB=FAIL ({job_msg}; {seeder_summary}) "
                        f"ips={job_ips} stderr_tail={tail_lines(job_log, 6)!r}",
                        flush=True,
                    )
                else:
                    print(f"  [{app_id}] JOB=PASS ({job_msg}; {seeder_summary})", flush=True)

            elif app_id == "vlc":
                _, img_f1 = qmp.screendump(png_dir / "03-job-frame1.png", as_png=True)
                write_checkpoint(img_f1, png_dir / "03-job-frame1.png", meta={"app": app_id, "step": "frame1"})
                watcher.pump(2.5)
                _, img_f2 = qmp.screendump(png_dir / "04-job-frame2.png", as_png=True)
                write_checkpoint(img_f2, png_dir / "04-job-frame2.png", meta={"app": app_id, "step": "frame2"})
                aud_after = run_guest(
                    "ps -axo pid,time,comm | grep '[c]oreaudiod' | head -n 1 || echo NO_COREAUDIOD",
                    wait_s=15.0,
                )
                vlc_log_tail = run_guest(f"tail -n 40 {app_log} 2>/dev/null || true", wait_s=15.0)
                vlc_resize_raw = run_guest(
                    f"grep \"VoutDisplayEvent 'resize'\" {app_log} 2>/dev/null | tail -n 10 || true",
                    wait_s=15.0,
                )
                resize_events = extract_vlc_resize_events(vlc_resize_raw)
                dismiss_diff = (
                    img_launch.diff_ratio(img_f1, step=2)["diff_ratio"] if img_launch is not None else 0.0
                )
                frame_diff = img_f1.diff_ratio(img_f2, step=2)["diff_ratio"]
                win_vis_diff = img_desk.diff_ratio(img_f2, step=2)["diff_ratio"]
                win_bbox = measure_changed_window_bbox(img_desk, img_f2)
                bbox_str = f"{win_bbox[2]}x{win_bbox[3]}@({win_bbox[0]},{win_bbox[1]})" if win_bbox else "none"
                resize_seq = " -> ".join(resize_events) if resize_events else "none"
                print(
                    f"  [{app_id}] post-dismissal: modal_dismiss_diff={dismiss_diff:.4f} "
                    f"vout_resizes={resize_seq} observed_window={bbox_str} "
                    f"win_vis_diff={win_vis_diff:.6f} frame_diff={frame_diff:.6f}",
                    flush=True,
                )
                coreaudio_up = "coreaudiod" in aud_after and "NO_COREAUDIOD" not in aud_after
                audio_err = bool(
                    re.search(r"(audio output failed|no audio device|cannot open audio)", vlc_log_tail, re.I)
                )
                audio_active = coreaudio_up and not audio_err
                audio_detail = aud_after.strip() if coreaudio_up else "coreaudiod not running"
                if audio_err:
                    audio_detail = f"vlc audio error ({tail_lines(vlc_log_tail, 3)})"
                win_vis = win_vis_diff > 0.005
                job_ok, job_msg = verify_vlc_job_result(
                    img_f1, img_f2, window_visible=win_vis, audio_active=audio_active, audio_detail=audio_detail
                )
                if not job_ok:
                    _, job_ips, _ = check_guest_crashes()
                    record_failure("job", f"vlc: {job_msg}", job_ips, vlc_log_tail)
                    print(
                        f"  [{app_id}] JOB=FAIL ({job_msg}) ips={job_ips} stderr_tail={tail_lines(vlc_log_tail, 6)!r}",
                        flush=True,
                    )
                else:
                    print(f"  [{app_id}] JOB=PASS ({job_msg})", flush=True)

            elif app_id == "firefox":
                assert web_server is not None
                # Wait for start page load, follow link to /form, fill token, submit
                load_dl = time.monotonic() + 20.0
                while time.monotonic() < load_dl and web_server.start_loads < 1:
                    watcher.pump(1.0)
                # Navigate via link click / keyboard focus (Tab + Return) or direct URL fallback
                qmp.click(sw * 0.14, sh * 0.25, sw=sw, sh=sh)
                watcher.pump(2.0)
                if web_server.form_loads < 1:
                    qmp.chord(["cmd"], "l")
                    watcher.pump(0.4)
                    qmp.type_text(web_server.form_url)
                    qmp.press_return()
                    form_dl = time.monotonic() + 12.0
                    while time.monotonic() < form_dl and web_server.form_loads < 1:
                        watcher.pump(1.0)
                if web_server.form_loads >= 1:
                    watcher.pump(1.0)
                    qmp.type_text(FIREFOX_FORM_TOKEN)
                    watcher.pump(0.4)
                    qmp.press_return()
                    sub_dl = time.monotonic() + 12.0
                    while time.monotonic() < sub_dl and FIREFOX_FORM_TOKEN not in web_server.submissions:
                        watcher.pump(1.0)
                _, img_ff = qmp.screendump(png_dir / "03-job-firefox.png", as_png=True)
                write_checkpoint(img_ff, png_dir / "03-job-firefox.png", meta={"app": app_id, "step": "form_submit"})
                win_vis = img_desk.diff_ratio(img_ff, step=2)["diff_ratio"] > 0.005
                job_ok, job_msg = verify_firefox_job_result(
                    web_server.start_loads,
                    web_server.form_loads,
                    list(web_server.submissions),
                    FIREFOX_FORM_TOKEN,
                    window_visible=win_vis,
                )
                if not job_ok:
                    _, job_ips, _ = check_guest_crashes()
                    job_log = run_guest(f"tail -n 30 {app_log} 2>/dev/null || true", wait_s=15.0)
                    record_failure("job", f"firefox: {job_msg}", job_ips, job_log)
                    print(
                        f"  [{app_id}] JOB=FAIL ({job_msg}) ips={job_ips} stderr_tail={tail_lines(job_log, 6)!r}",
                        flush=True,
                    )
                else:
                    print(f"  [{app_id}] JOB=PASS ({job_msg})", flush=True)

            elif app_id == "vscodium":
                # Click editor area, type edit token, Cmd+S save, then open integrated terminal
                qmp.click(sw * 0.55, sh * 0.40, sw=sw, sh=sh)
                watcher.pump(1.0)
                qmp.press_return()
                watcher.pump(0.3)
                qmp.type_text(VSCODIUM_EDIT_TOKEN)
                watcher.pump(0.5)
                qmp.chord(["cmd"], "s")
                saved_text: Optional[str] = None
                save_dl = time.monotonic() + 12.0
                while time.monotonic() < save_dl:
                    watcher.pump(1.0)
                    cur_txt = run_guest(
                        f"test -f {VSCODIUM_FILE} && cat {VSCODIUM_FILE} || echo __MISSING__",
                        wait_s=15.0,
                    )
                    if "__MISSING__" not in cur_txt:
                        saved_text = cur_txt
                        if VSCODIUM_EDIT_TOKEN in cur_txt:
                            break
                # Open integrated terminal (Ctrl+`) and run shell command
                qmp.chord(["ctrl"], "grave_accent")
                watcher.pump(2.0)
                qmp.type_text(f"echo {VSCODIUM_TERM_MARKER_TEXT} > {VSCODIUM_TERM_MARKER_PATH}")
                qmp.press_return()
                term_marker: Optional[str] = None
                t_dl = time.monotonic() + 12.0
                while time.monotonic() < t_dl:
                    watcher.pump(1.0)
                    out_t = run_guest(
                        f"test -f {VSCODIUM_TERM_MARKER_PATH} && cat {VSCODIUM_TERM_MARKER_PATH} || echo __MISSING__",
                        wait_s=15.0,
                    )
                    if "__MISSING__" not in out_t and out_t:
                        term_marker = out_t
                        break
                _, img_vc = qmp.screendump(png_dir / "03-job-vscodium.png", as_png=True)
                write_checkpoint(img_vc, png_dir / "03-job-vscodium.png", meta={"app": app_id, "step": "saved_and_term"})
                win_vis = img_desk.diff_ratio(img_vc, step=2)["diff_ratio"] > 0.005
                job_ok, job_msg = verify_vscodium_job_result(
                    VSCODIUM_ORIG_TEXT, saved_text, term_marker, window_visible=win_vis
                )
                if not job_ok:
                    _, job_ips, _ = check_guest_crashes()
                    job_log = run_guest(f"tail -n 30 {app_log} 2>/dev/null || true", wait_s=15.0)
                    record_failure("job", f"vscodium: {job_msg}", job_ips, job_log)
                    print(
                        f"  [{app_id}] JOB=FAIL ({job_msg}) ips={job_ips} stderr_tail={tail_lines(job_log, 6)!r}",
                        flush=True,
                    )
                else:
                    print(f"  [{app_id}] JOB=PASS ({job_msg})", flush=True)

            elif app_id == "iterm2":
                # Tab 1: write marker 1 and copy token to clipboard; Cmd+T for tab 2; paste into marker 2
                qmp.click(sw * 0.5, sh * 0.5, sw=sw, sh=sh)
                watcher.pump(0.8)
                qmp.type_text(
                    f"printf '%s\\n' {ITERM2_TOKEN} > {ITERM2_TAB1_MARKER_PATH}; "
                    f"printf '%s' {ITERM2_TOKEN} | pbcopy"
                )
                qmp.press_return()
                tab1_marker: Optional[str] = None
                t1_dl = time.monotonic() + 12.0
                while time.monotonic() < t1_dl:
                    watcher.pump(1.0)
                    out_1 = run_guest(
                        f"test -f {ITERM2_TAB1_MARKER_PATH} && cat {ITERM2_TAB1_MARKER_PATH} || echo __MISSING__",
                        wait_s=15.0,
                    )
                    if "__MISSING__" not in out_1 and out_1:
                        tab1_marker = out_1
                        break
                qmp.chord(["cmd"], "t")
                watcher.pump(1.5)
                qmp.type_text("printf '%s\\n' '")
                qmp.chord(["cmd"], "v")
                watcher.pump(0.4)
                qmp.type_text(f"' > {ITERM2_TAB2_MARKER_PATH}")
                qmp.press_return()
                tab2_marker: Optional[str] = None
                t2_dl = time.monotonic() + 12.0
                while time.monotonic() < t2_dl:
                    watcher.pump(1.0)
                    out_2 = run_guest(
                        f"test -f {ITERM2_TAB2_MARKER_PATH} && cat {ITERM2_TAB2_MARKER_PATH} || echo __MISSING__",
                        wait_s=15.0,
                    )
                    if "__MISSING__" not in out_2 and out_2:
                        tab2_marker = out_2
                        break
                _, img_it = qmp.screendump(png_dir / "03-job-iterm2.png", as_png=True)
                write_checkpoint(img_it, png_dir / "03-job-iterm2.png", meta={"app": app_id, "step": "two_tabs"})
                win_vis = img_desk.diff_ratio(img_it, step=2)["diff_ratio"] > 0.005
                job_ok, job_msg = verify_iterm2_job_result(tab1_marker, tab2_marker, window_visible=win_vis)
                if not job_ok:
                    _, job_ips, _ = check_guest_crashes()
                    job_log = run_guest(f"tail -n 30 {app_log} 2>/dev/null || true", wait_s=15.0)
                    record_failure("job", f"iterm2: {job_msg}", job_ips, job_log)
                    print(
                        f"  [{app_id}] JOB=FAIL ({job_msg}) ips={job_ips} stderr_tail={tail_lines(job_log, 6)!r}",
                        flush=True,
                    )
                else:
                    print(f"  [{app_id}] JOB=PASS ({job_msg})", flush=True)

            elif app_id == "coteditor":
                # Click source editor, edit, Cmd+S save, quit, reopen, verify persisted bytes
                qmp.click(sw * 0.5, sh * 0.45, sw=sw, sh=sh)
                watcher.pump(1.0)
                qmp.press_return()
                watcher.pump(0.3)
                qmp.type_text(COTEDITOR_EDIT_TOKEN)
                watcher.pump(0.5)
                qmp.chord(["cmd"], "s")
                save_dl = time.monotonic() + 12.0
                while time.monotonic() < save_dl:
                    watcher.pump(1.0)
                    cur_txt = run_guest(
                        f"test -f {COTEDITOR_FIXTURE_PATH} && cat {COTEDITOR_FIXTURE_PATH} || echo __MISSING__",
                        wait_s=15.0,
                    )
                    if "__MISSING__" not in cur_txt and COTEDITOR_EDIT_TOKEN in cur_txt:
                        break
                qmp.cmd_q()
                quit_dl = time.monotonic() + 8.0
                while time.monotonic() < quit_dl:
                    watcher.pump(1.0)
                    st_q = run_guest(f"kill -0 {pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0", wait_s=15.0)
                    if "ALIVE=0" in st_q:
                        break
                run_guest(f"kill -0 {pid} 2>/dev/null && kill {pid} 2>/dev/null || true", wait_s=15.0)
                txt_out = run_guest(
                    f"test -f {COTEDITOR_FIXTURE_PATH} && cat {COTEDITOR_FIXTURE_PATH} || echo __MISSING__",
                    wait_s=15.0,
                )
                saved_text = None if "__MISSING__" in txt_out else txt_out
                pid, alive2, img_reopen, diff_reopen, _ = launch_and_settle(
                    launch_args, img_desk, "04-job-reopen.png", app_log, settle_s=15.0
                )
                reopened_ok = bool(alive2 and img_reopen is not None and diff_reopen > 0.005)
                job_ok, job_msg = verify_coteditor_job_result(COTEDITOR_ORIG_TEXT, saved_text, reopened_ok)
                if not job_ok:
                    _, job_ips, _ = check_guest_crashes()
                    job_log = run_guest(f"tail -n 30 {app_log} 2>/dev/null || true", wait_s=15.0)
                    record_failure("job", f"coteditor: {job_msg}", job_ips, job_log)
                    print(
                        f"  [{app_id}] JOB=FAIL ({job_msg}) ips={job_ips} stderr_tail={tail_lines(job_log, 6)!r}",
                        flush=True,
                    )
                else:
                    print(f"  [{app_id}] JOB=PASS ({job_msg})", flush=True)

            else:
                record_failure("job", f"no job driver defined for app_id={app_id}", [], "")

        # 6. SOAK phase (only if launch succeeded and app PID is alive)
        if launch_ok and pid > 0:
            rss_init_s = run_guest(f"ps -o rss= -p {pid} 2>/dev/null | tr -d ' '", wait_s=15.0)
            rss_init = int(rss_init_s) if rss_init_s.isdigit() else 0
            soak_start = time.monotonic()
            soak_end = soak_start + max(0, soak_s)
            soak_failed_msg: Optional[str] = None
            last_ping = soak_start

            print(
                f"  [{app_id}] SOAK starting ({soak_s}s, pid={pid}, init_rss_kb={rss_init})",
                flush=True,
            )
            while time.monotonic() < soak_end:
                step_sleep = min(15.0, max(0.5, soak_end - time.monotonic()))
                watcher.pump(step_sleep)
                st = run_guest(
                    f"kill -0 {pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0; "
                    f"echo RSS=$(ps -o rss= -p {pid} 2>/dev/null | tr -d ' ')",
                    wait_s=15.0,
                )
                if "ALIVE=1" not in st:
                    soak_failed_msg = f"process died at +{int(time.monotonic() - soak_start)}s"
                    break
                m_rss = re.search(r"RSS=(\d+)", st)
                rss_now = int(m_rss.group(1)) if m_rss else 0
                # Runaway memory guard: >512 MiB growth or >1.5 GiB total RSS
                if rss_now > 1536 * 1024 or (rss_init > 0 and (rss_now - rss_init) > 512 * 1024):
                    soak_failed_msg = f"runaway RSS ({rss_init} KB -> {rss_now} KB)"
                    break
                panics, serial_crashes = watcher.check_panics_and_crashes()
                if panics or serial_crashes:
                    soak_failed_msg = f"panic/crash during soak (panics={panics}, crashes={serial_crashes})"
                    break
                if time.monotonic() - last_ping >= 60.0:
                    qmp.click(sw * 0.5, sh * 0.5, sw=sw, sh=sh)
                    last_ping = time.monotonic()

            if soak_failed_msg is None:
                guest_crashes_end, soak_ips, _ = check_guest_crashes()
                _, img_soak = qmp.screendump(png_dir / "05-soak-end.png", as_png=True)
                vb_soak = img_soak.variance_and_non_blank(step=2)
                write_checkpoint(img_soak, png_dir / "05-soak-end.png", meta={"app": app_id, "step": "soak_end"})
                if guest_crashes_end != 0:
                    soak_failed_msg = f"diagnostic crash reports={guest_crashes_end} ips={soak_ips}"
                elif not vb_soak["is_non_blank"]:
                    soak_failed_msg = "framebuffer blank at soak end"
                else:
                    soak_ok = True

            if soak_failed_msg:
                record_failure("soak", soak_failed_msg, captured_ips, "")
            print(
                f"  [{app_id}] SOAK={'PASS' if soak_ok else 'FAIL'}"
                + (f" ({soak_failed_msg})" if soak_failed_msg else f" ({soak_s}s clean)"),
                flush=True,
            )

        if app_id == "vlc":
            run_guest(f"/bin/launchctl bootout gui/501/{VLC_AGENT_LABEL} 2>/dev/null || true", wait_s=10.0)
        watcher.send_command("sync; halt -q")
        watcher.pump(1.5)

    except Exception as exc:  # noqa: BLE001 — never crash harness on guest/app failure
        record_failure("harness", str(exc), captured_ips, "")
        print(f"  [{app_id}] HARNESS_ERROR: {exc}", flush=True)
    finally:
        if bt_seeder is not None:
            bt_seeder.stop()
        if web_server is not None:
            web_server.stop()
        terminate_qemu(proc, qmp)
        watcher.close()
        qemu_err.close()

    # 7. RENDER phase: runs after the VM has stopped, so it holds no guest resources.
    render = (
        review_render(
            app_id,
            png_dir,
            out_dir,
            run_started,
            repo_root=Path(args.repo_root).resolve(),
            reference_dir=args.reference_dir,
        )
        if launch_ok
        else "SKIP"
    )
    if render != "PASS":
        fail_reasons.append(f"render: {render} (see render.json)")

    result_payload = {
        "app_id": app_id,
        "app_name": app_name,
        "gaps": gaps_str,
        "launch": "PASS" if launch_ok else "FAIL",
        "job": "PASS" if job_ok else "FAIL",
        "soak": "PASS" if soak_ok else "FAIL",
        "soak_s": soak_s,
        "render": render,
        "ips_files": captured_ips,
        "stderr_tail": last_stderr_tail,
        "failures": structured_failures,
    }
    try:
        (out_dir / "result.json").write_text(json.dumps(result_payload, indent=2) + "\n", encoding="utf-8")
    except OSError:
        pass

    if fail_reasons:
        for r in fail_reasons:
            print(f"  [{app_id}] DETAIL: {r}", flush=True)

    ips_tag = ",".join(captured_ips) if captured_ips else "none"
    print(
        f"SCORE {app_id} gaps={gaps_str} "
        f"launch={'PASS' if launch_ok else 'FAIL'} "
        f"job={'PASS' if job_ok else 'FAIL'} "
        f"soak={'PASS' if soak_ok else 'FAIL'} "
        f"render={render} "
        f"ips={ips_tag}",
        flush=True,
    )
    return 0 if (launch_ok and job_ok and soak_ok and render == "PASS") else 1


def main() -> int:
    ap = argparse.ArgumentParser(description="EdenOS APP-0 unmodified app scorer driver")
    ap.add_argument("--host-ref", action="store_true", help="Run macOS host reference verification suite")
    ap.add_argument("--repo-root", default=str(HERE.parents[2]))
    ap.add_argument("--app-id")
    ap.add_argument("--app-name")
    ap.add_argument("--bundle-path")
    ap.add_argument("--gaps", default="?/?")
    ap.add_argument("--arch", default="arm64")
    ap.add_argument("--soak-s", type=int, default=600)
    ap.add_argument("--enable-audio", action="store_true", help="Enable Intel HDA audio device in QEMU")
    ap.add_argument("--reference-dir", default=None, help="Directory of macOS reference PNGs for side-by-side render review")
    ap.add_argument("--img-dir")
    ap.add_argument("--out-dir")
    ap.add_argument("--png-dir")
    ap.add_argument("--qmp-pipe")
    args = ap.parse_args()

    if args.host_ref:
        return run_host_ref(Path(args.repo_root).resolve())

    required = ("app_id", "app_name", "bundle_path", "img_dir", "out_dir", "png_dir", "qmp_pipe")
    missing = [k for k in required if not getattr(args, k)]
    if missing:
        ap.error(f"missing required live-mode arguments: {', '.join(missing)}")
    return run_live_score(args)


if __name__ == "__main__":
    sys.exit(main())
