/*-
 * Copyright (c) 2013-2015 Mark R V Murray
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

/* Changed for EdenOS: this is the interface cckprng.c uses. */

#ifndef SYS_DEV_RANDOM_FORTUNA_H_INCLUDED
#define	SYS_DEV_RANDOM_FORTUNA_H_INCLUDED

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Defined in FS&K */
#define	RANDOM_FORTUNA_NPOOLS 32		/* The number of accumulation pools */
#define	RANDOM_FORTUNA_DEFPOOLSIZE 64		/* The default pool size/length for a (re)seed */

/* Allocates the lock; call once, before any other function. */
void random_fortuna_init(void);
/* Puts the input into the generator key at once. */
void random_fortuna_reseed(const void *data, size_t size);
/* Accumulates the input into the next pool, for a scheduled reseed. */
void random_fortuna_add_entropy(const void *data, size_t size);
/* Reseeds from the pools when pool 0 is full and 100 ms have passed. */
void random_fortuna_pre_read(void);
/* Fills buf; panics if the generator was never seeded.  Any context. */
void random_fortuna_read(uint8_t *buf, size_t bytecount);
bool random_fortuna_seeded(void);

#endif /* SYS_DEV_RANDOM_FORTUNA_H_INCLUDED */
