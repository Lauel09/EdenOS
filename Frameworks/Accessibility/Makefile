# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = Accessibility
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = Accessibility.m
HEADERS = Accessibility.h AXCustomContent.h AXSettings.h AXColorUtilities.h
RESOURCES_FILES = Info.plist

.if defined(TARGET_ARCH) && (${TARGET_ARCH} == "x86_64" || ${TARGET_ARCH} == "amd64")
_AX_SWIFT_TARGET = x86_64-apple-macos15.0
_AX_SWIFT_EXTRA = -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma
.else
_AX_SWIFT_TARGET = arm64-apple-macos15.0
_AX_SWIFT_EXTRA =
.endif

_AX_SWIFT_OBJ = ${.OBJDIR}/AccessibilitySwift.o
_AX_SWIFT_LIBDIR = ${SYSROOT_DIR}/usr/lib/swift

CFLAGS = -I${.CURDIR} -I${.CURDIR}/.. -I${.CURDIR}/../Foundation/Headers \
         -I${EDEN_SDKROOT}/usr/include \
         -Wno-nullability-completeness

LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          -Wl,-install_name,/System/Library/Frameworks/Accessibility.framework/Versions/A/Accessibility \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          ${_AX_SWIFT_OBJ} \
          ${_AX_SWIFT_LIBDIR}/libswiftCore.dylib \
          ${_AX_SWIFT_LIBDIR}/libswiftObjectiveC.dylib \
          ${_AX_SWIFT_LIBDIR}/libswiftFoundation.dylib \
          -framework Foundation -framework CoreFoundation -framework CoreGraphics \
          -lobjc -lSystem

${_AX_SWIFT_OBJ}: ${.CURDIR}/AccessibilitySwift.swift
	_sdk=$$(xcrun --show-sdk-path); \
	xcrun swiftc -O -wmo -parse-as-library -enable-library-evolution \
		-module-name Accessibility \
		-target ${_AX_SWIFT_TARGET} -sdk "$$_sdk" ${_AX_SWIFT_EXTRA} \
		-c ${.CURDIR}/AccessibilitySwift.swift -o ${.TARGET}

${FRAMEWORK}: ${_AX_SWIFT_OBJ}

fmwk-install-hook:
	_ax_bin="${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}"; \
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
