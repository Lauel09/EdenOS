# A9: logger(1) -- clean-room Apple logger, built by world rules.
# Z5 request: replace the ad-hoc Y5-build-logger.sh sysroot drop with a real
# BSD leaf Makefile so `bmake world` builds and installs it.
MK_TESTS = no
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
.export CFLAGS LDFLAGS MK_TESTS

.include <src.opts.mk>

PROG=	logger
SRCS=	logger.c
MAN=		# no man page shipped in this tree

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
