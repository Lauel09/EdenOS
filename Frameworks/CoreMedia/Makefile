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
.if "${TARGET_ARCH:Ux86_64}" == "x86_64" || "${TARGET_ARCH:Ux86_64}" == "amd64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
LDFLAGS += -Wl,-syslibroot,${SYSROOT_DIR} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-framework CoreFoundation -framework CoreAudio -framework CoreVideo -lm -lSystem \
	-Wl,-current_version,3255.79.5 -Wl,-compatibility_version,1.0

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks/
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
.if defined(EDEN_SDKROOT) && !empty(EDEN_SDKROOT)
	@if [ ! -e "${EDEN_SDKROOT}/usr/lib/libSystem.dylib" ] || \
	    lipo -archs "${EDEN_SDKROOT}/usr/lib/libSystem.dylib" 2>/dev/null | grep -qw "${CpuArch:S/aarch64/arm64/}"; then \
	    mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
	    rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
	    cp -Rf "${.OBJDIR}/${FRAMEWORK}.framework" "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
	fi
.endif

.include <rvn.framework.mk>
