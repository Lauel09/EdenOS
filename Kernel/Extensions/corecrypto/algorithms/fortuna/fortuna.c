/*-
 * Copyright (c) 2017 W. Dean Freeman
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
 *
 */

/*
 * This implementation of Fortuna is based on the descriptions found in
 * ISBN 978-0-470-47424-2 "Cryptography Engineering" by Ferguson, Schneier
 * and Kohno ("FS&K").
 */

/*
 * Ported to EdenOS from FreeBSD sys/dev/random/fortuna.c.  Changed: the
 * cipher is AES-256 only; reads use the concurrent mode only; the lock is an
 * xnu spin lock taken with interrupts disabled; an unseeded read panics;
 * entropy arrives as buffers from xnu's getentropy callback instead of
 * harvest events.  Left out: sysctls, DTrace probes, fail points, ChaCha20,
 * the locked read mode and the userland test build.
 */

#include <string.h>
#include <kern/debug.h>
#include <kern/lock_group.h>
#include <kern/locks.h>
#include <kern/clock.h>
#include <machine/machine_routines.h>
#include <mach/mach_time.h>
#include <corecrypto/cc.h>

#include "fortuna.h"
#include "hash.h"

/* Defined in FS&K */
#define	RANDOM_FORTUNA_MAX_READ (1 << 20)	/* Max bytes from AES before rekeying */
#define	RANDOM_FORTUNA_BLOCKS_PER_KEY (1 << 16)	/* Max blocks from AES before rekeying */
_Static_assert(RANDOM_FORTUNA_BLOCKS_PER_KEY * RANDOM_BLOCKSIZE ==
    RANDOM_FORTUNA_MAX_READ, "rekey interval");

#define	RANDOM_FORTUNA_MAXPOOLSIZE 0x7fffffffU

#define	howmany(x, y)	(((x) + ((y) - 1)) / (y))
#define	fs_min(a, b)	((a) < (b) ? (a) : (b))

/*
 * This is the beastie that needs protecting. It contains all of the
 * state that we are excited about. Exactly one is instantiated.
 */
static struct fortuna_state {
	struct fs_pool {		/* P_i */
		unsigned int fsp_length; /* Only the first one is used by Fortuna */
		struct randomdev_hash fsp_hash;
	} fs_pool[RANDOM_FORTUNA_NPOOLS];
	unsigned int fs_reseedcount;	/* ReseedCnt */
	uint128_t fs_counter;		/* C */
	struct randomdev_key fs_key;	/* K */
	/* Extras for the OS */
	unsigned int fs_nextpool;	/* Pool for the next entropy buffer */
	uint64_t fs_lasttime;		/* For use when 'pacing' the reseeds */
	uint64_t fs_interval;		/* 100 ms in absolute time units */
	lck_spin_t *fs_lock;		/* Guards everything above */
} fortuna_state;

typedef unsigned int u_int;

static const uint8_t zero_region[RANDOM_ZERO_BLOCKSIZE];

static bool random_fortuna_seeded_internal(void);

/*
 * Interrupts stay off while the lock is held, so a read from an interrupt
 * handler cannot spin on the CPU it interrupted.
 */
static boolean_t
fortuna_lock(void)
{
	boolean_t intr;

	if (fortuna_state.fs_lock == NULL)
		panic("corecrypto: kernel random generator used before it was set up");
	intr = ml_set_interrupts_enabled(FALSE);
	lck_spin_lock(fortuna_state.fs_lock);
	return (intr);
}

static void
fortuna_unlock(boolean_t intr)
{

	lck_spin_unlock(fortuna_state.fs_lock);
	(void)ml_set_interrupts_enabled(intr);
}

