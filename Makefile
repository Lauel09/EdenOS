# ------------------------------------------------------------------------
#  EDENOS BUILD SYSTEM - TOP LEVEL
# ------------------------------------------------------------------------

PROD_VERSION = 0.7.1
PROD_FAMILY = Pre Alpha

# Target architecture is independent of the host. x86_64 is upstream's
# supported target and the one QEMU boots; arm64 is an experiment until its
# userland is complete. Select with: bmake TARGET_ARCH=arm64 world
TARGET_ARCH ?= x86_64
.if "${TARGET_ARCH}" == "x86_64"
    BuildArch = X86
    CpuArch = x86_64
    ARCH_CONFIGS = X86_64
.elif "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
    BuildArch = AArch64
    CpuArch = aarch64
    ARCH_CONFIGS = ARM64
.else
.error Unsupported TARGET_ARCH=${TARGET_ARCH}; use x86_64 or arm64
.endif
KERNEL_CONFIGS = RELEASE

ROOT_SOURCE_DIR = ${.CURDIR}

MACHINE_CPUARCH = ${CpuArch}
MK_UNIFIED_OBJDIR = no
MK_AUTO_OBJ = yes

.SYSPATH: ${ROOT_SOURCE_DIR}/BSD/share/mk
.include "./BSD/share/mk/sys.mk"
.include "./BSD/share/mk/src.tools.mk"
.include "./BSD/share/mk/bsd.linker.mk"
.include "./BSD/share/mk/bsd.compiler.mk"

_ROOT_BINARY_DIR = ${ROOT_SOURCE_DIR}/../build
ROOT_BINARY_DIR = ${_ROOT_BINARY_DIR:tA}
SRCTOP = ${ROOT_SOURCE_DIR}
OBJTOP = ${ROOT_BINARY_DIR}
SRCROOT = ${ROOT_SOURCE_DIR}
OBJROOT = ${ROOT_BINARY_DIR}
MAKEOBJDIRPREFIX = ${ROOT_BINARY_DIR}

# ------------------------------------------------------------------------
#  Top level targets
# ------------------------------------------------------------------------

# D9b: BSD builds /bin/launchctl, which links CoreFoundation and IOKit, so
# Frameworks (CoreFoundation) must finish before BSD.  Frameworks itself
# depends on Libraries (see below).
# .WAIT keeps the stages in order under -j: without it bmake started zsh (and
# the test programs) alongside Developer, so they compiled against an SDK
# whose headers were still being installed and unifdef'd.  Each stage still
# parallelises internally; the leaf programs after BSD build concurrently.
.if "${TARGET_ARCH}" == "x86_64" || "${TARGET_ARCH}" == "amd64"
_CUPS_ARCH = amd64
.else
_CUPS_ARCH = arm64
.endif
_WORLD_SWIFT_EXTRAS =
.if exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftCore.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftFoundation.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/libcrypto.3.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/include/openssl/evp.h)
_WORLD_SWIFT_EXTRAS += cryptokit
.endif
.if exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftCore.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore) && \
    exists(${ROOT_BINARY_DIR}/sdk-edenos-${_CUPS_ARCH}/System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules) && \
    exists(${ROOT_BINARY_DIR}/obj-swiftui-${_CUPS_ARCH}/spi_inc)
_WORLD_SWIFT_EXTRAS += charts
.endif
.if exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftCore.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswift_Concurrency.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftFoundation.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftCoreFoundation.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftCoreGraphics.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftAppKit.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics)
_WORLD_SWIFT_EXTRAS += visionkit
.endif
.if exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftCore.dylib)
_WORLD_SWIFT_EXTRAS += symbols
.endif
.if exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftCore.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftFoundation.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftCoreFoundation.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation)
_WORLD_SWIFT_EXTRAS += developertoolssupport
.endif
.if exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftCore.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftFoundation.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftCoreFoundation.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftUniformTypeIdentifiers.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswift_Concurrency.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/System/Library/Frameworks/Combine.framework/Versions/A/Combine) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/System/Library/Frameworks/UniformTypeIdentifiers.framework/Versions/A/UniformTypeIdentifiers)
_WORLD_SWIFT_EXTRAS += coretransferable
.endif
.if exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/swift/libswiftCore.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/lib/libicucore.A.dylib) && \
    exists(${ROOT_BINARY_DIR}/sysroot-${_CUPS_ARCH}/usr/include/unicode/uregex.h)
