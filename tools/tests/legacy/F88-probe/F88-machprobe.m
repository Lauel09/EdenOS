// SPDX-License-Identifier: MPL-2.0
// F88 mach probe: +parseMachMessage:localPort:remotePort:msgid:components: and
// sendBeforeTime:streamData:... host semantics (see Docs/compat/F88.md).
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <mach/mach.h>
#include <mach/message.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static NSPort *gSrv, *gCli, *gOther;
static int gHandled = 0;

typedef void (*ParseIMP)(Class, SEL, void *, id *, id *, unsigned int *, id *);
typedef BOOL (*SendTimeIMP)(id, SEL, double, void *, id, id, unsigned int);
typedef BOOL (*SendTimeClassIMP)(Class, SEL, double, id, id, id, id, unsigned int, unsigned long);

static ParseIMP getParse(void)
{
    return (ParseIMP)method_getImplementation(class_getClassMethod([NSMachPort class], NSSelectorFromString(@"parseMachMessage:localPort:remotePort:msgid:components:")));
}
static SendTimeIMP getSendTime(void)
{
    return (SendTimeIMP)method_getImplementation(class_getInstanceMethod([NSMachPort class], NSSelectorFromString(@"sendBeforeTime:streamData:components:from:msgid:")));
}
static SendTimeClassIMP getSendTimeClass(void)
{
    return (SendTimeClassIMP)method_getImplementation(class_getClassMethod([NSMachPort class], NSSelectorFromString(@"sendBeforeTime:streamData:components:to:from:msgid:reserved:")));
}

static void printComp(id c, const char *tag, NSUInteger i)
{
    if ([c isKindOfClass:[NSData class]] || strncmp(class_getName([c class]), "OS_dispatch_data", 16) == 0) {
        unsigned long len = (unsigned long)[c length];
        const char *kind = !len ? "zero" : (strncmp(class_getName([c class]), "OS_dispatch_data", 16) == 0 ? "OS_dispatch_data" : "objdata");
        printf(" %s%lu data kind=%s len=%lu bytes=%.*s\n", tag, (unsigned long)i, kind, len, len ? (int)len : 0, len ? (const char *)[c bytes] : "");
    } else if ([c isKindOfClass:[NSPort class]]) {
        printf(" %s%lu port sameCli=%d sameOther=%d\n", tag, (unsigned long)i, c == gCli, c == gOther);
    } else {
        printf(" %s%lu other class=%s\n", tag, (unsigned long)i, c ? class_getName([c class]) : "nil");
    }
}

@interface F88Recorder : NSObject
@end
@implementation F88Recorder
- (void)handlePortMessage:(NSPortMessage *)m
{
    gHandled++;
    printf("DELIVER msgid=%u ncomp=%lu sendSameCli=%d sendNil=%d recvSameSrv=%d\n", [m msgid], (unsigned long)[[m components] count], [m sendPort] == gCli, [m sendPort] == nil, [m receivePort] == gSrv);
    NSUInteger i;
    for (i = 0; i < [[m components] count]; i++)
        printComp([[m components] objectAtIndex:i], "C", i);
    fflush(stdout);
}
@end

static BOOL waitFor(int target)
{
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:1.5];
    while ([deadline timeIntervalSinceNow] > 0) {
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        if (gHandled >= target)
            return YES;
    }
    return gHandled >= target;
}

static mach_port_t newRaw(NSMachPort **out)
{
    mach_port_t raw = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &raw);
    mach_port_insert_right(mach_task_self(), raw, raw, MACH_MSG_TYPE_MAKE_SEND);
    *out = (NSMachPort *)[NSMachPort portWithMachPort:raw];
    return raw;
}

static void *recvRaw(mach_port_t raw)
{
    mach_msg_size_t cap = 1048576;
    void *buf = malloc(cap);
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    h->msgh_size = cap;
    kern_return_t kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, cap, raw, 1000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        free(buf);
        return NULL;
    }
    return buf;
}

