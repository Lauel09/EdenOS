#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# batch-check.sh -- Merge candidate PRs onto origin/main in a temporary worktree,
# pre-check each PR (or stacked PR group) for merge conflicts, arm64+amd64 builds,
# and its own tests, then run the full desktop gate once (binary-splitting only if
# the desktop gate fails). Saves passing evidence outside the worktree under
# ../build/evidence/batch/ and verifies it with --verify <PR numbers>.
# Never pushes or merges.
#
# Usage:
#   tools/fleet/batch-check.sh <PR1> [PR2 ...]
#   tools/fleet/batch-check.sh --verify <PR1> [PR2 ...]
set -eu

ROOT=$(git rev-parse --show-toplevel)
BUILD="$ROOT/../build"
[ -d "$BUILD" ] || BUILD="$(cd "$(git rev-parse --git-common-dir)/.." && pwd -P)/../build"
EVIDENCE_DIR="${EDEN_BATCH_EVIDENCE_DIR:-$BUILD/evidence/batch}"

exec python3 - "$ROOT" "$EVIDENCE_DIR" "$@" <<'PY'
import glob
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time


def run(cmd, cwd=None, check=True, capture=True, env=None):
    return subprocess.run(
        cmd,
        cwd=cwd,
        check=check,
        text=True,
        stdout=subprocess.PIPE if capture else None,
        stderr=subprocess.PIPE if capture else None,
        env=env,
    )


def git(repo, *args, check=True):
    return run(["git", "-C", repo, *args], check=check)


def usage():
    print(
        "Usage:\n"
        "  tools/fleet/batch-check.sh <PR1> [PR2 ...]\n"
        "  tools/fleet/batch-check.sh --verify <PR1> [PR2 ...]",
        file=sys.stderr,
    )
    sys.exit(2)


def resolve_refs(repo, prs, no_fetch):
    fetched_refs = []
    if not no_fetch:
        r = git(repo, "fetch", "--no-tags", "origin", "main", check=False)
        if r.returncode != 0:
            raise RuntimeError(f"failed to fetch origin/main: {r.stderr.strip()}")
        for pr in prs:
            ref = f"refs/batch-check/pr-{pr}"
            r = git(repo, "fetch", "--no-tags", "origin", f"pull/{pr}/head:{ref}", check=False)
            if r.returncode != 0:
                raise RuntimeError(f"failed to fetch PR #{pr}: {r.stderr.strip()}")
            fetched_refs.append(ref)

    main_r = git(repo, "rev-parse", "--verify", "origin/main", check=False)
    if main_r.returncode != 0:
        raise RuntimeError("cannot resolve origin/main")
    main_sha = main_r.stdout.strip()

    pr_shas = {}
    for pr in prs:
        sha = None
        for cand in (f"refs/batch-check/pr-{pr}", f"refs/pull/{pr}/head"):
            r = git(repo, "rev-parse", "--verify", cand, check=False)
            if r.returncode == 0:
                sha = r.stdout.strip()
                break
        if not sha:
            raise RuntimeError(f"cannot resolve head SHA for PR #{pr}")
        pr_shas[pr] = sha
    return main_sha, pr_shas, fetched_refs


def cleanup_refs(repo, refs):
    for ref in refs:
        git(repo, "update-ref", "-d", ref, check=False)


def verify_mode(repo, evidence_dir, prs, no_fetch):
    main_sha, pr_shas, fetched_refs = resolve_refs(repo, prs, no_fetch)
    try:
        want_set = set(prs)
        files = sorted(
            glob.glob(os.path.join(evidence_dir, "*.json")),
            key=os.path.getmtime,
            reverse=True,
        )
        if not files:
            print(f"VERIFY FAIL: no batch evidence found in {evidence_dir}", file=sys.stderr)
            return 1

        reasons = []
        for path in files:
            try:
                with open(path, "r", encoding="utf-8") as f:
                    rec = json.load(f)
            except Exception:
                continue
            if rec.get("status") != "PASS":
                continue
            passed = set(int(x) for x in rec.get("passed_prs", []))
            if passed != want_set:
                continue
            if rec.get("main_sha") != main_sha:
                reasons.append(
                    f"{os.path.basename(path)}: origin/main changed "
                    f"({rec.get('main_sha', '')[:12]} -> {main_sha[:12]})"
                )
                continue
            rec_prs = rec.get("prs", {})
            stale = []
            for pr in prs:
                old = rec_prs.get(str(pr))
                if old != pr_shas[pr]:
                    stale.append(f"#{pr} ({str(old)[:12]} -> {pr_shas[pr][:12]})")
            if stale:
                reasons.append(f"{os.path.basename(path)}: PR head changed: {', '.join(stale)}")
                continue
            print(
                f"VERIFY PASS: PRs {sorted(want_set)} match {os.path.basename(path)} "
                f"(origin/main {main_sha[:12]})"
            )
            return 0

        if reasons:
            print(f"VERIFY FAIL: {reasons[0]}", file=sys.stderr)
        else:
            print(
                f"VERIFY FAIL: no passing batch record covers exact PR set {sorted(want_set)}",
                file=sys.stderr,
            )
        return 1
    finally:
        cleanup_refs(repo, fetched_refs)