_WORLD_SWIFT_EXTRAS += swift-stringprocessing
.endif

world: version .WAIT Developer .WAIT Kernel .WAIT Libraries/libfirehose_kernel \
	.WAIT Libraries .WAIT liblzma libsandbox libpmenergy libaprutil .WAIT libpmsample \
	.WAIT Frameworks .WAIT libcups swift-core .WAIT ${_WORLD_SWIFT_EXTRAS} .WAIT BSD .WAIT login mdnsresponder \
	zsh cftest rngtest xpctest mathtest fdntest d14fbtest d14drawtest d16fbprobe evdevtest d16appkit windowserver

# zsh -> sysroot /bin/zsh (BSD/usr.bin/zsh is not in the BSD SUBDIR; it cross-
# builds with autoconf in its own objdir).
zsh:
	${MAKE} -C ${.CURDIR}/BSD/usr.bin/zsh all

libsandbox:
	${MAKE} -C ${.CURDIR}/Libraries/libsandbox all

libpmenergy:
	${MAKE} -C ${.CURDIR}/Libraries/libpmenergy all

libpmsample:
	${MAKE} -C ${.CURDIR}/Libraries/libpmsample all

libaprutil:
	${MAKE} -C ${.CURDIR}/Libraries/libaprutil all

login:
	${MAKE} -C ${.CURDIR}/BSD/usr.bin/login all

GMAKE_BIN != command -v gmake 2>/dev/null || command -v make
mdnsresponder:
	${GMAKE_BIN} -C ${.CURDIR}/SysApps/mDNSResponder EDEN_BUILD_DIR=${ROOT_BINARY_DIR} EDEN_ARCH=${_CUPS_ARCH} EDEN_SDKROOT=${EDEN_SDKROOT} install

libcups:
	BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_SDKROOT=${EDEN_SDKROOT} \
		bash ${.CURDIR}/tools/build-cups.sh --arch ${_CUPS_ARCH}

swift-core:
	BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_BUILD_DIR=${ROOT_BINARY_DIR} \
		sh ${.CURDIR}/tools/build-swift-core.sh --arch ${_CUPS_ARCH}

cryptokit:
	BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_BUILD_DIR=${ROOT_BINARY_DIR} \
		sh ${.CURDIR}/tools/build-cryptokit.sh --arch ${_CUPS_ARCH}

charts:
	BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_BUILD_DIR=${ROOT_BINARY_DIR} \
		sh ${.CURDIR}/tools/build-charts.sh --arch ${_CUPS_ARCH}

visionkit:
	BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_BUILD_DIR=${ROOT_BINARY_DIR} \
		sh ${.CURDIR}/tools/build-visionkit.sh --arch ${_CUPS_ARCH}

symbols:
	BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_BUILD_DIR=${ROOT_BINARY_DIR} \
		sh ${.CURDIR}/tools/build-symbols.sh --arch ${_CUPS_ARCH}

developertoolssupport:
	BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_BUILD_DIR=${ROOT_BINARY_DIR} \
		sh ${.CURDIR}/tools/build-developertoolssupport.sh --arch ${_CUPS_ARCH}

coretransferable:
	BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_BUILD_DIR=${ROOT_BINARY_DIR} \
		sh ${.CURDIR}/tools/build-coretransferable.sh --arch ${_CUPS_ARCH}

swift-stringprocessing:
	BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_BUILD_DIR=${ROOT_BINARY_DIR} \
		sh ${.CURDIR}/tools/build-swift-string-processing.sh --arch ${_CUPS_ARCH}

# ------------------------------------------------------------------------

# Don't warn about EdenOS.sdk vs MacOSX.sdk naming
CFLAGS = -Wno-incompatible-sysroot

