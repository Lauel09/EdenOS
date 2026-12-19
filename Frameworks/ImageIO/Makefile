FRAMEWORK=ImageIO
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no

SRCS= ImageIO.m CGImageSource.m CGImageSourceICNS.m CGImageDestination.m CGImageProperties.m CGImageConstants.m CGImageAnimation.m

HEADERS= \
	ImageIO.h \
	CGImageSource.h \
	CGImageDestination.h \
	CGImageProperties.h \
	CGImageMetadata.h \
	CGImageAnimation.h

RESOURCES=Info.plist
CFLAGS+= -I${.CURDIR:H} -I${ROOT_SOURCE_DIR}/Libraries/zlib -fblocks -Wno-implicit-function-declaration
LDFLAGS+= -Wl,-upward_library,${SYSROOT_DIR}/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics
# LC versions: SDK ImageIO.tbd (MacOSX26.2.sdk) carries no version fields;
# host LC_ID is 1.0.0/1.0.0 (host dyld_info, per F13).
LDFLAGS+= -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework CoreGraphics -framework Onyx2D -framework Foundation -framework CoreFoundation -lobjc -lSystem -lz \
	-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
