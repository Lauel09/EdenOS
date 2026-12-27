#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Report frameworks in a sysroot that were built from older source than the checkout.

A record beside the sysroot keeps, for each framework, which source contents its
binary was built from. A binary is outdated when its source contents changed and
the binary did not. Committing already-built code does not make it outdated.

A framework seen for the first time has no record. It is then outdated if a source
file edited since the last commit, or a commit more than an hour old, is newer than it.

Exit status: 0 current, 1 outdated frameworks found, 2 the check could not run.
"""
import argparse
import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path

TREES = ("Frameworks", "PrivateFrameworks")
IGNORED = (".md", ".txt")
COMMIT_GRACE_S = 3600


def git(repo, *args):
    run = subprocess.run(("git", "-C", str(repo)) + args, capture_output=True)
    if run.returncode != 0:
        print("framework_freshness: git failed: " + run.stderr.decode(errors="replace").strip(), file=sys.stderr)
        sys.exit(2)
    return run.stdout.decode(errors="surrogateescape")


def framework_of(path):
    parts = path.split("/")
    return "/".join(parts[:2]) if len(parts) > 2 and not path.endswith(IGNORED) else None


def source_state(repo):
    """{framework: (content hash, newest mtime of a file that differs from HEAD)}"""
    files = {}
    for entry in git(repo, "ls-files", "-s", "-z", "--", *TREES).split("\0"):
        if entry:
            meta, path = entry.split("\t", 1)
            files[path] = meta.split()[1]
    edited = {}
    changed = git(repo, "diff", "--name-only", "--no-renames", "-z", "HEAD", "--", *TREES).split("\0")
    new = git(repo, "ls-files", "--others", "--exclude-standard", "-z", "--", *TREES).split("\0")
    # An untracked build product (a copied .framework, a stamp file) is not source.
    new = [p for p in new if ".framework/" not in p and not os.path.basename(p).startswith(".")]
    for path in filter(None, changed + new):
        full = repo / path
        if full.is_file():
            data = full.read_bytes()
            files[path] = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
            edited[path] = full.stat().st_mtime
        else:
            files.pop(path, None)
    digests, newest = {}, {}
    for path in sorted(files):
        name = framework_of(path)
        if name:
            line = f"{path}\0{files[path]}\n".encode(errors="surrogateescape")
            digests.setdefault(name, hashlib.sha256()).update(line)
            newest[name] = max(newest.get(name, 0), edited.get(path, 0))
    return {name: (digest.hexdigest(), newest[name]) for name, digest in digests.items()}


def newest_commits(repo):
    """{framework: time of the newest commit that changed it}"""
    out, when = {}, 0
    for line in git(repo, "log", "--no-merges", "--since=60.days", "--format=@%ct", "--name-only", "--", *TREES).splitlines():
        if line.startswith("@"):
            when = int(line[1:])
        elif line and framework_of(line):
            out.setdefault(framework_of(line), when)
    return out


def check(repo, sysroot, record_path):
    try:
        record = json.loads(record_path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        record = {}
    commits = None
    outdated, checked = [], 0
    for name, (digest, edited) in sorted(source_state(repo).items()):
        tree, base = name.split("/")
        binary = sysroot / "System/Library" / tree / f"{base}.framework" / base
        if not binary.is_file():
            continue
        checked += 1
        built = binary.stat().st_mtime
        old = record.get(name)
        if old and old["built"] == built:
            if old["source"] != digest:
                outdated.append((name, "source changed since this build"))
            continue
        if edited > built:
            outdated.append((name, "an edited source file is newer than the build"))
            continue
        if not old:
            commits = newest_commits(repo) if commits is None else commits
            hours = (commits.get(name, 0) - built) / 3600
            if hours * 3600 > COMMIT_GRACE_S:
                outdated.append((name, f"newest commit is {hours:.0f} h newer than the build"))
                continue
        record[name] = {"built": built, "source": digest}
    temporary = record_path.with_name(f"{record_path.name}.{os.getpid()}")
    temporary.write_text(json.dumps(record, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    os.replace(temporary, record_path)
    return checked, outdated


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--repo", type=Path, required=True)
    parser.add_argument("--sysroot", type=Path, required=True)
    parser.add_argument("--record", type=Path, help="default: <sysroot>.framework-sources.json")
    args = parser.parse_args()
    if not args.sysroot.is_dir():
        print(f"framework_freshness: no sysroot at {args.sysroot}", file=sys.stderr)
        return 2
    record = args.record or args.sysroot.with_name(args.sysroot.name + ".framework-sources.json")
    checked, outdated = check(args.repo, args.sysroot, record)
    if not checked:
        print("framework_freshness: no framework binaries found", file=sys.stderr)
        return 2
    for name, reason in outdated:
        print(f"OUTDATED {name}: {reason}")
    print(f"FRAMEWORKS checked={checked} outdated={len(outdated)}")
    return 1 if outdated else 0


if __name__ == "__main__":
    sys.exit(main())