void
random_fortuna_init(void)
{
	lck_grp_t *group;
	int i;

	/*-
	 * FS&K - InitializePRNG()
	 *      - P_i = \epsilon
	 *      - ReseedCNT = 0
	 */
	for (i = 0; i < RANDOM_FORTUNA_NPOOLS; i++) {
		randomdev_hash_init(&fortuna_state.fs_pool[i].fsp_hash);
		fortuna_state.fs_pool[i].fsp_length = 0;
	}
	fortuna_state.fs_reseedcount = 0;
	/*-
	 * FS&K - InitializeGenerator()
	 *      - C = 0
	 *      - K = 0
	 */
	fortuna_state.fs_counter = UINT128_ZERO;
	cc_clear(sizeof(fortuna_state.fs_key), &fortuna_state.fs_key);

	nanoseconds_to_absolutetime(100 * 1000 * 1000, &fortuna_state.fs_interval);
	group = lck_grp_alloc_init("eden-fortuna", LCK_GRP_ATTR_NULL);
	fortuna_state.fs_lock = lck_spin_alloc_init(group, LCK_ATTR_NULL);
	if (fortuna_state.fs_lock == NULL)
		panic("corecrypto: no lock for the kernel random generator");
}

/*-
 * FS&K - AddRandomEvent()
 */
void
random_fortuna_add_entropy(const void *data, size_t size)
{
	boolean_t intr;
	u_int pl;

	intr = fortuna_lock();
	/*-
	 * FS&K - P_i = P_i|<harvested stuff>
	 */
	pl = fortuna_state.fs_nextpool++ % RANDOM_FORTUNA_NPOOLS;
	randomdev_hash_iterate(&fortuna_state.fs_pool[pl].fsp_hash, data, size);
	/* Don't wrap the length.  This is a "saturating" add. */
	fortuna_state.fs_pool[pl].fsp_length = (u_int)fs_min(
	    (uint64_t)RANDOM_FORTUNA_MAXPOOLSIZE,
	    (uint64_t)fortuna_state.fs_pool[pl].fsp_length + size);
	fortuna_unlock(intr);
}

/*-
 * FS&K - Reseed()
 * This introduces new key material into the output generator.
 * Additionally it increments the output generator's counter
 * variable C. When C > 0, the output generator is seeded and
 * will deliver output.
 * EdenOS: the input may have any length.
 */
static void
random_fortuna_reseed_internal(const void *entropy_data, size_t entropy_size)
{
	struct randomdev_hash context;
	uint8_t hash[RANDOM_KEYSIZE];
	const void *keymaterial;
	size_t keysz;
	bool seeded;

	seeded = random_fortuna_seeded_internal();
	if (seeded)
		randomdev_getkey(&fortuna_state.fs_key, &keymaterial, &keysz);

	/*-
	 * FS&K - K = Hd(K|s) where Hd(m) is H(H(0^512|m))
	 *      - C = C + 1
	 */
	randomdev_hash_init(&context);
	randomdev_hash_iterate(&context, zero_region, RANDOM_ZERO_BLOCKSIZE);
	if (seeded)
		randomdev_hash_iterate(&context, keymaterial, keysz);
	randomdev_hash_iterate(&context, entropy_data, entropy_size);
	randomdev_hash_finish(&context, hash);
	randomdev_hash_init(&context);
	randomdev_hash_iterate(&context, hash, RANDOM_KEYSIZE);
	randomdev_hash_finish(&context, hash);
	randomdev_encrypt_init(&fortuna_state.fs_key, hash);
	cc_clear(sizeof(hash), hash);
	uint128_increment(&fortuna_state.fs_counter);
}

void
random_fortuna_reseed(const void *data, size_t size)
{
	boolean_t intr;

	intr = fortuna_lock();
	random_fortuna_reseed_internal(data, size);
	fortuna_unlock(intr);
}

/*-
 * FS&K - RandomData() (Part 1)
 * Used to return processed entropy from the PRNG. There is a pre_read
 * required to be present (but it can be a stub) in order to allow
 * specific actions at the begin of the read.
 */
