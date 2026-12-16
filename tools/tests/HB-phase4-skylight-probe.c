/* SPDX-License-Identifier: MPL-2.0
 * HB-phase4-skylight-probe.c -- Cold BULKTEST verification gate for Phase 4
 * Pillars C & D: live SkyLightServer LaunchDaemon + multi-window IOSurface
 * alpha-compositing to /dev/fb (GOP / virtio-gpu).
 *
 * Spawns 2 separate client processes (fork+exec) that draw distinct colored
 * rectangles (opaque red + 50%-alpha premultiplied blue) into non-global
 * IOSurface windows, attach via IOSurface Mach ports (SLSSetWindowSurface),
 * order front, flush via SLSFlushWindow, and verifies composited /dev/fb
 * pixels for background, single-window, alpha-blended overlap, z-order swap,
 * order-out hide, and non-black display output.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/fbio.h>
#include <sys/wait.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>
#include <SkyLight/SkyLight.h>

static int g_fail = 0;

static void chk(const char *name, int cond)
{
    printf("HB-SKY %s %s\n", cond ? "OK" : "FAIL", name);
    fflush(stdout);
    if (!cond)
        g_fail++;
}

static IOSurfaceRef create_nonglobal_bgra_surface(int w, int h)
{
    int32_t iw = w;
    int32_t ih = h;
    int32_t bpe = 4;
    int32_t bpr = w * 4;
    int32_t pfmt = 0x42475241; /* 'BGRA' */

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (dict == NULL)
        return NULL;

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
    CFRelease(nw);
    CFRelease(nh);
    CFRelease(nbpe);
    CFRelease(nbpr);
    CFRelease(npfmt);
    CFRelease(dict);
    return surf;
}

static void fill_surface_bgra(IOSurfaceRef surf, uint32_t bgra)
{
    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS)
        return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t w = IOSurfaceGetWidth(surf);
    size_t h = IOSurfaceGetHeight(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    if (base != NULL) {
        for (size_t y = 0; y < h; y++) {
            uint32_t *row = (uint32_t *)(base + y * bpr);
            for (size_t x = 0; x < w; x++)
                row[x] = bgra;
        }
    }
    IOSurfaceUnlock(surf, 0, NULL);
}

static int read_line_fd(int fd, char *buf, size_t cap)
{
    size_t n = 0;
    while (n + 1 < cap) {
        char c = 0;
        ssize_t r = read(fd, &c, 1);
        if (r <= 0)
            break;
        if (c == '\n')
            break;
        buf[n++] = c;
    }
    buf[n] = '\0';
    return (int)n;
}

static void write_str_fd(int fd, const char *s)
{
    size_t len = strlen(s);
    while (len > 0) {
        ssize_t w = write(fd, s, len);
        if (w <= 0)
            break;
        s += w;
        len -= (size_t)w;
    }
}

static int run_client(const char *role, int x, int y, int w, int h,
                      uint32_t bgra, int cmd_fd, int ack_fd)
{
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid == 0) {
        fprintf(stderr, "HB-SKY client %s: SLSMainConnectionID=0\n", role);
        write_str_fd(ack_fd, "ERR cid\n");
        return 1;
    }

    CGRect local_r = CGRectMake(0, 0, (CGFloat)w, (CGFloat)h);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&local_r, &rgn) != kSLSErrorSuccess || rgn == NULL) {
        write_str_fd(ack_fd, "ERR region\n");
        return 2;
    }

    CGSWindowID wid = 0;
    if (SLSNewWindow(cid, 5, (float)x, (float)y, rgn, &wid) != kSLSErrorSuccess || wid == 0) {
        SLSReleaseRegion(rgn);
        write_str_fd(ack_fd, "ERR newwin\n");
        return 3;
    }
    SLSReleaseRegion(rgn);

    IOSurfaceRef surf = create_nonglobal_bgra_surface(w, h);
    if (surf == NULL) {
        write_str_fd(ack_fd, "ERR surface\n");
        return 4;
    }
    fill_surface_bgra(surf, bgra);

    if (SLSSetWindowSurface(cid, wid, surf) != kSLSErrorSuccess) {
        CFRelease(surf);
        write_str_fd(ack_fd, "ERR setsurf\n");
        return 5;
    }

    if (SLSOrderWindow(cid, wid, kCGSOrderAbove, 0) != kSLSErrorSuccess) {
        CFRelease(surf);
        write_str_fd(ack_fd, "ERR order\n");
        return 6;
    }

    if (SLSFlushWindow(cid, wid, NULL, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h)) != kSLSErrorSuccess) {
        CFRelease(surf);
        write_str_fd(ack_fd, "ERR flush\n");
        return 7;
    }

    char msg[64];
    snprintf(msg, sizeof(msg), "READY %u\n", wid);
    write_str_fd(ack_fd, msg);

    char cmd[64];
    while (read_line_fd(cmd_fd, cmd, sizeof(cmd)) > 0) {
        if (strcmp(cmd, "RAISE") == 0) {
            int rc1 = SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);
            int rc2 = SLSFlushWindow(cid, wid, NULL, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h));
            write_str_fd(ack_fd, (rc1 == 0 && rc2 == 0) ? "OK\n" : "ERR raise\n");
        } else if (strcmp(cmd, "HIDE") == 0) {
            int rc1 = SLSOrderWindow(cid, wid, kCGSOrderOut, 0);
            int rc2 = SLSFlushWindow(cid, wid, NULL, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h));
            write_str_fd(ack_fd, (rc1 == 0 && rc2 == 0) ? "OK\n" : "ERR hide\n");
        } else if (strcmp(cmd, "EXIT") == 0) {
            SLSReleaseWindow(cid, wid);
            CFRelease(surf);
            write_str_fd(ack_fd, "BYE\n");
            return 0;
        }
    }

    SLSReleaseWindow(cid, wid);
    CFRelease(surf);
    return 0;
}

