# A9: clean-room minimal mandoc(1) renderer used by man(1).
.include <src.opts.mk>

MK_TESTS = no
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
.export CFLAGS LDFLAGS MK_TESTS

PROG=	mandoc
SRCS=	mandoc.c
MAN=		# no man page shipped in this tree

CFLAGS+= -I${ROOT_SOURCE_DIR}/Libraries/zlib
LDFLAGS+=-L${RAVYN_SDKROOT}/usr/lib -lz

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
