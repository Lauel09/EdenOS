MK_WERROR = no
FRAMEWORK=CoreVideo
FMWK_VERSION=A

SRCS= CVBase.m CVBuffer.m CVPixelBuffer.m CVPixelBufferPool.m CVDisplayLink.m
HEADERS= CVBase.h CVBuffer.h CVImageBuffer.h CVPixelBuffer.h CVPixelBufferIOSurface.h CVPixelBufferPool.h CVDisplayLink.h CVReturn.h CoreVideo.h
RESOURCES=Info.plist

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

CFLAGS+= ${FMWK_CFLAGS} -I${ROOT_SOURCE_DIR}/include -I${.CURDIR} -I${.CURDIR:H} -I${.CURDIR:H}/OpenGL/include \
	-I../Foundation/Headers -Wno-error=strict-prototypes \
	-Wno-error=missing-method-return-type -Wno-error=expansion-to-defined
.if "${TARGET_ARCH:Uarm64}" == "x86_64" || "${TARGET_ARCH:Uarm64}" == "amd64"
CFLAGS+= -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
LDFLAGS+= -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework IOSurface -framework CoreFoundation -framework Foundation \
	-framework CoreGraphics -lobjc -lSystem

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@_sdk_rc=0; \
	sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${TARGET_ARCH:Uarm64}" "CoreVideo" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi;

.include <rvn.framework.mk>
