FRAMEWORK = OpenGL
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_INSTALLLIB = no
MK_WERROR = no
SRCS =	OpenGL.c gl_dispatch.c
HEADERS = \
	include/CGLCurrent.h \
	include/CGLTypes.h \
	include/gl.h \
	include/gl3.h \
	include/glext.h \
	include/glplatform.h \
	include/OpenGL.h \
        include/egl.h \
        include/eglext.h \
        include/eglextchromium.h \
        include/eglexternalplatform.h \
        include/eglexternalplatformversion.h \
        include/eglmesaext.h \
        include/eglplatform.h \
        include/khrplatform.h
RESOURCES = Info.plist

CFLAGS = -I${ROOT_SOURCE_DIR}/Frameworks -I${.CURDIR}/include \
	-I${ROOT_SOURCE_DIR}/Frameworks/Foundation/Headers -F${.OBJDIR}

LDFLAGS += -L${SYSROOT_DIR}/System/Library/Frameworks/OpenGL.framework/Versions/A/Libraries -lEGL.1

gl_dispatch.o: ${FRAMEWORK_DIR} _copy_headers

fmwk-install-hook:
	cp -f ${.CURDIR}/Info.plist ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/Info.plist
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/OpenGL ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/OpenGL
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/
.endfor

.include <rvn.framework.mk>
