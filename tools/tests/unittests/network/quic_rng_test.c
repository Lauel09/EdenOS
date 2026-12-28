/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Issue #193: QUIC must not fall back to fixed bytes when an RNG call fails. */

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#define RAND_bytes test_rand_bytes_fail
#include "nw_quic.c"
#undef RAND_bytes

void *nw_retain(void *o) {
    return o;
}
void nw_release(void *o) {
    (void)o;
}

int test_rand_bytes_fail(unsigned char *buf, int num) {
    (void)buf;
    (void)num;
    return 0;
}

static int g_fails = 0;
static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    uint8_t got[32];
    uint8_t fixed[32];
    for (size_t i = 0; i < sizeof(fixed); i++)
        fixed[i] = (uint8_t)(i * 31 + 7);
    memset(got, 0, sizeof(got));
    ngtcp2_rand_ctx ctx = {0};
    _quic_rand_cb(got, sizeof(got), &ctx);
    check("rand_cb_never_fixed_pattern", memcmp(got, fixed, sizeof(got)) != 0);

    uint8_t second[32];
    _quic_rand_cb(got, sizeof(got), &ctx);
    _quic_rand_cb(second, sizeof(second), &ctx);
    check("rand_cb_changes_between_calls", memcmp(got, second, sizeof(got)) != 0);

    printf("quic_rng_test fails=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
