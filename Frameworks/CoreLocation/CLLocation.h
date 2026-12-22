/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _CORELOCATION_CLLOCATION_H_
#define _CORELOCATION_CLLOCATION_H_

#import <CoreLocation/CLError.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef double CLLocationDegrees;
typedef double CLLocationAccuracy;
typedef double CLLocationSpeed;
typedef double CLLocationSpeedAccuracy;
typedef double CLLocationDirection;
typedef double CLLocationDirectionAccuracy;
typedef double CLLocationDistance;

struct CLLocationCoordinate2D {
    CLLocationDegrees latitude;
    CLLocationDegrees longitude;
};
typedef struct CLLocationCoordinate2D CLLocationCoordinate2D;

CL_EXTERN const CLLocationDistance kCLDistanceFilterNone;

CL_EXTERN const CLLocationAccuracy kCLLocationAccuracyBestForNavigation;
CL_EXTERN const CLLocationAccuracy kCLLocationAccuracyBest;
CL_EXTERN const CLLocationAccuracy kCLLocationAccuracyNearestTenMeters;
CL_EXTERN const CLLocationAccuracy kCLLocationAccuracyHundredMeters;
CL_EXTERN const CLLocationAccuracy kCLLocationAccuracyKilometer;
CL_EXTERN const CLLocationAccuracy kCLLocationAccuracyThreeKilometers;
CL_EXTERN const CLLocationAccuracy kCLLocationAccuracyReduced;

CL_EXTERN const CLLocationDistance CLLocationDistanceMax;
CL_EXTERN const NSTimeInterval CLTimeIntervalMax;

CL_EXTERN const CLLocationCoordinate2D kCLLocationCoordinate2DInvalid;

#ifdef __cplusplus
extern "C" {
#endif

CL_EXTERN BOOL CLLocationCoordinate2DIsValid(CLLocationCoordinate2D coord);
CL_EXTERN CLLocationCoordinate2D CLLocationCoordinate2DMake(CLLocationDegrees latitude,
                                                            CLLocationDegrees longitude);

#ifdef __cplusplus
}
#endif

CL_EXTERN
@interface CLFloor : NSObject <NSCopying, NSSecureCoding> {
  @private
    NSInteger _level;
}

@property(readonly, nonatomic) NSInteger level;

@end

CL_EXTERN
@interface CLLocationSourceInformation : NSObject <NSCopying, NSSecureCoding> {
  @private
    BOOL _isSimulatedBySoftware;
    BOOL _isProducedByAccessory;
}

- (instancetype)initWithSoftwareSimulationState:(BOOL)isSoftware
                      andExternalAccessoryState:(BOOL)isAccessory;

@property(readonly, nonatomic) BOOL isSimulatedBySoftware;
@property(readonly, nonatomic) BOOL isProducedByAccessory;

@end

CL_EXTERN
@interface CLLocation : NSObject <NSCopying, NSSecureCoding> {
  @private
    CLLocationCoordinate2D _coordinate;
    CLLocationDistance _altitude;
    CLLocationDistance _ellipsoidalAltitude;
    CLLocationAccuracy _horizontalAccuracy;
    CLLocationAccuracy _verticalAccuracy;
    CLLocationDirection _course;
    CLLocationDirectionAccuracy _courseAccuracy;
    CLLocationSpeed _speed;
    CLLocationSpeedAccuracy _speedAccuracy;
    NSDate *_timestamp;
    CLFloor *_floor;
    CLLocationSourceInformation *_sourceInformation;
}

- (instancetype)initWithLatitude:(CLLocationDegrees)latitude
                       longitude:(CLLocationDegrees)longitude;

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                          altitude:(CLLocationDistance)altitude
                horizontalAccuracy:(CLLocationAccuracy)hAccuracy
                  verticalAccuracy:(CLLocationAccuracy)vAccuracy
                         timestamp:(NSDate *)timestamp;

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                          altitude:(CLLocationDistance)altitude
                horizontalAccuracy:(CLLocationAccuracy)hAccuracy
                  verticalAccuracy:(CLLocationAccuracy)vAccuracy
                            course:(CLLocationDirection)course
                             speed:(CLLocationSpeed)speed
                         timestamp:(NSDate *)timestamp;

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                          altitude:(CLLocationDistance)altitude
                horizontalAccuracy:(CLLocationAccuracy)hAccuracy
                  verticalAccuracy:(CLLocationAccuracy)vAccuracy
                            course:(CLLocationDirection)course
                    courseAccuracy:(CLLocationDirectionAccuracy)courseAccuracy
                             speed:(CLLocationSpeed)speed
                     speedAccuracy:(CLLocationSpeedAccuracy)speedAccuracy
                         timestamp:(NSDate *)timestamp;

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                          altitude:(CLLocationDistance)altitude
                horizontalAccuracy:(CLLocationAccuracy)hAccuracy
                  verticalAccuracy:(CLLocationAccuracy)vAccuracy
                            course:(CLLocationDirection)course
                    courseAccuracy:(CLLocationDirectionAccuracy)courseAccuracy
                             speed:(CLLocationSpeed)speed
                     speedAccuracy:(CLLocationSpeedAccuracy)speedAccuracy
                         timestamp:(NSDate *)timestamp
                        sourceInfo:(nullable CLLocationSourceInformation *)sourceInfo;

@property(readonly, nonatomic) CLLocationCoordinate2D coordinate;
@property(readonly, nonatomic) CLLocationDistance altitude;
@property(readonly, nonatomic) CLLocationDistance ellipsoidalAltitude;
@property(readonly, nonatomic) CLLocationAccuracy horizontalAccuracy;
@property(readonly, nonatomic) CLLocationAccuracy verticalAccuracy;
@property(readonly, nonatomic) CLLocationDirection course;
@property(readonly, nonatomic) CLLocationDirectionAccuracy courseAccuracy;
@property(readonly, nonatomic) CLLocationSpeed speed;
@property(readonly, nonatomic) CLLocationSpeedAccuracy speedAccuracy;
@property(readonly, nonatomic, copy) NSDate *timestamp;
@property(readonly, nonatomic, copy, nullable) CLFloor *floor;
@property(readonly, nonatomic, nullable) CLLocationSourceInformation *sourceInformation;

- (CLLocationDistance)getDistanceFrom:(const CLLocation *)location;
- (CLLocationDistance)distanceFromLocation:(const CLLocation *)location;

@end

NS_ASSUME_NONNULL_END

#endif /* _CORELOCATION_CLLOCATION_H_ */
