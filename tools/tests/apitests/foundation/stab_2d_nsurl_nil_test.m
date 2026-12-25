// SPDX-License-Identifier: MPL-2.0
// stab_2d_nsurl_nil_test.m
// Differential parity test for STAB-2d / APP-TRANSMISSION-11:
// Verifies NSURL initWithString:relativeToURL: and URLWithString:relativeToURL:
// nil-input semantics against macOS host Foundation, plus the Transmission
// NSURLRequest/NSSecureCoding call pattern.

#import <Foundation/Foundation.h>
#import <Foundation/NSDebug.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;
static int g_tracked_deallocs = 0;

@interface STAB2DTrackedURL : NSURL
@end

@implementation STAB2DTrackedURL
- (void)dealloc {
    g_tracked_deallocs++;
}
@end

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static NSString *make_url_str(NSString *scheme, NSString *rest) {
    return [NSString stringWithFormat:@"%@:%c%c%@", scheme, '/', '/', rest];
}

int main(void) {
    @autoreleasepool {
        NSString *nilStr = nil;
        NSURL *nilURL = nil;
        NSString *absStr = make_url_str(@"https", @"example.invalid/a");
        NSString *baseStr = make_url_str(@"https", @"example.invalid/dir/page.html");

        // 1. Valid string with nil relativeToURL (must not abort)
        NSURL *u1 = [[NSURL alloc] initWithString:absStr relativeToURL:nilURL];
        check("init_valid_rel_nil_nonnull", u1 != nil);
        check("init_valid_rel_nil_abs", [u1.absoluteString isEqualToString:absStr]);
        check("init_valid_rel_nil_scheme", [u1.scheme isEqualToString:@"https"]);
        check("init_valid_rel_nil_host", [u1.host isEqualToString:@"example.invalid"]);
        check("init_valid_rel_nil_path", [u1.path isEqualToString:@"/a"]);
        check("init_valid_rel_nil_base", u1.baseURL == nil);

        // 2. Valid relative string with non-nil base URL
        NSURL *base = [NSURL URLWithString:baseStr];
        check("base_nonnull", base != nil);
        NSURL *rel = [[NSURL alloc] initWithString:@"sub/file.torrent" relativeToURL:base];
        check("init_rel_nonnull", rel != nil);
        check("init_rel_base_match", [rel.baseURL isEqual:base]);
        check("init_rel_string", [rel.relativeString isEqualToString:@"sub/file.torrent"]);
        check("init_rel_abs",
              [rel.absoluteString
                  isEqualToString:make_url_str(@"https", @"example.invalid/dir/sub/file.torrent")]);

        // 3. Empty string cases
        NSURL *emptyNil = [[NSURL alloc] initWithString:@"" relativeToURL:nilURL];
        check("init_empty_rel_nil_nonnull", emptyNil != nil);
        check("init_empty_rel_nil_abs", [emptyNil.absoluteString isEqualToString:@""]);
        check("init_empty_rel_nil_base", emptyNil.baseURL == nil);

        NSURL *emptyBase = [[NSURL alloc] initWithString:@"" relativeToURL:base];
        check("init_empty_rel_base_nonnull", emptyBase != nil);
        check("init_empty_rel_base_match", [emptyBase.baseURL isEqual:base]);
        check("init_empty_rel_base_abs", [emptyBase.absoluteString isEqualToString:baseStr]);

        // 4. Class factory nil-string cases: macOS returns nil without throwing/aborting
        NSURL *facNil1 = [NSURL URLWithString:nilStr];
        check("url_with_nil_returns_nil", facNil1 == nil);

        NSURL *facNil2 = [NSURL URLWithString:nilStr relativeToURL:nilURL];
        check("url_with_nil_rel_nil_returns_nil", facNil2 == nil);

        NSURL *facNil3 = [NSURL URLWithString:nilStr relativeToURL:base];
        check("url_with_nil_rel_base_returns_nil", facNil3 == nil);

        // 5. Designated initializer nil-string cases: macOS raises NSInvalidArgumentException
        int caughtNilRelNil = 0;
        @try {
            NSURL *bad1 = [[NSURL alloc] initWithString:nilStr relativeToURL:nilURL];
            (void)bad1;
        } @catch (NSException *ex) {
            caughtNilRelNil = [[ex name] isEqualToString:NSInvalidArgumentException] ? 1 : 0;
        }
        check("init_nil_rel_nil_raises_iae", caughtNilRelNil == 1);

        int caughtNilRelBase = 0;
        @try {
            NSURL *bad2 = [[NSURL alloc] initWithString:nilStr relativeToURL:base];
            (void)bad2;
        } @catch (NSException *ex) {
            caughtNilRelBase = [[ex name] isEqualToString:NSInvalidArgumentException] ? 1 : 0;
        }
        check("init_nil_rel_base_raises_iae", caughtNilRelBase == 1);

        int caughtNilSimple = 0;
        @try {
            NSURL *bad3 = [[NSURL alloc] initWithString:nilStr];
            (void)bad3;
        } @catch (NSException *ex) {
            caughtNilSimple = [[ex name] isEqualToString:NSInvalidArgumentException] ? 1 : 0;
        }
        check("init_nil_raises_iae", caughtNilSimple == 1);

        // 6. Transmission-relevant call pattern (APP-TRANSMISSION-11):
        //    NSMutableURLRequest with networkServiceType + NSSecureCoding round-trip,
        //    including a request initialized from URLWithString:nil.
        NSMutableURLRequest *req = [NSMutableURLRequest requestWithURL:u1];
        req.networkServiceType = NSURLNetworkServiceTypeBackground;
        req.allowsCellularAccess = NO;
        req.attribution = NSURLRequestAttributionUser;
        check("tx_req_nst", req.networkServiceType == NSURLNetworkServiceTypeBackground);

        NSError *err = nil;
        NSData *arc = [NSKeyedArchiver archivedDataWithRootObject:[req copy]
                                            requiringSecureCoding:YES
                                                            error:&err];
        check("tx_req_archive_ok", arc != nil && arc.length > 0 && err == nil);
        NSURLRequest *unarc = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSURLRequest class]
                                                                fromData:arc
                                                                   error:&err];
        check("tx_req_unarchive_ok", unarc != nil && err == nil);
        check("tx_req_unarchive_url", [unarc.URL isEqual:u1]);
        check("tx_req_unarchive_nst",
              unarc.networkServiceType == NSURLNetworkServiceTypeBackground);
        check("tx_req_unarchive_cellular", unarc.allowsCellularAccess == NO);
        check("tx_req_unarchive_attribution", unarc.attribution == NSURLRequestAttributionUser);

        NSURL *optURL = [NSURL URLWithString:nilStr relativeToURL:nilURL];
        NSMutableURLRequest *nilReq = [NSMutableURLRequest requestWithURL:optURL];
        nilReq.networkServiceType = NSURLNetworkServiceTypeResponsiveData;
        NSData *nilArc = [NSKeyedArchiver archivedDataWithRootObject:[nilReq copy]
                                               requiringSecureCoding:YES
                                                               error:&err];
        check("tx_nilurl_archive_ok", nilArc != nil && nilArc.length > 0 && err == nil);
        NSURLRequest *nilUnarc = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSURLRequest class]
                                                                   fromData:nilArc
                                                                      error:&err];
        check("tx_nilurl_unarchive_ok", nilUnarc != nil && err == nil);
        check("tx_nilurl_unarchive_url_nil", nilUnarc.URL == nil);
        check("tx_nilurl_unarchive_nst",
              nilUnarc.networkServiceType == NSURLNetworkServiceTypeResponsiveData);

        // 7. NSDebugEnabled=YES nil-string initializer cases (STAB-2d review):
        //    On macOS host, [NSException raise:] still throws NSInvalidArgumentException.
        //    On EdenOS, NSDebugEnabled=YES makes -[NSException raise] log and return,
        //    so initWithString:relativeToURL: must keep self alive instead of releasing
        //    self before the raise (which caused use-after-free + double-dealloc).
        {
            int dbgCaught1 = 0;
            NSURL *dbgUrl1 = nil;
            NSDebugEnabled = YES;
            @try {
                dbgUrl1 = [[NSURL alloc] initWithString:nilStr];
            } @catch (NSException *ex) {
                dbgCaught1 = [[ex name] isEqualToString:NSInvalidArgumentException] ? 1 : 0;
            } @finally {
                NSDebugEnabled = NO;
            }
            check("debug_init_nil_usable_or_thrown",
                  dbgCaught1 == 1 || dbgUrl1 == nil ||
                      ([dbgUrl1 isKindOfClass:[NSURL class]] && dbgUrl1.absoluteString != nil));
            dbgUrl1 = nil;

            int dbgCaught2 = 0;
            NSURL *dbgUrl2 = nil;
            NSDebugEnabled = YES;
            @try {
                dbgUrl2 = [[NSURL alloc] initWithString:nilStr relativeToURL:base];
            } @catch (NSException *ex) {
                dbgCaught2 = [[ex name] isEqualToString:NSInvalidArgumentException] ? 1 : 0;
            } @finally {
                NSDebugEnabled = NO;
            }
            check("debug_init_nil_rel_base_usable_or_thrown",
                  dbgCaught2 == 1 || dbgUrl2 == nil ||
                      ([dbgUrl2 isKindOfClass:[NSURL class]] && dbgUrl2.absoluteString != nil));
            dbgUrl2 = nil;

            int trackedCaught1 = 0;
            int deallocsWhileAlive1 = 0;
            int returnedNonNil1 = 0;
            int usable1 = 0;
            @autoreleasepool {
                g_tracked_deallocs = 0;
                STAB2DTrackedURL *tracked1 = nil;
                NSDebugEnabled = YES;
                @try {
                    tracked1 = [[STAB2DTrackedURL alloc] initWithString:nilStr];
                } @catch (NSException *ex) {
                    trackedCaught1 = [[ex name] isEqualToString:NSInvalidArgumentException] ? 1 : 0;
                } @finally {
                    NSDebugEnabled = NO;
                }
                deallocsWhileAlive1 = g_tracked_deallocs;
                if (tracked1 != nil) {
                    returnedNonNil1 = 1;
                    usable1 =
                        ([tracked1 isKindOfClass:[NSURL class]] && tracked1.absoluteString != nil)
                            ? 1
                            : 0;
                }
                tracked1 = nil;
            }
            check("debug_init_nil_no_uaf", trackedCaught1 == 1 || !returnedNonNil1 ||
                                               (deallocsWhileAlive1 == 0 && usable1 == 1));
            check("debug_init_nil_single_dealloc",
                  trackedCaught1 == 1 || !returnedNonNil1 || g_tracked_deallocs == 1);

            int trackedCaught2 = 0;
            int deallocsWhileAlive2 = 0;
            int returnedNonNil2 = 0;
            int usable2 = 0;
            @autoreleasepool {
                g_tracked_deallocs = 0;
                STAB2DTrackedURL *tracked2 = nil;
                NSDebugEnabled = YES;
                @try {
                    tracked2 = [[STAB2DTrackedURL alloc] initWithString:nilStr relativeToURL:base];
                } @catch (NSException *ex) {
                    trackedCaught2 = [[ex name] isEqualToString:NSInvalidArgumentException] ? 1 : 0;
                } @finally {
                    NSDebugEnabled = NO;
                }
                deallocsWhileAlive2 = g_tracked_deallocs;
                if (tracked2 != nil) {
                    returnedNonNil2 = 1;
                    usable2 =
                        ([tracked2 isKindOfClass:[NSURL class]] && tracked2.absoluteString != nil)
                            ? 1
                            : 0;
                }
                tracked2 = nil;
            }
            check("debug_init_nil_rel_base_no_uaf", trackedCaught2 == 1 || !returnedNonNil2 ||
                                                        (deallocsWhileAlive2 == 0 && usable2 == 1));
            check("debug_init_nil_rel_base_single_dealloc",
                  trackedCaught2 == 1 || !returnedNonNil2 || g_tracked_deallocs == 1);

            check("debug_flag_reset_no", NSDebugEnabled == NO);

            int postDebugCaught = 0;
            @try {
                NSURL *bad4 = [[NSURL alloc] initWithString:nilStr];
                (void)bad4;
            } @catch (NSException *ex) {
                postDebugCaught = [[ex name] isEqualToString:NSInvalidArgumentException] ? 1 : 0;
            }
            check("post_debug_init_nil_raises_iae", postDebugCaught == 1);
        }
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("STAB-2D-NSURL-NIL-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
