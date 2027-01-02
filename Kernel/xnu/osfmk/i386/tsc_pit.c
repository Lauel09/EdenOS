/*-
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Copyright (c) 1990 The Regents of the University of California.
 * Copyright (c) 2010 Alexander Motin <mav@FreeBSD.org>
 * All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * William Jolitz and Don Ahn.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */
/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 1998-2003 Poul-Henning Kamp
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * TSC frequency measured against counter 0 of the 8254 PIT.
 *
 * Adapted from FreeBSD sys/x86/isa/clock.c (getit, i8254_delay,
 * set_i8254_freq) and sys/x86/x86/tsc.c (tsc_freq_tc), commit
 * a2ed92a9b1aa97bf2b4f5c926096952f79041ae0, whose notices are above.
 * Changed for XNU: the counter is programmed here, the wait is bounded, and
 * the time stamps bracket whole counter ticks.
 */

#include <architecture/i386/pio.h>
#include <i386/proc_reg.h>
#include <i386/tsc.h>

#define TIMER_CNTR0             0x40
#define TIMER_MODE              0x43
#define TIMER_SEL0              0x00
#define TIMER_LATCH             0x00
#define TIMER_RATEGEN           0x04
#define TIMER_16BIT             0x30
#define TIMER_FREQ              1193182U
#define TIMER_PERIOD            0x10000

/* Measure for 50 ms. */
#define PIT_MEASURE_TICKS       (TIMER_FREQ / 20)
/* Reads without the counter moving after which it is not there. */
#define PIT_STUCK_READS         100000U
/* More TSC ticks than 50 ms takes on any processor: give up. */
#define PIT_TSC_BOUND           (2000000000ULL)

static uint32_t
pit_getit(void)
{
	uint32_t high, low;

	/* Select timer0 and latch counter value. */
	outb(TIMER_MODE, TIMER_SEL0 | TIMER_LATCH);

	low = inb(TIMER_CNTR0);
	high = inb(TIMER_CNTR0);

	return (high << 8) | low;
}

/*
 * Read until the counter changes. Returns the ticks counted down since
 * *prev, or zero if it never moves.
 */
static uint32_t
pit_next_tick(uint32_t *prev)
{
	uint32_t delta, tick, reads;

	for (reads = 0; reads < PIT_STUCK_READS; reads++) {
		tick = pit_getit();
		if (tick != *prev) {
			delta = (*prev - tick) & (TIMER_PERIOD - 1);
			*prev = tick;
			return delta;
		}
	}
	return 0;
}

/*
 * Returns the TSC frequency in Hz, or zero if the PIT is absent or stopped.
 * Called with interrupts disabled.
 */
uint64_t
tsc_pit_frequency(void)
{
	uint64_t tsc1, tsc2;
	uint32_t delta, prev;
	uint32_t ticks = 0;

	outb(TIMER_MODE, TIMER_SEL0 | TIMER_RATEGEN | TIMER_16BIT);
	outb(TIMER_CNTR0, 0);
	outb(TIMER_CNTR0, 0);

	/* Start on a tick boundary. */
	prev = pit_getit();
	if (pit_next_tick(&prev) == 0) {
		return 0;
	}
	tsc1 = rdtsc64();
	do {
		delta = pit_next_tick(&prev);
		if (delta == 0) {
			return 0;
		}
		ticks += delta;
		tsc2 = rdtsc64();
		if (tsc2 - tsc1 > PIT_TSC_BOUND) {
			return 0;
		}
	} while (ticks < PIT_MEASURE_TICKS);

	return (tsc2 - tsc1) * TIMER_FREQ / ticks;
}