# If we are building from a different OS, we want to use the host's tools
# to build our toolchain.
.if "${.MAKE.OS}" == "Darwin"
# HOST_CC is what bootstraps the toolchain and builds host helpers: mig,
# cctools, xar and rpcgen are compiled with it *before* llvm has produced
# ${TOOLCHAIN}/usr/bin/clang (llvm itself depends on
# ${TOOLCHAIN}/usr/libexec/migcom, so that order cannot be swapped).  HOST_CC
# must also stay separate from CC/CXX: CC can be a target-architecture wrapper
# (for example the CMake cc wrapper adding --target=x86_64-apple-darwin), and
# the packaged llvm-arm64 clang defaults to x86_64 via clang.cfg.  Always use
# the native system clang on an Apple Silicon host for host helpers.
.if exists(/usr/bin/clang)
HOST_CC = /usr/bin/clang
HOST_CXX = /usr/bin/clang++
HOST_AR = /usr/bin/ar
.else
HOST_CC ?= /usr/bin/cc
HOST_CXX ?= /usr/bin/c++
HOST_AR ?= /usr/bin/ar
.endif
# Command Line Tools' yacc/lex are Xcode shims that refuse to run without a
# full Xcode selected; fall back to bison/flex in yacc/lex mode when present.
BISON_PATH != command -v bison 2>/dev/null || true
FLEX_PATH != command -v flex 2>/dev/null || true
.if !empty(BISON_PATH)
YACC = ${BISON_PATH} -y
.endif
.if !empty(FLEX_PATH)
LEX = ${FLEX_PATH}
.endif
.export YACC LEX
.else
HOST_CC ?= /usr/bin/cc
HOST_CXX ?= /usr/bin/c++
HOST_AR ?= /usr/bin/ar
.endif

# Build-time helpers use the native host compiler, never the target wrapper.
CC_FOR_BUILD = ${HOST_CC}
BUILD_CC = ${HOST_CC}

# If we have a toolchain bundle, default to not building it again
# TOOLCHAIN is initially set to /Library/Developer/... by sys.mk
.if exists(${TOOLCHAIN})
MK_TOOLCHAIN ?= no
.else
MK_TOOLCHAIN ?= yes
.endif

.if ${MK_TOOLCHAIN} == "yes"
TOOLCHAIN = ${ROOT_BINARY_DIR}/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
.endif

# On Darwin prefer the in-tree built toolchain whenever it exists.  sys.mk
# defaults TOOLCHAIN to /Library/Developer/Toolchains/Default.xctoolchain,
# and if an Xcode-installed bundle occupies that path then MK_TOOLCHAIN
# stays "no" and XCRUN (${TOOLS}/xcrun) becomes Apple's xcrun, which
# rejects the DEVELOPER_DIR=${ROOT_BINARY_DIR}/Developer that Kernel/Makefile
# hands to xnu: "xcrun: error: invalid DEVELOPER_DIR path (…), missing
# xcrun at: …/usr/bin/xcrun" (Docs/archive/DarwinBoot-log.md, 2026-11-01).  The built
# xcbuild xcrun accepts that DEVELOPER_DIR -- it finds tools under
# $DEVELOPER_DIR/Toolchains, which Kernel/Makefile xnu_devdir links --
# and was hand-verified in §1.
.if "${.MAKE.OS}" == "Darwin" && exists(${ROOT_BINARY_DIR}/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain)
MK_TOOLCHAIN = no
TOOLCHAIN = ${ROOT_BINARY_DIR}/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
.endif
.export MK_TOOLCHAIN
TOOLS = ${TOOLCHAIN}/usr/bin
DEVEL = ${ROOT_SOURCE_DIR}/Developer

# The linker built by cctools is installed as ld64; point LD at it on
# Darwin so the rest of the build does not fall back to the host linker.
.if "${.MAKE.OS}" == "Darwin"
LD = ${TOOLCHAIN}/usr/bin/ld64
.export LD
.endif

DARWIN_VERSION != head -1 ${ROOT_SOURCE_DIR}/Kernel/xnu/config/MasterVersion

LLVM_VERSION_MAJOR != grep 'set.LLVM_VERSION_MAJOR' Developer/Default.xctoolchain/llvm/llvm/CMakeLists.txt | sed -E 's/^.* ([0-9]+).*$$/\1/'
LLVM_VERSION_MINOR != grep 'set.LLVM_VERSION_MINOR' Developer/Default.xctoolchain/llvm/llvm/CMakeLists.txt | sed -E 's/^.* ([0-9]+).*$$/\1/'
LLVM_VERSION_PATCH != grep 'set.LLVM_VERSION_PATCH' Developer/Default.xctoolchain/llvm/llvm/CMakeLists.txt | sed -E 's/^.* ([0-9]+).*$$/\1/'

