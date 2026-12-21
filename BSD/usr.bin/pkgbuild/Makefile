# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
PROG =	pkgbuild
SRCS =	pkgbuild.c pbzx.c
MAN =

CFLAGS += -I${SYSROOT_DIR}/usr/include -I${.CURDIR}/../../../contrib/libarchive/libarchive -I${.CURDIR}/../../../Libraries/zlib
LDFLAGS += -L${SYSROOT_DIR}/usr/lib -lxar -lbom -larchive -llzma -lz -lcrypto

.include <bsd.prog.mk>