void
random_fortuna_pre_read(void)
{
	uint64_t now;
	struct randomdev_hash context;
	uint8_t s[RANDOM_FORTUNA_NPOOLS*RANDOM_KEYSIZE];
	uint8_t temp[RANDOM_KEYSIZE];
	boolean_t intr;
	u_int i;

	intr = fortuna_lock();
	/* FS&K - use the uptime to prevent reseed-spamming. */
	now = mach_absolute_time();

	if (fortuna_state.fs_pool[0].fsp_length < RANDOM_FORTUNA_DEFPOOLSIZE
	    /*
	     * FS&K - prevent reseed-spamming, but do not block initial
	     * seeding (fs_lasttime == 0).
	     */
	    || (fortuna_state.fs_lasttime != 0 &&
		now - fortuna_state.fs_lasttime <= fortuna_state.fs_interval)) {
		fortuna_unlock(intr);
		return;
	}
	fortuna_state.fs_lasttime = now;

	/* FS&K - ReseedCNT = ReseedCNT + 1 */
	fortuna_state.fs_reseedcount++;
	/* s = \epsilon at start */
	for (i = 0; i < RANDOM_FORTUNA_NPOOLS; i++) {
		/* FS&K - if Divides(ReseedCnt, 2^i) ... */
		if ((fortuna_state.fs_reseedcount % (1 << i)) == 0) {
			/*-
			    * FS&K - temp = (P_i)
			    *      - P_i = \epsilon
			    *      - s = s|H(temp)
			    */
			randomdev_hash_finish(&fortuna_state.fs_pool[i].fsp_hash, temp);
			randomdev_hash_init(&fortuna_state.fs_pool[i].fsp_hash);
			fortuna_state.fs_pool[i].fsp_length = 0;
			randomdev_hash_init(&context);
			randomdev_hash_iterate(&context, temp, RANDOM_KEYSIZE);
			randomdev_hash_finish(&context, s + i*RANDOM_KEYSIZE);
		} else
			break;
	}
	/* FS&K */
	random_fortuna_reseed_internal(s, (size_t)i * RANDOM_KEYSIZE);
	fortuna_unlock(intr);

	/* Clean up and secure */
	cc_clear(sizeof(s), s);
	cc_clear(sizeof(temp), temp);
}

/*
 * GenerateBlocks() from FS&K, for the caller's private copy of the key and
 * counter.  128-bit block ciphers like AES must be re-keyed at 1MB intervals
 * to avoid unacceptable statistical differentiation from true random data
 * (FS&K 9.4, p. 143-144).
 */
static void
random_fortuna_genbytes(uint8_t *buf, size_t bytecount,
    uint8_t newkey[static RANDOM_KEYSIZE], uint128_t *p_counter,
    struct randomdev_key *p_key)
{
	uint8_t remainder_buf[RANDOM_BLOCKSIZE];
	size_t chunk_size;

	while (bytecount >= RANDOM_BLOCKSIZE) {
		chunk_size = fs_min(bytecount, (size_t)RANDOM_FORTUNA_MAX_READ);
		chunk_size -= chunk_size % RANDOM_BLOCKSIZE;

		randomdev_keystream(p_key, p_counter, buf, chunk_size);
		buf += chunk_size;
		bytecount -= chunk_size;

		if (bytecount > 0 && chunk_size == RANDOM_FORTUNA_MAX_READ) {
			randomdev_keystream(p_key, p_counter, newkey,
			    RANDOM_KEYSIZE);
			randomdev_encrypt_init(p_key, newkey);
		}
	}

	/*
	 * Generate any partial AES block remaining into a temporary buffer and
	 * copy the desired substring out.
	 */
	if (bytecount > 0) {
		randomdev_keystream(p_key, p_counter, remainder_buf,
		    sizeof(remainder_buf));
		memcpy(buf, remainder_buf, bytecount);
		cc_clear(sizeof(remainder_buf), remainder_buf);
	}
}

