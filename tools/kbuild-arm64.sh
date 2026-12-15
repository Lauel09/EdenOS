#!/bin/sh
# Arm64 XNU kernel-only build (lane A1). Arm64 counterpart of tools/kbuild-safe.sh:
# same gmake xnu invocation, but TARGET_CONFIGS=RELEASE ARM64 QEMU_VIRT, all outputs
# under out/arm64-* with the install landing in ../build/sysroot-arm64 (the x86_64
# ../build/sysroot and its SDK are never written).
#
# Run via: bmake -f tools/kbuild-safe.mk karm64   (needs the top Makefile env:
# REPO/BUILD are set there; TARGET_ARCH=arm64 is passed by the mk target)
# or directly: REPO=$PWD BUILD=$PWD/../build sh tools/kbuild-arm64.sh
#
# Env overrides: KERNEL_CONFIG (RELEASE), MACHINE_CONFIG (QEMU_VIRT; BCM2837 = old default).
# See Docs/arm64/A1.md for the MACHINE_CONFIG choice and known blockers.
set -ex
: "${REPO:?}" "${BUILD:?}"
# bmake exports MACOSX_DEPLOYMENT_TARGET=10.15; clang then errors "conflicting
# deployment targets" on plain -arch arm64 assembles. All mins below are explicit.
unset MACOSX_DEPLOYMENT_TARGET
KERNEL_CONFIG=${KERNEL_CONFIG:-RELEASE}
MACHINE_CONFIG=${MACHINE_CONFIG:-QEMU_VIRT}
TC=${BUILD}/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
if [ -d "${BUILD}/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/include" ]; then
  SRCSDK=${BUILD}/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
else
  SRCSDK=${BUILD}/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
fi
SDK=${REPO}/out/arm64-sdk
OBJ=${REPO}/out/arm64-xnu
SYSROOT_ARM64=${SYSROOT_ARM64:-${BUILD}/sysroot-arm64}
export RAVYN_SDKROOT=${SDK}

# Optional ccache wrapper for XNU C/C++ compiles (never wraps the linker).
_XNU_CC=${TC}/usr/bin/clang
_XNU_CXX=${TC}/usr/bin/clang++
if [ "${EDEN_NO_CCACHE:-0}" != "1" ]; then
  _CCACHE=$(command -v ccache 2>/dev/null || true)
  [ -z "$_CCACHE" ] && [ -x /opt/homebrew/bin/ccache ] && _CCACHE=/opt/homebrew/bin/ccache
  if [ -n "$_CCACHE" ]; then
    export CCACHE_DIR=${CCACHE_DIR:-${BUILD}/ccache}
    export CCACHE_BASEDIR=${CCACHE_BASEDIR:-$(dirname "${REPO}")}
    export CCACHE_SLOPPINESS=${CCACHE_SLOPPINESS:-time_macros,include_file_mtime,pch_defines}
    mkdir -p "${OBJ}/tools" "${CCACHE_DIR}"
    printf '#!/bin/sh\nexec "%s" "%s/usr/bin/clang" "$@"\n' "$_CCACHE" "$TC" > "${OBJ}/tools/clang"
    printf '#!/bin/sh\nexec "%s" "%s/usr/bin/clang++" "$@"\n' "$_CCACHE" "$TC" > "${OBJ}/tools/clang++"
    chmod +x "${OBJ}/tools/clang" "${OBJ}/tools/clang++"
    _XNU_CC=${OBJ}/tools/clang
    _XNU_CXX=${OBJ}/tools/clang++
  fi
fi

# Staged SDK: copy of the x86_64 ravynOS.sdk (headers/tools tree). installhdrs
# below re-points machine/ at arm64; the x86 SDK itself is left untouched.
if [ ! -d "${SDK}/usr/include" ]; then
  mkdir -p "${SDK}"
  cp -a "${SRCSDK}/." "${SDK}/"
