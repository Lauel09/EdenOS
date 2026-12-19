# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no

FRAMEWORK = DiskArbitration
FMWK_VERSION = A
VERSION = 296.100.1
INFO_PLIST = Info.plist

HEADERS = DiskArbitration.h DADisk.h DADissenter.h DASession.h
SRCS = DiskArbitration.c DADiskProbe.c

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

CFLAGS += --sysroot=${EDEN_SDKROOT} -std=c11 -O2 -Wall -Wextra -fblocks \
	-I${.CURDIR} -I${.CURDIR:H} \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wno-nullability-completeness
LDFLAGS += --sysroot=${EDEN_SDKROOT} -F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wl,-current_version,296.100.1 -Wl,-compatibility_version,1.0.0 \
	-framework CoreFoundation -framework IOKit -lSystem -lpthread

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
