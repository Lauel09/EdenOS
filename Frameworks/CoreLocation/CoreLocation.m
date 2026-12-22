/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreLocation/CoreLocation.h>
#import <dispatch/dispatch.h>
#import <float.h>
#import <math.h>

NSString *const kCLErrorDomain = @"kCLErrorDomain";
NSString *const kCLErrorUserInfoAlternateRegionKey = @"kCLErrorUserInfoAlternateRegionKey";

const CLLocationDistance kCLDistanceFilterNone = -1.0;

const CLLocationAccuracy kCLLocationAccuracyBestForNavigation = -2.0;
const CLLocationAccuracy kCLLocationAccuracyBest = -1.0;
const CLLocationAccuracy kCLLocationAccuracyNearestTenMeters = 10.0;
const CLLocationAccuracy kCLLocationAccuracyHundredMeters = 100.0;
const CLLocationAccuracy kCLLocationAccuracyKilometer = 1000.0;
const CLLocationAccuracy kCLLocationAccuracyThreeKilometers = 3000.0;
const CLLocationAccuracy kCLLocationAccuracyReduced = 6380000.0;

const CLLocationDistance CLLocationDistanceMax = DBL_MAX;
const NSTimeInterval CLTimeIntervalMax = DBL_MAX;

const CLLocationCoordinate2D kCLLocationCoordinate2DInvalid = { -180.0, -180.0 };

BOOL CLLocationCoordinate2DIsValid(CLLocationCoordinate2D coord) {
    if (!isfinite(coord.latitude) || !isfinite(coord.longitude)) {
        return NO;
    }
    return coord.latitude >= -90.0 && coord.latitude <= 90.0 && coord.longitude >= -180.0 &&
           coord.longitude <= 180.0;
}

CLLocationCoordinate2D CLLocationCoordinate2DMake(CLLocationDegrees latitude,
                                                  CLLocationDegrees longitude) {
    CLLocationCoordinate2D coord;
    coord.latitude = latitude;
    coord.longitude = longitude;
    return coord;
}

