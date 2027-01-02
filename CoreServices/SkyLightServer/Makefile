PROG = SkyLightServer
MAN =
MK_WERROR = no
MK_PIE = no
SRCS = SkyLightServer.c CARenderServerCore.c SLBackdropBlur.c SLChromeRender.c SLDisplayBackend.c SLFluidTouch.c SLMenuBar.c SLVulkanCompositor.c ../cfprefsd/bplist.c
CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-DSL_USE_COREUI_THEME=1 \
	-I${.OBJDIR} -I${.CURDIR} -I${ROOT_SOURCE_DIR}/include -I${ROOT_SOURCE_DIR}/Frameworks \
	-I${ROOT_SOURCE_DIR}/PrivateFrameworks \
	-I${ROOT_SOURCE_DIR}/Libraries -I${SYSROOT_DIR}/usr/include \
	-Wno-nullability-completeness

HarmonyThemeFallback.h: ${ROOT_SOURCE_DIR}/Resources/HarmonyTheme/modern.json ${ROOT_SOURCE_DIR}/Resources/HarmonyTheme/accents.json ${ROOT_SOURCE_DIR}/tools/build-harmony-theme.py
	python3 ${ROOT_SOURCE_DIR}/tools/build-harmony-theme.py --emit-fallback-header ${.TARGET} --fallback-only

SLBackdropBlur.o: HarmonyThemeFallback.h

# The directory Makefile overrides the sys.mk default -O2; keep the shadow and
# backdrop renderer optimized so software compositing meets the frame-time
# budgets (#149).
CFLAGS.SLBackdropBlur.c += -O2
CFLAGS.SLFluidTouch.c += -O2
CFLAGS.CARenderServerCore.c += -O2
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -L${EDEN_SDKROOT}/usr/lib/system -L${SYSROOT_DIR}/usr/lib \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks
LDADD = -lSystem -lpthread -lvulkan.1 -framework IOKit -framework CoreFoundation \
	-framework IOSurface -framework CoreGraphics -framework CoreText -framework CoreUI

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin ${SYSROOT_DIR}/System/Library/CoreServices ${SYSROOT_DIR}/System/Library/LaunchDaemons
	cp -f ${PROG} ${SYSROOT_DIR}/usr/local/bin/
	cp -f ${PROG} ${SYSROOT_DIR}/System/Library/CoreServices/

.include <bsd.prog.mk>
