# SPDX-License-Identifier: MPL-2.0
SUBDIR =
MK_WERROR = no
LIB = system_sysctl
SRCS = sysctl.c sysctlbyname.c sysctlnametomib.c

# Same implementation as libsystem_c (single source, two install names):
# host macOS 26 has no libsystem_sysctl, sysctl lives in libsystem_c.
.PATH: ${.CURDIR}/../libsystem_c/gen/FreeBSD

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wl,-current_version,1.0 -Wl,-compatibility_version,1.0.0 \
	-umbrella System \
	-Wl,-install_name,/usr/lib/system/libsystem_sysctl.dylib \
	-L${RAVYN_SDKROOT}/usr/lib/system -L${RAVYN_SDKROOT}/usr/lib \
	-lsystem_c -lsystem_kernel

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${RAVYN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/system/
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

.include <bsd.lib.mk>
