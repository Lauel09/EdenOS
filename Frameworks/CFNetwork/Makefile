# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no

FRAMEWORK = CFNetwork
FMWK_VERSION = A
VERSION = 1498.700.2
INFO_PLIST = Info.plist

HEADERS = CFFTPStream.h CFHost.h CFHTTPAuthentication.h CFHTTPMessage.h \
	CFHTTPStream.h CFNetDiagnostics.h CFNetServices.h CFNetwork.h \
	CFNetworkDefs.h CFProxySupport.h CFSocketStream.h

PRIVATE_HEADERS = CFFTPStreamPriv.h CFHostPriv.h CFHTTPConnectionPriv.h \
	CFHTTPMessagePriv.h CFHTTPServerPriv.h CFHTTPStreamPriv.h \
	CFNetDiagnosticsPriv.h CFNetServicesPriv.h CFNetworkPriv.h \
	CFServerPriv.h CFSocketStreamPriv.h

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

SRCS = eden/CFNetworkEden.c \
	NetServices/CFNetServices.c \
	NetServices/CFNetServiceBrowser.c \
	NetServices/CFNetServiceMonitor.c \
	NetServices/DeprecatedDNSServiceDiscovery.c \
	SharedCode/CFNetworkSchedule.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -fblocks -I${.CURDIR} -I${.CURDIR:H} \
	-I${.CURDIR}/SharedCode -I${.CURDIR}/Proxies -I${.CURDIR}/NetServices \
	-I${.CURDIR:H}/CoreFoundation \
	-I${.CURDIR:H}/Security/eden -I${.CURDIR}/../../Libraries/Libsystem/libsystem_network \
	-I${.CURDIR}/../../BSD/usr.sbin/mDNSResponder/mDNSShared \
	-I${EDEN_SDKROOT}/usr/include -I${EDEN_SDKROOT}/usr/include/arpa \
	-I${SYSROOT_DIR}/usr/include \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wno-nullability-completeness -Wno-deprecated-declarations \
	-Wno-int-to-void-pointer-cast -Wno-pointer-to-int-cast \
	-Wno-incompatible-pointer-types -Wno-unused-function -Wno-unused-variable
.if "${TARGET_ARCH}" == "x86_64" || "${TARGET_ARCH}" == "amd64"
CFLAGS += -mno-avx -mno-avx2 -mno-fma
.endif
LDFLAGS += --sysroot=${SYSROOT_DIR} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-L${SYSROOT_DIR}/usr/lib -L${EDEN_SDKROOT}/usr/lib \
	-Wl,-current_version,1498.700.2 -Wl,-compatibility_version,1.0.0 \
	-framework CoreFoundation -framework Security -framework Network \
	-framework SystemConfiguration -lcurl -lSystem

# Re-export the NSURL*/NSHTTP*/NSNetService*/NSHost classes and constants that
# macOS CFNetwork.framework vends and EdenOS Foundation.framework defines, so
# binaries binding them to CFNetwork's two-level namespace ordinal resolve.
FOUNDATION_LIB = ${SYSROOT_DIR}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation
.if exists(${FOUNDATION_LIB})
LDFLAGS += -Wl,-reexported_symbols_list,${.CURDIR}/CFNetwork.reexports \
	${FOUNDATION_LIB}
.endif

fmwk-install-hook: .PHONY
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	@dir='${dir}'; \
	fw='${FRAMEWORK}.framework'; \
	stage="$${dir}.${FRAMEWORK}.stage.$$$$"; \
	old="$${dir}.${FRAMEWORK}.old.$$$$"; \
	set -eu; \
	mkdir -p "$${dir}"; \
	rm -rf "$${stage}" "$${old}"; \
	if ! cp -Rf "${.OBJDIR}/$${fw}" "$${stage}"; then \
		rm -rf "$${stage}"; \
		exit 1; \
	fi; \
	if [ -e "$${dir}$${fw}" ] || [ -L "$${dir}$${fw}" ]; then \
		if ! mv "$${dir}$${fw}" "$${old}"; then \
			rm -rf "$${stage}"; \
			exit 1; \
		fi; \
	fi; \
	if ! mv "$${stage}" "$${dir}$${fw}"; then \
		if [ -e "$${old}" ] && [ ! -e "$${dir}$${fw}" ]; then \
			mv "$${old}" "$${dir}$${fw}" || true; \
		fi; \
		rm -rf "$${stage}"; \
		exit 1; \
	fi; \
	rm -rf "$${old}"
.endfor

cfnetwork-reexports: .PHONY
	rm -rf ${.OBJDIR}/${FRAMEWORK}.framework
	${MAKE} -C ${.CURDIR} all

# libcurl (and curl/curl.h) must be staged in the sysroot before compiling.
.if !exists(${SYSROOT_DIR}/usr/lib/libcurl.dylib) || !exists(${SYSROOT_DIR}/usr/include/curl/curl.h)
.BEGIN:
	env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_BUILD_DIR=${ROOT_BINARY_DIR} \
	    EDEN_SYSROOT=${SYSROOT_DIR} EDEN_SDKROOT=${EDEN_SDKROOT} \
	    EDEN_PREBUILT_DIR="$${EDEN_PREBUILT_DIR:-}" \
	    bash ${ROOT_SOURCE_DIR}/tools/build-sysroot-pcre-curl.sh --arch ${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/}
.endif

.include <rvn.framework.mk>
