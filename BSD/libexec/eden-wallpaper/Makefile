# SPDX-License-Identifier: MPL-2.0
# /usr/libexec/eden-wallpaper -- unprivileged wallpaper decode helper.
SUBDIR =
MK_WERROR = no
WFORMAT = 0

PROG=	eden-wallpaper
SRCS=	eden-wallpaper.c ../../../CoreServices/cfprefsd/bplist.c
MAN=

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${.CURDIR}/../../../CoreServices/cfprefsd \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -F${SYSROOT_DIR}/System/Library/Frameworks
LDADD = -framework ImageIO -framework CoreGraphics -framework CoreFoundation

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/libexec
	cp -f ${PROG} ${SYSROOT_DIR}/usr/libexec/${PROG}
	chmod 0555 ${SYSROOT_DIR}/usr/libexec/${PROG}

.include <bsd.prog.mk>
