/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVCAPTUREDEVICE_H
#define EDEN_AVFOUNDATION_AVCAPTUREDEVICE_H

#import <Foundation/Foundation.h>
#import <AVFoundation/AVMediaFormat.h>

typedef NS_ENUM(NSInteger, AVAuthorizationStatus) {
    AVAuthorizationStatusNotDetermined = 0,
    AVAuthorizationStatusRestricted    = 1,
    AVAuthorizationStatusDenied        = 2,
    AVAuthorizationStatusAuthorized    = 3
};

@interface AVCaptureDevice : NSObject

+ (NSArray *)devices;
+ (NSArray *)devicesWithMediaType:(AVMediaType)mediaType;
+ (AVCaptureDevice *)defaultDeviceWithMediaType:(AVMediaType)mediaType;
+ (AVAuthorizationStatus)authorizationStatusForMediaType:(AVMediaType)mediaType;
+ (void)requestAccessForMediaType:(AVMediaType)mediaType completionHandler:(void (^)(BOOL granted))handler;

@property (nonatomic, readonly) NSString *uniqueID;
@property (nonatomic, readonly) NSString *modelID;
@property (nonatomic, readonly) NSString *localizedName;
@property (nonatomic, readonly, getter=isConnected) BOOL connected;

- (BOOL)hasMediaType:(AVMediaType)mediaType;

@end

#endif /* EDEN_AVFOUNDATION_AVCAPTUREDEVICE_H */
