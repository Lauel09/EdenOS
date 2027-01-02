# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# EdenOS Dock -- Swift (DockCore + DockApp) + Objective-C (DockRender +
# DockAdapters) + QuartzCore / SkyLight / HarmonyShellUI.
#
# The Swift sources are compiled as ONE module object (DockSwift.o) with the
# Objective-C service headers exposed through DockBridge.h; the Objective-C
# sources are ARC.  Both halves are linked into the Dock agent executable.

PROG = Dock
MAN =
MK_WERROR = no
MK_PIE = no

SRCS = \
	DockAdapters/DockHost.m \
	DockAdapters/DockHarmony.m \
	DockAdapters/DockWorkspaceService.m \
	DockAdapters/DockFileService.m \
	DockAdapters/DockMenuService.m \
	DockAdapters/DockStackScanner.m \
	DockAdapters/DockInputService.m \
	DockAdapters/DockIPCServer.m \
	DockRender/DockSkyLight.m \
	DockRender/DockRenderService.m \
	DockRender/DockTexture.m \
	DockRender/DockIcons.m

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fobjc-arc -fblocks \
	-I${.CURDIR} -I${.CURDIR}/DockAdapters -I${.CURDIR}/DockRender \
	-I${.CURDIR}/.. -I${.CURDIR}/../SkyLightServer -I${ROOT_SOURCE_DIR}/Frameworks \
	-I${ROOT_SOURCE_DIR}/include -I${SYSROOT_DIR}/usr/include \
	-iframework ${EDEN_SDKROOT}/System/Library/Frameworks \
	-iframework ${SYSROOT_DIR}/System/Library/Frameworks \
	-iframework ${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks \
	-iframework ${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-Wno-nullability-completeness

# ---- Swift half (DockCore + DockApp) --------------------------------------

_DOCK_ARCH = ${TARGET_ARCH:Uarm64}
.if ${_DOCK_ARCH} == "x86_64" || ${_DOCK_ARCH} == "amd64"
_DOCK_SWIFT_TARGET = x86_64-apple-macos15.0
_DOCK_SWIFT_EXTRA = -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma
.else
_DOCK_SWIFT_TARGET = arm64-apple-macos15.0
_DOCK_SWIFT_EXTRA =
.endif

_DOCK_SWIFT_SRCS = \
	${.CURDIR}/DockCore/DockModel.swift \
	${.CURDIR}/DockCore/DockPreferences.swift \
	${.CURDIR}/DockCore/DockLayout.swift \
	${.CURDIR}/DockCore/DockAnimation.swift \
	${.CURDIR}/DockCore/DockVisibility.swift \
	${.CURDIR}/DockCore/DockMenuBuilder.swift \
	${.CURDIR}/DockApp/DockFrameClock.swift \
	${.CURDIR}/DockApp/DockController.swift \
	${.CURDIR}/DockApp/DockRenderFrameBuilder.swift \
	${.CURDIR}/DockApp/DockInteraction.swift \
	${.CURDIR}/DockApp/main.swift

_DOCK_SWIFT_HDRS = \
	${.CURDIR}/DockBridge.h \
	${.CURDIR}/DockTypes.h \
	${.CURDIR}/DockIPC.h \
	${.CURDIR}/DockAdapters/DockHost.h \
	${.CURDIR}/DockAdapters/DockHarmony.h \
	${.CURDIR}/DockAdapters/DockRenderService.h \
	${.CURDIR}/DockAdapters/DockWorkspaceService.h \
	${.CURDIR}/DockAdapters/DockFileService.h \
	${.CURDIR}/DockAdapters/DockMenuService.h \
	${.CURDIR}/DockAdapters/DockStackScanner.h \
	${.CURDIR}/DockAdapters/DockInputService.h \
	${.CURDIR}/DockAdapters/DockIPCServer.h \
	${.CURDIR}/DockRender/DockTextMetrics.h

_DOCK_SWIFT_OBJ = DockSwift.o
_DOCK_SWIFT_LIBDIR = ${SYSROOT_DIR}/usr/lib/swift

_DOCK_SWIFT_LIBS = \
	${_DOCK_SWIFT_LIBDIR}/libswiftCore.dylib \
	${_DOCK_SWIFT_LIBDIR}/libswiftCoreFoundation.dylib \
	${_DOCK_SWIFT_LIBDIR}/libswiftCoreGraphics.dylib \
	${_DOCK_SWIFT_LIBDIR}/libswiftObjectiveC.dylib \
	${_DOCK_SWIFT_LIBDIR}/libswiftFoundation.dylib \
	${_DOCK_SWIFT_LIBDIR}/libswiftAppKit.dylib \
	${_DOCK_SWIFT_LIBDIR}/libswift_Concurrency.dylib \
	${_DOCK_SWIFT_LIBDIR}/libswiftDarwin.dylib \
	${_DOCK_SWIFT_LIBDIR}/libswiftDispatch.dylib

.if exists(${_DOCK_SWIFT_LIBDIR}/libswift_StringProcessing.dylib)
_DOCK_SWIFT_LIBS+= ${_DOCK_SWIFT_LIBDIR}/libswift_StringProcessing.dylib
.endif
.if exists(${_DOCK_SWIFT_LIBDIR}/libswiftos.dylib)
_DOCK_SWIFT_LIBS+= ${_DOCK_SWIFT_LIBDIR}/libswiftos.dylib
.endif

LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -L${EDEN_SDKROOT}/usr/lib/system -L${SYSROOT_DIR}/usr/lib \
	-L${_DOCK_SWIFT_LIBDIR} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	${_DOCK_SWIFT_LIBS} \
	'-Wl,-U,__swift_FORCE_LOAD_$$_swiftCoreImage' \
	'-Wl,-U,__swift_FORCE_LOAD_$$_swiftMetal' \
	'-Wl,-U,__swift_FORCE_LOAD_$$_swiftOSLog' \
	'-Wl,-U,__swift_FORCE_LOAD_$$_swiftQuartzCore' \
	'-Wl,-U,__swift_FORCE_LOAD_$$_swiftSpatial' \
	'-Wl,-U,__swift_FORCE_LOAD_$$_swiftUniformTypeIdentifiers' \
	'-Wl,-U,__swift_FORCE_LOAD_$$_swiftsimd' \
	-Wl,-rpath,/usr/lib/swift

# The Swift module object is linked like any other object in the program.
OBJS+= ${_DOCK_SWIFT_OBJ}

LDADD = -lHarmonyShellUI -lSystem -lobjc -lpthread -framework Foundation -framework CoreFoundation \
	-framework CoreGraphics -framework CoreText -framework CoreUI \
	-framework IOSurface -framework IOKit -framework SkyLight \
	-framework CoreServices -framework LaunchServices \
	-framework QuartzCore -framework AppKit

_DOCK_ROOT = ${ROOT_SOURCE_DIR:U${.CURDIR}/../..}
${_DOCK_SWIFT_OBJ}: ${_DOCK_SWIFT_SRCS} ${_DOCK_SWIFT_HDRS}
	. "${_DOCK_ROOT}/tools/lib/toolchain-env.sh"; \
	ROOT="${_DOCK_ROOT}" \
	BUILD_ROOT="${ROOT_BINARY_DIR:U${BUILD_ROOT:U${SYSROOT_DIR:U:H}}}" \
		eden_toolchain_init "${_DOCK_ARCH}"; \
	_sdk="$$(eden_find_sdk)"; _swiftc="$$(eden_find_swiftc)"; \
	_swift_stub_flag=""; \
	if "$$_swiftc" -frontend -help-hidden 2>/dev/null | grep -q -- -disable-objc-msgsend-selector-stubs; then \
		_swift_stub_flag="-Xfrontend -disable-objc-msgsend-selector-stubs"; \
	fi; \
	"$$_swiftc" -O -wmo -swift-version 5 \
		$$_swift_stub_flag \
		-module-name Dock \
		-module-cache-path "${.OBJDIR}/swift-module-cache" \
		-import-objc-header "${.CURDIR}/DockBridge.h" \
		-Xcc -DDOCK_SWIFT_IMPORT=1 \
		-Xcc -I"${.CURDIR}" -Xcc -I"${.CURDIR}/DockAdapters" -Xcc -I"${.CURDIR}/DockRender" \
		-target ${_DOCK_SWIFT_TARGET} -sdk "$$_sdk" ${_DOCK_SWIFT_EXTRA} \
		-c ${_DOCK_SWIFT_SRCS} -o ${.TARGET}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/System/Library/CoreServices/Dock.app/Contents/MacOS
	mkdir -p ${SYSROOT_DIR}/System/Library/CoreServices/Dock.app/Contents/Resources
	mkdir -p ${SYSROOT_DIR}/System/Library/LaunchAgents
	cp -f ${PROG} ${SYSROOT_DIR}/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock
	cp -f ${.CURDIR}/Info.plist ${SYSROOT_DIR}/System/Library/CoreServices/Dock.app/Contents/Info.plist
	cp -f ${.CURDIR}/Resources/default.plist ${SYSROOT_DIR}/System/Library/CoreServices/Dock.app/Contents/Resources/default.plist
	cp -f ${.CURDIR}/com.apple.Dock.agent.plist ${SYSROOT_DIR}/System/Library/LaunchAgents/

.include <bsd.prog.mk>
