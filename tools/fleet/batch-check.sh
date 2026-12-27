#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# batch-check.sh -- Merge candidate PRs onto origin/main in a temporary worktree
# with a track-style ../build (shared toolchain links + copy-on-write sysroots),
# pre-check each PR (or stacked PR group) for merge conflicts, dual-arch builds
# of changed components, and its own tests (gate-runner-tests.list,
# regress-manifest.txt, and gate scripts; failing with NO TEST FOUND if code
# changed without a test), then run the full desktop gate once (binary-splitting
# only if the desktop gate fails). Saves every step's log and passing evidence
# outside the worktree under ../build/evidence/batch/, and verifies with
# --verify <PR numbers>. Never pushes or merges.
#
# Usage:
#   tools/fleet/batch-check.sh <PR1> [PR2 ...]
#   tools/fleet/batch-check.sh --verify <PR1> [PR2 ...]
set -eu

ROOT=$(git rev-parse --show-toplevel)
MAIN=$(cd "$(git rev-parse --git-common-dir)/.." && pwd -P)
TOP=$(cd "$MAIN/.." && pwd -P)
BUILD="$ROOT/../build"
[ -d "$BUILD" ] || BUILD="$TOP/build"
EVIDENCE_DIR="${EDEN_BATCH_EVIDENCE_DIR:-$BUILD/evidence/batch}"

exec python3 - "$ROOT" "$MAIN" "$TOP" "$EVIDENCE_DIR" "$@" <<'PY'
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time


BMAKE_VARS = (
    "ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS "
    "PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION "
    "LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION "
    "PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH "
    "MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch "
    "XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR "
    "EDEN_SDKROOT_MACOSX RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS "
    "SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
).split()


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


def run_logged(cmd, cwd, env, log_path, shell=False):
    os.makedirs(os.path.dirname(log_path), exist_ok=True)
    with open(log_path, "w", encoding="utf-8") as lf:
        lf.write(f"+ {cmd if shell else ' '.join(cmd)}\n")
        lf.flush()
        r = subprocess.run(
            cmd,
            cwd=cwd,
            env=env,
            shell=shell,
            stdout=lf,
            stderr=subprocess.STDOUT,
        )
    return r.returncode == 0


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


