/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _CORELOCATION_CLLOCATIONMANAGER_H_
#define _CORELOCATION_CLLOCATIONMANAGER_H_

#import <CoreLocation/CLError.h>
#import <CoreLocation/CLLocation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(int, CLDeviceOrientation) {
    CLDeviceOrientationUnknown = 0,
    CLDeviceOrientationPortrait,
    CLDeviceOrientationPortraitUpsideDown,
    CLDeviceOrientationLandscapeLeft,
    CLDeviceOrientationLandscapeRight,
    CLDeviceOrientationFaceUp,
    CLDeviceOrientationFaceDown
};

typedef NS_ENUM(int, CLAuthorizationStatus) {
    kCLAuthorizationStatusNotDetermined = 0,
    kCLAuthorizationStatusRestricted,
    kCLAuthorizationStatusDenied,
    kCLAuthorizationStatusAuthorizedAlways,
    kCLAuthorizationStatusAuthorizedWhenInUse,
    kCLAuthorizationStatusAuthorized = kCLAuthorizationStatusAuthorizedAlways
};

typedef NS_ENUM(NSInteger, CLAccuracyAuthorization) {
    CLAccuracyAuthorizationFullAccuracy = 0,
    CLAccuracyAuthorizationReducedAccuracy
};

typedef NS_ENUM(NSInteger, CLActivityType) {
    CLActivityTypeOther = 1,
    CLActivityTypeAutomotiveNavigation,
    CLActivityTypeFitness,
    CLActivityTypeOtherNavigation,
    CLActivityTypeAirborne
};

@class CLLocationManager;

@protocol CLLocationManagerDelegate <NSObject>
@optional
- (void)locationManager:(CLLocationManager *)manager
    didUpdateToLocation:(CLLocation *)newLocation
           fromLocation:(CLLocation *)oldLocation;
- (void)locationManager:(CLLocationManager *)manager
     didUpdateLocations:(NSArray<CLLocation *> *)locations;
- (void)locationManager:(CLLocationManager *)manager didFailWithError:(NSError *)error;
- (void)locationManager:(CLLocationManager *)manager
    didChangeAuthorizationStatus:(CLAuthorizationStatus)status;
- (void)locationManagerDidChangeAuthorization:(CLLocationManager *)manager;
- (void)locationManagerDidPauseLocationUpdates:(CLLocationManager *)manager;
- (void)locationManagerDidResumeLocationUpdates:(CLLocationManager *)manager;
@end

CL_EXTERN
@interface CLLocationManager : NSObject {
  @private
    id<CLLocationManagerDelegate> _delegate;
    CLLocationDistance _distanceFilter;
    CLLocationAccuracy _desiredAccuracy;
    CLActivityType _activityType;
    NSString *_purpose;
    BOOL _pausesLocationUpdatesAutomatically;
    BOOL _allowsBackgroundLocationUpdates;
    BOOL _updatingLocation;
    CLLocation *_location;
}

+ (BOOL)locationServicesEnabled;
+ (BOOL)headingAvailable;
+ (BOOL)significantLocationChangeMonitoringAvailable;
+ (BOOL)isMonitoringAvailableForClass:(Class)regionClass;
+ (BOOL)regionMonitoringAvailable;
+ (BOOL)regionMonitoringEnabled;
+ (BOOL)isRangingAvailable;
+ (BOOL)deferredLocationUpdatesAvailable;
+ (CLAuthorizationStatus)authorizationStatus;

@property(nonatomic, readonly) CLAuthorizationStatus authorizationStatus;
@property(nonatomic, readonly) CLAccuracyAuthorization accuracyAuthorization;
@property(nonatomic, readonly, getter=isAuthorizedForWidgetUpdates)
    BOOL authorizedForWidgetUpdates;

@property(assign, nonatomic, nullable) id<CLLocationManagerDelegate> delegate;
@property(readonly, nonatomic) BOOL locationServicesEnabled;
@property(copy, nonatomic, nullable) NSString *purpose;
@property(assign, nonatomic) CLActivityType activityType;
@property(assign, nonatomic) CLLocationDistance distanceFilter;
@property(assign, nonatomic) CLLocationAccuracy desiredAccuracy;
@property(assign, nonatomic) BOOL pausesLocationUpdatesAutomatically;
@property(assign, nonatomic) BOOL allowsBackgroundLocationUpdates;
@property(readonly, nonatomic, copy, nullable) CLLocation *location;
@property(readonly, nonatomic) BOOL headingAvailable;

- (void)requestWhenInUseAuthorization;
- (void)requestAlwaysAuthorization;
- (void)requestTemporaryFullAccuracyAuthorizationWithPurposeKey:(NSString *)purposeKey
                                                     completion:
                                                         (void (^_Nullable)(NSError *_Nullable))
                                                             completion;
- (void)requestTemporaryFullAccuracyAuthorizationWithPurposeKey:(NSString *)purposeKey;

- (void)startUpdatingLocation;
- (void)stopUpdatingLocation;
- (void)requestLocation;

- (void)startUpdatingHeading;
- (void)stopUpdatingHeading;
- (void)dismissHeadingCalibrationDisplay;

- (void)startMonitoringSignificantLocationChanges;
- (void)stopMonitoringSignificantLocationChanges;

- (void)allowDeferredLocationUpdatesUntilTraveled:(CLLocationDistance)distance
                                          timeout:(NSTimeInterval)timeout;
- (void)disallowDeferredLocationUpdates;

@end

NS_ASSUME_NONNULL_END

#endif /* _CORELOCATION_CLLOCATIONMANAGER_H_ */
