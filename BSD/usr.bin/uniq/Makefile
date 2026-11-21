# Ported from Apple open-source text_cmds (uniq); BSD-3-Clause license retained
# in the source files.  __APPLE__ guards exclude FreeBSD Capsicum code.
SUBDIR =
PROG = uniq
# Apple builds this file_cmds/text_cmds/shell_cmds port without -Werror.
MK_WERROR = no
SRCS = uniq.c strtonum.c
CSTD = c99

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
         -Wno-nullability-completeness -Wno-error -D__APPLE__
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
