MK_WERROR = no
SUBDIR =
KEXT = IOStorageFamily
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.apple.iokit.IOStorageFamily
BUNDLE_VERSION = 2.1

CXXSTD = gnu++11

SRCS = IOAppleLabelScheme.cpp \
	IOApplePartitionScheme.cpp \
	IOBlockStorageDevice.cpp \
	IOBlockStorageDriver.cpp \
	IOFDiskPartitionScheme.cpp \
	IOFilterScheme.cpp \
	IOGUIDPartitionScheme.cpp \
	IOMedia.cpp \
	IOMediaBSDClient.cpp \
	IOPartitionScheme.cpp \
	IOStorage.cpp

CFLAGS = -Wno-implicit-int-conversion \
	-Wno-sign-conversion \
	-Wno-deprecated-declarations \
	-Wno-incompatible-library-redeclaration \
	-Wno-undef-prefix \
	-I${.CURDIR} \
	-I${.CURDIR}/../../xnu/iokit \
	-I${.CURDIR}/../../xnu/osfmk \
	-I${.CURDIR}/../../xnu/bsd \
	-I${.CURDIR}/../../xnu/libkern \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk

# arm64 (TARGET_ARCH=arm64): cross-compile for aarch64 against the arm64
# SDK; board macro matches the A1 kernel config (makedefs/MakeInc.def:65).
# arm/machine_routines.h declares ml_install_interrupt_handler outside
# XNU_KERNEL_PRIVATE (unlike i386) using IOInterruptHandler from
# IOKit/IOInterrupts.h, which not every TU includes first; force it.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
# CONFIG_EMBEDDED + ravyn-arm64-embedded.h (TARGET_OS_IPHONE=1) match the embedded BCM2837 kernel (OSMetaClass.h:161/171): vtable padding 0.
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/ravyn-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

# FIXME: Re-enable these when we have our own tools for handling image resource files.
# add_bundle_iconset(IOStorageFamily IconResources/External.iconset)
# add_bundle_iconset(IOStorageFamily IconResources/Internal.iconset)
# add_bundle_iconset(IOStorageFamily IconResources/Removable.iconset)
# add_bundle_resources(IOStorageFamily en.lproj/InfoPlist.strings)

IOSTORAGE_HEADERS = IOAppleLabelScheme.h \
	IOApplePartitionScheme.h \
	IOBlockStorageDevice.h \
	IOBlockStorageDriver.h \
	IOFDiskPartitionScheme.h \
	IOFilterScheme.h \
	IOGUIDPartitionScheme.h \
	IOMedia.h \
	IOMediaBSDClient.h \
	IOPartitionScheme.h \
	IOStorage.h \
	IOStorageCardCharacteristics.h \
	IOStorageControllerCharacteristics.h \
	IOStorageDeviceCharacteristics.h \
	IOStorageProtocolCharacteristics.h

#add_dependencies(IOStorageFamily IOStorageFamilyUserHeaders)

#add_library(IOStorageFamilyUserHeaders OBJECT)
#target_sources(IOStorageFamilyUserHeaders PRIVATE user_stub.c)
#target_include_directories(IOStorageFamilyUserHeaders INTERFACE ${CMAKE_CURRENT_BINARY_DIR}/user_include)
#file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/user_include/IOKit/storage)

#foreach(file IN LISTS IOSTORAGE_HEADERS)
#    add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/user_include/IOKit/storage/${file}
#        COMMAND ${TOOLS}/unifdef -UKERNEL -o ${CMAKE_CURRENT_BINARY_DIR}/user_include/IOKit/storage/${file} ${CMAKE_CURRENT_SOURCE_DIR}/${file}
#        DEPENDS ${TOOLS}/unifdef ${CMAKE_CURRENT_SOURCE_DIR}/${file}
#        COMMENT "unifdef ${file}" VERBATIM
#    )
#    target_sources(IOStorageFamilyUserHeaders PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/user_include/IOKit/storage/${file})
#endforeach()

.include <rvn.kext.mk>

CFLAGS := -I${.CURDIR} ${CFLAGS}
CXXFLAGS := -I${.CURDIR} ${CXXFLAGS}
