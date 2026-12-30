// SPDX-License-Identifier: MPL-2.0
//
// NSAccessibilityServer.m
// EdenOS AppKit — Per-process Accessibility IPC Server & Cocoa AX Bridge
//

#import "NSAccessibilityServer.h"
#import <AppKit/NSApplication.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSView.h>
#import <AppKit/NSControl.h>
#import <AppKit/NSButton.h>
#import <AppKit/NSTextField.h>
#import <AppKit/NSSlider.h>
#import <AppKit/NSTableView.h>
#import <AppKit/NSScrollView.h>
#import <AppKit/NSAttributedString.h>
#import "NSMenu.subproj/NSMenu.h"
#import "NSMenu.subproj/NSMenuItem.h"
#import "NSTextView.subproj/NSTextView.h"

#import <Foundation/NSNotification.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSData.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSProcessInfo.h>
#import <CoreFoundation/CoreFoundation.h>

#include <objc/runtime.h>
#include <pthread.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <arpa/inet.h>

// AXError values matching HIServices
enum {
    EDEN_AX_SUCCESS = 0,
    EDEN_AX_FAILURE = -25200,
    EDEN_AX_ILLEGAL_ARGUMENT = -25201,
    EDEN_AX_INVALID_UIELEMENT = -25202,
    EDEN_AX_INVALID_UIELEMENT_OBSERVER = -25203,
    EDEN_AX_CANNOT_COMPLETE = -25204,
    EDEN_AX_ATTRIBUTE_UNSUPPORTED = -25205,
    EDEN_AX_ACTION_UNSUPPORTED = -25206,
    EDEN_AX_NOTIFICATION_UNSUPPORTED = -25207,
    EDEN_AX_NOT_IMPLEMENTED = -25208,
    EDEN_AX_NOTIFICATION_ALREADY_REGISTERED = -25209,
    EDEN_AX_NOTIFICATION_NOT_REGISTERED = -25210,
    EDEN_AX_API_DISABLED = -25211,
    EDEN_AX_NO_VALUE = -25212,
};

// ============================================================================
// Element Token Table (generation-tagged uint64 tokens: (gen << 32) | slot)
// Token 0 is reserved for the application root (NSApp).
// ============================================================================
#define AX_MAX_TOKENS 4096

typedef struct {
    id obj;
    uint32_t gen;
} ax_token_slot_t;

static pthread_mutex_t g_ax_lock = PTHREAD_MUTEX_INITIALIZER;
static ax_token_slot_t g_ax_tokens[AX_MAX_TOKENS];
static uint32_t g_ax_next_gen = 1;

typedef struct ax_obs_entry {
    uint64_t token; // 0 = any element in app
    char notification[128];
    char obs_path[256];
    struct ax_obs_entry *next;
} ax_obs_entry_t;

static ax_obs_entry_t *g_ax_observers = NULL;

static int g_ax_listen_fd = -1;
static char g_ax_sock_path[256];
static int g_ax_started = 0;

static uint64_t ax_token_for_object(id obj) {
    if (!obj) return 0;
    if (obj == NSApp) return 0;

    pthread_mutex_lock(&g_ax_lock);
    uint32_t free_slot = 0;
    for (uint32_t i = 1; i < AX_MAX_TOKENS; i++) {
        if (g_ax_tokens[i].obj == obj) {
            uint64_t tok = ((uint64_t)g_ax_tokens[i].gen << 32) | (uint64_t)i;
            pthread_mutex_unlock(&g_ax_lock);
            return tok;
        }
        if (free_slot == 0 && g_ax_tokens[i].obj == nil) {
            free_slot = i;
        }
    }
    if (free_slot == 0) {
        // Evict slot 1 round-robin if full
        free_slot = (g_ax_next_gen % (AX_MAX_TOKENS - 1)) + 1;
    }
    uint32_t gen = ++g_ax_next_gen;
    if (gen == 0) gen = ++g_ax_next_gen;
    g_ax_tokens[free_slot].obj = obj;
    g_ax_tokens[free_slot].gen = gen;
    uint64_t tok = ((uint64_t)gen << 32) | (uint64_t)free_slot;
    pthread_mutex_unlock(&g_ax_lock);
    return tok;
}

static id ax_object_for_token(uint64_t token) {
    if (token == 0) {
        return NSApp;
    }
    uint32_t slot = (uint32_t)(token & 0xFFFFFFFFu);
    uint32_t gen = (uint32_t)(token >> 32);
    if (slot == 0 || slot >= AX_MAX_TOKENS) return nil;

    pthread_mutex_lock(&g_ax_lock);
    id obj = nil;
    if (g_ax_tokens[slot].gen == gen) {
        obj = g_ax_tokens[slot].obj;
    }
    pthread_mutex_unlock(&g_ax_lock);
    return obj;
}

// ============================================================================
// Focused App Marker (/tmp/eden-ax-focused.pid)
// ============================================================================
void NSAccessibilityServerMarkFocused(void) {
    pid_t pid = getpid();
    char tmp[128];
    snprintf(tmp, sizeof(tmp), "/tmp/eden-ax-focused.%d.tmp", (int)pid);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        char buf[32];
        int n = snprintf(buf, sizeof(buf), "%d\n", (int)pid);
        if (n > 0) (void)write(fd, buf, (size_t)n);
        close(fd);
        rename(tmp, "/tmp/eden-ax-focused.pid");
    }
}

// ============================================================================
// Wire Framing Helpers (4-byte network length + binary plist)
// ============================================================================
static int read_full(int fd, void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < len) {
        ssize_t r = read(fd, p + got, len - got);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            return -1;
        }
        got += (size_t)r;
    }
    return 0;
}

static int write_full(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t w = write(fd, p + sent, len - sent);
        if (w <= 0) {
            if (w < 0 && errno == EINTR) continue;
            return -1;
        }
        sent += (size_t)w;
    }
    return 0;
}

static NSDictionary *read_plist_msg(int fd) {
    uint32_t netlen = 0;
    if (read_full(fd, &netlen, 4) != 0) return nil;
    uint32_t len = ntohl(netlen);
    if (len == 0 || len > 4 * 1024 * 1024) return nil;
    void *buf = malloc(len);
    if (!buf) return nil;
    if (read_full(fd, buf, len) != 0) {
        free(buf);
        return nil;
    }
    NSData *data = [NSData dataWithBytesNoCopy:buf length:len freeWhenDone:YES];
    id obj = [NSPropertyListSerialization propertyListWithData:data
                                                       options:0
                                                        format:NULL
                                                         error:NULL];
    if ([obj isKindOfClass:[NSDictionary class]]) {
        return (NSDictionary *)obj;
    }
    return nil;
}

static int write_plist_msg(int fd, NSDictionary *dict) {
    if (!dict) return -1;
    NSData *data = [NSPropertyListSerialization dataWithPropertyList:dict
                                                              format:NSPropertyListBinaryFormat_v1_0
                                                             options:0
                                                               error:NULL];
    if (!data || [data length] == 0) return -1;
    uint32_t netlen = htonl((uint32_t)[data length]);
    if (write_full(fd, &netlen, 4) != 0) return -1;
    if (write_full(fd, [data bytes], [data length]) != 0) return -1;
    return 0;
}

// ============================================================================
// Value Encoding / Decoding across AX IPC
// ============================================================================
static id ax_encode_value(id val) {
    if (!val || val == [NSNull null]) return nil;
    if ([val isKindOfClass:[NSString class]] ||
        [val isKindOfClass:[NSNumber class]] ||
        [val isKindOfClass:[NSData class]]) {
        return val;
    }
    if ([val isKindOfClass:[NSValue class]]) {
        const char *ot = [val objCType];
        if (ot && (strstr(ot, "CGPoint") || strstr(ot, "NSPoint") || strcmp(ot, "{CGPoint=dd}") == 0 || strcmp(ot, "{_NSPoint=dd}") == 0 || strcmp(ot, "{CGPoint=ff}") == 0)) {
            NSPoint pt = [val pointValue];
            return [NSDictionary dictionaryWithObjectsAndKeys:
                    @"point", @"__ax_type",
                    [NSNumber numberWithDouble:(double)pt.x], @"x",
                    [NSNumber numberWithDouble:(double)pt.y], @"y",
                    nil];
        }
        if (ot && (strstr(ot, "CGSize") || strstr(ot, "NSSize") || strcmp(ot, "{CGSize=dd}") == 0 || strcmp(ot, "{_NSSize=dd}") == 0 || strcmp(ot, "{CGSize=ff}") == 0)) {
            NSSize sz = [val sizeValue];
            return [NSDictionary dictionaryWithObjectsAndKeys:
                    @"size", @"__ax_type",
                    [NSNumber numberWithDouble:(double)sz.width], @"w",
                    [NSNumber numberWithDouble:(double)sz.height], @"h",
                    nil];
        }
        if (ot && (strstr(ot, "CGRect") || strstr(ot, "NSRect"))) {
            NSRect r = [val rectValue];
            return [NSDictionary dictionaryWithObjectsAndKeys:
                    @"rect", @"__ax_type",
                    [NSNumber numberWithDouble:(double)r.origin.x], @"x",
                    [NSNumber numberWithDouble:(double)r.origin.y], @"y",
                    [NSNumber numberWithDouble:(double)r.size.width], @"w",
                    [NSNumber numberWithDouble:(double)r.size.height], @"h",
                    nil];
        }
        if (ot && strstr(ot, "NSRange")) {
            NSRange rg = [val rangeValue];
            return [NSDictionary dictionaryWithObjectsAndKeys:
                    @"range", @"__ax_type",
                    [NSNumber numberWithLongLong:(long long)rg.location], @"loc",
                    [NSNumber numberWithLongLong:(long long)rg.length], @"len",
                    nil];
        }
        return [val description];
    }
    if ([val isKindOfClass:[NSArray class]]) {
        NSMutableArray *out = [NSMutableArray arrayWithCapacity:[val count]];
        for (id item in (NSArray *)val) {
            id enc = ax_encode_value(item);
            if (enc) [out addObject:enc];
        }
        return out;
    }
    if ([val isKindOfClass:[NSDictionary class]]) {
        return val;
    }
    // Otherwise it's a UI element object -> wrap as element token
    uint64_t tok = ax_token_for_object(val);
    return [NSDictionary dictionaryWithObjectsAndKeys:
            @"element", @"__ax_type",
            [NSNumber numberWithInt:(int)getpid()], @"pid",
            [NSNumber numberWithUnsignedLongLong:tok], @"token",
            nil];
}

