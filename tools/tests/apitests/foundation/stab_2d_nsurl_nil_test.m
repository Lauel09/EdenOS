// SPDX-License-Identifier: MPL-2.0
// stab_2d_nsurl_nil_test.m
// Differential parity test for STAB-2d / APP-TRANSMISSION-11:
// Verifies NSURL initWithString:relativeToURL: and URLWithString:relativeToURL:
// nil-input semantics against macOS host Foundation, plus the Transmission
// NSURLRequest/NSSecureCoding call pattern.

#import <Foundation/Foundation.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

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
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("STAB-2D-NSURL-NIL-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
