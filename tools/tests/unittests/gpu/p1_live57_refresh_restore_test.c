/*
 * p1_live57_refresh_restore_test.c - P1-LIVE-57 IOVirtIOGPU refresh-timer
 * suppression, ownership enforcement, and owner-death restore probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/fbio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define VIRTIO_GPU_SELECTOR_SET_REFRESH_SUPPRESSION 21u

static int g_fails = 0;

static void check(int cond, const char *name, const char *detail) {
    if (cond) {
        printf("PASS %s (%s)\n", name, detail ? detail : "ok");
    } else {
        printf("FAIL %s (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
    fflush(stdout);
}

static io_service_t find_virtiogpu_service(void) {
    CFMutableDictionaryRef match = IOServiceMatching("IOVirtIOGPU");
    if (!match)
        return IO_OBJECT_NULL;
    return IOServiceGetMatchingService(kIOMasterPortDefault, match);
}

/* Returns 0 (false), 1 (true), or -1 (missing/error). */
static int read_suppressed_prop(io_service_t svc) {
    CFTypeRef prop = IORegistryEntryCreateCFProperty(svc, CFSTR("VirtIOGPURefreshSuppressed"),
                                                     kCFAllocatorDefault, 0);
    if (!prop)
        return -1;
    int val = -1;
    if (CFGetTypeID(prop) == CFBooleanGetTypeID()) {
        val = CFBooleanGetValue((CFBooleanRef)prop) ? 1 : 0;
    }
    CFRelease(prop);
    return val;
}

static kern_return_t call_set_refresh_suppressed(io_connect_t conn, uint64_t suppress,
                                                 uint64_t *out_prev) {
    uint64_t in_scalar[1] = {suppress ? 1ULL : 0ULL};
    uint64_t out_scalar[1] = {0ULL};
    uint32_t out_cnt = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, VIRTIO_GPU_SELECTOR_SET_REFRESH_SUPPRESSION,
                                                 in_scalar, 1, out_scalar, &out_cnt);
    if (out_prev)
        *out_prev = out_scalar[0];
    return kr;
}

static int cmd_check_prop(void) {
    io_service_t svc = find_virtiogpu_service();
    if (!svc) {
        fprintf(stderr, "PROP_SUPPRESSED=-1 (no IOVirtIOGPU service)\n");
        return 1;
    }
    int v = read_suppressed_prop(svc);
    IOObjectRelease(svc);
    printf("PROP_SUPPRESSED=%d\n", v);
    fflush(stdout);
    return (v < 0) ? 1 : 0;
}

