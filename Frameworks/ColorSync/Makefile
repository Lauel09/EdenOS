MK_WERROR = no
FRAMEWORK = ColorSync
FMWK_VERSION = A
SRCS = ColorSync.c ColorSyncProfile.c ColorSyncICC.c ColorSyncTransform.c
HEADERS = ColorSync.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
CFLAGS += -I${ROOT_SOURCE_DIR}/contrib/lcms2/include
# Third-party libraries this framework links must be built first.
.if !exists(${SYSROOT_DIR}/usr/lib/liblcms2.a)
.BEGIN:
	env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    bash ${ROOT_SOURCE_DIR}/contrib/lcms2/build-lcms2.sh --arch ${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/}
.endif

LDFLAGS = ${SYSROOT_DIR}/usr/lib/liblcms2.a -lSystem -framework CoreFoundation -Wl,-compatibility_version,1.0.0 -Wl,-current_version,3813.2.2

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks
	@_sdk_rc=0; \
	sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${TARGET_ARCH:Uarm64}" "ColorSync" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks"; \
		fi;

.include <rvn.framework.mk>
