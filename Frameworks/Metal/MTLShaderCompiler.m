/*
 * MTLShaderCompiler.m - Clean-room MSL preprocessor, function-constant
 *                       evaluator, helper inliner, and lazy per-function
 *                       normalizer for EdenOS Metal.framework.
 *
 * Allows Metal 2.x / C++14 MSL libraries (such as ANGLE Metal's internal
 * shader library and translated GLSL->MSL shaders) to compile lazily per
 * entry point through libeden_vkmetal's MSL->SPIR-V pipeline.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import "MTLShaderCompiler.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is_ident_c(int c) {
    return isalnum((unsigned char)c) || c == '_';
}

/* Strip line and block comments while preserving newlines. */
static NSString *strip_comments_msl(NSString *src) {
    const char *s = [src UTF8String];
    if (!s) return @"";
    size_t len = strlen(s);
    char *out = (char *)malloc(len + 1);
    if (!out) return src;
    size_t j = 0;
    for (size_t i = 0; i < len; ) {
        if (i + 1 < len && s[i] == '/' && s[i + 1] == '/') {
            i += 2;
            while (i < len && s[i] != '\n') i++;
        } else if (i + 1 < len && s[i] == '/' && s[i + 1] == '*') {
            i += 2;
            while (i + 1 < len && !(s[i] == '*' && s[i + 1] == '/')) {
                if (s[i] == '\n') out[j++] = '\n';
                i++;
            }
            if (i + 1 < len) i += 2;
        } else {
            out[j++] = s[i++];
        }
    }
    out[j] = '\0';
    NSString *res = [NSString stringWithUTF8String:out];
    free(out);
    return res ? res : @"";
}

static NSString *replace_ident_str(NSString *src, NSString *from, NSString *to) {
    const char *s = [src UTF8String];
    const char *f = [from UTF8String];
    const char *t = [to UTF8String];
    if (!s || !f || !t || !*f) return src;
    size_t slen = strlen(s);
    size_t flen = strlen(f);
    NSMutableString *out = [NSMutableString stringWithCapacity:slen + 32];
    size_t i = 0;
    while (i < slen) {
        if (i + flen <= slen &&
            memcmp(s + i, f, flen) == 0 &&
            (i == 0 || !is_ident_c(s[i - 1])) &&
            (i + flen == slen || !is_ident_c(s[i + flen]))) {
            if (i > 0 && s[i - 1] == '.') {
                [out appendFormat:@"%c", s[i++]];
                continue;
            }
            [out appendString:to];
            i += flen;
        } else {
            size_t start = i++;
            while (i < slen && s[i] != f[0]) i++;
            NSString *chunk = [[NSString alloc] initWithBytes:(s + start)
                                                       length:(i - start)
                                                     encoding:NSUTF8StringEncoding];
            if (chunk) {
                [out appendString:chunk];
                [chunk release];
            }
        }
    }
    return out;
}

/* Replace identifier even after '.' (for renaming gl_Position -> _eden_Position everywhere). */
static NSString *replace_ident_any_str(NSString *src, NSString *from, NSString *to) {
    const char *s = [src UTF8String];
    const char *f = [from UTF8String];
    const char *t = [to UTF8String];
    if (!s || !f || !t || !*f) return src;
    size_t slen = strlen(s);
    size_t flen = strlen(f);
    NSMutableString *out = [NSMutableString stringWithCapacity:slen + 32];
    size_t i = 0;
    while (i < slen) {
        if (i + flen <= slen &&
            memcmp(s + i, f, flen) == 0 &&
            (i == 0 || !is_ident_c(s[i - 1])) &&
            (i + flen == slen || !is_ident_c(s[i + flen]))) {
            [out appendString:to];
            i += flen;
        } else {
            size_t start = i++;
            while (i < slen && s[i] != f[0]) i++;
            NSString *chunk = [[NSString alloc] initWithBytes:(s + start)
                                                       length:(i - start)
                                                     encoding:NSUTF8StringEncoding];
            if (chunk) {
                [out appendString:chunk];
                [chunk release];
            }
        }
    }
    return out;
}

