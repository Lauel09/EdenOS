/* W7-display-window-probe -- display queries, window list/level and
 * event-port delivery differential probe (CANON Phase 4C).
 * Built once on the host against real SkyLight/CoreGraphics and run
 * unmodified in the guest against SkyLightServer; every W7CHK line must
 * match W7-display-window-probe.host.txt.  Only deterministic properties
 * are checked (invariants, booleans, error codes): display ids, geometries
 * and port names are machine-specific.  Facts: Docs/arm64/W7.md. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mach/mach.h>
#include <CoreGraphics/CoreGraphics.h>

typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;
typedef const void *CGSRegionRef;
typedef unsigned int CGDirectDisplayID;

extern CGSConnectionID SLSMainConnectionID(void);
extern int SLSNewConnection(int, CGSConnectionID *);
extern int SLSReleaseConnection(CGSConnectionID);
extern int SLSGetEventPort(CGSConnectionID, unsigned int *);
extern int SLSNewWindow(CGSConnectionID, int, float, float, CGSRegionRef,
                        CGSWindowID *);
extern int SLSOrderWindow(CGSConnectionID, CGSWindowID, int, CGSWindowID);
extern int SLSSetWindowEventMask(CGSConnectionID, CGSWindowID, int);
extern int SLSReleaseWindow(CGSConnectionID, CGSWindowID);
extern int SLSGetWindowLevel(CGSConnectionID, CGSWindowID, int *);
extern int SLSSetWindowLevel(CGSConnectionID, CGSWindowID, int);
extern int SLSGetWindowBounds(CGSConnectionID, CGSWindowID, void *);
extern int SLSGetWindowList(CGSConnectionID, CGSConnectionID, int,
                            CGSWindowID *, int *);
extern int SLSGetOnScreenWindowList(CGSConnectionID, CGSConnectionID, int,
                                    CGSWindowID *, int *);
extern int SLSGetActiveDisplayList(unsigned int, void *, unsigned int *);
extern int SLSGetOnlineDisplayList(unsigned int, void *, unsigned int *);
extern CGRect SLDisplayBounds(unsigned int);
extern size_t SLDisplayPixelsWide(unsigned int);
extern size_t SLDisplayPixelsHigh(unsigned int);
extern unsigned int SLMainDisplayID(void);
extern int SLDisplayIsMain(unsigned int);
extern int SLDisplayIsActive(unsigned int);
extern int CGSNewRegionWithRect(const CGRect *, CGSRegionRef *);

/* IOKit HID dispatch (SDK: IOHIDEvent.h / IOHIDEventSystemClientPrivate.h;
 * the host CLI SDK does not ship those headers, so declare the used subset). */
typedef struct __IOHIDEventSystemClient *IOHIDEventSystemClientRef;
typedef struct __IOHIDEvent *IOHIDEventRef;
extern IOHIDEventSystemClientRef IOHIDEventSystemClientCreateSimpleClient(CFAllocatorRef);
extern Boolean IOHIDEventSystemClientDispatchEvent(IOHIDEventSystemClientRef,
                                                  IOHIDEventRef);
extern IOHIDEventRef IOHIDEventCreateVendorDefinedEvent(CFAllocatorRef,
    unsigned long long, unsigned short, unsigned short, unsigned int,
    const unsigned char *, long, unsigned int);

static int g_fail;

static void chk(const char *name, long got, long want)
{
    printf("W7CHK %s %ld\n", name, got);
    if (got != want)
        g_fail++;
}

static long rights(mach_port_t p)
{
    mach_port_type_t t = 0;
    if (p == MACH_PORT_NULL ||
        mach_port_type(mach_task_self(), p, &t) != KERN_SUCCESS)
        return -1;
    return ((t & MACH_PORT_TYPE_RECEIVE) ? 1 : 0) |
           ((t & MACH_PORT_TYPE_SEND) ? 2 : 0);
}

static int list_has(CGSConnectionID cid, CGSConnectionID target,
                    CGSWindowID wid, int onscreen)
{
    CGSWindowID list[64];
    int n = 0;
    int rc = onscreen
        ? SLSGetOnScreenWindowList(cid, target, 64, list, &n)
        : SLSGetWindowList(cid, target, 64, list, &n);
    if (rc != 0)
        return -1;
    for (int i = 0; i < n; i++)
        if (list[i] == wid)
            return 1;
    return 0;
}

