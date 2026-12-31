/* SPDX-License-Identifier: MPL-2.0
 * HB-L1-virtioblk-probe.c -- Guest storage stress, F_FULLFSYNC durability,
 * and post-crash SHA-256 verification probe for IOVirtIOBlock root HFS+.
 */
#include <errno.h>
#include <fcntl.h>
#include <libkern/OSByteOrder.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/disk.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifndef HFS_ENABLE_JOURNALING
#define HFS_ENABLE_JOURNALING 0x082969
#endif
#ifndef kJIJournalInFSMask
#define kJIJournalInFSMask 0x00000001
#endif

struct hfs_jib {
    uint32_t flags;
    uint32_t device_signature[8];
    uint64_t offset;
    uint64_t size;
    uint32_t reserved[32];
} __attribute__((packed));

/* Compact self-contained SHA-256 (FIPS 180-4) */
struct sha256_ctx {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t  buf[64];
    size_t   buflen;
};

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

static inline uint32_t rotr(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

static void sha256_transform(struct sha256_ctx *c, const uint8_t b[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = ((uint32_t)b[i*4]<<24)|((uint32_t)b[i*4+1]<<16)|((uint32_t)b[i*4+2]<<8)|b[i*4+3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = rotr(w[i-15],7) ^ rotr(w[i-15],18) ^ (w[i-15]>>3);
        uint32_t s1 = rotr(w[i-2],17) ^ rotr(w[i-2],19) ^ (w[i-2]>>10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint32_t a=c->state[0], b0=c->state[1], c0=c->state[2], d=c->state[3];
    uint32_t e=c->state[4], f=c->state[5], g=c->state[6], h=c->state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = rotr(e,6) ^ rotr(e,11) ^ rotr(e,25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + K256[i] + w[i];
        uint32_t S0 = rotr(a,2) ^ rotr(a,13) ^ rotr(a,22);
        uint32_t maj = (a & b0) ^ (a & c0) ^ (b0 & c0);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c0; c0 = b0; b0 = a; a = t1 + t2;
    }
    c->state[0]+=a; c->state[1]+=b0; c->state[2]+=c0; c->state[3]+=d;
    c->state[4]+=e; c->state[5]+=f; c->state[6]+=g; c->state[7]+=h;
}

static void sha256_init(struct sha256_ctx *c) {
    c->state[0]=0x6a09e667; c->state[1]=0xbb67ae85; c->state[2]=0x3c6ef372; c->state[3]=0xa54ff53a;
    c->state[4]=0x510e527f; c->state[5]=0x9b05688c; c->state[6]=0x1f83d9ab; c->state[7]=0x5be0cd19;
    c->bitlen = 0; c->buflen = 0;
}

static void sha256_update(struct sha256_ctx *c, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        c->buf[c->buflen++] = data[i];
        if (c->buflen == 64) {
            sha256_transform(c, c->buf);
            c->bitlen += 512;
            c->buflen = 0;
        }
    }
}

static void sha256_final_hex(struct sha256_ctx *c, char out[65]) {
    uint64_t total_bits = c->bitlen + (uint64_t)c->buflen * 8;
    c->buf[c->buflen++] = 0x80;
    if (c->buflen > 56) {
        while (c->buflen < 64) c->buf[c->buflen++] = 0;
        sha256_transform(c, c->buf);
        c->buflen = 0;
    }
    while (c->buflen < 56) c->buf[c->buflen++] = 0;
    for (int i = 7; i >= 0; i--) c->buf[56 + (7 - i)] = (uint8_t)(total_bits >> (i * 8));
    sha256_transform(c, c->buf);
    for (int i = 0; i < 8; i++) sprintf(out + i * 8, "%08x", c->state[i]);
    out[64] = '\0';
}

static int sha256_file(const char *path, char out[65]) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    struct sha256_ctx ctx;
    sha256_init(&ctx);
    uint8_t buf[65536];
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf))) > 0)
        sha256_update(&ctx, buf, (size_t)n);
    close(fd);
    if (n < 0) return -1;
    sha256_final_hex(&ctx, out);
    return 0;
}

static double now_sec(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec + (double)tv.tv_usec / 1e6;
}

static void fill_pattern(uint8_t *buf, size_t len, uint64_t seed) {
    uint64_t x = seed ^ 0x9e3779b97f4a7c15ULL;
    size_t i = 0;
    for (; i + 8 <= len; i += 8) {
        x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
        uint64_t v = x * 0x2545F4914F6CDD1DULL;
        memcpy(buf + i, &v, 8);
    }
    for (; i < len; i++) buf[i] = (uint8_t)(x >> ((i & 7) * 8));
}

static int write_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    while (len > 0) {
        ssize_t n = write(fd, p, len);
        if (n <= 0) return -1;
        p += n; len -= (size_t)n;
    }
    return 0;
}

static int pread_all(int fd, void *buf, size_t len, off_t off) {
    uint8_t *p = (uint8_t *)buf;
    while (len > 0) {
        ssize_t n = pread(fd, p, len, off);
        if (n <= 0) return -1;
        p += n; len -= (size_t)n; off += n;
    }
    return 0;
}

static int pwrite_all(int fd, const void *buf, size_t len, off_t off) {
    const uint8_t *p = (const uint8_t *)buf;
    while (len > 0) {
        ssize_t n = pwrite(fd, p, len, off);
        if (n <= 0) return -1;
        p += n; len -= (size_t)n; off += n;
    }
    return 0;
}

struct worker_arg {
    int id;
    int err;
    double seq_write_s;
    double seq_read_s;
    double rand_rw_s;
    uint64_t total_bytes;
};

#define NUM_THREADS   4
#define SEQ_CHUNK     (256 * 1024)
#define RND_BLOCK     (16 * 1024)
#define DURABLE_COUNT 8
static int g_seq_mb = 16;
static int g_rnd_mb = 12;
static int g_durable_mb = 4;