def group_stacked_prs(repo, prs, pr_shas):
    """Group stacked PRs into connected components ordered base-first."""
    ancestors = {p: set() for p in prs}
    undirected = {p: set() for p in prs}
    for i, a in enumerate(prs):
        for b in prs[i + 1 :]:
            ra = git(repo, "merge-base", "--is-ancestor", pr_shas[a], pr_shas[b], check=False)
            rb = git(repo, "merge-base", "--is-ancestor", pr_shas[b], pr_shas[a], check=False)
            if ra.returncode == 0 and rb.returncode != 0:
                ancestors[b].add(a)
                undirected[a].add(b)
                undirected[b].add(a)
            elif rb.returncode == 0 and ra.returncode != 0:
                ancestors[a].add(b)
                undirected[a].add(b)
                undirected[b].add(a)
            elif ra.returncode == 0 and rb.returncode == 0:
                # Identical tips; keep together in input order.
                ancestors[b].add(a)
                undirected[a].add(b)
                undirected[b].add(a)

    seen = set()
    units = []
    for p in prs:
        if p in seen:
            continue
        comp = []
        stack = [p]
        seen.add(p)
        while stack:
            cur = stack.pop()
            comp.append(cur)
            for nxt in undirected[cur]:
                if nxt not in seen:
                    seen.add(nxt)
                    stack.append(nxt)
        # Topological sort within component (base PRs first, ties broken by input order)
        idx = {x: i for i, x in enumerate(prs)}
        ordered = []
        rem = set(comp)
        while rem:
            ready = sorted(
                [x for x in rem if not (ancestors[x] & rem)],
                key=lambda x: idx[x],
            )
            if not ready:
                ready = [min(rem, key=lambda x: idx[x])]
            for x in ready:
                ordered.append(x)
                rem.remove(x)
        units.append(ordered)
    return units


def reset_wt(wt, main_sha):
    git(wt, "merge", "--abort", check=False)
    git(wt, "reset", "--hard", main_sha)
    git(wt, "clean", "-fd")


def merge_unit(wt, unit, pr_shas):
    for pr in unit:
        r = git(wt, "merge", "--no-edit", pr_shas[pr], check=False)
        if r.returncode != 0:
            git(wt, "merge", "--abort", check=False)
            return False
    return True


def run_shell(cmd, cwd, env):
    r = subprocess.run(["sh", "-c", cmd], cwd=cwd, env=env)
    return r.returncode == 0


def default_build(wt, env):
    for arch in ("arm64", "x86_64"):
        r = subprocess.run(
            ["sh", "tools/macbuild.sh", "--target-arch", arch],
            cwd=wt,
            env=env,
        )
        if r.returncode != 0:
            return False
    return True


def default_pr_tests(wt, main_sha, env):
    diff = git(wt, "diff", "--name-only", main_sha, "HEAD", check=False)
    files = [l.strip() for l in diff.stdout.splitlines() if l.strip()]
    gates = [
        f
        for f in files
        if f.startswith("tools/tests/")
        and f.endswith("-gate.sh")
        and os.path.basename(f) != "HB-GUI-interact-gate.sh"
        and os.path.isfile(os.path.join(wt, f))
    ]
    for g in gates:
        r = subprocess.run(["bash", g], cwd=wt, env=env)
        if r.returncode != 0:
            return False
    return True


def run_build(wt, env):
    custom = os.environ.get("EDEN_BATCH_BUILD_CMD")
    if custom:
        return run_shell(custom, wt, env)
    return default_build(wt, env)


def run_tests(wt, main_sha, env):
    custom = os.environ.get("EDEN_BATCH_TEST_CMD")
    if custom:
        return run_shell(custom, wt, env)
    return default_pr_tests(wt, main_sha, env)


def run_desktop_gate(wt, env):
    custom = os.environ.get("EDEN_BATCH_DESKTOP_GATE_CMD")
    if custom:
        return run_shell(custom, wt, env)
    r = subprocess.run(
        ["sh", "tools/tests/HB-GUI-interact-gate.sh", "--arch", "arm64"],
        cwd=wt,
        env=env,
    )
    return r.returncode == 0


def run_batch_units(wt, main_sha, units, pr_shas, env):
    """Merge units onto main_sha, build both arches, and run desktop gate once."""
    reset_wt(wt, main_sha)
    for unit in units:
        if not merge_unit(wt, unit, pr_shas):
            return False, "merge-conflict"
    if not run_build(wt, env):
        return False, "build"
    if not run_desktop_gate(wt, env):
        return False, "desktop-gate"
    return True, "PASS"


def split_and_isolate(wt, main_sha, units, pr_shas, env):
    """Binary split units to find which pass and which fail the desktop gate."""
    ok, reason = run_batch_units(wt, main_sha, units, pr_shas, env)
    if ok:
        return units, []
    if len(units) == 1:
        return [], [(units[0], reason)]
    mid = len(units) // 2
    left_pass, left_fail = split_and_isolate(wt, main_sha, units[:mid], pr_shas, env)
    right_pass, right_fail = split_and_isolate(wt, main_sha, units[mid:], pr_shas, env)
    return left_pass + right_pass, left_fail + right_fail


