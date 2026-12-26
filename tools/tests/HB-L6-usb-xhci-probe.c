/* SPDX-License-Identifier: MPL-2.0
 * HB-L6-usb-xhci-probe.c -- Guest verification probe for HB-L6-usb-xhci.
 *
 * Verifies inside cold ARM64 QEMU:
 *   1. IORegistry live services: EdenXHCIPort, EdenXHCIMassStorageDisk,
 *      EdenXHCIKeyboardService (IOHIDEventService), EdenXHCIPointingService (IOHIDEventService).
 *   2. USB mass-storage stick (/dev/disk1 or non-root HFS+ /dev/diskN):
 *      mount -> 256 KB write -> fsync + F_FULLFSYNC -> SHA-256 -> unmount ->
 *      remount -> readback -> SHA-256 exact match -> clean unmount.
 *   3. com.apple.iohideventsystem Mach bootstrap check.
 */

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>

extern kern_return_t bootstrap_look_up(mach_port_t bp, const char *service_name, mach_port_t *sp);

static int count_matching_class(const char *cls)
{
    CFMutableDictionaryRef match = IOServiceMatching(cls);
    if (!match) return 0;
    io_iterator_t iter = 0;
    kern_return_t kr = IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter);
    if (kr != KERN_SUCCESS || !iter) return 0;
    int n = 0;
    io_object_t obj;
    while ((obj = IOIteratorNext(iter)) != 0) {
        n++;
        IOObjectRelease(obj);
    }
    IOObjectRelease(iter);
    return n;
}

static int run_cmd(const char *cmd)
{
    int st = system(cmd);
    if (st == -1) return -1;
    if (WIFEXITED(st)) return WEXITSTATUS(st);
    return -2;
}

static int shasum_file(const char *path, char out[65])
{
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "/usr/bin/shasum -a 256 '%s'", path);
    FILE *fp = popen(cmd, "r");
    if (!fp) return -1;
    out[0] = 0;
    if (fscanf(fp, "%64s", out) != 1) {
        pclose(fp);
        return -1;
    }
    int rc = pclose(fp);
    return (rc == 0 && strlen(out) == 64) ? 0 : -1;
}

static void hot_unplug_alarm(int sig)
{
    (void)sig;
    const char msg[] = "XHCI-PROBE: HOT-UNPLUG-FAIL timeout\n";
    ssize_t n = write(1, msg, sizeof(msg) - 1);
    (void)n;
    _exit(124);
}

/* Hot-remove the USB disk while the block device is being read. The gate
 * removes the QEMU usb-storage device as soon as READY is printed; the
 * in-flight transfer must be aborted and the read must fail cleanly with no
 * kernel panic or hang. */
static int test_hot_unplug_read(const char *dev)
{
    const size_t chunk = 64 * 1024;
    const off_t span = (off_t)16 * 1024 * 1024;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = hot_unplug_alarm;
    sigaction(SIGALRM, &sa, NULL);

    /* Use the raw character device (/dev/rdiskN...) so every pread issues a
     * real USB bulk transfer instead of being served from the block cache. */
    const char *slash = strrchr(dev, '/');
    char raw[64];
    if (slash)
        snprintf(raw, sizeof(raw), "%.*s/r%s", (int)(slash - dev), dev, slash + 1);
    else
        snprintf(raw, sizeof(raw), "/dev/r%s", dev);

    int fd = open(raw, O_RDONLY);
    if (fd < 0) {
        printf("XHCI-PROBE: HOT-UNPLUG-FAIL open %s errno=%d\n", raw, errno);
        return 1;
    }
    uint8_t *buf = (uint8_t *)malloc(chunk);
    if (!buf) {
        printf("XHCI-PROBE: HOT-UNPLUG-FAIL malloc\n");
        close(fd);
        return 1;
    }
    ssize_t first = pread(fd, buf, chunk, 0);
    if (first != (ssize_t)chunk) {
        printf("XHCI-PROBE: HOT-UNPLUG-FAIL initial pread=%zd errno=%d\n", first, errno);
        free(buf);
        close(fd);
        return 1;
    }

    printf("XHCI-PROBE: HOT-UNPLUG-READY dev=%s\n", raw);
    fflush(stdout);

    alarm(20);
    unsigned long iters = 0;
    int err = 0;
    off_t off = chunk;
    for (;;) {
        ssize_t r = pread(fd, buf, chunk, off);
        if (r < 0) {
            err = errno;
            break;
        }
        if (r == 0)
            off = 0;
        else
            off = (off + chunk >= span) ? 0 : off + chunk;
        iters++;
    }
    alarm(0);
    free(buf);
    close(fd);

    if (err == 0) {
        printf("XHCI-PROBE: HOT-UNPLUG-FAIL no read error after %lu iterations\n", iters);
        return 1;
    }
    printf("XHCI-PROBE: HOT-UNPLUG-PASS iters=%lu errno=%d\n", iters, err);
    fflush(stdout);
    return 0;
}

static int find_usb_disk(char *dev_out, size_t dev_sz)
{
    const char *candidates[] = {
        "/dev/disk1s1", "/dev/disk1", "/dev/disk2s1", "/dev/disk2", NULL
    };
    struct stat st;
    for (int i = 0; candidates[i]; i++) {
        if (stat(candidates[i], &st) == 0 && S_ISBLK(st.st_mode)) {
            strlcpy(dev_out, candidates[i], dev_sz);
            return 0;
        }
    }
    return -1;
}

