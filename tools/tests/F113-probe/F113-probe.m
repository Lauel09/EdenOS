// SPDX-License-Identifier: MPL-2.0
// F113: block-based collection enumeration, test and sort (NSArray/NSDictionary).
#import <Foundation/Foundation.h>
#include <stdio.h>

static void emit(NSString *label, NSString *value) {
    printf("%s: %s\n", [label UTF8String], [value UTF8String]);
}

static NSString *list(NSArray *a) {
    return [a componentsJoinedByString:@" "];
}

static NSString *sortedList(NSArray *a) {
    return list([a sortedArrayUsingSelector:@selector(compare:)]);
}

static NSString *setList(NSIndexSet *s, NSUInteger max) {
    NSMutableArray *r = [NSMutableArray array];
    for (NSUInteger i = 0; i < max; i++)
        if ([s containsIndex:i])
            [r addObject:[NSString stringWithFormat:@"%lu", (unsigned long)i]];
    return list(r);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        NSArray *a = @[@"v0", @"v1", @"v2", @"v3", @"v4", @"v5", @"v6", @"v7", @"v8", @"v9"];
        NSIndexSet *is234 = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(2, 3)];

        NSMutableArray *log = [NSMutableArray array];
        [a enumerateObjectsUsingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
            [log addObject:[NSString stringWithFormat:@"%lu=%@", (unsigned long)idx, obj]];
        }];
        emit(@"E1 basic", list(log));

        log = [NSMutableArray array];
        [a enumerateObjectsWithOptions:0 usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
            [log addObject:[NSString stringWithFormat:@"%lu=%@", (unsigned long)idx, obj]];
        }];
        emit(@"E2 options0", list(log));

        log = [NSMutableArray array];
        [a enumerateObjectsWithOptions:NSEnumerationReverse usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
            [log addObject:[NSString stringWithFormat:@"%lu=%@", (unsigned long)idx, obj]];
        }];
        emit(@"E3 reverse", list(log));

        log = [NSMutableArray array];
        [a enumerateObjectsWithOptions:NSEnumerationConcurrent usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
            @synchronized (log) {
                [log addObject:[NSString stringWithFormat:@"%lu=%@", (unsigned long)idx, obj]];
            }
        }];
        emit(@"E4 concurrent", sortedList(log));

        log = [NSMutableArray array];
        [a enumerateObjectsAtIndexes:is234 options:0 usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
            [log addObject:[NSString stringWithFormat:@"%lu=%@", (unsigned long)idx, obj]];
        }];
        emit(@"E5 indexes", list(log));

        log = [NSMutableArray array];
        [a enumerateObjectsAtIndexes:is234 options:NSEnumerationReverse usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
            [log addObject:[NSString stringWithFormat:@"%lu=%@", (unsigned long)idx, obj]];
        }];
        emit(@"E6 indexesReverse", list(log));

        log = [NSMutableArray array];
        [a enumerateObjectsUsingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
            [log addObject:[NSString stringWithFormat:@"%lu", (unsigned long)idx]];
            if (idx == 3)
                *stop = YES;
        }];
        emit(@"E7 stop", list(log));

        NSUInteger i1 = [a indexOfObjectPassingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return idx % 3 == 2;
        }];
        NSUInteger i2 = [a indexOfObjectPassingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return NO;
        }];
        NSUInteger i3 = [a indexOfObjectWithOptions:NSEnumerationReverse passingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return idx % 3 == 2;
        }];
        NSUInteger i4 = [a indexOfObjectAtIndexes:is234 options:0 passingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return idx % 2 == 0;
        }];
        NSUInteger i5 = [a indexOfObjectAtIndexes:is234 options:NSEnumerationReverse passingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return idx % 2 == 0;
        }];
        emit(@"T1 passingTest", [NSString stringWithFormat:@"%lu %lu %lu %lu %lu",
            (unsigned long)i1, (unsigned long)i2, (unsigned long)i3, (unsigned long)i4, (unsigned long)i5]);

        NSIndexSet *s1 = [a indexesOfObjectsPassingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return idx % 2 == 0;
        }];
        NSIndexSet *s2 = [a indexesOfObjectsWithOptions:NSEnumerationReverse passingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return idx % 2 == 0;
        }];
        NSIndexSet *s3 = [a indexesOfObjectsWithOptions:NSEnumerationConcurrent passingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return idx % 2 == 0;
        }];
        NSIndexSet *s4 = [a indexesOfObjectsAtIndexes:is234 options:NSEnumerationReverse passingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return idx % 2 == 0;
        }];
        emit(@"T2 indexesOf", [NSString stringWithFormat:@"%@ | %@ | %@ | %@",
            setList(s1, 10), setList(s2, 10), setList(s3, 10), setList(s4, 10)]);

        NSArray *desc = [a sortedArrayUsingComparator:^NSComparisonResult(id x, id y) {
            return [y compare:x];
        }];
        emit(@"S1 compare", list(desc));

        NSArray *tied = @[@"3a", @"1a", @"3b", @"1b", @"2a"];
        NSArray *stable = [tied sortedArrayWithOptions:NSSortStable usingComparator:^NSComparisonResult(id x, id y) {
            return [[x substringToIndex:1] compare:[y substringToIndex:1]];
        }];
        emit(@"S2 stable", list(stable));

        NSArray *plain = [tied sortedArrayWithOptions:0 usingComparator:^NSComparisonResult(id x, id y) {
            if ([[x substringToIndex:1] isEqual:[y substringToIndex:1]])
                return NSOrderedSame;
            return [[x substringToIndex:1] compare:[y substringToIndex:1]];
        }];
        emit(@"S3 plain", list([plain sortedArrayUsingSelector:@selector(compare:)]));

        NSDictionary *d = @{@"a": @3, @"b": @1, @"c": @2, @"d": @5, @"e": @4};

        NSMutableArray *klog = [NSMutableArray array];
        [d enumerateKeysAndObjectsWithOptions:0 usingBlock:^(id key, id val, BOOL *stop) {
            [klog addObject:[NSString stringWithFormat:@"%@=%@", key, val]];
        }];
        emit(@"D1 basic", sortedList(klog));

        klog = [NSMutableArray array];
        [d enumerateKeysAndObjectsWithOptions:NSEnumerationReverse usingBlock:^(id key, id val, BOOL *stop) {
            [klog addObject:[NSString stringWithFormat:@"%@=%@", key, val]];
        }];
        emit(@"D2 reverse", sortedList(klog));

        klog = [NSMutableArray array];
        [d enumerateKeysAndObjectsWithOptions:NSEnumerationConcurrent usingBlock:^(id key, id val, BOOL *stop) {
            @synchronized (klog) {
                [klog addObject:[NSString stringWithFormat:@"%@=%@", key, val]];
            }
        }];
        emit(@"D3 concurrent", sortedList(klog));

        NSArray *k1 = [[d keysOfEntriesPassingTest:^BOOL(id key, id val, BOOL *stop) {
            return [val intValue] >= 3;
        }] allObjects];
        NSArray *k2 = [[d keysOfEntriesWithOptions:NSEnumerationReverse passingTest:^BOOL(id key, id val, BOOL *stop) {
            return [val intValue] >= 3;
        }] allObjects];
        NSArray *k3 = [[d keysOfEntriesWithOptions:NSEnumerationConcurrent passingTest:^BOOL(id key, id val, BOOL *stop) {
            return [val intValue] >= 3;
        }] allObjects];
        emit(@"D4 keysOfEntries", [NSString stringWithFormat:@"%@ | %@ | %@",
            sortedList(k1), sortedList(k2), sortedList(k3)]);

        NSArray *kv1 = [d keysSortedByValueUsingComparator:^NSComparisonResult(id x, id y) {
            return [x compare:y];
        }];
        NSArray *kv2 = [d keysSortedByValueWithOptions:0 usingComparator:^NSComparisonResult(id x, id y) {
            return [x compare:y];
        }];
        emit(@"D5 keysSortedByValue", [NSString stringWithFormat:@"%@ | %@", list(kv1), list(kv2)]);
    }
    return 0;
}
