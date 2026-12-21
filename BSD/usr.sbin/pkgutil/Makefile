# SPDX-License-Identifier: MPL-2.0
.include <src.opts.mk>

SUBDIR =
PROG =	pkgutil
SRCS =	pkgutil.m
MK_WERROR = no
MAN =

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -I${SYSROOT_DIR}/usr/include \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -fobjc-arc -fblocks -Wno-nullability-completeness
LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
           -fuse-ld=${LD} \
           -L${SYSROOT_DIR}/usr/lib \
           -F${SYSROOT_DIR}/System/Library/Frameworks \
           -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
           -framework PackageKit -framework Foundation -framework CoreFoundation \
           -lxar -lbom -lobjc

HAS_TESTS =

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/sbin ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/sbin/
	ln -sfn ../sbin/pkgutil ${SYSROOT_DIR}/usr/bin/pkgutil

.include <bsd.prog.mk>
