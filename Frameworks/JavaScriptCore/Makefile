# SPDX-License-Identifier: MPL-2.0
# JavaScriptCore.framework -- MPL-2.0 Apple Objective-C & CFString ABI layer
# re-exporting upstream WebKit JavaScriptCore (JSCOnly 4-tier JIT + Wasm,
# BSD-2-Clause + LGPL-2.1 dynamic .dylib built out-of-tree by tools/build-jsc-upstream.sh).

FRAMEWORK = JavaScriptCore
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = JSCoreObjC.m JSStringRefCF.c
HEADERS = \
	JavaScriptCore.h \
	JavaScript.h \
	JSBase.h \
	JSContextRef.h \
	JSStringRef.h \
	JSStringRefCF.h \
	JSValueRef.h \
	JSObjectRef.h \
	JSTypedArray.h \
	JSVirtualMachine.h \
	JSContext.h \
	JSValue.h \
	JSManagedValue.h \
	JSExport.h \
	WebKitAvailability.h
RESOURCES = Info.plist

_JSC_ARCH = ${TARGET_ARCH:U${MACHINE_ARCH}:S/aarch64/arm64/:S/amd64/x86_64/}

.if "${_JSC_ARCH}" == "arm64"
JSC_UPSTREAM_DIR ?= ${ROOT_SOURCE_DIR}/../build/jsc-arm64
.else
JSC_UPSTREAM_DIR ?= ${ROOT_SOURCE_DIR}/../build/jsc-amd64
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

JSC_UPSTREAM_DYLIB = ${JSC_UPSTREAM_DIR}/lib/libJavaScriptCore.dylib

# Fetch and build WebKit's JavaScriptCore the first time.
.BEGIN:
	[ -f ${JSC_UPSTREAM_DYLIB} ] || env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    $$(env | grep '^EDEN_PREBUILT_') bash ${ROOT_SOURCE_DIR}/tools/build-jsc-upstream.sh --arch ${_JSC_ARCH:S/x86_64/amd64/}

CFLAGS += --sysroot=${EDEN_SDKROOT} -fblocks \
	-I${.CURDIR} -I${.CURDIR}/.. \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wall -Wextra -Wno-unused-parameter -Wno-nullability-completeness
OBJCFLAGS += -fobjc-arc
LDFLAGS += --sysroot=${EDEN_SDKROOT} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-Wl,-reexport_library,${JSC_UPSTREAM_DYLIB} \
	-framework Foundation -framework CoreFoundation \
	-lobjc -lm -lSystem \
	-Wl,-current_version,622.1.22 -Wl,-compatibility_version,1.0.0

fmwk-install-hook:
	mkdir -p ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Libraries
	cp -f ${JSC_UPSTREAM_DYLIB} ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Libraries/libJavaScriptCore.dylib
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@_sdk_rc=0; \
	case "${EDEN_SDKROOT}" in /Library/Developer/*) echo "note: JavaScriptCore: host SDK; skipping SDK staging" >&2 ;; \
	*) sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${_JSC_ARCH}" "JavaScriptCore" || _sdk_rc=$$? ;; \
	esac; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi;

.include <rvn.framework.mk>
