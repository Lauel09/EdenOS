# netstat -- routing table report matching Apple's netstat(1) display format
MK_WERROR = no
SUBDIR =
PROG = netstat
SRCS = netstat.c
MAN =
CSTD = c99

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
         -I${RAVYN_SDKROOT}/System/Library/Frameworks/System.framework/PrivateHeaders \
         -Wno-nullability-completeness -Wno-error
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/sbin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/sbin/

.include <bsd.prog.mk>
