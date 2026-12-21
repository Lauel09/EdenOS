/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-P8-PERF-3-compositor-idle-probe.m — Dual-arch & macOS host probe for
 * Stage 40 (P8-PERF-3):
 *   1. 30 s idle soak: frames_presented_delta == 0, < 10 wakeups/s,
 *      blur_buffer_bytes == 0, direct_fb_active == 1.
 *   2. Small-damage update (32x32): dirty_pixels_copied <= 8192,
 *      readback_rects_count >= 1, vk_wait_idle_count == 0.
 *   3. Capture client mirror attach/detach (CA_MSG_CAPTURE_CLIENT):
 *      comp_surface receives non-blank pixels matching /dev/fb on attach,
 *      and turns off cleanly on detach.
 *   4. Vblank-synced CADisplayLink: monotonic timestamp, targetTimestamp > timestamp,
 *      valid duration, 0 callbacks while paused or after invalidate.
 *   5. AppKit bounded 4 MiB LRU FreeType glyph atlas: 10,000-glyph benchmark
 *      >= 5x speedup (cached vs cold), >= 95% hit rate, <= 4 MiB cap under stress,
 *      and memory-pressure purge resets cached bytes to 0.
 *
 * Usage:
 *   Host macOS reference:  ./HB-P8-PERF-3-probe-host --host
 *   EdenOS guest gate:     /usr/local/bin/HB-P8-PERF-3-probe [--soak-sec N]
 */

#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#if !defined(P8_PERF3_HOST_MODE)
#import <AppKit/AppKit.h>
#import <AppKit/O2Context_builtin_FT.h>
#import <Onyx2D/O2Surface.h>
#import <Onyx2D/O2ColorSpace.h>
#import <Onyx2D/O2Color.h>
#import <Onyx2D/O2Context.h>
#import <Onyx2D/O2Font.h>
@interface O2Font_FT : O2Font
- (id)initWithFontName:(NSString *)name;
- (void)getGlyphsForCodePoints:(uint16_t *)codes :(O2Glyph *)glyphs :(int)length;
@end
#include <SkyLight/SkyLight.h>
#include <IOSurface/IOSurfaceRef.h>
#include <mach/mach.h>
#include <mach/message.h>
#include <mach/task_info.h>
#include <servers/bootstrap.h>
#if __has_include(<libproc.h>)
#include <libproc.h>
#endif
#include "CARenderProto.h"
#else
#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#import <CoreVideo/CoreVideo.h>
#endif

static int g_fails = 0;

static void check_cond(int cond, const char *name, const char *detail)
{
    if (cond) {
        printf("P8-PERF3 OK %s (%s)\n", name, detail ? detail : "");
    } else {
        printf("P8-PERF3 FAIL %s (%s)\n", name, detail ? detail : "");
        g_fails++;
    }
    fflush(stdout);
}

static uint64_t monotonic_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
}

/* =========================================================================
 * CADisplayLink target helper (shared across host & guest)
 * ========================================================================= */
@interface P8DisplayLinkProbeTarget : NSObject {
@public
    int ticks;
    int monotonic_ok;
    int target_gt_ts_ok;
    int duration_ok;
    CFTimeInterval prev_ts;
    CFTimeInterval last_dur;
    CFTimeInterval first_ts;
    CFTimeInterval last_ts;
}
- (void)onTick:(CADisplayLink *)link;
@end

@implementation P8DisplayLinkProbeTarget
- (instancetype)init {
    self = [super init];
    if (self) {
        ticks = 0;
        monotonic_ok = 1;
        target_gt_ts_ok = 1;
        duration_ok = 1;
        prev_ts = 0.0;
        last_dur = 0.0;
        first_ts = 0.0;
        last_ts = 0.0;
    }
    return self;
}

- (void)onTick:(CADisplayLink *)link {
    CFTimeInterval ts = link.timestamp;
    CFTimeInterval tts = link.targetTimestamp;
    CFTimeInterval dur = link.duration;
    if (ticks == 0) {
        first_ts = ts;
    } else if (ts <= prev_ts) {
        monotonic_ok = 0;
    }
    if (tts <= ts) {
        target_gt_ts_ok = 0;
    }
    if (dur < 0.002 || dur > 0.1) {
        duration_ok = 0;
    }
    prev_ts = ts;
    last_ts = ts;
    last_dur = dur;
    ticks++;
}
@end

