/* D1 step 3 probe: print a normalised view of the object graph obtained from
 * an unmodified host-compiled nib through the public NSNib API.  The same
 * source runs on the Apple host and in the guest; outputs are compared per
 * check.  No pointer addresses or locale-dependent formatting.  Top-level
 * objects are emitted sorted by their whole record text because NSNib's
 * order is not stable (host-measured 2026-12-10: raw order flipped between
 * runs in all three D1 fixtures; sorted output identical 10/10 runs). */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <string.h>

@interface NSNib (D1Private)
- (BOOL)instantiateNibWithOwner:(id)owner topLevelObjects:(NSArray **)objects;
@end

@interface D1Owner : NSObject
@end
@implementation D1Owner
@end

static NSString *d1_str(id o) {
    if (o == nil) return @"(nil)";
    if ([o isKindOfClass:[NSString class]]) return o;
    if ([o respondsToSelector:@selector(stringValue)]) return [o stringValue];
    return [o description];
}

static void d1_item(NSMutableString *out, NSMenuItem *item, int depth) {
    NSString *title = d1_str([item title]);
    NSString *key = d1_str([item keyEquivalent]);
    NSString *action = [item action] ? NSStringFromSelector([item action]) : @"(nil)";
    NSString *target = [item target] ? NSStringFromClass([[item target] class]) : @"(nil)";
    [out appendFormat:@"ITEM %d title=%s key=%s action=%s targetClass=%s state=%ld enabled=%d\n",
           depth, [title UTF8String], [key UTF8String], [action UTF8String],
           [target UTF8String], (long)[item state], [item isEnabled] ? 1 : 0];
    NSMenu *sub = [item submenu];
    if (sub != nil) {
        [out appendFormat:@"MENU %d title=%s items=%lu\n", depth + 1,
               [[sub title] UTF8String], (unsigned long)[sub numberOfItems]];
        NSUInteger i;
        for (i = 0; i < [sub numberOfItems]; i++)
            d1_item(out, [sub itemAtIndex:i], depth + 1);
    }
}

static void d1_object(NSMutableString *out, id o, int depth) {
    NSString *cls = NSStringFromClass([o class]);
    NSString *title = @"";
    NSString *frame = @"";
    if ([o respondsToSelector:@selector(title)] && [o isKindOfClass:[NSString class]] == NO)
        title = d1_str([o title]);
    if ([o isKindOfClass:[NSWindow class]]) {
        /* Screen geometry and WindowServer insets move origins between the
         * host Mac and the QEMU display; compare the stable frame sizes. */
        NSView *cv = [o contentView];
        [out appendFormat:@"OBJ %d class=%s title=%s styleMask=%lu contentSize=%s\n", depth,
               [cls UTF8String], [title UTF8String], (unsigned long)[o styleMask],
               [NSStringFromSize([cv frame].size) UTF8String]];
        [out appendFormat:@"VIEW %d class=%s frameSize=%s\n", depth,
               [NSStringFromClass([cv class]) UTF8String],
               [NSStringFromSize([cv frame].size) UTF8String]];
    } else if ([o isKindOfClass:[NSView class]]) {
        [out appendFormat:@"OBJ %d class=%s frameSize=%s\n", depth, [cls UTF8String],
               [NSStringFromSize([o frame].size) UTF8String]];
    } else if ([o isKindOfClass:[NSMenu class]]) {
        [out appendFormat:@"MENU %d title=%s items=%lu\n", depth,
               [d1_str([o title]) UTF8String], (unsigned long)[o numberOfItems]];
        NSUInteger i;
        for (i = 0; i < [o numberOfItems]; i++) d1_item(out, [o itemAtIndex:i], depth);
    } else {
        [out appendFormat:@"OBJ %d class=%s\n", depth, [cls UTF8String]];
    }
}

static NSComparisonResult d1_cmp(id a, id b, void *ctx) {
    (void)ctx;
    int c = strcmp([a UTF8String], [b UTF8String]);
    return c < 0 ? NSOrderedAscending : (c > 0 ? NSOrderedDescending : NSOrderedSame);
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    int i;
    printf("D1GRAPH-BEGIN\n");
    for (i = 1; i < argc; i++) {
        printf("=== %s ===\n", strrchr(argv[i], '/') ? strrchr(argv[i], '/') + 1 : argv[i]);
        NSBundle *bundle = [NSBundle bundleWithPath:[NSString stringWithUTF8String:argv[i]]];
        NSNib *nib = [[NSNib alloc] initWithNibNamed:@"Case" bundle:bundle];
        if (nib == nil) { printf("NIL-NIB\n"); continue; }
        [NSApplication sharedApplication];
        NSArray *top = nil;
        D1Owner *owner = [D1Owner new];
        BOOL ok = NO;
        @try {
            ok = [nib instantiateNibWithOwner:owner topLevelObjects:&top];
        } @catch (NSException *e) {
            printf("EXCEPTION %s: %s\n", [[e name] UTF8String], [[e reason] UTF8String]);
        }
        printf("INSTANTIATE=%d top=%lu\n", ok ? 1 : 0, (unsigned long)[top count]);
        NSMutableArray *blocks = [NSMutableArray arrayWithCapacity:[top count]];
        NSUInteger j;
        for (j = 0; j < [top count]; j++) {
            NSMutableString *block = [NSMutableString string];
            d1_object(block, [top objectAtIndex:j], 0);
            [blocks addObject:block];
        }
        [blocks sortUsingFunction:d1_cmp context:NULL];
        for (j = 0; j < [blocks count]; j++)
            fputs([[blocks objectAtIndex:j] UTF8String], stdout);
        [owner release];
        [nib release];
    }
    printf("D1GRAPH-END\n");
    [pool release];
    return 0;
}
