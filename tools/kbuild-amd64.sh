#!/bin/sh
# x86_64 (amd64) XNU kernel-only build (strictly isolated from arm64).
# Outputs stay under out/amd64-* and ../build/sysroot-amd64; never touches
# ravynOS-arm64.sdk or ../build/sysroot-arm64*.
set -ex
: "${REPO:=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)}"
: "${BUILD:=$(CDPATH= cd -- "${REPO}/../build" && pwd)}"
unset MACOSX_DEPLOYMENT_TARGET
KERNEL_CONFIG=${KERNEL_CONFIG:-RELEASE}
TC=${BUILD}/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
if [ -d "${BUILD}/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk/usr/include" ]; then
  SRCSDK=${BUILD}/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
elif [ -d "${BUILD}/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-amd64.sdk/usr/include" ]; then
  SRCSDK=${BUILD}/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-amd64.sdk
else
  SRCSDK=${BUILD}/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
fi
SDK=${REPO}/out/amd64-sdk
OBJ=${REPO}/out/amd64-xnu
SYSROOT_AMD64=${SYSROOT_AMD64:-${BUILD}/sysroot-amd64}
export EDEN_SDKROOT=${SDK}

# Probe Homebrew prefix portably (Apple Silicon, Intel macOS, or custom prefix).
_BREW_PREFIX=""
if command -v brew >/dev/null 2>&1; then
  _BREW_PREFIX=$(brew --prefix 2>/dev/null || true)
elif [ -x /opt/homebrew/bin/brew ]; then # probe
  _BREW_PREFIX=$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)
elif [ -x /usr/local/bin/brew ]; then # probe
  _BREW_PREFIX=$(/usr/local/bin/brew --prefix 2>/dev/null || true)
fi

# Optional ccache wrapper for XNU C/C++ compiles (never wraps the linker).
_XNU_CC=${TC}/usr/bin/clang
_XNU_CXX=${TC}/usr/bin/clang++
if [ "${EDEN_NO_CCACHE:-0}" != "1" ]; then
  _CCACHE=$(command -v ccache 2>/dev/null || true)
  [ -z "$_CCACHE" ] && [ -n "$_BREW_PREFIX" ] && [ -x "$_BREW_PREFIX/bin/ccache" ] && _CCACHE="$_BREW_PREFIX/bin/ccache"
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

# Staged SDK: isolated copy for x86_64 headers/libs; never mutates ravynOS-arm64.sdk.
if [ ! -d "${SDK}/usr/include" ]; then
  mkdir -p "${SDK}"
  cp -a "${SRCSDK}/." "${SDK}/"
fi
mkdir -p "${SDK}/usr/lib" "${SDK}/usr/local/lib/kernel" "${OBJ}"
_TC_RES=$("${TC}/usr/bin/clang" --print-resource-dir 2>/dev/null || true)
_HOST_CC_BIN=${HOST_CC:-$(command -v clang 2>/dev/null || echo /usr/bin/clang)}
_HOST_CXX_BIN=${HOST_CXX:-$(command -v clang++ 2>/dev/null || echo /usr/bin/clang++)}
_HOST_RES=$("${_HOST_CC_BIN}" --print-resource-dir 2>/dev/null || true)
for _rt in \
    "${_TC_RES}/lib/darwin/libclang_rt.osx.a" \
    "${SRCSDK}/usr/lib/libclang_rt.osx.a" \
    "${_HOST_RES}/lib/darwin/libclang_rt.osx.a"; do
  if [ -f "$_rt" ]; then
    cp -f "$_rt" "${SDK}/usr/lib/libclang_rt.osx.a"
    break
  fi
done
for _rt in \
    "${_TC_RES}/lib/darwin/libclang_rt.cc_kext.a" \
    "${SRCSDK}/usr/local/lib/kernel/libcc_kext.a" \
    "${_HOST_RES}/lib/darwin/libclang_rt.cc_kext.a"; do
  if [ -f "$_rt" ]; then
    cp -f "$_rt" "${SDK}/usr/local/lib/kernel/libcc_kext.a"
    break
  fi
done