static void read_fb_rgb(const uint8_t *fb_map, uint32_t depth, uint32_t stride,
                        int x, int y, uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (depth == 32) {
        uint32_t p = *(const uint32_t *)(fb_map + (size_t)y * stride + (size_t)x * 4);
        *b = (uint8_t)(p & 0xffu);
        *g = (uint8_t)((p >> 8) & 0xffu);
        *r = (uint8_t)((p >> 16) & 0xffu);
    } else {
        uint16_t p = *(const uint16_t *)(fb_map + (size_t)y * stride + (size_t)x * 2);
        *r = (uint8_t)(((p >> 11) & 0x1fu) << 3);
        *g = (uint8_t)(((p >> 5) & 0x3fu) << 2);
        *b = (uint8_t)((p & 0x1fu) << 3);
    }
}

static int rgb_near(uint8_t r, uint8_t g, uint8_t b,
                    uint8_t er, uint8_t eg, uint8_t eb, int tol)
{
    int dr = (int)r - (int)er; if (dr < 0) dr = -dr;
    int dg = (int)g - (int)eg; if (dg < 0) dg = -dg;
    int db = (int)b - (int)eb; if (db < 0) db = -db;
    return dr <= tol && dg <= tol && db <= tol;
}

struct child_proc {
    pid_t pid;
    int to_child;
    int from_child;
};

