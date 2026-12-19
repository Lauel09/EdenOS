# SPDX-License-Identifier: MPL-2.0
# JavaScriptCore.framework -- MPL-2.0 Apple C & Objective-C ABI bridge
# backed by MIT-licensed quickjs-ng static library (built out-of-tree).

FRAMEWORK = JavaScriptCore
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = JSCoreCBridge.c JSCoreObjC.m
HEADERS = \
	JavaScriptCore.h \
	JavaScript.h \
	JSBase.h \
	JSContextRef.h \
	JSStringRef.h \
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

QJS_SRC ?= /Users/ariya/eden-os/build/third_party/quickjs-ng
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
QJS_LIB_DIR ?= /Users/ariya/eden-os/build/quickjs-arm64
.else
QJS_LIB_DIR ?= /Users/ariya/eden-os/build/quickjs-amd64
.endif

CFLAGS += --sysroot=${EDEN_SDKROOT} -fblocks \
	-I${.CURDIR} -I${.CURDIR}/.. -I${QJS_SRC} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wall -Wextra -Wno-unused-parameter -Wno-nullability-completeness
OBJCFLAGS += -fobjc-arc
LDFLAGS += --sysroot=${EDEN_SDKROOT} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	${QJS_LIB_DIR}/libqjs.a \
	-framework Foundation -framework CoreFoundation \
	-lobjc -lm -lSystem \
	-Wl,-current_version,622.1.22 -Wl,-compatibility_version,1.0.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
