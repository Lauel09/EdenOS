/* SPDX-License-Identifier: MPL-2.0
 * HB-L6-usb-xhci-probe.c -- Guest verification probe for HB-L6-usb-xhci.
 *
 * Verifies inside cold ARM64 QEMU:
 *   1. IORegistry live services: EdenXHCIPort, EdenXHCIMassStorageDisk,
 *      EdenXHCIKeyboardService (IOHIDEventService), EdenXHCIPointingService (IOHIDEventService).
 *   2. USB mass-storage stick (/dev/disk1 or non-root HFS+ /dev/diskN):
 *      mount -> 256 KB write -> fsync + F_FULLFSYNC -> SHA-256 -> unmount ->
 *      remount -> readback -> SHA-256 exact match -> clean unmount.
 *   3. Hot-unplug during raw reads: old node disappears; a second hot-added
 *      disk (different size/content) is verified by size and SHA-256; a write
 *      through the old raw fd fails and leaves the new disk unchanged; then
 *      unplug/replug the disk 20 times so fMSC[] cannot leak entries.
 */

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/disk.h>
#include <sys/ioctl.h>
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

static int hash_raw_disk(const char *raw, uint64_t size, char out[65])
{
    if (size == 0 || (size % 512) != 0 || size / 512 > 0xFFFFFFFFULL)
        return -1;
    char cmd[512];
    snprintf(cmd, sizeof(cmd),
             "dd if='%s' bs=512 count=%llu 2>/dev/null | /usr/bin/shasum -a 256",
             raw, (unsigned long long)(size / 512));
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

static int disk_size(const char *path, uint64_t *size_out)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    uint32_t bs = 0;
    uint64_t bc = 0;
    int ok = (ioctl(fd, DKIOCGETBLOCKSIZE, &bs) == 0 &&
              ioctl(fd, DKIOCGETBLOCKCOUNT, &bc) == 0 && bs > 0);
    close(fd);
    if (!ok) return -1;
    *size_out = (uint64_t)bs * bc;
    return 0;
}

static int find_disk_by_size(uint64_t want_size, char *raw_out, size_t raw_sz)
{
    for (int d = 0; d < 8; d++) {
        char raw[32];
        snprintf(raw, sizeof(raw), "/dev/rdisk%d", d);
        uint64_t sz = 0;
        if (disk_size(raw, &sz) == 0 && sz == want_size) {
            strlcpy(raw_out, raw, raw_sz);
            return 0;
        }
    }
    return -1;
}

static int wait_disk_gone(uint64_t want_size, int timeout_ms)
{
    int loops = timeout_ms / 50;
    for (int i = 0; i < loops; i++) {
        char raw[32];
        if (find_disk_by_size(want_size, raw, sizeof(raw)) != 0)
            return 0;
        usleep(50 * 1000);
    }
    return -1;
}

static int wait_disk_appear(uint64_t want_size, char *raw_out, size_t raw_sz, int timeout_ms)
{
    int loops = timeout_ms / 50;
    for (int i = 0; i < loops; i++) {
        if (find_disk_by_size(want_size, raw_out, raw_sz) == 0)
            return 0;
        usleep(50 * 1000);
    }
    return -1;
}

static int wait_path_gone(const char *path, int timeout_ms)
{
    int loops = timeout_ms / 50;
    struct stat st;
    for (int i = 0; i < loops; i++) {
        if (stat(path, &st) != 0)
            return 0;
        usleep(50 * 1000);
    }
    return -1;
}

static uint8_t pattern_byte(uint64_t off)
{
    return (uint8_t)((off * 131ULL + 17ULL) & 0xFFULL);
}