static void doParse(void *buf, const char *tag)
{
    id local = (id)1, remote = (id)1, comps = (id)1;
    unsigned int msgid = 999;
    getParse()([NSMachPort class], NSSelectorFromString(@"parseMachMessage:localPort:remotePort:msgid:components:"), buf, &local, &remote, &msgid, &comps);
    printf("%s msgid=%u localNil=%d remoteNil=%d remoteSameCli=%d compsNil=%d ncomp=%lu\n", tag, msgid, local == nil, remote == nil, remote == gCli, comps == nil, comps != nil && comps != (id)1 ? (unsigned long)[comps count] : 0UL);
    if (comps != nil && comps != (id)1) {
        NSUInteger i;
        for (i = 0; i < [comps count]; i++)
            printComp([comps objectAtIndex:i], "P", i);
    }
    fflush(stdout);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        SEL psel = NSSelectorFromString(@"parseMachMessage:localPort:remotePort:msgid:components:");
        ParseIMP parse = getParse();
        // P1: NULL message raises
        @try {
            id local = (id)1, remote = (id)1, comps = (id)1;
            unsigned int msgid = 999;
            parse([NSMachPort class], psel, NULL, &local, &remote, &msgid, &comps);
            printf("P1 NULL noexc msgid=%u\n", msgid);
        } @catch (NSException *e) {
            printf("P1 NULL exc name=%s reason=%s\n", [[e name] UTF8String], [[e reason] UTF8String] ?: "nil");
        }
        // P2: zeroed non-complex header
        {
            char buf[1024];
            memset(buf, 0, sizeof buf);
            mach_msg_header_t *h = (mach_msg_header_t *)buf;
            h->msgh_size = sizeof(mach_msg_header_t);
            h->msgh_id = 777;
            doParse(buf, "P2 ZERO");
        }
        gSrv = [NSPort port];
        gCli = [NSPort port];
        gOther = [NSPort port];
        // P3: complex, descCount 0, header ports set
        {
            char buf[1024];
            memset(buf, 0, sizeof buf);
            mach_msg_header_t *h = (mach_msg_header_t *)buf;
            h->msgh_bits = MACH_MSGH_BITS_COMPLEX | MACH_MSG_TYPE_COPY_SEND;
            h->msgh_size = sizeof(mach_msg_header_t) + sizeof(mach_msg_body_t);
            h->msgh_remote_port = [(NSMachPort *)gCli machPort];
            h->msgh_local_port = [(NSMachPort *)gSrv machPort];
            h->msgh_id = 501;
            mach_msg_body_t *b = (mach_msg_body_t *)(buf + sizeof(mach_msg_header_t));
            b->msgh_descriptor_count = 0;
            id local = (id)1, remote = (id)1, comps = (id)1;
            unsigned int msgid = 999;
            parse([NSMachPort class], psel, buf, &local, &remote, &msgid, &comps);
            printf("P3 D0 msgid=%u localSameSrv=%d remoteSameCli=%d compsNil=%d\n", msgid, local == gSrv, remote == gCli, comps == nil);
        }
        NSMutableArray *compsFull = [NSMutableArray arrayWithObjects:[@"hello-mach" dataUsingEncoding:NSUTF8StringEncoding], gCli, gOther, nil];
        // P4: real complex message, parse it raw
        {
            NSMachPort *wrapped = nil;
            mach_port_t raw = newRaw(&wrapped);
            BOOL ok = [wrapped sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:2] msgid:4242 components:compsFull from:gCli reserved:0];
            void *buf = recvRaw(raw);
            printf("P4 SEND ok=%d recv=%d\n", ok, buf != NULL);
            if (buf != NULL) {
                id local = (id)1, remote = (id)1, comps = (id)1;
                unsigned int msgid = 999;
                parse([NSMachPort class], psel, buf, &local, &remote, &msgid, &comps);
                printf("P4 PARSE msgid=%u localSameWrapped=%d remoteSameCli=%d compsNil=%d ncomp=%lu\n", msgid, local == (id)wrapped, remote == gCli, comps == nil, comps != nil ? (unsigned long)[comps count] : 0UL);
                if (comps != nil) {
                    NSUInteger i;
                    for (i = 0; i < [comps count]; i++)
                        printComp([comps objectAtIndex:i], "P", i);
                }
                free(buf);
            }
        }
        // P5: from=nil, single data component
        {
            NSMachPort *wrapped = nil;
            mach_port_t raw = newRaw(&wrapped);
            NSMutableArray *one = [NSMutableArray arrayWithObject:[@"hello-mach" dataUsingEncoding:NSUTF8StringEncoding]];
            BOOL ok = [wrapped sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:2] msgid:4250 components:one from:nil reserved:0];
            void *buf = recvRaw(raw);
            printf("P5 SEND ok=%d recv=%d\n", ok, buf != NULL);
            if (buf != NULL) {
                id local = (id)1, remote = (id)1, comps = (id)1;
                unsigned int msgid = 999;
                parse([NSMachPort class], psel, buf, &local, &remote, &msgid, &comps);
                printf("P5 PARSE msgid=%u localSameWrapped=%d remoteNil=%d ncomp=%lu\n", msgid, local == (id)wrapped, remote == nil, comps != nil ? (unsigned long)[comps count] : 0UL);
                if (comps != nil) {
                    NSUInteger i;
                    for (i = 0; i < [comps count]; i++)
                        printComp([comps objectAtIndex:i], "P", i);
                }
                free(buf);
            }
        }
        // P6: nil components -> simple message, parse comps nil
        {
            NSMachPort *wrapped = nil;
            mach_port_t raw = newRaw(&wrapped);
            BOOL ok = [wrapped sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:2] msgid:4260 components:nil from:gCli reserved:0];
            void *buf = recvRaw(raw);
            printf("P6 SEND ok=%d recv=%d\n", ok, buf != NULL);
            if (buf != NULL) {
                doParse(buf, "P6 PARSE");
                free(buf);
            }
        }
        // Stream deliveries
        F88Recorder *rec = [[F88Recorder alloc] init];
        [gSrv setDelegate:(id)rec];
        [gSrv scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        SendTimeIMP sti = getSendTime();
        SendTimeClassIMP stc = getSendTimeClass();
        SEL isel = NSSelectorFromString(@"sendBeforeTime:streamData:components:from:msgid:");
        SEL csel = NSSelectorFromString(@"sendBeforeTime:streamData:components:to:from:msgid:reserved:");
        double future = [[NSDate dateWithTimeIntervalSinceNow:5] timeIntervalSinceReferenceDate];
        double past = [[NSDate dateWithTimeIntervalSinceNow:-1] timeIntervalSinceReferenceDate];
        id sdData = [@"stream-bytes" dataUsingEncoding:NSUTF8StringEncoding];
        dispatch_data_t sdDD = dispatch_data_create("stream-dd", 9, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
        int expected = 0;
        BOOL ok;
        ok = sti(gSrv, isel, future, NULL, compsFull, gCli, 601); expected++; printf("S1 INST nil/full ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        ok = sti(gSrv, isel, future, (void *)sdData, nil, gCli, 602); expected++; printf("S2 INST data/nil ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        ok = sti(gSrv, isel, future, (void *)1, compsFull, gCli, 603); expected++; printf("S3 INST ptr1/full ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        ok = sti(gSrv, isel, future, (void *)sdData, [NSMutableArray array], gCli, 604); expected++; printf("S4 INST data/empty ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        ok = sti(gSrv, isel, future, NULL, nil, gCli, 605); expected++; printf("S5 INST nil/nil ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        ok = sti(gSrv, isel, future, (void *)sdData, compsFull, gCli, 606); expected++; printf("S6 INST data/full ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        ok = sti(gSrv, isel, future, (void *)[NSData data], nil, gCli, 607); expected++; printf("S7 INST zerodata/nil ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        ok = sti(gSrv, isel, past, NULL, compsFull, gCli, 608); expected++; printf("S8 INST past/full ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        ok = stc([NSMachPort class], csel, future, sdData, nil, gSrv, gCli, 701, 0); expected++; printf("S9 CLS data/nil ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        ok = stc([NSMachPort class], csel, future, (id)sdDD, nil, gSrv, gCli, 702, 0); expected++; printf("S10 CLS dd/nil ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        ok = stc([NSMachPort class], csel, future, nil, nil, gSrv, gCli, 703, 0); expected++; printf("S11 CLS nil/nil ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        ok = stc([NSMachPort class], csel, future, sdData, compsFull, gSrv, gCli, 704, 0); expected++; printf("S12 CLS data/full ok=%d del=%d\n", ok, waitFor(expected)); fflush(stdout);
        @try {
            BOOL ok2 = stc([NSMachPort class], csel, future, sdData, compsFull, gSrv, gCli, 705, 999);
            printf("S13 CLS reserved999 noexc ok=%d\n", ok2);
        } @catch (NSException *e) {
            printf("S13 CLS reserved999 exc name=%s reason=%s\n", [[e name] UTF8String], [[e reason] UTF8String] ?: "nil");
        }
        [rec release];
        // NSPortMessage completion (host-pinned)
        {
            NSMutableArray *comps2 = [NSMutableArray arrayWithObjects:[@"hello-mach" dataUsingEncoding:NSUTF8StringEncoding], gCli, nil];
            NSPortMessage *m1 = [[NSPortMessage alloc] initWithReceivePort:gSrv sendPort:gCli components:comps2];
            printf("M1 REVINIT sendSameCli=%d recvSameSrv=%d msgid=%u compsNil=%d mut=%d ncomp=%lu\n", [m1 sendPort] == gCli, [m1 receivePort] == gSrv, [m1 msgid], [m1 components] == nil, [[m1 components] isKindOfClass:[NSMutableArray class]], (unsigned long)[[m1 components] count]);
            NSUInteger i;
            for (i = 0; i < [[m1 components] count]; i++)
                printComp([[m1 components] objectAtIndex:i], "C", i);
            [m1 release];
            NSPortMessage *m2 = [[NSPortMessage alloc] initWithReceivePort:gSrv sendPort:gCli components:nil];
            printf("M2 REVINIT_NIL sendSameCli=%d recvSameSrv=%d msgid=%u compsNil=%d\n", [m2 sendPort] == gCli, [m2 receivePort] == gSrv, [m2 msgid], [m2 components] == nil);
            [m2 release];
            NSPortMessage *m3 = [[NSPortMessage alloc] initWithSendPort:nil receivePort:nil components:nil];
            printf("M3 ALLNIL sendNil=%d recvNil=%d msgid=%u compsNil=%d\n", [m3 sendPort] == nil, [m3 receivePort] == nil, [m3 msgid], [m3 components] == nil);
            [m3 release];
            // real mach message init
            NSMachPort *wrapped = nil;
            mach_port_t raw = newRaw(&wrapped);
            [wrapped sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:2] msgid:4242 components:comps2 from:gCli reserved:0];
            void *buf = recvRaw(raw);
            NSPortMessage *m4 = [[NSPortMessage alloc] initWithMachMessage:buf];
            printf("M4 MACHINIT sendSameCli=%d recvMachEqRaw=%d msgid=%u compsNil=%d mut=%d ncomp=%lu\n", [m4 sendPort] == gCli, [(NSMachPort *)[m4 receivePort] machPort] == raw, [m4 msgid], [m4 components] == nil, [[m4 components] isKindOfClass:[NSMutableArray class]], (unsigned long)[[m4 components] count]);
            for (i = 0; i < [[m4 components] count]; i++)
                printComp([[m4 components] objectAtIndex:i], "C", i);
            [m4 release];
            free(buf);
            @try {
                NSPortMessage *m5 = [[NSPortMessage alloc] initWithMachMessage:NULL];
                printf("M5 MACHNULL noexc pm=%p\n", (void *)m5);
                [m5 release];
            } @catch (NSException *e) {
                printf("M5 MACHNULL exc name=%s reason=%s\n", [[e name] UTF8String], [[e reason] UTF8String] ?: "nil");
            }
            {
                char zbuf[1024];
                memset(zbuf, 0, sizeof zbuf);
                mach_msg_header_t *h = (mach_msg_header_t *)zbuf;
                h->msgh_size = sizeof(mach_msg_header_t);
                h->msgh_id = 777;
                NSPortMessage *m6 = [[NSPortMessage alloc] initWithMachMessage:zbuf];
                printf("M6 MACHZERO sendNil=%d recvNil=%d msgid=%u compsNil=%d\n", [m6 sendPort] == nil, [m6 receivePort] == nil, [m6 msgid], [m6 components] == nil);
                [m6 release];
            }
            NSPortMessage *m7 = [[NSPortMessage alloc] initWithSendPort:gCli receivePort:gSrv components:comps2];
            id copy7 = [m7 copy];
            printf("M7 COPY sameSelf=%d sendSameCli=%d recvSameSrv=%d compsEq=%d msgid=%u\n", copy7 == (id)m7, [copy7 sendPort] == gCli, [copy7 receivePort] == gSrv, [[copy7 components] isEqual:[m7 components]], [copy7 msgid]);
            [m7 release];
        }
    }
    printf("F88-MACH DONE\n");
    fflush(stdout);
    return 0;
}
