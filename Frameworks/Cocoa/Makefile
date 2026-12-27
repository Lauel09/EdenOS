MK_WERROR = no
FRAMEWORK = Cocoa
FMWK_VERSION = A
SRCS = Cocoa.m
HEADERS = Cocoa.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} -F${SYSROOT_DIR}/System/Library/Frameworks \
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
	@_sdk_rc=0; \
	case "${EDEN_SDKROOT}" in /Library/Developer/*) echo "note: Cocoa: host SDK; skipping SDK staging" >&2 ;; \
	*) sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${_COCOA_ARCH}" "Cocoa" || _sdk_rc=$$? ;; \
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
