# SPDX-License-Identifier: MPL-2.0
# UIFoundation.framework -- Clean-room NIBArchive + TextKit PrivateFramework

FRAMEWORK = UIFoundation
FMWK_VERSION = A
SLF = /System/Library/PrivateFrameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = nibarchive.c UIFoundation.m
HEADERS = UIFoundation.h nibarchive.h
RESOURCES = Info.plist

CFLAGS += -I${.CURDIR} -fobjc-arc -fblocks -Wall -Wextra -Wno-unused-parameter
LDFLAGS += -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework Foundation -framework CoreFoundation -lobjc -lSystem \
	-Wl,-current_version,908.0 -Wl,-compatibility_version,1.0

fmwk-install-hook:
.for dir in ${RAVYN_SDKROOT}/System/Library/PrivateFrameworks/ ${SYSROOT_DIR}/System/Library/PrivateFrameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
