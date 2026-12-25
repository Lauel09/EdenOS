# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
MK_WERROR = no
SUBDIR =
KEXT = EdenIntelIwx
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = org.edenos.driver.EdenIntelIwx
BUNDLE_VERSION = 1.0.0

CXXSTD = gnu++11

IWX_NET80211_SRCS = \
	net80211/ieee80211.c net80211/ieee80211_amrr.c \
	net80211/ieee80211_crypto.c net80211/ieee80211_crypto_bip.c \
	net80211/ieee80211_crypto_ccmp.c net80211/ieee80211_crypto_tkip.c \
	net80211/ieee80211_crypto_wep.c net80211/ieee80211_input.c \
	net80211/ieee80211_node.c net80211/ieee80211_output.c \
	net80211/ieee80211_pae_input.c net80211/ieee80211_pae_output.c \
	net80211/ieee80211_proto.c net80211/ieee80211_ra.c \
	net80211/ieee80211_ra_vht.c net80211/ieee80211_regdomain.c \
	net80211/ieee80211_rssadapt.c

IWX_CRYPTO_SRCS = \
	crypto/aes.c crypto/arc4.c crypto/cmac.c crypto/hmac.c \
	crypto/key_wrap.c crypto/michael.c

IWX_COMPAT_SRCS = \
	compat/pd_if_media.c compat/pd_subr_tree.c compat/pd80211_compat.c

SRCS = EdenIntelIwx.cpp compat/EdenIntelIwxIokit.cpp driver/if_iwx.c compat/eden_iwx_glue.c \
	${IWX_NET80211_SRCS} ${IWX_CRYPTO_SRCS} ${IWX_COMPAT_SRCS}

PERMISSIVE_WARNINGS = -Wno-sign-compare -Wno-unused-parameter \
	-Wno-missing-field-initializers -Wno-shadow -Wno-cast-qual \
	-Wno-unused-function -Wno-unused-variable -Wno-strict-prototypes \
	-Wno-pointer-sign -Wno-parentheses -Wno-switch -Wno-format \
	-Wno-int-conversion -Wno-incompatible-pointer-types-discards-qualifiers \
	-Wno-incompatible-pointer-types

CFLAGS = -DPRIVATE=1 -D__PRIVATE_SPI__ \
	-Wno-implicit-int-conversion \
	-Wno-sign-conversion \
	-Wno-deprecated-declarations \
	-Wno-incompatible-library-redeclaration \
	-Wno-undef-prefix \
	${PERMISSIVE_WARNINGS} \
	-I${.CURDIR} \
	-I${.CURDIR}/compat \
	-I${.CURDIR}/driver \
	-I${.CURDIR:H}/IO80211Family \
	-I${.CURDIR:H}/IONetworkingFamily \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${.CURDIR}/../../xnu/iokit \
	-I${.CURDIR}/../../xnu/osfmk \
	-I${.CURDIR}/../../xnu/bsd \
	-I${.CURDIR}/../../xnu/libkern \
	-I${.CURDIR}/../../xnu \
	-I${.CURDIR}/../../xnu/EXTERNAL_HEADERS \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.else
CFLAGS += --target=x86_64-apple-darwin19
LDFLAGS += --target=x86_64-apple-darwin19
.endif

# OpenBSD sources see the compatibility header in place of their kernel headers.

.include <rvn.kext.mk>
