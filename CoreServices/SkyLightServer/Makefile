PROG = SkyLightServer
MAN =
MK_WERROR = no
MK_PIE = no
SRCS = SkyLightServer.c
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${.CURDIR} -Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -L${RAVYN_SDKROOT}/usr/lib/system
LDADD = -lSystem -lpthread -framework IOKit -framework CoreFoundation

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin ${SYSROOT_DIR}/System/Library/LaunchDaemons
	cp -f ${PROG} ${SYSROOT_DIR}/usr/local/bin/
	cp -f ${.CURDIR}/com.apple.WindowServer.plist ${SYSROOT_DIR}/System/Library/LaunchDaemons/

.include <bsd.prog.mk>
