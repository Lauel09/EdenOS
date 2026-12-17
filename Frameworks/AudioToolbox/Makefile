# SPDX-License-Identifier: MPL-2.0
# AudioToolbox.framework -- Clean-room AudioFile, AudioConverter (LPCM/SRC/ALAC),
# ExtAudioFile, AudioComponent, and AudioUnit (P3-AUDIOTOOLBOX)

FRAMEWORK = AudioToolbox
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = AudioFile.c ALACDecoder.c AudioConverter.c ExtAudioFile.c AudioUnit.c AudioQueue.c
HEADERS = AudioToolbox.h AudioFile.h AudioConverter.h ExtendedAudioFile.h AudioComponent.h AudioUnit.h AudioQueue.h
RESOURCES = Info.plist

CFLAGS += -I${.CURDIR} -I${.CURDIR}/../CoreAudio -std=c11 -Wall -Wextra -Wno-four-char-constants
LDFLAGS += -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework CoreAudio -framework CoreFoundation -lm -lSystem \
	-Wl,-current_version,1000.0 -Wl,-compatibility_version,1.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
