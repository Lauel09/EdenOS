/*
 * X2 host exploration harness (host-only; not a gate).
 *
 * Clean room: we only use exported symbol names from SkyLight.tbd and call
 * them through dlsym with invalid (0) arguments.  Each call runs in a forked
 * child with an alarm, so a bad signature or an assertion cannot take down
 * the harness.  We observe only the integer return value, which is exactly
 * the "host-probe behavior" allowed by the sprint rules.  No disassembly.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

typedef int (*shotgun_t)(long, long, long, long, long, long, long, long);

static const char *syms[] = {
    /* connection / PSN */
    "SLSGetConnectionIDForPSN", "SLSGetConnectionPSN",
    "SLSConnectionGetPID", "SLSConnectionHasValidPort",
    /* title / tags / shadow / property */
    "SLSSetWindowTitle", "SLSGetWindowTags", "SLSSetWindowTags",
    "SLSClearWindowTags", "SLSSetWindowShadowAndRimParameters",
    "SLSGetWindowShadowAndRimParameters", "SLSCopyWindowProperty",
    "SLSSetWindowProperty", "SLSGetScreenRectForWindow",
    "SLSSetWindowAlpha", "SLSSetWindowOpacity",
    "SLSGetWindowAlphaShape", "SLSCopyWindowShape",
    /* display list family */
    "SLSGetDisplayList", "SLSGetNumberOfDisplays", "SLSGetActiveDisplayList",
    "SLSGetOnlineDisplayList", "SLSGetDisplayBounds", "SLSMainDisplayID",
    "SLSGetDisplaysWithPoint", "SLSGetDisplaysWithRect",
    "SLSGetDisplaysWithOpenGLDisplayMask",
    /* window scalar getters / setters */
    "SLSGetWindowCount", "SLSGetWindowType", "SLSGetWindowSubLevel",
    "SLSSetWindowSubLevel", "SLSGetWindowSharingState",
    "SLSSetWindowSharingState", "SLSGetWindowResolution",
    "SLSSetWindowResolution", "SLSGetWindowAutofill", "SLSSetWindowAutofill",
    "SLSGetWindowEventMask", "SLSSetWindowEventMask",
    "SLSGetWindowEventReceiver", "SLSGetWindowFrameBounds",
    "SLSGetWindowGeometry", "SLSGetWindowFlushSeed",
    "SLSGetWindowLayerContext", "SLSGetWindowPresenter",
    "SLSGetWindowMouseLocation", "SLSGetWindowSize",
    "SLSGetWindowLevel", "SLSSetWindowLevel",
    "SLSGetWindowBounds", "SLSMoveWindow", "SLSOrderWindow",
    "SLSGetWindowOwner", "SLSNewWindow", "SLSReleaseWindow",
    /* misc constants / counts */
    "SLSDefaultKeyboardID", "SLSMainConnectionID", "SLSGetConnectionIDForPSN",
    "SLSGetWindowList", "SLSGetOnScreenWindowList", "SLSGetOnScreenWindowCount",
    "SLSGetWindowListWithTags", "SLSFindWindow", "SLSFindWindowAndOwner",
    "SLSGetSurfaceCount", "SLSGetWindowServerTimebase", "SLSServerPort",
    "SLSKitVersion", "SLSGetDebugOptions", "SLSSetDebugOptions",
    "SLSIsZoomed", "SLSGetZoomParameters", "SLSGetCurrentCursorLocation",
    "SLSGetCurrentMouseButtonState", "SLSGetLastUsedKeyboardID",
    NULL
};

int main(void)
{
    void *h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_NOW);
    if (!h) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 2; }
    /* Initialize SkyLight/CoreGraphics the way the W4 probe does, so the
     * connection registry is live before we probe invalid window ids. */
    shotgun_t mainid = (shotgun_t)dlsym(h, "SLSMainConnectionID");
    long cid = mainid ? mainid(0,0,0,0,0,0,0,0) : 0;
    static long scratch[16];
    for (int k = 0; k < 16; k++) scratch[k] = 0;
    long sp = (long)scratch;
    fprintf(stderr, "main cid=%ld scratch=%ld\n", cid, sp);
    for (int i = 0; syms[i]; i++) {
        void *p = dlsym(h, syms[i]);
        if (!p) { printf("%s DLSYM_FAIL\n", syms[i]); continue; }
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0) {
            alarm(2);
            shotgun_t fn = (shotgun_t)p;
            int rc = (int)fn(cid, 0, sp, sp, sp, sp, sp, sp);
            printf("%s RC=%d\n", syms[i], rc);
            fflush(stdout);
            _exit(0);
        }
        int st = 0; waitpid(pid, &st, 0);
        if (!(WIFEXITED(st) && WEXITSTATUS(st) == 0))
            printf("%s CRASH_OR_TIMEOUT(status=%d)\n", syms[i], st);
    }
    return 0;
}
