# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = MetalKit
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no

SRCS = MetalKit.m

HEADERS = \
	MetalKit.h \
	MTKView.h \
	MTKTextureLoader.h

RESOURCES = Info.plist

CFLAGS += -I${.CURDIR:H} -F${.OBJDIR} -F${SYSROOT_DIR}/System/Library/Frameworks -fblocks -Wno-deprecated-declarations
LDFLAGS += -Wl,-syslibroot,${SYSROOT_DIR} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-framework Metal -framework CoreGraphics -framework ImageIO -framework Foundation -framework CoreFoundation -lobjc -lSystem

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19
LDFLAGS += --target=aarch64-apple-darwin19
.else
CFLAGS += --target=x86_64-apple-darwin19 -march=penryn -mno-avx -mno-avx2 -mno-fma
LDFLAGS += --target=x86_64-apple-darwin19 -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

MetalKit.o: ${FRAMEWORK_DIR} _copy_headers

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@_sdk_rc=0; \
	sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${TARGET_ARCH:Uarm64}" "MetalKit" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi;

.include <rvn.framework.mk>
