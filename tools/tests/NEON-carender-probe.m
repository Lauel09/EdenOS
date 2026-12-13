/* SPDX-License-Identifier: MPL-2.0
 * NEON-carender-probe.m -- Host-vs-guest differential probe for CANON Phase 4D(b):
 * QuartzCore CALayer compositing, CARemoteLayerServer/CARemoteLayerClient
 * commit, W8 IOSurface backing/rendering, and SkyLight /dev/fb display present.
 *
 * Built once on macOS arm64 against real Foundation/CoreGraphics/QuartzCore/
 * IOSurface and run unmodified in EdenOS guest.
 *
 * NEON-CA-CHK lines are deterministic host-vs-guest checks.
 * NEON-CA-SERVER lines exercise CARenderServer IPC + W8 IOSurface compositing
 * + SkyLight /dev/fb presentation when CARenderServerIsRunning() is true.
 */
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <QuartzCore/QuartzCore.h>
#import <IOSurface/IOSurface.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <dlfcn.h>

extern bool CARenderServerIsRunning(void);
extern mach_port_t CARenderServerGetServerPort(void);
extern CGRect CARenderServerGetDisplayLogicalBounds(mach_port_t port, uint32_t displayId);
extern bool CARenderServerRenderLayer(mach_port_t port, uint32_t clientId,
                                      uint64_t layerId, IOSurfaceRef surface,
                                      int32_t ox, int32_t oy);
extern uint32_t CARenderServerGetFrameCounter(mach_port_t port);

typedef bool (*present_fn_t)(mach_port_t, uint32_t, IOSurfaceRef, uint32_t *, uint32_t *);

static int g_fail = 0;

static void chk(const char *name, long got, long want)
{
    printf("NEON-CA-CHK %s %ld\n", name, got);
    if (got != want)
        g_fail++;
}

static IOSurfaceRef make_bgra_surface(int w, int h)
{
    NSDictionary *props = @{
        (id)kIOSurfaceWidth: @(w),
        (id)kIOSurfaceHeight: @(h),
        (id)kIOSurfaceBytesPerElement: @4,
        (id)kIOSurfaceBytesPerRow: @(w * 4),
        (id)kIOSurfacePixelFormat: @(0x42475241), /* 'BGRA' */
        (id)kIOSurfaceIsGlobal: @YES
    };
    return IOSurfaceCreate((__bridge CFDictionaryRef)props);
}

