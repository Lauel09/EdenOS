/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

static int gFails = 0;
static int gDeallocCount = 0;

static void check_int(const char *name, long long got, long long want) {
    printf("CHECK %s %lld\n", name, got);
    if (got != want) {
        printf("FAIL: %s got=%lld want=%lld\n", name, got, want);
        gFails++;
    }
}

@interface TrackingAlert : NSAlert
@end

@implementation TrackingAlert
- (void)dealloc {
    gDeallocCount++;
    [super dealloc];
}
@end

static void pump_runloop(double seconds) {
    NSDate *until = [NSDate dateWithTimeIntervalSinceNow:seconds];
    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:until];
}

static void pump_until(BOOL (^cond)(void), double maxSeconds) {
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:maxSeconds];
    while (!cond() && [deadline timeIntervalSinceNow] > 0) {
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
    }
}

int main(void) {
    NSAutoreleasePool *outer = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    BOOL responds = [[NSAlert class]
        instancesRespondToSelector:@selector(beginSheetModalForWindow:completionHandler:)];
    check_int("responds_to_selector", responds ? 1 : 0, 1);

    NSWindow *win = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(100, 100, 420, 280)
                  styleMask:(NSTitledWindowMask | NSClosableWindowMask | NSResizableWindowMask)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    [win setReleasedWhenClosed:NO];
    [win orderFront:nil];
    pump_runloop(0.05);

    /* Case 1: 1st button click -> NSAlertFirstButtonReturn (1000) */
    {
        __block BOOL called = NO;
        __block NSInteger gotCode = -1;
        int beforeDealloc = gDeallocCount;

        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        TrackingAlert *alert = [[TrackingAlert alloc] init];
        [alert setMessageText:@"Primary Action"];
        [alert setInformativeText:@"Click first button"];
        [alert addButtonWithTitle:@"OK"];
        [alert addButtonWithTitle:@"Cancel"];
        [alert addButtonWithTitle:@"Other"];

        [alert beginSheetModalForWindow:win
                      completionHandler:^(NSModalResponse returnCode) {
                          called = YES;
                          gotCode = returnCode;
                      }];
        NSButton *btn0 = [[alert buttons] objectAtIndex:0];
        [alert release];

        pump_runloop(0.05);

        [btn0 performClick:nil];
        pump_until(
            ^BOOL {
                return called && [win attachedSheet] == nil;
            },
            1.0);
        [pool drain];
        pump_runloop(0.05);

        check_int("btn1_called", called ? 1 : 0, 1);
        check_int("btn1_code", (long long)gotCode, (long long)NSAlertFirstButtonReturn);
        check_int("btn1_detached", ([win attachedSheet] == nil) ? 1 : 0, 1);
        check_int("btn1_dealloc", (gDeallocCount > beforeDealloc) ? 1 : 0, 1);
    }

    /* Case 2: 2nd button click -> NSAlertSecondButtonReturn (1001) */
    {
        __block BOOL called = NO;
        __block NSInteger gotCode = -1;
        int beforeDealloc = gDeallocCount;

        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        TrackingAlert *alert = [[TrackingAlert alloc] init];
        [alert setMessageText:@"Secondary Action"];
        [alert addButtonWithTitle:@"OK"];
        [alert addButtonWithTitle:@"Cancel"];
        [alert addButtonWithTitle:@"Other"];

        [alert beginSheetModalForWindow:win
                      completionHandler:^(NSModalResponse returnCode) {
                          called = YES;
                          gotCode = returnCode;
                      }];
        NSButton *btn1 = [[alert buttons] objectAtIndex:1];
        [alert release];

        pump_until(
            ^BOOL {
                return [win attachedSheet] != nil;
            },
            0.5);

        [btn1 performClick:nil];
        pump_until(
            ^BOOL {
                return called && [win attachedSheet] == nil;
            },
            1.0);
        [pool drain];
        pump_runloop(0.05);

        check_int("btn2_called", called ? 1 : 0, 1);
        check_int("btn2_code", (long long)gotCode, (long long)NSAlertSecondButtonReturn);
        check_int("btn2_detached", ([win attachedSheet] == nil) ? 1 : 0, 1);
        check_int("btn2_dealloc", (gDeallocCount > beforeDealloc) ? 1 : 0, 1);
    }

    /* Case 3: 3rd button click -> NSAlertThirdButtonReturn (1002) */
    {
        __block BOOL called = NO;
        __block NSInteger gotCode = -1;
        int beforeDealloc = gDeallocCount;

        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        TrackingAlert *alert = [[TrackingAlert alloc] init];
        [alert setMessageText:@"Third Action"];
        [alert addButtonWithTitle:@"OK"];
        [alert addButtonWithTitle:@"Cancel"];
        [alert addButtonWithTitle:@"Other"];

        [alert beginSheetModalForWindow:win
                      completionHandler:^(NSModalResponse returnCode) {
                          called = YES;
                          gotCode = returnCode;
                      }];
        NSButton *btn2 = [[alert buttons] objectAtIndex:2];
        [alert release];

        pump_until(
            ^BOOL {
                return [win attachedSheet] != nil;
            },
            0.5);

        [btn2 performClick:nil];
        pump_until(
            ^BOOL {
                return called && [win attachedSheet] == nil;
            },
            1.0);
        [pool drain];
        pump_runloop(0.05);

        check_int("btn3_called", called ? 1 : 0, 1);
        check_int("btn3_code", (long long)gotCode, (long long)NSAlertThirdButtonReturn);
        check_int("btn3_detached", ([win attachedSheet] == nil) ? 1 : 0, 1);
        check_int("btn3_dealloc", (gDeallocCount > beforeDealloc) ? 1 : 0, 1);
    }

    /* Case 4: Programmatic endSheet:returnCode: with custom NSModalResponse */
    {
        __block BOOL called = NO;
        __block NSInteger gotCode = -1;
        int beforeDealloc = gDeallocCount;

        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        TrackingAlert *alert = [[TrackingAlert alloc] init];
        [alert setMessageText:@"Programmatic End"];
        [alert addButtonWithTitle:@"OK"];

        [alert beginSheetModalForWindow:win
                      completionHandler:^(NSModalResponse returnCode) {
                          called = YES;
                          gotCode = returnCode;
                      }];
        NSWindow *sheetWin = [alert window];
        [alert release];

        pump_until(
            ^BOOL {
                return [win attachedSheet] != nil;
            },
            0.5);

        [NSApp endSheet:sheetWin returnCode:4242];
        pump_until(
            ^BOOL {
                return called && [win attachedSheet] == nil;
            },
            1.0);
        [pool drain];
        pump_runloop(0.05);

        check_int("prog_called", called ? 1 : 0, 1);
        check_int("prog_code", (long long)gotCode, 4242);
        check_int("prog_detached", ([win attachedSheet] == nil) ? 1 : 0, 1);
        check_int("prog_dealloc", (gDeallocCount > beforeDealloc) ? 1 : 0, 1);
    }

    /* Case 5: nil completionHandler safety */
    {
        int beforeDealloc = gDeallocCount;

        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        TrackingAlert *alert = [[TrackingAlert alloc] init];
        [alert setMessageText:@"Nil Handler"];
        [alert addButtonWithTitle:@"OK"];

        [alert beginSheetModalForWindow:win completionHandler:nil];
        NSButton *btn0 = [[alert buttons] objectAtIndex:0];
        [alert release];

        pump_until(
            ^BOOL {
                return [win attachedSheet] != nil;
            },
            0.5);

        [btn0 performClick:nil];
        pump_until(
            ^BOOL {
                return [win attachedSheet] == nil;
            },
            1.0);
        [pool drain];
        pump_runloop(0.05);

        check_int("nil_handler_detached", ([win attachedSheet] == nil) ? 1 : 0, 1);
        check_int("nil_handler_dealloc", (gDeallocCount > beforeDealloc) ? 1 : 0, 1);
    }

    [win close];
    [win release];

    printf("FAILS=%d\n", gFails);
    printf("APP-SUBLIME-TEXT-7-PROBE-DONE\n");
    fflush(stdout);

    [outer drain];
    return gFails ? 1 : 0;
}