static void *stress_worker(void *vp) {
    struct worker_arg *a = (struct worker_arg *)vp;
    char path[128];
    snprintf(path, sizeof(path), "/var/tmp/vblk_stress_%d.bin", a->id);
    int fd = open(path, O_CREAT | O_RDWR | O_TRUNC, 0644);
    if (fd < 0) { a->err = errno; return NULL; }

    uint8_t *wbuf = malloc(SEQ_CHUNK);
    uint8_t *rbuf = malloc(SEQ_CHUNK);
    if (!wbuf || !rbuf) { close(fd); a->err = ENOMEM; return NULL; }

    /* Sequential write: g_seq_mb MB */
    size_t seq_chunks = ((size_t)g_seq_mb * 1024 * 1024) / SEQ_CHUNK;
    double t0 = now_sec();
    for (size_t c = 0; c < seq_chunks; c++) {
        fill_pattern(wbuf, SEQ_CHUNK, ((uint64_t)a->id << 32) | c);
        if (write_all(fd, wbuf, SEQ_CHUNK) != 0) { a->err = errno; goto out; }
    }
    if (fsync(fd) != 0) { a->err = errno; goto out; }
    a->seq_write_s = now_sec() - t0;

    /* Sequential read + checksum verify */
    t0 = now_sec();
    for (size_t c = 0; c < seq_chunks; c++) {
        fill_pattern(wbuf, SEQ_CHUNK, ((uint64_t)a->id << 32) | c);
        if (pread_all(fd, rbuf, SEQ_CHUNK, (off_t)(c * SEQ_CHUNK)) != 0) { a->err = errno; goto out; }
        if (memcmp(wbuf, rbuf, SEQ_CHUNK) != 0) { a->err = EIO; goto out; }
    }
    a->seq_read_s = now_sec() - t0;

    /* Random R/W across file: g_rnd_mb MB in 16KB blocks */
    size_t total_blocks = ((size_t)g_seq_mb * 1024 * 1024) / RND_BLOCK;
    size_t rnd_ops = ((size_t)g_rnd_mb * 1024 * 1024) / RND_BLOCK;
    uint64_t rng = 0x123456789abcdef0ULL ^ ((uint64_t)a->id * 0x9e3779b9ULL);
    t0 = now_sec();
    for (size_t op = 0; op < rnd_ops; op++) {
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        size_t blk = (size_t)((rng >> 16) % total_blocks);
        uint64_t seed = ((uint64_t)a->id << 40) | (1ULL << 32) | op;
        fill_pattern(wbuf, RND_BLOCK, seed);
        if (pwrite_all(fd, wbuf, RND_BLOCK, (off_t)(blk * RND_BLOCK)) != 0) { a->err = errno; goto out; }
        if (pread_all(fd, rbuf, RND_BLOCK, (off_t)(blk * RND_BLOCK)) != 0) { a->err = errno; goto out; }
        if (memcmp(wbuf, rbuf, RND_BLOCK) != 0) { a->err = EIO; goto out; }
        if ((op & 63) == 63 && fcntl(fd, F_FULLFSYNC) != 0) { a->err = errno; goto out; }
    }
    if (fcntl(fd, F_FULLFSYNC) != 0) { a->err = errno; goto out; }
    a->rand_rw_s = now_sec() - t0;
    a->total_bytes = (uint64_t)(g_seq_mb + g_rnd_mb) * 1024ULL * 1024ULL;

out:
    free(wbuf);
    free(rbuf);
    close(fd);
    unlink(path);
    return NULL;
}

static void print_root_info(void) {
    struct statfs sf;
    if (statfs("/", &sf) == 0) {
        printf("VBLK-ROOT mntfrom=%s fstype=%s flags=0x%x journaled=%d\n",
               sf.f_mntfromname, sf.f_fstypename, (unsigned)sf.f_flags,
               (sf.f_flags & MNT_JOURNALED) ? 1 : 0);
    } else {
        printf("VBLK-ROOT statfs_err=%d\n", errno);
    }
    fflush(stdout);
}

static off_t get_file_phys_start(const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    struct log2phys l2p;
    memset(&l2p, 0, sizeof(l2p));
    int rc = fcntl(fd, F_LOG2PHYS, &l2p);
    close(fd);
    return (rc == 0) ? l2p.l2p_devoffset : -1;
}

