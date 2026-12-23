// SPDX-License-Identifier: MPL-2.0
// app_sublime_text_2_test.m
// Host-first differential parity probe for APP-SUBLIME-TEXT-2:
// Verifies that CFNetwork.framework re-exports the macOS CFNetwork ObjC classes
// (NSMutableURLRequest, NSURLConnection, NSURLRequest, NSURLSession, etc.) and
// constants under CFNetwork's two-level namespace ordinal, and that they work
// functionally when a stock-SDK binary binds them against CFNetwork.

#import <CFNetwork/CFNetwork.h>
#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;

static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond) {
        g_fails++;
    }
}

int main(void) {
    @autoreleasepool {
        // 1. Direct two-level namespace bindings to CFNetwork.framework
        //    (stock macOS SDK binds these ObjC classes to the CFNetwork ordinal).
        NSURL *url = [NSURL URLWithString:@"https://example.com/sublime"];
        NSMutableURLRequest *req = [NSMutableURLRequest requestWithURL:url];
        [req setHTTPMethod:@"POST"];
        [req setTimeoutInterval:30.0];
        check("mutable_url_request_nonnil", req != nil);
        check("mutable_url_request_method", [[req HTTPMethod] isEqualToString:@"POST"]);
        check("mutable_url_request_timeout", [req timeoutInterval] == 30.0);
        check("mutable_url_request_url",
              [[[req URL] absoluteString] isEqualToString:@"https://example.com/sublime"]);
        check("mutable_url_request_kind", [req isKindOfClass:[NSURLRequest class]] &&
                                              [req isKindOfClass:[NSMutableURLRequest class]]);

        check("url_connection_class", [NSURLConnection class] != Nil);
        check("url_connection_can_handle", [NSURLConnection canHandleRequest:req] ? 1 : 0);

        check("url_session_class", [NSURLSession class] != Nil);
        check("url_session_config_class", [NSURLSessionConfiguration class] != Nil);
        check("url_response_class", [NSURLResponse class] != Nil);
        check("http_url_response_class", [NSHTTPURLResponse class] != Nil);
        check("http_cookie_class", [NSHTTPCookie class] != Nil);
        check("http_cookie_storage_class", [NSHTTPCookieStorage class] != Nil);
        check("url_cache_class", [NSURLCache class] != Nil);
        check("url_protection_space_class", [NSURLProtectionSpace class] != Nil);
        check("url_credential_class", [NSURLCredential class] != Nil);
        check("cached_url_response_class", [NSCachedURLResponse class] != Nil);
        check("net_service_class", [NSNetService class] != Nil);
        check("host_class", [NSHost class] != Nil);

        // 2. Key CFNetwork string/numeric constants
        check("const_http_cookie_name", NSHTTPCookieName != nil && [NSHTTPCookieName length] > 0);
        check("const_http_cookie_value",
              NSHTTPCookieValue != nil && [NSHTTPCookieValue length] > 0);
        check("const_http_cookie_domain",
              NSHTTPCookieDomain != nil && [NSHTTPCookieDomain length] > 0);
        check("const_http_cookie_path", NSHTTPCookiePath != nil && [NSHTTPCookiePath length] > 0);
        check("const_auth_method_default", NSURLAuthenticationMethodDefault != nil &&
                                               [NSURLAuthenticationMethodDefault length] > 0);
        check("const_protection_space_https",
              NSURLProtectionSpaceHTTPS != nil && [NSURLProtectionSpaceHTTPS length] > 0);
        check("const_net_services_error_domain",
              NSNetServicesErrorDomain != nil && [NSNetServicesErrorDomain length] > 0);
        check("const_session_priority_default",
              NSURLSessionTaskPriorityDefault > 0.0f && NSURLSessionTaskPriorityDefault <= 1.0f);

        // 3. Explicit dlsym verification against CFNetwork handle directly
        void *cfn = dlopen("/System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork",
                           RTLD_LAZY | RTLD_NOLOAD);
        if (!cfn) {
            cfn = dlopen("/System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork",
                         RTLD_LAZY);
        }
        check("dlopen_cfnetwork", cfn != NULL);
        if (cfn) {
            static const char *const kSyms[] = {
                "OBJC_CLASS_$_NSMutableURLRequest",
                "OBJC_METACLASS_$_NSMutableURLRequest",
                "OBJC_CLASS_$_NSURLConnection",
                "OBJC_METACLASS_$_NSURLConnection",
                "OBJC_CLASS_$_NSURLRequest",
                "OBJC_CLASS_$_NSURLSession",
                "OBJC_CLASS_$_NSHTTPCookie",
                "OBJC_CLASS_$_NSHTTPURLResponse",
                "NSHTTPCookieName",
                "NSURLProtectionSpaceHTTPS",
            };
            int resolved = 0;
            int total = (int)(sizeof(kSyms) / sizeof(kSyms[0]));
            for (int i = 0; i < total; i++) {
                if (dlsym(cfn, kSyms[i]) != NULL) {
                    resolved++;
                }
            }
            check("dlsym_cfnetwork_reexports_all", resolved == total);
        }
    }

    printf("FAILS=%d\n", g_fails);
    printf("APP-SUBLIME-TEXT-2-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
