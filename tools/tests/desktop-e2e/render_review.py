#!/usr/bin/python3
# SPDX-License-Identifier: MPL-2.0
"""Ask Gemini whether app screenshots are drawn correctly (P2-LIVE-64).

  render_review.py [--expect NAME.png=TEXT] [--reference NAME.png=REF.png]
                   [--reference-dir DIR] [--out FILE.json] IMAGE.png ...
  render_review.py --self-test        # offline, no model

Each image goes to a new `agy` session that sees nothing but the picture (and, when paired,
a macOS reference screenshot of the same app): not the app's ticket, the fix or the expected
result. It must list defects before it gives a verdict. This script, not the model, sets the
result:

  PASS   every image was read and has no drawing error (style notes are only recorded)
  FAIL   at least one image has a defect or lacks its expected text
  ERROR  no trustworthy answer (tool missing, timeout, missing/unreadable reference, or a
         control was judged wrongly)

Every batch includes a correct and a broken control window, drawn on the host with a random
word the model must read back. Only PASS exits 0, so a missing review never counts as a pass.
"""
import argparse
import concurrent.futures
import json
import os
import re
import secrets
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Callable, Dict, List, Optional

HERE = Path(__file__).resolve().parent
TIMEOUT_S = 90
ATTEMPTS = 2
WORKERS = 4

PROMPT = (
    "Open the image file screen.png in this folder and look at it. Read no other file. "
    "It is a screenshot of an app window, possibly on a desktop. "
    "First transcribe the text in the app window exactly as drawn. "
    "Then list everything in the app window that looks wrong, however small; give an empty list if "
    "nothing does. Ignore the wallpaper, the dock, the menu bar and "
    "a text cursor that is not visible (it blinks). Judge only how things are drawn, not what the "
    "program printed: a view may be scrolled, so content above or below it is not missing. "
    "Give each finding a kind: "
    "cut_off (text or a control is clipped by an edge or by something else), "
    "overlap (things are drawn on top of each other), "
    "bad_spacing (letters unevenly spaced, or a proportional font in fixed-width cells), "
    "misplaced (text, cursor or a control is off its line, box or baseline), "
    "missing (something is blank or not drawn), "
    "stray_pixels (borders, blocks or marks that do not belong), "
    "unreadable (text too faint, garbled or upside down), or "
    "style (drawn correctly, but the layout, alignment, padding, colour, font or theme is a choice "
    "the app or desktop designer could have made). "
    "Never use style for something that is drawn incorrectly, even if it is minor. "
    "Then give the verdict: FAIL if any finding is not style, otherwise PASS."
)
COMPARE_PROMPT = (
    "Open both image files in this folder: screen.png (the candidate app screenshot under test) "
    "and reference.png (the macOS reference screenshot of the same app). Read no other file. "
    "First transcribe all text in the app window of screen.png exactly as drawn. "
    "Then compare screen.png against reference.png and list every drawing defect in screen.png, "
    "however small; give an empty list if nothing is drawn wrong. Specifically check for controls, "
    "buttons, labels, menus, icons or text present in reference.png that are blank, missing, "
    "clipped, overlapping, misplaced, off-baseline, or badly spaced in screen.png. "
    "Ignore the wallpaper, the dock, the menu bar and a text cursor that is not visible (it blinks). "
    "Judge only how things are drawn, not what the program printed: a view may be scrolled, so "
    "content above or below it is not missing. "
    "Give each finding a kind: "
    "cut_off (text or a control is clipped by an edge or by something else), "
    "overlap (things are drawn on top of each other), "
    "bad_spacing (letters unevenly spaced, or a proportional font in fixed-width cells), "
    "misplaced (text, cursor or a control is off its line, box or baseline), "
    "missing (something present in reference.png or expected in a control is blank or not drawn), "
    "stray_pixels (borders, blocks or marks that do not belong), "
    "unreadable (text too faint, garbled or upside down), or "
    "style (drawn correctly, but differs from macOS reference.png only due to intentional Harmony "
    "theme, colour palette, font family, or window-chrome/padding design choices). "
    "Never use style for something that is drawn incorrectly, blank, clipped, overlapping, "
    "misplaced or badly spaced, even if it is minor. "
    "Then give the verdict: FAIL if any finding is not style, otherwise PASS."
)
KINDS = ["cut_off", "overlap", "bad_spacing", "misplaced", "missing", "stray_pixels", "unreadable", "style"]
SCHEMA = {
    "type": "object",
    "properties": {
        "image_opened": {"type": "boolean"},
        "transcription": {"type": "string"},
        "defects": {
            "type": "array",
            "items": {
                "type": "object",
                "properties": {"where": {"type": "string"}, "what": {"type": "string"},
                               "kind": {"type": "string", "enum": KINDS}},
                "required": ["where", "what", "kind"],
            },
        },
        "verdict": {"type": "string", "enum": ["PASS", "FAIL"]},
    },
    "required": ["image_opened", "transcription", "defects", "verdict"],
}