static int enable_root_journaling(void) {
    struct statfs sf;
    if (statfs("/", &sf) != 0) return -1;
    if (sf.f_flags & MNT_JOURNALED) {
        printf("VBLK-JNL already journaled\n");
        return 0;
    }
    uint32_t bsz = (uint32_t)sf.f_bsize;
    uint32_t jsize = 8 * 1024 * 1024;
    const char *jpath = "/.journal";
    const char *jibpath = "/.journal_info_block";
    unlink(jpath);
    unlink(jibpath);

    int fd = open(jpath, O_CREAT | O_TRUNC | O_RDWR, 0000);
    if (fd < 0) { printf("VBLK-JNL open .journal err=%d\n", errno); return -1; }
    fstore_t fst;
    memset(&fst, 0, sizeof(fst));
    fst.fst_flags = F_ALLOCATECONTIG | F_ALLOCATEALL;
    fst.fst_length = jsize;
    fst.fst_posmode = F_PEOFPOSMODE;
    if (fcntl(fd, F_PREALLOCATE, &fst) < 0) {
        printf("VBLK-JNL preallocate err=%d\n", errno);
        close(fd); return -1;
    }
    uint8_t *zbuf = calloc(1, 65536);
    if (!zbuf) { close(fd); return -1; }
    for (uint32_t rem = jsize; rem > 0; ) {
        uint32_t chunk = rem > 65536 ? 65536 : rem;
        if (write_all(fd, zbuf, chunk) != 0) { free(zbuf); close(fd); return -1; }
        rem -= chunk;
    }
    fsync(fd);
    close(fd);

    off_t j_off = get_file_phys_start(jpath);
    if (j_off < 0) { printf("VBLK-JNL log2phys .journal err=%d\n", errno); free(zbuf); return -1; }
    int32_t jstart_blk = (int32_t)(j_off / bsz);

    struct hfs_jib jib;
    memset(&jib, 'Z', sizeof(jib));
    jib.flags  = OSSwapHostToBigInt32(kJIJournalInFSMask);
    jib.offset = OSSwapHostToBigInt64((uint64_t)(uint32_t)jstart_blk * (uint64_t)bsz);
    jib.size   = OSSwapHostToBigInt64((uint64_t)jsize);
    memset(zbuf, 0, bsz);
    memcpy(zbuf, &jib, sizeof(jib));

    fd = open(jibpath, O_CREAT | O_TRUNC | O_RDWR, 0000);
    if (fd < 0) { printf("VBLK-JNL open jib err=%d\n", errno); free(zbuf); return -1; }
    if (write_all(fd, zbuf, bsz) != 0) { free(zbuf); close(fd); return -1; }
    fsync(fd);
    close(fd);
    free(zbuf);

    off_t jib_off = get_file_phys_start(jibpath);
    if (jib_off < 0) { printf("VBLK-JNL log2phys jib err=%d\n", errno); return -1; }
    int32_t jinfo_blk = (int32_t)(jib_off / bsz);

    int mib[6] = { CTL_VFS, sf.f_fsid.val[1], HFS_ENABLE_JOURNALING,
                   jinfo_blk, jstart_blk, (int)jsize };
    if (sysctl(mib, 6, NULL, NULL, NULL, 0) != 0) {
        printf("VBLK-JNL sysctl HFS_ENABLE_JOURNALING err=%d\n", errno);
        return -1;
    }
    printf("VBLK-JNL enabled (jinfo_blk=%d jstart_blk=%d size=%u)\n", jinfo_blk, jstart_blk, jsize);
    fflush(stdout);
    return 0;
}

static int run_stress(void) {
    if (enable_root_journaling() != 0) {
        printf("VBLK-FAIL enable_root_journaling\n");
        return 1;
    }
    print_root_info();
    mkdir("/var/tmp", 0777);

    pthread_t th[NUM_THREADS];
    struct worker_arg args[NUM_THREADS];
    memset(args, 0, sizeof(args));

    double wall0 = now_sec();
    for (int i = 0; i < NUM_THREADS; i++) {
        args[i].id = i;
        if (pthread_create(&th[i], NULL, stress_worker, &args[i]) != 0) {
            printf("VBLK-FAIL pthread_create %d\n", errno);
            return 1;
        }
    }
    double max_sw = 0, max_sr = 0, max_rw = 0;
    uint64_t total_b = 0;
    for (int i = 0; i < NUM_THREADS; i++) {
        pthread_join(th[i], NULL);
        if (args[i].err != 0) {
            printf("VBLK-FAIL worker %d err=%d\n", i, args[i].err);
            return 1;
        }
        if (args[i].seq_write_s > max_sw) max_sw = args[i].seq_write_s;
        if (args[i].seq_read_s  > max_sr) max_sr = args[i].seq_read_s;
        if (args[i].rand_rw_s   > max_rw) max_rw = args[i].rand_rw_s;
        total_b += args[i].total_bytes;
    }
    double wall = now_sec() - wall0;
    double seq_mb = (double)(NUM_THREADS * g_seq_mb);
    double rnd_mb = (double)(NUM_THREADS * g_rnd_mb);
    printf("VBLK-THROUGHPUT seq_write_MBs=%.2f seq_read_MBs=%.2f rand_rw_MBs=%.2f total_MB=%.1f wall_s=%.2f\n",
           seq_mb / (max_sw > 0.001 ? max_sw : 0.001),
           seq_mb / (max_sr > 0.001 ? max_sr : 0.001),
           (rnd_mb * 2.0) / (max_rw > 0.001 ? max_rw : 0.001),
           (double)total_b / (1024.0 * 1024.0), wall);
    fflush(stdout);

    /* Write DURABLE_COUNT F_FULLFSYNC-committed files and record SHA-256 manifest */
    FILE *mf = fopen("/var/tmp/vblk_manifest.txt", "w");
    if (!mf) { printf("VBLK-FAIL manifest open %d\n", errno); return 1; }
    uint8_t *buf = malloc(SEQ_CHUNK);
    if (!buf) { fclose(mf); return 1; }

    for (int i = 0; i < DURABLE_COUNT; i++) {
        char path[128], hex[65];
        snprintf(path, sizeof(path), "/var/tmp/vblk_durable_%d.bin", i);
        int fd = open(path, O_CREAT | O_RDWR | O_TRUNC, 0644);
        if (fd < 0) { printf("VBLK-FAIL durable open %d\n", errno); return 1; }
        size_t chunks = ((size_t)g_durable_mb * 1024 * 1024) / SEQ_CHUNK;
        for (size_t c = 0; c < chunks; c++) {
            fill_pattern(buf, SEQ_CHUNK, 0xCAFE0000ULL | ((uint64_t)i << 16) | c);
            if (write_all(fd, buf, SEQ_CHUNK) != 0) { printf("VBLK-FAIL durable write %d\n", errno); return 1; }
        }
        if (fsync(fd) != 0 || fcntl(fd, F_FULLFSYNC) != 0) {
            printf("VBLK-FAIL durable F_FULLFSYNC %d\n", errno);
            return 1;
        }
        close(fd);
        if (sha256_file(path, hex) != 0) { printf("VBLK-FAIL sha256 %s\n", path); return 1; }
        fprintf(mf, "%s %s\n", path, hex);
        printf("VBLK-COMMITTED %s %s\n", path, hex);
    }
    fflush(mf);
    if (fsync(fileno(mf)) != 0 || fcntl(fileno(mf), F_FULLFSYNC) != 0) {
        printf("VBLK-FAIL manifest F_FULLFSYNC %d\n", errno);
        return 1;
    }
    fclose(mf);

    int dfd = open("/var/tmp", O_RDONLY);
    if (dfd >= 0) {
        (void)fsync(dfd);
        (void)fcntl(dfd, F_FULLFSYNC);
        close(dfd);
    }
    printf("VBLK-STRESS-PASS total_committed_MB=%d durable_MB=%d\n",
           NUM_THREADS * (g_seq_mb + g_rnd_mb) + DURABLE_COUNT * g_durable_mb,
           DURABLE_COUNT * g_durable_mb);
    printf("VBLK-READY-FOR-HARD-RESET\n");
    fflush(stdout);

    /* Uncommitted mid-write churn until host hard-kills QEMU */
    for (int iter = 0; iter < 100000; iter++) {
        char dpath[128];
        snprintf(dpath, sizeof(dpath), "/var/tmp/vblk_dirty_%d.bin", iter & 15);
        int fd = open(dpath, O_CREAT | O_RDWR | O_TRUNC, 0644);
        if (fd >= 0) {
            fill_pattern(buf, SEQ_CHUNK, 0xDEAD0000ULL + (uint64_t)iter);
            (void)write_all(fd, buf, SEQ_CHUNK);
            close(fd);
        }
    }
    free(buf);
    return 0;
}

