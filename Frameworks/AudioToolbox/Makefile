# SPDX-License-Identifier: MPL-2.0
# AudioToolbox.framework -- AudioFile, AudioConverter, ExtAudioFile,
# AudioComponent, AudioUnit, and AudioQueue backed by upstream
# Apple macosforge/alac (Apache-2.0) and FFmpeg (LGPL-2.1+, --disable-gpl).

FRAMEWORK = AudioToolbox
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = AudioFile.c ALACBridge.cpp FFmpegBridge.c AudioConverter.c ExtAudioFile.c AudioUnit.c AudioQueue.c
HEADERS = AudioToolbox.h AudioFile.h AudioConverter.h ExtendedAudioFile.h AudioComponent.h AudioUnit.h AudioQueue.h
RESOURCES = Info.plist

# Upstream out-of-tree math/media third-party prefix (arm64 vs amd64)
.if ${MACHINE_ARCH} == "x86_64" || ${MACHINE_ARCH} == "amd64"
MATH_MEDIA_ARCH = amd64
.else
MATH_MEDIA_ARCH = arm64
.endif
MATH_MEDIA_PREFIX ?= /Users/ariya/eden-os/build/third_party/math-media-${MATH_MEDIA_ARCH}

CFLAGS += -I${.CURDIR} -I${.CURDIR}/../CoreAudio -I${MATH_MEDIA_PREFIX}/include \
	-std=c11 -Wall -Wextra -Wno-four-char-constants
CXXFLAGS += -I${.CURDIR} -I${.CURDIR}/../CoreAudio -I${MATH_MEDIA_PREFIX}/include \
	-std=c++17 -Wall -Wextra -Wno-four-char-constants

LDFLAGS += -F${SYSROOT_DIR}/System/Library/Frameworks \
	${MATH_MEDIA_PREFIX}/lib/libalac.a \
	${MATH_MEDIA_PREFIX}/lib/libavformat.a \
	${MATH_MEDIA_PREFIX}/lib/libavcodec.a \
	${MATH_MEDIA_PREFIX}/lib/libswresample.a \
	${MATH_MEDIA_PREFIX}/lib/libavutil.a \
	-framework CoreAudio -framework CoreFoundation -lc++ -lm -lSystem \
	-Wl,-current_version,1000.0 -Wl,-compatibility_version,1.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
