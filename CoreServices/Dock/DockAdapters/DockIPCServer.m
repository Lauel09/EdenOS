/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockIPCServer.m -- com.apple.dock.server Mach service.
 *
 * Wire-compatible with DockIPC.h (the header AppKit's NSDockTile compiles
 * against): DOCK_MSG_SET_BADGE and DOCK_MSG_QUERY.  The service port is
 * checked in / registered at start, a detached thread receives messages, and
 * badge table updates are published to the main queue through
 * onBadgesChanged.  Badge lookup is thread-safe for DockCore.
 */

#import "DockIPCServer.h"
#import "DockIPC.h"
#import <servers/bootstrap.h>
#import <pthread.h>
#import <string.h>
#import <strings.h>

@implementation DockIPCTileSnapshot
- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _name = @"";
        _badge = @"";
    }
    return self;
}
@end

@implementation DockIPCSnapshot
- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _tiles = [[NSArray alloc] init];
    }
    return self;
}
@end

/* ---- Thread-safe badge table --------------------------------------------- */

#define DOCK_IPC_MAX_BADGES 48

typedef struct dock_ipc_badge_slot {
    int used;
    char key[96];
    char badge[DOCK_BADGE_MAX];
} dock_ipc_badge_slot_t;

static pthread_mutex_t g_dock_ipc_lock = PTHREAD_MUTEX_INITIALIZER;
static dock_ipc_badge_slot_t g_dock_ipc_badges[DOCK_IPC_MAX_BADGES];

static void dock_ipc_badge_store_locked(const char *key, const char *badge) {
    if (key == NULL || key[0] == '\0') {
        return;
    }
    int freeSlot = -1;
    for (int i = 0; i < DOCK_IPC_MAX_BADGES; i++) {
        if (g_dock_ipc_badges[i].used && strcasecmp(g_dock_ipc_badges[i].key, key) == 0) {
            strlcpy(g_dock_ipc_badges[i].badge, badge != NULL ? badge : "",
                    sizeof(g_dock_ipc_badges[i].badge));
            if (g_dock_ipc_badges[i].badge[0] == '\0') {
                g_dock_ipc_badges[i].used = 0; /* empty badge clears the entry */
            }
            return;
        }
        if (!g_dock_ipc_badges[i].used && freeSlot < 0) {
            freeSlot = i;
        }
    }
    if (freeSlot < 0 || badge == NULL || badge[0] == '\0') {
        return;
    }
    g_dock_ipc_badges[freeSlot].used = 1;
    strlcpy(g_dock_ipc_badges[freeSlot].key, key, sizeof(g_dock_ipc_badges[freeSlot].key));
    strlcpy(g_dock_ipc_badges[freeSlot].badge, badge, sizeof(g_dock_ipc_badges[freeSlot].badge));
}

static BOOL dock_ipc_badge_lookup_locked(const char *key, char *out, size_t outSize) {
    if (key == NULL || key[0] == '\0') {
        return NO;
    }
    for (int i = 0; i < DOCK_IPC_MAX_BADGES; i++) {
        if (g_dock_ipc_badges[i].used && strcasecmp(g_dock_ipc_badges[i].key, key) == 0) {
            strlcpy(out, g_dock_ipc_badges[i].badge, outSize);
            return out[0] != '\0';
        }
    }
    return NO;
}

/* ---- IPC thread ---------------------------------------------------------- */

@interface DockIPCServer () {
    mach_port_t _servicePort;
    volatile int _stop;
    pthread_t _thread;
    BOOL _running;
}
- (void)runIPCLoop;
@end

static void *dock_ipc_thread_main(void *arg) {
    DockIPCServer *server = (__bridge DockIPCServer *)arg;
    [server runIPCLoop];
    /* Balance the +1 from (__bridge_retained void *)self in -start. */
    DockIPCServer *releaseMe = (__bridge_transfer DockIPCServer *)arg;
    (void)releaseMe;
    return NULL;
}