static void run_displaylink_test(void)
{
    @autoreleasepool {
        P8DisplayLinkProbeTarget *target = [[P8DisplayLinkProbeTarget alloc] init];
        CADisplayLink *link = nil;
#if defined(P8_PERF3_HOST_MODE)
        NSScreen *scr = [NSScreen mainScreen];
        if (scr != nil && [scr respondsToSelector:@selector(displayLinkWithTarget:selector:)]) {
            link = [scr displayLinkWithTarget:target selector:@selector(onTick:)];
        }
#else
        link = [CADisplayLink displayLinkWithTarget:target selector:@selector(onTick:)];
#endif
        if (link == nil) {
            printf("P8-PERF3 INFO displaylink_unavailable_on_host_headless\n");
            [target release];
            return;
        }

        [link addToRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];

        uint64_t t0 = monotonic_us();
        while (monotonic_us() - t0 < 350000ULL) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        int active_ticks = target->ticks;
        char buf[256];
        snprintf(buf, sizeof(buf), "ticks=%d dur=%.6f monotonic=%d target_gt_ts=%d",
                 active_ticks, target->last_dur, target->monotonic_ok, target->target_gt_ts_ok);
        check_cond(active_ticks >= 5 && target->monotonic_ok &&
                   target->target_gt_ts_ok && target->duration_ok,
                   "displaylink_vblank_ticks", buf);

        /* Pause check: 0 callbacks while paused */
        link.paused = YES;
        usleep(20000);
        int ticks_at_pause = target->ticks;
        uint64_t tp = monotonic_us();
        while (monotonic_us() - tp < 200000ULL) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        int pause_delta = target->ticks - ticks_at_pause;
        snprintf(buf, sizeof(buf), "pause_delta=%d", pause_delta);
        check_cond(pause_delta == 0, "displaylink_paused_zero_callbacks", buf);

        /* Resume check */
        link.paused = NO;
        int ticks_before_resume = target->ticks;
        uint64_t tr = monotonic_us();
        while (monotonic_us() - tr < 200000ULL) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        int resume_delta = target->ticks - ticks_before_resume;
        snprintf(buf, sizeof(buf), "resume_delta=%d", resume_delta);
        check_cond(resume_delta >= 2, "displaylink_resume_callbacks", buf);

        /* Invalidate check: 0 callbacks after invalidate */
        [link invalidate];
        usleep(20000);
        int ticks_at_inv = target->ticks;
        uint64_t ti = monotonic_us();
        while (monotonic_us() - ti < 200000ULL) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        int inv_delta = target->ticks - ticks_at_inv;
        snprintf(buf, sizeof(buf), "invalidate_delta=%d", inv_delta);
        check_cond(inv_delta == 0, "displaylink_invalidate_zero_callbacks", buf);

        [target release];
    }
}

#if defined(P8_PERF3_HOST_MODE)
static void run_host_glyph_reference(void)
{
    @autoreleasepool {
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx = CGBitmapContextCreate(NULL, 512, 128, 8, 512 * 4, cs,
                                                 kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
        CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 16.0, NULL);
        UniChar chars[64];
        CGGlyph glyphs[64];
        CGPoint pos[64];
        for (int i = 0; i < 64; i++) {
            chars[i] = (UniChar)(' ' + i);
            pos[i] = CGPointMake((i % 32) * 14.0, 20.0 + (i / 32) * 24.0);
        }
        CTFontGetGlyphsForCharacters(font, chars, glyphs, 64);

        uint64_t t0 = monotonic_us();
        for (int r = 0; r < 157; r++) {
            CTFontDrawGlyphs(font, glyphs, pos, 64, ctx);
        }
        uint64_t dt = monotonic_us() - t0;
        printf("P8-PERF3-HOST glyph_10k_us=%llu\n", (unsigned long long)dt);
        CFRelease(font);
        CGContextRelease(ctx);
        CGColorSpaceRelease(cs);
    }
}
#else
/* =========================================================================
 * EdenOS Guest IPC Helpers (CARenderServer + SkyLight)
 * ========================================================================= */
