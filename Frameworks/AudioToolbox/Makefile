MK_WERROR = no
FRAMEWORK=AudioToolbox
VERSION=A
SRCS=AudioFile.c AudioFileStream.c AudioConverter.c ExtAudioFile.c AudioUnit.c AudioQueue.c AudioServices.c FFmpegBridge.c ALACBridge.cpp
INCS=AudioToolbox.h AudioQueue.h

# Dynamically link upstream LGPL-2.1+ FFmpeg (.dylib, zero static libav*.a)
# and permissive BSD DSP/codec libraries (speexdsp, libsamplerate, libopus)
# plus static Apple ALAC (Apache-2.0).
BUILD_ROOT?=    ${.CURDIR}/../../../build
_AT_ARCH=       ${TARGET_ARCH:U${MACHINE_ARCH}}
.if ${_AT_ARCH} == "amd64" || ${_AT_ARCH} == "x86_64"
SYSROOT_DIR?=   ${BUILD_ROOT}/sysroot-amd64
MEDIA_PREFIX?=  ${BUILD_ROOT}/third_party/math-media-amd64
.else
SYSROOT_DIR?=   ${BUILD_ROOT}/sysroot-arm64
MEDIA_PREFIX?=  ${BUILD_ROOT}/third_party/math-media-arm64
.endif
# build-math-media-upstream.sh stages libalac.a with the other media libraries
ALAC_PREFIX?=   ${MEDIA_PREFIX}
ALAC_LIBDIR?=   ${ALAC_PREFIX}/lib
ALAC_INCDIR?=   ${.CURDIR}/../../contrib/alac/codec

# Third-party libraries this framework links must be built first.
.if !exists(${MEDIA_PREFIX}/lib/libavformat.dylib)
.BEGIN:
	env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    $$(env | grep '^EDEN_PREBUILT_') bash ${ROOT_SOURCE_DIR}/tools/build-math-media-upstream.sh --arch ${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/}
.endif

CFLAGS+= -I${.CURDIR} -I${ALAC_INCDIR} -I${MEDIA_PREFIX}/include -I${SYSROOT_DIR}/usr/include \
         -I${.CURDIR}/../CoreAudio -I${.CURDIR}/../CoreFoundation \
         -F${SYSROOT_DIR}/System/Library/Frameworks \
         -fvisibility=hidden -std=c11 -Wno-four-char-constants

LDFLAGS+= -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${.OBJDIR}/../CoreAudio -F${.OBJDIR}/../CoreFoundation \
          -L${SYSROOT_DIR}/usr/lib -L${MEDIA_PREFIX}/lib -L${ALAC_LIBDIR} \
          -framework CoreAudio -framework CoreFoundation \
          -lavformat -lavcodec -lswresample -lavutil \
          -lspeexdsp -lsamplerate -lopus -lalac -lc++ -lm -lpthread

.include <rvn.framework.mk>
