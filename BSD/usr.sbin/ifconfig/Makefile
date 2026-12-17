# ifconfig -- clean-room read-only reporter matching Apple's ifconfig(8)
# display format (named interface and -a listing).  Apple: network_cmds/
# ifconfig; host probe macOS 26.
MK_WERROR = no
SUBDIR =
PROG = ifconfig
SRCS = ifconfig.c
MAN =
CSTD = c99

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
         -I${RAVYN_SDKROOT}/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders \
         -Wno-nullability-completeness -Wno-error
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/sbin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/sbin/

.include <bsd.prog.mk>
