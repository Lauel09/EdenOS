# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no

FRAMEWORK = Network
FMWK_VERSION = A
VERSION = 5569.1.3
INFO_PLIST = Info.plist

HEADERS = Network.h
.PATH: ${.CURDIR}/../../Libraries/Libsystem/libsystem_network

SRCS = nw_core.c nw_tls_bridge.c nw_happy_eyeballs.c nw_ws.c nw_quic.c nw_browser.c nw_path.c nw_connection.c EdenHTTPSURLProtocol.m

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

_NW_ARCH = ${TARGET_ARCH:Uarm64}

.if ${_NW_ARCH} == "x86_64" || ${_NW_ARCH} == "amd64"
_NW_SWIFT_TARGET = x86_64-apple-macos15.0
_NW_SWIFT_EXTRA = -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma
.else
_NW_SWIFT_TARGET = arm64-apple-macos15.0
_NW_SWIFT_EXTRA =
.endif

_NW_SWIFT_OBJ = ${.OBJDIR}/NetworkSwift.o
_NW_SWIFT_LIBDIR = ${SYSROOT_DIR}/usr/lib/swift

# Cold-sysroot bootstrap: Network builds before Foundation and usr/lib/swift
# exist. Link the Swift overlay and stage libswiftNetwork.dylib only once the
# required Swift runtime + Foundation overlay dylibs are present in SYSROOT_DIR.
.if exists(${_NW_SWIFT_LIBDIR}/libswiftCore.dylib) && \
    exists(${_NW_SWIFT_LIBDIR}/libswift_Concurrency.dylib) && \
    exists(${_NW_SWIFT_LIBDIR}/libswiftDarwin.dylib) && \
    exists(${_NW_SWIFT_LIBDIR}/libswiftDispatch.dylib) && \
    exists(${_NW_SWIFT_LIBDIR}/libswiftObjectiveC.dylib) && \
    exists(${_NW_SWIFT_LIBDIR}/libswiftFoundation.dylib)
_NW_HAVE_SWIFT = 1
.else
_NW_HAVE_SWIFT = 0
.endif

CFLAGS += --sysroot=${EDEN_SDKROOT} -fblocks -I${.CURDIR}/../../Libraries/Libsystem/libsystem_network \
	-I${SYSROOT_DIR}/usr/include \
	-I${.CURDIR}/../../BSD/usr.sbin/mDNSResponder/mDNSShared \
	-I${.CURDIR:H}/CoreFoundation -I${.CURDIR:H}/Security/eden \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wno-nullability-completeness
LDFLAGS += --sysroot=${EDEN_SDKROOT} -F${EDEN_SDKROOT}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-Wl,-current_version,5569.1.3 -Wl,-compatibility_version,1.0.0
.if ${_NW_HAVE_SWIFT} == 1
LDFLAGS += ${_NW_SWIFT_OBJ} \
	${_NW_SWIFT_LIBDIR}/libswiftCore.dylib \
	${_NW_SWIFT_LIBDIR}/libswift_Concurrency.dylib \
	${_NW_SWIFT_LIBDIR}/libswiftDarwin.dylib \
	${_NW_SWIFT_LIBDIR}/libswiftDispatch.dylib \
	${_NW_SWIFT_LIBDIR}/libswiftObjectiveC.dylib \
	${_NW_SWIFT_LIBDIR}/libswiftFoundation.dylib
.endif
LDFLAGS += -lssl -lcrypto -lcares -lngtcp2 -lngtcp2_crypto_ossl \
	-framework CoreFoundation -framework Security -lobjc -lSystem

.if ${_NW_HAVE_SWIFT} == 1
${_NW_SWIFT_OBJ}: ${.CURDIR}/NetworkSwift.swift
	. "${ROOT_SOURCE_DIR}/tools/lib/toolchain-env.sh"; \
	eden_toolchain_init "${_NW_ARCH}" "${ROOT_SOURCE_DIR}" "${ROOT_BINARY_DIR}"; \
	_sdk="$$(eden_find_sdk)"; _swiftc="$$(eden_find_swiftc)"; \
	"$$_swiftc" -O -wmo -parse-as-library -enable-library-evolution \
		-module-name Network \
		-target ${_NW_SWIFT_TARGET} -sdk "$$_sdk" ${_NW_SWIFT_EXTRA} \
		-c ${.CURDIR}/NetworkSwift.swift -o ${.TARGET}

${FRAMEWORK}: ${_NW_SWIFT_OBJ}
.endif

fmwk-install-hook:
	_nw_bin="${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}"; \
	if [ "${_NW_HAVE_SWIFT}" = "1" ]; then \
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
			install_name_tool -change "@rpath/$$_dep" "/usr/lib/swift/$$_dep" "$$_nw_bin" 2>/dev/null || true; \
		done; \
	fi; \
	codesign -f -s - "$$_nw_bin" 2>/dev/null || true
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor
	mkdir -p ${EDEN_SDKROOT}/usr/lib ${SYSROOT_DIR}/usr/lib
	ln -sf /System/Library/Frameworks/Network.framework/Versions/A/Network ${EDEN_SDKROOT}/usr/lib/libnetwork.dylib
	ln -sf /System/Library/Frameworks/Network.framework/Versions/A/Network ${SYSROOT_DIR}/usr/lib/libnetwork.dylib
.if ${_NW_HAVE_SWIFT} == 1
	mkdir -p ${EDEN_SDKROOT}/usr/lib/swift ${SYSROOT_DIR}/usr/lib/swift
	${CC} --sysroot=${EDEN_SDKROOT} -shared -dylib \
		-Wl,-install_name,/usr/lib/swift/libswiftNetwork.dylib \
		-Wl,-current_version,${VERSION} -Wl,-compatibility_version,1.0.0 \
		-Wl,-reexport_library,${SYSROOT_DIR}/System/Library/Frameworks/Network.framework/Versions/A/Network \
		-lSystem -o ${.OBJDIR}/libswiftNetwork.dylib
	codesign -f -s - ${.OBJDIR}/libswiftNetwork.dylib 2>/dev/null || true
	cp -f ${.OBJDIR}/libswiftNetwork.dylib ${EDEN_SDKROOT}/usr/lib/swift/libswiftNetwork.dylib
	cp -f ${.OBJDIR}/libswiftNetwork.dylib ${SYSROOT_DIR}/usr/lib/swift/libswiftNetwork.dylib
.endif

.include <rvn.framework.mk>