static int run_verify(void) {
    print_root_info();
    FILE *mf = fopen("/var/tmp/vblk_manifest.txt", "r");
    if (!mf) {
        printf("VBLK-VERIFY-FAIL cannot open manifest errno=%d\n", errno);
        return 1;
    }
    char path[128], expected[80], actual[65];
    int ok = 0, total = 0;
    while (fscanf(mf, "%127s %79s", path, expected) == 2) {
        total++;
        if (sha256_file(path, actual) != 0) {
            printf("VBLK-VERIFY-FAIL missing %s\n", path);
            fclose(mf);
            return 1;
        }
        if (strcmp(expected, actual) != 0) {
            printf("VBLK-VERIFY-FAIL mismatch %s exp=%s got=%s\n", path, expected, actual);
            fclose(mf);
            return 1;
        }
        printf("VBLK-VERIFIED %s %s\n", path, actual);
        ok++;
    }
    fclose(mf);
    if (total != DURABLE_COUNT || ok != DURABLE_COUNT) {
        printf("VBLK-VERIFY-FAIL count %d/%d\n", ok, total);
        return 1;
    }
    printf("VBLK-VERIFY-PASS %d/%d\n", ok, total);
    fflush(stdout);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Raw block-device tests (scratch disk, e.g. /dev/rdisk1)            */
/* ------------------------------------------------------------------ */

struct raw_barrier {
    pthread_mutex_t m;
    pthread_cond_t c;
    int total;
    int waiting;
    int generation;
};

static void raw_barrier_init(struct raw_barrier *b, int n) {
    pthread_mutex_init(&b->m, NULL);
    pthread_cond_init(&b->c, NULL);
    b->total = n;
    b->waiting = 0;
    b->generation = 0;
}

static void raw_barrier_destroy(struct raw_barrier *b) {
    pthread_cond_destroy(&b->c);
    pthread_mutex_destroy(&b->m);
}

static void raw_barrier_wait(struct raw_barrier *b) {
    pthread_mutex_lock(&b->m);
    int gen = b->generation;
    if (++b->waiting == b->total) {
        b->waiting = 0;
        b->generation++;
        pthread_cond_broadcast(&b->c);
    } else {
        while (gen == b->generation)
            pthread_cond_wait(&b->c, &b->m);
    }
    pthread_mutex_unlock(&b->m);
}

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}


static int open_scratch_dev(const char *path) {
    if (strcmp(path, "scratch") != 0)
        return open(path, O_RDWR);
    for (int i = 0; i < 8; i++) {
        char dev[32];
        snprintf(dev, sizeof(dev), "/dev/rdisk%d", i);
        int fd = open(dev, O_RDWR);
        if (fd < 0) continue;
        uint32_t bs = 0;
        uint64_t blocks = 0;
        if (ioctl(fd, DKIOCGETBLOCKSIZE, &bs) == 0 &&
            ioctl(fd, DKIOCGETBLOCKCOUNT, &blocks) == 0 &&
            bs == 4096 && blocks == 16384) {
            printf("VBLK-SCRATCH dev=%s bs=%u blocks=%llu\n", dev, bs,
                   (unsigned long long)blocks);
            return fd;
        }
        close(fd);
    }
    errno = ENOENT;
    return -1;
}

static int raw_geometry(int fd, uint32_t *bs, uint64_t *blocks,
    uint32_t *features, uint64_t *maxr, uint64_t *maxw) {
    *bs = 0; *blocks = 0; *features = 0; *maxr = 0; *maxw = 0;
    if (ioctl(fd, DKIOCGETBLOCKSIZE, bs) != 0) return -1;
    if (ioctl(fd, DKIOCGETBLOCKCOUNT, blocks) != 0) return -1;
    (void)ioctl(fd, DKIOCGETFEATURES, features);
    (void)ioctl(fd, DKIOCGETMAXBLOCKCOUNTREAD, maxr);
    (void)ioctl(fd, DKIOCGETMAXBLOCKCOUNTWRITE, maxw);
    return 0;
}

static uint8_t *alloc_aligned(size_t size, size_t align) {
    void *raw = NULL;
    if (posix_memalign(&raw, align, size) != 0 || raw == NULL)
        return NULL;
    return (uint8_t *)raw;
}

static int raw_sync(int fd) {
    dk_synchronize_t req;
    memset(&req, 0, sizeof(req));
    return ioctl(fd, DKIOCSYNCHRONIZE, &req);
}

static int raw_sha_region(int fd, uint64_t off, size_t len, char out[65]) {
    uint8_t *buf = malloc(65536);
    if (!buf) return -1;
    struct sha256_ctx ctx;
    sha256_init(&ctx);
    uint64_t done = 0;
    int rc = 0;
    while (done < len) {
        size_t chunk = (len - done > 65536) ? 65536 : (size_t)(len - done);
        if (pread_all(fd, buf, chunk, (off_t)(off + done)) != 0) {
            rc = -1; break;
        }
        sha256_update(&ctx, buf, chunk);
        done += chunk;
    }
    free(buf);
    if (rc == 0) sha256_final_hex(&ctx, out);
    return rc;
}

