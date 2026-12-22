# SPDX-License-Identifier: MPL-2.0
# CoreAudio.framework -- Multi-client Mach IPC CoreAudio HAL & lock-free RT IOProc engine (P8-MEDIA-2)

FRAMEWORK = CoreAudio
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = AudioHardware.c HALEngine.c CATapDescription.m
HEADERS = CoreAudio.h AudioHardware.h CATapDescription.h
RESOURCES = Info.plist

CFLAGS += -I${.CURDIR} -I${.CURDIR}/../../Services/coreaudiod -std=c11 -fblocks -Wall -Wextra -Wno-four-char-constants
LDFLAGS += -Wl,-syslibroot,${SYSROOT_DIR} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-framework Foundation -framework CoreFoundation -lobjc -lSystem \
	-Wl,-current_version,5.0 -Wl,-compatibility_version,1.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