LLVM_VERSION = ${LLVM_VERSION_MAJOR}.${LLVM_VERSION_MINOR}.${LLVM_VERSION_PATCH}
LLVM_MAJOR = ${LLVM_VERSION_MAJOR}
LLVM_MINOR = ${LLVM_VERSION_MINOR}
LLVM_PATCH = ${LLVM_VERSION_PATCH}

PROD_MAJOR != echo ${PROD_VERSION} | sed 's/^([0-9]+\.\*)/\\1/'
PROD_MINOR != echo ${PROD_VERSION} | sed 's/^[0-9]+\.([0-9]+)\./\\1/'
PROD_PATCH != echo ${PROD_VERSION} | sed 's/([0-9]+)$$/\\1/'

DARWIN_MAJOR != echo ${DARWIN_VERSION} | sed 's/^([0-9]+\.\*)/\\1/'
DARWIN_MINOR != echo ${DARWIN_VERSION} | sed 's/^[0-9]+\.([0-9]+)\./\\1/'
DARWIN_PATCH != echo ${DARWIN_VERSION} | sed 's/([0-9]+)$$/\\1/'

MACOSX_DEPLOYMENT_TARGET = 10.15
MACOS_VERSION_MIN = 10.15

RUNTIME_SPEC_PATH = ${ROOT_SOURCE_DIR}/Developer/xcbuild/Specifications

XNU_SOURCE_DIR = ${ROOT_SOURCE_DIR}/Kernel/xnu
KEXT_SOURCE_DIR = ${ROOT_SOURCE_DIR}/Kernel/Extensions
SDK_SOURCE_DIR = ${ROOT_SOURCE_DIR}/Developer/EdenOS.sdk
PLATFORM_SOURCE_DIR = ${ROOT_SOURCE_DIR}/Developer/EdenOS.platform
.if "${TARGET_ARCH}" == "x86_64" || "${TARGET_ARCH}" == "amd64"
EDEN_SDKROOT = ${ROOT_BINARY_DIR}/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk
# The version/Developer stages and world create the SDK; every other target
# must stop clearly when the amd64 SDK is missing (never fall back to arm64).
.if !exists(${EDEN_SDKROOT}/usr/include)
_EDEN_SDK_NEEDED_GOALS := ${.TARGETS:Nversion:NDeveloper:Nworld}
.if empty(.TARGETS)
.error amd64 SDK missing at ${EDEN_SDKROOT} (refusing to fall back to arm64; stage it with: cmake --preset x86_64 && cmake --build --preset x86_64 --target eden-developer)
.elif "${_EDEN_SDK_NEEDED_GOALS}" != ""
.error amd64 SDK missing at ${EDEN_SDKROOT} (refusing to fall back to arm64; stage it with: cmake --preset x86_64 && cmake --build --preset x86_64 --target eden-developer)
.endif
.endif
.else
EDEN_SDKROOT = ${ROOT_BINARY_DIR}/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
.endif
EDEN_SDKROOT_MACOSX = ${ROOT_BINARY_DIR}/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk
SYSROOT_DIR = ${ROOT_BINARY_DIR}/sysroot

TARGET_TRIPLE = ${CpuArch}-apple-darwin${DARWIN_MAJOR}

TOP_SUBDIR ?= Developer .WAIT Kernel Libraries Frameworks BSD
SUBDIR ?= ${TOP_SUBDIR}

.export ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
	PROD_VERSION PROD_FAMILY CFLAGS DEVEL DARWIN_VERSION \
	LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH \
	LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR \
	DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET \
	RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR \
	KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR EDEN_SDKROOT \
	EDEN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE MAKEOBJDIRPREFIX \
	TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR \
	HOST_CC HOST_CXX HOST_LD CC_FOR_BUILD BUILD_CC

version:
	${MAKE} -C ${.CURDIR}/SystemLibrary SystemVersion.plist

# ncurses 5.4 ABI library required by Foundation-link/Binary compatibility.
ncurses54:
	${MAKE} -C ${.CURDIR}/BSD/lib/ncurses ncurses54

.if !defined(SKIP_STAGE_DEPS)
_DEP_LIBRARIES = Libraries
_DEP_FRAMEWORKS = Frameworks
_DEP_LIBLZMA = liblzma
.else
_DEP_LIBRARIES =
_DEP_FRAMEWORKS =
_DEP_LIBLZMA =
.endif

# AppKit links ${SYSROOT_DIR}/usr/lib/liblzma.5.dylib, built under BSD/lib/liblzma.
liblzma: ${_DEP_LIBRARIES}
	${MAKE} -C ${.CURDIR}/BSD/lib/liblzma all

