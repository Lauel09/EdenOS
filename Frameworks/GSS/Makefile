# SPDX-License-Identifier: MPL-2.0
# GSS.framework — Upstream Heimdal libgssapi (BSD-3-Clause) wrapped behind
# exact Apple macOS GSS.framework ABI (arm64 + amd64).
# Install name: /System/Library/Frameworks/GSS.framework/Versions/A/GSS
# Compatibility version: 1.0.0, Current version: 1.0.0

MK_WERROR = no
MK_OBJC_RUNTIME = no
FRAMEWORK = GSS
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

SRCS = gss_apple_abi.c gss_oids.c gss_stubs.c
HDRS = GSS.h gssapi.h gssapi_oid.h gssapi_krb5.h gssapi_spnego.h gssapi_apple.h

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${HEIMDAL_PREFIX}/include -I${.CURDIR} -I${.CURDIR:H}/CoreFoundation \
	-Wall -Wextra -Wno-unused-parameter -fPIC

LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -dynamiclib \
	-Wl,-install_name,/System/Library/Frameworks/GSS.framework/Versions/A/GSS \
	-Wl,-compatibility_version,1.0.0 \
	-Wl,-current_version,1.0.0 \
	-Wl,-force_load,${HEIMDAL_PREFIX}/lib/libgssapi.a \
	-L${HEIMDAL_PREFIX}/lib \
	-Wl,-hidden-lkrb5 -Wl,-hidden-lheimntlm -Wl,-hidden-lhx509 -Wl,-hidden-lhcrypto \
	-Wl,-hidden-lasn1 -Wl,-hidden-lwind -Wl,-hidden-lheimbase -Wl,-hidden-lcom_err \
	-Wl,-hidden-lheim-ipcc -Wl,-hidden-lroken -Wl,-hidden-lvers \
	-F${SYSROOT_DIR}/System/Library/Frameworks -F${EDEN_SDKROOT}/System/Library/Frameworks \
	-framework CoreFoundation -L${EDEN_SDKROOT}/usr/lib -L${SYSROOT_DIR}/usr/lib -lSystem

FW_DEST = ${SYSROOT_DIR}/System/Library/Frameworks/GSS.framework
SDK_FW_DEST = ${EDEN_SDKROOT}/System/Library/Frameworks/GSS.framework

all: ${.OBJDIR}/${FRAMEWORK}

${.OBJDIR}/${FRAMEWORK}: ${SRCS:.c=.o} ${HEIMDAL_PREFIX}/lib/libgssapi.a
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
