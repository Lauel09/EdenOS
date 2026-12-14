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
LDFLAGS+= -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework Foundation -framework CoreFoundation -framework IOKit -framework System -lobjc -lSystem

fmwk-install-hook:
.for dir in ${RAVYN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
