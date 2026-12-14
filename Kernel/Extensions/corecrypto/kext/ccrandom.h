// SPDX-License-Identifier: MPL-2.0
#ifndef _K6_CCRANDOM_H_
#define _K6_CCRANDOM_H_

/*
 * RavynOS: random group of the 12377 crypto_functions_t, implemented by
 * this kext.  Declared separately so the Apple-derived register_crypto.h
 * and cc_functions.c stay untouched apart from the table entries.
 */

#if defined(CORE_CRYPTO_12377_ABI)

#include <libkern/crypto/register_crypto.h>

void k6_random_generate(crypto_random_ctx_t ctx, void *random, size_t random_size);
void k6_random_uniform(crypto_random_ctx_t ctx, uint64_t bound, uint64_t *random);
size_t k6_random_kmem_ctx_size(void);
void k6_random_kmem_init(crypto_random_ctx_t ctx);

#endif /* CORE_CRYPTO_12377_ABI */

#endif /* _K6_CCRANDOM_H_ */
