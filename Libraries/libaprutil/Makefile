# SPDX-License-Identifier: Apache-2.0
# /usr/lib/libaprutil-1.0.dylib -- Apache APR-util base64 ABI library for EdenOS.

MK_WERROR = no
MK_OBJC_RUNTIME = no
LIB = aprutil-1

SRCS = apr_base64.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-std=c11 -fPIC -O2 -Wall -Wextra \
	-I${.CURDIR}

.if "${TARGET_ARCH}" == "amd64" || "${TARGET_ARCH}" == "x86_64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -dynamiclib \
	-Wl,-install_name,/usr/lib/libaprutil-1.0.dylib \
	-Wl,-compatibility_version,4.0.0 \
	-Wl,-current_version,4.0.0 \
	-L${EDEN_SDKROOT}/usr/lib -lSystem

all: ${.OBJDIR}/lib${LIB}.0.dylib

${.OBJDIR}/lib${LIB}.0.dylib: ${SRCS:.c=.o}
	${CC} ${LDFLAGS} -o ${.TARGET} ${SRCS:.c=.o}
	mkdir -p ${SYSROOT_DIR}/usr/lib ${SYSROOT_DIR}/usr/include/apr-1
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/libaprutil-1.0.dylib
	ln -sf libaprutil-1.0.dylib ${SYSROOT_DIR}/usr/lib/libaprutil-1.dylib
	cp -f ${.CURDIR}/apr_base64.h ${SYSROOT_DIR}/usr/include/apr-1/apr_base64.h
	@if [ -n "${EDEN_SDKROOT}" ] && [ -d "${EDEN_SDKROOT}/usr/lib" ]; then \
		mkdir -p ${EDEN_SDKROOT}/usr/include/apr-1; \
		cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/libaprutil-1.0.dylib; \
		ln -sf libaprutil-1.0.dylib ${EDEN_SDKROOT}/usr/lib/libaprutil-1.dylib; \
		cp -f ${.CURDIR}/apr_base64.h ${EDEN_SDKROOT}/usr/include/apr-1/apr_base64.h; \
	fi

.include <bsd.obj.mk>
