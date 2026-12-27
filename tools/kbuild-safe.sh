#!/bin/sh
# Kernel-only rebuild: bmake -n Kernel minus installhdrs (no SDK header re-sync).
# Run via: bmake -C "$REPO" -f tools/kbuild-safe.mk kseq   (needs the top Makefile env)
set -ex
: "${REPO:?}" "${BUILD:?}"

. "${REPO}/tools/lib/toolchain-env.sh"
eden_toolchain_init amd64 "${REPO}" "${BUILD}"

TC="${BUILD}/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
SDK="${EDEN_SDKROOT:-${BUILD}/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk}"
GMAKE_BIN=$(command -v gmake 2>/dev/null || command -v make)
HOST_CC_BIN=${HOST_CC:-$(eden_find_host_clang)}
HOST_CXX_BIN=${HOST_CXX:-$(eden_find_host_clangxx)}
if [ "$(uname -s)" = Darwin ]; then
	HOST_DEV_DIR=${DEVELOPER_DIR:-/Library/Developer/CommandLineTools}
	HOST_SDK_ARGS="DEVELOPER_DIR=${HOST_DEV_DIR} HOST_SDKROOT=${HOST_DEV_DIR}/SDKs/MacOSX.sdk HOST_SDKROOT_RESOLVED=${HOST_DEV_DIR}/SDKs/MacOSX.sdk"
	XCRUN_ARG="env DEVELOPER_DIR=${BUILD}/Developer ${TC}/usr/bin/xcrun"
else
	HOST_SDK_ARGS="DEVELOPER_DIR=${BUILD}/Developer HOST_SDKROOT=${SDK}"
	XCRUN_ARG="${TC}/usr/bin/xcrun"
fi

