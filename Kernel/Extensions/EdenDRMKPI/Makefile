# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
MK_WERROR = no
SUBDIR =
KEXT = EdenDRMKPI
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = org.edenos.driver.EdenDRMKPI
BUNDLE_VERSION = 1.0.0

CSTD = gnu11
CXXSTD = gnu++11

SRCS = eden_drm_core.c EdenDRMKPI.cpp

CFLAGS = -DPRIVATE=1 -D__PRIVATE_SPI__ \
	-Wno-implicit-int-conversion -Wno-sign-conversion \
	-Wno-deprecated-declarations -Wno-incompatible-library-redeclaration \
	-Wno-undef-prefix -Wno-shorten-64-to-32 -Wno-unused-variable \
	-Wno-unused-function -Wno-cast-qual \
	-I${.CURDIR} \
	-I${ROOT_SOURCE_DIR}/include \
	-I${.CURDIR}/../../xnu/iokit \
	-I${.CURDIR}/../../xnu/osfmk \
	-I${.CURDIR}/../../xnu/bsd \
	-I${.CURDIR}/../../xnu/libkern \
	-I${.CURDIR}/../../xnu/pexpert \
	-I${.CURDIR}/../../xnu \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>
