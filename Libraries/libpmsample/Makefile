# SPDX-License-Identifier: MPL-2.0
# /usr/lib/libpmsample.dylib -- Clean-room Power Management task sampling
# library for EdenOS (current-version 2; 22 exported symbols).

MK_WERROR = no
MK_OBJC_RUNTIME = no
LIB = pmsample

SRCS = libpmsample.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-std=c11 -fPIC -O2 -Wall -Wextra \
	-I${.CURDIR} -I${.CURDIR}/../libpmenergy

.if "${TARGET_ARCH}" == "amd64" || "${TARGET_ARCH}" == "x86_64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -dynamiclib \
	-Wl,-install_name,/usr/lib/libpmsample.dylib \
	-Wl,-compatibility_version,1.0.0 \
	-Wl,-current_version,2.0.0 \
	-L${SYSROOT_DIR}/usr/lib -L${EDEN_SDKROOT}/usr/lib -lpmenergy -lSystem

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: ${SRCS:.c=.o}
	${CC} ${LDFLAGS} -o ${.TARGET} ${SRCS:.c=.o}
	mkdir -p ${SYSROOT_DIR}/usr/lib ${SYSROOT_DIR}/usr/include
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/libpmsample.dylib
	cp -f ${.CURDIR}/pmsample.h ${SYSROOT_DIR}/usr/include/pmsample.h
	@if [ -n "${EDEN_SDKROOT}" ] && [ -d "${EDEN_SDKROOT}/usr/lib" ]; then \
		mkdir -p ${EDEN_SDKROOT}/usr/include; \
		cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/libpmsample.dylib; \
		cp -f ${.CURDIR}/pmsample.h ${EDEN_SDKROOT}/usr/include/pmsample.h; \
	fi

.include <bsd.obj.mk>
