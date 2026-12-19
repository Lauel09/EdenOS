# SPDX-License-Identifier: MPL-2.0
SUBDIR =
MK_WERROR = no
LIB = system_voucher
SRCS = stubs.c

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wl,-current_version,1.0 -Wl,-compatibility_version,1.0.0 \
	-umbrella System \
	-Wl,-install_name,/usr/lib/system/libsystem_voucher.dylib \
	-L${EDEN_SDKROOT}/usr/lib/system \
	-Wl,-reexported_symbols_list,${.CURDIR}/reexports.txt \
	-ldispatch -lsystem_kernel

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${EDEN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/system/
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

.include <bsd.lib.mk>
