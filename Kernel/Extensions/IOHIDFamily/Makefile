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
        IOHIDFamily/IOHIDDeviceMeta.cpp

CSTD = none
CXXSTD = none

SLF = /System/Library/Frameworks
CFLAGS = -Wno-implicit-int-conversion -Wno-sign-conversion \
        -Wno-elaborated-enum-base -Wno-nullability-completeness \
	-DAVAILABLE_MAC_OS_X_VERSION_10_13_AND_LATER="" -DPRIVATE \
        -DOMITPENDINGKEYCAPS \
	-I${.CURDIR}/IOHIDSystem -I${.CURDIR} -I${.CURDIR}/IOHIDFamily \
	-I${.CURDIR}/IOHIDSystem/IOKit/hidsystem \
        -I${RAVYN_SDKROOT}/usr/local/include/kernel \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/iokit \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/bsd \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/libkern \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/san \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/security \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-include${RAVYN_SDKROOT}/usr/include/i386/endian.h \
	-include${RAVYN_SDKROOT}/usr/local/include/kernel/os/object.h \
	${CFLAGS.${.TARGET}}

LDFLAGS = -mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${RAVYN_SDKROOT} \
	-fuse-ld=${LD}

CFLAGS.IOHIDSystem.o = -include${.CURDIR}/IOHIDFamily/IOHIDElement.h
CFLAGS.IOHIDDevice.o = -include${.CURDIR}/IOHIDFamily/IOHIDDevice.h

all: copyheaders

copyheaders:
	cp -fv ${.CURDIR}/IOHIDFamily/IOHIDInterface.h \
	    ${RAVYN_SDKROOT}${SLF}/IOKit.framework/Headers/hid/
	mkdir -p ${RAVYN_SDKROOT}${SLF}/IOKit.framework/Headers/usb
	touch ${RAVYN_SDKROOT}${SLF}/IOKit.framework/Headers/usb/IOUSBHostFamily.h
	mkdir -p ${RAVYN_SDKROOT}${SLF}/IOKit.framework/Headers/hidsystem
	cp -fv ${.CURDIR}/IOHIDFamily/IOHIDUsageTables.h \
	    ${RAVYN_SDKROOT}${SLF}/IOKit.framework/Headers/hidsystem

SUBDIR = IOHIDSystem
#SUBDIR += HID

.include <bsd.subdir.mk>

# arm64 (TARGET_ARCH=arm64): see IOStorageFamily/Makefile.
# usr/include/i386/endian.h -> arm/endian.h in the arm64 SDK.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS := ${CFLAGS:N*i386/endian.h}
# XNU_KERNEL_PRIVATE + CONFIG_EMBEDDED match the embedded BCM2837 kernel (OSMetaClass.h:161/171): vtable padding 0. ravyn-arm64-private.h supplies C11 atomics + kqueue_id_t for the private/EXPORT_HDRS headers (TARGET_OS_IPHONE=1 breaks IOHIDSystem.cpp: SDK IOHIDEvent.h redefines the in-tree class).
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_BCM2837 -DCONFIG_EMBEDDED -DXNU_KERNEL_PRIVATE \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/ravyn-arm64-private.h \
	-include${RAVYN_SDKROOT}/usr/include/arm/endian.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>