static int cmd_fb_paint(int r, int g, int b) {
    int fd = open("/dev/fb", O_RDWR);
    if (fd < 0) {
        fprintf(stderr, "FB_PAINT_ERR open(/dev/fb): %s\n", strerror(errno));
        return 1;
    }

    struct fbtype fb;
    int stride = 0;
    memset(&fb, 0, sizeof(fb));
    if (ioctl(fd, FBIOGTYPE, &fb) < 0 || ioctl(fd, FBIO_GETLINEWIDTH, &stride) < 0) {
        fprintf(stderr, "FB_PAINT_ERR ioctl: %s\n", strerror(errno));
        close(fd);
        return 1;
    }
    if (fb.fb_width <= 0 || fb.fb_height <= 0 || stride <= 0) {
        fprintf(stderr, "FB_PAINT_ERR invalid geometry %dx%d stride=%d\n", fb.fb_width,
                fb.fb_height, stride);
        close(fd);
        return 1;
    }

    size_t map_len = (size_t)stride * (size_t)fb.fb_height;
    uint8_t *base = (uint8_t *)mmap(NULL, map_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (base == MAP_FAILED) {
        fprintf(stderr, "FB_PAINT_ERR mmap(%zu): %s\n", map_len, strerror(errno));
        close(fd);
        return 1;
    }

    /* VirtIO-GPU scanout format is B8G8R8X8_UNORM (little-endian 0xFFRRGGBB). */
    uint32_t pixel = 0xFF000000u | (((uint32_t)(r & 0xFF)) << 16) | (((uint32_t)(g & 0xFF)) << 8) |
                     ((uint32_t)(b & 0xFF));
    for (int y = 0; y < fb.fb_height; y++) {
        uint32_t *row = (uint32_t *)(void *)(base + (size_t)y * (size_t)stride);
        for (int x = 0; x < fb.fb_width; x++) {
            row[x] = pixel;
        }
    }

    munmap(base, map_len);
    close(fd);
    printf("FB_PAINTED %d %d %d %dx%d\n", r & 0xFF, g & 0xFF, b & 0xFF, fb.fb_width, fb.fb_height);
    fflush(stdout);
    return 0;
}

static int cmd_hold_suppress(void) {
    io_service_t svc = find_virtiogpu_service();
    if (!svc) {
        fprintf(stderr, "HOLD_SUPPRESS_ERR no IOVirtIOGPU service\n");
        return 1;
    }
    io_connect_t conn = IO_OBJECT_NULL;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), 2, &conn);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS || !conn) {
        fprintf(stderr, "HOLD_SUPPRESS_ERR IOServiceOpen=0x%x\n", (unsigned)kr);
        return 1;
    }

    uint64_t prev = 99;
    kr = call_set_refresh_suppressed(conn, 1, &prev);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "HOLD_SUPPRESS_ERR selector21=0x%x\n", (unsigned)kr);
        IOServiceClose(conn);
        return 1;
    }

    printf("HOLD_SUPPRESS_READY pid=%d prev=%llu\n", (int)getpid(), (unsigned long long)prev);
    fflush(stdout);

    for (;;) {
        pause();
    }
    return 0;
}

