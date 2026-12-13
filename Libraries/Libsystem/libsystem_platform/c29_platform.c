/*
 * C29: libsystem_platform export gaps vs host SDK .tbd (arm64-macos).
 *
 * Host-probe facts (tools/tests/C29-probe.c, macOS 26.3.1 arm64):
 *   os_sync_wait_on_address returns 0 when the value already differs,
 *   -1/ETIMEDOUT on timeout, EINVAL for size not in {1,2,4,8} or an
 *   unknown clockid; wake_by_address_any returns 0 when a waiter was
 *   woken and -1/ENOENT with no waiters.  Implemented over the
 *   existing __ulock_wait/__ulock_wake syscalls (515/516), the same
 *   mechanism os/lock.c uses; SYS_ulock_wait2 (544) is absent from
 *   the Eden kernel.
 *   __simple_snprintf/snprintf semantics via the _simple_* builders.
 *   __OSSpinLockLockSlow acquires after the holder unlocks.
 *   __sme_mem* behave as the generic mem* functions.
 *   os_unfair_lock_lock_no_tsd/unlock pair traps on the host
 *   (client crash) in simple usage; the guest pair delegates to the
 *   working _4libpthread variants.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct os_unfair_lock_s {
	uint32_t _os_unfair_lock_opaque;
};
typedef struct os_unfair_lock_s os_unfair_lock, *os_unfair_lock_t;

extern int __ulock_wait(uint32_t, void *, uint64_t, uint32_t);
extern int __ulock_wake(uint32_t, void *, uint64_t);
extern uint64_t mach_absolute_time(void);
struct c29_timebase_info {
	uint32_t numer;
	uint32_t denom;
};
extern int mach_timebase_info(struct c29_timebase_info *);
extern void os_unfair_lock_lock_with_options(os_unfair_lock_t, uint32_t);
extern bool os_unfair_lock_trylock(os_unfair_lock_t);
extern void os_unfair_lock_unlock(os_unfair_lock_t);
extern void os_unfair_lock_lock_no_tsd_4libpthread(os_unfair_lock_t);
extern void os_unfair_lock_unlock_no_tsd_4libpthread(os_unfair_lock_t);
extern void OSSpinLockLock(volatile int *);
extern void *_simple_salloc(void);
extern int _simple_vsprintf(void *, const char *, va_list);
extern char *_simple_string(void *);
extern void _simple_sfree(void *);

/* mach/ulock.h operation codes (Kernel/xnu/bsd/sys/ulock.h). */
#define C29_UL_COMPARE_AND_WAIT 1
#define C29_UL_UNFAIR_LOCK 2
#define C29_UL_COMPARE_AND_WAIT_SHARED 3
#define C29_UL_COMPARE_AND_WAIT64 5
#define C29_UL_COMPARE_AND_WAIT64_SHARED 6
#define C29_ULF_WAKE_ALL 0x00000100
#define C29_ULF_NO_ERRNO 0x01000000
#define C29_OS_CLOCK_MACH_ABSOLUTE_TIME 32

static uint32_t
c29_sync_op(size_t size, uint32_t shared)
{
	if (size == 8)
		return shared ? C29_UL_COMPARE_AND_WAIT64_SHARED
		              : C29_UL_COMPARE_AND_WAIT64;
	return shared ? C29_UL_COMPARE_AND_WAIT_SHARED
	              : C29_UL_COMPARE_AND_WAIT;
}

static int
c29_sync_validate(const void *addr, size_t size, uint32_t flags)
{
	if (addr == NULL || (size != 4 && size != 8))
		return 0;
	if (((uintptr_t)addr & (size - 1)) != 0)
		return 0;
	if ((flags & ~1u) != 0)
		return 0;
	return 1;
}

static int
c29_sync_wait(void *addr, uint64_t value, size_t size, uint32_t flags,
    uint32_t timeout_us)
{
	int ret;

	if (!c29_sync_validate(addr, size, flags)) {
		errno = EINVAL;
		return -1;
	}
	ret = __ulock_wait(c29_sync_op(size, flags & 1) | C29_ULF_NO_ERRNO,
	    addr, value, timeout_us);
	if (ret < 0) {
		errno = -ret;
		return -1;
	}
	return ret;
}

static uint32_t
c29_abs_to_timeout_us(uint32_t clockid, uint64_t deadline_ns_or_abs,
    int is_deadline)
{
	struct c29_timebase_info tbi;
	uint64_t now, delta;

	(void)clockid;
	tbi.numer = 1;
	tbi.denom = 1;
	(void)mach_timebase_info(&tbi);
	if (is_deadline) {
		now = mach_absolute_time();
		if (deadline_ns_or_abs <= now)
			return 0;
		delta = deadline_ns_or_abs - now;
	} else {
		delta = deadline_ns_or_abs;
	}
	/* mach ticks -> ns -> us (timeout input is already ns). */
	if (is_deadline && tbi.denom != 0 && tbi.numer != tbi.denom) {
		uint64_t q = delta / tbi.denom;
		uint64_t r = delta % tbi.denom;
		if (tbi.numer != 0 && q > UINT64_MAX / tbi.numer)
			return 0xffffffffu;
		uint64_t hi = q * tbi.numer;
		uint64_t lo = (r * tbi.numer) / tbi.denom;
		delta = (hi > UINT64_MAX - lo) ? UINT64_MAX : hi + lo;
	}
	if (delta > 0xffffffffULL * 1000ULL)
		return 0xffffffffu;
	if (is_deadline && delta > 0 && delta < 1000)
		return 1;
	return (uint32_t)(delta / 1000);
}

