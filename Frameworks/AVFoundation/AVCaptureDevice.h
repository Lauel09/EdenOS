/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVCAPTUREDEVICE_H
#define EDEN_AVFOUNDATION_AVCAPTUREDEVICE_H

#import <Foundation/Foundation.h>
#import <AVFoundation/AVMediaFormat.h>

typedef NSString *AVCaptureDeviceType;

AVF_EXPORT AVCaptureDeviceType const AVCaptureDeviceTypeBuiltInWideAngleCamera;
AVF_EXPORT AVCaptureDeviceType const AVCaptureDeviceTypeBuiltInMicrophone;
AVF_EXPORT AVCaptureDeviceType const AVCaptureDeviceTypeExternalUnknown;
AVF_EXPORT AVCaptureDeviceType const AVCaptureDeviceTypeExternal;

AVF_EXPORT NSNotificationName const AVCaptureDeviceWasConnectedNotification;
AVF_EXPORT NSNotificationName const AVCaptureDeviceWasDisconnectedNotification;

typedef NS_ENUM(NSInteger, AVAuthorizationStatus) {
    AVAuthorizationStatusNotDetermined = 0,
    AVAuthorizationStatusRestricted    = 1,
    AVAuthorizationStatusDenied        = 2,
    AVAuthorizationStatusAuthorized    = 3
};

typedef NS_ENUM(NSInteger, AVCaptureDevicePosition) {
    AVCaptureDevicePositionUnspecified = 0,
    AVCaptureDevicePositionBack        = 1,
    AVCaptureDevicePositionFront       = 2
};

typedef NS_ENUM(NSInteger, AVCaptureFlashMode) {
    AVCaptureFlashModeOff  = 0,
    AVCaptureFlashModeOn   = 1,
    AVCaptureFlashModeAuto = 2
};

@interface AVCaptureDevice : NSObject

+ (NSArray *)devices;
+ (NSArray *)devicesWithMediaType:(AVMediaType)mediaType;
+ (AVCaptureDevice *)defaultDeviceWithMediaType:(AVMediaType)mediaType;
+ (AVCaptureDevice *)deviceWithUniqueID:(NSString *)deviceUniqueID;
+ (AVCaptureDevice *)defaultDeviceWithDeviceType:(AVCaptureDeviceType)deviceType
                                       mediaType:(AVMediaType)mediaType
                                        position:(AVCaptureDevicePosition)position;
+ (AVAuthorizationStatus)authorizationStatusForMediaType:(AVMediaType)mediaType;
+ (void)requestAccessForMediaType:(AVMediaType)mediaType completionHandler:(void (^)(BOOL granted))handler;

@property (nonatomic, readonly) NSString *uniqueID;
@property (nonatomic, readonly) NSString *modelID;
@property (nonatomic, readonly) NSString *localizedName;
@property (nonatomic, readonly) AVCaptureDeviceType deviceType;
@property (nonatomic, readonly) AVCaptureDevicePosition position;
@property (nonatomic, readonly, getter=isConnected) BOOL connected;

- (BOOL)hasMediaType:(AVMediaType)mediaType;

@end

@interface AVCaptureDeviceDiscoverySession : NSObject

+ (instancetype)discoverySessionWithDeviceTypes:(NSArray *)deviceTypes
                                      mediaType:(AVMediaType)mediaType
                                       position:(AVCaptureDevicePosition)position;

@property (nonatomic, readonly) NSArray *devices;
@property (nonatomic, readonly) NSArray *supportedMultiCamDeviceSets;

@end

#endif /* EDEN_AVFOUNDATION_AVCAPTUREDEVICE_H */
