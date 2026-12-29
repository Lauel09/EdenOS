/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * HB-L6-nvme-recovery-probe.c -- recovery and feature probe for the ported
 * FreeBSD NVMe driver.  Runs only with the test-only NVME_EDEN_TEST_HOOK kext;
 * the shipped kext has no sysctl control interface.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/disk.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

#ifndef F_FULLFSYNC
#define F_FULLFSYNC 51
#endif

static int g_failures;
static int g_epoch;

static long long
now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

static int
sctl_set(const char *name, int value)
{
    if (sysctlbyname(name, NULL, NULL, &value, sizeof(value)) != 0) {
        printf("NVME-REC-SYSCTL-FAIL %s=%d errno=%d\n", name, value, errno);
        return -1;
    }
    return 0;
}

static int
sctl_get(const char *name)
{
    int value = -1;
    size_t len = sizeof(value);
    if (sysctlbyname(name, &value, &len, NULL, 0) != 0)
        return -1;
    return value;
}

static uint64_t
fnv1a(const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void
fill_pattern(void *buf, size_t len, uint32_t seed)
{
    uint8_t *p = (uint8_t *)buf;
    for (size_t i = 0; i < len; i++)
        p[i] = (uint8_t)((i * 131U + seed * 17U + (i >> 7)) ^ (seed >> 3));
}

static ssize_t
full_pread(int fd, void *buf, size_t len, off_t off)
{
    uint8_t *p = (uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pread(fd, p + done, len - done, off + (off_t)done);
        if (n <= 0)
            return n;
        done += (size_t)n;
    }
    return (ssize_t)done;
}

static ssize_t
full_pwrite(int fd, const void *buf, size_t len, off_t off)
{
    const uint8_t *p = (const uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pwrite(fd, p + done, len - done, off + (off_t)done);
        if (n <= 0)
            return n;
        done += (size_t)n;
    }
    return (ssize_t)done;
}

static int
flush_fd(int fd)
{
    return ioctl(fd, DKIOCSYNCHRONIZECACHE, 0);
}

static int
check_raw_dev(int fd, const char *path, uint32_t *bs_out, uint64_t *count_out)
{
    uint32_t bs = 0;
    uint64_t count = 0;
    if (ioctl(fd, DKIOCGETBLOCKSIZE, &bs) != 0 || bs == 0) {
        printf("NVME-REC-GEOM-FAIL %s blocksize errno=%d\n", path, errno);
        return -1;
    }
    if (ioctl(fd, DKIOCGETBLOCKCOUNT, &count) != 0 || count == 0) {
        printf("NVME-REC-GEOM-FAIL %s blockcount errno=%d\n", path, errno);
        return -1;
    }
    *bs_out = bs;
    *count_out = count;
    return 0;
}

static int
verify_normal_io(int fd, uint32_t bs, off_t off)
{
    uint8_t *w = NULL, *r = NULL;
    size_t len = 16384;
    int rc = -1;
    if (posix_memalign((void **)&w, 4096, len) != 0 ||
        posix_memalign((void **)&r, 4096, len) != 0)
        goto out;
    fill_pattern(w, len, (uint32_t)(off / bs));
    memset(r, 0, len);
    if (full_pwrite(fd, w, len, off) != (ssize_t)len)
        goto out;
    if (flush_fd(fd) != 0)
        goto out;
    if (full_pread(fd, r, len, off) != (ssize_t)len)
        goto out;
    if (memcmp(w, r, len) != 0)
        goto out;
    rc = 0;
out:
    free(w);
    free(r);
    return rc;
}

static int
prepare_config(int timeout_s, int admin_s, int aborts, int retries,
    int fd, off_t off)
{
    if (sctl_set("kern.nvme_test.mode", 0) != 0 ||
        sctl_set("kern.nvme_test.timeout_s", timeout_s) != 0 ||
        sctl_set("kern.nvme_test.admin_timeout_s", admin_s) != 0 ||
        sctl_set("kern.nvme_test.enable_aborts", aborts) != 0 ||
        sctl_set("kern.nvme_test.retry_count", retries) != 0)
        return -1;
    /* Apply the changed controller settings with a normal, non-stalled I/O. */
    uint8_t buf[4096];
    if (full_pread(fd, buf, sizeof(buf), off) != (ssize_t)sizeof(buf))
        return -1;
    return 0;
}

static int
arm_hook(int mode, int opcode, int abort_complete)
{
    g_epoch++;
    if (sctl_set("kern.nvme_test.epoch", g_epoch) != 0 ||
        sctl_set("kern.nvme_test.opcode", opcode) != 0 ||
        sctl_set("kern.nvme_test.abort_complete", abort_complete) != 0 ||
        sctl_set("kern.nvme_test.mode", mode) != 0)
        return -1;
    return 0;
}

static void
disarm_hook(void)
{
    g_epoch++;
    (void)sctl_set("kern.nvme_test.epoch", g_epoch);
    (void)sctl_set("kern.nvme_test.mode", 0);
}

struct io_thread {
    int fd;
    off_t off;
    int write;
    ssize_t rc;
    int err;
    long long ms;
};

static void *
io_thread_fn(void *arg)
{
    struct io_thread *t = (struct io_thread *)arg;
    uint8_t *buf = NULL;
    size_t len = 16384;
    if (posix_memalign((void **)&buf, 4096, len) != 0) {
        t->rc = -1;
        t->err = ENOMEM;
        return NULL;
    }
    fill_pattern(buf, len, 99);
    long long t0 = now_ms();
    if (t->write)
        t->rc = full_pwrite(t->fd, buf, len, t->off);
    else
        t->rc = full_pread(t->fd, buf, len, t->off);
    t->ms = now_ms() - t0;
    if (t->rc < 0)
        t->err = errno;
    free(buf);
    return NULL;
}

static int
find_raw_devices(char *raw_path, size_t raw_len, char *raw4k_path,
    size_t raw4k_len)
{
    DIR *d = opendir("/dev");
    struct dirent *de;
    char part_path[300] = "";
    int found4k = 0;
    if (d == NULL)
        return -1;
    while ((de = readdir(d)) != NULL) {
        const char *n = de->d_name;
        if (strncmp(n, "rdisk", 5) != 0)
            continue;
        const char *p = n + 5;
        int digits = 0;
        while (*p >= '0' && *p <= '9') { p++; digits++; }
        if (digits == 0)
            continue;
        if (*p == '\0') {
            char path[300];
            snprintf(path, sizeof(path), "/dev/%s", n);
            int t = open(path, O_RDONLY);
            if (t >= 0) {
                uint32_t b = 0;
                if (ioctl(t, DKIOCGETBLOCKSIZE, &b) == 0 && b == 4096) {
                    snprintf(raw4k_path, raw4k_len, "%s", path);
                    found4k = 1;
                }
                close(t);
            }
        } else if (strcmp(p, "s3") == 0) {
            char path[300];
            snprintf(path, sizeof(path), "/dev/%s", n);
            int t = open(path, O_RDONLY);
            if (t >= 0) {
                uint32_t b = 0;
                if (ioctl(t, DKIOCGETBLOCKSIZE, &b) == 0 && b == 512)
                    snprintf(part_path, sizeof(part_path), "%s", path);
                close(t);
            }
        }
    }
    closedir(d);
    if (!found4k || part_path[0] == '\0')
        return -1;
    snprintf(raw_path, raw_len, "%s", part_path);
    return 0;
}

int
main(int argc, char **argv)
{
    char raw_path[300] = "";
    char raw4k_path[300] = "";
    int fd = -1, fd4 = -1;
    uint32_t bs = 0, bs4 = 0;
    uint64_t nblks = 0, nblks4 = 0;
    off_t off = 8 * 1024 * 1024;
    (void)argc;
    (void)argv;

    (void)mlockall(MCL_CURRENT | MCL_FUTURE);

    for (int i = 0; i < 50; i++) {
        if (find_raw_devices(raw_path, sizeof(raw_path), raw4k_path,
                sizeof(raw4k_path)) == 0)
            break;
        usleep(100000);
    }
    if (raw_path[0] == '\0' || raw4k_path[0] == '\0') {
        printf("NVME-REC-DISCOVER-FAIL raw4k512=%d\n", raw_path[0] != '\0');
        return 1;
    }
    printf("NVME-REC-BEGIN raw=%s raw4k=%s\n", raw_path, raw4k_path);
    fflush(stdout);

    fd = open(raw_path, O_RDWR);
    if (fd < 0 || check_raw_dev(fd, raw_path, &bs, &nblks) != 0 ||
        (uint64_t)(off + 65536) / bs >= nblks) {
        printf("NVME-REC-OPEN-FAIL %s errno=%d\n", raw_path, errno);
        return 1;
    }
    if (verify_normal_io(fd, bs, off) != 0) {
        printf("NVME-REC-BASE-FAIL raw io errno=%d\n", errno);
        return 1;
    }
    printf("NVME-REC-BASE-OK blockSize=%u blocks=%llu\n", bs,
        (unsigned long long)nblks);
    fflush(stdout);

    /* F_FULLFSYNC on a root HFS+ file still works with the driver. */
    {
        char path[128];
        uint8_t *w = NULL, *r = NULL;
        size_t len = 8192;
        int f = -1;
        snprintf(path, sizeof(path), "/tmp/nvme_fullsync_%d.bin", (int)getpid());
        if (posix_memalign((void **)&w, 4096, len) == 0 &&
            posix_memalign((void **)&r, 4096, len) == 0) {
            fill_pattern(w, len, 7);
            memset(r, 0, len);
            f = open(path, O_CREAT | O_TRUNC | O_RDWR, 0600);
            if (f >= 0 && full_pwrite(f, w, len, 0) == (ssize_t)len &&
                fcntl(f, F_FULLFSYNC) == 0 && lseek(f, 0, SEEK_SET) == 0 &&
                full_pread(f, r, len, 0) == (ssize_t)len &&
                memcmp(w, r, len) == 0)
                printf("NVME-REC-FULLFSYNC-OK len=%zu\n", len);
            else {
                printf("NVME-REC-FULLFSYNC-FAIL errno=%d\n", errno);
                g_failures++;
            }
        }
        if (f >= 0) {
            close(f);
            unlink(path);
        }
        free(w);
        free(r);
    }

    /* Second namespace: 4096-byte logical blocks, unmap, unaligned buffers. */
    fd4 = open(raw4k_path, O_RDWR);
    if (fd4 < 0 || check_raw_dev(fd4, raw4k_path, &bs4, &nblks4) != 0 ||
        bs4 != 4096) {
        printf("NVME-REC-4K-OPEN-FAIL %s errno=%d bs=%u\n", raw4k_path,
            errno, bs4);
        return 1;
    }
    off_t off4 = bs4 * 1024ULL;
    if ((uint64_t)(off4 + 65536) >= nblks4 * bs4 ||
        verify_normal_io(fd4, bs4, off4) != 0) {
        printf("NVME-REC-4K-IO-FAIL errno=%d\n", errno);
        return 1;
    }
    {
        dk_extent_t ext[2];
        dk_unmap_t unmap;
        memset(&unmap, 0, sizeof(unmap));
        ext[0].offset = (uint64_t)(off4 + 8192);
        ext[0].length = 8192;
        ext[1].offset = (uint64_t)(off4 + 32768);
        ext[1].length = 4096;
        unmap.extents = ext;
        unmap.extentsCount = 2;
        if (ioctl(fd4, DKIOCUNMAP, &unmap) != 0) {
            printf("NVME-REC-UNMAP-FAIL errno=%d\n", errno);
            return 1;
        }
        if (verify_normal_io(fd4, bs4, off4 + 8192) != 0) {
            printf("NVME-REC-UNMAP-DATA-FAIL errno=%d\n", errno);
            return 1;
        }
        printf("NVME-REC-4K-UNMAP-OK blockSize=%u blocks=%llu\n", bs4,
            (unsigned long long)nblks4);
    }
    {
        size_t map_len = 16 * 4096;
        uint8_t *base = (uint8_t *)mmap(NULL, map_len, PROT_READ | PROT_WRITE,
            MAP_PRIVATE | MAP_ANON, -1, 0);
        off_t offu = off4 + 40960;
        if (base == MAP_FAILED) {
            printf("NVME-REC-UNALIGNED-MMAP-FAIL errno=%d\n", errno);
            return 1;
        }
        uint8_t *w1 = base + 4096 + 1;   /* forces the bounce path */
        uint8_t *r1 = base + 8192 + 1;
        uint8_t *w4 = base + 12288 + 4;  /* 4-byte aligned direct path */
        uint8_t *r4 = base + 16384 + 4;
        fill_pattern(w1, bs4, 11);
        memset(r1, 0, bs4);
        if (full_pwrite(fd4, w1, bs4, offu) != (ssize_t)bs4 ||
            flush_fd(fd4) != 0 || full_pread(fd4, r1, bs4, offu) != (ssize_t)bs4 ||
            memcmp(w1, r1, bs4) != 0) {
            printf("NVME-REC-UNALIGNED-BOUNCE-FAIL errno=%d\n", errno);
            return 1;
        }
        fill_pattern(w4, bs4, 13);
        memset(r4, 0, bs4);
        if (full_pwrite(fd4, w4, bs4, offu + bs4) != (ssize_t)bs4 ||
            flush_fd(fd4) != 0 ||
            full_pread(fd4, r4, bs4, offu + bs4) != (ssize_t)bs4 ||
            memcmp(w4, r4, bs4) != 0) {
            printf("NVME-REC-UNALIGNED-DIRECT-FAIL errno=%d\n", errno);
            return 1;
        }
        munmap(base, map_len);
        printf("NVME-REC-UNALIGNED-OK offset1_bounce=1 offset4_direct=1\n");
    }
    printf("NVME-REC-FEATURES-OK blocksize512=%u blocksize4096=%u\n", bs, bs4);
    fflush(stdout);

    /* Successful hardware abort for a stalled read, write and flush. */
    if (prepare_config(5, 5, 1, 0, fd, off) != 0) {
        printf("NVME-REC-PREP-FAIL\n");
        return 1;
    }
    {
        struct {
            const char *name;
            int opcode;
        } ops[3] = {
            {"read", 0x02},
            {"write", 0x01},
            {"flush", 0x00},
        };
        uint8_t *buf = NULL;
        if (posix_memalign((void **)&buf, 4096, 16384) != 0)
            return 1;
        for (int i = 0; i < 3; i++) {
            int dropped_before = sctl_get("kern.nvme_test.dropped");
            int synth_before = sctl_get("kern.nvme_test.abort_synth");
            if (arm_hook(1, ops[i].opcode, 1) != 0)
                return 1;
            long long t0 = now_ms();
            ssize_t n;
            int err = 0;
            if (ops[i].opcode == 0x02)
                n = full_pread(fd, buf, 16384, off);
            else if (ops[i].opcode == 0x01) {
                fill_pattern(buf, 16384, (uint32_t)(20 + i));
                n = full_pwrite(fd, buf, 16384, off + 32768);
            } else
                n = flush_fd(fd);
            if (n < 0)
                err = errno;
            long long ms = now_ms() - t0;
            int dropped_after = sctl_get("kern.nvme_test.dropped");
            int synth_after = sctl_get("kern.nvme_test.abort_synth");
            disarm_hook();
            printf("NVME-REC-ABORT-%s rc=%zd errno=%d ms=%lld dropped=%d synth=%d\n",
                ops[i].name, n, err, ms, dropped_after - dropped_before,
                synth_after - synth_before);
            if (n >= 0 || err == 0 || ms < 4000 || ms > 20000 ||
                dropped_after - dropped_before < 1 ||
                synth_after - synth_before < 1) {
                printf("NVME-REC-ABORT-%s-CHECK-FAIL\n", ops[i].name);
                return 1;
            }
            if (verify_normal_io(fd, bs, off + 65536) != 0) {
                printf("NVME-REC-ABORT-%s-RECOVER-FAIL errno=%d\n",
                    ops[i].name, errno);
                return 1;
            }
        }
        free(buf);
        printf("NVME-REC-ABORT-OK read/write/flush\n");
        fflush(stdout);
    }

    /* A lost completion triggers a controller reset and the command is
     * retried; verify the data checksum and that the disk works afterwards. */
    if (prepare_config(5, 5, 0, 1, fd, off) != 0)
        return 1;
    {
        size_t len = 16384;
        uint8_t *w = NULL, *r = NULL;
        if (posix_memalign((void **)&w, 4096, len) != 0 ||
            posix_memalign((void **)&r, 4096, len) != 0)
            return 1;
        fill_pattern(w, len, 31);
        if (full_pwrite(fd, w, len, off + 131072) != (ssize_t)len ||
            flush_fd(fd) != 0) {
            printf("NVME-REC-RESET-PREP-FAIL errno=%d\n", errno);
            return 1;
        }
        uint64_t expect_sum = fnv1a(w, len);
        if (arm_hook(1, 0x02, 0) != 0)
            return 1;
        long long t0 = now_ms();
        memset(r, 0, len);
        ssize_t n = full_pread(fd, r, len, off + 131072);
        long long ms = now_ms() - t0;
        disarm_hook();
        uint64_t got_sum = fnv1a(r, len);
        printf("NVME-REC-RESET-READ rc=%zd errno=%d ms=%lld checksum=%016llx expect=%016llx match=%d\n",
            n, errno, ms, (unsigned long long)got_sum,
            (unsigned long long)expect_sum,
            n == (ssize_t)len && got_sum == expect_sum);
        if (n != (ssize_t)len || got_sum != expect_sum || ms < 4000) {
            printf("NVME-REC-RESET-READ-CHECK-FAIL\n");
            return 1;
        }
        fill_pattern(w, len, 37);
        memset(r, 0, len);
        if (full_pwrite(fd, w, len, off + 196608) != (ssize_t)len ||
            flush_fd(fd) != 0 ||
            full_pread(fd, r, len, off + 196608) != (ssize_t)len) {
            printf("NVME-REC-RESET-DISK-FAIL errno=%d\n", errno);
            return 1;
        }
        uint64_t sum2 = fnv1a(w, len);
        uint64_t got2 = fnv1a(r, len);
        printf("NVME-REC-RESET-DISK-OK checksum=%016llx match=%d\n",
            (unsigned long long)got2, sum2 == got2);
        if (sum2 != got2) {
            printf("NVME-REC-RESET-DISK-CHECK-FAIL\n");
            return 1;
        }
        free(w);
        free(r);
    }
    fflush(stdout);

    /* Never-recovering drive: drop every completion.  A reset that never
     * finishes must fail the controller and return errors to the waiting
     * read, write and flush. */
    if (prepare_config(5, 5, 0, 0, fd, off) != 0)
        return 1;
    if (arm_hook(2, 0, 0) != 0)
        return 1;
    {
        struct io_thread rd, wr;
        pthread_t trd, twr;
        memset(&rd, 0, sizeof(rd));
        memset(&wr, 0, sizeof(wr));
        rd.fd = fd; rd.off = off + 262144; rd.write = 0;
        wr.fd = fd; wr.off = off + 327680; wr.write = 1;
        if (pthread_create(&trd, NULL, io_thread_fn, &rd) != 0 ||
            pthread_create(&twr, NULL, io_thread_fn, &wr) != 0) {
            printf("NVME-REC-NEVER-THREAD-FAIL\n");
            return 1;
        }
        usleep(200000);
        long long tf0 = now_ms();
        int flush_rc = flush_fd(fd);
        int flush_err = (flush_rc < 0) ? errno : 0;
        long long flush_ms = now_ms() - tf0;
        pthread_join(trd, NULL);
        pthread_join(twr, NULL);
        printf("NVME-REC-NEVER-READ rc=%zd errno=%d ms=%lld\n",
            rd.rc, rd.err, rd.ms);
        printf("NVME-REC-NEVER-WRITE rc=%zd errno=%d ms=%lld\n",
            wr.rc, wr.err, wr.ms);
        printf("NVME-REC-NEVER-FLUSH rc=%d errno=%d ms=%lld\n",
            flush_rc, flush_err, flush_ms);
        if (rd.rc >= 0 || wr.rc >= 0 || flush_rc >= 0 ||
            rd.ms > 30000 || wr.ms > 30000 || flush_ms > 30000) {
            printf("NVME-REC-NEVER-CHECK-FAIL\n");
            return 1;
        }
        printf("NVME-REC-NEVER-OK\n");
    }
    fflush(stdout);
    printf("NVME-GATE-DONE\n");
    fflush(stdout);
    return g_failures ? 1 : 0;
}
