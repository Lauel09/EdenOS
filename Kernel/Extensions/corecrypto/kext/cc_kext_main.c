// SPDX-License-Identifier: MPL-2.0
/*
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */

/*
 * Registers the extension's algorithms with xnu (libkern/crypto/register_crypto.h)
 * and then its PRNG (osfmk/prng/prng_random.c).
 */

#include <mach/mach_types.h>
#include <libkern/libkern.h>
#include <libkern/crypto/register_crypto.h>
#include <corecrypto/cckprng.h>

#include "prng_random.h"

extern const struct crypto_functions eden_crypto_functions;
extern void eden_selftest(void);

kern_return_t cc_kext_start(kmod_info_t *ki, void *data);
kern_return_t cc_kext_stop(kmod_info_t *ki, void *data);

static const struct cckprng_funcs eden_kprng_funcs = {
	.init = cckprng_init,
	.initgen = cckprng_initgen,
	.reseed = cckprng_reseed,
	.refresh = cckprng_refresh,
	.generate = cckprng_generate,
	.init_with_getentropy = cckprng_init_with_getentropy,
};

static struct cckprng_ctx eden_kprng_ctx;

kern_return_t
cc_kext_start(kmod_info_t *ki, void *data)
{
	(void)ki;
	(void)data;
	if (register_crypto_functions((crypto_functions_t)&eden_crypto_functions) != 0) {
		kprintf("corecrypto: another crypto provider is already registered\n");
		return KERN_SUCCESS;
	}
	register_and_init_prng(&eden_kprng_ctx, &eden_kprng_funcs);
	kprintf("corecrypto loaded\n");
	eden_selftest();
	return KERN_SUCCESS;
}

kern_return_t
cc_kext_stop(kmod_info_t *ki, void *data)
{
	(void)ki;
	(void)data;
	/* The kernel keeps pointers into this extension. */
	return KERN_FAILURE;
}
