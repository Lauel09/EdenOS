/* D1 stretch probe: instantiate a window from an unmodified host nib and
 * keep it on screen long enough for a screendump. */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <unistd.h>

@interface NSNib (D1Private)
- (BOOL)instantiateNibWithOwner:(id)owner topLevelObjects:(NSArray **)objects;
@end

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    NSBundle *bundle = [NSBundle bundleWithPath:[NSString stringWithUTF8String:argv[1]]];
    NSNib *nib = [[NSNib alloc] initWithNibNamed:@"Case" bundle:bundle];
    NSArray *top = nil;
    NSObject *owner = [NSObject new];
    BOOL ok = NO;
    @try { ok = [nib instantiateNibWithOwner:owner topLevelObjects:&top]; }
    @catch (NSException *e) { printf("EXCEPTION %s\n", [[e reason] UTF8String]); }
    NSString *title = @"(nil)";
    for (id o in top) {
        if ([o isKindOfClass:[NSWindow class]]) {
            title = [o title];
            [o makeKeyAndOrderFront:nil];
        }
    }
    printf("D1WIN instantiate=%d top=%lu title=%s\n", ok ? 1 : 0,
           (unsigned long)[top count], [title UTF8String]);
    fflush(stdout);
    printf("D1WIN-READY\n"); fflush(stdout);
    sleep(40);
    printf("D1WIN-DONE\n"); fflush(stdout);
    [pool release];
    return 0;
}
