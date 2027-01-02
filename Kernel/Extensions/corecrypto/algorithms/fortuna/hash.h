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
 */

/* Changed for EdenOS: SHA-256 and AES-256 are the ones in this extension and
 * the ChaCha20 variant is left out. */

#ifndef SYS_DEV_RANDOM_HASH_H_INCLUDED
#define	SYS_DEV_RANDOM_HASH_H_INCLUDED

#include <stddef.h>
#include <corecrypto/ccdigest.h>

#include "../e7_aes_internal.h"
#include "uint128.h"

/* Keys are formed from cipher blocks */
#define	RANDOM_KEYSIZE		32	/* (in bytes) == 256 bits */
#define	RANDOM_BLOCKSIZE	16	/* (in bytes) == 128 bits */
#define	RANDOM_KEYS_PER_BLOCK	(RANDOM_KEYSIZE/RANDOM_BLOCKSIZE)

/* The size of the zero block portion used to form H_d(m) */
#define	RANDOM_ZERO_BLOCKSIZE	64	/* (in bytes) == 512 zero bits */

struct randomdev_hash {
	ccdigest_ctx_decl(32, 64, sha);	/* SHA-256 state and block sizes */
};

struct randomdev_key {
	struct e7_aes_ctx aes;			/* Key schedule */
	uint8_t material[RANDOM_KEYSIZE];	/* Kept for reseeding */
};

void randomdev_hash_init(struct randomdev_hash *);
void randomdev_hash_iterate(struct randomdev_hash *, const void *, size_t);
void randomdev_hash_finish(struct randomdev_hash *, void *);

void randomdev_encrypt_init(struct randomdev_key *, const void *);
void randomdev_keystream(struct randomdev_key *, uint128_t *, void *, size_t);
void randomdev_getkey(struct randomdev_key *, const void **, size_t *);

#endif /* SYS_DEV_RANDOM_HASH_H_INCLUDED */
