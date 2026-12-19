# SPDX-License-Identifier: MPL-2.0
# LDAP.framework — OpenLDAP 2.4 / macOS 26 ABI-compatible C framework.
# Install name: /System/Library/Frameworks/LDAP.framework/Versions/A/LDAP
# Compatibility version: 1.0.0, Current version: 2.4.0

MK_WERROR = no
MK_OBJC_RUNTIME = no
FRAMEWORK = LDAP
VERSION = A

SRCS = ber.c ldap.c ldap_stubs.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${.CURDIR} -Wall -Wextra -Wno-unused-parameter -fPIC

LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -dynamiclib \
	-Wl,-install_name,/System/Library/Frameworks/LDAP.framework/Versions/A/LDAP \
	-Wl,-compatibility_version,1.0.0 \
	-Wl,-current_version,2.4.0 \
	-L${EDEN_SDKROOT}/usr/lib -lSystem

FW_DEST = ${SYSROOT_DIR}/System/Library/Frameworks/LDAP.framework
SDK_FW_DEST = ${EDEN_SDKROOT}/System/Library/Frameworks/LDAP.framework

all: ${.OBJDIR}/${FRAMEWORK}

${.OBJDIR}/${FRAMEWORK}: ${SRCS:.c=.o}
	${CC} ${LDFLAGS} -o ${.TARGET} ${SRCS:.c=.o}
	mkdir -p ${FW_DEST}/Versions/A/Headers ${FW_DEST}/Versions/A/Resources
	cp -f ${.TARGET} ${FW_DEST}/Versions/A/${FRAMEWORK}
	cp -f ${.CURDIR}/ldap.h ${.CURDIR}/lber.h ${FW_DEST}/Versions/A/Headers/
	cp -f ${.CURDIR}/Info.plist ${FW_DEST}/Versions/A/Resources/
	ln -sfn A ${FW_DEST}/Versions/Current
	ln -sfn Versions/Current/${FRAMEWORK} ${FW_DEST}/${FRAMEWORK}
	ln -sfn Versions/Current/Headers ${FW_DEST}/Headers
	ln -sfn Versions/Current/Resources ${FW_DEST}/Resources
	@if [ -n "${EDEN_SDKROOT}" ] && [ -d "${EDEN_SDKROOT}/System/Library/Frameworks" ]; then \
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