Reviewer = Callable[..., dict]


class ReviewError(Exception):
    """The reviewer gave no usable answer."""


def find_agy() -> Optional[str]:
    local = Path.home() / ".local" / "bin" / "agy"
    return os.environ.get("EDEN_AGY") or shutil.which("agy") or (str(local) if local.exists() else None)


def _validate_reference(reference: Path) -> None:
    """Verify an explicitly requested reference image exists and is readable."""
    if not reference.is_file():
        raise ReviewError(f"reference image missing or not a file: {reference}")
    try:
        with reference.open("rb") as fh:
            fh.read(1)
    except OSError as exc:
        raise ReviewError(f"cannot read reference image {reference}: {exc}")


def resolve_references(
    images: List[Path],
    reference_args: Optional[List[str]] = None,
    reference_dir: Optional[Path] = None,
) -> Dict[str, Path]:
    """Build image.name -> ref_path mapping from --reference-dir and --reference specs.

    Raises ReviewError if reference_dir does not exist, a --reference spec is malformed,
    or an explicit --reference file is missing/unreadable.
    """
    refs: Dict[str, Path] = {}
    if reference_dir is not None:
        if not reference_dir.is_dir():
            raise ReviewError(f"reference directory does not exist: {reference_dir}")
        for img in images:
            cand = reference_dir / img.name
            if cand.exists() or cand.is_symlink():
                _validate_reference(cand)
                refs[img.name] = cand
    for spec in (reference_args or []):
        if "=" not in spec:
            raise ReviewError(f"malformed --reference spec (expected NAME.png=REF.png): {spec}")
        name, raw_path = spec.split("=", 1)
        if not name or not raw_path:
            raise ReviewError(f"malformed --reference spec (expected NAME.png=REF.png): {spec}")
        ref_path = Path(raw_path)
        _validate_reference(ref_path)
        refs[name] = ref_path
    return refs


def ask_gemini(image: Path, reference: Optional[Path] = None) -> dict:
    if reference is not None:
        _validate_reference(reference)
    agy = find_agy()
    if not agy:
        raise ReviewError("agy not found (set EDEN_AGY)")
    with tempfile.TemporaryDirectory(prefix="eden-render-") as tmp:
        # A neutral file name, so the session cannot guess the app or the expected verdict.
        try:
            shutil.copyfile(image, Path(tmp) / "screen.png")
        except OSError as exc:
            raise ReviewError(f"cannot read image {image}: {exc}")
        prompt = PROMPT
        if reference is not None:
            try:
                shutil.copyfile(reference, Path(tmp) / "reference.png")
            except OSError as exc:
                raise ReviewError(f"cannot read reference image {reference}: {exc}")
            prompt = COMPARE_PROMPT
        (Path(tmp) / "schema.json").write_text(json.dumps(SCHEMA), encoding="utf-8")
        cmd = [agy, "-p", prompt, "--mode", "plan", "--output-format", "json", "--json-schema", "schema.json"]
        model = os.environ.get("EDEN_REVIEW_MODEL")
        if model:
            cmd += ["--model", model]
        try:
            run = subprocess.run(cmd, cwd=tmp, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                 stderr=subprocess.PIPE, timeout=TIMEOUT_S)
        except subprocess.TimeoutExpired:
            raise ReviewError(f"no answer in {TIMEOUT_S}s")
        except OSError as exc:
            raise ReviewError(f"cannot run {agy}: {exc.strerror}")
    if run.returncode != 0:
        raise ReviewError(f"agy rc={run.returncode}: {run.stderr.decode('utf-8', 'replace')[-200:].strip()}")
    try:
        answer = json.loads(run.stdout.decode("utf-8", "replace"))["structured_output"]
    except (ValueError, KeyError, TypeError):
        raise ReviewError("agy returned no structured answer")
    return answer


