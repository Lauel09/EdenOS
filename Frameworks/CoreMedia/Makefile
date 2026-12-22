# SPDX-License-Identifier: MPL-2.0
# CoreMedia.framework -- Clean-room CMTime, CMTimeRange, CMBlockBuffer,
# CMFormatDescription, CMSampleBuffer, and CMClock.

FRAMEWORK = CoreMedia
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = CMTime.c CMBlockBuffer.c CMFormatDescription.c CMSampleBuffer.c CMSync.c
HEADERS = CoreMedia.h CMBase.h CMAttachment.h CMTime.h CMTimeRange.h CMBlockBuffer.h CMFormatDescription.h CMSampleBuffer.h CMSync.h
RESOURCES = Info.plist

CFLAGS += -I${.CURDIR} -I${.CURDIR}/.. -I${.CURDIR}/../../Services/coreaudiod -std=c11 -Wall -Wextra -Wno-four-char-constants
LDFLAGS += -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework CoreFoundation -framework CoreAudio -framework CoreVideo -lm -lSystem \
	-Wl,-current_version,3255.79.5 -Wl,-compatibility_version,1.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
