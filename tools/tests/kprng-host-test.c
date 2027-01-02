// SPDX-License-Identifier: MPL-2.0
/*
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */
/*
 * Host test of the kernel PRNG; built by kprng-host-test.sh from the kernel
 * sources.  Expected values: FIPS 197 appendix C.3 (AES-256), FIPS 180-4
 * ("abc"), and on macOS the Fortuna construction computed with CommonCrypto.
 */
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonDigest.h>
#endif

#include <corecrypto/cckprng.h>
#include <mach/mach_time.h>
#include "fortuna/hash.h"

#define THREADS 8
#define ROUNDS 20000
#define SENTINEL 0xa5a5a5a5a5a5a5a5ULL

/* ---- the kernel services the generator uses ------------------------------ */
static _Atomic uint64_t now_ns = 1000;
static _Thread_local int interrupts_on = 1;
static int in_interrupt;
uint64_t mach_absolute_time(void) { return atomic_load(&now_ns); }
int ml_set_interrupts_enabled(int on) { int old = interrupts_on; interrupts_on = on; return old; }
int ml_get_interrupts_enabled(void) { return interrupts_on; }
int ml_at_interrupt_context(void) { return in_interrupt; }
void cc_clear(size_t len, void *dst);

static int failures;
static void check(int ok, const char *what)
{
    printf("CHECK %s: %s\n", what, ok ? "ok" : "FAILED");
    failures += !ok;
}

static int entropy_calls;
static int32_t entropy(size_t *n, void *buf, void *arg)
{
    (void)arg;
    /* As at boot, nothing has been collected on the first call. */
    if (entropy_calls++ == 0) {
        *n = 0;
        return 0;
    }
    memset(buf, 0x5c, 64);
    *n = 64;
    return 576;
}

static struct cckprng_ctx ctx;
static const char seed[] = "a fixed seed for the known answers";

/* Runs f in a child; it must stop in panic(). */
static int panics(void (*f)(void))
{
    int status = 0;
    pid_t pid;
    fflush(stdout);
    pid = fork();
    if (pid == 0) {
        if (freopen("/dev/null", "w", stderr) == NULL) _exit(1);
        f();
        _exit(0);
    }
    return pid > 0 && waitpid(pid, &status, 0) == pid &&
        WIFEXITED(status) && WEXITSTATUS(status) == 42;
}

static void read_before_init(void)
{
    uint8_t out[8];
    cckprng_generate(&ctx, 0, sizeof(out), out);
}

static void read_without_seed(void)
{
    uint8_t out[8];
    cckprng_init_with_getentropy(&ctx, 8, 0, NULL, 0, NULL, NULL, NULL);
    cckprng_generate(&ctx, 0, sizeof(out), out);
}

static void known_answers(void)
{
    static const uint8_t key[32] = {
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,
        0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f };
    static const uint8_t plain[16] = {
        0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff };
    static const uint8_t cipher[16] = {
        0x8e,0xa2,0xb7,0xca,0x51,0x67,0x45,0xbf,0xea,0xfc,0x49,0x90,0x4b,0x49,0x60,0x89 };
    static const uint8_t abc[32] = {
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad };
    struct randomdev_key k;
    struct randomdev_hash h;
    uint128_t ctr;
    uint8_t out[32];

    memcpy(&ctr, plain, sizeof(ctr));
    randomdev_encrypt_init(&k, key);
    randomdev_keystream(&k, &ctr, out, 16);
    check(memcmp(out, cipher, 16) == 0, "aes-256 FIPS-197 C.3");
    randomdev_hash_init(&h);
    randomdev_hash_iterate(&h, "abc", 3);
    randomdev_hash_finish(&h, out);
    check(memcmp(out, abc, 32) == 0, "sha-256 FIPS-180-4 abc");
}

#ifdef __APPLE__
/* Fortuna as the book gives it, on CommonCrypto. */
static void ref_block(const uint8_t k[32], uint64_t counter, uint8_t out[16])
{
    uint8_t in[16] = { 0 };
    size_t moved = 0;
    memcpy(in, &counter, sizeof(counter));      /* little-endian hosts only */
    CCCrypt(kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode, k, 32, NULL, in, 16, out, 16, &moved);
}

static void ref_reseed(uint8_t k[32], int have_key, const void *data, size_t n)
{
    CC_SHA256_CTX c;
    uint8_t zero[64] = { 0 }, h[32];
    CC_SHA256_Init(&c);
    CC_SHA256_Update(&c, zero, sizeof(zero));
    if (have_key) CC_SHA256_Update(&c, k, 32);
    CC_SHA256_Update(&c, data, (CC_LONG)n);
    CC_SHA256_Final(h, &c);
    CC_SHA256(h, 32, k);
}

/* One request of n bytes, then the rekey that follows it. */
static void ref_read(uint8_t k[32], uint64_t *counter, uint8_t *out, size_t n)
{
    uint64_t c = *counter, blocks = (n + 15) / 16;
    uint8_t block[16], next[32];
    for (uint64_t i = 0; i < blocks; i++) {
        ref_block(k, c + i, block);
        memcpy(out + 16 * i, block, n - 16 * i < 16 ? n - 16 * i : 16);
    }
    ref_block(k, c + blocks, next);
    ref_block(k, c + blocks + 1, next + 16);
    memcpy(k, next, 32);
    *counter = c + blocks + 2;
}