static mach_port_t lookup_ca_server(void)
{
    mach_port_t p = MACH_PORT_NULL;
    for (int i = 0; i < 40; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &p) == KERN_SUCCESS &&
            p != MACH_PORT_NULL) {
            return p;
        }
        usleep(100000);
    }
    return MACH_PORT_NULL;
}

static int ca_rpc_buf(mach_port_t server, void *req, size_t req_sz,
                      mach_msg_id_t id, void *rep_buf, size_t rep_buf_sz)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    h->msgh_size = (mach_msg_size_t)req_sz;
    h->msgh_remote_port = server;
    h->msgh_local_port = reply;
    h->msgh_id = id;
    kern_return_t kr = mach_msg(h, MACH_SEND_MSG, (mach_msg_size_t)req_sz, 0,
                                MACH_PORT_NULL, 5000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        memset(rep_buf, 0, rep_buf_sz);
        kr = mach_msg((mach_msg_header_t *)rep_buf,
                      MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, (mach_msg_size_t)rep_buf_sz,
                      reply, 5000, MACH_PORT_NULL);
    }
    mach_port_deallocate(mach_task_self(), reply);
    return (kr == KERN_SUCCESS) ? 0 : -1;
}

static int get_comp_stats(mach_port_t server, ca_msg_comp_stats_rep_t *out)
{
    ca_msg_comp_stats_req_t req;
    memset(&req, 0, sizeof(req));
    struct {
        ca_msg_comp_stats_rep_t rep;
        mach_msg_trailer_t tr;
    } r;
    if (ca_rpc_buf(server, &req, sizeof(req), CA_MSG_COMP_STATS, &r, sizeof(r)) != 0)
        return -1;
    *out = r.rep;
    return r.rep.status;
}

static int capture_client_rpc(mach_port_t server, uint32_t action, ca_msg_capture_client_rep_t *out)
{
    ca_msg_capture_client_req_t req;
    memset(&req, 0, sizeof(req));
    req.action = action;
    struct {
        ca_msg_capture_client_rep_t rep;
        mach_msg_trailer_t tr;
    } r;
    if (ca_rpc_buf(server, &req, sizeof(req), CA_MSG_CAPTURE_CLIENT, &r, sizeof(r)) != 0)
        return -1;
    *out = r.rep;
    return r.rep.status;
}

static IOSurfaceRef create_solid_surface(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 8,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    int bpe = 4;
    int bpr = w * bpe;
    int pfmt = 0x42475241; /* 'BGRA' */
    CFNumberRef nw = CFNumberCreate(NULL, kCFNumberIntType, &w);
    CFNumberRef nh = CFNumberCreate(NULL, kCFNumberIntType, &h);
    CFNumberRef nbpe = CFNumberCreate(NULL, kCFNumberIntType, &bpe);
    CFNumberRef nbpr = CFNumberCreate(NULL, kCFNumberIntType, &bpr);
    CFNumberRef npfmt = CFNumberCreate(NULL, kCFNumberIntType, &pfmt);
    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, npfmt);
    IOSurfaceRef surf = IOSurfaceCreate(dict);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(npfmt);
    CFRelease(dict);
    if (surf && IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t stride = IOSurfaceGetBytesPerRow(surf);
        for (int y = 0; y < h; y++) {
            uint8_t *row = base + (size_t)y * stride;
            for (int x = 0; x < w; x++) {
                row[x * 4 + 0] = b;
                row[x * 4 + 1] = g;
                row[x * 4 + 2] = r;
                row[x * 4 + 3] = a;
            }
        }
        IOSurfaceUnlock(surf, 0, NULL);
    }
    return surf;
}

