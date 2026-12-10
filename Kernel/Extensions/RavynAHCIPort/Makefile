MK_WERROR = no
SUBDIR =
KEXT = RavynAHCIPort
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.ravynos.driver.RavynAHCIPort
BUNDLE_VERSION = 1.0.0

SRCS = RavynAHCIPort.cpp RavynAHCIDisk.cpp

SLF = /System/Library/Frameworks
CFLAGS = -Wno-implicit-int-conversion -Wno-sign-conversion \
	-I${RAVYN_SDKROOT}/System/Library/Frameworks/Kernel.framework/Versions/A/Headers \
	-I${RAVYN_SDKROOT}/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/iokit \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${.CURDIR:H}/IOStorageFamily \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk

# Standalone kext builds (E2-build-kext.sh) have no EXPORT_HDRS objdir: the
# generated mach headers live in the SDK Kernel.framework (searched first
# above), and kernel headers must be compiled as private (kern/task.h
# declares current_task() only in the non-private branch, which the user
# mach_init.h macro then breaks).
CFLAGS += -DMACH_KERNEL_PRIVATE=1 -DXNU_KERNEL_PRIVATE=1

.include <rvn.kext.mk>