/* Split a comma-separated list respecting (), [], <>, {} nesting. */
static NSArray<NSString *> *split_top_level_csv(NSString *text) {
    const char *s = [text UTF8String];
    if (!s) return [NSArray array];
    size_t len = strlen(s);
    NSMutableArray *res = [NSMutableArray array];
    int depth = 0;
    size_t start = 0;
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        if (c == '(' || c == '[' || c == '<' || c == '{') depth++;
        else if (c == ')' || c == ']' || c == '>' || c == '}') { if (depth > 0) depth--; }
        else if (c == ',' && depth == 0) {
            NSString *part = [[[NSString alloc] initWithBytes:(s + start)
                                                       length:(i - start)
                                                     encoding:NSUTF8StringEncoding] autorelease];
            part = [part stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
            if ([part length] > 0) [res addObject:part];
            start = i + 1;
        }
    }
    NSString *tail = [[[NSString alloc] initWithBytes:(s + start)
                                               length:(len - start)
                                             encoding:NSUTF8StringEncoding] autorelease];
    tail = [tail stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if ([tail length] > 0) [res addObject:tail];
    return res;
}

/* ------------------------------------------------------------------------- */
/* Preprocessor (#if / #ifdef / #define object & function-like macros)       */
/* ------------------------------------------------------------------------- */

@interface EdenFuncMacro : NSObject {
@public
    NSArray<NSString *> *_params;
    NSString *_body;
}
@end
@implementation EdenFuncMacro
- (void)dealloc {
    [_params release];
    [_body release];
    [super dealloc];
}
@end

static void skip_ws(const char **p) {
    while (**p && (**p == ' ' || **p == '\t' || **p == '\r')) (*p)++;
}

static long long parse_or(const char **p, NSDictionary *defs);

static long long parse_primary(const char **p, NSDictionary *defs) {
    skip_ws(p);
    if (**p == '(') {
        (*p)++;
        long long v = parse_or(p, defs);
        skip_ws(p);
        if (**p == ')') (*p)++;
        return v;
    }
    if (**p == '!') {
        (*p)++;
        return !parse_primary(p, defs);
    }
    if (**p == '-') {
        (*p)++;
        return -parse_primary(p, defs);
    }
    if (**p == '+') {
        (*p)++;
        return parse_primary(p, defs);
    }
    if (strncmp(*p, "defined", 7) == 0 && !is_ident_c((*p)[7])) {
        *p += 7;
        skip_ws(p);
        int paren = 0;
        if (**p == '(') { paren = 1; (*p)++; skip_ws(p); }
        const char *st = *p;
        while (**p && is_ident_c(**p)) (*p)++;
        NSString *name = [[[NSString alloc] initWithBytes:st
                                                   length:(NSUInteger)(*p - st)
                                                 encoding:NSUTF8StringEncoding] autorelease];
        if (paren) {
            skip_ws(p);
            if (**p == ')') (*p)++;
        }
        return (name && [defs objectForKey:name] != nil) ? 1 : 0;
    }
    if (isdigit((unsigned char)**p)) {
        char *end = NULL;
        long long v = strtoll(*p, &end, 0);
        while (end && (*end == 'u' || *end == 'U' || *end == 'l' || *end == 'L')) end++;
        *p = end ? end : (*p + 1);
        return v;
    }
    if (is_ident_c(**p)) {
        const char *st = *p;
        while (**p && is_ident_c(**p)) (*p)++;
        NSString *name = [[[NSString alloc] initWithBytes:st
                                                   length:(NSUInteger)(*p - st)
                                                 encoding:NSUTF8StringEncoding] autorelease];
        if (!name) return 0;
        id val = [defs objectForKey:name];
        if (!val) return 0;
        NSString *sval = [val isKindOfClass:[NSString class]] ? (NSString *)val : [val description];
        const char *cs = [sval UTF8String];
        if (!cs || !*cs) return 0;
        char *end = NULL;
        long long num = strtoll(cs, &end, 0);
        if (end != cs) return num;
        if (strcmp(cs, "true") == 0) return 1;
        return 0;
    }
    return 0;
}

static long long parse_cmp(const char **p, NSDictionary *defs) {
    long long lhs = parse_primary(p, defs);
    for (;;) {
        skip_ws(p);
        if (strncmp(*p, "==", 2) == 0) { *p += 2; lhs = (lhs == parse_primary(p, defs)); }
        else if (strncmp(*p, "!=", 2) == 0) { *p += 2; lhs = (lhs != parse_primary(p, defs)); }
        else if (strncmp(*p, ">=", 2) == 0) { *p += 2; lhs = (lhs >= parse_primary(p, defs)); }
        else if (strncmp(*p, "<=", 2) == 0) { *p += 2; lhs = (lhs <= parse_primary(p, defs)); }
        else if (**p == '>' && (*p)[1] != '>') { (*p)++; lhs = (lhs > parse_primary(p, defs)); }
        else if (**p == '<' && (*p)[1] != '<') { (*p)++; lhs = (lhs < parse_primary(p, defs)); }
        else break;
    }
    return lhs;
}

static long long parse_and(const char **p, NSDictionary *defs) {
    long long lhs = parse_cmp(p, defs);
    for (;;) {
        skip_ws(p);
        if (strncmp(*p, "&&", 2) == 0) {
            *p += 2;
            long long rhs = parse_cmp(p, defs);
            lhs = (lhs && rhs) ? 1 : 0;
        } else break;
    }
    return lhs;
}

static long long parse_or(const char **p, NSDictionary *defs) {
    long long lhs = parse_and(p, defs);
    for (;;) {
        skip_ws(p);
        if (strncmp(*p, "||", 2) == 0) {
            *p += 2;
            long long rhs = parse_and(p, defs);
            lhs = (lhs || rhs) ? 1 : 0;
        } else break;
    }
    return lhs;
}

static long long eval_pp_expr(const char *expr, NSDictionary *defs) {
    const char *p = expr;
    return parse_or(&p, defs);
}

/* Expand function-like macro invocations `NAME(args...)` in a line. */
static NSString *expand_func_macros_in_line(NSString *line, NSDictionary *funcMacros) {
    if ([funcMacros count] == 0) return line;
    NSString *cur = line;
    for (NSString *mname in funcMacros) {
        if ([cur rangeOfString:mname].location == NSNotFound) continue;
        EdenFuncMacro *fm = [funcMacros objectForKey:mname];
        const char *mn = [mname UTF8String];
        size_t mnlen = strlen(mn);
        for (int guard = 0; guard < 16; guard++) {
            const char *s = [cur UTF8String];
            size_t slen = strlen(s);
            const char *hit = NULL;
            size_t pos = 0;
            while (pos + mnlen < slen) {
                const char *cand = strstr(s + pos, mn);
                if (!cand) break;
                size_t off = (size_t)(cand - s);
                if ((off == 0 || !is_ident_c(s[off - 1])) &&
                    (off + mnlen < slen && !is_ident_c(s[off + mnlen]))) {
                    size_t j = off + mnlen;
                    while (j < slen && (s[j] == ' ' || s[j] == '\t')) j++;
                    if (j < slen && s[j] == '(') {
                        hit = cand;
                        break;
                    }
                }
                pos = off + mnlen;
            }
            if (!hit) break;
            size_t off = (size_t)(hit - s);
            size_t lp = off + mnlen;
            while (lp < slen && s[lp] != '(') lp++;
            int pdepth = 1;
            size_t j = lp + 1;
            while (j < slen && pdepth > 0) {
                if (s[j] == '(') pdepth++;
                else if (s[j] == ')') pdepth--;
                j++;
            }
            if (pdepth != 0) break;
            NSString *argStr = [[[NSString alloc] initWithBytes:(s + lp + 1)
                                                         length:((j - 1) - (lp + 1))
                                                       encoding:NSUTF8StringEncoding] autorelease];
            NSArray<NSString *> *args = split_top_level_csv(argStr);
            NSString *expanded = fm->_body;
            NSUInteger n = [fm->_params count];
            for (NSUInteger k = 0; k < n && k < [args count]; k++) {
                expanded = replace_ident_str(expanded, [fm->_params objectAtIndex:k], [args objectAtIndex:k]);
            }
            NSString *prefix = [[[NSString alloc] initWithBytes:s length:off encoding:NSUTF8StringEncoding] autorelease];
            NSString *suffix = [NSString stringWithUTF8String:(s + j)];
            cur = [NSString stringWithFormat:@"%@%@%@", prefix, expanded, suffix];
        }
    }
    return cur;
}

/* Preprocess #if/#ifdef/#ifndef/#elif/#else/#endif/#define/#undef and expand macros on active lines. */
static NSString *preprocess_msl(NSString *src, NSDictionary *macros) {
    NSMutableDictionary *defs = [NSMutableDictionary dictionary];
    NSMutableDictionary *funcMacros = [NSMutableDictionary dictionary];
    [defs setObject:@"230" forKey:@"__METAL_VERSION__"];
    [defs setObject:@"1" forKey:@"__METAL_MACOS__"];
    for (id k in macros) {
        NSString *ks = [k description];
        id v = [macros objectForKey:k];
        NSString *vs = v ? [v description] : @"1";
        if (ks) [defs setObject:vs forKey:ks];
    }

    NSArray *lines = [src componentsSeparatedByString:@"\n"];
    NSMutableString *out = [NSMutableString stringWithCapacity:[src length]];
    int stackActive[64];
    int stackTaken[64];
    int depth = 0;
    stackActive[0] = 1;
    stackTaken[0] = 1;

    for (NSString *rawLine in lines) {
        NSString *trimmed = [rawLine stringByTrimmingCharactersInSet:
            [NSCharacterSet whitespaceCharacterSet]];
        if ([trimmed hasPrefix:@"#"]) {
            const char *p = [[trimmed substringFromIndex:1] UTF8String];
            if (!p) continue;
            skip_ws(&p);
            const char *kwStart = p;
            while (*p && is_ident_c(*p)) p++;
            size_t kwLen = (size_t)(p - kwStart);
            skip_ws(&p);

            int parentActive = stackActive[depth];
            if (kwLen == 5 && strncmp(kwStart, "ifdef", 5) == 0) {
                const char *st = p;
                while (*p && is_ident_c(*p)) p++;
                NSString *name = [[[NSString alloc] initWithBytes:st length:(NSUInteger)(p - st)
                                                         encoding:NSUTF8StringEncoding] autorelease];
                int cond = (name && ([defs objectForKey:name] != nil || [funcMacros objectForKey:name] != nil)) ? 1 : 0;
                if (depth + 1 < 64) {
                    depth++;
                    stackActive[depth] = parentActive && cond;
                    stackTaken[depth] = cond;
                }
            } else if (kwLen == 6 && strncmp(kwStart, "ifndef", 6) == 0) {
                const char *st = p;
                while (*p && is_ident_c(*p)) p++;
                NSString *name = [[[NSString alloc] initWithBytes:st length:(NSUInteger)(p - st)
                                                         encoding:NSUTF8StringEncoding] autorelease];
                int cond = (name && [defs objectForKey:name] == nil && [funcMacros objectForKey:name] == nil) ? 1 : 0;
                if (depth + 1 < 64) {
                    depth++;
                    stackActive[depth] = parentActive && cond;
                    stackTaken[depth] = cond;
                }
            } else if (kwLen == 2 && strncmp(kwStart, "if", 2) == 0) {
                int cond = parentActive ? (eval_pp_expr(p, defs) != 0) : 0;
                if (depth + 1 < 64) {
                    depth++;
                    stackActive[depth] = parentActive && cond;
                    stackTaken[depth] = cond;
                }
            } else if (kwLen == 4 && strncmp(kwStart, "elif", 4) == 0) {
                if (depth > 0) {
                    int pAct = stackActive[depth - 1];
                    if (stackTaken[depth] || !pAct) {
                        stackActive[depth] = 0;
                    } else {
                        int cond = (eval_pp_expr(p, defs) != 0);
                        stackActive[depth] = cond;
                        if (cond) stackTaken[depth] = 1;
                    }
                }
            } else if (kwLen == 4 && strncmp(kwStart, "else", 4) == 0) {
                if (depth > 0) {
                    int pAct = stackActive[depth - 1];
                    stackActive[depth] = (pAct && !stackTaken[depth]) ? 1 : 0;
                    stackTaken[depth] = 1;
                }
            } else if (kwLen == 5 && strncmp(kwStart, "endif", 5) == 0) {
                if (depth > 0) depth--;
            } else if (parentActive && kwLen == 6 && strncmp(kwStart, "define", 6) == 0) {
                const char *st = p;
                while (*p && is_ident_c(*p)) p++;
                NSString *name = [[[NSString alloc] initWithBytes:st length:(NSUInteger)(p - st)
                                                         encoding:NSUTF8StringEncoding] autorelease];
                if (name && [name length] > 0) {
                    if (*p == '(') {
                        const char *rp = strchr(p + 1, ')');
                        if (rp) {
                            NSString *pstr = [[[NSString alloc] initWithBytes:(p + 1)
                                                                       length:(size_t)(rp - (p + 1))
                                                                     encoding:NSUTF8StringEncoding] autorelease];
                            const char *bp = rp + 1;
                            skip_ws(&bp);
                            EdenFuncMacro *fm = [[EdenFuncMacro alloc] init];
                            fm->_params = [split_top_level_csv(pstr) retain];
                            fm->_body = [[NSString stringWithUTF8String:bp] copy];
                            [funcMacros setObject:fm forKey:name];
                            [fm release];
                        }
                    } else {
                        skip_ws(&p);
                        NSString *val = [NSString stringWithUTF8String:p];
                        [defs setObject:(val ? val : @"") forKey:name];
                    }
                }
            } else if (parentActive && kwLen == 5 && strncmp(kwStart, "undef", 5) == 0) {
                const char *st = p;
                while (*p && is_ident_c(*p)) p++;
                NSString *name = [[[NSString alloc] initWithBytes:st length:(NSUInteger)(p - st)
                                                         encoding:NSUTF8StringEncoding] autorelease];
                if (name) {
                    [defs removeObjectForKey:name];
                    [funcMacros removeObjectForKey:name];
                }
            }
            [out appendString:@"\n"];
            continue;
        }

        if (stackActive[depth]) {
            NSString *line = rawLine;
            if ([funcMacros count] > 0) {
                line = expand_func_macros_in_line(line, funcMacros);
            }
            /* Expand user-defined object-like macros (skip built-in __METAL_* macros). */
            for (NSString *mname in defs) {
                if ([mname hasPrefix:@"__METAL_"]) continue;
                if ([line rangeOfString:mname].location != NSNotFound) {
                    NSString *mval = [defs objectForKey:mname];
                    if (mval && ![mval isEqualToString:mname]) {
                        line = replace_ident_str(line, mname, mval);
                    }
                }
            }
            [out appendString:line];
            [out appendString:@"\n"];
        }
    }
    return out;
}

/* ------------------------------------------------------------------------- */
/* Function Constants                                                        */
/* ------------------------------------------------------------------------- */

static NSString *format_constant_literal(MTLFunctionConstantValues *constants,
                                         NSUInteger index,
                                         const char *mslType,
                                         BOOL *outDefined) {
    MTLDataType dtype = MTLDataTypeNone;
    const void *bytes = NULL;
    size_t len = 0;
    if (constants && _EdenMTLConstantValueForIndex(constants, index, &dtype, &bytes, &len) && bytes) {
        if (outDefined) *outDefined = YES;
        if (dtype == MTLDataTypeBool && len >= 1) {
            return (*(const uint8_t *)bytes) ? @"true" : @"false";
        }
        if ((dtype == MTLDataTypeUInt || dtype == MTLDataTypeUShort || dtype == MTLDataTypeUChar) && len >= 1) {
            uint32_t v = 0;
            if (len >= 4) memcpy(&v, bytes, 4);
            else if (len >= 2) { uint16_t u16 = 0; memcpy(&u16, bytes, 2); v = u16; }
            else v = *(const uint8_t *)bytes;
            return [NSString stringWithFormat:@"%uu", v];
        }
        if ((dtype == MTLDataTypeInt || dtype == MTLDataTypeShort || dtype == MTLDataTypeChar) && len >= 1) {
            int32_t v = 0;
            if (len >= 4) memcpy(&v, bytes, 4);
            else if (len >= 2) { int16_t s16 = 0; memcpy(&s16, bytes, 2); v = s16; }
            else v = *(const int8_t *)bytes;
            return [NSString stringWithFormat:@"%d", v];
        }
        if (dtype == MTLDataTypeFloat && len >= 4) {
            float v = 0.0f;
            memcpy(&v, bytes, 4);
            return [NSString stringWithFormat:@"%.9g", (double)v];
        }
    }
    if (outDefined) *outDefined = NO;
    if (mslType && strstr(mslType, "bool") != NULL) return @"false";
    if (mslType && strstr(mslType, "float") != NULL) return @"0.0";
    return @"0";
}

static NSString *substitute_function_constants(NSString *src, MTLFunctionConstantValues *constants) {
    const char *s = [src UTF8String];
    if (!s || strstr(s, "function_constant") == NULL) return src;

    NSMutableDictionary *constVals = [NSMutableDictionary dictionary];
    NSMutableDictionary *constDefined = [NSMutableDictionary dictionary];
    NSMutableString *cleaned = [NSMutableString stringWithCapacity:strlen(s)];

    NSArray *lines = [src componentsSeparatedByString:@"\n"];
    for (NSString *line in lines) {
        NSRange fcRange = [line rangeOfString:@"function_constant"];
        if (fcRange.location != NSNotFound) {
            const char *ls = [line UTF8String];
            const char *fc = strstr(ls, "function_constant");
            const char *lp = fc ? strchr(fc, '(') : NULL;
            if (lp) {
                NSUInteger idx = (NSUInteger)strtoul(lp + 1, NULL, 10);
                const char *br = strstr(ls, "[[");
                if (br && br > ls) {
                    const char *end = br;
                    while (end > ls && isspace((unsigned char)end[-1])) end--;
                    const char *st = end;
                    while (st > ls && is_ident_c(st[-1])) st--;
                    if (end > st) {
                        NSString *vname = [[[NSString alloc] initWithBytes:st
                                                                    length:(NSUInteger)(end - st)
                                                                  encoding:NSUTF8StringEncoding] autorelease];
                        BOOL isDef = NO;
                        NSString *lit = format_constant_literal(constants, idx, ls, &isDef);
                        if (vname) {
                            [constVals setObject:lit forKey:vname];
                            [constDefined setObject:(isDef ? @"true" : @"false") forKey:vname];
                        }
                    }
                }
            }
            continue;
        }
        [cleaned appendString:line];
        [cleaned appendString:@"\n"];
    }

    NSString *res = cleaned;
    for (NSString *vname in constDefined) {
        NSString *call = [NSString stringWithFormat:@"is_function_constant_defined(%@)", vname];
        res = [res stringByReplacingOccurrencesOfString:call
                                             withString:[constDefined objectForKey:vname]];
    }
    for (NSString *vname in constVals) {
        res = replace_ident_str(res, vname, [constVals objectForKey:vname]);
    }
    return res;
}

/* ------------------------------------------------------------------------- */
/* Entry Function & Helper Function Parsing / Inlining                       */
/* ------------------------------------------------------------------------- */

typedef struct {
    const char *stage_kw;
    NSString *retType;
    NSString *name;
    NSString *params;
    NSString *body;
} ParsedEntry;

static NSArray *scan_entry_functions(NSString *src) {
    const char *s = [src UTF8String];
    if (!s) return [NSArray array];
    size_t len = strlen(s);
    static const char *const kStages[3] = { "vertex", "fragment", "kernel" };
    NSMutableArray *names = [NSMutableArray array];

    for (int k = 0; k < 3; k++) {
        const char *kw = kStages[k];
        size_t kwlen = strlen(kw);
        size_t pos = 0;
        while (pos + kwlen < len) {
            const char *hit = strstr(s + pos, kw);
            if (!hit) break;
            size_t off = (size_t)(hit - s);
            if ((off > 0 && is_ident_c(s[off - 1])) ||
                (off + kwlen < len && is_ident_c(s[off + kwlen]))) {
                pos = off + kwlen;
                continue;
            }
            size_t i = off + kwlen;
            while (i < len && isspace((unsigned char)s[i])) i++;
            const char *lp = strchr(s + i, '(');
            if (!lp) break;
            size_t lpOff = (size_t)(lp - s);
            int bad = 0;
            for (size_t t = i; t < lpOff; t++) {
                if (s[t] == ';' || s[t] == '{' || s[t] == '}') { bad = 1; break; }
            }
            if (bad) { pos = off + kwlen; continue; }

            size_t end = lpOff;
            while (end > i && isspace((unsigned char)s[end - 1])) end--;
            size_t nstart = end;
            while (nstart > i && is_ident_c(s[nstart - 1])) nstart--;
            if (nstart <= i || end <= nstart) { pos = lpOff + 1; continue; }

            int pdepth = 1;
            size_t j = lpOff + 1;
            while (j < len && pdepth > 0) {
                if (s[j] == '(') pdepth++;
                else if (s[j] == ')') pdepth--;
                j++;
            }
            if (pdepth != 0) break;
            while (j < len && isspace((unsigned char)s[j])) j++;
            if (j >= len || s[j] != '{') { pos = j; continue; }

            NSString *fname = [[[NSString alloc] initWithBytes:(s + nstart)
                                                        length:(end - nstart)
                                                      encoding:NSUTF8StringEncoding] autorelease];
            if (fname && ![names containsObject:fname]) {
                [names addObject:fname];
            }
            pos = j + 1;
        }
    }
    return names;
}

static BOOL extract_entry_function(NSString *src, NSString *targetName, ParsedEntry *outEntry) {
    const char *s = [src UTF8String];
    const char *tn = [targetName UTF8String];
    if (!s || !tn || !*tn) return NO;
    size_t len = strlen(s);
    size_t tlen = strlen(tn);
    static const char *const kStages[3] = { "vertex", "fragment", "kernel" };

    for (int k = 0; k < 3; k++) {
        const char *kw = kStages[k];
        size_t kwlen = strlen(kw);
        size_t pos = 0;
        while (pos + kwlen < len) {
            const char *hit = strstr(s + pos, kw);
            if (!hit) break;
            size_t off = (size_t)(hit - s);
            if ((off > 0 && is_ident_c(s[off - 1])) ||
                (off + kwlen < len && is_ident_c(s[off + kwlen]))) {
                pos = off + kwlen;
                continue;
            }
            size_t i = off + kwlen;
            while (i < len && isspace((unsigned char)s[i])) i++;
            const char *lp = strchr(s + i, '(');
            if (!lp) break;
            size_t lpOff = (size_t)(lp - s);
            int bad = 0;
            for (size_t t = i; t < lpOff; t++) {
                if (s[t] == ';' || s[t] == '{' || s[t] == '}') { bad = 1; break; }
            }
            if (bad) { pos = off + kwlen; continue; }

            size_t end = lpOff;
            while (end > i && isspace((unsigned char)s[end - 1])) end--;
            size_t nstart = end;
            while (nstart > i && is_ident_c(s[nstart - 1])) nstart--;
            if (nstart <= i || end <= nstart) { pos = lpOff + 1; continue; }

            int pdepth = 1;
            size_t j = lpOff + 1;
            while (j < len && pdepth > 0) {
                if (s[j] == '(') pdepth++;
                else if (s[j] == ')') pdepth--;
                j++;
            }
            if (pdepth != 0) break;
            size_t rpOff = j - 1;
            while (j < len && isspace((unsigned char)s[j])) j++;
            if (j >= len || s[j] != '{') { pos = j; continue; }

            int bdepth = 1;
            size_t bstart = j + 1;
            j++;
            while (j < len && bdepth > 0) {
                if (s[j] == '{') bdepth++;
                else if (s[j] == '}') bdepth--;
                j++;
            }
            if (bdepth != 0) break;

            if ((end - nstart) == tlen && memcmp(s + nstart, tn, tlen) == 0) {
                outEntry->stage_kw = kw;
                NSString *rawRet = [[[NSString alloc] initWithBytes:(s + i)
                                                             length:(nstart - i)
                                                           encoding:NSUTF8StringEncoding] autorelease];
                outEntry->retType = [rawRet stringByTrimmingCharactersInSet:
                    [NSCharacterSet whitespaceAndNewlineCharacterSet]];
                outEntry->name = targetName;
                outEntry->params = [[[NSString alloc] initWithBytes:(s + lpOff + 1)
                                                             length:(rpOff - (lpOff + 1))
                                                           encoding:NSUTF8StringEncoding] autorelease];
                outEntry->body = [[[NSString alloc] initWithBytes:(s + bstart)
                                                           length:((j - 1) - bstart)
                                                         encoding:NSUTF8StringEncoding] autorelease];
                return YES;
            }
            pos = j;
        }
    }
    return NO;
}

@interface EdenHelperFunc : NSObject {
@public
    NSString *_retType;
    NSString *_name;
    NSArray *_paramNames;
    NSArray *_paramTypes;
    NSArray *_templateParams;
    NSString *_body;
}
@end
@implementation EdenHelperFunc
- (void)dealloc {
    [_retType release];
    [_name release];
    [_paramNames release];
    [_paramTypes release];
    [_templateParams release];
    [_body release];
    [super dealloc];
}
@end

/* Strip __attribute__((...)) from source. */
static NSString *strip_gnu_attributes(NSString *s) {
    NSRange r;
    while ((r = [s rangeOfString:@"__attribute__"]).location != NSNotFound) {
        const char *cs = [s UTF8String];
        size_t slen = strlen(cs);
        size_t p = r.location + r.length;
        while (p < slen && isspace((unsigned char)cs[p])) p++;
        if (p >= slen || cs[p] != '(') break;
        int depth = 1;
        p++;
        while (p < slen && depth > 0) {
            if (cs[p] == '(') depth++;
            else if (cs[p] == ')') depth--;
            p++;
        }
        s = [s stringByReplacingCharactersInRange:NSMakeRange(r.location, p - r.location)
                                       withString:@""];
    }
    return s;
}

/* Parse top-level non-entry helper functions `<ret> <name>(<params>) { <body> }`. */
static NSDictionary *parse_helper_functions(NSString *src) {
    NSMutableDictionary *helpers = [NSMutableDictionary dictionary];
    const char *s = [src UTF8String];
    if (!s) return helpers;
    size_t len = strlen(s);
    int braceDepth = 0;
    size_t stmtStart = 0;

    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        if (c == '{') {
            if (braceDepth == 0) {
                /* Candidate top-level block from stmtStart..i */
                size_t hdrEnd = i;
                while (hdrEnd > stmtStart && isspace((unsigned char)s[hdrEnd - 1])) hdrEnd--;
                if (hdrEnd > stmtStart && s[hdrEnd - 1] == ')') {
                    /* Match '(' backwards */
                    int pd = 1;
                    size_t lp = hdrEnd - 1;
                    while (lp > stmtStart && pd > 0) {
                        lp--;
                        if (s[lp] == ')') pd++;
                        else if (s[lp] == '(') pd--;
                    }
                    if (pd == 0 && lp > stmtStart) {
                        size_t nend = lp;
                        while (nend > stmtStart && isspace((unsigned char)s[nend - 1])) nend--;
                        size_t nstart = nend;
                        while (nstart > stmtStart && is_ident_c(s[nstart - 1])) nstart--;
                        NSString *hdr = [[[NSString alloc] initWithBytes:(s + stmtStart)
                                                                  length:(nstart - stmtStart)
                                                                encoding:NSUTF8StringEncoding] autorelease];
                        hdr = [hdr stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
                        NSString *fname = (nend > nstart)
                            ? [[[NSString alloc] initWithBytes:(s + nstart)
                                                        length:(nend - nstart)
                                                      encoding:NSUTF8StringEncoding] autorelease]
                            : nil;
                        /* Skip entry functions, structs, namespaces, templates, control flow */
                        if (fname && [fname length] > 0 && [hdr length] > 0 &&
                            [hdr rangeOfString:@"vertex"].location == NSNotFound &&
                            [hdr rangeOfString:@"fragment"].location == NSNotFound &&
                            [hdr rangeOfString:@"kernel"].location == NSNotFound &&
                            [hdr rangeOfString:@"struct"].location == NSNotFound &&
                            [hdr rangeOfString:@"namespace"].location == NSNotFound &&
                            [hdr rangeOfString:@"operator"].location == NSNotFound) {
                            /* Find matching '}' */
                            int bd = 1;
                            size_t bstart = i + 1;
                            size_t j = i + 1;
                            while (j < len && bd > 0) {
                                if (s[j] == '{') bd++;
                                else if (s[j] == '}') bd--;
                                j++;
                            }
                            if (bd == 0) {
                                NSString *pstr = [[[NSString alloc] initWithBytes:(s + lp + 1)
                                                                           length:((hdrEnd - 1) - (lp + 1))
                                                                         encoding:NSUTF8StringEncoding] autorelease];
                                NSMutableArray *tparams = [NSMutableArray array];
                                NSRange tr = [hdr rangeOfString:@"template"];
                                if (tr.location != NSNotFound) {
                                    NSRange lt = [hdr rangeOfString:@"<" options:0 range:NSMakeRange(tr.location, [hdr length] - tr.location)];
                                    NSRange gt = (lt.location != NSNotFound)
                                        ? [hdr rangeOfString:@">" options:0 range:NSMakeRange(lt.location, [hdr length] - lt.location)]
                                        : NSMakeRange(NSNotFound, 0);
                                    if (lt.location != NSNotFound && gt.location != NSNotFound && gt.location > lt.location) {
                                        NSString *tlist = [hdr substringWithRange:NSMakeRange(lt.location + 1, gt.location - lt.location - 1)];
                                        for (NSString *tp in split_top_level_csv(tlist)) {
                                            const char *ts = [tp UTF8String];
                                            size_t tl = strlen(ts);
                                            while (tl > 0 && !is_ident_c(ts[tl - 1])) tl--;
                                            size_t te = tl;
                                            while (tl > 0 && is_ident_c(ts[tl - 1])) tl--;
                                            if (te > tl) {
                                                NSString *tn = [[[NSString alloc] initWithBytes:(ts + tl) length:(te - tl) encoding:NSUTF8StringEncoding] autorelease];
                                                if (tn) [tparams addObject:tn];
                                            }
                                        }
                                    }
                                }
                                NSArray *rawParams = split_top_level_csv(pstr);
                                NSMutableArray *pnames = [NSMutableArray array];
                                NSMutableArray *ptypes = [NSMutableArray array];
                                for (NSString *rp in rawParams) {
                                    /* Extract last identifier (param name) and preceding type */
                                    const char *ps = [rp UTF8String];
                                    size_t pl = strlen(ps);
                                    while (pl > 0 && !is_ident_c(ps[pl - 1])) pl--;
                                    size_t pe = pl;
                                    while (pl > 0 && is_ident_c(ps[pl - 1])) pl--;
                                    if (pe > pl) {
                                        NSString *pn = [[[NSString alloc] initWithBytes:(ps + pl)
                                                                                 length:(pe - pl)
                                                                               encoding:NSUTF8StringEncoding] autorelease];
                                        NSString *pt = [[[NSString alloc] initWithBytes:ps
                                                                                 length:pl
                                                                               encoding:NSUTF8StringEncoding] autorelease];
                                        pt = [pt stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
                                        if (pn) {
                                            [pnames addObject:pn];
                                            [ptypes addObject:(pt ? pt : @"")];
                                        }
                                    }
                                }
                                NSString *body = [[[NSString alloc] initWithBytes:(s + bstart)
                                                                           length:((j - 1) - bstart)
                                                                         encoding:NSUTF8StringEncoding] autorelease];
                                EdenHelperFunc *hf = [[EdenHelperFunc alloc] init];
                                hf->_retType = [hdr copy];
                                hf->_name = [fname copy];
                                hf->_paramNames = [pnames copy];
                                hf->_paramTypes = [ptypes copy];
                                hf->_templateParams = [tparams copy];
                                hf->_body = [body copy];
                                [helpers setObject:hf forKey:fname];
                                [hf release];
                                i = j - 1;
                                stmtStart = j;
                                continue;
                            }
                        }
                    }
                }
            }
            braceDepth++;
        } else if (c == '}') {
            if (braceDepth > 0) braceDepth--;
            if (braceDepth == 0) stmtStart = i + 1;
        } else if (c == ';' && braceDepth == 0) {
            stmtStart = i + 1;
        }
    }
    return helpers;
}

/* Extract return expression from a simple value-returning helper body. */
static NSString *extract_simple_return_expr(NSString *body) {
    /* Split statements by ';' and ignore empty statements */
    NSArray *parts = [body componentsSeparatedByString:@";"];
    NSMutableArray *stmts = [NSMutableArray array];
    for (NSString *p in parts) {
        NSString *t = [p stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
        if ([t length] > 0) [stmts addObject:t];
    }
    if ([stmts count] == 1) {
        NSString *st = [stmts objectAtIndex:0];
        if ([st hasPrefix:@"return "]) {
            return [[st substringFromIndex:7] stringByTrimmingCharactersInSet:
                [NSCharacterSet whitespaceAndNewlineCharacterSet]];
        }
    } else if ([stmts count] == 2) {
        /* Pattern: `<Type> <var> = <init>; return <var>;` */
        NSString *s0 = [stmts objectAtIndex:0];
        NSString *s1 = [stmts objectAtIndex:1];
        if ([s1 hasPrefix:@"return "]) {
            NSString *retVar = [[s1 substringFromIndex:7] stringByTrimmingCharactersInSet:
                [NSCharacterSet whitespaceAndNewlineCharacterSet]];
            NSRange eq = [s0 rangeOfString:@"="];
            if (eq.location != NSNotFound) {
                NSString *lhs = [[s0 substringToIndex:eq.location] stringByTrimmingCharactersInSet:
                    [NSCharacterSet whitespaceAndNewlineCharacterSet]];
                if ([lhs hasSuffix:retVar]) {
                    return [[s0 substringFromIndex:eq.location + 1] stringByTrimmingCharactersInSet:
                        [NSCharacterSet whitespaceAndNewlineCharacterSet]];
                }
            }
        }
    }
    return nil;
}

/* Inline helper function calls inside an entry function body (up to 6 passes). */
static NSString *inline_helper_calls(NSString *body, NSDictionary *helpers) {
    if ([helpers count] == 0) return body;
    NSString *cur = body;
    for (int pass = 0; pass < 6; pass++) {
        BOOL anyChange = NO;
        for (NSString *fname in helpers) {
            if ([cur rangeOfString:fname].location == NSNotFound) continue;
            EdenHelperFunc *hf = [helpers objectForKey:fname];
            const char *fn = [fname UTF8String];
            size_t fnlen = strlen(fn);
            BOOL isVoid = ([hf->_retType isEqualToString:@"void"] ||
                           [hf->_retType hasSuffix:@" void"]);
            NSString *retExpr = isVoid ? nil : extract_simple_return_expr(hf->_body);
            if (!isVoid && !retExpr) continue;

            for (int guard = 0; guard < 16; guard++) {
                const char *s = [cur UTF8String];
                size_t slen = strlen(s);
                const char *hit = NULL;
                size_t pos = 0;
                while (pos + fnlen < slen) {
                    const char *cand = strstr(s + pos, fn);
                    if (!cand) break;
                    size_t off = (size_t)(cand - s);
                    if ((off == 0 || !is_ident_c(s[off - 1])) &&
                        (off + fnlen < slen && !is_ident_c(s[off + fnlen]))) {
                        size_t j = off + fnlen;
                        while (j < slen && (s[j] == ' ' || s[j] == '\t')) j++;
                        if (j < slen && s[j] == '(') {
                            hit = cand;
                            break;
                        }
                    }
                    pos = off + fnlen;
                }
                if (!hit) break;
                size_t off = (size_t)(hit - s);
                size_t lp = off + fnlen;
                while (lp < slen && s[lp] != '(') lp++;
                int pd = 1;
                size_t j = lp + 1;
                while (j < slen && pd > 0) {
                    if (s[j] == '(') pd++;
                    else if (s[j] == ')') pd--;
                    j++;
                }
                if (pd != 0) break;

                NSString *argStr = [[[NSString alloc] initWithBytes:(s + lp + 1)
                                                             length:((j - 1) - (lp + 1))
                                                           encoding:NSUTF8StringEncoding] autorelease];
                NSArray<NSString *> *args = split_top_level_csv(argStr);
                if ([args count] != [hf->_paramNames count]) break;

                /* Substitute template type parameters using call argument heuristics */
                NSMutableDictionary *tmap = [NSMutableDictionary dictionary];
                for (NSString *tp in hf->_templateParams) {
                    NSString *inferred = @"uint";
                    for (NSUInteger k = 0; k < [hf->_paramTypes count] && k < [args count]; k++) {
                        NSString *pt = [hf->_paramTypes objectAtIndex:k];
                        if ([pt isEqualToString:tp] || [pt hasSuffix:[NSString stringWithFormat:@" %@", tp]]) {
                            NSString *a = [[args objectAtIndex:k] stringByTrimmingCharactersInSet:
                                [NSCharacterSet whitespaceAndNewlineCharacterSet]];
                            if ([a hasSuffix:@"u"] || [a hasSuffix:@"U"] || [a rangeOfString:@"uint"].location != NSNotFound) {
                                inferred = @"uint";
                            } else if ([a rangeOfString:@"."].location != NSNotFound && [a rangeOfString:@"ANGLE_"].location == NSNotFound) {
                                inferred = @"float";
                            } else if ([a hasPrefix:@"-"] || [a rangeOfString:@"int("].location != NSNotFound) {
                                inferred = @"int";
                            }
                            break;
                        }
                    }
                    [tmap setObject:inferred forKey:tp];
                }
                if (isVoid) {
                    /* Consume trailing ';' */
                    size_t endPos = j;
                    while (endPos < slen && isspace((unsigned char)s[endPos])) endPos++;
                    if (endPos < slen && s[endPos] == ';') endPos++;
                    NSString *inlined = hf->_body;
                    for (NSString *tp in tmap) {
                        inlined = replace_ident_str(inlined, tp, [tmap objectForKey:tp]);
                    }
                    for (NSUInteger k = 0; k < [args count]; k++) {
                        inlined = replace_ident_str(inlined, [hf->_paramNames objectAtIndex:k],
                                                    [args objectAtIndex:k]);
                    }
                    NSString *prefix = [[[NSString alloc] initWithBytes:s length:off encoding:NSUTF8StringEncoding] autorelease];
                    NSString *suffix = [NSString stringWithUTF8String:(s + endPos)];
                    cur = [NSString stringWithFormat:@"%@{ %@ }%@", prefix, inlined, suffix];
                    anyChange = YES;
                } else {
                    NSString *expr = retExpr;
                    for (NSString *tp in tmap) {
                        expr = replace_ident_str(expr, tp, [tmap objectForKey:tp]);
                    }
                    for (NSUInteger k = 0; k < [args count]; k++) {
                        NSString *wrappedArg = [NSString stringWithFormat:@"(%@)", [args objectAtIndex:k]];
                        expr = replace_ident_str(expr, [hf->_paramNames objectAtIndex:k], wrappedArg);
                    }
                    NSString *prefix = [[[NSString alloc] initWithBytes:s length:off encoding:NSUTF8StringEncoding] autorelease];
                    NSString *suffix = [NSString stringWithUTF8String:(s + j)];
                    cur = [NSString stringWithFormat:@"%@(%@)%@", prefix, expr, suffix];
                    anyChange = YES;
                }
            }
        }
        if (!anyChange) break;
    }
    return cur;
}

/* ------------------------------------------------------------------------- */
/* Struct Extraction & MSL Syntax Normalization                              */
/* ------------------------------------------------------------------------- */

static void parse_all_structs(NSString *src, NSMutableDictionary *byName, NSMutableArray *order) {
    const char *s = [src UTF8String];
    if (!s) return;
    size_t len = strlen(s);
    size_t pos = 0;
    while (pos + 6 < len) {
        const char *hit = strstr(s + pos, "struct");
        if (!hit) break;
        size_t off = (size_t)(hit - s);
        if ((off > 0 && is_ident_c(s[off - 1])) ||
            (off + 6 < len && is_ident_c(s[off + 6]))) {
            pos = off + 6;
            continue;
        }
        size_t back = off;
        while (back > 0 && isspace((unsigned char)s[back - 1])) back--;
        if (back > 0 && s[back - 1] == '>') {
            pos = off + 6;
            continue;
        }

        size_t i = off + 6;
        while (i < len && isspace((unsigned char)s[i])) i++;
        size_t nstart = i;
        while (i < len && is_ident_c(s[i])) i++;
        size_t nend = i;
        while (i < len && isspace((unsigned char)s[i])) i++;
        if (nend <= nstart || i >= len || s[i] != '{') { pos = i; continue; }

        int depth = 1;
        size_t bstart = i + 1;
        i++;
        while (i < len && depth > 0) {
            if (s[i] == '{') depth++;
            else if (s[i] == '}') depth--;
            i++;
        }
        if (depth != 0) break;

        NSString *sname = [[[NSString alloc] initWithBytes:(s + nstart)
                                                    length:(nend - nstart)
                                                  encoding:NSUTF8StringEncoding] autorelease];
        NSString *sbody = [[[NSString alloc] initWithBytes:(s + bstart)
                                                    length:((i - 1) - bstart)
                                                  encoding:NSUTF8StringEncoding] autorelease];
        if (sname && sbody && [sbody rangeOfString:@"<"].location == NSNotFound) {
            if (![byName objectForKey:sname]) {
                [order addObject:sname];
            }
            [byName setObject:sbody forKey:sname];
        }
        pos = i;
    }
}

static BOOL contains_ident(NSString *haystack, NSString *ident) {
    const char *s = [haystack UTF8String];
    const char *w = [ident UTF8String];
    if (!s || !w || !*w) return NO;
    size_t slen = strlen(s);
    size_t wlen = strlen(w);
    const char *p = s;
    while ((p = strstr(p, w)) != NULL) {
        size_t off = (size_t)(p - s);
        if ((off == 0 || !is_ident_c(s[off - 1])) &&
            (off + wlen == slen || !is_ident_c(s[off + wlen]))) {
            return YES;
        }
        p += wlen;
    }
    return NO;
}

static NSString *find_color0_field(NSString *structBody, NSString **outFieldType) {
    NSArray *stmts = [structBody componentsSeparatedByString:@";"];
    for (NSString *raw in stmts) {
        NSString *st = [raw stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
        if ([st length] == 0) continue;
        if ([st rangeOfString:@"[[color(0)]]"].location != NSNotFound ||
            [st rangeOfString:@"[[ color(0) ]]"].location != NSNotFound) {
            NSRange b1 = [st rangeOfString:@"[["];
            NSString *clean = (b1.location != NSNotFound) ? [st substringToIndex:b1.location] : st;
            clean = [clean stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
            NSRange sp = [clean rangeOfString:@" " options:NSBackwardsSearch];
            if (sp.location != NSNotFound) {
                if (outFieldType) *outFieldType = [clean substringToIndex:sp.location];
                return [[clean substringFromIndex:sp.location + 1]
                    stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
            }
        }
    }
    return nil;
}

static NSString *clean_msl_syntax(NSString *s) {
    s = strip_gnu_attributes(s);
    s = [s stringByReplacingOccurrencesOfString:@"metal::" withString:@""];
    s = [s stringByReplacingOccurrencesOfString:@"[[invariant]]" withString:@""];
    s = [s stringByReplacingOccurrencesOfString:@"[[flat]]" withString:@""];
    s = [s stringByReplacingOccurrencesOfString:@"[[point_size]]" withString:@""];
    s = [s stringByReplacingOccurrencesOfString:@"[[center_no_perspective]]" withString:@""];
    s = [s stringByReplacingOccurrencesOfString:@"[[center_perspective]]" withString:@""];
    s = [s stringByReplacingOccurrencesOfString:@"[[sample_perspective]]" withString:@""];
    s = [s stringByReplacingOccurrencesOfString:@"[[centroid_perspective]]" withString:@""];

    {
        NSRange r;
        while ((r = [s rangeOfString:@"static_cast<"]).location != NSNotFound) {
            NSRange end = [s rangeOfString:@">" options:0
                                     range:NSMakeRange(r.location, [s length] - r.location)];
            if (end.location == NSNotFound) break;
            s = [s stringByReplacingCharactersInRange:NSMakeRange(r.location,
                                                                  NSMaxRange(end) - r.location)
                                           withString:@""];
        }
    }
    for (NSString *prefix in @[ @"[[user(", @"[[id(" ]) {
        NSRange r;
        while ((r = [s rangeOfString:prefix]).location != NSNotFound) {
            NSRange end = [s rangeOfString:@"]]" options:0
                                     range:NSMakeRange(r.location, [s length] - r.location)];
            if (end.location == NSNotFound) break;
            s = [s stringByReplacingCharactersInRange:NSMakeRange(r.location,
                                                                  NSMaxRange(end) - r.location)
                                           withString:@""];
        }
    }

    s = replace_ident_str(s, @"thread", @"");
    s = replace_ident_str(s, @"inline", @"");
    s = replace_ident_str(s, @"uint8_t", @"uint");
    s = replace_ident_str(s, @"int8_t", @"int");
    s = replace_ident_str(s, @"uint16_t", @"uint");
    s = replace_ident_str(s, @"int16_t", @"int");
    s = replace_ident_str(s, @"bool4", @"bvec4");
    s = replace_ident_str(s, @"bool3", @"bvec3");
    s = replace_ident_str(s, @"bool2", @"bvec2");
    s = replace_ident_str(s, @"unpack_snorm4x8_to_float", @"unpackSnorm4x8");
    s = replace_ident_str(s, @"unpack_unorm4x8_to_float", @"unpackUnorm4x8");
    s = replace_ident_str(s, @"pack_float_to_snorm4x8", @"packSnorm4x8");
    s = replace_ident_str(s, @"pack_float_to_unorm4x8", @"packUnorm4x8");
    s = replace_ident_str(s, @"unpack_snorm2x16_to_float", @"unpackSnorm2x16");
    s = replace_ident_str(s, @"unpack_unorm2x16_to_float", @"unpackUnorm2x16");

    /* Avoid GLSL reserved `gl_` prefix in user-defined struct fields */
    s = replace_ident_any_str(s, @"gl_Position", @"_eden_Position");
    s = replace_ident_any_str(s, @"gl_PointSize", @"_eden_PointSize");
    s = replace_ident_any_str(s, @"gl_FragColor", @"_eden_FragColor");
    s = replace_ident_any_str(s, @"gl_FragDepth", @"_eden_FragDepth");
    s = replace_ident_any_str(s, @"gl_FragCoord", @"_eden_FragCoord");
    return s;
}

/* Prune dead `if (false) { ... }` branches (e.g. disabled function_constant blocks). */
static NSString *prune_const_if_false(NSString *src) {
    NSString *cur = src;
    for (int guard = 0; guard < 64; guard++) {
        const char *s = [cur UTF8String];
        if (!s) break;
        size_t len = strlen(s);
        size_t pos = 0;
        BOOL found = NO;
        while (pos + 2 < len) {
            const char *hit = strstr(s + pos, "if");
            if (!hit) break;
            size_t off = (size_t)(hit - s);
            if ((off > 0 && is_ident_c(s[off - 1])) || is_ident_c(s[off + 2])) {
                pos = off + 2;
                continue;
            }
            size_t p = off + 2;
            while (p < len && isspace((unsigned char)s[p])) p++;
            if (p >= len || s[p] != '(') { pos = off + 2; continue; }
            size_t lp = p;
            int pd = 1;
            p++;
            while (p < len && pd > 0) {
                if (s[p] == '(') pd++;
                else if (s[p] == ')') pd--;
                p++;
            }
            if (pd != 0) break;
            NSString *cond = [[[NSString alloc] initWithBytes:(s + lp + 1)
                                                       length:((p - 1) - (lp + 1))
                                                     encoding:NSUTF8StringEncoding] autorelease];
            cond = [cond stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
            if (![cond isEqualToString:@"false"] && ![cond isEqualToString:@"(!true)"] && ![cond isEqualToString:@"0"]) {
                pos = p;
                continue;
            }
            while (p < len && isspace((unsigned char)s[p])) p++;
            if (p >= len || s[p] != '{') { pos = p; continue; }
            int bd = 1;
            p++;
            while (p < len && bd > 0) {
                if (s[p] == '{') bd++;
                else if (s[p] == '}') bd--;
                p++;
            }
            if (bd != 0) break;
            /* Check for trailing `else` */
            size_t after = p;
            while (after < len && isspace((unsigned char)s[after])) after++;
            NSString *prefix = [[[NSString alloc] initWithBytes:s length:off encoding:NSUTF8StringEncoding] autorelease];
            if (after + 4 <= len && memcmp(s + after, "else", 4) == 0 && (after + 4 == len || !is_ident_c(s[after + 4]))) {
                NSString *suffix = [NSString stringWithUTF8String:(s + after + 4)];
                cur = [NSString stringWithFormat:@"%@%@", prefix, suffix];
            } else {
                NSString *suffix = [NSString stringWithUTF8String:(s + p)];
                cur = [NSString stringWithFormat:@"%@%@", prefix, suffix];
            }
            found = YES;
            break;
        }
        if (!found) break;
    }
    return cur;
}

/* Strip unsupported entry parameter attributes (e.g. [[base_instance]], [[front_facing]])
 * and emit equivalent local variables at the top of the entry function body. */
static NSString *filter_entry_params(NSString *params, const char *stageKw, NSMutableString *outPrologue) {
    NSArray *plist = split_top_level_csv(params);
    NSMutableArray *kept = [NSMutableArray array];
    for (NSString *p in plist) {
        if ([p rangeOfString:@"[[base_instance]]"].location != NSNotFound) {
            NSRange b = [p rangeOfString:@"[["];
            NSString *clean = [[p substringToIndex:b.location] stringByTrimmingCharactersInSet:
                [NSCharacterSet whitespaceAndNewlineCharacterSet]];
            NSRange sp = [clean rangeOfString:@" " options:NSBackwardsSearch];
            if (sp.location != NSNotFound) {
                NSString *pname = [[clean substringFromIndex:sp.location + 1]
                    stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
                [outPrologue appendFormat:@"    uint %@ = 0u;\n", pname];
            }
            continue;
        }
        if ([p rangeOfString:@"[[front_facing]]"].location != NSNotFound) {
            NSRange b = [p rangeOfString:@"[["];
            NSString *clean = [[p substringToIndex:b.location] stringByTrimmingCharactersInSet:
                [NSCharacterSet whitespaceAndNewlineCharacterSet]];
            NSRange sp = [clean rangeOfString:@" " options:NSBackwardsSearch];
            if (sp.location != NSNotFound) {
                NSString *pname = [[clean substringFromIndex:sp.location + 1]
                    stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
                [outPrologue appendFormat:@"    bool %@ = gl_FrontFacing;\n", pname];
            }
            continue;
        }
        if (stageKw && strcmp(stageKw, "fragment") == 0 &&
            [p rangeOfString:@"[[position]]"].location != NSNotFound) {
            NSRange b = [p rangeOfString:@"[["];
            NSString *clean = [[p substringToIndex:b.location] stringByTrimmingCharactersInSet:
                [NSCharacterSet whitespaceAndNewlineCharacterSet]];
            NSRange sp = [clean rangeOfString:@" " options:NSBackwardsSearch];
            if (sp.location != NSNotFound) {
                NSString *pname = [[clean substringFromIndex:sp.location + 1]
                    stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
                [outPrologue appendFormat:@"    float4 %@ = gl_FragCoord;\n", pname];
            }
            continue;
        }
        [kept addObject:p];
    }
    return [kept componentsJoinedByString:@", "];
}

static NSString *rewrite_frag_struct_returns(NSString *body, NSString *colorField) {
    const char *s = [body UTF8String];
    if (!s || !colorField) return body;
    size_t len = strlen(s);
    NSMutableString *out = [NSMutableString stringWithCapacity:len + 64];
    size_t i = 0;
    while (i < len) {
        if (i + 6 <= len && memcmp(s + i, "return", 6) == 0 &&
            (i == 0 || !is_ident_c(s[i - 1])) &&
            (i + 6 == len || !is_ident_c(s[i + 6]))) {
            const char *semi = strchr(s + i + 6, ';');
            if (!semi) {
                [out appendString:[NSString stringWithUTF8String:(s + i)]];
                break;
            }
            NSString *expr = [[[NSString alloc] initWithBytes:(s + i + 6)
                                                       length:(size_t)(semi - (s + i + 6))
                                                     encoding:NSUTF8StringEncoding] autorelease];
            expr = [expr stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
            [out appendFormat:@"return (%@).%@;", expr, colorField];
            i = (size_t)(semi - s) + 1;
        } else {
            [out appendFormat:@"%c", s[i++]];
        }
    }
    return out;
}

BOOL _EdenMSLHasEntryPoint(NSString *source) {
    if (!source || [source length] == 0) return NO;
    NSString *step1 = strip_comments_msl(source);
    NSString *step2 = preprocess_msl(step1, nil);
    return [scan_entry_functions(step2) count] > 0;
}

NSArray *_EdenMSLListEntryFunctions(NSString *source) {
    if (!source || [source length] == 0) return [NSArray array];
    NSString *step1 = strip_comments_msl(source);
    NSString *step2 = preprocess_msl(step1, nil);
    return scan_entry_functions(step2);
}

NSString *_EdenMSLNormalizeForFunction(NSString *source,
                                       NSString *funcName,
                                       NSDictionary *macros,
                                       MTLFunctionConstantValues *constants) {
    if (!source || !funcName) return nil;
    NSString *step1 = strip_comments_msl(source);
    NSString *step2 = preprocess_msl(step1, macros);
    NSString *step3 = substitute_function_constants(step2, constants);

    ParsedEntry entry;
    memset(&entry, 0, sizeof(entry));
    if (!extract_entry_function(step3, funcName, &entry)) {
        return nil;
    }

    NSDictionary *helpers = parse_helper_functions(step3);
    NSString *inlinedBody = inline_helper_calls(entry.body, helpers);

    NSMutableDictionary *allStructs = [NSMutableDictionary dictionary];
    NSMutableArray *structOrder = [NSMutableArray array];
    parse_all_structs(step3, allStructs, structOrder);

    NSString *retType = clean_msl_syntax(entry.retType);
    NSMutableString *extraPrologue = [NSMutableString string];
    NSString *params = filter_entry_params(clean_msl_syntax(entry.params), entry.stage_kw, extraPrologue);
    NSString *body = clean_msl_syntax(prune_const_if_false(inlinedBody));
    if ([extraPrologue length] > 0) {
        body = [NSString stringWithFormat:@"%@\n%@", extraPrologue, body];
    }

    /* Lower fragment struct return with [[color(0)]] to float4 */
    if (strcmp(entry.stage_kw, "fragment") == 0) {
        NSString *retStructBody = [allStructs objectForKey:retType];
        if (retStructBody) {
            NSString *cleanRetBody = clean_msl_syntax(retStructBody);
            NSString *fieldType = nil;
            NSString *colorField = find_color0_field(cleanRetBody, &fieldType);
            if (colorField) {
                body = rewrite_frag_struct_returns(body, colorField);
                retType = (fieldType && [fieldType length] > 0) ? clean_msl_syntax(fieldType) : @"float4";
            }
        }
    }

    /* Transitively collect only the structs referenced by this entry point */
    NSMutableSet *needed = [NSMutableSet set];
    for (NSString *sname in structOrder) {
        if (contains_ident(retType, sname) ||
            contains_ident(params, sname) ||
            contains_ident(body, sname)) {
            [needed addObject:sname];
        }
    }
    BOOL changed = YES;
    while (changed) {
        changed = NO;
        for (NSString *sname in [needed allObjects]) {
            NSString *sbody = [allStructs objectForKey:sname];
            if (!sbody) continue;
            for (NSString *cand in structOrder) {
                if (![needed containsObject:cand] && contains_ident(sbody, cand)) {
                    [needed addObject:cand];
                    changed = YES;
                }
            }
        }
    }

    NSMutableString *out = [NSMutableString stringWithCapacity:[body length] + 1024];
    for (NSString *sname in structOrder) {
        if ([needed containsObject:sname]) {
            NSString *sbody = clean_msl_syntax([allStructs objectForKey:sname]);
            [out appendFormat:@"struct %@ {\n%@\n};\n", sname, sbody];
        }
    }
    [out appendFormat:@"%s %@ %@(%@) {\n%@\n}\n",
        entry.stage_kw, retType, entry.name, params, body];
    return out;
}
