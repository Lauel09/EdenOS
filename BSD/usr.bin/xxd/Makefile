# xxd -- hex dump / reverse tool.  Ported unmodified from Apple open source
# vim/src/xxd/xxd.c (X11-MIT or GPL-2.0, license header retained in source).
# Apple: vim/src/xxd; host probe macOS 26.0.
MK_WERROR = no
SUBDIR =
PROG = xxd
SRCS = xxd.c
MAN =
CSTD = c99

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
         -Wno-nullability-completeness -Wno-error -DUNIX
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
