/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import "IIOExifParser.h"
#import "CGImageProperties.h"
#include <string.h>
#include <stdlib.h>

static inline uint16_t rd16(const uint8_t *p, BOOL le) {
    return le ? (uint16_t)(p[0] | ((uint16_t)p[1] << 8))
              : (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static inline uint32_t rd32(const uint8_t *p, BOOL le) {
    return le ? ((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24))
              : (((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

static size_t tiff_type_size(uint16_t type) {
    switch (type) {
        case 1: case 2: case 6: case 7: return 1;
        case 3: case 8: return 2;
        case 4: case 9: case 11: return 4;
        case 5: case 10: case 12: return 8;
        default: return 0;
    }
}

static CFStringRef read_ascii(const uint8_t *tiff, size_t len, uint32_t count,
                              uint32_t valOff, const uint8_t *inlinePtr) {
    if (count == 0 || count > 65536) return NULL;
    const uint8_t *src = NULL;
    if (count <= 4) {
        src = inlinePtr;
    } else {
        if ((size_t)valOff + count > len) return NULL;
        src = tiff + valOff;
    }
    size_t slen = count;
    while (slen > 0 && (src[slen - 1] == '\0' || src[slen - 1] == ' ')) slen--;
    if (slen == 0) return NULL;
    NSString *ns = [[NSString alloc] initWithBytes:src length:slen encoding:NSUTF8StringEncoding];
    if (!ns) ns = [[NSString alloc] initWithBytes:src length:slen encoding:NSISOLatin1StringEncoding];
    return (CFStringRef)ns;
}

static BOOL read_uint(const uint8_t *tiff, size_t len, BOOL le, uint16_t type,
                      uint32_t count, uint32_t valOff, const uint8_t *inlinePtr,
                      uint32_t *out) {
    if (count < 1) return NO;
    if (type == 3) {
        if (count <= 2) { *out = rd16(inlinePtr, le); return YES; }
        if ((size_t)valOff + 2 > len) return NO;
        *out = rd16(tiff + valOff, le);
        return YES;
    }
    if (type == 4) {
        if (count == 1) { *out = valOff; return YES; }
        if ((size_t)valOff + 4 > len) return NO;
        *out = rd32(tiff + valOff, le);
        return YES;
    }
    if (type == 1) {
        *out = (count <= 4) ? inlinePtr[0] : ((valOff < len) ? tiff[valOff] : 0);
        return YES;
    }
    return NO;
}

static BOOL read_rational(const uint8_t *tiff, size_t len, BOOL le, uint16_t type,
                          uint32_t valOff, double *out) {
    if ((size_t)valOff + 8 > len) return NO;
    if (type == 5) {
        uint32_t num = rd32(tiff + valOff, le);
        uint32_t den = rd32(tiff + valOff + 4, le);
        if (den == 0) return NO;
        *out = (double)num / (double)den;
        return YES;
    }
    if (type == 10) {
        int32_t num = (int32_t)rd32(tiff + valOff, le);
        int32_t den = (int32_t)rd32(tiff + valOff + 4, le);
        if (den == 0) return NO;
        *out = (double)num / (double)den;
        return YES;
    }
    return NO;
}

static void set_int(CFMutableDictionaryRef d, CFStringRef k, int v) {
    NSNumber *n = [[NSNumber alloc] initWithInt:v];
    if (n) { [(NSMutableDictionary *)d setObject:n forKey:(NSString *)k]; [n release]; }
}

static void set_double(CFMutableDictionaryRef d, CFStringRef k, double v) {
    NSNumber *n = [[NSNumber alloc] initWithDouble:v];
    if (n) { [(NSMutableDictionary *)d setObject:n forKey:(NSString *)k]; [n release]; }
}

BOOL _iio_extract_jpeg_exif(const uint8_t *data, size_t len,
                            const uint8_t **outTiff, size_t *outLen) {
    if (!data || len < 4 || data[0] != 0xFF || data[1] != 0xD8) return NO;
    size_t i = 2;
    while (i + 4 <= len) {
        if (data[i] != 0xFF) break;
        uint8_t marker = data[i + 1];
        if (marker == 0xFF) { i++; continue; }
        if (marker == 0xDA || marker == 0xD9) break;
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) { i += 2; continue; }
        uint16_t seglen = (uint16_t)(((uint16_t)data[i + 2] << 8) | data[i + 3]);
        if (seglen < 2 || i + 2 + seglen > len) break;
        size_t payLen = seglen - 2;
        const uint8_t *pay = data + i + 4;
        if (marker == 0xE1 && payLen >= 14 && memcmp(pay, "Exif\0\0", 6) == 0) {
            if (outTiff) *outTiff = pay + 6;
            if (outLen) *outLen = payLen - 6;
            return YES;
        }
        i += 2 + seglen;
    }
    return NO;
}

static void parse_exif_subifd(const uint8_t *tiff, size_t len, BOOL le,
                              uint32_t ifdOff, CFMutableDictionaryRef exif) {
    if ((size_t)ifdOff + 2 > len) return;
    uint16_t n = rd16(tiff + ifdOff, le);
    for (uint16_t i = 0; i < n; i++) {
        size_t eoff = (size_t)ifdOff + 2 + (size_t)i * 12;
        if (eoff + 12 > len) break;
        uint16_t tag = rd16(tiff + eoff, le);
        uint16_t type = rd16(tiff + eoff + 2, le);
        uint32_t count = rd32(tiff + eoff + 4, le);
        uint32_t valOff = rd32(tiff + eoff + 8, le);
        const uint8_t *inl = tiff + eoff + 8;
        if (tiff_type_size(type) == 0) continue;

        double dv = 0;
        uint32_t uv = 0;
        switch (tag) {
            case 0x829A: /* ExposureTime */
                if (read_rational(tiff, len, le, type, valOff, &dv))
                    set_double(exif, CFSTR("ExposureTime"), dv);
                break;
            case 0x829D: /* FNumber */
                if (read_rational(tiff, len, le, type, valOff, &dv))
                    set_double(exif, CFSTR("FNumber"), dv);
                break;
            case 0x8822: /* ExposureProgram */
                if (read_uint(tiff, len, le, type, count, valOff, inl, &uv))
                    set_int(exif, CFSTR("ExposureProgram"), (int)uv);
                break;
            case 0x8827: /* ISOSpeedRatings */
                if (read_uint(tiff, len, le, type, count, valOff, inl, &uv)) {
                    NSNumber *num = [[NSNumber alloc] initWithInt:(int)uv];
                    if (num) {
                        NSArray *arr = [[NSArray alloc] initWithObjects:num, nil];
                        if (arr) { [(NSMutableDictionary *)exif setObject:arr forKey:@"ISOSpeedRatings"]; [arr release]; }
                        [num release];
                    }
                }
                break;
            case 0x9003: { /* DateTimeOriginal */
                CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
                if (s) { [(NSMutableDictionary *)exif setObject:(id)s forKey:@"DateTimeOriginal"]; CFRelease(s); }
                break;
            }
            case 0x9004: { /* DateTimeDigitized */
                CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
                if (s) { [(NSMutableDictionary *)exif setObject:(id)s forKey:@"DateTimeDigitized"]; CFRelease(s); }
                break;
            }
            case 0x9201: /* ShutterSpeedValue */
                if (read_rational(tiff, len, le, type, valOff, &dv))
                    set_double(exif, CFSTR("ShutterSpeedValue"), dv);
                break;
            case 0x9202: /* ApertureValue */
                if (read_rational(tiff, len, le, type, valOff, &dv))
                    set_double(exif, CFSTR("ApertureValue"), dv);
                break;
            case 0x9204: /* ExposureBiasValue */
                if (read_rational(tiff, len, le, type, valOff, &dv))
                    set_double(exif, CFSTR("ExposureBiasValue"), dv);
                break;
            case 0x9207: /* MeteringMode */
                if (read_uint(tiff, len, le, type, count, valOff, inl, &uv))
                    set_int(exif, CFSTR("MeteringMode"), (int)uv);
                break;
            case 0x9209: /* Flash */
                if (read_uint(tiff, len, le, type, count, valOff, inl, &uv))
                    set_int(exif, CFSTR("Flash"), (int)uv);
                break;
            case 0x920A: /* FocalLength */
                if (read_rational(tiff, len, le, type, valOff, &dv))
                    set_double(exif, CFSTR("FocalLength"), dv);
                break;
            case 0xA001: /* ColorSpace */
                if (read_uint(tiff, len, le, type, count, valOff, inl, &uv))
                    set_int(exif, CFSTR("ColorSpace"), (int)uv);
                break;
            case 0xA002: /* PixelXDimension */
                if (read_uint(tiff, len, le, type, count, valOff, inl, &uv))
                    set_int(exif, CFSTR("PixelXDimension"), (int)uv);
                break;
            case 0xA003: /* PixelYDimension */
                if (read_uint(tiff, len, le, type, count, valOff, inl, &uv))
                    set_int(exif, CFSTR("PixelYDimension"), (int)uv);
                break;
            case 0xA433: { /* LensMake */
                CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
                if (s) { [(NSMutableDictionary *)exif setObject:(id)s forKey:@"LensMake"]; CFRelease(s); }
                break;
            }
            case 0xA434: { /* LensModel */
                CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
                if (s) { [(NSMutableDictionary *)exif setObject:(id)s forKey:@"LensModel"]; CFRelease(s); }
                break;
            }
            default: break;
        }
    }
}

static void parse_gps_subifd(const uint8_t *tiff, size_t len, BOOL le,
                             uint32_t ifdOff, CFMutableDictionaryRef gps) {
    if ((size_t)ifdOff + 2 > len) return;
    uint16_t n = rd16(tiff + ifdOff, le);
    for (uint16_t i = 0; i < n; i++) {
        size_t eoff = (size_t)ifdOff + 2 + (size_t)i * 12;
        if (eoff + 12 > len) break;
        uint16_t tag = rd16(tiff + eoff, le);
        uint16_t type = rd16(tiff + eoff + 2, le);
        uint32_t count = rd32(tiff + eoff + 4, le);
        uint32_t valOff = rd32(tiff + eoff + 8, le);
        const uint8_t *inl = tiff + eoff + 8;

        if (tag == 1 || tag == 3 || tag == 29) {
            CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
            if (s) {
                CFStringRef key = (tag == 1) ? CFSTR("LatitudeRef") :
                                  (tag == 3) ? CFSTR("LongitudeRef") : CFSTR("DateStamp");
                [(NSMutableDictionary *)gps setObject:(id)s forKey:(NSString *)key];
                CFRelease(s);
            }
        } else if ((tag == 2 || tag == 4) && type == 5 && count == 3) {
            double deg = 0, min = 0, sec = 0;
            if (read_rational(tiff, len, le, 5, valOff, &deg) &&
                read_rational(tiff, len, le, 5, valOff + 8, &min) &&
                read_rational(tiff, len, le, 5, valOff + 16, &sec)) {
                double dec = deg + min / 60.0 + sec / 3600.0;
                set_double(gps, (tag == 2) ? CFSTR("Latitude") : CFSTR("Longitude"), dec);
            }
        } else if (tag == 5) {
            uint32_t uv = 0;
            if (read_uint(tiff, len, le, type, count, valOff, inl, &uv))
                set_int(gps, CFSTR("AltitudeRef"), (int)uv);
        } else if (tag == 6) {
            double dv = 0;
            if (read_rational(tiff, len, le, type, valOff, &dv))
                set_double(gps, CFSTR("Altitude"), dv);
        }
    }
}

BOOL _iio_parse_exif_tiff_block(const uint8_t *tiff, size_t len,
                                CFMutableDictionaryRef *outTiff,
                                CFMutableDictionaryRef *outExif,
                                CFMutableDictionaryRef *outGPS) {
    if (!tiff || len < 8) return NO;
    BOOL le = NO;
    if (tiff[0] == 'I' && tiff[1] == 'I' && tiff[2] == 42 && tiff[3] == 0) le = YES;
    else if (tiff[0] == 'M' && tiff[1] == 'M' && tiff[2] == 0 && tiff[3] == 42) le = NO;
    else return NO;

    uint32_t ifd0 = rd32(tiff + 4, le);
    if ((size_t)ifd0 + 2 > len) return NO;

    CFMutableDictionaryRef tiffDict = (CFMutableDictionaryRef)[[NSMutableDictionary alloc] init];
    CFMutableDictionaryRef exifDict = (CFMutableDictionaryRef)[[NSMutableDictionary alloc] init];
    CFMutableDictionaryRef gpsDict  = (CFMutableDictionaryRef)[[NSMutableDictionary alloc] init];

    uint16_t n = rd16(tiff + ifd0, le);
    uint32_t exifPtr = 0, gpsPtr = 0;
    for (uint16_t i = 0; i < n; i++) {
        size_t eoff = (size_t)ifd0 + 2 + (size_t)i * 12;
        if (eoff + 12 > len) break;
        uint16_t tag = rd16(tiff + eoff, le);
        uint16_t type = rd16(tiff + eoff + 2, le);
        uint32_t count = rd32(tiff + eoff + 4, le);
        uint32_t valOff = rd32(tiff + eoff + 8, le);
        const uint8_t *inl = tiff + eoff + 8;

        uint32_t uv = 0;
        double dv = 0;
        switch (tag) {
            case 0x010E: {
                CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
                if (s) { [(NSMutableDictionary *)tiffDict setObject:(id)s forKey:@"ImageDescription"]; CFRelease(s); }
                break;
            }
            case 0x010F: {
                CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
                if (s) { [(NSMutableDictionary *)tiffDict setObject:(id)s forKey:@"Make"]; CFRelease(s); }
                break;
            }
            case 0x0110: {
                CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
                if (s) { [(NSMutableDictionary *)tiffDict setObject:(id)s forKey:@"Model"]; CFRelease(s); }
                break;
            }
            case 0x0112:
                if (read_uint(tiff, len, le, type, count, valOff, inl, &uv))
                    set_int(tiffDict, CFSTR("Orientation"), (int)uv);
                break;
            case 0x011A:
                if (read_rational(tiff, len, le, type, valOff, &dv))
                    set_double(tiffDict, CFSTR("XResolution"), dv);
                break;
            case 0x011B:
                if (read_rational(tiff, len, le, type, valOff, &dv))
                    set_double(tiffDict, CFSTR("YResolution"), dv);
                break;
            case 0x0128:
                if (read_uint(tiff, len, le, type, count, valOff, inl, &uv))
                    set_int(tiffDict, CFSTR("ResolutionUnit"), (int)uv);
                break;
            case 0x0131: {
                CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
                if (s) { [(NSMutableDictionary *)tiffDict setObject:(id)s forKey:@"Software"]; CFRelease(s); }
                break;
            }
            case 0x0132: {
                CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
                if (s) { [(NSMutableDictionary *)tiffDict setObject:(id)s forKey:@"DateTime"]; CFRelease(s); }
                break;
            }
            case 0x013B: {
                CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
                if (s) { [(NSMutableDictionary *)tiffDict setObject:(id)s forKey:@"Artist"]; CFRelease(s); }
                break;
            }
            case 0x8298: {
                CFStringRef s = read_ascii(tiff, len, count, valOff, inl);
                if (s) { [(NSMutableDictionary *)tiffDict setObject:(id)s forKey:@"Copyright"]; CFRelease(s); }
                break;
            }
            case 0x8769:
                read_uint(tiff, len, le, type, count, valOff, inl, &exifPtr);
                break;
            case 0x8825:
                read_uint(tiff, len, le, type, count, valOff, inl, &gpsPtr);
                break;
            default: break;
        }
    }

    if (exifPtr > 0 && exifPtr < len) parse_exif_subifd(tiff, len, le, exifPtr, exifDict);
    if (gpsPtr > 0 && gpsPtr < len) parse_gps_subifd(tiff, len, le, gpsPtr, gpsDict);

    BOOL any = (CFDictionaryGetCount(tiffDict) > 0 ||
                CFDictionaryGetCount(exifDict) > 0 ||
                CFDictionaryGetCount(gpsDict) > 0);
    if (outTiff) *outTiff = tiffDict; else CFRelease(tiffDict);
    if (outExif) *outExif = exifDict; else CFRelease(exifDict);
    if (outGPS)  *outGPS  = gpsDict;  else CFRelease(gpsDict);
    return any;
}

static void merge_subdict(CFMutableDictionaryRef props, CFStringRef key, CFDictionaryRef src) {
    if (!src || CFDictionaryGetCount(src) == 0) return;
    NSMutableDictionary *mp = (NSMutableDictionary *)props;
    NSDictionary *existing = [mp objectForKey:(NSString *)key];
    NSMutableDictionary *dst = (existing && [existing isKindOfClass:[NSDictionary class]])
        ? [existing mutableCopy]
        : [[NSMutableDictionary alloc] init];
    NSDictionary *nsSrc = (NSDictionary *)src;
    for (id k in nsSrc) {
        id cur = [dst objectForKey:k];
        id val = [nsSrc objectForKey:k];
        if (!cur || ([val isKindOfClass:[NSArray class]] && ![cur isKindOfClass:[NSArray class]])) {
            [dst setObject:val forKey:k];
        }
    }
    [mp setObject:dst forKey:(NSString *)key];
    [dst release];
}

void _iio_merge_exif_into_properties(const uint8_t *tiff, size_t len,
                                     CFMutableDictionaryRef props) {
    if (!tiff || !props || len < 8) return;
    CFMutableDictionaryRef tiffD = NULL, exifD = NULL, gpsD = NULL;
    if (!_iio_parse_exif_tiff_block(tiff, len, &tiffD, &exifD, &gpsD)) {
        if (tiffD) CFRelease(tiffD);
        if (exifD) CFRelease(exifD);
        if (gpsD)  CFRelease(gpsD);
        return;
    }
    if (tiffD) {
        merge_subdict(props, CFSTR("{TIFF}"), tiffD);
        id orient = [(NSDictionary *)tiffD objectForKey:@"Orientation"];
        if (orient && ![(NSDictionary *)props objectForKey:@"Orientation"])
            [(NSMutableDictionary *)props setObject:orient forKey:@"Orientation"];
        CFRelease(tiffD);
    }
    if (exifD) {
        merge_subdict(props, CFSTR("{Exif}"), exifD);
        CFRelease(exifD);
    }
    if (gpsD) {
        merge_subdict(props, CFSTR("{GPS}"), gpsD);
        CFRelease(gpsD);
    }
}
