# libquarantine (see quarantine.h).  Clean-room implementation from
# Docs/specs/libquarantine.md (interoperability, Indian Copyright Act
# s52(1)(ab)); no Apple code.  current-version from the SDK tbd.
SUBDIR =
MK_WERROR = no
LIB = quarantine
SRCS = quarantine.c c60_responsibility.c

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wl,-current_version,196.0.1 -Wl,-compatibility_version,1 \
	-umbrella System \
	-Wl,-install_name,/usr/lib/system/libquarantine.dylib

INCS = quarantine.h
INCSDIR = ${RAVYN_SDKROOT}/usr/include

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a copyincs
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${RAVYN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/system/
	rm -f ${RAVYN_SDKROOT}/usr/lib/system/libquarantine.tbd
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

copyincs: ${INCS}
	mkdir -p ${INCSDIR}
.for inc in ${INCS}
	cp -f ${.CURDIR}/${inc} ${INCSDIR}/
.endfor

.include <bsd.lib.mk>
