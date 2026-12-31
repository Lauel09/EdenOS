# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
SUBDIR =
KEXT = IOVirtIOFamily
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = org.puredarwin.iokit.IOVirtIOFamily
BUNDLE_VERSION = 1.0.0

CXXSTD = gnu++11

SRCS = IOVirtIOTransport.cpp IOVirtIOBridge.cpp IOVirtIOCompat.c \
	freebsd/dev/virtio/virtqueue.c \
	freebsd/dev/virtio/virtio.c \
	freebsd/dev/virtio/pci/virtio_pci.c \
	freebsd/dev/virtio/pci/virtio_pci_modern.c

CFLAGS = -DPRIVATE=1 -D__PRIVATE_SPI__ \
	-Wno-implicit-int-conversion -Wno-sign-conversion \
	-Wno-deprecated-declarations -Wno-incompatible-library-redeclaration \
	-Wno-undef-prefix -Wno-shorten-64-to-32 -Wno-unused-variable \
	-Wno-unused-function -Wno-cast-qual \
	-I${.CURDIR} \
	-I${.CURDIR}/compat \
	-I${.CURDIR}/freebsd \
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
.endif

.include <rvn.kext.mk>
