#!/usr/bin/python3
# SPDX-License-Identifier: MPL-2.0
"""Fetch the pinned real-app corpus (apps.json) and list what EdenOS lacks to load each app.

  app_scoreboard.py fetch [--app ID]
  app_scoreboard.py audit [--app ID] [--arch arm64|amd64] [--sysroot DIR]
  app_scoreboard.py check-board [--board FILE]   # does every counted app have the evidence?
  app_scoreboard.py user-check --app ID --result PASS|FAIL
      # the user's own answer after looking at the screenshots of the last run

The audit is static: 0 gaps means dyld should bind every library and symbol, NOT that the
app works. Launch, job and soak results need a live run (Docs/fleet/APP-SCOREBOARD.md).
Every Mach-O in the bundle is audited, so dlopen'd plug-ins and helper apps count too.
"""
import argparse
import collections
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import audit_real_apps as ara  # noqa: E402
from stage_real_apps import extract_app_from_dmg  # noqa: E402



def default_build():
    """../build beside this checkout, or the main checkout's for a worktree that has none."""
    own = HERE.parents[3] / "build"
    if own.is_dir():
        return own
    git = subprocess.run(["git", "-C", str(HERE), "rev-parse", "--git-common-dir"],
                         stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True)
    shared = (HERE / git.stdout.strip()).resolve().parents[1] / "build" if git.returncode == 0 else own
    return shared if shared.is_dir() else own


BUILD = Path(os.environ.get("BUILD") or default_build())
CACHE = BUILD / "app-corpus"
MACHO_MAGIC = {b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf"}


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def fetch(app):
    dest = CACHE / "apps" / app["id"] / app["app"]
    stamp = dest.parent / "sha256"
    if dest.is_dir() and stamp.is_file() and stamp.read_text().strip() == app["sha256"]:
        return "cached"
    archive = CACHE / "dl" / (app["id"] + (".zip" if app["url"].endswith(".zip") else ".dmg"))
    archive.parent.mkdir(parents=True, exist_ok=True)
    if not archive.is_file() or sha256(archive) != app["sha256"]:
        part = archive.with_suffix(".part")
        subprocess.run(["curl", "-fsSL", "--retry", "3", "--connect-timeout", "20", "-C", "-", "-o", str(part), app["url"]], check=True)
        got = sha256(part)
        if got != app["sha256"]:
            part.unlink()
            raise RuntimeError(f"sha256 mismatch: {got}")
        part.replace(archive)
    dest.parent.mkdir(parents=True, exist_ok=True)
    if archive.suffix == ".dmg":
        extract_app_from_dmg(archive, app["app"], dest)
    else:
        with tempfile.TemporaryDirectory(dir=str(CACHE)) as tmp:
            subprocess.run(["/usr/bin/ditto", "-x", "-k", str(archive), tmp], check=True)
            found = sorted(Path(tmp).rglob(app["app"]), key=lambda p: len(p.parts))
            if not found:
                raise RuntimeError("no .app in archive")
            if dest.exists():
                shutil.rmtree(dest)
            shutil.move(str(found[0]), str(dest))
    stamp.write_text(app["sha256"] + "\n")
    return "fetched"


def machos(bundle):
    for p in sorted(bundle.rglob("*")):
        if p.is_file() and not p.is_symlink():
            with open(p, "rb") as f:
                if f.read(4) in MACHO_MAGIC:
                    yield p


def audit(app, slice_arch, sysroot, index):
    bundle = CACHE / "apps" / app["id"] / app["app"]
    if not bundle.is_dir():
        return {"id": app["id"], "error": "not fetched"}
    main_dir = bundle / "Contents" / "MacOS"
    main_rpaths = []
    for p in main_dir.iterdir():
        if p.is_file():
            main_rpaths += [r.replace("@loader_path", str(main_dir)) for r in
                            ara.parse_load_commands(p, slice_arch)["rpaths"]]
    libs, syms, imports, n, skipped = collections.defaultdict(set), collections.defaultdict(set), 0, 0, 0
    for p in machos(bundle):
        # A helper app resolves @executable_path against its own MacOS directory.
        owner = next((q for q in p.parents if q.name == "MacOS" and q.parent.name == "Contents"), main_dir)
        res = ara.audit_macho_binary(p, owner, sysroot, slice_arch, index, extra_rpaths=main_rpaths)
        rel = str(p.relative_to(bundle))
        if "error" in res:
            skipped += 1
            continue
        n += 1
        imports += res["total_imports"]
        for d in res["missing_dylibs"] + [m["dylib"] for m in res["arch_mismatch_dylibs"]]:
            libs[d].add(rel)
        for fw, names in res["missing_symbols_by_framework"].items():
            if "flat-namespace" not in fw:  # bound at run time by the host program (add-ons, Python modules)
                syms[fw].update(names)
    missing = sum(map(len, syms.values()))
    if n == 0:
        return {"id": app["id"], "error": f"no {slice_arch} Mach-O found"}
    return {"id": app["id"], "version": app["version"], "binaries": n, "other_arch_skipped": skipped,
            "imports": imports,
            "missing_libs": {k: sorted(v) for k, v in sorted(libs.items())},
            "missing_symbols": missing,
            "missing_by_library": {k: sorted(v) for k, v in sorted(syms.items())}}


STEPS = ("Launch", "Job", "Soak", "Render")
MIN_SOAK_S = 600


def check_board(text, evidence):
    """Problems on the scoreboard page. An app counts only when all four steps say PASS and
    app-score-<id>/result.json from one run says the same."""
    problems, counted, seen = [], 0, set()
    score = re.search(r"\*\*Score: (\d+) / (\d+)\*\*", text)
    rows = [[c.strip() for c in ln.strip().strip("|").split(" | ")] for ln in text.splitlines()
            if re.match(r"\| *(#|\d+) *\|", ln)]
    if not score:
        return ["no '**Score: N / M**' line"]
    if not rows or rows[0][0] != "#" or any(s not in rows[0] for s in STEPS):
        return [f"the table needs the columns {', '.join(STEPS)}"]
    header = rows[0]
    for row in rows[1:]:
        name = re.search(r"`([a-z0-9-]+)`", row[1])
        if len(row) != len(header) or not name:
            problems.append(f"cannot read row {row[0]}: {len(row)} cells, expected {len(header)}")
            continue
        app = name.group(1)
        seen.add(app)
        if not all(row[header.index(s)].startswith("PASS") for s in STEPS):
            continue
        counted += 1
        path = Path(evidence) / f"app-score-{app}" / "result.json"
        try:
            result = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, ValueError) as e:
            problems.append(f"{app}: no usable evidence ({e})")
            continue
        wrong = [f"{s.lower()}={result.get(s.lower())}" for s in STEPS if result.get(s.lower()) != "PASS"]
        if result.get("app_id") != app:
            wrong.append(f"app_id={result.get('app_id')}")
        if int(result.get("soak_s") or 0) < MIN_SOAK_S:
            wrong.append(f"soak_s={result.get('soak_s')} (needs {MIN_SOAK_S})")
        if wrong:
            problems.append(f"{app}: the page says PASS but {path} says {', '.join(wrong)}")
    if (int(score.group(1)), int(score.group(2))) != (counted, len(seen)):
        problems.append(f"the page says {score.group(1)} / {score.group(2)}, but {counted} of {len(seen)} rows pass every step")
    return problems


