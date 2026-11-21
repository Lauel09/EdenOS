# nc -- clean-room TCP client/server for loopback, matching Apple nc(1)'s
# observable client/server and -z surface.  Apple OSS netcat needs private
# Network.framework headers; public sockets only here.  host probe macOS 26.
MK_WERROR = no
SUBDIR =
PROG = nc
SRCS = nc.c
MAN =
CSTD = c99

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
         -Wno-nullability-completeness -Wno-error
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