struct raw_full_arg {
    int fd;
    uint32_t bs;
    uint64_t block;
    struct raw_barrier *bar;
    int rc;
    int err;
};

static void *raw_full_worker(void *vp) {
    struct raw_full_arg *a = (struct raw_full_arg *)vp;
    uint8_t *buf = alloc_aligned(a->bs, 4096);
    if (!buf) { a->rc = -1; a->err = ENOMEM; return NULL; }
    fill_pattern(buf, a->bs, 0xF00D0000ULL ^ a->block);
    raw_barrier_wait(a->bar);
    ssize_t n = pwrite(a->fd, buf, a->bs, (off_t)(a->block * a->bs));
    if (n != (ssize_t)a->bs) {
        a->rc = (n < 0) ? -1 : (int)n;
        a->err = (n < 0) ? errno : EIO;
    }
    free(buf);
    return NULL;
}

struct raw_ooo_arg {
    int fd;
    uint32_t bs;
    uint64_t block;
    uint32_t blocks;
    struct raw_barrier *bar;
    uint64_t t0;
    uint64_t t1;
    int err;
};

static void *raw_ooo_worker(void *vp) {
    struct raw_ooo_arg *a = (struct raw_ooo_arg *)vp;
    size_t len = (size_t)a->blocks * a->bs;
    uint8_t *buf = alloc_aligned(len, 4096);
    if (!buf) { a->err = ENOMEM; return NULL; }
    raw_barrier_wait(a->bar);
    a->t0 = now_ns();
    if (pread_all(a->fd, buf, len, (off_t)(a->block * a->bs)) != 0)
        a->err = errno;
    a->t1 = now_ns();
    free(buf);
    return NULL;
}

