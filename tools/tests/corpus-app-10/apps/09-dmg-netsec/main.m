/* SPDX-License-Identifier: MPL-2.0
 * 09-dmg-netsec: Unmodified stock-SDK Networking / Security / CFNetwork /
 * CFPreferences .app bundle (CorpusNetSecApp.app).
 * Packaged into a UDZO .dmg, unpacked in-guest via /usr/bin/dmg +
 * DiskImageMounter.app into /Applications/CorpusNetSecApp.app, registered
 * via LSRegisterURL, and launched.
 */
#import <Foundation/Foundation.h>
#import <Security/Security.h>
#import <CFNetwork/CFNetwork.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc32_buf(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
    }
    return ~crc;
}

int main(void) {
    @autoreleasepool {
        /* 1. Security.framework SecRandomCopyBytes */
        uint8_t rnd[32];
        memset(rnd, 0, sizeof(rnd));
        int secOK = 0;
        if (SecRandomCopyBytes(kSecRandomDefault, sizeof(rnd), rnd) == errSecSuccess) {
            int nonzero = 0;
            for (size_t i = 0; i < sizeof(rnd); i++) {
                if (rnd[i] != 0) nonzero++;
            }
            if (nonzero >= 8) secOK = 1;
        }

        /* 2. CFPreferences roundtrip */
        CFStringRef appID = CFSTR("org.edenos.CorpusNetSecApp");
        CFStringRef key = CFSTR("CorpusPrefKey");
        CFStringRef val = CFSTR("eden-pref-value-99");
        CFPreferencesSetAppValue(key, val, appID);
        CFPreferencesAppSynchronize(appID);
        CFPropertyListRef readBack = CFPreferencesCopyAppValue(key, appID);
        int prefOK = 0;
        if (readBack && CFGetTypeID(readBack) == CFStringGetTypeID() &&
            CFStringCompare((CFStringRef)readBack, val, 0) == kCFCompareEqualTo) {
            prefOK = 1;
        }
        if (readBack) CFRelease(readBack);

        /* 3. CFNetwork CFHTTPMessage request + headers + body roundtrip */
        int httpOK = 0;
        uint32_t httpCRC = 0;
        CFURLRef url = CFURLCreateWithString(kCFAllocatorDefault, CFSTR("https://edenos.local/api/v1/status?arch=dual"), NULL);
        if (url) {
            CFHTTPMessageRef msg = CFHTTPMessageCreateRequest(kCFAllocatorDefault, CFSTR("POST"), url, kCFHTTPVersion1_1);
            if (msg) {
                CFHTTPMessageSetHeaderFieldValue(msg, CFSTR("Host"), CFSTR("edenos.local"));
                CFHTTPMessageSetHeaderFieldValue(msg, CFSTR("X-Corpus-App"), CFSTR("09-dmg-netsec"));
                const char *bodyStr = "{\"corpus\":\"CORPUS-APP-10\",\"id\":9}";
                CFDataRef bodyData = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)bodyStr, (CFIndex)strlen(bodyStr));
                CFHTTPMessageSetBody(msg, bodyData);
                CFRelease(bodyData);

                CFStringRef method = CFHTTPMessageCopyRequestMethod(msg);
                CFStringRef hdr = CFHTTPMessageCopyHeaderFieldValue(msg, CFSTR("X-Corpus-App"));
                CFDataRef gotBody = CFHTTPMessageCopyBody(msg);
                if (method && hdr && gotBody &&
                    CFStringCompare(method, CFSTR("POST"), 0) == kCFCompareEqualTo &&
                    CFStringCompare(hdr, CFSTR("09-dmg-netsec"), 0) == kCFCompareEqualTo &&
                    CFDataGetLength(gotBody) == (CFIndex)strlen(bodyStr)) {
                    httpOK = 1;
                    httpCRC = crc32_buf(CFDataGetBytePtr(gotBody), (size_t)CFDataGetLength(gotBody));
                }
                if (method) CFRelease(method);
                if (hdr) CFRelease(hdr);
                if (gotBody) CFRelease(gotBody);
                CFRelease(msg);
            }
            CFRelease(url);
        }

        /* 4. Foundation NSURLSessionConfiguration + NSURLComponents */
        NSURLSessionConfiguration *cfg = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        cfg.timeoutIntervalForRequest = 15.0;
        NSURLSession *sess = [NSURLSession sessionWithConfiguration:cfg];
        NSURLComponents *comps = [NSURLComponents componentsWithString:@"https://edenos.local:8443/corpus/check?id=9"];
        int urlOK = (sess != nil &&
                     [comps.host isEqualToString:@"edenos.local"] &&
                     [comps.port integerValue] == 8443 &&
                     [comps.path isEqualToString:@"/corpus/check"]) ? 1 : 0;
        [sess invalidateAndCancel];

        /* 5. Verify bundle Info.plist */
        NSString *bid = [[NSBundle mainBundle] bundleIdentifier];
        int bundleOK = [bid isEqualToString:@"org.edenos.CorpusNetSecApp"] ? 1 : 0;

        printf("APP_RESULT 09-dmg-netsec sec=%d pref=%d http=%d url=%d bundle=%d http_crc=0x%08x\n",
               secOK, prefOK, httpOK, urlOK, bundleOK, httpCRC);
        fflush(stdout);
        return (secOK && prefOK && httpOK && urlOK && bundleOK) ? 0 : 1;
    }
}
