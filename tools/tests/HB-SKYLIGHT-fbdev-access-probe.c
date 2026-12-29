/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Normal-user check of /dev/fb access and display geometry while the display
 * server is unreachable, to match macOS access rules. With --cache, check
 * that a display query made after the server stops returns the previous
 * geometry quickly, and that a query in the same process after SkyLightServer
 * restarts answers from the new server rather than only the saved copy.
 */
#include <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define CACHE_MAX_MS 250.0

struct cache_geom {
    CGDirectDisplayID display;
    CGRect bounds;
    size_t mode_width, mode_height;
    size_t pixel_width, pixel_height;
    double scale;
};

static double elapsed_ms(struct timespec start, struct timespec end)
{
    return (double)(end.tv_sec - start.tv_sec) * 1000.0 +
           (double)(end.tv_nsec - start.tv_nsec) / 1e6;
}

static void read_bounds(struct cache_geom *g)
{
    memset(g, 0, sizeof(*g));
    g->display = CGMainDisplayID();
    g->bounds = CGDisplayBounds(g->display);
}

static void read_mode(struct cache_geom *g)
{
    CGDisplayModeRef mode = CGDisplayCopyDisplayMode(g->display);
    if (mode != NULL) {
        g->mode_width = CGDisplayModeGetWidth(mode);
        g->mode_height = CGDisplayModeGetHeight(mode);
        g->pixel_width = CGDisplayModeGetPixelWidth(mode);
        g->pixel_height = CGDisplayModeGetPixelHeight(mode);
        if (g->mode_width > 0)
            g->scale = (double)g->pixel_width / (double)g->mode_width;
        CGDisplayModeRelease(mode);
    }
}

static void read_geom(struct cache_geom *g)
{
    read_bounds(g);
    read_mode(g);
}

static int geom_valid(const struct cache_geom *g)
{
    return g->display != 0 && g->bounds.size.width > 0.0 &&
           g->bounds.size.height > 0.0 && g->mode_width > 0 &&
           g->mode_height > 0 && g->scale > 0.0;
}

static int geom_same(const struct cache_geom *a, const struct cache_geom *b)
{
    return a->display == b->display &&
           a->bounds.origin.x == b->bounds.origin.x &&
           a->bounds.origin.y == b->bounds.origin.y &&
           a->bounds.size.width == b->bounds.size.width &&
           a->bounds.size.height == b->bounds.size.height &&
           a->mode_width == b->mode_width &&
           a->mode_height == b->mode_height &&
           a->pixel_width == b->pixel_width &&
           a->pixel_height == b->pixel_height &&
           a->scale == b->scale;
}

static int geom_bounds_same(const struct cache_geom *a, const struct cache_geom *b)
{
    return a->display == b->display &&
           a->bounds.origin.x == b->bounds.origin.x &&
           a->bounds.origin.y == b->bounds.origin.y &&
           a->bounds.size.width == b->bounds.size.width &&
           a->bounds.size.height == b->bounds.size.height;
}

static void print_geom(const char *label, const struct cache_geom *g, double ms)
{
    printf("FBDEV-CACHE %s display=%u bounds=%.0fx%.0f mode=%zux%zu scale=%.1f",
           label, (unsigned int)g->display, (double)g->bounds.size.width,
           (double)g->bounds.size.height, g->mode_width, g->mode_height,
           g->scale);
    if (ms >= 0.0)
        printf(" elapsed_ms=%.1f", ms);
    printf("\n");
}

static int wait_marker(const char *path)
{
    for (int i = 0; i < 2000; i++) {
        if (access(path, F_OK) == 0)
            return 1;
        usleep(10 * 1000);
    }
    return 0;
}

