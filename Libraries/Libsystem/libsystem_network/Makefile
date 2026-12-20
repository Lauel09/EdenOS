# SPDX-License-Identifier: MPL-2.0
SUBDIR =
MK_WERROR = no
LIB = system_network
SRCS = nw_core.c nw_tls_bridge.c nw_happy_eyeballs.c nw_ws.c nw_quic.c nw_browser.c nw_path.c nw_connection.c

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${SYSROOT_DIR}/usr/include \
	-I${.CURDIR}/../../../BSD/usr.sbin/mDNSResponder/mDNSShared \
	-fblocks -Wno-nullability-completeness
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-L${SYSROOT_DIR}/usr/lib \
	-Wl,-current_version,1.0 -Wl,-compatibility_version,1.0.0 \
	-umbrella System \
	-Wl,-install_name,/usr/lib/system/libsystem_network.dylib \
	-lssl -lcrypto -lcares -lngtcp2 -lngtcp2_crypto_ossl -lSystem

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${EDEN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/system/
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

.include <bsd.lib.mk>
