#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Print the non-system dylib closure of Mach-O roots, keeping literal install-name paths
# (a dependency named /opt/homebrew/opt/x/lib/y.dylib is staged at that exact path).
import os
import subprocess
import sys


def deps(path):
    out = subprocess.run(["otool", "-L", path], capture_output=True, text=True, check=True).stdout
    return [l.strip().split(" (compatibility")[0] for l in out.splitlines()[1:] if l.strip()]


def rpaths(path):
    out = subprocess.run(["otool", "-l", path], capture_output=True, text=True, check=True).stdout
    lines = out.splitlines()
    found = []
    for i, line in enumerate(lines):
        if "cmd LC_RPATH" in line:
            for j in range(i, min(i + 4, len(lines))):
                s = lines[j].strip()
                if s.startswith("path "):
                    found.append(s.split()[1])
                    break
    return found


def resolve(loader, dep):
    if dep.startswith("@rpath/"):
        rest = dep[len("@rpath/"):]
        for r in rpaths(loader):
            r = r.replace("@loader_path", os.path.dirname(loader))
            r = r.replace("@executable_path", os.path.dirname(loader))
            cand = os.path.join(r, rest)
            if os.path.exists(cand):
                return cand
        raise SystemExit("unresolved %s from %s rpaths=%s" % (dep, loader, rpaths(loader)))
    if dep.startswith("@loader_path/"):
        cand = os.path.join(os.path.dirname(loader), dep[len("@loader_path/"):])
        if os.path.exists(cand):
            return cand
        raise SystemExit("unresolved %s from %s" % (dep, loader))
    return dep


def closure(roots):
    seen = {}
    queue = list(roots)
    while queue:
        path = queue.pop()
        if path in seen:
            continue
        seen[path] = True
        for dep in deps(path):
            if dep.startswith("/usr/lib/") or dep.startswith("/System/"):
                continue
            resolved = resolve(path, dep)
            if resolved not in seen:
                queue.append(resolved)
    return sorted(seen)


if __name__ == "__main__":
    for path in closure(sys.argv[1:]):
        print(os.path.normpath(path))
