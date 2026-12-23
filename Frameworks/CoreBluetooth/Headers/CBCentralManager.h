/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _CB_CENTRAL_MANAGER_H_
#define _CB_CENTRAL_MANAGER_H_

#import "CBAdvertisementData.h"
#import "CBCentralManagerConstants.h"
#import "CBDefines.h"
#import "CBManager.h"
#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, CBCentralManagerState) {
    CBCentralManagerStateUnknown = CBManagerStateUnknown,
    CBCentralManagerStateResetting = CBManagerStateResetting,
    CBCentralManagerStateUnsupported = CBManagerStateUnsupported,
    CBCentralManagerStateUnauthorized = CBManagerStateUnauthorized,
    CBCentralManagerStatePoweredOff = CBManagerStatePoweredOff,
    CBCentralManagerStatePoweredOn = CBManagerStatePoweredOn,
};

typedef NS_ENUM(NSInteger, CBConnectionEvent) {
    CBConnectionEventPeerDisconnected = 0,
    CBConnectionEventPeerConnected = 1,
};

@protocol CBCentralManagerDelegate;
@class CBUUID, CBPeripheral;

CB_EXTERN_CLASS
@interface CBCentralManager : CBManager

@property(nonatomic, assign, nullable) id<CBCentralManagerDelegate> delegate;
@property(nonatomic, assign, readonly) BOOL isScanning;

- (instancetype)init;
- (instancetype)initWithDelegate:(nullable id<CBCentralManagerDelegate>)delegate
                           queue:(nullable dispatch_queue_t)queue;
- (instancetype)initWithDelegate:(nullable id<CBCentralManagerDelegate>)delegate
                           queue:(nullable dispatch_queue_t)queue
                         options:(nullable NSDictionary *)options
    NS_DESIGNATED_INITIALIZER;

- (NSArray *)retrievePeripheralsWithIdentifiers:(NSArray *)identifiers;
- (NSArray *)retrieveConnectedPeripheralsWithServices:
    (NSArray *)serviceUUIDs;

- (void)scanForPeripheralsWithServices:(nullable NSArray *)serviceUUIDs
                               options:(nullable NSDictionary *)options;
- (void)stopScan;

- (void)connectPeripheral:(CBPeripheral *)peripheral
                  options:(nullable NSDictionary *)options;
- (void)cancelPeripheralConnection:(CBPeripheral *)peripheral;

@end

@protocol CBCentralManagerDelegate <NSObject>
@required
- (void)centralManagerDidUpdateState:(CBCentralManager *)central;

@optional
- (void)centralManager:(CBCentralManager *)central
      willRestoreState:(NSDictionary *)dict;
- (void)centralManager:(CBCentralManager *)central
 didDiscoverPeripheral:(CBPeripheral *)peripheral
     advertisementData:(NSDictionary *)advertisementData
                  RSSI:(NSNumber *)RSSI;
- (void)centralManager:(CBCentralManager *)central didConnectPeripheral:(CBPeripheral *)peripheral;
- (void)centralManager:(CBCentralManager *)central
    didFailToConnectPeripheral:(CBPeripheral *)peripheral
                         error:(nullable NSError *)error;
- (void)centralManager:(CBCentralManager *)central
    didDisconnectPeripheral:(CBPeripheral *)peripheral
                      error:(nullable NSError *)error;
@end

NS_ASSUME_NONNULL_END

#endif /* _CB_CENTRAL_MANAGER_H_ */
