/* SPDX-License-Identifier: MPL-2.0 */
/* F42 host probe: NSOrderedCollectionDifference and NSOrderedCollectionChange.
   Build: clang -fobjc-arc -framework Foundation ordered.m -o ordered
   Output is stable text; the guest run must match ordered.host.txt. */

#import <Foundation/Foundation.h>

static NSString *ascii(NSString *s) {
    if (s == nil) return @"<nil>";
    NSMutableString *r = [NSMutableString string];
    for (NSUInteger i = 0; i < [s length]; i++) {
        unichar c = [s characterAtIndex:i];
        if (c >= 32 && c < 127) [r appendFormat:@"%C", c];
        else [r appendFormat:@"\\u%04x", c];
    }
    return r;
}

static void line(NSString *tag, NSString *value) {
    printf("%s|%s\n", [tag UTF8String], [ascii(value) description].UTF8String);
}

static NSString *changesString(NSArray *changes) {
    NSMutableString *s = [NSMutableString string];
    for (NSOrderedCollectionChange *c in changes) {
        [s appendFormat:@"[%ld idx=%lu obj=%@ assoc=%lu]",
            (long)c.changeType, (unsigned long)c.index, c.object, (unsigned long)c.associatedIndex];
    }
    return s;
}

int main(void) {
    @autoreleasepool {
        NSOrderedCollectionChange *ins = [NSOrderedCollectionChange changeWithObject:@"b"
            type:NSCollectionChangeInsert index:1];
        NSOrderedCollectionChange *rem = [NSOrderedCollectionChange changeWithObject:@"c"
            type:NSCollectionChangeRemove index:2];
        NSOrderedCollectionChange *mov = [NSOrderedCollectionChange changeWithObject:@"d"
            type:NSCollectionChangeInsert index:4 associatedIndex:0];
        line(@"chg.ins.type", [NSString stringWithFormat:@"%ld", (long)ins.changeType]);
        line(@"chg.ins.index", [NSString stringWithFormat:@"%lu", (unsigned long)ins.index]);
        line(@"chg.ins.object", ins.object);
        line(@"chg.ins.assoc", [NSString stringWithFormat:@"%lu", (unsigned long)ins.associatedIndex]);
        line(@"chg.mov.assoc", [NSString stringWithFormat:@"%lu", (unsigned long)mov.associatedIndex]);
        line(@"chg.rem.type", [NSString stringWithFormat:@"%ld", (long)rem.changeType]);

        NSOrderedCollectionDifference *diff = [[NSOrderedCollectionDifference alloc]
            initWithChanges:@[ins, rem]];
        line(@"diff.hasChanges", diff.hasChanges ? @"YES" : @"NO");
        line(@"diff.insertions", changesString(diff.insertions));
        line(@"diff.removals", changesString(diff.removals));

        NSOrderedCollectionDifference *empty = [[NSOrderedCollectionDifference alloc]
            initWithInsertIndexes:[NSIndexSet indexSet] insertedObjects:@[]
            removeIndexes:[NSIndexSet indexSet] removedObjects:@[]];
        line(@"diff.empty.hasChanges", empty.hasChanges ? @"YES" : @"NO");
        line(@"diff.empty.insertions", changesString(empty.insertions));

        NSIndexSet *inserts = [NSIndexSet indexSetWithIndex:0];
        NSIndexSet *removes = [NSIndexSet indexSetWithIndex:2];
        NSOrderedCollectionDifference *d2 = [[NSOrderedCollectionDifference alloc]
            initWithInsertIndexes:inserts insertedObjects:@[@"x"]
            removeIndexes:removes removedObjects:@[@"y"]];
        line(@"d2.insertions", changesString(d2.insertions));
        line(@"d2.removals", changesString(d2.removals));
        NSOrderedCollectionDifference *inv = [d2 inverseDifference];
        line(@"d2.inverse.insertions", changesString(inv.insertions));
        line(@"d2.inverse.removals", changesString(inv.removals));

        NSOrderedCollectionDifference *transformed = [d2 differenceByTransformingChangesWithBlock:
            ^NSOrderedCollectionChange *(NSOrderedCollectionChange *change) {
                return [NSOrderedCollectionChange changeWithObject:[[change object] uppercaseString]
                    type:[change changeType] index:[change index] associatedIndex:[change associatedIndex]];
            }];
        line(@"d2.transformed.insertions", changesString(transformed.insertions));
        line(@"d2.transformed.removals", changesString(transformed.removals));

        NSMutableString *enumerated = [NSMutableString string];
        for (NSOrderedCollectionChange *c in d2)
            [enumerated appendFormat:@"(%ld,%lu,%@)", (long)c.changeType, (unsigned long)c.index, c.object];
        line(@"d2.enumerated", enumerated);
    }
    return 0;
}
