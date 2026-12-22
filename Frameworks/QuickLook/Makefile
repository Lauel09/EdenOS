# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = QuickLook
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = QLGenerator.c
HEADERS = QuickLook.h QLBase.h QLGenerator.h

CFLAGS = -I${.CURDIR} -I${.CURDIR}/.. -I${EDEN_SDKROOT}/usr/include \
         -fconstant-cfstrings -Wno-nullability-completeness
LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          -Wl,-install_name,/System/Library/Frameworks/QuickLook.framework/Versions/A/QuickLook \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          -framework CoreFoundation -lSystem

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks \
	  ${EDEN_SDKROOT}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework \
	  ${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${EDEN_SDKROOT}/System/Library/Frameworks/

.include <rvn.framework.mk>
