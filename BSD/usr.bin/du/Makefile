# Ported from Apple open-source file_cmds (du); license retained in sources.
SUBDIR =
PROG = du
# Apple builds file_cmds/du without -Werror; its strtonum/expand_number compat
# sources have no prototypes in any header.  Same as awk and sw_vers.
MK_WERROR = no
SRCS = du.c expand_number.c strtonum.c
CSTD = c99

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
         -Wno-nullability-completeness -Wno-error -D__APPLE__ -I${.CURDIR}
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -fuse-ld=${LD} -L${MAKEOBJDIRPREFIX}${ROOT_SOURCE_DIR}/BSD/lib/libutil -lutil

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
