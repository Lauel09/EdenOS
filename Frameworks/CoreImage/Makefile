# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = CoreImage
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = CoreImage.m
HEADERS = CoreImage.h CIDetector.h
RESOURCES_FILES = Info.plist

CFLAGS += -I${.CURDIR} -I${.CURDIR}/.. -I${.CURDIR}/../Foundation/Headers \
         -I${EDEN_SDKROOT}/usr/include \
         -Wno-nullability-completeness
.if "${TARGET_ARCH:Uarm64}" == "x86_64" || "${TARGET_ARCH:Uarm64}" == "amd64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

LDFLAGS += -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          -Wl,-install_name,/System/Library/Frameworks/CoreImage.framework/Versions/A/CoreImage \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          -Wl,-reexport_framework,QuartzCore \
          -framework Foundation -framework CoreFoundation -framework CoreGraphics \
          -lobjc -lSystem

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@_sdk_rc=0; \
	sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${TARGET_ARCH:Uarm64}" "CoreImage" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi;

.include <rvn.framework.mk>