/* WGS-84 ellipsoid inverse geodesic distance (Vincenty's formula, meters). */
static CLLocationDistance cl_wgs84_distance(CLLocationCoordinate2D a, CLLocationCoordinate2D b) {
    if (!CLLocationCoordinate2DIsValid(a) || !CLLocationCoordinate2DIsValid(b)) {
        return -1.0;
    }

    const double deg_to_rad = M_PI / 180.0;
    const double major_axis = 6378137.0;
    const double flattening = 1.0 / 298.257223563;
    const double minor_axis = major_axis * (1.0 - flattening);

    double lat1 = a.latitude * deg_to_rad;
    double lat2 = b.latitude * deg_to_rad;
    double dlon = (b.longitude - a.longitude) * deg_to_rad;

    if (lat1 == lat2 && dlon == 0.0) {
        return 0.0;
    }

    double u1 = atan((1.0 - flattening) * tan(lat1));
    double u2 = atan((1.0 - flattening) * tan(lat2));
    double sin_u1 = sin(u1);
    double cos_u1 = cos(u1);
    double sin_u2 = sin(u2);
    double cos_u2 = cos(u2);

    double lambda = dlon;
    double sin_sigma = 0.0;
    double cos_sigma = 0.0;
    double sigma = 0.0;
    double cos_sq_alpha = 0.0;
    double cos_2sigma_m = 0.0;

    int iter;
    for (iter = 0; iter < 200; iter++) {
        double sin_lambda = sin(lambda);
        double cos_lambda = cos(lambda);
        double t1 = cos_u2 * sin_lambda;
        double t2 = cos_u1 * sin_u2 - sin_u1 * cos_u2 * cos_lambda;
        sin_sigma = sqrt(t1 * t1 + t2 * t2);
        if (sin_sigma == 0.0) {
            return 0.0;
        }
        cos_sigma = sin_u1 * sin_u2 + cos_u1 * cos_u2 * cos_lambda;
        sigma = atan2(sin_sigma, cos_sigma);

        double sin_alpha = (cos_u1 * cos_u2 * sin_lambda) / sin_sigma;
        cos_sq_alpha = 1.0 - sin_alpha * sin_alpha;
        if (cos_sq_alpha != 0.0) {
            cos_2sigma_m = cos_sigma - (2.0 * sin_u1 * sin_u2) / cos_sq_alpha;
        } else {
            cos_2sigma_m = 0.0;
        }

        double c_val = (flattening / 16.0) * cos_sq_alpha *
                       (4.0 + flattening * (4.0 - 3.0 * cos_sq_alpha));
        double lambda_prev = lambda;
        lambda = dlon + (1.0 - c_val) * flattening * sin_alpha *
                            (sigma + c_val * sin_sigma *
                                         (cos_2sigma_m +
                                          c_val * cos_sigma *
                                              (-1.0 + 2.0 * cos_2sigma_m * cos_2sigma_m)));
        if (fabs(lambda - lambda_prev) < 1e-12) {
            break;
        }
    }

    /* Fall back to spherical great-circle for nearly antipodal points. */
    if (iter == 200) {
        double dlat = lat2 - lat1;
        double s_lat = sin(dlat * 0.5);
        double s_lon = sin(dlon * 0.5);
        double h = s_lat * s_lat + cos(lat1) * cos(lat2) * s_lon * s_lon;
        if (h > 1.0) {
            h = 1.0;
        }
        return 2.0 * 6371008.7714 * asin(sqrt(h));
    }

    double u_sq = cos_sq_alpha * ((major_axis * major_axis - minor_axis * minor_axis) /
                                  (minor_axis * minor_axis));
    double coeff_a =
        1.0 + (u_sq / 16384.0) * (4096.0 + u_sq * (-768.0 + u_sq * (320.0 - 175.0 * u_sq)));
    double coeff_b =
        (u_sq / 1024.0) * (256.0 + u_sq * (-128.0 + u_sq * (74.0 - 47.0 * u_sq)));
    double delta_sigma =
        coeff_b * sin_sigma *
        (cos_2sigma_m +
         (coeff_b / 4.0) *
             (cos_sigma * (-1.0 + 2.0 * cos_2sigma_m * cos_2sigma_m) -
              (coeff_b / 6.0) * cos_2sigma_m * (-3.0 + 4.0 * sin_sigma * sin_sigma) *
                  (-3.0 + 4.0 * cos_2sigma_m * cos_2sigma_m)));

    return minor_axis * coeff_a * (sigma - delta_sigma);
}

@implementation CLFloor

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _level = 0;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil) {
        _level = [coder decodeIntegerForKey:@"kCLFloorLevel"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:_level forKey:@"kCLFloorLevel"];
}

- (id)copyWithZone:(NSZone *)zone {
    CLFloor *copy = [[[self class] allocWithZone:zone] init];
    if (copy != nil) {
        copy->_level = _level;
    }
    return copy;
}

- (NSInteger)level {
    return _level;
}

@end

@implementation CLLocationSourceInformation

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)initWithSoftwareSimulationState:(BOOL)isSoftware
                      andExternalAccessoryState:(BOOL)isAccessory {
    self = [super init];
    if (self != nil) {
        _isSimulatedBySoftware = isSoftware;
        _isProducedByAccessory = isAccessory;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    return [self initWithSoftwareSimulationState:[coder decodeBoolForKey:@"kCLSourceSimulated"]
                       andExternalAccessoryState:[coder decodeBoolForKey:@"kCLSourceAccessory"]];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeBool:_isSimulatedBySoftware forKey:@"kCLSourceSimulated"];
    [coder encodeBool:_isProducedByAccessory forKey:@"kCLSourceAccessory"];
}

- (id)copyWithZone:(NSZone *)zone {
    return [[[self class] allocWithZone:zone]
        initWithSoftwareSimulationState:_isSimulatedBySoftware
              andExternalAccessoryState:_isProducedByAccessory];
}

- (BOOL)isSimulatedBySoftware {
    return _isSimulatedBySoftware;
}

- (BOOL)isProducedByAccessory {
    return _isProducedByAccessory;
}

@end

@implementation CLLocation

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    return [self initWithLatitude:0.0 longitude:0.0];
}

