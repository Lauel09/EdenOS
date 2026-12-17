# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = Carbon
FMWK_VERSION = A
SRCS = Carbon.c
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
MK_WERROR = no
CFLAGS += -I${EDEN_SDKROOT}/System/Library/Frameworks/CoreFoundation.framework/Headers
LDFLAGS = -F${EDEN_SDKROOT}/System/Library/Frameworks -framework CoreFoundation \
	-Wl,-compatibility_version,2.0.0 -Wl,-current_version,170.0.0

fmwk-install-hook:
	mkdir -p ${EDEN_SDKROOT}/System/Library/Frameworks ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework \
	       ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${EDEN_SDKROOT}/System/Library/Frameworks
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks

.include <rvn.framework.mk>