static id ax_decode_value(id val) {
    if (!val) return nil;
    if ([val isKindOfClass:[NSDictionary class]]) {
        NSString *t = [(NSDictionary *)val objectForKey:@"__ax_type"];
        if ([t isEqualToString:@"point"]) {
            NSPoint pt = NSMakePoint([[(NSDictionary *)val objectForKey:@"x"] doubleValue],
                                     [[(NSDictionary *)val objectForKey:@"y"] doubleValue]);
            return [NSValue valueWithPoint:pt];
        }
        if ([t isEqualToString:@"size"]) {
            NSSize sz = NSMakeSize([[(NSDictionary *)val objectForKey:@"w"] doubleValue],
                                   [[(NSDictionary *)val objectForKey:@"h"] doubleValue]);
            return [NSValue valueWithSize:sz];
        }
        if ([t isEqualToString:@"rect"]) {
            NSRect r = NSMakeRect([[(NSDictionary *)val objectForKey:@"x"] doubleValue],
                                  [[(NSDictionary *)val objectForKey:@"y"] doubleValue],
                                  [[(NSDictionary *)val objectForKey:@"w"] doubleValue],
                                  [[(NSDictionary *)val objectForKey:@"h"] doubleValue]);
            return [NSValue valueWithRect:r];
        }
        if ([t isEqualToString:@"range"]) {
            NSRange rg = NSMakeRange([[(NSDictionary *)val objectForKey:@"loc"] unsignedIntegerValue],
                                     [[(NSDictionary *)val objectForKey:@"len"] unsignedIntegerValue]);
            return [NSValue valueWithRange:rg];
        }
        if ([t isEqualToString:@"element"]) {
            uint64_t tok = [[(NSDictionary *)val objectForKey:@"token"] unsignedLongLongValue];
            return ax_object_for_token(tok);
        }
    }
    return val;
}

// ============================================================================
// Notification Delivery to Registered Observers
// ============================================================================
static void ax_push_to_observer_socket(const char *obs_path, uint64_t token, NSString *notification) {
    if (!obs_path || !obs_path[0] || !notification) return;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return;

    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 250000;
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    strncpy(sa.sun_path, obs_path, sizeof(sa.sun_path) - 1);

    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0) {
        NSDictionary *evt = [NSDictionary dictionaryWithObjectsAndKeys:
                             notification, @"notification",
                             [NSNumber numberWithInt:(int)getpid()], @"pid",
                             [NSNumber numberWithUnsignedLongLong:token], @"token",
                             nil];
        (void)write_plist_msg(fd, evt);
    }
    close(fd);
}

void _NSAccessibilityServerPostNotification(id element, NSString *notification);
void _NSAccessibilityServerPostNotification(id element, NSString *notification) {
    if (!element || !notification) return;
    NSAccessibilityServerStart();

    uint64_t tok = ax_token_for_object(element);
    const char *notif_c = [notification UTF8String];
    if (!notif_c) return;

    // Collect matching observer paths under lock, then send outside lock
    char paths[32][256];
    int count = 0;

    pthread_mutex_lock(&g_ax_lock);
    for (ax_obs_entry_t *e = g_ax_observers; e != NULL && count < 32; e = e->next) {
        if ((e->token == 0 || e->token == tok) && strcmp(e->notification, notif_c) == 0) {
            strncpy(paths[count], e->obs_path, sizeof(paths[count]) - 1);
            paths[count][sizeof(paths[count]) - 1] = '\0';
            count++;
        }
    }
    pthread_mutex_unlock(&g_ax_lock);

    for (int i = 0; i < count; i++) {
        ax_push_to_observer_socket(paths[i], tok, notification);
    }
}

// ============================================================================
// Request Handler
// ============================================================================
static NSDictionary *ax_handle_request(NSDictionary *req) {
    NSString *op = [req objectForKey:@"op"];
    if (![op isKindOfClass:[NSString class]]) {
        return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_ILLEGAL_ARGUMENT] forKey:@"err"];
    }

    uint64_t token = [[req objectForKey:@"token"] unsignedLongLongValue];

    if ([op isEqualToString:@"add_observer"]) {
        NSString *notif = [req objectForKey:@"notification"];
        NSString *obsPath = [req objectForKey:@"obs_path"];
        if (![notif isKindOfClass:[NSString class]] || ![obsPath isKindOfClass:[NSString class]]) {
            return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_ILLEGAL_ARGUMENT] forKey:@"err"];
        }
        const char *nc = [notif UTF8String];
        const char *pc = [obsPath UTF8String];
        pthread_mutex_lock(&g_ax_lock);
        for (ax_obs_entry_t *e = g_ax_observers; e; e = e->next) {
            if (e->token == token && strcmp(e->notification, nc) == 0 && strcmp(e->obs_path, pc) == 0) {
                pthread_mutex_unlock(&g_ax_lock);
                return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_NOTIFICATION_ALREADY_REGISTERED] forKey:@"err"];
            }
        }
        ax_obs_entry_t *ne = (ax_obs_entry_t *)calloc(1, sizeof(ax_obs_entry_t));
        if (ne) {
            ne->token = token;
            strncpy(ne->notification, nc, sizeof(ne->notification) - 1);
            strncpy(ne->obs_path, pc, sizeof(ne->obs_path) - 1);
            ne->next = g_ax_observers;
            g_ax_observers = ne;
        }
        pthread_mutex_unlock(&g_ax_lock);
        return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_SUCCESS] forKey:@"err"];
    }

    if ([op isEqualToString:@"remove_observer"]) {
        NSString *notif = [req objectForKey:@"notification"];
        NSString *obsPath = [req objectForKey:@"obs_path"];
        const char *nc = [notif isKindOfClass:[NSString class]] ? [notif UTF8String] : "";
        const char *pc = [obsPath isKindOfClass:[NSString class]] ? [obsPath UTF8String] : "";
        int found = 0;
        pthread_mutex_lock(&g_ax_lock);
        ax_obs_entry_t **pp = &g_ax_observers;
        while (*pp) {
            ax_obs_entry_t *cur = *pp;
            if (cur->token == token && strcmp(cur->notification, nc) == 0 && strcmp(cur->obs_path, pc) == 0) {
                *pp = cur->next;
                free(cur);
                found = 1;
                break;
            }
            pp = &cur->next;
        }
        pthread_mutex_unlock(&g_ax_lock);
        return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:found ? EDEN_AX_SUCCESS : EDEN_AX_NOTIFICATION_NOT_REGISTERED] forKey:@"err"];
    }

    id elem = ax_object_for_token(token);
    if (!elem) {
        return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_INVALID_UIELEMENT] forKey:@"err"];
    }

    if ([op isEqualToString:@"copy_attr_names"]) {
        NSArray *names = [elem accessibilityAttributeNames];
        return [NSDictionary dictionaryWithObjectsAndKeys:
                [NSNumber numberWithInt:EDEN_AX_SUCCESS], @"err",
                names ? names : [NSArray array], @"value",
                nil];
    }

    if ([op isEqualToString:@"copy_attr_value"]) {
        NSString *attr = [req objectForKey:@"attr"];
        if (![attr isKindOfClass:[NSString class]]) {
            return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_ILLEGAL_ARGUMENT] forKey:@"err"];
        }
        id val = [elem accessibilityAttributeValue:attr];
        if (!val) {
            return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_NO_VALUE] forKey:@"err"];
        }
        id enc = ax_encode_value(val);
        if (!enc) {
            return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_NO_VALUE] forKey:@"err"];
        }
        return [NSDictionary dictionaryWithObjectsAndKeys:
                [NSNumber numberWithInt:EDEN_AX_SUCCESS], @"err",
                enc, @"value",
                nil];
    }

    if ([op isEqualToString:@"copy_multi_attr_values"]) {
        NSArray *attrs = [req objectForKey:@"attrs"];
        if (![attrs isKindOfClass:[NSArray class]]) {
            return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_ILLEGAL_ARGUMENT] forKey:@"err"];
        }
        NSMutableArray *vals = [NSMutableArray arrayWithCapacity:[attrs count]];
        for (NSString *attr in attrs) {
            id v = [elem accessibilityAttributeValue:attr];
            id enc = v ? ax_encode_value(v) : nil;
            if (enc) {
                [vals addObject:enc];
            } else {
                [vals addObject:[NSDictionary dictionaryWithObjectsAndKeys:
                                 @"error", @"__ax_type",
                                 [NSNumber numberWithInt:EDEN_AX_NO_VALUE], @"code",
                                 nil]];
            }
        }
        return [NSDictionary dictionaryWithObjectsAndKeys:
                [NSNumber numberWithInt:EDEN_AX_SUCCESS], @"err",
                vals, @"value",
                nil];
    }

    if ([op isEqualToString:@"is_attr_settable"]) {
        NSString *attr = [req objectForKey:@"attr"];
        BOOL settable = [attr isKindOfClass:[NSString class]] ? [elem accessibilityIsAttributeSettable:attr] : NO;
        return [NSDictionary dictionaryWithObjectsAndKeys:
                [NSNumber numberWithInt:EDEN_AX_SUCCESS], @"err",
                [NSNumber numberWithBool:settable], @"settable",
                nil];
    }

    if ([op isEqualToString:@"set_attr_value"]) {
        NSString *attr = [req objectForKey:@"attr"];
        id rawVal = [req objectForKey:@"value"];
        if (![attr isKindOfClass:[NSString class]]) {
            return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_ILLEGAL_ARGUMENT] forKey:@"err"];
        }
        if (![elem accessibilityIsAttributeSettable:attr]) {
            return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_ATTRIBUTE_UNSUPPORTED] forKey:@"err"];
        }
        id decoded = ax_decode_value(rawVal);
        [elem accessibilitySetValue:decoded forAttribute:attr];
        return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_SUCCESS] forKey:@"err"];
    }

    if ([op isEqualToString:@"copy_action_names"]) {
        NSArray *names = [elem accessibilityActionNames];
        return [NSDictionary dictionaryWithObjectsAndKeys:
                [NSNumber numberWithInt:EDEN_AX_SUCCESS], @"err",
                names ? names : [NSArray array], @"value",
                nil];
    }

    if ([op isEqualToString:@"copy_action_desc"]) {
        NSString *action = [req objectForKey:@"action"];
        NSString *desc = [action isKindOfClass:[NSString class]] ? [elem accessibilityActionDescription:action] : nil;
        if (!desc) {
            return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_ACTION_UNSUPPORTED] forKey:@"err"];
        }
        return [NSDictionary dictionaryWithObjectsAndKeys:
                [NSNumber numberWithInt:EDEN_AX_SUCCESS], @"err",
                desc, @"value",
                nil];
    }

    if ([op isEqualToString:@"perform_action"]) {
        NSString *action = [req objectForKey:@"action"];
        if (![action isKindOfClass:[NSString class]]) {
            return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_ILLEGAL_ARGUMENT] forKey:@"err"];
        }
        NSArray *supported = [elem accessibilityActionNames];
        if (![supported containsObject:action]) {
            return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_ACTION_UNSUPPORTED] forKey:@"err"];
        }
        [elem accessibilityPerformAction:action];
        return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_SUCCESS] forKey:@"err"];
    }

    if ([op isEqualToString:@"element_at_pos"]) {
        double x = [[req objectForKey:@"x"] doubleValue];
        double y = [[req objectForKey:@"y"] doubleValue];
        id hit = [elem accessibilityHitTest:NSMakePoint(x, y)];
        if (!hit) {
            return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_NO_VALUE] forKey:@"err"];
        }
        return [NSDictionary dictionaryWithObjectsAndKeys:
                [NSNumber numberWithInt:EDEN_AX_SUCCESS], @"err",
                ax_encode_value(hit), @"value",
                nil];
    }

    return [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:EDEN_AX_NOT_IMPLEMENTED] forKey:@"err"];
}

