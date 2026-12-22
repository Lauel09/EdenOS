# login(1): console login, exec'd by getty(8).  Unlike FreeBSD's login this
# one has no PAM/utmp dependency (neither exists in this tree yet).
SUBDIR =
MK_WERROR = no

PROG=	login
SRCS=	login.c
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

.include <bsd.prog.mk>
