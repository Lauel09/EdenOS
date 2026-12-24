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
${FRAMEWORK_DIR}/Versions/${FMWK_VERSION}/${FRAMEWORK}: ${.CURDIR}/reexports.txt

fmwk-install-hook:
	@bin="${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}"; \
	if nm -gU "$$bin" | awk 'NF >= 3 && $$2 ~ /^[SDTB]$$/ && ($$3 == "_OBJC_CLASS_$$_CAMetalLayer" || $$3 == "_OBJC_METACLASS_$$_CAMetalLayer" || $$3 == "_OBJC_CLASS_$$_EdenCAMetalDrawable" || $$3 == "_OBJC_METACLASS_$$_EdenCAMetalDrawable") { exit 1 }'; then \
		:; \
	else \
		echo "ERROR: Metal.framework must not define CAMetalLayer or EdenCAMetalDrawable (owned by QuartzCore.framework)" >&2; \
		exit 1; \
	fi; \
	for sym in '_OBJC_CLASS_$$_CAMetalLayer' '_OBJC_METACLASS_$$_CAMetalLayer'; do \
		if ! nm -g "$$bin" | awk -v s="$$sym" '$$1 == "I" && $$2 == s { ok = 1; exit } END { exit(ok ? 0 : 1) }'; then \
			echo "ERROR: Metal.framework missing indirect re-export for $$sym" >&2; \
			exit 1; \
		fi; \
	done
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
