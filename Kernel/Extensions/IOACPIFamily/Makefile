MK_WERROR = no
SUBDIR =
KEXT = IOACPIFamily
BUNDLE_IDENTIFIER = com.apple.iokit.IOACPIFamily
BUNDLE_VERSION = 1.3.0
KERNEL_PRIVATE = yes

UACPI_SRCS = uacpi/source/tables.c \
	uacpi/source/types.c \
	uacpi/source/uacpi.c \
	uacpi/source/utilities.c \
	uacpi/source/interpreter.c \
	uacpi/source/opcodes.c \
	uacpi/source/namespace.c \
	uacpi/source/stdlib.c \
	uacpi/source/opregion.c \
	uacpi/source/default_handlers.c \
	uacpi/source/io.c \
	uacpi/source/notify.c \
	uacpi/source/sleep.c \
	uacpi/source/registers.c \
	uacpi/source/resources.c \
	uacpi/source/event.c \
	uacpi/source/mutex.c \
	uacpi/source/osi.c

COMMON_SRCS = acpi_tables_parser.c \
	uacpi_osal_xnu.cpp \
	AppleIOACPIPlatformExpert.cpp \
	ACPIPlatformExpert.cpp \
	IOACPIPlatformDevice.cpp \
	util.cpp \
	EdenDesignWareI2CACPI.cpp \
	${UACPI_SRCS}

.if ${TARGET_ARCH} == "arm64"
INFO_PLIST = Info-arm64.plist
SRCS = ${COMMON_SRCS} \
	arch/arm64/acpi_arch_arm64.cpp
ARCH_CFLAGS = --target=aarch64-apple-darwin19 -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h
ARCH_LDFLAGS = -arch arm64
.else
INFO_PLIST = Info.plist
SRCS = ${COMMON_SRCS} \
	ACPIPCIBridge.cpp \
	arch/i386/acpi_arch_i386.cpp \
	arch/i386/ACPIRTC.cpp \
	arch/i386/EFINVRAM.cpp \
	arch/i386/ACPICPU.cpp
ARCH_CFLAGS = -arch x86_64 -mno-avx -mno-avx2 -mno-fma \
	-I${.CURDIR:H}/AppleAPIC \
	-I${.CURDIR:H}/ApplePS2Controller
ARCH_LDFLAGS = -arch x86_64
.endif

CFLAGS = -Wall -Wno-implicit-int-conversion -Wno-sign-conversion \
	-Wno-unused-function -Wno-unused-parameter \
	-Wno-inconsistent-missing-override \
	-DUACPI_USE_BUILTIN_STRING \
	-I${.CURDIR} \
	-I${.CURDIR}/include \
	-I${.CURDIR}/uacpi/include \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/iokit \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/EXTERNAL_HEADERS \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${.CURDIR:H}/EdenAHCIPort \
	-I${.CURDIR:H}/EdenDesignWareI2C \
	${ARCH_CFLAGS}

LDFLAGS = ${ARCH_LDFLAGS} ${EXTRA_LDFLAGS} -mmacos-version-min=${MACOS_VERSION_MIN} \
	--sysroot=${EDEN_SDKROOT} -fuse-ld=${LD}

.include <rvn.kext.mk>