// ============================================================================
// Server Thread
// ============================================================================
static void *ax_server_thread(void *arg) {
    (void)arg;
    for (;;) {
        int cfd = accept(g_ax_listen_fd, NULL, NULL);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            break;
        }
        // FREEDOM policy: allow same-UID or root callers
        uid_t euid = (uid_t)-1;
        gid_t egid = (gid_t)-1;
        if (getpeereid(cfd, &euid, &egid) == 0) {
            if (euid != 0 && euid != geteuid()) {
                close(cfd);
                continue;
            }
        }

        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        NSDictionary *req = read_plist_msg(cfd);
        if (req) {
            NSDictionary *resp = ax_handle_request(req);
            if (resp) {
                (void)write_plist_msg(cfd, resp);
            }
        }
        [pool drain];
        close(cfd);
    }
    return NULL;
}

static void ax_server_cleanup(void) {
    if (g_ax_sock_path[0]) {
        unlink(g_ax_sock_path);
    }
}

void NSAccessibilityServerStart(void) {
    pthread_mutex_lock(&g_ax_lock);
    if (g_ax_started) {
        pthread_mutex_unlock(&g_ax_lock);
        return;
    }
    g_ax_started = 1;
    pthread_mutex_unlock(&g_ax_lock);

    pid_t pid = getpid();
    snprintf(g_ax_sock_path, sizeof(g_ax_sock_path), "/tmp/eden-ax-%d.sock", (int)pid);
    unlink(g_ax_sock_path);

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return;

    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    strncpy(sa.sun_path, g_ax_sock_path, sizeof(sa.sun_path) - 1);

    if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        close(fd);
        return;
    }
    chmod(g_ax_sock_path, 0600);
    if (listen(fd, 32) != 0) {
        close(fd);
        unlink(g_ax_sock_path);
        return;
    }

    g_ax_listen_fd = fd;
    atexit(ax_server_cleanup);
    NSAccessibilityServerMarkFocused();

    pthread_t thr;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_create(&thr, &attr, ax_server_thread, NULL);
    pthread_attr_destroy(&attr);
}

// Automatically start AX server when NSApplication initializes or becomes active
@interface _NSAccessibilityServerBootstrap : NSObject
@end

@implementation _NSAccessibilityServerBootstrap
+ (void)load {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    [nc addObserver:self
           selector:@selector(_appEvent:)
               name:NSApplicationDidFinishLaunchingNotification
             object:nil];
    [nc addObserver:self
           selector:@selector(_appEvent:)
               name:NSApplicationDidBecomeActiveNotification
             object:nil];
    [nc addObserver:self
           selector:@selector(_appEvent:)
               name:NSWindowDidBecomeKeyNotification
             object:nil];
    [nc addObserver:self
           selector:@selector(_appEvent:)
               name:NSWindowDidBecomeMainNotification
             object:nil];
    [pool drain];
}

+ (void)_appEvent:(NSNotification *)note {
    (void)note;
    NSAccessibilityServerStart();
    NSAccessibilityServerMarkFocused();
}
@end

// ============================================================================
// Cocoa Accessibility Category Implementations
// ============================================================================

static char kAXOverrideValuesKey;

@implementation NSObject (NSAccessibility)

- (NSArray *)accessibilityAttributeNames {
    return [NSArray arrayWithObjects:
            NSAccessibilityRoleAttribute,
            NSAccessibilityRoleDescriptionAttribute,
            nil];
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if (attribute != nil) {
        NSMutableDictionary *overrides =
            objc_getAssociatedObject(self, &kAXOverrideValuesKey);
        if (overrides != nil) {
            id overrideVal = [overrides objectForKey:attribute];
            if (overrideVal != nil) {
                return overrideVal;
            }
        }
    }
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityUnknownRole;
    }
    if ([attribute isEqualToString:NSAccessibilityRoleDescriptionAttribute]) {
        NSString *role = [self accessibilityAttributeValue:NSAccessibilityRoleAttribute];
        NSString *subrole = [self accessibilityAttributeValue:NSAccessibilitySubroleAttribute];
        return NSAccessibilityRoleDescription(role, subrole);
    }
    return nil;
}

