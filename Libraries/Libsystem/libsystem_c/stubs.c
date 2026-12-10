#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <corecrypto/ccrng.h>
#include <corecrypto/cc_error.h>

typedef __UINT64_TYPE__ stub_uint64_t;

/*
 * corecrypto's ccrng_uniform(): a uniform value in [0, bound), by masking to
 * the next power of two and rejecting values >= bound (no modulo bias).
 */
int ccrng_uniform(struct ccrng_state *rng, uint64_t bound, uint64_t *rand)
{
        uint64_t mask, r;
        int err;

        if (rng == NULL || rand == NULL || bound == 0)
                return CCERR_PARAMETER;
        mask = bound - 1;
        mask |= mask >> 1;
        mask |= mask >> 2;
        mask |= mask >> 4;
        mask |= mask >> 8;
        mask |= mask >> 16;
        mask |= mask >> 32;
        for (;;) {
                if ((err = ccrng_generate(rng, sizeof(r), &r)) != 0)
                        return err;
                r &= mask;
                if (r < bound) {
                        *rand = r;
                        return 0;
                }
        }
}

