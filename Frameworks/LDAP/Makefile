# SPDX-License-Identifier: MPL-2.0
# LDAP.framework — Upstream OpenLDAP (libldap + liblber) wrapped behind
# exact Apple macOS LDAP.framework ABI (arm64 + amd64).
# Install name: /System/Library/Frameworks/LDAP.framework/Versions/A/LDAP
# Compatibility version: 1.0.0, Current version: 2.4.0

MK_WERROR = no
MK_OBJC_RUNTIME = no
FRAMEWORK = LDAP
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
OPENLDAP_PREFIX ?= ${THIRD_PARTY_DIR}/openldap-${TP_ARCH}
OPENSSL_PREFIX ?= ${BUILD_BASE}/openssl-${TP_ARCH}/prefix

SRCS = ldap_stubs.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${OPENLDAP_PREFIX}/include -I${.CURDIR} \
	-Wall -Wextra -Wno-unused-parameter -fPIC

LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -dynamiclib \
	-Wl,-install_name,/System/Library/Frameworks/LDAP.framework/Versions/A/LDAP \
	-Wl,-compatibility_version,1.0.0 \
	-Wl,-current_version,2.4.0 \
	-Wl,-force_load,${OPENLDAP_PREFIX}/lib/libldap.a \
	-Wl,-force_load,${OPENLDAP_PREFIX}/lib/liblber.a \
	-L${OPENSSL_PREFIX}/lib -Wl,-hidden-lssl -Wl,-hidden-lcrypto \
	-L${EDEN_SDKROOT}/usr/lib -L${SYSROOT_DIR}/usr/lib -lSystem

FW_DEST = ${SYSROOT_DIR}/System/Library/Frameworks/LDAP.framework
SDK_FW_DEST = ${EDEN_SDKROOT}/System/Library/Frameworks/LDAP.framework

all: ${.OBJDIR}/${FRAMEWORK}

${.OBJDIR}/${FRAMEWORK}: ${SRCS:.c=.o} ${OPENLDAP_PREFIX}/lib/libldap.a ${OPENLDAP_PREFIX}/lib/liblber.a
	${CC} ${LDFLAGS} -o ${.TARGET} ${SRCS:.c=.o}
	mkdir -p ${FW_DEST}/Versions/A/Headers ${FW_DEST}/Versions/A/Resources
	cp -f ${.TARGET} ${FW_DEST}/Versions/A/${FRAMEWORK}
	cp -f ${.CURDIR}/ldap.h ${.CURDIR}/lber.h ${FW_DEST}/Versions/A/Headers/
	cp -f ${.CURDIR}/Info.plist ${FW_DEST}/Versions/A/Resources/
	ln -sfn A ${FW_DEST}/Versions/Current
	ln -sfn Versions/Current/${FRAMEWORK} ${FW_DEST}/${FRAMEWORK}
	ln -sfn Versions/Current/Headers ${FW_DEST}/Headers
	ln -sfn Versions/Current/Resources ${FW_DEST}/Resources
	@if [ -n "${EDEN_SDKROOT}" ] && [ -w "${EDEN_SDKROOT}/System/Library/Frameworks" ]; then \
		mkdir -p ${SDK_FW_DEST}/Versions/A/Headers ${SDK_FW_DEST}/Versions/A/Resources; \
		cp -f ${.TARGET} ${SDK_FW_DEST}/Versions/A/${FRAMEWORK}; \
		cp -f ${.CURDIR}/ldap.h ${.CURDIR}/lber.h ${SDK_FW_DEST}/Versions/A/Headers/; \
		cp -f ${.CURDIR}/Info.plist ${SDK_FW_DEST}/Versions/A/Resources/; \
		ln -sfn A ${SDK_FW_DEST}/Versions/Current; \
		ln -sfn Versions/Current/${FRAMEWORK} ${SDK_FW_DEST}/${FRAMEWORK}; \
		ln -sfn Versions/Current/Headers ${SDK_FW_DEST}/Headers; \
		ln -sfn Versions/Current/Resources ${SDK_FW_DEST}/Resources; \
	fi

.include <bsd.obj.mk>
