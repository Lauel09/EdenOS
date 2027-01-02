MK_WERROR = no
# IOKitUser's .m/.mm sources use CF/objc runtime only; do not append
# -framework Foundation, which is not built until the Foundation milestone.
MK_OBJC_RUNTIME = no
FRAMEWORK = IOKit
FMWK_VERSION = A
INFO_PLIST = Info.plist
INSTALL_NAME_DIR = /System/Library/Frameworks/IOKit.framework/Versions/A

.PATH: ${.OBJDIR}
SRCS = \
        stubs/energytrace.c \
        stubs/state_private.c \
        stubs/msgtracer_client.c \
	iokitmig64.c \
	powermanagement.c \
	kextmanager_mig.c \
	hid.subproj/IOHIDEventObjc.m \
	hid.subproj/IOHIDServiceObjc.m \
	hid.subproj/IOHIDSessionObjc.m \
	hid.subproj/IOHIDConnectionObjc.m \
	hid.subproj/IOHIDElementObjc.mm \
	hid.subproj/IOHIDServiceClientObjc.m \
	hid.subproj/IOHIDDeviceObjc.mm \
	hid.subproj/HIDEventBase.mm \
	hid.subproj/HIDServiceBase.m \
	hid.subproj/HIDSessionBase.m \
	hid.subproj/HIDConnectionBase.m \
	hid.subproj/HIDElementBase.mm \
	hid.subproj/HIDServiceClientBase.m \
	hid.subproj/HIDDeviceBase.mm \
	kext.subproj/cross_link.c \
	IOCFSerialize.c \
	IOCFUnserialize.tab.c \
	IOKitLib.c \
	IOCFURLAccess.c \
	hid.subproj/IOHIDAnalytics.c \
	IODataQueueClient.c \
	IOCFPlugIn.c \
	IOTrap.s \
	pwr_mgt.subproj/IOPMLib.c \
	pwr_mgt.subproj/IOPMEnergyPrefs.c \
	pwr_mgt.subproj/IOPMAutoWake.c \
	pwr_mgt.subproj/IOPMRepeatingPower.c \
	pwr_mgt.subproj/IOPMUPSPrefs.c \
	usb.subproj/IOUSBLib.c \
	network.subproj/IONetworkLib.c \
	graphics.subproj/IOAccelSurfaceControl.c \
	graphics.subproj/IOGraphicsLib.c \
	graphics.subproj/IODisplayLib.c \
	hidsystem.subproj/IOEventStatusAPI.cpp \
	kext.subproj/AdjustForNewSegmentLocation.cpp \
	hidsystem.subproj/IOHIDLib.cpp \
	kext.subproj/KextManager.c \
	ps.subproj/IOPowerSources.c \
	hid.subproj/IOHIDServiceConnectionCache.c \
	ps.subproj/IOPowerSourcesPrivate.c \
	pwr_mgt.subproj/IOPMLibPrivate.c \
	IOSystemConfiguration.c \
	hid.subproj/IOHIDValue.cpp \
	hid.subproj/IOHIDSessionFilter.c \
	hid.subproj/IOHIDElement.cpp \
	kext.subproj/fat_util.c \
	kext.subproj/macho_util.c \
	hid.subproj/IOHIDDevice.cpp \
	hid.subproj/IOHIDServiceKeys.c \
	hid.subproj/IOHIDLibPrivate.cpp \
	hid.subproj/IOHIDManager.cpp \
	hid.subproj/IOHIDQueue.cpp \
	hid.subproj/IOHIDTransaction.cpp \
	hid.subproj/IOHIDEvent.cpp \
	hid.subproj/IOHIDEventSystem.c \
	hid.subproj/IOHIDConnectionFilter.c \
	hid.subproj/IOHIDEventSystemClient.c \
	hid.subproj/IOHIDNotification.c \
	hid.subproj/IOHIDService.c \
	hid.subproj/IOHIDSession.c \
	hid.subproj/IOHIDEventQueue.c \
	pwr_mgt.subproj/IOPMPowerNotifications.c \
	kext.subproj/OSKextVersion.c \
	kext.subproj/misc_util.c \
	kext.subproj/printPList_new.c \
	IOMIGMachPort.c \
	kext.subproj/OSKext.c \
	hid.subproj/IOHIDEventSystemPrivate.c \
	kext.subproj/kextsplit.h \
	hid.subproj/IOHIDServiceFilter.c \
	hid.subproj/IOHIDServiceClient.c \
	hid.subproj/IOHIDEventSystemConnection.c \
	hid.subproj/IOHIDEventServer.c \
	pwr_mgt.subproj/IOPMAssertions.c \
	network.subproj/IOUserEthernetController.c \
	hid.subproj/IOHIDUserDevice.cpp \
	hid.subproj/IOHIDPlugins.c \
	platform.subproj/IOPlatformSupport.c