- (instancetype)initWithLatitude:(CLLocationDegrees)latitude
                       longitude:(CLLocationDegrees)longitude {
    return [self initWithCoordinate:CLLocationCoordinate2DMake(latitude, longitude)
                           altitude:0.0
                 horizontalAccuracy:0.0
                   verticalAccuracy:-1.0
                             course:-1.0
                     courseAccuracy:-1.0
                              speed:-1.0
                      speedAccuracy:-1.0
                          timestamp:[NSDate date]
                         sourceInfo:nil];
}

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                          altitude:(CLLocationDistance)altitude
                horizontalAccuracy:(CLLocationAccuracy)hAccuracy
                  verticalAccuracy:(CLLocationAccuracy)vAccuracy
                         timestamp:(NSDate *)timestamp {
    return [self initWithCoordinate:coordinate
                           altitude:altitude
                 horizontalAccuracy:hAccuracy
                   verticalAccuracy:vAccuracy
                             course:-1.0
                     courseAccuracy:-1.0
                              speed:-1.0
                      speedAccuracy:-1.0
                          timestamp:timestamp
                         sourceInfo:nil];
}

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                          altitude:(CLLocationDistance)altitude
                horizontalAccuracy:(CLLocationAccuracy)hAccuracy
                  verticalAccuracy:(CLLocationAccuracy)vAccuracy
                            course:(CLLocationDirection)course
                             speed:(CLLocationSpeed)speed
                         timestamp:(NSDate *)timestamp {
    return [self initWithCoordinate:coordinate
                           altitude:altitude
                 horizontalAccuracy:hAccuracy
                   verticalAccuracy:vAccuracy
                             course:course
                     courseAccuracy:-1.0
                              speed:speed
                      speedAccuracy:-1.0
                          timestamp:timestamp
                         sourceInfo:nil];
}

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                          altitude:(CLLocationDistance)altitude
                horizontalAccuracy:(CLLocationAccuracy)hAccuracy
                  verticalAccuracy:(CLLocationAccuracy)vAccuracy
                            course:(CLLocationDirection)course
                    courseAccuracy:(CLLocationDirectionAccuracy)courseAccuracy
                             speed:(CLLocationSpeed)speed
                     speedAccuracy:(CLLocationSpeedAccuracy)speedAccuracy
                         timestamp:(NSDate *)timestamp {
    return [self initWithCoordinate:coordinate
                           altitude:altitude
                 horizontalAccuracy:hAccuracy
                   verticalAccuracy:vAccuracy
                             course:course
                     courseAccuracy:courseAccuracy
                              speed:speed
                      speedAccuracy:speedAccuracy
                          timestamp:timestamp
                         sourceInfo:nil];
}

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                          altitude:(CLLocationDistance)altitude
                horizontalAccuracy:(CLLocationAccuracy)hAccuracy
                  verticalAccuracy:(CLLocationAccuracy)vAccuracy
                            course:(CLLocationDirection)course
                    courseAccuracy:(CLLocationDirectionAccuracy)courseAccuracy
                             speed:(CLLocationSpeed)speed
                     speedAccuracy:(CLLocationSpeedAccuracy)speedAccuracy
                         timestamp:(NSDate *)timestamp
                        sourceInfo:(CLLocationSourceInformation *)sourceInfo {
    self = [super init];
    if (self != nil) {
        _coordinate = coordinate;
        _altitude = altitude;
        _ellipsoidalAltitude = altitude;
        _horizontalAccuracy = hAccuracy;
        _verticalAccuracy = vAccuracy;
        _course = course;
        _courseAccuracy = courseAccuracy;
        _speed = speed;
        _speedAccuracy = speedAccuracy;
        _timestamp = timestamp != nil ? [timestamp copy] : [[NSDate alloc] init];
        _floor = nil;
        _sourceInformation = [sourceInfo copy];
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    CLLocationDegrees lat = [coder decodeDoubleForKey:@"kCLLocationCodingKeyCoordinateLatitude"];
    CLLocationDegrees lon = [coder decodeDoubleForKey:@"kCLLocationCodingKeyCoordinateLongitude"];
    CLLocationDistance alt = [coder decodeDoubleForKey:@"kCLLocationCodingKeyAltitude"];
    CLLocationAccuracy hAcc = [coder decodeDoubleForKey:@"kCLLocationCodingKeyHorizontalAccuracy"];
    CLLocationAccuracy vAcc = [coder decodeDoubleForKey:@"kCLLocationCodingKeyVerticalAccuracy"];
    CLLocationDirection course = [coder decodeDoubleForKey:@"kCLLocationCodingKeyCourse"];
    CLLocationDirectionAccuracy courseAcc =
        [coder decodeDoubleForKey:@"kCLLocationCodingKeyCourseAccuracy"];
    CLLocationSpeed speed = [coder decodeDoubleForKey:@"kCLLocationCodingKeySpeed"];
    CLLocationSpeedAccuracy speedAcc =
        [coder decodeDoubleForKey:@"kCLLocationCodingKeySpeedAccuracy"];
    NSDate *ts = [coder decodeObjectOfClass:[NSDate class] forKey:@"kCLLocationCodingKeyTimestamp"];
    CLLocationSourceInformation *src =
        [coder decodeObjectOfClass:[CLLocationSourceInformation class]
                            forKey:@"kCLLocationCodingKeySourceInfo"];
    return [self initWithCoordinate:CLLocationCoordinate2DMake(lat, lon)
                           altitude:alt
                 horizontalAccuracy:hAcc
                   verticalAccuracy:vAcc
                             course:course
                     courseAccuracy:courseAcc
                              speed:speed
                      speedAccuracy:speedAcc
                          timestamp:ts != nil ? ts : [NSDate date]
                         sourceInfo:src];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeDouble:_coordinate.latitude forKey:@"kCLLocationCodingKeyCoordinateLatitude"];
    [coder encodeDouble:_coordinate.longitude forKey:@"kCLLocationCodingKeyCoordinateLongitude"];
    [coder encodeDouble:_altitude forKey:@"kCLLocationCodingKeyAltitude"];
    [coder encodeDouble:_horizontalAccuracy forKey:@"kCLLocationCodingKeyHorizontalAccuracy"];
    [coder encodeDouble:_verticalAccuracy forKey:@"kCLLocationCodingKeyVerticalAccuracy"];
    [coder encodeDouble:_course forKey:@"kCLLocationCodingKeyCourse"];
    [coder encodeDouble:_courseAccuracy forKey:@"kCLLocationCodingKeyCourseAccuracy"];
    [coder encodeDouble:_speed forKey:@"kCLLocationCodingKeySpeed"];
    [coder encodeDouble:_speedAccuracy forKey:@"kCLLocationCodingKeySpeedAccuracy"];
    [coder encodeObject:_timestamp forKey:@"kCLLocationCodingKeyTimestamp"];
    if (_sourceInformation != nil) {
        [coder encodeObject:_sourceInformation forKey:@"kCLLocationCodingKeySourceInfo"];
    }
}

