.PATH: ${.CURDIR}/../Libsystem/libdispatch/src/firehose

LIB  = libfirehose_kernel
SRCS = firehose_buffer.c hack.s
OBJS = firehose_buffer.o hack.o

MK_WERROR = no
SUBDIR =

DEFINES = -DKERNEL=1 -DDISPATCH_USE_DTRACE=0 \
	  -DOS_ATOMIC_CONFIG_MEMORY_ORDER_DEPENDENCY=1 \
	  -DOS_ATOMIC_CONFIG_STARVATION_FREE_ONLY=0

# arm64: osfmk/arm/proc_reg.h requires a board-config macro (its #error
# guards otherwise fire). Match the kernel lane's MACHINE_CONFIG
# (BCM2837; tools/kbuild-arm64.sh). x86_64 build unaffected.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
DEFINES += -DARM64_BOARD_CONFIG_BCM2837
.endif

INCLUDES = -I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	  -I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	  -I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern/firehose \
	  -I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	  -I${.CURDIR}/../Libsystem/private \
	  -I${SDK_SOURCE_DIR}/usr/include \
	  -I${RAVYN_SDKROOT}/usr/local/include \
	  -I${RAVYN_SDKROOT}/usr/local/include/kernel

CFLAGS = --sysroot=${RAVYN_SDKROOT} ${DEFINES} ${INCLUDES} \
	  -mmacos-version-min=${MACOS_VERSION_MIN} -mkernel -Wno-packed \
	  -Wno-sign-conversion -Wno-implicit-function-declaration \
	  -Wno-cast-align

ACFLAGS = --sysroot=${RAVYN_SDKROOT} ${DEFINES} ${INCLUDES} \
	  -mkernel -mmacos-version-min=${MACOS_VERSION_MIN}

all: ${RAVYN_SDKROOT}/usr/local/lib/kernel/${LIB}.a

${RAVYN_SDKROOT}/usr/local/lib/kernel/${LIB}.a: ${OBJS}
	mkdir -p ${RAVYN_SDKROOT}/usr/local/lib/kernel
	${TOOLS}/libtool -static \
	  -o ${.TARGET} -no_warning_for_no_symbols ${OBJS}

.include <bsd.lib.mk>

