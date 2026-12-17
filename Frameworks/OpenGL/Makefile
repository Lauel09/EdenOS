FRAMEWORK = OpenGL
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_INSTALLLIB = no
MK_WERROR = no
SRCS =	OpenGL.c glstubs.c
HEADERS = \
	include/CGLCurrent.h \
	include/CGLTypes.h \
	include/gl.h \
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

glstubs.o: ${FRAMEWORK_DIR} _copy_headers

fmwk-install-hook:
	cp -f ${.CURDIR}/Info.plist ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/Info.plist
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
