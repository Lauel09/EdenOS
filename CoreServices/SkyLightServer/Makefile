PROG = SkyLightServer
MAN =
MK_WERROR = no
MK_PIE = no
SRCS = SkyLightServer.c CARenderServerCore.c SLBackdropBlur.c SLChromeRender.c SLVulkanCompositor.c
CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${.CURDIR} -I${ROOT_SOURCE_DIR}/include -I${ROOT_SOURCE_DIR}/Frameworks \
	-I${ROOT_SOURCE_DIR}/PrivateFrameworks \
	-I${ROOT_SOURCE_DIR}/Libraries -I${SYSROOT_DIR}/usr/include \
	-Wno-nullability-completeness
.if "${TARGET_ARCH}" == "x86_64" || "${TARGET_ARCH}" == "amd64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system -L${EDEN_SDKROOT}/usr/lib/system \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks
LDADD = -lSystem -lpthread -lvulkan.1 -framework IOKit -framework CoreFoundation \
	-framework IOSurface -framework CoreGraphics -framework CoreText -framework CoreUI

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin ${SYSROOT_DIR}/System/Library/CoreServices ${SYSROOT_DIR}/System/Library/LaunchDaemons
	cp -f ${PROG} ${SYSROOT_DIR}/usr/local/bin/
	cp -f ${PROG} ${SYSROOT_DIR}/System/Library/CoreServices/
	cp -f ${.CURDIR}/com.apple.WindowServer.plist ${SYSROOT_DIR}/System/Library/LaunchDaemons/

.include <bsd.prog.mk>