static int cmd_unit(void) {
    io_service_t svc = find_virtiogpu_service();
    check(svc != IO_OBJECT_NULL, "service_match", "IOVirtIOGPU present");
    if (!svc)
        return 1;

    int prop0 = read_suppressed_prop(svc);
    check(prop0 == 0, "initial_prop_false",
          prop0 == 0 ? "VirtIOGPURefreshSuppressed=false" : "unexpected value");

    io_connect_t conn1 = IO_OBJECT_NULL;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), 2, &conn1);
    check(kr == KERN_SUCCESS && conn1 != IO_OBJECT_NULL, "open_conn1", "type=2 user client");
    if (kr != KERN_SUCCESS || !conn1) {
        IOObjectRelease(svc);
        return 1;
    }

    /* 1. Suppress via selector 21 */
    uint64_t prev = 99;
    kr = call_set_refresh_suppressed(conn1, 1, &prev);
    check(kr == KERN_SUCCESS && prev == 0, "suppress_acquire", "selector 21 suppress=1 prev=0");
    check(read_suppressed_prop(svc) == 1, "prop_true_after_suppress",
          "VirtIOGPURefreshSuppressed=true");

    /* 2. Same-owner idempotent re-suppress */
    prev = 99;
    kr = call_set_refresh_suppressed(conn1, 1, &prev);
    check(kr == KERN_SUCCESS && prev == 1, "suppress_idempotent", "same owner suppress=1 prev=1");

    /* 3. Non-owner exclusivity check */
    io_connect_t conn2 = IO_OBJECT_NULL;
    kr = IOServiceOpen(svc, mach_task_self(), 2, &conn2);
    check(kr == KERN_SUCCESS && conn2 != IO_OBJECT_NULL, "open_conn2", "second type=2 client");
    if (conn2) {
        prev = 0;
        kr = call_set_refresh_suppressed(conn2, 0, &prev);
        check(kr == kIOReturnExclusiveAccess, "non_owner_clear_rejected",
              "kIOReturnExclusiveAccess");

        prev = 0;
        kr = call_set_refresh_suppressed(conn2, 1, &prev);
        check(kr == kIOReturnExclusiveAccess, "non_owner_takeover_rejected",
              "kIOReturnExclusiveAccess");

        IOServiceClose(conn2);
        check(read_suppressed_prop(svc) == 1, "non_owner_close_keeps_suppress",
              "closing non-owner leaves suppression active");
    }

    /* 4. Owner explicit restore */
    prev = 99;
    kr = call_set_refresh_suppressed(conn1, 0, &prev);
    check(kr == KERN_SUCCESS && prev == 1, "owner_restore", "selector 21 suppress=0 prev=1");
    check(read_suppressed_prop(svc) == 0, "prop_false_after_restore",
          "VirtIOGPURefreshSuppressed=false");

    /* 5. Child process owner-death (SIGKILL) restore */
    int pfd[2] = {-1, -1};
    check(pipe(pfd) == 0, "pipe_create", "child sync pipe");
    pid_t pid = fork();
    if (pid == 0) {
        close(pfd[0]);
        io_service_t csvc = find_virtiogpu_service();
        io_connect_t cconn = IO_OBJECT_NULL;
        char ok = '0';
        if (csvc && IOServiceOpen(csvc, mach_task_self(), 2, &cconn) == KERN_SUCCESS) {
            uint64_t cprev = 99;
            if (call_set_refresh_suppressed(cconn, 1, &cprev) == KERN_SUCCESS) {
                ok = '1';
            }
        }
        (void)write(pfd[1], &ok, 1);
        close(pfd[1]);
        for (;;) {
            pause();
        }
        _exit(0);
    }

    close(pfd[1]);
    char ready = '0';
    ssize_t nr = read(pfd[0], &ready, 1);
    close(pfd[0]);
    check(pid > 0 && nr == 1 && ready == '1', "child_acquired_suppress",
          "child holds selector 21 suppression");
    check(read_suppressed_prop(svc) == 1, "prop_true_while_child_alive",
          "VirtIOGPURefreshSuppressed=true");

    /* Parent (non-owner) must be rejected while child is alive */
    kr = call_set_refresh_suppressed(conn1, 0, &prev);
    check(kr == kIOReturnExclusiveAccess, "parent_rejected_while_child_alive",
          "kIOReturnExclusiveAccess");

    /* Kill child abruptly with SIGKILL (no IOServiceClose) */
    kill(pid, SIGKILL);
    int status = 0;
    waitpid(pid, &status, 0);

    int restored = 0;
    for (int i = 0; i < 40; i++) {
        if (read_suppressed_prop(svc) == 0) {
            restored = 1;
            break;
        }
        usleep(50000);
    }
    check(restored == 1, "sigkill_cleanup_restores_prop",
          "cleanupClient restored VirtIOGPURefreshSuppressed=false");

    /* Parent can now acquire and release suppression again */
    prev = 99;
    kr = call_set_refresh_suppressed(conn1, 1, &prev);
    check(kr == KERN_SUCCESS && prev == 0, "reacquire_after_sigkill",
          "new owner acquires selector 21 cleanly");
    kr = call_set_refresh_suppressed(conn1, 0, &prev);
    check(kr == KERN_SUCCESS && prev == 1, "release_after_reacquire", "new owner releases cleanly");

    IOServiceClose(conn1);
    IOObjectRelease(svc);

    printf("P1_LIVE57_UNIT FAILS=%d\n", g_fails);
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc <= 1 || strcmp(argv[1], "unit") == 0)
        return cmd_unit();
    if (strcmp(argv[1], "check-prop") == 0)
        return cmd_check_prop();
    if (strcmp(argv[1], "hold-suppress") == 0)
        return cmd_hold_suppress();
    if (strcmp(argv[1], "fb-paint") == 0) {
        if (argc != 5) {
            fprintf(stderr, "usage: %s fb-paint <R> <G> <B>\n", argv[0]);
            return 2;
        }
        return cmd_fb_paint(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]));
    }
    fprintf(stderr, "unknown subcommand: %s\n", argv[1]);
    return 2;
}
