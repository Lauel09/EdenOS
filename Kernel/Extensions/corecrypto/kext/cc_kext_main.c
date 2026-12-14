#include <sys/systm.h>
#include <mach/mach_types.h>
#include "register_crypto.h"
#include "prng_random.h"
#include <corecrypto/cckprng.h>
#include "../algorithms/yarrow/yarrow.h"

extern struct crypto_functions pdcrypto_internal_functions;

/* Ravyn-only test hook, implemented in the separate file algorithms/e7_selftest.c
 * so no ravyn behavior is added to this Apple-derived file beyond the call. */
extern void e7_selftest(void);

static const struct cckprng_funcs cc_kprng_fns = {
	.init = cckprng_init,
	.initgen = cckprng_initgen,
	.reseed = cckprng_reseed,
	.refresh = cckprng_refresh,
	.generate = cckprng_generate,
	.init_with_getentropy = cckprng_init_with_getentropy
};

/* Non-static: the 12377 random group (algorithms/ccrandom.c) seeds its
 * per-CPU contexts from this boot PRNG. */
struct cckprng_ctx cc_kprng_ctx = {
	.prng = NULL,
	.bytes_since_entropy = 0,
	.bytes_generated = 0
};

kern_return_t cc_kext_start(kmod_info_t * ki, void *d)
{
	int ret = register_crypto_functions(&pdcrypto_internal_functions);
	if (ret == -1) {
		kprintf("warning: corecrypto could not be registered. Did another crypto handler beat us to it?\n");
	} else {
		prng_error_status error = prngInitialize(&cc_kprng_ctx.prng);
		if (error != PRNG_SUCCESS) {
			panic("prngInitialize() failed with code %d", error);
		}

		register_and_init_prng(&cc_kprng_ctx, &cc_kprng_fns);
		kprintf("corecrypto loaded\n");
		e7_selftest();
	}

    return KERN_SUCCESS;
}

kern_return_t cc_kext_stop(kmod_info_t *ki, void *d)
{
    return KERN_FAILURE;
}
