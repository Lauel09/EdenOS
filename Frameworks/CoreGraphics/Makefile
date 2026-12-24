SUBDIR =
MK_WERROR = no
FRAMEWORK=CoreGraphics
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

SRCS= \
	CGAffineTransform.m \
	CGBitmapContext.m \
	CGSSymbols.c \
	CGWindowInfo.m \
	CGColor.m \
	CGColorConversionInfo.m \
	CGColorSpace.m \
	CGContext.m \
	CGDataConsumer.m \
	CGDataProvider.m \
	CGDirectDisplay.m \
	CGEvent.m \
	CGFont.m \
	CGFunction.m \
	CGGeometry.m \
	CGGradient.m \
	CGImage.m \
	CGImageDestination.m \
	CGImageProperties.m \
	CGImageSource.m \
	CGLPixelSurface.m \
	CGLayer.m \
	CGPDFContext.m \
	CGPDFScanner.m \
	CGPDFObject.m \
	CGPDFDocument.m \
	CGPDFPage.m \
	CGPath.m \
	CGPathOps.m \
	CGPattern.m \
	CGShading.m \
	CGRenderingBufferProvider.m \
	CGTypeIDs.m

HEADERS= \
	CGAffineTransform.h \
	CGBitmapContext.h \
	CGColor.h \
	CGColorConversionInfo.h \
	CGColorSpace.h \
	CGContext.h \
	CGConversions.h \
	CGDataConsumer.h \
	CGDataProvider.h \
	CGDirectDisplay.h \
	CGError.h \
	CGEvent.h \
	CGFont.h \
	CGFunction.h \
	CGGeometry.h \
	CGGradient.h \
	CGImage.h \
	CGImageDestination.h \
	CGImageProperties.h \
	CGImageSource.h \
	CGLPixelSurface.h \
	CGLayer.h \
	CGPDFContext.h \
	CGPDFContentStream.h \
	CGPDFOperatorTable.h \
	CGPDFScanner.h \
	CGPDFArray.h \
	CGPDFDictionary.h \
	CGPDFObject.h \
	CGPDFStream.h \
	CGPDFString.h \
	CGPDFDocument.h \
	CGPDFPage.h \
	CGPath.h \
	CGPattern.h \
	CGShading.h \
	CGRenderingBufferProvider.h \
	CGWindow.h \
	CGWindowLevel.h \
	CoreGraphics.h \
	CoreGraphicsExport.h \
	CoreText.h

RESOURCES=Info.plist
_CG_ARCH = ${TARGET_ARCH:U${MACHINE_ARCH}:S/aarch64/arm64/:S/amd64/x86_64/}

.if "${TARGET_ARCH:U${MACHINE_ARCH}}" == "x86_64" || "${TARGET_ARCH:U${MACHINE_ARCH}}" == "amd64"
_CG_SWIFT_TARGET = x86_64-apple-macos15.0
_CG_SWIFT_EXTRA = -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.else
_CG_SWIFT_TARGET = arm64-apple-macos15.0
_CG_SWIFT_EXTRA =
.endif

_CG_SWIFT_OBJ = ${.OBJDIR}/CoreGraphicsSwift.o
_CG_SWIFT_LIBDIR = ${SYSROOT_DIR}/usr/lib/swift

# Cold-sysroot bootstrap: link the Swift overlay only once usr/lib/swift is staged.
.if exists(${_CG_SWIFT_LIBDIR}/libswiftCore.dylib) && \
    exists(${_CG_SWIFT_LIBDIR}/libswiftCoreFoundation.dylib) && \
    exists(${_CG_SWIFT_LIBDIR}/libswiftObjectiveC.dylib)
_CG_HAVE_SWIFT = 1
.else
_CG_HAVE_SWIFT = 0
.endif

CFLAGS+= -arch ${_CG_ARCH} -I${.CURDIR:H}/OpenGL -I${.CURDIR:H} -I${.OBJDIR:H} -fblocks \
	-I${.CURDIR}/Foundation/Headers -I${.OBJDIR} \
	-I${ROOT_SOURCE_DIR}/CoreServices -Wno-implicit-function-declaration
