MK_WERROR = no
FRAMEWORK = UniformTypeIdentifiers
FMWK_VERSION = A
SRCS = UTType.m UTTypeTable.m
HEADERS = \
	UniformTypeIdentifiers.h \
	UTDefines.h \
	UTTagClass.h \
	UTType.h \
	UTCoreTypes.h \
	UTAdditions.h

RESOURCES = Info.plist

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

CFLAGS += -I${.CURDIR:H} -I${.CURDIR} -fobjc-arc -fblocks -Wno-nullability-completeness
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
TARGET_TRIPLE = aarch64-apple-darwin
ARCH_EXTRA_FLAGS =
.else
TARGET_TRIPLE = x86_64-apple-darwin
ARCH_EXTRA_FLAGS = -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
CFLAGS += --target=${TARGET_TRIPLE} ${ARCH_EXTRA_FLAGS}
LDFLAGS += --target=${TARGET_TRIPLE} ${ARCH_EXTRA_FLAGS} \
	-Wl,-syslibroot,${SYSROOT_DIR} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-framework Foundation -framework CoreFoundation -lobjc -lSystem \
	-Wl,-compatibility_version,1.0.0 -Wl,-current_version,709

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@_sdk_rc=0; \
	sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${TARGET_ARCH:Uarm64}" "UniformTypeIdentifiers" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi;

.include <rvn.framework.mk>
