# SPDX-License-Identifier: MPL-2.0
FRAMEWORK=Accelerate
FMWK_VERSION=A

SRCS= vDSP.c vImage.c cblas.c
HEADERS= Accelerate.h vDSP.h vImage.h cblas.h

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

CFLAGS+= ${FMWK_CFLAGS} -I${.CURDIR} -I${.CURDIR:H} -Wno-error=strict-prototypes \
	-Wno-error=expansion-to-defined
LDFLAGS+= -lSystem

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks

.include <rvn.framework.mk>
