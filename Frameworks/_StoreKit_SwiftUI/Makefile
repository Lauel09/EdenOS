# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = _StoreKit_SwiftUI
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =
MACOS_VERSION_MIN = 15.0

SRCS = _StoreKit_SwiftUI.m
HEADERS = Headers/_StoreKit_SwiftUI.h
RESOURCES_FILES = Info.plist

_SKS_ARCH = ${TARGET_ARCH:Uarm64}

.if ${_SKS_ARCH} == "x86_64" || ${_SKS_ARCH} == "amd64"
_SKS_SWIFT_TARGET = x86_64-apple-macos15.0
_SKS_SWIFT_EXTRA = -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma
_SKS_CC_EXTRA = -march=penryn -mno-avx -mno-avx2 -mno-fma
.else
_SKS_SWIFT_TARGET = arm64-apple-macos15.0
_SKS_SWIFT_EXTRA =
_SKS_CC_EXTRA =
.endif

_SKS_SWIFT_OBJ = ${.OBJDIR}/_StoreKit_SwiftUI_Swift.o
_SKS_SWIFT_LIBDIR = ${SYSROOT_DIR}/usr/lib/swift

CFLAGS = -I${.CURDIR}/Headers -I${.CURDIR} -I${.CURDIR}/.. \
         -I${.CURDIR}/../Foundation/Headers \
         -I${EDEN_SDKROOT}/usr/include \
         ${_SKS_CC_EXTRA} \
         -Wno-nullability-completeness

LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          ${_SKS_SWIFT_OBJ} \
          ${_SKS_SWIFT_LIBDIR}/libswiftCore.dylib \
          ${_SKS_SWIFT_LIBDIR}/libswiftCoreFoundation.dylib \
          ${_SKS_SWIFT_LIBDIR}/libswiftObjectiveC.dylib \
          ${_SKS_SWIFT_LIBDIR}/libswiftFoundation.dylib \
          ${_SKS_SWIFT_LIBDIR}/libswift_Concurrency.dylib \
          -Wl,-install_name,/System/Library/Frameworks/_StoreKit_SwiftUI.framework/Versions/A/_StoreKit_SwiftUI \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          -framework StoreKit -framework SwiftUI -framework SwiftUICore \
          -framework Foundation -framework CoreFoundation \
          -lobjc -lSystem

${_SKS_SWIFT_OBJ}: ${.CURDIR}/_StoreKit_SwiftUI.swift
	. "${ROOT_SOURCE_DIR}/tools/lib/toolchain-env.sh"; \
	ROOT="${ROOT_SOURCE_DIR}" \
	BUILD_ROOT="${ROOT_BINARY_DIR:U${BUILD_ROOT:U${SYSROOT_DIR:U:H}}}" \
		eden_toolchain_init "${_SKS_ARCH}"; \
	_sdk="$$(eden_find_sdk)"; _swiftc="$$(eden_find_swiftc)"; \
	"$$_swiftc" -O -wmo -parse-as-library -enable-library-evolution \
		-module-name _StoreKit_SwiftUI \
		-target ${_SKS_SWIFT_TARGET} -sdk "$$_sdk" ${_SKS_SWIFT_EXTRA} \
		-c ${.CURDIR}/_StoreKit_SwiftUI.swift -o ${.TARGET}

${FRAMEWORK}: ${_SKS_SWIFT_OBJ}

fmwk-install-hook:
	_sks_bin="${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}"; \
	for _dep in \
		libswiftCore.dylib \
		libswiftCoreFoundation.dylib \
		libswift_Concurrency.dylib \
		libswiftDarwin.dylib \
		libswiftDispatch.dylib \
		libswiftObjectiveC.dylib \
		libswiftFoundation.dylib \
		libswift_StringProcessing.dylib \
		libswift_errno.dylib \
		libswiftos.dylib; do \
		install_name_tool -change "@rpath/$$_dep" "/usr/lib/swift/$$_dep" "$$_sks_bin" 2>/dev/null || true; \
	done; \
	codesign -f -s - "$$_sks_bin" 2>/dev/null || true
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
LDFLAGS+= '-Wl,-U,__swift_FORCE_LOAD_$$_swiftDispatch' \
          '-Wl,-U,__swift_FORCE_LOAD_$$_swiftDarwin' \
          '-Wl,-U,__swift_FORCE_LOAD_$$_swiftIOKit' \
          '-Wl,-U,__swift_FORCE_LOAD_$$_swift_Builtin_float' \
          '-Wl,-U,__swift_FORCE_LOAD_$$_swiftCoreImage' \
          '-Wl,-U,__swift_FORCE_LOAD_$$_swiftMetal' \
          '-Wl,-U,__swift_FORCE_LOAD_$$_swiftOSLog' \
          '-Wl,-U,__swift_FORCE_LOAD_$$_swiftQuartzCore' \
          '-Wl,-U,__swift_FORCE_LOAD_$$_swiftUniformTypeIdentifiers' \
          '-Wl,-U,__swift_FORCE_LOAD_$$_swiftsimd' \
          '-Wl,-U,__swift_FORCE_LOAD_$$_swiftSpatial'