static void dock_ipc_send_reply(mach_port_t remotePort, mach_msg_id_t replyId, void *body,
                                mach_msg_size_t size) {
    mach_msg_header_t *h = (mach_msg_header_t *)body;
    h->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    h->msgh_size = size;
    h->msgh_remote_port = remotePort;
    h->msgh_local_port = MACH_PORT_NULL;
    h->msgh_id = replyId;
    (void)mach_msg(h, MACH_SEND_MSG, size, 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE,
                   MACH_PORT_NULL);
}

@implementation DockIPCServer

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _servicePort = MACH_PORT_NULL;
        _stop = 0;
        _running = NO;
    }
    return self;
}

- (BOOL)start {
    if (_running) {
        return YES;
    }
    mach_port_t svc = MACH_PORT_NULL;
    if (bootstrap_check_in(bootstrap_port, EDEN_DOCK_SERVICE_NAME, &svc) != KERN_SUCCESS) {
        svc = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &svc) == KERN_SUCCESS) {
            (void)mach_port_insert_right(mach_task_self(), svc, svc, MACH_MSG_TYPE_MAKE_SEND);
            (void)bootstrap_register(bootstrap_port, EDEN_DOCK_SERVICE_NAME, svc);
        } else {
            svc = MACH_PORT_NULL;
        }
    }
    if (svc == MACH_PORT_NULL) {
        return NO;
    }
    _servicePort = svc;
    _stop = 0;
    /* The thread owns the +1 reference until it exits. */
    if (pthread_create(&_thread, NULL, dock_ipc_thread_main,
                       (__bridge_retained void *)self) != 0) {
        mach_port_destroy(mach_task_self(), _servicePort);
        _servicePort = MACH_PORT_NULL;
        return NO;
    }
    _running = YES;
    return YES;
}

- (void)stop {
    if (!_running) {
        return;
    }
    _stop = 1;
    pthread_join(_thread, NULL);
    _running = NO;
    if (_servicePort != MACH_PORT_NULL) {
        mach_port_destroy(mach_task_self(), _servicePort);
        _servicePort = MACH_PORT_NULL;
    }
}

- (void)runIPCLoop {
    unsigned char buf[1024];
    while (!_stop) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, sizeof(buf));
        kern_return_t kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(buf),
                                    _servicePort, 250 /* ms */, MACH_PORT_NULL);
        if (kr == MACH_RCV_TIMED_OUT) {
            continue;
        }
        if (kr != KERN_SUCCESS) {
            break;
        }
        if (_stop) {
            break;
        }
        if (h->msgh_id == DOCK_MSG_SET_BADGE && h->msgh_size >= sizeof(dock_msg_set_badge_req_t)) {
            [self handleSetBadge:(dock_msg_set_badge_req_t *)buf];
        } else if (h->msgh_id == DOCK_MSG_QUERY && h->msgh_size >= sizeof(dock_msg_query_req_t)) {
            [self handleQuery:(dock_msg_query_req_t *)buf];
        }
    }
}

- (uint32_t)tileCountFromSnapshot {
    DockIPCSnapshot *snap = nil;
    if (self.snapshotProvider != nil) {
        snap = self.snapshotProvider();
    }
    return snap != nil ? (uint32_t)[snap.tiles count] : 0;
}

