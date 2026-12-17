MK_WERROR = no
SUBDIR =
KEXT = IONetworkingFamily
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.apple.iokit.IONetworkingFamily
BUNDLE_VERSION = 3.4
KERNEL_PRIVATE = yes

SRCS = IOEthernetController.cpp \
	IOEthernetInterface.cpp \
	IOKernelDebugger.cpp \
	IOMbufMemoryCursor.cpp \
	IONetworkController.cpp \
	IONetworkData.cpp \
	IONetworkInterface.cpp \
	IONetworkMedium.cpp \
	IONetworkStack.cpp \
	IONetworkUserClient.cpp \
	IOOutputQueue.cpp \
	IOPacketQueue.cpp

CFLAGS = -DPRIVATE=1 -D__PRIVATE_SPI__ -DIOASSERT=1 -DXNU_KERNEL_PRIVATE \
	-Wno-implicit-int-conversion \
	-Wno-sign-conversion -Wno-shadow -Wno-four-char-constants \
	-Wno-error=c++11-narrowing \
	-I${.CURDIR} -I${.CURDIR}/IOKit/network -I${.CURDIR}/../../xnu/osfmk \
	-I${.CURDIR}/../../xnu/pexpert \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/pexpert \
	-I${.CURDIR}/../../xnu/bsd \
	-I${.CURDIR}/../../xnu/iokit \
	-I${.CURDIR}/../../xnu/libkern \
	-I${.CURDIR}/../../xnu \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/libkern \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/EXTERNAL_HEADERS ${CFLAGS.${.TARGET:T}}

CXXSTD = gnu++11
CSTD = gnu11

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/ravyn-arm64-embedded.h \
	-I${RAVYN_SDKROOT}/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders \
	-I${RAVYN_SDKROOT}/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19

# 12377 kernel headers: OSMetaClassBase::_ptmf2ptf lost its arm64 PAC
# discriminator argument. XNU12377_HDRS is prepended so OSMemberFunctionCast
# binds the two-argument form the 12377 kernel exports.
.if defined(XNU12377_HDRS)
CFLAGS := -I${XNU12377_HDRS} ${CFLAGS}
.endif
.endif

.include <rvn.kext.mk>