/*
 * The "Concurrent Reads" Fortuna feature, the only read mode here.
 *
 * The benefit of Concurrent Reads is improved concurrency in Fortuna.  That is
 * reflected in two related aspects:
 *
 * 1. Concurrent full-rate devrandom readers can achieve similar throughput to
 *    a single reader thread (at least up to a modest number of cores; the
 *    non-concurrent design falls over at 2 readers).
 *
 * 2. The rand_harvestq process spends much less time spinning when one or more
 *    readers is processing a large request.  Partially this is due to
 *    rand_harvestq / ra_event_processor design, which only passes one event at
 *    a time to the underlying algorithm.  Each time, Fortuna must take its
 *    global state mutex, potentially blocking on a reader.  Our adaptive
 *    mutexes assume that a lock holder currently on CPU will release the lock
 *    quickly, and spin if the owning thread is currently running.
 *
 *    (There is no reason rand_harvestq necessarily has to use the same lock as
 *    the generator, or that it must necessarily drop and retake locks
 *    repeatedly, but that is the current status quo.)
 *
 * The concern is that the reduced lock scope might results in a less safe
 * random(4) design.  However, the reduced-lock scope design is still
 * fundamentally Fortuna.  This is discussed below.
 *
 * Fortuna Read() only needs mutual exclusion between readers to correctly
 * update the shared read-side state: C, the 128-bit counter; and K, the
 * current cipher/PRF key.
 *
 * In the Fortuna design, the global counter C should provide an independent
 * range of values per request.
 *
 * Under lock, we can save a copy of C on the stack, and increment the global C
 * by the number of blocks a Read request will require.
 *
 * Still under lock, we can save a copy of the key K on the stack, and then
 * perform the usual key erasure K' <- Keystream(C, K, ...).  This does require
 * generating 256 bits (32 bytes) of cryptographic keystream output with the
 * global lock held, but that's all; none of the API keystream generation must
 * be performed under lock.
 *
 * At this point, we may unlock.
 *
 * Some example timelines below (to oversimplify, all requests are in units of
 * native blocks, and the keysize happens to be equal or less to the native
 * blocksize of the underlying cipher, and the same sequence of two requests
 * arrive in the same order).  The possibly expensive consumer keystream
 * generation portion is marked with '**'.
 *
 * Status Quo fortuna_read()           Reduced-scope locking
 * -------------------------           ---------------------
 * C=C_0, K=K_0                        C=C_0, K=K_0
 * <Thr 1 requests N blocks>           <Thr 1 requests N blocks>
 * 1:Lock()                            1:Lock()
 * <Thr 2 requests M blocks>           <Thr 2 requests M blocks>
 * 1:GenBytes()                        1:stack_C := C_0
 * 1:  Keystream(C_0, K_0, N)          1:stack_K := K_0
 * 1:    <N blocks generated>**        1:C' := C_0 + N
 * 1:    C' := C_0 + N                 1:K' := Keystream(C', K_0, 1)
 * 1:    <- Keystream                  1:  <1 block generated>
 * 1:  K' := Keystream(C', K_0, 1)     1:  C'' := C' + 1
 * 1:    <1 block generated>           1:  <- Keystream
 * 1:    C'' := C' + 1                 1:Unlock()
 * 1:    <- Keystream
 * 1:  <- GenBytes()
 * 1:Unlock()
 *
 * Just prior to unlock, shared state is identical:
 * ------------------------------------------------
 * C'' == C_0 + N + 1                  C'' == C_0 + N + 1
 * K' == keystream generated from      K' == keystream generated from
 *       C_0 + N, K_0.                       C_0 + N, K_0.
 * K_0 has been erased.                K_0 has been erased.
 *
 * After both designs unlock, the 2nd reader is unblocked.
 *
 * 2:Lock()                            2:Lock()
 * 2:GenBytes()                        2:stack_C' := C''
 * 2:  Keystream(C'', K', M)           2:stack_K' := K'
 * 2:    <M blocks generated>**        2:C''' := C'' + M
 * 2:    C''' := C'' + M               2:K'' := Keystream(C''', K', 1)
 * 2:    <- Keystream                  2:  <1 block generated>
 * 2:  K'' := Keystream(C''', K', 1)   2:  C'''' := C''' + 1
 * 2:    <1 block generated>           2:  <- Keystream
 * 2:    C'''' := C''' + 1             2:Unlock()
 * 2:    <- Keystream
 * 2:  <- GenBytes()
 * 2:Unlock()
 *
 * Just prior to unlock, global state is identical:
 * ------------------------------------------------------
 *
 * C'''' == (C_0 + N + 1) + M + 1      C'''' == (C_0 + N + 1) + M + 1
 * K'' == keystream generated from     K'' == keystream generated from
 *        C_0 + N + 1 + M, K'.                C_0 + N + 1 + M, K'.
 * K' has been erased.                 K' has been erased.
 *
 * Finally, in the new design, the two consumer threads can finish the
 * remainder of the generation at any time (including simultaneously):
 *
 *                                     1:  GenBytes()
 *                                     1:    Keystream(stack_C, stack_K, N)
 *                                     1:      <N blocks generated>**
 *                                     1:    <- Keystream
 *                                     1:  <- GenBytes
 *                                     1:ExplicitBzero(stack_C, stack_K)
 *
 *                                     2:  GenBytes()
 *                                     2:    Keystream(stack_C', stack_K', M)
 *                                     2:      <M blocks generated>**
 *                                     2:    <- Keystream
 *                                     2:  <- GenBytes
 *                                     2:ExplicitBzero(stack_C', stack_K')
 *
 * The generated user keystream for both threads is identical between the two
 * implementations:
 *
 * 1: Keystream(C_0, K_0, N)           1: Keystream(stack_C, stack_K, N)
 * 2: Keystream(C'', K', M)            2: Keystream(stack_C', stack_K', M)
 *
 * (stack_C == C_0; stack_K == K_0; stack_C' == C''; stack_K' == K'.)
 */
