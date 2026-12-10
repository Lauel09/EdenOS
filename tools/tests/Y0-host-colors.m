/*
 * Host-only probe: create two AppKit windows, make one key, and sample the
 * traffic-light pixels of each with CGWindowListCreateImage.  This gives the
 * exact Apple active/inactive button colors to match in NSThemeFrame.
 * clang -fobjc-arc -framework AppKit -framework CoreGraphics -o /tmp/y0host Y0-host-colors.m
 */
#import <AppKit/AppKit.h>
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <dlfcn.h>

/* CGWindowListCreateImage is obsoleted in macOS 15's SDK; call it dynamically
 * for this one-off host probe. */
typedef CGImageRef (*SGWindowListCreateImageFn)(CGRect, CGWindowListOption,
                                                 CGWindowID, CGWindowImageOption);

static void sample(CGWindowID wid, const char *tag) {
    SGWindowListCreateImageFn fn = (SGWindowListCreateImageFn)
        dlsym(RTLD_DEFAULT, "CGWindowListCreateImage");
    if (!fn) { printf("%s NOSYM\n", tag); return; }
    CGImageRef img = fn(CGRectNull,
        kCGWindowListOptionIncludingWindow, wid, kCGWindowImageBoundsIgnoreFraming);
    if (!img) { printf("%s NOIMAGE\n", tag); return; }
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    size_t bpr = CGImageGetBytesPerRow(img);
    CGDataProviderRef dp = CGImageGetDataProvider(img);
    CFDataRef data = CGDataProviderCopyData(dp);
    const uint8_t *p = CFDataGetBytePtr(data);
    printf("%s size=%zux%zu bpr=%zu\n", tag, w, h, bpr);
    int bpc = (int)CGImageGetBitsPerPixel(img)/8;
    printf("%s bpc=%d\n", tag, bpc);
    /* Scan the top-left band; report the most saturated / brightest pixels. */
    for (int y = 0; y < 30 && y < (int)h; y += 3) {
        for (int x = 0; x < 130 && x < (int)w; x += 3) {
            size_t o = (size_t)y*bpr + (size_t)x*bpc;
            if (o + 3 > CFDataGetLength(data)) continue;
            int b = p[o], g = p[o+1], r = p[o+2];
            if (r+g+b > 120) printf("%s px(%d,%d)=%02x%02x%02x\n", tag, x, y, r, g, b);
        }
    }
    CFRelease(data); CGImageRelease(img);
}

int main(void) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        NSRect r1 = NSMakeRect(100, 100, 300, 200);
        NSRect r2 = NSMakeRect(450, 100, 300, 200);
        NSWindow *a = [[NSWindow alloc] initWithContentRect:r1
            styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        NSWindow *b = [[NSWindow alloc] initWithContentRect:r2
            styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        [a setTitle:@"A"]; [b setTitle:@"B"];
        [a makeKeyAndOrderFront:nil];
        [b orderFront:nil];   /* B visible but not key -> inactive */
        [a display]; [b display];
        [app activateWithOptions:NSApplicationActivateIgnoringOtherApps];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:2.0]];
        printf("keyWindow=%p A=%p B=%p\n", (__bridge void*)[app keyWindow],
               (__bridge void*)a, (__bridge void*)b);
        sample((CGWindowID)[a windowNumber], "ACTIVE");
        sample((CGWindowID)[b windowNumber], "INACTIVE");
    }
    return 0;
}