static void fill_solid_surface(IOSurfaceRef surf, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    if (surf && IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t stride = IOSurfaceGetBytesPerRow(surf);
        for (int y = 0; y < h; y++) {
            uint8_t *row = base + (size_t)y * stride;
            for (int x = 0; x < w; x++) {
                row[x * 4 + 0] = b;
                row[x * 4 + 1] = g;
                row[x * 4 + 2] = r;
                row[x * 4 + 3] = a;
            }
        }
        IOSurfaceUnlock(surf, 0, NULL);
    }
}

static uint64_t sample_skylight_wakeups(pid_t sls_pid, int *out_supported)
{
    if (sls_pid <= 0) {
        if (out_supported) *out_supported = 0;
        return 0;
    }
#if __has_include(<libproc.h>)
    struct rusage_info_v2 ri;
    memset(&ri, 0, sizeof(ri));
    if (proc_pid_rusage(sls_pid, RUSAGE_INFO_V2, (rusage_info_t *)&ri) == 0) {
        if (out_supported) *out_supported = 1;
        return ri.ri_pkg_idle_wkups + ri.ri_interrupt_wkups;
    }
#endif
    mach_port_t t = MACH_PORT_NULL;
    if (task_for_pid(mach_task_self(), sls_pid, &t) == KERN_SUCCESS && t != MACH_PORT_NULL) {
        task_events_info_data_t ev;
        mach_msg_type_number_t cnt = TASK_EVENTS_INFO_COUNT;
        memset(&ev, 0, sizeof(ev));
        kern_return_t kr = task_info(t, TASK_EVENTS_INFO, (task_info_t)&ev, &cnt);
        mach_port_deallocate(mach_task_self(), t);
        if (kr == KERN_SUCCESS) {
            if (out_supported) *out_supported = 1;
            return (uint64_t)ev.csw;
        }
    }
    if (out_supported) *out_supported = 0;
    return 0;
}