- (BOOL)accessibilitySetOverrideValue:(id)value forAttribute:(NSString *)attribute {
    if (attribute == nil) {
        return NO;
    }
    NSMutableDictionary *overrides =
        objc_getAssociatedObject(self, &kAXOverrideValuesKey);
    if (value == nil) {
        [overrides removeObjectForKey:attribute];
        return YES;
    }
    if (overrides == nil) {
        overrides = [[NSMutableDictionary alloc] init];
        objc_setAssociatedObject(self, &kAXOverrideValuesKey, overrides,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [overrides release];
    }
    [overrides setObject:value forKey:attribute];
    return YES;
}

- (BOOL)accessibilityIsAttributeSettable:(NSString *)attribute {
    (void)attribute;
    return NO;
}

- (void)accessibilitySetValue:(id)value forAttribute:(NSString *)attribute {
    (void)value;
    (void)attribute;
}

- (NSArray *)accessibilityActionNames {
    return [NSArray array];
}

- (NSString *)accessibilityActionDescription:(NSString *)action {
    if ([action isEqualToString:NSAccessibilityPressAction]) return @"press";
    if ([action isEqualToString:NSAccessibilityConfirmAction]) return @"confirm";
    if ([action isEqualToString:NSAccessibilityCancelAction]) return @"cancel";
    if ([action isEqualToString:NSAccessibilityRaiseAction]) return @"raise";
    if ([action isEqualToString:NSAccessibilityShowMenuAction]) return @"show menu";
    if ([action isEqualToString:NSAccessibilityIncrementAction]) return @"increment";
    if ([action isEqualToString:NSAccessibilityDecrementAction]) return @"decrement";
    return action;
}

- (void)accessibilityPerformAction:(NSString *)action {
    if (action == nil) {
        return;
    }
    SEL selector = NULL;
    if ([action isEqualToString:NSAccessibilityPressAction]) {
        selector = @selector(accessibilityPerformPress);
    } else if ([action isEqualToString:NSAccessibilityCancelAction]) {
        selector = @selector(accessibilityPerformCancel);
    } else if ([action isEqualToString:NSAccessibilityConfirmAction]) {
        selector = @selector(accessibilityPerformConfirm);
    } else if ([action isEqualToString:NSAccessibilityDecrementAction]) {
        selector = @selector(accessibilityPerformDecrement);
    } else if ([action isEqualToString:NSAccessibilityDeleteAction]) {
        selector = @selector(accessibilityPerformDelete);
    } else if ([action isEqualToString:NSAccessibilityIncrementAction]) {
        selector = @selector(accessibilityPerformIncrement);
    } else if ([action isEqualToString:NSAccessibilityPickAction]) {
        selector = @selector(accessibilityPerformPick);
    } else if ([action isEqualToString:NSAccessibilityRaiseAction]) {
        selector = @selector(accessibilityPerformRaise);
    } else if ([action isEqualToString:NSAccessibilityShowMenuAction]) {
        selector = @selector(accessibilityPerformShowMenu);
    } else if ([action isEqualToString:@"AXShowAlternateUI"]) {
        selector = @selector(accessibilityPerformShowAlternateUI);
    } else if ([action isEqualToString:@"AXShowDefaultUI"]) {
        selector = @selector(accessibilityPerformShowDefaultUI);
    }
    if (selector != NULL && [self respondsToSelector:selector]) {
        (void)[self performSelector:selector];
    }
}

- (BOOL)accessibilityIsIgnored {
    return NO;
}

- (id)accessibilityHitTest:(NSPoint)point {
    (void)point;
    return self;
}

- (id)accessibilityFocusedUIElement {
    return self;
}

@end

// --- NSApplication ---
@implementation NSApplication (NSAccessibility)

- (NSArray *)accessibilityAttributeNames {
    return [NSArray arrayWithObjects:
            NSAccessibilityRoleAttribute,
            NSAccessibilityRoleDescriptionAttribute,
            NSAccessibilityTitleAttribute,
            NSAccessibilityWindowsAttribute,
            NSAccessibilityMainWindowAttribute,
            NSAccessibilityFocusedWindowAttribute,
            NSAccessibilityFocusedUIElementAttribute,
            NSAccessibilityMenuBarAttribute,
            NSAccessibilityFrontmostAttribute,
            NSAccessibilityHiddenAttribute,
            NSAccessibilityChildrenAttribute,
            nil];
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityApplicationRole;
    }
    if ([attribute isEqualToString:NSAccessibilityTitleAttribute]) {
        return [[NSProcessInfo processInfo] processName];
    }
    if ([attribute isEqualToString:NSAccessibilityWindowsAttribute] ||
        [attribute isEqualToString:NSAccessibilityChildrenAttribute]) {
        NSArray *wins = [self windows];
        return wins ? wins : [NSArray array];
    }
    if ([attribute isEqualToString:NSAccessibilityMainWindowAttribute]) {
        NSWindow *w = [self mainWindow];
        if (!w) w = [self keyWindow];
        if (!w && [[self windows] count] > 0) w = [[self windows] objectAtIndex:0];
        return w;
    }
    if ([attribute isEqualToString:NSAccessibilityFocusedWindowAttribute]) {
        NSWindow *w = [self keyWindow];
        if (!w) w = [self mainWindow];
        if (!w && [[self windows] count] > 0) w = [[self windows] objectAtIndex:0];
        return w;
    }
    if ([attribute isEqualToString:NSAccessibilityFocusedUIElementAttribute]) {
        return [self accessibilityFocusedUIElement];
    }
    if ([attribute isEqualToString:NSAccessibilityMenuBarAttribute]) {
        return [self mainMenu];
    }
    if ([attribute isEqualToString:NSAccessibilityFrontmostAttribute]) {
        return [NSNumber numberWithBool:YES];
    }
    if ([attribute isEqualToString:NSAccessibilityHiddenAttribute]) {
        return [NSNumber numberWithBool:[self isHidden]];
    }
    return [super accessibilityAttributeValue:attribute];
}

- (id)accessibilityFocusedUIElement {
    NSWindow *w = [self keyWindow];
    if (!w) w = [self mainWindow];
    if (!w && [[self windows] count] > 0) w = [[self windows] objectAtIndex:0];
    if (w) {
        id fr = [w firstResponder];
        if (fr && fr != w) return fr;
        return w;
    }
    return self;
}

- (id)accessibilityHitTest:(NSPoint)point {
    NSArray *wins = [self windows];
    for (NSWindow *w in wins) {
        NSRect f = [w frame];
        if (NSPointInRect(point, f)) {
            return [w accessibilityHitTest:point];
        }
    }
    return self;
}

@end

// --- NSWindow ---
@implementation NSWindow (NSAccessibility)

- (NSArray *)accessibilityAttributeNames {
    return [NSArray arrayWithObjects:
            NSAccessibilityRoleAttribute,
            NSAccessibilitySubroleAttribute,
            NSAccessibilityRoleDescriptionAttribute,
            NSAccessibilityTitleAttribute,
            NSAccessibilityPositionAttribute,
            NSAccessibilitySizeAttribute,
            NSAccessibilityParentAttribute,
            NSAccessibilityChildrenAttribute,
            NSAccessibilityMainAttribute,
            NSAccessibilityFocusedAttribute,
            NSAccessibilityMinimizedAttribute,
            nil];
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityWindowRole;
    }
    if ([attribute isEqualToString:NSAccessibilitySubroleAttribute]) {
        return NSAccessibilityStandardWindowSubrole;
    }
    if ([attribute isEqualToString:NSAccessibilityTitleAttribute]) {
        NSString *t = [self title];
        return t ? t : @"";
    }
    if ([attribute isEqualToString:NSAccessibilityPositionAttribute]) {
        return [NSValue valueWithPoint:[self frame].origin];
    }
    if ([attribute isEqualToString:NSAccessibilitySizeAttribute]) {
        return [NSValue valueWithSize:[self frame].size];
    }
    if ([attribute isEqualToString:NSAccessibilityParentAttribute]) {
        return NSApp;
    }
    if ([attribute isEqualToString:NSAccessibilityChildrenAttribute]) {
        NSView *cv = [self contentView];
        if (!cv) return [NSArray array];
        NSArray *subs = [cv subviews];
        if (subs && [subs count] > 0) return subs;
        return [NSArray arrayWithObject:cv];
    }
    if ([attribute isEqualToString:NSAccessibilityMainAttribute]) {
        return [NSNumber numberWithBool:[self isMainWindow]];
    }
    if ([attribute isEqualToString:NSAccessibilityFocusedAttribute]) {
        return [NSNumber numberWithBool:[self isKeyWindow]];
    }
    if ([attribute isEqualToString:NSAccessibilityMinimizedAttribute]) {
        return [NSNumber numberWithBool:[self isMiniaturized]];
    }
    return [super accessibilityAttributeValue:attribute];
}

- (BOOL)accessibilityIsAttributeSettable:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityPositionAttribute] ||
        [attribute isEqualToString:NSAccessibilitySizeAttribute] ||
        [attribute isEqualToString:NSAccessibilityMainAttribute]) {
        return YES;
    }
    return NO;
}

- (void)accessibilitySetValue:(id)value forAttribute:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityPositionAttribute] && [value isKindOfClass:[NSValue class]]) {
        [self setFrameOrigin:[value pointValue]];
        NSAccessibilityPostNotification(self, NSAccessibilityWindowMovedNotification);
    } else if ([attribute isEqualToString:NSAccessibilitySizeAttribute] && [value isKindOfClass:[NSValue class]]) {
        NSRect f = [self frame];
        f.size = [value sizeValue];
        [self setFrame:f display:YES];
        NSAccessibilityPostNotification(self, NSAccessibilityWindowResizedNotification);
    } else if ([attribute isEqualToString:NSAccessibilityMainAttribute]) {
        [self makeMainWindow];
    }
}

- (NSArray *)accessibilityActionNames {
    return [NSArray arrayWithObject:NSAccessibilityRaiseAction];
}

- (void)accessibilityPerformAction:(NSString *)action {
    if ([action isEqualToString:NSAccessibilityRaiseAction]) {
        [self makeKeyAndOrderFront:nil];
    }
}

- (id)accessibilityHitTest:(NSPoint)point {
    NSView *cv = [self contentView];
    if (cv) {
        NSRect wf = [self frame];
        NSPoint localPt = NSMakePoint(point.x - wf.origin.x, point.y - wf.origin.y);
        NSView *hit = [cv hitTest:localPt];
        if (hit) return hit;
    }
    return self;
}

@end

// --- NSView ---
@implementation NSView (NSAccessibility)