def user_check(app, answer, evidence):
    """Record what the user saw in the screenshots of the last run. A new run resets it."""
    path = Path(evidence) / f"app-score-{app}" / "result.json"
    result = json.loads(path.read_text(encoding="utf-8"))
    if result.get("app_id") != app:
        raise ValueError(f"{path} belongs to {result.get('app_id')}")
    if result.get("render") not in ("AWAITING_USER_CHECK", "PASS", "FAIL"):
        raise ValueError(f"{path} has no screenshots to judge (render={result.get('render')})")
    result["render"] = answer
    path.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    return path


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=["fetch", "audit", "check-board", "user-check"])
    ap.add_argument("--board", type=Path, default=HERE.parents[2] / "Docs/fleet/APP-SCOREBOARD.md")
    ap.add_argument("--app")
    ap.add_argument("--result", choices=["PASS", "FAIL"])
    ap.add_argument("--arch", choices=["arm64", "amd64"], default="arm64")
    ap.add_argument("--sysroot", type=Path)
    a = ap.parse_args()
    if a.cmd == "check-board":
        problems = check_board(a.board.read_text(encoding="utf-8"), BUILD / "evidence")
        for p in problems:
            print(f"SCOREBOARD: {p}")
        return 1 if problems else 0
    if a.cmd == "user-check":
        if not a.app or not a.result:
            ap.error("user-check needs --app and --result")
        try:
            print(f"{a.app}: render={a.result} saved in {user_check(a.app, a.result, BUILD / 'evidence')}")
        except (OSError, ValueError) as e:
            print(f"{a.app}: not saved: {e}")
            return 1
        return 0
    apps = [x for x in json.loads((HERE / "apps.json").read_text())["apps"] if a.app in (None, x["id"])]
    if not apps:
        ap.error(f"unknown app {a.app}")
    bad = 0
    if a.cmd == "fetch":
        for x in apps:
            try:
                print(f"{x['id']}: {fetch(x)}", flush=True)
            except Exception as e:
                bad += 1
                print(f"{x['id']}: FAIL {e}", flush=True)
        return 1 if bad else 0
    slice_arch = "arm64" if a.arch == "arm64" else "x86_64"
    sysroot = a.sysroot or BUILD / f"sysroot-{a.arch}"
    index = ara.SysrootExportIndex(sysroot, slice_arch)
    out = CACHE / f"audit-{a.arch}"
    out.mkdir(parents=True, exist_ok=True)
    for x in apps:
        r = audit(x, slice_arch, sysroot, index)
        (out / f"{x['id']}.json").write_text(json.dumps(r, indent=1) + "\n")
        if "error" in r:
            bad += 1
            print(f"{x['id']}: ERROR {r['error']}", flush=True)
            continue
        bad += bool(r["missing_libs"] or r["missing_symbols"])
        top = sorted(r["missing_by_library"].items(), key=lambda kv: -len(kv[1]))[:6]
        print(f"{x['id']}: binaries={r['binaries']} imports={r['imports']} "
              f"missing_libs={len(r['missing_libs'])} missing_symbols={r['missing_symbols']} "
              + " ".join(f"{k}:{len(v)}" for k, v in top), flush=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
