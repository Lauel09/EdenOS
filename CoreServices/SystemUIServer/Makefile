PROG = SystemUIServer
MAN =
MK_WERROR = no
MK_PIE = no
.PATH: ${.CURDIR}/Popups
SRCS = main.m SUIAppState.m SUIClockTimer.c SUIMenuGrabState.c SUIAppMenuStore.c \
	SUISessionControl.c SUIScreenshot.c SUIStatusStrip.m SUIPopoverHost.m SUIHudOSD.m \
	SUISoundPopover.m SUIWiFiPopover.m SUIClockPopover.m SUIAppearancePopover.m \
	SUIConfirmPopover.m SystemUIServer.m
CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${.CURDIR} -I${.CURDIR}/Popups -I${.CURDIR}/../SkyLightServer \
	-I${ROOT_SOURCE_DIR}/Kernel/Extensions/IOHIDFamily/hidd \
	-I${ROOT_SOURCE_DIR}/Kernel/Extensions/IOGraphics/IOGraphicsFamily \
	-I${ROOT_SOURCE_DIR}/Frameworks -I${ROOT_SOURCE_DIR}/include \
	-I${ROOT_SOURCE_DIR}/Libraries/zlib \
	-I${SYSROOT_DIR}/usr/include \
	-iframework ${EDEN_SDKROOT}/System/Library/Frameworks \
	-iframework ${SYSROOT_DIR}/System/Library/Frameworks \
	-iframework ${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -L${EDEN_SDKROOT}/usr/lib/system -L${SYSROOT_DIR}/usr/lib \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks
LDADD = -lHarmonyShellUI -lSystem -lobjc -lpthread -lz -framework Foundation -framework CoreFoundation \
	-framework CoreServices -framework IOSurface -framework IOKit -framework SkyLight \
	-framework CoreGraphics -framework CoreText -framework CoreUI \
	-framework SystemConfiguration -framework CoreWLAN -framework CoreAudio

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/System/Library/CoreServices
	mkdir -p ${SYSROOT_DIR}/System/Library/LaunchAgents
	cp -f ${PROG} ${SYSROOT_DIR}/System/Library/CoreServices/SystemUIServer
	cp -f ${.CURDIR}/com.apple.SystemUIServer.plist ${SYSROOT_DIR}/System/Library/LaunchAgents/

.include <bsd.prog.mk>
