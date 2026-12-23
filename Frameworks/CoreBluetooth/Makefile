# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = CoreBluetooth
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = CoreBluetooth.m
HEADERS = \
	Headers/CoreBluetooth.h \
	Headers/CBDefines.h \
	Headers/CBError.h \
	Headers/CBAdvertisementData.h \
	Headers/CBUUID.h \
	Headers/CBManager.h \
	Headers/CBCentralManagerConstants.h \
	Headers/CBCentralManager.h \
	Headers/CBPeripheralManagerConstants.h \
	Headers/CBPeripheralManager.h
RESOURCES_FILES = Info.plist

CFLAGS = -I${.CURDIR} -I${.CURDIR}/Headers -I${.CURDIR}/.. \
         -I${.CURDIR}/../Foundation/Headers \
         -I${EDEN_SDKROOT}/usr/include \
         -Wno-nullability-completeness

LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          -Wl,-install_name,/System/Library/Frameworks/CoreBluetooth.framework/Versions/A/CoreBluetooth \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          -framework Foundation -framework CoreFoundation \
          -lobjc -lSystem

fmwk-install-hook:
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
