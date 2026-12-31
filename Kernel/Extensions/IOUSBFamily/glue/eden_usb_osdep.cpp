/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * eden_usb_osdep.h on IOKit.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <kern/thread.h>
#include <kern/sched_prim.h>
#include <kern/thread_call.h>
#include <IOKit/IOMemoryDescriptor.h>

#pragma GCC visibility push(hidden)
#include "eden_usb_osdep.h"

struct eden_os_block {
	size_t size;
	size_t pad;
};

extern "C" void *
eden_os_alloc(size_t size)
{
	eden_os_block *b = (eden_os_block *)IOMalloc(sizeof(*b) + size);

	if (b == NULL)
		return NULL;
	bzero(b, sizeof(*b) + size);
	b->size = sizeof(*b) + size;
	return b + 1;
}

extern "C" void
eden_os_free(void *ptr)
{
	if (ptr == NULL)
		return;
	eden_os_block *b = (eden_os_block *)ptr - 1;
	IOFree(b, b->size);
}

extern "C" void *
eden_os_lock_alloc(void)
{
	return IOLockAlloc();
}

extern "C" void
eden_os_lock_free(void *lock)
{
	IOLockFree((IOLock *)lock);
}

extern "C" void
eden_os_lock(void *lock)
{
	IOLockLock((IOLock *)lock);
}

extern "C" void
eden_os_unlock(void *lock)
{
	IOLockUnlock((IOLock *)lock);
}

extern "C" int
eden_os_sleep(void *lock, void *event, uint32_t ms)
{
	if (ms == 0) {
		(void)IOLockSleep((IOLock *)lock, event, THREAD_UNINT);
		return 0;
	}
	AbsoluteTime deadline;

	clock_interval_to_deadline(ms, kMillisecondScale, &deadline);
	return IOLockSleepDeadline((IOLock *)lock, event, deadline,
	    THREAD_UNINT) == THREAD_TIMED_OUT;
}

/*
 * The event is the wait channel, so the lock a sleeper used is not needed to
 * wake it. Callers change the condition under that lock before waking.
 */
extern "C" void
eden_os_wakeup(void *lock, void *event, int one)
{
	(void)lock;
	thread_wakeup_prim((event_t)event, one != 0, THREAD_AWAKENED);
}

extern "C" void *
eden_os_thread_self(void)
{
	return current_thread();
}

struct eden_thread_start {
	void (*fn)(void *);
	void *arg;
};

static void
eden_thread_entry(void *arg, wait_result_t result)
{
	eden_thread_start start = *(eden_thread_start *)arg;

	(void)result;
	IOFree(arg, sizeof(eden_thread_start));
	start.fn(start.arg);
	eden_os_thread_exit();
}

extern "C" int
eden_os_thread_start(void (*fn)(void *), void *arg)
{
	eden_thread_start *start =
	    (eden_thread_start *)IOMalloc(sizeof(*start));
	thread_t thread;

	if (start == NULL)
		return 1;
	start->fn = fn;
	start->arg = arg;
	if (kernel_thread_start(eden_thread_entry, start, &thread) !=
	    KERN_SUCCESS) {
		IOFree(start, sizeof(*start));
		return 1;
	}
	thread_deallocate(thread);
	return 0;
}

extern "C" void
eden_os_thread_exit(void)
{
	(void)thread_terminate(current_thread());
}

struct eden_timer {
	thread_call_t call;
	void (*fn)(void *);
	void *arg;
};

static void
eden_timer_fire(thread_call_param_t p0, thread_call_param_t p1)
{
	eden_timer *t = (eden_timer *)p0;

	(void)p1;
	t->fn(t->arg);
}

/*
 * A "once" thread call never runs twice at the same time and can be cancelled
 * with a wait, which callout_drain() relies on.
 */
extern "C" void *
eden_os_timer_alloc(void (*fn)(void *), void *arg)
{
	eden_timer *t = (eden_timer *)IOMalloc(sizeof(*t));

	if (t == NULL)
		return NULL;
	t->fn = fn;
	t->arg = arg;
	t->call = thread_call_allocate_with_options(eden_timer_fire, t,
	    THREAD_CALL_PRIORITY_KERNEL, THREAD_CALL_OPTIONS_ONCE);
	if (t->call == NULL) {
		IOFree(t, sizeof(*t));
		return NULL;
	}
	return t;
}

extern "C" void
eden_os_timer_arm(void *timer, uint32_t ms)
{
	eden_timer *t = (eden_timer *)timer;
	uint64_t deadline;

	clock_interval_to_deadline(ms, kMillisecondScale, &deadline);
	(void)thread_call_enter_delayed(t->call, deadline);
}

extern "C" int
eden_os_timer_cancel(void *timer)
{
	return thread_call_cancel(((eden_timer *)timer)->call);
}

extern "C" void
eden_os_timer_free(void *timer)
{
	eden_timer *t = (eden_timer *)timer;

	(void)thread_call_cancel_wait(t->call);
	(void)thread_call_free(t->call);
	IOFree(t, sizeof(*t));
}

extern "C" void
eden_os_delay_us(uint32_t us)
{
	IODelay(us);
}

extern "C" void
eden_os_sleep_ms(uint32_t ms)
{
	IOSleep(ms);
}

extern "C" uint64_t
eden_os_uptime_ms(void)
{
	uint64_t now, ns;

	clock_get_uptime(&now);
	absolutetime_to_nanoseconds(now, &ns);
	return ns / 1000000ULL;
}

extern "C" void
eden_os_log(const char *fmt, va_list ap)
{
	IOLogv(fmt, ap);
}

extern "C" int
eden_os_vsnprintf(char *buf, size_t len, const char *fmt, va_list ap)
{
	return vsnprintf(buf, len, fmt, ap);
}

extern "C" void *
eden_os_dma_alloc(size_t size, size_t align, uint64_t highaddr, void **handle)
{
	/*
	 * Contiguous, below "highaddr". PCI DMA is coherent, so the memory
	 * stays cacheable: the USB code copies to it with unaligned accesses.
	 */
	mach_vm_address_t mask = highaddr & ~((mach_vm_address_t)align - 1);
	IOBufferMemoryDescriptor *md =
	    IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
	    kIODirectionInOut | kIOMemoryPhysicallyContiguous, size, mask);

	if (md == NULL)
		return NULL;
	if (md->prepare() != kIOReturnSuccess) {
		md->release();
		return NULL;
	}
	void *va = md->getBytesNoCopy();
	bzero(va, size);
	*handle = md;
	return va;
}

extern "C" void
eden_os_dma_free(void *handle)
{
	IOBufferMemoryDescriptor *md = (IOBufferMemoryDescriptor *)handle;

	md->complete();
	md->release();
}

extern "C" uint64_t
eden_os_phys(const void *vaddr, size_t len, size_t *run)
{
	IOMemoryDescriptor *md = IOMemoryDescriptor::withAddress(
	    (void *)(uintptr_t)vaddr, len, kIODirectionNone);
	IOByteCount segment = 0;
	uint64_t pa = 0;

	*run = 0;
	if (md == NULL)
		return 0;
	pa = md->getPhysicalSegment(0, &segment, kIOMemoryMapperNone);
	md->release();
	*run = segment;
	return pa;
}

extern "C" void
eden_os_dma_sync(void)
{
	/* Orders accesses to coherent DMA memory against device registers. */
#if defined(__arm64__)
	__asm__ volatile("dsb sy" ::: "memory");
#else
	__asm__ volatile("mfence" ::: "memory");
#endif
}
