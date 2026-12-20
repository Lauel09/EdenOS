MK_WERROR = no
FRAMEWORK = ColorSync
FMWK_VERSION = A
SRCS = ColorSync.c ColorSyncProfile.c ColorSyncICC.c ColorSyncTransform.c
HEADERS = ColorSync.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
CFLAGS += -I${ROOT_SOURCE_DIR}/contrib/lcms2/include
LDFLAGS = ${SYSROOT_DIR}/usr/lib/liblcms2.a -lSystem -framework CoreFoundation -Wl,-compatibility_version,1.0.0 -Wl,-current_version,3813.2.2

fmwk-install-hook:
	mkdir -p ${EDEN_SDKROOT}/System/Library/Frameworks \
	  ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${EDEN_SDKROOT}/System/Library/Frameworks
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks

.include <rvn.framework.mk>
