FRAMEWORK=CoreVideo
FMWK_VERSION=A
MK_WERROR=no
SLF=/System/Library/Frameworks
INSTALL_NAME_DIR=${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

SRCS= CVDisplayLink.m
HEADERS= CVBase.h CVDisplayLink.h CVReturn.h CoreVideo.h
RESOURCES=Info.plist
CFLAGS+= ${FMWK_CFLAGS} -F${EDEN_SDKROOT}/System/Library/Frameworks \
	-I${.CURDIR}/.. -I${ROOT_SOURCE_DIR}/Frameworks/Foundation/Headers \
	-Wno-missing-method-return-type
LDFLAGS= -F${EDEN_SDKROOT}/System/Library/Frameworks \
	-framework Foundation -framework CoreFoundation -framework OpenGL -lSystem \
	-Wl,-compatibility_version,1.0.0 -Wl,-current_version,1.5.0

fmwk-install-hook:
	mkdir -p ${EDEN_SDKROOT}/System/Library/Frameworks ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework \
	       ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${EDEN_SDKROOT}/System/Library/Frameworks
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks

.include <rvn.framework.mk>
