# SPDX-License-Identifier: MPL-2.0
# /usr/libexec/eden-auth — local password verification & atomic update helper.
SUBDIR =
MK_WERROR = no
WFORMAT = 0

PROG=	eden-auth
SRCS=	eden-auth.c
MAN=

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/libexec
	cp -f ${PROG} ${SYSROOT_DIR}/usr/libexec/${PROG}
	chmod 0555 ${SYSROOT_DIR}/usr/libexec/${PROG}

.include <bsd.prog.mk>
