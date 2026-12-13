SUBDIR =
MK_WERROR = no

LIB = md
SRCS = mdhl.c sha0c.c

MAN =

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -I${.CURDIR}
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
LDFLAGS += -L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib -Wl,-search_paths_first
all: libmd.dylib

libmd.dylib: libmd.a
	${CC} ${LDFLAGS} -dynamiclib -o ${.TARGET} \
	    -Wl,-force_load,libmd.a \
	    -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
	    -Wl,-install_name,/usr/lib/libmd.dylib
	mkdir -p ${SYSROOT_DIR}/usr/lib
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/libmd.dylib

.include <bsd.lib.mk>
.include <bsd.subdir.mk>
