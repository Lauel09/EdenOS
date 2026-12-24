// SPDX-License-Identifier: MPL-2.0
// app_transmission_11_urlrequest_test.m
// Differential parity test for APP-TRANSMISSION-11:
// Verifies NSURLRequest / NSMutableURLRequest networkServiceType and paired
// network/policy properties (allowsCellularAccess, allowsExpensiveNetworkAccess,
// allowsConstrainedNetworkAccess, HTTPShouldUsePipelining, assumesHTTP3Capable,
// attribution, requiresDNSSECValidation, allowsPersistentDNS), copy/mutableCopy
// preservation, isEqual:/hash consistency, and NSSecureCoding round-trip.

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
        NSURL *u = [NSURL URLWithString:make_url_str(@"https", @"example.invalid/api/v1")];
        NSURL *doc = [NSURL URLWithString:make_url_str(@"https", @"example.invalid/")];

        // 1. Default values on NSURLRequest
        NSURLRequest *r = [NSURLRequest requestWithURL:u];
        check("req_nonnull", r != nil);
        check("default_nst", r.networkServiceType == NSURLNetworkServiceTypeDefault);
        check("default_cellular", r.allowsCellularAccess == YES);
        check("default_expensive", r.allowsExpensiveNetworkAccess == YES);
        check("default_constrained", r.allowsConstrainedNetworkAccess == YES);
        check("default_cookies", r.HTTPShouldHandleCookies == YES);
        check("default_pipelining", r.HTTPShouldUsePipelining == NO);
        check("default_http3", r.assumesHTTP3Capable == NO);
        check("default_attribution", r.attribution == NSURLRequestAttributionDeveloper);
        check("default_dnssec", r.requiresDNSSECValidation == NO);
        check("default_persistent_dns", r.allowsPersistentDNS == NO);
        check("supports_secure_coding", [NSURLRequest supportsSecureCoding] == YES);

        // 2. Mutable setters & round-trip getters (Transmission's crash site first)
        NSMutableURLRequest *m = [NSMutableURLRequest requestWithURL:u];
        check("mutable_responds_set_nst",
              [m respondsToSelector:@selector(setNetworkServiceType:)] ? 1 : 0);
        m.networkServiceType = NSURLNetworkServiceTypeBackground;
        check("set_nst_background", m.networkServiceType == NSURLNetworkServiceTypeBackground);
        m.networkServiceType = NSURLNetworkServiceTypeResponsiveData;
        check("set_nst_responsive", m.networkServiceType == NSURLNetworkServiceTypeResponsiveData);
        m.networkServiceType = NSURLNetworkServiceTypeAVStreaming;
        check("set_nst_avstreaming", m.networkServiceType == NSURLNetworkServiceTypeAVStreaming);
        m.networkServiceType = NSURLNetworkServiceTypeCallSignaling;
        check("set_nst_callsignaling",
              m.networkServiceType == NSURLNetworkServiceTypeCallSignaling);

        m.allowsCellularAccess = NO;
        m.allowsExpensiveNetworkAccess = NO;
        m.allowsConstrainedNetworkAccess = NO;
        m.HTTPShouldHandleCookies = NO;
        m.HTTPShouldUsePipelining = YES;
        m.assumesHTTP3Capable = YES;
        m.attribution = NSURLRequestAttributionUser;
        m.requiresDNSSECValidation = YES;
        m.allowsPersistentDNS = YES;
        m.mainDocumentURL = doc;

        check("mut_cellular", m.allowsCellularAccess == NO);
        check("mut_expensive", m.allowsExpensiveNetworkAccess == NO);
        check("mut_constrained", m.allowsConstrainedNetworkAccess == NO);
        check("mut_cookies", m.HTTPShouldHandleCookies == NO);
        check("mut_pipelining", m.HTTPShouldUsePipelining == YES);
        check("mut_http3", m.assumesHTTP3Capable == YES);
        check("mut_attribution", m.attribution == NSURLRequestAttributionUser);
        check("mut_dnssec", m.requiresDNSSECValidation == YES);
        check("mut_persistent_dns", m.allowsPersistentDNS == YES);
        check("mut_main_doc", [m.mainDocumentURL isEqual:doc]);

        // 3. copyWithZone: & mutableCopyWithZone: preservation + isolation
        NSURLRequest *c = [m copy];
        check("copy_distinct_request",
              c != nil && c != m && [c isKindOfClass:[NSURLRequest class]]);
        check("copy_nst", c.networkServiceType == NSURLNetworkServiceTypeCallSignaling);
        check("copy_cellular", c.allowsCellularAccess == NO);
        check("copy_expensive", c.allowsExpensiveNetworkAccess == NO);
        check("copy_constrained", c.allowsConstrainedNetworkAccess == NO);
        check("copy_cookies", c.HTTPShouldHandleCookies == NO);
        check("copy_pipelining", c.HTTPShouldUsePipelining == YES);
        check("copy_http3", c.assumesHTTP3Capable == YES);
        check("copy_attribution", c.attribution == NSURLRequestAttributionUser);
        check("copy_dnssec", c.requiresDNSSECValidation == YES);
        check("copy_persistent_dns", c.allowsPersistentDNS == YES);
        check("copy_main_doc", [c.mainDocumentURL isEqual:doc]);

        // Mutating original after copy must not affect immutable copy
        m.networkServiceType = NSURLNetworkServiceTypeVideo;
        m.allowsCellularAccess = YES;
        check("copy_isolated_nst", c.networkServiceType == NSURLNetworkServiceTypeCallSignaling);
        check("copy_isolated_cellular", c.allowsCellularAccess == NO);

        NSMutableURLRequest *mc = [c mutableCopy];
        check("mcopy_nst", mc.networkServiceType == NSURLNetworkServiceTypeCallSignaling);
        check("mcopy_cellular", mc.allowsCellularAccess == NO);
        check("mcopy_expensive", mc.allowsExpensiveNetworkAccess == NO);
        check("mcopy_constrained", mc.allowsConstrainedNetworkAccess == NO);
        check("mcopy_pipelining", mc.HTTPShouldUsePipelining == YES);
        check("mcopy_http3", mc.assumesHTTP3Capable == YES);
        check("mcopy_attribution", mc.attribution == NSURLRequestAttributionUser);
        check("mcopy_dnssec", mc.requiresDNSSECValidation == YES);
        check("mcopy_persistent_dns", mc.allowsPersistentDNS == YES);

        // 4. isEqual: & hash consistency (matching host macOS semantics)
        NSMutableURLRequest *e1 = [NSMutableURLRequest requestWithURL:u];
        NSMutableURLRequest *e2 = [NSMutableURLRequest requestWithURL:u];
        check("eq_default", [e1 isEqual:e2]);
        check("hash_eq_default", e1.hash == e2.hash);

        e1.allowsCellularAccess = NO;
        check("eq_diff_cellular", ![e1 isEqual:e2]);
        e2.allowsCellularAccess = NO;
        check("eq_same_cellular", [e1 isEqual:e2]);

        e1.allowsExpensiveNetworkAccess = NO;
        check("eq_diff_expensive", ![e1 isEqual:e2]);
        e2.allowsExpensiveNetworkAccess = NO;

        e1.allowsConstrainedNetworkAccess = NO;
        check("eq_diff_constrained", ![e1 isEqual:e2]);
        e2.allowsConstrainedNetworkAccess = NO;

        e1.assumesHTTP3Capable = YES;
        check("eq_diff_http3", ![e1 isEqual:e2]);
        e2.assumesHTTP3Capable = YES;

        e1.attribution = NSURLRequestAttributionUser;
        check("eq_diff_attribution", ![e1 isEqual:e2]);
        e2.attribution = NSURLRequestAttributionUser;
        check("eq_same_all", [e1 isEqual:e2] && e1.hash == e2.hash);

        NSURLRequest *ec = [e1 copy];
        check("eq_copy", [ec isEqual:e1] && ec.hash == e1.hash);

        // 5. NSSecureCoding keyed archive round-trip
        NSError *err = nil;
        NSData *arc = [NSKeyedArchiver archivedDataWithRootObject:c
                                            requiringSecureCoding:YES
                                                            error:&err];
        check("archive_ok", arc != nil && arc.length > 0 && err == nil);
        NSURLRequest *unarc = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSURLRequest class]
                                                                fromData:arc
                                                                   error:&err];
        check("unarchive_ok", unarc != nil && err == nil);
        check("unarc_url", [unarc.URL isEqual:u]);
        check("unarc_nst", unarc.networkServiceType == NSURLNetworkServiceTypeCallSignaling);
        check("unarc_cellular", unarc.allowsCellularAccess == NO);
        check("unarc_expensive", unarc.allowsExpensiveNetworkAccess == NO);
        check("unarc_constrained", unarc.allowsConstrainedNetworkAccess == NO);
        check("unarc_cookies", unarc.HTTPShouldHandleCookies == NO);
        check("unarc_http3", unarc.assumesHTTP3Capable == YES);
        check("unarc_attribution", unarc.attribution == NSURLRequestAttributionUser);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-TRANSMISSION-11-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
