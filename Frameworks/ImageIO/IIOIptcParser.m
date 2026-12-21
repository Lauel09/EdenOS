/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import "IIOIptcParser.h"
#include <string.h>
#include <stdlib.h>

static void append_array_str(CFMutableDictionaryRef dict, CFStringRef key, CFStringRef val) {
    NSMutableDictionary *md = (NSMutableDictionary *)dict;
    NSMutableArray *arr = [md objectForKey:(NSString *)key];
    if (!arr || ![arr isKindOfClass:[NSMutableArray class]]) {
        arr = [[NSMutableArray alloc] init];
        if (!arr) return;
        [md setObject:arr forKey:(NSString *)key];
        [arr release];
    }
    [arr addObject:(NSString *)val];
}

CFMutableDictionaryRef _iio_parse_iptc_iim(const uint8_t *iim, size_t len) {
    if (!iim || len < 5) return NULL;
    NSMutableDictionary *nsDict = [[NSMutableDictionary alloc] init];
    if (!nsDict) return NULL;
    CFMutableDictionaryRef dict = (CFMutableDictionaryRef)nsDict;

    size_t pos = 0;
    while (pos + 5 <= len) {
        if (iim[pos] != 0x1C) { pos++; continue; }
        uint8_t rec = iim[pos + 1];
        uint8_t ds  = iim[pos + 2];
        uint16_t dlen = (uint16_t)(((uint16_t)iim[pos + 3] << 8) | iim[pos + 4]);
        pos += 5;
        if (dlen & 0x8000) {
            size_t extBytes = dlen & 0x7FFF;
            if (extBytes > 4 || pos + extBytes > len) break;
            uint32_t big = 0;
            for (size_t k = 0; k < extBytes; k++) big = (big << 8) | iim[pos + k];
            pos += extBytes;
            if (pos + big > len) break;
            pos += big;
            continue;
        }
        if (pos + dlen > len) break;
        if (rec == 2 && dlen > 0) {
            NSString *ns = [[NSString alloc] initWithBytes:(iim + pos) length:dlen encoding:NSUTF8StringEncoding];
            if (!ns) ns = [[NSString alloc] initWithBytes:(iim + pos) length:dlen encoding:NSISOLatin1StringEncoding];
            CFStringRef s = (CFStringRef)ns;
            if (s) {
                switch (ds) {
                    case 5:   [nsDict setObject:(NSString *)s forKey:@"ObjectName"]; break;
                    case 25:  append_array_str(dict, CFSTR("Keywords"), s); break;
                    case 55:  [nsDict setObject:(NSString *)s forKey:@"DateCreated"]; break;
                    case 80:  append_array_str(dict, CFSTR("Byline"), s); break;
                    case 85:  [nsDict setObject:(NSString *)s forKey:@"BylineTitle"]; break;
                    case 90:  [nsDict setObject:(NSString *)s forKey:@"City"]; break;
                    case 95:  [nsDict setObject:(NSString *)s forKey:@"Province/State"]; break;
                    case 101: [nsDict setObject:(NSString *)s forKey:@"Country/PrimaryLocationName"]; break;
                    case 105: [nsDict setObject:(NSString *)s forKey:@"Headline"]; break;
                    case 110: [nsDict setObject:(NSString *)s forKey:@"Credit"]; break;
                    case 115: [nsDict setObject:(NSString *)s forKey:@"Source"]; break;
                    case 116: [nsDict setObject:(NSString *)s forKey:@"CopyrightNotice"]; break;
                    case 120: [nsDict setObject:(NSString *)s forKey:@"Caption/Abstract"]; break;
                    default: break;
                }
                CFRelease(s);
            }
        }
        pos += dlen;
    }

    if (CFDictionaryGetCount(dict) == 0) {
        CFRelease(dict);
        return NULL;
    }
    return dict;
}

static CFMutableDictionaryRef parse_photoshop_app13(const uint8_t *pay, size_t payLen) {
    /* Photoshop 3.0\0 (14 bytes) followed by 8BIM blocks */
    const char sig[] = "Photoshop 3.0";
    if (payLen < 14 || memcmp(pay, sig, 14) != 0) return NULL;
    size_t pos = 14;
    while (pos + 12 <= payLen) {
        if (memcmp(pay + pos, "8BIM", 4) != 0) break;
        pos += 4;
        uint16_t resID = (uint16_t)(((uint16_t)pay[pos] << 8) | pay[pos + 1]);
        pos += 2;
        uint8_t nameLen = pay[pos];
        size_t nameTotal = 1 + nameLen;
        if (nameTotal & 1) nameTotal++;
        if (pos + nameTotal + 4 > payLen) break;
        pos += nameTotal;
        uint32_t resSize = ((uint32_t)pay[pos] << 24) | ((uint32_t)pay[pos + 1] << 16) |
                           ((uint32_t)pay[pos + 2] << 8) | (uint32_t)pay[pos + 3];
        pos += 4;
        if (pos + resSize > payLen) break;
        if (resID == 0x0404) {
            return _iio_parse_iptc_iim(pay + pos, resSize);
        }
        pos += resSize + (resSize & 1);
    }
    return NULL;
}