- (void)dealloc {
    [_timestamp release];
    [_floor release];
    [_sourceInformation release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    CLLocation *copy = [[[self class] allocWithZone:zone] initWithCoordinate:_coordinate
                                                                    altitude:_altitude
                                                          horizontalAccuracy:_horizontalAccuracy
                                                            verticalAccuracy:_verticalAccuracy
                                                                      course:_course
                                                              courseAccuracy:_courseAccuracy
                                                                       speed:_speed
                                                               speedAccuracy:_speedAccuracy
                                                                   timestamp:_timestamp
                                                                  sourceInfo:_sourceInformation];
    if (copy != nil) {
        copy->_ellipsoidalAltitude = _ellipsoidalAltitude;
        copy->_floor = [_floor copyWithZone:zone];
    }
    return copy;
}

- (CLLocationCoordinate2D)coordinate {
    return _coordinate;
}

- (CLLocationDistance)altitude {
    return _altitude;
}

- (CLLocationDistance)ellipsoidalAltitude {
    return _ellipsoidalAltitude;
}

- (CLLocationAccuracy)horizontalAccuracy {
    return _horizontalAccuracy;
}

- (CLLocationAccuracy)verticalAccuracy {
    return _verticalAccuracy;
}

- (CLLocationDirection)course {
    return _course;
}

- (CLLocationDirectionAccuracy)courseAccuracy {
    return _courseAccuracy;
}

- (CLLocationSpeed)speed {
    return _speed;
}

- (CLLocationSpeedAccuracy)speedAccuracy {
    return _speedAccuracy;
}

- (NSDate *)timestamp {
    return _timestamp;
}

- (CLFloor *)floor {
    return _floor;
}

- (CLLocationSourceInformation *)sourceInformation {
    return _sourceInformation;
}

- (CLLocationDistance)getDistanceFrom:(const CLLocation *)location {
    return [self distanceFromLocation:location];
}

- (CLLocationDistance)distanceFromLocation:(const CLLocation *)location {
    if (location == nil) {
        return -1.0;
    }
    return cl_wgs84_distance(_coordinate, location.coordinate);
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<%+.8f,%+.8f> +/- %.2fm (speed %.2f mps / course %.2f) @ %@",
                                      _coordinate.latitude, _coordinate.longitude,
                                      _horizontalAccuracy, _speed, _course, _timestamp];
}

