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
#import <Foundation/NSDecimalNumber.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSError.h>
#import <Foundation/NSException.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSMutableDictionary.h>
#import <Foundation/NSMutableString.h>
#import <Foundation/NSInputStream.h>
#import <Foundation/NSOutputStream.h>
#import <Foundation/NSStream.h>

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <ctype.h>
#include <xlocale.h>

static void appendBytes(NSMutableData *data, const char *bytes, NSUInteger len) {
    [data appendBytes:bytes length:len];
}

static void appendLiteral(NSMutableData *data, const char *s) {
    appendBytes(data, s, strlen(s));
}

static void appendJSONString(NSMutableData *data, NSString *str, NSJSONWritingOptions opt, BOOL *failed) {
    appendLiteral(data, "\"");
    NSUInteger i, n = [str length];
    for (i = 0; i < n; i++) {
        unichar c = [str characterAtIndex:i];
        switch (c) {
            case '"': appendLiteral(data, "\\\""); break;
            case '\\': appendLiteral(data, "\\\\"); break;
            case '/':
                if (opt & NSJSONWritingWithoutEscapingSlashes) appendLiteral(data, "/");
                else appendLiteral(data, "\\/");
                break;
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
                } else if (c >= 0xD800 && c <= 0xDFFF) {
                    if (c <= 0xDBFF && i + 1 < n &&
                        [str characterAtIndex:i + 1] >= 0xDC00 &&
                        [str characterAtIndex:i + 1] <= 0xDFFF) {
                        unsigned long cp = 0x10000 + (((unsigned long)c - 0xD800) << 10)
                            + ([str characterAtIndex:i + 1] - 0xDC00);
                        char utf8[4];
                        utf8[0] = (char)(0xF0 | (cp >> 18));
                        utf8[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
                        utf8[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
                        utf8[3] = (char)(0x80 | (cp & 0x3F));
                        appendBytes(data, utf8, 4);
                        i++;
                    } else {
                        if (failed != NULL) *failed = YES;
                    }
                } else {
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

static void appendIndent(NSMutableData *data, NSUInteger depth) {
    NSUInteger i;
    appendLiteral(data, "\n");
    for (i = 0; i < depth; i++) appendLiteral(data, "  ");
}

/* -------------------------------------------------------------------------
 * Reader.  Behaviour is pinned by tools/tests/E8-json-fuzz.host.txt (host
 * probe, 28 Nov 2026): NSCocoaErrorDomain/3840 with NSDebugDescription
 * "… around line L, column C.", Apple's integer/double NSNumber choice, its
 * acceptance of trailing commas, and its fragment/mutable reading options.
 * The parser reads UTF-8 bytes directly so columns are byte offsets, as on
 * the host.  No Apple binary code is used.
 * ------------------------------------------------------------------------- */

typedef struct {
    const unsigned char *p;
    NSUInteger len, pos;
    NSJSONReadingOptions opt;
    BOOL failed;
    NSString *message;
} JReader;

static void jfail(JReader *r, NSString *reason, NSUInteger at) {
    if (r->failed) return;
    NSUInteger line = 1, col = 0, i;
    for (i = 0; i < at && i < r->len; i++) {
        if (r->p[i] == '\n') { line++; col = 0; } else col++;
    }
    r->message = [NSString stringWithFormat:@"%@ around line %lu, column %lu.",
                  reason, (unsigned long)line, (unsigned long)col];
    r->failed = YES;
}

static void jws(JReader *r) {
    for (;;) {
        while (r->pos < r->len) {
            unsigned char c = r->p[r->pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') r->pos++;
            else break;
        }
        if ((r->opt & NSJSONReadingJSON5Allowed) && r->pos + 1 < r->len &&
            r->p[r->pos] == '/' && r->p[r->pos + 1] == '/') {
            r->pos += 2;
            while (r->pos < r->len && r->p[r->pos] != '\n') r->pos++;
            continue;
        }
        if ((r->opt & NSJSONReadingJSON5Allowed) && r->pos + 1 < r->len &&
            r->p[r->pos] == '/' && r->p[r->pos + 1] == '*') {
            r->pos += 2;
            while (r->pos + 1 < r->len &&
                   !(r->p[r->pos] == '*' && r->p[r->pos + 1] == '/'))
                r->pos++;
            if (r->pos + 1 < r->len) r->pos += 2;
            else r->pos = r->len;
            continue;
        }
        break;
    }
}

static id jvalue(JReader *r, NSUInteger depth);

static id jfinishArray(JReader *r, NSMutableArray *a) {
    if (r->opt & NSJSONReadingMutableContainers) return a;
    return [NSArray arrayWithArray:a];
}

static id jfinishDict(JReader *r, NSMutableDictionary *d) {
    if (r->opt & NSJSONReadingMutableContainers) return d;
    return [NSDictionary dictionaryWithDictionary:d];
}

static id jarray(JReader *r, NSUInteger depth) {
    if (depth + 1 > 513) { jfail(r, @"Invalid value", r->pos); return nil; }
    r->pos++;                       /* '[' */
    NSMutableArray *a = [NSMutableArray arrayWithCapacity:4];
    jws(r);
    if (r->pos < r->len && r->p[r->pos] == ']') { r->pos++; return jfinishArray(r, a); }
    for (;;) {
        id v = jvalue(r, depth + 1);
        if (v == nil) return nil;
        [a addObject:v];
        jws(r);
        if (r->pos >= r->len) { jfail(r, @"Unexpected end of file during JSON parse.", 0); return nil; }
        if (r->p[r->pos] == ']') { r->pos++; break; }
        if (r->p[r->pos] != ',') { jfail(r, @"Invalid value", r->pos); return nil; }
        r->pos++;
        jws(r);
        if (r->pos < r->len && r->p[r->pos] == ']') { r->pos++; break; } /* Apple accepts [1,] */
    }
    return jfinishArray(r, a);
}

static id jstring(JReader *r);

static id jobject(JReader *r, NSUInteger depth) {
    if (depth + 1 > 513) { jfail(r, @"Invalid value", r->pos); return nil; }
    r->pos++;                       /* '{' */
    NSMutableDictionary *d = [NSMutableDictionary dictionaryWithCapacity:4];
    jws(r);
    if (r->pos < r->len && r->p[r->pos] == '}') { r->pos++; return jfinishDict(r, d); }
    for (;;) {
        jws(r);
        if (r->pos >= r->len) { jfail(r, @"Unexpected end of file during JSON parse.", 0); return nil; }
        NSString *key = nil;
        if (r->p[r->pos] == '"' ||
            ((r->opt & NSJSONReadingJSON5Allowed) && r->p[r->pos] == '\'')) {
            key = jstring(r);
        } else if ((r->opt & NSJSONReadingJSON5Allowed) &&
                   (isalpha(r->p[r->pos]) || r->p[r->pos] == '_' || r->p[r->pos] == '$')) {
            NSUInteger kstart = r->pos;
            while (r->pos < r->len && (isalnum(r->p[r->pos]) ||
                   r->p[r->pos] == '_' || r->p[r->pos] == '$'))
                r->pos++;
            key = [[[NSString alloc] initWithBytes:(r->p + kstart)
                length:(r->pos - kstart) encoding:NSUTF8StringEncoding] autorelease];
            if (key == nil) { jfail(r, @"Invalid UTF-8 string", kstart); return nil; }
        } else { jfail(r, @"No string key for value in object", r->pos); return nil; }
        if (key == nil) return nil;
        /* Dictionary keys must be immutable even with NSJSONReadingMutableLeaves:
         * a mutable key whose hash changes cannot be looked up reliably. */
        key = [NSString stringWithString:key];
        jws(r);
        if (r->pos >= r->len || r->p[r->pos] != ':') { jfail(r, @"Invalid value", r->pos); return nil; }
        r->pos++;
        id v = jvalue(r, depth + 1);
        if (v == nil) return nil;
        if ([d objectForKey:key] == nil) [d setObject:v forKey:key]; /* host: first key wins */
        jws(r);
        if (r->pos >= r->len) { jfail(r, @"Unexpected end of file during JSON parse.", 0); return nil; }
        if (r->p[r->pos] == '}') { r->pos++; break; }
        if (r->p[r->pos] != ',') { jfail(r, @"Invalid value", r->pos); return nil; }
        r->pos++;
        jws(r);
        if (r->pos < r->len && r->p[r->pos] == '}') { r->pos++; break; }
    }
    return jfinishDict(r, d);
}

static int jhex(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static NSString *jfinishString(JReader *r, NSMutableString *s) {
    /* host: even NSJSONReadingMutableLeaves returns non-mutable string instances */
    return [NSString stringWithString:s];
}

static NSString *jstring(JReader *r) {
    unsigned char quote = r->p[r->pos];
    BOOL json5 = (r->opt & NSJSONReadingJSON5Allowed) != 0;
    r->pos++;                       /* opening quote */
    NSMutableString *out = [NSMutableString stringWithCapacity:16];
    NSUInteger rawstart = r->pos, rawlen = 0;
#define JFLUSH() do {                                                      \
        if (rawlen) {                                                      \
            NSString *piece = [[[NSString alloc] initWithBytes:(r->p + rawstart) \
                length:rawlen encoding:NSUTF8StringEncoding] autorelease]; \
            if (piece == nil) { jfail(r, @"Invalid UTF-8 string", rawstart); return nil; } \
            [out appendString:piece];                                      \
            rawlen = 0; rawstart = r->pos;                                 \
        }                                                                  \
    } while (0)
    while (r->pos < r->len) {
        unsigned char c = r->p[r->pos];
        if (c == quote) {
            JFLUSH();
            r->pos++;
            return jfinishString(r, out);
        }
        if (c < 0x20) { jfail(r, @"Invalid value", r->pos); return nil; }
        if (c != '\\') { r->pos++; rawlen++; continue; }
        JFLUSH();
        NSUInteger bs = r->pos;
        r->pos++;
        if (r->pos >= r->len) {
            jfail(r, @"Unexpected end of file during string parse.", bs);
            return nil;
        }
        unsigned char e = r->p[r->pos++];
        if (json5 && e == '\n') { rawstart = r->pos; continue; } /* JSON5 line continuation */
        unichar u;
        switch (e) {
            case '"': u = '"'; break;
            case '\\': u = '\\'; break;
            case '/': u = '/'; break;
            case 'b': u = '\b'; break;
            case 'f': u = '\f'; break;
            case 'n': u = '\n'; break;
            case 'r': u = '\r'; break;
            case 't': u = '\t'; break;
            case '\'': if (!json5) { jfail(r, @"Invalid escape sequence", bs); return nil; } u = '\''; break;
            case 'v': if (!json5) { jfail(r, @"Invalid escape sequence", bs); return nil; } u = '\v'; break;
            case '0': if (!json5 || (r->pos < r->len && r->p[r->pos] >= '0' && r->p[r->pos] <= '9')) { jfail(r, @"Invalid escape sequence", bs); return nil; } u = 0; break;
            case 'x': {
                if (!json5) { jfail(r, @"Invalid escape sequence", bs); return nil; }
                unsigned long cp = 0;
                int k;
                for (k = 0; k < 2; k++) {
                    int v = (r->pos < r->len) ? jhex(r->p[r->pos]) : -1;
                    if (v < 0) { jfail(r, @"Invalid hex digit in unicode escape sequence", r->pos); return nil; }
                    cp = cp * 16 + (unsigned long)v;
                    r->pos++;
                }
                u = (unichar)cp;
                break;
            }
            case 'u': {
                unsigned long cp = 0;
                int k;
                for (k = 0; k < 4; k++) {
                    if (r->pos >= r->len) {
                        jfail(r, @"Invalid hex digit in unicode escape sequence", r->pos);
                        return nil;
                    }
                    int v = jhex(r->p[r->pos]);
                    if (v < 0) {
                        jfail(r, @"Invalid hex digit in unicode escape sequence", r->pos);
                        return nil;
                    }
                    cp = cp * 16 + (unsigned long)v;
                    r->pos++;
                }
                unichar chars[2];
                NSUInteger nchars = 1;
                chars[0] = (unichar)cp;
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    unsigned long low = 0;
                    if (r->pos + 6 <= r->len && r->p[r->pos] == '\\' &&
                        r->p[r->pos + 1] == 'u') {
                        r->pos += 2;
                        for (k = 0; k < 4; k++) {
                            int v = (r->pos < r->len) ? jhex(r->p[r->pos]) : -1;
                            if (v < 0) {
                                jfail(r, @"Invalid hex digit in unicode escape sequence", r->pos);
                                return nil;
                            }
                            low = low * 16 + (unsigned long)v;
                            r->pos++;
                        }
                    }
                    if (low < 0xDC00 || low > 0xDFFF) {
                        jfail(r, @"Unexpected end of file during string parse (expected low-surrogate code point but did not find one).", bs);
                        return nil;
                    }
                    unsigned long scalar = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    chars[0] = (unichar)(0xD800 + ((scalar - 0x10000) >> 10));
                    chars[1] = (unichar)(0xDC00 + ((scalar - 0x10000) & 0x3FF));
                    nchars = 2;
                }
                [out appendString:[NSString stringWithCharacters:chars length:nchars]];
                rawstart = r->pos;
                continue;
            }
            default:
                jfail(r, @"Invalid escape sequence", bs);
                return nil;
        }
        rawstart = r->pos;
        [out appendString:[NSString stringWithCharacters:&u length:1]];
    }
    jfail(r, @"Unexpected end of file during string parse.", 0);
    return nil;
#undef JFLUSH
}

static id jliteral(JReader *r, const char *word, id value) {
    size_t n = strlen(word), avail = r->len - r->pos;
    if (avail < n && memcmp(r->p + r->pos, word, avail) == 0) {
        jfail(r, @"Unexpected end of file during JSON parse.", 0);
        return nil;
    }
    if (avail < n || memcmp(r->p + r->pos, word, n) != 0) {
        jfail(r, @"Invalid value", r->pos);
        return nil;
    }
    r->pos += n;
    return value;
}

static id jnumber(JReader *r) {
    NSUInteger start = r->pos;
    if (r->p[r->pos] == '-') r->pos++;
    if (r->pos >= r->len) { jfail(r, @"Unexpected end of file during JSON parse.", 0); return nil; }
    if (r->p[r->pos] == '0') r->pos++;
    else if (r->p[r->pos] >= '1' && r->p[r->pos] <= '9') {
        while (r->pos < r->len && r->p[r->pos] >= '0' && r->p[r->pos] <= '9') r->pos++;
    } else { jfail(r, @"Invalid value", r->pos); return nil; }
    BOOL isDouble = NO;
    if (r->pos < r->len && r->p[r->pos] == '.') {
        isDouble = YES; r->pos++;
        if (r->pos >= r->len || r->p[r->pos] < '0' || r->p[r->pos] > '9') {
            jfail(r, @"Invalid value", r->pos); return nil;
        }
        while (r->pos < r->len && r->p[r->pos] >= '0' && r->p[r->pos] <= '9') r->pos++;
    }
    if (r->pos < r->len && (r->p[r->pos] == 'e' || r->p[r->pos] == 'E')) {
        isDouble = YES; r->pos++;
        if (r->pos < r->len && (r->p[r->pos] == '+' || r->p[r->pos] == '-')) r->pos++;
        if (r->pos >= r->len || r->p[r->pos] < '0' || r->p[r->pos] > '9') {
            jfail(r, @"Invalid value", r->pos); return nil;
        }
        while (r->pos < r->len && r->p[r->pos] >= '0' && r->p[r->pos] <= '9') r->pos++;
    }
    NSUInteger n = r->pos - start;
    char stackbuf[256];
    char *buf = (n < sizeof(stackbuf)) ? stackbuf : (char *)malloc(n + 1);
    if (buf == NULL) { jfail(r, @"Unable to parse number", start); return nil; }
    memcpy(buf, r->p + start, n);
    buf[n] = 0;
    id result = nil;
    if (!isDouble) {
        char *end = NULL;
        errno = 0;
        long long v = strtoll_l(buf, &end, 10, NULL);
        if (errno == 0 && end == buf + n) result = [NSNumber numberWithLongLong:v];
        else if (buf[0] == '-') {
            /* below int64 range: host falls back to NSDecimalNumber */
            NSString *numStr = [[[NSString alloc] initWithBytes:buf length:n encoding:NSUTF8StringEncoding] autorelease];
            result = [NSDecimalNumber decimalNumberWithString:numStr];
        } else {
            errno = 0;
            unsigned long long uv = strtoull_l(buf, &end, 10, NULL);
            if (errno == 0 && end == buf + n) result = [NSNumber numberWithUnsignedLongLong:uv];
            else {
                NSString *numStr = [[[NSString alloc] initWithBytes:buf length:n encoding:NSUTF8StringEncoding] autorelease];
                result = [NSDecimalNumber decimalNumberWithString:numStr];
            }
        }
    }
    if (result == nil) {
        char *end = NULL;
        double d = strtod_l(buf, &end, NULL);
        if (isnan(d) || (d == HUGE_VAL && buf[0] != '-')) jfail(r, @"Number wound up as NaN", start);
        else if (end == buf + n) result = [NSNumber numberWithDouble:d];
        else jfail(r, @"Invalid value", start);
    }
    if (buf != stackbuf) free(buf);
    return result;
}

static id jnumber5(JReader *r) {
    NSUInteger start = r->pos;
    BOOL neg = NO;
    if (r->p[r->pos] == '-' || r->p[r->pos] == '+') { neg = (r->p[r->pos] == '-'); r->pos++; }
    if (r->pos >= r->len) { jfail(r, @"Unexpected end of file during JSON parse.", 0); return nil; }
    if (r->len - r->pos >= 8 && memcmp(r->p + r->pos, "Infinity", 8) == 0) {
        r->pos += 8;
        return [NSNumber numberWithDouble:neg ? -HUGE_VAL : HUGE_VAL];
    }
    if (r->len - r->pos >= 3 && memcmp(r->p + r->pos, "NaN", 3) == 0) {
        r->pos += 3;
        return [NSNumber numberWithDouble:NAN];
    }
    if (r->pos + 1 < r->len && r->p[r->pos] == '0' &&
        (r->p[r->pos + 1] == 'x' || r->p[r->pos + 1] == 'X')) {
        r->pos += 2;
        NSUInteger hstart = r->pos;
        while (r->pos < r->len && jhex(r->p[r->pos]) >= 0) r->pos++;
        if (r->pos == hstart) { jfail(r, @"Invalid value", r->pos); return nil; }
        char stackbuf[256];
        NSUInteger n = r->pos - hstart;
        char *buf = (n < sizeof(stackbuf)) ? stackbuf : (char *)malloc(n + 1);
        if (buf == NULL) { jfail(r, @"Unable to parse number", start); return nil; }
        memcpy(buf, r->p + hstart, n); buf[n] = 0;
        errno = 0;
        unsigned long long uv = strtoull(buf, NULL, 16);
        id result;
        if (errno != 0)
            result = [NSNumber numberWithDouble:neg ? -(double)uv : (double)uv];
        else if (neg && uv <= 9223372036854775807ULL)
            result = [NSNumber numberWithLongLong:-(long long)uv];
        else if (neg)
            result = [NSNumber numberWithDouble:-(double)uv];
        else if (uv <= 9223372036854775807ULL)
            result = [NSNumber numberWithLongLong:(long long)uv];
        else
            result = [NSNumber numberWithUnsignedLongLong:uv];
        if (buf != stackbuf) free(buf);
        return result;
    }
    if (r->p[r->pos] == '0' && r->pos + 1 < r->len &&
        r->p[r->pos + 1] >= '0' && r->p[r->pos + 1] <= '9') {
        jfail(r, @"Invalid value", r->pos); return nil; /* host: JSON5 rejects 01 */
    }
    NSUInteger intDigits = 0, fracDigits = 0;
    while (r->pos < r->len && r->p[r->pos] >= '0' && r->p[r->pos] <= '9') { r->pos++; intDigits++; }
    BOOL isDouble = NO;
    if (r->pos < r->len && r->p[r->pos] == '.') {
        isDouble = YES; r->pos++;
        while (r->pos < r->len && r->p[r->pos] >= '0' && r->p[r->pos] <= '9') { r->pos++; fracDigits++; }
    }
    if (intDigits == 0 && fracDigits == 0) { jfail(r, @"Invalid value", r->pos); return nil; }
    if (r->pos < r->len && (r->p[r->pos] == 'e' || r->p[r->pos] == 'E')) {
        isDouble = YES; r->pos++;
        if (r->pos < r->len && (r->p[r->pos] == '+' || r->p[r->pos] == '-')) r->pos++;
        if (r->pos >= r->len || r->p[r->pos] < '0' || r->p[r->pos] > '9') {
            jfail(r, @"Invalid value", r->pos); return nil;
        }
        while (r->pos < r->len && r->p[r->pos] >= '0' && r->p[r->pos] <= '9') r->pos++;
    }
    NSUInteger n = r->pos - start;
    char stackbuf[256];
    char *buf = (n < sizeof(stackbuf)) ? stackbuf : (char *)malloc(n + 1);
    if (buf == NULL) { jfail(r, @"Unable to parse number", start); return nil; }
    memcpy(buf, r->p + start, n); buf[n] = 0;
    id result = nil;
    if (!isDouble) {
        char *end = NULL;
        errno = 0;
        long long v = strtoll_l(buf, &end, 10, NULL);
        if (errno == 0 && end == buf + n) {
            result = [NSNumber numberWithLongLong:v];
        } else if (buf[0] != '-') {
            errno = 0;
            unsigned long long uv = strtoull_l(buf, &end, 10, NULL);
            if (errno == 0 && end == buf + n)
                result = [NSNumber numberWithUnsignedLongLong:uv];
        }
    }
    if (result == nil) {
        char *end = NULL;
        double d = strtod_l(buf, &end, NULL);
        if (isnan(d) || (d == HUGE_VAL && buf[0] != '-')) jfail(r, @"Number wound up as NaN", start);
        else if (d == -HUGE_VAL && buf[0] != '-') jfail(r, @"Number wound up as NaN", start);
        else if (end == buf + n) result = [NSNumber numberWithDouble:d];
        else jfail(r, @"Invalid value", start);
    }
    if (buf != stackbuf) free(buf);
    return result;
}

static id jvalue(JReader *r, NSUInteger depth) {
    jws(r);
    if (r->pos >= r->len) { jfail(r, @"Unexpected end of file during JSON parse.", 0); return nil; }
    unsigned char c = r->p[r->pos];
    if (c == '{') return jobject(r, depth);
    if (c == '[') return jarray(r, depth);
    if (c == '"') return jstring(r);
    if (c == '\'' && (r->opt & NSJSONReadingJSON5Allowed)) return jstring(r);
    if (c == 'N' && (r->opt & NSJSONReadingJSON5Allowed)) return jnumber5(r);
    if (c == 'I' && (r->opt & NSJSONReadingJSON5Allowed)) return jnumber5(r);
    if (c == 't') return jliteral(r, "true", [NSNumber numberWithBool:YES]);
    if (c == 'f') return jliteral(r, "false", [NSNumber numberWithBool:NO]);
    if (c == 'n') return jliteral(r, "null", [NSNull null]);
    if (c == '-' || (c >= '0' && c <= '9')) return (r->opt & NSJSONReadingJSON5Allowed) ? jnumber5(r) : jnumber(r);
    if (c == '+' && (r->opt & NSJSONReadingJSON5Allowed)) return jnumber5(r);
    if (c == '.' && (r->opt & NSJSONReadingJSON5Allowed)) return jnumber5(r);
    jfail(r, @"Invalid value", r->pos);
    return nil;
}

static id jtldDict(JReader *r) {
    NSMutableDictionary *d = [NSMutableDictionary dictionaryWithCapacity:4];
    for (;;) {
        jws(r);
        if (r->pos >= r->len) break;
        if (r->p[r->pos] != '"') { jfail(r, @"Invalid value", r->pos); return nil; }
        NSString *key = jstring(r);
        if (key == nil) return nil;
        key = [NSString stringWithString:key];
        jws(r);
        if (r->pos >= r->len || r->p[r->pos] != ':') { jfail(r, @"Invalid value", r->pos); return nil; }
        r->pos++;
        id v = jvalue(r, 1);
        if (v == nil) return nil;
        if ([d objectForKey:key] == nil) [d setObject:v forKey:key];
        jws(r);
        if (r->pos >= r->len) break;
        if (r->p[r->pos] != ',') { jfail(r, @"Invalid value", r->pos); return nil; }
        r->pos++;
    }
    return jfinishDict(r, d);
}

static void appendJSONValue(NSMutableData *data, id obj, NSJSONWritingOptions opt, NSUInteger depth, BOOL *failed) {
    if (obj == nil || [obj isKindOfClass:[NSNull class]]) {
        appendLiteral(data, "null");
    } else if ([obj isKindOfClass:[NSString class]]) {
        appendJSONString(data, (NSString *)obj, opt, failed);
    } else if ([obj isKindOfClass:[NSNumber class]]) {
        const char *type = [(NSNumber *)obj objCType];
        BOOL boolean = NO;
        if (type && (strcmp(type, "c") == 0 || strcmp(type, "B") == 0))
            boolean = (CFGetTypeID((CFTypeRef)obj) == CFBooleanGetTypeID());
        if (boolean) {
            appendLiteral(data, [(NSNumber *)obj boolValue] ? "true" : "false");
        } else if (type && (strcmp(type, "d") == 0 || strcmp(type, "f") == 0)) {
            double dv = [(NSNumber *)obj doubleValue];
            if (isnan(dv))
                [NSException raise:NSInvalidArgumentException format:@"Invalid number value (NaN) in JSON write"];
            if (!isfinite(dv))
                [NSException raise:NSInvalidArgumentException format:@"Invalid number value (infinite) in JSON write"];
            char numbuf[64];
            snprintf_l(numbuf, sizeof(numbuf), NULL, "%.17g", dv);
            appendLiteral(data, numbuf);
        } else if (type && (strcmp(type, "Q") == 0 || strcmp(type, "L") == 0 || strcmp(type, "I") == 0 || strcmp(type, "S") == 0 || strcmp(type, "C") == 0)) {
            char numbuf[32];
            snprintf_l(numbuf, sizeof(numbuf), NULL, "%llu", [(NSNumber *)obj unsignedLongLongValue]);
            appendLiteral(data, numbuf);
        } else if (type && (strcmp(type, "q") == 0 || strcmp(type, "l") == 0 || strcmp(type, "i") == 0 || strcmp(type, "s") == 0 || strcmp(type, "c") == 0)) {
            char numbuf[32];
            snprintf_l(numbuf, sizeof(numbuf), NULL, "%lld", [(NSNumber *)obj longLongValue]);
            appendLiteral(data, numbuf);
        } else {
            appendLiteral(data, [[(NSNumber *)obj stringValue] UTF8String]);
        }
    } else if ([obj isKindOfClass:[NSArray class]]) {
        NSArray *a = (NSArray *)obj;
        NSUInteger i, n = [a count];
        BOOL pretty = (opt & NSJSONWritingPrettyPrinted) != 0;
        appendLiteral(data, "[");
        for (i = 0; i < n; i++) {
            if (i) appendLiteral(data, ",");
            if (pretty) appendIndent(data, depth + 1);
            appendJSONValue(data, [a objectAtIndex:i], opt, depth + 1, failed);
        }
        if (pretty && n) appendIndent(data, depth);
        else if (pretty) { appendLiteral(data, "\n\n"); NSUInteger si; for (si = 0; si < depth; si++) appendLiteral(data, "  "); }
        appendLiteral(data, "]");
    } else if ([obj isKindOfClass:[NSDictionary class]]) {
        NSDictionary *d = (NSDictionary *)obj;
        /* Host sorts keys with localizedStandardCompare (numeric-aware,
           case/diacritic-insensitive collation; host probe sorttest2/3). */
        NSArray *keys = (opt & NSJSONWritingSortedKeys)
            ? [[d allKeys] sortedArrayUsingComparator:^NSComparisonResult(id x, id y) { return [x localizedStandardCompare:y]; }]
            : [d allKeys];
        NSUInteger i, n = [keys count];
        BOOL pretty = (opt & NSJSONWritingPrettyPrinted) != 0;
        appendLiteral(data, "{");
        for (i = 0; i < n; i++) {
            id key = [keys objectAtIndex:i];
            if (![key isKindOfClass:[NSString class]])
                [NSException raise:NSInvalidArgumentException format:@"Invalid (non-string) key in JSON dictionary"];
            if (i) appendLiteral(data, ",");
            if (pretty) appendIndent(data, depth + 1);
            appendJSONString(data, (NSString *)key, opt, failed);
            appendLiteral(data, pretty ? " : " : ":");
            appendJSONValue(data, [d objectForKey:key], opt, depth + 1, failed);
        }
        if (pretty && n) appendIndent(data, depth);
        else if (pretty) { appendLiteral(data, "\n\n"); NSUInteger si; for (si = 0; si < depth; si++) appendLiteral(data, "  "); }
        appendLiteral(data, "}");
    } else {
        [NSException raise:NSInvalidArgumentException
                    format:@"Invalid type in JSON write (%@)", [obj class]];
    }
}

/* D5's host-built JSON probe reads the parsed dictionary with `o[@"a"]`.
 * ravyn's NSDictionary does not implement the Foundation subscripting
 * selector yet; supply the one-method compatibility shim here so the
 * unmodified host binary runs.  The proper home is NSDictionary itself
 * (cross-lane request in the E8 handoff). */
@interface NSDictionary (E8KeyedSubscripting)
- (id)objectForKeyedSubscript:(id)key;
@end
@implementation NSDictionary (E8KeyedSubscripting)
- (id)objectForKeyedSubscript:(id)key {
    return [self objectForKey:key];
}
@end

static BOOL isValidJSONValue(id obj, NSUInteger depth) {
    if (obj == nil || depth > 512) return NO;
    if ([obj isKindOfClass:[NSString class]] || [obj isKindOfClass:[NSNull class]]) return YES;
    if ([obj isKindOfClass:[NSNumber class]]) return isfinite([(NSNumber *)obj doubleValue]);
    if ([obj isKindOfClass:[NSArray class]]) {
        for (id v in (NSArray *)obj)
            if (!isValidJSONValue(v, depth + 1)) return NO;
        return YES;
    }
    if ([obj isKindOfClass:[NSDictionary class]]) {
        for (id k in (NSDictionary *)obj) {
            if (![k isKindOfClass:[NSString class]]) return NO;
            if (!isValidJSONValue([(NSDictionary *)obj objectForKey:k], depth + 1)) return NO;
        }
        return YES;
    }
    return NO;
}

@implementation NSJSONSerialization

+ (BOOL)isValidJSONObject:(id)obj {
    if (![obj isKindOfClass:[NSDictionary class]] && ![obj isKindOfClass:[NSArray class]]) return NO;
    return isValidJSONValue(obj, 0);
}

+ (NSData *)dataWithJSONObject:(id)obj options:(NSJSONWritingOptions)opt
                         error:(NSError **)error {
    /* Apple: a top-level value other than NSArray/NSDictionary raises
     * NSInvalidArgumentException ("Invalid top-level type in JSON write").
     * Host probe X5 S6_json_scalar. */
    BOOL container = [obj isKindOfClass:[NSArray class]] || [obj isKindOfClass:[NSDictionary class]];
    if (!container && !(opt & NSJSONWritingFragmentsAllowed))
        [NSException raise:NSInvalidArgumentException
                    format:@"*** +[NSJSONSerialization dataWithJSONObject:options:error:]: Invalid top-level type in JSON write"];
    NSMutableData *data = [NSMutableData dataWithCapacity:64];
    BOOL writeFailed = NO;
    appendJSONValue(data, obj, opt, 0, &writeFailed);
    if (writeFailed) {
        if (error != NULL) {
            NSDictionary *info = [NSDictionary dictionaryWithObjectsAndKeys:
                @"The data couldn\u2019t be written because of an error in the content of the data.", NSLocalizedDescriptionKey, nil];
            *error = [NSError errorWithDomain:NSCocoaErrorDomain code:3852 userInfo:info];
        }
        return nil;
    }
    return data;
}

+ (id)JSONObjectWithData:(NSData *)data options:(NSJSONReadingOptions)opt
                   error:(NSError **)error {
    JReader r;
    r.p = [data bytes];
    r.len = [data length];
    r.pos = 0;
    r.opt = opt;
    r.failed = NO;
    r.message = nil;
    BOOL tld = (opt & NSJSONReadingTopLevelDictionaryAssumed) != 0;
    if (r.len == 0) {
        if (tld) return jfinishDict(&r, [NSMutableDictionary dictionaryWithCapacity:1]);
        r.message = @"Unable to parse empty data.";
        r.failed = YES;
    } else {
        if (r.len >= 3 && r.p[0] == 0xEF && r.p[1] == 0xBB && r.p[2] == 0xBF) r.pos = 3;
        jws(&r);
        if (r.pos >= r.len) {
            if (tld) return jfinishDict(&r, [NSMutableDictionary dictionaryWithCapacity:1]);
            jfail(&r, @"JSON text did not have any content", r.pos);
        }
        else if (tld) {
            if (r.p[r.pos] != '{' && r.p[r.pos] != '"')
                jfail(&r, @"Invalid value", r.pos);
        }
        else if (!(opt & NSJSONReadingAllowFragments) &&
                 r.p[r.pos] != '[' && r.p[r.pos] != '{')
            jfail(&r, @"JSON text did not start with array or object and option to allow fragments not set.", 0);
    }
    if (!r.failed) {
        id result = (tld && r.pos < r.len && r.p[r.pos] == '"') ? jtldDict(&r) : jvalue(&r, 0);
        if (result != nil && !r.failed) {
            jws(&r);
            if (r.pos < r.len)
                jfail(&r, @"Garbage at end", r.pos);
            if (!r.failed) return result;
        }
    }
    /* SDK: FoundationErrors.h NSPropertyListReadCorruptError = 3840; Apple's
     * JSON reader reports that code in NSCocoaErrorDomain with the parsing
     * detail under NSDebugDescription (E8-json-fuzz host probe). */
    if (error != NULL) {
        NSDictionary *info = [NSDictionary dictionaryWithObjectsAndKeys:
            @"The data couldn\u2019t be read because it isn\u2019t in the correct format.", NSLocalizedDescriptionKey,
            (r.message != nil ? r.message : @"Unable to parse JSON data."), @"NSDebugDescription", nil];
        *error = [NSError errorWithDomain:NSCocoaErrorDomain code:3840 userInfo:info];
    }
    return nil;
}

+ (id)JSONObjectWithStream:(NSInputStream *)stream options:(NSJSONReadingOptions)opt
                     error:(NSError **)error {
    if (stream == nil)
        [NSException raise:NSInvalidArgumentException
                    format:@"*** +[NSJSONSerialization JSONObjectWithStream:options:error:]: stream parameter is nil"];
    NSStreamStatus st = [stream streamStatus];
    if (st == NSStreamStatusNotOpen || st == NSStreamStatusClosed || st == NSStreamStatusError)
        [NSException raise:NSInvalidArgumentException
                    format:@"*** +[NSJSONSerialization JSONObjectWithStream:options:error:]: stream is not open for reading"];
    NSMutableData *data = [NSMutableData data];
    unsigned char buf[4096];
    for (;;) {
        NSInteger n = [stream read:buf maxLength:sizeof(buf)];
        if (n <= 0) break;
        [data appendBytes:buf length:(NSUInteger)n];
    }
    return [self JSONObjectWithData:data options:opt error:error];
}

+ (NSInteger)writeJSONObject:(id)obj toStream:(NSOutputStream *)stream
                     options:(NSJSONWritingOptions)opt error:(NSError **)error {
    if (stream == nil)
        [NSException raise:NSInvalidArgumentException
                    format:@"*** +[NSJSONSerialization writeJSONObject:toStream:options:error:]: stream is not open for writing"];
    NSStreamStatus st = [stream streamStatus];
    if (st == NSStreamStatusNotOpen || st == NSStreamStatusClosed || st == NSStreamStatusError)
        [NSException raise:NSInvalidArgumentException
                    format:@"*** +[NSJSONSerialization writeJSONObject:toStream:options:error:]: stream is not open for writing"];
    BOOL container = [obj isKindOfClass:[NSArray class]] || [obj isKindOfClass:[NSDictionary class]];
    if (!container && !(opt & NSJSONWritingFragmentsAllowed))
        [NSException raise:NSInvalidArgumentException
                    format:@"*** +[NSJSONSerialization writeJSONObject:toStream:options:error:]: Invalid top-level type in JSON write"];
    NSData *data = [self dataWithJSONObject:obj options:opt error:error];
    if (data == nil) return -1;
    const unsigned char *bytes = [data bytes];
    NSUInteger len = [data length], off = 0;
    while (off < len) {
        NSInteger n = [stream write:bytes + off maxLength:len - off];
        if (n <= 0) return -1;
        off += (NSUInteger)n;
    }
    return (NSInteger)len;
}

@end
