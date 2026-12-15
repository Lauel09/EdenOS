// SPDX-License-Identifier: MPL-2.0
// F125: collection enumeration/filtering breadth - NSIndexSet, NSSet,
// NSOrderedSet/NSMutableOrderedSet, NSArray sort/paths, NSDictionary getObjects.
#import <Foundation/Foundation.h>
#include <stdio.h>

static void line(NSString *s) { printf("%s\n", [s UTF8String]); }

static NSString *nums(NSArray *a) {
    NSMutableString *m = [NSMutableString string];
    for (NSUInteger i = 0; i < [a count]; i++) {
        if (i) [m appendString:@" "];
        [m appendFormat:@"%ld", (long)[[a objectAtIndex:i] unsignedIntegerValue]];
    }
    return m;
}

static NSString *ranges(NSArray *a) {
    NSMutableString *m = [NSMutableString string];
    for (NSUInteger i = 0; i < [a count]; i++) {
        NSValue *v = [a objectAtIndex:i];
        NSRange r = [v rangeValue];
        if (i) [m appendString:@" "];
        [m appendFormat:@"%lu-%lu", (unsigned long)r.location, (unsigned long)NSMaxRange(r) - 1];
    }
    return m;
}

static NSString *isetStr(NSIndexSet *s) {
    NSMutableString *m = [NSMutableString stringWithString:@"{"];
    NSUInteger i = [s firstIndex];
    BOOL first = YES;
    while (i != NSNotFound) {
        if (!first) [m appendString:@" "];
        first = NO;
        [m appendFormat:@"%lu", (unsigned long)i];
        i = [s indexGreaterThanIndex:i];
    }
    [m appendString:@"}"];
    return m;
}

static NSString *strs(NSArray *a) {
    NSArray *sorted = [a sortedArrayUsingSelector:@selector(compare:)];
    return [sorted componentsJoinedByString:@" "];
}

static NSString *sortedSet(NSSet *s) {
    return strs([s allObjects]);
}

static NSString *ostr(NSOrderedSet *s) {
    NSMutableArray *a = [NSMutableArray array];
    for (id o in s) [a addObject:[o description]];
    return [a componentsJoinedByString:@" "];
}

static NSString *desc(NSArray *a) {
    NSMutableArray *m = [NSMutableArray array];
    for (id o in a) [m addObject:[o description]];
    return [m componentsJoinedByString:@" "];
}

static NSString *errs(NSError *e) {
    if (e == nil) return @"nil";
    return [NSString stringWithFormat:@"%@ %ld", [e domain], (long)[e code]];
}

static NSInteger bylen(id a, id b, void *ctx) {
    NSUInteger la = [[a description] length], lb = [[b description] length];
    if (la != lb) return la < lb ? NSOrderedAscending : NSOrderedDescending;
    return [[a description] compare:[b description]];
}

