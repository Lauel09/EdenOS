// SPDX-License-Identifier: MPL-2.0
/*
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */

/*
 * The kernel PRNG that xnu registers (osfmk/prng/prng_random.c), on top of
 * the Fortuna generator in fortuna/.  The contract is that of xnu's
 * corecrypto/cckprng.h.  Every function may run on several CPUs at once;
 * generate also runs in interrupt context and with preemption disabled, so it
 * only takes Fortuna's spin lock and never allocates or sleeps.
 */

#include <stdbool.h>
#include <string.h>
#include <kern/sched_prim.h>
#include <machine/machine_routines.h>
#include <mach/mach_time.h>
#include <kern/clock.h>
#include <corecrypto/cc.h>
#include <corecrypto/cckprng.h>
#include <corecrypto/ccrng.h>

#include "fortuna/fortuna.h"

/* Size of xnu's seed buffer (SHA-512 output, osfmk/prng/entropy.c). */
#define GETENTROPY_NBYTES 64

static cckprng_getentropy entropy_source;
static void *entropy_source_arg;
static uint64_t refresh_interval;
static uint64_t last_refresh;

/* Returns the size of the entropy written to buf, 0 when there is none. */
static size_t
fetch_entropy(uint8_t *buf)
{
	size_t nbytes = GETENTROPY_NBYTES;

	/* A negative result reports a failed health test: use nothing. */
	if (entropy_source == NULL ||
	    entropy_source(&nbytes, buf, entropy_source_arg) < 0 ||
	    nbytes > GETENTROPY_NBYTES) {
		return 0;
	}
	return nbytes;
}

void
cckprng_init(struct cckprng_ctx *ctx, size_t seed_nbytes, const void *seed,
    size_t nonce_nbytes, const void *nonce, cckprng_getentropy getentropy,
    void *getentropy_arg)
{
	uint8_t entropy[GETENTROPY_NBYTES];
	size_t entropy_nbytes;

	random_fortuna_init();
	entropy_source = getentropy;
	entropy_source_arg = getentropy_arg;
	/* Look for new entropy at most ten times a second. */
	nanoseconds_to_absolutetime(100 * 1000 * 1000, &refresh_interval);
	__atomic_store_n(&last_refresh, 0, __ATOMIC_RELAXED);

	entropy_nbytes = fetch_entropy(entropy);
	if (seed_nbytes != 0 && seed != NULL) {
		random_fortuna_reseed(seed, seed_nbytes);
		if (nonce_nbytes != 0 && nonce != NULL) {
			random_fortuna_reseed(nonce, nonce_nbytes);
		}
	}
	if (entropy_nbytes != 0) {
		random_fortuna_reseed(entropy, entropy_nbytes);
	}
	cc_clear(sizeof(entropy), entropy);
	ctx->ready = 1;
}

void
cckprng_init_with_getentropy(struct cckprng_ctx *ctx, unsigned max_ngens,
    size_t seed_nbytes, const void *seed, size_t nonce_nbytes, const void *nonce,
    cckprng_getentropy getentropy, void *getentropy_arg)
{
	(void)max_ngens;
	cckprng_init(ctx, seed_nbytes, seed, nonce_nbytes, nonce, getentropy,
	    getentropy_arg);
}

void
cckprng_initgen(struct cckprng_ctx *ctx, unsigned gen_idx)
{
	/* All CPUs share one locked generator. */
	(void)ctx;
	(void)gen_idx;
}

void
cckprng_reseed(struct cckprng_ctx *ctx, size_t nbytes, const void *seed)
{
	(void)ctx;
	if (nbytes != 0 && seed != NULL) {
		random_fortuna_reseed(seed, nbytes);
	}
}

void
cckprng_refresh(struct cckprng_ctx *ctx)
{
	uint8_t entropy[GETENTROPY_NBYTES];
	size_t nbytes;
	uint64_t now, last;

	(void)ctx;
	/* xnu's getentropy takes a mutex, so only call it from thread context. */
	if (ml_at_interrupt_context() || !ml_get_interrupts_enabled() ||
	    !preemption_enabled()) {
		return;
	}
	now = mach_absolute_time();
	last = __atomic_load_n(&last_refresh, __ATOMIC_RELAXED);
	if (last != 0 && now - last < refresh_interval) {
		return;
	}
	if (!__atomic_compare_exchange_n(&last_refresh, &last, now, false,
	    __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
		return;
	}
	nbytes = fetch_entropy(entropy);
	if (nbytes != 0) {
		random_fortuna_add_entropy(entropy, nbytes);
		random_fortuna_pre_read();
		cc_clear(sizeof(entropy), entropy);
	}
}

void
cckprng_generate(struct cckprng_ctx *ctx, unsigned gen_idx, size_t nbytes,
    void *out)
{
	(void)ctx;
	(void)gen_idx;
	random_fortuna_read(out, nbytes);
}

static int
eden_rng_generate(struct ccrng_state *rng, size_t nbytes, void *out)
{
	(void)rng;
	random_fortuna_read(out, nbytes);
	return 0;
}

/* The ccrng entry of the kernel's crypto_functions_t. */
struct ccrng_state *
ccrng(int *error)
{
	static struct ccrng_state rng = { .generate = eden_rng_generate };

	if (error != NULL) {
		*error = 0;
	}
	return &rng;
}