DEFS = -DAPPLE -DPRIVATE -D_ANSI_C_SOURCE -Dvolatile=__volatile \
	-DNO_SECURITY_FRAMEWORK \
	-DAVAILABLE_MAC_OS_X_VERSION_10_13_AND_LATER="" \
	-DAVAILABLE_MAC_OS_X_VERSION_10_15_AND_LATER="" \
	-DIOKIT -DTYPE_LONGLONG -DTARGET_OS_IOSMAC=0 \
	-DDISPATCH_MACH_SPI \
	-DOS_CRASH_ENABLE_EXPERIMENTAL_LIBTRACE \
	-DOS_OBJECT_USE_OBJC \
	-DHAVE_CFPLUGIN
#HAVE_CFURLACCESS

SLF = /System/Library/Frameworks

# Avoid setting a global standard level. We'll control it in file CFLAGS.
CSTD = none
CXXSTD = none

CFLAGS = ${DEFS} -fblocks --sysroot=${EDEN_SDKROOT} \
	-mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness \
	-Wno-implicit-function-declaration \
	-Wno-elaborated-enum-base -Wno-int-conversion
# CF_ENUM, rdar://121475724

CFLAGS += \
	-I${.CURDIR}/../xnu/osfmk \
	-idirafter${.CURDIR}/../xnu/libkern -I${.CURDIR}/../xnu/iokit \
	-I${.OBJDIR} \
	-I${EDEN_SDKROOT}/usr/local/include \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/private \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libdispatch/private \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/liblaunch \
	-idirafter${XNU_EXPORT_HDRS}/osfmk \
	-idirafter${XNU_EXPORT_HDRS}/san \
	-idirafter${ROOT_SOURCE_DIR}/Kernel/xnu/EXTERNAL_HEADERS \
	-I${EDEN_SDKROOT}${SLF}/System.framework/PrivateHeaders \
	-idirafter${EDEN_SDKROOT}${SLF}/Kernel.framework/Headers \
	${CFLAGS.${.TARGET:T}} \
	-include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${.CURDIR:H}/xnu/libkern/libkern/OSTypes.h \
	-include${EDEN_SDKROOT}/usr/include/MacTypes.h \
	-I${ROOT_SOURCE_DIR}/Frameworks/Security/header_symlinks \
	-I${ROOT_SOURCE_DIR}/Frameworks/Security/header_symlinks/macOS \
	-I${ROOT_SOURCE_DIR}/Frameworks \
	-I${ROOT_SOURCE_DIR}/Frameworks/Foundation/Headers

# macbuild: assembler flags must carry -DPRIVATE like CFLAGS (${DEFS}) do.
# mach/machine/syscall_sw.h (and the i386 header it includes) expose the
# kernel_trap macro only under PRIVATE; without it IOTrap.s reaches the
# assembler with kernel_trap unexpanded ("expected ')'").
ACFLAGS = -DPRIVATE --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}

CXXFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fcolor-diagnostics ${DEFS} ${CFLAGS.${.TARGET:T}} \
	-I${ROOT_SOURCE_DIR}/Frameworks	\
	-I${ROOT_SOURCE_DIR}/Frameworks/Foundation/Headers \
	-I${EDEN_SDKROOT}${SLF}/System.framework/PrivateHeaders \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/private

CFLAGS.msgtracer_client.o = -I${.CURDIR}
CFLAGS.IOMIGMachPort.o = -include${EDEN_SDKROOT}/usr/include/mach/error.h
CFLAGS.IOHIDElementObjc.o = -ObjC++ -Wno-missing-method-return-type
CFLAGS.IOHIDDeviceObjc.o = -ObjC++ -Wno-missing-method-return-type
CFLAGS.IOHIDEventObjc.o = -include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h
CFLAGS.IOHIDServiceObjc.o = -include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h
CFLAGS.IOHIDServiceClientObjc.o = -include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h
CFLAGS.IOHIDSessionObjc.o = -include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h
CFLAGS.IOHIDConnectionObjc.o = -include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h
CFLAGS.HIDEventBase.o = -include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h \
	-Ddouble_t=double -idirafter${ROOT_SOURCE_DIR}/Kernel/xnu/libkern
CFLAGS.HIDServiceBase.o = -include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h
CFLAGS.HIDSessionBase.o = -include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h
CFLAGS.HIDConnectionBase.o = -include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h
CFLAGS.HIDServiceClientBase.o = -include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h
CFLAGS.HIDDeviceBase.o = -include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h \
	-Ddouble_t=double -idirafter${ROOT_SOURCE_DIR}/Kernel/xnu/libkern
