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

static dispatch_source_t sui_install_signal_source(int sig) {
    signal(sig, SIG_IGN);
    dispatch_source_t src =
        dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, (uintptr_t)sig, 0, g_sui.ui_queue);
    if (src == NULL)
        return NULL;
    dispatch_source_set_event_handler(src, ^{
        g_sui.stop = 1;
        if (g_sui.main_runloop != NULL)
            CFRunLoopStop(g_sui.main_runloop);
    });
    dispatch_resume(src);
    return src;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGCHLD, SIG_IGN);

    SUIAppStateInit();
    g_sui.main_runloop = CFRunLoopGetCurrent();
    g_sui.sigterm_src = sui_install_signal_source(SIGTERM);
    g_sui.sigint_src = sui_install_signal_source(SIGINT);

    for (int i = 0; i < 600 && !g_sui.stop; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &g_sui.carender) ==
                KERN_SUCCESS &&
            g_sui.carender != MACH_PORT_NULL)
            break;
        usleep(i < 10 ? 5000 : (i < 30 ? 15000 : 25000));
    }
    if (g_sui.carender == MACH_PORT_NULL) {
        fprintf(stderr, "SYSTEMUISERVER: CARenderServer unavailable; exiting\n");
        if (g_sui.sigterm_src != NULL) {
            dispatch_source_cancel(g_sui.sigterm_src);
            dispatch_release(g_sui.sigterm_src);
            g_sui.sigterm_src = NULL;
        }
        if (g_sui.sigint_src != NULL) {
            dispatch_source_cancel(g_sui.sigint_src);
            dispatch_release(g_sui.sigint_src);
            g_sui.sigint_src = NULL;
        }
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
        if (g_sui.sigterm_src != NULL) {
            dispatch_source_cancel(g_sui.sigterm_src);
            dispatch_release(g_sui.sigterm_src);
            g_sui.sigterm_src = NULL;
        }
        if (g_sui.sigint_src != NULL) {
            dispatch_source_cancel(g_sui.sigint_src);
            dispatch_release(g_sui.sigint_src);
            g_sui.sigint_src = NULL;
        }
        SUIAppStateDestroy();
        return 1;
    }

    sui_server_start_services(svc);

    while (!g_sui.stop) {
        NSAutoreleasePool *loop_pool = [[NSAutoreleasePool alloc] init];
        CFRunLoopRun();
        [loop_pool release];
    }

    sui_server_shutdown();
    if (g_sui.sigterm_src != NULL) {
        dispatch_source_cancel(g_sui.sigterm_src);
        dispatch_release(g_sui.sigterm_src);
        g_sui.sigterm_src = NULL;
    }
    if (g_sui.sigint_src != NULL) {
        dispatch_source_cancel(g_sui.sigint_src);
        dispatch_release(g_sui.sigint_src);
        g_sui.sigint_src = NULL;
    }
    SUIAppStateDestroy();
    return 0;
}
