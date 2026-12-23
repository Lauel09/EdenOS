# SPDX-License-Identifier: MPL-2.0
# /usr/lib/libpmenergy.dylib -- Clean-room Power Management energy impact
# library for EdenOS (current-version 2; 7 exported symbols).

MK_WERROR = no
MK_OBJC_RUNTIME = no
LIB = pmenergy

SRCS = libpmenergy.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-std=c11 -fPIC -O2 -Wall -Wextra \
	-I${.CURDIR}

.if "${TARGET_ARCH}" == "amd64" || "${TARGET_ARCH}" == "x86_64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -dynamiclib \
	-Wl,-install_name,/usr/lib/libpmenergy.dylib \
	-Wl,-compatibility_version,1.0.0 \
	-Wl,-current_version,2.0.0 \
	-L${EDEN_SDKROOT}/usr/lib -lSystem

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: ${SRCS:.c=.o}
	${CC} ${LDFLAGS} -o ${.TARGET} ${SRCS:.c=.o}
	mkdir -p ${SYSROOT_DIR}/usr/lib ${SYSROOT_DIR}/usr/include
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/libpmenergy.dylib
	cp -f ${.CURDIR}/pmenergy.h ${SYSROOT_DIR}/usr/include/pmenergy.h
	@if [ -n "${EDEN_SDKROOT}" ] && [ -d "${EDEN_SDKROOT}/usr/lib" ]; then \
		mkdir -p ${EDEN_SDKROOT}/usr/include; \
		cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/libpmenergy.dylib; \
		cp -f ${.CURDIR}/pmenergy.h ${EDEN_SDKROOT}/usr/include/pmenergy.h; \
	fi

.include <bsd.obj.mk>