_GMAKE_BIN=$(command -v gmake 2>/dev/null || command -v make)
if [ "$(uname -s)" = Darwin ]; then
  _HOST_DEV_DIR=${DEVELOPER_DIR:-$(xcode-select -p 2>/dev/null || echo /Library/Developer/CommandLineTools)}
  _HOST_SDKROOT=${HOST_SDKROOT:-${_HOST_DEV_DIR}/SDKs/MacOSX.sdk}
  export PATH="${TC}/usr/bin${_BREW_PREFIX:+:${_BREW_PREFIX}/bin}:${PATH}"
else
  _HOST_DEV_DIR=${BUILD}/Developer
  _HOST_SDKROOT=${HOST_SDKROOT:-${SDK}}
  export PATH="${TC}/usr/bin:${PATH}"
fi
JOBS=${JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 8)}
GMAKE="SHELL=/bin/bash ${_GMAKE_BIN} -C ${REPO}/Kernel/xnu LOGCOLORS=y MAKEJOBS=--jobs=${JOBS} PLATFORM=MacOSX BUILD_LTO=0 BUILD_WERROR=0 DO_CTFMERGE=0 SDKVERSION=10.15 SRCROOT=${REPO}/Kernel/xnu MIGCOM=${TC}/usr/libexec/migcom MIG=${TC}/usr/bin/mig IIG=${TC}/usr/bin/iig CC=${_XNU_CC} CXX=${_XNU_CXX} UNIFDEF=${TC}/usr/bin/unifdef CTFCONVERT=${TC}/usr/bin/ctfconvert CTFMERGE=${TC}/usr/bin/ctfmerge CTFINSERT=${TC}/usr/bin/ctfinsert AR=${TC}/usr/bin/ar NM=${TC}/usr/bin/nm NMEDIT=${TC}/usr/bin/nmedit DSYMUTIL=${TC}/usr/bin/dsymutil LIPO=${TC}/usr/bin/lipo STRIP=${TC}/usr/bin/strip AS=${TC}/usr/bin/as AVAILABILITY_PL=${SDK}/usr/local/libexec/availability.pl AVAILABILITY_PL_PATH=${SDK}/usr/local/libexec/availability.pl XCRUN=env\\ DEVELOPER_DIR=${BUILD}/Developer\\ ${TC}/usr/bin/xcrun SDKROOT=macosx HOST_OS_VERSION=10.15 VERBOSE=YES DEVELOPER_DIR=${_HOST_DEV_DIR} HOST_SDKROOT=${_HOST_SDKROOT} HOST_SDKROOT_RESOLVED=${_HOST_SDKROOT} HOST_FLEX=flex HOST_BISON=bison HOST_GM4=m4 HOST_CODESIGN_ALLOCATE=/bin/true LIBTOOL=${TC}/usr/bin/libtool KERNEL_CONFIGS=${KERNEL_CONFIG} ARCH_CONFIGS=X86_64 HOST_CC=${_HOST_CC_BIN} HOST_CXX=${_HOST_CXX_BIN} HOST_LD="

# 1. Install x86_64 kernel headers into isolated out/amd64-sdk
eval ${GMAKE} OBJROOT=${OBJ} DSTROOT=${SDK} SYMROOT=${OBJ}/sym BUILD_STATIC_LINK=1 MACHINE=x86_64 installhdrs

