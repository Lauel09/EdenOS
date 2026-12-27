# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# BSD/usr.bin/apptrace/Makefile

MK_WERROR = no
PROG = apptrace
SRCS = main.c util.c proc_track.c analyze.c zip_export.c
MAN =

EDEN_BUILD_COMMIT != git -C ${.CURDIR} rev-parse --short=12 HEAD 2>/dev/null || echo unknown

CFLAGS += --sysroot=${EDEN_SDKROOT} -std=c11 -O2 -Wall -Wextra -Wno-nullability-completeness \
          -D_DARWIN_C_SOURCE \
          -DEDEN_BUILD_COMMIT=\"${EDEN_BUILD_COMMIT}\" \
          -I${.CURDIR}/../../../include \
          -I${ROOT_SOURCE_DIR}/Libraries/zlib \
          -I${EDEN_SDKROOT}/usr/include \
          -I${SYSROOT_DIR}/usr/include \
          -iframework ${SYSROOT_DIR}/System/Library/Frameworks \
          -iframework ${EDEN_SDKROOT}/System/Library/Frameworks
.if "${TARGET_ARCH:Ux86_64}" == "x86_64" || "${TARGET_ARCH:U}" == "amd64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
LDFLAGS += --sysroot=${EDEN_SDKROOT} -F${SYSROOT_DIR}/System/Library/Frameworks \
           -L${EDEN_SDKROOT}/usr/lib -L${SYSROOT_DIR}/usr/lib
LDADD = -framework CoreFoundation -lz -lSystem

.include <bsd.prog.mk>
