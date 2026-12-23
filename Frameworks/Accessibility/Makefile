# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = Accessibility
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = Accessibility.m
HEADERS = Accessibility.h AXCustomContent.h AXSettings.h AXColorUtilities.h
RESOURCES_FILES = Info.plist

_AX_ARCH = ${TARGET_ARCH:Uarm64}

.if ${_AX_ARCH} == "x86_64" || ${_AX_ARCH} == "amd64"
_AX_SWIFT_TARGET = x86_64-apple-macos15.0
_AX_SWIFT_EXTRA = -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma
.else
_AX_SWIFT_TARGET = arm64-apple-macos15.0
_AX_SWIFT_EXTRA =
.endif

_AX_SWIFT_OBJ = ${.OBJDIR}/AccessibilitySwift.o
_AX_SWIFT_LIBDIR = ${SYSROOT_DIR}/usr/lib/swift

# Cold-sysroot bootstrap: link the Swift overlay only once usr/lib/swift is staged.
.if exists(${_AX_SWIFT_LIBDIR}/libswiftCore.dylib) && \
    exists(${_AX_SWIFT_LIBDIR}/libswiftObjectiveC.dylib) && \
    exists(${_AX_SWIFT_LIBDIR}/libswiftFoundation.dylib)
_AX_HAVE_SWIFT = 1
.else
_AX_HAVE_SWIFT = 0
.endif

CFLAGS = -I${.CURDIR} -I${.CURDIR}/.. -I${.CURDIR}/../Foundation/Headers \
         -I${EDEN_SDKROOT}/usr/include \
         -Wno-nullability-completeness

LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          -Wl,-install_name,/System/Library/Frameworks/Accessibility.framework/Versions/A/Accessibility \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0
.if ${_AX_HAVE_SWIFT} == 1
LDFLAGS += ${_AX_SWIFT_OBJ} \
           ${_AX_SWIFT_LIBDIR}/libswiftCore.dylib \
           ${_AX_SWIFT_LIBDIR}/libswiftObjectiveC.dylib \
           ${_AX_SWIFT_LIBDIR}/libswiftFoundation.dylib
.endif
LDFLAGS += -framework Foundation -framework CoreFoundation -framework CoreGraphics \
           -lobjc -lSystem

.if ${_AX_HAVE_SWIFT} == 1
${_AX_SWIFT_OBJ}: ${.CURDIR}/AccessibilitySwift.swift
	. "${ROOT_SOURCE_DIR}/tools/lib/toolchain-env.sh"; \
	eden_toolchain_init "${_AX_ARCH}" "${ROOT_SOURCE_DIR}" "${ROOT_BINARY_DIR}"; \
	_sdk="$$(eden_find_sdk)"; _swiftc="$$(eden_find_swiftc)"; \
	"$$_swiftc" -O -wmo -parse-as-library -enable-library-evolution \
		-module-name Accessibility \
		-target ${_AX_SWIFT_TARGET} -sdk "$$_sdk" ${_AX_SWIFT_EXTRA} \
		-c ${.CURDIR}/AccessibilitySwift.swift -o ${.TARGET}

${FRAMEWORK}: ${_AX_SWIFT_OBJ}
.endif

fmwk-install-hook:
	_ax_bin="${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}"; \
	if [ "${_AX_HAVE_SWIFT}" = "1" ]; then \
		for _dep in \
			libswiftCore.dylib \
			libswift_Concurrency.dylib \
			libswiftDarwin.dylib \
			libswiftDispatch.dylib \
			libswiftObjectiveC.dylib \
			libswiftFoundation.dylib \
			libswift_StringProcessing.dylib \
			libswift_errno.dylib \
			libswiftos.dylib; do \
			install_name_tool -change "@rpath/$$_dep" "/usr/lib/swift/$$_dep" "$$_ax_bin" 2>/dev/null || true; \
		done; \
	fi; \
	codesign -f -s - "$$_ax_bin" 2>/dev/null || true
.for dir in ${SYSROOT_DIR} ${EDEN_SDKROOT}
	mkdir -p ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources
	cp -f ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK} \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/. \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules/. \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules/
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/. \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/
	ln -sfn ${FMWK_VERSION} \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/Current
	ln -sfn Versions/Current/${FRAMEWORK} \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/${FRAMEWORK}
	ln -sfn Versions/Current/Headers \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Headers
	ln -sfn Versions/Current/Modules \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Modules
	ln -sfn Versions/Current/Resources \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Resources
.endfor

.include <rvn.framework.mk>
LDFLAGS := ${LDFLAGS:N--sysroot=*}
