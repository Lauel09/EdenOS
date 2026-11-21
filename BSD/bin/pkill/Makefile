# Clean-room pgrep/pkill using Apple libproc (xnu libsyscall wrappers).
# Apple: pgrep(1)/pkill(1) enumerate processes via libproc; host probe macOS 26.
MK_WERROR = no
SUBDIR =
PROG = pkill
SRCS = pkill.c
CSTD = c99

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
         -Wno-nullability-completeness -Wno-error \
         -I${ROOT_SOURCE_DIR}/Kernel/xnu/libsyscall/wrappers/libproc
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -fuse-ld=${LD}

LINKS = ${BINDIR}/pkill ${BINDIR}/pgrep

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/pkill
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/pgrep

.include <bsd.prog.mk>
