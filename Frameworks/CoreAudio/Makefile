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

_CA_ARCH = ${TARGET_ARCH:U${MACHINE_ARCH}:S/aarch64/arm64/:S/amd64/x86_64/}

CFLAGS += -I${.CURDIR} -I${.CURDIR}/../../Services/coreaudiod -std=c11 -fblocks -Wall -Wextra -Wno-four-char-constants
.if "${TARGET_ARCH:U${MACHINE_ARCH}}" == "x86_64" || "${TARGET_ARCH:U${MACHINE_ARCH}}" == "amd64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
LDFLAGS += -Wl,-syslibroot,${SYSROOT_DIR} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-framework Foundation -framework CoreFoundation -lobjc -lSystem \
	-Wl,-current_version,5.0 -Wl,-compatibility_version,1.0

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@if [ -d "${EDEN_SDKROOT}" ]; then \
		sdk_real=$$(cd "${EDEN_SDKROOT}" && pwd -P); \
		_sdk_ok=0; \
		case "${_CA_ARCH}" in \
			arm64) printf '%s\n' "$$sdk_real" | grep -qE 'amd64|x86_64' || _sdk_ok=1 ;; \
			*)     printf '%s\n' "$$sdk_real" | grep -qE 'arm64|aarch64' || _sdk_ok=1 ;; \
		esac; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi; \
	fi

.include <rvn.framework.mk>