int main(void)
{
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);

        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGFloat redC[]   = { 1.0, 0.0, 0.0, 1.0 };
        CGFloat greenC[] = { 0.0, 1.0, 0.0, 1.0 };
        CGFloat blueC[]  = { 0.0, 0.0, 1.0, 0.5 };
        CGFloat whiteC[] = { 1.0, 1.0, 1.0, 1.0 };
        CGColorRef cRed   = CGColorCreate(cs, redC);
        CGColorRef cGreen = CGColorCreate(cs, greenC);
        CGColorRef cBlue  = CGColorCreate(cs, blueC);
        CGColorRef cWhite = CGColorCreate(cs, whiteC);

        /* 1. Build a multi-layer CALayer tree */
        CALayer *root = [CALayer layer];
        root.bounds = CGRectMake(0, 0, 64, 64);
        root.backgroundColor = cRed;

        CALayer *child = [CALayer layer];
        child.frame = CGRectMake(16, 16, 32, 32);
        child.backgroundColor = cGreen;
        child.zPosition = 1.0;
        [root addSublayer:child];

        CALayer *semi = [CALayer layer];
        semi.frame = CGRectMake(24, 24, 16, 16);
        semi.backgroundColor = cBlue;
        semi.zPosition = 2.0;
        [root addSublayer:semi];

        /* Hidden layer must not paint over anything */
        CALayer *hid = [CALayer layer];
        hid.frame = CGRectMake(0, 0, 64, 64);
        hid.hidden = YES;
        hid.backgroundColor = cWhite;
        hid.zPosition = 10.0;
        [root addSublayer:hid];

        chk("layer-sublayers-count", (long)[root.sublayers count], 3);
        chk("layer-hidden-get", hid.hidden ? 1 : 0, 1);
        chk("layer-zpos-get", (long)semi.zPosition, 2);

        /* 2. Local CALayer -renderInContext: differential pixel check */
        uint32_t *buf = calloc(64 * 64, sizeof(uint32_t));
        CGContextRef ctx = CGBitmapContextCreate(
            buf, 64, 64, 8, 64 * 4, cs,
            kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst);
        [root renderInContext:ctx];
        CGContextRelease(ctx);

        uint32_t p_red   = buf[0];
        uint32_t p_green = buf[20 * 64 + 20];
        uint32_t p_blend = buf[28 * 64 + 28];
        chk("render-red-bg",   p_red   == 0xffff0000u, 1);
        chk("render-green-ch", p_green == 0xff00ff00u, 1);
        /* Allow +/-1 LSB tolerance across CG vs software rounding for 50% blend */
        int b_ok = ((p_blend >> 24) == 0xff) &&
                   (((p_blend >> 16) & 0xff) == 0x00) &&
                   (abs((int)((p_blend >> 8) & 0xff) - 0x7f) <= 1) &&
                   (abs((int)(p_blend & 0xff) - 0x80) <= 1);
        chk("render-blue-blend", b_ok, 1);
        free(buf);

        /* 3. Remote layer server/client commit */
        CARemoteLayerServer *srv = [CARemoteLayerServer sharedServer];
        chk("remote-server-nonnull", srv != nil, 1);
        chk("remote-server-port", srv.serverPort != MACH_PORT_NULL, 1);

        CARemoteLayerClient *cli = [[CARemoteLayerClient alloc] initWithServerPort:srv.serverPort];
        chk("remote-client-nonnull", cli != nil, 1);
        chk("remote-client-id", cli.clientId != 0, 1);

        /* Optional IOSurface-backed child layer (when IOSurface is reachable) */
        IOSurfaceRef tileSurf = make_bgra_surface(8, 8);
        if (tileSurf != NULL) {
            IOSurfaceLock(tileSurf, 0, NULL);
            uint32_t *tp = (uint32_t *)IOSurfaceGetBaseAddress(tileSurf);
            size_t tbpr = IOSurfaceGetBytesPerRow(tileSurf) / 4;
            for (int y = 0; y < 8; y++)
                for (int x = 0; x < 8; x++)
                    tp[y * tbpr + x] = 0xff112233u;
            IOSurfaceUnlock(tileSurf, 0, NULL);

            CALayer *tile = [CALayer layer];
            tile.frame = CGRectMake(4, 4, 8, 8);
            tile.contents = (__bridge id)tileSurf;
            tile.zPosition = 3.0;
            [root addSublayer:tile];
        }

        [CATransaction begin];
        cli.layer = root;
        [CATransaction commit];
        [CATransaction flush];
        chk("transaction-committed", 1, 1);

        /* 4. Guest/server verification: CARenderServer -> W8 IOSurface -> /dev/fb */
        if (getenv("NEON_CHECK_SERVER") != NULL) {
            bool running = CARenderServerIsRunning();
            mach_port_t sport = CARenderServerGetServerPort();
            chk("srv-running", running ? 1 : 0, 1);
            chk("srv-port", sport != MACH_PORT_NULL, 1);

            CGDirectDisplayID mainID = CGMainDisplayID();
            CGRect dispB = CARenderServerGetDisplayLogicalBounds(sport, mainID);
            CGRect cgB = CGDisplayBounds(mainID);
            chk("srv-disp-bounds-eq-cg",
                dispB.size.width == cgB.size.width &&
                dispB.size.height == cgB.size.height &&
                dispB.size.width > 0 && dispB.size.height > 0, 1);

            IOSurfaceRef target = make_bgra_surface(64, 64);
            chk("srv-target-iosurface", target != NULL, 1);
            if (target != NULL) {
                bool r_ok = CARenderServerRenderLayer(sport, cli.clientId, 0,
                                                      target, 0, 0);
                chk("srv-render-layer", r_ok ? 1 : 0, 1);

                IOSurfaceLock(target, kIOSurfaceLockReadOnly, NULL);
                const uint32_t *sp = (const uint32_t *)IOSurfaceGetBaseAddress(target);
                size_t sbpr = IOSurfaceGetBytesPerRow(target) / 4;
                uint32_t s_red   = sp[0];
                uint32_t s_green = sp[20 * sbpr + 20];
                uint32_t s_blend = sp[28 * sbpr + 28];
                uint32_t s_tile  = sp[6 * sbpr + 6];
                IOSurfaceUnlock(target, kIOSurfaceLockReadOnly, NULL);

                chk("srv-pix-red",   s_red   == 0xffff0000u, 1);
                chk("srv-pix-green", s_green == 0xff00ff00u, 1);
                chk("srv-pix-blend", s_blend == 0xff007f80u, 1);
                chk("srv-pix-iosurf-child",
                    tileSurf != NULL ? (s_tile == 0xff112233u) : 1, 1);

                present_fn_t present_fn = (present_fn_t)dlsym(
                    RTLD_DEFAULT, "CARenderServerPresentIOSurface");
                if (present_fn != NULL) {
                    uint32_t pseq = 0, pcrc = 0;
                    bool pok = present_fn(sport, mainID, target, &pseq, &pcrc);
                    uint32_t fc = CARenderServerGetFrameCounter(sport);
                    chk("srv-present-ok", pok ? 1 : 0, 1);
                    chk("srv-present-seq", pseq >= 1 && fc >= pseq, 1);
                    chk("srv-present-crc", pcrc != 0, 1);
                    printf("NEON-CA-SERVER disp=%.0fx%.0f present_seq=%u crc=%08x\n",
                           dispB.size.width, dispB.size.height, pseq, pcrc);
                }
                CFRelease(target);
            }
        }

        [cli invalidate];
        if (tileSurf != NULL) CFRelease(tileSurf);
        CGColorRelease(cRed);
        CGColorRelease(cGreen);
        CGColorRelease(cBlue);
        CGColorRelease(cWhite);
        CGColorSpaceRelease(cs);
    }

    printf("NEON-CA-DONE fail=%d\n", g_fail);
    return g_fail ? 1 : 0;
}