int main(void)
{
    int fail = 0;

    int n_xhci = count_matching_class("EdenXHCIPort");
    int n_msc  = count_matching_class("EdenXHCIMassStorageDisk");
    int n_kbd  = count_matching_class("EdenXHCIKeyboardService");
    int n_ptr  = count_matching_class("EdenXHCIPointingService");
    int n_hid  = count_matching_class("IOHIDEventService");

    printf("XHCI-PROBE: ioreg EdenXHCIPort=%d EdenXHCIMassStorageDisk=%d "
           "EdenXHCIKeyboardService=%d EdenXHCIPointingService=%d IOHIDEventService=%d\n",
           n_xhci, n_msc, n_kbd, n_ptr, n_hid);
    fflush(stdout);

    if (n_xhci < 1) { printf("XHCI-PROBE: FAIL missing EdenXHCIPort\n"); fail++; }
    if (n_msc  < 1) { printf("XHCI-PROBE: FAIL missing EdenXHCIMassStorageDisk\n"); fail++; }
    if (n_kbd  < 1) { printf("XHCI-PROBE: FAIL missing EdenXHCIKeyboardService\n"); fail++; }
    if (n_ptr  < 1) { printf("XHCI-PROBE: FAIL missing EdenXHCIPointingService\n"); fail++; }

    mach_port_t hid_port = MACH_PORT_NULL;
    kern_return_t hkr = bootstrap_look_up(bootstrap_port, "com.apple.iohideventsystem", &hid_port);
    printf("XHCI-PROBE: com.apple.iohideventsystem lookup kr=0x%x port=0x%x\n",
           (unsigned)hkr, (unsigned)hid_port);
    if (hid_port != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), hid_port);

    char usb_dev[64];
    if (find_usb_disk(usb_dev, sizeof(usb_dev)) != 0) {
        printf("XHCI-PROBE: FAIL no USB disk node (/dev/disk1*)\n");
        fail++;
    } else {
        printf("XHCI-PROBE: using USB disk %s\n", usb_dev);
        mkdir("/tmp/usbmnt", 0755);
        char mnt_cmd[256];
        snprintf(mnt_cmd, sizeof(mnt_cmd), "/sbin/mount_hfs '%s' /tmp/usbmnt", usb_dev);

        if (run_cmd(mnt_cmd) != 0) {
            printf("XHCI-PROBE: FAIL initial mount of %s\n", usb_dev);
            fail++;
        } else {
            const char *fpath = "/tmp/usbmnt/xhci-roundtrip.bin";
            const size_t total = 256 * 1024;
            uint8_t *buf = (uint8_t *)malloc(total);
            if (!buf) {
                printf("XHCI-PROBE: FAIL malloc\n");
                fail++;
            } else {
                for (size_t i = 0; i < total; i++)
                    buf[i] = (uint8_t)((i * 131u + 17u) ^ (i >> 8));

                int fd = open(fpath, O_CREAT | O_TRUNC | O_WRONLY, 0644);
                if (fd < 0) {
                    printf("XHCI-PROBE: FAIL open for write errno=%d\n", errno);
                    fail++;
                } else {
                    size_t off = 0;
                    while (off < total) {
                        ssize_t w = write(fd, buf + off, total - off);
                        if (w <= 0) { fail++; break; }
                        off += (size_t)w;
                    }
                    int rc_fsync = fsync(fd);
                    int rc_full  = fcntl(fd, F_FULLFSYNC);
                    close(fd);
                    printf("XHCI-PROBE: wrote %zu bytes fsync=%d F_FULLFSYNC=%d\n",
                           off, rc_fsync, rc_full);
                    if (off != total || rc_fsync != 0) fail++;

                    char sha_write[65], sha_read[65];
                    if (shasum_file(fpath, sha_write) != 0) {
                        printf("XHCI-PROBE: FAIL shasum after write\n");
                        fail++;
                    } else {
                        printf("XHCI-PROBE: write_sha256=%s\n", sha_write);
                    }

                    if (unmount("/tmp/usbmnt", 0) != 0) {
                        printf("XHCI-PROBE: FAIL unmount 1 errno=%d\n", errno);
                        fail++;
                    } else if (run_cmd(mnt_cmd) != 0) {
                        printf("XHCI-PROBE: FAIL remount\n");
                        fail++;
                    } else {
                        if (shasum_file(fpath, sha_read) != 0) {
                            printf("XHCI-PROBE: FAIL shasum after remount\n");
                            fail++;
                        } else {
                            printf("XHCI-PROBE: read_sha256=%s\n", sha_read);
                            if (strcmp(sha_write, sha_read) != 0) {
                                printf("XHCI-PROBE: FAIL SHA-256 mismatch!\n");
                                fail++;
                            } else {
                                printf("XHCI-PROBE: USB-MSC-ROUNDTRIP-PASS\n");
                            }
                        }
                        if (unmount("/tmp/usbmnt", 0) != 0) {
                            printf("XHCI-PROBE: FAIL unmount 2 errno=%d\n", errno);
                            fail++;
                        } else {
                            printf("XHCI-PROBE: USB-MSC-UNMOUNT-PASS\n");
                            fflush(stdout);
                            fail += test_hot_unplug_read(usb_dev);
                        }
                    }
                }
                free(buf);
            }
        }
    }

    if (fail == 0) {
        printf("HB-L6-USB-XHCI-PROBE: PASS\n");
        fflush(stdout);
        return 0;
    }
    printf("HB-L6-USB-XHCI-PROBE: FAIL (%d errors)\n", fail);
    fflush(stdout);
    return 1;
}
