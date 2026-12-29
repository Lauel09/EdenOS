# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
SUBDIR =
KEXT = IONVMEFamily
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.apple.iokit.IONVMEFamily
BUNDLE_VERSION = 1.0.0

CXXSTD = gnu++11

SRCS = IONVMEHost.cpp IONVMEBlockDevice.cpp nvme_os.cpp \
	nvme.c nvme_ctrlr.c nvme_ctrlr_cmd.c nvme_qpair.c nvme_ns.c \
	nvme_ns_cmd.c nvme_util.c nvme_eden_bridge.c
CFLAGS = -DPRIVATE=1 -D__PRIVATE_SPI__ \
	-Wno-implicit-int-conversion -Wno-sign-conversion \
	-Wno-deprecated-declarations -Wno-incompatible-library-redeclaration \
	-Wno-undef-prefix -Wno-shorten-64-to-32 -Wno-unused-variable \
	-Wno-unused-function -Wno-cast-qual \
	-I${.CURDIR} \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${.CURDIR:H}/IOStorageFamily \
	-I${.CURDIR}/../../xnu/iokit \
	-I${.CURDIR}/../../xnu/osfmk \
	-I${.CURDIR}/../../xnu/bsd \
	-I${.CURDIR}/../../xnu/libkern \
	-I${.CURDIR}/../../xnu \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk

.if ${NVME_EDEN_TEST_HOOK:U0} != "0"
SRCS += nvme_test_hook.c
CFLAGS += -DNVME_EDEN_TEST_HOOK
.endif

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>

# Only the FreeBSD C files see the FreeBSD compatibility headers first.
.for _f in nvme.o nvme_ctrlr.o nvme_ctrlr_cmd.o nvme_qpair.o nvme_ns.o \
	nvme_ns_cmd.o nvme_util.o nvme_eden_bridge.o nvme_test_hook.o
${_f}: CFLAGS := -I${.CURDIR}/compat ${CFLAGS}
.endfor