fi
mkdir -p ${SDK}/usr/lib ${SDK}/usr/local/lib/kernel ${OBJ}
# CLT clang runtimes are fat (x86_64+arm64+arm64e): stage the arm64 slices as-is.
cp -f /Library/Developer/CommandLineTools/usr/lib/clang/17/lib/darwin/libclang_rt.osx.a \
  ${SDK}/usr/lib/libclang_rt.osx.a
cp -f /Library/Developer/CommandLineTools/usr/lib/clang/17/lib/darwin/libclang_rt.cc_kext.a \
  ${SDK}/usr/local/lib/kernel/libcc_kext.a

export PATH="${TC}/usr/bin:${PATH}"
GMAKE="SHELL=/bin/bash gmake -C ${REPO}/Kernel/xnu LOGCOLORS=y${JOBS:+ MAKEJOBS=--jobs=${JOBS}} PLATFORM=MacOSX BUILD_LTO=0 BUILD_WERROR=0 DO_CTFMERGE=0 SDKVERSION=10.15 SRCROOT=${REPO}/Kernel/xnu MIGCOM=${TC}/usr/libexec/migcom MIG=${TC}/usr/bin/mig IIG=${TC}/usr/bin/iig CC=${_XNU_CC} CXX=${_XNU_CXX} UNIFDEF=${TC}/usr/bin/unifdef CTFCONVERT=${TC}/usr/bin/ctfconvert CTFMERGE=${TC}/usr/bin/ctfmerge CTFINSERT=${TC}/usr/bin/ctfinsert AR=${TC}/usr/bin/ar NM=${TC}/usr/bin/nm NMEDIT=${TC}/usr/bin/nmedit DSYMUTIL=${TC}/usr/bin/dsymutil LIPO=${TC}/usr/bin/lipo STRIP=${TC}/usr/bin/strip AS=${TC}/usr/bin/as AVAILABILITY_PL=${SDK}/usr/local/libexec/availability.pl AVAILABILITY_PL_PATH=${SDK}/usr/local/libexec/availability.pl XCRUN=env\\ DEVELOPER_DIR=${BUILD}/Developer\\ ${TC}/usr/bin/xcrun SDKROOT=macosx HOST_OS_VERSION=10.15 VERBOSE=YES DEVELOPER_DIR=/Library/Developer/CommandLineTools HOST_SDKROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk HOST_SDKROOT_RESOLVED=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk HOST_FLEX=flex HOST_BISON=bison HOST_GM4=m4 HOST_CODESIGN_ALLOCATE=/bin/true LIBTOOL=${TC}/usr/bin/libtool KERNEL_CONFIGS=${KERNEL_CONFIG} ARCH_CONFIGS=ARM64 MACHINE_CONFIGS=${MACHINE_CONFIG} HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ HOST_LD="

# If OBJ was reused across relocated/deleted worktrees, purge generated Makefiles/deps
# pointing at a missing SRCROOT so config regenerates clean paths.
_OLD_MK="${OBJ}/${KERNEL_CONFIG}_ARM64_${MACHINE_CONFIG}/bsd/${KERNEL_CONFIG}/Makefile"
if [ -f "${_OLD_MK}" ] && ! grep -qF "${REPO}/Kernel/xnu" "${_OLD_MK}" 2>/dev/null; then
  find "${OBJ}" \( -name 'Makefile*' -o -name 'config.*' -o -name '*.d' -o -name '*.cpd' \) -delete
fi

# Headers first: the staged SDK copy still has x86_64 machine headers, and the
# kernel libs below include <pexpert/arm64/board_config.h> from it.
eval ${GMAKE} OBJROOT=${OBJ} DSTROOT=${SDK} SYMROOT=${OBJ}/sym BUILD_STATIC_LINK=1 installhdrs

