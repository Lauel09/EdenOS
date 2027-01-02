// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// Unit test for CFHTTPStream setProperty return values (#209).

#include <CFNetwork/CFNetwork.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static int g_fails = 0;

static void check(const char *name, int ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok)
        g_fails++;
}

int main(void) {
    CFURLRef url = CFURLCreateWithString(kCFAllocatorDefault, CFSTR("https://example.com/"), NULL);
    check("url_created", url != NULL);
    if (url == NULL) {
        printf("FAILS=%d\n", g_fails);
        return 1;
    }

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CFHTTPMessageRef req =
        CFHTTPMessageCreateRequest(kCFAllocatorDefault, CFSTR("GET"), url, kCFHTTPVersion1_1);
    CFReadStreamRef rs = CFReadStreamCreateForHTTPRequest(kCFAllocatorDefault, req);
    check("stream_created", rs != NULL);
    if (rs != NULL) {
        check("set_autoredirect_true",
              CFReadStreamSetProperty(rs, kCFStreamPropertyHTTPShouldAutoredirect,
                                      kCFBooleanTrue) == true);
        CFDictionaryRef ssl =
            CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                               &kCFTypeDictionaryValueCallBacks);
        check("set_ssl_settings_true",
              CFReadStreamSetProperty(rs, kCFStreamPropertySSLSettings, ssl) == true);
        CFRelease(ssl);

        check("set_unknown_property_false",
              CFReadStreamSetProperty(rs, CFSTR("org.edenos.unknown.stream.property"),
                                      kCFBooleanTrue) == false);
        CFRelease(rs);
    }
    if (req != NULL)
        CFRelease(req);
#pragma clang diagnostic pop
    CFRelease(url);

    printf("FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
