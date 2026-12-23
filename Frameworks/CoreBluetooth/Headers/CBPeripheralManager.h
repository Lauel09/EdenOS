/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _CB_PERIPHERAL_MANAGER_H_
#define _CB_PERIPHERAL_MANAGER_H_

#import "CBAdvertisementData.h"
#import "CBDefines.h"
#import "CBError.h"
#import "CBManager.h"
#import "CBPeripheralManagerConstants.h"
#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, CBPeripheralManagerAuthorizationStatus) {
    CBPeripheralManagerAuthorizationStatusNotDetermined = 0,
    CBPeripheralManagerAuthorizationStatusRestricted,
    CBPeripheralManagerAuthorizationStatusDenied,
    CBPeripheralManagerAuthorizationStatusAuthorized,
};

typedef NS_ENUM(NSInteger, CBPeripheralManagerState) {
    CBPeripheralManagerStateUnknown = CBManagerStateUnknown,
    CBPeripheralManagerStateResetting = CBManagerStateResetting,
    CBPeripheralManagerStateUnsupported = CBManagerStateUnsupported,
    CBPeripheralManagerStateUnauthorized = CBManagerStateUnauthorized,
    CBPeripheralManagerStatePoweredOff = CBManagerStatePoweredOff,
    CBPeripheralManagerStatePoweredOn = CBManagerStatePoweredOn,
};

typedef NS_ENUM(NSInteger, CBPeripheralManagerConnectionLatency) {
    CBPeripheralManagerConnectionLatencyLow = 0,
    CBPeripheralManagerConnectionLatencyMedium,
    CBPeripheralManagerConnectionLatencyHigh,
};

@class CBCentral, CBService, CBMutableService, CBCharacteristic, CBMutableCharacteristic,
    CBATTRequest;
@protocol CBPeripheralManagerDelegate;

CB_EXTERN_CLASS
@interface CBPeripheralManager : CBManager

@property(nonatomic, assign, nullable) id<CBPeripheralManagerDelegate> delegate;
@property(nonatomic, assign, readonly) BOOL isAdvertising;

+ (CBPeripheralManagerAuthorizationStatus)authorizationStatus;

- (instancetype)init;
- (instancetype)initWithDelegate:(nullable id<CBPeripheralManagerDelegate>)delegate
                           queue:(nullable dispatch_queue_t)queue;
- (instancetype)initWithDelegate:(nullable id<CBPeripheralManagerDelegate>)delegate
                           queue:(nullable dispatch_queue_t)queue
                         options:(nullable NSDictionary *)options
    NS_DESIGNATED_INITIALIZER;

- (void)startAdvertising:(nullable NSDictionary *)advertisementData;
- (void)stopAdvertising;

- (void)setDesiredConnectionLatency:(CBPeripheralManagerConnectionLatency)latency
                         forCentral:(CBCentral *)central;
- (void)addService:(CBMutableService *)service;
- (void)removeService:(CBMutableService *)service;
- (void)removeAllServices;
- (void)respondToRequest:(CBATTRequest *)request withResult:(CBATTError)result;
- (BOOL)updateValue:(NSData *)value
       forCharacteristic:(CBMutableCharacteristic *)characteristic
    onSubscribedCentrals:(nullable NSArray *)centrals;

@end

@protocol CBPeripheralManagerDelegate <NSObject>
@required
- (void)peripheralManagerDidUpdateState:(CBPeripheralManager *)peripheral;

@optional
- (void)peripheralManager:(CBPeripheralManager *)peripheral
         willRestoreState:(NSDictionary *)dict;
- (void)peripheralManagerDidStartAdvertising:(CBPeripheralManager *)peripheral
                                       error:(nullable NSError *)error;
- (void)peripheralManager:(CBPeripheralManager *)peripheral
            didAddService:(CBService *)service
                    error:(nullable NSError *)error;
@end

NS_ASSUME_NONNULL_END

#endif /* _CB_PERIPHERAL_MANAGER_H_ */