- (NSArray *)accessibilityAttributeNames {
    return [NSArray arrayWithObjects:
            NSAccessibilityRoleAttribute,
            NSAccessibilityRoleDescriptionAttribute,
            NSAccessibilityParentAttribute,
            NSAccessibilityWindowAttribute,
            NSAccessibilityTopLevelUIElementAttribute,
            NSAccessibilityChildrenAttribute,
            NSAccessibilityPositionAttribute,
            NSAccessibilitySizeAttribute,
            NSAccessibilityEnabledAttribute,
            NSAccessibilityFocusedAttribute,
            nil];
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityGroupRole;
    }
    if ([attribute isEqualToString:NSAccessibilityParentAttribute]) {
        NSView *sv = [self superview];
        return sv ? (id)sv : (id)[self window];
    }
    if ([attribute isEqualToString:NSAccessibilityWindowAttribute] ||
        [attribute isEqualToString:NSAccessibilityTopLevelUIElementAttribute]) {
        return [self window];
    }
    if ([attribute isEqualToString:NSAccessibilityChildrenAttribute]) {
        NSArray *subs = [self subviews];
        return subs ? subs : [NSArray array];
    }
    if ([attribute isEqualToString:NSAccessibilityPositionAttribute]) {
        NSRect f = [self frame];
        NSWindow *w = [self window];
        if (w) {
            NSRect wf = [w frame];
            return [NSValue valueWithPoint:NSMakePoint(wf.origin.x + f.origin.x, wf.origin.y + f.origin.y)];
        }
        return [NSValue valueWithPoint:f.origin];
    }
    if ([attribute isEqualToString:NSAccessibilitySizeAttribute]) {
        return [NSValue valueWithSize:[self frame].size];
    }
    if ([attribute isEqualToString:NSAccessibilityEnabledAttribute]) {
        return [NSNumber numberWithBool:YES];
    }
    if ([attribute isEqualToString:NSAccessibilityFocusedAttribute]) {
        NSWindow *w = [self window];
        return [NSNumber numberWithBool:(w && [w firstResponder] == self)];
    }
    return [super accessibilityAttributeValue:attribute];
}

@end

// --- NSView ---
@implementation NSView (NSAccessibilityProtocol)

// --- NSView macOS accessibility protocol properties/methods ---
static char kAXViewKey_accessibilityActivationPoint;
static char kAXViewKey_accessibilityAllowedValues;
static char kAXViewKey_accessibilityAlternateUIVisible;
static char kAXViewKey_accessibilityApplicationFocusedUIElement;
static char kAXViewKey_accessibilityAttributedUserInputLabels;
static char kAXViewKey_accessibilityCancelButton;
static char kAXViewKey_accessibilityChildren;
static char kAXViewKey_accessibilityChildrenInNavigationOrder;
static char kAXViewKey_accessibilityClearButton;
static char kAXViewKey_accessibilityCloseButton;
static char kAXViewKey_accessibilityColumnCount;
static char kAXViewKey_accessibilityColumnHeaderUIElements;
static char kAXViewKey_accessibilityColumnIndexRange;
static char kAXViewKey_accessibilityColumnTitles;
static char kAXViewKey_accessibilityColumns;
static char kAXViewKey_accessibilityContents;
static char kAXViewKey_accessibilityCriticalValue;
static char kAXViewKey_accessibilityCustomActions;
static char kAXViewKey_accessibilityCustomRotors;
static char kAXViewKey_accessibilityDecrementButton;
static char kAXViewKey_accessibilityDefaultButton;
static char kAXViewKey_accessibilityDisclosed;
static char kAXViewKey_accessibilityDisclosedByRow;
static char kAXViewKey_accessibilityDisclosedRows;
static char kAXViewKey_accessibilityDisclosureLevel;
static char kAXViewKey_accessibilityDocument;
static char kAXViewKey_accessibilityEdited;
static char kAXViewKey_accessibilityElement;
static char kAXViewKey_accessibilityEnabled;
static char kAXViewKey_accessibilityExpanded;
static char kAXViewKey_accessibilityExtrasMenuBar;
static char kAXViewKey_accessibilityFilename;
static char kAXViewKey_accessibilityFocused;
static char kAXViewKey_accessibilityFocusedWindow;
static char kAXViewKey_accessibilityFrame;
static char kAXViewKey_accessibilityFrontmost;
static char kAXViewKey_accessibilityFullScreenButton;
static char kAXViewKey_accessibilityGrowArea;
static char kAXViewKey_accessibilityHandles;
static char kAXViewKey_accessibilityHeader;
static char kAXViewKey_accessibilityHelp;
static char kAXViewKey_accessibilityHidden;
static char kAXViewKey_accessibilityHorizontalScrollBar;
static char kAXViewKey_accessibilityHorizontalUnitDescription;
static char kAXViewKey_accessibilityHorizontalUnits;
static char kAXViewKey_accessibilityIdentifier;
static char kAXViewKey_accessibilityIncrementButton;
static char kAXViewKey_accessibilityIndex;
static char kAXViewKey_accessibilityInsertionPointLineNumber;
static char kAXViewKey_accessibilityLabel;
static char kAXViewKey_accessibilityLabelUIElements;
static char kAXViewKey_accessibilityLabelValue;
static char kAXViewKey_accessibilityLinkedUIElements;
static char kAXViewKey_accessibilityMain;
static char kAXViewKey_accessibilityMainWindow;
static char kAXViewKey_accessibilityMarkerGroupUIElement;
static char kAXViewKey_accessibilityMarkerTypeDescription;
static char kAXViewKey_accessibilityMarkerUIElements;
static char kAXViewKey_accessibilityMarkerValues;
static char kAXViewKey_accessibilityMaxValue;
static char kAXViewKey_accessibilityMenuBar;
static char kAXViewKey_accessibilityMinValue;
static char kAXViewKey_accessibilityMinimizeButton;
static char kAXViewKey_accessibilityMinimized;
static char kAXViewKey_accessibilityModal;
static char kAXViewKey_accessibilityNextContents;
static char kAXViewKey_accessibilityNumberOfCharacters;
static char kAXViewKey_accessibilityOrderedByRow;
static char kAXViewKey_accessibilityOrientation;
static char kAXViewKey_accessibilityOverflowButton;
static char kAXViewKey_accessibilityParent;
static char kAXViewKey_accessibilityPlaceholderValue;
static char kAXViewKey_accessibilityPreviousContents;
static char kAXViewKey_accessibilityProtectedContent;
static char kAXViewKey_accessibilityProxy;
static char kAXViewKey_accessibilityRequired;
static char kAXViewKey_accessibilityRole;
static char kAXViewKey_accessibilityRoleDescription;
static char kAXViewKey_accessibilityRowCount;
static char kAXViewKey_accessibilityRowHeaderUIElements;
static char kAXViewKey_accessibilityRowIndexRange;
static char kAXViewKey_accessibilityRows;
static char kAXViewKey_accessibilityRulerMarkerType;
static char kAXViewKey_accessibilitySearchButton;
static char kAXViewKey_accessibilitySearchMenu;
static char kAXViewKey_accessibilitySelected;
static char kAXViewKey_accessibilitySelectedCells;
static char kAXViewKey_accessibilitySelectedChildren;
static char kAXViewKey_accessibilitySelectedColumns;
static char kAXViewKey_accessibilitySelectedRows;
static char kAXViewKey_accessibilitySelectedText;
static char kAXViewKey_accessibilitySelectedTextRange;
static char kAXViewKey_accessibilitySelectedTextRanges;
static char kAXViewKey_accessibilityServesAsTitleForUIElements;
static char kAXViewKey_accessibilitySharedCharacterRange;
static char kAXViewKey_accessibilitySharedFocusElements;
static char kAXViewKey_accessibilitySharedTextUIElements;
static char kAXViewKey_accessibilityShownMenu;
static char kAXViewKey_accessibilitySortDirection;
static char kAXViewKey_accessibilitySplitters;
static char kAXViewKey_accessibilitySubrole;
static char kAXViewKey_accessibilityTabs;
static char kAXViewKey_accessibilityTitle;
static char kAXViewKey_accessibilityTitleUIElement;
static char kAXViewKey_accessibilityToolbarButton;
static char kAXViewKey_accessibilityTopLevelUIElement;
static char kAXViewKey_accessibilityURL;
static char kAXViewKey_accessibilityUnitDescription;
static char kAXViewKey_accessibilityUnits;
static char kAXViewKey_accessibilityUserInputLabels;
static char kAXViewKey_accessibilityValue;
static char kAXViewKey_accessibilityValueDescription;
static char kAXViewKey_accessibilityVerticalScrollBar;
static char kAXViewKey_accessibilityVerticalUnitDescription;
static char kAXViewKey_accessibilityVerticalUnits;
static char kAXViewKey_accessibilityVisibleCells;
static char kAXViewKey_accessibilityVisibleCharacterRange;
static char kAXViewKey_accessibilityVisibleChildren;
static char kAXViewKey_accessibilityVisibleColumns;
static char kAXViewKey_accessibilityVisibleRows;
static char kAXViewKey_accessibilityWarningValue;
static char kAXViewKey_accessibilityWindow;
static char kAXViewKey_accessibilityWindows;
static char kAXViewKey_accessibilityZoomButton;

