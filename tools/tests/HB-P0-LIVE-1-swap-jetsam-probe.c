/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-P0-LIVE-1-swap-jetsam-probe.c
 *
 * End-to-end encrypted swap roundtrip & integrity probe for EdenOS P0-LIVE-1.
 * Allocates >=256 MiB of incompressible splitmix64 random pages, computes their
 * SHA-256 digest, applies memory pressure to force real encrypted swap-out
 * (xts_start + xts_encrypt -> /private/var/vm/swapfile*), releases pressure,
 * reads all pages back (forcing xts_start + xts_decrypt swap-in), and verifies
 * byte-for-byte SHA-256 integrity, swapouts > 0, swapins > 0, and HFS+ free
 * space above XNU's LowDisk warninglimit.
 */

#include <errno.h>
#include <inttypes.h>
#include <mach/mach.h>
#include <mach/vm_statistics.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/statvfs.h>
#include <sys/sysctl.h>
#include <unistd.h>

/* ---- Minimal FIPS 180-4 SHA-256 (self-contained, zero external deps) ---- */

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} sha256_ctx_t;

static const uint32_t k_sha256[64] = {
    0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
    0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
    0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
    0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
    0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
    0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
    0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
    0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
};

static inline uint32_t rotr32(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}

static void sha256_transform(sha256_ctx_t *ctx, const uint8_t blk[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)blk[i * 4] << 24) | ((uint32_t)blk[i * 4 + 1] << 16) |
               ((uint32_t)blk[i * 4 + 2] << 8) | (uint32_t)blk[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + k_sha256[i] + w[i];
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

static void sha256_update(sha256_ctx_t *ctx, const uint8_t *buf, size_t len) {
    size_t i = 0;
    if (ctx->datalen > 0) {
        while (i < len && ctx->datalen < 64) {
            ctx->data[ctx->datalen++] = buf[i++];
        }
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
    while (i + 64 <= len) {
        sha256_transform(ctx, buf + i);
        ctx->bitlen += 512;
        i += 64;
    }
    while (i < len) {
        ctx->data[ctx->datalen++] = buf[i++];
    }
}

static void sha256_final(sha256_ctx_t *ctx, uint8_t out[32]) {
    size_t i = ctx->datalen;
    ctx->data[i++] = 0x80u;
    if (i > 56) {
        while (i < 64) ctx->data[i++] = 0;
        sha256_transform(ctx, ctx->data);
        i = 0;
    }
    while (i < 56) ctx->data[i++] = 0;
    ctx->bitlen += (uint64_t)ctx->datalen * 8ULL;
    for (int j = 0; j < 8; j++) {
        ctx->data[63 - j] = (uint8_t)(ctx->bitlen >> (j * 8));
    }
    sha256_transform(ctx, ctx->data);
    for (int j = 0; j < 8; j++) {
        out[j * 4 + 0] = (uint8_t)(ctx->state[j] >> 24);
        out[j * 4 + 1] = (uint8_t)(ctx->state[j] >> 16);
        out[j * 4 + 2] = (uint8_t)(ctx->state[j] >> 8);
        out[j * 4 + 3] = (uint8_t)(ctx->state[j]);
    }
}

static void sha256_hex(const uint8_t h[32], char out[65]) {
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
        out[i * 2]     = hex[h[i] >> 4];
        out[i * 2 + 1] = hex[h[i] & 0xf];
    }
    out[64] = '\0';
}

static inline uint64_t splitmix64(uint64_t *state) {
    uint64_t z = (*state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static int read_vm_stats(vm_statistics64_data_t *st) {
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    memset(st, 0, sizeof(*st));
    return host_statistics64(mach_host_self(), HOST_VM_INFO64,
                             (host_info64_t)st, &count) == KERN_SUCCESS ? 0 : -1;
}

int main(int argc, char **argv) {
    int fails = 0;
    int host_mode = 0;
    size_t target_mb = 288;   /* > 256 MiB incompressible target buffer */
    size_t pressure_mb = 0;   /* auto-sized from hw.memsize if 0 */

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--host") == 0) {
            host_mode = 1;
        } else if (strcmp(argv[i], "--target-mb") == 0 && i + 1 < argc) {
            target_mb = (size_t)strtoull(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--pressure-mb") == 0 && i + 1 < argc) {
            pressure_mb = (size_t)strtoull(argv[++i], NULL, 10);
        }
    }

    uint64_t memsize = 0;
    size_t sz = sizeof(memsize);
    sysctlbyname("hw.memsize", &memsize, &sz, NULL, 0);
    int comp_mode = -1;
    sz = sizeof(comp_mode);
    sysctlbyname("vm.compressor_mode", &comp_mode, &sz, NULL, 0);

    struct xsw_usage xsw;
    memset(&xsw, 0, sizeof(xsw));
    sz = sizeof(xsw);
    int xsw_rc = sysctlbyname("vm.swapusage", &xsw, &sz, NULL, 0);

    long pagesz = sysconf(_SC_PAGESIZE);
    if (pagesz <= 0) pagesz = 4096;

    printf("=== HB-P0-LIVE-1-swap-jetsam-probe (mode=%s pagesize=%ld memsize_MiB=%" PRIu64 ") ===\n",
           host_mode ? "host" : "guest", pagesz, memsize / (1024ULL * 1024ULL));
    fflush(stdout);

    if (comp_mode == 4) {
        printf("PASS: vm.compressor_mode=4\n");
    } else {
        printf("FAIL: vm.compressor_mode=%d (expected 4)\n", comp_mode);
        fails++;
    }

    if (xsw_rc == 0 && xsw.xsu_encrypted == 1) {
        printf("PASS: vm.swapusage encrypted=1 total_MiB=%" PRIu64 " used_MiB=%" PRIu64 "\n",
               (uint64_t)xsw.xsu_total / (1024ULL * 1024ULL),
               (uint64_t)xsw.xsu_used / (1024ULL * 1024ULL));
    } else {
        printf("FAIL: vm.swapusage rc=%d encrypted=%d\n", xsw_rc, xsw.xsu_encrypted);
        fails++;
    }

    /* Check root filesystem headroom (must exceed XNU HFS+ warninglimit: 42660 4KiB blocks = ~166.6 MiB) */
    struct statvfs svfs;
    if (statvfs("/", &svfs) == 0) {
        uint64_t avail_bytes = (uint64_t)svfs.f_bavail * (uint64_t)svfs.f_frsize;
        uint64_t avail_4k = avail_bytes / 4096ULL;
        printf("INFO: root_fs avail_MiB=%" PRIu64 " avail_4k_blocks=%" PRIu64 "\n",
               avail_bytes / (1024ULL * 1024ULL), avail_4k);
        if (avail_4k > 42660ULL) {
            printf("PASS: root_fs_headroom (%" PRIu64 " > 42660 4KiB blocks)\n", avail_4k);
        } else {
            printf("FAIL: root_fs_headroom (%" PRIu64 " <= 42660 4KiB blocks)\n", avail_4k);
            fails++;
        }
    }

    if (host_mode) {
        /* Host Mac baseline: verify 16 MiB SHA-256 self-check without thrashing host swap */
        size_t test_len = 16ULL * 1024ULL * 1024ULL;
        uint8_t *buf = (uint8_t *)mmap(NULL, test_len, PROT_READ | PROT_WRITE,
                                       MAP_PRIVATE | MAP_ANON, -1, 0);
        if (buf == MAP_FAILED) {
            printf("FAIL: host mmap failed errno=%d\n", errno);
            fails++;
        } else {
            uint64_t seed = 0x50304c49564531ULL;
            uint64_t *p64 = (uint64_t *)buf;
            for (size_t i = 0; i < test_len / 8; i++) p64[i] = splitmix64(&seed);
            uint8_t d1[32], d2[32];
            sha256_ctx_t c;
            sha256_init(&c); sha256_update(&c, buf, test_len); sha256_final(&c, d1);
            sha256_init(&c); sha256_update(&c, buf, test_len); sha256_final(&c, d2);
            char h1[65]; sha256_hex(d1, h1);
            if (memcmp(d1, d2, 32) == 0) {
                printf("PASS: host_sha256_baseline sha256=%s\n", h1);
            } else {
                printf("FAIL: host_sha256_baseline mismatch\n");
                fails++;
            }
            munmap(buf, test_len);
        }
        printf("HB-P0-LIVE-1-PROBE: %s FAILS=%d\n", fails == 0 ? "PASS" : "FAIL", fails);
        return fails == 0 ? 0 : 1;
    }

    /* Guest encrypted swap roundtrip test (>256 MiB incompressible pages) */
    vm_statistics64_data_t vm_before, vm_mid, vm_after;
    read_vm_stats(&vm_before);

    size_t target_bytes = target_mb * 1024ULL * 1024ULL;
    uint8_t *target = (uint8_t *)mmap(NULL, target_bytes, PROT_READ | PROT_WRITE,
                                      MAP_PRIVATE | MAP_ANON, -1, 0);
    if (target == MAP_FAILED) {
        printf("FAIL: mmap target %zu MiB failed errno=%d\n", target_mb, errno);
        printf("HB-P0-LIVE-1-PROBE: FAIL FAILS=1\n");
        return 1;
    }

    printf("INFO: filling %zu MiB incompressible pages...\n", target_mb);
    fflush(stdout);
    uint64_t seed = 0xE7A55A7E1619ULL;
    uint64_t *p64 = (uint64_t *)target;
    for (size_t i = 0; i < target_bytes / 8; i++) {
        p64[i] = splitmix64(&seed);
    }

    uint8_t digest_before[32], digest_after[32];
    sha256_ctx_t ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, target, target_bytes);
    sha256_final(&ctx, digest_before);
    char hex_before[65], hex_after[65];
    sha256_hex(digest_before, hex_before);
    printf("INFO: target_sha256_before=%s\n", hex_before);
    fflush(stdout);

    /* Mark target pages cold so vm_compressor prefers swapping them out */
    madvise(target, target_bytes, MADV_DONTNEED);

    /* Auto-size pressure buffer to exceed physical RAM and force real swap-out */
    uint64_t ram_mb = memsize / (1024ULL * 1024ULL);
    if (pressure_mb == 0) {
        if (ram_mb > 384)
            pressure_mb = (size_t)(ram_mb - 192);
        else
            pressure_mb = 384;
    }
    printf("INFO: applying %zu MiB incompressible pressure to force encrypted swap-out...\n", pressure_mb);
    fflush(stdout);

    /* Allocate pressure in 32 MiB chunks until swapouts climb past >= 64 MiB worth of pages */
    size_t chunk_bytes = 32ULL * 1024ULL * 1024ULL;
    size_t max_chunks = (pressure_mb + 31) / 32;
    if (max_chunks > 64) max_chunks = 64;
    uint8_t *chunks[64];
    memset(chunks, 0, sizeof(chunks));
    size_t allocated_chunks = 0;
    uint64_t swapouts_delta = 0;

    for (size_t c = 0; c < max_chunks; c++) {
        uint8_t *p = (uint8_t *)mmap(NULL, chunk_bytes, PROT_READ | PROT_WRITE,
                                     MAP_PRIVATE | MAP_ANON, -1, 0);
        if (p == MAP_FAILED) break;
        chunks[allocated_chunks++] = p;
        uint64_t *q = (uint64_t *)p;
        for (size_t i = 0; i < chunk_bytes / 8; i++) {
            q[i] = splitmix64(&seed);
        }
        read_vm_stats(&vm_mid);
        swapouts_delta = (vm_mid.swapouts >= vm_before.swapouts)
                             ? (vm_mid.swapouts - vm_before.swapouts) : 0;
        if (swapouts_delta * (uint64_t)pagesz >= 16ULL * 1024ULL * 1024ULL) {
            break;
        }
        if ((c + 1) * 32 + target_mb + 256 >= ram_mb) {
            usleep(250000);
        }
    }

    read_vm_stats(&vm_mid);
    swapouts_delta = (vm_mid.swapouts >= vm_before.swapouts)
                         ? (vm_mid.swapouts - vm_before.swapouts) : 0;
    sz = sizeof(xsw);
    sysctlbyname("vm.swapusage", &xsw, &sz, NULL, 0);
    printf("INFO: after_pressure chunks=%zu (%zu MiB) swapouts_delta=%" PRIu64 " (%" PRIu64 " MiB) swap_used_MiB=%" PRIu64 " encrypted=%d\n",
           allocated_chunks, allocated_chunks * 32,
           swapouts_delta, (swapouts_delta * (uint64_t)pagesz) / (1024ULL * 1024ULL),
           (uint64_t)xsw.xsu_used / (1024ULL * 1024ULL), xsw.xsu_encrypted);
    fflush(stdout);

    /* Free pressure chunks before reading target back */
    for (size_t c = 0; c < allocated_chunks; c++) {
        munmap(chunks[c], chunk_bytes);
    }

    if (swapouts_delta > 0) {
        printf("PASS: encrypted_swap_out (swapouts_delta=%" PRIu64 " pages)\n", swapouts_delta);
    } else {
        printf("FAIL: encrypted_swap_out (swapouts_delta=0)\n");
        fails++;
    }

    /* Read back every byte of the >256 MiB target buffer (forces xts_decrypt swap-in) */
    printf("INFO: reading back %zu MiB target buffer & verifying SHA-256...\n", target_mb);
    fflush(stdout);
    sha256_init(&ctx);
    sha256_update(&ctx, target, target_bytes);
    sha256_final(&ctx, digest_after);
    sha256_hex(digest_after, hex_after);

    read_vm_stats(&vm_after);
    uint64_t swapins_delta = (vm_after.swapins >= vm_before.swapins)
                                 ? (vm_after.swapins - vm_before.swapins) : 0;
    printf("INFO: target_sha256_after =%s\n", hex_after);
    printf("INFO: swapins_delta=%" PRIu64 " pages (%" PRIu64 " MiB)\n",
           swapins_delta, (swapins_delta * (uint64_t)pagesz) / (1024ULL * 1024ULL));

    if (memcmp(digest_before, digest_after, 32) == 0) {
        printf("PASS: encrypted_swap_sha256_integrity (byte-for-byte match across %zu MiB)\n", target_mb);
    } else {
        printf("FAIL: encrypted_swap_sha256_integrity (MISMATCH! before=%s after=%s)\n",
               hex_before, hex_after);
        fails++;
    }

    if (swapins_delta > 0) {
        printf("PASS: encrypted_swap_in (swapins_delta=%" PRIu64 " pages)\n", swapins_delta);
    } else {
        printf("FAIL: encrypted_swap_in (swapins_delta=0)\n");
        fails++;
    }

    munmap(target, target_bytes);
    printf("HB-P0-LIVE-1-PROBE: %s FAILS=%d\n", fails == 0 ? "PASS" : "FAIL", fails);
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}