static int dict_number(CFDictionaryRef d, CFStringRef key, double *out)
{
    CFNumberRef n = d != NULL ? CFDictionaryGetValue(d, key) : NULL;
    return n != NULL && CFNumberGetValue(n, kCFNumberDoubleType, out);
}

static int display_list_has(CGDirectDisplayID did)
{
    CGDirectDisplayID list[8];
    unsigned int n = 0;
    int has = 0;
    if (SLSGetActiveDisplayList(8, list, &n) == 0)
        for (unsigned int i = 0; i < n; i++)
            if (list[i] == did)
                has = 1;
    return has;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    (void)argc;
    (void)argv;

    unsigned int main_did = SLMainDisplayID();
    chk("main-nonzero", main_did != 0, 1);
    chk("main-stable", SLMainDisplayID() == main_did, 1);
    CGRect b = SLDisplayBounds(main_did);
    chk("bounds-origin", b.origin.x == 0 && b.origin.y == 0, 1);
    chk("bounds-positive", b.size.width > 0 && b.size.height > 0, 1);
    chk("bounds-pixels",
        SLDisplayPixelsWide(main_did) == (size_t)b.size.width &&
        SLDisplayPixelsHigh(main_did) == (size_t)b.size.height, 1);
    unsigned int n = 0;
    chk("active-null-rc", SLSGetActiveDisplayList(0, NULL, &n), 0);
    chk("active-count", n >= 1, 1);
    chk("active-has-main", display_list_has(main_did), 1);
    unsigned int on = 0;
    chk("online-null-rc", SLSGetOnlineDisplayList(0, NULL, &on), 0);
    chk("online-count", on >= 1, 1);
    chk("is-main", SLDisplayIsMain(main_did) ? 1 : 0, 1);
    chk("is-active", SLDisplayIsActive(main_did) ? 1 : 0, 1);
    chk("level-normal", (long)CGWindowLevelForKey(kCGNormalWindowLevelKey), 0);
    chk("level-mainmenu",
        (long)CGWindowLevelForKey(kCGMainMenuWindowLevelKey), 24);
    chk("level-status",
        (long)CGWindowLevelForKey(kCGStatusWindowLevelKey), 25);

    CGSConnectionID m = SLSMainConnectionID();
    CGSConnectionID n2 = -1;
    chk("newconn-rc", SLSNewConnection(0, &n2), 0);
    CGRect r = CGRectMake(50, 60, 120, 90);
    CGSRegionRef reg = NULL;
    chk("region-rc", CGSNewRegionWithRect(&r, &reg), 0);
    CGSWindowID w = 0;
    chk("newwin-rc", SLSNewWindow(m, 5, 50, 60, reg, &w), 0);
    chk("newwin-wid", w != 0, 1);
    chk("list-has-created", list_has(m, m, w, 0), 1);
    chk("onscreen-has-created", list_has(m, m, w, 1), 0);
    chk("order-rc", SLSOrderWindow(m, w, 1, 0), 0);
    chk("eventmask-rc", SLSSetWindowEventMask(m, w, 0xffffffff), 0);
    chk("onscreen-has-ordered", list_has(m, m, w, 1), 1);
    int lvl = -1;
    chk("level-default", SLSGetWindowLevel(m, w, &lvl) == 0 ? lvl : -1, 0);
    chk("setlevel-rc", SLSSetWindowLevel(m, w, 42), 0);
    lvl = -1;
    chk("level-roundtrip", SLSGetWindowLevel(m, w, &lvl) == 0 ? lvl : -1, 42);
    CGRect wb = CGRectMake(-1, -1, -1, -1);
    chk("bounds-rc", SLSGetWindowBounds(m, w, &wb), 0);

    CFArrayRef info = CGWindowListCopyWindowInfo(kCGWindowListOptionAll,
                                                kCGNullWindowID);
    int found = 0, layer = -999, pidm = 0, bmatch = 0;
    for (CFIndex i = 0; info != NULL && i < CFArrayGetCount(info); i++) {
        CFDictionaryRef d = CFArrayGetValueAtIndex(info, i);
        int32_t v = 0;
        CFNumberRef num = CFDictionaryGetValue(d, kCGWindowNumber);
        if (num == NULL ||
            !CFNumberGetValue(num, kCFNumberSInt32Type, &v) ||
            (CGWindowID)v != w)
            continue;
        found = 1;
        CFNumberRef l = CFDictionaryGetValue(d, kCGWindowLayer);
        if (l != NULL)
            CFNumberGetValue(l, kCFNumberSInt32Type, &layer);
        CFNumberRef p = CFDictionaryGetValue(d, kCGWindowOwnerPID);
        if (p != NULL) {
            int32_t pv = 0;
            CFNumberGetValue(p, kCFNumberSInt32Type, &pv);
            pidm = pv == getpid();
        }
        CFDictionaryRef bd = CFDictionaryGetValue(d, kCGWindowBounds);
        double bx = -1, by = -1, bw = -1, bh = -1;
        if (dict_number(bd, CFSTR("X"), &bx) &&
            dict_number(bd, CFSTR("Y"), &by) &&
            dict_number(bd, CFSTR("Width"), &bw) &&
            dict_number(bd, CFSTR("Height"), &bh) &&
            bx == wb.origin.x && by == wb.origin.y &&
            bw == wb.size.width && bh == wb.size.height)
            bmatch = 1;
    }
    chk("wlinfo-found", found, 1);
    chk("wlinfo-layer", layer, 42);
    chk("wlinfo-pid", pidm, 1);
    chk("wlinfo-bounds", bmatch, 1);

    unsigned int ep = 0;
    chk("event-rc", SLSGetEventPort(m, &ep), 0);
    chk("event-rights", rights((mach_port_t)ep), 3);
    unsigned int ep2 = 0;
    chk("event-again-rc", SLSGetEventPort(m, &ep2), 0);
    chk("event-stable", ep2 == ep, 1);
    unsigned int nep = 0;
    chk("event-newconn-rc", SLSGetEventPort(n2, &nep), 0);
    chk("event-newconn-differs", nep != ep, 1);

    /* Optional delivery wait: with W7_EVENT_WAIT=<seconds> the probe sends a
     * synthetic vendor HID event (hidd forwards it to every client, including
     * SkyLightServer, which delivers the observed 24-byte id=0 wakeup to the
     * connection event port) and then blocks on the port.  Informational, not
     * a W7CHK: the host golden runs without the env var. */
    const char *wait_s = getenv("W7_EVENT_WAIT");
    if (wait_s != NULL && *wait_s != '\0') {
        int secs = atoi(wait_s);
        IOHIDEventSystemClientRef hc =
            IOHIDEventSystemClientCreateSimpleClient(kCFAllocatorDefault);
        /* 4-byte vendor payload keeps W2's kW2MsgDispatch Mach message 4-byte
         * aligned (XNU rejects unaligned msgh_size with MACH_SEND_MSG_TOO_SMALL). */
        IOHIDEventRef he = hc != NULL
            ? IOHIDEventCreateVendorDefinedEvent(kCFAllocatorDefault, 0,
                                                0xff00, 1, 0,
                                                (const uint8_t *)"w7ok", 4, 0)
            : NULL;
        Boolean dispatched = (hc != NULL && he != NULL)
            ? IOHIDEventSystemClientDispatchEvent(hc, he) : false;
        printf("W7-EVENTWAIT ready port=%u hidclient=%d event=%d dispatched=%d\n",
               ep, hc != NULL, he != NULL, dispatched);
        fflush(stdout);
        if (!dispatched) {
            g_fail++;
        } else {
            struct { mach_msg_header_t h; char body[256]; } msg;
            memset(&msg, 0, sizeof(msg));
            mach_msg_return_t kr = mach_msg(&msg.h,
                MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(msg),
                (mach_port_t)ep, secs > 0 ? secs * 1000 : 1000, MACH_PORT_NULL);
            if (kr == MACH_MSG_SUCCESS) {
                printf("W7-EVENTWAIT got id=%d size=%u\n",
                       msg.h.msgh_id, msg.h.msgh_size);
                if (msg.h.msgh_id != 0 || msg.h.msgh_size != 24)
                    g_fail++;
            } else {
                printf("W7-EVENTWAIT timeout kr=0x%x\n", kr);
                /* Guest-only delivery proof: the env var is only set when the
                 * boot is expected to deliver (W2 hidd + SkyLightServer live). */
                g_fail++;
            }
        }
        fflush(stdout);
    }

    /* Event delivery itself (server -> event port on input) is proven in the
     * guest serial by the W7SKY markers; the host record format is not known
     * yet (Docs/arm64/W7.md), so the probe checks the port plumbing only. */
    chk("release-win-rc", SLSReleaseWindow(m, w), 0);
    chk("release-conn-rc", SLSReleaseConnection(n2), 0);

    printf("W7-DONE fail=%d\n", g_fail);
    return g_fail != 0;
}
