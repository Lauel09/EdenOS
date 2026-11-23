#!/bin/bash
# B5: surgically rebuild confstr.o + add darwin/dirhelper.o to the seeded
# libBase.a, then relink libsystem_c.dylib into the private sysroot.  A full
# bmake of libsystem_c in a worktree needs headers not staged there; the
# seeded objects/archives (keyed by the main-tree source path) are reused.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
# Main tree (coord/ beside it): `bmake world` already built this from the
# real Makefiles; the surgical worktree rebuild below would only fight it.
if [ -d "$ROOT/../coord" ]; then
    echo "B5-build-libsystem-c: main tree, using the bmake world build"; exit 0
fi
BUILD=$ROOT/../build
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk

# Seeded objdir is keyed by the MAIN tree source path.
SEED=$(CDPATH= cd -- "$BUILD/Users/ariya/Documents/ravyn-os-test/ravynos/Libraries/Libsystem/libsystem_c" && pwd)
LIBBASE=$SEED/libBase
ARCHIVE=$LIBBASE/libBase.a
[ -f "$ARCHIVE" ] || { echo "B5-build: no seeded $ARCHIVE" >&2; exit 2; }

# Reference compile flags: a known-good libsystem_c compile command from the
# sprint-6 archive.  All A7-worktree paths are rewritten to this worktree.
REF_LOG=${1:-$RT/coord/logs/A7.log}
python3 - "$REF_LOG" "$ROOT" "$LIBBASE" "$TOOLS/clang" <<'PY'
import re, shlex, subprocess, sys
log, root, libbase, clang = sys.argv[1:5]
line = None
for l in open(log, encoding="utf-8", errors="replace"):
    if "basename.c -o basename.pico.o" in l:
        line = l.strip(); break
if line is None:
    sys.exit("no reference compile command in " + log)
# The log is an agent transcript; a captured grep line may start with "NN-".
line = re.sub(r"^\d+-", "", line)
line = line.replace("/wt/A7/", "/wt/B5/")
toks = shlex.split(line)
toks[0] = clang
keep = []
skip = False
for t in toks:
    if skip:
        skip = False
        continue
    if t in ("-MD", "-MF", "-MT", "-c", "-o"):
        skip = True
        continue
    if t.endswith(".d") or t in ("-fPIC", "-fno-common", "-DPIC"):
        continue
    if t == "-D__libFreeBSD__" or t.endswith("/libFreeBSD"):
        continue
    if t.endswith("basename.c") or t == "basename.pico.o":
        continue
    keep.append(t)
# confstr's own build flags (Libc/gen/confstr.c in libBase).
keep += ["-DLIBC_ALIAS_CONFSTR",
         "-include" + root + "/Libraries/Libsystem/libsystem_c/include/sys/cdefs.h"]

def compile(src, obj):
    cmd = keep + ["-c", src, "-o", obj]
    print("B5-build: compiling", src, "->", obj)
    subprocess.run(cmd, check=True)

compile(root + "/Libraries/Libsystem/libsystem_c/gen/confstr.c",
        libbase + "/gen/confstr.o")
compile(root + "/Libraries/Libsystem/libsystem_c/darwin/dirhelper.c",
        libbase + "/darwin/dirhelper.o")
PY

cd "$LIBBASE"
ar r libBase.a gen/confstr.o darwin/dirhelper.o
ranlib libBase.a

# Relink libsystem_c.dylib using the exact seeded link recipe, rewritten to
# this worktree's toolchain/sysroot and to the seeded (main-keyed) archives.
python3 - "$RT/coord/logs/A7.log" "$ROOT" "$BUILD" "$SEED" "$TOOLS" <<'PY'
import re, shlex, subprocess, sys
log, root, build, seed, tools = sys.argv[1:6]
line = None
for l in open(log, encoding="utf-8", errors="replace"):
    if " -o libsystem_c.dylib " in l:
        line = l.strip(); break
if line is None:
    sys.exit("no libsystem_c link command in " + log)
toks = shlex.split(line)
MARK = "/wt/B5/ravynos/"

def fixpath(path):
    """Map a worktree-keyed path back to either this worktree's source tree
    (recipe files) or this build's main-tree-keyed seeded objdir (archives)."""
    if MARK not in path:
        return path
    suffix = path.split(MARK, 1)[1]
    libsystem_c = "Libraries/Libsystem/libsystem_c/"
    # Archives and the generated interposable/unexport lists live in the
    # seeded objdir; alias.list / Libc.order are checked-in source files.
    generated = (path.endswith(".a") or
                 (path.endswith(".list") and "xcodescripts/" not in suffix))
    if suffix.startswith(libsystem_c) and generated:
        return seed + "/" + suffix[len(libsystem_c):]
    return root + "/" + suffix

out = []
for t in toks:
    t = t.replace("/wt/A7/", "/wt/B5/")
    m = re.match(r"^(-Wl,[^,]+,)(/.*)$", t)
    if m:
        out.append(m.group(1) + fixpath(m.group(2)))
    elif t.startswith("/"):
        out.append(fixpath(t))
    else:
        out.append(t)
print("B5-build: relinking libsystem_c.dylib")
subprocess.run(out, cwd=seed, check=True)
PY

cp -f "$SEED/libsystem_c.dylib" "$BUILD/sysroot/usr/lib/system/"
cp -f "$SEED/libsystem_c.dylib" "$SDK/usr/lib/system/"
echo "B5-build: OK"
