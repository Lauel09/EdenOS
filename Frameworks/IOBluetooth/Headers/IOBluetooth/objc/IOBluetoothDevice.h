/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_OBJC_DEVICE_H
#define IOBLUETOOTH_OBJC_DEVICE_H

#import <Foundation/Foundation.h>
#include <IOBluetooth/Bluetooth.h>
#include <IOBluetooth/IOBluetoothTypes.h>
#include <IOBluetooth/IOBluetoothUserLib.h>
#import <IOBluetooth/objc/IOBluetoothObject.h>
#import <IOBluetooth/objc/IOBluetoothUserNotification.h>

@class IOBluetoothL2CAPChannel;
@class IOBluetoothRFCOMMChannel;
@class IOBluetoothSDPServiceRecord;
@class IOBluetoothSDPUUID;

@protocol IOBluetoothDeviceAsyncCallbacks
@optional
- (void)remoteNameRequestComplete:(IOBluetoothDevice *)device status:(IOReturn)status;
- (void)connectionComplete:(IOBluetoothDevice *)device status:(IOReturn)status;
- (void)sdpQueryComplete:(IOBluetoothDevice *)device status:(IOReturn)status;
@end

@interface IOBluetoothDevice : IOBluetoothObject <NSCoding, NSSecureCoding> {
  @private
    BluetoothDeviceAddress _address;
    NSString *_addressString;
    NSString *_name;
    NSDate *_lastNameUpdate;
    NSDate *_lastInquiryUpdate;
    NSDate *_lastServicesUpdate;
    NSArray *_services;
    BluetoothClassOfDevice _classOfDevice;
    BluetoothConnectionHandle _connectionHandle;
    BOOL _connected;
    BOOL _paired;
    BOOL _favorite;
    BOOL _incoming;
}

+ (IOBluetoothUserNotification *)registerForConnectNotifications:(id)observer
                                                        selector:(SEL)inSelector;
- (IOBluetoothUserNotification *)registerForDisconnectNotification:(id)observer
                                                          selector:(SEL)inSelector;

+ (instancetype)deviceWithAddress:(const BluetoothDeviceAddress *)address;
+ (instancetype)withAddress:(const BluetoothDeviceAddress *)address;
+ (instancetype)deviceWithAddressString:(NSString *)address;
+ (instancetype)withDeviceRef:(IOBluetoothDeviceRef)deviceRef;
- (IOBluetoothDeviceRef)getDeviceRef;

- (IOReturn)openL2CAPChannelSync:(IOBluetoothL2CAPChannel **)newChannel
                         withPSM:(BluetoothL2CAPPSM)psm
                        delegate:(id)channelDelegate;
- (IOReturn)openL2CAPChannelAsync:(IOBluetoothL2CAPChannel **)newChannel
                          withPSM:(BluetoothL2CAPPSM)psm
                         delegate:(id)channelDelegate;
- (IOReturn)openL2CAPChannelSync:(IOBluetoothL2CAPChannel **)newChannel
                         withPSM:(BluetoothL2CAPPSM)psm
               withConfiguration:(NSDictionary *)channelConfiguration
                        delegate:(id)channelDelegate;
- (IOReturn)openL2CAPChannelAsync:(IOBluetoothL2CAPChannel **)newChannel
                          withPSM:(BluetoothL2CAPPSM)psm
                withConfiguration:(NSDictionary *)channelConfiguration
                         delegate:(id)channelDelegate;
- (IOReturn)openL2CAPChannel:(BluetoothL2CAPPSM)psm
                findExisting:(BOOL)findExisting
                  newChannel:(IOBluetoothL2CAPChannel **)newChannel;
- (IOReturn)sendL2CAPEchoRequest:(void *)data length:(uint16_t)length;

- (IOReturn)openRFCOMMChannel:(BluetoothRFCOMMChannelID)channelID
                      channel:(IOBluetoothRFCOMMChannel **)rfcommChannel;
- (IOReturn)openRFCOMMChannelSync:(IOBluetoothRFCOMMChannel **)rfcommChannel
                    withChannelID:(BluetoothRFCOMMChannelID)channelID
                         delegate:(id)channelDelegate;
- (IOReturn)openRFCOMMChannelAsync:(IOBluetoothRFCOMMChannel **)rfcommChannel
                     withChannelID:(BluetoothRFCOMMChannelID)channelID
                          delegate:(id)channelDelegate;

@property(nonatomic, readonly) BluetoothClassOfDevice classOfDevice;
- (BluetoothClassOfDevice)getClassOfDevice;
@property(readonly) BluetoothServiceClassMajor serviceClassMajor;
- (BluetoothServiceClassMajor)getServiceClassMajor;
@property(readonly) BluetoothDeviceClassMajor deviceClassMajor;
- (BluetoothDeviceClassMajor)getDeviceClassMajor;
@property(readonly) BluetoothDeviceClassMinor deviceClassMinor;
- (BluetoothDeviceClassMinor)getDeviceClassMinor;

@property(readonly, copy) NSString *name;
- (NSString *)getName;
@property(readonly) NSString *nameOrAddress;
- (NSString *)getNameOrAddress;
@property(readonly, copy) NSDate *lastNameUpdate;
- (NSDate *)getLastNameUpdate;

- (const BluetoothDeviceAddress *)getAddress;
@property(readonly) NSString *addressString;
- (NSString *)getAddressString;

- (BluetoothPageScanRepetitionMode)getPageScanRepetitionMode;
- (BluetoothPageScanPeriodMode)getPageScanPeriodMode;
- (BluetoothPageScanMode)getPageScanMode;
- (BluetoothClockOffset)getClockOffset;
- (NSDate *)getLastInquiryUpdate;
- (BluetoothHCIRSSIValue)RSSI;
- (BluetoothHCIRSSIValue)rawRSSI;

- (BOOL)isConnected;
- (IOReturn)openConnection;
- (IOReturn)openConnection:(id)target;
- (IOReturn)openConnection:(id)target
           withPageTimeout:(BluetoothHCIPageTimeout)pageTimeoutValue
    authenticationRequired:(BOOL)authenticationRequired;
- (IOReturn)closeConnection;
- (IOReturn)remoteNameRequest:(id)target;
- (IOReturn)remoteNameRequest:(id)target withPageTimeout:(BluetoothHCIPageTimeout)pageTimeoutValue;
- (IOReturn)requestAuthentication;

@property(readonly, assign) BluetoothConnectionHandle connectionHandle;
- (BluetoothConnectionHandle)getConnectionHandle;
- (BOOL)isIncoming;
- (BluetoothLinkType)getLinkType;
- (BluetoothHCIEncryptionMode)getEncryptionMode;

- (IOReturn)performSDPQuery:(id)target;
- (IOReturn)performSDPQuery:(id)target uuids:(NSArray *)uuidArray;
@property(readonly) NSArray *services;
- (NSArray *)getServices;
- (NSDate *)getLastServicesUpdate;
- (IOBluetoothSDPServiceRecord *)getServiceRecordForUUID:(IOBluetoothSDPUUID *)sdpUUID;

+ (NSArray *)favoriteDevices;
- (BOOL)isFavorite;
- (IOReturn)addToFavorites;
- (IOReturn)removeFromFavorites;
+ (NSArray *)recentDevices:(unsigned long)numDevices;
- (NSDate *)recentAccessDate;
+ (NSArray *)pairedDevices;
- (BOOL)isPaired;
- (IOReturn)setSupervisionTimeout:(uint16_t)timeout;

@end

#endif /* IOBLUETOOTH_OBJC_DEVICE_H */
