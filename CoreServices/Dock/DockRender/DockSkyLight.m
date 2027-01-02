/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockSkyLight.m -- SkyLightBridge: the single point of contact with
 * SkyLight, the CARenderServer maintenance port and notify(3).
 *
 * All maintenance RPCs mirror the wire protocol documented in
 * CARenderProto.h: a SEND with a reply port, a 2.5 s receive timeout and a
 * reply buffer sized for the Mach trailer.
 */

#import "DockSkyLight.h"
#import <servers/bootstrap.h>
#import <dispatch/dispatch.h>
#import <mach/mach.h>
#import <pthread.h>
#import <notify.h>
#import <dlfcn.h>

@implementation DockDisplayInfo

- (double)widthPt {
    return self.scale > 0 ? self.pixelWidth / self.scale : self.pixelWidth;
}

- (double)heightPt {
    return self.scale > 0 ? self.pixelHeight / self.scale : self.pixelHeight;
}

@end

/* ---- CARenderServer maintenance port (lazily bound, re-looked-up on failure) ---- */

static pthread_mutex_t g_carender_lock = PTHREAD_MUTEX_INITIALIZER;
static mach_port_t g_carender_port = MACH_PORT_NULL;

static mach_port_t dock_carender_lookup_locked(void) {
    if (g_carender_port == MACH_PORT_NULL) {
        mach_port_t p = MACH_PORT_NULL;
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &p) == KERN_SUCCESS &&
            p != MACH_PORT_NULL) {
            g_carender_port = p;
        }
    }
    return g_carender_port;
}

static mach_port_t dock_carender_port(void) {
    pthread_mutex_lock(&g_carender_lock);
    mach_port_t p = dock_carender_lookup_locked();
    pthread_mutex_unlock(&g_carender_lock);
    return p;
}

static void dock_carender_drop_port(mach_port_t dead) {
    if (dead == MACH_PORT_NULL) {
        return;
    }
    pthread_mutex_lock(&g_carender_lock);
    if (g_carender_port == dead) {
        g_carender_port = MACH_PORT_NULL;
    }
    pthread_mutex_unlock(&g_carender_lock);
    mach_port_deallocate(mach_task_self(), dead);
}

static int dock_rpc_send(mach_port_t port, mach_msg_header_t *hdr, mach_msg_size_t size) {
    return mach_msg(hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT, size, 0, MACH_PORT_NULL, 2500,
                    MACH_PORT_NULL);
}

@implementation DockSkyLight

+ (CGSConnectionID)connection {
    return SLSMainConnectionID();
}

+ (NSArray<DockDisplayInfo *> *)displays {
    unsigned int mainID = SLMainDisplayID();
    if (mainID == 0) {
        return @[];
    }
    CGRect bounds = CGRectZero;
    if (SLSGetDisplayBounds(mainID, &bounds) != kSLSErrorSuccess ||
        bounds.size.width <= 0.0 || bounds.size.height <= 0.0) {
        bounds = SLDisplayBounds(mainID);
    }
    double scale = 1.0;
    if (SLSGetDisplayBackingScaleFactor(mainID, &scale) != kSLSErrorSuccess || scale < 1.0) {
        scale = 1.0;
    }
    unsigned int menuBar = 30;
    (void)SLSGetDisplayMenubarHeight(mainID, &menuBar);
    if (menuBar == 0) {
        menuBar = 30;
    }
    DockDisplayInfo *info = [[DockDisplayInfo alloc] init];
    info.displayID = mainID;
    info.originXPx = bounds.origin.x;
    info.originYPx = bounds.origin.y;
    info.pixelWidth = bounds.size.width;
    info.pixelHeight = bounds.size.height;
    info.scale = scale;
    info.menuBarHeightPx = (double)menuBar * scale;
    info.isMain = YES;
    return @[ info ];
}

+ (DockDisplayInfo *)mainDisplayInfo {
    NSArray<DockDisplayInfo *> *all = [self displays];
    for (DockDisplayInfo *d in all) {
        if (d.isMain) {
            return d;
        }
    }
    return all.firstObject;
}

