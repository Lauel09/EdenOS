/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
// issue408_screen_refresh_leak_test.m -- -[NSDisplay _refreshScreens] must not
// leak an NSScreen when a display is added and the removed screen must
// deallocate once no holder needs it. Compile once as the test executable and
// once with -DEDEN408_INTERPOSE as the DYLD_INSERT_LIBRARIES display shim.

#ifdef EDEN408_INTERPOSE
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <SkyLight/SkyLight.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

static CGDirectDisplayID eden408MainID(void) {
    static CGDirectDisplayID (*realFn)(void) = NULL;
    if (realFn == NULL)
        realFn = (CGDirectDisplayID (*)(void))dlsym(RTLD_NEXT, "SLMainDisplayID");
    return realFn ? realFn() : 1u;
}

static CGDirectDisplayID eden408ExtraID(void) {
    CGDirectDisplayID mainID = eden408MainID();
    CGDirectDisplayID extra = 0x00000408u;
    if (extra == 0 || extra == mainID)
        extra = mainID + 1;
    return extra;
}

static int eden408ExtraEnabled(void) {
    const char *v = getenv("EDEN408_EXTRA_DISPLAY");
    return v != NULL && v[0] != '\0' && strcmp(v, "0") != 0;
}

static CGError eden408ActiveList(uint32_t maxDisplays, CGDirectDisplayID *list, uint32_t *count) {
    uint32_t total = eden408ExtraEnabled() ? 2u : 1u;
    if (count != NULL)
        *count = (maxDisplays < total) ? maxDisplays : total;
    if (list != NULL && maxDisplays > 0) {
        list[0] = eden408MainID();
        if (maxDisplays > 1 && total > 1)
            list[1] = eden408ExtraID();
    }
    return kCGErrorSuccess;
}

static size_t eden408PixelsWide(unsigned int display) {
    if (eden408ExtraEnabled() && display == eden408ExtraID())
        return 1920;
    return 1280;
}

static size_t eden408PixelsHigh(unsigned int display) {
    if (eden408ExtraEnabled() && display == eden408ExtraID())
        return 1080;
    return 800;
}

static CGDisplayModeRef eden408CopyMode(CGDirectDisplayID display) {
    static CGDisplayModeRef (*realFn)(CGDirectDisplayID) = NULL;
    if (realFn == NULL)
        realFn =
            (CGDisplayModeRef (*)(CGDirectDisplayID))dlsym(RTLD_NEXT, "CGDisplayCopyDisplayMode");
    CGDirectDisplayID mainID = eden408MainID();
    if (display != mainID && display != eden408ExtraID())
        return NULL;
    return realFn ? realFn(mainID) : NULL;
}

static const void *eden408Interposers[] __attribute__((used, section("__DATA,__interpose"))) = {
    (const void *)eden408ActiveList, (const void *)CGGetActiveDisplayList,
    (const void *)eden408PixelsWide, (const void *)SLDisplayPixelsWide,
    (const void *)eden408PixelsHigh, (const void *)SLDisplayPixelsHigh,
    (const void *)eden408CopyMode,   (const void *)CGDisplayCopyDisplayMode,
};

#else

#import <AppKit/AppKit.h>
#import <AppKit/NSDisplay.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>

@interface NSDisplay (Eden408Test)
- (void)_refreshScreens;
@end

@interface NSApplication (Eden408Test)
- (void)_removeWindow:(NSWindow *)window;
@end

static int gFails = 0;
static int gChecks = 0;
static BOOL gStartupScreenDeallocated = NO;
static BOOL gRemovedScreenDeallocated = NO;

@interface Eden408DeallocWatch : NSObject {
    BOOL *_flag;
}
- (id)initWithFlag:(BOOL *)flag;
@end

@implementation Eden408DeallocWatch
- (id)initWithFlag:(BOOL *)flag {
    self = [super init];
    if (self != nil)
        _flag = flag;
    return self;
}

- (void)dealloc {
    if (_flag != NULL)
        *_flag = YES;
    [super dealloc];
}
@end

static void check(const char *name, BOOL ok) {
    gChecks++;
    if (!ok)
        gFails++;
    printf("CHECK %s: %d\n", name, ok ? 1 : 0);
    fflush(stdout);
}

static char gWatchKey;

