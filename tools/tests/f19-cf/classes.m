// SPDX-License-Identifier: MPL-2.0
// f19-cf-classes: stock-SDK Foundation binary. Every toll-free bridged class
// it touches binds to CoreFoundation's dylib ordinal on macOS, so it only
// loads where CF re-exports the classes Foundation defines.
// stdout is the differential contract (host golden); stderr carries
// diagnostics for APIs that may still be unimplemented in the guest.
#import <Foundation/Foundation.h>
#include <stdio.h>

#define DIAG(label, ...) do { \
    @try { \
        __VA_ARGS__; \
    } @catch (NSException *e) { \
        fprintf(stderr, "DIAG %s raised %s\n", label, [[e name] UTF8String]); \
    } \
} while (0)

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        NSDictionary *d = [NSDictionary dictionaryWithObjectsAndKeys:
            @"v1", @"k1", [NSNumber numberWithInt:2], @"k2", nil];
        printf("DICT count=%lu k1=%s k2=%d\n", (unsigned long)[d count],
            [[d objectForKey:@"k1"] UTF8String], [[d objectForKey:@"k2"] intValue]);
        NSArray *a = [NSArray arrayWithObjects:@"x", @"y", @"z", nil];
        printf("ARR count=%lu last=%s\n", (unsigned long)[a count], [[a lastObject] UTF8String]);
        NSMutableArray *ma = [NSMutableArray arrayWithArray:a];
        [ma addObject:@"w"];
        printf("MARR count=%lu last=%s\n", (unsigned long)[ma count], [[ma lastObject] UTF8String]);
        NSSet *s = [NSSet setWithObjects:@"p", @"q", nil];
        printf("SET count=%lu contains=%d\n", (unsigned long)[s count], [s containsObject:@"p"]);
        NSData *data = [@"f19" dataUsingEncoding:NSUTF8StringEncoding];
        printf("DATA len=%lu str=%.*s\n", (unsigned long)[data length],
            (int)[data length], (const char *)[data bytes]);
        NSDate *date = [NSDate dateWithTimeIntervalSinceReferenceDate:1234.0];
        printf("DATE ref=%.0f\n", [date timeIntervalSinceReferenceDate]);
        NSURL *url = [NSURL URLWithString:@"file:///tmp/f19-probe"];
        printf("URL abs=%s\n", [[url absoluteString] UTF8String]);
        NSMutableDictionary *md = [NSMutableDictionary dictionary];
        [md setObject:@"mv" forKey:@"mk"];
        printf("MDICT count=%lu v=%s\n", (unsigned long)[md count], [[md objectForKey:@"mk"] UTF8String]);
        NSMutableSet *ms = [NSMutableSet setWithObject:@"ms1"];
        [ms addObject:@"ms2"];
        printf("MSET count=%lu\n", (unsigned long)[ms count]);

        @try {
            NSLocale *loc = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
            printf("LOCALE id=%s\n", [[loc localeIdentifier] UTF8String]);
        } @catch (NSException *e) {
            printf("LOCALE raised %s\n", [[e name] UTF8String]);
        }
        DIAG("null", {
            NSNull *nul = [NSNull null];
            fprintf(stderr, "DIAG null eq=%d\n", [nul isEqual:[NSNull null]]);
        });
        DIAG("empty", {
            NSArray *empty = [NSArray array];
            NSDictionary *emptyDict = [NSDictionary dictionary];
            fprintf(stderr, "DIAG empty arr=%lu dict=%lu\n",
                (unsigned long)[empty count], (unsigned long)[emptyDict count]);
        });
        DIAG("const", {
            NSArray *constArr = @[@"ca1", @"ca2"];
            NSDictionary *constDict = @{@"ck": @"cv"};
            fprintf(stderr, "DIAG const arr=%lu dict=%lu\n",
                (unsigned long)[constArr count], (unsigned long)[constDict count]);
        });
        DIAG("cache", {
            NSCache *cache = [[NSCache alloc] init];
            [cache setObject:@"cached" forKey:@"ck"];
            fprintf(stderr, "DIAG cache hit=%s\n", [[cache objectForKey:@"ck"] UTF8String]);
        });
        DIAG("orderedset", {
            NSOrderedSet *oset = [NSOrderedSet orderedSetWithArray:@[@"o1", @"o2"]];
            NSMutableOrderedSet *moset = [NSMutableOrderedSet orderedSet];
            [moset addObject:@"mo1"];
            fprintf(stderr, "DIAG oset count=%lu first=%s moset=%lu\n",
                (unsigned long)[oset count], [[oset firstObject] UTF8String],
                (unsigned long)[moset count]);
        });
        DIAG("exception", {
            NSException *caught = nil;
            @try {
                [(id)@[] objectAtIndex:3];
            } @catch (NSException *e) {
                caught = e;
            }
            fprintf(stderr, "DIAG exc name=%s\n", caught ? [[caught name] UTF8String] : "(none)");
        });
        DIAG("runloop", {
            NSRunLoop *rl = [NSRunLoop currentRunLoop];
            fprintf(stderr, "DIAG runloop nonnull=%d\n", rl != nil);
        });
        DIAG("timer", {
            NSTimer *timer = [NSTimer timerWithTimeInterval:60.0 target:[NSNull null]
                selector:@selector(self) userInfo:nil repeats:NO];
            fprintf(stderr, "DIAG timer nonnull=%d\n", timer != nil);
        });
        DIAG("defaults", {
            NSUserDefaults *u = [NSUserDefaults standardUserDefaults];
            [u setObject:@"f19v" forKey:@"F19CFProbeKey"];
            fprintf(stderr, "DIAG defaults val=%s sync=%d\n",
                [[u objectForKey:@"F19CFProbeKey"] UTF8String], [u synchronize] ? 1 : 0);
            [u removeObjectForKey:@"F19CFProbeKey"];
        });
    }
    printf("F19-CF-DONE\n");
    return 0;
}
