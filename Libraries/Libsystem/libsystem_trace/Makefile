SUBDIR =
MK_WERROR = no
MK_OBJC_RUNTIME = no
LIB = system_trace
SRCS = log.c signpost.c init.c d7_trace.c os_activity.c trace_stubs.c os_log_class.m logd_client.c

SLF = /System/Library/Frameworks
CFLAGS = -mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${EDEN_SDKROOT} \
	-ObjC -x objective-c -fblocks \
	-DNUL=\'\0\' -Wno-nullability-completeness \
	-I${EDEN_SDKROOT}/usr/local/include/kernel \
	-idirafter${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${ROOT_SOURCE_DIR}/Frameworks \
	-I${EDEN_SDKROOT}/usr/include \
	-I${EDEN_SDKROOT}${SLF}/System.framework/PrivateHeaders


LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wl,-install_name,/usr/lib/system/libsystem_trace.dylib \
	-Wl,-current_version,1815.80.2 -Wl,-compatibility_version,1 \
	-L${EDEN_SDKROOT}/usr/lib/system -L${EDEN_SDKROOT}/usr/lib \
	-umbrella System -Wl,-upward-lobjc -lsystem_c -lsystem_platform \
        -ldispatch -ldyld

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${EDEN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/system
	rm -f ${EDEN_SDKROOT}/usr/lib/system/libsystem_trace.tbd
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system
	mkdir -p ${EDEN_SDKROOT}/usr/include/os
	cp -f ${.CURDIR}/log.h ${EDEN_SDKROOT}/usr/include/os

.include <bsd.lib.mk>
