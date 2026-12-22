// SPDX-License-Identifier: MPL-2.0
// F131: modern NSHashTable differential probe. The golden is two identical
// host runs; hash order is never printed (arrays are sorted first).
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdarg.h>

static void p(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n");
}

static NSString *sorted(NSArray *a) {
    NSArray *s = [a sortedArrayUsingSelector:@selector(compare:)];
    NSMutableString *m = [NSMutableString string];
    for (NSUInteger i = 0; i < [s count]; i++) {
        if (i) [m appendString:@","];
        [m appendString:[[s objectAtIndex:i] description]];
    }
    return m;
}
static NSString *sortedTable(NSHashTable *t) { return sorted([t allObjects]); }
static NSString *sortedSet(NSSet *s) { return sorted([s allObjects]); }

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        // Strong memory, object personality.
        NSHashTable *t = [NSHashTable hashTableWithOptions:NSHashTableStrongMemory];
        p("strong.count0=%lu", (unsigned long)[t count]);
        NSMutableString *s1 = [NSMutableString stringWithString:@"alpha"];
        [t addObject:s1];
        [t addObject:@"alpha"];
        p("strong.count1=%lu", (unsigned long)[t count]);
        p("strong.memberIsFirst=%d", [t member:@"alpha"] == s1 ? 1 : 0);
        p("strong.contains=%d", [t containsObject:@"alpha"] ? 1 : 0);
        p("strong.all=%s", [sortedTable(t) UTF8String]);
        p("strong.set=%s", [sortedSet([t setRepresentation]) UTF8String]);
        p("strong.any=%d", [t anyObject] == [t member:@"alpha"] ? 1 : 0);
        NSUInteger n = 0; for (id o in t) { (void)o; n++; }
        p("strong.fast=%lu", (unsigned long)n);
        n = 0; NSEnumerator *e = [t objectEnumerator];
        while ([e nextObject] != nil) n++;
        p("strong.enum=%lu", (unsigned long)n);
        [t removeObject:@"alpha"];
        p("strong.countRemove=%lu", (unsigned long)[t count]);
        [t addObject:@"a"]; [t addObject:@"b"];
        [t removeAllObjects];
        p("strong.countRemoveAll=%lu", (unsigned long)[t count]);

        // CopyIn: adding a mutable string stores an immutable copy.
        NSHashTable *tc = [NSHashTable hashTableWithOptions:NSHashTableCopyIn];
        NSMutableString *m = [NSMutableString stringWithString:@"beta"];
        [tc addObject:m];
        [m appendString:@"X"];
        p("copyin.count=%lu", (unsigned long)[tc count]);
        p("copyin.old=%d", [tc containsObject:@"beta"] ? 1 : 0);
        p("copyin.new=%d", [tc containsObject:@"betaX"] ? 1 : 0);
        p("copyin.all=%s", [sortedTable(tc) UTF8String]);
        p("copyin.memberMutable=%d", [[tc member:@"beta"] respondsToSelector:@selector(appendString:)] ? 1 : 0);

        // Object pointer personality: identity, not equality.
        NSHashTable *tp = [NSHashTable hashTableWithOptions:NSHashTableObjectPointerPersonality];
        NSString *a = [[NSMutableString alloc] initWithString:@"gamma"];
        NSString *b = [[NSMutableString alloc] initWithString:@"gamma"];
        p("ptr.distinct=%d", a != b ? 1 : 0);
        [tp addObject:a]; [tp addObject:b];
        p("ptr.count=%lu", (unsigned long)[tp count]);
        p("ptr.containsA=%d", [tp containsObject:a] ? 1 : 0);
        [tp removeObject:b];
        p("ptr.countAfter=%lu", (unsigned long)[tp count]);
        p("ptr.all=%s", [sortedTable(tp) UTF8String]);
        [a release]; [b release];

        // Set algebra.
        NSHashTable *x = [NSHashTable hashTableWithOptions:NSHashTableStrongMemory];
        [x addObject:@"1"]; [x addObject:@"2"]; [x addObject:@"3"];
        NSHashTable *y = [NSHashTable hashTableWithOptions:NSHashTableStrongMemory];
        [y addObject:@"3"]; [y addObject:@"4"];
        p("ops.intersects=%d", [x intersectsHashTable:y] ? 1 : 0);
        p("ops.equal=%d", [x isEqualToHashTable:y] ? 1 : 0);
        p("ops.subsetXY=%d", [x isSubsetOfHashTable:y] ? 1 : 0);
        p("ops.subsetYX=%d", [y isSubsetOfHashTable:x] ? 1 : 0);
        NSHashTable *z = [[x copy] autorelease];
        [z intersectHashTable:y];
        p("ops.intersect=%s", [sortedTable(z) UTF8String]);
        z = [[x copy] autorelease];
        [z unionHashTable:y];
        p("ops.union=%s", [sortedTable(z) UTF8String]);
        z = [[x copy] autorelease];
        [z minusHashTable:y];
        p("ops.minus=%s", [sortedTable(z) UTF8String]);
        NSHashTable *x2 = [NSHashTable hashTableWithOptions:NSHashTableStrongMemory];
        [x2 addObject:@"2"]; [x2 addObject:@"1"]; [x2 addObject:@"3"];
        p("ops.equalSame=%d", [x isEqualToHashTable:x2] ? 1 : 0);

        // copy is independent and still mutable.
        NSHashTable *cp = [[x copy] autorelease];
        [cp addObject:@"9"];
        p("copy.indep=%d %lu %lu", [x containsObject:@"9"] ? 0 : 1,
          (unsigned long)[x count], (unsigned long)[cp count]);

        // Init variants.
        NSHashTable *ic = [[[NSHashTable alloc] initWithOptions:
            NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPersonality
            capacity:0] autorelease];
        [ic addObject:@"k"];
        p("init.count=%lu", (unsigned long)[ic count]);
        p("init.pf=%d", [ic pointerFunctions] != nil ? 1 : 0);
        NSPointerFunctions *pf = [NSPointerFunctions pointerFunctionsWithOptions:
            NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPersonality];
        NSHashTable *ip = [[[NSHashTable alloc] initWithPointerFunctions:pf capacity:10] autorelease];
        [ip addObject:@"v"];
        p("initpf.count=%lu", (unsigned long)[ip count]);
        p("initpf.contains=%d", [ip containsObject:@"v"] ? 1 : 0);

        // Legacy C API shares the class layout.
        NSHashTable *lt = NSCreateHashTable(NSObjectHashCallBacks, 4);
        NSHashInsert(lt, @"legacy1");
        NSHashInsert(lt, @"legacy2");
        p("legacy.count=%lu", (unsigned long)NSCountHashTable(lt));
        p("legacy.get=%d", NSHashGet(lt, @"legacy1") != NULL ? 1 : 0);
        p("legacy.all=%s", [sorted(NSAllHashTableObjects(lt)) UTF8String]);
        NSUInteger ln = 0;
        NSHashEnumerator le = NSEnumerateHashTable(lt);
        while (NSNextHashEnumeratorItem(&le) != NULL) ln++;
        p("legacy.enum=%lu", (unsigned long)ln);
        NSFreeHashTable(lt);
    }
    return 0;
}
