/* SPDX-License-Identifier: MPL-2.0 */
/* F134 differential probe: NSArray difference/apply API, URL contents API,
   KVO context variants. Run on the host Mac and in the guest; outputs must
   match line by line. */
#import <Foundation/Foundation.h>

static unsigned rnd_state;
static unsigned rnd(void) {
    rnd_state = rnd_state * 1664525u + 1013904223u;
    return (rnd_state >> 16) & 0x7fff;
}

static NSString *digits(NSArray *a) {
    NSMutableString *s = [NSMutableString string];
    for (id o in a) [s appendFormat:@"%@", o];
    return s;
}

static NSString *changes(NSArray *c) {
    NSMutableString *s = [NSMutableString string];
    for (NSOrderedCollectionChange *x in c) {
        [s appendFormat:@"%lu:", (unsigned long)x.index];
        if (x.object) [s appendFormat:@"%@", x.object]; else [s appendString:@"-"];
        if (x.associatedIndex != NSNotFound)
            [s appendFormat:@":%lu ", (unsigned long)x.associatedIndex];
        else
            [s appendString:@":- "];
    }
    return s;
}

static void dumpDiff(NSString *tag, NSArray *receiver, NSArray *other,
                     NSOrderedCollectionDifferenceCalculationOptions opts) {
    NSOrderedCollectionDifference *d = [receiver differenceFromArray:other withOptions:opts];
    BOOL omits = (opts & (NSOrderedCollectionDifferenceCalculationOmitInsertedObjects |
                          NSOrderedCollectionDifferenceCalculationOmitRemovedObjects)) != 0;
    NSArray *applied = omits ? nil : [other arrayByApplyingDifference:d];
    NSArray *inverse = omits ? nil : [receiver arrayByApplyingDifference:[d inverseDifference]];
    printf("%s %s|%s|R[%s]I[%s]has=%d apply=%s inv=%s\n",
           [tag UTF8String], [digits(receiver) UTF8String], [digits(other) UTF8String],
           [changes([d removals]) UTF8String], [changes([d insertions]) UTF8String],
           (int)[d hasChanges],
           applied ? [digits(applied) UTF8String] : "-",
           inverse ? [digits(inverse) UTF8String] : "-");
}

static void diffSection(void) {
    rnd_state = 1;
    for (int c = 0; c < 40; c++) {
        NSUInteger n = 1 + rnd() % 6;
        NSMutableArray *a = [NSMutableArray array];
        for (NSUInteger i = 0; i < n; i++) [a addObject:[NSNumber numberWithInt:rnd() % 5]];
        NSMutableArray *b = [NSMutableArray arrayWithArray:a];
        switch (rnd() % 5) {
        case 0:
            if ([b count]) [b removeObjectAtIndex:rnd() % [b count]];
            break;
        case 1:
            [b insertObject:[NSNumber numberWithInt:rnd() % 5] atIndex:rnd() % ([b count] + 1)];
            break;
        case 2:
            if ([b count] > 1) {
                NSUInteger from = rnd() % [b count];
                id o = [[b objectAtIndex:from] retain];
                [b removeObjectAtIndex:from];
                [b insertObject:o atIndex:rnd() % ([b count] + 1)];
                [o release];
            }
            break;
        case 3:
            if ([b count] > 1)
                [b exchangeObjectAtIndex:rnd() % [b count] withObjectAtIndex:rnd() % [b count]];
            break;
        case 4:
            [b addObjectsFromArray:a];
            break;
        }
        dumpDiff(@"D", a, b, 0);
        dumpDiff(@"M", a, b, NSOrderedCollectionDifferenceCalculationInferMoves);
    }

    NSArray *a = [NSArray arrayWithObjects:@1, @2, @3, @2, nil];
    NSArray *b = [NSArray arrayWithObjects:@2, @3, @2, @1, @2, nil];
    dumpDiff(@"O0", a, b, 0);
    dumpDiff(@"OI", a, b, NSOrderedCollectionDifferenceCalculationOmitInsertedObjects);
    dumpDiff(@"OR", a, b, NSOrderedCollectionDifferenceCalculationOmitRemovedObjects);
    dumpDiff(@"OM", a, b, NSOrderedCollectionDifferenceCalculationInferMoves);
    dumpDiff(@"OMI", a, b, NSOrderedCollectionDifferenceCalculationInferMoves |
                                  NSOrderedCollectionDifferenceCalculationOmitInsertedObjects);
    dumpDiff(@"OMR", a, b, NSOrderedCollectionDifferenceCalculationInferMoves |
                                  NSOrderedCollectionDifferenceCalculationOmitRemovedObjects);
    dumpDiff(@"E0", [NSArray array], [NSArray array], 0);
    dumpDiff(@"E1", [NSArray array], [NSArray arrayWithObject:@7], 0);
    dumpDiff(@"E2", [NSArray arrayWithObject:@7], [NSArray array], 0);
    dumpDiff(@"E3", [NSArray arrayWithObject:@7], [NSArray arrayWithObject:@7], 0);

    NSMutableString *pairs = [NSMutableString string];
    NSOrderedCollectionDifference *d =
        [[NSArray arrayWithObjects:@"a", @"B", @"c", nil] differenceFromArray:
             [NSArray arrayWithObjects:@"A", @"b", @"C", nil]
        withOptions:0
        usingEquivalenceTest:^BOOL(id x, id y) {
            [pairs appendFormat:@"%@,%@ ", x, y];
            return [[x lowercaseString] isEqual:[y lowercaseString]];
        }];
    printf("EQ pairs=[%s] R[%s] I[%s]\n", [pairs UTF8String],
           [changes([d removals]) UTF8String], [changes([d insertions]) UTF8String]);

    NSOrderedCollectionDifference *oob =
        [[NSOrderedCollectionDifference alloc]
            initWithInsertIndexes:[NSIndexSet indexSetWithIndex:5]
                 insertedObjects:[NSArray arrayWithObject:@"x"]
                    removeIndexes:[NSIndexSet indexSet]
                   removedObjects:[NSArray array]];
    NSArray *oobResult = [[NSArray arrayWithObject:@1] arrayByApplyingDifference:oob];
    printf("A ins5 on [1]=%s\n", oobResult ? [digits(oobResult) UTF8String] : "nil");

    NSMutableArray *m = [NSMutableArray arrayWithObjects:@2, @3, @2, @1, @2, nil];
    [m applyDifference:[a differenceFromArray:b]];
    printf("A mutable=%s\n", [digits(m) UTF8String]);
    m = [NSMutableArray arrayWithObjects:@9, @8, nil];
    @try {
        [m applyDifference:[a differenceFromArray:[NSArray arrayWithObjects:@1, @2, @3, nil]]];
        printf("A mutable-oob=no raise %s\n", [digits(m) UTF8String]);
    } @catch (NSException *e) {
        printf("A mutable-oob raised %s\n", [[e name] UTF8String]);
    }

    m = [NSMutableArray arrayWithObjects:@5, @1, @4, @2, nil];
    [m sortUsingComparator:^NSComparisonResult(id x, id y) { return [x compare:y]; }];
    printf("S sorted=%s\n", [digits(m) UTF8String]);
    [m sortWithOptions:NSSortStable usingComparator:^NSComparisonResult(id x, id y) {
        return [x compare:y] == NSOrderedAscending ? NSOrderedDescending : NSOrderedAscending;
    }];
    printf("S rev=%s\n", [digits(m) UTF8String]);
}