bmake -C "${REPO}/Libraries/libfirehose_kernel" all
mkdir -p "${SDK}/usr/lib" "${SDK}/usr/local/lib/kernel"
RT_DIR=""
for _cand in "${TC}"/usr/lib/clang/*/lib/darwin; do
	if [ -f "${_cand}/libclang_rt.osx.a" ]; then RT_DIR="${_cand}"; break; fi
done
if [ -z "${RT_DIR}" ]; then
	_res=$("${HOST_CC_BIN}" --print-resource-dir 2>/dev/null || true)
	[ -f "${_res}/lib/darwin/libclang_rt.osx.a" ] && RT_DIR="${_res}/lib/darwin"
fi
if [ -n "${RT_DIR}" ]; then
	cp -f "${RT_DIR}/libclang_rt.osx.a" "${SDK}/usr/lib/libclang_rt.osx.a"
	[ -f "${RT_DIR}/libclang_rt.cc_kext.a" ] && cp -f "${RT_DIR}/libclang_rt.cc_kext.a" "${SDK}/usr/local/lib/kernel/libcc_kext.a"
fi
bmake -C "${REPO}/Libraries/libclang_rt_profile" all

# shellcheck disable=SC2086
PATH="${TC}/usr/bin:$PATH" SHELL=/bin/bash "${GMAKE_BIN}" -C "${REPO}/Kernel/xnu" LOGCOLORS=y PLATFORM=MacOSX BUILD_LTO=0 BUILD_WERROR=0 DO_CTFMERGE=0 SDKVERSION=10.15 SRCROOT="${REPO}/Kernel/xnu" OBJROOT="${BUILD}${REPO}/Kernel/xnu" DSTROOT="${SDK}" SYMROOT="${BUILD}${REPO}/Kernel/xnu/sym" BUILD_STATIC_LINK=1 MIGCOM="${TC}/usr/libexec/migcom" MIG="${TC}/usr/bin/mig" IIG="${TC}/usr/bin/iig" CC="${TC}/usr/bin/clang" CXX="${TC}/usr/bin/clang++" UNIFDEF="${TC}/usr/bin/unifdef" CTFCONVERT="${TC}/usr/bin/ctfconvert" LD="${TC}/usr/bin/clang --ld-path=${TC}/usr/bin/ld64" CTFMERGE="${TC}/usr/bin/ctfmerge" CTFINSERT="${TC}/usr/bin/ctfinsert" AR="${TC}/usr/bin/ar" NM="${TC}/usr/bin/nm" NMEDIT="${TC}/usr/bin/nmedit" DSYMUTIL="${TC}/usr/bin/dsymutil" LIPO="${TC}/usr/bin/lipo" STRIP="${TC}/usr/bin/strip" AS="${TC}/usr/bin/as" AVAILABILITY_PL="${SDK}/usr/local/libexec/availability.pl" MACHINE=x86_64 XCRUN="${XCRUN_ARG}" SDKROOT=macosx HOST_OS_VERSION=10.15 VERBOSE=YES AVAILABILITY_PL_PATH="${SDK}/usr/local/libexec/availability.pl" ${HOST_SDK_ARGS} HOST_FLEX=flex HOST_BISON=bison HOST_GM4=m4 HOST_CODESIGN_ALLOCATE=/bin/true LIBTOOL="${TC}/usr/bin/libtool" KERNEL_CONFIGS=RELEASE ARCH_CONFIGS=X86_64 HOST_CC="${HOST_CC_BIN}" HOST_CXX="${HOST_CXX_BIN}" HOST_LD= installhdrs
# shellcheck disable=SC2086
PATH="${TC}/usr/bin:$PATH" SHELL=/bin/bash "${GMAKE_BIN}" -C "${REPO}/Kernel/xnu" LOGCOLORS=y PLATFORM=MacOSX BUILD_LTO=0 BUILD_WERROR=0 DO_CTFMERGE=0 SDKVERSION=10.15 SRCROOT="${REPO}/Kernel/xnu" OBJROOT="${BUILD}${REPO}/Kernel/xnu" DSTROOT="${SDK}" SYMROOT="${BUILD}${REPO}/Kernel/xnu/sym" BUILD_STATIC_LINK=1 MIGCOM="${TC}/usr/libexec/migcom" MIG="${TC}/usr/bin/mig" IIG="${TC}/usr/bin/iig" CC="${TC}/usr/bin/clang" CXX="${TC}/usr/bin/clang++" UNIFDEF="${TC}/usr/bin/unifdef" CTFCONVERT="${TC}/usr/bin/ctfconvert" LD="${TC}/usr/bin/clang --ld-path=${TC}/usr/bin/ld64" CTFMERGE="${TC}/usr/bin/ctfmerge" CTFINSERT="${TC}/usr/bin/ctfinsert" AR="${TC}/usr/bin/ar" NM="${TC}/usr/bin/nm" NMEDIT="${TC}/usr/bin/nmedit" DSYMUTIL="${TC}/usr/bin/dsymutil" LIPO="${TC}/usr/bin/lipo" STRIP="${TC}/usr/bin/strip" AS="${TC}/usr/bin/as" AVAILABILITY_PL="${SDK}/usr/local/libexec/availability.pl" MACHINE=x86_64 XCRUN="${XCRUN_ARG}" SDKROOT=macosx HOST_OS_VERSION=10.15 VERBOSE=YES AVAILABILITY_PL_PATH="${SDK}/usr/local/libexec/availability.pl" ${HOST_SDK_ARGS} HOST_FLEX=flex HOST_BISON=bison HOST_GM4=m4 HOST_CODESIGN_ALLOCATE=/bin/true LIBTOOL="${TC}/usr/bin/libtool" KERNEL_CONFIGS=RELEASE ARCH_CONFIGS=X86_64 HOST_CC="${HOST_CC_BIN}" HOST_CXX="${HOST_CXX_BIN}" HOST_LD= all install
mkdir -p "${SDK}/System/Library/Kernels" "${SDK}/System/Library/Extensions"
cp -Rf "${BUILD}${REPO}/Kernel/xnu/sym/kernel.dSYM" "${SDK}/System/Library/Kernels/"
cp -f "${BUILD}${REPO}/Kernel/xnu/sym/kernel" "${SDK}/System/Library/Kernels/"
cp -Rf "${BUILD}${REPO}/Kernel/xnu/sym/System.kext" "${SDK}/System/Library/Extensions/"
mkdir -p "${BUILD}/sysroot/System/Library/Kernels" "${BUILD}/sysroot/System/Library/Extensions"
cp -Rf "${BUILD}${REPO}/Kernel/xnu/sym/kernel.dSYM" "${BUILD}/sysroot/System/Library/Kernels/"
cp -f "${BUILD}${REPO}/Kernel/xnu/sym/kernel" "${BUILD}/sysroot/System/Library/Kernels/"
cp -Rf "${BUILD}${REPO}/Kernel/xnu/sym/System.kext" "${BUILD}/sysroot/System/Library/Extensions/"
