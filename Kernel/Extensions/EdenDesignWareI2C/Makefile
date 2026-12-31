# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# DesignWare I2C controller, ported from OpenBSD (see Kernel/_PROVENANCE).
MK_WERROR = no
SUBDIR =
KEXT = EdenDesignWareI2C
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.edenos.driver.EdenDesignWareI2C
BUNDLE_VERSION = 1.0.0

CXXSTD = gnu++14

SRCS = EdenDesignWareI2C.cpp dwiic.c

CFLAGS = -Wno-implicit-int-conversion \
	-Wno-sign-conversion \
	-Wno-deprecated-declarations \
	-I${.CURDIR} \
	-I${.CURDIR:H}/PDI2CFamily/include \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${.CURDIR}/../../xnu/iokit \
	-I${.CURDIR}/../../xnu/osfmk \
	-I${.CURDIR}/../../xnu/bsd \
	-I${.CURDIR}/../../xnu/libkern \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk

.if !empty(EXTRA_LDFLAGS)
LDFLAGS += ${EXTRA_LDFLAGS}
.endif

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.else
CFLAGS += --target=x86_64-apple-darwin19 -mno-avx -mno-avx2 -mno-fma
LDFLAGS += --target=x86_64-apple-darwin19
.endif

.include <rvn.kext.mk>
