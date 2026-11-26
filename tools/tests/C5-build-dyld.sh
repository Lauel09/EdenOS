#!/bin/bash
# C5: surgically rebuild libdyld.dylib with the new dyld_introspection.cpp.
# The worktree objdir is keyed by the worktree source path, so a fresh bmake
# would recompile every object (including .s files whose rules omit --sysroot).
# Instead: seed the world-built libdyld.a, compile only the new source with the
# exact world CXXFLAGS, add it to the archive, and relink with the world recipe.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
SEED="$BUILD/Users/ariya/Documents/ravyn-os-test/ravynos/Libraries/dyld"
WOBJ="$BUILD/${ROOT#/}/Libraries/dyld"
# Main tree: SEED and WOBJ are the same objdir and `bmake world` already built
# libdyld from the real Makefile (as B1/B5 helpers, bc7a4f11ae).
if [ "$SEED" = "$WOBJ" ]; then
    echo "C5-build-dyld: main tree, using the bmake world build"; exit 0
fi
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk"
mkdir -p "$WOBJ" "$SDK/usr/include/mach-o" "$BUILD/sysroot/usr/lib/system"

# Export the top-level bmake variables and generate a dry-run recipe log so the
# compile step below can reuse world's exact CXXFLAGS.
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE \
MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
cd "$ROOT"
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
export CC="$TOOLS/clang" CXX="$TOOLS/clang++" LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
unset MACOSX_DEPLOYMENT_TARGET || true
(cd "$ROOT/Libraries/dyld" && env -u SUBDIR bmake -n -j2 all SUBDIR=) \
    > "$ROOT/out/C5-recipe.log" 2>&1 || true

# The introspection SPI header is tracked SDK source; keep the private SDK copy
# current before compiling the probe against it.
cp -f "$ROOT/Developer/ravynOS.sdk/usr/include/mach-o/dyld_introspection.h" \
      "$SDK/usr/include/mach-o/dyld_introspection.h"

cp -f "$SEED/libdyld.a" "$WOBJ/libdyld.a"

python3 - "$ROOT" "$BUILD" "$RT" "$WOBJ" "$HERE/../.." <<'PY'
import glob, os, re, shlex, subprocess, sys
root, build, rt, wobj, _ = sys.argv[1:6]
src = root + "/Libraries/dyld/src/dyld_introspection.cpp"

def xform(t):
    t = t.replace(rt + "/build/", build + "/")
    t = t.replace(rt + "/ravynos/", root + "/")
    return t

# 1) compile the new source with the exact world CXXFLAGS (from our own bmake
#    log, which already carries the worktree source path).
clog = os.environ.get("C5_COMPILE_LOG", root + "/out/C5-recipe.log")
line = None
for l in open(clog, encoding="utf-8", errors="replace"):
    if ("ClosureFileSystemPhysical.cpp" in l and " -c " in l and
            " -pg " not in l and l.lstrip().startswith("{")):
        line = l.strip(); break
if line is None:
    sys.exit("C5-build-dyld: no CXX compile recipe in " + clog)
line = re.sub(r"^\d+-", "", line)
if line.startswith("{ "):
    line = line[2:]
if line.endswith("; }"):
    line = line[:-3]
toks = shlex.split(line)
out = []
skip = False
for t in toks:
    if skip:
        skip = False
        continue
    if t in ("-c",):
        continue
    if t in ("-o", "-MF", "-MT"):
        skip = True
        continue
    if t.endswith(".cpp") or t.endswith(".c"):
        continue
    out.append(t)
out += ["-c", src, "-o", "dyld_introspection.o"]
print("C5-build-dyld: compiling dyld_introspection.cpp")
subprocess.run(out, cwd=wobj, check=True)

# 2) relink with the world recipe, using the seeded archive + new object.
ar = "/usr/bin/ar"
subprocess.run([ar, "-r", wobj + "/libdyld.a", wobj + "/dyld_introspection.o"], check=True)

link = None
for log in sorted(glob.glob(rt + "/build-BSD-*.log")):
    for l in open(log, encoding="utf-8", errors="replace"):
        if "-o libdyld.dylib" in l and "-force_load,libdyld.a" in l:
            link = l.strip(); break
    if link: break
if link is None:
    sys.exit("C5-build-dyld: no libdyld link recipe in " + rt + "/build-BSD-*.log")
link = re.sub(r"^\d+-", "", link)
lt = [xform(t) for t in shlex.split(link)]
print("C5-build-dyld: relinking libdyld.dylib")
subprocess.run(lt, cwd=wobj, check=True)
PY

cp -f "$WOBJ/libdyld.dylib" "$SDK/usr/lib/system/"
cp -f "$WOBJ/libdyld.dylib" "$BUILD/sysroot/usr/lib/system/"
cp -f "$WOBJ/libdyld.a" "$SDK/usr/lib/system/"
cp -f "$WOBJ/libdyld.a" "$BUILD/sysroot/usr/lib/system/"
echo "C5-build-dyld: OK"
