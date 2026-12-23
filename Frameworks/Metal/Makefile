# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = Metal
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no

SRCS = Metal.m MTLCompat.m MTLShaderCompiler.m

HEADERS = \
	Metal.h \
	MTLTypes.h \
	MTLPixelFormat.h \
	MTLResource.h \
	MTLBuffer.h \
	MTLTexture.h \
	MTLDepthStencil.h \
	MTLVertexDescriptor.h \
	MTLHeap.h \
	MTLArgumentEncoder.h \
	MTLBlitCommandEncoder.h \
	MTLRenderPass.h \
	MTLCompat.h \
	MTLCommandBuffer.h \
	MTLCommandQueue.h \
	MTLDevice.h \
	CAMetalLayer.h

RESOURCES = Info.plist

CFLAGS += -I${.CURDIR:H} -I${SYSROOT_DIR}/usr/include -F${.OBJDIR} -fblocks -Wno-deprecated-declarations
LDFLAGS += -F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-leden_vkmetal -framework Foundation -framework CoreFoundation \
	-framework IOSurface -framework QuartzCore -framework IOKit -lobjc -lSystem \
	-Wl,-reexported_symbols_list,${.CURDIR}/reexports.txt

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19
LDFLAGS += --target=aarch64-apple-darwin19
.else
CFLAGS += --target=x86_64-apple-darwin19 -mno-avx -mno-avx2 -mno-fma
LDFLAGS += --target=x86_64-apple-darwin19 -mno-avx -mno-avx2 -mno-fma
.endif

Metal.o MTLCompat.o MTLShaderCompiler.o: ${FRAMEWORK_DIR} _copy_headers

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
