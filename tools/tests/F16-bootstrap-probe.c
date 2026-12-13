// SPDX-License-Identifier: BSD-2-Clause
#include <mach/mach.h>
#include <mach/task.h>

extern kern_return_t bootstrap_check_in(mach_port_t bp, const char *service_name, mach_port_t *sp);
extern kern_return_t bootstrap_look_up(mach_port_t bp, const char *service_name, mach_port_t *sp);
extern kern_return_t bootstrap_look_up_per_user(mach_port_t bp, const char *service_name, unsigned int target_user, mach_port_t *sp);
#include <stdio.h>
#include <string.h>

static const char *names[] = {
    "com.apple.distributed_notifications@Uv3",
    "com.apple.distributed_notifications@1v3",
    "com.apple.distributed_notifications@0v3",
    "com.apple.cfprefsd.agent",
    "com.apple.cfprefsd.daemon",
    "com.apple.dnssd.service",
    "com.apple.notifyd",
    "com.eden.f16test",
};

int main(void) {
    mach_port_t bp = MACH_PORT_NULL;
    kern_return_t kr = task_get_special_port(mach_task_self(), TASK_BOOTSTRAP_PORT, &bp);
    printf("BOOTSTRAP-PORT kr=%d port=0x%x\n", kr, bp);
    fflush(stdout);
    mach_port_t sp = MACH_PORT_NULL;
    kr = bootstrap_check_in(bp, "com.eden.f16test", &sp);
    printf("CHECKIN-SELF kr=%d port=0x%x\n", kr, sp);
    fflush(stdout);
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        mach_port_t p = MACH_PORT_NULL;
        kern_return_t r = bootstrap_look_up(bp, names[i], &p);
        printf("LU %s kr=%d port=0x%x\n", names[i], r, p);
        fflush(stdout);
        if (p != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), p);
        mach_port_t p2 = MACH_PORT_NULL;
        r = bootstrap_look_up_per_user(bp, names[i], 0, &p2);
        printf("LUPU %s kr=%d port=0x%x\n", names[i], r, p2);
        fflush(stdout);
        if (p2 != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), p2);
    }
    printf("BPROBE-DONE\n");
    return 0;
}
