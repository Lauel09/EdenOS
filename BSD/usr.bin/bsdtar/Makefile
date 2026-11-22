# A9: clean-room bsdtar, installed as /usr/bin/tar (Apple ships libarchive's
# bsdtar there).  Minimal ustar/pax + gzip formats; zlib for gzip I/O.
.include <src.opts.mk>

MK_TESTS = no
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
.export CFLAGS LDFLAGS MK_TESTS

PROG=	tar
SRCS=	bsdtar.c
MAN=		# no man page shipped in this tree

CFLAGS+= -I${ROOT_SOURCE_DIR}/Libraries/zlib
LDFLAGS+=-L${RAVYN_SDKROOT}/usr/lib -lz

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