- (NSPoint)accessibilityActivationPoint {
    NSRect _f = [self accessibilityFrame];
    return NSMakePoint(NSMidX(_f), NSMidY(_f));
}
- (void)setAccessibilityActivationPoint:(NSPoint)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityActivationPoint, [NSValue valueWithPoint:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityAllowedValues {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityAllowedValues);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityAllowedValues:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityAllowedValues, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityAlternateUIVisible {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityAlternateUIVisible);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityAlternateUIVisible:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityAlternateUIVisible, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityApplicationFocusedUIElement {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityApplicationFocusedUIElement);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityApplicationFocusedUIElement:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityApplicationFocusedUIElement, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityAttributedUserInputLabels {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityAttributedUserInputLabels);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityAttributedUserInputLabels:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityAttributedUserInputLabels, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityCancelButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityCancelButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityCancelButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityCancelButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityChildren {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityChildren);
    return _v ? [[_v retain] autorelease] : [self subviews];
}
- (void)setAccessibilityChildren:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityChildren, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityChildrenInNavigationOrder {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityChildrenInNavigationOrder);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityChildrenInNavigationOrder:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityChildrenInNavigationOrder, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityClearButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityClearButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityClearButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityClearButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityCloseButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityCloseButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityCloseButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityCloseButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilityColumnCount {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityColumnCount);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilityColumnCount:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityColumnCount, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityColumnHeaderUIElements {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityColumnHeaderUIElements);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityColumnHeaderUIElements:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityColumnHeaderUIElements, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSRange)accessibilityColumnIndexRange {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityColumnIndexRange);
    return _v ? [_v rangeValue] : NSMakeRange(0, 0);
}
- (void)setAccessibilityColumnIndexRange:(NSRange)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityColumnIndexRange, [NSValue valueWithRange:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityColumnTitles {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityColumnTitles);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityColumnTitles:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityColumnTitles, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityColumns {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityColumns);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityColumns:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityColumns, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityContents {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityContents);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityContents:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityContents, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityCriticalValue {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityCriticalValue);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityCriticalValue:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityCriticalValue, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityCustomActions {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityCustomActions);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityCustomActions:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityCustomActions, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityCustomRotors {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityCustomRotors);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityCustomRotors:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityCustomRotors, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityDecrementButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityDecrementButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityDecrementButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityDecrementButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityDefaultButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityDefaultButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityDefaultButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityDefaultButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityDisclosed {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityDisclosed);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityDisclosed:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityDisclosed, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityDisclosedByRow {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityDisclosedByRow);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityDisclosedByRow:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityDisclosedByRow, value, OBJC_ASSOCIATION_ASSIGN);
}
- (id)accessibilityDisclosedRows {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityDisclosedRows);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityDisclosedRows:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityDisclosedRows, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilityDisclosureLevel {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityDisclosureLevel);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilityDisclosureLevel:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityDisclosureLevel, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityDocument {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityDocument);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityDocument:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityDocument, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityEdited {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityEdited);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityEdited:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityEdited, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityElement {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityElement);
    return _v ? [_v boolValue] : YES;
}
- (void)setAccessibilityElement:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityElement, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityEnabled {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityEnabled);
    return _v ? [_v boolValue] : YES;
}
- (void)setAccessibilityEnabled:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityEnabled, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityExpanded {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityExpanded);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityExpanded:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityExpanded, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityExtrasMenuBar {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityExtrasMenuBar);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityExtrasMenuBar:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityExtrasMenuBar, value, OBJC_ASSOCIATION_ASSIGN);
}
- (id)accessibilityFilename {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityFilename);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityFilename:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityFilename, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityFocused {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityFocused);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityFocused:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityFocused, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityFocusedWindow {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityFocusedWindow);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityFocusedWindow:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityFocusedWindow, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSRect)accessibilityFrame {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityFrame);
    if (_v) return [_v rectValue];
    NSWindow *_w = [self window];
    if (!_w) return NSZeroRect;
    NSRect _r = [self convertRect:[self bounds] toView:nil];
    return [_w convertRectToScreen:_r];
}
- (void)setAccessibilityFrame:(NSRect)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityFrame, [NSValue valueWithRect:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityFrontmost {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityFrontmost);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityFrontmost:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityFrontmost, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityFullScreenButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityFullScreenButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityFullScreenButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityFullScreenButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityGrowArea {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityGrowArea);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityGrowArea:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityGrowArea, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityHandles {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityHandles);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityHandles:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityHandles, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityHeader {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityHeader);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityHeader:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityHeader, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityHelp {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityHelp);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityHelp:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityHelp, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityHidden {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityHidden);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityHidden:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityHidden, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityHorizontalScrollBar {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityHorizontalScrollBar);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityHorizontalScrollBar:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityHorizontalScrollBar, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityHorizontalUnitDescription {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityHorizontalUnitDescription);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityHorizontalUnitDescription:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityHorizontalUnitDescription, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilityHorizontalUnits {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityHorizontalUnits);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilityHorizontalUnits:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityHorizontalUnits, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityIdentifier {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityIdentifier);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityIdentifier:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityIdentifier, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityIncrementButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityIncrementButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityIncrementButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityIncrementButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilityIndex {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityIndex);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilityIndex:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityIndex, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilityInsertionPointLineNumber {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityInsertionPointLineNumber);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilityInsertionPointLineNumber:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityInsertionPointLineNumber, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityLabel {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityLabel);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityLabel:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityLabel, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityLabelUIElements {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityLabelUIElements);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityLabelUIElements:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityLabelUIElements, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (float)accessibilityLabelValue {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityLabelValue);
    return _v ? [_v doubleValue] : 0;
}
- (void)setAccessibilityLabelValue:(float)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityLabelValue, [NSNumber numberWithDouble:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityLinkedUIElements {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityLinkedUIElements);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityLinkedUIElements:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityLinkedUIElements, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityMain {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityMain);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityMain:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityMain, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityMainWindow {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityMainWindow);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityMainWindow:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityMainWindow, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityMarkerGroupUIElement {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityMarkerGroupUIElement);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityMarkerGroupUIElement:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityMarkerGroupUIElement, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityMarkerTypeDescription {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityMarkerTypeDescription);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityMarkerTypeDescription:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityMarkerTypeDescription, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityMarkerUIElements {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityMarkerUIElements);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityMarkerUIElements:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityMarkerUIElements, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityMarkerValues {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityMarkerValues);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityMarkerValues:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityMarkerValues, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityMaxValue {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityMaxValue);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityMaxValue:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityMaxValue, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityMenuBar {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityMenuBar);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityMenuBar:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityMenuBar, value, OBJC_ASSOCIATION_ASSIGN);
}
- (id)accessibilityMinValue {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityMinValue);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityMinValue:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityMinValue, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityMinimizeButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityMinimizeButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityMinimizeButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityMinimizeButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityMinimized {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityMinimized);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityMinimized:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityMinimized, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityModal {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityModal);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityModal:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityModal, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityNextContents {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityNextContents);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityNextContents:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityNextContents, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilityNumberOfCharacters {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityNumberOfCharacters);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilityNumberOfCharacters:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityNumberOfCharacters, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityOrderedByRow {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityOrderedByRow);
    return _v ? [_v boolValue] : YES;
}
- (void)setAccessibilityOrderedByRow:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityOrderedByRow, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilityOrientation {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityOrientation);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilityOrientation:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityOrientation, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityOverflowButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityOverflowButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityOverflowButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityOverflowButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityParent {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityParent);
    if (_v) return [[_v retain] autorelease];
    id _sv = [self superview];
    return _sv ? _sv : [self window];
}
- (void)setAccessibilityParent:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityParent, value, OBJC_ASSOCIATION_ASSIGN);
}
- (id)accessibilityPlaceholderValue {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityPlaceholderValue);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityPlaceholderValue:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityPlaceholderValue, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityPreviousContents {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityPreviousContents);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityPreviousContents:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityPreviousContents, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityProtectedContent {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityProtectedContent);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityProtectedContent:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityProtectedContent, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityProxy {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityProxy);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityProxy:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityProxy, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilityRequired {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityRequired);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilityRequired:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityRequired, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityRole {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityRole);
    return _v ? [[_v retain] autorelease] : NSAccessibilityGroupRole;
}
- (void)setAccessibilityRole:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityRole, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityRoleDescription {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityRoleDescription);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityRoleDescription:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityRoleDescription, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilityRowCount {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityRowCount);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilityRowCount:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityRowCount, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityRowHeaderUIElements {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityRowHeaderUIElements);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityRowHeaderUIElements:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityRowHeaderUIElements, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSRange)accessibilityRowIndexRange {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityRowIndexRange);
    return _v ? [_v rangeValue] : NSMakeRange(0, 0);
}
- (void)setAccessibilityRowIndexRange:(NSRange)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityRowIndexRange, [NSValue valueWithRange:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityRows {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityRows);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityRows:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityRows, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilityRulerMarkerType {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityRulerMarkerType);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilityRulerMarkerType:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityRulerMarkerType, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySearchButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySearchButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySearchButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySearchButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySearchMenu {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySearchMenu);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySearchMenu:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySearchMenu, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)isAccessibilitySelected {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySelected);
    return _v ? [_v boolValue] : NO;
}
- (void)setAccessibilitySelected:(BOOL)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySelected, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySelectedCells {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySelectedCells);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySelectedCells:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySelectedCells, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySelectedChildren {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySelectedChildren);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySelectedChildren:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySelectedChildren, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySelectedColumns {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySelectedColumns);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySelectedColumns:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySelectedColumns, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySelectedRows {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySelectedRows);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySelectedRows:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySelectedRows, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySelectedText {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySelectedText);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySelectedText:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySelectedText, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSRange)accessibilitySelectedTextRange {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySelectedTextRange);
    return _v ? [_v rangeValue] : NSMakeRange(0, 0);
}
- (void)setAccessibilitySelectedTextRange:(NSRange)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySelectedTextRange, [NSValue valueWithRange:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySelectedTextRanges {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySelectedTextRanges);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySelectedTextRanges:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySelectedTextRanges, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityServesAsTitleForUIElements {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityServesAsTitleForUIElements);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityServesAsTitleForUIElements:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityServesAsTitleForUIElements, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSRange)accessibilitySharedCharacterRange {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySharedCharacterRange);
    return _v ? [_v rangeValue] : NSMakeRange(0, 0);
}
- (void)setAccessibilitySharedCharacterRange:(NSRange)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySharedCharacterRange, [NSValue valueWithRange:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySharedFocusElements {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySharedFocusElements);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySharedFocusElements:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySharedFocusElements, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySharedTextUIElements {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySharedTextUIElements);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySharedTextUIElements:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySharedTextUIElements, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityShownMenu {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityShownMenu);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityShownMenu:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityShownMenu, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilitySortDirection {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySortDirection);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilitySortDirection:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySortDirection, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySplitters {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySplitters);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySplitters:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySplitters, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilitySubrole {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilitySubrole);
    return [[_v retain] autorelease];
}
- (void)setAccessibilitySubrole:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilitySubrole, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityTabs {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityTabs);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityTabs:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityTabs, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityTitle {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityTitle);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityTitle:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityTitle, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityTitleUIElement {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityTitleUIElement);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityTitleUIElement:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityTitleUIElement, value, OBJC_ASSOCIATION_ASSIGN);
}
- (id)accessibilityToolbarButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityToolbarButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityToolbarButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityToolbarButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityTopLevelUIElement {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityTopLevelUIElement);
    if (_v) return [[_v retain] autorelease];
    return [self window];
}
- (void)setAccessibilityTopLevelUIElement:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityTopLevelUIElement, value, OBJC_ASSOCIATION_ASSIGN);
}
- (id)accessibilityURL {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityURL);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityURL:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityURL, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityUnitDescription {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityUnitDescription);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityUnitDescription:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityUnitDescription, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilityUnits {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityUnits);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilityUnits:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityUnits, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityUserInputLabels {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityUserInputLabels);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityUserInputLabels:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityUserInputLabels, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityValue {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityValue);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityValue:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityValue, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityValueDescription {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityValueDescription);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityValueDescription:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityValueDescription, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityVerticalScrollBar {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityVerticalScrollBar);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityVerticalScrollBar:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityVerticalScrollBar, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityVerticalUnitDescription {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityVerticalUnitDescription);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityVerticalUnitDescription:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityVerticalUnitDescription, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSInteger)accessibilityVerticalUnits {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityVerticalUnits);
    return _v ? [_v integerValue] : 0;
}
- (void)setAccessibilityVerticalUnits:(NSInteger)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityVerticalUnits, [NSNumber numberWithInteger:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityVisibleCells {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityVisibleCells);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityVisibleCells:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityVisibleCells, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSRange)accessibilityVisibleCharacterRange {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityVisibleCharacterRange);
    return _v ? [_v rangeValue] : NSMakeRange(0, 0);
}
- (void)setAccessibilityVisibleCharacterRange:(NSRange)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityVisibleCharacterRange, [NSValue valueWithRange:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityVisibleChildren {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityVisibleChildren);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityVisibleChildren:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityVisibleChildren, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityVisibleColumns {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityVisibleColumns);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityVisibleColumns:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityVisibleColumns, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityVisibleRows {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityVisibleRows);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityVisibleRows:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityVisibleRows, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityWarningValue {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityWarningValue);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityWarningValue:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityWarningValue, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityWindow {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityWindow);
    if (_v) return [[_v retain] autorelease];
    return [self window];
}
- (void)setAccessibilityWindow:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityWindow, value, OBJC_ASSOCIATION_ASSIGN);
}
- (id)accessibilityWindows {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityWindows);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityWindows:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityWindows, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (id)accessibilityZoomButton {
    id _v = objc_getAssociatedObject(self, &kAXViewKey_accessibilityZoomButton);
    return [[_v retain] autorelease];
}
- (void)setAccessibilityZoomButton:(id)value {
    objc_setAssociatedObject(self, &kAXViewKey_accessibilityZoomButton, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (NSPoint)accessibilityLayoutPointForScreenPoint:(NSPoint)arg0 {
    return arg0;
}

- (NSSize)accessibilityLayoutSizeForScreenSize:(NSSize)arg0 {
    return arg0;
}

- (NSPoint)accessibilityScreenPointForLayoutPoint:(NSPoint)arg0 {
    return arg0;
}

- (NSSize)accessibilityScreenSizeForLayoutSize:(NSSize)arg0 {
    return arg0;
}

- (id)accessibilityCellForColumn:(NSInteger)column row:(NSInteger)row {
    if ([self isKindOfClass:[NSTableView class]]) {
        NSTableView *tableView = (NSTableView *)self;
        if (column < 0 || row < 0 || column >= [tableView numberOfColumns] ||
            row >= [tableView numberOfRows]) {
            return nil;
        }
        return [tableView viewAtColumn:column row:row makeIfNecessary:NO];
    }
    return nil;
}

static NSString *EdenAccessibilityTextForView(NSView *view) {
    id value = [view accessibilityValue];
    if (![value isKindOfClass:[NSString class]] &&
        ![value isKindOfClass:[NSAttributedString class]]) {
        value = [view accessibilityAttributeValue:NSAccessibilityValueAttribute];
    }
    if ([value isKindOfClass:[NSAttributedString class]]) {
        return [(NSAttributedString *)value string];
    }
    return [value isKindOfClass:[NSString class]] ? (NSString *)value : nil;
}

static NSRange EdenAccessibilityClampedRange(NSString *string, NSRange range) {
    NSUInteger length = [string length];
    if (range.location == NSNotFound || range.location > length) {
        return NSMakeRange(length, 0);
    }
    if (range.length > length - range.location) {
        range.length = length - range.location;
    }
    return range;
}

- (NSAttributedString *)accessibilityAttributedStringForRange:(NSRange)range {
    NSString *substring = [self accessibilityStringForRange:range];
    return substring ? [[[NSAttributedString alloc] initWithString:substring] autorelease] : nil;
}

- (NSRange)accessibilityRangeForLine:(NSInteger)line {
    NSString *string = EdenAccessibilityTextForView(self);
    if (string == nil || line < 0) {
        return NSMakeRange(0, 0);
    }
    NSUInteger length = [string length];
    NSUInteger start = 0;
    NSInteger currentLine = 0;
    for (NSUInteger i = 0; i < length; i++) {
        if (currentLine == line) {
            start = i;
            NSUInteger end = i;
            while (end < length && [string characterAtIndex:end] != '\n') {
                end++;
            }
            return NSMakeRange(start, end - start);
        }
        if ([string characterAtIndex:i] == '\n') {
            currentLine++;
        }
    }
    if (currentLine == line) {
        return NSMakeRange(length, 0);
    }
    return NSMakeRange(length, 0);
}

- (NSString *)accessibilityStringForRange:(NSRange)range {
    NSString *string = EdenAccessibilityTextForView(self);
    if (string == nil) {
        return nil;
    }
    range = EdenAccessibilityClampedRange(string, range);
    return [string substringWithRange:range];
}

- (NSRange)accessibilityRangeForPosition:(NSPoint)arg0 {
    (void)arg0;
    return NSMakeRange(0, 0);
}

- (NSRange)accessibilityRangeForIndex:(NSInteger)arg0 {
    (void)arg0;
    return NSMakeRange(0, 0);
}

- (NSRect)accessibilityFrameForRange:(NSRange)arg0 {
    (void)arg0;
    return [self accessibilityFrame];
}

- (NSData *)accessibilityRTFForRange:(NSRange)range {
    NSAttributedString *text = [self accessibilityAttributedStringForRange:range];
    if (text == nil) {
        return nil;
    }
    return [text RTFFromRange:NSMakeRange(0, [text length]) documentAttributes:nil];
}

- (NSRange)accessibilityStyleRangeForIndex:(NSInteger)arg0 {
    (void)arg0;
    return NSMakeRange(0, 0);
}

- (NSInteger)accessibilityLineForIndex:(NSInteger)index {
    NSString *string = EdenAccessibilityTextForView(self);
    if (string == nil || index < 0) {
        return 0;
    }
    NSUInteger length = [string length];
    NSUInteger clamped = (NSUInteger)index < length ? (NSUInteger)index : length;
    NSInteger line = 0;
    for (NSUInteger i = 0; i < clamped; i++) {
        if ([string characterAtIndex:i] == '\n') {
            line++;
        }
    }
    return line;
}

- (BOOL)accessibilityPerformCancel {
    return NO;
}

- (BOOL)accessibilityPerformConfirm {
    return NO;
}

- (BOOL)accessibilityPerformDecrement {
    return NO;
}

- (BOOL)accessibilityPerformDelete {
    return NO;
}

- (BOOL)accessibilityPerformIncrement {
    return NO;
}

- (BOOL)accessibilityPerformPick {
    return NO;
}

- (BOOL)accessibilityPerformPress {
    return NO;
}

- (BOOL)accessibilityPerformRaise {
    return NO;
}

- (BOOL)accessibilityPerformShowAlternateUI {
    return NO;
}

- (BOOL)accessibilityPerformShowDefaultUI {
    return NO;
}

- (BOOL)accessibilityPerformShowMenu {
    return NO;
}

- (BOOL)isAccessibilitySelectorAllowed:(SEL)selector {
    return selector != NULL && [self respondsToSelector:selector];
}


@end

// --- NSControl ---
@implementation NSControl (NSAccessibility)

- (NSArray *)accessibilityAttributeNames {
    NSMutableArray *a = [NSMutableArray arrayWithArray:[super accessibilityAttributeNames]];
    [a addObject:NSAccessibilityValueAttribute];
    return a;
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityEnabledAttribute]) {
        return [NSNumber numberWithBool:[self isEnabled]];
    }
    if ([attribute isEqualToString:NSAccessibilityValueAttribute]) {
        return [self objectValue];
    }
    return [super accessibilityAttributeValue:attribute];
}