static int cache_check(void)
{
    struct cache_geom first, second, restart;
    read_geom(&first);
    print_geom("FIRST", &first, -1.0);

    if (!wait_marker("/tmp/fbdev-access-go")) {
        printf("FBDEV-CACHE FAIL wait-stopped-timeout\n");
        return 1;
    }

    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    read_bounds(&second);
    clock_gettime(CLOCK_MONOTONIC, &end);
    double stopped_ms = elapsed_ms(start, end);
    read_mode(&second);
    print_geom("SECOND", &second, stopped_ms);

    if (!wait_marker("/tmp/fbdev-access-go2")) {
        printf("FBDEV-CACHE FAIL wait-restart-timeout\n");
        return 1;
    }

    clock_gettime(CLOCK_MONOTONIC, &start);
    read_bounds(&restart);
    clock_gettime(CLOCK_MONOTONIC, &end);
    double restart_ms = elapsed_ms(start, end);
    read_mode(&restart);
    print_geom("RESTART", &restart, restart_ms);

    int first_valid = geom_valid(&first);
    int same = geom_same(&first, &second);
    int fast = stopped_ms <= CACHE_MAX_MS;
    int refreshed = geom_valid(&restart) && geom_bounds_same(&first, &restart) &&
                    fabs(restart.scale - first.scale) >= 0.5 &&
                    restart.mode_width != first.mode_width &&
                    restart_ms <= CACHE_MAX_MS;
    int pass = first_valid && same && fast && refreshed;
    printf("FBDEV-CACHE %s same=%d refreshed=%d elapsed_ms=%.1f restart_ms=%.1f\n",
           pass ? "PASS" : "FAIL", same, refreshed, stopped_ms, restart_ms);
    return pass ? 0 : 1;
}

typedef int (*sls_set_scale_fn)(unsigned int display, double scale);

static int set_scale_check(double scale)
{
    sls_set_scale_fn setter = (sls_set_scale_fn)dlsym(
        RTLD_DEFAULT, "SLSSetDisplayBackingScaleFactor");
    void *handle = NULL;
    if (setter == NULL) {
        handle = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight",
                        RTLD_LAZY | RTLD_GLOBAL);
        if (handle != NULL)
            setter = (sls_set_scale_fn)dlsym(handle, "SLSSetDisplayBackingScaleFactor");
    }
    if (setter == NULL) {
        printf("FBDEV-SCALE FAIL dlsym\n");
        if (handle != NULL)
            dlclose(handle);
        return 1;
    }
    int rc = setter(0, scale);
    if (handle != NULL)
        dlclose(handle);
    int pass = rc == 0;
    printf("FBDEV-SCALE %s scale=%.1f rc=%d\n", pass ? "PASS" : "FAIL", scale, rc);
    return pass ? 0 : 1;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (setgid(20) != 0 || setuid(501) != 0) {
        printf("FBDEV-ACCESS FAIL setuid errno=%d\n", errno);
        return 3;
    }
    if (argc > 1 && strcmp(argv[1], "--cache") == 0)
        return cache_check();
    if (argc > 2 && strcmp(argv[1], "--set-scale") == 0) {
        char *end = NULL;
        double scale = strtod(argv[2], &end);
        if (end == argv[2] || *end != '\0' ||
            (fabs(scale - 1.0) > 0.01 && fabs(scale - 2.0) > 0.01)) {
            printf("FBDEV-SCALE FAIL scale=%.1f invalid\n", scale);
            return 2;
        }
        return set_scale_check(scale);
    }

    struct stat st;
    int stat_ok = stat("/dev/fb", &st) == 0;
    unsigned int mode = stat_ok ? (unsigned int)(st.st_mode & 0777) : 0;

    errno = 0;
    int fd = open("/dev/fb", O_RDONLY);
    int open_errno = errno;
    if (fd >= 0)
        close(fd);
    int denied = (fd < 0 && open_errno == EACCES);

    CGDirectDisplayID display = CGMainDisplayID();
    CGRect bounds = CGDisplayBounds(display);
    int no_geometry = (display == 0 && bounds.size.width == 0.0 &&
                       bounds.size.height == 0.0);

    int pass = stat_ok && mode == 0600 && denied && no_geometry;
    printf("FBDEV-ACCESS %s uid=%d mode=%04o open=%s display=%u bounds=%.0fx%.0f\n",
           pass ? "PASS" : "FAIL", (int)getuid(), mode,
           denied ? "EACCES" : (fd >= 0 ? "allowed" : "error"),
           (unsigned int)display, (double)bounds.size.width,
           (double)bounds.size.height);
    return pass ? 0 : 1;
}
