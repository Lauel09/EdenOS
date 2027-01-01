MK_WERROR = no
SUBDIR =
KEXT = corecrypto
KERNEL_PRIVATE = yes
INFO_PLIST = kext/Info.plist
BUNDLE_IDENTIFIER = com.apple.kec.corecrypto
BUNDLE_VERSION = 1.0.0
MAIN_FUNCTION = cc_kext_start
ANTIMAIN_FUNCTION = cc_kext_stop

SRCS = \
    kext/cc_functions.c \
    kext/cc_kext_main.c \
    algorithms/cckprng.c \
    algorithms/e7_utils.c \
    algorithms/e7_digests.c \
    algorithms/e7_aes.c \
    algorithms/e7_aes_xts.c \
    algorithms/yarrow/comp.c \
    algorithms/yarrow/smf.c \
    algorithms/yarrow/sha1mod.c \
    algorithms/yarrow/prng.c \
    algorithms/yarrow/yarrowUtils.c \
    algorithms/e7_dummy.c \
    algorithms/e7_selftest.c

CFLAGS = -DXNU_KERNEL_PRIVATE=1 -DPRIVATE=1 -DCC_KERNEL=1 \
	-Wno-sign-conversion -Wno-int-conversion \
	-Wno-implicit-function-declaration \
	-Wno-incompatible-library-redeclaration \
	-Wno-undef-prefix \
	-I${.CURDIR} -I${.CURDIR}/kext -I${.CURDIR}/include \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-I${.OBJDIR}/include

all: copyheaders

copyheaders:
	mkdir -p ${.OBJDIR}/include/corecrypto
	cp -f ${.CURDIR}/cc_abort.h ${.OBJDIR}/include/corecrypto

# user/ is not a buildable subdirectory: it holds a single dummy.c whose only
# content is "typedef int the_c_standard_does_not_like_empty_modules;" and a
# comment explaining that Xcode refuses a target with no source files.  The
# kext itself is assembled from SRCS above.  Listing user/ in SUBDIR made
# bsd.subdir.mk recurse into it and fail with
#   bmake[4]: don't know how to make all. Stop
#     bmake[4]: stopped making "all" in .../Kernel/Extensions/corecrypto/user
# The same mistake was made with IOKitUser's kext.subproj (see
# Kernel/IOKitUser/Makefile); this is not a build directory.
SUBDIR =
#SUBDIR += user


# arm64 (TARGET_ARCH=arm64): cross-compile for aarch64 against the arm64
# SDK; board macro matches the A1 kernel config (makedefs/MakeInc.def:65).
# arm/machine_routines.h declares ml_install_interrupt_handler outside
# XNU_KERNEL_PRIVATE (unlike i386) using IOInterruptHandler from
# IOKit/IOInterrupts.h, which not every TU includes first; force it.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT}
LDFLAGS += --target=aarch64-apple-darwin19
.else
CFLAGS += -mno-avx -mno-avx2 -mno-fma
.endif

# 12377 kernel ABI headers (xnu-published, APSL): crypto_functions_t gained
# random/digest/hmac groups. XNU12377_HDRS is prepended so it wins over the
# SDK and the Kernel/xnu copies; ccrandom.c implements the random group.
.if defined(XNU_TARGET_12377)
CFLAGS := -DCORE_CRYPTO_12377_ABI ${CFLAGS}
SRCS += algorithms/ccrandom.c
.endif
.if defined(XNU12377_HDRS)
CFLAGS := -I${XNU12377_HDRS} ${CFLAGS}
.endif

.include <rvn.kext.mk>
.include <bsd.subdir.mk>