# Apple's CoreGraphics re-exports SkyLight (LC_LOAD_UPWARD_DYLIB); the CGS*
# names clients link against are aliases of SkyLight's SLS* implementations.
# Apple: dyld_info -linked_dylibs CoreGraphics (upward SkyLight), all_dyld_cache
# -exports ([re-export] _CGSMainConnectionID <- _SLSMainConnectionID from SkyLight).
# LC versions per SDK CoreGraphics.tbd (MacOSX26.2.sdk): cur 1965.2.3 compat 64.
# No undefined GL symbols: CGLPixelSurface no longer calls CGLBindBuffer et al.
# (absent from Apple's OpenGL; host CG imports none), so RTLD_NOW binds clean.
LDFLAGS+= -arch ${_CG_ARCH} -Wl,-syslibroot,${SYSROOT_DIR} \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-Wl,-upward_library,${SYSROOT_DIR}/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight
.if ${_CG_HAVE_SWIFT} == 1
LDFLAGS+= ${_CG_SWIFT_OBJ} \
	${_CG_SWIFT_LIBDIR}/libswiftCore.dylib \
	${_CG_SWIFT_LIBDIR}/libswiftCoreFoundation.dylib \
	${_CG_SWIFT_LIBDIR}/libswiftObjectiveC.dylib
.endif
LDFLAGS+= -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework Onyx2D -framework ColorSync -framework Foundation -framework CoreFoundation \
	-lobjc -lSystem \
	-Wl,-current_version,1965.2.3 -Wl,-compatibility_version,64

#-framework OpenGL

all: copy-headers libCoreGraphics.a

copy-headers:
	ln -sf ${.CURDIR:H}/OpenGL/include ${.OBJDIR}/OpenGL

.if ${_CG_HAVE_SWIFT} == 1
${_CG_SWIFT_OBJ}: ${.CURDIR}/CoreGraphicsSwift.swift
	unset SDKROOT; \
	ROOT="${ROOT_SOURCE_DIR:U${SRCTOP:U${.CURDIR:H:H}}}"; \
	[ -n "$$ROOT" ] || ROOT="${.CURDIR:H:H}"; \
	EDEN_ROOT="$$ROOT"; \
	BUILD_ROOT="${ROOT_BINARY_DIR:U${BUILD_ROOT:U${SYSROOT_DIR:U:H}}}"; \
	[ -n "$$BUILD_ROOT" ] || BUILD_ROOT="$$(CDPATH= cd -- "$$ROOT/.." && pwd -P)/build"; \
	export ROOT EDEN_ROOT BUILD_ROOT; \
	. "$$ROOT/tools/lib/toolchain-env.sh"; \
	eden_toolchain_init "${TARGET_ARCH:Uarm64}"; \
	_sdk="$$(PATH="/usr/bin:$$PATH" eden_find_sdk)"; _swiftc="$$(PATH="/usr/bin:$$PATH" eden_find_swiftc)"; \
	"$$_swiftc" -O -wmo -parse-as-library -enable-library-evolution \
		-module-name CoreGraphics -import-underlying-module \
		-target ${_CG_SWIFT_TARGET} -sdk "$$_sdk" ${_CG_SWIFT_EXTRA} \
		-c ${.CURDIR}/CoreGraphicsSwift.swift -o ${.TARGET}

${FRAMEWORK}: ${_CG_SWIFT_OBJ}
.endif

fmwk-install-hook:
	_cg_bin="${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}"; \
	if [ "${_CG_HAVE_SWIFT}" = "1" ]; then \
		for _dep in \
			libswiftCore.dylib \
			libswiftCoreFoundation.dylib \
			libswift_Concurrency.dylib \
			libswiftDarwin.dylib \
			libswiftDispatch.dylib \
			libswiftObjectiveC.dylib \
			libswiftFoundation.dylib \
			libswift_StringProcessing.dylib \
			libswift_errno.dylib \
			libswiftos.dylib; do \
			install_name_tool -change "@rpath/$$_dep" "/usr/lib/swift/$$_dep" "$$_cg_bin" 2>/dev/null || true; \
		done; \
	fi; \
	codesign -f -s - "$$_cg_bin" 2>/dev/null || true
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@if [ -d "${EDEN_SDKROOT}" ]; then \
		sdk_real=$$(cd "${EDEN_SDKROOT}" && pwd -P); \
		_sdk_ok=0; \
		case "${_CG_ARCH}" in \
			arm64) printf '%s\n' "$$sdk_real" | grep -qE 'amd64|x86_64' || _sdk_ok=1 ;; \
			*)     printf '%s\n' "$$sdk_real" | grep -qE 'arm64|aarch64' || _sdk_ok=1 ;; \
		esac; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi; \
	fi

.include <rvn.framework.mk>
LDFLAGS := ${LDFLAGS:N--sysroot=*}
.if ${_CG_HAVE_SWIFT} == 1
LDFLAGS+= '-Wl,-U,__swift_FORCE_LOAD_$$_swiftDispatch' \
	'-Wl,-U,__swift_FORCE_LOAD_$$_swiftIOKit' \
	'-Wl,-U,__swift_FORCE_LOAD_$$_swift_Builtin_float'
.endif
