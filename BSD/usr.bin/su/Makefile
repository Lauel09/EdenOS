# su(1): switch user, sharing eden-auth PBKDF2 verification with login(1).
SUBDIR =
MK_WERROR = no

PROG=	su
SRCS=	su.c
MAN=

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
.if "${TARGET_ARCH}" == "amd64" || "${TARGET_ARCH}" == "x86_64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/
	chmod 4755 ${SYSROOT_DIR}/usr/bin/su

.include <bsd.prog.mk>
