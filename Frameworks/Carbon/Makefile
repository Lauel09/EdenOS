# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = Carbon
FMWK_VERSION = A
SRCS = Carbon.c
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
MK_WERROR = no
CFLAGS += -I${EDEN_SDKROOT}/System/Library/Frameworks/CoreFoundation.framework/Headers
LDFLAGS = -F${EDEN_SDKROOT}/System/Library/Frameworks -framework CoreFoundation -framework CoreServices \
	-Wl,-compatibility_version,2.0.0 -Wl,-current_version,170.0.0

_CARBON_ARCH = ${TARGET_ARCH:U${MACHINE_ARCH}:S/aarch64/arm64/:S/amd64/x86_64/}
.if "${_CARBON_ARCH}" != "arm64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks
	@_sdk_rc=0; \
	case "${EDEN_SDKROOT}" in /Library/Developer/*) echo "note: Carbon: host SDK; skipping SDK staging" >&2 ;; \
	*) sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${_CARBON_ARCH}" "Carbon" || _sdk_rc=$$? ;; \
	esac; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks"; \
		fi;

.include <rvn.framework.mk>
