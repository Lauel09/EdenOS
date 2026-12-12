#!/usr/bin/env python3
"""For each libdyld export that Apple's libdyld does not have (out/C7
audit), list which other sysroot libraries export it too. A symbol with no
other provider must not be hidden. Writes out/C7/libdyld-extras-coverage.txt."""
import os
import re
import subprocess

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
SYSROOT = os.path.join(REPO, "../build/sysroot-arm64")
LIBDYLD = os.path.join(SYSROOT, "usr/lib/system/libdyld.dylib")
AUDIT = os.path.join(REPO, "out/C7/libdyld-exports-missing.txt")
OUT = os.path.join(REPO, "out/C7/libdyld-extras-coverage.txt")


def exports(path):
    out = subprocess.run(["dyld_info", "-exports", path], capture_output=True, text=True)
    syms = set()
    for line in out.stdout.splitlines():
        m = re.match(r"\s+0x[0-9A-Fa-f]+\s+(\S+)$", line)
        if m and m.group(1).startswith("_"):
            syms.add(m.group(1))
    return syms


def main():
    extras = []
    section = None
    for line in open(AUDIT):
        line = line.strip()
        if line.startswith("=="):
            section = line
            continue
        if section and "extra in guest" in section and line and not line.startswith("=="):
            extras.append(line)
    providers = {s: [] for s in extras}
    libs = []
    for root, _dirs, files in os.walk(os.path.join(SYSROOT, "usr/lib")):
        for f in files:
            if f.endswith(".dylib"):
                libs.append(os.path.join(root, f))
    for lib in libs:
        if os.path.abspath(lib) == os.path.abspath(LIBDYLD):
            continue
        ex = exports(lib)
        rel = os.path.relpath(lib, SYSROOT)
        for s in extras:
            if s in ex:
                providers[s].append(rel)
    lines = ["libdyld extra-export coverage (do not hide symbols with 0 providers)"]
    lines.append("scanned %d dylibs under sysroot usr/lib" % len(libs))
    unprovided = [s for s in extras if not providers[s]]
    lines.append("extras=%d with-a-provider=%d no-provider=%d"
                 % (len(extras), len(extras) - len(unprovided), len(unprovided)))
    lines.append("")
    lines.append("== no provider outside libdyld (must stay exported) ==")
    lines.extend(unprovided)
    lines.append("")
    lines.append("== provided elsewhere ==")
    for s in extras:
        if providers[s]:
            lines.append("%s: %s" % (s, " ".join(sorted(providers[s])[:4])))
    open(OUT, "w").write("\n".join(lines) + "\n")
    print("wrote %s: no-provider=%d" % (OUT, len(unprovided)))


if __name__ == "__main__":
    main()
