/*
 * Y7-libprobe.c — host-vs-guest parity probe for libSystem gap families.
 * Build: cc -O0 -Wall -o Y7-libprobe Y7-libprobe.c
 * Runs on the host Mac and in the ravynOS guest; output must be identical.
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc/malloc.h>
#include <pthread.h>
#include <sys/random.h>
#include <os/lock.h>

/* The ravyn SDK's spawn.h pulls in a missing sys/_sigset.h seed header, so
 * declare the 8-byte opaque Apple type locally (host probe: sizeof == 8). */
typedef struct { void *_opaque; } posix_spawn_file_actions_t;
extern int posix_spawn_file_actions_init(posix_spawn_file_actions_t *);
extern int posix_spawn_file_actions_addclose(posix_spawn_file_actions_t *, int);
extern int posix_spawn_file_actions_destroy(posix_spawn_file_actions_t *);

/* Apple declares strtonum in <_stdlib.h> only at __DARWIN_C_LEVEL FULL;
 * declare locally so this compiles against both SDKs. */
extern long long strtonum(const char *, long long, long long, const char **);

/* Apple: malloc_type_id_t == unsigned long long (SDK _malloc_type.h:30). */
typedef unsigned long long y7_malloc_type_id_t;
extern void *malloc_type_malloc(size_t, y7_malloc_type_id_t);
extern void *malloc_type_calloc(size_t, size_t, y7_malloc_type_id_t);
extern void *malloc_type_realloc(void *, size_t, y7_malloc_type_id_t);
extern void *malloc_type_valloc(size_t, y7_malloc_type_id_t);

static void t_strtonum(const char *s, long long lo, long long hi)
{
    const char *e = (const char *)0x1;
    errno = 0;
    long long v = strtonum(s, lo, hi, &e);
    printf("strtonum %-12s [%lld,%lld] -> %lld err=%s errno=%d\n",
           s, lo, hi, v, e ? e : "(null)", errno);
}

static void t_malloctype(void)
{
    void *p = malloc_type_malloc(64, 0);
    printf("malloc_type_malloc  nonnull=%d size_ok=%d\n",
           p != NULL, p ? malloc_size(p) >= 64 : 0);
    void *q = malloc_type_calloc(8, 16, 0);
    unsigned z = 0;
    for (int i = 0; i < 128; i++) z |= ((unsigned char *)q)[i];
    printf("malloc_type_calloc  zero=%d size_ok=%d\n",
           z == 0, q ? malloc_size(q) >= 128 : 0);
    q = malloc_type_realloc(q, 256, 0);
    printf("malloc_type_realloc nonnull=%d size_ok=%d\n",
           q != NULL, q ? malloc_size(q) >= 256 : 0);
    void *v = malloc_type_valloc(4096, 0);
    printf("malloc_type_valloc  aligned=%d size_ok=%d\n",
           v ? ((uintptr_t)v % 4096 == 0) : 0,
           v ? malloc_size(v) >= 4096 : 0);
    free(p); free(q); free(v);
}

static void t_basic(void)
{
    /* Families named in the backlog gate example (already implemented). */
    os_unfair_lock_t l = (os_unfair_lock_t)malloc(sizeof(os_unfair_lock));
    os_unfair_lock_lock(l); os_unfair_lock_unlock(l);
    printf("os_unfair_lock      ok\n");
    free(l);

    uint32_t a = arc4random_uniform(1000), b = arc4random_uniform(1000);
    printf("arc4random_uniform  inrange=%d\n", a < 1000 && b < 1000);

    char buf[8];
    size_t n = strlcpy(buf, "abcdefghij", sizeof(buf));
    printf("strlcpy             n=%zu buf=%s\n", n, buf);

    unsigned char eb[16];
    int r = getentropy(eb, sizeof(eb));
    printf("getentropy          r=%d\n", r);

    posix_spawn_file_actions_t fa;
    int e = posix_spawn_file_actions_init(&fa);
    e |= posix_spawn_file_actions_addclose(&fa, 3);
    e |= posix_spawn_file_actions_destroy(&fa);
    printf("posix_spawn_fa      e=%d\n", e);
}

int main(void)
{
    t_strtonum("123", 0, 1000);
    t_strtonum("12x", 0, 1000);
    t_strtonum("-5", 0, 1000);
    t_strtonum("9999", 0, 1000);
    t_strtonum("", 0, 1000);
    t_malloctype();
    t_basic();
    printf("Y7_LIBPROBE_DONE\n");
    return 0;
}