@end

@implementation CLLocationManager

/* Privacy-first default on EdenOS: Location Services are strictly OFF by default
 * with zero network or phone-home activity. */
+ (BOOL)locationServicesEnabled {
    return NO;
}

+ (BOOL)headingAvailable {
    return NO;
}

+ (BOOL)significantLocationChangeMonitoringAvailable {
    return NO;
}

+ (BOOL)isMonitoringAvailableForClass:(Class)regionClass {
    (void)regionClass;
    return NO;
}

+ (BOOL)regionMonitoringAvailable {
    return NO;
}

+ (BOOL)regionMonitoringEnabled {
    return NO;
}

+ (BOOL)isRangingAvailable {
    return NO;
}

+ (BOOL)deferredLocationUpdatesAvailable {
    return NO;
}

+ (CLAuthorizationStatus)authorizationStatus {
    return kCLAuthorizationStatusDenied;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _delegate = nil;
        _distanceFilter = kCLDistanceFilterNone;
        _desiredAccuracy = kCLLocationAccuracyBest;
        _activityType = CLActivityTypeOther;
        _purpose = nil;
        _pausesLocationUpdatesAutomatically = YES;
        _allowsBackgroundLocationUpdates = NO;
        _updatingLocation = NO;
        _location = nil;
    }
    return self;
}

- (void)dealloc {
    [_purpose release];
    [_location release];
    [super dealloc];
}

- (CLAuthorizationStatus)authorizationStatus {
    return [[self class] authorizationStatus];
}

- (CLAccuracyAuthorization)accuracyAuthorization {
    return CLAccuracyAuthorizationReducedAccuracy;
}

- (BOOL)isAuthorizedForWidgetUpdates {
    return NO;
}

- (id<CLLocationManagerDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<CLLocationManagerDelegate>)delegate {
    _delegate = delegate;
}

- (BOOL)locationServicesEnabled {
    return [[self class] locationServicesEnabled];
}

- (NSString *)purpose {
    return _purpose;
}

- (void)setPurpose:(NSString *)purpose {
    if (_purpose != purpose) {
        [_purpose release];
        _purpose = [purpose copy];
    }
}

- (CLActivityType)activityType {
    return _activityType;
}

- (void)setActivityType:(CLActivityType)activityType {
    _activityType = activityType;
}

- (CLLocationDistance)distanceFilter {
    return _distanceFilter;
}

- (void)setDistanceFilter:(CLLocationDistance)distanceFilter {
    _distanceFilter = distanceFilter;
}

- (CLLocationAccuracy)desiredAccuracy {
    return _desiredAccuracy;
}

- (void)setDesiredAccuracy:(CLLocationAccuracy)desiredAccuracy {
    _desiredAccuracy = desiredAccuracy;
}

- (BOOL)pausesLocationUpdatesAutomatically {
    return _pausesLocationUpdatesAutomatically;
}

- (void)setPausesLocationUpdatesAutomatically:(BOOL)pauses {
    _pausesLocationUpdatesAutomatically = pauses;
}

- (BOOL)allowsBackgroundLocationUpdates {
    return _allowsBackgroundLocationUpdates;
}

- (void)setAllowsBackgroundLocationUpdates:(BOOL)allows {
    _allowsBackgroundLocationUpdates = allows;
}