def save_evidence(evidence_dir, main_sha, passed_prs, failed_prs, pr_shas, results):
    os.makedirs(evidence_dir, exist_ok=True)
    ts = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
    rec = {
        "status": "PASS",
        "timestamp": ts,
        "main_sha": main_sha,
        "passed_prs": passed_prs,
        "failed_prs": failed_prs,
        "prs": {str(p): pr_shas[p] for p in passed_prs},
        "results": {str(k): v for k, v in results.items()},
    }
    out = os.path.join(evidence_dir, f"batch-{ts}-{main_sha[:12]}-{os.getpid()}.json")
    tmp = out + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(rec, f, indent=2, sort_keys=True)
        f.write("\n")
    os.replace(tmp, out)
    return out


def main():
    if len(sys.argv) < 4:
        usage()
    repo = sys.argv[1]
    evidence_dir = sys.argv[2]
    args = sys.argv[3:]

    verify = False
    if args and args[0] == "--verify":
        verify = True
        args = args[1:]
    if not args:
        usage()

    prs = []
    seen = set()
    for a in args:
        if not a.isdigit():
            print(f"Invalid PR number: {a}", file=sys.stderr)
            sys.exit(2)
        n = int(a)
        if n not in seen:
            seen.add(n)
            prs.append(n)

    no_fetch = os.environ.get("EDEN_BATCH_NO_FETCH", "0") == "1"
    if verify:
        sys.exit(verify_mode(repo, evidence_dir, prs, no_fetch))

    main_sha, pr_shas, fetched_refs = resolve_refs(repo, prs, no_fetch)
    units = group_stacked_prs(repo, prs, pr_shas)

    tmp_root = tempfile.mkdtemp(prefix="eden-batch-check-")
    wt = os.path.join(tmp_root, "EdenOS")
    tmp_build = os.path.join(tmp_root, "build")
    os.makedirs(tmp_build, exist_ok=True)

    env = os.environ.copy()
    env["TMPDIR"] = tmp_root

    results = {}
    surviving_units = []
    passed_units = []
    evidence_path = None

    try:
        git(repo, "worktree", "add", "--detach", wt, main_sha)

        # Phase 1: pre-gate each unit individually (merge, build, own tests)
        for unit in units:
            reset_wt(wt, main_sha)
            if not merge_unit(wt, unit, pr_shas):
                for pr in unit:
                    results[pr] = "FAIL (merge-conflict)"
                continue
            if not run_build(wt, env):
                for pr in unit:
                    results[pr] = "FAIL (build)"
                continue
            if not run_tests(wt, main_sha, env):
                for pr in unit:
                    results[pr] = "FAIL (tests)"
                continue
            surviving_units.append(unit)

        # Phase 2: combined desktop gate once; binary-split only on failure
        if surviving_units:
            ok, reason = run_batch_units(wt, main_sha, surviving_units, pr_shas, env)
            if ok:
                passed_units = list(surviving_units)
            elif len(surviving_units) == 1:
                for pr in surviving_units[0]:
                    results[pr] = f"FAIL ({reason})"
            else:
                mid = len(surviving_units) // 2
                lp, lf = split_and_isolate(wt, main_sha, surviving_units[:mid], pr_shas, env)
                rp, rf = split_and_isolate(wt, main_sha, surviving_units[mid:], pr_shas, env)
                for unit, why in lf + rf:
                    for pr in unit:
                        results[pr] = f"FAIL ({why})"
                cand_pass = lp + rp
                if len(cand_pass) > 1 and len(cand_pass) < len(surviving_units):
                    # Re-verify the combined passing subset so evidence covers the exact merged set
                    ok2, why2 = run_batch_units(wt, main_sha, cand_pass, pr_shas, env)
                    if ok2:
                        passed_units = cand_pass
                    else:
                        for unit in cand_pass:
                            for pr in unit:
                                results[pr] = f"FAIL ({why2})"
                else:
                    passed_units = cand_pass

        for unit in passed_units:
            for pr in unit:
                results[pr] = "PASS"

        passed_prs = [pr for unit in passed_units for pr in unit]
        failed_prs = [pr for pr in prs if pr not in passed_prs]
        if passed_prs:
            evidence_path = save_evidence(
                evidence_dir, main_sha, passed_prs, failed_prs, pr_shas, results
            )
    finally:
        git(repo, "worktree", "remove", "--force", wt, check=False)
        shutil.rmtree(tmp_root, ignore_errors=True)
        cleanup_refs(repo, fetched_refs)

    for pr in prs:
        print(f"PR #{pr}: {results.get(pr, 'FAIL (unknown)')}")
    if evidence_path:
        print(f"Evidence saved: {evidence_path}")
    sys.exit(0 if all(results.get(pr) == "PASS" for pr in prs) else 1)


if __name__ == "__main__":
    main()
PY
