FRAMEWORK=IOSurface
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no

SRCS= IOSurface.m

HEADERS= \
	IOSurface.h \
	IOSurfaceAPI.h \
	IOSurfaceBase.h \
	IOSurfaceObjC.h \
	IOSurfaceRef.h \
	IOSurfaceTypes.h

RESOURCES=Info.plist
CFLAGS+= -I${.CURDIR:H} -fblocks -Wno-implicit-function-declaration
LDFLAGS+= -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-framework Foundation -framework CoreFoundation -framework IOKit -framework System -lobjc -lSystem

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@if [ -d "${EDEN_SDKROOT}" ]; then \
		sdk_real=$$(cd "${EDEN_SDKROOT}" && pwd -P); \
		if [ "${TARGET_ARCH}" = "arm64" ] || [ "${TARGET_ARCH}" = "aarch64" ] || ! printf '%s\n' "$$sdk_real" | grep -q "arm64"; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi; \
	fi

.include <rvn.framework.mk>
