/*
 * C55: libsystem_c export gaps vs the host arm64 SDK .tbd / dyld cache.
 *
 * Host-probed facts (macOS 26.3.1 arm64, out/C55/semprobe):
 *   _os_debug_log_redirect_func("msg") returns false: no redirect is
 *   installed by default (os/debug_private.h documents the hook).
 *   thread_stack_async_pcs(buf, 8, &nb) returns 0 and fills nb frames.
 *   _libc_fork_prepare() followed by _libc_fork_parent() returns normally.
 *
 * INFO_NEEDED (no SDK header, host probe cannot establish the contract):
 *   _collate_lookup (host symbol is not callable as __collate_lookup is),
 *   __xlocale_C_collate, _os_debug_log_error_offset,
 *   libc_set_introspection_hooks, open_with_subsystem, stat_with_subsystem,
 *   _subsystem_init, strtoencf16/32/64/64x.  See Docs/compat/C55.md.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <stdbool.h>
#include <stdint.h>

extern void __environ_lock(void);
extern void __environ_unlock(void);
extern void thread_stack_pcs(uintptr_t *buffer, unsigned max, unsigned *nb);

bool
_os_debug_log_redirect_func(const char *msg)
{
	(void)msg;
	return false;
}

/* Functionally walks the caller's frames like the host entry point; not
 * strictly async-signal-safe because the shared walker reads pthread stack
 * bounds. */
int
thread_stack_async_pcs(uintptr_t *buffer, unsigned max, unsigned *nb)
{
	thread_stack_pcs(buffer, max, nb);
	return 0;
}

/* Paired with _libc_fork_child(), which reinitialises the environ lock. */
void
_libc_fork_prepare(void)
{
	__environ_lock();
}

void
_libc_fork_parent(void)
{
	__environ_unlock();
}
