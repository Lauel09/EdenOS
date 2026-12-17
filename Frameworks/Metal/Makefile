# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = Metal
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no

SRCS = Metal.m

HEADERS = \
	Metal.h \
	MTLTypes.h \
	MTLPixelFormat.h \
	MTLResource.h \
	MTLBuffer.h \
	MTLTexture.h \
	MTLBlitCommandEncoder.h \
	MTLRenderPass.h \
	MTLCommandBuffer.h \
	MTLCommandQueue.h \
	MTLDevice.h

RESOURCES = Info.plist

CFLAGS += -I${.CURDIR:H} -F${.OBJDIR} -fblocks -Wno-deprecated-declarations
LDFLAGS += -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework Foundation -framework CoreFoundation -framework IOKit -lobjc -lSystem

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19
LDFLAGS += --target=aarch64-apple-darwin19
.endif

Metal.o: ${FRAMEWORK_DIR} _copy_headers

fmwk-install-hook:
.for dir in ${RAVYN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
