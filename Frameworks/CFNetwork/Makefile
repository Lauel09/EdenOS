# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no

FRAMEWORK = CFNetwork
FMWK_VERSION = A
VERSION = 1498.700.2
INFO_PLIST = Info.plist

HEADERS = CFFTPStream.h CFHost.h CFHTTPAuthentication.h CFHTTPMessage.h \
	CFHTTPStream.h CFNetDiagnostics.h CFNetServices.h CFNetwork.h \
	CFNetworkDefs.h CFSocketStream.h

PRIVATE_HEADERS = CFFTPStreamPriv.h CFHostPriv.h CFHTTPConnectionPriv.h \
	CFHTTPMessagePriv.h CFHTTPServerPriv.h CFHTTPStreamPriv.h \
	CFNetDiagnosticsPriv.h CFNetServicesPriv.h CFNetworkPriv.h \
	CFServerPriv.h CFSocketStreamPriv.h

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

SRCS = eden/CFNetworkEden.c

CFLAGS += --sysroot=${RAVYN_SDKROOT} -fblocks -I${.CURDIR:H}/CoreFoundation \
	-I${.CURDIR:H}/Security/eden -I${.CURDIR}/../../Libraries/Libsystem/libsystem_network \
	-F${RAVYN_SDKROOT}/System/Library/Frameworks \
	-Wno-nullability-completeness
LDFLAGS += --sysroot=${RAVYN_SDKROOT} -F${RAVYN_SDKROOT}/System/Library/Frameworks \
	-Wl,-current_version,1498.700.2 -Wl,-compatibility_version,1.0.0 \
	-framework CoreFoundation -framework Security -framework Network -lSystem

fmwk-install-hook:
.for dir in ${RAVYN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
