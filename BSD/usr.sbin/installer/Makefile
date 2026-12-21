# SPDX-License-Identifier: MPL-2.0
.include <src.opts.mk>

SUBDIR =
PROG =	installer
SRCS =	installer.m
MK_WERROR = no
MAN =

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -fobjc-arc -fblocks -Wno-nullability-completeness
LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
           -fuse-ld=${LD} \
           -F${SYSROOT_DIR}/System/Library/Frameworks \
           -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
           -framework PackageKit -framework Foundation -framework CoreFoundation -lobjc

HAS_TESTS =

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/sbin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/sbin/

.include <bsd.prog.mk>
