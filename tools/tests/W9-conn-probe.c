/* SPDX-License-Identifier: MPL-2.0
 * W9-conn-probe -- SkyLight connection/bootstrap differential probe
 * (CANON Phase 4C). Built once on the host against the real SkyLight and run
 * unmodified in the guest against SkyLightServer. Every W9CHK expectation is
 * a host-pinned value already recorded in tools/tests/W5-connect-probe.host.txt
 * (connection lifecycle), Docs/specs/skylight-abi-audit.md 6.2
 * (SLSConnectionHasValidPort) or Docs/specs/skylight-bootstrap.md
 * (com.apple.CARenderServer lookup). This agent session has no GUI launchd
 * bootstrap, so the host side could not be re-run here; the W9BOOT lines are
 * facts for the record, not checks. */
#include <stdbool.h>
#include <stdio.h>
#include <unistd.h>
#include <mach/mach.h>
#include <mach/port.h>
#include <servers/bootstrap.h>

typedef int CGSConnectionID;
extern CGSConnectionID SLSMainConnectionID(void);
extern CGSConnectionID _SLSDefaultConnection(void);
extern int SLSNewConnection(int, CGSConnectionID *);
extern int SLSGetEventPort(CGSConnectionID, mach_port_t *);
extern int SLSReleaseConnection(CGSConnectionID);
extern bool SLSConnectionHasValidPort(unsigned int);
extern int SLSConnectionGetPID(CGSConnectionID, int *);
extern CGSConnectionID CGSMainConnectionID(void);
extern int CGSNewConnection(int, CGSConnectionID *);

static int g_fail;

static void chk(const char *name, long got, long want)
{
    printf("W9CHK %s %ld\n", name, got);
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

static void boot(const char *name)
{
    mach_port_t p = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootstrap_port, (char *)name, &p);
    printf("W9BOOT %s kr=%d port=%u\n", name, (int)kr, p);
    if (kr == KERN_SUCCESS && p != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), p);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    static const char *names[] = {
        "com.apple.windowserver",
        "com.apple.windowserver.active",
        "com.apple.windowserver.watchdog",
        "com.apple.CARenderServer",
        "com.apple.CoreDisplay.master",
        "com.apple.CoreDisplay.Notification",
        "com.apple.iohideventsystem",
        "com.apple.backboard.hid-services.xpc",
        "com.apple.SpatialConnect.host",
        "com.apple.VirtualDisplay",
        NULL,
    };
    for (int i = 0; names[i]; i++)
        boot(names[i]);

    mach_port_t svc = MACH_PORT_NULL;
    chk("bootstrap-carender",
        bootstrap_look_up(bootstrap_port, "com.apple.CARenderServer", &svc)
            == KERN_SUCCESS, 1);
    if (svc != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), svc);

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

    chk("hasvalidport-main", SLSConnectionHasValidPort((unsigned)m), 0);
    chk("hasvalidport-zero", SLSConnectionHasValidPort(0), 0);

    {
        int pid = -1;
        int rc = SLSConnectionGetPID(m, &pid);
        printf("W9PID main rc=%d pid=%d self=%d\n", rc, pid, getpid());
    }

    chk("release-new", SLSReleaseConnection(n), 0);
    chk("release-invalid", SLSReleaseConnection(0), 1000);
    chk("release-main", SLSReleaseConnection(m), 0);

    printf("W9-DONE fail=%d\n", g_fail);
    return g_fail != 0;
}
