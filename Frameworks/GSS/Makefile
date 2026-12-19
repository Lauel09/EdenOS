# SPDX-License-Identifier: MPL-2.0
# GSS.framework — Apple Heimdal / RFC 2744 GSS-API C framework.
# Install name: /System/Library/Frameworks/GSS.framework/Versions/A/GSS
# Compatibility version: 1.0.0, Current version: 1.0.0

MK_WERROR = no
MK_OBJC_RUNTIME = no
FRAMEWORK = GSS
VERSION = A

SRCS = gss_oids.c gss_core.c gss_stubs.c
HDRS = GSS.h gssapi.h gssapi_oid.h gssapi_krb5.h gssapi_spnego.h gssapi_apple.h

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${.CURDIR} -I${.CURDIR:H}/CoreFoundation -Wall -Wextra -Wno-unused-parameter -fPIC

LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -dynamiclib \
	-Wl,-install_name,/System/Library/Frameworks/GSS.framework/Versions/A/GSS \
	-Wl,-compatibility_version,1.0.0 \
	-Wl,-current_version,1.0.0 \
	-F${SYSROOT_DIR}/System/Library/Frameworks -F${EDEN_SDKROOT}/System/Library/Frameworks \
	-framework CoreFoundation -L${EDEN_SDKROOT}/usr/lib -lSystem

FW_DEST = ${SYSROOT_DIR}/System/Library/Frameworks/GSS.framework
SDK_FW_DEST = ${EDEN_SDKROOT}/System/Library/Frameworks/GSS.framework

all: ${.OBJDIR}/${FRAMEWORK}

${.OBJDIR}/${FRAMEWORK}: ${SRCS:.c=.o}
	${CC} ${LDFLAGS} -o ${.TARGET} ${SRCS:.c=.o}
	mkdir -p ${FW_DEST}/Versions/A/Headers ${FW_DEST}/Versions/A/Resources
	cp -f ${.TARGET} ${FW_DEST}/Versions/A/${FRAMEWORK}
	for h in ${HDRS}; do cp -f ${.CURDIR}/$$h ${FW_DEST}/Versions/A/Headers/; done
	cp -f ${.CURDIR}/Info.plist ${FW_DEST}/Versions/A/Resources/
	ln -sfn A ${FW_DEST}/Versions/Current
	ln -sfn Versions/Current/${FRAMEWORK} ${FW_DEST}/${FRAMEWORK}
	ln -sfn Versions/Current/Headers ${FW_DEST}/Headers
	ln -sfn Versions/Current/Resources ${FW_DEST}/Resources
	@if [ -n "${EDEN_SDKROOT}" ] && [ -d "${EDEN_SDKROOT}/System/Library/Frameworks" ]; then \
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