static int run_raw_func(const char *path) {
    int fd = open_scratch_dev(path);
    if (fd < 0) { printf("VBLK-FUNC-FAIL open %s errno=%d\n", path, errno); return 1; }
    uint32_t bs = 0, features = 0;
    uint64_t blocks = 0, maxr = 0, maxw = 0;
    if (raw_geometry(fd, &bs, &blocks, &features, &maxr, &maxw) != 0 ||
        bs == 0 || blocks * bs < 16ULL * 1024 * 1024) {
        printf("VBLK-FUNC-FAIL geometry bs=%u blocks=%llu errno=%d\n",
               bs, (unsigned long long)blocks, errno);
        close(fd);
        return 1;
    }
    printf("VBLK-FUNC-GEOM bs=%u blocks=%llu features=0x%x maxR=%llu maxW=%llu\n",
           bs, (unsigned long long)blocks, features,
           (unsigned long long)maxr, (unsigned long long)maxw);
    fflush(stdout);

    /* 4K / multi-block aligned reads and writes */
    size_t sizes[] = { bs, bs * 2, bs * 16, bs * 32 };
    for (size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); si++) {
        size_t len = sizes[si];
        uint8_t *w = alloc_aligned(len, 4096);
        uint8_t *r = alloc_aligned(len, 4096);
        if (!w || !r) { free(w); free(r); printf("VBLK-FUNC-FAIL alloc\n"); close(fd); return 1; }
        fill_pattern(w, len, 0x1000 + si);
        off_t off = (off_t)(16 + si * 64) * bs;
        if (pwrite(fd, w, len, off) != (ssize_t)len ||
            pread(fd, r, len, off) != (ssize_t)len ||
            memcmp(w, r, len) != 0) {
            printf("VBLK-FUNC-FAIL aligned idx=%zu len=%zu errno=%d\n", si, len, errno);
            free(w); free(r); close(fd); return 1;
        }
        free(w); free(r);
    }
    printf("VBLK-FUNC-ALIGNED PASS\n");

    /* Unaligned user buffers, including multi-page spans */
    size_t ulens[] = { bs, bs * 2, bs * 20 };
    size_t uoffs[] = { 1, 7, 13, 257, 4095 };
    for (size_t ui = 0; ui < sizeof(ulens) / sizeof(ulens[0]); ui++) {
        size_t len = ulens[ui];
        size_t extra = 8192;
        uint8_t *raw_w = malloc(len + extra);
        uint8_t *raw_r = malloc(len + extra);
        if (!raw_w || !raw_r) { free(raw_w); free(raw_r); printf("VBLK-FUNC-FAIL alloc\n"); close(fd); return 1; }
        for (size_t oi = 0; oi < sizeof(uoffs) / sizeof(uoffs[0]); oi++) {
            size_t o = uoffs[(oi + ui) % (sizeof(uoffs) / sizeof(uoffs[0]))];
            uint8_t *w = raw_w + o;
            uint8_t *r = raw_r + (8192 - o);
            fill_pattern(w, len, 0x2000 + ui * 17 + oi);
            memset(r, 0, len);
            off_t off = (off_t)(512 + ui * 64 + oi * 16) * bs;
            if (pwrite(fd, w, len, off) != (ssize_t)len ||
                pread(fd, r, len, off) != (ssize_t)len ||
                memcmp(w, r, len) != 0) {
                printf("VBLK-FUNC-FAIL unaligned len=%zu off=%zu errno=%d\n",
                       len, o, errno);
                free(raw_w); free(raw_r); close(fd); return 1;
            }
        }
        free(raw_w); free(raw_r);
    }
    printf("VBLK-FUNC-UNALIGNED PASS\n");

    /* Flush */
    if (raw_sync(fd) != 0) {
        printf("VBLK-FUNC-FAIL flush errno=%d\n", errno);
        close(fd);
        return 1;
    }
    printf("VBLK-FUNC-FLUSH PASS\n");

    /* Discard / unmap */
    if (features & DK_FEATURE_UNMAP) {
        uint8_t *w = alloc_aligned(bs * 16, 4096);
        if (!w) { close(fd); return 1; }
        fill_pattern(w, bs * 16, 0x3000);
        off_t off = (off_t)2048 * bs;
        if (pwrite(fd, w, bs * 16, off) != (ssize_t)(bs * 16)) {
            printf("VBLK-FUNC-FAIL discard-prep errno=%d\n", errno);
            free(w); close(fd); return 1;
        }
        free(w);
        dk_extent_t ext;
        ext.offset = (uint64_t)off;
        ext.length = (uint64_t)bs * 16;
        dk_unmap_t unmap;
        memset(&unmap, 0, sizeof(unmap));
        unmap.extents = &ext;
        unmap.extentsCount = 1;
        if (ioctl(fd, DKIOCUNMAP, &unmap) != 0) {
            printf("VBLK-FUNC-FAIL discard errno=%d\n", errno);
            close(fd);
            return 1;
        }
        /* Verify the device still accepts I/O after discard. */
        uint8_t *r = alloc_aligned(bs, 4096);
        if (!r || pread(fd, r, bs, (off_t)4096 * bs) != (ssize_t)bs) {
            printf("VBLK-FUNC-FAIL discard-post errno=%d\n", errno);
            free(r); close(fd); return 1;
        }
        free(r);
        printf("VBLK-FUNC-DISCARD PASS\n");
    } else {
        printf("VBLK-FUNC-FAIL discard feature absent features=0x%x\n", features);
        close(fd);
        return 1;
    }

    /* Full queue: 96 concurrent writes on a small queue-size device */
    enum { FULL_N = 96 };
    struct raw_barrier fb;
    raw_barrier_init(&fb, FULL_N);
    pthread_t fth[FULL_N];
    struct raw_full_arg farg[FULL_N];
    memset(farg, 0, sizeof(farg));
    pthread_attr_t fattr;
    pthread_attr_init(&fattr);
    pthread_attr_setstacksize(&fattr, 64 * 1024);
    int created = 0;
    for (int i = 0; i < FULL_N; i++) {
        farg[i].fd = fd;
        farg[i].bs = bs;
        farg[i].block = 1024 + (uint64_t)i * 2;
        farg[i].bar = &fb;
        if (pthread_create(&fth[i], &fattr, raw_full_worker, &farg[i]) != 0) {
            printf("VBLK-FUNC-FAIL pthread_create full %d errno=%d\n", i, errno);
            break;
        }
        created++;
    }
    pthread_attr_destroy(&fattr);
    if (created != FULL_N) {
        /* Release any started threads so they do not hang on the barrier. */
        for (int i = created; i < FULL_N; i++) farg[i].err = -1;
        raw_barrier_destroy(&fb);
        close(fd);
        return 1;
    }
    int full_ok = 0;
    for (int i = 0; i < FULL_N; i++) {
        pthread_join(fth[i], NULL);
        if (farg[i].rc == 0 && farg[i].err == 0) full_ok++;
        else printf("VBLK-FUNC-FAIL full[%d] rc=%d err=%d\n", i, farg[i].rc, farg[i].err);
    }
    raw_barrier_destroy(&fb);
    uint8_t *vbuf = alloc_aligned(bs, 4096);
    uint8_t *ebuf = alloc_aligned(bs, 4096);
    int verify_ok = (vbuf && ebuf);
    for (int i = 0; i < FULL_N && verify_ok; i++) {
        fill_pattern(ebuf, bs, 0xF00D0000ULL ^ farg[i].block);
        if (pread(fd, vbuf, bs, (off_t)(farg[i].block * bs)) != (ssize_t)bs ||
            memcmp(vbuf, ebuf, bs) != 0) {
            printf("VBLK-FUNC-FAIL full-verify %d errno=%d\n", i, errno);
            verify_ok = 0;
            break;
        }
    }
    free(vbuf); free(ebuf);
    if (full_ok != FULL_N || !verify_ok) {
        printf("VBLK-FUNC-FAIL fullqueue ok=%d/%d verify=%d\n", full_ok, FULL_N, verify_ok);
        close(fd);
        return 1;
    }
    printf("VBLK-FUNC-FULLQUEUE PASS threads=%d\n", FULL_N);

    /* Many mixed-size concurrent completions; record inversion count. */
    enum { OOO_N = 64, OOO_ROUNDS = 4 };
    uint64_t inversions = 0;
    int ooo_err = 0;
    for (int round = 0; round < OOO_ROUNDS && !ooo_err; round++) {
        struct raw_barrier ob;
        raw_barrier_init(&ob, OOO_N);
        pthread_t oth[OOO_N];
        struct raw_ooo_arg oarg[OOO_N];
        memset(oarg, 0, sizeof(oarg));
        pthread_attr_t oattr;
        pthread_attr_init(&oattr);
        pthread_attr_setstacksize(&oattr, 64 * 1024);
        int oc = 0;
        for (int i = 0; i < OOO_N; i++) {
            oarg[i].fd = fd;
            oarg[i].bs = bs;
            oarg[i].bar = &ob;
            if (i < 16) {
                oarg[i].blocks = 32; /* 128 KB */
                oarg[i].block = 4096 + (uint64_t)i * 32;
            } else {
                oarg[i].blocks = 1;  /* 4 KB */
                oarg[i].block = 8192 + (uint64_t)i * 2;
            }
            if (pthread_create(&oth[i], &oattr, raw_ooo_worker, &oarg[i]) != 0) {
                printf("VBLK-FUNC-FAIL pthread_create ooo %d errno=%d\n", i, errno);
                ooo_err = 1;
                break;
            }
            oc++;
        }
        pthread_attr_destroy(&oattr);
        if (oc != OOO_N) {
            raw_barrier_destroy(&ob);
            close(fd);
            return 1;
        }
        for (int i = 0; i < OOO_N; i++) {
            pthread_join(oth[i], NULL);
            if (oarg[i].err != 0) {
                printf("VBLK-FUNC-FAIL ooo[%d] errno=%d\n", i, oarg[i].err);
                ooo_err = 1;
            }
        }
        raw_barrier_destroy(&ob);
        for (int i = 0; i < OOO_N; i++) {
            for (int j = 0; j < OOO_N; j++) {
                if (i == j) continue;
                if (oarg[i].t0 > oarg[j].t0 + 50000ULL &&
                    oarg[i].t1 + 50000ULL < oarg[j].t1)
                    inversions++;
            }
        }
    }
    if (ooo_err) {
        close(fd);
        return 1;
    }
    printf("VBLK-FUNC-OOO PASS rounds=%d threads=%d inversions=%llu\n",
           OOO_ROUNDS, OOO_N, (unsigned long long)inversions);
    fflush(stdout);
    close(fd);
    printf("VBLK-FUNC-PASS\n");
    return 0;
}

