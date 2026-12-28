MK_WERROR = no
SUBDIR =
KEXT = IOHIDFamily
BUNDLE_IDENTIFIER = com.apple.iokit.IOHIDFamily
BUNDLE_VERSION = 1.5.2
INFO_PLIST = IOHIDFamily/Info-IOHIDFamily.plist
KERNEL_PRIVATE = yes

SRCS = \
        IOHIDSystem/IOHIDevice.cpp \
        IOHIDSystem/IOHIKeyboard.cpp \
        IOHIDSystem/IOHIKeyboardMapper.cpp \
        IOHIDSystem/IOBSDConsole.cpp \
        IOHIDSystem/IOFixed64.cpp \
        IOHIDSystem/IOFixedPoint64.cpp \
        IOHIDSystem/IOHIDPrivate.cpp \
        IOHIDSystem/IOHIDSystem.cpp \
        IOHIDSystem/IOHIDSystemCursorHelper.cpp \
        IOHIDSystem/IOHIPointing.cpp \
        IOHIDSystem/IOHIDUserClient.cpp \
        IOHIDSystem/IOHIDWorkLoop.cpp \
        \
        IOHIDFamily/IOHIDEvent.cpp \
        IOHIDFamily/IOHIDFamilyPrivate.cpp \
        IOHIDFamily/IOHIDResource.cpp \
        IOHIDFamily/IOHIDDevice.cpp

# W2 (CANON Phase 4A): the modern IOHIDEventService stack
# (dispatch -> IOHIDEventServiceUserClient queues -> hidd) builds on both
# arches; IOHIDDevice.cpp (common SRCS) needs its classes on x86_64 too.
# File set mirrors REAL_SRCS in IOHIDSystem/Makefile minus duplicates
# already in SRCS.
SRCS += \
	IOHIDFamily/IOHIDEventServiceFastPathUserClient.cpp \
	IOHIDFamily/IOHIDEventServiceUserClient.cpp \
	IOHIDFamily/IOHIDLibUserClient.cpp \
	IOHIDFamily/IOHIDEventQueue.cpp \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetButtonCaps.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetCaps.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetCollectionNodes.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetValueCaps.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDHasUsage.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDMaxUsageListLength.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDNextItem.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDOpenCloseDescriptor.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDParseDescriptor.c \
	IOHIDFamily/IOHIDElementContainer.cpp \
	IOHIDSystem/IOHIDDescriptorParser/HIDProcessCollection.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDProcessGlobalItem.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDProcessLocalItem.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDProcessMainItem.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDProcessReportItem.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDUsageInRange.c \
	IOHIDFamily/IOHIDDeviceElementContainer.cpp \
	IOHIDSystem/IOHIDDescriptorParser/PoolAlloc.c \
	IOHIDSystem/IOHIDIO.cpp \
	IOHIDFamily/IOHIDElementPrivate.cpp \
	IOHIDFamily/IOHIDInterface.cpp \
	IOHIDFamily/IOHIDActionQueue.cpp \
	IOHIDFamily/IOHIDProviderPropertyMerger.cpp \
	IOHIDSystem/IOHIDDescriptorParser/HIDCountDescriptorItems.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetReportLength.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDIsButtonOrValue.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDCheckReport.c \
	IOHIDFamily/IOHIDEventSource.cpp \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetButtonsOnPage.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetButtons.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetUsageValue.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetUsageValueArray.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetNextUsageValueInfo.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetNextButtonInfo.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDGetData.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDInitReport.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDPostProcessRIValue.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDPutData.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDScaleUsageValue.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDUsageListDifference.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDUsageAndPageFromIndex.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDSetUsageValueArray.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDSetUsageValue.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDSetScaledUsageValue.c \
	IOHIDSystem/IOHIDDescriptorParser/HIDSetButtons.c \
	IOHIDFamily/Cosmo_USB2ADB.c \
	IOHIDFamily/IOHIDConsumer.cpp \
	IOHIDFamily/IOHIDKeyboard.cpp \
	IOHIDFamily/IOHIDPointing.cpp \
	IOHIDSystem/IOHIDPointingDevice.cpp \
	IOHIDSystem/IOHIDKeyboardDevice.cpp \
	IOHIDSystem/IOHIDDeviceShim.cpp \
	IOHIDSystem/IOHITablet.cpp \
	IOHIDSystem/IOHITabletPointer.cpp \
	IOHIDFamily/IOHIDEventServiceQueue.cpp \
	IOHIDFamily/IOHIDEventService.cpp

CSTD = none
CXXSTD = gnu++98

SLF = /System/Library/Frameworks
CFLAGS = -Wno-implicit-int-conversion -Wno-sign-conversion \
        -Wno-elaborated-enum-base -Wno-nullability-completeness \
	-DAVAILABLE_MAC_OS_X_VERSION_10_13_AND_LATER="" -DPRIVATE \
        -DOMITPENDINGKEYCAPS \
	-I${.CURDIR}/IOHIDSystem -I${.CURDIR} -I${.CURDIR}/IOHIDFamily \
	-I${.CURDIR:H}/IOGraphics/IOGraphicsFamily \
	-I${.CURDIR}/IOHIDSystem/IOKit/hidsystem \
        -I${EDEN_SDKROOT}/usr/local/include/kernel \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/iokit \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/bsd \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/libkern \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/iokit \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/san \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/security \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	${CFLAGS.${.TARGET}}

LDFLAGS = -mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${EDEN_SDKROOT} \
	-fuse-ld=${LD}

CFLAGS.IOHIDSystem.o = -include${.CURDIR}/IOHIDFamily/IOHIDElement.h
CFLAGS.IOHIDDevice.o = -include${.CURDIR}/IOHIDFamily/IOHIDDevice.h

all: copyheaders

copyheaders:
	cp -fv ${.CURDIR}/IOHIDFamily/IOHIDInterface.h \
	    ${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/hid/
	mkdir -p ${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/usb
	touch ${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/usb/IOUSBHostFamily.h
	mkdir -p ${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/hidsystem
	cp -fv ${.CURDIR}/IOHIDFamily/IOHIDUsageTables.h \
	    ${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/hidsystem
	mkdir -p ${EDEN_SDKROOT}/usr/local/include/kernel/IOKit/hid
	cp -fv ${.CURDIR}/IOHIDFamily/*.h ${EDEN_SDKROOT}/usr/local/include/kernel/IOKit/hid/
	mkdir -p ${EDEN_SDKROOT}/usr/local/include/kernel/IOKit/hidevent
	cp -fv ${.CURDIR}/IOHIDFamily/*.h ${EDEN_SDKROOT}/usr/local/include/kernel/IOKit/hidevent/

SUBDIR = IOHIDSystem
#SUBDIR += HID

.include <bsd.subdir.mk>

# arm64 (TARGET_ARCH=arm64): see IOStorageFamily/Makefile.
# usr/include/i386/endian.h -> arm/endian.h in the arm64 SDK.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS := ${CFLAGS:N*i386/endian.h}
# XNU_KERNEL_PRIVATE + CONFIG_EMBEDDED match the embedded BCM2837 kernel (OSMetaClass.h:161/171): vtable padding 0. eden-arm64-private.h supplies C11 atomics + kqueue_id_t for the private/EXPORT_HDRS headers (TARGET_OS_IPHONE=1 breaks IOHIDSystem.cpp: SDK IOHIDEvent.h redefines the in-tree class).
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED -DXNU_KERNEL_PRIVATE \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/iokit \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-private.h \
	-include${EDEN_SDKROOT}/usr/include/arm/endian.h \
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


