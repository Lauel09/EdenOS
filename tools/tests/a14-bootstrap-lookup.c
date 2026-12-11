/*
 * a14-bootstrap-lookup — which Apple WindowServer Mach service names are
 * actually registered (lookup-able) on this host.  Facts only: prints each
 * name with its bootstrap_look_up() result.  Host probe for
 * Docs/arm64/A14.md 11.1.
 */
#include <stdio.h>
#include <servers/bootstrap.h>
#include <mach/mach.h>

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
    NULL
};

int main(void)
{
    for (int i = 0; names[i]; i++) {
        mach_port_t p = MACH_PORT_NULL;
        kern_return_t kr = bootstrap_look_up(bootstrap_port, (char *)names[i], &p);
        printf("%-40s %s (%d)%s\n", names[i],
            kr == KERN_SUCCESS ? "LOOKUP-OK" : "lookup-fail", kr,
            kr == KERN_SUCCESS ? "" : "");
        if (kr == KERN_SUCCESS && p != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), p);
    }
    return 0;
}
