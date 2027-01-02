.PATH: ${ROOT_SOURCE_DIR}/Kernel/xnu/libkern/kmod

MK_WERROR = no
SUBDIR =
LIB = kmod
SRCS = c_start.c c_stop.c

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${EDEN_SDKROOT}/usr/local/include/kernel \
	-I${ROOT_SOURCE_DIR}/Frameworks

LIBDIR = ${EDEN_SDKROOT}/usr/local/lib/kernel

# arm64 (TARGET_ARCH=arm64): cross-compile for aarch64 so the staged
# libkmod.a matches the arm64 SDK consumers link against (A5 saw
# __start/__stop/_OSKextGetCurrentLoadTag undefined from the x86_64
# archive). x86_64 path below/above is unchanged.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19
.endif

all: copyfile

copyfile: lib${LIB}.a
	mkdir -p ${LIBDIR}
	cp -f ${.OBJDIR}/lib${LIB}.a ${LIBDIR}

.include <bsd.lib.mk>
