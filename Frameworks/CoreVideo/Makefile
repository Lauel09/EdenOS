MK_WERROR = no
FRAMEWORK=CoreVideo
FMWK_VERSION=A

SRCS= CVBase.m CVBuffer.m CVPixelBuffer.m CVPixelBufferPool.m CVDisplayLink.m
HEADERS= CVBase.h CVBuffer.h CVImageBuffer.h CVPixelBuffer.h CVPixelBufferIOSurface.h CVPixelBufferPool.h CVDisplayLink.h CVReturn.h CoreVideo.h
RESOURCES=Info.plist

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

CFLAGS+= ${FMWK_CFLAGS} -I${.CURDIR} -I${.CURDIR:H} -I${.CURDIR:H}/OpenGL/include \
	-I../Foundation/Headers -Wno-error=strict-prototypes \
	-Wno-error=missing-method-return-type -Wno-error=expansion-to-defined
LDFLAGS+= -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework IOSurface -framework CoreFoundation -framework Foundation \
	-framework CoreGraphics -lobjc -lSystem

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks

.include <rvn.framework.mk>