+ (CGSWindowID)createFixedWindowWithFramePx:(CGRect)framePx
                                      level:(int)level
                                      title:(NSString *)title {
    CGSConnectionID cid = [self connection];
    if (cid == 0 || framePx.size.width <= 0.0 || framePx.size.height <= 0.0) {
        return 0;
    }
    CGRect shape = CGRectMake(0.0, 0.0, framePx.size.width, framePx.size.height);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&shape, &rgn) != kSLSErrorSuccess || rgn == NULL) {
        return 0;
    }
    CGSWindowID wid = 0;
    int rc = SLSNewWindow(cid, 2, (float)framePx.origin.x, (float)framePx.origin.y, rgn, &wid);
    SLSReleaseRegion(rgn);
    if (rc != kSLSErrorSuccess || wid == 0) {
        return 0;
    }
    (void)SLSSetWindowLevel(cid, wid, level);
    (void)SLSSetWindowOpacity(cid, wid, false);
    /*
     * The window exists only as the fixed full-display anchor for the remote
     * CAContext and as the owner of the reserved dock strip.  All pointer and
     * button input is read directly from the IOHID monitor stream, so the
     * window itself is click-through: apps keep receiving events everywhere,
     * including the strip (where the reserved rect keeps normal windows out).
     */
    (void)SLSSetWindowIgnoresMouseEvents(cid, wid, true);
    (void)SLSSetWindowResolution(cid, wid, 1.0);
    (void)title;
    return wid;
}

+ (void)orderWindow:(CGSWindowID)wid front:(BOOL)front {
    CGSConnectionID cid = [self connection];
    if (cid == 0 || wid == 0) {
        return;
    }
    (void)SLSOrderWindow(cid, wid, front ? kCGSOrderAbove : kCGSOrderOut, 0);
}

+ (void)setWindowResolution:(CGSWindowID)wid scale:(double)scale {
    CGSConnectionID cid = [self connection];
    if (cid == 0 || wid == 0) {
        return;
    }
    (void)SLSSetWindowResolution(cid, wid, scale);
}

+ (void)setWindowFramePx:(CGRect)framePx forWindow:(CGSWindowID)wid {
    CGSConnectionID cid = [self connection];
    if (cid == 0 || wid == 0 || framePx.size.width < 1.0 || framePx.size.height < 1.0) {
        return;
    }
    CGPoint origin = CGPointMake(framePx.origin.x, framePx.origin.y);
    (void)SLSMoveWindow(cid, wid, &origin);
    CGRect shape = CGRectMake(0.0, 0.0, framePx.size.width, framePx.size.height);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&shape, &rgn) == kSLSErrorSuccess && rgn != NULL) {
        (void)SLSSetWindowShape(cid, wid, 0.0f, 0.0f, rgn);
        SLSReleaseRegion(rgn);
    }
}

+ (void)setWindowBackdrop:(CGSWindowID)wid
                 material:(int32_t)material
               appearance:(int32_t)appearance
               blurRadius:(float)blurRadius
             cornerRadius:(float)cornerRadius
              tintOpacity:(float)tintOpacity {
    CGSConnectionID cid = [self connection];
    if (cid == 0 || wid == 0) {
        return;
    }
    typedef int (*fn_set_backdrop)(CGSConnectionID, CGSWindowID, int32_t, int32_t, float, float,
                                   float);
    static fn_set_backdrop p_fn = NULL;
    static int resolved = 0;
    if (!resolved) {
        resolved = 1;
        p_fn = (fn_set_backdrop)dlsym(RTLD_DEFAULT, "SLSSetWindowBackdrop");
    }
    if (p_fn != NULL) {
        (void)p_fn(cid, wid, material, appearance, blurRadius, cornerRadius, tintOpacity);
    }
}

+ (void)releaseWindow:(CGSWindowID)wid {
    CGSConnectionID cid = [self connection];
    if (cid == 0 || wid == 0) {
        return;
    }
    (void)SLSOrderWindow(cid, wid, kCGSOrderOut, 0);
    (void)SLSReleaseWindow(cid, wid);
}

+ (int)setDockRect:(CGRect)rectPx orientation:(int32_t)orientation reason:(int32_t)reason {
    CGSConnectionID cid = [self connection];
    if (cid == 0) {
        return kSLSErrorFailure;
    }
    typedef int (*fn_set_dock_rect_orient)(CGSConnectionID, CGRect, int, int);
    static fn_set_dock_rect_orient p_orient = NULL;
    static int resolved = 0;
    if (!resolved) {
        resolved = 1;
        p_orient = (fn_set_dock_rect_orient)dlsym(RTLD_DEFAULT, "SLSSetDockRectWithOrientation");
    }
    if (p_orient != NULL) {
        return p_orient(cid, rectPx, orientation, reason);
    }
    return SLSSetDockRect(cid, rectPx);
}

/* ---- CARenderServer maintenance channel ---- */

+ (mach_port_t)renderServerPort {
    return dock_carender_port();
}