static void generator_answers(void)
{
    uint8_t k[32], got[40], want[40], buf[64], once[32], twice[32];
    uint64_t counter = 0;

    ref_reseed(k, 0, seed, sizeof(seed));
    counter++;
    cckprng_generate(&ctx, 0, 40, got);
    ref_read(k, &counter, want, 40);
    check(memcmp(got, want, 40) == 0, "fortuna first read");
    cckprng_generate(&ctx, 0, 16, got);
    ref_read(k, &counter, want, 16);
    check(memcmp(got, want, 16) == 0, "fortuna read after rekey");

    cckprng_reseed(&ctx, 5, "again");
    ref_reseed(k, 1, "again", 5);
    counter++;
    cckprng_generate(&ctx, 0, 32, got);
    ref_read(k, &counter, want, 32);
    check(memcmp(got, want, 32) == 0, "fortuna read after reseed");

    /* The first entropy buffer fills pool 0, which reseeds at once. */
    cckprng_refresh(&ctx);
    memset(buf, 0x5c, sizeof(buf));
    CC_SHA256(buf, sizeof(buf), once);
    CC_SHA256(once, sizeof(once), twice);
    ref_reseed(k, 1, twice, sizeof(twice));
    counter++;
    cckprng_generate(&ctx, 0, 32, got);
    ref_read(k, &counter, want, 32);
    check(memcmp(got, want, 32) == 0, "fortuna read after pool reseed");
}
#endif

static void refresh_rate(void)
{
    int before;

    atomic_fetch_add(&now_ns, 1000000000);
    before = entropy_calls;
    cckprng_refresh(&ctx);
    cckprng_refresh(&ctx);
    atomic_fetch_add(&now_ns, 50000000);
    cckprng_refresh(&ctx);
    check(entropy_calls == before + 1, "refresh asks once in 100 ms");
    atomic_fetch_add(&now_ns, 60000000);
    cckprng_refresh(&ctx);
    check(entropy_calls == before + 2, "refresh asks again after 100 ms");
    atomic_fetch_add(&now_ns, 1000000000);
    in_interrupt = 1;
    cckprng_refresh(&ctx);
    in_interrupt = 0;
    interrupts_on = 0;
    cckprng_refresh(&ctx);
    interrupts_on = 1;
    check(entropy_calls == before + 2, "refresh stays out of interrupt context");
}

/* ---- threads ------------------------------------------------------------- */
static uint64_t first_words[THREADS][ROUNDS];
static _Atomic long bad_words;
static _Atomic int done;

static void *generator(void *arg)
{
    static const size_t sizes[] = { 8, 16, 40, 256 };
    unsigned me = (unsigned)(uintptr_t)arg;
    uint64_t out[32];

    for (int i = 0; i < ROUNDS; i++) {
        size_t n = sizes[i % 4];
        memset(out, 0xa5, sizeof(out));
        cckprng_generate(&ctx, me, n, out);
        for (size_t w = 0; w < n / 8; w++) {
            if (out[w] == 0 || out[w] == SENTINEL) atomic_fetch_add(&bad_words, 1);
        }
        first_words[me][i] = out[0];
    }
    return NULL;
}

static void *reseeder(void *arg)
{
    (void)arg;
    for (uint64_t i = 0; !atomic_load(&done); i++) {
        cckprng_reseed(&ctx, sizeof(i), &i);
        atomic_fetch_add(&now_ns, 200000000);
        cckprng_refresh(&ctx);
        usleep(50);
    }
    return NULL;
}

static int by_value(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

static void threads(void)
{
    pthread_t t[THREADS], r;
    uint64_t *all = &first_words[0][0];
    long repeated = 0;

    pthread_create(&r, NULL, reseeder, NULL);
    for (int i = 0; i < THREADS; i++) pthread_create(&t[i], NULL, generator, (void *)(uintptr_t)i);
    for (int i = 0; i < THREADS; i++) pthread_join(t[i], NULL);
    atomic_store(&done, 1);
    pthread_join(r, NULL);
    qsort(all, THREADS * ROUNDS, sizeof(*all), by_value);
    for (int i = 1; i < THREADS * ROUNDS; i++) repeated += all[i] == all[i - 1];
    printf("%d requests on %d threads: %ld zero or unwritten words, %ld repeated outputs\n",
        THREADS * ROUNDS, THREADS, atomic_load(&bad_words), repeated);
    check(atomic_load(&bad_words) == 0, "threads: no zero or short output");
    check(repeated == 0, "threads: no repeated output");
}

int main(void)
{
    check(panics(read_before_init), "read before init is refused");
    check(panics(read_without_seed), "read of an unseeded generator is refused");
    known_answers();
    cckprng_init_with_getentropy(&ctx, THREADS, sizeof(seed), seed, 0, NULL, entropy, NULL);
#ifdef __APPLE__
    generator_answers();
#endif
    refresh_rate();
    threads();
    printf("%s\n", failures ? "FAILED" : "PASS");
    return failures != 0;
}