def _squash(text: str) -> str:
    """Compare text without spaces: broken letter spacing is a defect, not missing text."""
    return re.sub(r"[^A-Z0-9]", "", text.upper())


def judge(answer: object, expect: str = "") -> dict:
    """Turn one model answer into PASS/FAIL. Raises ReviewError if it cannot be trusted."""
    if (not isinstance(answer, dict) or not isinstance(answer.get("defects"), list)
            or not isinstance(answer.get("transcription"), str) or answer.get("verdict") not in ("PASS", "FAIL")):
        raise ReviewError("malformed answer")
    if answer.get("image_opened") is not True:
        raise ReviewError("the model did not open the image")
    defects, notes = [], []
    for d in answer["defects"]:
        if not isinstance(d, dict) or d.get("kind") not in KINDS:
            raise ReviewError("malformed defect")
        (notes if d["kind"] == "style" else defects).append(f"[{d['kind']}] {d.get('where')}: {d.get('what')}")
    if expect and _squash(expect) not in _squash(answer["transcription"]):
        defects.append(f"expected text {expect!r} was not readable")
    if answer["verdict"] == "FAIL" and not defects:
        defects.append("the model said FAIL without naming a defect")
    # A drawing error the model calls minor still fails: that is how MacVim got its false PASS.
    return {"result": "FAIL" if defects else "PASS", "defects": defects, "style_notes": notes,
            "transcription": answer["transcription"], "model_verdict": answer["verdict"]}


def review_one(image: Path, expect: str, reviewer: Reviewer,
               reference: Optional[Path] = None) -> dict:
    ref_name = reference.name if reference is not None else None
    error = ""
    for _ in range(ATTEMPTS):
        try:
            if reference is not None:
                _validate_reference(reference)
                raw = reviewer(image, reference)
            else:
                raw = reviewer(image)
            res = judge(raw, expect)
            res["reference"] = ref_name
            return res
        except ReviewError as exc:
            error = str(exc)
    return {"result": "ERROR", "defects": [], "error": error, "reference": ref_name}


def make_controls(folder: Path) -> Dict[str, tuple]:
    """Draw both controls; returns name -> (image, random word, expected result)."""
    tool = folder / "render_controls"
    subprocess.run(["xcrun", "clang", "-fobjc-arc", "-framework", "Cocoa",
                    str(HERE / "render_controls.m"), "-o", str(tool)], check=True, timeout=60)
    controls = {}
    for kind, want in (("good", "PASS"), ("bad", "FAIL")):
        # Letters that stay distinct even when badly drawn.
        word = "".join(secrets.choice("ACEFHKMNPRTX") for _ in range(8))
        image = folder / f"{kind}.png"
        subprocess.run([str(tool), kind, word, str(image)], check=True, timeout=30)
        controls[kind] = (image, word, want)
    return controls