CFMutableDictionaryRef _iio_extract_jpeg_iptc_dict(const uint8_t *jpeg, size_t len) {
    if (!jpeg || len < 4 || jpeg[0] != 0xFF || jpeg[1] != 0xD8) return NULL;
    size_t i = 2;
    while (i + 4 <= len) {
        if (jpeg[i] != 0xFF) break;
        uint8_t marker = jpeg[i + 1];
        if (marker == 0xFF) { i++; continue; }
        if (marker == 0xDA || marker == 0xD9) break;
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) { i += 2; continue; }
        uint16_t seglen = (uint16_t)(((uint16_t)jpeg[i + 2] << 8) | jpeg[i + 3]);
        if (seglen < 2 || i + 2 + seglen > len) break;
        if (marker == 0xED) {
            CFMutableDictionaryRef d = parse_photoshop_app13(jpeg + i + 4, seglen - 2);
            if (d) return d;
        }
        i += 2 + seglen;
    }
    return NULL;
}

static void append_iim_record(CFMutableDataRef out, uint8_t ds, CFStringRef str) {
    if (!str || CFGetTypeID(str) != CFStringGetTypeID()) return;
    CFDataRef utf8 = CFStringCreateExternalRepresentation(NULL, str, kCFStringEncodingUTF8, 0);
    if (!utf8) return;
    CFIndex n = CFDataGetLength(utf8);
    if (n > 0 && n <= 32767) {
        uint8_t hdr[5] = { 0x1C, 0x02, ds, (uint8_t)((n >> 8) & 0xFF), (uint8_t)(n & 0xFF) };
        CFDataAppendBytes(out, hdr, 5);
        CFDataAppendBytes(out, CFDataGetBytePtr(utf8), n);
    }
    CFRelease(utf8);
}

CFDataRef _iio_serialize_iptc_iim(CFDictionaryRef iptcDict) {
    if (!iptcDict || CFDictionaryGetCount(iptcDict) == 0) return NULL;
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    if (!out) return NULL;

    /* CodedCharacterSet UTF-8 (1:90 = ESC % G) */
    const uint8_t utf8Marker[8] = { 0x1C, 0x01, 0x5A, 0x00, 0x03, 0x1B, 0x25, 0x47 };
    CFDataAppendBytes(out, utf8Marker, 8);
    /* RecordVersion 2:00 = 4 */
    const uint8_t recVer[7] = { 0x1C, 0x02, 0x00, 0x00, 0x02, 0x00, 0x04 };
    CFDataAppendBytes(out, recVer, 7);

    struct { CFStringRef key; uint8_t ds; BOOL isArr; } map[] = {
        { CFSTR("ObjectName"), 5, NO },
        { CFSTR("Keywords"), 25, YES },
        { CFSTR("DateCreated"), 55, NO },
        { CFSTR("Byline"), 80, YES },
        { CFSTR("BylineTitle"), 85, NO },
        { CFSTR("City"), 90, NO },
        { CFSTR("Province/State"), 95, NO },
        { CFSTR("Country/PrimaryLocationName"), 101, NO },
        { CFSTR("Headline"), 105, NO },
        { CFSTR("Credit"), 110, NO },
        { CFSTR("Source"), 115, NO },
        { CFSTR("CopyrightNotice"), 116, NO },
        { CFSTR("Caption/Abstract"), 120, NO },
    };

    BOOL any = NO;
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        CFTypeRef v = CFDictionaryGetValue(iptcDict, map[i].key);
        if (!v) continue;
        if (CFGetTypeID(v) == CFStringGetTypeID()) {
            append_iim_record(out, map[i].ds, (CFStringRef)v);
            any = YES;
        } else if (CFGetTypeID(v) == CFArrayGetTypeID()) {
            CFArrayRef arr = (CFArrayRef)v;
            CFIndex cnt = CFArrayGetCount(arr);
            for (CFIndex j = 0; j < cnt; j++) {
                CFTypeRef item = CFArrayGetValueAtIndex(arr, j);
                if (item && CFGetTypeID(item) == CFStringGetTypeID()) {
                    append_iim_record(out, map[i].ds, (CFStringRef)item);
                    any = YES;
                }
            }
        }
    }

    if (!any) { CFRelease(out); return NULL; }
    return out;
}

CFDataRef _iio_serialize_iptc_app13(CFDictionaryRef iptcDict) {
    CFDataRef iim = _iio_serialize_iptc_iim(iptcDict);
    if (!iim) return NULL;
    CFIndex iimLen = CFDataGetLength(iim);
    CFMutableDataRef app13 = CFDataCreateMutable(NULL, 14 + 12 + iimLen + 1);
    if (!app13) { CFRelease(iim); return NULL; }
    const uint8_t psHdr[14] = "Photoshop 3.0";
    CFDataAppendBytes(app13, psHdr, 14);
    uint8_t bim[12] = {
        '8', 'B', 'I', 'M',
        0x04, 0x04,
        0x00, 0x00, /* empty Pascal name padded to 2 bytes */
        (uint8_t)((iimLen >> 24) & 0xFF),
        (uint8_t)((iimLen >> 16) & 0xFF),
        (uint8_t)((iimLen >> 8) & 0xFF),
        (uint8_t)(iimLen & 0xFF),
    };
    CFDataAppendBytes(app13, bim, 12);
    CFDataAppendBytes(app13, CFDataGetBytePtr(iim), iimLen);
    if (iimLen & 1) {
        uint8_t pad = 0;
        CFDataAppendBytes(app13, &pad, 1);
    }
    CFRelease(iim);
    return app13;
}
