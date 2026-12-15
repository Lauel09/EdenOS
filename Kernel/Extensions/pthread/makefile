MK_WERROR = no
SUBDIR =
KEXT = pthread
INFO_PLIST = Info.plist
KERNEL_PRIVATE = yes
BUNDLE_IDENTIFIER = com.apple.kec.pthread
BUNDLE_VERSION = ${PROD_VERSION}
MAIN_FUNCTION = pthread_start
ANTIMAIN_FUNCTION = pthread_stop

SRCS = kern_init.c kern_support.c kern_synch.c

SLF = /System/Library/Frameworks
CFLAGS = -DXNU_KERNEL_PRIVATE -DMACH_KERNEL_PRIVATE \
	-DABSOLUTETIME_SCALAR_TYPE -DNEEDS_SCHED_CALL_T \
	-D__PTHREAD_EXPOSE_INTERNALS__ -D__STDC_HOSTED__=0 \
	-D_LIBC_NO_FEATURE_VERIFICATION \
	-Wno-sign-conversion \
	-Wno-int-conversion -Wno-implicit-function-declaration \
	-Wno-incompatible-library-redeclaration -Wno-undef-prefix \
	-I${.CURDIR}/kern -I${.CURDIR} \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/private \
	-I${RAVYN_SDKROOT}/usr/local/include \
	-I${RAVYN_SDKROOT}/usr/local/include/kernel \
	-I${RAVYN_SDKROOT}${SLF}/Kernel.framework/Versions/A/PrivateHeaders \
	-I${RAVYN_SDKROOT}${SLF}/System.framework/Versions/B/PrivateHeaders \
	-I${ROOT_BINARY_DIR}/${CpuArch}

# arm64 (TARGET_ARCH=arm64): cross-compile for aarch64 against the arm64
# SDK (RAVYN_SDKROOT staged by the A1 installhdrs); board macro matches
# the A1 kernel config (Kernel/xnu/makedefs/MakeInc.def:65 BCM2837).
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT}
LDFLAGS += --target=aarch64-apple-darwin19
# 12377 kernel headers: pthread callbacks renamed the thread/port slots to
# their pinned/immovable variants. XNU12377_HDRS holds just the headers
# this kext shares with the kernel (sys/pthread_shims.h); prepend it so it
# wins over the SDK copy.
.if defined(XNU_TARGET_12377)
CFLAGS := -DPTHREAD_12377_SHIMS ${CFLAGS}
.endif
.if defined(XNU12377_HDRS)
CFLAGS := -I${XNU12377_HDRS} ${CFLAGS}
.endif
.endif

.include <rvn.kext.mk>
