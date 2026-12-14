/* SPDX-License-Identifier: MPL-2.0 */
// C63: libsystem_malloc residual exports. Host probes
// (tools/tests/C63-probe.c goldens): xzm_type_choose_ptr_bucket_4test
// returns 0 for all probed (zone,size); __malloc_late_init forwards to
// the existing stack-logging early-finish path. INFO_NEEDED items are
// logged once via stderr (see Docs/compat/C63.md).
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc/malloc.h>
#include "malloc_implementation.h"

extern void __stack_logging_early_finished(const struct _malloc_functions *);

void
__malloc_late_init(const struct _malloc_functions *funcs)
{
	if (funcs)
		__stack_logging_early_finished(funcs);
}

int
xzm_type_choose_ptr_bucket_4test(malloc_zone_t *zone __attribute__((unused)),
    size_t size __attribute__((unused)))
{
	// Host-probed: 0 for sizes 0..16MiB on the default zone.
	return 0;
}

#define UNIMPL64(sym) do { static int done; \
	if (!done) { done = 1; fprintf(stderr, \
	    "[EDEN-UNIMPL] pid=%d libsystem_malloc::%s\n", (int)getpid(), sym); } } while (0)

// INFO_NEEDED: xzm_ptr_lookup_4test signature unconfirmed (host
// returns NULL/0 with outs untouched for every shape tried).
void *
xzm_ptr_lookup_4test(void *ptr __attribute__((unused)))
{
	UNIMPL64("xzm_ptr_lookup_4test");
	return NULL;
}

// INFO_NEEDED: xzm zone introspect ABI unconfirmed (host faults for
// (zone,int) shapes). No-op return 0, logged once.
int
xzm_malloc_zone_introspect(malloc_zone_t *zone __attribute__((unused)),
    void *arg __attribute__((unused)))
{
	UNIMPL64("xzm_malloc_zone_introspect");
	return 0;
}

// INFO_NEEDED: corpse report extraction ABI unconfirmed (host faults
// for NULL shapes). Logged once, returns 0.
int
pgm_extract_report_from_corpse(void *a __attribute__((unused)),
    size_t b __attribute__((unused)), void *c __attribute__((unused)))
{
	UNIMPL64("pgm_extract_report_from_corpse");
	return 0;
}

// INFO_NEEDED: sanitizer diagnose ABI unconfirmed (host traps SIGILL
// for NULL shapes). Logged once, returns 0.
int
sanitizer_diagnose_fault_from_crash_reporter(void *a __attribute__((unused)),
    void *b __attribute__((unused)), void *c __attribute__((unused)))
{
	UNIMPL64("sanitizer_diagnose_fault_from_crash_reporter");
	return 0;
}
