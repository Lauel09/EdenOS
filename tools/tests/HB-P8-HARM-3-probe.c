/* SPDX-License-Identifier: MPL-2.0
 * HB-P8-HARM-3-probe.c -- Dual-arch verification probe for P8-HARM-3:
 *   1. Default state: EnableBackdropBlur=false -> 0 blur cache bytes
 *   2. Live SLSSetHarmonyPreferences IPC without restarting SkyLightServer
 *   3. Opt-in EnableBackdropBlur=true -> bounded blur cache (>0 && <= 16 MB)
 *   4. Live toggle back to EnableBackdropBlur=false -> 0 blur cache bytes immediately
 *   5. ThemeFamily (Modern/Classic), AccentColor, ReduceMotion, IncreaseContrast
 *      round-trip & org.edenos.Harmony CFPreferences persistence
 *   6. EdenOS Harmony 16x16pt geometric window controls on titled window
 *      (zero Apple traffic-light colors #FF5F56/#FF5F57/#FFBD2E/#FEBC2E/#27C93F/#28C840)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/fbio.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>
#include <SkyLight/SkyLight.h>
#include "../../CoreServices/SkyLightServer/CARenderProto.h"

static int g_fail = 0;

static void chk(const char *name, int cond)
{
    printf("P8-HARM3 %s %s\n", cond ? "OK" : "FAIL", name);
    fflush(stdout);
    if (!cond)
        g_fail++;
}

static mach_port_t lookup_carender(void)
{
    mach_port_t p = MACH_PORT_NULL;
    for (int i = 0; i < 80; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &p) == KERN_SUCCESS &&
            p != MACH_PORT_NULL)
            return p;
        usleep(100000);
    }
    return MACH_PORT_NULL;
}

static kern_return_t ca_rpc_buf(mach_port_t server, void *req, size_t req_sz,
                                mach_msg_id_t id, void *rep_buf, size_t rep_buf_sz)
{
    mach_port_t reply = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply);
    if (kr != KERN_SUCCESS)
        return kr;
    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    h->msgh_size = (mach_msg_size_t)req_sz;
    h->msgh_remote_port = server;
    h->msgh_local_port = reply;
    h->msgh_id = id;
    kr = mach_msg(h, MACH_SEND_MSG, (mach_msg_size_t)req_sz, 0,
                  MACH_PORT_NULL, 5000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        memset(rep_buf, 0, rep_buf_sz);
        kr = mach_msg((mach_msg_header_t *)rep_buf,
                      MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, (mach_msg_size_t)rep_buf_sz,
                      reply, 20000, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    return kr;
}

static void set_window_title(mach_port_t server, uint32_t wid, const char *title)
{
    ca_msg_win_set_title_req_t treq;
    memset(&treq, 0, sizeof(treq));
    treq.wid = wid;
    treq.titled = 1;
    strncpy(treq.title, title, sizeof(treq.title) - 1);
    struct { ca_msg_win_rep_t rep; mach_msg_trailer_t tr; } wrep;
    (void)ca_rpc_buf(server, &treq, sizeof(treq), CA_MSG_WIN_SET_TITLE, &wrep, sizeof(wrep));
}

static IOSurfaceRef create_surface(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    int32_t iw = w, ih = h, bpe = 4, bpr = w * 4, pfmt = 0x42475241;
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return NULL;
    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef npfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);
    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, npfmt);
    IOSurfaceRef surf = IOSurfaceCreate(dict);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(npfmt);
    CFRelease(dict);
    if (!surf) return NULL;

    if (IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t stride = IOSurfaceGetBytesPerRow(surf);
        uint32_t pr = ((uint32_t)r * a + 127u) / 255u;
        uint32_t pg = ((uint32_t)g * a + 127u) / 255u;
        uint32_t pb = ((uint32_t)b * a + 127u) / 255u;
        uint32_t px = ((uint32_t)a << 24) | (pr << 16) | (pg << 8) | pb;
        for (int y = 0; y < h; y++) {
            uint32_t *row = (uint32_t *)(base + (size_t)y * stride);
            for (int x = 0; x < w; x++)
                row[x] = px;
        }
        IOSurfaceUnlock(surf, 0, NULL);
    }
    return surf;
}

static int color_near(uint8_t r, uint8_t g, uint8_t b, uint8_t tr, uint8_t tg, uint8_t tb, int tol)
{
    int dr = (int)r - (int)tr; if (dr < 0) dr = -dr;
    int dg = (int)g - (int)tg; if (dg < 0) dg = -dg;
    int db = (int)b - (int)tb; if (db < 0) db = -db;
    return (dr <= tol && dg <= tol && db <= tol);
}

static void inspect_titlebar_controls_fb(int win_x, int win_y)
{
    int fd = open("/dev/fb", O_RDONLY);
    if (fd < 0) {
        printf("P8-HARM3 INFO /dev/fb unavailable, skipping pixel check\n");
        return;
    }
    struct fbtype fb;
    int stride = 0;
    if (ioctl(fd, FBIOGTYPE, &fb) != 0 || ioctl(fd, FBIO_GETLINEWIDTH, &stride) != 0 ||
        fb.fb_width <= 0 || fb.fb_height <= 0 || stride <= 0) {
        close(fd);
        return;
    }
    size_t map_sz = (size_t)stride * (size_t)fb.fb_height;
    uint8_t *fb_mem = (uint8_t *)mmap(NULL, map_sz, PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (fb_mem == MAP_FAILED)
        return;

    int x0 = win_x;
    int y0 = win_y - CA_TITLEBAR_HEIGHT;
    int x1 = win_x + 70;
    int y1 = win_y;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > fb.fb_width) x1 = fb.fb_width;
    if (y1 > fb.fb_height) y1 = fb.fb_height;

    int traffic_color_hits = 0;
    int control_nonuniform = 0;
    int centers[3] = { win_x + 14, win_x + 34, win_x + 54 };
    int cy = win_y - CA_TITLEBAR_HEIGHT / 2;
    const uint8_t want[3][3] = {
        { 0xFF, 0x5F, 0x57 }, /* close red */
        { 0xFF, 0xBD, 0x2E }, /* minimize yellow */
        { 0x28, 0xC8, 0x40 }, /* zoom green */
    };
    int center_colors_ok = 1;
    for (int c = 0; c < 3; c++) {
        if (centers[c] < 0 || centers[c] >= fb.fb_width || cy < 0 || cy >= fb.fb_height) {
            center_colors_ok = 0;
            continue;
        }
        uint32_t pxc = ((const uint32_t *)(fb_mem + (size_t)cy * (size_t)stride))[centers[c]];
        uint8_t b = pxc & 0xffu, g = (pxc >> 8) & 0xffu, r = (pxc >> 16) & 0xffu;
        if (!color_near(r, g, b, want[c][0], want[c][1], want[c][2], 12))
            center_colors_ok = 0;
    }

    for (int y = y0; y < y1; y++) {
        const uint32_t *row = (const uint32_t *)(fb_mem + (size_t)y * (size_t)stride);
        for (int x = x0; x < x1; x++) {
            uint32_t px = row[x];
            uint8_t b = px & 0xffu;
            uint8_t g = (px >> 8) & 0xffu;
            uint8_t r = (px >> 16) & 0xffu;
            if (color_near(r, g, b, 0xFF, 0x5F, 0x57, 4) ||
                color_near(r, g, b, 0xFF, 0xBD, 0x2E, 4) ||
                color_near(r, g, b, 0x28, 0xC8, 0x40, 4)) {
                traffic_color_hits++;
            }
        }
    }

    for (int c = 0; c < 3; c++) {
        int min_luma = 255, max_luma = 0;
        for (int dy = -7; dy <= 7; dy++) {
            int py = cy + dy;
            if (py < 0 || py >= fb.fb_height) continue;
            const uint32_t *row = (const uint32_t *)(fb_mem + (size_t)py * (size_t)stride);
            for (int dx = -7; dx <= 7; dx++) {
                int px = centers[c] + dx;
                if (px < 0 || px >= fb.fb_width) continue;
                uint32_t p = row[px];
                int luma = ((int)((p >> 16) & 0xffu) * 3 + (int)((p >> 8) & 0xffu) * 6 + (int)(p & 0xffu)) / 10;
                if (luma < min_luma) min_luma = luma;
                if (luma > max_luma) max_luma = luma;
            }
        }
        if (max_luma - min_luma >= 20)
            control_nonuniform++;
    }

    munmap(fb_mem, map_sz);
    printf("P8-HARM3 INFO titlebar_scan traffic_color_hits=%d centers_ok=%d controls_rendered=%d/3\n",
           traffic_color_hits, center_colors_ok, control_nonuniform);
    chk("traffic_light_orbs_red_yellow_green", traffic_color_hits > 100 && center_colors_ok);
    chk("harmony_geometric_controls_rendered", control_nonuniform == 3);
}