@end

// --- NSButton ---
@implementation NSButton (NSAccessibility)

- (NSArray *)accessibilityAttributeNames {
    NSMutableArray *a = [NSMutableArray arrayWithArray:[super accessibilityAttributeNames]];
    [a addObject:NSAccessibilityTitleAttribute];
    return a;
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityButtonRole;
    }
    if ([attribute isEqualToString:NSAccessibilityTitleAttribute]) {
        NSString *t = [self title];
        return t ? t : @"";
    }
    if ([attribute isEqualToString:NSAccessibilityValueAttribute]) {
        return [NSNumber numberWithInteger:[self state]];
    }
    return [super accessibilityAttributeValue:attribute];
}

- (NSArray *)accessibilityActionNames {
    return [NSArray arrayWithObject:NSAccessibilityPressAction];
}

- (void)accessibilityPerformAction:(NSString *)action {
    if ([action isEqualToString:NSAccessibilityPressAction]) {
        [self performClick:nil];
        NSAccessibilityPostNotification(self, NSAccessibilityValueChangedNotification);
    }
}

@end

// --- NSTextField ---
@implementation NSTextField (NSAccessibility)

- (NSArray *)accessibilityAttributeNames {
    NSMutableArray *a = [NSMutableArray arrayWithArray:[super accessibilityAttributeNames]];
    [a addObject:NSAccessibilityNumberOfCharactersAttribute];
    return a;
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return [self isEditable] ? NSAccessibilityTextFieldRole : NSAccessibilityStaticTextRole;
    }
    if ([attribute isEqualToString:NSAccessibilityValueAttribute]) {
        NSString *s = [self stringValue];
        return s ? s : @"";
    }
    if ([attribute isEqualToString:NSAccessibilityNumberOfCharactersAttribute]) {
        NSString *s = [self stringValue];
        return [NSNumber numberWithUnsignedInteger:s ? [s length] : 0];
    }
    return [super accessibilityAttributeValue:attribute];
}

