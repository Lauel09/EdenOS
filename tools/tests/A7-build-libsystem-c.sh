#!/bin/bash
# A7: surgically rebuild the two changed libsystem_c sources into the seeded
# libFreeBSD.a, then relink libsystem_c.dylib with the seeded link recipe.
# A full bmake rebuild of libFreeBSD fails because PIC/profiling object targets
# need headers (machine/cpu_capabilities.h, libc-features.h) not staged in a
# private worktree's SDK; the seeded archives already contain those objects.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
LOG=${1:-/tmp/a7-build-c7.log}

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE \
MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
export CC="$TOOLS/clang" CXX="$TOOLS/clang++" LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
unset MACOSX_DEPLOYMENT_TARGET

SRCDIR="$ROOT/Libraries/Libsystem/libsystem_c"
OBJ=$(cd "$SRCDIR" && env -u SUBDIR -u MACOSX_DEPLOYMENT_TARGET bmake -V .OBJDIR 2>/dev/null)
LIBOBJ="$OBJ/libFreeBSD"

# Derive the full compile flags from a known-good seeded compile command.
python3 - "$LOG" "$SRCDIR" "$LIBOBJ" "$TOOLS/clang" <<'PY'
import re, shlex, subprocess, sys
log, srcdir, libobj, clang = sys.argv[1:5]
line = None
for l in open(log, encoding="utf-8", errors="replace"):
    if "basename.c -o basename.pico.o" in l and l.lstrip().startswith("/"):
        line = l.strip(); break
if line is None:
    sys.exit("no reference compile command in " + log)
toks = shlex.split(line)
# Drop the basename-specific flags/output; keep everything through -D__libFreeBSD__
# and the trailing -I objdir; replace the trailing -MD/-MF/-MT and -c/-o group.
keep = []
skip_next = False
for t in toks:
    if skip_next:
        skip_next = False
        continue
    if t in ("-MD", "-MF", "-MT"):
        skip_next = True
        continue
    if t.endswith(".d") or t in ("-fPIC", "-fno-common", "-DPIC"):
        continue
    if t in ("-c", "-o") or t.endswith("basename.c") or t == "basename.pico.o":
        continue
    keep.append(t)
for src, obj in (("locale/FreeBSD/setlocale.c","setlocale.o"),
                 ("locale/FreeBSD/utf8locale.c","utf8locale.o")):
    cmd = keep + ["-c", srcdir + "/" + src, "-o", libobj + "/" + obj]
    print("A7-build-libsystem-c: compiling", src)
    subprocess.run(cmd, check=True)
PY

# Replace the two objects in the seeded archive and relink the umbrella.
cd "$LIBOBJ"
ar r libFreeBSD.a setlocale.o utf8locale.o
ranlib libFreeBSD.a
cd "$SRCDIR"
env -u SUBDIR -u MACOSX_DEPLOYMENT_TARGET bmake -j2 MK_PROFILE=no libsystem_c.dylib
