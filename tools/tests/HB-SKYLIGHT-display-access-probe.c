/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Checks /dev/fb access and display query behavior as a normal user.
 */
#include <CoreGraphics/CoreGraphics.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static int check(const char *name, int ok, const char *detail)
{
    printf("RESULT %s %s %s\n", name, ok ? "PASS" : "FAIL", detail);
    return ok ? 0 : 1;
}

int main(void)
{
    int fail = 0;
    struct stat st;

    if (setgid(20) != 0 || setuid(501) != 0) {
        printf("RESULT normal-user FAIL setuid failed\n");
        return 2;
    }
    if (getuid() != 501 || geteuid() != 501) {
        printf("RESULT normal-user FAIL uid=%d euid=%d\n", (int)getuid(),
               (int)geteuid());
        return 2;
    }
    printf("UID=%d\n", (int)getuid());

    int have_stat = stat("/dev/fb", &st) == 0;
    int mode = have_stat ? (int)(st.st_mode & 0777) : -1;
    char buf[128];
    snprintf(buf, sizeof(buf), "mode=%04o", mode);
    fail |= check("fbdev-mode-0600", have_stat && mode == 0600, buf);

    errno = 0;
    int fd = open("/dev/fb", O_RDONLY);
    int err = errno;
    if (fd >= 0)
        close(fd);
    snprintf(buf, sizeof(buf), "fd=%d errno=%d", fd, err);
    fail |= check("fbdev-normal-user-denied", fd < 0 && err == EACCES, buf);

    CGDirectDisplayID did = CGMainDisplayID();
    CGRect bounds = CGDisplayBounds(did);
    snprintf(buf, sizeof(buf), "id=%u bounds=%.0fx%.0f", did,
             bounds.size.width, bounds.size.height);
    fail |= check("display-no-fallback",
                  did == 0 && bounds.size.width == 0 && bounds.size.height == 0,
                  buf);

    return fail;
}
