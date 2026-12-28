# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no

FRAMEWORK = OpenDirectory
FMWK_VERSION = A
VERSION = 230.0.0
INFO_PLIST = Framework/Info.plist

HEADERS = Framework/OpenDirectory.h Framework/NSOpenDirectory.h \
	Framework/ODSession.h Framework/ODNode.h \
	Framework/ODQuery.h Framework/ODRecord.h
SRCS = EdenOpenDirectory.m Core/constants.c

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

CFLAGS += --sysroot=${EDEN_SDKROOT} -fobjc-arc -fblocks \
	-I${.CURDIR} \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wno-nullability-completeness
LDFLAGS += -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-Wl,-current_version,230.0.0 -Wl,-compatibility_version,1.0.0 \
	-framework CoreFoundation -framework Foundation -lobjc -lSystem

_copy_cfod_headers: ${HEADER_DIR}
	mkdir -p ${HEADER_DIR}/CFOpenDirectory
	cp -f ${.CURDIR}/Framework/CFOpenDirectory/*.h ${HEADER_DIR}/CFOpenDirectory/

${FRAMEWORK}: _copy_cfod_headers

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks/
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@_sdk_rc=0; \
	sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${TARGET_ARCH:Uarm64}" "OpenDirectory" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
	if [ "$$_sdk_ok" = "1" ]; then \
		mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
		cp -Rf "${.OBJDIR}/${FRAMEWORK}.framework" "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
	fi

.include <rvn.framework.mk>

LDFLAGS += --sysroot=${SYSROOT_DIR}
