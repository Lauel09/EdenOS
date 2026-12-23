/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _CB_CENTRAL_MANAGER_CONSTANTS_H_
#define _CB_CENTRAL_MANAGER_CONSTANTS_H_

#import "CBDefines.h"
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

CB_EXTERN NSString *const CBCentralManagerOptionShowPowerAlertKey;
CB_EXTERN NSString *const CBCentralManagerOptionRestoreIdentifierKey;
CB_EXTERN NSString *const CBCentralManagerScanOptionAllowDuplicatesKey;
CB_EXTERN NSString *const CBCentralManagerScanOptionSolicitedServiceUUIDsKey;
CB_EXTERN NSString *const CBConnectPeripheralOptionNotifyOnConnectionKey;
CB_EXTERN NSString *const CBConnectPeripheralOptionNotifyOnDisconnectionKey;
CB_EXTERN NSString *const CBConnectPeripheralOptionNotifyOnNotificationKey;
CB_EXTERN NSString *const CBConnectPeripheralOptionStartDelayKey;
CB_EXTERN NSString *const CBCentralManagerRestoredStatePeripheralsKey;
CB_EXTERN NSString *const CBCentralManagerRestoredStateScanServicesKey;
CB_EXTERN NSString *const CBCentralManagerRestoredStateScanOptionsKey;

NS_ASSUME_NONNULL_END

#endif /* _CB_CENTRAL_MANAGER_CONSTANTS_H_ */
