// SPDX-License-Identifier: MPL-2.0
// F73 mach probe: NSMachPort/NSPortMessage differential behaviour.
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <mach/mach.h>
#include <stdio.h>
#include <string.h>

static NSPort *gSrv, *gCli;
static int gPortHandled = 0;
static int gMachHandled = 0;
static int gInvalidCount = 0;

static BOOL waitFor(int *counter, int target)
{
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:2];
    while ([deadline timeIntervalSinceNow] > 0) {
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        if (*counter >= target)
            return YES;
    }
    return *counter >= target;
}

static kern_return_t rawAlive(mach_port_t name)
{
    struct mach_port_status st;
    mach_msg_type_number_t cnt = MACH_PORT_RECEIVE_STATUS_COUNT;
    return mach_port_get_attributes(mach_task_self(), name, MACH_PORT_RECEIVE_STATUS, (mach_port_info_t)&st, &cnt);
}

@interface F73MachRecorder : NSObject
@end
@implementation F73MachRecorder
- (void)handleMachMessage:(void *)msg {
    (void)msg;
    gMachHandled++;
    printf("HMACH handled=%d\n", gMachHandled);
    fflush(stdout);
}
@end

@interface F73PortOnlyRecorder : NSObject
@end
@implementation F73PortOnlyRecorder
- (void)handlePortMessage:(NSPortMessage *)m {
    gPortHandled++;
    printf("HPORT msgid=%u ncomp=%lu sendSameCli=%d sendNil=%d recvSameSrv=%d\n", [m msgid], (unsigned long)[[m components] count],
        [m sendPort] == gCli, [m sendPort] == nil, [m receivePort] == gSrv);
    NSUInteger i;
    for (i = 0; i < [[m components] count]; i++) {
        id c = [[m components] objectAtIndex:i];
        BOOL isData = [c isKindOfClass:[NSData class]] || strcmp(class_getName([c class]), "OS_dispatch_data") == 0;
        if (isData)
            printf(" COMP%lu data class=%s len=%lu bytes=%.*s\n", (unsigned long)i, class_getName([c class]), (unsigned long)[c length], (int)[c length], (const char *)[c bytes]);
        else if ([c isKindOfClass:[NSPort class]])
            printf(" COMP%lu port class=%s sameCli=%d\n", (unsigned long)i, class_getName([c class]), c == gCli);
        else
            printf(" COMP%lu other class=%s\n", (unsigned long)i, class_getName([c class]));
    }
    fflush(stdout);
}
- (void)portDidBecomeInvalid:(NSNotification *)n {
    if ([n object] == gSrv)
        gInvalidCount++;
}
@end

