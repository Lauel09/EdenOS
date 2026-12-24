MK_WERROR = no
FRAMEWORK = LaunchServices
FMWK_VERSION = A

SRCS = LaunchServices.mm LSAppRecord.mm LSIPC.mm
HEADERS = LaunchServices.h UTCoreTypes.h UTTypes.h
RESOURCES= Info.plist InitDB.sql DBSchema_3_4.sql

_LS_ARCH = ${TARGET_ARCH:U${MACHINE_ARCH}:S/aarch64/arm64/:S/amd64/x86_64/}
CFLAGS += -fobjc-arc -framework Foundation
.if "${_LS_ARCH}" == "x86_64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
LDFLAGS += -lsqlite3 -llaunch

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/
	@if [ -d "${EDEN_SDKROOT}" ]; then \
		sdk_real=$$(cd "${EDEN_SDKROOT}" && pwd -P); \
		_sdk_ok=0; \
		case "${_LS_ARCH}" in \
			arm64) printf '%s\n' "$$sdk_real" | grep -qE 'amd64|x86_64' || _sdk_ok=1 ;; \
			*)     printf '%s\n' "$$sdk_real" | grep -qE 'arm64|aarch64' || _sdk_ok=1 ;; \
		esac; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/"; \
		fi; \
	fi

.include <rvn.framework.mk>

