/* W5-connect-probe -- first-connection differential probe (CANON Phase 4C).
 * Built once on the host against the real SkyLight/CoreGraphics and run
 * unmodified in the guest against SkyLightServer; every W5CHK line must match
 * W5-connect-probe.host.txt.  Checks only deterministic properties (booleans
 * and error codes): connection ids and port names are process-specific.
 * Shapes: Docs/specs/skylight-abi-audit.md, skylight-missing-8.md. */
#include <stdio.h>
#include <mach/mach.h>
#include <mach/port.h>

typedef int CGSConnectionID;
extern CGSConnectionID SLSMainConnectionID(void);
extern CGSConnectionID _SLSDefaultConnection(void);
extern int SLSNewConnection(int, CGSConnectionID *);
extern int SLSGetEventPort(CGSConnectionID, mach_port_t *);
extern int SLSReleaseConnection(CGSConnectionID);
extern CGSConnectionID CGSMainConnectionID(void);
extern int CGSNewConnection(int, CGSConnectionID *);

static int g_fail;

static void chk(const char *name, long got, long want)
{
    printf("W5CHK %s %ld\n", name, got);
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

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    CGSConnectionID m = SLSMainConnectionID();
    chk("main-nonzero", m != 0, 1);
    chk("main-stable", SLSMainConnectionID() == m, 1);
    chk("default-eq-main", _SLSDefaultConnection() == m, 1);
    chk("cgsmain-eq-main", CGSMainConnectionID() == m, 1);

    mach_port_t ep = MACH_PORT_NULL;
    chk("event-main-rc", SLSGetEventPort(m, &ep), 0);
    chk("event-main-rights", rights(ep), 3);
    mach_port_t ep2 = MACH_PORT_NULL;
    chk("event-main-stable",
        SLSGetEventPort(m, &ep2) == 0 && ep2 == ep, 1);

    CGSConnectionID n = -1;
    chk("new-rc", SLSNewConnection(0, &n), 0);
    chk("new-differs", n > 0 && n != m, 1);
    mach_port_t np = MACH_PORT_NULL;
    chk("event-new-rc", SLSGetEventPort(n, &np), 0);
    chk("event-new-rights", rights(np), 3);
    chk("event-new-differs", np != MACH_PORT_NULL && np != ep, 1);

    mach_port_t bad = MACH_PORT_NULL;
    chk("event-bad-rc", SLSGetEventPort(0xdead, &bad), 1000);
    chk("event-bad-unwritten", bad == MACH_PORT_NULL, 1);

    CGSConnectionID cn = -1;
    chk("cgsnew-rc", CGSNewConnection(0, &cn), 0);
    chk("cgsnew-differs", cn > 0 && cn != m && cn != n, 1);

    chk("release-new", SLSReleaseConnection(n), 0);
    chk("release-invalid", SLSReleaseConnection(0), 1000);
    chk("release-main", SLSReleaseConnection(m), 0);

    printf("W5-DONE fail=%d\n", g_fail);
    return g_fail != 0;
}
