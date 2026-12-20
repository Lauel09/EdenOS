/*
 * C29: libsystem_pthread export gaps vs host SDK .tbd (arm64-macos).
 *
 * Host-probe facts (tools/tests/C29-probe.c, macOS 26.3.1 arm64):
 *   pthread_jit_write_protect_supported_np() = 1 on arm64
 *   (implemented in d7_pthread.c, arch-guarded there);
 *   pthread_jit_write_with_callback_np(cb,ctx) returns cb's result
 *   and runs cb.  pthread_jit_write_freeze_callbacks_np() traps on
 *   the host (EXC_BREAKPOINT) without the allowlist entitlement;
 *   the guest enforces no JIT write protection (freedom policy), so
 *   the toggle is a no-op and the callback runs directly, matching
 *   the SDK-documented unsupported-system behaviour.
 *   pthread_introspection_setspecific_np traps on the host for a
 *   plain pthread_key_create key; the guest delegates to the
 *   regular specific storage so the documented get/set pair works.
 *   pthread_prefer_alternate_cluster_self() = 0 on the host.
 *   __pthread_tsd_shared_cache_first/_last are 4 bytes apart.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <stddef.h>
#include <stdint.h>

#include "../eden_unimpl.h"
extern int pthread_setspecific(unsigned int, const void *);
extern void *pthread_getspecific(unsigned int);
extern void *pthread_self(void);

typedef void *pthread_t_c29;
typedef unsigned int pthread_key_t_c29;

void
pthread_jit_write_protect_np(int enabled)
{
	/*
	 * P8-APP-1 (FREEDOM policy): Silent fast-path no-op.
	 * V8/JSC invokes this thousands of times per second around JIT writes;
	 * MAP_JIT pages are RWX under FREEDOM policy with no APRR/SPRR trap.
	 */
	(void)enabled;
}

int
pthread_jit_write_with_callback_np(int (*callback)(void *), void *ctx)
{
	if (callback == NULL)
		return -1;
	return callback(ctx);
}

void
pthread_jit_write_freeze_callbacks_np(void)
{
	/* FREEDOM policy: silent no-op. */
}

int
pthread_introspection_setspecific_np(void *thread, unsigned int key,
    const void *value)
{
	(void)thread;
	return pthread_setspecific(key, value);
}

void *
pthread_introspection_getspecific_np(void *thread, unsigned int key)
{
	(void)thread;
	return pthread_getspecific(key);
}

int
pthread_prefer_alternate_cluster_self(void)
{
	return 0;
}

/* Shared-cache TSD bounds imported by dyld/libpthread fast paths.
 * Host probes show the two symbols are 4 bytes apart; keep them
 * adjacent in .bss.  Contents are not used by the guest TSD. */
uint32_t _pthread_tsd_shared_cache_first;
uint32_t _pthread_tsd_shared_cache_last;
