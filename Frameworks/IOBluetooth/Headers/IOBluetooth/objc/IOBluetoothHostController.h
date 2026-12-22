/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_OBJC_HOST_CONTROLLER_H
#define IOBLUETOOTH_OBJC_HOST_CONTROLLER_H

#import <Foundation/Foundation.h>
#include <IOBluetooth/Bluetooth.h>
#include <IOBluetooth/IOBluetoothTypes.h>

@class IOBluetoothDevice;

@interface IOBluetoothHostController : NSObject {
  @private
    id _delegate;
    BluetoothHCIPowerState _powerState;
    BluetoothClassOfDevice _classOfDevice;
    NSString *_addressString;
    NSString *_nameString;
}

@property(assign) id delegate;
+ (instancetype)defaultController;
@property(readonly) BluetoothHCIPowerState powerState;
- (BluetoothClassOfDevice)classOfDevice;
- (IOReturn)setClassOfDevice:(BluetoothClassOfDevice)classOfDevice
             forTimeInterval:(NSTimeInterval)seconds;
- (NSString *)addressAsString;
- (NSString *)nameAsString;

@end

@interface NSObject (IOBluetoothHostControllerDelegate)
- (void)readRSSIForDeviceComplete:(id)controller
                           device:(IOBluetoothDevice *)device
                             info:(BluetoothHCIRSSIInfo *)info
                            error:(IOReturn)error;
- (void)readLinkQualityForDeviceComplete:(id)controller
                                  device:(IOBluetoothDevice *)device
                                    info:(BluetoothHCILinkQualityInfo *)info
                                   error:(IOReturn)error;
@end

#endif /* IOBLUETOOTH_OBJC_HOST_CONTROLLER_H */
