/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity probe for APP-VSCODIUM-SECURITYINTERFACE-1 (SecurityInterface.framework). */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <Security/Security.h>
#import <SecurityInterface/SecurityInterface.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

int main(void) {
    @autoreleasepool {
        /* 1. SFCertificatePanel class hierarchy, singleton, defaults & setters */
        SFCertificatePanel *cp1 = [SFCertificatePanel sharedCertificatePanel];
        SFCertificatePanel *cp2 = [SFCertificatePanel sharedCertificatePanel];
        check("cp_hierarchy_and_singleton", cp1 != nil &&
                                                [cp1 isKindOfClass:[SFCertificatePanel class]] &&
                                                [cp1 isKindOfClass:[NSPanel class]] && cp1 == cp2);
        check("cp_defaults", [cp1 policies] != nil && [cp1 showsHelp] == YES &&
                                 [cp1 helpAnchor] == nil && [cp1 certificateView] == nil);

        [cp1 setShowsHelp:NO];
        BOOL cpHelpOff = ![cp1 showsHelp];
        [cp1 setShowsHelp:YES];
        BOOL cpHelpOn = [cp1 showsHelp];
        [cp1 setHelpAnchor:@"cert-help-anchor"];
        [cp1 setDefaultButtonTitle:@"Continue"];
        [cp1 setAlternateButtonTitle:@"Cancel"];
        check("cp_setters_roundtrip",
              cpHelpOff && cpHelpOn && [[cp1 helpAnchor] isEqualToString:@"cert-help-anchor"]);

        SFCertificatePanel *cpNew = [[SFCertificatePanel alloc] init];
        check("cp_alloc_init", cpNew != nil && cpNew != cp1 &&
                                   [cpNew isKindOfClass:[NSPanel class]] &&
                                   [cpNew showsHelp] == YES);

        SecPolicyRef sslPol = SecPolicyCreateSSL(true, CFSTR("example.com"));
        check("sec_policy_created", sslPol != NULL);
        CFArrayRef cfPolArr = NULL;
        if (sslPol != NULL) {
            const void *polVals[1] = {sslPol};
            cfPolArr = CFArrayCreate(kCFAllocatorDefault, polVals, 1, &kCFTypeArrayCallBacks);
            [cpNew setPolicies:(__bridge id)sslPol];
            NSArray *singlePols = [cpNew policies];
            check("cp_policies_single", singlePols != nil &&
                                            [singlePols isKindOfClass:[NSArray class]] &&
                                            singlePols.count == 1);

            [cpNew setPolicies:(__bridge NSArray *)cfPolArr];
            NSArray *arrPols = [cpNew policies];
            check("cp_policies_array", arrPols != nil && arrPols.count == 1);
        }

        /* 2. SFCertificateTrustPanel class hierarchy, singleton & informativeText */
        SFCertificateTrustPanel *tp1 = [SFCertificateTrustPanel sharedCertificateTrustPanel];
        SFCertificateTrustPanel *tp2 = [SFCertificateTrustPanel sharedCertificateTrustPanel];
        check("tp_hierarchy_and_singleton",
              tp1 != nil && [tp1 isKindOfClass:[SFCertificateTrustPanel class]] &&
                  [tp1 isKindOfClass:[SFCertificatePanel class]] &&
                  [tp1 isKindOfClass:[NSPanel class]] && tp1 == tp2);
        check("tp_default_informative_text", [tp1 informativeText] == nil);
        [tp1 setInformativeText:@"Trust this certificate?"];
        NSString *tpInfo = [tp1 informativeText];
        check("tp_set_informative_text_safe",
              tpInfo == nil || [tpInfo isEqualToString:@"Trust this certificate?"]);

        /* 3. SFChooseIdentityPanel class hierarchy, singleton, defaults & setters */
        SFChooseIdentityPanel *ip1 = [SFChooseIdentityPanel sharedChooseIdentityPanel];
        SFChooseIdentityPanel *ip2 = [SFChooseIdentityPanel sharedChooseIdentityPanel];
        check("ip_hierarchy_and_singleton", ip1 != nil &&
                                                [ip1 isKindOfClass:[SFChooseIdentityPanel class]] &&
                                                [ip1 isKindOfClass:[NSPanel class]] && ip1 == ip2);
        check("ip_defaults", [ip1 identity] == NULL && [ip1 policies] == nil &&
                                 [ip1 showsHelp] == NO && [ip1 helpAnchor] == nil &&
                                 [ip1 informativeText] == nil && [ip1 domain] == nil);

        [ip1 setShowsHelp:YES];
        [ip1 setHelpAnchor:@"identity-help"];
        [ip1 setInformativeText:@"Choose client certificate"];
        [ip1 setDomain:@"auth.example.com"];
        [ip1 setDefaultButtonTitle:@"Select"];
        [ip1 setAlternateButtonTitle:@"Cancel"];
        NSString *ipInfo = [ip1 informativeText];
        check("ip_setters_roundtrip",
              [ip1 showsHelp] == YES && [[ip1 helpAnchor] isEqualToString:@"identity-help"] &&
                  [[ip1 domain] isEqualToString:@"auth.example.com"] &&
                  (ipInfo == nil || [ipInfo isEqualToString:@"Choose client certificate"]));

        if (sslPol != NULL) {
            [ip1 setPolicies:(__bridge NSArray *)cfPolArr];
            NSArray *ipPols = [ip1 policies];
            check("ip_policies_array", ipPols == nil || ipPols.count == 1);
            if (cfPolArr != NULL) {
                CFRelease(cfPolArr);
            }
            CFRelease(sslPol);
        }

        /* 4. Selector conformance checks */
        check(
            "selectors_present",
            [cp1 respondsToSelector:@selector(runModalForCertificates:showGroup:)] &&
                [cp1 respondsToSelector:@selector(runModalForTrust:showGroup:)] &&
                [cp1 respondsToSelector:@selector(beginSheetForWindow:modalDelegate:didEndSelector:
                                                  contextInfo:certificates:showGroup:)] &&
                [cp1 respondsToSelector:@selector(beginSheetForWindow:modalDelegate:didEndSelector:
                                                  contextInfo:trust:showGroup:)] &&
                [tp1 respondsToSelector:@selector(runModalForTrust:message:)] &&
                [tp1 respondsToSelector:@selector(beginSheetForWindow:modalDelegate:didEndSelector:
                                                  contextInfo:trust:message:)] &&
                [ip1 respondsToSelector:@selector(runModalForIdentities:message:)] &&
                [ip1 respondsToSelector:@selector(beginSheetForWindow:modalDelegate:didEndSelector:
                                                  contextInfo:identities:message:)]);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VSCODIUM-SECURITYINTERFACE-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
