MK_WERROR = no
FRAMEWORK=AudioToolbox
VERSION=A
FMWK_VERSION=A
INSTALL_NAME_DIR=/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SRCS=AudioFile.c AudioFileStream.c AudioConverter.c ExtAudioFile.c AudioUnit.c AudioQueue.c AudioServices.c FFmpegBridge.c ALACBridge.cpp
INCS=AudioToolbox.h AudioQueue.h
HEADERS=AudioToolbox.h AudioQueue.h AudioFile.h AudioConverter.h AudioUnit.h AudioComponent.h ExtendedAudioFile.h ALACDecoder.h FFmpegBridge.h
RESOURCES_FILES=Info.plist

# Dynamically link upstream LGPL-2.1+ FFmpeg (.dylib, zero static libav*.a)
# and permissive BSD DSP/codec libraries (speexdsp, libsamplerate, libopus)
# plus static Apple ALAC (Apache-2.0).
BUILD_ROOT?=    ${.CURDIR}/../../../build
ROOT_SOURCE_DIR?= ${.CURDIR}/../..
_AT_ARCH=       ${TARGET_ARCH:U${MACHINE_ARCH}}
.if ${_AT_ARCH} == "amd64" || ${_AT_ARCH} == "x86_64"
_AT_DIR_ARCH=   amd64
.else
_AT_DIR_ARCH=   arm64
.endif
SYSROOT_DIR?=   ${BUILD_ROOT}/sysroot-${_AT_DIR_ARCH}
MEDIA_PREFIX?=  ${BUILD_ROOT}/third_party/math-media-${_AT_DIR_ARCH}
# build-math-media-upstream.sh stages libalac.a with the other media libraries
ALAC_PREFIX?=   ${MEDIA_PREFIX}
ALAC_LIBDIR?=   ${ALAC_PREFIX}/lib
ALAC_INCDIR?=   ${.CURDIR}/../../contrib/alac/codec

# Third-party libraries this framework (and downstream AVFoundation -lswscale)
# links must be built and staged into SYSROOT_DIR first.
.if !exists(${MEDIA_PREFIX}/lib/libavformat.dylib) || !exists(${SYSROOT_DIR}/usr/lib/libavformat.61.dylib) || !exists(${SYSROOT_DIR}/usr/lib/libswscale.8.dylib)
.BEGIN:
	env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    $$(env | grep '^EDEN_PREBUILT_' || true) bash ${ROOT_SOURCE_DIR}/tools/build-math-media-upstream.sh --arch ${_AT_DIR_ARCH}
.endif

CFLAGS+= -I${.CURDIR} -I${ALAC_INCDIR} -I${MEDIA_PREFIX}/include -I${SYSROOT_DIR}/usr/include \
         -I${.CURDIR}/../CoreAudio -I${.CURDIR}/../CoreFoundation \
         -F${SYSROOT_DIR}/System/Library/Frameworks \
         -fvisibility=hidden -std=c11 -Wno-four-char-constants

LDFLAGS+= -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${.OBJDIR}/../CoreAudio -F${.OBJDIR}/../CoreFoundation \
          -L${SYSROOT_DIR}/usr/lib -L${MEDIA_PREFIX}/lib -L${ALAC_LIBDIR} \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          -framework CoreAudio -framework CoreFoundation \
          -lavformat -lavcodec -lswresample -lavutil \
          -lspeexdsp -lsamplerate -lopus -lalac -lc++ -lm -lpthread

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources
	cp -f ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK} \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/. \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules/. \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules/
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/. \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/
	ln -sfn ${FMWK_VERSION} \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/Current
	ln -sfn Versions/Current/${FRAMEWORK} \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/${FRAMEWORK}
	ln -sfn Versions/Current/Headers \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Headers
	ln -sfn Versions/Current/Modules \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Modules
	ln -sfn Versions/Current/Resources \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Resources

.include <rvn.framework.mk>
