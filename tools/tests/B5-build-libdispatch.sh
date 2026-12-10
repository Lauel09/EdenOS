#!/bin/bash
# B5: recompile the two libdispatch sources whose public/ABI symbols ravyn's
# -fvisibility=hidden build had hidden, then relink libdispatch.dylib.  The
# seeded objects/objdir (keyed by the main-tree source path) are reused.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
# Main tree (coord/ beside it): `bmake world` already built this from the
# real Makefiles; the surgical worktree rebuild below would only fight it.
if [ -d "$ROOT/../coord" ]; then
    echo "B5-build-libdispatch: main tree, using the bmake world build"; exit 0
fi
BUILD=$ROOT/../build
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
SEED=$(CDPATH= cd -- "$BUILD/Users/ariya/Documents/ravyn-os-test/ravynos/Libraries/Libsystem/libdispatch" && pwd)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk

python3 - "$RT/coord/logs/s5-world.log" "$ROOT" "$BUILD" "$RT" "$SEED" <<'PY'
import shlex, subprocess, sys
log, root, build, rt, seed = sys.argv[1:6]

def xform(t):
    t = t.replace(rt + "/build/", build + "/")
    t = t.replace(rt + "/ravynos/", root + "/")
    return t

for src, obj in (("src/voucher.c", "voucher.o"), ("src/data.c", "data.o")):
    line = None
    for l in open(log, encoding="utf-8", errors="replace"):
        needle = "/libdispatch/" + src + " -o " + obj
        if needle in l:
            line = l.strip(); break
    if line is None:
        sys.exit("no compile command for " + src + " in " + log)
    import re
    line = re.sub(r"^\d+-", "", line)
    toks = [xform(x) for x in shlex.split(line)]
    # Replace -c/-o operand pair with worktree source and seeded objdir output.
    out = []
    skip = False
    for t in toks:
        if skip:
            skip = False
            continue
        if t in ("-c", "-o"):
            skip = True
            continue
        if t.endswith(src):
            out.append(root + "/Libraries/Libsystem/libdispatch/" + src)
        else:
            out.append(t)
    # The seeded objdir carries generated/MIG and BlocksRuntime headers that
    # a worktree-keyed include path cannot see.
    out += ["-I" + seed, "-I" + seed + "/BlocksRuntime",
            "-c", root + "/Libraries/Libsystem/libdispatch/" + src,
            "-o", seed + "/" + obj]
    print("B5-build-dispatch: compiling", src)
    subprocess.run(out, check=True)
PY

# Relink using the exact seeded recipe (relative .o names => cwd = objdir).
python3 - "$RT/world-dry.log" "$ROOT" "$BUILD" "$RT" "$SEED" <<'PY'
import re, shlex, subprocess, sys
log, root, build, rt, seed = sys.argv[1:6]
line = None
for l in open(log, encoding="utf-8", errors="replace"):
    if "-o " + rt + "/build/Users/" in l and "libdispatch.dylib" in l:
        line = l.strip(); break
if line is None:
    sys.exit("no libdispatch link command in " + log)
line = re.sub(r"^\d+-", "", line)
toks = []
for t in shlex.split(line):
    t = t.replace(rt + "/build/", build + "/")
    t = t.replace(rt + "/ravynos/", root + "/")
    toks.append(t)
# The output dylib goes to the seeded (main-keyed) objdir, which contains all
# the relative .o files; set -o last so the generic transform cannot rewrite it.
for i, t in enumerate(toks):
    if t == "-o" and i + 1 < len(toks):
        toks[i + 1] = seed + "/libdispatch.dylib"
        break
print("B5-build-dispatch: relinking libdispatch.dylib")
subprocess.run(toks, cwd=seed, check=True)
PY

cp -f "$SEED/libdispatch.dylib" "$BUILD/sysroot/usr/lib/system/"
cp -f "$SEED/libdispatch.dylib" "$SDK/usr/lib/system/"
echo "B5-build-dispatch: OK"
