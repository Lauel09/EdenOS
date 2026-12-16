# SkyLight.framework -- the CGS/SLS boundary (roadmap G1, W4)
FRAMEWORK = SkyLight
SLF = /System/Library/PrivateFrameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = SkyLight.c
HEADERS = SkyLight.h
RESOURCES = Info.plist

CFLAGS = -I${.CURDIR} -I${ROOT_SOURCE_DIR}/Frameworks \
	-I${ROOT_SOURCE_DIR}/CoreServices
LDFLAGS = -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework CoreFoundation -framework IOSurface -lSystem

# Apple installs SkyLight as a PrivateFramework; expose it to the build SDK
# the same way so clients can link against CoreGraphics' re-export.
fmwk-install-hook:
.for dir in ${RAVYN_SDKROOT}/System/Library/PrivateFrameworks/ ${SYSROOT_DIR}/System/Library/PrivateFrameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
