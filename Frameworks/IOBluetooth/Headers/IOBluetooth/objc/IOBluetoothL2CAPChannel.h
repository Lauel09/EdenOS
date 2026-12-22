/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_OBJC_L2CAP_CHANNEL_H
#define IOBLUETOOTH_OBJC_L2CAP_CHANNEL_H

#import <Foundation/Foundation.h>
#include <IOBluetooth/Bluetooth.h>
#include <IOBluetooth/IOBluetoothTypes.h>
#include <IOBluetooth/IOBluetoothUserLib.h>
#import <IOBluetooth/objc/IOBluetoothObject.h>
#import <IOBluetooth/objc/IOBluetoothUserNotification.h>

@class IOBluetoothDevice;

@interface IOBluetoothL2CAPChannel : IOBluetoothObject {
  @private
    id _delegate;
    IOBluetoothDevice *_device;
    IOBluetoothObjectID _objectID;
    BluetoothL2CAPPSM _psm;
    BluetoothL2CAPMTU _outgoingMTU;
    BluetoothL2CAPMTU _incomingMTU;
    BluetoothL2CAPChannelID _localChannelID;
    BluetoothL2CAPChannelID _remoteChannelID;
    BOOL _incoming;
    BOOL _isOpen;
}

+ (IOBluetoothUserNotification *)registerForChannelOpenNotifications:(id)object
                                                            selector:(SEL)selector;
+ (IOBluetoothUserNotification *)
    registerForChannelOpenNotifications:(id)object
                               selector:(SEL)selector
                                withPSM:(BluetoothL2CAPPSM)psm
                              direction:(IOBluetoothUserNotificationChannelDirection)inDirection;
+ (instancetype)withObjectID:(IOBluetoothObjectID)objectID;

- (IOReturn)closeChannel;
@property(readonly) BluetoothL2CAPMTU outgoingMTU;
- (BluetoothL2CAPMTU)getOutgoingMTU;
@property(readonly) BluetoothL2CAPMTU incomingMTU;
- (BluetoothL2CAPMTU)getIncomingMTU;
- (IOReturn)requestRemoteMTU:(BluetoothL2CAPMTU)remoteMTU;
- (IOReturn)writeAsyncTrap:(void *)data length:(uint16_t)length refcon:(void *)refcon;
- (IOReturn)writeAsync:(void *)data length:(uint16_t)length refcon:(void *)refcon;
- (IOReturn)writeSync:(void *)data length:(uint16_t)length;
- (IOReturn)setDelegate:(id)channelDelegate;
- (IOReturn)setDelegate:(id)channelDelegate withConfiguration:(NSDictionary *)channelConfiguration;
- (id)delegate;
@property(readonly, retain) IOBluetoothDevice *device;
- (IOBluetoothDevice *)getDevice;
@property(readonly, assign) IOBluetoothObjectID objectID;
- (IOBluetoothObjectID)getObjectID;
@property(readonly, assign) BluetoothL2CAPPSM PSM;
- (BluetoothL2CAPPSM)getPSM;
@property(readonly, assign) BluetoothL2CAPChannelID localChannelID;
- (BluetoothL2CAPChannelID)getLocalChannelID;
@property(readonly, assign) BluetoothL2CAPChannelID remoteChannelID;
- (BluetoothL2CAPChannelID)getRemoteChannelID;
- (BOOL)isIncoming;
- (IOBluetoothUserNotification *)registerForChannelCloseNotification:(id)observer
                                                            selector:(SEL)inSelector;

@end

@protocol IOBluetoothL2CAPChannelDelegate
@optional
- (void)l2capChannelData:(IOBluetoothL2CAPChannel *)l2capChannel
                    data:(void *)dataPointer
                  length:(size_t)dataLength;
- (void)l2capChannelOpenComplete:(IOBluetoothL2CAPChannel *)l2capChannel status:(IOReturn)error;
- (void)l2capChannelClosed:(IOBluetoothL2CAPChannel *)l2capChannel;
- (void)l2capChannelReconfigured:(IOBluetoothL2CAPChannel *)l2capChannel;
- (void)l2capChannelWriteComplete:(IOBluetoothL2CAPChannel *)l2capChannel
                           refcon:(void *)refcon
                           status:(IOReturn)error;
- (void)l2capChannelQueueSpaceAvailable:(IOBluetoothL2CAPChannel *)l2capChannel;
@end

#endif /* IOBLUETOOTH_OBJC_L2CAP_CHANNEL_H */