- (BOOL)accessibilityIsAttributeSettable:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityValueAttribute]) {
        return [self isEditable];
    }
    return [super accessibilityIsAttributeSettable:attribute];
}

- (void)accessibilitySetValue:(id)value forAttribute:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityValueAttribute] && [value isKindOfClass:[NSString class]]) {
        [self setStringValue:(NSString *)value];
        NSAccessibilityPostNotification(self, NSAccessibilityValueChangedNotification);
        return;
    }
    [super accessibilitySetValue:value forAttribute:attribute];
}

@end

// --- NSTextView ---
@implementation NSTextView (NSAccessibility)

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityTextAreaRole;
    }
    if ([attribute isEqualToString:NSAccessibilityValueAttribute]) {
        NSString *s = [self string];
        return s ? s : @"";
    }
    if ([attribute isEqualToString:NSAccessibilityNumberOfCharactersAttribute]) {
        NSString *s = [self string];
        return [NSNumber numberWithUnsignedInteger:s ? [s length] : 0];
    }
    return [super accessibilityAttributeValue:attribute];
}

- (BOOL)accessibilityIsAttributeSettable:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityValueAttribute]) {
        return [self isEditable];
    }
    return [super accessibilityIsAttributeSettable:attribute];
}

- (void)accessibilitySetValue:(id)value forAttribute:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityValueAttribute] && [value isKindOfClass:[NSString class]]) {
        [self setString:(NSString *)value];
        NSAccessibilityPostNotification(self, NSAccessibilityValueChangedNotification);
        return;
    }
    [super accessibilitySetValue:value forAttribute:attribute];
}

@end

// --- NSSlider ---
@implementation NSSlider (NSAccessibility)

- (NSArray *)accessibilityAttributeNames {
    NSMutableArray *a = [NSMutableArray arrayWithArray:[super accessibilityAttributeNames]];
    [a addObject:NSAccessibilityMinValueAttribute];
    [a addObject:NSAccessibilityMaxValueAttribute];
    return a;
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilitySliderRole;
    }
    if ([attribute isEqualToString:NSAccessibilityValueAttribute]) {
        return [NSNumber numberWithDouble:[self doubleValue]];
    }
    if ([attribute isEqualToString:NSAccessibilityMinValueAttribute]) {
        return [NSNumber numberWithDouble:[self minValue]];
    }
    if ([attribute isEqualToString:NSAccessibilityMaxValueAttribute]) {
        return [NSNumber numberWithDouble:[self maxValue]];
    }
    return [super accessibilityAttributeValue:attribute];
}

- (BOOL)accessibilityIsAttributeSettable:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityValueAttribute]) return YES;
    return [super accessibilityIsAttributeSettable:attribute];
}

- (void)accessibilitySetValue:(id)value forAttribute:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityValueAttribute] && [value respondsToSelector:@selector(doubleValue)]) {
        [self setDoubleValue:[value doubleValue]];
        NSAccessibilityPostNotification(self, NSAccessibilityValueChangedNotification);
        return;
    }
    [super accessibilitySetValue:value forAttribute:attribute];
}

@end

// --- NSTableView ---
@implementation NSTableView (NSAccessibility)

- (NSArray *)accessibilityAttributeNames {
    NSMutableArray *a = [NSMutableArray arrayWithArray:[super accessibilityAttributeNames]];
    [a addObject:NSAccessibilityRowCountAttribute];
    [a addObject:NSAccessibilityColumnCountAttribute];
    return a;
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityTableRole;
    }
    if ([attribute isEqualToString:NSAccessibilityRowCountAttribute]) {
        return [NSNumber numberWithInteger:[self numberOfRows]];
    }
    if ([attribute isEqualToString:NSAccessibilityColumnCountAttribute]) {
        return [NSNumber numberWithInteger:[self numberOfColumns]];
    }
    return [super accessibilityAttributeValue:attribute];
}

@end

// --- NSScrollView ---
@implementation NSScrollView (NSAccessibility)

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityScrollAreaRole;
    }
    return [super accessibilityAttributeValue:attribute];
}

@end

// --- NSMenu ---
@implementation NSMenu (NSAccessibility)

- (NSArray *)accessibilityAttributeNames {
    return [NSArray arrayWithObjects:
            NSAccessibilityRoleAttribute,
            NSAccessibilityRoleDescriptionAttribute,
            NSAccessibilityTitleAttribute,
            NSAccessibilityChildrenAttribute,
            nil];
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityMenuRole;
    }
    if ([attribute isEqualToString:NSAccessibilityTitleAttribute]) {
        NSString *t = [self title];
        return t ? t : @"";
    }
    if ([attribute isEqualToString:NSAccessibilityChildrenAttribute]) {
        NSArray *items = [self itemArray];
        return items ? items : [NSArray array];
    }
    return [super accessibilityAttributeValue:attribute];
}

@end

// --- NSMenuItem ---
@implementation NSMenuItem (NSAccessibility)

- (NSArray *)accessibilityAttributeNames {
    return [NSArray arrayWithObjects:
            NSAccessibilityRoleAttribute,
            NSAccessibilityRoleDescriptionAttribute,
            NSAccessibilityTitleAttribute,
            NSAccessibilityEnabledAttribute,
            nil];
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityMenuItemRole;
    }
    if ([attribute isEqualToString:NSAccessibilityTitleAttribute]) {
        NSString *t = [self title];
        return t ? t : @"";
    }
    if ([attribute isEqualToString:NSAccessibilityEnabledAttribute]) {
        return [NSNumber numberWithBool:[self isEnabled]];
    }
    return [super accessibilityAttributeValue:attribute];
}

- (NSArray *)accessibilityActionNames {
    return [NSArray arrayWithObject:NSAccessibilityPressAction];
}

- (void)accessibilityPerformAction:(NSString *)action {
    if ([action isEqualToString:NSAccessibilityPressAction]) {
        if ([self target] && [self action]) {
            [[self target] performSelector:[self action] withObject:self];
        }
    }
}

@end
