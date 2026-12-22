# SPDX-License-Identifier: MPL-2.0
# VideoToolbox.framework -- Hardware/software video decode & encode backed by
# dynamically linked LGPL FFmpeg (libavcodec/libavutil/libswscale), BSD dav1d,
# BSD OpenH264, and runtime-probed Vulkan Video (VK_KHR_video_decode_queue).

FRAMEWORK = VideoToolbox
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = VideoToolbox.c
HEADERS = VideoToolbox.h VTBase.h VTErrors.h VTSession.h \
	VTDecompressionProperties.h VTCompressionProperties.h \
	VTDecompressionSession.h VTCompressionSession.h \
	VTPixelTransferSession.h
RESOURCES = Info.plist

CFLAGS += --sysroot=${EDEN_SDKROOT} -std=c11 -fblocks \
	-I${.CURDIR} -I${.CURDIR}/.. \
	-I${SYSROOT_DIR}/usr/include \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wall -Wextra -Wno-four-char-constants
LDFLAGS += --sysroot=${EDEN_SDKROOT} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-L${SYSROOT_DIR}/usr/lib \
	-framework CoreFoundation -framework CoreMedia -framework CoreVideo -framework IOSurface \
	-lavcodec -lavutil -lswscale -ldav1d -lopenh264 \
	-lm -lpthread -lSystem \
	-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
