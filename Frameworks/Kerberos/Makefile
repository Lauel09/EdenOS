# SPDX-License-Identifier: MPL-2.0
# Kerberos.framework — Upstream Heimdal libkrb5 + libgssapi + libcom_err (BSD-3-Clause)
# wrapped behind exact Apple macOS Kerberos.framework ABI (arm64 + amd64).
# Install name: /System/Library/Frameworks/Kerberos.framework/Versions/A/Kerberos
# Compatibility version: 5.0.0, Current version: 6.0.0

MK_WERROR = no
MK_OBJC_RUNTIME = no
FRAMEWORK = Kerberos
VERSION = A

.if defined(MACHINE_ARCH) && (${MACHINE_ARCH} == "x86_64" || ${MACHINE_ARCH} == "amd64")
TP_ARCH = amd64
.elif defined(TARGET_ARCH) && (${TARGET_ARCH} == "x86_64" || ${TARGET_ARCH} == "amd64")
TP_ARCH = amd64
.elif defined(SYSROOT_DIR) && !empty(SYSROOT_DIR:M*amd64*)
TP_ARCH = amd64
.else
TP_ARCH = arm64
.endif

BUILD_BASE ?= ${.CURDIR:H:H:H}/build
THIRD_PARTY_DIR ?= ${BUILD_BASE}/third_party
HEIMDAL_PREFIX ?= ${THIRD_PARTY_DIR}/heimdal-${TP_ARCH}

SRCS = kerberos_apple_abi.c kerberos_stubs.c
HDRS = Kerberos.h gssapi.h gssapi_generic.h gssapi_krb5.h krb5.h com_err.h

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${HEIMDAL_PREFIX}/include -I${.CURDIR} \
	-Wall -Wextra -Wno-unused-parameter -fPIC

LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -dynamiclib \
	-Wl,-install_name,/System/Library/Frameworks/Kerberos.framework/Versions/A/Kerberos \
	-Wl,-compatibility_version,5.0.0 \
	-Wl,-current_version,6.0.0 \
	-Wl,-force_load,${HEIMDAL_PREFIX}/lib/libkrb5.a \
	-Wl,-force_load,${HEIMDAL_PREFIX}/lib/libgssapi.a \
	-Wl,-force_load,${HEIMDAL_PREFIX}/lib/libcom_err.a \
	-L${HEIMDAL_PREFIX}/lib \
	-Wl,-hidden-lheimntlm -Wl,-hidden-lhx509 -Wl,-hidden-lhcrypto \
	-lasn1 -Wl,-hidden-lwind -Wl,-hidden-lheimbase \
	-Wl,-hidden-lheim-ipcc -Wl,-hidden-lroken -Wl,-hidden-lvers \
	-L${EDEN_SDKROOT}/usr/lib -L${SYSROOT_DIR}/usr/lib -lSystem

FW_DEST = ${SYSROOT_DIR}/System/Library/Frameworks/Kerberos.framework
SDK_FW_DEST = ${EDEN_SDKROOT}/System/Library/Frameworks/Kerberos.framework

all: ${.OBJDIR}/${FRAMEWORK}

${.OBJDIR}/${FRAMEWORK}: ${SRCS:.c=.o} ${HEIMDAL_PREFIX}/lib/libkrb5.a ${HEIMDAL_PREFIX}/lib/libgssapi.a ${HEIMDAL_PREFIX}/lib/libcom_err.a
	${CC} ${LDFLAGS} -o ${.TARGET} ${SRCS:.c=.o}
	mkdir -p ${FW_DEST}/Versions/A/Headers ${FW_DEST}/Versions/A/Resources
	cp -f ${.TARGET} ${FW_DEST}/Versions/A/${FRAMEWORK}
	for h in ${HDRS}; do cp -f ${.CURDIR}/$$h ${FW_DEST}/Versions/A/Headers/; done
	cp -f ${.CURDIR}/Info.plist ${FW_DEST}/Versions/A/Resources/
	ln -sfn A ${FW_DEST}/Versions/Current
	ln -sfn Versions/Current/${FRAMEWORK} ${FW_DEST}/${FRAMEWORK}
	ln -sfn Versions/Current/Headers ${FW_DEST}/Headers
	ln -sfn Versions/Current/Resources ${FW_DEST}/Resources
	@if [ -n "${EDEN_SDKROOT}" ] && [ -w "${EDEN_SDKROOT}/System/Library/Frameworks" ]; then \
		mkdir -p ${SDK_FW_DEST}/Versions/A/Headers ${SDK_FW_DEST}/Versions/A/Resources; \
		cp -f ${.TARGET} ${SDK_FW_DEST}/Versions/A/${FRAMEWORK}; \
		for h in ${HDRS}; do cp -f ${.CURDIR}/$$h ${SDK_FW_DEST}/Versions/A/Headers/; done; \
		cp -f ${.CURDIR}/Info.plist ${SDK_FW_DEST}/Versions/A/Resources/; \
		ln -sfn A ${SDK_FW_DEST}/Versions/Current; \
		ln -sfn Versions/Current/${FRAMEWORK} ${SDK_FW_DEST}/${FRAMEWORK}; \
		ln -sfn Versions/Current/Headers ${SDK_FW_DEST}/Headers; \
		ln -sfn Versions/Current/Resources ${SDK_FW_DEST}/Resources; \
	fi

.include <bsd.obj.mk>
