# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no

FRAMEWORK = Network
FMWK_VERSION = A
VERSION = 5569.1.3
INFO_PLIST = Info.plist

HEADERS = Network.h
.PATH: ${.CURDIR}/../../Libraries/Libsystem/libsystem_network

SRCS = nw_core.c nw_tls_bridge.c nw_happy_eyeballs.c nw_ws.c nw_quic.c nw_browser.c nw_path.c nw_connection.c EdenHTTPSURLProtocol.m

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

CFLAGS += --sysroot=${EDEN_SDKROOT} -fblocks -I${.CURDIR}/../../Libraries/Libsystem/libsystem_network \
	-I${SYSROOT_DIR}/usr/include \
	-I${.CURDIR}/../../BSD/usr.sbin/mDNSResponder/mDNSShared \
	-I${.CURDIR:H}/CoreFoundation -I${.CURDIR:H}/Security/eden \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wno-nullability-completeness
LDFLAGS += --sysroot=${EDEN_SDKROOT} -F${EDEN_SDKROOT}/System/Library/Frameworks \
	-L${SYSROOT_DIR}/usr/lib \
	-Wl,-current_version,5569.1.3 -Wl,-compatibility_version,1.0.0 \
	-lssl -lcrypto -lcares -lngtcp2 -lngtcp2_crypto_ossl \
	-framework CoreFoundation -framework Security -lobjc -lSystem

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor
	mkdir -p ${EDEN_SDKROOT}/usr/lib ${SYSROOT_DIR}/usr/lib
	ln -sf /System/Library/Frameworks/Network.framework/Versions/A/Network ${EDEN_SDKROOT}/usr/lib/libnetwork.dylib
	ln -sf /System/Library/Frameworks/Network.framework/Versions/A/Network ${SYSROOT_DIR}/usr/lib/libnetwork.dylib

.include <rvn.framework.mk>
