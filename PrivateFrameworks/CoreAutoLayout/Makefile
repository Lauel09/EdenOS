# SPDX-License-Identifier: MPL-2.0
# CoreAutoLayout.framework -- Cassowary Auto Layout math core over starwing/amoeba (P8-APPKIT-1)

FRAMEWORK = CoreAutoLayout
FMWK_VERSION = A
SLF = /System/Library/PrivateFrameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = cal_amoeba_bridge.c CoreAutoLayout.m
HEADERS = CoreAutoLayout.h
RESOURCES = Info.plist

CFLAGS += -I${.CURDIR} -I${ROOT_SOURCE_DIR}/Libraries/amoeba -fobjc-arc -fblocks -Wall -Wextra -Wno-unused-parameter
LDFLAGS += -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework Foundation -framework CoreFoundation -lobjc -lSystem \
	-Wl,-current_version,34.0 -Wl,-compatibility_version,1.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/PrivateFrameworks/ ${SYSROOT_DIR}/System/Library/PrivateFrameworks/
	mkdir -p ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources
	cp -f ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK} ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/.${FRAMEWORK}.tmp
	mv -f ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/.${FRAMEWORK}.tmp ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/. ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/. ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/
	ln -sfn ${FMWK_VERSION} ${dir}${FRAMEWORK}.framework/Versions/Current
	ln -sfn Versions/Current/${FRAMEWORK} ${dir}${FRAMEWORK}.framework/${FRAMEWORK}
	ln -sfn Versions/Current/Headers ${dir}${FRAMEWORK}.framework/Headers
	ln -sfn Versions/Current/Resources ${dir}${FRAMEWORK}.framework/Resources
.endfor

.include <rvn.framework.mk>