int main(void) {
    @autoreleasepool {
        NSIndexSet *S = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, 3)];
        NSMutableIndexSet *MS = [NSMutableIndexSet indexSet];
        [MS addIndex:0]; [MS addIndex:1]; [MS addIndex:2];
        [MS addIndex:5]; [MS addIndex:7]; [MS addIndex:8];
        [MS addIndex:9]; [MS addIndex:20];
        S = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, 0)];
        S = MS;
        NSIndexSet *E = [NSIndexSet indexSet];
        NSIndexSet *G = [NSIndexSet indexSetWithIndex:42];
        NSIndexSet *R = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(100, 50)];

        line([NSString stringWithFormat:@"COUNT-RANGE S(0,3)=%lu", (unsigned long)[S countOfIndexesInRange:NSMakeRange(0, 3)]]);
        line([NSString stringWithFormat:@"COUNT-RANGE S(3,10)=%lu", (unsigned long)[S countOfIndexesInRange:NSMakeRange(3, 10)]]);
        line([NSString stringWithFormat:@"COUNT-RANGE S(2,1)=%lu", (unsigned long)[S countOfIndexesInRange:NSMakeRange(2, 1)]]);
        line([NSString stringWithFormat:@"COUNT-RANGE S(20,1)=%lu", (unsigned long)[S countOfIndexesInRange:NSMakeRange(20, 1)]]);
        line([NSString stringWithFormat:@"COUNT-RANGE S(21,100)=%lu", (unsigned long)[S countOfIndexesInRange:NSMakeRange(21, 100)]]);
        line([NSString stringWithFormat:@"COUNT-RANGE S(0,1000)=%lu", (unsigned long)[S countOfIndexesInRange:NSMakeRange(0, 1000)]]);
        line([NSString stringWithFormat:@"COUNT-RANGE S(5,0)=%lu", (unsigned long)[S countOfIndexesInRange:NSMakeRange(5, 0)]]);
        line([NSString stringWithFormat:@"COUNT-RANGE E(0,1000)=%lu", (unsigned long)[E countOfIndexesInRange:NSMakeRange(0, 1000)]]);
        line([NSString stringWithFormat:@"COUNT-RANGE R(120,10)=%lu", (unsigned long)[R countOfIndexesInRange:NSMakeRange(120, 10)]]);
        line([NSString stringWithFormat:@"COUNT-RANGE R(120,10000)=%lu", (unsigned long)[R countOfIndexesInRange:NSMakeRange(120, 10000)]]);

        NSMutableArray *log = [NSMutableArray array];
        [S enumerateIndexesUsingBlock:^(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
        }];
        line([NSString stringWithFormat:@"ENUM-IDX S=%@", nums(log)]);

        log = [NSMutableArray array];
        [S enumerateIndexesUsingBlock:^(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
            if ([log count] == 3) *stop = YES;
        }];
        line([NSString stringWithFormat:@"ENUM-IDX-STOP3 S=%@", nums(log)]);

        log = [NSMutableArray array];
        [S enumerateIndexesWithOptions:0 usingBlock:^(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
        }];
        line([NSString stringWithFormat:@"ENUM-IDX-OPT0 S=%@", nums(log)]);

        log = [NSMutableArray array];
        [S enumerateIndexesWithOptions:NSEnumerationReverse usingBlock:^(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
        }];
        line([NSString stringWithFormat:@"ENUM-IDX-REV S=%@", nums(log)]);

        log = [NSMutableArray array];
        [S enumerateIndexesInRange:NSMakeRange(3, 10) options:0 usingBlock:^(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
        }];
        line([NSString stringWithFormat:@"ENUM-IDX-RANGE(3,10)=%@", nums(log)]);

        log = [NSMutableArray array];
        [S enumerateIndexesInRange:NSMakeRange(3, 10) options:NSEnumerationReverse usingBlock:^(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
        }];
        line([NSString stringWithFormat:@"ENUM-IDX-RANGE-REV(3,10)=%@", nums(log)]);

        log = [NSMutableArray array];
        [S enumerateIndexesInRange:NSMakeRange(30, 10) options:0 usingBlock:^(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
        }];
        line([NSString stringWithFormat:@"ENUM-IDX-RANGE(30,10)=%@", nums(log)]);

        log = [NSMutableArray array];
        [S enumerateIndexesInRange:NSMakeRange(1, 1000) options:0 usingBlock:^(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
        }];
        line([NSString stringWithFormat:@"ENUM-IDX-RANGE(1,1000)=%@", nums(log)]);

        NSMutableArray *rlog = [NSMutableArray array];
        [S enumerateRangesUsingBlock:^(NSRange r, BOOL *stop) {
            [rlog addObject:[NSValue valueWithRange:r]];
        }];
        line([NSString stringWithFormat:@"ENUM-RANGE S=%@", ranges(rlog)]);

        rlog = [NSMutableArray array];
        [S enumerateRangesUsingBlock:^(NSRange r, BOOL *stop) {
            [rlog addObject:[NSValue valueWithRange:r]];
            if ([rlog count] == 2) *stop = YES;
        }];
        line([NSString stringWithFormat:@"ENUM-RANGE-STOP2 S=%@", ranges(rlog)]);

        rlog = [NSMutableArray array];
        [S enumerateRangesWithOptions:NSEnumerationReverse usingBlock:^(NSRange r, BOOL *stop) {
            [rlog addObject:[NSValue valueWithRange:r]];
        }];
        line([NSString stringWithFormat:@"ENUM-RANGE-REV S=%@", ranges(rlog)]);

        rlog = [NSMutableArray array];
        [S enumerateRangesInRange:NSMakeRange(0, 8) options:0 usingBlock:^(NSRange r, BOOL *stop) {
            [rlog addObject:[NSValue valueWithRange:r]];
        }];
        line([NSString stringWithFormat:@"ENUM-RANGE-IN(0,8)=%@", ranges(rlog)]);

        rlog = [NSMutableArray array];
        [S enumerateRangesInRange:NSMakeRange(4, 6) options:NSEnumerationReverse usingBlock:^(NSRange r, BOOL *stop) {
            [rlog addObject:[NSValue valueWithRange:r]];
        }];
        line([NSString stringWithFormat:@"ENUM-RANGE-IN-REV(4,6)=%@", ranges(rlog)]);

        rlog = [NSMutableArray array];
        [S enumerateRangesInRange:NSMakeRange(6, 2) options:0 usingBlock:^(NSRange r, BOOL *stop) {
            [rlog addObject:[NSValue valueWithRange:r]];
        }];
        line([NSString stringWithFormat:@"ENUM-RANGE-IN(6,2)=%@", ranges(rlog)]);

        log = [NSMutableArray array];
        NSUInteger pi = [S indexPassingTest:^BOOL(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
            return (idx % 2) == 0;
        }];
        line([NSString stringWithFormat:@"IDX-TEST even=%ld calls=%@", (long)pi, nums(log)]);

        log = [NSMutableArray array];
        pi = [S indexWithOptions:NSEnumerationReverse passingTest:^BOOL(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
            return (idx % 2) == 0;
        }];
        line([NSString stringWithFormat:@"IDX-TEST-REV even=%ld calls=%@", (long)pi, nums(log)]);

        log = [NSMutableArray array];
        pi = [S indexInRange:NSMakeRange(3, 6) options:0 passingTest:^BOOL(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
            return idx > 7;
        }];
        line([NSString stringWithFormat:@"IDX-TEST-RANGE(3,6) gt7=%ld calls=%@", (long)pi, nums(log)]);

        log = [NSMutableArray array];
        pi = [S indexPassingTest:^BOOL(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
            if (idx >= 5) { *stop = YES; return NO; }
            return NO;
        }];
        line([NSString stringWithFormat:@"IDX-TEST stop5=%ld calls=%@", (long)pi, nums(log)]);

        log = [NSMutableArray array];
        NSIndexSet *ps = [S indexesPassingTest:^BOOL(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
            return (idx % 2) == 0;
        }];
        line([NSString stringWithFormat:@"IDXS-TEST even=%@ calls=%@", isetStr(ps), nums(log)]);

        log = [NSMutableArray array];
        ps = [S indexesWithOptions:NSEnumerationReverse passingTest:^BOOL(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
            return (idx % 2) == 0;
        }];
        line([NSString stringWithFormat:@"IDXS-TEST-REV even=%@ calls=%@", isetStr(ps), nums(log)]);

        log = [NSMutableArray array];
        ps = [S indexesInRange:NSMakeRange(3, 10) options:NSEnumerationReverse passingTest:^BOOL(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
            return idx < 9;
        }];
        line([NSString stringWithFormat:@"IDXS-TEST-RANGE-REV(3,10) lt9=%@ calls=%@", isetStr(ps), nums(log)]);

        log = [NSMutableArray array];
        ps = [S indexesPassingTest:^BOOL(NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
            if ([log count] == 4) *stop = YES;
            return (idx % 2) == 0;
        }];
        line([NSString stringWithFormat:@"IDXS-TEST-STOP4 even=%@ calls=%@", isetStr(ps), nums(log)]);

        NSSet *set = [NSSet setWithObjects:@"alpha", @"beta", @"gamma", @"delta", @"eps", nil];
        log = [NSMutableArray array];
        [set enumerateObjectsUsingBlock:^(id obj, BOOL *stop) {
            [log addObject:obj];
        }];
        line([NSString stringWithFormat:@"SET-ENUM n=%lu objs=%@", (unsigned long)[log count], strs(log)]);

        __block NSUInteger stopCount = 0;
        [set enumerateObjectsUsingBlock:^(id obj, BOOL *stop) {
            stopCount++;
            *stop = YES;
        }];
        line([NSString stringWithFormat:@"SET-ENUM-STOP n=%lu", (unsigned long)stopCount]);

        log = [NSMutableArray array];
        [set enumerateObjectsWithOptions:NSEnumerationReverse usingBlock:^(id obj, BOOL *stop) {
            [log addObject:obj];
        }];
        line([NSString stringWithFormat:@"SET-ENUM-REV n=%lu objs=%@", (unsigned long)[log count], strs(log)]);

        NSSet *pt = [set objectsPassingTest:^BOOL(id obj, BOOL *stop) {
            return [obj length] == 5;
        }];
        line([NSString stringWithFormat:@"SET-TEST len5=%@", sortedSet(pt)]);

        pt = [set objectsWithOptions:NSEnumerationReverse passingTest:^BOOL(id obj, BOOL *stop) {
            return [obj hasPrefix:@"e"];
        }];
        line([NSString stringWithFormat:@"SET-TEST-REV e=%@", sortedSet(pt)]);

        __block NSUInteger testCalls = 0;
        pt = [set objectsPassingTest:^BOOL(id obj, BOOL *stop) {
            testCalls++;
            *stop = YES;
            return YES;
        }];
        line([NSString stringWithFormat:@"SET-TEST-STOP n=%lu calls=%lu", (unsigned long)[pt count], (unsigned long)testCalls]);

        NSOrderedSet *O = [NSOrderedSet orderedSetWithArray:[NSArray arrayWithObjects:@"one", @"two", @"three", @"four", @"five", nil]];
        NSIndexSet *sub = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(1, 4)];

        log = [NSMutableArray array];
        [O enumerateObjectsAtIndexes:sub options:0 usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
            [log addObject:[NSString stringWithFormat:@"%lu=%@", (unsigned long)idx, obj]];
        }];
        line([NSString stringWithFormat:@"OS-ENUM-IDX=%@", [log componentsJoinedByString:@" "]]);

        log = [NSMutableArray array];
        [O enumerateObjectsAtIndexes:sub options:NSEnumerationReverse usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
            [log addObject:[NSString stringWithFormat:@"%lu=%@", (unsigned long)idx, obj]];
            if ([log count] == 2) *stop = YES;
        }];
        line([NSString stringWithFormat:@"OS-ENUM-IDX-REV-STOP2=%@", [log componentsJoinedByString:@" "]]);

        NSUInteger oi = [O indexOfObjectWithOptions:NSEnumerationReverse passingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return [obj length] > 3;
        }];
        line([NSString stringWithFormat:@"OS-IDX-TEST-REV gt3=%ld", (long)oi]);

        oi = [O indexOfObjectAtIndexes:sub options:0 passingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return [obj hasPrefix:@"t"];
        }];
        line([NSString stringWithFormat:@"OS-IDX-TEST-IDXES t=%ld", (long)oi]);

        NSIndexSet *oix = [O indexesOfObjectsPassingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return [obj length] == 3;
        }];
        line([NSString stringWithFormat:@"OS-IDXS-TEST len3=%@", isetStr(oix)]);

        log = [NSMutableArray array];
        oix = [O indexesOfObjectsWithOptions:NSEnumerationReverse passingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            [log addObject:[NSNumber numberWithUnsignedInteger:idx]];
            return [obj hasSuffix:@"e"];
        }];
        line([NSString stringWithFormat:@"OS-IDXS-TEST-REV e=%@ calls=%@", isetStr(oix), nums(log)]);

        oix = [O indexesOfObjectsAtIndexes:sub options:NSEnumerationReverse passingTest:^BOOL(id obj, NSUInteger idx, BOOL *stop) {
            return [obj length] >= 3;
        }];
        line([NSString stringWithFormat:@"OS-IDXS-TEST-IDXES-REV ge3=%@", isetStr(oix)]);

        NSArray *sorted = [O sortedArrayUsingDescriptors:[NSArray arrayWithObject:[NSSortDescriptor sortDescriptorWithKey:@"length" ascending:YES]]];
        line([NSString stringWithFormat:@"OS-SORT-DESC=%@", desc(sorted)]);

        NSMutableString *m1 = [NSMutableString stringWithString:@"m-one"];
        NSMutableString *m2 = [NSMutableString stringWithString:@"m-two"];
        NSArray *marray = [NSArray arrayWithObjects:m1, m2, nil];
        NSOrderedSet *copied = [[NSOrderedSet alloc] initWithArray:marray copyItems:YES];
        [m1 appendString:@"-mutated"];
        NSMutableArray *cres = [NSMutableArray array];
        for (id o in copied) {
            [cres addObject:[NSString stringWithFormat:@"%@:%d", o, [o isKindOfClass:[NSMutableString class]]]]; 
        }
        line([NSString stringWithFormat:@"OS-INIT-COPY=%@ orig=%@", [cres componentsJoinedByString:@" "], [marray componentsJoinedByString:@" "]]);
        [copied release];

        copied = [[NSOrderedSet alloc] initWithArray:marray range:NSMakeRange(1, 1) copyItems:NO];
        line([NSString stringWithFormat:@"OS-INIT-RANGE=%@", ostr(copied)]);
        [copied release];

        NSSet *mset = [NSSet setWithObjects:@"s-one", @"s-two", nil];
        copied = [[NSOrderedSet alloc] initWithSet:mset copyItems:YES];
        line([NSString stringWithFormat:@"OS-INIT-SET-COPY n=%lu", (unsigned long)[copied count]]);
        [copied release];

        NSOrderedSet *base2 = [NSOrderedSet orderedSetWithArray:[NSArray arrayWithObjects:@"x", @"y", @"z", nil]];
        copied = [NSOrderedSet orderedSetWithOrderedSet:base2 range:NSMakeRange(1, 2) copyItems:NO];
        line([NSString stringWithFormat:@"OS-CLASS-RANGE=%@", ostr(copied)]);
        copied = [NSOrderedSet orderedSetWithArray:[NSArray arrayWithObjects:@"p", @"q", nil] range:NSMakeRange(0, 2) copyItems:NO];
        line([NSString stringWithFormat:@"OS-CLASS-ARRAY-RANGE=%@", ostr(copied)]);
        copied = [NSOrderedSet orderedSetWithSet:[NSSet setWithObject:@"only"] copyItems:YES];
        line([NSString stringWithFormat:@"OS-CLASS-SET-COPY=%@", ostr(copied)]);

        NSMutableOrderedSet *M = [NSMutableOrderedSet orderedSetWithArray:[NSArray arrayWithObjects:@"bb", @"a", @"ccc", @"dd", nil]];
        [M sortUsingComparator:^NSComparisonResult(id x, id y) {
            return [[x description] compare:[y description]];
        }];
        line([NSString stringWithFormat:@"MOS-SORT-COMPARE=%@", ostr(M)]);

        M = [NSMutableOrderedSet orderedSetWithArray:[NSArray arrayWithObjects:@"bb", @"a", @"ccc", @"dd", @"ee", nil]];
        [M sortWithOptions:NSSortStable usingComparator:^NSComparisonResult(id x, id y) {
            NSUInteger lx = [[x description] length], ly = [[y description] length];
            if (lx != ly) return lx < ly ? NSOrderedAscending : NSOrderedDescending;
            return NSOrderedSame;
        }];
        line([NSString stringWithFormat:@"MOS-SORT-STABLE=%@", ostr(M)]);

        [M sortRange:NSMakeRange(1, 3) options:NSSortStable usingComparator:^NSComparisonResult(id x, id y) {
            return [[y description] compare:[x description]];
        }];
        line([NSString stringWithFormat:@"MOS-SORT-RANGE=%@", ostr(M)]);

        [M sortUsingDescriptors:[NSArray arrayWithObject:[NSSortDescriptor sortDescriptorWithKey:@"length" ascending:NO]]];
        line([NSString stringWithFormat:@"MOS-SORT-DESC=%@", ostr(M)]);

        M = [NSMutableOrderedSet orderedSetWithArray:[NSArray arrayWithObjects:@"a", @"b", @"c", @"d", @"e", nil]];
        id repl[2] = { @"X", @"Y" };
        [M replaceObjectsInRange:NSMakeRange(1, 2) withObjects:repl count:2];
        line([NSString stringWithFormat:@"MOS-REPL-RANGE=%@", ostr(M)]);

        M = [NSMutableOrderedSet orderedSetWithArray:[NSArray arrayWithObjects:@"a", @"b", @"c", @"d", @"e", nil]];
        [M replaceObjectsAtIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, 2)] withObjects:[NSArray arrayWithObjects:@"P", @"Q", nil]];
        line([NSString stringWithFormat:@"MOS-REPL-IDX=%@", ostr(M)]);

        M = [NSMutableOrderedSet orderedSetWithArray:[NSArray arrayWithObjects:@"a", @"b", @"c", nil]];
        [M setObject:@"Z" atIndexedSubscript:1];
        line([NSString stringWithFormat:@"MOS-SET-SUB=%@", ostr(M)]);

        M = [NSMutableOrderedSet orderedSetWithArray:[NSArray arrayWithObjects:@"a", @"b", @"c", @"b", nil]];
        [M removeObject:@"b"];
        line([NSString stringWithFormat:@"MOS-REMOVE=%@", ostr(M)]);

        M = [NSMutableOrderedSet orderedSetWithArray:[NSArray arrayWithObjects:@"a", @"b", @"c", @"d", nil]];
        [M removeObjectsInArray:[NSArray arrayWithObjects:@"d", @"a", @"zz", nil]];
        line([NSString stringWithFormat:@"MOS-REMOVE-ARRAY=%@", ostr(M)]);

        M = [NSMutableOrderedSet orderedSetWithCapacity:5];
        [M addObject:@"k"];
        line([NSString stringWithFormat:@"MOS-CAPACITY=%@ kind=%d", ostr(M), (int)[M isKindOfClass:[NSMutableOrderedSet class]]]);

        NSArray *paths = [NSArray arrayWithObjects:@"/a/b.txt", @"c", @"d.TXT", @"e.md", @"f.txt.bak", @"/g/.hidden", nil];
        line([NSString stringWithFormat:@"ARR-PATHS txt=%@", desc([paths pathsMatchingExtensions:[NSArray arrayWithObject:@"txt"]])]);
        line([NSString stringWithFormat:@"ARR-PATHS txt,md=%@", desc([paths pathsMatchingExtensions:[NSArray arrayWithObjects:@"txt", @"md", nil]])]);
        line([NSString stringWithFormat:@"ARR-PATHS empty=%@", desc([paths pathsMatchingExtensions:[NSArray array]])]);

        NSArray *unsorted = [NSArray arrayWithObjects:@"ccc", @"a", @"bb", @"dddd", @"ee", nil];
        line([NSString stringWithFormat:@"ARR-SORT-FUNC=%@", desc([unsorted sortedArrayUsingFunction:bylen context:NULL hint:nil])]);
        line([NSString stringWithFormat:@"ARR-SORT-FUNC-HINT=%@", desc([unsorted sortedArrayUsingFunction:bylen context:NULL hint:[NSData data]])]);

        NSDictionary *one = [NSDictionary dictionaryWithObject:@"v1" forKey:@"k1"];
        id objs[1] = { nil };
        id keys[1] = { nil };
        [one getObjects:objs andKeys:keys count:1];
        line([NSString stringWithFormat:@"DICT-GET count=1 obj=%@ key=%@", objs[0], keys[0]]);

        NSDictionary *three = [NSDictionary dictionaryWithObjectsAndKeys:@"va", @"ka", @"vb", @"kb", @"vc", @"kc", nil];
        id objs3[3] = { nil, nil, nil };
        id keys3[3] = { nil, nil, nil };
        [three getObjects:objs3 andKeys:keys3 count:3];
        NSMutableArray *pairs = [NSMutableArray array];
        for (int i = 0; i < 3; i++)
            [pairs addObject:[NSString stringWithFormat:@"%@=%@", keys3[i], objs3[i]]];
        line([NSString stringWithFormat:@"DICT-GET count=3 pairs=%@", strs(pairs)]);

        NSDictionary *two = [NSDictionary dictionaryWithObjectsAndKeys:@"xv", @"xk", @"yv", @"yk", nil];
        id objs2[1] = { nil };
        id keys2[1] = { nil };
        [two getObjects:objs2 andKeys:keys2 count:1];
        line([NSString stringWithFormat:@"DICT-GET count=1-of-2 has=%d", objs2[0] != nil &&
              [two objectForKey:keys2[0]] == objs2[0]]);

    }
    return 0;
}
