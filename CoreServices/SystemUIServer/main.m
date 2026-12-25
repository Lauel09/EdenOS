/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>

#include "SUIAppState.h"
#include "Popups/SUIPopoverHost.h"

#include <servers/bootstrap.h>
#include <signal.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

static void sui_on_signal(int sig) {
    (void)sig;
    g_sui.stop = 1;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGCHLD, SIG_IGN);
    signal(SIGTERM, sui_on_signal);
    signal(SIGINT, sui_on_signal);

    SUIAppStateInit();

    for (int i = 0; i < 150 && !g_sui.stop; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &g_sui.carender) ==
                KERN_SUCCESS &&
            g_sui.carender != MACH_PORT_NULL)
            break;
        usleep(200000);
    }
    if (g_sui.carender == MACH_PORT_NULL) {
        fprintf(stderr, "SYSTEMUISERVER: CARenderServer unavailable; exiting\n");
        SUIAppStateDestroy();
        return 1;
    }

    mach_port_t svc = MACH_PORT_NULL;
    if (bootstrap_check_in(bootstrap_port, EDEN_SUI_SERVICE_NAME, &svc) != KERN_SUCCESS) {
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &svc) == KERN_SUCCESS) {
            mach_port_insert_right(mach_task_self(), svc, svc, MACH_MSG_TYPE_MAKE_SEND);
            kern_return_t kr = bootstrap_register(bootstrap_port, EDEN_SUI_SERVICE_NAME, svc);
            fprintf(stderr, "SYSTEMUISERVER: registered %s kr=%d port=%u\n", EDEN_SUI_SERVICE_NAME,
                    (int)kr, svc);
        }
    } else {
        fprintf(stderr, "SYSTEMUISERVER: checked in %s port=%u\n", EDEN_SUI_SERVICE_NAME, svc);
    }

    (void)mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &g_sui.dead_port);

    if (sui_server_bootstrap_windows() != 0) {
        SUIAppStateDestroy();
        return 1;
    }

    sui_server_start_services(svc);

    time_t last_net_poll = time(NULL);
    time_t last_geom_poll = last_net_poll;
    while (!g_sui.stop) {
        NSAutoreleasePool *loop_pool = [[NSAutoreleasePool alloc] init];
        sui_server_run_loop_step(&last_net_poll, &last_geom_poll);
        [loop_pool release];
    }

    sui_server_shutdown();
    SUIAppStateDestroy();
    return 0;
}
