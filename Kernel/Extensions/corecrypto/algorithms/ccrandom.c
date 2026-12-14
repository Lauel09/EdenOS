// SPDX-License-Identifier: MPL-2.0
/*
 * RavynOS: random group of the 12377 crypto_functions_t.
 *
 * The 12377 kernel uses this group for kmem guard-slot selection
 * (osfmk/vm/vm_map_store.c) and for generic kernel randomness.  kmem keeps
 * one context per CPU and requires generate/init to be lock-free, so each
 * context is a small xoshiro256** state seeded once at startup from the
 * boot PRNG.  The API only promises generator-defined quality for kmem;
 * steady-state calls touch CPU-local state and never allocate.
 */
#include <sys/systm.h>
#include <string.h>
#include <corecrypto/cckprng.h>
#include "ccrandom.h"

extern struct cckprng_ctx cc_kprng_ctx;

typedef struct {
	uint64_t s[4];
} k6_random_ctx_t;

static uint64_t
k6_rotl(uint64_t x, int k)
{
	return (x << k) | (x >> (64 - k));
}

static uint64_t
k6_random_next(k6_random_ctx_t *c)
{
	uint64_t *s = c->s;
	uint64_t result = k6_rotl(s[1] * 5, 7) * 9;
	uint64_t t = s[1] << 17;

	s[2] ^= s[0];
	s[3] ^= s[1];
	s[1] ^= s[2];
	s[0] ^= s[3];
	s[2] ^= t;
	s[3] = k6_rotl(s[3], 45);
	return result;
}

void
k6_random_generate(crypto_random_ctx_t ctx, void *random, size_t random_size)
{
	k6_random_ctx_t *c = (k6_random_ctx_t *)ctx;
	uint8_t *out = (uint8_t *)random;

	while (random_size >= sizeof(uint64_t)) {
		uint64_t v = k6_random_next(c);
		memcpy(out, &v, sizeof(v));
		out += sizeof(v);
		random_size -= sizeof(v);
	}
	if (random_size != 0) {
		uint64_t v = k6_random_next(c);
		memcpy(out, &v, random_size);
	}
}

void
k6_random_uniform(crypto_random_ctx_t ctx, uint64_t bound, uint64_t *random)
{
	uint64_t r;
	uint64_t threshold;

	if (bound <= 1) {
		*random = 0;
		return;
	}
	threshold = (uint64_t)(0 - bound) % bound;
	do {
		k6_random_generate(ctx, &r, sizeof(r));
	} while (r < threshold);
	*random = r % bound;
}

size_t
k6_random_kmem_ctx_size(void)
{
	return sizeof(k6_random_ctx_t);
}

void
k6_random_kmem_init(crypto_random_ctx_t ctx)
{
	k6_random_ctx_t *c = (k6_random_ctx_t *)ctx;

	if (cc_kprng_ctx.prng != NULL) {
		cckprng_generate(&cc_kprng_ctx, 0, sizeof(c->s), c->s);
	} else {
		/* Boot PRNG not registered yet: weak but non-zero fallback. */
		static uint64_t fallback = 0x243f6a8885a308d3ULL;
		int i;
		for (i = 0; i < 4; i++) {
			fallback += 0x9e3779b97f4a7c15ULL;
			c->s[i] = fallback ^ ((uint64_t)(uintptr_t)c << (i * 8));
		}
	}
	if ((c->s[0] | c->s[1] | c->s[2] | c->s[3]) == 0) {
		c->s[0] = 0x9e3779b97f4a7c15ULL;
	}
}