+ (int)copyWindowList:(ca_msg_win_list_rep_t *)outRep flags:(uint32_t)flags {
    if (outRep == NULL) {
        return -1;
    }
    mach_port_t carender = dock_carender_port();
    if (carender == MACH_PORT_NULL) {
        return -1;
    }
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
        return -1;
    }
    ca_msg_win_list_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_LIST;
    req.flags = flags;

    int rc = -1;
    kern_return_t skr = dock_rpc_send(carender, &req.header, sizeof(req));
    if (skr == KERN_SUCCESS) {
        struct {
            ca_msg_win_list_rep_t rep;
            mach_msg_trailer_t trailer;
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        kern_return_t rkr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
                                     sizeof(rbuf), reply, 2500, MACH_PORT_NULL);
        if (rkr == KERN_SUCCESS && rbuf.rep.header.msgh_id == CA_MSG_WIN_LIST + 100 &&
            rbuf.rep.status == 0) {
            *outRep = rbuf.rep;
            rc = 0;
        } else if (rkr != MACH_RCV_TIMED_OUT) {
            dock_carender_drop_port(carender);
        }
    } else if (skr != MACH_SEND_TIMED_OUT) {
        dock_carender_drop_port(carender);
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

+ (int)desktopQuery:(ca_msg_desktop_ctrl_rep_t *)outRep {
    if (outRep == NULL) {
        return -1;
    }
    mach_port_t carender = dock_carender_port();
    if (carender == MACH_PORT_NULL) {
        return -1;
    }
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
        return -1;
    }
    union {
        ca_msg_desktop_ctrl_req_t req;
        ca_msg_desktop_ctrl_rep_t rep;
        uint8_t pad[sizeof(ca_msg_desktop_ctrl_rep_t) + 64];
    } u;
    memset(&u, 0, sizeof(u));
    u.req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    u.req.header.msgh_size = sizeof(u.req);
    u.req.header.msgh_remote_port = carender;
    u.req.header.msgh_local_port = reply;
    u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    u.req.action = CA_DESKTOP_ACT_QUERY;

    kern_return_t kr = mach_msg(&u.req.header,
                                MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                                sizeof(u.req), sizeof(u), reply, 1000, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);
    if (kr != KERN_SUCCESS || u.rep.status != 0) {
        if (kr != MACH_SEND_TIMED_OUT && kr != MACH_RCV_TIMED_OUT) {
            dock_carender_drop_port(carender);
        }
        return -1;
    }
    *outRep = u.rep;
    return 0;
}

+ (int)activateWindow:(uint32_t)wid unminimize:(BOOL)unminimize title:(const char *)title {
    mach_port_t carender = dock_carender_port();
    if (carender == MACH_PORT_NULL) {
        return -1;
    }
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
        return -1;
    }
    ca_msg_win_activate_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_ACTIVATE;
    req.wid = wid;
    req.unminimize = unminimize ? 1u : 0u;
    if (title != NULL) {
        strlcpy(req.title, title, sizeof(req.title));
    }
    int rc = -1;
    kern_return_t skr = dock_rpc_send(carender, &req.header, sizeof(req));
    if (skr == KERN_SUCCESS) {
        union {
            ca_msg_win_activate_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     2500, MACH_PORT_NULL) == KERN_SUCCESS) {
            rc = rbuf.rep.status;
        }
    } else if (skr != MACH_SEND_TIMED_OUT) {
        dock_carender_drop_port(carender);
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

+ (int)setCursorShape:(uint32_t)shape {
    CGSConnectionID cid = [self connection];
    if (cid == 0) {
        return kSLSErrorFailure;
    }
    /* SkyLight's dock cursor override: 0 = arrow, 1 = horizontal resize,
     * 2 = vertical resize (resolved dynamically when SkyLight exports it). */
    typedef int (*fn_set_cursor_override)(CGSConnectionID, int);
    static fn_set_cursor_override p_cursor = NULL;
    static int resolved = 0;
    if (!resolved) {
        resolved = 1;
        p_cursor = (fn_set_cursor_override)dlsym(RTLD_DEFAULT, "SLSSetDockCursorOverride");
    }
    if (p_cursor != NULL) {
        return p_cursor(cid, (int)shape);
    }
    return kSLSErrorSuccess;
}

+ (uint32_t)postReopenNotificationForPid:(int32_t)pid {
    if (pid <= 0) {
        return (uint32_t)NOTIFY_STATUS_INVALID_REQUEST;
    }
    char topic[96];
    snprintf(topic, sizeof(topic), "org.edenos.appkit.reopenApplication.%d", (int)pid);
    return (uint32_t)notify_post(topic);
}

+ (NSString *)windowListChangedTopic {
    return @(CA_WINDOW_LIST_NOTIFY_NAME);
}

+ (NSString *)displayGeometryChangedTopic {
    return @(CA_DISPLAY_GEOMETRY_NOTIFY_NAME);
}

+ (NSString *)shieldStateChangedTopic {
    return @(CA_SHIELD_STATE_NOTIFY_NAME);
}

@end
