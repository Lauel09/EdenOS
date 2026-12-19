# SPDX-License-Identifier: MPL-2.0
FRAMEWORK=Accelerate
FMWK_VERSION=A

SRCS= vDSP.c vImage.c cblas.c
HEADERS= Accelerate.h vDSP.h vImage.h cblas.h

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
TARGET_TRIPLE = aarch64-apple-darwin
.else
TARGET_TRIPLE = x86_64-apple-darwin
.endif
CFLAGS+= ${FMWK_CFLAGS} --target=${TARGET_TRIPLE} -I${.CURDIR} -I${.CURDIR:H} -Wno-error=strict-prototypes \
	-Wno-error=expansion-to-defined
LDFLAGS+= --target=${TARGET_TRIPLE} -lSystem

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks

.include <rvn.framework.mk>