# D9a: CoreFoundation consumes ICU, and the guest test links against the
# framework after it has been installed into the sysroot.
Frameworks: ${_DEP_LIBRARIES} ${_DEP_LIBLZMA}

# Re-link CoreFoundation and CoreServices/LaunchServices with the Objective-C
# class re-exports from Foundation.  CMake runs this as a node after Foundation
# because the per-framework CMake targets bypass Frameworks/Makefile's top-level
# all: hook.
framework-class-reexports:
	${MAKE} -C ${.CURDIR}/Frameworks/CoreFoundation CF_CLASS_REEXPORTS=yes cf-class-reexports
	${MAKE} -C ${.CURDIR}/Frameworks/CoreServices CS_CLASS_REEXPORTS=yes cs-class-reexports
.PHONY: framework-class-reexports

TARGET_CLANG ?= ${TOOLS}/clang --target=${CpuArch}-apple-darwin

CFTEST_SRC = ${ROOT_SOURCE_DIR}/tools/tests/cftest.c
# ${CC} is the host compiler here (the top level does not inherit the subdir
# toolchain override); use TARGET_CLANG for guest binaries.
${SYSROOT_DIR}/usr/local/bin/cftest: ${CFTEST_SRC} ${_DEP_FRAMEWORKS}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TARGET_CLANG} -fconstant-cfstrings -mmacos-version-min=${MACOS_VERSION_MIN} \
	  --sysroot=${EDEN_SDKROOT} \
	  -F${SYSROOT_DIR}/System/Library/Frameworks \
	  -o ${.TARGET} ${CFTEST_SRC} -framework CoreFoundation

cftest: ${SYSROOT_DIR}/usr/local/bin/cftest

# D10: arc4random/getentropy draw real kernel entropy in the guest.
RNGTEST_SRC = ${ROOT_SOURCE_DIR}/tools/tests/rngtest.c
${SYSROOT_DIR}/usr/local/bin/rngtest: ${RNGTEST_SRC} ${_DEP_LIBRARIES}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TARGET_CLANG} -mmacos-version-min=${MACOS_VERSION_MIN} \
	  --sysroot=${EDEN_SDKROOT} -o ${.TARGET} ${RNGTEST_SRC}

rngtest: ${SYSROOT_DIR}/usr/local/bin/rngtest

# D11: an XPC client and server exchange messages through launchd.
XPCTEST_SRC = ${ROOT_SOURCE_DIR}/tools/tests/xpctest.c
${SYSROOT_DIR}/usr/local/bin/xpctest: ${XPCTEST_SRC} ${_DEP_LIBRARIES}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TARGET_CLANG} -fblocks -mmacos-version-min=${MACOS_VERSION_MIN} \
	  --sysroot=${EDEN_SDKROOT} -o ${.TARGET} ${XPCTEST_SRC}

xpctest: ${SYSROOT_DIR}/usr/local/bin/xpctest

# D12: libm (msun) and a Foundation tool in the guest.
MATHTEST_SRC = ${ROOT_SOURCE_DIR}/tools/tests/mathtest.c
${SYSROOT_DIR}/usr/local/bin/mathtest: ${MATHTEST_SRC} ${_DEP_LIBRARIES}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TARGET_CLANG} -fno-builtin -mmacos-version-min=${MACOS_VERSION_MIN} \
	  --sysroot=${EDEN_SDKROOT} -o ${.TARGET} ${MATHTEST_SRC}

mathtest: ${SYSROOT_DIR}/usr/local/bin/mathtest

FDNTEST_SRC = ${ROOT_SOURCE_DIR}/tools/tests/fdntest.m
${SYSROOT_DIR}/usr/local/bin/fdntest: ${FDNTEST_SRC} ${_DEP_FRAMEWORKS}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TARGET_CLANG} -fobjc-exceptions -mmacos-version-min=${MACOS_VERSION_MIN} \
	  --sysroot=${EDEN_SDKROOT} -o ${.TARGET} ${FDNTEST_SRC} -framework Foundation

fdntest: ${SYSROOT_DIR}/usr/local/bin/fdntest

