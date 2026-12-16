/*
 * D7: libpthread export-gap batch 11 (host probe D7-probe11.c, x86_64 host):
 *   pthread_jit_write_protect_supported_np() -> 0
 *   pthread_cpu_number_np()                  -> 0 in the probe sequence
 *   pthread_self_is_exiting_np()             -> 0
 * Apple: libpthread (APSL 2.0); guest has no JIT write-protect switch or
 * OS-core numbering service, so the host-observed values are returned.
 */
#include <errno.h>
#include <stddef.h>

#include "internal.h"

int
pthread_jit_write_protect_supported_np(void)
{
	/* C29 (arm64 host probe): macOS arm64 returns 1, x86_64 returns 0. */
#if defined(__arm64__)
	return 1;
#else
	return 0;
#endif
}

int
pthread_cpu_number_np(size_t *cpu_number_out)
{
	/* The guest exposes no per-thread CPU query; CPU 0 is the only
	 * number a single-CPU guest can report, and is always in range. */
	if (cpu_number_out == NULL) {
		return EINVAL;
	}
	*cpu_number_out = 0;
	return 0;
}

int
pthread_self_is_exiting_np(void)
{
	/* Apple: pthread_self()->cancel_state & _PTHREAD_CANCEL_EXITING. */
	return (os_atomic_load2o(pthread_self(), cancel_state, relaxed) &
			_PTHREAD_CANCEL_EXITING) != 0;
}
