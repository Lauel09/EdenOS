# EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
# EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
# Licensed under this file's existing license terms.

MK_WERROR = no
SUBDIR =
KEXT = EdenVirtIOHID
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.edenos.driver.EdenVirtIOHID
BUNDLE_VERSION = 1.0.0

CXXSTD = gnu++11

SRCS = EdenVirtIOHID.cpp

CFLAGS = -Wno-implicit-int-conversion \
	-Wno-sign-conversion \
	-Wno-deprecated-declarations \
	-Wno-incompatible-library-redeclaration \
	-Wno-undef-prefix \
	-I${.CURDIR} \
	-I${.CURDIR:H}/ApplePS2Controller \
	-I${.CURDIR:H}/IOHIDFamily \
	-I${.CURDIR:H}/IOHIDFamily/IOHIDSystem \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${.CURDIR}/../../xnu/iokit \
	-I${.CURDIR}/../../xnu/osfmk \
	-I${.CURDIR}/../../xnu/bsd \
	-I${.CURDIR}/../../xnu/libkern \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
	-DRAVYN_W2_MODERN_HID=1

# arm64 (TARGET_ARCH=arm64): cross-compile for aarch64 against the arm64
# SDK; board macro matches the A1 kernel config, CONFIG_EMBEDDED matches the
# embedded BCM2837 OSMetaClass vtable padding (same as IOStorageFamily).
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>

# Explicit header dependency so edits to EdenVirtIOHIDScroll.h always recompile
# EdenVirtIOHID.o and restage EdenVirtIOHID.kext on incremental bmake builds.
EdenVirtIOHID.o: ${.CURDIR}/EdenVirtIOHIDScroll.h