- (void)handleSetBadge:(dock_msg_set_badge_req_t *)req {
    char bid[DOCK_NAME_MAX];
    char name[DOCK_NAME_MAX];
    char badge[DOCK_BADGE_MAX];
    strlcpy(bid, req->bundle_id, sizeof(bid));
    strlcpy(name, req->app_name, sizeof(name));
    strlcpy(badge, req->badge, sizeof(badge));

    pthread_mutex_lock(&g_dock_ipc_lock);
    if (bid[0] != '\0') {
        dock_ipc_badge_store_locked(bid, badge);
        if (name[0] != '\0' && strcasecmp(bid, name) != 0) {
            dock_ipc_badge_store_locked(name, badge);
        }
    } else if (name[0] != '\0') {
        dock_ipc_badge_store_locked(name, badge);
    }
    pthread_mutex_unlock(&g_dock_ipc_lock);

    uint32_t tileCount = [self tileCountFromSnapshot];

    dock_msg_set_badge_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.status = 0;
    rep.tile_count = tileCount;
    dock_ipc_send_reply(req->header.msgh_remote_port, DOCK_MSG_SET_BADGE + 100, &rep,
                        sizeof(rep));

    NSDictionary<NSString *, NSString *> *table = [self allBadges];
    dispatch_async(dispatch_get_main_queue(), ^{
        if (self.onBadgesChanged != nil) {
            self.onBadgesChanged(table);
        }
    });
}

- (void)handleQuery:(dock_msg_query_req_t *)req {
    DockIPCSnapshot *snap = nil;
    if (self.snapshotProvider != nil) {
        snap = self.snapshotProvider();
    }
    dock_msg_query_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.status = 0;
    if (snap != nil) {
        rep.dock_x = snap.dockX;
        rep.dock_y = snap.dockY;
        rep.dock_w = snap.dockW;
        rep.dock_h = snap.dockH;
        NSUInteger n = [snap.tiles count];
        if (n > 16) {
            n = 16;
        }
        uint32_t outN = 0;
        for (NSUInteger i = 0; i < n; i++) {
            DockIPCTileSnapshot *t = [snap.tiles objectAtIndex:i];
            if (t.running) {
                rep.running_count++;
            }
            if (t.minimized) {
                rep.minimized_count++;
            }
            rep.tile_centers_x[outN] = t.centerXPx;
            const char *nm = [t.name UTF8String];
            const char *bd = [t.badge UTF8String];
            if (nm != NULL) {
                strlcpy(rep.tile_names[outN], nm, sizeof(rep.tile_names[outN]));
            }
            if (bd != NULL) {
                strlcpy(rep.tile_badges[outN], bd, sizeof(rep.tile_badges[outN]));
            }
            outN++;
        }
        rep.tile_count = outN;
    }
    dock_ipc_send_reply(req->header.msgh_remote_port, DOCK_MSG_QUERY + 100, &rep, sizeof(rep));
}

/* ---- Thread-safe lookup for DockCore ------------------------------------- */

- (NSString *)badgeForBundleIdentifier:(NSString *)bundleIdentifier name:(NSString *)name {
    char out[DOCK_BADGE_MAX];
    BOOL found = NO;
    pthread_mutex_lock(&g_dock_ipc_lock);
    if (bundleIdentifier.length > 0) {
        found = dock_ipc_badge_lookup_locked([bundleIdentifier UTF8String], out, sizeof(out));
    }
    if (!found && name.length > 0) {
        found = dock_ipc_badge_lookup_locked([name UTF8String], out, sizeof(out));
    }
    pthread_mutex_unlock(&g_dock_ipc_lock);
    if (!found) {
        return nil;
    }
    return [NSString stringWithUTF8String:out];
}

- (NSDictionary<NSString *, NSString *> *)allBadges {
    NSMutableDictionary<NSString *, NSString *> *dict = [NSMutableDictionary dictionary];
    pthread_mutex_lock(&g_dock_ipc_lock);
    for (int i = 0; i < DOCK_IPC_MAX_BADGES; i++) {
        if (!g_dock_ipc_badges[i].used || g_dock_ipc_badges[i].badge[0] == '\0') {
            continue;
        }
        NSString *key = [NSString stringWithUTF8String:g_dock_ipc_badges[i].key];
        NSString *value = [NSString stringWithUTF8String:g_dock_ipc_badges[i].badge];
        if (key != nil && value != nil) {
            [dict setObject:value forKey:key];
        }
    }
    pthread_mutex_unlock(&g_dock_ipc_lock);
    return dict;
}

@end
