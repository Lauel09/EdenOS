/*
 * W4 item 6 host-vs-guest probe: CGWindowListCopyWindowInfo key strings.
 * Compiled unmodified for macOS and ravynOS.  Only deterministic values are
 * printed (the exported key CFStrings and non-NULL validity); window counts
 * depend on what is on screen and are intentionally not compared.
 */
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

/* Declared here so no private header is needed. */
typedef unsigned int W4WindowID;
typedef unsigned int W4WindowListOption;
extern const CFStringRef kCGWindowNumber, kCGWindowStoreType, kCGWindowLayer,
    kCGWindowBounds, kCGWindowSharingState, kCGWindowAlpha, kCGWindowOwnerPID,
    kCGWindowMemoryUsage, kCGWindowWorkspace, kCGWindowOwnerName, kCGWindowName,
    kCGWindowIsOnscreen, kCGWindowBackingLocationVideoMemory;
extern CFArrayRef CGWindowListCopyWindowInfo(W4WindowListOption, W4WindowID);
extern CFArrayRef CGWindowListCreate(W4WindowListOption, W4WindowID);

static void printkey(const char *name, CFStringRef s)
{
    char buf[128] = {0};
    if (s != NULL)
        CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s=%s\n", name, buf);
}

int main(void)
{
    printf("W4-WIN-BEGIN\n");
    printkey("KEY_NUMBER", kCGWindowNumber);
    printkey("KEY_STORE", kCGWindowStoreType);
    printkey("KEY_LAYER", kCGWindowLayer);
    printkey("KEY_BOUNDS", kCGWindowBounds);
    printkey("KEY_SHARING", kCGWindowSharingState);
    printkey("KEY_ALPHA", kCGWindowAlpha);
    printkey("KEY_PID", kCGWindowOwnerPID);
    printkey("KEY_MEMORY", kCGWindowMemoryUsage);
    printkey("KEY_WORKSPACE", kCGWindowWorkspace);
    printkey("KEY_OWNERNAME", kCGWindowOwnerName);
    printkey("KEY_NAME", kCGWindowName);
    printkey("KEY_ONSCREEN", kCGWindowIsOnscreen);
    printkey("KEY_VIDEO", kCGWindowBackingLocationVideoMemory);

    CFArrayRef info = CGWindowListCopyWindowInfo(1 /* OnScreenOnly */, 0);
    printf("LIST_INFO_VALID=%d\n", info != NULL);
    if (info != NULL) CFRelease(info);
    CFArrayRef ids = CGWindowListCreate(1, 0);
    printf("LIST_CREATE_VALID=%d\n", ids != NULL);
    if (ids != NULL) CFRelease(ids);

    printf("W4-WIN-END\n");
    return 0;
}
