FRAMEWORK=AudioToolbox
VERSION=A
SRCS=AudioFile.c AudioConverter.c ExtAudioFile.c AudioUnit.c AudioQueue.c FFmpegBridge.c
INCS=AudioToolbox.h AudioQueue.h

# Dynamically link upstream LGPL-2.1+ FFmpeg (.dylib, zero static libav*.a)
# and permissive BSD DSP/codec libraries (speexdsp, libsamplerate, libopus)
# plus static Apple ALAC (Apache-2.0).
BUILD_ROOT?=    ${.CURDIR}/../../../build
.if ${MACHINE_ARCH} == "amd64" || ${MACHINE_ARCH} == "x86_64"
SYSROOT_DIR?=   ${BUILD_ROOT}/sysroot-amd64
MEDIA_PREFIX?=  ${BUILD_ROOT}/third_party/math-media-amd64
.else
SYSROOT_DIR?=   ${BUILD_ROOT}/sysroot-arm64
MEDIA_PREFIX?=  ${BUILD_ROOT}/third_party/math-media-arm64
.endif
ALAC_PREFIX?=   ${BUILD_ROOT}/third_party/alac-${MACHINE_ARCH}
ALAC_LIBDIR?=   ${ALAC_PREFIX}/lib
ALAC_INCDIR?=   ${.CURDIR}/../../contrib/alac/codec

CFLAGS+= -I${.CURDIR} -I${ALAC_INCDIR} -I${MEDIA_PREFIX}/include -I${SYSROOT_DIR}/usr/include \
         -I${.CURDIR}/../CoreAudio -I${.CURDIR}/../CoreFoundation \
         -fvisibility=hidden -std=c11 -Wno-four-char-constants

LDFLAGS+= -F${.OBJDIR}/../CoreAudio -F${.OBJDIR}/../CoreFoundation \
          -L${SYSROOT_DIR}/usr/lib -L${MEDIA_PREFIX}/lib -L${ALAC_LIBDIR} \
          -framework CoreAudio -framework CoreFoundation \
          -lavformat -lavcodec -lswresample -lavutil \
          -lspeexdsp -lsamplerate -lopus -lalac -lc++ -lm -lpthread

.include <ravyn.framework.mk>