def setup_track_build(main_repo, top_dir, tmp_root, wt):
    """Set up ../build like track.sh: shared toolchain links + CoW sysroot copies."""
    main_build = os.path.join(top_dir, "build")
    tmp_build = os.path.join(tmp_root, "build")
    os.makedirs(os.path.join(tmp_build, "evidence"), exist_ok=True)
    os.makedirs(os.path.join(tmp_build, "gui-gate"), exist_ok=True)

    main_coord = os.path.join(top_dir, "coord")
    tmp_coord = os.path.join(tmp_root, "coord")
    if os.path.isdir(main_coord) and not os.path.exists(tmp_coord):
        os.symlink(main_coord, tmp_coord)
    else:
        os.makedirs(tmp_coord, exist_ok=True)

    if not os.path.isdir(main_build):
        return tmp_build

    # Shared read-only toolchain/host directories (symlinks)
    for d in ("llvm-arm64", "llvm-x86_64", "tools", "denim-tools", "host-tools", "app-corpus", "ccache"):
        src = os.path.join(main_build, d)
        dst = os.path.join(tmp_build, d)
        if os.path.exists(src) and not os.path.exists(dst):
            os.symlink(src, dst)

    # Copy-on-write copies of mutable sysroots, SDKs, and Developer
    for d in ("sysroot-arm64", "sysroot-amd64", "sdk-edenos-arm64", "sdk-edenos-amd64", "Developer"):
        src = os.path.join(main_build, d)
        dst = os.path.join(tmp_build, d)
        if os.path.isdir(src) and not os.path.exists(dst):
            r = subprocess.run(["cp", "-cR", src, dst], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            if r.returncode != 0:
                subprocess.run(["cp", "-R", src, dst], check=True)

    # Copy the real EdenOS amd64 SDK (out/amd64-sdk, same as HB-APPKIT-2-* gates) when present.
    for cand in (
        os.path.join(main_repo, "out", "amd64-sdk"),
        os.path.join(top_dir, "EdenOS", "out", "amd64-sdk"),
    ):
        dst = os.path.join(tmp_build, "amd64-sdk")
        if os.path.isdir(cand) and not os.path.exists(dst):
            r = subprocess.run(["cp", "-cR", cand, dst], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            if r.returncode != 0:
                subprocess.run(["cp", "-R", cand, dst], check=True)
            break

    # Restore file timestamps for unchanged files so gates do not treat fresh checkout as stale
    try:
        def blobs(repo):
            ch = set(
                subprocess.run(
                    ["git", "-C", repo, "diff", "--name-only", "-z"],
                    capture_output=True, text=True, check=True
                ).stdout.split("\0")
            )
            rows = (
                l.split("\t", 1)
                for l in subprocess.run(
                    ["git", "-C", repo, "ls-files", "-s", "-z"],
                    capture_output=True, text=True, check=True
                ).stdout.split("\0")
                if l
            )
            return {p: m for m, p in rows if p not in ch}

        a, b = blobs(main_repo), blobs(wt)
        for p in b:
            if a.get(p) == b[p]:
                try:
                    st = os.lstat(os.path.join(main_repo, p))
                    os.utime(os.path.join(wt, p), ns=(st.st_atime_ns, st.st_mtime_ns), follow_symlinks=False)
                except OSError:
                    pass
    except Exception:
        pass

    return tmp_build


def reset_wt(wt, main_sha):
    git(wt, "merge", "--abort", check=False)
    git(wt, "reset", "--hard", main_sha)
    git(wt, "clean", "-fd")


def merge_unit(wt, unit, pr_shas, log_path):
    os.makedirs(os.path.dirname(log_path), exist_ok=True)
    with open(log_path, "w", encoding="utf-8") as lf:
        for pr in unit:
            lf.write(f"+ git merge --no-edit {pr_shas[pr]} (PR #{pr})\n")
            lf.flush()
            r = subprocess.run(
                ["git", "-C", wt, "merge", "--no-edit", pr_shas[pr]],
                stdout=lf,
                stderr=subprocess.STDOUT,
            )
            if r.returncode != 0:
                git(wt, "merge", "--abort", check=False)
                return False
    return True


def changed_files(wt, main_sha):
    diff = git(wt, "diff", "--name-only", main_sha, "HEAD", check=False)
    return [l.strip() for l in diff.stdout.splitlines() if l.strip()]


def detect_build_targets(wt, files):
    """Map changed source files to component build directories."""
    targets = []
    seen = set()
    for f in files:
        if f.startswith(("Docs/", "tools/", ".github/")) or f.endswith((".md", ".txt")):
            continue
        cur = os.path.dirname(f)
        found = None
        while cur and cur != ".":
            parts = cur.split("/")
            if len(parts) <= 1:
                break
            if os.path.isfile(os.path.join(wt, cur, "Makefile")):
                # Prefer top-level component dir (e.g. Frameworks/AppKit, BSD/usr.bin/foo)
                found = cur
            cur = os.path.dirname(cur)
        if found and found not in seen:
            seen.add(found)
            targets.append(found)
    return targets


def build_arch_targets(wt, tmp_build, arch, targets, env, log_path, jobs=4):
    """Build only the changed component directories for one arch (arm64 or amd64)."""
    if not targets:
        with open(log_path, "w", encoding="utf-8") as lf:
            lf.write(f"No compiled targets changed for {arch}.\n")
        return True

    target_arch = "arm64" if arch == "arm64" else "x86_64"
    triple = "aarch64-apple-darwin" if arch == "arm64" else "x86_64-apple-darwin"
    sysroot = os.path.join(tmp_build, f"sysroot-{arch}")
    tc = os.path.join(
        tmp_build,
        "Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain",
    )
    if arch == "arm64":
        sdk_cands = [
            os.path.join(tmp_build, "Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"),
            os.path.join(tmp_build, "sdk-edenos-arm64"),
        ]
    else:
        sdk_cands = [
            os.path.join(tmp_build, "amd64-sdk"),
            os.path.join(tmp_build, "sdk-edenos-amd64"),
            os.path.join(tmp_build, "Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-x86_64.sdk"),
            os.path.join(tmp_build, "Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-amd64.sdk"),
        ]
    sdk = next((p for p in sdk_cands if os.path.isdir(os.path.join(p, "usr"))), sdk_cands[0])
    obj = os.path.join(tmp_build, f"batch-obj-{arch}")
    tools_dir = os.path.join(obj, "tools")
    os.makedirs(tools_dir, exist_ok=True)
    ccache = shutil.which("ccache") or ""
    ccache_dir = os.path.join(tmp_build, "ccache")

    for tool in ("clang", "clang++"):
        wpath = os.path.join(tools_dir, f"{tool}-{arch}")
        with open(wpath, "w", encoding="utf-8") as wf:
            wf.write(
                "#!/bin/sh\n"
                "unset MACOSX_DEPLOYMENT_TARGET\n"
                f'export CCACHE_DIR="{ccache_dir}"\n'
                f'exec {ccache} "{tc}/usr/bin/{tool}" --target={triple} "$@"\n'
            )
        os.chmod(wpath, 0o755)

    benv = env.copy()
    benv.pop("MACOSX_DEPLOYMENT_TARGET", None)
    benv["PATH"] = f"/opt/homebrew/bin:/usr/local/bin:{benv.get('PATH', '')}"
    benv["CC"] = os.path.join(tools_dir, f"clang-{arch}")
    benv["CXX"] = os.path.join(tools_dir, f"clang++-{arch}")
    benv["MAKEOBJDIRPREFIX"] = obj
    benv["MAKESYSPATH"] = os.path.join(wt, "BSD/share/mk")
    benv["SYSROOT_DIR"] = sysroot
    benv["EDEN_SDKROOT"] = sdk
    benv["RAVYN_SDKROOT"] = sdk
    benv["TARGET_ARCH"] = target_arch
    benv["HOST_CC"] = "/usr/bin/clang"
    benv["HOST_CXX"] = "/usr/bin/clang++"
    benv["CFLAGS"] = "-Wno-incompatible-sysroot"

    # Evaluate top-level Makefile variables for this target_arch
    var_args = []
    for v in BMAKE_VARS:
        r = subprocess.run(
            ["bmake", "SUBDIR=", f"TARGET_ARCH={target_arch}", "-V", v],
            cwd=wt,
            env=benv,
            capture_output=True,
            text=True,
        )
        val = r.stdout.strip()
        if r.returncode == 0 and val:
            var_args.append(f"{v}={val}")
    var_args.extend(
        [
            f"TARGET_ARCH={target_arch}",
            f"SYSROOT_DIR={sysroot}",
            f"EDEN_SDKROOT={sdk}",
            f"RAVYN_SDKROOT={sdk}",
            f"MAKEOBJDIRPREFIX={obj}",
            "HOST_CC=/usr/bin/clang",
            "HOST_CXX=/usr/bin/clang++",
        ]
    )

    # If building AppKit or CoreServices and the copied sysroot's SkyLight.framework
    # is older than HEAD's Frameworks/SkyLight, rebuild SkyLight first (single .c file).
    build_list = list(targets)
    if (
        "Frameworks/SkyLight" not in build_list
        and os.path.isfile(os.path.join(wt, "Frameworks/SkyLight/Makefile"))
        and any(t == "Frameworks/AppKit" or t.startswith("CoreServices/") for t in build_list)
    ):
        sl_bin = os.path.join(
            sysroot, "System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight"
        )
        sl_ct = git(wt, "log", "-1", "--format=%ct", "HEAD", "--", "Frameworks/SkyLight", check=False)
        sl_head_ts = int(sl_ct.stdout.strip()) if sl_ct.returncode == 0 and sl_ct.stdout.strip().isdigit() else 0
        sl_bin_ts = int(os.path.getmtime(sl_bin)) if os.path.isfile(sl_bin) else 0
        if sl_head_ts > sl_bin_ts:
            build_list.insert(0, "Frameworks/SkyLight")

    with open(log_path, "w", encoding="utf-8") as lf:
        for t in build_list:
            tdir = os.path.join(wt, t)
            lf.write(f"=== Building {t} ({arch}) ===\n")
            lf.flush()
            if t == "CoreServices/SystemSettings":
                senv = env.copy()
                for k in ("CC", "CXX", "CFLAGS"):
                    senv.pop(k, None)
                cmd = [
                    "make", "-C", tdir,
                    f"BUILD_ROOT={tmp_build}",
                    f"OUT_DIR={os.path.join(obj, 'system-settings')}",
                    f"stage-{arch}",
                ]
                r = subprocess.run(cmd, cwd=wt, env=senv, stdout=lf, stderr=subprocess.STDOUT)
            elif t == "CoreServices/HarmonyShellUI":
                senv = env.copy()
                for k in ("CC", "CXX", "CFLAGS"):
                    senv.pop(k, None)
                cmd = [
                    "make", "-C", tdir,
                    f"EDEN_ARCH={arch}",
                    f"EDEN_BUILD_DIR={tmp_build}",
                    f"HSUI_SYSROOT={sysroot}",
                    f"HSUI_SDKROOT={sdk}",
                    f"HSUI_OBJ_DIR={os.path.join(obj, 'harmony-shell-ui')}",
                    "install",
                ]
                r = subprocess.run(cmd, cwd=wt, env=senv, stdout=lf, stderr=subprocess.STDOUT)
            else:
                cmd = ["bmake", "-C", tdir, *var_args, f"-j{jobs}", "all"]
                r = subprocess.run(cmd, cwd=wt, env=benv, stdout=lf, stderr=subprocess.STDOUT)
            if r.returncode != 0:
                return False
    return True


def run_build(wt, tmp_build, main_sha, env, log_dir, label):
    custom = os.environ.get("EDEN_BATCH_BUILD_CMD")
    if custom:
        lp = os.path.join(log_dir, f"{label}-build.log")
        ok = run_logged(custom, wt, env, lp, shell=True)
        return ok, (None if ok else lp)
    targets = detect_build_targets(wt, changed_files(wt, main_sha))
    for arch in ("arm64", "amd64"):
        lp = os.path.join(log_dir, f"{label}-build-{arch}.log")
        if not build_arch_targets(wt, tmp_build, arch, targets, env, lp):
            return False, lp
    return True, None


def added_lines_in_file(wt, main_sha, rel_path):
    r = git(wt, "diff", "-U0", main_sha, "HEAD", "--", rel_path, check=False)
    if r.returncode != 0:
        return []
    out = []
    for line in r.stdout.splitlines():
        if line.startswith("+++") or not line.startswith("+"):
            continue
        s = line[1:].strip()
        if not s or s.startswith("#"):
            continue
        out.append(s)
    return out


def is_code_file(path):
    if path.startswith("Docs/") or path.endswith(".md"):
        return False
    return True


def run_tests(wt, main_sha, env, log_dir, label):
    custom = os.environ.get("EDEN_BATCH_TEST_CMD")
    if custom:
        lp = os.path.join(log_dir, f"{label}-tests.log")
        ok = run_logged(custom, wt, env, lp, shell=True)
        return ok, ("PASS" if ok else "tests"), (None if ok else lp)

    files = changed_files(wt, main_sha)
    ran_any = False
    covered_scripts = set()

    # 1. Added/changed entries in tools/tests/lib/gate-runner-tests.list
    gr_lines = added_lines_in_file(wt, main_sha, "tools/tests/lib/gate-runner-tests.list")
    gr_ids = []
    for l in gr_lines:
        parts = [p.strip() for p in l.split("|")]
        if parts and parts[0] and parts[0] not in gr_ids:
            gr_ids.append(parts[0])
    if gr_ids:
        ran_any = True
        lp = os.path.join(log_dir, f"{label}-test-gate-runner.log")
        cmd = ["sh", "tools/tests/lib/gate-runner.sh", "--arch", "arm64", *gr_ids]
        if not run_logged(cmd, wt, env, lp):
            return False, "tests", lp

    # 2. Added/changed entries in tools/tests/regress-manifest.txt
    rm_lines = added_lines_in_file(wt, main_sha, "tools/tests/regress-manifest.txt")
    for l in rm_lines:
        parts = [p.strip() for p in l.split("|")]
        if len(parts) < 4:
            continue
        eid, scope, ecmd = parts[1], parts[2], parts[3]
        for tok in ecmd.split():
            if tok.endswith(".sh"):
                covered_scripts.add(tok)
        arch_arg = "arm64" if scope in ("host", "arm64") else ("amd64" if scope == "amd64" else "both")
        ran_any = True
        safe_id = re.sub(r"[^A-Za-z0-9._-]+", "_", eid)
        lp = os.path.join(log_dir, f"{label}-test-regress-{safe_id}.log")
        cmd = [
            "sh", "tools/tests/eden-regress.sh",
            "--tier", "all",
            "--arch", arch_arg,
            "--only", eid,
            "--log-dir", os.path.join(log_dir, f"{label}-regress-{safe_id}"),
        ]
        if not run_logged(cmd, wt, env, lp):
            return False, "tests", lp

    # 3. Added/changed standalone gate scripts not already run via regress-manifest.txt
    gates = [
        f
        for f in files
        if f.startswith("tools/tests/")
        and (f.endswith("-gate.sh") or f.endswith("_gate.sh"))
        and os.path.basename(f) != "HB-GUI-interact-gate.sh"
        and f not in covered_scripts
        and os.path.isfile(os.path.join(wt, f))
    ]
    for g in gates:
        ran_any = True
        safe_g = re.sub(r"[^A-Za-z0-9._-]+", "_", os.path.basename(g))
        lp = os.path.join(log_dir, f"{label}-test-{safe_g}.log")
        with open(os.path.join(wt, g), "r", encoding="utf-8", errors="ignore") as gf:
            body = gf.read()
        cmd = ["bash", g, "--arch", "arm64"] if "--arch" in body else ["bash", g]
        if not run_logged(cmd, wt, env, lp):
            return False, "tests", lp

    if not ran_any and any(is_code_file(f) for f in files):
        lp = os.path.join(log_dir, f"{label}-tests.log")
        with open(lp, "w", encoding="utf-8") as lf:
            lf.write("NO TEST FOUND: PR changes code but adds/updates no test in gate-runner-tests.list, regress-manifest.txt, or tools/tests/*-gate.sh.\n")
        return False, "NO TEST FOUND", lp

    return True, "PASS", None


def ensure_arm64_kext_current(wt, tmp_build, top_dir, env, log_path):
    """If copied sysroot-arm64's EdenVirtIOHID.kext lags behind HEAD, rebuild it and kernelcache."""
    sysroot = os.path.join(tmp_build, "sysroot-arm64")
    kext_bin = os.path.join(
        sysroot, "System/Library/Extensions/EdenVirtIOHID.kext/Contents/MacOS/EdenVirtIOHID"
    )
    kext_src = os.path.join(wt, "Kernel/Extensions/EdenVirtIOHID")
    if not os.path.isdir(kext_src) or not os.path.isfile(os.path.join(kext_src, "Makefile")):
        return True
    ct = git(wt, "log", "-1", "--format=%ct", "HEAD", "--", "Kernel/Extensions/EdenVirtIOHID", check=False)
    head_ts = int(ct.stdout.strip()) if ct.returncode == 0 and ct.stdout.strip().isdigit() else 0
    bin_ts = int(os.path.getmtime(kext_bin)) if os.path.isfile(kext_bin) else 0
    if bin_ts >= head_ts:
        return True

    main_build = os.path.join(top_dir, "build")
    main_export = os.path.join(main_build, top_dir.lstrip("/"), "EdenOS/Kernel/xnu/EXPORT_HDRS")
    if os.path.isdir(main_export):
        wt_real = os.path.realpath(wt)
        for root_cand in {wt, wt_real}:
            dst_exp = os.path.join(tmp_build, root_cand.lstrip("/"), "Kernel/xnu/EXPORT_HDRS")
            if not os.path.exists(dst_exp):
                os.makedirs(os.path.dirname(dst_exp), exist_ok=True)
                os.symlink(main_export, dst_exp)

    if not build_arch_targets(wt, tmp_build, "arm64", ["Kernel/Extensions/EdenVirtIOHID"], env, log_path, jobs=1):
        return False

    obj = os.path.join(tmp_build, "batch-obj-arm64")
    built_kext = None
    for root, dirs, _files in os.walk(obj):
        if "EdenVirtIOHID.kext" in dirs:
            built_kext = os.path.join(root, "EdenVirtIOHID.kext")
            break
    if not built_kext:
        with open(log_path, "a", encoding="utf-8") as lf:
            lf.write("ERROR: built EdenVirtIOHID.kext not found in obj dir\n")
        return False

    dst_kext = os.path.join(sysroot, "System/Library/Extensions/EdenVirtIOHID.kext")
    shutil.rmtree(dst_kext, ignore_errors=True)
    shutil.copytree(built_kext, dst_kext)

    with open(log_path, "a", encoding="utf-8") as lf:
        lf.write("=== Regenerating kernelcache via tools/tests/B1-kc.sh ===\n")
        lf.flush()
        r = subprocess.run(
            ["sh", os.path.join(wt, "tools/tests/B1-kc.sh"), sysroot],
            cwd=wt,
            env=env,
            stdout=lf,
            stderr=subprocess.STDOUT,
        )
        return r.returncode == 0


def run_desktop_gate(wt, tmp_build, top_dir, env, log_dir, label):
    lp = os.path.join(log_dir, f"{label}-desktop-gate.log")
    custom = os.environ.get("EDEN_BATCH_DESKTOP_GATE_CMD")
    if custom:
        ok = run_logged(custom, wt, env, lp, shell=True)
        return ok, (None if ok else lp)
    kext_lp = os.path.join(log_dir, f"{label}-kext-refresh.log")
    if not ensure_arm64_kext_current(wt, tmp_build, top_dir, env, kext_lp):
        return False, kext_lp
    cmd = ["sh", "tools/tests/HB-GUI-interact-gate.sh", "--arch", "arm64"]
    ok = run_logged(cmd, wt, env, lp)
    return ok, (None if ok else lp)


def unit_tag(units):
    flat = [str(p) for u in units for p in u]
    return "prs-" + "-".join(flat)


def run_batch_units(wt, tmp_build, top_dir, main_sha, units, pr_shas, env, log_dir):
    """Merge units onto main_sha, build both arches, and run desktop gate once."""
    tag = "batch-" + unit_tag(units)
    reset_wt(wt, main_sha)
    mlp = os.path.join(log_dir, f"{tag}-merge.log")
    for unit in units:
        if not merge_unit(wt, unit, pr_shas, mlp):
            return False, "merge-conflict", mlp
    ok_b, blp = run_build(wt, tmp_build, main_sha, env, log_dir, tag)
    if not ok_b:
        return False, "build", blp
    ok_d, dlp = run_desktop_gate(wt, tmp_build, top_dir, env, log_dir, tag)
    if not ok_d:
        return False, "desktop-gate", dlp
    return True, "PASS", None


def split_and_isolate(wt, tmp_build, top_dir, main_sha, units, pr_shas, env, log_dir):
    """Binary split units to find which pass and which fail the desktop gate."""
    ok, reason, lp = run_batch_units(wt, tmp_build, top_dir, main_sha, units, pr_shas, env, log_dir)
    if ok:
        return units, []
    if len(units) == 1:
        return [], [(units[0], reason, lp)]
    mid = len(units) // 2
    left_pass, left_fail = split_and_isolate(wt, tmp_build, top_dir, main_sha, units[:mid], pr_shas, env, log_dir)
    right_pass, right_fail = split_and_isolate(wt, tmp_build, top_dir, main_sha, units[mid:], pr_shas, env, log_dir)
    return left_pass + right_pass, left_fail + right_fail


def save_evidence(evidence_dir, log_dir, main_sha, passed_prs, failed_prs, pr_shas, results):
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
        "log_dir": log_dir,
    }
    out = os.path.join(evidence_dir, f"batch-{ts}-{main_sha[:12]}-{os.getpid()}.json")
    tmp = out + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(rec, f, indent=2, sort_keys=True)
        f.write("\n")
    os.replace(tmp, out)
    return out


def main():
    if len(sys.argv) < 6:
        usage()
    repo = sys.argv[1]
    main_repo = sys.argv[2]
    top_dir = sys.argv[3]
    evidence_dir = sys.argv[4]
    args = sys.argv[5:]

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

    t0 = time.monotonic()
    main_sha, pr_shas, fetched_refs = resolve_refs(repo, prs, no_fetch)
    units = group_stacked_prs(repo, prs, pr_shas)

    ts = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
    log_dir = os.path.join(evidence_dir, f"run-{ts}-{main_sha[:12]}-{os.getpid()}")
    os.makedirs(log_dir, exist_ok=True)

    tmp_root = tempfile.mkdtemp(prefix="eden-batch-check-")
    wt = os.path.join(tmp_root, "EdenOS")

    env = os.environ.copy()
    env["TMPDIR"] = tmp_root
    env["PATH"] = f"/opt/homebrew/bin:/usr/local/bin:{env.get('PATH', '')}"

    results = {}
    fail_logs = {}
    surviving_units = []
    passed_units = []
    evidence_path = None

    try:
        git(repo, "worktree", "add", "--detach", wt, main_sha)
        tmp_build = setup_track_build(main_repo, top_dir, tmp_root, wt)

        # Phase 1: pre-gate each unit individually (merge, build both arches, own tests)
        for unit in units:
            utag = "unit-" + "-".join(str(p) for p in unit)
            reset_wt(wt, main_sha)
            mlp = os.path.join(log_dir, f"{utag}-merge.log")
            if not merge_unit(wt, unit, pr_shas, mlp):
                for pr in unit:
                    results[pr] = "FAIL (merge-conflict)"
                    fail_logs[pr] = mlp
                print(f"Step failed ({utag} merge-conflict): {mlp}", file=sys.stderr)
                continue
            ok_b, blp = run_build(wt, tmp_build, main_sha, env, log_dir, utag)
            if not ok_b:
                for pr in unit:
                    results[pr] = "FAIL (build)"
                    fail_logs[pr] = blp
                print(f"Step failed ({utag} build): {blp}", file=sys.stderr)
                continue
            ok_t, why_t, tlp = run_tests(wt, main_sha, env, log_dir, utag)
            if not ok_t:
                for pr in unit:
                    results[pr] = f"FAIL ({why_t})"
                    fail_logs[pr] = tlp
                print(f"Step failed ({utag} {why_t}): {tlp}", file=sys.stderr)
                continue
            surviving_units.append(unit)

        # Phase 2: combined desktop gate once; binary-split only on failure
        if surviving_units:
            ok, reason, lp = run_batch_units(wt, tmp_build, top_dir, main_sha, surviving_units, pr_shas, env, log_dir)
            if ok:
                passed_units = list(surviving_units)
            elif len(surviving_units) == 1:
                for pr in surviving_units[0]:
                    results[pr] = f"FAIL ({reason})"
                    fail_logs[pr] = lp
                print(f"Step failed ({unit_tag(surviving_units)} {reason}): {lp}", file=sys.stderr)
            else:
                print(f"Combined batch failed ({reason}): {lp}; splitting...", file=sys.stderr)
                mid = len(surviving_units) // 2
                lp_u, lf_u = split_and_isolate(wt, tmp_build, top_dir, main_sha, surviving_units[:mid], pr_shas, env, log_dir)
                rp_u, rf_u = split_and_isolate(wt, tmp_build, top_dir, main_sha, surviving_units[mid:], pr_shas, env, log_dir)
                for unit, why, flp in lf_u + rf_u:
                    for pr in unit:
                        results[pr] = f"FAIL ({why})"
                        fail_logs[pr] = flp
                    print(f"Step failed (unit-{'-'.join(str(p) for p in unit)} {why}): {flp}", file=sys.stderr)
                cand_pass = lp_u + rp_u
                if len(cand_pass) > 1 and len(cand_pass) < len(surviving_units):
                    ok2, why2, lp2 = run_batch_units(wt, tmp_build, top_dir, main_sha, cand_pass, pr_shas, env, log_dir)
                    if ok2:
                        passed_units = cand_pass
                    else:
                        for unit in cand_pass:
                            for pr in unit:
                                results[pr] = f"FAIL ({why2})"
                                fail_logs[pr] = lp2
                        print(f"Step failed (re-verify {why2}): {lp2}", file=sys.stderr)
                else:
                    passed_units = cand_pass

        for unit in passed_units:
            for pr in unit:
                results[pr] = "PASS"

        passed_prs = [pr for unit in passed_units for pr in unit]
        failed_prs = [pr for pr in prs if pr not in passed_prs]
        if passed_prs:
            evidence_path = save_evidence(
                evidence_dir, log_dir, main_sha, passed_prs, failed_prs, pr_shas, results
            )
    finally:
        git(repo, "worktree", "remove", "--force", wt, check=False)
        shutil.rmtree(tmp_root, ignore_errors=True)
        cleanup_refs(repo, fetched_refs)

    elapsed = int(time.monotonic() - t0)
    for pr in prs:
        res = results.get(pr, "FAIL (unknown)")
        if pr in fail_logs and fail_logs[pr]:
            print(f"PR #{pr}: {res} [log: {fail_logs[pr]}]")
        else:
            print(f"PR #{pr}: {res}")
    print(f"Logs saved: {log_dir}")
    if evidence_path:
        print(f"Evidence saved: {evidence_path}")
    print(f"Elapsed: {elapsed}s")
    sys.exit(0 if all(results.get(pr) == "PASS" for pr in prs) else 1)


if __name__ == "__main__":
    main()
PY
