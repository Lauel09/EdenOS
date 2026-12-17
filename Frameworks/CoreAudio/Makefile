# SPDX-License-Identifier: MPL-2.0
# CoreAudio.framework -- Clean-room CoreAudio HAL & real-time IOProc engine (P3-COREAUDIO-HAL)

FRAMEWORK = CoreAudio
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = AudioHardware.c HALEngine.c
HEADERS = CoreAudio.h AudioHardware.h
RESOURCES = Info.plist

CFLAGS += -I${.CURDIR} -I${.CURDIR}/../../Kernel/Extensions/IOAudioFamily -std=c11 -fblocks -Wall -Wextra -Wno-four-char-constants
LDFLAGS += -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework CoreFoundation -lSystem \
	-Wl,-current_version,5.0 -Wl,-compatibility_version,1.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
