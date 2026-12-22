# SPDX-License-Identifier: MPL-2.0
# /usr/lib/libsandbox.1.dylib -- Clean-room SBPL params/compile/apply library
# for EdenOS (FREEDOM policy: validates inputs without owner lockdown).

MK_WERROR = no
MK_OBJC_RUNTIME = no
LIB = sandbox

SRCS = libsandbox.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-std=c11 -fPIC -O2 -Wall -Wextra \
	-I${.CURDIR}

.if "${TARGET_ARCH}" == "amd64" || "${TARGET_ARCH}" == "x86_64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -dynamiclib \
	-Wl,-install_name,/usr/lib/libsandbox.1.dylib \
	-Wl,-compatibility_version,1.0.0 \
	-Wl,-current_version,1.0.0 \
	-L${EDEN_SDKROOT}/usr/lib -lSystem

all: ${.OBJDIR}/lib${LIB}.1.dylib

${.OBJDIR}/lib${LIB}.1.dylib: ${SRCS:.c=.o}
	${CC} ${LDFLAGS} -o ${.TARGET} ${SRCS:.c=.o}
	mkdir -p ${SYSROOT_DIR}/usr/lib ${SYSROOT_DIR}/usr/include
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/libsandbox.1.dylib
	ln -sf libsandbox.1.dylib ${SYSROOT_DIR}/usr/lib/libsandbox.dylib
	cp -f ${.CURDIR}/libsandbox.h ${SYSROOT_DIR}/usr/include/libsandbox.h
	@if [ -n "${EDEN_SDKROOT}" ] && [ -d "${EDEN_SDKROOT}/usr/lib" ]; then \
		mkdir -p ${EDEN_SDKROOT}/usr/include; \
		cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/libsandbox.1.dylib; \
		ln -sf libsandbox.1.dylib ${EDEN_SDKROOT}/usr/lib/libsandbox.dylib; \
		cp -f ${.CURDIR}/libsandbox.h ${EDEN_SDKROOT}/usr/include/libsandbox.h; \
	fi

.include <bsd.obj.mk>
