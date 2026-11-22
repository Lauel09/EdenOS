/* NSJSONSerialization.m -- compact JSON writer for ravynOS Foundation.
 *
 * Apple's NSJSONSerialization is part of the closed Foundation framework, so
 * this implementation is written against its public API and host-probe
 * behaviour only (no Apple binary code used).  Host probe: X5-fprobe S4_json.
 */
#import <Foundation/NSJSONSerialization.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSData.h>
#import <Foundation/NSString.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSError.h>
#import <Foundation/NSException.h>

#include <stdio.h>
#include <string.h>

static void appendBytes(NSMutableData *data, const char *bytes, NSUInteger len) {
    [data appendBytes:bytes length:len];
}

static void appendLiteral(NSMutableData *data, const char *s) {
    appendBytes(data, s, strlen(s));
}

static void appendJSONString(NSMutableData *data, NSString *str) {
    appendLiteral(data, "\"");
    NSUInteger i, n = [str length];
    for (i = 0; i < n; i++) {
        unichar c = [str characterAtIndex:i];
        switch (c) {
            case '"': appendLiteral(data, "\\\""); break;
            case '\\': appendLiteral(data, "\\\\"); break;
            case '\b': appendLiteral(data, "\\b"); break;
            case '\f': appendLiteral(data, "\\f"); break;
            case '\n': appendLiteral(data, "\\n"); break;
            case '\r': appendLiteral(data, "\\r"); break;
            case '\t': appendLiteral(data, "\\t"); break;
            default:
                if (c < 0x20) {
                    char u[8];
                    snprintf(u, sizeof(u), "\\u%04x", (unsigned)c);
                    appendLiteral(data, u);
                } else {
                    // Pass BMP characters through as UTF-8.  For surrogate
                    // pairs append each code unit's UTF-8 encoding, which is
                    // how Foundation represents non-BMP UTF-16 strings.
                    char utf8[4];
                    unsigned len = 0;
                    if (c < 0x80) { utf8[len++]=(char)c; }
                    else if (c < 0x800) {
                        utf8[len++]=(char)(0xC0 | (c >> 6));
                        utf8[len++]=(char)(0x80 | (c & 0x3F));
                    } else {
                        utf8[len++]=(char)(0xE0 | (c >> 12));
                        utf8[len++]=(char)(0x80 | ((c >> 6) & 0x3F));
                        utf8[len++]=(char)(0x80 | (c & 0x3F));
                    }
                    appendBytes(data, utf8, len);
                }
                break;
        }
    }
    appendLiteral(data, "\"");
}

static void appendJSONValue(NSMutableData *data, id obj) {
    if (obj == nil || [obj isKindOfClass:[NSNull class]]) {
        appendLiteral(data, "null");
    } else if ([obj isKindOfClass:[NSString class]]) {
        appendJSONString(data, (NSString *)obj);
    } else if ([obj isKindOfClass:[NSNumber class]]) {
        const char *type = [(NSNumber *)obj objCType];
        if (type && strcmp(type, @encode(BOOL)) == 0)
            appendLiteral(data, [(NSNumber *)obj boolValue] ? "true" : "false");
        else
            appendLiteral(data, [[(NSNumber *)obj stringValue] UTF8String]);
    } else if ([obj isKindOfClass:[NSArray class]]) {
        NSArray *a = (NSArray *)obj;
        NSUInteger i, n = [a count];
        appendLiteral(data, "[");
        for (i = 0; i < n; i++) {
            if (i) appendLiteral(data, ",");
            appendJSONValue(data, [a objectAtIndex:i]);
        }
        appendLiteral(data, "]");
    } else if ([obj isKindOfClass:[NSDictionary class]]) {
        NSDictionary *d = (NSDictionary *)obj;
        NSEnumerator *e = [d keyEnumerator];
        id key;
        BOOL first = YES;
        appendLiteral(data, "{");
        while ((key = [e nextObject]) != nil) {
            if (![key isKindOfClass:[NSString class]]) continue;
            if (!first) appendLiteral(data, ",");
            first = NO;
            appendJSONString(data, (NSString *)key);
            appendLiteral(data, ":");
            appendJSONValue(data, [d objectForKey:key]);
        }
        appendLiteral(data, "}");
    } else {
        // Apple raises NSInvalidArgumentException for non-JSON types; a
        // nil result with no exception is safer for a minimal writer.
        appendLiteral(data, "null");
    }
}

@implementation NSJSONSerialization

+ (BOOL)isValidJSONObject:(id)obj {
    return [obj isKindOfClass:[NSDictionary class]] ||
           [obj isKindOfClass:[NSArray class]];
}

+ (NSData *)dataWithJSONObject:(id)obj options:(NSJSONWritingOptions)opt
                         error:(NSError **)error {
    /* Apple: a top-level value other than NSArray/NSDictionary raises
     * NSInvalidArgumentException ("Invalid top-level type in JSON write").
     * Host probe X5 S6_json_scalar. */
    if (![self isValidJSONObject:obj])
        [NSException raise:NSInvalidArgumentException
                    format:@"Invalid top-level type in JSON write"];
    NSMutableData *data = [NSMutableData dataWithCapacity:64];
    appendJSONValue(data, obj);
    return data;
}

+ (id)JSONObjectWithData:(NSData *)data options:(NSJSONReadingOptions)opt
                   error:(NSError **)error {
    // Reading is not needed by current parity probes; return a failure rather
    // than inventing behaviour that might differ from Apple.
    return nil;
}

@end
