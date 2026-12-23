# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = AppIntents
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = AppIntents.m
HEADERS = Headers/AppIntents.h
RESOURCES_FILES = Info.plist

_AI_ARCH = ${TARGET_ARCH:Uarm64}

.if ${_AI_ARCH} == "x86_64" || ${_AI_ARCH} == "amd64"
_AI_SWIFT_TARGET = x86_64-apple-macos15.0
_AI_SWIFT_EXTRA = -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma
_AI_CC_EXTRA = -march=penryn -mno-avx -mno-avx2 -mno-fma
.else
_AI_SWIFT_TARGET = arm64-apple-macos15.0
_AI_SWIFT_EXTRA =
_AI_CC_EXTRA =
.endif

_AI_SWIFT_OBJ = ${.OBJDIR}/AppIntentsSwift.o
_AI_SHIM_SWIFT = ${.OBJDIR}/AppIntentsFoundationShim.swift
_AI_SHIM_OBJ = ${.OBJDIR}/AppIntentsFoundationShim.o
_AI_SWIFT_LIBDIR = ${SYSROOT_DIR}/usr/lib/swift

CFLAGS = -I${.CURDIR}/Headers -I${.CURDIR} -I${.CURDIR}/.. \
         -I${.CURDIR}/../Foundation/Headers \
         -I${EDEN_SDKROOT}/usr/include \
         ${_AI_CC_EXTRA} \
         -Wno-nullability-completeness

LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          ${_AI_SWIFT_OBJ} \
          ${_AI_SHIM_OBJ} \
          ${_AI_SWIFT_LIBDIR}/libswiftCore.dylib \
          ${_AI_SWIFT_LIBDIR}/libswiftCoreFoundation.dylib \
          ${_AI_SWIFT_LIBDIR}/libswiftObjectiveC.dylib \
          ${_AI_SWIFT_LIBDIR}/libswiftFoundation.dylib \
          ${_AI_SWIFT_LIBDIR}/libswift_Concurrency.dylib \
          -Wl,-install_name,/System/Library/Frameworks/AppIntents.framework/Versions/A/AppIntents \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          '-Wl,-unexported_symbol,_$$s10Foundation*' \
          -framework Foundation -framework CoreFoundation \
          -lobjc -lSystem

${_AI_SWIFT_OBJ}: ${.CURDIR}/AppIntents.swift
	. "${ROOT_SOURCE_DIR}/tools/lib/toolchain-env.sh"; \
	eden_toolchain_init "${_AI_ARCH}" "${ROOT_SOURCE_DIR}" "${ROOT_BINARY_DIR}"; \
	_sdk="$$(eden_find_sdk)"; _swiftc="$$(eden_find_swiftc)"; \
	"$$_swiftc" -O -wmo -parse-as-library -enable-library-evolution \
		-module-name AppIntents \
		-target ${_AI_SWIFT_TARGET} -sdk "$$_sdk" ${_AI_SWIFT_EXTRA} \
		-c ${.CURDIR}/AppIntents.swift -o ${.TARGET}

${_AI_SHIM_OBJ}: ${.CURDIR}/Makefile
	printf '%s\n' \
		'public struct LocalizedStringResource: ExpressibleByStringLiteral, Sendable {' \
		'    public let key: String' \
		'    public init(stringLiteral value: String) { self.key = value }' \
		'}' \
		> ${_AI_SHIM_SWIFT}
	. "${ROOT_SOURCE_DIR}/tools/lib/toolchain-env.sh"; \
	eden_toolchain_init "${_AI_ARCH}" "${ROOT_SOURCE_DIR}" "${ROOT_BINARY_DIR}"; \
	_sdk="$$(eden_find_sdk)"; _swiftc="$$(eden_find_swiftc)"; \
	"$$_swiftc" -O -wmo -parse-as-library -enable-library-evolution \
		-module-name Foundation \
		-target ${_AI_SWIFT_TARGET} -sdk "$$_sdk" ${_AI_SWIFT_EXTRA} \
		-c ${_AI_SHIM_SWIFT} -o ${.TARGET}

${FRAMEWORK}: ${_AI_SWIFT_OBJ} ${_AI_SHIM_OBJ}

fmwk-install-hook:
	_ai_bin="${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}"; \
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
		install_name_tool -change "@rpath/$$_dep" "/usr/lib/swift/$$_dep" "$$_ai_bin" 2>/dev/null || true; \
	done; \
	codesign -f -s - "$$_ai_bin" 2>/dev/null || true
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
          '-Wl,-U,__swift_FORCE_LOAD_$$_swiftsimd'
