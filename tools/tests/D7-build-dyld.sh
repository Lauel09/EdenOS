#!/bin/bash
# C5: surgically rebuild libdyld.dylib with the new macho_utils.cpp.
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
    echo "D7-build-dyld: main tree, using the bmake world build"; exit 0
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
src = root + "/Libraries/dyld/src/macho_utils.cpp"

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
    sys.exit("D7-build-dyld: no CXX compile recipe in " + clog)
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
out += ["-c", src, "-o", "macho_utils.o"]
print("D7-build-dyld: compiling macho_utils.cpp")
subprocess.run(out, cwd=wobj, check=True)

# 2) relink with the world recipe, using the seeded archive + new object.
ar = "/usr/bin/ar"
subprocess.run([ar, "-r", wobj + "/libdyld.a", wobj + "/macho_utils.o"], check=True)

tools = os.environ["TOOLS"]
sdk   = os.environ["RAVYN_SDKROOT"]
arch  = os.environ["CpuArch"]
minos = os.environ["MACOS_VERSION_MIN"]
ld    = os.environ.get("LD", tools + "/ld64")
crlib = sdk + "/usr/lib/system/libCrashReporterClient.a"
lt = [tools + "/clang", "-o", "libdyld.dylib", "-Wl,-force_load,libdyld.a",
      "--target=" + arch + "-apple-darwin", "--sysroot=" + sdk,
      "-L" + sdk + "/usr/lib/system", "-L" + sdk + "/usr/lib",
      "-Wl,-no_inits", "-Wl,-no_warn_unused_dylibs",
      "-fuse-ld=" + ld, "-shared", "-umbrella", "System",
      "-Wl,-unexported_symbol,__ZNSt3*", "-mmacos-version-min=" + minos,
      "-Wl,-install_name,/usr/lib/system/libdyld.dylib",
      "-Wl,-current_version,732.2",
      "-Wl,-upward-lsystem_platform", "-Wl,-upward-lsystem_malloc",
      "-Wl,-upward-lsystem_c", "-Wl,-upward-lsystem_pthread",
      "-Wl,-upward-lxpc", "-Wl,-upward-lc++",
      "-Wl,-upward-lsystem_blocks", "-Wl,-upward-lsystem_kernel",
      "-Wl,-upward-ldispatch", "-Wl,-upward-lcompiler_rt", crlib]
print("D7-build-dyld: relinking libdyld.dylib")
subprocess.run(lt, cwd=wobj, check=True)
PY

cp -f "$WOBJ/libdyld.dylib" "$SDK/usr/lib/system/"
cp -f "$WOBJ/libdyld.dylib" "$BUILD/sysroot/usr/lib/system/"
cp -f "$WOBJ/libdyld.a" "$SDK/usr/lib/system/"
cp -f "$WOBJ/libdyld.a" "$BUILD/sysroot/usr/lib/system/"
echo "D7-build-dyld: OK"
