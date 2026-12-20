PROG = SkyLightServer
MAN =
MK_WERROR = no
MK_PIE = no
SRCS = SkyLightServer.c CARenderServerCore.c SLBackdropBlur.c
CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${.CURDIR} -I${ROOT_SOURCE_DIR}/Frameworks -Wno-nullability-completeness
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -L${EDEN_SDKROOT}/usr/lib/system \
	-F${SYSROOT_DIR}/System/Library/Frameworks
LDADD = -lSystem -lpthread -framework IOKit -framework CoreFoundation -framework IOSurface

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin ${SYSROOT_DIR}/System/Library/CoreServices ${SYSROOT_DIR}/System/Library/LaunchDaemons
	cp -f ${PROG} ${SYSROOT_DIR}/usr/local/bin/
	cp -f ${PROG} ${SYSROOT_DIR}/System/Library/CoreServices/
	cp -f ${.CURDIR}/com.apple.WindowServer.plist ${SYSROOT_DIR}/System/Library/LaunchDaemons/

.include <bsd.prog.mk>
