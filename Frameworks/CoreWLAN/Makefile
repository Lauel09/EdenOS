# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no

FRAMEWORK = CoreWLAN
FMWK_VERSION = A
VERSION = 1657.0.0
INFO_PLIST = Info.plist

HEADERS = CoreWLAN.h CoreWLANTypes.h CWChannel.h CWNetwork.h CWInterface.h CWWiFiClient.h
SRCS = CoreWLAN.m

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

CFLAGS += --sysroot=${EDEN_SDKROOT} -fobjc-arc -fblocks \
	-I${.CURDIR} -I${.CURDIR:H} \
	-I${.CURDIR}/../../CoreServices/airportd \
	-I${.CURDIR}/../../Kernel/Extensions/IO80211Family \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wno-nullability-completeness
LDFLAGS += --sysroot=${EDEN_SDKROOT} -F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wl,-current_version,1657.0.0 -Wl,-compatibility_version,1.0.0 \
	-framework Foundation -lobjc -lSystem

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