static int run_raw_speed(const char *path, int seq_mb, int rnd_mb) {
    int fd = open_scratch_dev(path);
    if (fd < 0) { printf("VBLK-SPEED-FAIL open errno=%d\n", errno); return 1; }
    uint32_t bs = 0, features = 0;
    uint64_t blocks = 0, maxr = 0, maxw = 0;
    if (raw_geometry(fd, &bs, &blocks, &features, &maxr, &maxw) != 0 || bs == 0) {
        printf("VBLK-SPEED-FAIL geometry errno=%d\n", errno);
        close(fd); return 1;
    }
    uint64_t need = (uint64_t)seq_mb * 1024ULL * 1024ULL;
    if (need > blocks * bs) need = blocks * bs;
    int seq_blocks = (int)(need / (bs * 32)); /* 128 KB chunks when possible */
    size_t chunk = (size_t)bs * 32;
    uint8_t *w = alloc_aligned(chunk, 4096);
    uint8_t *r = alloc_aligned(chunk, 4096);
    if (!w || !r) { free(w); free(r); close(fd); printf("VBLK-SPEED-FAIL alloc\n"); return 1; }

    double t0 = now_sec();
    int err = 0;
    for (int i = 0; i < seq_blocks; i++) {
        fill_pattern(w, chunk, 0x5000 + (uint64_t)i);
        if (pwrite(fd, w, chunk, (off_t)i * (off_t)chunk) != (ssize_t)chunk) {
            err = 1; break;
        }
    }
    double sw = now_sec() - t0;
    if (err) { printf("VBLK-SPEED-FAIL write errno=%d\n", errno); free(w); free(r); close(fd); return 1; }
    t0 = now_sec();
    for (int i = 0; i < seq_blocks; i++) {
        fill_pattern(w, chunk, 0x5000 + (uint64_t)i);
        if (pread(fd, r, chunk, (off_t)i * (off_t)chunk) != (ssize_t)chunk ||
            memcmp(w, r, chunk) != 0) {
            err = 1; break;
        }
    }
    double sr = now_sec() - t0;
    if (err) { printf("VBLK-SPEED-FAIL read errno=%d\n", errno); free(w); free(r); close(fd); return 1; }

    int rnd_ops = (int)(((uint64_t)rnd_mb * 1024ULL * 1024ULL) / chunk);
    uint64_t rng = 0x123456789abcdef0ULL;
    t0 = now_sec();
    for (int op = 0; op < rnd_ops; op++) {
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        int idx = (int)((rng >> 16) % (uint64_t)(seq_blocks > 0 ? seq_blocks : 1));
        fill_pattern(w, chunk, (uint64_t)op);
        off_t off = (off_t)idx * (off_t)chunk;
        if (pwrite(fd, w, chunk, off) != (ssize_t)chunk ||
            pread(fd, r, chunk, off) != (ssize_t)chunk ||
            memcmp(w, r, chunk) != 0) {
            printf("VBLK-SPEED-FAIL random op=%d errno=%d\n", op, errno);
            free(w); free(r); close(fd); return 1;
        }
    }
    double rw = now_sec() - t0;
    double mb = (double)seq_blocks * chunk / (1024.0 * 1024.0);
    double rmb = (double)rnd_ops * chunk * 2.0 / (1024.0 * 1024.0);
    printf("VBLK-RAW-SPEED seq_write_MBs=%.2f seq_read_MBs=%.2f rand_MBs=%.2f seq_MB=%.1f rnd_MB=%.1f\n",
           mb / (sw > 0.001 ? sw : 0.001),
           mb / (sr > 0.001 ? sr : 0.001),
           rmb / (rw > 0.001 ? rw : 0.001), mb, rmb / 2.0);
    fflush(stdout);
    free(w); free(r);
    close(fd);
    return 0;
}

static const int g_stall_base_blocks = 1024;

static int run_raw_prepare(const char *path) {
    int fd = open_scratch_dev(path);
    if (fd < 0) { printf("VBLK-STALL-FAIL open errno=%d\n", errno); return 1; }
    uint32_t bs = 0, features = 0;
    uint64_t blocks = 0, maxr = 0, maxw = 0;
    if (raw_geometry(fd, &bs, &blocks, &features, &maxr, &maxw) != 0 || bs == 0) {
        printf("VBLK-STALL-FAIL geometry errno=%d\n", errno);
        close(fd); return 1;
    }
    size_t chunk = (size_t)bs * 32;
    uint8_t *buf = alloc_aligned(chunk, 4096);
    if (!buf) { close(fd); return 1; }
    for (int i = 0; i < g_stall_base_blocks / 32; i++) {
        fill_pattern(buf, chunk, 0xBEEF0000ULL + (uint64_t)i);
        if (pwrite(fd, buf, chunk, (off_t)i * (off_t)chunk) != (ssize_t)chunk) {
            printf("VBLK-STALL-FAIL prepare write errno=%d\n", errno);
            free(buf); close(fd); return 1;
        }
    }
    free(buf);
    if (raw_sync(fd) != 0) {
        printf("VBLK-STALL-FAIL prepare flush errno=%d\n", errno);
        close(fd); return 1;
    }
    char hex[65];
    if (raw_sha_region(fd, 0, (size_t)g_stall_base_blocks * bs, hex) != 0) {
        printf("VBLK-STALL-FAIL prepare sha errno=%d\n", errno);
        close(fd); return 1;
    }
    printf("VBLK-STALL-BASE blocks=%d bs=%u sha=%s\n",
           g_stall_base_blocks, bs, hex);
    fflush(stdout);
    close(fd);
    return 0;
}

