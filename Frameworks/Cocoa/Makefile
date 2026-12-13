MK_WERROR = no
FRAMEWORK = Cocoa
FMWK_VERSION = A
SRCS = Cocoa.m
HEADERS = Cocoa.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
LDFLAGS = -F${RAVYN_SDKROOT}/System/Library/Frameworks \
	-Wl,-reexport_framework,AppKit -Wl,-reexport_framework,CoreData \
	-framework Foundation -lSystem \
	-Wl,-compatibility_version,1.0.0 -Wl,-current_version,24.0.0

fmwk-install-hook:
	mkdir -p ${RAVYN_SDKROOT}/System/Library/Frameworks \
	  ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${RAVYN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${RAVYN_SDKROOT}/System/Library/Frameworks
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks

.include <rvn.framework.mk>