CFLAGS.IOPMLib.o = -I${.CURDIR}
CFLAGS.IOPMAutoWake.o = -I${.CURDIR} \
	-I${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/pwr_mgt
CFLAGS.IOPMEnergyPrefs.o = -I${.CURDIR} \
	-I${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/pwr_mgt
CFLAGS.IOPMRepeatingPower.o = -I${.CURDIR} \
	-I${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/pwr_mgt
CFLAGS.IOPMUPSPrefs.o = -I${.CURDIR}
CFLAGS.IOGraphicsLib.o = -I${.CURDIR}
CFLAGS.IOEventStatusAPI.o = -std=gnu++11 -I${.CURDIR} -I${.CURDIR}/hid.subproj \
	-Wno-elaborated-enum-base -idirafter${.CURDIR:H}/xnu/libkern \
	-include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/include/math.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/hid/IOHIDEventSystemClientPrivate.h
CFLAGS.AdjustForNewSegmentLocation.o = -Wno-elaborated-enum-base
CFLAGS.IOHIDLib.o = -Ddouble_t=double -Wno-elaborated-enum-base \
	-std=gnu++03 -idirafter${.CURDIR:H}/xnu/libkern -I${.OBJDIR} \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/liblaunch \
	-I${.CURDIR}/hidsystem.subproj -I${.CURDIR}/hid.subproj \
	-I${.CURDIR} \
	-I${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/pwr_mgt \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h \
	-include${ROOT_SOURCE_DIR}/Libraries/Libsystem/private/_simple.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/hid/IOHIDProperties.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers/hid/IOHIDEventSystemClientPrivate.h
CFLAGS.KextManager.o = -I${.OBJDIR}
CFLAGS.IOPowerSources.o = -I${.CURDIR}
CFLAGS.IOPowerSourcesPrivate.o = -I${.CURDIR}
CFLAGS.IOPMLibPrivate.o = -I${.CURDIR}
CFLAGS.IOHIDValue.o = -Wno-elaborated-enum-base -idirafter${.CURDIR:H}/xnu/libkern \
	-include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/include/math.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h
CFLAGS.IOHIDElement.o = -Wno-elaborated-enum-base -idirafter${.CURDIR:H}/xnu/libkern \
	-include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/include/math.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h \
	-include${.CURDIR}/CFIOKitShim.h
CFLAGS.IOHIDEvent.o = -ObjC++ -Wno-elaborated-enum-base -idirafter${.CURDIR:H}/xnu/libkern \
	-include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/include/math.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h
CFLAGS.IOHIDDevice.o = -Wno-elaborated-enum-base -idirafter${.CURDIR:H}/xnu/libkern \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/private \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libdispatch/private \
	-include${EDEN_SDKROOT}/usr/include/i386/endian.h \
	-include${EDEN_SDKROOT}/usr/include/math.h \
	-include${.CURDIR}/CFIOKitShim.h
CFLAGS.IOHIDLibPrivate.o = -ObjC++ -Wno-elaborated-enum-base -idirafter${.CURDIR:H}/xnu/libkern \
	-idirafter${.CURDIR:H}/xnu/libkern/libkern \
	-I${.CURDIR}/hid.subproj \
	-I${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily \
	-include${EDEN_SDKROOT}/usr/include/math.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h \
	-include${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDEventTypes.h \
	-include${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/AppleHIDUsageTables.h
CFLAGS.IOHIDManager.o = -ObjC++ -Wno-elaborated-enum-base -idirafter${.CURDIR:H}/xnu/libkern \
	-idirafter${.CURDIR:H}/xnu/libkern/libkern \
	-I${.CURDIR}/hid.subproj \
	-I${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily \
	-include${EDEN_SDKROOT}/usr/include/math.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h \
	-include${.CURDIR}/CFIOKitShim.h
CFLAGS.IOHIDQueue.o = -ObjC++ -Wno-elaborated-enum-base -idirafter${.CURDIR:H}/xnu/libkern \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libdispatch/private \
	-include${EDEN_SDKROOT}/usr/include/math.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h
CFLAGS.IOHIDTransaction.o = -ObjC++ -Wno-elaborated-enum-base -idirafter${.CURDIR:H}/xnu/libkern \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libdispatch/private \
	-include${EDEN_SDKROOT}/usr/include/math.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h
CFLAGS.IOPMPowerNotifications.o = -I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libsystem_c \
        -I${.CURDIR}
CFLAGS.OSKext.o = -I${.CURDIR}/kext.subproj -I${.CURDIR}/stubs \
        -idirafter${.CURDIR:H}/xnu/libkern/libkern
CFLAGS.IOPMAssertions.o = -I${.CURDIR} -I${.CURDIR}/stubs
CFLAGS.IOHIDUserDevice.o = -ObjC++ -Wno-elaborated-enum-base \
        -Wno-c++11-narrowing -idirafter${.CURDIR:H}/xnu/libkern \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libdispatch/private \
        -I${.CURDIR}/hid.subproj \
	-include${EDEN_SDKROOT}/usr/include/math.h \
	-include${EDEN_SDKROOT}/usr/local/include/kernel/os/object.h \
	-include${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h

MIG_DEFS = -DIOKIT -DPRIVATE -DNO_SECURITY_FRAMEWORK
MIGFLAGS = -cc ${CC} -novouchers -server /dev/null ${MIG_DEFS} \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-mmacos-version-min=${MACOS_VERSION_MIN}

iokitPrivateHdrs = ${EDEN_SDKROOT}/System/Library/Frameworks/IOKit.framework/Versions/A/PrivateHeaders
iokitHdrs = ${EDEN_SDKROOT}/System/Library/Frameworks/IOKit.framework/Versions/A/Headers

# Do not link -lkernel here.  libkernel.a is the libsyscall syscall library
# (accept/bind/pselect/open/...), built by Libraries/Libsystem/libsystem_kernel
# and consumed when libsystem_kernel.dylib is linked; the top level builds
# Developer, then Kernel, then Libraries (.WAIT between them), so at this point
# it does not exist yet and `bmake Kernel` dies in the IOKit.framework link with
#   ld: library not found for -lkernel
# IOKitUser calls no syscall wrappers from that archive, so the flag was inert
# even when the file happened to be there.  -lcc_kext stays: it is a compiler
# support runtime staged by Kernel/Makefile:compiler_rt, not a syscall library.
# arm64 (lane A3c): the arm64 SDK carries a real arm64 CoreFoundation
# (Frameworks/CoreFoundation), so -undefined,warning is dropped and the
# framework links against it (undefineds bind at load, as they already
# do under -flat_namespace). A strict link still fails on 35 pre-existing
# undefineds identical on x86_64 (514 total there): 28 IOKit-internal HID
# symbols with no definition in IOKitUser, 4 CF-private SPI symbols
# (__CFRunLoopSetOptionsReason, __CFXPC*) exported by neither CF build,
# and _xpc_dictionary_get_remote_connection. tools/tests/wA3-build-arm64.sh
# verifies every public CF symbol the framework references resolves in
# the arm64 CoreFoundation. x86_64 keeps -undefined,warning unchanged.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
IOKIT_UNDEFINED = -Wl,-undefined,dynamic_lookup
.else
IOKIT_UNDEFINED = -Wl,-undefined,warning
.endif

LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wl,-compatibility_version,1.0.0 -Wl,-current_version,275.0.0 \
	-Wl,-flat_namespace ${IOKIT_UNDEFINED} \
        -L${EDEN_SDKROOT}/usr/local/lib/kernel -lcc_kext -lkxld \
        -framework CoreFoundation -lobjc -lc++ -lz -lSystem

# copy_headers must finish before any object compiles: TUs import
# <IOKit/...> from the SDK framework this target populates (and it
# recreates the Headers symlink at the end). Under -j the bare prereq
# list raced ("IOKit/hid/IOHIDEvent.h file not found", and to-sysroot
# copied an empty framework). .WAIT sequences the phases, as in
# rvn.framework.mk's own `all:`.
all: copy_headers .WAIT libkxld.a kext.subproj ${FRAMEWORK} .WAIT to-sysroot

to-sysroot: ${FRAMEWORK}
	mkdir -p ${EDEN_SDKROOT}/System/Library/Frameworks ${SYSROOT_DIR}/System/Library/Frameworks
	cp -Rf ${.OBJDIR}/IOKit.framework ${EDEN_SDKROOT}/System/Library/Frameworks/
	cp -Rf ${.OBJDIR}/IOKit.framework ${SYSROOT_DIR}/System/Library/Frameworks/

copy_headers: .PHONY
	mkdir -p ${EDEN_SDKROOT}/usr/local/include
	cp -f ${.CURDIR}/kext.subproj/bootfiles.h ${EDEN_SDKROOT}/usr/local/include/
	mkdir -p ${iokitPrivateHdrs}/hidobjc
	cp -f \
		${.CURDIR}/hid.subproj/HIDDeviceBase.h \
		${.CURDIR}/hid.subproj/HIDDeviceIvar.h  \
		${.CURDIR}/hid.subproj/HIDServiceClientIvar.h \
		${.CURDIR}/hid.subproj/HIDServiceClientBase.h \
		${.CURDIR}/hid.subproj/HIDElementBase.h \
		${.CURDIR}/hid.subproj/HIDElementIvar.h \
		${.CURDIR}/hid.subproj/HIDConnectionBase.h \
		${.CURDIR}/hid.subproj/HIDConnectionIvar.h \
		${.CURDIR}/hid.subproj/HIDSessionIvar.h \
		${.CURDIR}/hid.subproj/HIDSessionBase.h \
		${.CURDIR}/hid.subproj/HIDEventBase.h \
		${.CURDIR}/hid.subproj/HIDServiceBase.h \
		${.CURDIR}/hid.subproj/HIDServiceIvar.h \
		${.CURDIR}/hid.subproj/hidobjcbase.h \
		${iokitPrivateHdrs}/hidobjc/
	mkdir -p ${iokitHdrs}/graphics
	cp -Rf ${.CURDIR}/graphics.subproj/IOAccelSurfaceControl.h \
		${.CURDIR}/graphics.subproj/IOGraphicsLibPrivate.h \
		${.CURDIR}/graphics.subproj/IOGraphicsLib.h \
		${.CURDIR:H}/Extensions/IOGraphics/IOGraphicsFamily/IOKit/graphics/* \
		${iokitHdrs}/graphics/
	mkdir -p ${iokitHdrs}/i2c
	cp -Rf ${.CURDIR:H}/Extensions/IOGraphics/IOGraphicsFamily/IOKit/i2c/* \
		${iokitHdrs}/i2c
	mkdir -p ${EDEN_SDKROOT}/usr/local/include/IOKit/kext
	cp -f \
		${.CURDIR}/kext.subproj/OSKext.h \
		${.CURDIR}/kext.subproj/OSKextPrivate.h \
		${.CURDIR}/kext.subproj/misc_util.h \
		${.CURDIR}/kext.subproj/fat_util.h \
		${.CURDIR}/kext.subproj/macho_util.h \
		${.CURDIR}/kext.subproj/KextManager.h \
		${.CURDIR}/kext.subproj/KextManagerPriv.h \
		${.CURDIR}/kext.subproj/kextmanager_types.h \
		${.CURDIR}/kext.subproj/kextmanager_mig.defs \
		${EDEN_SDKROOT}/usr/local/include/IOKit/kext/
	mkdir -p ${iokitHdrs}/audio
	cp -f ${.CURDIR}/audio.subproj/IOAudioLib.h ${iokitHdrs}/audio/
	mkdir -p ${iokitHdrs}/hidsystem
	cp -f \
		${.CURDIR}/hidsystem.subproj/IOHIDUserDevice.h \
		${.CURDIR}/hidsystem.subproj/IOHIDServiceClient.h \
		${.CURDIR}/hidsystem.subproj/IOHIDEventSystemClient.h \
		${.CURDIR}/hidsystem.subproj/IOHIDLib.h \
		${.CURDIR}/hidsystem.subproj/event_status_driver.h \
		${iokitHdrs}/hidsystem/
	# event_status_driver.h includes <IOKit/hidsystem/IOHIDTypes.h>, and
	# IOHIDKeys.h includes <IOKit/hidsystem/IOHIDParameter.h>.  Stage the real
	# public headers from IOHIDSystem/IOKit/hidsystem (the hid.subproj
	# IOHIDTypes.h namesake is an empty placeholder).  This mirrors the public
	# HID_IOKITSYS list in Extensions/IOHIDFamily/HID/Makefile.
	cp -f \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDSystem/IOKit/hidsystem/IOHIDParameter.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDSystem/IOKit/hidsystem/IOHIDShared.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDSystem/IOKit/hidsystem/IOHIDTypes.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDSystem/IOKit/hidsystem/IOLLEvent.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDSystem/IOKit/hidsystem/ev_keymap.h \
		${iokitHdrs}/hidsystem/
	mkdir -p ${iokitHdrs}/hid
	cp -f \
		${.CURDIR}/hid.subproj/IOHIDEvent.h \
		${.CURDIR}/hid.subproj/IOHIDAnalytics.h \
		${.CURDIR}/hid.subproj/IOHIDEventPrivate.h \
		${.CURDIR}/hid.subproj/IOHIDConnectionFilterPlugin.h \
		${.CURDIR}/hid.subproj/IOHIDServiceConnectionCache.h \
		${.CURDIR}/hid.subproj/IOHIDEventSystemClientPrivate.h \
		${.CURDIR}/hid.subproj/IOHIDEventSystemConnection.h \
		${.CURDIR}/hid.subproj/IOHIDEventSystemPrivate.h \
		${.CURDIR}/hid.subproj/IOHIDEventSystemKeysPrivate.h \
		${.CURDIR}/hid.subproj/IOHIDServiceClient.h \
		${.CURDIR}/hid.subproj/IOHIDServiceKeys.h \
		${.CURDIR}/hid.subproj/IOHIDServicePlugIn.h \
		${.CURDIR}/hid.subproj/IOHIDEventQueue.h \
		${.CURDIR}/hid.subproj/IOHIDEventSystem.h \
		${.CURDIR}/hidsystem.subproj/IOHIDEventSystemClient.h \
		${.CURDIR}/hid.subproj/IOHIDEventSystemKeys.h \
		${.CURDIR}/hid.subproj/IOHIDNotification.h \
		${.CURDIR}/hid.subproj/IOHIDServicePrivate.h \
		${.CURDIR}/hid.subproj/IOHIDService.h \
		${.CURDIR}/hid.subproj/IOHIDTypes.h \
		${.CURDIR}/hid.subproj/IOHIDServiceFilterPlugIn.h \
		${.CURDIR}/hid.subproj/IOHIDSessionFilterPlugIn.h \
		${.CURDIR}/hid.subproj/IOHIDUserDevice.h \
		${.CURDIR}/hid.subproj/IOHIDBase.h \
		${.CURDIR}/hid.subproj/IOHIDDevice.h \
		${.CURDIR}/hid.subproj/IOHIDDevicePlugIn.h \
		${.CURDIR}/hid.subproj/IOHIDElement.h \
		${.CURDIR}/hid.subproj/IOHIDManager.h \
		${.CURDIR}/hid.subproj/IOHIDQueue.h \
		${.CURDIR}/hid.subproj/IOHIDTransaction.h \
		${.CURDIR}/hid.subproj/IOHIDValue.h \
		${.CURDIR}/hid.subproj/IOHIDLibPrivate.h \
		${.CURDIR}/hid.subproj/IOHIDLib.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDProperties.h \
		${iokitHdrs}/hid/
	# Public IOHIDFamily headers imported as <IOKit/hid/...>.  IOHIDEvent.h is
	# not in this list on purpose: hid.subproj/IOHIDEvent.h is the user-space C
	# API, while IOHIDFamily/IOHIDFamily/IOHIDEvent.h declares the kernel C++
	# class (class IOHIDEvent : public OSObject) and must never be exposed here.
	cp -f \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/AppleHIDUsageTables.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDDeviceKeys.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDDeviceTypes.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDEventData.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDEventFieldDefs.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDEventMacroDefs.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDEventServiceKeys.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDEventServiceKeys_Private.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDEventStructDefs.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDEventTypes.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDKeys.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDLibUserClient.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDPrivateKeys.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDResourceUserClient.h \
		${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDFamily/IOHIDUsageTables.h \
		${iokitHdrs}/hid/
	# IOHIDLibObsolete.h is included by IOHIDLib.h and IOHIDDevicePlugIn.h but
	# lives in a third directory, IOHIDLib/.
	cp -f ${.CURDIR:H}/Extensions/IOHIDFamily/IOHIDLib/IOHIDLibObsolete.h \
		${iokitHdrs}/hid/
	mkdir -p ${iokitHdrs}/network
	cp -f \
		${.CURDIR}/network.subproj/IOUserEthernetController.h \
		${.CURDIR}/network.subproj/IONetworkLib.h \
		${iokitHdrs}/network/
	mkdir -p ${iokitHdrs}/ps
	cp -f \
		${.CURDIR}/ps.subproj/IOPowerSourcesPrivate.h \
		${.CURDIR}/ps.subproj/IOPowerSources.h \
		${.CURDIR}/ps.subproj/IOPSKeysPrivate.h \
		${.CURDIR}/ps.subproj/IOPSKeys.h \
		${iokitHdrs}/ps/
	mkdir -p ${iokitHdrs}/pwr_mgt
	cp -f \
		${.CURDIR}/pwr_mgt.subproj/IOPMUPSPrivate.h \
		${.CURDIR}/pwr_mgt.subproj/IOPMLibPrivate.h \
		${.CURDIR}/pwr_mgt.subproj/IOPMKeys.h \
		${.CURDIR}/pwr_mgt.subproj/IOPMLib.h \
		${.CURDIR}/pwr_mgt.subproj/powermanagement.defs \
		${.CURDIR}/pwr_mgt.subproj/powermanagement_mig.h \
		${iokitHdrs}/pwr_mgt/
	cp -f \
		${.CURDIR}/IOKitLibPrivate.h \
		${.CURDIR}/IOCFSerialize.h \
		${.CURDIR}/IOCFUnserialize.h \
		${.CURDIR}/IOKitLib.h \
		${.CURDIR}/IOCFURLAccess.h \
		${.CURDIR}/IODataQueueClient.h \
		${iokitHdrs}/
	mkdir -p ${iokitHdrs}/platform
	cp -f ${.CURDIR}/platform.subproj/IOPlatformSupportPrivate.h \
		${iokitHdrs}/platform/
	rm -f ${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers
	rm -f ${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders
	ln -sf Versions/A/Headers ${EDEN_SDKROOT}${SLF}/IOKit.framework/Headers
	ln -sf Versions/A/PrivateHeaders \
	  ${EDEN_SDKROOT}${SLF}/IOKit.framework/PrivateHeaders
	mkdir -p ${EDEN_SDKROOT}${SLF}/DriverKit.framework/Versions/A/Headers
	cp -f ${ROOT_SOURCE_DIR}/Kernel/xnu/libkern/libkern/c++/OSMetaClass.h \
		${EDEN_SDKROOT}${SLF}/DriverKit.framework/Versions/A/Headers
	rm -f ${EDEN_SDKROOT}${SLF}/DriverKit.framework/Headers \
		${EDEN_SDKROOT}${SLF}/DriverKit.framework/PrivateHeaders
	ln -sf Versions/A/Headers ${EDEN_SDKROOT}${SLF}/DriverKit.framework/Headers
	ln -sf Versions/A/PrivateHeaders \
		${EDEN_SDKROOT}${SLF}/DriverKit.framework/PrivateHeaders

kextmanager_mig.c: ${.CURDIR}/kext.subproj/kextmanager_mig.defs
	${MIG} ${MIGFLAGS} -header kextmanager_mig.h -user kextmanager_mig.c \
		${.ALLSRC}
kextmanager_mig.h: kextmanager_mig.c

powermanagement.c: ${.CURDIR}/pwr_mgt.subproj/powermanagement.defs
	${MIG} ${MIGFLAGS} -header powermanagement.h -user powermanagement.c \
		${.ALLSRC}
powermanagement.h: powermanagement.c

iokitmig64.c: ${.CURDIR}/iokitmig.defs
	${MIG} ${MIGFLAGS} -header iokitmig64.h -user iokitmig64.c \
		${.CURDIR}/iokitmig.defs
iokitmig64.h: iokitmig64.c

# .PHONY: the file target is up-to-date whenever a previous (possibly
# different-SDK) run left libkxld.a in the objdir, which silently skipped
# the copy below and broke the framework link ("library not found for
# -lkxld" on a fresh arm64 SDK). The sub-make is incremental, so this
# only re-copies.
libkxld.a: .PHONY
	${MAKE} -C${.CURDIR} -f Makefile.kxld all
	mkdir -p ${EDEN_SDKROOT}/usr/local/lib/kernel
	cp -f ${.OBJDIR}/${.TARGET} ${EDEN_SDKROOT}/usr/local/lib/kernel

# kext.subproj is a source directory, not a build directory: it has no
# Makefile of its own, and its sources are compiled here (see SRCS above:
# OSKext.c, OSKextVersion.c, misc_util.c, printPList_new.c, cross_link.c, ...).
# Listing it in SUBDIR made bsd.subdir.mk recurse into it once the rest of
# IOKitUser had finished, which failed with
#   bmake[3]: don't know how to make all. Stop
#   bmake[3]: stopped making "all" in .../Kernel/IOKitUser/kext.subproj
SUBDIR =

.include <rvn.framework.mk>
.include <bsd.subdir.mk>
