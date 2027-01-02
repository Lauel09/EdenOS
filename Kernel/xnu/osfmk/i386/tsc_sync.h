/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */
/*
 * TSC agreement between a starting processor and the one starting it.
 */
#ifndef _I386_TSC_SYNC_H_
#define _I386_TSC_SYNC_H_

#include <stdint.h>
#include <mach/boolean.h>

/* What the starting processor found, for printing after the rendezvous. */
struct tsc_sync_result {
	boolean_t       measured;       /* the processors talked */
	boolean_t       completed;      /* nothing timed out */
	boolean_t       corrected;
	boolean_t       disagrees;      /* still, after any correction */
	int64_t         first_offset;
	int64_t         final_offset;
	uint64_t        error;
};

/* Announce that cpu is about to be started and must answer. */
extern void tsc_sync_prepare(int cpu);
/* Forget the announcement. */
extern void tsc_sync_finish(void);
/* Starting processor, interrupts disabled; bounded. */
extern void tsc_sync_starter(uint64_t margin, struct tsc_sync_result *result);
/* Started processor, interrupts disabled; bounded, no-op if not announced. */
extern void tsc_sync_target(void);

/* rtclock.c */
extern void rtc_keep_time_monotonic(void);

#endif /* _I386_TSC_SYNC_H_ */
