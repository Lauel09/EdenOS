# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Siddharth Upadhyay.

MK_WERROR = no
SUBDIR =
KEXT = EdenIntelHDA
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.edenos.driver.EdenIntelHDA
BUNDLE_VERSION = 1.0.0

CXXSTD = gnu++11

.PATH: ${.CURDIR}/freebsd_hda

SRCS = EdenIntelHDA.cpp freebsd_hda_codec.c

CFLAGS = -Wno-implicit-int-conversion \
	-Wno-sign-conversion \
	-Wno-deprecated-declarations \
	-Wno-incompatible-library-redeclaration \
	-Wno-undef-prefix \
	-I${.CURDIR} \
	-I${.CURDIR}/freebsd_hda \
	-I${.CURDIR:H}/IOAudioFamily \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${.CURDIR}/../../xnu/iokit \
	-I${.CURDIR}/../../xnu/osfmk \
	-I${.CURDIR}/../../xnu/bsd \
	-I${.CURDIR}/../../xnu/libkern \
	-I${.CURDIR}/../../xnu \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.else
CFLAGS += --target=x86_64-apple-darwin19
LDFLAGS += --target=x86_64-apple-darwin19
.endif

.include <rvn.kext.mk>
