#import <Foundation/Foundation.h>
#import "probeutil.h"

static void dumpEnum(NSEnumerator *e) {
    id o;
    while ((o = [e nextObject]) != nil) printf("%s ", [(NSString *)o UTF8String]);
    printf("\n");
}

int main(void) {
    @autoreleasepool {
        NSOrderedSet *s = [NSOrderedSet orderedSetWithObjects:@"a", @"b", @"c", nil];
        printf("count %lu first %s last %s\n", (unsigned long)[s count],
            [[s firstObject] UTF8String], [[s lastObject] UTF8String]);
        printf("at %s %s idx %lu %lu contains %d %d\n",
            [[s objectAtIndex:0] UTF8String], [[s objectAtIndex:2] UTF8String],
            (unsigned long)[s indexOfObject:@"b"], (unsigned long)[s indexOfObject:@"z"],
            [s containsObject:@"c"], [s containsObject:@"z"]);
        printf("array %s set %lu\n",
            [[[s array] componentsJoinedByString:@","] UTF8String],
            (unsigned long)[[s set] count]);
        printf("rev %s\n",
            [[[[s reversedOrderedSet] array] componentsJoinedByString:@","] UTF8String]);
        printf("desc %s\n", [[s description] UTF8String]);
        printf("class %s copy %s mutable %s\n", canonClass(s),
            canonClass([s copy]), canonClass([s mutableCopy]));

        NSOrderedSet *t = [NSOrderedSet orderedSetWithArray:@[@"c", @"b", @"a"]];
        printf("eq %d %d inter %d %d sub %d %d\n",
            [s isEqualToOrderedSet:t], [s isEqualToOrderedSet:s],
            [s intersectsOrderedSet:t], [s intersectsSet:[NSSet setWithObject:@"b"]],
            [s isSubsetOfOrderedSet:t], [s isSubsetOfSet:[NSSet setWithObject:@"a"]]);
        printf("enum ");
        dumpEnum([s objectEnumerator]);
        printf("reverse ");
        dumpEnum([s reverseObjectEnumerator]);

        NSMutableOrderedSet *m = [NSMutableOrderedSet orderedSetWithArray:@[@"x", @"y"]];
        [m addObject:@"z"];
        [m addObject:@"x"];
        [m insertObject:@"w" atIndex:0];
        [m removeObjectAtIndex:2];
        [m replaceObjectAtIndex:1 withObject:@"q"];
        [m exchangeObjectAtIndex:0 withObjectAtIndex:2];
        printf("mut %s\n", [[[m array] componentsJoinedByString:@","] UTF8String]);
        [m moveObjectsAtIndexes:[NSIndexSet indexSetWithIndex:0] toIndex:2];
        printf("move %s\n", [[[m array] componentsJoinedByString:@","] UTF8String]);
        [m setObject:@"s" atIndex:0];
        printf("set %s\n", [[[m array] componentsJoinedByString:@","] UTF8String]);
        printf("mutdesc %s\n", [[m description] UTF8String]);

        NSArray *sorted = [s sortedArrayUsingComparator:^NSComparisonResult(id a, id b) {
            return [(NSString *)b compare:(NSString *)a];
        }];
        printf("sorted %s\n", [[sorted componentsJoinedByString:@","] UTF8String]);
        NSUInteger idx = [s indexOfObject:@"b" inSortedRange:NSMakeRange(0, 3)
            options:0 usingComparator:^NSComparisonResult(id a, id b) {
                return [(NSString *)a compare:(NSString *)b];
            }];
        printf("bsearch %lu\n", (unsigned long)idx);

        __block NSMutableString *seen = [NSMutableString string];
        [s enumerateObjectsUsingBlock:^(id obj, NSUInteger i, BOOL *stop) {
            [seen appendFormat:@"%lu:%@ ", (unsigned long)i, obj];
            if (i == 1) *stop = YES;
        }];
        printf("block %s\n", [seen UTF8String]);
        printf("empty %lu %p %p\n", (unsigned long)[[NSOrderedSet orderedSet] count],
            [[NSOrderedSet orderedSet] firstObject], [[NSOrderedSet orderedSet] lastObject]);
        printf("emptydesc [%s] onedesc [%s]\n",
            [[[NSOrderedSet orderedSet] description] UTF8String],
            [[[NSOrderedSet orderedSetWithObject:@"x"] description] UTF8String]);
    }
    return 0;
}
