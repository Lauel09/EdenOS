# D7: clean-room libcache (public cache.h API; see cache.c for provenance).
SUBDIR =
MK_WERROR = no
LIB = cache
SRCS = cache.c

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness -fblocks
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wl,-current_version,187 -Wl,-compatibility_version,1 \
	-umbrella System \
	-Wl,-install_name,/usr/lib/system/libcache.dylib

INCS = cache.h cache_callbacks.h
INCSDIR = ${RAVYN_SDKROOT}/usr/include

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a copyincs
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${RAVYN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/system/
	rm -f ${RAVYN_SDKROOT}/usr/lib/system/libcache.tbd
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

copyincs: ${INCS}
	mkdir -p ${INCSDIR}
.for inc in ${INCS}
	cp -f ${.CURDIR}/${inc} ${INCSDIR}/
.endfor

.include <bsd.lib.mk>
