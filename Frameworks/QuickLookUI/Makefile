# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = QuickLookUI
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = QuickLookUI.m
HEADERS = QuickLookUI.h QLPreviewPanel.h QLPreviewView.h QLPreviewProvider.h

CFLAGS = -I${.CURDIR} -F${SYSROOT_DIR}/System/Library/Frameworks \
         -I${EDEN_SDKROOT}/usr/include \
         -fobjc-arc -fblocks -Wno-nullability-completeness
LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          -Wl,-install_name,/System/Library/Frameworks/QuickLookUI.framework/Versions/A/QuickLookUI \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          -framework AppKit -framework CoreGraphics -framework Foundation \
          -framework CoreFoundation -framework QuickLook -lobjc -lSystem

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks \
	  ${EDEN_SDKROOT}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework \
	  ${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${EDEN_SDKROOT}/System/Library/Frameworks/

.include <rvn.framework.mk>
