/* W6-window-probe -- window-lifecycle differential probe (CANON Phase 4C).
 * Built once on the host against real SkyLight/CoreGraphics and run
 * unmodified in the guest against SkyLightServer; every W6CHK line must match
 * W6-window-probe.host.txt.  Only deterministic properties are checked
 * (booleans, error codes, geometry round-trips): window ids and port names are
 * process-specific.  Wire facts: Docs/arm64/W6.md. */
#include <stdio.h>
#include <string.h>
#include <mach/mach.h>
#include <mach/port.h>
#include <CoreGraphics/CoreGraphics.h>

typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;
typedef const void *CGSRegionRef;

extern CGSConnectionID SLSMainConnectionID(void);
extern int SLSNewConnection(int, CGSConnectionID *);
extern int SLSReleaseConnection(CGSConnectionID);
extern int SLSGetEventPort(CGSConnectionID, unsigned int *);
extern int SLSNewWindow(CGSConnectionID, int, float, float, CGSRegionRef,
                        CGSWindowID *);
extern int SLSGetWindowBounds(CGSConnectionID, CGSWindowID, CGRect *);
extern int SLSMoveWindow(CGSConnectionID, CGSWindowID, const CGPoint *);
extern int SLSSetWindowShape(CGSConnectionID, CGSWindowID, float, float,
                             CGSRegionRef);
extern int SLSOrderWindow(CGSConnectionID, CGSWindowID, int, CGSWindowID);
extern int SLSReleaseWindow(CGSConnectionID, CGSWindowID);
extern int SLSGetWindowList(CGSConnectionID, CGSConnectionID, int,
                            CGSWindowID *, int *);
extern int CGSGetEventPort(CGSConnectionID, mach_port_t *);
extern int CGSNewRegionWithRect(const CGRect *, CGSRegionRef *);

static int g_fail;

static void chk(const char *name, long got, long want)
{
    printf("W6CHK %s %ld\n", name, got);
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

static int rect_eq(CGRect a, CGRect b)
{
    return a.origin.x == b.origin.x && a.origin.y == b.origin.y &&
           a.size.width == b.size.width && a.size.height == b.size.height;
}

static int list_has(CGSConnectionID cid, CGSConnectionID target,
                    CGSWindowID wid)
{
    CGSWindowID list[64];
    int n = 0;
    if (SLSGetWindowList(cid, target, 64, list, &n) != 0)
        return -1;
    for (int i = 0; i < n; i++)
        if (list[i] == wid)
            return 1;
    return 0;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    CGSConnectionID m = SLSMainConnectionID();
    chk("main-nonzero", m != 0, 1);
    chk("main-stable", SLSMainConnectionID() == m, 1);

    unsigned int ep = 0;
    chk("event-main-rc", SLSGetEventPort(m, &ep), 0);
    chk("event-main-rights", rights(ep), 3);
    mach_port_t cep = MACH_PORT_NULL;
    chk("cgsevent-rc", CGSGetEventPort(m, &cep), 0);
    chk("cgsevent-same", cep == ep, 1);

    CGSConnectionID n = -1;
    chk("new-rc", SLSNewConnection(0, &n), 0);
    chk("new-differs", n > 0 && n != m, 1);

    CGRect r1 = CGRectMake(100, 120, 64, 48);
    CGSRegionRef reg1 = NULL;
    chk("region1-rc", CGSNewRegionWithRect(&r1, &reg1), 0);

    CGSWindowID w = 0;
    chk("newwin-rc", SLSNewWindow(n, 5, 100, 120, reg1, &w), 0);
    chk("newwin-wid-nonzero", w != 0, 1);

    CGRect b = CGRectMake(-1, -1, -1, -1);
    chk("bounds1-rc", SLSGetWindowBounds(n, w, &b), 0);
    chk("bounds1-eq", rect_eq(b, CGRectMake(200, 240, 64, 48)), 1);

    CGPoint pt = { 1, 2 };
    chk("move-rc", SLSMoveWindow(n, w, &pt), 0);
    b = CGRectMake(-1, -1, -1, -1);
    chk("bounds2-rc", SLSGetWindowBounds(n, w, &b), 0);
    chk("bounds2-eq", rect_eq(b, CGRectMake(1, 2, 64, 48)), 1);

    CGRect r2 = CGRectMake(150, 170, 80, 60);
    CGSRegionRef reg2 = NULL;
    chk("region2-rc", CGSNewRegionWithRect(&r2, &reg2), 0);
    chk("shape-rc", SLSSetWindowShape(n, w, 7, 9, reg2), 0);
    b = CGRectMake(-1, -1, -1, -1);
    chk("bounds3-rc", SLSGetWindowBounds(n, w, &b), 0);
    chk("bounds3-eq", rect_eq(b, CGRectMake(157, 179, 80, 60)), 1);

    chk("order-rc", SLSOrderWindow(n, w, 1, 0), 0);
    chk("list-has-w", list_has(m, n, w), 1);

    b = CGRectMake(-1, -1, -1, -1);
    chk("bounds-zero-rc", SLSGetWindowBounds(n, 0, &b), 1000);
    chk("release-rc", SLSReleaseWindow(n, w), 0);
    chk("bounds-dead-rc", SLSGetWindowBounds(n, w, &b), 1000);
    chk("release-zero-rc", SLSReleaseWindow(n, 0), 0);

    CGSWindowID w2 = 0;
    chk("new2-newwin-rc", SLSNewWindow(n, 5, 10, 20, reg1, &w2), 0);
    chk("new2-wid-nonzero", w2 != 0 && w2 != w, 1);
    chk("new2-list-has", list_has(m, n, w2), 1);

    chk("relconn-rc", SLSReleaseConnection(n), 0);
    chk("list-after-relconn-lacks", list_has(m, 0, w2), 0);
    chk("main-still-valid", SLSMainConnectionID() == m, 1);

    printf("W6-DONE fail=%d\n", g_fail);
    return g_fail != 0;
}
