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
	@_sdk_rc=0; \
	sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${_LS_ARCH}" "LaunchServices" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/"; \
		fi;

.include <rvn.framework.mk>