# D14: guest probe for the real /dev/fb GOP framebuffer and mmap path.
D14FBTEST_SRC = ${ROOT_SOURCE_DIR}/tools/tests/d14fbtest.c
${SYSROOT_DIR}/usr/local/bin/d14fbtest: ${D14FBTEST_SRC} ${_DEP_LIBRARIES}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TARGET_CLANG} -mmacos-version-min=${MACOS_VERSION_MIN} \
	  --sysroot=${EDEN_SDKROOT} -o ${.TARGET} ${D14FBTEST_SRC}

d14fbtest: ${SYSROOT_DIR}/usr/local/bin/d14fbtest

# D16: read a single /dev/fb pixel back to the serial console.  Used before
# and after WindowServer draws to prove the compositor replaced the pixels
# that d14drawtest left behind.  Plain LibSystem C like d14fbtest.
D16FBPROBE_SRC = ${ROOT_SOURCE_DIR}/tools/tests/d16fbprobe.c
${SYSROOT_DIR}/usr/local/bin/d16fbprobe: ${D16FBPROBE_SRC} ${_DEP_LIBRARIES}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TARGET_CLANG} -mmacos-version-min=${MACOS_VERSION_MIN} \
	  --sysroot=${EDEN_SDKROOT} -o ${.TARGET} ${D16FBPROBE_SRC}

d16fbprobe: ${SYSROOT_DIR}/usr/local/bin/d16fbprobe

# Input: exercise the /dev/input/event0 queue (write hook + poll + read).
EVDEVTEST_SRC = ${ROOT_SOURCE_DIR}/tools/tests/evdevtest.c
${SYSROOT_DIR}/usr/local/bin/evdevtest: ${EVDEVTEST_SRC} ${_DEP_LIBRARIES}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TARGET_CLANG} -mmacos-version-min=${MACOS_VERSION_MIN} \
	  --sysroot=${EDEN_SDKROOT} -o ${.TARGET} ${EVDEVTEST_SRC}

evdevtest: ${SYSROOT_DIR}/usr/local/bin/evdevtest

# D14: CoreGraphics/Onyx2D draws into /dev/fb.  -F sysroot so the real
# Foundation binary resolves (the SDK's Foundation.tbd is Apple's stub).
D14DRAWTEST_SRC = ${ROOT_SOURCE_DIR}/tools/tests/d14drawtest.m
${SYSROOT_DIR}/usr/local/bin/d14drawtest: ${D14DRAWTEST_SRC} ${_DEP_FRAMEWORKS}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TARGET_CLANG} -c -fobjc-exceptions -fobjc-arc -mmacos-version-min=${MACOS_VERSION_MIN} \
	  --sysroot=${EDEN_SDKROOT} -o ${.TARGET}.o ${D14DRAWTEST_SRC}
	${TARGET_CLANG} -mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${EDEN_SDKROOT} \
	  --ld-path=${TOOLS}/ld64 -F${SYSROOT_DIR}/System/Library/Frameworks \
	  -o ${.TARGET} ${.TARGET}.o \
	  -framework Foundation -framework CoreGraphics -framework Onyx2D -framework CoreFoundation
	rm -f ${.TARGET}.o

d14drawtest: ${SYSROOT_DIR}/usr/local/bin/d14drawtest

# D16: AppKit loads in the guest (no window server needed for NSColor).
D16APPKIT_SRC = ${ROOT_SOURCE_DIR}/tools/tests/d16appkit.m
${SYSROOT_DIR}/usr/local/bin/d16appkit: ${D16APPKIT_SRC} ${_DEP_FRAMEWORKS}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TARGET_CLANG} -c -fobjc-exceptions -fobjc-arc -mmacos-version-min=${MACOS_VERSION_MIN} \
	  --sysroot=${EDEN_SDKROOT} -I${ROOT_SOURCE_DIR}/Frameworks -o ${.TARGET}.o ${D16APPKIT_SRC}
	${TARGET_CLANG} -mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${EDEN_SDKROOT} \
	  --ld-path=${TOOLS}/ld64 -F${SYSROOT_DIR}/System/Library/Frameworks \
	  -o ${.TARGET} ${.TARGET}.o \
	  -framework Foundation -framework AppKit -framework CoreFoundation
	rm -f ${.TARGET}.o

d16appkit: ${SYSROOT_DIR}/usr/local/bin/d16appkit