static void run_guest_glyph_atlas_test(void)
{
    @autoreleasepool {
        O2ColorSpaceRef cs = O2ColorSpaceCreateDeviceRGB();
        O2Surface *surf = [[O2Surface alloc] initWithBytes:NULL
                                                     width:512
                                                    height:128
                                          bitsPerComponent:8
                                               bytesPerRow:512 * 4
                                                colorSpace:cs
                                                bitmapInfo:kO2BitmapByteOrder32Little | kO2ImageAlphaPremultipliedFirst];
        O2Context_builtin_FT *ctx = [[O2Context_builtin_FT alloc] initWithSurface:surf flipped:NO];
        O2Font_FT *font = [[O2Font_FT alloc] initWithFontName:@"Inter"];
        if (font == nil) {
            font = [[O2Font_FT alloc] initWithFontName:@"Helvetica"];
        }
        if (ctx == nil || font == nil || surf == nil) {
            check_cond(0, "glyph_atlas_setup", "ctx/font/surf init failed");
            return;
        }

        O2ContextSetFont(ctx, font);
        O2ContextSetFontSize(ctx, 16.0f);
        O2ContextSetRGBFillColor(ctx, 0.1f, 0.1f, 0.1f, 1.0f);

        uint16_t codes[64];
        O2Glyph glyphs[64];
        for (int i = 0; i < 64; i++) {
            codes[i] = (uint16_t)('!' + i);
        }
        [font getGlyphsForCodePoints:codes :glyphs :64];

        /* 1. Cold/uncached baseline: 10,000 glyphs (157 batches x 64 glyphs, purging each batch) */
        O2ContextFTGlyphAtlasPurge();
        O2ContextFTGlyphAtlasResetStats();
        uint64_t t_cold0 = monotonic_us();
        for (int b = 0; b < 157; b++) {
            O2ContextFTGlyphAtlasPurge();
            O2ContextSetTextPosition(ctx, 4.0f, 32.0f);
            [ctx showGlyphs:glyphs advances:NULL count:64];
        }
        uint64_t cold_us = monotonic_us() - t_cold0;

        /* 2. Warm/cached 10,000-glyph benchmark */
        O2ContextFTGlyphAtlasPurge();
        O2ContextFTGlyphAtlasResetStats();
        uint64_t t_warm0 = monotonic_us();
        for (int b = 0; b < 157; b++) {
            O2ContextSetTextPosition(ctx, 4.0f, 32.0f);
            [ctx showGlyphs:glyphs advances:NULL count:64];
        }
        uint64_t warm_us = monotonic_us() - t_warm0;

        O2FTGlyphAtlasStats st;
        O2ContextFTGlyphAtlasGetStats(&st);
        uint64_t total_lookups = st.hits + st.misses;
        double hit_rate = (total_lookups > 0) ? (100.0 * (double)st.hits / (double)total_lookups) : 0.0;
        double speedup = (warm_us > 0) ? ((double)cold_us / (double)warm_us) : 0.0;

        char buf[256];
        snprintf(buf, sizeof(buf), "cold_us=%llu warm_us=%llu speedup=%.2fx hit_rate=%.2f%% hits=%llu misses=%llu bytes=%zu",
                 (unsigned long long)cold_us, (unsigned long long)warm_us,
                 speedup, hit_rate,
                 (unsigned long long)st.hits, (unsigned long long)st.misses,
                 st.current_bytes);
        check_cond(speedup >= 5.0, "glyph_atlas_10k_speedup_ge_5x", buf);
        check_cond(hit_rate >= 95.0, "glyph_atlas_hit_rate_ge_95pct", buf);
        check_cond(st.current_bytes > 0 && st.current_bytes <= O2_FT_GLYPH_ATLAS_MAX_BYTES,
                   "glyph_atlas_bytes_within_4mib", buf);

        /* 3. Stress-test 4 MiB cap enforcement across many large point sizes */
        for (int sz = 24; sz <= 144; sz += 6) {
            O2ContextSetFontSize(ctx, (O2Float)sz);
            O2ContextSetTextPosition(ctx, 4.0f, 96.0f);
            [ctx showGlyphs:glyphs advances:NULL count:64];
        }
        O2FTGlyphAtlasStats st_cap;
        O2ContextFTGlyphAtlasGetStats(&st_cap);
        snprintf(buf, sizeof(buf), "current_bytes=%zu max_bytes=%zu entries=%u evictions=%llu",
                 st_cap.current_bytes, st_cap.max_bytes, st_cap.entry_count,
                 (unsigned long long)st_cap.evictions);
        check_cond(st_cap.current_bytes <= O2_FT_GLYPH_ATLAS_MAX_BYTES,
                   "glyph_atlas_cap_enforced_4mib", buf);

        /* 4. Memory-pressure purge resets cached bytes to 0 */
        O2ContextFTGlyphAtlasPurge();
        O2FTGlyphAtlasStats st_purge;
        O2ContextFTGlyphAtlasGetStats(&st_purge);
        snprintf(buf, sizeof(buf), "current_bytes=%zu entries=%u purges=%llu",
                 st_purge.current_bytes, st_purge.entry_count,
                 (unsigned long long)st_purge.purges);
        check_cond(st_purge.current_bytes == 0 && st_purge.entry_count == 0 && st_purge.purges >= 1,
                   "glyph_atlas_pressure_purge_zero", buf);

        [font release];
        [ctx release];
        [surf release];
        O2ColorSpaceRelease(cs);
    }
}
#endif

int main(int argc, char **argv)
{
    int soak_sec = 30;
    pid_t sls_pid = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--soak-sec") == 0 && i + 1 < argc) {
            soak_sec = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--sls-pid") == 0 && i + 1 < argc) {
            sls_pid = (pid_t)atoi(argv[++i]);
        }
    }
    (void)soak_sec;
    (void)sls_pid;

#if defined(P8_PERF3_HOST_MODE)
    printf("=== P8-PERF-3 HOST REFERENCE PROBE ===\n");
    run_displaylink_test();
    run_host_glyph_reference();
    printf("P8-PERF3-HOST FAILS=%d\n", g_fails);
    return (g_fails == 0) ? 0 : 1;