def combine(images: Dict[str, dict], controls: Dict[str, dict]) -> dict:
    """Overall result. Any control judged wrongly voids the batch."""
    problems = [f"control {name}: wanted {c['want']}, got {c['result']} {c.get('error', '')}".strip()
                for name, c in controls.items() if c["result"] != c["want"] or not c["word_read"]]
    if set(controls) != {"good", "bad"}:
        problems.append("controls missing")
    if not images:
        problems.append("no screenshots to review")
    problems += [f"{name}: {r['error']}" for name, r in images.items() if r["result"] == "ERROR"]
    if problems:
        result = "ERROR"
    else:
        result = "FAIL" if any(r["result"] == "FAIL" for r in images.values()) else "PASS"
    return {"render": result, "problems": problems, "images": images, "controls": controls}


def review(images: List[Path], expect: Optional[Dict[str, str]] = None,
           references: Optional[Dict[str, Path]] = None,
           reviewer: Reviewer = ask_gemini) -> dict:
    expect = expect or {}
    references = references or {}
    try:
        with tempfile.TemporaryDirectory(prefix="eden-controls-") as tmp, \
                concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
            made = make_controls(Path(tmp))
            control_jobs = {k: pool.submit(review_one, image, "", reviewer) for k, (image, _, _) in made.items()}
            image_jobs = {
                p.name: pool.submit(review_one, p, expect.get(p.name, ""), reviewer, references.get(p.name))
                for p in images
            }
            controls = {}
            for kind, job in control_jobs.items():
                _, word, want = made[kind]
                got = job.result()
                got.update(want=want, word_read=_squash(word) in _squash(got.get("transcription", "")))
                controls[kind] = got
            return combine({name: job.result() for name, job in image_jobs.items()}, controls)
    except (OSError, subprocess.SubprocessError) as exc:
        return {"render": "ERROR", "problems": [f"could not draw the controls: {exc}"], "images": {}, "controls": {}}


def report(outcome: dict, prefix: str = "") -> None:
    for name, r in outcome["images"].items():
        ref = r.get("reference")
        ref_note = f" (vs {ref})" if ref else ""
        print(f"{prefix}RENDER {name}{ref_note}: {r['result']}", flush=True)
        for defect in r["defects"]:
            print(f"{prefix}  - {defect}", flush=True)
    for problem in outcome["problems"]:
        print(f"{prefix}RENDER_ERROR {problem}", flush=True)


