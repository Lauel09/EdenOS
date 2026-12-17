SUBDIR =
PROG = pbpaste
SRCS = pbpaste.c
MAN =
MK_WERROR = no

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacosx-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness

LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacosx-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin

.include <bsd.prog.mk>
