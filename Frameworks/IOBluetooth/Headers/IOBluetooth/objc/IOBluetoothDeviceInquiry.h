/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_OBJC_DEVICE_INQUIRY_H
#define IOBLUETOOTH_OBJC_DEVICE_INQUIRY_H

#import <Foundation/Foundation.h>
#include <IOBluetooth/Bluetooth.h>
#include <IOBluetooth/IOBluetoothTypes.h>
#include <IOBluetooth/IOBluetoothUserLib.h>

@class IOBluetoothDevice;
@protocol IOBluetoothDeviceInquiryDelegate;

@interface IOBluetoothDeviceInquiry : NSObject {
  @private
    id _delegate;
    uint8_t _inquiryLength;
    IOBluetoothDeviceSearchTypes _searchType;
    BOOL _updateNewDeviceNames;
    NSMutableArray *_foundDevices;
    BluetoothServiceClassMajor _serviceClassMajor;
    BluetoothDeviceClassMajor _deviceClassMajor;
    BluetoothDeviceClassMinor _deviceClassMinor;
}

@property(assign) id delegate;
+ (instancetype)inquiryWithDelegate:(id)delegate;
- (instancetype)initWithDelegate:(id)delegate;
- (IOReturn)start;
- (IOReturn)stop;
@property(assign) uint8_t inquiryLength;
@property(assign) IOBluetoothDeviceSearchTypes searchType;
@property(assign) BOOL updateNewDeviceNames;
- (NSArray *)foundDevices;
- (void)clearFoundDevices;
- (void)setSearchCriteria:(BluetoothServiceClassMajor)inServiceClassMajor
         majorDeviceClass:(BluetoothDeviceClassMajor)inMajorDeviceClass
         minorDeviceClass:(BluetoothDeviceClassMinor)inMinorDeviceClass;

@end

@protocol IOBluetoothDeviceInquiryDelegate <NSObject>
@optional
- (void)deviceInquiryStarted:(IOBluetoothDeviceInquiry *)sender;
- (void)deviceInquiryDeviceFound:(IOBluetoothDeviceInquiry *)sender
                            device:(IOBluetoothDevice *)device;
- (void)deviceInquiryUpdatingDeviceNamesStarted:(IOBluetoothDeviceInquiry *)sender
                               devicesRemaining:(uint32_t)devicesRemaining;
- (void)deviceInquiryDeviceNameUpdated:(IOBluetoothDeviceInquiry *)sender
                                device:(IOBluetoothDevice *)device
                      devicesRemaining:(uint32_t)devicesRemaining;
- (void)deviceInquiryComplete:(IOBluetoothDeviceInquiry *)sender
                        error:(IOReturn)error
                      aborted:(BOOL)aborted;
@end

#endif /* IOBLUETOOTH_OBJC_DEVICE_INQUIRY_H */
