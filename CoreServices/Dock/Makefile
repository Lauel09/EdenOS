PROG = Dock
MAN =
MK_WERROR = no
MK_PIE = no
SRCS = main.m DockAnim.c DockState.c DockDrag.c DockTrash.m DockPrefs.c DockLaunchGuard.c \
	DockProcessWatcher.c DockEventLoop.c DockSessionPolicy.c DockLayoutMath.c DockMinimizedMeta.c \
	DockStylePill.c DockStyleShelf.c DockStyleRegistry.c \
	DockSurfaceDraw.c DockOverlayBridge.m DockLayout.m DockRenderer.m DockProcessTracker.m \
	DockWindowTracker.m DockTooltip.m DockContextMenu.m DockStackPopover.m DockDragDrop.m \
	DockIPCServer.m DockInput.m
CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${.CURDIR} -I${.CURDIR}/.. -I${.CURDIR}/../SkyLightServer -I${ROOT_SOURCE_DIR}/Frameworks \
	-I${ROOT_SOURCE_DIR}/include -I${SYSROOT_DIR}/usr/include \
	-iframework ${EDEN_SDKROOT}/System/Library/Frameworks \
	-iframework ${SYSROOT_DIR}/System/Library/Frameworks \
	-iframework ${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -L${EDEN_SDKROOT}/usr/lib/system -L${SYSROOT_DIR}/usr/lib \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks
LDADD = -lHarmonyShellUI -lSystem -lobjc -lpthread -framework Foundation -framework CoreFoundation \
	-framework CoreGraphics -framework CoreText -framework CoreUI \
	-framework IOSurface -framework IOKit -framework SkyLight \
	-framework CoreServices -framework LaunchServices

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/System/Library/CoreServices/Dock.app/Contents/MacOS
	mkdir -p ${SYSROOT_DIR}/System/Library/LaunchAgents
	cp -f ${PROG} ${SYSROOT_DIR}/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock
	cp -f ${.CURDIR}/Info.plist ${SYSROOT_DIR}/System/Library/CoreServices/Dock.app/Contents/Info.plist
	cp -f ${.CURDIR}/com.apple.Dock.agent.plist ${SYSROOT_DIR}/System/Library/LaunchAgents/

.include <bsd.prog.mk>
