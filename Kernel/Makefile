# ------------------------------------------------------------------------
#  EDENOS BUILD SYSTEM - Kernel and Extensions
# ------------------------------------------------------------------------

# The kernel has its own build (gmake and the Command Line Tools); the scripts
# below run it in ${XNU_OBJDIR} and install its headers, the kernel and
# System.kext.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
KBUILD = tools/kbuild-arm64.sh
KBUILD_SYSROOT = SYSROOT_ARM64=${SYSROOT_DIR}
.else
KBUILD = tools/kbuild-amd64.sh
KBUILD_SYSROOT = SYSROOT_AMD64=${SYSROOT_DIR}
.endif
KBUILD_RUN = env REPO=${ROOT_SOURCE_DIR} BUILD=${ROOT_BINARY_DIR} \
	OBJ=${XNU_OBJDIR} EDEN_SDKROOT=${EDEN_SDKROOT} ${KBUILD_SYSROOT} \
	sh ${ROOT_SOURCE_DIR}/${KBUILD}

all: xnu_all compiler_rt

installhdrs: .PHONY
	${KBUILD_RUN} installhdrs

xnu_all: .PHONY
	${KBUILD_RUN}

# launchd, ICU and CoreFoundation link to the compiler's runtime in the SDK.
compiler_rt: .PHONY
	mkdir -p ${EDEN_SDKROOT}/usr/lib
	for d in ${TOOLCHAIN}/usr/lib/clang/*/lib/darwin \
	    "$$(${HOST_CC:Uclang} --print-resource-dir 2>/dev/null)/lib/darwin"; do \
		[ -f "$$d/libclang_rt.osx.a" ] || continue; \
		cp -f "$$d/libclang_rt.osx.a" ${EDEN_SDKROOT}/usr/lib/; break; \
	done

# NOTE! This kxld build is for the host toolchain. The target kxld is built
# later in IOKitUser
SUBDIR = libkmod libkxld
SUBDIR += IOKitUser
SUBDIR += Extensions

# They all use the headers that the kernel build installs.
${SUBDIR}: xnu_all

.include <bsd.subdir.mk>