# D16: WindowServer (compositor) as a plain executable in /usr/local/bin until
# the .app bundle rules (rvn.app.mk) are ported.  Helper libraries come from
# CoreServices/WindowServer/{libinput,libevdev,mtdev} and Libraries/MiscLibs.
WS_SRC = ${ROOT_SOURCE_DIR}/CoreServices/WindowServer
WS_OBJ = ${MAKEOBJDIRPREFIX}${ROOT_SOURCE_DIR}/CoreServices/WindowServer
WS_MISC = ${MAKEOBJDIRPREFIX}${ROOT_SOURCE_DIR}/Libraries/MiscLibs
WS_FILES = main WindowServer WSInput WSDisplay BSDFramebuffer WSAppRecord WSWindowRecord
WS_CFLAGS = -fobjc-arc -fobjc-exceptions -g -D__WSRPC -D__edenos__ -D__ravynos__ -pthread \
	-mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${EDEN_SDKROOT} \
	-I${WS_SRC} -I${WS_SRC}/libinput/src -I${WS_SRC}/libinput/include \
	-I${ROOT_SOURCE_DIR}/Frameworks -I${WS_SRC}/libxkbcommon/include \
	-I${ROOT_SOURCE_DIR}/CoreServices -I${ROOT_SOURCE_DIR}/Frameworks/Foundation/Headers \
	-I${MAKEOBJDIRPREFIX}${ROOT_SOURCE_DIR}/Frameworks/AppKit/hdr \
	-Wno-nullability-completeness
${SYSROOT_DIR}/usr/local/bin/WindowServer: ${_DEP_FRAMEWORKS}
	mkdir -p ${WS_OBJ}/ws.obj ${SYSROOT_DIR}/usr/local/bin
.for f in ${WS_FILES}
	${TARGET_CLANG} -c ${WS_CFLAGS} -o ${WS_OBJ}/ws.obj/${f}.o ${WS_SRC}/${f}.m
.endfor
	${TARGET_CLANG} -mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${EDEN_SDKROOT} \
	  --ld-path=${TOOLS}/ld64 -pthread -F${SYSROOT_DIR}/System/Library/Frameworks \
	  -o ${.TARGET} ${WS_FILES:S|^|${WS_OBJ}/ws.obj/|:S|$|.o|} \
	  ${WS_OBJ}/libinput/libinput.a ${WS_OBJ}/libinput/libquirks.a \
	  ${WS_OBJ}/libinput/libinput-util.a ${WS_OBJ}/libinput/libfilter.a \
	  ${WS_OBJ}/libevdev/libevdev.a ${WS_OBJ}/mtdev/libmtdev.a \
	  ${WS_MISC}/libepoll.a ${WS_MISC}/libudev.a ${WS_MISC}/libxkbcommon-stub.a \
	  -framework AppKit -framework Foundation -framework CoreGraphics \
	  -framework Onyx2D -framework CoreFoundation -lobjc -lSystem -lm

windowserver: ${SYSROOT_DIR}/usr/local/bin/WindowServer

# D16: assemble WindowServer.app from the already-built binary.  Deliberately
# does NOT depend on the binary target (that would drag in Frameworks);
# run `bmake windowserver` first.  Resources are flat in Contents/Resources
# (what -[NSBundle pathForResource:ofType:] looks at), quirks included.
WS_APP = ${SYSROOT_DIR}/System/Library/CoreServices/WindowServer.app
.PHONY: windowserver-app
windowserver-app:
	test -f ${SYSROOT_DIR}/usr/local/bin/WindowServer
	mkdir -p ${WS_APP}/Contents/MacOS ${WS_APP}/Contents/Resources
	cp -f ${SYSROOT_DIR}/usr/local/bin/WindowServer ${WS_APP}/Contents/MacOS/WindowServer
	cp -f ${WS_SRC}/Info.plist ${WS_APP}/Contents/Info.plist
	cp -f ${WS_SRC}/Icon.png ${WS_SRC}/Cursors/*.png ${WS_SRC}/Decorations/*.png \
	  ${WS_APP}/Contents/Resources/
	cp -f ${WS_SRC}/libinput/quirks/* ${WS_APP}/Contents/Resources/
	mkdir -p ${SYSROOT_DIR}/System/Library/LaunchDaemons
	cp -f ${ROOT_SOURCE_DIR}/tools/tests/org.eden.d16ws-app.plist \
	  ${SYSROOT_DIR}/System/Library/LaunchDaemons/org.eden.d16ws-app.plist

.include "./BSD/share/mk/bsd.subdir.mk"
