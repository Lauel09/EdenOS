/*
 * Copyright (c) 2016 Apple Inc. All rights reserved.
 *
 * @APPLE_OSREFERENCE_LICENSE_HEADER_START@
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. The rights granted to you under the License
 * may not be used to create, or enable the creation or redistribution of,
 * unlawful or unlicensed copies of an Apple operating system, or to
 * circumvent, violate, or enable the circumvention or violation of, any
 * terms of an Apple operating system software license agreement.
 *
 * Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * @APPLE_OSREFERENCE_LICENSE_HEADER_END@
 */

#include <mach/mach_types.h>
#include <kern/kern_types.h>
#include <kern/processor.h>
#include <kern/thread.h>
#include <kern/thread_group.h>
#include <kern/kalloc.h>
#include <kern/zalloc.h>
#include <kern/task.h>
#include <kern/machine.h>
#include <kern/coalition.h>
#include <sys/errno.h>
#include <kern/queue.h>
#include <kern/locks.h>
#include <kern/thread_group.h>
#include <kern/sched_clutch.h>


uint64_t
thread_group_get_id(struct thread_group *tg __unused)
{
	return 0;
}

#if CONFIG_SCHED_CLUTCH
#include <machine/atomic.h>

/* This tree has no thread-group implementation (opaque struct
 * thread_group, no per-thread clutch association, no caller of
 * sched_clutch_init_with_thread_group), yet sched_clutch.c calls
 * the external sched_clutch_for_thread() and dereferences the
 * result. Use one shared default clutch for every thread so the
 * clutch buckets degenerate to per-bucket run queues. Initialized
 * lazily exactly once; first touch is on the boot CPU before SMP
 * bring-up in practice, the atomic state covers a concurrent
 * first touch regardless. */
static struct sched_clutch ravyn_default_sched_clutch;
static uint32_t ravyn_default_sched_clutch_state; /* 0=uninit 1=init 2=ready */

sched_clutch_t
sched_clutch_for_thread(thread_t thread __unused)
{
	if (os_atomic_load(&ravyn_default_sched_clutch_state, acquire) != 2) {
		if (os_atomic_cmpxchg(&ravyn_default_sched_clutch_state, 0, 1, acq_rel)) {
			sched_clutch_init_with_thread_group(&ravyn_default_sched_clutch, NULL);
			os_atomic_store(&ravyn_default_sched_clutch_state, 2, release);
		} else {
			while (os_atomic_load(&ravyn_default_sched_clutch_state, acquire) != 2) {
				/* bounded: initializer only inits buckets */
			}
		}
	}
	return &ravyn_default_sched_clutch;
}
#endif /* CONFIG_SCHED_CLUTCH */

#if CONFIG_EMBEDDED
void
thread_group_join_io_storage(void)
{
}

void
sched_perfcontrol_thread_group_recommend(void *machine_data __unused, cluster_type_t new_recommendation __unused)
{
}
#endif /* CONFIG_EMBEDDED */

