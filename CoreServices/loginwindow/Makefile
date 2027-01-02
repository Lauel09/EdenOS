PROG = loginwindow
MAN =
MK_WERROR = no
MK_PIE = no
SRCS = loginwindow.c HLSCommon.c HLSStyleRegistry.c HLSStyleModern.c HLSStyleClassic.c
CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${.CURDIR} -I${.CURDIR}/../SkyLightServer \
	-I${ROOT_SOURCE_DIR}/include \
	-I${ROOT_SOURCE_DIR}/Frameworks -I${ROOT_SOURCE_DIR}/PrivateFrameworks \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -L${EDEN_SDKROOT}/usr/lib/system \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks
LDADD = -lSystem -lpthread -framework CoreFoundation -framework IOSurface \
	-framework IOKit -framework SkyLight \
	-Wl,-needed_framework,CoreGraphics -Wl,-needed_framework,CoreText \
	-Wl,-needed_framework,CoreUI

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/System/Library/CoreServices \
		${SYSROOT_DIR}/usr/local/bin \
		${SYSROOT_DIR}/System/Library/LaunchDaemons
	cp -f ${PROG} ${SYSROOT_DIR}/System/Library/CoreServices/loginwindow
	chmod 0755 ${SYSROOT_DIR}/System/Library/CoreServices/loginwindow
	cp -f ${PROG} ${SYSROOT_DIR}/usr/local/bin/loginwindow
	chmod 0755 ${SYSROOT_DIR}/usr/local/bin/loginwindow
	cp -f ${.CURDIR}/com.apple.loginwindow.plist ${SYSROOT_DIR}/System/Library/LaunchDaemons/

.include <bsd.prog.mk>