static int run_raw_stall(const char *path) {
    int fd = open_scratch_dev(path);
    if (fd < 0) { printf("VBLK-STALL-FAIL open errno=%d\n", errno); return 1; }
    uint32_t bs = 0, features = 0;
    uint64_t blocks = 0, maxr = 0, maxw = 0;
    if (raw_geometry(fd, &bs, &blocks, &features, &maxr, &maxw) != 0 || bs == 0) {
        printf("VBLK-STALL-FAIL geometry errno=%d\n", errno);
        close(fd); return 1;
    }
    size_t len = bs;
    uint8_t *buf = alloc_aligned(len, 4096);
    if (!buf) { close(fd); return 1; }
    fill_pattern(buf, len, 0xDEADBEEFULL);
    uint64_t target = 2048;
    if (target * bs >= blocks * bs) target = 0;
    /* The first I/O after applying a QEMU throttle limit may consume the
     * initial burst. Prime with one read, then issue the request to stall. */
    uint64_t pt0 = now_ns();
    ssize_t prime = pread(fd, buf, len, (off_t)(target * bs));
    uint64_t pms = (now_ns() - pt0) / 1000000ULL;
    printf("VBLK-STALL-PRIME rc=%zd ms=%llu\n", prime,
           (unsigned long long)pms);
    fflush(stdout);
    if (target + 2 < blocks)
        target++;
    errno = 0;
    uint64_t t0 = now_ns();
    ssize_t n = pread(fd, buf, len, (off_t)(target * bs));
    int e = errno;
    uint64_t ms = (now_ns() - t0) / 1000000ULL;
    free(buf);
    printf("VBLK-STALL-RC=%zd ERRNO=%d MS=%llu\n", n, e, (unsigned long long)ms);
    printf("VBLK-STALL-DONE\n");
    fflush(stdout);
    int failed = (n < 0) ? 0 : 1;
    close(fd);
    return failed;
}

static int run_raw_verify(const char *path) {
    int fd = open_scratch_dev(path);
    if (fd < 0) { printf("VBLK-STALL-FAIL open errno=%d\n", errno); return 1; }
    uint32_t bs = 0, features = 0;
    uint64_t blocks = 0, maxr = 0, maxw = 0;
    if (raw_geometry(fd, &bs, &blocks, &features, &maxr, &maxw) != 0 || bs == 0) {
        printf("VBLK-STALL-FAIL geometry errno=%d\n", errno);
        close(fd); return 1;
    }
    char hex[65];
    if (raw_sha_region(fd, 0, (size_t)g_stall_base_blocks * bs, hex) != 0) {
        printf("VBLK-STALL-FAIL verify sha errno=%d\n", errno);
        close(fd); return 1;
    }
    printf("VBLK-STALL-VERIFY blocks=%d bs=%u sha=%s\n", g_stall_base_blocks, bs, hex);

    /* Prove the disk still reads and writes correctly after the reset. */
    size_t len = (size_t)bs * 8;
    uint8_t *w = alloc_aligned(len, 4096);
    uint8_t *r = alloc_aligned(len, 4096);
    if (!w || !r) { free(w); free(r); close(fd); return 1; }
    fill_pattern(w, len, 0xCAFEBABEULL);
    uint64_t target = 3072;
    if ((target * bs) + len >= blocks * bs) target = 8;
    off_t off = (off_t)(target * bs);
    int ok = (pwrite(fd, w, len, off) == (ssize_t)len &&
              raw_sync(fd) == 0 &&
              pread(fd, r, len, off) == (ssize_t)len &&
              memcmp(w, r, len) == 0);
    free(w); free(r);
    close(fd);
    if (ok) {
        printf("VBLK-STALL-RECOVER PASS\n");
        return 0;
    }
    printf("VBLK-STALL-RECOVER FAIL errno=%d\n", errno);
    return 1;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s stress [seq_mb rnd_mb durable_mb]|verify|rawfunc dev|rawspeed dev [seq_mb rnd_mb]|rawprepare dev|rawstall dev|rawverify dev\n", argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "rawfunc") == 0 && argc >= 3) return run_raw_func(argv[2]);
    if (strcmp(argv[1], "rawspeed") == 0 && argc >= 3) {
        int sm = (argc >= 4) ? atoi(argv[3]) : 32;
        int rm = (argc >= 5) ? atoi(argv[4]) : 16;
        if (sm < 1) sm = 1;
        if (rm < 1) rm = 1;
        return run_raw_speed(argv[2], sm, rm);
    }
    if (strcmp(argv[1], "rawprepare") == 0 && argc >= 3) return run_raw_prepare(argv[2]);
    if (strcmp(argv[1], "rawstall") == 0 && argc >= 3) return run_raw_stall(argv[2]);
    if (strcmp(argv[1], "rawverify") == 0 && argc >= 3) return run_raw_verify(argv[2]);
    if (strcmp(argv[1], "stress") == 0) {
        if (argc >= 5) {
            g_seq_mb = atoi(argv[2]);
            g_rnd_mb = atoi(argv[3]);
            g_durable_mb = atoi(argv[4]);
            if (g_seq_mb < 1) g_seq_mb = 1;
            if (g_rnd_mb < 1) g_rnd_mb = 1;
            if (g_durable_mb < 1) g_durable_mb = 4;
        }
        return run_stress();
    }
    if (strcmp(argv[1], "verify") == 0) return run_verify();
    fprintf(stderr, "unknown mode: %s\n", argv[1]);
    return 2;
}