# Stage Libsystem private pthread headers
for _PTH_DST in \
    "${SDK}/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders/pthread" \
    "${SDK}/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders/pthread"; do
  mkdir -p "${_PTH_DST}"
  cp -f "${REPO}"/Libraries/Libsystem/private/pthread/*.h "${_PTH_DST}/"
done

# 2. Build x86_64 libfirehose_kernel.a
VEN=${REPO}/Libraries/Libsystem/libdispatch/src/firehose
${TC}/usr/bin/clang -arch x86_64 --sysroot=${SDK} -mkernel -mmacos-version-min=10.15 \
  -DKERNEL=1 -DDISPATCH_USE_DTRACE=0 \
  -DOS_ATOMIC_CONFIG_MEMORY_ORDER_DEPENDENCY=1 -DOS_ATOMIC_CONFIG_STARVATION_FREE_ONLY=0 \
  -I${REPO}/Kernel/xnu/osfmk -I${REPO}/Kernel/xnu/libkern \
  -I${REPO}/Kernel/xnu/libkern/firehose -I${REPO}/Kernel/xnu/bsd \
  -I${REPO}/Libraries/Libsystem/private \
  -I${REPO}/Developer/EdenOS.sdk/usr/include \
  -I${SDK}/usr/local/include -I${SDK}/usr/local/include/kernel \
  -Wno-packed -Wno-sign-conversion -Wno-implicit-function-declaration -Wno-cast-align \
  -c -o ${OBJ}/firehose_buffer.o ${VEN}/firehose_buffer.c
${TC}/usr/bin/clang -arch x86_64 --sysroot=${SDK} -mkernel -mmacos-version-min=10.15 \
  -DKERNEL=1 -I${SDK}/usr/include -I${SDK}/usr/local/include \
  -c -o ${OBJ}/hack.o ${REPO}/Libraries/libfirehose_kernel/hack.s
${TC}/usr/bin/libtool -static -o ${SDK}/usr/local/lib/kernel/libfirehose_kernel.a \
  -no_warning_for_no_symbols ${OBJ}/firehose_buffer.o ${OBJ}/hack.o

# 3. Build x86_64 libclang_rt.profile_osx.a
PROF=${REPO}/Developer/Default.xctoolchain/llvm/compiler-rt
for f in InstrProfiling InstrProfilingBuffer InstrProfilingPlatformDarwin \
    InstrProfilingWriter InstrProfilingInternal InstrProfilingVersionVar; do
  ${TC}/usr/bin/clang -arch x86_64 --sysroot=${SDK} -DKERNEL_USE=1 -DVISIBILITY_HIDDEN \
    -I${PROF}/lib/profile -I${PROF}/include -mmacos-version-min=10.15 -mkernel \
    -fPIC -O3 -fvisibility=hidden -fomit-frame-pointer -Wall \
    -Wno-unused-command-line-argument -Wno-incompatible-sysroot \
    -c -o ${OBJ}/${f}.o ${PROF}/lib/profile/${f}.c
done
${TC}/usr/bin/libtool -static -o ${SDK}/usr/local/lib/kernel/libclang_rt.profile_osx.a \
  ${OBJ}/InstrProfiling.o ${OBJ}/InstrProfilingBuffer.o ${OBJ}/InstrProfilingPlatformDarwin.o \
  ${OBJ}/InstrProfilingWriter.o ${OBJ}/InstrProfilingInternal.o ${OBJ}/InstrProfilingVersionVar.o

# DriverKit iig.cpp
DKDIR=${OBJ}/${KERNEL_CONFIG}_X86_64/iokit/RELEASE/DriverKit
mkdir -p "${DKDIR}"
cp -f ${REPO}/Kernel/xnu/iokit/DriverKit/*.iig.cpp "${DKDIR}/" 2>/dev/null || true

# 4. Build and install x86_64 XNU kernel
eval ${GMAKE} OBJROOT=${OBJ} DSTROOT=${SDK} SYMROOT=${OBJ}/sym BUILD_STATIC_LINK=1 \
  LD=\"${TC}/usr/bin/clang\ --ld-path=${TC}/usr/bin/ld64\" MACHINE=x86_64 all install

mkdir -p "${SYSROOT_AMD64}/System/Library/Kernels" "${SYSROOT_AMD64}/System/Library/Extensions" \
  "${SDK}/System/Library/Kernels" "${SDK}/System/Library/Extensions"
cp -Rf "${OBJ}/sym/kernel.dSYM" "${SYSROOT_AMD64}/System/Library/Kernels/" 2>/dev/null || true
cp -f "${OBJ}/sym/kernel" "${SYSROOT_AMD64}/System/Library/Kernels/kernel"
cp -Rf "${OBJ}/sym/System.kext" "${SYSROOT_AMD64}/System/Library/Extensions/"
cp -Rf "${OBJ}/sym/kernel.dSYM" "${SDK}/System/Library/Kernels/" 2>/dev/null || true
cp -f "${OBJ}/sym/kernel" "${SDK}/System/Library/Kernels/kernel"
cp -Rf "${OBJ}/sym/System.kext" "${SDK}/System/Library/Extensions/"
file "${SYSROOT_AMD64}/System/Library/Kernels/kernel"
