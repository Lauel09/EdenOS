/* E8-json-fuzz -- NSJSONSerialization reader parity probe.
 *
 * Built on the host with Apple's SDK (never the ravyn SDK) and staged into
 * the guest unchanged, so every line is produced by the framework each OS
 * actually ships.  The committed .host.txt is the expectation; the gate
 * diffs guest output against it per check.
 *
 * Covers: malformed input, nesting, unicode escapes, numbers at the limits,
 * reading options (fragments / mutable containers / mutable leaves) and the
 * NSError domain/code/userInfo that Apple returns.
 *
 * Linkage note: the host SDK binds _OBJC_CLASS_$_NSData / NSMutableArray /
 * NSMutableDictionary / NSNull to CoreFoundation, which the guest does not
 * export (they live in Foundation there).  This probe therefore obtains the
 * data via -dataUsingEncoding: and detects mutability with -respondsToSelector:
 * instead of class-object references.  The observable behaviour is identical;
 * the staged binary stays symaudit-clean.
 */
#import <Foundation/Foundation.h>
#include <stdio.h>

static void esc(const char *s) {
    for (; *s; s++) {
        switch (*s) {
            case '\\': fputs("\\\\", stdout); break;
            case '\n': fputs("\\n", stdout); break;
            case '\r': fputs("\\r", stdout); break;
            case '\t': fputs("\\t", stdout); break;
            case '"':  fputs("\\\"", stdout); break;
            default:
                /* The guest serial console is 7-bit: emit every non-ASCII
                 * byte as \xNN so the comparison is transport-independent. */
                if ((unsigned char)*s < 0x20 || (unsigned char)*s >= 0x80)
                    printf("\\x%02x", (unsigned char)*s);
                else putchar(*s);
        }
    }
}

static void canon(id o) {
    if (o == nil) { fputs("nil", stdout); return; }
    if ([o isKindOfClass:NSClassFromString(@"NSNull")]) { fputs("null", stdout); return; }
    if ([o isKindOfClass:[NSString class]]) {
        fputs("s:", stdout); esc([(NSString *)o UTF8String]); return;
    }
    if ([o isKindOfClass:[NSNumber class]]) {
        /* objCType pins Apple's integer-vs-double choice; the value is
         * printed as a double so a decimal-string spelling of a huge number
         * does not depend on a private NSDecimalNumber representation. */
        printf("n:%s:%.17g", [(NSNumber *)o objCType], [(NSNumber *)o doubleValue]);
        return;
    }
    if ([o respondsToSelector:@selector(objectAtIndex:)]) {
        NSArray *a = (NSArray *)o; NSUInteger i, n = [a count];
        putchar('[');
        for (i = 0; i < n; i++) { if (i) putchar(','); canon([a objectAtIndex:i]); }
        putchar(']'); return;
    }
    if ([o respondsToSelector:@selector(objectForKey:)]) {
        NSDictionary *d = (NSDictionary *)o;
        NSArray *keys = [[d allKeys] sortedArrayUsingSelector:@selector(compare:)];
        NSUInteger i, n = [keys count];
        putchar('{');
        for (i = 0; i < n; i++) {
            if (i) putchar(',');
            id k = [keys objectAtIndex:i];
            esc([(NSString *)k UTF8String]); putchar(':'); canon([d objectForKey:k]);
        }
        putchar('}'); return;
    }
    printf("other:%s", NSStringFromClass([o class]));
}

static void run(const char *label, NSString *text, NSJSONReadingOptions opt) {
    NSData *data = [text dataUsingEncoding:NSUTF8StringEncoding];
    NSError *err = nil;
    id o = [NSJSONSerialization JSONObjectWithData:data options:opt error:&err];
    if (o != nil) {
        printf("E8J:%s:ok:", label); canon(o);
        BOOL mut = [o respondsToSelector:@selector(addObject:)] ||
                   [o respondsToSelector:@selector(setObject:forKey:)] ||
                   [o respondsToSelector:@selector(appendString:)];
        printf(":mutable=%d", mut);
        putchar('\n');
    } else {
        printf("E8J:%s:nil:%s:%ld:", label, [[err domain] UTF8String],
               (long)[err code]);
        NSString *dbg = [[err userInfo] objectForKey:@"NSDebugDescription"];
        if (dbg != nil) esc([dbg UTF8String]);
        putchar('\n');
    }
}

int main(void) {
    @autoreleasepool {
        /* valid: nested, scalars at every leaf type */
        run("obj",       @"{\"a\":1,\"b\":\"two\"}", 0);
        run("nested",    @"{\"a\":[1,{\"b\":null},true,false]}", 0);
        run("array",     @"[0,-1,1.5,1e2,\"x\",null]", 0);
        run("emptyobj",  @"{}", 0);
        run("emptyarr",  @"[]", 0);
        /* unicode escapes and raw utf-8 */
        run("u_bmp",     @"{\"k\":\"\\u0041\\u00e9\"}", 0);
        run("u_pair",    @"{\"k\":\"\\uD83D\\uDE00\"}", 0);
        run("u_raw",     @"{\"k\":\"café\"}", 0);
        run("u_slash",   @"\"a\\/b\"", NSJSONReadingAllowFragments);
        run("u_lone",    @"\"\\uD800\"", NSJSONReadingAllowFragments);
        run("u_badesc",  @"\"\\uZZZZ\"", NSJSONReadingAllowFragments);
        run("u_badesc2", @"\"\\q\"", NSJSONReadingAllowFragments);
        /* numbers at the limits */
        run("n_zero",    @"0", NSJSONReadingAllowFragments);
        run("n_neg",     @"-1", NSJSONReadingAllowFragments);
        run("n_int",     @"123456789012345678901234567890", NSJSONReadingAllowFragments);
        run("n_i64max",  @"9223372036854775807", NSJSONReadingAllowFragments);
        run("n_i64over", @"9223372036854775808", NSJSONReadingAllowFragments);
        run("n_u64max",  @"18446744073709551615", NSJSONReadingAllowFragments);
        run("n_u64over", @"18446744073709551616", NSJSONReadingAllowFragments);
        run("n_exp",     @"1e2", NSJSONReadingAllowFragments);
        run("n_huge",    @"1e309", NSJSONReadingAllowFragments);
        run("n_tiny",    @"1e-400", NSJSONReadingAllowFragments);
        /* malformed */
        run("m_openobj", @"{", 0);
        run("m_trailcomma", @"[1,]", 0);
        run("m_noval",   @"{\"a\":}", 0);
        run("m_trunc",   @"tru", NSJSONReadingAllowFragments);
        run("m_extra",   @"truex", NSJSONReadingAllowFragments);
        run("m_junk",    @"{\"a\":1} garbage", 0);
        run("m_empty",   @"", 0);
        /* options */
        run("o_scalar",  @"42", 0);
        run("o_frag",    @"42", NSJSONReadingAllowFragments);
        run("o_mutcont", @"[1,{\"a\":2}]", NSJSONReadingMutableContainers);
        run("o_mutfull", @"[1,{\"a\":2}]",
            NSJSONReadingMutableContainers | NSJSONReadingMutableLeaves);
    }
    printf("E8JDONE\n");
    return 0;
}