static int spawn_client(const char *self, const char *role,
                        int x, int y, int w, int h, uint32_t bgra,
                        struct child_proc *out)
{
    int p2c[2], c2p[2];
    if (pipe(p2c) != 0 || pipe(c2p) != 0)
        return -1;
    pid_t pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        close(p2c[1]);
        close(c2p[0]);
        char sx[16], sy[16], sw[16], sh[16], sc[16], sfd0[16], sfd1[16];
        snprintf(sx, sizeof(sx), "%d", x);
        snprintf(sy, sizeof(sy), "%d", y);
        snprintf(sw, sizeof(sw), "%d", w);
        snprintf(sh, sizeof(sh), "%d", h);
        snprintf(sc, sizeof(sc), "0x%08x", bgra);
        snprintf(sfd0, sizeof(sfd0), "%d", p2c[0]);
        snprintf(sfd1, sizeof(sfd1), "%d", c2p[1]);
        char *argv[] = {
            (char *)self, "--client", (char *)role,
            sx, sy, sw, sh, sc, sfd0, sfd1, NULL
        };
        execv(self, argv);
        _exit(127);
    }
    close(p2c[0]);
    close(c2p[1]);
    out->pid = pid;
    out->to_child = p2c[1];
    out->from_child = c2p[0];
    return 0;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    if (argc == 10 && strcmp(argv[1], "--client") == 0) {
        const char *role = argv[2];
        int x = atoi(argv[3]);
        int y = atoi(argv[4]);
        int w = atoi(argv[5]);
        int h = atoi(argv[6]);
        uint32_t bgra = (uint32_t)strtoul(argv[7], NULL, 0);
        int cmd_fd = atoi(argv[8]);
        int ack_fd = atoi(argv[9]);
        return run_client(role, x, y, w, h, bgra, cmd_fd, ack_fd);
    }

    printf("HB-PHASE4-SKYLIGHT-BEGIN\n");

    /* 1. Verify live LaunchDaemon bootstrap endpoints */
    static const char *svcs[] = {
        "com.apple.windowserver.active",
        "com.apple.windowserver",
        "com.apple.CARenderServer",
        "com.apple.CoreDisplay.master",
    };
    for (size_t i = 0; i < sizeof(svcs) / sizeof(svcs[0]); i++) {
        mach_port_t p = MACH_PORT_NULL;
        kern_return_t kr = bootstrap_look_up(bootstrap_port, svcs[i], &p);
        char label[96];
        snprintf(label, sizeof(label), "bootstrap:%s", svcs[i]);
        chk(label, kr == KERN_SUCCESS && p != MACH_PORT_NULL);
        if (p != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), p);
    }

    /* 2. Discover /dev/fb geometry at runtime (no hardcoded display size) */
    int fbfd = open("/dev/fb", O_RDONLY);
    chk("fb-open", fbfd >= 0);
    if (fbfd < 0) {
        printf("HB-PHASE4-SKYLIGHT-FAIL fail=%d\n", g_fail);
        return 1;
    }

    struct fbtype fb;
    int stride = 0;
    memset(&fb, 0, sizeof(fb));
    int io_ok = (ioctl(fbfd, FBIOGTYPE, &fb) == 0 &&
                 ioctl(fbfd, FBIO_GETLINEWIDTH, &stride) == 0 &&
                 fb.fb_width > 0 && fb.fb_height > 0 &&
                 (fb.fb_depth == 32 || fb.fb_depth == 16) &&
                 stride >= fb.fb_width * (fb.fb_depth / 8));
    chk("fb-geometry", io_ok);
    if (!io_ok) {
        close(fbfd);
        printf("HB-PHASE4-SKYLIGHT-FAIL fail=%d\n", g_fail);
        return 1;
    }
    printf("HB-SKY fb=%dx%d@%dbpp stride=%d\n",
           fb.fb_width, fb.fb_height, fb.fb_depth, stride);

    size_t fb_bytes = (size_t)stride * (size_t)fb.fb_height;
    size_t pagesz = (size_t)getpagesize();
    size_t map_bytes = (fb_bytes + pagesz - 1) & ~(pagesz - 1);
    uint8_t *fb_map = mmap(NULL, map_bytes, PROT_READ, MAP_SHARED, fbfd, 0);
    chk("fb-mmap", fb_map != MAP_FAILED);
    if (fb_map == MAP_FAILED) {
        close(fbfd);
        printf("HB-PHASE4-SKYLIGHT-FAIL fail=%d\n", g_fail);
        return 1;
    }

    int tol = (fb.fb_depth == 16) ? 8 : 2;
    int win_w = fb.fb_width / 4;
    int win_h = fb.fb_height / 4;
    if (win_w > 200) win_w = 200;
    if (win_h > 160) win_h = 160;
    if (win_w < 64) win_w = 64;
    if (win_h < 64) win_h = 64;

    int ax = 40, ay = 40;
    int bx = ax + win_w / 2;
    int by = ay + win_h / 2;

    /* 3. Spawn Client A (bottom, opaque Red BGRA 0xFFFF0000) */
    struct child_proc ca = {0}, cb = {0};
    chk("spawn-A", spawn_client(argv[0], "A", ax, ay, win_w, win_h, 0xFFFF0000u, &ca) == 0);
    char line[128];
    int n = read_line_fd(ca.from_child, line, sizeof(line));
    printf("HB-SKY clientA -> %s\n", line);
    chk("clientA-ready", n > 0 && strncmp(line, "READY ", 6) == 0);

    /* 4. Spawn Client B (top, 50%-alpha premultiplied Blue BGRA 0x80000080) */
    chk("spawn-B", spawn_client(argv[0], "B", bx, by, win_w, win_h, 0x80000080u, &cb) == 0);
    n = read_line_fd(cb.from_child, line, sizeof(line));
    printf("HB-SKY clientB -> %s\n", line);
    chk("clientB-ready", n > 0 && strncmp(line, "READY ", 6) == 0);

    /* 5. Phase 1 pixel checks: B (50% blue) alpha-composited over A (opaque red) */
    uint8_t r, g, b;
    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, 10, 10, &r, &g, &b);
    printf("HB-SKY P1 bg(10,10)=%u,%u,%u\n", r, g, b);
    chk("P1-bg-black", rgb_near(r, g, b, 0, 0, 0, tol));

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, ax + 16, ay + 16, &r, &g, &b);
    printf("HB-SKY P1 winA(%d,%d)=%u,%u,%u\n", ax + 16, ay + 16, r, g, b);
    chk("P1-winA-red", rgb_near(r, g, b, 255, 0, 0, tol));

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride,
                bx + win_w - 16, by + win_h - 16, &r, &g, &b);
    printf("HB-SKY P1 winB(%d,%d)=%u,%u,%u\n",
           bx + win_w - 16, by + win_h - 16, r, g, b);
    chk("P1-winB-halfblue", rgb_near(r, g, b, 0, 0, 128, tol));

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, bx + 16, by + 16, &r, &g, &b);
    printf("HB-SKY P1 overlap(%d,%d)=%u,%u,%u\n", bx + 16, by + 16, r, g, b);
    chk("P1-overlap-alpha-blend", rgb_near(r, g, b, 127, 0, 128, tol));

    /* Verify non-black display output */
    size_t nonblack = 0;
    for (int y = ay; y < by + win_h; y += 4) {
        for (int x = ax; x < bx + win_w; x += 4) {
            read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, x, y, &r, &g, &b);
            if (r != 0 || g != 0 || b != 0)
                nonblack++;
        }
    }
    printf("HB-SKY P1 nonblack_samples=%zu\n", nonblack);
    chk("P1-nonblack-display", nonblack > 100);

    /* 6. Phase 2: Raise A above B -> overlap must become pure opaque red */
    write_str_fd(ca.to_child, "RAISE\n");
    n = read_line_fd(ca.from_child, line, sizeof(line));
    chk("P2-raise-ack", n > 0 && strcmp(line, "OK") == 0);

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, bx + 16, by + 16, &r, &g, &b);
    printf("HB-SKY P2 overlap-A-over-B(%d,%d)=%u,%u,%u\n", bx + 16, by + 16, r, g, b);
    chk("P2-zorder-A-over-B-red", rgb_near(r, g, b, 255, 0, 0, tol));

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride,
                bx + win_w - 16, by + win_h - 16, &r, &g, &b);
    chk("P2-winB-still-halfblue", rgb_near(r, g, b, 0, 0, 128, tol));

    /* 7. Phase 3: Hide A (kCGSOrderOut) -> A-only becomes black, overlap becomes half-blue */
    write_str_fd(ca.to_child, "HIDE\n");
    n = read_line_fd(ca.from_child, line, sizeof(line));
    chk("P3-hide-ack", n > 0 && strcmp(line, "OK") == 0);

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, ax + 16, ay + 16, &r, &g, &b);
    printf("HB-SKY P3 winA-hidden(%d,%d)=%u,%u,%u\n", ax + 16, ay + 16, r, g, b);
    chk("P3-winA-black", rgb_near(r, g, b, 0, 0, 0, tol));

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, bx + 16, by + 16, &r, &g, &b);
    printf("HB-SKY P3 overlap-B-only(%d,%d)=%u,%u,%u\n", bx + 16, by + 16, r, g, b);
    chk("P3-overlap-B-only", rgb_near(r, g, b, 0, 0, 128, tol));

    /* 8. Phase 4: Clean shutdown of both client processes */
    write_str_fd(ca.to_child, "EXIT\n");
    write_str_fd(cb.to_child, "EXIT\n");
    read_line_fd(ca.from_child, line, sizeof(line));
    read_line_fd(cb.from_child, line, sizeof(line));
    close(ca.to_child); close(ca.from_child);
    close(cb.to_child); close(cb.from_child);

    int stA = -1, stB = -1;
    waitpid(ca.pid, &stA, 0);
    waitpid(cb.pid, &stB, 0);
    chk("clientA-exit0", WIFEXITED(stA) && WEXITSTATUS(stA) == 0);
    chk("clientB-exit0", WIFEXITED(stB) && WEXITSTATUS(stB) == 0);

    munmap(fb_map, map_bytes);
    close(fbfd);

    if (g_fail == 0) {
        printf("HB-PHASE4-SKYLIGHT-PASS fail=0\n");
        return 0;
    }
    printf("HB-PHASE4-SKYLIGHT-FAIL fail=%d\n", g_fail);
    return 1;
}
