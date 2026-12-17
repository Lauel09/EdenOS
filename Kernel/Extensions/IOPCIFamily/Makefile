MK_WERROR = no
SUBDIR =
KEXT = IOPCIFamily
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.apple.iokit.IOPCIFamily
BUNDLE_VERSION = 2.9
KERNEL_PRIVATE = yes

SRCS = IOPCIBridge.cpp \
	IOPCIDevice.cpp \
	IOPCIDeviceI386.cpp \
	IOPCIConfigurator.cpp \
	IOPCIDeviceMappedIO.cpp \
	IOPCIRange.cpp \
	IOPCIMessagedInterruptController.cpp
#	PCIDriverKit/IOPCIDevice.iig

CFLAGS = -DPRIVATE=1 -DXNU_KERNEL_PRIVATE -DACPI_SUPPORT=1 \
	-Wno-implicit-int-conversion \
	-Wno-inconsistent-missing-override \
	-Wno-sign-conversion -Wno-shadow \
	-I${.CURDIR} -I${.CURDIR}/../../xnu/osfmk \
	-I${.CURDIR}/../../xnu/pexpert \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/pexpert \
	-I${.CURDIR}/../../xnu/bsd \
	-I${.CURDIR}/../../xnu/iokit \
	-I${.CURDIR}/../../xnu/libkern \
	-I${.CURDIR}/../../xnu \
	-I${.CURDIR:H}/IOACPIFamily/include \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/libkern \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/EXTERNAL_HEADERS ${CFLAGS.${.TARGET:T}}

CXXSTD = gnu++11
CSTD = gnu11

CFLAGS.IOPCIDevice.o = -include${.CURDIR}/iig_shims.h


#add_library(PCIDriverKitPEX8733 STATIC
#	./PEX8733/PCIDriverKitPEX8733/PCIDriverKitPEX8733.iig
#	./PEX8733/PCIDriverKitPEX8733/PCIDriverKitPEX8733.cpp
#)
#add_library(PCIDriverKit STATIC
#	./IOPCIDevice.cpp
#	./PCIDriverKit/IOPCIDevice.iig
#)


# arm64 (TARGET_ARCH=arm64): cross-compile for aarch64 against the arm64
# SDK; board macro matches the A1 kernel config (makedefs/MakeInc.def:65).
# arm/machine_routines.h declares ml_install_interrupt_handler outside
# XNU_KERNEL_PRIVATE (unlike i386) using IOInterruptHandler from
# IOKit/IOInterrupts.h, which not every TU includes first; force it.
# EXTERNAL_HEADERS stays for both arches (x86 line above): libkern aes.h
# needs <corecrypto/ccmode.h> from there, and the in-tree
# TargetConditionals.h now has the __arm64__ branch (A1,
# EXTERNAL_HEADERS/TargetConditionals.h:160).
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
# CONFIG_EMBEDDED matches the embedded BCM2837 kernel (OSMetaClass.h:161): vtable padding 0.
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-I${EDEN_SDKROOT}/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders \
	-I${EDEN_SDKROOT}/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
# EdenPCIECAMBridge (lane A7, ravyn file): ECAM host bridge, arm64 only.
SRCS += EdenPCIECAMBridge.cpp

# 12377 kernel headers: OSMetaClassBase::_ptmf2ptf lost its arm64 PAC
# discriminator argument. XNU12377_HDRS is prepended so OSMemberFunctionCast
# binds the two-argument form the 12377 kernel exports.
.if defined(XNU12377_HDRS)
CFLAGS := -I${XNU12377_HDRS} ${CFLAGS}
.endif
.endif

.include <rvn.kext.mk>
