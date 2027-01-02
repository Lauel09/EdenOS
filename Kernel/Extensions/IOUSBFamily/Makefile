MK_WERROR = no
SUBDIR =
KEXT = IOUSBFamily
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.edenos.iokit.IOUSBFamily
BUNDLE_VERSION = 1.0.0

.PATH: ${.CURDIR}/src ${.CURDIR}/glue ${.CURDIR}/freebsd/dev/usb \
	${.CURDIR}/freebsd/dev/usb/controller ${.CURDIR}/freebsd/dev/usb/quirk \
	${.CURDIR}/freebsd/dev/usb/input ${.CURDIR}/freebsd/dev/usb/storage ${.CURDIR}/freebsd/dev/hid

# The FreeBSD USB stack (freebsd/, unchanged) and the C glue that runs it.
FBSD_SRCS = \
	freebsd/dev/hid/hid.c \
	freebsd/dev/usb/input/usbhid.c \
	freebsd/dev/usb/storage/umass.c \
	freebsd/dev/usb/controller/usb_controller.c \
	freebsd/dev/usb/controller/xhci.c \
	freebsd/dev/usb/controller/xhci_pci.c \
	freebsd/dev/usb/quirk/usb_quirk.c \
	freebsd/dev/usb/usb_busdma.c \
	freebsd/dev/usb/usb_core.c \
	freebsd/dev/usb/usb_debug.c \
	freebsd/dev/usb/usb_device.c \
	freebsd/dev/usb/usb_dynamic.c \
	freebsd/dev/usb/usb_error.c \
	freebsd/dev/usb/usb_handle_request.c \
	freebsd/dev/usb/usb_hid.c \
	freebsd/dev/usb/usb_hub.c \
	freebsd/dev/usb/usb_lookup.c \
	freebsd/dev/usb/usb_msctest.c \
	freebsd/dev/usb/usb_parse.c \
	freebsd/dev/usb/usb_process.c \
	freebsd/dev/usb/usb_request.c \
	freebsd/dev/usb/usb_transfer.c \
	freebsd/dev/usb/usb_util.c \
	glue/eden_hid_input.c \
	glue/eden_usb_bus.c \
	glue/eden_usb_dev.c \
	glue/eden_usb_events.c \
	glue/eden_usb_hid.c \
	glue/eden_usb_modules.c \
	glue/eden_usb_newbus.c \
	glue/eden_usb_scsi.c \
	glue/eden_usb_sync.c

SRCS = ${FBSD_SRCS:T} EdenUSBController.cpp EdenUSBBus.cpp EdenUSBHID.cpp EdenUSBDisk.cpp eden_usb_osdep.cpp IOUSBBus.cpp IOUSBNub.cpp \
	IOUSBDevice.cpp IOUSBInterface.cpp IOUSBPipe.cpp IOUSBPipeV2.cpp \
	IOUSBCompositeDriver.cpp IOUSBFamily.cpp

SLF = /System/Library/Frameworks
CFLAGS = -Wno-implicit-int-conversion -Wno-inconsistent-missing-override \
	-Wno-sign-conversion -Wno-shadow -Wno-unused-parameter \
	-DRAVYN_W2_MODERN_HID=1 \
	-I${.CURDIR:H}/IOHIDFamily \
	-I${.CURDIR:H}/IOHIDFamily/IOHIDSystem \
	-I${.CURDIR:H}/IOHIDFamily/IOHIDFamily \
	-I${.CURDIR}/include \
	-I${.CURDIR}/include/IOKit/usb \
	-iquote ${.CURDIR}/compat -iquote ${.CURDIR}/glue \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${.CURDIR:H}/IOStorageFamily \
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
# XNU_KERNEL_PRIVATE + CONFIG_EMBEDDED + eden-arm64-embedded.h match the embedded kernel build (OSMetaClass.h): vtable padding 0.
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED -DXNU_KERNEL_PRIVATE \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
FBSD_ARCH = --target=aarch64-apple-darwin19
.endif

# No XNU headers: the FreeBSD sources see only compat/ and freebsd/. Hidden
# visibility keeps their bus, mtx and libc names out of the kext's exports.
FBSD_CFLAGS = ${FBSD_ARCH} -std=gnu11 -O2 -g -mkernel -ffreestanding \
	-fno-builtin -fno-common -nostdlibinc -fvisibility=hidden \
	-mmacos-version-min=10.15 -D_KERNEL -DKERNEL \
	-DUSB_GLOBAL_INCLUDE_FILE=\"eden_usb_global.h\" \
	-I${.CURDIR}/compat -I${.CURDIR}/freebsd -I${.CURDIR}/freebsd/dev/usb \
	-Wall -Wno-unused-function -Wno-unused-variable \
	-Wno-address-of-packed-member

.include <rvn.kext.mk>

.for src in ${FBSD_SRCS}
${src:T:R}.o: ${.CURDIR}/${src}
	${CC} ${FBSD_CFLAGS} -c ${.CURDIR}/${src} -o ${.TARGET}
.endfor
