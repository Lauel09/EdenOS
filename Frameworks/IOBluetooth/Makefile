# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = IOBluetooth
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = IOBluetooth.m
HEADERS = \
	Headers/IOBluetooth/IOBluetooth.h \
	Headers/IOBluetooth/Bluetooth.h \
	Headers/IOBluetooth/BluetoothAssignedNumbers.h \
	Headers/IOBluetooth/IOBluetoothTypes.h \
	Headers/IOBluetooth/IOBluetoothUserLib.h \
	Headers/IOBluetooth/IOBluetoothUtilities.h
OBJC_HEADERS = \
	Headers/IOBluetooth/objc/IOBluetoothObject.h \
	Headers/IOBluetooth/objc/IOBluetoothUserNotification.h \
	Headers/IOBluetooth/objc/IOBluetoothHostController.h \
	Headers/IOBluetooth/objc/IOBluetoothSDPUUID.h \
	Headers/IOBluetooth/objc/IOBluetoothSDPDataElement.h \
	Headers/IOBluetooth/objc/IOBluetoothSDPServiceRecord.h \
	Headers/IOBluetooth/objc/IOBluetoothL2CAPChannel.h \
	Headers/IOBluetooth/objc/IOBluetoothRFCOMMChannel.h \
	Headers/IOBluetooth/objc/IOBluetoothDevice.h \
	Headers/IOBluetooth/objc/IOBluetoothDeviceInquiry.h
RESOURCES_FILES = Info.plist

CFLAGS = -I${.CURDIR}/Headers -I${.CURDIR} -I${.CURDIR}/.. \
         -I${.CURDIR}/../Foundation/Headers \
         -I${EDEN_SDKROOT}/usr/include \
         -Wno-nullability-completeness

LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          -Wl,-install_name,/System/Library/Frameworks/IOBluetooth.framework/Versions/A/IOBluetooth \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          -framework Foundation -framework CoreFoundation \
          -lobjc -lSystem

fmwk-install-hook:
.for dir in ${SYSROOT_DIR} ${EDEN_SDKROOT}
	mkdir -p ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/objc \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources
	cp -f ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK} \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/. \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/
.for ohdr in ${OBJC_HEADERS}
	cp -f ${.CURDIR}/${ohdr} \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/objc/${ohdr:T}
.endfor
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
