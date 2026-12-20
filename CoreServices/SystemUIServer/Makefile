PROG = SystemUIServer
MAN =
MK_WERROR = no
MK_PIE = no
SRCS = SystemUIServer.m
CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${.CURDIR} -I${.CURDIR}/../SkyLightServer -I${ROOT_SOURCE_DIR}/Frameworks \
	-iframework ${EDEN_SDKROOT}/System/Library/Frameworks \
	-iframework ${SYSROOT_DIR}/System/Library/Frameworks \
	-iframework ${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -L${EDEN_SDKROOT}/usr/lib/system -L${SYSROOT_DIR}/usr/lib \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks
LDADD = -lSystem -lobjc -lpthread -framework Foundation -framework CoreFoundation \
	-framework IOSurface -framework IOKit -framework SkyLight \
	-framework CoreGraphics -framework CoreText -framework CoreUI \
	-framework SystemConfiguration -framework CoreWLAN -framework CoreAudio

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/System/Library/CoreServices
	mkdir -p ${SYSROOT_DIR}/System/Library/LaunchAgents
	cp -f ${PROG} ${SYSROOT_DIR}/System/Library/CoreServices/SystemUIServer
	cp -f ${.CURDIR}/com.apple.SystemUIServer.plist ${SYSROOT_DIR}/System/Library/LaunchAgents/

.include <bsd.prog.mk>