int main(void)
{
    @autoreleasepool {
        NSPort *p = [NSPort port];
        printf("PORT class=%s valid=%d reserved=%lu machNonzero=%d\n", class_getName([p class]), [p isValid], (unsigned long)[p reservedSpaceLength],
            [p isKindOfClass:[NSMachPort class]] && [(NSMachPort *)p machPort] != 0);
        printf("ZERO portWithNil=%d initNil=%d\n", [NSMachPort portWithMachPort:0] == nil, [[NSMachPort alloc] initWithMachPort:0] == nil);
        mach_port_t raw = MACH_PORT_NULL;
        mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &raw);
        NSMachPort *wrapped = [NSMachPort portWithMachPort:raw];
        printf("WRAPPED machEq=%d valid=%d\n", [wrapped machPort] == raw, [wrapped isValid]);
        [wrapped invalidate];
        printf("WRAPPED0 aliveAfterInvalidate=%d\n", rawAlive(raw) == KERN_SUCCESS);
        mach_port_destroy(mach_task_self(), raw);
        mach_port_t raw2 = MACH_PORT_NULL;
        mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &raw2);
        NSMachPort *wrapped2 = [NSMachPort portWithMachPort:raw2 options:NSMachPortDeallocateReceiveRight];
        [wrapped2 invalidate];
        printf("WRAPPEDR aliveAfterInvalidate=%d machKept=%d\n", rawAlive(raw2) == KERN_SUCCESS, [wrapped2 machPort] == raw2);
        NSMachPort *created = (NSMachPort *)[NSPort port];
        mach_port_t cmp = [created machPort];
        [created invalidate];
        printf("CREATED aliveAfterInvalidate=%d\n", rawAlive(cmp) == KERN_SUCCESS);
        NSPort *cp = [NSPort port];
        id copy1 = [cp copy];
        printf("COPY valid=%d machSame=%d\n", [copy1 isValid], [copy1 isKindOfClass:[NSMachPort class]] && [(NSMachPort *)copy1 machPort] == [(NSMachPort *)cp machPort]);
        [cp invalidate];
        id copy2 = [cp copy];
        printf("COPYINVALID valid=%d machSame=%d\n", [copy2 isValid], [copy2 isKindOfClass:[NSMachPort class]] && [(NSMachPort *)copy2 machPort] == [(NSMachPort *)cp machPort]);

        F73PortOnlyRecorder *rec = [[F73PortOnlyRecorder alloc] init];
        [[NSNotificationCenter defaultCenter] addObserver:rec selector:@selector(portDidBecomeInvalid:) name:NSPortDidBecomeInvalidNotification object:nil];
        gSrv = [NSPort port];
        gCli = [NSPort port];
        [gSrv setDelegate:(id)rec];
        [gSrv scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        NSMutableArray *comps = [NSMutableArray arrayWithObjects:[@"hello-mach" dataUsingEncoding:NSUTF8StringEncoding], gCli, nil];
        BOOL ok = NO;
        @try { ok = [gSrv sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:2] msgid:4242 components:comps from:gCli reserved:0]; }
        @catch (NSException *e) { printf("SEND1 exc %s\n", [[e name] UTF8String]); }
        printf("SEND1 ok=%d delivered=%d\n", ok, waitFor(&gPortHandled, 1));
        ok = NO;
        @try { ok = [gSrv sendBeforeDate:nil msgid:43 components:comps from:gCli reserved:0]; }
        @catch (NSException *e) { printf("SENDNILDATE exc %s\n", [[e name] UTF8String]); }
        printf("SENDNILDATE ok=%d delivered=%d\n", ok, waitFor(&gPortHandled, 2));
        NSPort *sp = [NSSocketPort port];
        ok = NO;
        @try { ok = [gSrv sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:2] msgid:44 components:comps from:sp reserved:0]; }
        @catch (NSException *e) { printf("SENDFROMSOCKET exc %s\n", [[e name] UTF8String]); }
        printf("SENDFROMSOCKET ok=%d delivered=%d\n", ok, waitFor(&gPortHandled, 3));
        @try { [gSrv sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:2] msgid:45 components:comps from:gCli reserved:999]; printf("RESERVED noexc\n"); }
        @catch (NSException *e) { printf("RESERVED exc name=%s reason=%s\n", [[e name] UTF8String], [[e reason] UTF8String] ?: "nil"); }
        // schedule twice: still one delivery
        [gSrv scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        int before = gPortHandled;
        ok = NO;
        @try { ok = [gSrv sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:2] msgid:46 components:comps from:gCli reserved:0]; }
        @catch (NSException *e) { printf("TWICE exc %s\n", [[e name] UTF8String]); }
        (void)waitFor(&gPortHandled, before + 1);
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
        printf("TWICE ok=%d deliveredDelta=%d\n", ok, gPortHandled - before);
        // remove: send ok, no delivery
        [gSrv removeFromRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        before = gPortHandled;
        ok = NO;
        @try { ok = [gSrv sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:2] msgid:47 components:comps from:gCli reserved:0]; }
        @catch (NSException *e) { printf("REMOVED exc %s\n", [[e name] UTF8String]); }
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.15]];
        printf("REMOVED ok=%d deliveredDelta=%d\n", ok, gPortHandled - before);
        // handleMachMessage preference on a second port
        F73MachRecorder *rec2 = [[F73MachRecorder alloc] init];
        NSPort *srv2 = [NSPort port];
        [srv2 setDelegate:(id)rec2];
        [srv2 scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        ok = NO;
        @try { ok = [srv2 sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:2] msgid:48 components:comps from:gCli reserved:0]; }
        @catch (NSException *e) { printf("MACHWINS exc %s\n", [[e name] UTF8String]); }
        printf("MACHWINS ok=%d delivered=%d portHandled=%d\n", ok, waitFor(&gMachHandled, 1), gPortHandled);
        // invalidate notification + invalid send
        [gSrv invalidate];
        printf("INVALID notifCount=%d valid=%d\n", gInvalidCount, [gSrv isValid]);
        [gSrv invalidate];
        printf("INVALID2 notifCount=%d\n", gInvalidCount);
        mach_port_t dead = MACH_PORT_NULL;
        mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &dead);
        NSMachPort *deadw = [NSMachPort portWithMachPort:dead];
        mach_port_destroy(mach_task_self(), dead);
        @try { [deadw sendBeforeDate:nil msgid:1 components:comps from:gCli reserved:0]; printf("SENDINVALID noexc\n"); }
        @catch (NSException *e) { printf("SENDINVALID exc name=%s reason=%s\n", [[e name] UTF8String], [[e reason] UTF8String] ?: "nil"); }
        [rec release];
        [rec2 release];
    }
    printf("F73-MACH DONE\n");
    fflush(stdout);
    return 0;
}