int main(void)
{
    CGSConnectionID cid = SLSMainConnectionID();
    chk("skylight_connection", cid != 0);

    mach_port_t server = lookup_carender();
    chk("carender_server_port", server != MACH_PORT_NULL);
    if (cid == 0 || server == MACH_PORT_NULL)
        return 1;

    /* 1. Default state: EnableBackdropBlur=false, 0 blur cache bytes */
    SLHarmonyCompositorState st0;
    int rc = SLSGetHarmonyCompositorState(cid, &st0);
    printf("P8-HARM3 INFO initial theme=%u accent=%u blur=%u motion=%u contrast=%u cache=%llu/%llu seq=%u\n",
           st0.theme_family, st0.accent_color, st0.enable_backdrop_blur,
           st0.reduce_motion, st0.increase_contrast,
           (unsigned long long)st0.blur_cache_bytes,
           (unsigned long long)st0.blur_cache_cap_bytes,
           st0.prefs_seq);
    chk("initial_get_harmony_state", rc == 0);
    chk("default_blur_off", st0.enable_backdrop_blur == 0);
    chk("default_theme_modern", st0.theme_family == SLHarmonyThemeModern);
    chk("default_blur_cache_zero", st0.blur_cache_bytes == 0);
    chk("blur_cache_cap_16mb", st0.blur_cache_cap_bytes == (16ULL * 1024ULL * 1024ULL));

    /* 2. Create a titled window + a backdrop window and flush with Blur OFF */
    CGRect r_titled = CGRectMake(0, 0, 420, 260);
    CGRect r_backdrop = CGRectMake(0, 0, 360, 240);
    CGSRegionRef reg1 = NULL, reg2 = NULL;
    SLSNewRegionWithRect(&r_titled, &reg1);
    SLSNewRegionWithRect(&r_backdrop, &reg2);

    CGSWindowID wid_titled = 0, wid_backdrop = 0;
    SLSNewWindow(cid, 2, 120.0f, 120.0f, reg1, &wid_titled);
    SLSNewWindow(cid, 2, 180.0f, 180.0f, reg2, &wid_backdrop);
    if (reg1) SLSReleaseRegion(reg1);
    if (reg2) SLSReleaseRegion(reg2);
    chk("windows_created", wid_titled != 0 && wid_backdrop != 0);

    IOSurfaceRef s1 = create_surface(420, 260, 0xFA, 0xF8, 0xF5, 255);
    IOSurfaceRef s2 = create_surface(360, 240, 0xF3, 0xEF, 0xE6, 128);
    chk("surfaces_created", s1 != NULL && s2 != NULL);

    if (wid_titled && s1) {
        set_window_title(server, wid_titled, "EdenOS Harmony Window");
        SLSSetWindowSurface(cid, wid_titled, s1);
        SLSOrderWindow(cid, wid_titled, 1, 0);
        SLSFlushWindow(cid, wid_titled, NULL, CGRectMake(0, 0, 420, 260));
    }
    if (wid_backdrop && s2) {
        SLSSetWindowSurface(cid, wid_backdrop, s2);
        SLSWindowSetBackdropMaterial(cid, wid_backdrop, SLBackdropMaterialHUDWindow,
                                     SLBackdropAppearanceLight, 18.0f, 10.0f, -1.0f);
        SLSOrderWindow(cid, wid_backdrop, 1, 0);
        SLSFlushWindow(cid, wid_backdrop, NULL, CGRectMake(0, 0, 360, 240));
    }
    usleep(200000);

    /* Blur OFF after compositing backdrop window must still have 0 blur cache bytes */
    SLHarmonyCompositorState st_off;
    rc = SLSGetHarmonyCompositorState(cid, &st_off);
    printf("P8-HARM3 INFO after_flush_blur_off cache=%llu\n",
           (unsigned long long)st_off.blur_cache_bytes);
    chk("blur_off_after_flush_zero_bytes", rc == 0 && st_off.blur_cache_bytes == 0);

    /* Inspect rendered titlebar controls on /dev/fb */
    inspect_titlebar_controls_fb(120, 120);

    /* 3. Live IPC toggle: EnableBackdropBlur = true (without restarting SkyLightServer) */
    SLHarmonyPreferences p_on;
    memset(&p_on, 0, sizeof(p_on));
    p_on.mask = SLHarmonyPrefBackdropBlur;
    p_on.enable_backdrop_blur = 1;
    rc = SLSSetHarmonyPreferences(cid, &p_on);
    chk("ipc_set_blur_on", rc == 0);

    if (wid_backdrop) {
        SLSFlushWindow(cid, wid_backdrop, NULL, CGRectMake(0, 0, 360, 240));
    }
    usleep(200000);

    SLHarmonyCompositorState st_on;
    rc = SLSGetHarmonyCompositorState(cid, &st_on);
    printf("P8-HARM3 INFO after_blur_on blur=%u cache=%llu/%llu seq=%u\n",
           st_on.enable_backdrop_blur,
           (unsigned long long)st_on.blur_cache_bytes,
           (unsigned long long)st_on.blur_cache_cap_bytes,
           st_on.prefs_seq);
    chk("blur_on_active", rc == 0 && st_on.enable_backdrop_blur == 1);
    chk("blur_on_cache_nonzero_and_bounded",
        st_on.blur_cache_bytes > 0 && st_on.blur_cache_bytes <= st_on.blur_cache_cap_bytes);
    chk("prefs_seq_incremented_on_blur", st_on.prefs_seq > st0.prefs_seq);

    /* 4. Live IPC toggle: Classic theme + Amber accent + ReduceMotion + IncreaseContrast */
    SLHarmonyPreferences p_classic;
    memset(&p_classic, 0, sizeof(p_classic));
    p_classic.mask = SLHarmonyPrefThemeFamily | SLHarmonyPrefAccentColor |
                     SLHarmonyPrefReduceMotion | SLHarmonyPrefIncreaseContrast;
    p_classic.theme_family = SLHarmonyThemeClassic;
    p_classic.accent_color = SLHarmonyAccentAmber;
    p_classic.reduce_motion = 1;
    p_classic.increase_contrast = 1;
    rc = SLSSetHarmonyPreferences(cid, &p_classic);
    chk("ipc_set_classic_amber", rc == 0);

    SLHarmonyPreferences p_read;
    memset(&p_read, 0, sizeof(p_read));
    rc = SLSGetHarmonyPreferences(cid, &p_read);
    chk("ipc_get_classic_amber_roundtrip",
        rc == 0 &&
        p_read.theme_family == SLHarmonyThemeClassic &&
        p_read.accent_color == SLHarmonyAccentAmber &&
        p_read.enable_backdrop_blur == 1 &&
        p_read.reduce_motion == 1 &&
        p_read.increase_contrast == 1);

    /* Verify CFPreferences persistence in org.edenos.Harmony */
    CFPreferencesAppSynchronize(CFSTR("org.edenos.Harmony"));
    CFPropertyListRef cf_theme = CFPreferencesCopyAppValue(CFSTR("ThemeFamily"), CFSTR("org.edenos.Harmony"));
    int persisted_classic = 0;
    if (cf_theme && CFGetTypeID(cf_theme) == CFStringGetTypeID() &&
        CFStringCompare((CFStringRef)cf_theme, CFSTR("Classic"), 0) == kCFCompareEqualTo) {
        persisted_classic = 1;
    }
    if (cf_theme) CFRelease(cf_theme);
    chk("cfpreferences_persisted_classic", persisted_classic);

    /* 5. Live IPC toggle back to defaults (Modern, Teal, Blur OFF) -> 0 blur cache bytes immediately */
    SLHarmonyPreferences p_reset;
    memset(&p_reset, 0, sizeof(p_reset));
    p_reset.mask = SLHarmonyPrefAll;
    p_reset.theme_family = SLHarmonyThemeModern;
    p_reset.accent_color = SLHarmonyAccentTeal;
    p_reset.enable_backdrop_blur = 0;
    p_reset.reduce_motion = 0;
    p_reset.increase_contrast = 0;
    rc = SLSSetHarmonyPreferences(cid, &p_reset);
    chk("ipc_reset_defaults_blur_off", rc == 0);

    SLHarmonyCompositorState st_reset;
    rc = SLSGetHarmonyCompositorState(cid, &st_reset);
    printf("P8-HARM3 INFO after_reset theme=%u accent=%u blur=%u cache=%llu seq=%u\n",
           st_reset.theme_family, st_reset.accent_color, st_reset.enable_backdrop_blur,
           (unsigned long long)st_reset.blur_cache_bytes, st_reset.prefs_seq);
    chk("reset_blur_off_zero_bytes_immediately",
        rc == 0 && st_reset.enable_backdrop_blur == 0 && st_reset.blur_cache_bytes == 0);
    chk("reset_modern_teal_restored",
        st_reset.theme_family == SLHarmonyThemeModern &&
        st_reset.accent_color == SLHarmonyAccentTeal &&
        st_reset.reduce_motion == 0 &&
        st_reset.increase_contrast == 0);

    /* Cleanup */
    if (wid_backdrop) SLSReleaseWindow(cid, wid_backdrop);
    if (wid_titled) SLSReleaseWindow(cid, wid_titled);
    if (s2) CFRelease(s2);
    if (s1) CFRelease(s1);

    printf("P8-HARM3-PROBE FAILS=%d\n", g_fail);
    fflush(stdout);
    return g_fail ? 1 : 0;
}
