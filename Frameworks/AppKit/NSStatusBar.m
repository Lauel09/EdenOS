/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
 * EdenOS SystemUIServer Mach IPC host integration (MPL-2.0).
 */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CGWindow.h>
#import <CoreGraphics/CGGeometry.h>
#import <Foundation/Foundation.h>
#import <AppKit/NSStatusBar.h>
#import <AppKit/NSStatusItem.h>
#import <AppKit/NSStatusItem+Private.h>
#include <eden/HarmonyMetrics.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include "../../CoreServices/SystemUIServer/StatusBarIPC.h"

static mach_port_t s_sui_cb_port = MACH_PORT_NULL;
static pthread_t s_sui_cb_thread;
static int s_sui_cb_started = 0;

static void *eden_sui_cb_loop(void *arg) {
    (void)arg;
    union {
        sui_msg_clicked_t msg;
        unsigned char raw[256];
    } buf;
    for (;;) {
        memset(&buf, 0, sizeof(buf));
        kern_return_t kr = mach_msg(&buf.msg.header, MACH_RCV_MSG,
                                    0, sizeof(buf), s_sui_cb_port,
                                    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS)
            break;
        if (buf.msg.header.msgh_id == SUI_MSG_ITEM_CLICKED) {
            uint32_t itemId = buf.msg.item_id;
            NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
            NSStatusBar *bar = [NSStatusBar systemStatusBar];
            [bar performSelectorOnMainThread:@selector(_dispatchClickForItemID:)
                                  withObject:[NSNumber numberWithUnsignedInt:itemId]
                               waitUntilDone:NO];
            [pool release];
        }
    }
    return NULL;
}

static mach_port_t eden_sui_ensure_cb_port(void) {
    if (s_sui_cb_port != MACH_PORT_NULL)
        return s_sui_cb_port;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &s_sui_cb_port) != KERN_SUCCESS)
        return MACH_PORT_NULL;
    mach_port_insert_right(mach_task_self(), s_sui_cb_port, s_sui_cb_port, MACH_MSG_TYPE_MAKE_SEND);
    if (!s_sui_cb_started) {
        s_sui_cb_started = 1;
        pthread_create(&s_sui_cb_thread, NULL, eden_sui_cb_loop, NULL);
        pthread_detach(s_sui_cb_thread);
    }
    return s_sui_cb_port;
}

@implementation NSStatusBar

static NSStatusBar *_statusBar = nil;

+ (NSStatusBar *)systemStatusBar {
    if (_statusBar == nil) {
        _statusBar = [[NSStatusBar alloc] init];
    }
    return _statusBar;
}

- (id)init {
    self = [super init];
    if (self) {
        _statusItems = [[NSMutableArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_statusItems release];
    [super dealloc];
}

- (BOOL)isVertical {
    return NO;
}

- (void)_dispatchClickForItemID:(NSNumber *)itemIDNum {
    uint32_t targetId = [itemIDNum unsignedIntValue];
    for (NSUInteger i = 0; i < [_statusItems count]; i++) {
        NSStatusItem *item = [_statusItems objectAtIndex:i];
        if ([item _handle] == targetId) {
            [item _handleStatusItemClick];
            return;
        }
    }
}

- (void)removeStatusItem:(NSStatusItem *)item {
    if (item == nil)
        return;
    uint32_t handle = [item _handle];
    [_statusItems removeObject:item];
    if (handle == 0 || handle == 0xf00fbabeu)
        return;

    mach_port_t srv = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, EDEN_SUI_SERVICE_NAME, &srv) != KERN_SUCCESS ||
        srv == MACH_PORT_NULL)
        return;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
        mach_port_deallocate(mach_task_self(), srv);
        return;
    }

    sui_msg_remove_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
                                          MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = SUI_MSG_REMOVE_ITEM;
    req.item_id = handle;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            sui_msg_remove_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                       0, sizeof(rbuf), reply, 500, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
    mach_port_deallocate(mach_task_self(), srv);
}

- (NSStatusItem *)statusItemWithLength:(CGFloat)length {
    NSStatusItem *item = [[NSStatusItem alloc] init];
    [item setVisible:YES];
    [item setLength:length];
    [_statusItems addObject:item];

    mach_port_t srv = MACH_PORT_NULL;
    mach_port_t cb = eden_sui_ensure_cb_port();
    if (cb != MACH_PORT_NULL &&
        bootstrap_look_up(bootstrap_port, EDEN_SUI_SERVICE_NAME, &srv) == KERN_SUCCESS &&
        srv != MACH_PORT_NULL) {
        mach_port_t reply = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) == KERN_SUCCESS) {
            sui_msg_add_req_t req;
            memset(&req, 0, sizeof(req));
            req.header.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
            req.header.msgh_size = sizeof(req);
            req.header.msgh_remote_port = srv;
            req.header.msgh_local_port = reply;
            req.header.msgh_id = SUI_MSG_ADD_ITEM;
            req.body.msgh_descriptor_count = 1;
            req.callback_port.name = cb;
            req.callback_port.disposition = MACH_MSG_TYPE_COPY_SEND;
            req.callback_port.type = MACH_MSG_PORT_DESCRIPTOR;
            req.pid = (int32_t)getpid();
            req.length = (float)length;
            req.visible = 1u;

            if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                         sizeof(req), 0, MACH_PORT_NULL, 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
                union {
                    sui_msg_add_rep_t rep;
                    unsigned char raw[128];
                } rbuf;
                memset(&rbuf, 0, sizeof(rbuf));
                if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                             0, sizeof(rbuf), reply, 1000, MACH_PORT_NULL) == KERN_SUCCESS &&
                    rbuf.rep.status == 0 && rbuf.rep.item_id != 0) {
                    [item _setHandle:rbuf.rep.item_id];
                }
            }
            mach_port_destroy(mach_task_self(), reply);
        }
        mach_port_deallocate(mach_task_self(), srv);
    }

    return [item autorelease];
}

- (CGFloat)thickness {
    return HM_STATUS_BAR_THICKNESS_PT;
}

- (void)handleApplicationClose {
    NSArray *copy = [_statusItems copy];
    for (NSUInteger i = 0; i < [copy count]; i++) {
        [self removeStatusItem:[copy objectAtIndex:i]];
    }
    [copy release];
}

@end
