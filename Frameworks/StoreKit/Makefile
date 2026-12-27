# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = StoreKit
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =
MACOS_VERSION_MIN = 15.0

SRCS = StoreKit.m
HEADERS = Headers/StoreKit.h
RESOURCES_FILES = Info.plist

_SK_ARCH = ${TARGET_ARCH:Uarm64}

.if ${_SK_ARCH} == "x86_64" || ${_SK_ARCH} == "amd64"
_SK_SWIFT_TARGET = x86_64-apple-macos15.0
_SK_SWIFT_EXTRA = -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma
_SK_CC_EXTRA = -march=penryn -mno-avx -mno-avx2 -mno-fma
.else
_SK_SWIFT_TARGET = arm64-apple-macos15.0
_SK_SWIFT_EXTRA =
_SK_CC_EXTRA =
.endif

_SK_SWIFT_OBJ = ${.OBJDIR}/StoreKitSwift.o
_SK_SHIM_C = ${.OBJDIR}/StoreKitFoundationShim.c
_SK_SHIM_OBJ = ${.OBJDIR}/StoreKitFoundationShim.o
_SK_SWIFT_LIBDIR = ${SYSROOT_DIR}/usr/lib/swift

CFLAGS = -I${.CURDIR}/Headers -I${.CURDIR} -I${.CURDIR}/.. \
         -I${.CURDIR}/../Foundation/Headers \
         -I${EDEN_SDKROOT}/usr/include \
         ${_SK_CC_EXTRA} \
         -Wno-nullability-completeness

LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          ${_SK_SWIFT_OBJ} \
          ${_SK_SHIM_OBJ} \
          ${_SK_SWIFT_LIBDIR}/libswiftCore.dylib \
          ${_SK_SWIFT_LIBDIR}/libswiftCoreFoundation.dylib \
          ${_SK_SWIFT_LIBDIR}/libswiftObjectiveC.dylib \
          ${_SK_SWIFT_LIBDIR}/libswiftFoundation.dylib \
          ${_SK_SWIFT_LIBDIR}/libswift_Concurrency.dylib \
          -Wl,-install_name,/System/Library/Frameworks/StoreKit.framework/Versions/A/StoreKit \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          -framework Foundation -framework CoreFoundation \
          -lobjc -lSystem

${_SK_SWIFT_OBJ}: ${.CURDIR}/StoreKitSwift.swift
	. "${ROOT_SOURCE_DIR}/tools/lib/toolchain-env.sh"; \
	ROOT="${ROOT_SOURCE_DIR}" \
	BUILD_ROOT="${ROOT_BINARY_DIR:U${BUILD_ROOT:U${SYSROOT_DIR:U:H}}}" \
		eden_toolchain_init "${_SK_ARCH}"; \
	_sdk="$$(eden_find_sdk)"; _swiftc="$$(eden_find_swiftc)"; \
	"$$_swiftc" -O -wmo -parse-as-library -enable-library-evolution \
		-module-name StoreKit -import-underlying-module \
		-target ${_SK_SWIFT_TARGET} -sdk "$$_sdk" ${_SK_SWIFT_EXTRA} \
		-c ${.CURDIR}/StoreKitSwift.swift -o ${.TARGET}

${_SK_SHIM_OBJ}: ${.CURDIR}/Makefile
	printf '%s\n' \
		'/* Auto-generated hidden shim for pending Foundation Swift symbols */' \
		'#include <stdint.h>' \
		'struct _sk_meta_resp { const void *meta; uintptr_t state; };' \
		'extern struct _sk_meta_resp _eden_urlerr_ma(uintptr_t req) __asm__("_$$s8StoreKit20_EdenURLErrorStandinVMa");' \
		'__attribute__((visibility("hidden"))) struct _sk_meta_resp _sk_urlerr_ma(uintptr_t req) __asm__("_$$s10Foundation8URLErrorVMa");' \
		'struct _sk_meta_resp _sk_urlerr_ma(uintptr_t req) { return _eden_urlerr_ma(req); }' \
		'__attribute__((visibility("hidden"))) const uint64_t _sk_urlerr_mn[8] __asm__("_$$s10Foundation8URLErrorVMn") = {0};' \
		'__attribute__((visibility("hidden"))) void _sk_dec_fmt_init(void) __asm__("_$$sSo9NSDecimala10FoundationE11FormatStyleV8CurrencyV4code6localeAGSS_AC6LocaleVtcfC");' \
		'void _sk_dec_fmt_init(void) {}' \
		'/* Swift 6.3 with a macOS 26 SDK autolinks swiftSpatial, which StoreKit does not use. */' \
		'__attribute__((visibility("hidden"))) char _sk_no_spatial __asm__("__swift_FORCE_LOAD_$$_swiftSpatial") = 0;' \
		> ${_SK_SHIM_C}
	${CC} -O2 ${_SK_CC_EXTRA} -mmacos-version-min=${MACOS_VERSION_MIN} -I${EDEN_SDKROOT}/usr/include -c ${_SK_SHIM_C} -o ${.TARGET}

${FRAMEWORK}: ${_SK_SWIFT_OBJ} ${_SK_SHIM_OBJ}

fmwk-install-hook:
	_sk_bin="${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}"; \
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
		install_name_tool -change "@rpath/$$_dep" "/usr/lib/swift/$$_dep" "$$_sk_bin" 2>/dev/null || true; \
	done; \
	codesign -f -s - "$$_sk_bin" 2>/dev/null || true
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
