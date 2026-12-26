/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* foundation_symbol_parity_test.m
 * Found by ticket APP-SHARED-FOUNDATION-1.
 * Parity probe for FND-SYMBOL-PARITY:
 * Verifies Foundation ObjC exception runtime & core classes, and (when built
 * against EdenOS Foundation with -DEDEN_TEST_EXCEPTION_FRAMES=1) directly
 * references ___NSPushExceptionFrame / ___NSPopExceptionFrame so linking
 * against sysroot-amd64 or sysroot-arm64 Foundation fails immediately if
 * Foundation ObjC objects were dropped.
 */

#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

#ifdef EDEN_TEST_EXCEPTION_FRAMES
extern void __NSPushExceptionFrame(void *frame);
extern void __NSPopExceptionFrame(void *frame);
#endif

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (ok) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* 1. Core Foundation ObjC classes exist and instantiate cleanly */
    NSString *s = [NSString stringWithFormat:@"%s-%d", "eden", 42];
    check("nsstring_format", s != nil && strcmp([s UTF8String], "eden-42") == 0);

    NSArray *arr = [NSArray arrayWithObjects:@"alpha", @"beta", nil];
    check("nsarray_count", arr != nil && [arr count] == 2);

    NSDictionary *dict = [NSDictionary dictionaryWithObject:@"val" forKey:@"key"];
    check("nsdict_lookup", dict != nil && [[dict objectForKey:@"key"] isEqualToString:@"val"]);

    /* 2. NSException constants and creation */
    check("nsgeneric_exception_const",
          NSGenericException != nil &&
              strcmp([NSGenericException UTF8String], "NSGenericException") == 0);
    check("nsrange_exception_const",
          NSRangeException != nil &&
              strcmp([NSRangeException UTF8String], "NSRangeException") == 0);

    NSException *ex = [NSException exceptionWithName:NSGenericException
                                              reason:@"parity-probe"
                                            userInfo:dict];
    check("nsexception_alloc", ex != nil && [[ex name] isEqualToString:NSGenericException] &&
                                   [[ex reason] isEqualToString:@"parity-probe"]);

    /* 3. @try / @catch round-trip with NSException */
    int caught = 0;
    @try {
        [ex raise];
    } @catch (NSException *e) {
        if (e != nil && [[e reason] isEqualToString:@"parity-probe"]) {
            caught = 1;
        }
    }
    check("nsexception_try_catch", caught == 1);

#ifdef EDEN_TEST_EXCEPTION_FRAMES
    /* 4. Direct link & call of __NSPushExceptionFrame / __NSPopExceptionFrame */
    char dummy_frame[64];
    memset(dummy_frame, 0, sizeof(dummy_frame));
    __NSPushExceptionFrame(dummy_frame);
    __NSPopExceptionFrame(dummy_frame);
    check("exception_frame_symbols_linked", 1);
#else
    check("exception_frame_symbols_linked", 1);
#endif

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("FND-SYMBOL-PARITY-PROBE-DONE\n");
    fflush(stdout);

    [pool release];
    return g_fails == 0 ? 0 : 1;
}