# Stage Libsystem private pthread headers (qos.h, qos_private.h, priority_private.h)
# into the arm64 kernel SDK so pthread.kext builds cleanly without external KDK shims.
for _PTH_DST in \
    "${SDK}/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders/pthread" \
    "${SDK}/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders/pthread"; do
  mkdir -p "${_PTH_DST}"
  cp -f "${REPO}"/Libraries/Libsystem/private/pthread/*.h "${_PTH_DST}/"
done

VEN=${REPO}/Libraries/Libsystem/libdispatch/src/firehose
# arm64 libfirehose_kernel: Libraries/libfirehose_kernel/hack.s is x86_64-only
# (#error Unsupported platform), so generate its arm64 equivalent here instead
# of editing Libraries/ (not A1-owned). firehose_buffer.c is __arm64__-aware.
cat > ${OBJ}/hack-arm64.s <<'EOF'
.text
.globl ___ulock_wait
___ulock_wait = _ulock_wait
.globl ___ulock_wake
___ulock_wake = _ulock_wake
.globl ___cxa_atexit
___cxa_atexit:
	mov	x0, #0
	ret
.globl _OSSpinLockTry
_OSSpinLockTry:
	mov	w2, #1
1:	ldaxr	w1, [x0]
	cmp	w1, #0
	b.ne	2f
	stlxr	w1, w2, [x0]
	cbnz	w1, 1b
	mov	w0, #1
	ret
2:	mov	w0, #0
	ret
.globl _OSSpinLockLock
_OSSpinLockLock:
	mov	w2, #1
1:	ldaxr	w1, [x0]
	cmp	w1, #0
	b.ne	1b
	stlxr	w1, w2, [x0]
	cbnz	w1, 1b
	ret
.globl _OSSpinLockUnlock
_OSSpinLockUnlock:
	mov	w1, #0
	stlr	w1, [x0]
	ret
EOF
# Embedded arm64 has APPLE_KEXT_VTABLE_PADDING=0 (CONFIG_EMBEDDED), so the
# 28 _RESERVED vtable slots in generic Private.exports do not exist and are
# defined by no TU, but all-kpi.exp and Private.symbolset (both generated
# from the union exports) require them. Emit inert ret stubs so both steps
# link; they occupy no vtable slot on this config. List taken from the
# exports file itself, not hand-maintained.
grep -h "_RESERVED" ${REPO}/Kernel/xnu/config/Private.exports | while read -r sym; do
  printf '.globl %s\n%s:\n\tret\n' "${sym}" "${sym}" >> ${OBJ}/hack-arm64.s
done
${TC}/usr/bin/clang -arch arm64 --sysroot=${SDK} -mkernel -mmacos-version-min=10.15 \
  -DARM64_BOARD_CONFIG_${MACHINE_CONFIG} \
  -DKERNEL=1 -DDISPATCH_USE_DTRACE=0 \
  -DOS_ATOMIC_CONFIG_MEMORY_ORDER_DEPENDENCY=1 -DOS_ATOMIC_CONFIG_STARVATION_FREE_ONLY=0 \
  -I${REPO}/Kernel/xnu/osfmk -I${REPO}/Kernel/xnu/libkern \
  -I${REPO}/Kernel/xnu/libkern/firehose -I${REPO}/Kernel/xnu/bsd \
  -I${REPO}/Libraries/Libsystem/private \
  -I${SDK_SOURCE_DIR:-${REPO}/Developer/ravynOS.sdk}/usr/include \
  -I${SDK}/usr/local/include -I${SDK}/usr/local/include/kernel \
  -Wno-packed -Wno-sign-conversion -Wno-implicit-function-declaration -Wno-cast-align \
  -c -o ${OBJ}/firehose_buffer.o ${VEN}/firehose_buffer.c
${TC}/usr/bin/clang -arch arm64 -c -o ${OBJ}/hack.o ${OBJ}/hack-arm64.s
${TC}/usr/bin/libtool -static -o ${SDK}/usr/local/lib/kernel/libfirehose_kernel.a \
  -no_warning_for_no_symbols ${OBJ}/firehose_buffer.o ${OBJ}/hack.o

# Arm64 libclang_rt.profile_osx (freestanding subset; see
# Libraries/libclang_rt_profile/Makefile for why the userspace archive cannot
# be linked into the kernel). Built here for the same reason as above.
PROF=${REPO}/Developer/Default.xctoolchain/llvm/compiler-rt
for f in InstrProfiling InstrProfilingBuffer InstrProfilingPlatformDarwin \
    InstrProfilingWriter InstrProfilingInternal InstrProfilingVersionVar; do
  ${TC}/usr/bin/clang -arch arm64 --sysroot=${SDK} -DKERNEL_USE=1 -DVISIBILITY_HIDDEN \
    -I${PROF}/lib/profile -I${PROF}/include -mmacos-version-min=10.15 -mkernel \
    -fPIC -O3 -fvisibility=hidden -fomit-frame-pointer -Wall \
    -Wno-unused-command-line-argument -Wno-incompatible-sysroot \
    -c -o ${OBJ}/${f}.o ${PROF}/lib/profile/${f}.c
done
${TC}/usr/bin/libtool -static -o ${SDK}/usr/local/lib/kernel/libclang_rt.profile_osx.a \
  ${OBJ}/InstrProfiling.o ${OBJ}/InstrProfilingBuffer.o ${OBJ}/InstrProfilingPlatformDarwin.o \
  ${OBJ}/InstrProfilingWriter.o ${OBJ}/InstrProfilingInternal.o ${OBJ}/InstrProfilingVersionVar.o

# DriverKit iig.cpp: pre-generated in-tree; the arm64 build expects them under
# iokit/RELEASE/DriverKit/ (as in the x86_64 objdir) but installhdrs stages
# them one level up. Copy them where the compile rules look.
rm -f ${OBJ}/${KERNEL_CONFIG}_ARM64_${MACHINE_CONFIG}/osfmk/RELEASE/assym.s
# Force all-kpi.exp regen + kernel relink: a stale filtered .exp (build12
# experiment) would make the _RESERVED stubs private and break symbolsets.
MC_LC=$(printf %s "${MACHINE_CONFIG}" | tr A-Z a-z)
rm -f ${OBJ}/${KERNEL_CONFIG}_ARM64_${MACHINE_CONFIG}/all-kpi.exp \
  ${OBJ}/${KERNEL_CONFIG}_ARM64_${MACHINE_CONFIG}/kernel.release.${MC_LC}.unstripped \
  ${OBJ}/${KERNEL_CONFIG}_ARM64_${MACHINE_CONFIG}/kernel.release.${MC_LC} \
  ${OBJ}/${KERNEL_CONFIG}_ARM64_${MACHINE_CONFIG}/allsymbols
DKDIR=${OBJ}/${KERNEL_CONFIG}_ARM64_${MACHINE_CONFIG}/iokit/RELEASE/DriverKit
mkdir -p ${DKDIR}
cp -f ${REPO}/Kernel/xnu/iokit/DriverKit/*.iig.cpp ${DKDIR}/ 2>/dev/null || true

eval ${GMAKE} OBJROOT=${OBJ} DSTROOT=${SDK} SYMROOT=${OBJ}/sym BUILD_STATIC_LINK=1 \
  LD=\"${TC}/usr/bin/clang\ --ld-path=${TC}/usr/bin/ld64\" MACHINE=aarch64 all install

mkdir -p ${SYSROOT_ARM64}/System/Library/Kernels ${SYSROOT_ARM64}/System/Library/Extensions \
  ${SDK}/System/Library/Kernels ${SDK}/System/Library/Extensions
cp -Rf ${OBJ}/sym/kernel.release.${MC_LC}.dSYM ${SYSROOT_ARM64}/System/Library/Kernels/
cp -f ${OBJ}/sym/kernel.release.${MC_LC} ${SYSROOT_ARM64}/System/Library/Kernels/kernel
cp -Rf ${OBJ}/sym/System.kext ${SYSROOT_ARM64}/System/Library/Extensions/
cp -Rf ${OBJ}/sym/kernel.release.${MC_LC}.dSYM ${SDK}/System/Library/Kernels/
cp -f ${OBJ}/sym/kernel.release.${MC_LC} ${SDK}/System/Library/Kernels/kernel
cp -Rf ${OBJ}/sym/System.kext ${SDK}/System/Library/Extensions/
file ${SYSROOT_ARM64}/System/Library/Kernels/kernel