int main(void) {
    @autoreleasepool {
        setenv("EDEN408_EXTRA_DISPLAY", "1", 1);
        [NSApplication sharedApplication];

        NSScreen *mainScreen = nil;
        BOOL haveStartupScreen = NO;
        @autoreleasepool {
            NSArray *initial = [NSScreen screens];
            check("initial_screen_count", [initial count] == 2);
            if ([initial count] == 2) {
                mainScreen = [[initial objectAtIndex:0] retain];
                NSScreen *startupScreen = [initial objectAtIndex:1];
                check("startup_screen_frame", [startupScreen frame].size.width == 1920.0 &&
                                                  [startupScreen frame].size.height == 1080.0);
                Eden408DeallocWatch *watch =
                    [[Eden408DeallocWatch alloc] initWithFlag:&gStartupScreenDeallocated];
                objc_setAssociatedObject(startupScreen, &gWatchKey, watch,
                                         OBJC_ASSOCIATION_RETAIN_NONATOMIC);
                [watch release];
                haveStartupScreen = YES;
            }
        }
        if (!haveStartupScreen) {
            [mainScreen release];
            goto done;
        }

        setenv("EDEN408_EXTRA_DISPLAY", "0", 1);
        [[NSDisplay currentDisplay] _refreshScreens];
        NSArray *afterStartup = [NSScreen screens];
        check("startup_removed_screen_count", [afterStartup count] == 1);
        check("startup_kept_screen_valid",
              [afterStartup count] == 1 && [[afterStartup objectAtIndex:0] isEqual:mainScreen] &&
                  [[afterStartup objectAtIndex:0] frame].size.width > 0);
        check("startup_removed_screen_deallocated", gStartupScreenDeallocated);

        NSWindow *window = nil;
        NSWindow *preferred = nil;
        BOOL haveExtra = NO;
        @autoreleasepool {
            setenv("EDEN408_EXTRA_DISPLAY", "1", 1);
            [[NSDisplay currentDisplay] _refreshScreens];
            NSArray *two = [NSScreen screens];
            check("added_screen_count", [two count] == 2);
            check("main_screen_kept",
                  [two count] > 0 && [[two objectAtIndex:0] isEqual:mainScreen]);
            if ([two count] == 2) {
                NSScreen *extraScreen = [two objectAtIndex:1];
                check("added_screen_frame", [extraScreen frame].size.width == 1920.0 &&
                                                [extraScreen frame].size.height == 1080.0);

                Eden408DeallocWatch *watch =
                    [[Eden408DeallocWatch alloc] initWithFlag:&gRemovedScreenDeallocated];
                objc_setAssociatedObject(extraScreen, &gWatchKey, watch,
                                         OBJC_ASSOCIATION_RETAIN_NONATOMIC);
                [watch release];

                window = [[NSWindow alloc]
                    initWithContentRect:NSMakeRect(100, 100, 300, 200)
                              styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                                backing:NSBackingStoreBuffered
                                  defer:NO];
                [window setFrame:NSMakeRect(1400, 100, 300, 200) display:NO];
                check("window_uses_added_screen", [[window screen] isEqual:extraScreen]);

                preferred = [[NSWindow alloc]
                    initWithContentRect:NSMakeRect(100, 100, 300, 200)
                              styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                                backing:NSBackingStoreBuffered
                                  defer:NO
                                 screen:extraScreen];
                [preferred setTitle:@"preferred"];
                check("preferred_window_works_before_remove", [[preferred title] length] > 0);
                haveExtra = YES;
            }
        }
        if (!haveExtra) {
            [mainScreen release];
            goto done;
        }

        setenv("EDEN408_EXTRA_DISPLAY", "0", 1);
        [[NSDisplay currentDisplay] _refreshScreens];
        NSArray *after = [NSScreen screens];
        check("removed_screen_count", [after count] == 1);
        check("kept_screen_valid", [after count] == 1 &&
                                       [[after objectAtIndex:0] isEqual:mainScreen] &&
                                       [[after objectAtIndex:0] frame].size.width > 0 &&
                                       [[after objectAtIndex:0] visibleFrame].size.height > 0 &&
                                       [[after objectAtIndex:0] colorSpace] != nil &&
                                       [[after objectAtIndex:0] deviceDescription] != nil);
        check("removed_screen_kept_by_window_holder", !gRemovedScreenDeallocated);

        [window setTitle:@"after-remove"];
        check("removed_screen_window_still_works",
              [[window title] isEqualToString:@"after-remove"] &&
                  [window backingScaleFactor] > 0.0 && [window colorSpace] != nil &&
                  [window screen] == nil);
        [window setFrame:NSMakeRect(100, 100, 300, 200) display:NO];
        check("relocated_window_uses_main_screen", [[window screen] isEqual:mainScreen]);

        [preferred setTitle:@"still-works"];
        check("preferred_window_still_works", [[preferred title] isEqualToString:@"still-works"] &&
                                                  [preferred backingScaleFactor] > 0.0 &&
                                                  [preferred colorSpace] != nil);
        [NSApp _removeWindow:preferred];
        [preferred release];
        check("removed_screen_deallocated", gRemovedScreenDeallocated);

        [NSApp _removeWindow:window];
        [window release];
        [mainScreen release];
    }

done:
    printf("CHECKS=%d\n", gChecks);
    printf("FAILS=%d\n", gFails);
    printf("APPKIT-ISSUE408-PROBE-DONE\n");
    fflush(stdout);
    return gFails == 0 ? 0 : 1;
}

#endif
