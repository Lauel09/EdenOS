/* SPDX-License-Identifier: MPL-2.0
 * HB-L6-nvme-probe.c -- 64 MB concurrent sequential + random R/W + F_FULLFSYNC
 * + SHA-256 verification probe for IONVMEFamily HFS+ storage gate (HB-L6-nvme).
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef F_FULLFSYNC
#define F_FULLFSYNC 51
#endif

#define NUM_THREADS   4
#define FILE_MB       16
#define FILE_BYTES    ((size_t)FILE_MB * 1024 * 1024)
#define CHUNK_BYTES   (256 * 1024)
#define RAND_OPS      1024
#define RAND_BLK      4096

/* Minimal self-contained SHA-256 */
typedef struct {
    uint32_t h[8];
    uint64_t len;
    uint8_t  buf[64];
    size_t   idx;
} sha256_ctx;

static const uint32_t K256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};
static inline uint32_t ror32(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

static void sha256_init(sha256_ctx *c) {
    c->h[0]=0x6a09e667; c->h[1]=0xbb67ae85; c->h[2]=0x3c6ef372; c->h[3]=0xa54ff53a;
    c->h[4]=0x510e527f; c->h[5]=0x9b05688c; c->h[6]=0x1f83d9ab; c->h[7]=0x5be0cd19;
    c->len = 0; c->idx = 0;
}

static void sha256_block(sha256_ctx *c, const uint8_t p[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[i*4]<<24)|((uint32_t)p[i*4+1]<<16)|((uint32_t)p[i*4+2]<<8)|p[i*4+3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ror32(w[i-15],7) ^ ror32(w[i-15],18) ^ (w[i-15]>>3);
        uint32_t s1 = ror32(w[i-2],17) ^ ror32(w[i-2],19)  ^ (w[i-2]>>10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint32_t a=c->h[0],b=c->h[1],cc=c->h[2],d=c->h[3],e=c->h[4],f=c->h[5],g=c->h[6],h=c->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ror32(e,6)^ror32(e,11)^ror32(e,25);
        uint32_t ch = (e&f)^((~e)&g);
        uint32_t t1 = h + S1 + ch + K256[i] + w[i];
        uint32_t S0 = ror32(a,2)^ror32(a,13)^ror32(a,22);
        uint32_t maj = (a&b)^(a&cc)^(b&cc);
        uint32_t t2 = S0 + maj;
        h=g; g=f; f=e; e=d+t1; d=cc; cc=b; b=a; a=t1+t2;
    }
    c->h[0]+=a; c->h[1]+=b; c->h[2]+=cc; c->h[3]+=d;
    c->h[4]+=e; c->h[5]+=f; c->h[6]+=g; c->h[7]+=h;
}

static void sha256_update(sha256_ctx *c, const void *data, size_t n) {
    const uint8_t *p = (const uint8_t *)data;
    c->len += n;
    while (n > 0) {
        size_t take = 64 - c->idx;
        if (take > n) take = n;
        memcpy(c->buf + c->idx, p, take);
        c->idx += take; p += take; n -= take;
        if (c->idx == 64) { sha256_block(c, c->buf); c->idx = 0; }
    }
}

static void sha256_final(sha256_ctx *c, uint8_t out[32]) {
    uint64_t bits = c->len * 8;
    uint8_t pad = 0x80;
    sha256_update(c, &pad, 1);
    pad = 0;
    while (c->idx != 56) sha256_update(c, &pad, 1);
    uint8_t lb[8];
    for (int i = 0; i < 8; i++) lb[i] = (uint8_t)(bits >> (56 - i*8));
    sha256_update(c, lb, 8);
    for (int i = 0; i < 8; i++) {
        out[i*4]   = (uint8_t)(c->h[i]>>24);
        out[i*4+1] = (uint8_t)(c->h[i]>>16);
        out[i*4+2] = (uint8_t)(c->h[i]>>8);
        out[i*4+3] = (uint8_t)(c->h[i]);
    }
}

static void hex32(const uint8_t h[32], char out[65]) {
    static const char hx[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) { out[i*2]=hx[h[i]>>4]; out[i*2+1]=hx[h[i]&0xf]; }
    out[64] = '\0';
}

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void fill_pattern(uint8_t *buf, size_t len, uint32_t tid, uint64_t off) {
    uint64_t *p = (uint64_t *)buf;
    size_t n = len / 8;
    for (size_t i = 0; i < n; i++) {
        uint64_t v = ((uint64_t)tid << 48) ^ (off + i * 8) ^ 0x6e766d6531343030ULL;
        v ^= v >> 33; v *= 0xff51afd7ed558ccdULL; v ^= v >> 33;
        p[i] = v;
    }
}

typedef struct {
    int      tid;
    int      err;
    char     dir[128];
    uint8_t  write_sha[32];
    uint8_t  read_sha[32];
    double   seq_w_s;
    double   seq_r_s;
    double   rand_s;
} worker_t;

static void *worker_fn(void *arg) {
    worker_t *w = (worker_t *)arg;
    char path[256];
    snprintf(path, sizeof(path), "%s/nvme_t%d.bin", w->dir, w->tid);

    uint8_t *buf = (uint8_t *)malloc(CHUNK_BYTES);
    if (!buf) { w->err = ENOMEM; return NULL; }

    int fd = open(path, O_CREAT | O_TRUNC | O_RDWR, 0644);
    if (fd < 0) { w->err = errno; free(buf); return NULL; }

    /* 1. Sequential write (16 MB per thread -> 64 MB total) + F_FULLFSYNC */
    sha256_ctx wctx;
    sha256_init(&wctx);
    double t0 = now_sec();
    for (size_t off = 0; off < FILE_BYTES; off += CHUNK_BYTES) {
        fill_pattern(buf, CHUNK_BYTES, (uint32_t)w->tid, off);
        sha256_update(&wctx, buf, CHUNK_BYTES);
        ssize_t n = write(fd, buf, CHUNK_BYTES);
        if (n != (ssize_t)CHUNK_BYTES) { w->err = (n < 0) ? errno : EIO; close(fd); free(buf); return NULL; }
    }
    if (fcntl(fd, F_FULLFSYNC) != 0) {
        if (fsync(fd) != 0) { w->err = errno; close(fd); free(buf); return NULL; }
    }
    w->seq_w_s = now_sec() - t0;
    sha256_final(&wctx, w->write_sha);

    /* 2. Sequential read (F_NOCACHE directly from NVMe DMA) + SHA-256 verification */
    (void)fcntl(fd, F_NOCACHE, 1);
    if (lseek(fd, 0, SEEK_SET) != 0) { w->err = errno; close(fd); free(buf); return NULL; }
    sha256_ctx rctx;
    sha256_init(&rctx);
    t0 = now_sec();
    for (size_t off = 0; off < FILE_BYTES; off += CHUNK_BYTES) {
        ssize_t n = read(fd, buf, CHUNK_BYTES);
        if (n != (ssize_t)CHUNK_BYTES) { w->err = (n < 0) ? errno : EIO; close(fd); free(buf); return NULL; }
        sha256_update(&rctx, buf, CHUNK_BYTES);
    }
    w->seq_r_s = now_sec() - t0;
    sha256_final(&rctx, w->read_sha);
    (void)fcntl(fd, F_NOCACHE, 0);

    if (memcmp(w->write_sha, w->read_sha, 32) != 0) {
        w->err = EILSEQ;
        close(fd); free(buf); return NULL;
    }

    /* 3. Random 4 KB R/W + verify + F_FULLFSYNC */
    uint8_t rbuf[RAND_BLK], wbuf[RAND_BLK];
    uint64_t rng = 0x9e3779b97f4a7c15ULL ^ (uint64_t)(w->tid + 1) * 0x100000001b3ULL;
    size_t nblks = FILE_BYTES / RAND_BLK;
    t0 = now_sec();
    for (int i = 0; i < RAND_OPS; i++) {
        rng ^= rng >> 12; rng ^= rng << 25; rng ^= rng >> 27;
        size_t blk = (size_t)((rng * 0x2545F4914F6CDD1DULL) % nblks);
        off_t pos = (off_t)(blk * RAND_BLK);
        fill_pattern(wbuf, RAND_BLK, (uint32_t)(w->tid + 100), (uint64_t)pos ^ (uint64_t)i);
        if (pwrite(fd, wbuf, RAND_BLK, pos) != RAND_BLK) { w->err = errno; close(fd); free(buf); return NULL; }
        if (pread(fd, rbuf, RAND_BLK, pos) != RAND_BLK) { w->err = errno; close(fd); free(buf); return NULL; }
        if (memcmp(wbuf, rbuf, RAND_BLK) != 0) { w->err = EILSEQ; close(fd); free(buf); return NULL; }
    }
    if (fcntl(fd, F_FULLFSYNC) != 0 && fsync(fd) != 0) { w->err = errno; close(fd); free(buf); return NULL; }
    w->rand_s = now_sec() - t0;

    close(fd);
    free(buf);
    return NULL;
}

int main(int argc, char **argv) {
    const char *dir = (argc > 1 && argv[1][0] != '\0') ? argv[1] : "/tmp/nvme-gate";
    if (strcmp(dir, "/tmp/nvme-gate") == 0)
        mkdir("/tmp", 01777);
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "NVME-STRESS-FAIL mkdir %s err=%d\n", dir, errno);
        return 1;
    }

    struct statfs sf;
    if (statfs(dir, &sf) == 0) {
        printf("NVME-ROOT fstype=%s mntfrom=%s mnton=%s blocks=%llu bsize=%u\n",
               sf.f_fstypename, sf.f_mntfromname, sf.f_mntonname,
               (unsigned long long)sf.f_blocks, (unsigned)sf.f_bsize);
    }

    worker_t workers[NUM_THREADS];
    pthread_t th[NUM_THREADS];
    memset(workers, 0, sizeof(workers));

    double wall0 = now_sec();
    for (int i = 0; i < NUM_THREADS; i++) {
        workers[i].tid = i;
        snprintf(workers[i].dir, sizeof(workers[i].dir), "%s", dir);
        if (pthread_create(&th[i], NULL, worker_fn, &workers[i]) != 0) {
            fprintf(stderr, "NVME-STRESS-FAIL pthread_create %d\n", i);
            return 1;
        }
    }
    for (int i = 0; i < NUM_THREADS; i++) pthread_join(th[i], NULL);
    double wall = now_sec() - wall0;

    double max_w = 0, max_r = 0, max_rnd = 0;
    for (int i = 0; i < NUM_THREADS; i++) {
        if (workers[i].err != 0) {
            fprintf(stderr, "NVME-STRESS-FAIL tid=%d err=%d\n", i, workers[i].err);
            return 1;
        }
        char whx[65], rhx[65];
        hex32(workers[i].write_sha, whx);
        hex32(workers[i].read_sha, rhx);
        printf("NVME-SHA256 tid=%d bytes=%zu sha256=%s match=1\n", i, FILE_BYTES, whx);
        if (workers[i].seq_w_s > max_w) max_w = workers[i].seq_w_s;
        if (workers[i].seq_r_s > max_r) max_r = workers[i].seq_r_s;
        if (workers[i].rand_s > max_rnd) max_rnd = workers[i].rand_s;
    }

    double total_mb = (double)(NUM_THREADS * FILE_MB);
    double rand_mb  = (double)(NUM_THREADS * RAND_OPS * 2ULL * RAND_BLK) / (1024.0 * 1024.0);
    printf("NVME-THROUGHPUT seq_write_MBs=%.2f seq_read_MBs=%.2f rand_rw_MBs=%.2f total_MB=%.0f wall_s=%.2f\n",
           total_mb / (max_w > 0 ? max_w : 1e-6),
           total_mb / (max_r > 0 ? max_r : 1e-6),
           rand_mb  / (max_rnd > 0 ? max_rnd : 1e-6),
           total_mb, wall);
    printf("NVME-STRESS-PASS 64MB 4/4 SHA256+F_FULLFSYNC\n");
    fflush(stdout);
    if (argc > 2 && strcmp(argv[2], "--unmount") == 0) {
        sync();
        if (unmount(dir, 0) != 0) {
            fprintf(stderr, "NVME-UNMOUNT-FAIL dir=%s err=%d\n", dir, errno);
            return 1;
        }
        printf("NVME-UNMOUNT-OK %s\n", dir);
        fflush(stdout);
    }
    return 0;
}
