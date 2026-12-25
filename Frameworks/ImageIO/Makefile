FRAMEWORK=ImageIO
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no

SRCS= ImageIO.m CGImageSource.m CGImageSourceICNS.m CGImageDestination.m CGImageProperties.m CGImageConstants.m CGImageAnimation.m \
	IIOExifParser.m IIOIptcParser.m IIOXmpMetadata.m IIOCodecs.m

HEADERS= \
	ImageIO.h \
	CGImageSource.h \
	CGImageDestination.h \
	CGImageProperties.h \
	CGImageMetadata.h \
	CGImageAnimation.h

_IIO_ARCH = ${TARGET_ARCH:Uarm64:S/aarch64/arm64/:S/amd64/x86_64/}
RESOURCES=Info.plist
CFLAGS+= -O2 -arch ${_IIO_ARCH} -I${.CURDIR:H} -I${ROOT_SOURCE_DIR}/Libraries/zlib -I${ROOT_SOURCE_DIR}/Libraries/libxml2/include -I${SYSROOT_DIR}/usr/include -fblocks -Wno-implicit-function-declaration
.if "${_IIO_ARCH}" == "x86_64"
CFLAGS+= -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
LDFLAGS+= -arch ${_IIO_ARCH} -Wl,-upward_library,${SYSROOT_DIR}/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics
# LC versions: SDK ImageIO.tbd (MacOSX26.2.sdk) carries no version fields;
# host LC_ID is 1.0.0/1.0.0 (host dyld_info, per F13).
LDFLAGS+= -F${SYSROOT_DIR}/System/Library/Frameworks -L${SYSROOT_DIR}/usr/lib \
	-ltiff -lwebp -lwebpdemux -lwebpmux -lavif -ltinyexr -Wl,-force_load,${SYSROOT_DIR}/usr/lib/libjpeg.a -lxml2 \
	-framework CoreGraphics -framework Onyx2D -framework Foundation -framework CoreFoundation \
	-lc++ -lobjc -lSystem -lz \
	-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@_sdk_rc=0; \
	sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${TARGET_ARCH:Uarm64}" "ImageIO" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi;

.include <rvn.framework.mk>
