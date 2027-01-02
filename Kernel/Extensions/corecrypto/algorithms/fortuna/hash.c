/*-
 * Copyright (c) 2000-2015 Mark R V Murray
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer
 *    in this position and unchanged.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 */

/*
 * Changed for EdenOS: SHA-256 and AES-256 are the ones in this extension
 * (e7_digests.c, e7_aes.c), the ChaCha20 variant is left out.
 */

#include <string.h>
#include <corecrypto/cc.h>
#include <corecrypto/ccsha2.h>

#include "hash.h"

_Static_assert(RANDOM_KEYSIZE == 2*RANDOM_BLOCKSIZE, "key is two blocks");
_Static_assert(sizeof(uint128_t) == RANDOM_BLOCKSIZE, "counter is one block");

/* Initialise the hash */
void
randomdev_hash_init(struct randomdev_hash *context)
{

	ccdigest_init(&ccsha256_ltc_di, context->sha);
}

/* Iterate the hash */
void
randomdev_hash_iterate(struct randomdev_hash *context, const void *data, size_t size)
{

	ccdigest_update(&ccsha256_ltc_di, context->sha, size, data);
}

/* Conclude by returning the hash in the supplied <*buf> which must be
 * RANDOM_KEYSIZE bytes long.
 */
void
randomdev_hash_finish(struct randomdev_hash *context, void *buf)
{

	ccdigest_final(&ccsha256_ltc_di, context->sha, buf);
	cc_clear(sizeof(*context), context);
}

/* Initialise the encryption routine by setting up the key schedule
 * from the supplied <*data> which must be RANDOM_KEYSIZE bytes of binary
 * data.
 */
void
randomdev_encrypt_init(struct randomdev_key *context, const void *data)
{

	memcpy(context->material, data, RANDOM_KEYSIZE);
	e7_aes_set_key(&context->aes, RANDOM_KEYSIZE, context->material);
}

/*
 * Create a pseudorandom output stream of 'bytecount' bytes using AES in
 * counter mode.  The 128-bit counter is supplied in the in-out parameter
 * 'ctr.'  The output stream goes to 'd_out.'  'bytecount' is a multiple of
 * RANDOM_BLOCKSIZE.
 */
void
randomdev_keystream(struct randomdev_key *context, uint128_t *ctr,
    void *d_out, size_t bytecount)
{
	size_t i, blockcount;

	blockcount = bytecount / RANDOM_BLOCKSIZE;
	for (i = 0; i < blockcount; i++) {
		/*-
		 * FS&K - r = r|E(K,C)
		 *      - C = C + 1
		 */
		e7_aes_block_encrypt(&context->aes, (const uint8_t *)ctr, d_out);
		d_out = (uint8_t *)d_out + RANDOM_BLOCKSIZE;
		uint128_increment(ctr);
	}
}

/*
 * Fetch a pointer to the relevant key material and its size, for reseeding.
 */
void
randomdev_getkey(struct randomdev_key *context, const void **keyp, size_t *szp)
{

	*keyp = context->material;
	*szp = RANDOM_KEYSIZE;
}
