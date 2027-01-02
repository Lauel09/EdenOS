/*-
 * Copyright (c) 2015 Mark R V Murray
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

/* Trimmed for EdenOS to the 128-bit counter operations Fortuna uses; both
 * kernel architectures have __uint128_t. */

#ifndef SYS_DEV_RANDOM_UINT128_H_INCLUDED
#define	SYS_DEV_RANDOM_UINT128_H_INCLUDED

#include <stdbool.h>
#include <stdint.h>

typedef __uint128_t uint128_t;
#define	UINT128_ZERO 0ULL

static __inline void
uint128_increment(uint128_t *big_uintp)
{
	(*big_uintp)++;
}

static __inline void
uint128_add64(uint128_t *big_uintp, uint64_t add)
{
	(*big_uintp) += add;
}

static __inline bool
uint128_is_zero(uint128_t big_uint)
{
	return (big_uint == UINT128_ZERO);
}

#endif /* SYS_DEV_RANDOM_UINT128_H_INCLUDED */
