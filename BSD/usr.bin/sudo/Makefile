# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# sudo(8): EdenOS-native privilege escalation backed by /usr/libexec/eden-auth
# and /etc/sudoers.
SUBDIR =
MK_WERROR = no

PROG=	sudo
SRCS=	sudo_eden.c sudo_policy.c
MAN=

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-std=c11 -O2 -Wall -Wextra -Wno-nullability-completeness
.if "${TARGET_ARCH}" == "amd64" || "${TARGET_ARCH}" == "x86_64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/
	chmod 4755 ${SYSROOT_DIR}/usr/bin/sudo

.include <bsd.prog.mk>