/*
 * Handle only "concurrency-enabled" Fortuna reads to simplify logic.
 * EdenOS keeps this mode only, and refuses an unseeded read here.
 *
 * Caller (random_fortuna_read) is responsible for zeroing out sensitive
 * buffers provided as parameters to this routine.
 */
static void
random_fortuna_read_concurrent(uint8_t *buf, size_t bytecount,
    uint8_t newkey[static RANDOM_KEYSIZE])
{
	struct randomdev_key key_copy;
	uint128_t counter_copy;
	size_t blockcount;
	boolean_t intr;

	/*
	 * Compute number of blocks required for the PRF request ('delta C').
	 * We will step the global counter 'C' by this number under lock, and
	 * then actually consume the counter values outside the lock.
	 *
	 * This ensures that contemporaneous but independent requests for
	 * randomness receive distinct 'C' values and thus independent PRF
	 * results.
	 */
	blockcount = howmany(bytecount, RANDOM_BLOCKSIZE);
	/*
	 * Need to account for the additional blocks generated by
	 * rekeying when updating the global fs_counter.
	 */
	blockcount += RANDOM_KEYS_PER_BLOCK *
	    (blockcount / RANDOM_FORTUNA_BLOCKS_PER_KEY);

	intr = fortuna_lock();
	if (!random_fortuna_seeded_internal())
		panic("corecrypto: kernel random generator read before it was seeded");

	/*
	 * Save the original counter and key values that will be used as the
	 * PRF for this particular consumer.
	 */
	memcpy(&counter_copy, &fortuna_state.fs_counter, sizeof(counter_copy));
	memcpy(&key_copy, &fortuna_state.fs_key, sizeof(key_copy));

	/*
	 * Step the counter as if we had generated 'bytecount' blocks for this
	 * consumer.  I.e., ensure that the next consumer gets an independent
	 * range of counter values once we drop the global lock.
	 */
	uint128_add64(&fortuna_state.fs_counter, blockcount);

	/*
	 * We still need to Rekey the global 'K' between independent calls;
	 * this is no different from conventional Fortuna.  Note that
	 * 'randomdev_keystream()' will step the fs_counter 'C' appropriately
	 * for the blocks needed for the 'newkey'.
	 *
	 * (This is part of PseudoRandomData() in FS&K, 9.4.4.)
	 */
	randomdev_keystream(&fortuna_state.fs_key, &fortuna_state.fs_counter,
	    newkey, RANDOM_KEYSIZE);
	randomdev_encrypt_init(&fortuna_state.fs_key, newkey);

	/*
	 * We have everything we need to generate a unique PRF for this
	 * consumer without touching global state.
	 */
	fortuna_unlock(intr);

	random_fortuna_genbytes(buf, bytecount, newkey, &counter_copy,
	    &key_copy);

	cc_clear(sizeof(counter_copy), &counter_copy);
	cc_clear(sizeof(key_copy), &key_copy);
}

/*-
 * FS&K - RandomData() (Part 2)
 */
void
random_fortuna_read(uint8_t *buf, size_t bytecount)
{
	uint8_t newkey[RANDOM_KEYSIZE];

	random_fortuna_read_concurrent(buf, bytecount, newkey);
	cc_clear(sizeof(newkey), newkey);
}

static bool
random_fortuna_seeded_internal(void)
{
	return (!uint128_is_zero(fortuna_state.fs_counter));
}

bool
random_fortuna_seeded(void)
{
	boolean_t intr;
	bool seeded;

	if (fortuna_state.fs_lock == NULL)
		return (false);
	intr = fortuna_lock();
	seeded = random_fortuna_seeded_internal();
	fortuna_unlock(intr);
	return (seeded);
}
