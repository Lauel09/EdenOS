MK_WERROR = no
FRAMEWORK = Cocoa
FMWK_VERSION = A
SRCS = Cocoa.m
HEADERS = Cocoa.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
LDFLAGS = -F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-L${SYSROOT_DIR}/usr/lib \
	-Wl,-reexport_framework,AppKit -Wl,-reexport_framework,CoreData \
	-framework Foundation -lSystem \
	-Wl,-compatibility_version,1.0.0 -Wl,-current_version,24.0.0

_COCOA_ARCH = ${TARGET_ARCH:U${MACHINE_ARCH}:S/aarch64/arm64/:S/amd64/x86_64/}
.if "${_COCOA_ARCH}" != "arm64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks
	@if [ -d "${EDEN_SDKROOT}" ]; then \
		case "${EDEN_SDKROOT}" in /Library/Developer/*) exit 0 ;; esac; \
		sdk_real=$$(cd "${EDEN_SDKROOT}" && pwd -P); \
		_sdk_ok=0; \
		case "${_COCOA_ARCH}" in \
			arm64) printf '%s\n' "$$sdk_real" | grep -qE 'amd64|x86_64' || _sdk_ok=1 ;; \
			*)     printf '%s\n' "$$sdk_real" | grep -qE 'arm64|aarch64' || _sdk_ok=1 ;; \
		esac; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks"; \
		fi; \
	fi

.include <rvn.framework.mk>
