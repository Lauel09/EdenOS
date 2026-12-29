/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Normal-user check of /dev/fb access and display geometry while the display
 * server is unreachable, to match macOS access rules.
 */
#include <CoreGraphics/CoreGraphics.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (setgid(20) != 0 || setuid(501) != 0) {
        printf("FBDEV-ACCESS FAIL setuid errno=%d\n", errno);
        return 3;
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
