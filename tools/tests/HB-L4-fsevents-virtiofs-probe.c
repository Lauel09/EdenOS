/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-L4-fsevents-virtiofs-probe.c - Dual-mode verification probe for:
 *   1. Multi-process FSEvents delivery (Process A subscribes, Process B
 *      creates/modifies/renames/deletes files in nested dirs; verifies <1s
 *      delivery, 0 missed events, 0 FD leaks).
 *   2. IOVirtIOFS mounted host-guest shared filesystem (readdir, getattr,
 *      lookup, 16 MiB host->guest SHA-256 read verify, mkdir/create/rename/
 *      unlink/rmdir, and 4 MiB guest->host write + SHA-256 verify).
 */

#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef HOST_FSEVENTS_TEST
#include "../../Frameworks/FSEvents/FSEvents.h"
#else
#include <CoreServices/CoreServices.h>
#endif

/* =========================================================================
 * Self-contained SHA-256 (FIPS 180-4)
 * ========================================================================= */

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t  data[64];
    size_t   datalen;
} sha256_ctx_t;

static const uint32_t k_sha256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static inline uint32_t rotr32(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(sha256_ctx_t *ctx, const uint8_t data[64]) {
    uint32_t m[64];
    for (int i = 0; i < 16; i++) {
        m[i] = ((uint32_t)data[i * 4] << 24) |
               ((uint32_t)data[i * 4 + 1] << 16) |
               ((uint32_t)data[i * 4 + 2] << 8) |
               ((uint32_t)data[i * 4 + 3]);
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(m[i - 15], 7) ^ rotr32(m[i - 15], 18) ^ (m[i - 15] >> 3);
        uint32_t s1 = rotr32(m[i - 2], 17) ^ rotr32(m[i - 2], 19) ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }

    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];

    for (int i = 0; i < 64; i++) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + k_sha256[i] + m[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;

        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void sha256_init(sha256_ctx_t *ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

static void sha256_update(sha256_ctx_t *ctx, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        ctx->data[ctx->datalen++] = data[i];
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha256_final_hex(sha256_ctx_t *ctx, char hex[65]) {
    size_t i = ctx->datalen;
    ctx->bitlen += (uint64_t)ctx->datalen * 8;
    ctx->data[i++] = 0x80;
    if (i > 56) {
        while (i < 64) ctx->data[i++] = 0;
        sha256_transform(ctx, ctx->data);
        i = 0;
    }
    while (i < 56) ctx->data[i++] = 0;
    for (int j = 0; j < 8; j++) {
        ctx->data[63 - j] = (uint8_t)(ctx->bitlen >> (j * 8));
    }
    sha256_transform(ctx, ctx->data);

    static const char digits[] = "0123456789abcdef";
    for (int k = 0; k < 8; k++) {
        for (int b = 0; b < 4; b++) {
            uint8_t v = (uint8_t)(ctx->state[k] >> ((3 - b) * 8));
            hex[(k * 4 + b) * 2] = digits[v >> 4];
            hex[(k * 4 + b) * 2 + 1] = digits[v & 0xf];
        }
    }
    hex[64] = '\0';
}

/* =========================================================================
 * Part 1: Multi-Process FSEvents Probe
 * ========================================================================= */

static double now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec * 1000.0 + (double)tv.tv_usec / 1000.0;
}

static int count_open_fds(void) {
    int n = 0;
    for (int fd = 0; fd < 512; fd++) {
        if (fcntl(fd, F_GETFD) != -1) n++;
    }
    return n;
}

typedef struct {
    int got_dir1;
    int got_dir2;
    int got_create;
    int got_modify;
    int got_rename_old;
    int got_rename_new;
    int got_delete;
    double last_event_ms;
} fse_state_t;

static void fse_callback(ConstFSEventStreamRef streamRef,
                         void *clientCallBackInfo,
                         size_t numEvents,
                         void *eventPaths,
                         const FSEventStreamEventFlags eventFlags[],
                         const FSEventStreamEventId eventIds[]) {
    (void)streamRef;
    (void)eventIds;
    fse_state_t *st = (fse_state_t *)clientCallBackInfo;
    char **paths = (char **)eventPaths;
    double t = now_ms();

    for (size_t i = 0; i < numEvents; i++) {
        const char *p = paths[i];
        FSEventStreamEventFlags fl = eventFlags[i];
        if (strstr(p, "/sub/deep/alpha.txt")) {
            if ((fl & kFSEventStreamEventFlagItemCreated) &&
                (fl & kFSEventStreamEventFlagItemIsFile)) {
                st->got_create = 1;
            }
            if (fl & kFSEventStreamEventFlagItemModified) {
                st->got_modify = 1;
            }
            if (fl & kFSEventStreamEventFlagItemRenamed) {
                st->got_rename_old = 1;
            }
        } else if (strstr(p, "/sub/deep/beta.txt")) {
            if (fl & kFSEventStreamEventFlagItemRenamed) {
                st->got_rename_new = 1;
            }
            if (fl & kFSEventStreamEventFlagItemRemoved) {
                st->got_delete = 1;
            }
        } else if (strstr(p, "/sub/deep")) {
            if ((fl & kFSEventStreamEventFlagItemCreated) &&
                (fl & kFSEventStreamEventFlagItemIsDir)) {
                st->got_dir2 = 1;
            }
        } else if (strstr(p, "/sub")) {
            if ((fl & kFSEventStreamEventFlagItemCreated) &&
                (fl & kFSEventStreamEventFlagItemIsDir)) {
                st->got_dir1 = 1;
            }
        }
        st->last_event_ms = t;
    }
}

static int run_fsevents_probe(void) {
    char root[256];
    snprintf(root, sizeof(root), "/tmp/hbl4_fse_%d", (int)getpid());
    mkdir(root, 0755);

    /* Warm up libdispatch's one-time process-global kqueue manager FD so
     * fd_leak strictly measures per-stream FSEvents FD leaks. */
    {
        CFStringRef wPath = CFStringCreateWithCString(kCFAllocatorDefault, root,
                                                      kCFStringEncodingUTF8);
        CFArrayRef wPaths = CFArrayCreate(kCFAllocatorDefault, (const void **)&wPath,
                                          1, &kCFTypeArrayCallBacks);
        fse_state_t wst;
        memset(&wst, 0, sizeof(wst));
        FSEventStreamContext wctx = {0, &wst, NULL, NULL, NULL};
        FSEventStreamRef ws = FSEventStreamCreate(
            kCFAllocatorDefault, fse_callback, &wctx, wPaths,
            kFSEventStreamEventIdSinceNow, 0.05, kFSEventStreamCreateFlagFileEvents);
        CFRelease(wPaths);
        CFRelease(wPath);
        if (ws) {
            dispatch_queue_t wq = dispatch_queue_create("org.edenos.hbl4.warm", DISPATCH_QUEUE_SERIAL);
            FSEventStreamSetDispatchQueue(ws, wq);
            FSEventStreamStart(ws);
            FSEventStreamStop(ws);
            FSEventStreamInvalidate(ws);
            FSEventStreamRelease(ws);
            dispatch_release(wq);
        }
    }

    int fds_before = count_open_fds();
    fse_state_t st;
    memset(&st, 0, sizeof(st));

    CFStringRef cfPath = CFStringCreateWithCString(kCFAllocatorDefault, root,
                                                   kCFStringEncodingUTF8);
    CFArrayRef paths = CFArrayCreate(kCFAllocatorDefault, (const void **)&cfPath,
                                     1, &kCFTypeArrayCallBacks);
    FSEventStreamContext ctx = {0, &st, NULL, NULL, NULL};
    FSEventStreamRef stream = FSEventStreamCreate(
        kCFAllocatorDefault,
        fse_callback,
        &ctx,
        paths,
        kFSEventStreamEventIdSinceNow,
        0.05,
        kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagNoDefer);

    CFRelease(paths);
    CFRelease(cfPath);

    if (!stream) {
        fprintf(stderr, "FSEVENTS-MP-FAIL: FSEventStreamCreate returned NULL\n");
        return 1;
    }

    dispatch_queue_t q = dispatch_queue_create("org.edenos.hbl4.fse", DISPATCH_QUEUE_SERIAL);
    FSEventStreamSetDispatchQueue(stream, q);
    if (!FSEventStreamStart(stream)) {
        fprintf(stderr, "FSEVENTS-MP-FAIL: FSEventStreamStart failed\n");
        return 1;
    }

    usleep(120000);
    double child_done_ms = 0.0;

    pid_t pid = fork();
    if (pid == 0) {
        /* Process B: nested dir create + file create/modify/rename/delete */
        char p1[320], p2[320], fa[320], fb[320];
        snprintf(p1, sizeof(p1), "%s/sub", root);
        snprintf(p2, sizeof(p2), "%s/sub/deep", root);
        snprintf(fa, sizeof(fa), "%s/sub/deep/alpha.txt", root);
        snprintf(fb, sizeof(fb), "%s/sub/deep/beta.txt", root);

        if (mkdir(p1, 0755) != 0) _exit(10);
        usleep(120000);
        if (mkdir(p2, 0755) != 0) _exit(11);
        usleep(120000);

        int fd = open(fa, O_CREAT | O_WRONLY | O_TRUNC, 0644);
        if (fd < 0) _exit(12);
        if (write(fd, "hello", 5) != 5) _exit(13);
        close(fd);
        usleep(150000);

        fd = open(fa, O_WRONLY | O_APPEND);
        if (fd < 0) _exit(14);
        if (write(fd, " world\n", 7) != 7) _exit(15);
        close(fd);
        usleep(150000);

        if (rename(fa, fb) != 0) _exit(16);
        usleep(150000);

        if (unlink(fb) != 0) _exit(17);
        _exit(0);
    }

    int status = 0;
    waitpid(pid, &status, 0);
    child_done_ms = now_ms();

    /* Wait up to 900ms for all events to be delivered */
    for (int i = 0; i < 45; i++) {
        FSEventStreamFlushSync(stream);
        if (st.got_dir1 && st.got_dir2 && st.got_create &&
            st.got_modify && st.got_rename_old && st.got_rename_new &&
            st.got_delete) {
            break;
        }
        usleep(20000);
    }

    double delivery_latency = st.last_event_ms - child_done_ms;
    if (delivery_latency < 0.0) delivery_latency = 0.0;

    FSEventStreamStop(stream);
    FSEventStreamInvalidate(stream);
    FSEventStreamRelease(stream);
    dispatch_release(q);

    /* Cleanup temp dirs */
    char p2[320], p1[320];
    snprintf(p2, sizeof(p2), "%s/sub/deep", root);
    snprintf(p1, sizeof(p1), "%s/sub", root);
    rmdir(p2);
    rmdir(p1);
    rmdir(root);

    int fds_after = count_open_fds();
    int fd_leak = fds_after - fds_before;

    int ok = WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
             st.got_dir1 && st.got_dir2 && st.got_create &&
             st.got_modify && st.got_rename_old && st.got_rename_new &&
             st.got_delete && delivery_latency < 1000.0 && fd_leak == 0;

    printf("FSEVENTS-MP-%s dir1=%d dir2=%d create=%d modify=%d rename_old=%d rename_new=%d delete=%d latency_ms=%.1f fd_leak=%d\n",
           ok ? "PASS" : "FAIL",
           st.got_dir1, st.got_dir2, st.got_create, st.got_modify,
           st.got_rename_old, st.got_rename_new, st.got_delete,
           delivery_latency, fd_leak);
    fflush(stdout);
    return ok ? 0 : 1;
}

/* =========================================================================
 * Part 2: VirtIO-FS / VirtIO-9P Mounted Filesystem Probe
 * ========================================================================= */

static int run_virtiofs_probe(const char *mnt, const char *expected_sha) {
    /* 1. readdir check */
    DIR *d = opendir(mnt);
    if (!d) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: opendir(%s): %s\n", mnt, strerror(errno));
        return 1;
    }
    int saw_host_file = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, "host_16mb.bin") == 0) {
            saw_host_file = 1;
        }
    }
    closedir(d);
    if (!saw_host_file) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: host_16mb.bin missing from readdir(%s)\n", mnt);
        return 1;
    }

    /* 2. getattr + 16 MiB host->guest read + SHA-256 */
    char host_path[512];
    snprintf(host_path, sizeof(host_path), "%s/host_16mb.bin", mnt);
    struct stat st;
    if (stat(host_path, &st) != 0) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: stat(%s): %s\n", host_path, strerror(errno));
        return 1;
    }
    if (st.st_size != 16 * 1024 * 1024) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: host_16mb.bin size=%lld != 16777216\n",
                (long long)st.st_size);
        return 1;
    }

    int fd = open(host_path, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: open(%s): %s\n", host_path, strerror(errno));
        return 1;
    }
    uint8_t *buf = (uint8_t *)malloc(65536);
    if (!buf) {
        close(fd);
        return 1;
    }

    sha256_ctx_t sctx;
    sha256_init(&sctx);
    size_t total = 0;
    for (;;) {
        ssize_t n = read(fd, buf, 65536);
        if (n < 0) {
            fprintf(stderr, "VIRTIOFS-GUEST-FAIL: read(%s): %s\n", host_path, strerror(errno));
            free(buf);
            close(fd);
            return 1;
        }
        if (n == 0) break;
        sha256_update(&sctx, buf, (size_t)n);
        total += (size_t)n;
    }
    close(fd);

    char got_sha[65];
    sha256_final_hex(&sctx, got_sha);
    if (total != 16 * 1024 * 1024 || strcmp(got_sha, expected_sha) != 0) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: 16MB mismatch total=%zu got=%s exp=%s\n",
                total, got_sha, expected_sha);
        free(buf);
        return 1;
    }

    /* 3. mkdir / create / write / rename / read / unlink / rmdir */
    char dirp[512], f1[512], f2[512];
    snprintf(dirp, sizeof(dirp), "%s/guest_ops_dir", mnt);
    snprintf(f1, sizeof(f1), "%s/guest_ops_dir/a.txt", mnt);
    snprintf(f2, sizeof(f2), "%s/guest_ops_dir/b.txt", mnt);

    if (mkdir(dirp, 0755) != 0) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: mkdir(%s): %s\n", dirp, strerror(errno));
        free(buf);
        return 1;
    }
    fd = open(f1, O_CREAT | O_RDWR | O_TRUNC, 0644);
    if (fd < 0) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: create(%s): %s\n", f1, strerror(errno));
        free(buf);
        return 1;
    }
    const char *msg = "eden-virtiofs-ops-ok";
    if (write(fd, msg, strlen(msg)) != (ssize_t)strlen(msg)) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: write(%s): %s\n", f1, strerror(errno));
        close(fd);
        free(buf);
        return 1;
    }
    fsync(fd);
    close(fd);

    if (rename(f1, f2) != 0) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: rename(%s->%s): %s\n", f1, f2, strerror(errno));
        free(buf);
        return 1;
    }
    fd = open(f2, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: open(%s): %s\n", f2, strerror(errno));
        free(buf);
        return 1;
    }
    char rbuf[64] = {0};
    ssize_t rn = read(fd, rbuf, sizeof(rbuf) - 1);
    close(fd);
    if (rn != (ssize_t)strlen(msg) || strcmp(rbuf, msg) != 0) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: verify renamed content failed\n");
        free(buf);
        return 1;
    }
    if (unlink(f2) != 0) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: unlink(%s): %s\n", f2, strerror(errno));
        free(buf);
        return 1;
    }
    if (rmdir(dirp) != 0) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: rmdir(%s): %s\n", dirp, strerror(errno));
        free(buf);
        return 1;
    }

    /* 4. Guest->Host 4 MiB write + SHA-256 */
    char out_path[512];
    snprintf(out_path, sizeof(out_path), "%s/guest_out.bin", mnt);
    fd = open(out_path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd < 0) {
        fprintf(stderr, "VIRTIOFS-GUEST-FAIL: open(%s): %s\n", out_path, strerror(errno));
        free(buf);
        return 1;
    }

    sha256_ctx_t wctx;
    sha256_init(&wctx);
    uint64_t rng = 0x564653314544454eULL;
    const size_t out_total = 4 * 1024 * 1024;
    for (size_t done = 0; done < out_total; done += 65536) {
        for (size_t i = 0; i < 65536; i++) {
            rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
            buf[i] = (uint8_t)(rng >> 56);
        }
        sha256_update(&wctx, buf, 65536);
        ssize_t wn = write(fd, buf, 65536);
        if (wn != 65536) {
            fprintf(stderr, "VIRTIOFS-GUEST-FAIL: write(%s) short=%zd err=%s\n",
                    out_path, wn, strerror(errno));
            close(fd);
            free(buf);
            return 1;
        }
    }
    fsync(fd);
    close(fd);
    free(buf);

    char out_sha[65];
    sha256_final_hex(&wctx, out_sha);

    printf("VIRTIOFS-GUEST-PASS host16mb_sha256=%s guest_out_sha256=%s ops_ok=1\n",
           got_sha, out_sha);
    fflush(stdout);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s fsevents | virtiofs <mountpoint> <expected_sha256>\n", argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "fsevents") == 0) {
        return run_fsevents_probe();
    }
    if (strcmp(argv[1], "virtiofs") == 0 && argc >= 4) {
        return run_virtiofs_probe(argv[2], argv[3]);
    }
    fprintf(stderr, "usage: %s fsevents | virtiofs <mountpoint> <expected_sha256>\n", argv[0]);
    return 2;
}