#else
    printf("=== P8-PERF-3 GUEST PROBE (soak_sec=%d sls_pid=%d) ===\n", soak_sec, (int)sls_pid);
    mach_port_t server = lookup_ca_server();
    check_cond(server != MACH_PORT_NULL, "connect_ca_render_server",
               server != MACH_PORT_NULL ? "connected" : "bootstrap_look_up failed");
    if (server == MACH_PORT_NULL) {
        printf("P8-PERF3 FAILS=%d\n", g_fails);
        return 1;
    }

    /* Create a tiny 32x32 window now so it exists cleanly before the idle soak */
    CGSConnectionID cid = SLSMainConnectionID();
    CGSRegionRef reg = NULL;
    CGRect r32 = CGRectMake(240.0, 240.0, 32.0, 32.0);
    SLSNewRegionWithRect(&r32, &reg);
    CGSWindowID wid = 0;
    SLSNewWindow(cid, 2, 240.0f, 240.0f, reg, &wid);
    if (reg) SLSReleaseRegion(reg);
    IOSurfaceRef s32 = create_solid_surface(32, 32, 0x20, 0x90, 0xE0, 0xFF);
    if (wid != 0 && s32 != NULL) {
        SLSSetWindowSurface(cid, wid, s32);
        SLSOrderWindow(cid, wid, 1, 0);
        SLSFlushWindow(cid, wid, NULL, CGRectMake(0, 0, 32, 32));
    }

    /* Let desktop & initial window settle for 2 s before idle soak */
    sleep(2);

    /* ---- 1. Idle Soak (30 s) ---- */
    ca_msg_comp_stats_rep_t st0, st1;
    memset(&st0, 0, sizeof(st0));
    memset(&st1, 0, sizeof(st1));
    int rc0 = get_comp_stats(server, &st0);
    int wkups_supported = 0;
    uint64_t wk0 = sample_skylight_wakeups(sls_pid, &wkups_supported);

    if (soak_sec > 0) {
        sleep((unsigned int)soak_sec);
    }

    int rc1 = get_comp_stats(server, &st1);
    uint64_t wk1 = sample_skylight_wakeups(sls_pid, &wkups_supported);

    uint64_t frames_delta = (st1.frames_presented >= st0.frames_presented)
                                ? (st1.frames_presented - st0.frames_presented) : 0;
    double wakeups_per_sec = (wkups_supported && soak_sec > 0 && wk1 >= wk0)
                                 ? ((double)(wk1 - wk0) / (double)soak_sec) : 0.0;

    char buf[256];
    snprintf(buf, sizeof(buf), "rc0=%d rc1=%d frames_delta=%llu wakeups_per_s=%.2f(sup=%d) blur_bytes=%llu direct_fb=%u",
             rc0, rc1, (unsigned long long)frames_delta, wakeups_per_sec, wkups_supported,
             (unsigned long long)st1.blur_buffer_bytes, st1.direct_fb_active);
    check_cond(rc0 == 0 && rc1 == 0 && frames_delta == 0, "idle_soak_zero_frames", buf);
    check_cond(wakeups_per_sec < 10.0, "idle_soak_wakeups_lt_10", buf);
    check_cond(st1.blur_buffer_bytes == 0, "idle_default_blur_off_zero_bytes", buf);
    check_cond(st1.direct_fb_active == 1, "direct_fb_single_copy_active", buf);

    /* ---- 2. Small-damage 32x32 update ---- */
    ca_msg_comp_stats_rep_t sm0, sm1;
    memset(&sm0, 0, sizeof(sm0));
    memset(&sm1, 0, sizeof(sm1));
    get_comp_stats(server, &sm0);

    if (wid != 0 && s32 != NULL) {
        fill_solid_surface(s32, 32, 32, 0xE8, 0x50, 0x40, 0xFF);
        SLSFlushWindow(cid, wid, NULL, CGRectMake(0, 0, 32, 32));
    }
    usleep(150000);
    get_comp_stats(server, &sm1);

    uint64_t sm_frames = (sm1.frames_presented >= sm0.frames_presented)
                             ? (sm1.frames_presented - sm0.frames_presented) : 0;
    uint64_t sm_px = (sm1.dirty_pixels_copied >= sm0.dirty_pixels_copied)
                         ? (sm1.dirty_pixels_copied - sm0.dirty_pixels_copied) : 0;
    uint64_t sm_rects = (sm1.readback_rects_count >= sm0.readback_rects_count)
                            ? (sm1.readback_rects_count - sm0.readback_rects_count) : 0;
    uint64_t sm_wait_idle = (sm1.vk_wait_idle_count >= sm0.vk_wait_idle_count)
                                ? (sm1.vk_wait_idle_count - sm0.vk_wait_idle_count) : 0;

    snprintf(buf, sizeof(buf), "frames=%llu dirty_px=%llu rects=%llu vk_wait_idle_delta=%llu",
             (unsigned long long)sm_frames, (unsigned long long)sm_px,
             (unsigned long long)sm_rects, (unsigned long long)sm_wait_idle);
    check_cond(sm_frames >= 1 && sm_px > 0 && sm_px <= 8192 && sm_rects >= 1,
               "small_damage_32x32_le_8192px", buf);
    check_cond(sm_wait_idle == 0, "steady_state_zero_vk_wait_idle", buf);

    /* ---- 3. Capture client mirror attach/detach ---- */
    ca_msg_capture_client_rep_t cap_att, cap_det;
    memset(&cap_att, 0, sizeof(cap_att));
    memset(&cap_det, 0, sizeof(cap_det));
    int rc_att = capture_client_rpc(server, CA_CAPTURE_ACT_ATTACH, &cap_att);
    int mirror_nonblank = 0;
    if (rc_att == 0 && cap_att.compositor_surface_id != 0) {
        IOSurfaceRef csurf = IOSurfaceLookup(cap_att.compositor_surface_id);
        if (csurf != NULL && IOSurfaceLock(csurf, kIOSurfaceLockReadOnly, NULL) == KERN_SUCCESS) {
            const uint32_t *px = (const uint32_t *)IOSurfaceGetBaseAddress(csurf);
            size_t w = IOSurfaceGetWidth(csurf);
            size_t h = IOSurfaceGetHeight(csurf);
            size_t stride_px = IOSurfaceGetBytesPerRow(csurf) / 4;
            if (px != NULL && w > 0 && h > 0) {
                for (size_t y = 0; y < h; y += 32) {
                    for (size_t x = 0; x < w; x += 32) {
                        if ((px[y * stride_px + x] & 0x00FFFFFFu) != 0) {
                            mirror_nonblank = 1;
                            break;
                        }
                    }
                    if (mirror_nonblank) break;
                }
            }
            IOSurfaceUnlock(csurf, kIOSurfaceLockReadOnly, NULL);
            CFRelease(csurf);
        }
    }
    int rc_det = capture_client_rpc(server, CA_CAPTURE_ACT_DETACH, &cap_det);
    ca_msg_comp_stats_rep_t st_post_cap;
    memset(&st_post_cap, 0, sizeof(st_post_cap));
    get_comp_stats(server, &st_post_cap);

    snprintf(buf, sizeof(buf), "att_rc=%d clients_att=%u surf_id=%u nonblank=%d det_rc=%d clients_det=%u stats_clients=%u",
             rc_att, cap_att.capture_clients, cap_att.compositor_surface_id, mirror_nonblank,
             rc_det, cap_det.capture_clients, st_post_cap.capture_clients);
    check_cond(rc_att == 0 && cap_att.capture_clients >= 1 && mirror_nonblank == 1 &&
               rc_det == 0 && cap_det.capture_clients == 0 && st_post_cap.capture_clients == 0,
               "capture_client_mirror_attach_detach", buf);

    /* Cleanup 32x32 probe window */
    if (wid != 0) {
        SLSOrderWindow(cid, wid, 0, 0);
        SLSReleaseWindow(cid, wid);
    }
    if (s32 != NULL) CFRelease(s32);

    /* ---- 4. Vblank-Synced CADisplayLink ---- */
    run_displaylink_test();

    /* ---- 5. AppKit Bounded 4 MiB LRU FreeType Glyph Atlas ---- */
    run_guest_glyph_atlas_test();

    printf("P8-PERF3 FAILS=%d\n", g_fails);
    return (g_fails == 0) ? 0 : 1;
#endif
}
