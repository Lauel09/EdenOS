LIB = xo
MK_WERROR = no
.PATH: ${.CURDIR}/../../usr.bin/wc
SRCS = xo.c

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
         -I${.CURDIR}/../../usr.bin/wc
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -fuse-ld=${LD}
LDFLAGS += -L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib -Wl,-search_paths_first

all: libxo.dylib

libxo.dylib: libxo.a
	${CC} ${LDFLAGS} -dynamiclib -o ${.TARGET} \
	    -Wl,-force_load,libxo.a \
	    -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
	    -Wl,-install_name,/usr/lib/libxo.dylib
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/libxo.dylib

.include <bsd.lib.mk>