static int verify_pattern(const char *raw, uint64_t size, uint64_t off)
{
    uint8_t buf[512];
    int fd = open(raw, O_RDONLY);
    if (fd < 0) return -1;
    ssize_t n = pread(fd, buf, sizeof(buf), (off_t)off);
    close(fd);
    if (n != (ssize_t)sizeof(buf)) return -1;
    for (size_t i = 0; i < sizeof(buf); i++) {
        if (buf[i] != pattern_byte(off + i))
            return -1;
    }
    (void)size;
    return 0;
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
 * kernel panic or hang. The raw fd stays open for the stale-write test. */
static void root_unplug_alarm(int sig)
{
    (void)sig;
    const char msg[] = "XHCI-PROBE: ROOT-HOT-UNPLUG-FAIL timeout\n";
    ssize_t n = write(1, msg, sizeof(msg) - 1);
    (void)n;
    _exit(124);
}

static int test_root_hot_unplug_read(const char *raw, int *old_fd_out)
{
    const size_t chunk = 64 * 1024;
    const off_t span = (off_t)16 * 1024 * 1024;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = root_unplug_alarm;
    sigaction(SIGALRM, &sa, NULL);
    *old_fd_out = -1;

    int fd = open(raw, O_RDWR);
    if (fd < 0) {
        printf("XHCI-PROBE: ROOT-HOT-UNPLUG-FAIL open %s errno=%d\n", raw, errno);
        return 1;
    }
    uint8_t *buf = (uint8_t *)malloc(chunk);
    if (!buf) {
        printf("XHCI-PROBE: ROOT-HOT-UNPLUG-FAIL malloc\n");
        close(fd);
        return 1;
    }
    ssize_t first = pread(fd, buf, chunk, 0);
    if (first != (ssize_t)chunk) {
        printf("XHCI-PROBE: ROOT-HOT-UNPLUG-FAIL initial pread=%zd errno=%d\n", first, errno);
        free(buf);
        close(fd);
        return 1;
    }

    printf("XHCI-PROBE: ROOT-HOT-UNPLUG-READY dev=%s\n", raw);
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

    if (err == 0) {
        printf("XHCI-PROBE: ROOT-HOT-UNPLUG-FAIL no read error after %lu iterations\n", iters);
        close(fd);
        return 1;
    }
    printf("XHCI-PROBE: ROOT-HOT-UNPLUG-PASS iters=%lu errno=%d\n", iters, err);
    fflush(stdout);
    *old_fd_out = fd;
    return 0;
}

static int test_hot_unplug_read(const char *dev, int *old_fd_out)
{
    const size_t chunk = 64 * 1024;
    const off_t span = (off_t)16 * 1024 * 1024;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = hot_unplug_alarm;
    sigaction(SIGALRM, &sa, NULL);
    *old_fd_out = -1;

    /* Use the raw character device (/dev/rdiskN...) so every pread issues a
     * real USB bulk transfer instead of being served from the block cache. */
    const char *slash = strrchr(dev, '/');
    char raw[64];
    if (slash)
        snprintf(raw, sizeof(raw), "%.*s/r%s", (int)(slash - dev), dev, slash + 1);
    else
        snprintf(raw, sizeof(raw), "/dev/r%s", dev);

    int fd = open(raw, O_RDWR);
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

    if (err == 0) {
        printf("XHCI-PROBE: HOT-UNPLUG-FAIL no read error after %lu iterations\n", iters);
        close(fd);
        return 1;
    }
    printf("XHCI-PROBE: HOT-UNPLUG-PASS iters=%lu errno=%d\n", iters, err);
    fflush(stdout);
    *old_fd_out = fd;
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

int main(int argc, char **argv)
{
    int fail = 0;
    uint64_t second_size = 0;
    const char *second_sha = NULL;
    uint64_t root_size = 0;
    const char *root_sha = NULL;
    if (argc >= 3) {
        second_size = strtoull(argv[1], NULL, 0);
        second_sha = argv[2];
    }
    if (argc >= 5) {
        root_size = strtoull(argv[3], NULL, 0);
        root_sha = argv[4];
    }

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

                            int old_fd = -1;
                            fail += test_hot_unplug_read(usb_dev, &old_fd);

                            /* Old /dev/disk and /dev/rdisk partition nodes must go away. */
                            const char *slash = strrchr(usb_dev, '/');
                            char old_raw[64];
                            if (slash)
                                snprintf(old_raw, sizeof(old_raw), "%.*s/r%s",
                                         (int)(slash - usb_dev), usb_dev, slash + 1);
                            else
                                snprintf(old_raw, sizeof(old_raw), "/dev/r%s", usb_dev);
                            if (wait_path_gone(usb_dev, 10000) != 0 ||
                                wait_path_gone(old_raw, 10000) != 0) {
                                printf("XHCI-PROBE: FAIL old disk node still present (%s / %s)\n",
                                       usb_dev, old_raw);
                                fail++;
                            } else {
                                printf("XHCI-PROBE: HOT-UNPLUG-NODE-GONE dev=%s raw=%s\n",
                                       usb_dev, old_raw);
                                fflush(stdout);
                            }

                            if (second_size == 0 || !second_sha) {
                                printf("XHCI-PROBE: FAIL missing second-disk size/sha args\n");
                                fail++;
                            } else {
                                printf("XHCI-PROBE: SECOND-DISK-WAIT\n");
                                fflush(stdout);
                                char second_raw[32];
                                if (wait_disk_appear(second_size, second_raw,
                                                     sizeof(second_raw), 20000) != 0) {
                                    printf("XHCI-PROBE: FAIL second disk never appeared\n");
                                    fail++;
                                } else {
                                    uint64_t got_size = 0;
                                    if (disk_size(second_raw, &got_size) != 0 ||
                                        got_size != second_size) {
                                        printf("XHCI-PROBE: FAIL second disk size=%llu want=%llu\n",
                                               (unsigned long long)got_size,
                                               (unsigned long long)second_size);
                                        fail++;
                                    } else {
                                        printf("XHCI-PROBE: SECOND-DISK-SIZE-PASS size=%llu\n",
                                               (unsigned long long)got_size);
                                    }
                                    char sha_before[65];
                                    if (hash_raw_disk(second_raw, second_size, sha_before) != 0 ||
                                        strcmp(sha_before, second_sha) != 0) {
                                        printf("XHCI-PROBE: FAIL second disk sha=%s want=%s\n",
                                               sha_before, second_sha);
                                        fail++;
                                    } else {
                                        printf("XHCI-PROBE: SECOND-DISK-SHA-PASS sha=%s\n",
                                               sha_before);
                                    }

                                    /* Write through the raw fd still open on the removed disk. */
                                    if (old_fd < 0) {
                                        printf("XHCI-PROBE: FAIL old raw fd missing\n");
                                        fail++;
                                    } else {
                                        uint8_t junk[512];
                                        memset(junk, 0x5A, sizeof(junk));
                                        lseek(old_fd, 0, SEEK_SET);
                                        ssize_t wr = write(old_fd, junk, sizeof(junk));
                                        int werr = errno;
                                        if (wr >= 0) {
                                            printf("XHCI-PROBE: FAIL old-fd write ret=%zd errno=%d\n",
                                                   wr, werr);
                                            fail++;
                                        } else {
                                            printf("XHCI-PROBE: OLD-FD-WRITE-PASS ret=%zd errno=%d\n",
                                                   wr, werr);
                                        }
                                        close(old_fd);
                                        old_fd = -1;
                                    }

                                    usleep(100 * 1000);
                                    char sha_after[65];
                                    if (hash_raw_disk(second_raw, second_size, sha_after) != 0 ||
                                        strcmp(sha_after, second_sha) != 0 ||
                                        strcmp(sha_after, sha_before) != 0) {
                                        printf("XHCI-PROBE: FAIL second disk changed sha=%s want=%s\n",
                                               sha_after, second_sha);
                                        fail++;
                                    } else {
                                        printf("XHCI-PROBE: SECOND-DISK-UNCHANGED-PASS sha=%s\n",
                                               sha_after);
                                        printf("XHCI-PROBE: SECOND-DISK-PASS size=%llu sha=%s\n",
                                               (unsigned long long)second_size, sha_after);
                                    }
                                    fflush(stdout);

                                    /* 20 unplug/replug cycles; fMSC[] has only 16 slots. */
                                    int cycles_ok = 0;
                                    for (int cycle = 1; cycle <= 20; cycle++) {
                                        printf("XHCI-PROBE: REPLUG-READY cycle=%d\n", cycle);
                                        fflush(stdout);
                                        if (wait_disk_gone(second_size, 15000) != 0) {
                                            printf("XHCI-PROBE: FAIL cycle=%d disk never removed\n",
                                                   cycle);
                                            fail++;
                                            break;
                                        }
                                        printf("XHCI-PROBE: REPLUG-REMOVED cycle=%d\n", cycle);
                                        fflush(stdout);
                                        char now_raw[32];
                                        if (wait_disk_appear(second_size, now_raw,
                                                             sizeof(now_raw), 20000) != 0) {
                                            printf("XHCI-PROBE: FAIL cycle=%d disk never reappeared\n",
                                                   cycle);
                                            fail++;
                                            break;
                                        }
                                        uint64_t sz = 0;
                                        uint64_t off2 = 0;
                                        if (second_size > 512)
                                            off2 = ((uint64_t)cycle * 4096ULL) %
                                                   (second_size - 512);
                                        int ok = (disk_size(now_raw, &sz) == 0 && sz == second_size &&
                                                  verify_pattern(now_raw, second_size, 0) == 0 &&
                                                  verify_pattern(now_raw, second_size, off2) == 0);
                                        if (!ok) {
                                            printf("XHCI-PROBE: FAIL cycle=%d disk verify size=%llu\n",
                                                   cycle, (unsigned long long)sz);
                                            fail++;
                                            break;
                                        }
                                        printf("XHCI-PROBE: REPLUG-PASS cycle=%d raw=%s\n", cycle,
                                               now_raw);
                                        fflush(stdout);
                                        cycles_ok = cycle;
                                    }
                                    if (cycles_ok == 20) {
                                        char final_raw[32];
                                        char final_sha[65];
                                        if (wait_disk_appear(second_size, final_raw,
                                                             sizeof(final_raw), 5000) != 0 ||
                                            hash_raw_disk(final_raw, second_size, final_sha) != 0 ||
                                            strcmp(final_sha, second_sha) != 0) {
                                            printf("XHCI-PROBE: FAIL final disk sha=%s want=%s\n",
                                                   final_sha, second_sha);
                                            fail++;
                                        } else {
                                            printf("XHCI-PROBE: REPLUG-ALL-PASS cycles=20 sha=%s\n",
                                                   final_sha);
                                        }
                                    }
                                    fflush(stdout);
                                }
                            }
                        }
                    }
                }
                free(buf);
            }
        }
    }

    /* Root-port hot-unplug and replug phase (in addition to the hub phase). */
    if (root_size != 0 && root_sha) {
        printf("XHCI-PROBE: ROOT-PHASE\n");
        printf("XHCI-PROBE: ROOT-DISK-WAIT\n");
        fflush(stdout);
        char root_raw[32];
        if (wait_disk_appear(root_size, root_raw, sizeof(root_raw), 20000) != 0) {
            printf("XHCI-PROBE: ROOT-FAIL root disk never appeared\n");
            fail++;
        } else {
            uint64_t sz = 0;
            char sha[65];
            if (disk_size(root_raw, &sz) != 0 || sz != root_size) {
                printf("XHCI-PROBE: ROOT-FAIL size=%llu want=%llu\n",
                       (unsigned long long)sz, (unsigned long long)root_size);
                fail++;
            } else if (hash_raw_disk(root_raw, root_size, sha) != 0 ||
                       strcmp(sha, root_sha) != 0) {
                printf("XHCI-PROBE: ROOT-FAIL sha=%s want=%s\n", sha, root_sha);
                fail++;
            } else {
                printf("XHCI-PROBE: ROOT-DISK-PASS size=%llu\n",
                       (unsigned long long)sz);
                int root_fd = -1;
                fail += test_root_hot_unplug_read(root_raw, &root_fd);
                if (wait_path_gone(root_raw, 10000) != 0) {
                    printf("XHCI-PROBE: ROOT-FAIL old root node still present %s\n", root_raw);
                    fail++;
                } else {
                    printf("XHCI-PROBE: ROOT-HOT-UNPLUG-NODE-GONE dev=%s\n", root_raw);
                }
                if (root_fd < 0) {
                    printf("XHCI-PROBE: ROOT-FAIL old raw fd missing\n");
                    fail++;
                } else {
                    uint8_t junk[512];
                    memset(junk, 0xA5, sizeof(junk));
                    lseek(root_fd, 0, SEEK_SET);
                    ssize_t wr = write(root_fd, junk, sizeof(junk));
                    int werr = errno;
                    if (wr >= 0) {
                        printf("XHCI-PROBE: ROOT-FAIL old-fd write ret=%zd errno=%d\n", wr, werr);
                        fail++;
                    } else {
                        printf("XHCI-PROBE: ROOT-OLD-FD-WRITE-PASS ret=%zd errno=%d\n", wr, werr);
                    }
                    close(root_fd);
                }
                fflush(stdout);

                printf("XHCI-PROBE: ROOT-SECOND-WAIT\n");
                fflush(stdout);
                char root_now[32];
                if (wait_disk_appear(root_size, root_now, sizeof(root_now), 20000) != 0) {
                    printf("XHCI-PROBE: ROOT-FAIL replacement root disk never appeared\n");
                    fail++;
                } else {
                    uint64_t rsz = 0;
                    char rsha[65];
                    if (disk_size(root_now, &rsz) != 0 || rsz != root_size ||
                        hash_raw_disk(root_now, root_size, rsha) != 0 ||
                        strcmp(rsha, root_sha) != 0) {
                        printf("XHCI-PROBE: ROOT-FAIL replacement root disk mismatch\n");
                        fail++;
                    } else {
                        printf("XHCI-PROBE: ROOT-SECOND-PASS size=%llu sha=%s\n",
                               (unsigned long long)rsz, rsha);
                    }
                    fflush(stdout);

                    int root_cycles_ok = 0;
                    for (int cycle = 1; cycle <= 20; cycle++) {
                        printf("XHCI-PROBE: ROOT-REPLUG-READY cycle=%d\n", cycle);
                        fflush(stdout);
                        if (wait_disk_gone(root_size, 15000) != 0) {
                            printf("XHCI-PROBE: ROOT-FAIL cycle=%d disk never removed\n", cycle);
                            fail++;
                            break;
                        }
                        printf("XHCI-PROBE: ROOT-REPLUG-REMOVED cycle=%d\n", cycle);
                        fflush(stdout);
                        char r2[32];
                        if (wait_disk_appear(root_size, r2, sizeof(r2), 20000) != 0) {
                            printf("XHCI-PROBE: ROOT-FAIL cycle=%d disk never reappeared\n",
                                   cycle);
                            fail++;
                            break;
                        }
                        uint64_t rsz2 = 0;
                        char rsha2[65];
                        int ok = (disk_size(r2, &rsz2) == 0 && rsz2 == root_size &&
                                  hash_raw_disk(r2, root_size, rsha2) == 0 &&
                                  strcmp(rsha2, root_sha) == 0 &&
                                  verify_pattern(r2, root_size, 0) == 0);
                        if (!ok) {
                            printf("XHCI-PROBE: ROOT-FAIL cycle=%d verify size=%llu\n", cycle,
                                   (unsigned long long)rsz2);
                            fail++;
                            break;
                        }
                        printf("XHCI-PROBE: ROOT-REPLUG-PASS cycle=%d raw=%s\n", cycle, r2);
                        fflush(stdout);
                        root_cycles_ok = cycle;
                    }
                    if (root_cycles_ok == 20)
                        printf("XHCI-PROBE: ROOT-REPLUG-ALL-PASS cycles=20\n");
                    fflush(stdout);
                }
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