- (CLLocation *)location {
    return _location;
}

- (BOOL)headingAvailable {
    return [[self class] headingAvailable];
}

- (void)_deliverDeniedError {
    id<CLLocationManagerDelegate> del = _delegate;
    if (del == nil) {
        return;
    }
    [self retain];
    dispatch_async(dispatch_get_main_queue(), ^{
        id<CLLocationManagerDelegate> current = self->_delegate;
        if (current != nil &&
            [current respondsToSelector:@selector(locationManager:didFailWithError:)]) {
            NSError *err = [NSError errorWithDomain:kCLErrorDomain
                                               code:kCLErrorDenied
                                           userInfo:nil];
            [current locationManager:self didFailWithError:err];
        }
        [self release];
    });
}

- (void)_notifyAuthorizationStatus {
    id<CLLocationManagerDelegate> del = _delegate;
    if (del == nil) {
        return;
    }
    [self retain];
    dispatch_async(dispatch_get_main_queue(), ^{
        id<CLLocationManagerDelegate> current = self->_delegate;
        if (current != nil) {
            if ([current respondsToSelector:@selector(locationManagerDidChangeAuthorization:)]) {
                [current locationManagerDidChangeAuthorization:self];
            }
            if ([current
                    respondsToSelector:@selector(locationManager:didChangeAuthorizationStatus:)]) {
                [current locationManager:self
                    didChangeAuthorizationStatus:[self authorizationStatus]];
            }
        }
        [self release];
    });
}

- (void)requestWhenInUseAuthorization {
    [self _notifyAuthorizationStatus];
}

- (void)requestAlwaysAuthorization {
    [self _notifyAuthorizationStatus];
}

- (void)requestTemporaryFullAccuracyAuthorizationWithPurposeKey:(NSString *)purposeKey
                                                     completion:
                                                         (void (^)(NSError *))completion {
    (void)purposeKey;
    if (completion != nil) {
        void (^copiedCompletion)(NSError *) = [completion copy];
        dispatch_async(dispatch_get_main_queue(), ^{
            NSError *err = [NSError errorWithDomain:kCLErrorDomain
                                               code:kCLErrorDenied
                                           userInfo:nil];
            copiedCompletion(err);
            [copiedCompletion release];
        });
    }
}

- (void)requestTemporaryFullAccuracyAuthorizationWithPurposeKey:(NSString *)purposeKey {
    [self requestTemporaryFullAccuracyAuthorizationWithPurposeKey:purposeKey completion:nil];
}

- (void)startUpdatingLocation {
    _updatingLocation = YES;
    if (![[self class] locationServicesEnabled]) {
        _updatingLocation = NO;
        [self _deliverDeniedError];
    }
}

- (void)stopUpdatingLocation {
    _updatingLocation = NO;
}

- (void)requestLocation {
    if (![[self class] locationServicesEnabled]) {
        [self _deliverDeniedError];
    }
}

- (void)startUpdatingHeading {
    id<CLLocationManagerDelegate> del = _delegate;
    if (del != nil && [del respondsToSelector:@selector(locationManager:didFailWithError:)]) {
        [self retain];
        dispatch_async(dispatch_get_main_queue(), ^{
            id<CLLocationManagerDelegate> current = self->_delegate;
            if (current != nil &&
                [current respondsToSelector:@selector(locationManager:didFailWithError:)]) {
                NSError *err = [NSError errorWithDomain:kCLErrorDomain
                                                   code:kCLErrorHeadingFailure
                                               userInfo:nil];
                [current locationManager:self didFailWithError:err];
            }
            [self release];
        });
    }
}

- (void)stopUpdatingHeading {
}

- (void)dismissHeadingCalibrationDisplay {
}

- (void)startMonitoringSignificantLocationChanges {
    if (![[self class] locationServicesEnabled]) {
        [self _deliverDeniedError];
    }
}

- (void)stopMonitoringSignificantLocationChanges {
}

- (void)allowDeferredLocationUpdatesUntilTraveled:(CLLocationDistance)distance
                                          timeout:(NSTimeInterval)timeout {
    (void)distance;
    (void)timeout;
}

- (void)disallowDeferredLocationUpdates {
}

@end
