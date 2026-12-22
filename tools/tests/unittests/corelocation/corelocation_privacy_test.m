/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreFoundation/CoreFoundation.h>
#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        g_fails++;
    }
}

static int count_open_sockets(void) {
    int count = 0;
    for (int fd = 0; fd < 256; fd++) {
        struct stat st;
        if (fstat(fd, &st) == 0 && S_ISSOCK(st.st_mode)) {
            count++;
        }
    }
    return count;
}

@interface CLPrivacyDelegate : NSObject <CLLocationManagerDelegate>
@property (nonatomic, assign) int errorCount;
@property (nonatomic, assign) int updateCount;
@property (nonatomic, copy) NSString *lastErrorDomain;
@property (nonatomic, assign) NSInteger lastErrorCode;
@end

@implementation CLPrivacyDelegate

- (void)locationManager:(CLLocationManager *)manager
     didUpdateLocations:(NSArray<CLLocation *> *)locations {
    (void)manager;
    (void)locations;
    self.updateCount++;
}

- (void)locationManager:(CLLocationManager *)manager didFailWithError:(NSError *)error {
    (void)manager;
    self.errorCount++;
    self.lastErrorDomain = error.domain;
    self.lastErrorCode = error.code;
}

@end

int main(void) {
    @autoreleasepool {
        int socketsBefore = count_open_sockets();

        /* 1. Privacy-first default: Location Services strictly OFF */
        check_int("privacy.locationServicesEnabled",
                  [CLLocationManager locationServicesEnabled] ? 1 : 0, 0);
        check_int("privacy.authorizationStatus", (long)[CLLocationManager authorizationStatus],
                  (long)kCLAuthorizationStatusDenied);

        CLLocationManager *mgr = [[CLLocationManager alloc] init];
        check_int("privacy.mgr.authorizationStatus", (long)mgr.authorizationStatus,
                  (long)kCLAuthorizationStatusDenied);
        check_int("privacy.mgr.location.nil", mgr.location == nil ? 1 : 0, 1);

        CLPrivacyDelegate *del = [[CLPrivacyDelegate alloc] init];
        mgr.delegate = del;

        /* 2. startUpdatingLocation delivers kCLErrorDenied in kCLErrorDomain */
        [mgr startUpdatingLocation];
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.25, false);

        check_int("privacy.start.errorCount", del.errorCount, 1);
        check_int("privacy.start.updateCount", del.updateCount, 0);
        check_int(
            "privacy.start.domain",
            (del.lastErrorDomain != nil && [del.lastErrorDomain isEqualToString:kCLErrorDomain])
                ? 1
                : 0,
            1);
        check_int("privacy.start.code", (long)del.lastErrorCode, (long)kCLErrorDenied);

        /* 3. requestLocation delivers kCLErrorDenied in kCLErrorDomain */
        del.errorCount = 0;
        del.updateCount = 0;
        del.lastErrorDomain = nil;
        del.lastErrorCode = -1;

        [mgr requestLocation];
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.25, false);

        check_int("privacy.request.errorCount", del.errorCount, 1);
        check_int("privacy.request.updateCount", del.updateCount, 0);
        check_int(
            "privacy.request.domain",
            (del.lastErrorDomain != nil && [del.lastErrorDomain isEqualToString:kCLErrorDomain])
                ? 1
                : 0,
            1);
        check_int("privacy.request.code", (long)del.lastErrorCode, (long)kCLErrorDenied);

        [mgr stopUpdatingLocation];
        mgr.delegate = nil;

        /* 4. Zero network sockets opened */
        int socketsAfter = count_open_sockets();
        check_int("privacy.zero_new_sockets", (socketsAfter - socketsBefore) == 0 ? 1 : 0, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-FND-CORELOCATION-PRIVACY-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