int
os_sync_wait_on_address(void *addr, uint64_t value, size_t size,
    uint32_t flags)
{
	return c29_sync_wait(addr, value, size, flags, 0);
}

static int
c29_sync_matches(const void *addr, uint64_t value, size_t size)
{
	if (size == 8) {
		uint64_t cur64;
		memcpy(&cur64, addr, 8);
		return cur64 == value;
	} else {
		uint32_t cur32;
		memcpy(&cur32, addr, 4);
		return cur32 == (uint32_t)value;
	}
}

int
os_sync_wait_on_address_with_timeout(void *addr, uint64_t value,
    size_t size, uint32_t flags, uint32_t clockid, uint64_t timeout_ns)
{
	uint32_t timeout_us;

	if (!c29_sync_validate(addr, size, flags)) {
		errno = EINVAL;
		return -1;
	}
	if (clockid != C29_OS_CLOCK_MACH_ABSOLUTE_TIME) {
		errno = EINVAL;
		return -1;
	}
	/* timeout 0 in ulock means wait forever; a 0ns timeout request
	 * over a matching value times out immediately on the host. */
	if (timeout_ns == 0) {
		if (c29_sync_matches(addr, value, size)) {
			errno = ETIMEDOUT;
			return -1;
		}
		return 0;
	}
	timeout_us = c29_abs_to_timeout_us(clockid, timeout_ns, 0);
	if (timeout_us == 0)
		timeout_us = 1;
	return c29_sync_wait(addr, value, size, flags, timeout_us);
}

static int
c29_sync_timed_out_now(void *addr, uint64_t value, size_t size)
{
	if (c29_sync_matches(addr, value, size)) {
		errno = ETIMEDOUT;
		return -1;
	}
	return 0;
}

int
os_sync_wait_on_address_with_deadline(void *addr, uint64_t value,
    size_t size, uint32_t flags, uint32_t clockid, uint64_t deadline)
{
	uint32_t timeout_us;

	if (!c29_sync_validate(addr, size, flags)) {
		errno = EINVAL;
		return -1;
	}
	if (clockid != C29_OS_CLOCK_MACH_ABSOLUTE_TIME) {
		errno = EINVAL;
		return -1;
	}
	timeout_us = c29_abs_to_timeout_us(clockid, deadline, 1);
	if (timeout_us == 0)
		return c29_sync_timed_out_now(addr, value, size);
	return c29_sync_wait(addr, value, size, flags, timeout_us);
}

static int
c29_sync_wake(void *addr, size_t size, uint32_t flags, int wake_all)
{
	int ret;

	if (!c29_sync_validate(addr, size, flags)) {
		errno = EINVAL;
		return -1;
	}
	ret = __ulock_wake(c29_sync_op(size, flags & 1) | C29_ULF_NO_ERRNO |
	        (wake_all ? C29_ULF_WAKE_ALL : 0),
	    addr, 0);
	if (ret < 0) {
		errno = -ret;
		return -1;
	}
	return 0;
}

int
os_sync_wake_by_address_any(void *addr, size_t size, uint32_t flags)
{
	return c29_sync_wake(addr, size, flags, 0);
}

int
os_sync_wake_by_address_all(void *addr, size_t size, uint32_t flags)
{
	return c29_sync_wake(addr, size, flags, 1);
}

void
os_unfair_lock_lock_with_flags(os_unfair_lock_t lock, uint32_t flags)
{
	/* OS_UNFAIR_LOCK_FLAG_ADAPTIVE_SPIN (0x40000) is the same bit
	 * as ULF_WAIT_ADAPTIVE_SPIN used by lock_with_options. */
	os_unfair_lock_lock_with_options(lock, flags & 0x40000u);
}

bool
os_unfair_lock_trylock_with_options(os_unfair_lock_t lock, uint32_t options)
{
	(void)options;
	return os_unfair_lock_trylock(lock);
}

void
os_unfair_lock_lock_no_tsd(os_unfair_lock_t lock)
{
	os_unfair_lock_lock_no_tsd_4libpthread(lock);
}

void
os_unfair_lock_unlock_no_tsd(os_unfair_lock_t lock)
{
	os_unfair_lock_unlock_no_tsd_4libpthread(lock);
}

void *__sme_memcpy(void *dst, const void *src, size_t n);
void *__sme_memset(void *dst, int c, size_t n);
void *__sme_memmove(void *dst, const void *src, size_t n);
void *__sme_memchr(const void *src, int c, size_t n);

void *
__sme_memcpy(void *dst, const void *src, size_t n)
{
	return memcpy(dst, src, n);
}

void *
__sme_memset(void *dst, int c, size_t n)
{
	return memset(dst, c, n);
}

void *
__sme_memmove(void *dst, const void *src, size_t n)
{
	return memmove(dst, src, n);
}

void *
__sme_memchr(const void *src, int c, size_t n)
{
	return memchr(src, c, n);
}

int
_simple_vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
	void *b = _simple_salloc();
	char *result;
	size_t len, copy;

	if (b == NULL)
		return -1;
	if (_simple_vsprintf(b, fmt, ap) != 0) {
		_simple_sfree(b);
		return -1;
	}
	result = _simple_string(b);
	if (result == NULL)
		result = "";
	len = strlen(result);
	if (buf != NULL && size > 0) {
		copy = len < size - 1 ? len : size - 1;
		memcpy(buf, result, copy);
		buf[copy] = '\0';
	}
	_simple_sfree(b);
	return (int)len;
}

int
_simple_snprintf(char *buf, size_t size, const char *fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = _simple_vsnprintf(buf, size, fmt, ap);
	va_end(ap);
	return ret;
}
