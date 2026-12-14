# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
SUBDIR =
KEXT = PD6Probe
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = org.puredarwin.pd6.probe
BUNDLE_VERSION = 1.0
MAIN_FUNCTION = pd6_probe_start
KERNEL_PRIVATE = yes

SRCS = PD6Probe.cpp

XNU_HDRS ?= ${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS

CFLAGS = -DPRIVATE=1 -DXNU_KERNEL_PRIVATE -Wno-everything -I${.CURDIR} \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${SDKROOT}/System/Library/Frameworks/Kernel.framework/Versions/A/Headers \
	-I${SDKROOT}/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders \
	-I${XNU_HDRS} -I${XNU_HDRS}/osfmk -I${XNU_HDRS}/iokit \
	-I${XNU_HDRS}/pexpert -I${XNU_HDRS}/bsd \
	-I${XNU_HDRS}/san

CXXSTD = gnu++14
CSTD = gnu11

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_BCM2837 \
	-DCONFIG_EMBEDDED
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>