static void urlSection(void) {
    NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F134-probe.plist"];
    NSURL *url = [NSURL fileURLWithPath:path];
    NSError *err = nil;
    BOOL ok = [[NSArray arrayWithObjects:@"a", @2, @"n", nil]
                  writeToURL:url error:&err];
    printf("U write ok=%d err=%d\n", (int)ok, err == nil);
    err = nil;
    NSArray *back = [NSArray arrayWithContentsOfURL:url error:&err];
    printf("U read %s err=%d\n", back ? [digits(back) UTF8String] : "nil", err == nil);

    err = nil;
    back = [NSArray arrayWithContentsOfURL:[NSURL fileURLWithPath:@"/nonexistent/F134-no.plist"] error:&err];
    printf("U missing a=%d err=%s/%ld\n", back == nil, [[err domain] UTF8String], (long)[err code]);

    err = nil;
    back = [NSArray arrayWithContentsOfURL:[NSURL URLWithString:@"http://example.com/x"] error:&err];
    printf("U http a=%d err=%s/%ld\n", back == nil, [[err domain] UTF8String], (long)[err code]);

    err = nil;
    ok = [[NSArray arrayWithObject:@1] writeToURL:[NSURL fileURLWithPath:@"/nonexistent/dir/x.plist"] error:&err];
    printf("U writebad ok=%d err=%s/%ld\n", (int)ok, [[err domain] UTF8String], (long)[err code]);

    [[NSDictionary dictionaryWithObject:@1 forKey:@"k"] writeToURL:url atomically:YES];
    err = nil;
    back = [NSArray arrayWithContentsOfURL:url error:&err];
    printf("U dict a=%d err=%s/%ld\n", back == nil, [[err domain] UTF8String], (long)[err code]);
    [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
}

static int sent1, sent2, notifications;

@interface F134KVOFoo : NSObject { int _x; }
- (int)x;
- (void)setX:(int)v;
@end
@implementation F134KVOFoo
- (int)x { return _x; }
- (void)setX:(int)v { _x = v; }
@end

@interface F134KVOObserver : NSObject
@end
@implementation F134KVOObserver
- (void)observeValueForKeyPath:(NSString *)k ofObject:(id)o change:(NSDictionary *)c context:(void *)ctx {
    notifications++;
    printf("K observe ctx1=%d ctx2=%d\n", ctx == &sent1, ctx == &sent2);
}
@end

static void kvoSection(void) {
    F134KVOFoo *f = [[F134KVOFoo alloc] init];
    F134KVOObserver *o = [[F134KVOObserver alloc] init];
    [f addObserver:o forKeyPath:@"x" options:0 context:&sent1];
    [f setX:5];
    @try {
        [f removeObserver:o forKeyPath:@"x" context:&sent2];
        printf("K mismatch no raise\n");
    } @catch (NSException *e) {
        printf("K mismatch raised %s\n", [[e name] UTF8String]);
    }
    [f removeObserver:o forKeyPath:@"x" context:&sent1];
    printf("K match removed\n");
    @try {
        [f removeObserver:o forKeyPath:@"x" context:&sent1];
        printf("K double no raise\n");
    } @catch (NSException *e) {
        printf("K double raised %s\n", [[e name] UTF8String]);
    }
    printf("K notifications=%d\n", notifications);
    [f release];
    [o release];
}

int main(void) {
    @autoreleasepool {
        diffSection();
        urlSection();
        kvoSection();
    }
    return 0;
}
