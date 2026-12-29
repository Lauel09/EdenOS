/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * pointer-mover -- moves the pointer through each public entry point for the
 * issue #358 live gate.
 */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <IOKit/IOKitLib.h>
#import <IOKit/hidsystem/IOHIDLib.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int (*sls_main_fn)(void);
typedef int (*sls_warp_fn)(int, float, float);
typedef int (*sls_assoc_fn)(int, int);

static void *sls_symbol(const char *name) {
    void *sym = dlsym(RTLD_DEFAULT, name);
    if (sym == NULL) {
        static void *handle;
        if (handle == NULL)
            handle = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight",
                            RTLD_LAZY | RTLD_GLOBAL);
        if (handle != NULL)
            sym = dlsym(handle, name);
    }
    return sym;
}

static int open_hid_system(io_connect_t *out) {
    io_service_t svc = IOServiceGetMatchingService(kIOMainPortDefault,
                                                   IOServiceMatching(kIOHIDSystemClass));
    if (svc == 0)
        return KERN_FAILURE;
    io_connect_t conn = MACH_PORT_NULL;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), kIOHIDParamConnectType, &conn);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS)
        return kr;
    *out = conn;
    return KERN_SUCCESS;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: pointer-mover warp <sls|cg|display|iohid> x y\n"
                        "       pointer-mover assoc <cg|sls> 0|1\n");
        return 2;
    }
    if (strcmp(argv[1], "warp") == 0 && argc == 5) {
        const char *api = argv[2];
        double x = atof(argv[3]);
        double y = atof(argv[4]);
        if (strcmp(api, "cg") == 0) {
            CGError err = CGWarpMouseCursorPosition(CGPointMake(x, y));
            printf("RC=%d\n", (int)err);
            return err == kCGErrorSuccess ? 0 : 1;
        }
        if (strcmp(api, "display") == 0) {
            CGError err = CGDisplayMoveCursorToPoint(CGMainDisplayID(), CGPointMake(x, y));
            printf("RC=%d\n", (int)err);
            return err == kCGErrorSuccess ? 0 : 1;
        }
        if (strcmp(api, "sls") == 0) {
            sls_main_fn mainfn = (sls_main_fn)sls_symbol("SLSMainConnectionID");
            sls_warp_fn warpfn = (sls_warp_fn)sls_symbol("SLSWarpCursorPosition");
            if (mainfn == NULL || warpfn == NULL)
                return 2;
            int err = warpfn(mainfn(), (float)x, (float)y);
            printf("RC=%d\n", err);
            return err == 0 ? 0 : 1;
        }
        if (strcmp(api, "iohid") == 0) {
            io_connect_t conn = MACH_PORT_NULL;
            kern_return_t open_kr = open_hid_system(&conn);
            if (open_kr != KERN_SUCCESS)
                conn = MACH_PORT_NULL;
            kern_return_t kr = IOHIDSetMouseLocation(conn, (int)x, (int)y);
            if (conn != MACH_PORT_NULL)
                IOServiceClose(conn);
            printf("OPEN=0x%x RC=0x%x\n", open_kr, kr);
            return kr == KERN_SUCCESS ? 0 : 1;
        }
        return 2;
    }
    if (strcmp(argv[1], "assoc") == 0 && argc == 4) {
        int connected = atoi(argv[3]) ? 1 : 0;
        if (strcmp(argv[2], "cg") == 0) {
            CGError err = CGAssociateMouseAndMouseCursorPosition(connected);
            printf("RC=%d\n", (int)err);
            return err == kCGErrorSuccess ? 0 : 1;
        }
        if (strcmp(argv[2], "sls") == 0) {
            sls_main_fn mainfn = (sls_main_fn)sls_symbol("SLSMainConnectionID");
            sls_assoc_fn assocfn = (sls_assoc_fn)sls_symbol("SLSAssociateMouseAndMouseCursorPosition");
            if (mainfn == NULL || assocfn == NULL)
                return 2;
            int err = assocfn(mainfn(), connected);
            printf("RC=%d\n", err);
            return err == 0 ? 0 : 1;
        }
    }
    return 2;
}
