/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Normal-user check of /dev/fb access and display geometry while the display
 * server is unreachable, to match macOS access rules. With --cache, check
 * that a display query made after the server stops returns the previous
 * geometry quickly.
 */
#include <CoreGraphics/CoreGraphics.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define CACHE_MAX_MS 250.0

static double elapsed_ms(struct timespec start, struct timespec end)
{
    return (double)(end.tv_sec - start.tv_sec) * 1000.0 +
           (double)(end.tv_nsec - start.tv_nsec) / 1e6;
}

static int cache_check(void)
{
    CGDirectDisplayID first_id = CGMainDisplayID();
    CGRect first_bounds = CGDisplayBounds(first_id);
    printf("FBDEV-CACHE FIRST display=%u bounds=%.0fx%.0f\n",
           (unsigned int)first_id, (double)first_bounds.size.width,
           (double)first_bounds.size.height);

    for (int i = 0; i < 1000; i++) {
        if (access("/tmp/fbdev-access-go", F_OK) == 0)
            break;
        usleep(10 * 1000);
    }
    if (access("/tmp/fbdev-access-go", F_OK) != 0) {
        printf("FBDEV-CACHE FAIL wait-timeout\n");
        return 1;
    }

    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    CGDirectDisplayID second_id = CGMainDisplayID();
    CGRect second_bounds = CGDisplayBounds(second_id);
    clock_gettime(CLOCK_MONOTONIC, &end);
    double ms = elapsed_ms(start, end);

    printf("FBDEV-CACHE SECOND display=%u bounds=%.0fx%.0f elapsed_ms=%.1f\n",
           (unsigned int)second_id, (double)second_bounds.size.width,
           (double)second_bounds.size.height, ms);

    int first_valid = first_id != 0 && first_bounds.size.width > 0.0 &&
                      first_bounds.size.height > 0.0;
    int same = first_id == second_id &&
               first_bounds.origin.x == second_bounds.origin.x &&
               first_bounds.origin.y == second_bounds.origin.y &&
               first_bounds.size.width == second_bounds.size.width &&
               first_bounds.size.height == second_bounds.size.height;
    int fast = ms <= CACHE_MAX_MS;
    int pass = first_valid && same && fast;
    printf("FBDEV-CACHE %s same=%d elapsed_ms=%.1f\n",
           pass ? "PASS" : "FAIL", same, ms);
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
