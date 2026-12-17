MK_WERROR = no
SUBDIR =
KEXT = IOUSBFamily
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.ravynos.iokit.IOUSBFamily
BUNDLE_VERSION = 1.0.0

.PATH: ${.CURDIR}/src

SRCS = IOUSBBus.cpp IOUSBNub.cpp IOUSBController.cpp IOUSBControllerV2.cpp \
	IOUSBDevice.cpp IOUSBInterface.cpp IOUSBPipe.cpp IOUSBPipeV2.cpp \
	IOUSBCompositeDriver.cpp IOUSBFamily.cpp

SLF = /System/Library/Frameworks
CFLAGS = -Wno-implicit-int-conversion -Wno-inconsistent-missing-override \
	-Wno-sign-conversion -Wno-shadow -Wno-unused-parameter \
	-I${.CURDIR}/include \
	-I${.CURDIR}/include/IOKit/usb \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/iokit \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk
CXXFLAGS = ${CFLAGS} -std=c++11


# arm64 (TARGET_ARCH=arm64): cross-compile for aarch64 against the arm64
# SDK; board macro matches the A1 kernel config (makedefs/MakeInc.def:65).
# arm/machine_routines.h declares ml_install_interrupt_handler outside
# XNU_KERNEL_PRIVATE (unlike i386) using IOInterruptHandler from
# IOKit/IOInterrupts.h, which not every TU includes first; force it.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
# XNU_KERNEL_PRIVATE + CONFIG_EMBEDDED + ravyn-arm64-embedded.h match the embedded kernel build (OSMetaClass.h): vtable padding 0.
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED -DXNU_KERNEL_PRIVATE \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/ravyn-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>
