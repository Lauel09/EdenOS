/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_str(const char *key, NSString *actual, const char *expected) {
    const char *val = actual ? [actual UTF8String] : "(null)";
    g_checks++;
    printf("CHECK %s: %s\n", key, val);
    if (actual == nil || strcmp(val, expected) != 0) {
        g_fails++;
    }
}

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        g_fails++;
    }
}

static void check_double(const char *key, double actual, double expected, double tol) {
    int ok = isfinite(actual) && fabs(actual - expected) <= tol;
    g_checks++;
    printf("CHECK %s: %d\n", key, ok);
    if (!ok) {
        g_fails++;
    }
}

@interface CLParityDelegate : NSObject <CLLocationManagerDelegate>
@end

@implementation CLParityDelegate
@end

int main(void) {
    @autoreleasepool {
        /* 1. Error domain & accuracy/distance constants */
        check_str("const.kCLErrorDomain", kCLErrorDomain, "kCLErrorDomain");
        check_double("const.kCLDistanceFilterNone", kCLDistanceFilterNone, -1.0, 1e-9);
        check_double("const.kCLLocationAccuracyBestForNavigation",
                     kCLLocationAccuracyBestForNavigation, -2.0, 1e-9);
        check_double("const.kCLLocationAccuracyBest", kCLLocationAccuracyBest, -1.0, 1e-9);
        check_double("const.kCLLocationAccuracyNearestTenMeters",
                     kCLLocationAccuracyNearestTenMeters, 10.0, 1e-9);
        check_double("const.kCLLocationAccuracyHundredMeters", kCLLocationAccuracyHundredMeters,
                     100.0, 1e-9);
        check_double("const.kCLLocationAccuracyKilometer", kCLLocationAccuracyKilometer, 1000.0,
                     1e-9);
        check_double("const.kCLLocationAccuracyThreeKilometers", kCLLocationAccuracyThreeKilometers,
                     3000.0, 1e-9);
        check_double("const.kCLLocationAccuracyReduced", kCLLocationAccuracyReduced, 6380000.0,
                     1e-9);
        check_double("const.kCLLocationCoordinate2DInvalid.lat",
                     kCLLocationCoordinate2DInvalid.latitude, -180.0, 1e-9);
        check_double("const.kCLLocationCoordinate2DInvalid.lon",
                     kCLLocationCoordinate2DInvalid.longitude, -180.0, 1e-9);

        /* 2. Enums */
        check_int("enum.kCLErrorLocationUnknown", (long)kCLErrorLocationUnknown, 0);
        check_int("enum.kCLErrorDenied", (long)kCLErrorDenied, 1);
        check_int("enum.kCLErrorNetwork", (long)kCLErrorNetwork, 2);
        check_int("enum.kCLErrorHeadingFailure", (long)kCLErrorHeadingFailure, 3);
        check_int("enum.kCLAuthorizationStatusNotDetermined",
                  (long)kCLAuthorizationStatusNotDetermined, 0);
        check_int("enum.kCLAuthorizationStatusRestricted", (long)kCLAuthorizationStatusRestricted,
                  1);
        check_int("enum.kCLAuthorizationStatusDenied", (long)kCLAuthorizationStatusDenied, 2);
        check_int("enum.kCLAuthorizationStatusAuthorizedAlways",
                  (long)kCLAuthorizationStatusAuthorizedAlways, 3);
        check_int("enum.CLActivityTypeOther", (long)CLActivityTypeOther, 1);

        /* 3. Coordinate helper functions */
        CLLocationCoordinate2D sf = CLLocationCoordinate2DMake(37.7749, -122.4194);
        check_double("coord.make.lat", sf.latitude, 37.7749, 1e-9);
        check_double("coord.make.lon", sf.longitude, -122.4194, 1e-9);
        check_int("coord.valid.origin",
                  CLLocationCoordinate2DIsValid(CLLocationCoordinate2DMake(0, 0)) ? 1 : 0, 1);
        check_int("coord.valid.max",
                  CLLocationCoordinate2DIsValid(CLLocationCoordinate2DMake(90.0, 180.0)) ? 1 : 0,
                  1);
        check_int("coord.valid.min",
                  CLLocationCoordinate2DIsValid(CLLocationCoordinate2DMake(-90.0, -180.0)) ? 1 : 0,
                  1);
        check_int("coord.invalid.lat_hi",
                  CLLocationCoordinate2DIsValid(CLLocationCoordinate2DMake(90.001, 0.0)) ? 1 : 0,
                  0);
        check_int("coord.invalid.lon_hi",
                  CLLocationCoordinate2DIsValid(CLLocationCoordinate2DMake(0.0, 180.001)) ? 1 : 0,
                  0);
        check_int("coord.invalid.nan",
                  CLLocationCoordinate2DIsValid(CLLocationCoordinate2DMake(NAN, 0.0)) ? 1 : 0, 0);
        check_int("coord.invalid.inf",
                  CLLocationCoordinate2DIsValid(CLLocationCoordinate2DMake(INFINITY, 0.0)) ? 1 : 0,
                  0);
        check_int("coord.invalid.const",
                  CLLocationCoordinate2DIsValid(kCLLocationCoordinate2DInvalid) ? 1 : 0, 0);

        /* 4. Class resolution */
        check_int("class.CLLocation", NSClassFromString(@"CLLocation") != Nil, 1);
        check_int("class.CLLocationManager", NSClassFromString(@"CLLocationManager") != Nil, 1);

        /* 5. CLLocation initializers, properties, copy & distance */
        CLLocation *locSF = [[CLLocation alloc] initWithLatitude:37.7749 longitude:-122.4194];
        check_int("loc.sf.nonnull", locSF != nil, 1);
        check_double("loc.sf.lat", locSF.coordinate.latitude, 37.7749, 1e-9);
        check_double("loc.sf.lon", locSF.coordinate.longitude, -122.4194, 1e-9);
        check_double("loc.sf.alt", locSF.altitude, 0.0, 1e-9);
        check_double("loc.sf.hAcc", locSF.horizontalAccuracy, 0.0, 1e-9);
        check_double("loc.sf.vAcc", locSF.verticalAccuracy, -1.0, 1e-9);
        check_double("loc.sf.course", locSF.course, -1.0, 1e-9);
        check_double("loc.sf.speed", locSF.speed, -1.0, 1e-9);
        check_int("loc.sf.timestamp", locSF.timestamp != nil, 1);

        NSDate *ts = [NSDate dateWithTimeIntervalSince1970:1700000000.0];
        CLLocation *locFull =
            [[CLLocation alloc] initWithCoordinate:CLLocationCoordinate2DMake(34.0522, -118.2437)
                                          altitude:89.5
                                horizontalAccuracy:5.0
                                  verticalAccuracy:3.0
                                            course:180.0
                                             speed:12.5
                                         timestamp:ts];
        check_int("loc.full.nonnull", locFull != nil, 1);
        check_double("loc.full.lat", locFull.coordinate.latitude, 34.0522, 1e-9);
        check_double("loc.full.lon", locFull.coordinate.longitude, -118.2437, 1e-9);
        check_double("loc.full.alt", locFull.altitude, 89.5, 1e-9);
        check_double("loc.full.hAcc", locFull.horizontalAccuracy, 5.0, 1e-9);
        check_double("loc.full.vAcc", locFull.verticalAccuracy, 3.0, 1e-9);
        check_double("loc.full.course", locFull.course, 180.0, 1e-9);
        check_double("loc.full.speed", locFull.speed, 12.5, 1e-9);
        check_double("loc.full.ts", [locFull.timestamp timeIntervalSince1970], 1700000000.0, 1e-6);

        CLLocation *locCopy = [locFull copy];
        check_int("loc.copy.nonnull", locCopy != nil, 1);
        check_double("loc.copy.alt", locCopy.altitude, 89.5, 1e-9);

        CLLocationDistance distSelf = [locSF distanceFromLocation:locSF];
        check_double("loc.dist.self", distSelf, 0.0, 1e-6);

        CLLocationDistance distSFLA = [locSF distanceFromLocation:locFull];
        CLLocationDistance distLASF = [locFull distanceFromLocation:locSF];
        check_double("loc.dist.sf_la", distSFLA, 559042.33, 5.0);
        check_double("loc.dist.symmetry", distSFLA - distLASF, 0.0, 1e-3);

        /* 6. CLLocationManager instantiation, defaults, properties & selectors */
        CLLocationManager *mgr = [[CLLocationManager alloc] init];
        check_int("mgr.nonnull", mgr != nil, 1);
        check_double("mgr.default.desiredAccuracy", mgr.desiredAccuracy, kCLLocationAccuracyBest,
                     1e-9);
        check_double("mgr.default.distanceFilter", mgr.distanceFilter, kCLDistanceFilterNone, 1e-9);
        check_int("mgr.default.activityType", (long)mgr.activityType, (long)CLActivityTypeOther);
        check_int("mgr.default.location.nil", mgr.location == nil, 1);
        check_int("mgr.default.delegate.nil", mgr.delegate == nil, 1);

        CLParityDelegate *del = [[CLParityDelegate alloc] init];
        mgr.delegate = del;
        mgr.desiredAccuracy = kCLLocationAccuracyHundredMeters;
        mgr.distanceFilter = 50.0;
        check_int("mgr.delegate.set", mgr.delegate == del, 1);
        check_double("mgr.desiredAccuracy.set", mgr.desiredAccuracy,
                     kCLLocationAccuracyHundredMeters, 1e-9);
        check_double("mgr.distanceFilter.set", mgr.distanceFilter, 50.0, 1e-9);
        mgr.delegate = nil;

        check_int("mgr.class.responds.locationServicesEnabled",
                  [CLLocationManager respondsToSelector:@selector(locationServicesEnabled)] ? 1 : 0,
                  1);
        check_int("mgr.responds.startUpdatingLocation",
                  [mgr respondsToSelector:@selector(startUpdatingLocation)] ? 1 : 0, 1);
        check_int("mgr.responds.stopUpdatingLocation",
                  [mgr respondsToSelector:@selector(stopUpdatingLocation)] ? 1 : 0, 1);
        check_int("mgr.responds.requestLocation",
                  [mgr respondsToSelector:@selector(requestLocation)] ? 1 : 0, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-FND-CORELOCATION-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
