/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_OBJC_RFCOMM_CHANNEL_H
#define IOBLUETOOTH_OBJC_RFCOMM_CHANNEL_H

#import <Foundation/Foundation.h>
#include <IOBluetooth/Bluetooth.h>
#include <IOBluetooth/IOBluetoothTypes.h>
#include <IOBluetooth/IOBluetoothUserLib.h>
#import <IOBluetooth/objc/IOBluetoothObject.h>
#import <IOBluetooth/objc/IOBluetoothUserNotification.h>

@class IOBluetoothDevice;

@interface IOBluetoothRFCOMMChannel : IOBluetoothObject {
  @private
    id _delegate;
    IOBluetoothDevice *_device;
    IOBluetoothObjectID _objectID;
    BluetoothRFCOMMChannelID _channelID;
    BluetoothRFCOMMMTU _mtu;
    BOOL _incoming;
    BOOL _isOpen;
    BOOL _transmissionPaused;
}

+ (IOBluetoothUserNotification *)registerForChannelOpenNotifications:(id)object
                                                            selector:(SEL)selector;
+ (IOBluetoothUserNotification *)
    registerForChannelOpenNotifications:(id)object
                               selector:(SEL)selector
                          withChannelID:(BluetoothRFCOMMChannelID)channelID
                              direction:(IOBluetoothUserNotificationChannelDirection)inDirection;
+ (instancetype)withRFCOMMChannelRef:(IOBluetoothRFCOMMChannelRef)rfcommChannelRef;
+ (instancetype)withObjectID:(IOBluetoothObjectID)objectID;
- (IOBluetoothRFCOMMChannelRef)getRFCOMMChannelRef;

- (IOReturn)closeChannel;
- (BOOL)isOpen;
- (BluetoothRFCOMMMTU)getMTU;
- (BOOL)isTransmissionPaused;
- (IOReturn)write:(void *)data length:(uint16_t)length sleep:(BOOL)sleep;
- (IOReturn)writeAsync:(void *)data length:(uint16_t)length refcon:(void *)refcon;
- (IOReturn)writeSync:(void *)data length:(uint16_t)length;
- (IOReturn)writeSimple:(void *)data
                 length:(uint16_t)length
                  sleep:(BOOL)sleep
              bytesSent:(uint32_t *)numBytesSent;
- (IOReturn)setSerialParameters:(uint32_t)speed
                       dataBits:(uint8_t)nBits
                         parity:(BluetoothRFCOMMParityType)parity
                       stopBits:(uint8_t)bitStop;
- (IOReturn)sendRemoteLineStatus:(BluetoothRFCOMMLineStatus)lineStatus;
- (IOReturn)setDelegate:(id)delegate;
- (id)delegate;
- (BluetoothRFCOMMChannelID)getChannelID;
- (BOOL)isIncoming;
- (IOBluetoothDevice *)getDevice;
- (IOBluetoothObjectID)getObjectID;
- (IOBluetoothUserNotification *)registerForChannelCloseNotification:(id)observer
                                                            selector:(SEL)inSelector;

@end

@protocol IOBluetoothRFCOMMChannelDelegate
@optional
- (void)rfcommChannelData:(IOBluetoothRFCOMMChannel *)rfcommChannel
                     data:(void *)dataPointer
                   length:(size_t)dataLength;
- (void)rfcommChannelOpenComplete:(IOBluetoothRFCOMMChannel *)rfcommChannel status:(IOReturn)error;
- (void)rfcommChannelClosed:(IOBluetoothRFCOMMChannel *)rfcommChannel;
- (void)rfcommChannelControlSignalsChanged:(IOBluetoothRFCOMMChannel *)rfcommChannel;
- (void)rfcommChannelFlowControlChanged:(IOBluetoothRFCOMMChannel *)rfcommChannel;
- (void)rfcommChannelWriteComplete:(IOBluetoothRFCOMMChannel *)rfcommChannel
                            refcon:(void *)refcon
                            status:(IOReturn)error;
- (void)rfcommChannelWriteComplete:(IOBluetoothRFCOMMChannel *)rfcommChannel
                            refcon:(void *)refcon
                            status:(IOReturn)error
                      bytesWritten:(size_t)length;
- (void)rfcommChannelQueueSpaceAvailable:(IOBluetoothRFCOMMChannel *)rfcommChannel;
@end

#endif /* IOBLUETOOTH_OBJC_RFCOMM_CHANNEL_H */
