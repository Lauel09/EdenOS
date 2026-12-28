# SPDX-License-Identifier: MPL-2.0
# PDDesignWareI2C, imported from PureDarwin (see Kernel/_PROVENANCE).

MK_WERROR = no
SUBDIR =
KEXT = PDDesignWareI2C
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = org.puredarwin.kext.PDDesignWareI2C
BUNDLE_VERSION = 1.0.0

CXXSTD = gnu++14
LDFLAGS = ${EXTRA_LDFLAGS}

SRCS = PDDesignWareI2C.cpp

CFLAGS = -Wno-implicit-int-conversion \
	-Wno-sign-conversion \
	-Wno-shorten-64-to-32 \
	-Wno-deprecated-declarations \
	-I${.CURDIR} \
	-I${.CURDIR:H}/PDI2CFamily/include \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${.CURDIR:H}/../xnu/iokit \
	-I${.CURDIR:H}/../xnu/osfmk \
	-I${.CURDIR:H}/../xnu/bsd \
	-I${.CURDIR:H}/../xnu/libkern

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
