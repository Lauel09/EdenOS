# SPDX-License-Identifier: MPL-2.0
SUBDIR =
MK_WERROR = no
# Plain ObjC on libobjc: bsd.sys.mk must not add Foundation.
MK_OBJC_RUNTIME = no
LIB = system_oslog
# OS_os_log is already defined in libsystem_trace.dylib on both arm64 and x86_64
# and re-exported via -reexport-lsystem_trace below; avoid duplicating the class.
SRCS = stubs.c

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
# Host macOS 26 and every SDK ship no libsystem_oslog; os_log lives in
# libsystem_trace. Reexport it so binaries that import the os_log API from
# the historical install name still resolve, with one shared _os_log_default.
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wl,-current_version,1.0 -Wl,-compatibility_version,1.0.0 \
	-umbrella System \
	-Wl,-install_name,/usr/lib/system/libsystem_oslog.dylib \
	-L${EDEN_SDKROOT}/usr/lib/system -L${EDEN_SDKROOT}/usr/lib \
	-Wl,-upward-lobjc -Wl,-reexport-lsystem_trace

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${EDEN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/system/
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

.include <bsd.lib.mk>