def self_test() -> int:
    """Check every rule that decides the result, with canned answers instead of the model."""
    def answer(verdict="PASS", defects=(), text="EDEN OK", opened=True, kind="cut_off"):
        return {"image_opened": opened, "transcription": text, "verdict": verdict,
                "defects": [{"where": "w", "what": d, "kind": kind} for d in defects]}

    def outcome_of(raw, expect=""):
        return review_one(Path("x.png"), expect, lambda _image: raw)["result"]

    good = {"result": "PASS", "want": "PASS", "word_read": True, "defects": []}
    bad = {"result": "FAIL", "want": "FAIL", "word_read": True, "defects": ["x"]}
    shot = {"a.png": {"result": "PASS", "defects": []}}
    cases = [
        ("clean image passes", outcome_of(answer()), "PASS"),
        ("minor defect with a PASS verdict fails", outcome_of(answer(defects=["minor clipping"])), "FAIL"),
        ("style note alone passes", outcome_of(answer(defects=["left-aligned title"], kind="style")), "PASS"),
        ("unknown kind is an error", outcome_of(answer(defects=["x"], kind="minor")), "ERROR"),
        ("FAIL without a defect fails", outcome_of(answer("FAIL")), "FAIL"),
        ("missing expected text fails", outcome_of(answer(), "EDEN_MISSING"), "FAIL"),
        ("expected text ignores spacing", outcome_of(answer(text="EDEN_MACVI M"), "EDEN_MACVIM"), "PASS"),
        ("unopened image is an error", outcome_of(answer(opened=False)), "ERROR"),
        ("malformed answer is an error", outcome_of({"verdict": "PASS"}), "ERROR"),
        ("good batch passes", combine(shot, {"good": good, "bad": bad})["render"], "PASS"),
        ("bad control passed voids batch", combine(shot, {"good": good, "bad": dict(bad, result="PASS")})["render"], "ERROR"),
        ("good control failed voids batch", combine(shot, {"good": dict(good, result="FAIL"), "bad": bad})["render"], "ERROR"),
        ("unread control word voids batch", combine(shot, {"good": dict(good, word_read=False), "bad": bad})["render"], "ERROR"),
        ("missing controls void batch", combine(shot, {})["render"], "ERROR"),
        ("no screenshots is an error", combine({}, {"good": good, "bad": bad})["render"], "ERROR"),
    ]

    # Side-by-side macOS reference comparison checks (offline, deterministic, no model)
    with tempfile.TemporaryDirectory(prefix="eden-ref-selftest-") as td:
        tdir = Path(td)
        shot_a = tdir / "02-launch.png"
        shot_b = tdir / "04-job-reopen.png"
        shot_a.write_bytes(b"\x89PNG\r\n\x1a\n")
        shot_b.write_bytes(b"\x89PNG\r\n\x1a\n")
        ref_dir = tdir / "macos-ref"
        ref_dir.mkdir()
        ref_a = ref_dir / "02-launch.png"
        ref_a.write_bytes(b"\x89PNG\r\n\x1a\n")
        explicit_ref = tdir / "custom-ref.png"
        explicit_ref.write_bytes(b"\x89PNG\r\n\x1a\n")
        missing_ref = tdir / "does-not-exist.png"
        unreadable_ref = tdir / "unreadable-ref.png"
        unreadable_ref.write_bytes(b"\x89PNG\r\n\x1a\n")
        unreadable_ref.chmod(0o000)

        try:
            # 1. Auto-pairing via --reference-dir (matches 02-launch.png, leaves 04-job-reopen.png single-image)
            paired_dir = resolve_references([shot_a, shot_b], reference_dir=ref_dir)
            cases.append(("reference-dir pairs matching PNGs only",
                          sorted(paired_dir.keys()) == ["02-launch.png"] and paired_dir["02-launch.png"] == ref_a, True))

            # 2. Explicit --reference pairing overrides/adds
            paired_exp = resolve_references(
                [shot_a, shot_b],
                reference_args=[f"04-job-reopen.png={explicit_ref}"],
                reference_dir=ref_dir,
            )
            cases.append(("explicit --reference pairs alongside --reference-dir",
                          paired_exp.get("02-launch.png") == ref_a and paired_exp.get("04-job-reopen.png") == explicit_ref,
                          True))

            # 3. Missing --reference-dir raises ReviewError
            dir_err = False
            try:
                resolve_references([shot_a], reference_dir=tdir / "no-such-dir")
            except ReviewError:
                dir_err = True
            cases.append(("missing --reference-dir raises ReviewError", dir_err, True))

            # 4. Missing explicit --reference raises ReviewError
            ref_err = False
            try:
                resolve_references([shot_a], reference_args=[f"02-launch.png={missing_ref}"])
            except ReviewError:
                ref_err = True
            cases.append(("missing explicit --reference raises ReviewError", ref_err, True))

            # 5. Missing/unreadable reference in review_one -> ERROR (never PASS), voids batch
            seen_refs: List[Optional[Path]] = []

            def fake_compare(raw):
                def _fn(_img, ref=None):
                    seen_refs.append(ref)
                    return raw
                return _fn

            miss_res = review_one(shot_a, "", fake_compare(answer()), reference=missing_ref)
            cases.append(("missing reference returns ERROR", miss_res["result"], "ERROR"))
            cases.append(("missing reference voids batch",
                          combine({"02-launch.png": miss_res}, {"good": good, "bad": bad})["render"], "ERROR"))

            # Unreadable reference (only enforced when not running as root)
            if os.geteuid() != 0:
                unread_res = review_one(shot_a, "", fake_compare(answer()), reference=unreadable_ref)
                cases.append(("unreadable reference returns ERROR", unread_res["result"], "ERROR"))

            # 6. ask_gemini with missing reference raises ReviewError immediately
            ask_err = False
            try:
                ask_gemini(shot_a, reference=missing_ref)
            except ReviewError:
                ask_err = True
            cases.append(("ask_gemini missing reference raises ReviewError", ask_err, True))

            # 7. Side-by-side clean -> PASS, reference recorded
            seen_refs.clear()
            sbs_clean = review_one(shot_a, "", fake_compare(answer()), reference=ref_a)
            cases.append(("side-by-side clean passes", sbs_clean["result"], "PASS"))
            cases.append(("side-by-side records reference filename", sbs_clean.get("reference"), ref_a.name))
            cases.append(("side-by-side passes reference path to reviewer", seen_refs == [ref_a], True))

            # 8. Side-by-side drawing defect -> FAIL
            sbs_fail = review_one(
                shot_a, "", fake_compare(answer(verdict="FAIL", defects=["inspector button blank vs reference"], kind="missing")),
                reference=ref_a,
            )
            cases.append(("side-by-side drawing defect fails", sbs_fail["result"], "FAIL"))
            cases.append(("side-by-side failure records reference filename", sbs_fail.get("reference"), ref_a.name))

            # 9. Side-by-side style-only difference vs macOS -> PASS
            sbs_style = review_one(
                shot_a, "",
                fake_compare(answer(verdict="PASS", defects=["Harmony titlebar colour differs from macOS"], kind="style")),
                reference=ref_a,
            )
            cases.append(("side-by-side style-only diff vs macOS passes", sbs_style["result"], "PASS"))
            cases.append(("side-by-side style note recorded", len(sbs_style.get("style_notes", [])), 1))

            # 10. Single-image review records reference=None
            single_res = review_one(shot_b, "", lambda _img: answer())
            cases.append(("single-image review records reference=None", single_res.get("reference"), None))
        finally:
            try:
                unreadable_ref.chmod(0o644)
            except OSError:
                pass

    fails = 0
    for label, got, want in cases:
        ok = got == want
        fails += not ok
        print(f"  {'PASS' if ok else 'FAIL'}  RENDER_REVIEW {label}" + ("" if ok else f" (got {got}, want {want})"))
    return 1 if fails else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("images", nargs="*", type=Path)
    ap.add_argument("--expect", action="append", default=[], metavar="NAME.png=TEXT")
    ap.add_argument("--reference", action="append", default=[], metavar="NAME.png=REF.png",
                    help="Explicitly pair IMAGE.png with a macOS reference PNG (repeatable)")
    ap.add_argument("--reference-dir", type=Path, default=None, metavar="DIR",
                    help="Directory of macOS reference PNGs auto-paired by matching filename")
    ap.add_argument("--out", type=Path)
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if not a.images:
        ap.error("no images given")
    if len({p.name for p in a.images}) != len(a.images):
        ap.error("image names must be unique")
    for p in a.images:
        if not p.is_file():
            ap.error(f"no such image: {p}")
    try:
        references = resolve_references(a.images, reference_args=a.reference, reference_dir=a.reference_dir)
    except ReviewError as exc:
        outcome = {"render": "ERROR", "problems": [str(exc)], "images": {}, "controls": {}}
        if a.out:
            a.out.write_text(json.dumps(outcome, indent=2) + "\n", encoding="utf-8")
        report(outcome)
        print(f"RENDER {outcome['render']}")
        return 1
    outcome = review(a.images, dict(e.split("=", 1) for e in a.expect), references=references)
    if a.reference_dir is not None:
        outcome["reference_dir"] = str(a.reference_dir)
    if a.out:
        a.out.write_text(json.dumps(outcome, indent=2) + "\n", encoding="utf-8")
    report(outcome)
    print(f"RENDER {outcome['render']}")
    return 0 if outcome["render"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
