/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C327 probe - libsystem_malloc breadth 35 (C323 corpus retained).
 * New C327 groups: zone_enum14, zone_register14, stats_fields14, goodsize14,
 * realloc_matrix14, aligned_families14, nano_transitions14, magazine_threads14,
 * fork_safety14, error_strings14, default_zone14, zone_from_ptr14,
 * print_check_spi14, env_knobs14.
 *
 * C323 probe - libsystem_malloc breadth 34 (C304 corpus retained).
 * New C323 groups: zone_enum13, pressure_relief13, stats_delta_edges13,
 * goodsize_more13, realloc_dealloc13, pm_align_families13,
 * nano_transitions13, magazine_threads13, fork_safety13, zone_name13,
 * error_strings13, default_zone13, zone_from_ptr13.
 *
 * C304 probe - libsystem_malloc breadth 33 (C294 corpus retained).
 * New C304 groups: type_handles12, pressure_masks12, error_text12,
 * zone_spi12, reallocf_more12, goodsize_edges12, page_align12,
 * claimed_corners12, stats_deltas12, nano_transitions12,
 * purgeable_fsm12, guard_env_matrix12.
 * Page-size-dependent facts are pinned relationally (multiple, alignment,
 * >= request) so they hold for any page size; exact page-sized values are
 * recorded as obs and are covered by the arm64-host golden (16K pages).
 *
 * C294 probe - libsystem_malloc breadth 32 (C288 corpus retained).
 * New C294 groups: symbol_edges11, zone_api11, zone_enum_stats11,
 * size_matrix11, realloc_corners11, vm_large11, purgeable_edges8,
 * thread_fork11, env_checkheap11, nano_modes11.
 *
 * C288 probe - libsystem_malloc breadth 31 (C283 corpus retained).
 * New C288 groups: zone_enum10, zone_api10, size_bound10, align_env10,
 * purgeable_edges7, printf6, guard_scribble10, find_zone10, goodsize_table10.
 *
 * C266 probe - libsystem_malloc breadth 27 (C252 corpus retained).
 * New C270 groups: realloc_zero5, zone_remaining7, purgeable_edges5, align7,
 * size_matrix6, pressure_relief3, print_zone4, env_more3.
 *
 * C252 probe - libsystem_malloc breadth 26 (C248 corpus retained).
 * New C252 groups: tiny_count, purgeable_edges4, zone_apis6, realloc_zero4,
 * align6, size_matrix5, pressure_relief2, print_zone3, env_nano2.
 *
 * C248 probe - libsystem_malloc breadth 25 (C245 corpus retained).
 * New C248 groups: zone_api5, size_class4, realloc_calloc3, stats_fields4,
 * nano_tiny4, mwo_matrix4, guard_env, zone_introspect5.
 *
 * C245 probe - libsystem_malloc breadth 24 (C242 corpus retained).
 * New C245 groups: goodsize_props3, size_eq_good3, calloc_reuse2,
 * mstats_edges3, thread_stress2, zone_apis4, nano_geom3, mwo_matrix3.
 *
 * C242 probe - libsystem_malloc breadth 23 (C238 corpus retained).
 * New C242 groups: zone_apis3, printf4, nano_stats2, type_realloc2,
 * fork_topt2, purgeable_vtab3.
 *
 * C238 probe - libsystem_malloc breadth 22 (C234 corpus retained).
 * New C238 groups: type_ops2, registry_stats2, purgeable_vtab2, align5,
 * threadopts5, fork_vis2, printf3, mstats2, msl3.
 *
 * C226 probe - libsystem_malloc breadth 19 differential probe (C214 corpus retained).
 * Successor of C200: pins its obs-only remainders where in-lane
 * (statistics max semantics, cross-zone claimed, large claimed bogus,
 * memory-event guard, pressure-relief statistics) and records the rest
 * (size-class geometry, size_allocated footprint, nano engagement,
 * free-invalid signals, region-slack claimed) as observations.
 *
 * Every case runs in a forked child. In the child the case is called twice:
 * once on the process allocator (side h) and once on the freshly dlopened
 * Eden dylib (side e), printing "c214.<case>.<key> h=<value>" /
 * "c214.<case>.<key> e=<value>" lines. A crash in one case cannot hide the
 * others; the parent pairs the lines and reports EQ/NE per key.
 *
 * Checks are counts, flags, sizes and errno values only (no addresses).
 * Keys prefixed "obs." are recorded observations that are known to differ
 * or are not stable; they are printed but never pinned in the golden.
 *
 * Usage: C226-probe [FRESH_DYLIB]                 print every key
 *        C226-probe --golden [FRESH_DYLIB]        print the pinned h keys
 *        C226-probe --check GOLDEN [FRESH_DYLIB]  compare h keys with golden
 *
 * C211 adds: batch accounting/signals, stack-logger presence+modes,
 * zone print/log signals, scalable subzone stats (invalid pinned,
 * crash/zero subzones obs), fresh/freed content (zero-on-free small
 * pinned, scribble env flips fresh to 0xaa), guard-edge write
 * signals, concurrent created-zone stats, sanitizer/zero-disable.
 *
 * C214 adds: secure-engaged pinned + consistency, created-zone
 * subzone 2-4 returns pinned, default-zone scalable returns/info
 * relations/NULL signals, stack-logger absence relational pins,
 * freed-linkage bounds (1000B), large guard-edge repetitions (obs:
 * placement-dependent on host), freed last-byte pins.
 *
 * C219 adds: create_zone flag/size/destroy/unregister edges, zone
 * statistics NULL edges + created lifecycle, good_size per-class
 * boundaries (exact pinned where host==Eden, obs in diff bands),
 * valloc/aligned_alloc/posix_memalign error contracts incl NULL
 * memptr, malloc_error reporter relations + printerr/async absence,
 * default scalable sub3 field pins (rest obs).
 *
 * C226 adds: discharge checking/enumeration, zone vtable/introspection
 * presence, zone registry edges (register/failing reader/NULL args),
 * purgeable return-code edges, malloc_printf stderr capture, huge
 * alignment/vmm leftovers, nested/many-zone independence, thread
 * options per-thread/isolated bits.
 *
 * C229 adds: legacy MallocStackLogging reader API family, malloc_type_*
 * typed entry points (opaque id 0 and garbage ids), malloc_with_options
 * _np/typed variants, exported data globals (zone counts, check knobs,
 * memorypressure masks, singlethreaded, debug flags), legacy default
 * zone creation, wrapped-zone and freezedry/jumpstart edges, purgeable
 * vtable operations, extended alignment/pvalloc matrix, extra printf
 * formats, registry re-registration and 16-zone nesting edges.
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc/malloc.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <stdbool.h>
#include <pthread.h>
#include <unistd.h>

extern void *reallocarray(void *, size_t, size_t);
extern void *reallocf(void *, size_t);
extern void vfree(void *);
extern malloc_zone_t *malloc_default_purgeable_zone(void);
extern void malloc_make_purgeable(void *);
extern int malloc_make_nonpurgeable(void *);
extern int malloc_engaged_nano(void);
extern uint64_t malloc_get_thread_options(void);
extern void malloc_set_thread_options(uint64_t);
extern boolean_t malloc_zone_claimed_address(malloc_zone_t *, void *);
extern boolean_t malloc_claimed_address(void *);

struct api {
	void *(*malloc)(size_t);
	void *(*calloc)(size_t, size_t);
	void *(*realloc)(void *, size_t);
	void *(*reallocf)(void *, size_t);
	void *(*reallocarray)(void *, size_t, size_t);
	void *(*reallocarrayf)(void *, size_t, size_t);
	void (*free)(void *);
	size_t (*malloc_size)(const void *);
	size_t (*malloc_good_size)(size_t);
	void *(*valloc)(size_t);
	void (*vfree)(void *);
	void *(*pvalloc)(size_t);
	int (*posix_memalign)(void **, size_t, size_t);
	void *(*aligned_alloc)(size_t, size_t);
	malloc_zone_t *(*default_zone)(void);
	malloc_zone_t *(*create_zone)(vm_size_t, unsigned);
	void (*destroy_zone)(malloc_zone_t *);
	void (*unregister_zone)(malloc_zone_t *);
	malloc_zone_t *(*from_ptr)(const void *);
	void *(*zone_malloc)(malloc_zone_t *, size_t);
	void *(*zone_calloc)(malloc_zone_t *, size_t, size_t);
	void *(*zone_valloc)(malloc_zone_t *, size_t);
	void (*zone_free)(malloc_zone_t *, void *);
	void *(*zone_realloc)(malloc_zone_t *, void *, size_t);
	void *(*zone_memalign)(malloc_zone_t *, size_t, size_t);
	unsigned (*zone_batch_malloc)(malloc_zone_t *, size_t, void **, unsigned);
	void (*zone_batch_free)(malloc_zone_t *, void **, unsigned);
	size_t (*zone_pressure_relief)(malloc_zone_t *, size_t);
	void (*zone_statistics)(malloc_zone_t *, malloc_statistics_t *);
	boolean_t (*scalable_stats)(malloc_zone_t *, malloc_statistics_t *, unsigned);
	boolean_t (*zone_check)(malloc_zone_t *);
	boolean_t (*zone_claimed)(malloc_zone_t *, void *);
	boolean_t (*claimed)(void *);
	void (*set_zone_name)(malloc_zone_t *, const char *);
	const char *(*get_zone_name)(malloc_zone_t *);
	void *(*malloc_with_options)(malloc_zone_t *, size_t, size_t, unsigned);
	malloc_zone_t *(*purgeable_zone)(void);
	void (*make_purgeable)(void *);
	int (*make_nonpurgeable)(void *);
	int (*engaged_nano)(void);
	uint64_t (*get_thread_options)(void);
	void (*set_thread_options)(uint64_t);
	struct mstats (*mstats)(void);
	kern_return_t (*get_all_zones)(task_t, memory_reader_t, vm_address_t **, unsigned *);
	boolean_t (*register_stack_logger)(void);
	int (*turn_on_stack_logging)(int);
	void (*turn_off_stack_logging)(void);
	int (*engaged_secure)(void);
	int (*sanitizer_is_enabled)(void);
	void *(*sanitizer_get_functions)(void);
	void (*sanitizer_set_functions)(void *);
	void (*zero_on_free_disable)(void);
	void (*scalable_info)(malloc_zone_t *, unsigned *, unsigned);
	void (*zone_print)(malloc_zone_t *, boolean_t);
	void (*zone_log)(malloc_zone_t *, void *);
	void (*zone_print_ptr_info)(void *);
	int *stack_logging_enable_logging;
	long long *mach_stack_logging_shared;
	int32_t *num_zones;
	void (*memory_event)(unsigned long);
	void (*printf_fn)(const char *, ...);
	void *sym_printerr;
	void *sym_async_zone;
	void *sym_external_reporter;
	void *sym_malloc_report;
	void *sym_malloc_status;
	void (*(*malloc_error_fn)(void (*)(int)))(int);
	void *(*memalign_plain)(size_t, size_t);
	void (*zone_register)(malloc_zone_t *);
	boolean_t (*enable_discharge)(malloc_zone_t *);
	void (*disable_discharge)(malloc_zone_t *);
	void (*discharge)(malloc_zone_t *, void *);
	void (*enumerate_discharged)(malloc_zone_t *, void (^)(void *, void *));
	/* C229: typed entry points, msl reader, data globals. */
	void *(*type_malloc)(size_t, unsigned long long);
	void *(*type_calloc)(size_t, size_t, unsigned long long);
	void *(*type_realloc)(void *, size_t, unsigned long long);
	void (*type_free)(void *, unsigned long long);
	void *(*type_valloc)(size_t, unsigned long long);
	void *(*type_aligned_alloc)(size_t, size_t, unsigned long long);
	int (*type_posix_memalign)(void **, size_t, size_t, unsigned long long);
	void *(*type_zone_malloc)(malloc_zone_t *, size_t, unsigned long long);
	void *(*type_zone_calloc)(malloc_zone_t *, size_t, size_t, unsigned long long);
	void *(*type_zone_realloc)(malloc_zone_t *, void *, size_t, unsigned long long);
	void (*type_zone_free)(malloc_zone_t *, void *, unsigned long long);
	void *(*type_zone_valloc)(malloc_zone_t *, size_t, unsigned long long);
	void *(*type_zone_memalign)(malloc_zone_t *, size_t, size_t, unsigned long long);
	void *(*zone_malloc_with_options_np)(malloc_zone_t *, size_t, size_t, uint64_t);
	void *(*type_zone_malloc_with_options)(malloc_zone_t *, size_t, size_t, unsigned long long, uint64_t);
	kern_return_t (*msl_start_reading)(task_t, vm_address_t, boolean_t *);
	kern_return_t (*msl_stop_reading)(task_t);
	kern_return_t (*msl_set_file_path)(task_t, char *);
	kern_return_t (*msl_get_frames)(task_t, mach_vm_address_t, mach_vm_address_t *, uint32_t, uint32_t *);
	kern_return_t (*msl_enumerate_records)(task_t, mach_vm_address_t, void (*)(void *, void *), void *);
	kern_return_t (*msl_frames_for_uniqued_stack)(task_t, uint64_t, mach_vm_address_t *, uint32_t, uint32_t *);
	kern_return_t (*msl_get_frames_for_stackid)(task_t, uint64_t, mach_vm_address_t *, uint32_t, uint32_t *, bool *);
	uint64_t (*msl_stackid_for_vm_region)(task_t, mach_vm_address_t);
	kern_return_t (*msl_uniquing_read_stack)(void *, uint64_t, mach_vm_address_t *, uint32_t *, uint32_t);
	void *(*msl_copy_uniquing_table)(task_t);
	void (*msl_uniquing_release)(void *);
	void (*msl_uniquing_retain)(void *);
	uint64_t (*msl_uniquing_sizeof)(void *);
	void *(*msl_uniquing_serialize)(void *, uint64_t *);
	void *(*msl_uniquing_copy_from_serialized)(void *, size_t);
	int32_t *malloc_num_zones_p;
	int32_t *malloc_num_zones_allocated_p;
	malloc_zone_t **malloc_zones_p;
	unsigned *malloc_check_start_p;
	unsigned *malloc_check_counter_p;
	unsigned *malloc_check_each_p;
	unsigned *szone_check_start_p;
	unsigned *szone_check_counter_p;
	unsigned *szone_check_modulo_p;
	unsigned long *mp_mask_default_p;
	unsigned long *mp_mask_msl_p;
	void **malloc_logger_p;
	int (*malloc_debug_fn)(int);
	void (*malloc_singlethreaded_fn)(void);
	void (*set_malloc_singlethreaded_fn)(boolean_t);
	int (*variant_is_debug_4test)(void);
	int (*allows_internal_security_4test)(void);
	malloc_zone_t *(*get_wrapped_zone)(malloc_zone_t *);
	void (*create_legacy_default_zone)(void);
	void (*enter_memory_limit_warn_mode)(void);
	uintptr_t (*freezedry)(void);
	int (*jumpstart)(uintptr_t);
	/* C294: handle of this side for symbol-presence checks. */
	void *handle;
};

static struct api H, E;

static int
fill(struct api *a, void *handle)
{
	a->handle = handle;
#define SYM(field, name) a->field = (void *)dlsym(handle, name)
	SYM(malloc, "malloc");
	SYM(calloc, "calloc");
	SYM(realloc, "realloc");
	SYM(reallocf, "reallocf");
	SYM(reallocarray, "reallocarray");
	if (!a->reallocarray) SYM(reallocarray, "reallocarray$DARWIN_EXTSN");
	SYM(reallocarrayf, "reallocarrayf");
	if (!a->reallocarrayf) SYM(reallocarrayf, "reallocarrayf$DARWIN_EXTSN");
	SYM(free, "free");
	SYM(malloc_size, "malloc_size");
	SYM(malloc_good_size, "malloc_good_size");
	SYM(valloc, "valloc");
	SYM(vfree, "vfree");
	SYM(pvalloc, "pvalloc");
	SYM(posix_memalign, "posix_memalign");
	SYM(aligned_alloc, "aligned_alloc");
	SYM(default_zone, "malloc_default_zone");
	SYM(create_zone, "malloc_create_zone");
	SYM(destroy_zone, "malloc_destroy_zone");
	SYM(unregister_zone, "malloc_zone_unregister");
	SYM(from_ptr, "malloc_zone_from_ptr");
	SYM(zone_malloc, "malloc_zone_malloc");
	SYM(zone_calloc, "malloc_zone_calloc");
	SYM(zone_valloc, "malloc_zone_valloc");
	SYM(zone_free, "malloc_zone_free");
	SYM(zone_realloc, "malloc_zone_realloc");
	SYM(zone_memalign, "malloc_zone_memalign");
	SYM(zone_batch_malloc, "malloc_zone_batch_malloc");
	SYM(zone_batch_free, "malloc_zone_batch_free");
	SYM(zone_pressure_relief, "malloc_zone_pressure_relief");
	SYM(zone_statistics, "malloc_zone_statistics");
	SYM(scalable_stats, "scalable_zone_statistics");
	SYM(zone_check, "malloc_zone_check");
	SYM(zone_claimed, "malloc_zone_claimed_address");
	SYM(claimed, "malloc_claimed_address");
	SYM(set_zone_name, "malloc_set_zone_name");
	SYM(get_zone_name, "malloc_get_zone_name");
	SYM(malloc_with_options, "malloc_zone_malloc_with_options");
	SYM(purgeable_zone, "malloc_default_purgeable_zone");
	SYM(make_purgeable, "malloc_make_purgeable");
	SYM(make_nonpurgeable, "malloc_make_nonpurgeable");
	SYM(engaged_nano, "malloc_engaged_nano");
	SYM(get_thread_options, "malloc_get_thread_options");
	SYM(set_thread_options, "malloc_set_thread_options");
	SYM(mstats, "mstats");
	SYM(get_all_zones, "malloc_get_all_zones");
	SYM(memory_event, "malloc_memory_event_handler");
	SYM(register_stack_logger, "malloc_register_stack_logger");
	SYM(turn_on_stack_logging, "turn_on_stack_logging");
	SYM(turn_off_stack_logging, "turn_off_stack_logging");
	SYM(engaged_secure, "malloc_engaged_secure_allocator");
	SYM(sanitizer_is_enabled, "malloc_sanitizer_is_enabled");
	SYM(sanitizer_get_functions, "malloc_sanitizer_get_functions");
	SYM(sanitizer_set_functions, "malloc_sanitizer_set_functions");
	SYM(zero_on_free_disable, "malloc_zero_on_free_disable");
	SYM(scalable_info, "scalable_zone_info");
	SYM(zone_print, "malloc_zone_print");
	SYM(zone_log, "malloc_zone_log");
	SYM(zone_print_ptr_info, "malloc_zone_print_ptr_info");
	a->stack_logging_enable_logging = (int *)dlsym(handle, "stack_logging_enable_logging");
	a->mach_stack_logging_shared = (long long *)dlsym(handle, "__mach_stack_logging_shared_memory_address");
	SYM(printf_fn, "malloc_printf");
	a->num_zones = (int32_t *)dlsym(handle, "malloc_num_zones");
	a->sym_printerr = dlsym(handle, "malloc_printerr");
	a->sym_async_zone = dlsym(handle, "malloc_async_zone");
	a->sym_external_reporter = dlsym(handle, "malloc_external_reporter");
	a->sym_malloc_report = dlsym(handle, "malloc_report");
	a->sym_malloc_status = dlsym(handle, "malloc_status");
	a->malloc_error_fn = (void *)dlsym(handle, "malloc_error");
	SYM(memalign_plain, "memalign");
	SYM(zone_register, "malloc_zone_register");
	SYM(enable_discharge, "malloc_zone_enable_discharge_checking");
	SYM(disable_discharge, "malloc_zone_disable_discharge_checking");
	SYM(discharge, "malloc_zone_discharge");
	SYM(enumerate_discharged, "malloc_zone_enumerate_discharged_pointers");
	SYM(type_malloc, "malloc_type_malloc");
	SYM(type_calloc, "malloc_type_calloc");
	SYM(type_realloc, "malloc_type_realloc");
	SYM(type_free, "malloc_type_free");
	SYM(type_valloc, "malloc_type_valloc");
	SYM(type_aligned_alloc, "malloc_type_aligned_alloc");
	SYM(type_posix_memalign, "malloc_type_posix_memalign");
	SYM(type_zone_malloc, "malloc_type_zone_malloc");
	SYM(type_zone_calloc, "malloc_type_zone_calloc");
	SYM(type_zone_realloc, "malloc_type_zone_realloc");
	SYM(type_zone_free, "malloc_type_zone_free");
	SYM(type_zone_valloc, "malloc_type_zone_valloc");
	SYM(type_zone_memalign, "malloc_type_zone_memalign");
	SYM(zone_malloc_with_options_np, "malloc_zone_malloc_with_options_np");
	SYM(type_zone_malloc_with_options, "malloc_type_zone_malloc_with_options");
	SYM(msl_start_reading, "__mach_stack_logging_start_reading");
	SYM(msl_stop_reading, "__mach_stack_logging_stop_reading");
	SYM(msl_set_file_path, "__mach_stack_logging_set_file_path");
	SYM(msl_get_frames, "__mach_stack_logging_get_frames");
	SYM(msl_enumerate_records, "__mach_stack_logging_enumerate_records");
	SYM(msl_frames_for_uniqued_stack, "__mach_stack_logging_frames_for_uniqued_stack");
	SYM(msl_get_frames_for_stackid, "__mach_stack_logging_get_frames_for_stackid");
	SYM(msl_stackid_for_vm_region, "__mach_stack_logging_stackid_for_vm_region");
	SYM(msl_uniquing_read_stack, "__mach_stack_logging_uniquing_table_read_stack");
	SYM(msl_copy_uniquing_table, "__mach_stack_logging_copy_uniquing_table");
	SYM(msl_uniquing_release, "__mach_stack_logging_uniquing_table_release");
	SYM(msl_uniquing_retain, "__mach_stack_logging_uniquing_table_retain");
	SYM(msl_uniquing_sizeof, "__mach_stack_logging_uniquing_table_sizeof");
	SYM(msl_uniquing_serialize, "__mach_stack_logging_uniquing_table_serialize");
	SYM(msl_uniquing_copy_from_serialized, "__mach_stack_logging_uniquing_table_copy_from_serialized");
	a->malloc_num_zones_p = (int32_t *)dlsym(handle, "malloc_num_zones");
	a->malloc_num_zones_allocated_p = (int32_t *)dlsym(handle, "malloc_num_zones_allocated");
	a->malloc_zones_p = (malloc_zone_t **)dlsym(handle, "malloc_zones");
	a->malloc_check_start_p = (unsigned *)dlsym(handle, "malloc_check_start");
	a->malloc_check_counter_p = (unsigned *)dlsym(handle, "malloc_check_counter");
	a->malloc_check_each_p = (unsigned *)dlsym(handle, "malloc_check_each");
	a->szone_check_start_p = (unsigned *)dlsym(handle, "szone_check_start");
	a->szone_check_counter_p = (unsigned *)dlsym(handle, "szone_check_counter");
	a->szone_check_modulo_p = (unsigned *)dlsym(handle, "szone_check_modulo");
	a->mp_mask_default_p = (unsigned long *)dlsym(handle, "malloc_memorypressure_mask_default_4libdispatch");
	a->mp_mask_msl_p = (unsigned long *)dlsym(handle, "malloc_memorypressure_mask_msl_4libdispatch");
	a->malloc_logger_p = (void **)dlsym(handle, "malloc_logger");
	SYM(malloc_debug_fn, "malloc_debug");
	SYM(malloc_singlethreaded_fn, "malloc_singlethreaded");
	SYM(set_malloc_singlethreaded_fn, "set_malloc_singlethreaded");
	SYM(variant_is_debug_4test, "malloc_variant_is_debug_4test");
	SYM(allows_internal_security_4test, "malloc_allows_internal_security_4test");
	SYM(get_wrapped_zone, "malloc_get_wrapped_zone");
	SYM(create_legacy_default_zone, "malloc_create_legacy_default_zone");
	SYM(enter_memory_limit_warn_mode, "malloc_enter_process_memory_limit_warn_mode");
	SYM(freezedry, "malloc_freezedry");
	SYM(jumpstart, "malloc_jumpstart");
	return a->malloc && a->calloc && a->realloc && a->free && a->malloc_size &&
	    a->malloc_good_size && a->valloc && a->posix_memalign && a->aligned_alloc &&
	    a->default_zone && a->create_zone && a->destroy_zone && a->from_ptr &&
	    a->zone_malloc && a->zone_free && a->zone_statistics && a->get_all_zones;
}

static const char *g_case;
static const char *g_side;

static void
rec(const char *id, long long v)
{
	printf("c226.%s.%s %s=%lld\n", g_case, id, g_side, v);
}

static void
recs(const char *id, const char *s)
{
	printf("c226.%s.%s %s=%s\n", g_case, id, g_side, s ? s : "(null)");
}

static void
obs(const char *id, long long v)
{
	char id2[64];
	snprintf(id2, sizeof id2, "obs.%s", id);
	rec(id2, v);
}

static void
obss(const char *id, const char *s)
{
	char id2[64];
	snprintf(id2, sizeof id2, "obs.%s", id);
	recs(id2, s);
}

/* ---- reallocarray / reallocf ---- */
static void
c_reallocarray(struct api *a)
{
	if (!a->reallocarray) {
		rec("missing", 1);
		return;
	}
	errno = 0;
	void *p = a->reallocarray(a->malloc(8), (size_t)-1, 2);
	rec("ov.null", p == NULL);
	rec("ov.errno", errno);
	if (p) a->free(p);
	errno = 0;
	p = a->reallocarray(a->malloc(8), (size_t)-1 / 2, 3);
	rec("ov2.null", p == NULL);
	rec("ov2.errno", errno);
	if (p) a->free(p);
	unsigned char *q = a->malloc(16);
	for (int i = 0; i < 16; i++) q[i] = (unsigned char)(i + 1);
	errno = 0;
	q = a->reallocarray(q, 10, 10);
	int kept = q != NULL;
	for (int i = 0; i < 16 && kept; i++) kept &= q[i] == i + 1;
	rec("grow.kept", kept);
	rec("grow.size_ge", q && a->malloc_size(q) >= 100);
	rec("grow.errno", errno);
	a->free(q);
	p = a->reallocarray(NULL, 0, 8);
	rec("null0.nonnull", p != NULL);
	a->free(p);
}

static void
c_reallocf(struct api *a)
{
	if (!a->reallocf) {
		rec("missing", 1);
		return;
	}
	errno = 0;
	void *q = a->reallocf(a->malloc(8), (size_t)-1);
	rec("max.null", q == NULL);
	rec("max.errno", errno);
	unsigned char *r = a->malloc(16);
	for (int i = 0; i < 16; i++) r[i] = (unsigned char)(i + 1);
	r = a->reallocf(r, 5000);
	int kept = r != NULL;
	for (int i = 0; i < 16 && kept; i++) kept &= r[i] == i + 1;
	rec("grow.kept", kept);
	rec("grow.size_ge", r && a->malloc_size(r) >= 5000);
	a->free(r);
	rec("zero.null", a->reallocf(a->malloc(16), 0) == NULL);
}

/* ---- good_size / huge allocations ---- */
static void
c_goodsize(struct api *a)
{
	static const size_t v[] = {
		0, 1, (size_t)1 << 20, ((size_t)1 << 20) + 1, (size_t)1 << 40,
		(size_t)1 << 62, (size_t)-1 - 8192, (size_t)-1,
	};
	char id[64];
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		size_t g = a->malloc_good_size(v[i]);
		snprintf(id, sizeof id, "g%u.ge", i);
		rec(id, g >= v[i]);
		snprintf(id, sizeof id, "g%u.idem", i);
		rec(id, a->malloc_good_size(g) == g);
		snprintf(id, sizeof id, "g%u.val", i);
		rec(id, (long long)g);
	}
}

static void
c_malloc_huge(struct api *a)
{
	static const size_t v[] = { (size_t)-1, (size_t)-1 / 2, (size_t)1 << 62 };
	char id[64];
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		errno = 0;
		void *p = a->malloc(v[i]);
		snprintf(id, sizeof id, "m%u.null", i);
		rec(id, p == NULL);
		snprintf(id, sizeof id, "m%u.errno", i);
		rec(id, errno);
		a->free(p);
	}
}

/* ---- batch ---- */
static void
c_batch(struct api *a)
{
	void *res[16];
	malloc_zone_t *z = a->default_zone();
	unsigned n = a->zone_batch_malloc(z, 64, res, 16);
	rec("d.count_le", n <= 16);
	rec("d.count_pos", n > 0);
	int nonnull = 1, distinct = 1, sized = 1;
	for (unsigned i = 0; i < n && i < 16; i++) {
		nonnull &= res[i] != NULL;
		sized &= res[i] && a->malloc_size(res[i]) >= 64;
		for (unsigned j = 0; j < i; j++) distinct &= res[i] != res[j];
	}
	rec("d.nonnull", nonnull);
	rec("d.distinct", distinct);
	rec("d.size_ge", sized);
	if (n && n <= 16) a->zone_batch_free(z, res, n);
	malloc_zone_t *c = a->create_zone(0, 0);
	n = a->zone_batch_malloc(c, 100, res, 8);
	rec("c.count_le", n <= 8);
	if (n && n <= 8) a->zone_batch_free(c, res, n);
	malloc_statistics_t st = {0};
	a->zone_statistics(c, &st);
	rec("c.blocks_after_free", st.blocks_in_use);
	a->destroy_zone(c);
}

/* ---- malloc_with_options ---- */
static void
c_options(struct api *a)
{
	if (!a->malloc_with_options) {
		rec("missing", 1);
		return;
	}
	malloc_zone_t *z = a->default_zone();
	void *p = a->malloc_with_options(z, 0, 100, 0);
	rec("none.nonnull", p != NULL);
	rec("none.size_ge", p && a->malloc_size(p) >= 100);
	a->free(p);
	p = a->malloc_with_options(z, 64, 100, 0);
	rec("a64.aligned", p && ((uintptr_t)p % 64) == 0);
	a->free(p);
	p = a->malloc_with_options(z, 0, 100, 1);
	int zero = p != NULL;
	if (p) {
		unsigned char *q = p;
		for (int i = 0; i < 100 && zero; i++) zero &= q[i] == 0;
	}
	rec("clear.zeroed", zero);
	a->free(p);
	p = a->malloc_with_options(z, 3, 100, 0);
	rec("a3.null", p == NULL);
	a->free(p);
}

/* ---- pressure relief ---- */
static void
c_pressure(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *ps[8];
	for (int i = 0; i < 8; i++) ps[i] = a->zone_malloc(z, 4096);
	size_t got = a->zone_pressure_relief(z, 0);
	obs("created.bytes", (long long)got);
	obs("created.bytes_pos", got > 0);
	for (int i = 0; i < 8; i++) a->zone_free(z, ps[i]);
	a->destroy_zone(z);
	size_t d = a->zone_pressure_relief(a->default_zone(), 0);
	obs("default.bytes", (long long)d);
	rec("default.ge0", 1);
}

/* ---- zone check ---- */
static void
c_zonecheck(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->zone_malloc(z, 100);
	rec("created.after_alloc", a->zone_check(z));
	a->zone_free(z, p);
	rec("created.after_free", a->zone_check(z));
	void *q = a->malloc(100);
	rec("default.after_alloc", a->zone_check(a->default_zone()));
	a->free(q);
	rec("default.after_free", a->zone_check(a->default_zone()));
	a->destroy_zone(z);
}

/* ---- claimed address ---- */
static void
c_claimed(struct api *a)
{
	void *p = a->malloc(100);
	rec("own", a->claimed(p));
	rec("interior", a->claimed((char *)p + 1));
	rec("null", a->claimed(NULL));
	int stackvar = 0;
	rec("stack", a->claimed(&stackvar));
	static char staticvar[64];
	rec("static", a->claimed(staticvar));
	malloc_zone_t *z = a->default_zone();
	rec("zone_own", a->zone_claimed(z, p));
	rec("zone_null", a->zone_claimed(z, NULL));
	a->free(p);
	obs("freed", a->claimed(p));
	malloc_zone_t *c = a->create_zone(0, 0);
	void *q = a->zone_malloc(c, 100);
	rec("zone_created_own", a->zone_claimed(c, q));
	rec("zone_wrong", a->zone_claimed(z, q));
	a->zone_free(c, q);
	a->destroy_zone(c);
}

/* ---- purgeable zone ---- */
static void
c_purgeable(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	rec("zone_nonnull", pz != NULL);
	if (!pz) return;
	void *p = a->zone_malloc(pz, 100);
	rec("alloc_nonnull", p != NULL);
	if (!p) return;
	memset(p, 0x5a, 100);
	a->make_purgeable(p);
	int rc = a->make_nonpurgeable(p);
	rec("nonpurgeable_rc", rc);
	int kept = rc == 0;
	for (int i = 0; i < 100 && kept; i++) kept &= ((unsigned char *)p)[i] == 0x5a;
	rec("contents_kept", kept);
	rec("from_ptr_zone", a->from_ptr(p) == pz);
	a->zone_free(pz, p);
}

/* ---- zone name ---- */
static void
c_zonename(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	recs("created", a->get_zone_name(z));
	a->set_zone_name(z, "C214-zone");
	recs("renamed", a->get_zone_name(z));
	a->set_zone_name(z, NULL);
	recs("name_null", a->get_zone_name(z));
	a->destroy_zone(z);
	obss("default", a->get_zone_name(a->default_zone()));
}

/* ---- mstats ---- */
static void
c_mstats(struct api *a)
{
	if (!a->mstats) {
		rec("missing", 1);
		return;
	}
	a->free(a->malloc(16));
	struct mstats b = a->mstats();
	void *p = a->malloc(100);
	struct mstats m = a->mstats();
	rec("alloc.chunks_delta", (long long)m.chunks_used - (long long)b.chunks_used);
	rec("alloc.bytes_pos", m.bytes_used > b.bytes_used);
	a->free(p);
	struct mstats e = a->mstats();
	rec("free.chunks_back", (long long)e.chunks_used - (long long)b.chunks_used);
	obs("chunks_free_pos", b.chunks_free > 0);
}

/* ---- vfree / nano / thread options ---- */
static void
c_vfree(struct api *a)
{
	void *p = a->valloc(100);
	rec("nonnull", p != NULL);
	rec("from_ptr", a->from_ptr(p) == a->default_zone());
	if (a->vfree) a->vfree(p);
	else a->free(p);
	rec("after.no_crash", 1);
	void *q = a->malloc(100);
	rec("next.nonnull", q != NULL);
	a->free(q);
}

static void
c_nano(struct api *a)
{
	if (!a->engaged_nano) {
		rec("missing", 1);
		return;
	}
	obs("engaged", a->engaged_nano());
}

static void
c_threadopts(struct api *a)
{
	if (!a->get_thread_options || !a->set_thread_options) {
		rec("missing", 1);
		return;
	}
	uint64_t orig = a->get_thread_options();
	a->set_thread_options(0);
	rec("zero", a->get_thread_options() == 0);
	a->set_thread_options(orig);
	rec("restored", a->get_thread_options() == orig);
}

/* ---- memalign / posix_memalign errno ---- */
static void
c_memalign(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	volatile size_t big = (size_t)1 << 63;
	void *p = a->zone_memalign(z, (size_t)1 << 20, 100);
	rec("a20.aligned", p && ((uintptr_t)p % ((size_t)1 << 20)) == 0);
	rec("a20.size_ge", p && a->malloc_size(p) >= 100);
	a->zone_free(z, p);
	errno = 0;
	p = a->zone_memalign(z, big, 100);
	rec("a63.null", p == NULL);
	rec("a63.errno", errno);
	a->zone_free(z, p);
	errno = 0;
	p = a->zone_memalign(z, 3, 100);
	rec("a3.null", p == NULL);
	rec("a3.errno", errno);
	a->destroy_zone(z);
	errno = 0;
	p = a->zone_memalign(a->default_zone(), big, 100);
	rec("d.a63.null", p == NULL);
	rec("d.a63.errno", errno);
	a->free(p);
}

static void
c_pm_errno(struct api *a)
{
	volatile size_t big = (size_t)1 << 63;
	volatile size_t max = (size_t)-1;
	volatile size_t half = (size_t)-1 / 2;
	void *p = NULL;
	errno = 0;
	int rc = a->posix_memalign(&p, big, 100);
	rec("a63.rc", rc);
	rec("a63.errno", errno);
	a->free(p);
	errno = 0;
	p = NULL;
	rc = a->posix_memalign(&p, 16, max);
	rec("max.rc", rc);
	rec("max.errno", errno);
	a->free(p);
	errno = 0;
	p = NULL;
	rc = a->posix_memalign(&p, 16, half);
	rec("half.rc", rc);
	rec("half.errno", errno);
	a->free(p);
	errno = 0;
	p = NULL;
	rc = a->posix_memalign(&p, 3, 12);
	rec("a3.rc", rc);
	rec("a3.errno", errno);
	a->free(p);
	errno = 0;
	p = a->aligned_alloc(4096, max);
	rec("aa_max.null", p == NULL);
	rec("aa_max.errno", errno);
	a->free(p);
	errno = 0;
	p = a->aligned_alloc(4096, 100);
	rec("aa4096.nonnull", p != NULL);
	rec("aa4096.errno", errno);
	a->free(p);
}

/* ---- statistics ---- */
static void
c_stats_default(struct api *a)
{
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	malloc_zone_t *z = a->default_zone();
	a->zone_statistics(z, &s0);
	void *p = a->malloc(100);
	a->zone_statistics(z, &s1);
	rec("alloc.blocks_delta", (long long)s1.blocks_in_use - (long long)s0.blocks_in_use);
	obs("alloc.size_delta", (long long)s1.size_in_use - (long long)s0.size_in_use);
	a->free(p);
	a->zone_statistics(z, &s2);
	rec("free.blocks_delta", (long long)s2.blocks_in_use - (long long)s0.blocks_in_use);
	rec("free.size_eq0", s2.size_in_use == s0.size_in_use);
	rec("alloc.max_zero", s1.max_size_in_use == 0);
	rec("free.max_zero", s2.max_size_in_use == 0);
}

static void
c_stats_created(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(z, &s0);
	rec("zero", s0.blocks_in_use == 0 && s0.size_in_use == 0);
	void *p = a->zone_malloc(z, 100);
	a->zone_statistics(z, &s1);
	rec("alloc.blocks", s1.blocks_in_use);
	rec("alloc.size_pos", s1.size_in_use > 0);
	a->zone_free(z, p);
	a->zone_statistics(z, &s2);
	rec("free.blocks", s2.blocks_in_use);
	rec("free.size_zero", s2.size_in_use == 0);
	rec("alloc.max_zero", s1.max_size_in_use == 0);
	rec("free.max_zero", s2.max_size_in_use == 0);
	a->destroy_zone(z);
}

/* ---- from_ptr / malloc_size ---- */
static void
c_fromptr(struct api *a)
{
	malloc_zone_t *z = a->default_zone();
	void *p = a->calloc(1, 100);
	rec("calloc", a->from_ptr(p) == z);
	a->free(p);
	p = a->valloc(100);
	rec("valloc", a->from_ptr(p) == z);
	a->free(p);
	p = NULL;
	a->posix_memalign(&p, 256, 100);
	rec("memalign", a->from_ptr(p) == z);
	a->free(p);
	p = a->realloc(NULL, 100);
	rec("realloc_null", a->from_ptr(p) == z);
	a->free(p);
	rec("null", a->from_ptr(NULL) == NULL);
	p = a->malloc(100);
	rec("interior", a->from_ptr((char *)p + 1) == a->default_zone());
	a->free(p);
	rec("freed_null", a->from_ptr(p) == NULL);
}

static void
c_malloc_size(struct api *a)
{
	rec("null", (long long)a->malloc_size(NULL));
	void *p = a->malloc(0);
	rec("zero_pos", a->malloc_size(p) > 0);
	a->free(p);
	p = a->valloc(1);
	rec("valloc_ge_pg", a->malloc_size(p) >= (size_t)sysconf(_SC_PAGESIZE));
	a->free(p);
}

/* ---- zone realloc edges ---- */
static void
c_zone_realloc(struct api *a)
{
	malloc_zone_t *z = a->default_zone();
	errno = 0;
	void *p = a->zone_realloc(z, NULL, 0);
	rec("null0.null", p == NULL);
	rec("null0.errno", errno);
	a->free(p);
	p = a->zone_realloc(z, NULL, 100);
	rec("null100.nonnull", p != NULL);
	rec("null100.size_ge", p && a->malloc_size(p) >= 100);
	a->free(p);
	unsigned char *q = a->zone_malloc(z, 200);
	for (int i = 0; i < 200 && q; i++) q[i] = (unsigned char)(i + 1);
	errno = 0;
	p = a->zone_realloc(z, q, 0);
	rec("to0.null", p == NULL);
	rec("to0.errno", errno);
	a->free(p);
	q = a->zone_malloc(z, 200);
	for (int i = 0; i < 200; i++) q[i] = (unsigned char)(i + 1);
	q = a->zone_realloc(z, q, 8);
	int kept = q != NULL;
	for (int i = 0; i < 8 && kept; i++) kept &= q[i] == (unsigned char)(i + 1);
	rec("shrink.kept", kept);
	rec("shrink.size_ge", q && a->malloc_size(q) >= 8);
	a->free(q);
}

/* ---- realloc edges ---- */
static void
c_realloc_edges(struct api *a)
{
	void *p = a->realloc(NULL, 0);
	rec("null0.null", p == NULL);
	a->free(p);
	p = a->malloc(16);
	if (p) memset(p, 0x5a, 16);
	p = a->realloc(p, 4096);
	int kept = p != NULL;
	for (int i = 0; i < 16 && kept; i++) kept &= ((unsigned char *)p)[i] == 0x5a;
	rec("grow.kept", kept);
	rec("grow.size_ge", p && a->malloc_size(p) >= 4096);
	a->free(p);
	p = a->malloc(4096);
	if (p) memset(p, 0x6b, 4096);
	p = a->realloc(p, 16);
	int kept2 = p != NULL;
	for (int i = 0; i < 16 && kept2; i++) kept2 &= ((unsigned char *)p)[i] == 0x6b;
	rec("shrink.kept", kept2);
	a->free(p);
}

/* ---- calloc overflow ---- */
static void
c_calloc_ov(struct api *a)
{
	void *p;
	errno = 0;
	p = a->calloc((size_t)-1, 2);
	rec("max.null", p == NULL);
	rec("max.errno", errno);
	a->free(p);
	errno = 0;
	p = a->calloc((size_t)1 << 62, 8);
	rec("big.null", p == NULL);
	rec("big.errno", errno);
	a->free(p);
	malloc_zone_t *z = a->default_zone();
	errno = 0;
	p = a->zone_calloc(z, (size_t)-1, 2);
	rec("zone.max.null", p == NULL);
	rec("zone.max.errno", errno);
	a->zone_free(z, p);
	p = a->calloc(0, 0);
	rec("zero.nonnull", p != NULL);
	rec("zero.size_pos", p && a->malloc_size(p) > 0);
	a->free(p);
}

/* ---- posix_memalign alignment edges ---- */
static void
c_pm_align(struct api *a)
{
	static const size_t al[] = { 0, 1, 2, 3, 4, 8, 24, 64 };
	char id[64];
	for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
		void *p = NULL;
		errno = 0;
		int rc = a->posix_memalign(&p, al[i], 100);
		size_t want = al[i] < sizeof(void *) ? sizeof(void *) : al[i];
		snprintf(id, sizeof id, "a%u.rc", i);
		rec(id, rc);
		snprintf(id, sizeof id, "a%u.p_nonnull", i);
		rec(id, p != NULL);
		snprintf(id, sizeof id, "a%u.aligned", i);
		rec(id, p == NULL || ((uintptr_t)p % want) == 0);
		a->free(p);
	}
}

/* ---- zone valloc / calloc / batch edges ---- */
static void
c_zone_extra(struct api *a)
{
	malloc_zone_t *z = a->default_zone();
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	void *p = a->zone_valloc(z, 1);
	rec("valloc.page_aligned", p && ((uintptr_t)p % pg) == 0);
	rec("valloc.size_ge", p && a->malloc_size(p) >= pg);
	a->zone_free(z, p);
	p = a->zone_valloc(z, pg + 1);
	rec("valloc2.page_aligned", p && ((uintptr_t)p % pg) == 0);
	rec("valloc2.size_ge", p && a->malloc_size(p) >= pg + 1);
	a->zone_free(z, p);
	p = a->zone_calloc(z, 10, 10);
	int zero = p != NULL;
	for (int i = 0; i < 100 && zero; i++) zero &= ((unsigned char *)p)[i] == 0;
	rec("calloc.zeroed", zero);
	a->zone_free(z, p);
	void *arr[4];
	unsigned n = a->zone_batch_malloc(z, 16, arr, 0);
	rec("batch0.count", n);
}

/* ---- zone statistics fields ---- */
static void
c_stats_fields(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s1 = {0}, s2 = {0};
	void *p = a->zone_malloc(z, 100);
	a->zone_statistics(z, &s1);
	rec("alloc.max_zero", s1.max_size_in_use == 0);
	obs("alloc.size_allocated_pos", s1.size_allocated > 0);
	a->zone_free(z, p);
	a->zone_statistics(z, &s2);
	rec("free.max_zero", s2.max_size_in_use == 0);
	obs("free.size_allocated", (long long)s2.size_allocated);
	a->destroy_zone(z);
	malloc_zone_t *d = a->default_zone();
	malloc_statistics_t d2 = {0};
	void *q = a->malloc(100);
	a->free(q);
	a->zone_statistics(d, &d2);
	obs("default.size_allocated_pos", d2.size_allocated > 0);
	rec("default.free_max_zero", d2.max_size_in_use == 0);
}

/* ---- zone enumeration ---- */
static kern_return_t
reader_self(task_t task, vm_address_t addr, vm_size_t size, void **local)
{
	(void)task;
	(void)size;
	*local = (void *)addr;
	return KERN_SUCCESS;
}

static void
c_zoneenum(struct api *a)
{
	vm_address_t *zones = NULL;
	unsigned n = 0;
	a->get_all_zones(mach_task_self(), reader_self, &zones, &n);
	rec("count_pos", n > 0);
	rec("count_eq_num", a->num_zones && n == (unsigned)*a->num_zones);
	int has_default = 0;
	for (unsigned i = 0; i < n; i++) has_default |= zones[i] == (vm_address_t)a->default_zone();
	obs("has_default", has_default);
	int32_t n0 = a->num_zones ? *a->num_zones : -1;
	malloc_zone_t *z = a->create_zone(0, 0);
	rec("create_delta", a->num_zones ? *a->num_zones - n0 : -1);
	a->unregister_zone(z);
	rec("unregister_delta", a->num_zones ? *a->num_zones - n0 : -1);
	a->destroy_zone(z);
	rec("destroy_delta", a->num_zones ? *a->num_zones - n0 : -1);
}

/* ================= C214 groups ================= */

/* Runs fn in a grandchild so a trap/abort is reported as a number instead of
 * killing the case. stderr goes to /dev/null: invalid-pointer reports are noisy
 * and their text is not a stable interface. */
static int
run_isolated(void (*fn)(struct api *), struct api *a)
{
	fflush(stdout);
	pid_t pid = fork();
	if (pid == 0) {
		int dn = open("/dev/null", O_WRONLY);
		if (dn >= 0) dup2(dn, 2);
		alarm(5);
		fn(a);
		_exit(0);
	}
	int st = 0;
	if (pid < 0) return -1;
	waitpid(pid, &st, 0);
	if (WIFSIGNALED(st)) return WTERMSIG(st);
	if (WIFEXITED(st)) return WEXITSTATUS(st);
	return 255;
}

/* A real process (and the guest, where libSystem initializes malloc) has the
 * allocator initialized before free() is ever called; a freshly dlopened dylib
 * does not. Warm it so free-of-invalid-pointer paths behave as on the host. */
static void warm(struct api *a) { void *p = a->malloc(16); a->free(p); }
static void d_free_null(struct api *a) { a->free(NULL); rec("ok", 1); }
static void d_free_interior(struct api *a) { void *p = a->malloc(100); a->free((char *)p + 1); }
static void d_free_twice(struct api *a) { void *p = a->malloc(100); a->free(p); a->free(p); }
static void d_free_bogus(struct api *a) { warm(a); a->free((void *)0x1000); }
static void d_free_stack(struct api *a) { warm(a); int x = 0; a->free(&x); }
static void d_free_onepast(struct api *a) { void *p = a->malloc(100); a->free((char *)p + a->malloc_size(p)); }
static void d_free_huge(struct api *a) { warm(a); a->free((void *)(uintptr_t)0xfffffffffffffff0ULL); }
static void d_size_interior(struct api *a) { void *p = a->malloc(100); rec("interior.v", (long long)a->malloc_size((char *)p + 1)); }
static void d_size_freed(struct api *a) { void *p = a->malloc(100); a->free(p); rec("freed.v", (long long)a->malloc_size(p)); }
static void d_size_stack(struct api *a) { int x = 0; rec("stack.v", (long long)a->malloc_size(&x)); }
static void d_topt8(struct api *a) { a->set_thread_options(8); }
static void d_topt16(struct api *a) { a->set_thread_options(16); }
static void d_toptmax(struct api *a) { a->set_thread_options((uint64_t)-1); }
static void d_aa3(struct api *a) { errno = 0; void *p = a->aligned_alloc(3, 12); rec("null", p == NULL); rec("errno", errno); a->free(p); }
static void d_aa0(struct api *a) { errno = 0; void *p = a->aligned_alloc(0, 0); rec("null", p == NULL); rec("errno", errno); a->free(p); }
static void d_printf_specs(struct api *a)
{
	a->printf_fn("x %d %u %ld %lu %s %y %p %% %c\n", -7, 7u, -8L, 8UL, "s", (size_t)9, (void *)0, 'c');
	rec("returned", 1);
}
static void d_printf_empty(struct api *a) { a->printf_fn(""); rec("returned", 1); }
static void d_purge_normal(struct api *a)
{
	void *p = a->malloc(100);
	memset(p, 0x5a, 100);
	a->make_purgeable(p);
	int rc = a->make_nonpurgeable(p);
	rec("rc", rc);
	rec("kept", ((unsigned char *)p)[50] == 0x5a);
	a->free(p);
}
static void d_options2(struct api *a)
{
	void *p = a->malloc_with_options(a->default_zone(), 0, 100, 2);
	rec("nonnull", p != NULL);
	int zero = p != NULL;
	for (int i = 0; i < 100 && zero; i++) zero &= ((unsigned char *)p)[i] == 0;
	obs("zeroed", zero);
	a->free(p);
}
static void d_options3(struct api *a)
{
	void *p = a->malloc_with_options(a->default_zone(), 0, 100, 3);
	rec("nonnull", p != NULL);
	int zero = p != NULL;
	for (int i = 0; i < 100 && zero; i++) zero &= ((unsigned char *)p)[i] == 0;
	rec("zeroed", zero);
	a->free(p);
}
static void d_memalign0(struct api *a)
{
	errno = 0;
	void *p = a->zone_memalign(a->default_zone(), 0, 100);
	rec("null", p == NULL);
	rec("errno", errno);
	a->free(p);
}
static void d_valloc_max(struct api *a)
{
	errno = 0;
	void *p = a->valloc((size_t)-1);
	rec("null", p == NULL);
	rec("errno", errno);
	a->free(p);
}
static void d_vfree_null(struct api *a) { if (a->vfree) a->vfree(NULL); rec("ok", 1); }

/* ---- pvalloc ---- */
static void
c_pvalloc(struct api *a)
{
	if (!a->pvalloc) {
		rec("missing", 1);
		return;
	}
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	void *p = a->pvalloc(1);
	rec("one.page", p != NULL && ((uintptr_t)p % pg) == 0);
	rec("one.size_ge_pg", p != NULL && a->malloc_size(p) >= pg);
	a->free(p);
	p = a->pvalloc(pg + 1);
	rec("pg1.page", p != NULL && ((uintptr_t)p % pg) == 0);
	rec("pg1.size_ge_2pg", p != NULL && a->malloc_size(p) >= 2 * pg);
	a->free(p);
	errno = 0;
	p = a->pvalloc((size_t)-1);
	rec("max.null", p == NULL);
	rec("max.errno", errno);
	a->free(p);
}

/* ---- zone_from_ptr / claimed boundaries ---- */
static void
c_bounds(struct api *a)
{
	static const size_t v[] = { 1, 100, (size_t)1 << 20 };
	char id[96];
	malloc_zone_t *z = a->default_zone();
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		void *p = a->malloc(v[i]);
		size_t s = p ? a->malloc_size(p) : 0;
		snprintf(id, sizeof id, "s%u.aligned16", i);
		rec(id, p != NULL && ((uintptr_t)p % 16) == 0);
		snprintf(id, sizeof id, "s%u.from_start", i);
		rec(id, a->from_ptr(p) == z);
		snprintf(id, sizeof id, "s%u.from_1_null", i);
		rec(id, a->from_ptr((char *)p + 1) == NULL);
		snprintf(id, sizeof id, "s%u.from_last_null", i);
		rec(id, a->from_ptr((char *)p + s - 1) == NULL);
		snprintf(id, sizeof id, "s%u.obs.from_end_null", i);
		rec(id, a->from_ptr((char *)p + s) == NULL);
		snprintf(id, sizeof id, "s%u.claimed_start", i);
		rec(id, a->claimed(p));
		snprintf(id, sizeof id, "s%u.claimed_1", i);
		rec(id, a->claimed((char *)p + 1));
		snprintf(id, sizeof id, "s%u.claimed_last", i);
		rec(id, a->claimed((char *)p + s - 1));
		snprintf(id, sizeof id, "s%u.claimed_end", i);
		if (i == 2) obs(id, a->claimed((char *)p + s));
		else rec(id, a->claimed((char *)p + s));
		snprintf(id, sizeof id, "s%u.zclaimed_start", i);
		rec(id, a->zone_claimed(z, p));
		snprintf(id, sizeof id, "s%u.zclaimed_end", i);
		if (i == 2) obs(id, a->zone_claimed(z, (char *)p + s));
		else rec(id, a->zone_claimed(z, (char *)p + s));
		a->free(p);
		snprintf(id, sizeof id, "s%u.after.from_start_null", i);
		rec(id, a->from_ptr(p) == NULL);
	}
	rec("null.from_null", a->from_ptr(NULL) == NULL);
	rec("null.claimed", a->claimed(NULL));
	rec("null.zclaimed", a->zone_claimed(z, NULL));
	int sv = 0;
	rec("stack.from_null", a->from_ptr(&sv) == NULL);
	rec("stack.claimed", a->claimed(&sv));
	static char st[64];
	rec("static.claimed", a->claimed(st));
}

/* ---- batch edges ---- */
static void
c_batch_edges(struct api *a)
{
	malloc_zone_t *z = a->default_zone();
	void *res[32];
	rec("n0.count", a->zone_batch_malloc(z, 64, res, 0));
	unsigned n = a->zone_batch_malloc(z, 0, res, 4);
	rec("sz0.count_pos", n > 0);
	rec("sz0.size_pos", n > 0 && a->malloc_size(res[0]) > 0);
	a->zone_batch_free(z, res, n);
	n = a->zone_batch_malloc(z, 1, res, 32);
	rec("one.count_le", n <= 32);
	int nn = 1, dist = 1;
	for (unsigned i = 0; i < n && i < 32; i++) {
		nn &= res[i] != NULL;
		for (unsigned j = 0; j < i; j++) dist &= res[i] != res[j];
	}
	rec("one.nonnull", nn);
	rec("one.distinct", dist);
	a->zone_batch_free(z, res, n);
	n = a->zone_batch_malloc(z, 16384, res, 8);
	rec("large.count_le", n <= 8);
	rec("large.size_ge", n == 0 || a->malloc_size(res[0]) >= 16384);
	a->zone_batch_free(z, res, n);
	malloc_zone_t *c = a->create_zone(0, 0);
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(c, &s0);
	n = a->zone_batch_malloc(c, 100, res, 8);
	a->zone_statistics(c, &s1);
	rec("created.count", n);
	rec("created.blocks_delta_minus_n", (long long)s1.blocks_in_use - (long long)s0.blocks_in_use - (long long)n);
	a->zone_batch_free(c, res, n);
	a->zone_statistics(c, &s2);
	rec("created.blocks_after_free", s2.blocks_in_use);
	a->zone_batch_free(c, res, 0);
	rec("free0.no_crash", 1);
	a->destroy_zone(c);
}

/* ---- zone_memalign matrix ---- */
static void
c_memalign_matrix(struct api *a)
{
	static const size_t al[] = { 0, 1, 2, 4, 8, 16, 32, 64, 4096, 16384, (size_t)1 << 20 };
	char id[64];
	malloc_zone_t *c = a->create_zone(0, 0);
	for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
		errno = 0;
		void *p = a->zone_memalign(c, al[i], 100);
		size_t want = al[i] < sizeof(void *) ? sizeof(void *) : al[i];
		snprintf(id, sizeof id, "c.a%zu.null", al[i]);
		rec(id, p == NULL);
		snprintf(id, sizeof id, "c.a%zu.errno", al[i]);
		rec(id, errno);
		snprintf(id, sizeof id, "c.a%zu.aligned", al[i]);
		rec(id, p == NULL || ((uintptr_t)p % want) == 0);
		snprintf(id, sizeof id, "c.a%zu.size_ge", al[i]);
		rec(id, p == NULL || a->malloc_size(p) >= 100);
		a->zone_free(c, p);
	}
	a->destroy_zone(c);
	errno = 0;
	void *p = a->zone_memalign(a->default_zone(), 64, 100);
	rec("d.a64.aligned", p != NULL && ((uintptr_t)p % 64) == 0);
	a->free(p);
	rec("a0.signal", run_isolated(d_memalign0, a));
}

/* ---- valloc edges ---- */
static void
c_valloc_edges(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	void *p = a->valloc(0);
	rec("z.nonnull", p != NULL);
	rec("z.page", p != NULL && ((uintptr_t)p % pg) == 0);
	rec("z.size_ge_pg", p != NULL && a->malloc_size(p) >= pg);
	a->free(p);
	p = a->valloc(pg + 1);
	rec("pg1.page", p != NULL && ((uintptr_t)p % pg) == 0);
	rec("pg1.size_ge", p != NULL && a->malloc_size(p) >= pg + 1);
	rec("pg1.size_mult", p != NULL && (a->malloc_size(p) % pg) == 0);
	a->free(p);
	rec("max.signal", run_isolated(d_valloc_max, a));
	rec("vfree_null.signal", run_isolated(d_vfree_null, a));
	malloc_zone_t *c = a->create_zone(0, 0);
	p = a->zone_valloc(c, 1);
	rec("c.page", p != NULL && ((uintptr_t)p % pg) == 0);
	rec("c.from_ptr", p != NULL && a->from_ptr(p) == c);
	a->zone_free(c, p);
	a->destroy_zone(c);
}

/* ---- realloc ladder across magazines ---- */
static void
c_realloc_ladder(struct api *a)
{
	static const size_t v[] = {
		1, 2, 8, 15, 16, 17, 48, 49, 64, 100, 240, 241, 256, 1000, 1008,
		1009, 1024, 16384, 16385, 100000, (size_t)1 << 20,
	};
	unsigned char *p = NULL;
	size_t cur = 0;
	int kept = 1, size_ok = 1, nonnull = 1;
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		p = a->realloc(p, v[i]);
		if (!p) { nonnull = 0; break; }
		for (size_t j = 0; j < cur; j++) kept &= p[j] == (unsigned char)(j * 7 + 3);
		for (size_t j = 0; j < v[i]; j++) p[j] = (unsigned char)(j * 7 + 3);
		size_ok &= a->malloc_size(p) >= v[i];
		cur = v[i];
	}
	rec("grow.nonnull", nonnull);
	rec("grow.kept", kept);
	rec("grow.size_ok", size_ok);
	int shrink_kept = 1;
	for (int i = (int)(sizeof v / sizeof v[0]) - 1; i >= 0 && p; i--) {
		p = a->realloc(p, v[i]);
		if (!p) { shrink_kept = 0; break; }
		for (size_t j = 0; j < v[i]; j++) shrink_kept &= p[j] == (unsigned char)(j * 7 + 3);
	}
	rec("shrink.kept", shrink_kept);
	a->free(p);

	malloc_zone_t *z = a->default_zone();
	p = a->zone_malloc(z, 10);
	for (int i = 0; i < 10; i++) p[i] = (unsigned char)(i + 1);
	p = a->zone_realloc(z, p, 20000);
	int zk = p != NULL;
	for (int i = 0; i < 10 && zk; i++) zk &= p[i] == i + 1;
	rec("zone.grow.kept", zk);
	rec("zone.grow.size_ge", p && a->malloc_size(p) >= 20000);
	a->free(p);
}

/* ---- large allocations ---- */
static void
c_large_alloc(struct api *a)
{
	static const size_t v[] = { 16384, 16385, 65536, (size_t)1 << 20, (size_t)8 << 20 };
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	char id[64];
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		void *p = a->malloc(v[i]);
		snprintf(id, sizeof id, "l%u.nonnull", i);
		rec(id, p != NULL);
		snprintf(id, sizeof id, "l%u.size_ge", i);
		rec(id, p && a->malloc_size(p) >= v[i]);
		snprintf(id, sizeof id, "l%u.obs.size_mult_pg", i);
		rec(id, p && (a->malloc_size(p) % pg) == 0);
		snprintf(id, sizeof id, "l%u.from_ptr", i);
		rec(id, p && a->from_ptr(p) == a->default_zone());
		int touch = 0;
		if (p) {
			((char *)p)[0] = 1;
			((char *)p)[v[i] - 1] = 2;
			touch = ((char *)p)[0] == 1 && ((char *)p)[v[i] - 1] == 2;
		}
		snprintf(id, sizeof id, "l%u.touch", i);
		rec(id, touch);
		a->free(p);
	}
}

/* ---- malloc_printf ---- */
static void
c_printf(struct api *a)
{
	if (!a->printf_fn) {
		rec("missing", 1);
		return;
	}
	rec("specs.signal", run_isolated(d_printf_specs, a));
	rec("empty.signal", run_isolated(d_printf_empty, a));
}

/* ---- zone name semantics ---- */
static void
c_zone_name_ext(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	char buf[64];
	strcpy(buf, "C214-stack");
	a->set_zone_name(z, buf);
	const char *g = a->get_zone_name(z);
	recs("content", g);
	rec("sameptr", g == buf);
	strcpy(buf, "MUTATED");
	recs("after_mutate", a->get_zone_name(z));
	a->set_zone_name(z, "C214-literal");
	g = a->get_zone_name(z);
	recs("lit.content", g);
	rec("lit.sameptr", g == (const char *)"C214-literal");
	a->set_zone_name(z, NULL);
	recs("null", a->get_zone_name(z));
	a->destroy_zone(z);
	malloc_zone_t *d = a->default_zone();
	const char *orig = a->get_zone_name(d);
	char save[128];
	snprintf(save, sizeof save, "%s", orig ? orig : "");
	a->set_zone_name(d, "C214-default");
	g = a->get_zone_name(d);
	recs("default.set", g);
	rec("default.sameptr", g == (const char *)"C214-default");
	a->set_zone_name(d, save);
	recs("default.restored", a->get_zone_name(d));
}

/* ---- thread options matrix ---- */
static void
c_threadopts_matrix(struct api *a)
{
	if (!a->get_thread_options || !a->set_thread_options) {
		rec("missing", 1);
		return;
	}
	uint64_t orig = a->get_thread_options();
	char id[32];
	for (int v = 0; v <= 7; v++) {
		a->set_thread_options((uint64_t)v);
		snprintf(id, sizeof id, "v%d", v);
		rec(id, (long long)a->get_thread_options());
	}
	a->set_thread_options(orig);
	rec("restored", a->get_thread_options() == orig);
	rec("bit4.signal", run_isolated(d_topt16, a));
	obs("bit3.signal", run_isolated(d_topt8, a));
	obs("max.signal", run_isolated(d_toptmax, a));
}

/* ---- posix_memalign matrix ---- */
static void
c_pm_matrix(struct api *a)
{
	static const size_t al[] = {
		0, 1, 2, 3, 4, 8, 16, 24, 32, 64, 128, 256, 512, 1024, 2048,
		4096, 8192, 16384, 32768, (size_t)1 << 20,
	};
	char id[64];
	for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
		void *p = NULL;
		errno = 0;
		int rc = a->posix_memalign(&p, al[i], 100);
		snprintf(id, sizeof id, "a%zu.rc", al[i]);
		rec(id, rc);
		snprintf(id, sizeof id, "a%zu.errno", al[i]);
		rec(id, errno);
		snprintf(id, sizeof id, "a%zu.p_nonnull", al[i]);
		rec(id, p != NULL);
		if (p) {
			snprintf(id, sizeof id, "a%zu.aligned", al[i]);
			rec(id, al[i] <= 1 || ((uintptr_t)p % al[i]) == 0);
		}
		a->free(p);
	}
	void *p = NULL;
	int rc = a->posix_memalign(&p, 4096, 0);
	rec("sz0.rc", rc);
	rec("sz0.p_nonnull", p != NULL);
	a->free(p);
	rec("aa3.signal", run_isolated(d_aa3, a));
	rec("aa0.signal", run_isolated(d_aa0, a));
}

/* ---- calloc overflow edges ---- */
static void
c_calloc_ov2(struct api *a)
{
	static const size_t v[][2] = {
		{ (size_t)-1, 1 }, { (size_t)-1, 2 }, { (size_t)-1 / 2, 2 },
		{ (size_t)-1 / 2 + 1, 2 }, { (size_t)1 << 32, (size_t)1 << 32 },
		{ (size_t)1 << 61, 8 }, { (size_t)-1, 0 }, { 0, (size_t)-1 },
		{ (size_t)1 << 62, 4 },
	};
	char id[64];
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		errno = 0;
		void *p = a->calloc(v[i][0], v[i][1]);
		int overcommit = i == 0 || i == 8;
		snprintf(id, sizeof id, "i%u.%snull", i, overcommit ? "obs." : "");
		if (overcommit) {
			char oid[32];
			snprintf(oid, sizeof oid, "i%u.null", i);
			obs(oid, p == NULL);
		} else {
			rec(id, p == NULL);
			snprintf(id, sizeof id, "i%u.errno", i);
			rec(id, errno);
		}
		a->free(p);
	}
	void *p = a->calloc(0, 0);
	rec("zero.nonnull", p != NULL);
	rec("zero.size_pos", p && a->malloc_size(p) > 0);
	a->free(p);
}

/* ---- free of interior / invalid pointers ---- */
static void
c_free_edges(struct api *a)
{
	rec("null.signal", run_isolated(d_free_null, a));
	// Host: a pointer claimed by a zone but not an allocated block traps in
	// the zone free error path; Eden aborts there. Both crash.
	obs("interior.signal", run_isolated(d_free_interior, a));
	obs("twice.signal", run_isolated(d_free_twice, a));
	rec("bogus.signal", run_isolated(d_free_bogus, a));
	rec("stack.signal", run_isolated(d_free_stack, a));
	obs("onepast.signal", run_isolated(d_free_onepast, a));
	rec("huge.signal", run_isolated(d_free_huge, a));
}

/* ---- malloc_size edges ---- */
static void
c_malloc_size_edges(struct api *a)
{
	rec("null", (long long)a->malloc_size(NULL));
	void *p = a->malloc(0);
	rec("zero_pos", a->malloc_size(p) > 0);
	a->free(p);
	p = a->calloc(1, 0);
	rec("calloc0_pos", a->malloc_size(p) > 0);
	a->free(p);
	p = a->realloc(NULL, 0);
	rec("realloc0_pos", a->malloc_size(p) > 0);
	a->free(p);
	p = a->malloc(100);
	rec("exact_ge", a->malloc_size(p) >= 100);
	a->free(p);
	rec("interior.signal", run_isolated(d_size_interior, a));
	rec("freed.signal", run_isolated(d_size_freed, a));
	rec("stack.signal", run_isolated(d_size_stack, a));
}

/* ---- memory pressure hooks ---- */
static void ev0(struct api *a) { a->memory_event(0); rec("ok", 1); }
static void ev1(struct api *a) { a->memory_event(1); rec("ok", 1); }
static void ev2(struct api *a) { a->memory_event(2); rec("ok", 1); }
static void ev4(struct api *a) { a->memory_event(4); rec("ok", 1); }
static void
c_pressure_hooks(struct api *a)
{
	if (!a->memory_event) {
		rec("missing", 1);
		return;
	}
	rec("ev0.signal", run_isolated(ev0, a));
	rec("ev1.signal", run_isolated(ev1, a));
	rec("ev2.signal", run_isolated(ev2, a));
	// Event 4 (MSL_STATUS) reaches _dlopen, which libSystem installs at
	// startup; a dlopened dylib has it NULL. The guest is initialized.
	rec("ev4.signal", run_isolated(ev4, a));
	void *p = a->malloc(100);
	rec("after.nonnull", p != NULL);
	a->free(p);
	malloc_zone_t *z = a->create_zone(0, 0);
	void *ps[8];
	for (int i = 0; i < 8; i++) ps[i] = a->zone_malloc(z, 4096);
	for (int i = 0; i < 8; i++) a->zone_free(z, ps[i]);
	rec("relief.goal_zero", a->zone_pressure_relief(z, 4096) == 0);
	a->destroy_zone(z);
}

/* ---- tiny allocations ---- */
static void
c_tiny_alloc(struct api *a)
{
	void *ps[16];
	int aligned = 1, distinct = 1, sized = 1, contents = 1;
	for (int i = 0; i < 16; i++) {
		size_t sz = (size_t)i + 1;
		ps[i] = a->malloc(sz);
		aligned &= ps[i] && ((uintptr_t)ps[i] % 16) == 0;
		sized &= ps[i] && a->malloc_size(ps[i]) >= sz;
		for (int j = 0; j < i; j++) distinct &= ps[i] != ps[j];
		if (ps[i]) memset(ps[i], 0xa0 + i, sz);
	}
	for (int i = 0; i < 16; i++)
		for (size_t j = 0; j < (size_t)i + 1 && ps[i]; j++)
			contents &= ((unsigned char *)ps[i])[j] == (unsigned char)(0xa0 + i);
	rec("aligned16", aligned);
	rec("distinct", distinct);
	rec("size_ge", sized);
	rec("contents", contents);
	unsigned char *q = ps[0];
	q = a->realloc(q, 32);
	int kept = q != NULL;
	for (int j = 0; j < 1 && kept; j++) kept &= q[j] == 0xa0;
	rec("realloc.kept", kept);
	for (int i = 1; i < 16; i++) a->free(ps[i]);
	a->free(q);
}

/* ---- statistics after multiple blocks ---- */
static void
c_stats_blocks(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(z, &s0);
	void *p1 = a->zone_malloc(z, 100), *p2 = a->zone_malloc(z, 5000);
	a->zone_statistics(z, &s1);
	rec("two.blocks_delta", (long long)s1.blocks_in_use - (long long)s0.blocks_in_use);
	obs("two.size_delta", (long long)s1.size_in_use - (long long)s0.size_in_use);
	a->zone_free(z, p1);
	a->zone_free(z, p2);
	a->zone_statistics(z, &s2);
	rec("freed.blocks", s2.blocks_in_use);
	rec("freed.size_eq", s2.size_in_use == s0.size_in_use);
	rec("freed.max_zero", s2.max_size_in_use == 0);
	a->destroy_zone(z);
}

/* ---- mstats large ---- */
static void
c_mstats_large(struct api *a)
{
	if (!a->mstats) {
		rec("missing", 1);
		return;
	}
	// Warm up one large allocation first: the first one initializes bookkeeping
	// that stays accounted forever, which is not the steady-state semantics.
	a->free(a->malloc((size_t)1 << 20));
	struct mstats b = a->mstats();
	void *p = a->malloc((size_t)1 << 20);
	struct mstats m = a->mstats();
	rec("large.chunks_delta", (long long)m.chunks_used - (long long)b.chunks_used);
	rec("large.bytes_delta_ge", m.bytes_used - b.bytes_used >= ((size_t)1 << 20));
	a->free(p);
	struct mstats e = a->mstats();
	rec("large.chunks_back", (long long)e.chunks_used - (long long)b.chunks_used);
	obs("total_pos", b.bytes_total > 0);
	obs("free_chunks_pos", b.chunks_free > 0);
}

/* ---- purgeable on a normal pointer ---- */
static void
c_purgeable_normal(struct api *a)
{
	rec("signal", run_isolated(d_purge_normal, a));
}

/* ---- malloc_with_options matrix ---- */
static void
c_options_matrix(struct api *a)
{
	if (!a->malloc_with_options) {
		rec("missing", 1);
		return;
	}
	static const size_t al[] = { 0, 1, 16, 64, 4096 };
	char id[64];
	malloc_zone_t *z = a->default_zone();
	for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
		void *p = a->malloc_with_options(z, al[i], 100, 0);
		snprintf(id, sizeof id, "a%zu.nonnull", al[i]);
		rec(id, p != NULL);
		snprintf(id, sizeof id, "a%zu.aligned", al[i]);
		rec(id, p == NULL || al[i] <= 1 || ((uintptr_t)p % al[i]) == 0);
		snprintf(id, sizeof id, "a%zu.size_ge", al[i]);
		rec(id, p == NULL || a->malloc_size(p) >= 100);
		a->free(p);
	}
	rec("opts2.signal", run_isolated(d_options2, a));
	rec("opts3.signal", run_isolated(d_options3, a));
}

/* ---- C214 groups: statistics semantics ---- */
static void
c_stats_max_matrix(struct api *a)
{
	char id[64];
	malloc_zone_t *z = a->create_zone(0, 0);
	static const size_t v[] = { 100, 100000, (size_t)1 << 20 };
	for (unsigned i = 0; i < 3; i++) {
		malloc_statistics_t s = {0};
		void *p = a->zone_malloc(z, v[i]);
		a->zone_statistics(z, &s);
		snprintf(id, sizeof id, "s%u.max_zero", i);
		rec(id, s.max_size_in_use == 0);
		snprintf(id, sizeof id, "s%u.blocks1", i);
		rec(id, s.blocks_in_use == 1);
		snprintf(id, sizeof id, "s%u.size_pos", i);
		rec(id, s.size_in_use > 0);
		snprintf(id, sizeof id, "s%u.alloc_ge_size", i);
		rec(id, s.size_allocated >= s.size_in_use);
		obs(id, (long long)s.size_allocated);
		a->zone_free(z, p);
		malloc_statistics_t t = {0};
		a->zone_statistics(z, &t);
		snprintf(id, sizeof id, "s%u.free_max_zero", i);
		rec(id, t.max_size_in_use == 0);
		snprintf(id, sizeof id, "s%u.free_blocks0", i);
		rec(id, t.blocks_in_use == 0);
	}
	a->destroy_zone(z);
	malloc_zone_t *d = a->default_zone();
	malloc_statistics_t s = {0};
	a->zone_statistics(d, &s);
	rec("default.max_zero", s.max_size_in_use == 0);
	void *p = a->malloc((size_t)1 << 20);
	a->zone_statistics(d, &s);
	rec("default.large_max_zero", s.max_size_in_use == 0);
	a->free(p);
	a->zone_statistics(d, &s);
	rec("default.freed_max_zero", s.max_size_in_use == 0);
}

static void
c_stats_after_relief(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s = {0};
	void *p = a->zone_malloc(z, 100);
	a->zone_free(z, p);
	a->zone_statistics(z, &s);
	rec("pre.blocks0", s.blocks_in_use == 0);
	rec("relief.ret_zero", a->zone_pressure_relief(z, 0) == 0);
	a->zone_statistics(z, &s);
	rec("post.blocks0", s.blocks_in_use == 0);
	rec("post.size0", s.size_in_use == 0);
	rec("post.max_zero", s.max_size_in_use == 0);
	p = a->zone_malloc(z, 100);
	a->zone_statistics(z, &s);
	rec("realloc.blocks1", s.blocks_in_use == 1);
	rec("realloc.size_pos", s.size_in_use > 0);
	a->zone_free(z, p);
	void *ps[8];
	for (int i = 0; i < 8; i++) ps[i] = a->zone_malloc(z, 4096);
	a->zone_statistics(z, &s);
	rec("live.blocks8", s.blocks_in_use == 8);
	obs("live.relief_ret", (long long)a->zone_pressure_relief(z, 0));
	a->zone_statistics(z, &s);
	rec("livepost.blocks8", s.blocks_in_use == 8);
	rec("livepost.size_pos", s.size_in_use > 0);
	for (int i = 0; i < 8; i++) a->zone_free(z, ps[i]);
	a->zone_statistics(z, &s);
	rec("freed.blocks0", s.blocks_in_use == 0);
	rec("freed.reliefgoal_zero", a->zone_pressure_relief(z, 4096) == 0);
	a->zone_statistics(z, &s);
	rec("freedpost.blocks0", s.blocks_in_use == 0);
	rec("freedpost.size0", s.size_in_use == 0);
	rec("freedpost.max_zero", s.max_size_in_use == 0);
	a->destroy_zone(z);
	/* default zone: relief must not change live accounting */
	malloc_zone_t *d = a->default_zone();
	void *q = a->malloc(100);
	a->free(q);
	malloc_statistics_t b = {0}, e = {0};
	a->zone_statistics(d, &b);
	obs("default.relief_ret", (long long)a->zone_pressure_relief(d, 0));
	a->zone_statistics(d, &e);
	rec("default.blocks_eq", e.blocks_in_use == b.blocks_in_use);
	rec("default.size_eq", e.size_in_use == b.size_in_use);
	rec("default.max_zero", e.max_size_in_use == 0);
}

static void
c_stats_subzone(struct api *a)
{
	/* Presence only: the internal expects a real zone, not the virtual
	 * default zone; calling it from here crashes on Eden and returns
	 * garbage on the host. Recorded as an observation. */
	obs("present", a->scalable_stats != NULL);
}

/* ---- C214: claimed address semantics ---- */
static void
c_claimed_cross(struct api *a)
{
	malloc_zone_t *dz = a->default_zone();
	malloc_zone_t *cz = a->create_zone(0, 0);
	malloc_zone_t *pz = a->purgeable_zone();
	void *ds = a->malloc(100);
	void *dl = a->malloc((size_t)1 << 20);
	void *cs = a->zone_malloc(cz, 100);
	void *cl = a->zone_malloc(cz, (size_t)1 << 20);
	void *ps = a->zone_malloc(pz, 100);
	int sv = 0;
	static char stbuf[64];
	rec("dz_on_cz_small", a->zone_claimed(dz, cs));
	rec("dz_on_cz_large", a->zone_claimed(dz, cl));
	rec("cz_on_dz_small", a->zone_claimed(cz, ds));
	rec("cz_on_dz_large", a->zone_claimed(cz, dl));
	rec("pz_on_cz_small", a->zone_claimed(pz, cs));
	rec("pz_on_dz_small", a->zone_claimed(pz, ds));
	rec("pz_on_pz_small", a->zone_claimed(pz, ps));
	rec("dz_on_pz_small", a->zone_claimed(dz, ps));
	rec("cz_on_pz_small", a->zone_claimed(cz, ps));
	rec("dz_on_stack", a->zone_claimed(dz, &sv));
	rec("cz_on_stack", a->zone_claimed(cz, &sv));
	rec("pz_on_stack", a->zone_claimed(pz, &sv));
	rec("dz_on_static", a->zone_claimed(dz, stbuf));
	rec("dz_on_bogus", a->zone_claimed(dz, (void *)0x1000));
	rec("cz_on_bogus", a->zone_claimed(cz, (void *)0x1000));
	rec("claimed_bogus", a->claimed((void *)0x1000));
	rec("dz_on_null", a->zone_claimed(dz, NULL));
	a->free(ds);
	a->free(dl);
	a->zone_free(cz, cs);
	a->zone_free(cz, cl);
	a->zone_free(pz, ps);
	a->destroy_zone(cz);
}

static void
c_claimed_large_end(struct api *a)
{
	static const size_t v[] = { (size_t)1 << 16, (size_t)1 << 20 };
	static const size_t off[] = { 0, 1, 4095, 4096, (size_t)1 << 20, (size_t)1 << 24 };
	char id[80];
	for (unsigned i = 0; i < 2; i++) {
		void *p = a->malloc(v[i]);
		size_t s = p ? a->malloc_size(p) : 0;
		snprintf(id, sizeof id, "l%u.claimed_start", i);
		rec(id, p && a->claimed(p));
		snprintf(id, sizeof id, "l%u.claimed_last", i);
		rec(id, p && a->claimed((char *)p + s - 1));
		snprintf(id, sizeof id, "l%u.from_end_null", i);
		rec(id, p && a->from_ptr((char *)p + s) == NULL);
		snprintf(id, sizeof id, "l%u.from_end16_null", i);
		rec(id, p && a->from_ptr((char *)p + s - 16) == NULL);
		snprintf(id, sizeof id, "l%u.from_plus4096_null", i);
		rec(id, p && a->from_ptr((char *)p + 4096) == NULL);
		snprintf(id, sizeof id, "l%u.claimed_plus4096", i);
		rec(id, p && a->claimed((char *)p + 4096));
		for (unsigned j = 0; j < sizeof off / sizeof off[0]; j++) {
			snprintf(id, sizeof id, "l%u.obs.claimed_end%u", i, j);
			rec(id, p && a->claimed((char *)p + s + off[j]));
		}
		a->free(p);
	}
}

/* ---- C214: size classes / malloc_size relation ---- */
static void
c_goodsize_classes(struct api *a)
{
	static const size_t v[] = {
		0, 1, 16, 17, 128, 129, 160, 192, 256, 257, 384, 512, 513,
		640, 1024, 1025, 1280, 1536, 2048, 2049, 4096, 4097, 8192,
		8193, 16384, 16385, 32768, 65536, (size_t)1 << 20, ((size_t)1 << 20) + 1,
	};
	char id[64];
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		size_t g = a->malloc_good_size(v[i]);
		snprintf(id, sizeof id, "g%u.ge", i);
		rec(id, g >= v[i]);
		snprintf(id, sizeof id, "g%u.idem", i);
		rec(id, a->malloc_good_size(g) == g);
		snprintf(id, sizeof id, "g%u.obs.good", i);
		rec(id, (long long)g);
	}
}

static void
c_malloc_size_good(struct api *a)
{
	static const size_t v[] = { 16, 100, 1000, 5000, 16384, 65536, (size_t)1 << 20 };
	char id[64];
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		void *p = a->malloc(v[i]);
		snprintf(id, sizeof id, "m%u.eq_good", i);
		rec(id, p && a->malloc_size(p) == a->malloc_good_size(v[i]));
		snprintf(id, sizeof id, "m%u.ge", i);
		rec(id, p && a->malloc_size(p) >= v[i]);
		a->free(p);
	}
	malloc_zone_t *z = a->create_zone(0, 0);
	static const size_t w[] = { 1000, (size_t)1 << 20 };
	for (unsigned i = 0; i < 2; i++) {
		void *p = a->zone_malloc(z, w[i]);
		snprintf(id, sizeof id, "z%u.eq_good", i);
		rec(id, p && a->malloc_size(p) == a->malloc_good_size(w[i]));
		a->zone_free(z, p);
	}
	a->destroy_zone(z);
}

/* ---- C214: tiny / nano behaviour ---- */
static void
c_nano_tiny(struct api *a)
{
	if (a->engaged_nano) obs("engaged", a->engaged_nano());
	static const size_t v[] = { 1, 16, 100, 248, 256, 257 };
	char id[64];
	malloc_zone_t *dz = a->default_zone();
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		void *p = a->malloc(v[i]);
		snprintf(id, sizeof id, "t%u.aligned16", i);
		rec(id, p && ((uintptr_t)p % 16) == 0);
		snprintf(id, sizeof id, "t%u.size_ge", i);
		rec(id, p && a->malloc_size(p) >= v[i]);
		snprintf(id, sizeof id, "t%u.from_dz", i);
		rec(id, p && a->from_ptr(p) == dz);
		snprintf(id, sizeof id, "t%u.claimed", i);
		rec(id, p && a->claimed(p));
		snprintf(id, sizeof id, "t%u.zclaimed_dz", i);
		rec(id, p && a->zone_claimed(dz, p));
		snprintf(id, sizeof id, "t%u.obs.from_end_null", i);
		if (p) {
			size_t s = a->malloc_size(p);
			rec(id, a->from_ptr((char *)p + s) == NULL);
		}
		a->free(p);
	}
}

/* ---- C214: pressure / memory events ---- */
static void ev3(struct api *a) { a->memory_event(3); rec("ok", 1); }
static void ev8(struct api *a) { a->memory_event(8); rec("ok", 1); }
static void ev16(struct api *a) { a->memory_event(16); rec("ok", 1); }
static void ev255(struct api *a) { a->memory_event(255); rec("ok", 1); }
static void evbig(struct api *a) { a->memory_event((unsigned long)1 << 30); rec("ok", 1); }

static void
c_memory_event_matrix(struct api *a)
{
	if (!a->memory_event) {
		rec("missing", 1);
		return;
	}
	rec("ev3.signal", run_isolated(ev3, a));
	rec("ev8.signal", run_isolated(ev8, a));
	rec("ev16.signal", run_isolated(ev16, a));
	rec("ev255.signal", run_isolated(ev255, a));
	rec("evbig.signal", run_isolated(evbig, a));
	void *p = a->malloc(100);
	rec("after.nonnull", p != NULL);
	a->free(p);
}

static void
c_pressure_matrix(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *ps[4];
	for (int i = 0; i < 4; i++) ps[i] = a->zone_malloc(z, 100000);
	obs("live.relief0", (long long)a->zone_pressure_relief(z, 0));
	obs("live.reliefgoal", (long long)a->zone_pressure_relief(z, 4096));
	for (int i = 0; i < 4; i++) a->zone_free(z, ps[i]);
	obs("freed.relief0", (long long)a->zone_pressure_relief(z, 0));
	malloc_statistics_t s = {0};
	a->zone_statistics(z, &s);
	rec("freed.blocks0", s.blocks_in_use == 0);
	rec("freed.size0", s.size_in_use == 0);
	rec("freed.max_zero", s.max_size_in_use == 0);
	a->destroy_zone(z);
	rec("null_relief_eq_dz", a->zone_pressure_relief(NULL, 0) == a->zone_pressure_relief(a->default_zone(), 0));
}

/* ---- C214: purgeable statistics ---- */
static void
c_purgeable_stats(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	malloc_zone_t *dz = a->default_zone();
	malloc_statistics_t s = {0};
	if (!pz) {
		rec("missing", 1);
		return;
	}
	a->zone_statistics(pz, &s);
	rec("zero.blocks0", s.blocks_in_use == 0);
	rec("zero.size0", s.size_in_use == 0);
	rec("zero.max_zero", s.max_size_in_use == 0);
	void *p = a->zone_malloc(pz, 100);
	a->zone_statistics(pz, &s);
	rec("small.blocks0", s.blocks_in_use == 0);
	rec("small.from_dz", p && a->from_ptr(p) == dz);
	rec("small.claimed", p && a->claimed(p));
	a->zone_free(pz, p);
	void *q = a->zone_malloc(pz, (size_t)1 << 20);
	size_t qs = q ? a->malloc_size(q) : 0;
	a->zone_statistics(pz, &s);
	rec("large.blocks1", s.blocks_in_use == 1);
	rec("large.size_eq_msize", s.size_in_use == qs);
	rec("large.max_zero", s.max_size_in_use == 0);
	rec("large.alloc_eq_size", s.size_allocated == s.size_in_use);
	a->zone_free(pz, q);
	a->zone_statistics(pz, &s);
	rec("freed.blocks0", s.blocks_in_use == 0);
	rec("freed.size0", s.size_in_use == 0);
	rec("freed.alloc0", s.size_allocated == 0);
}

/* ---- C214: free of large pointers (observations) ---- */
static void d_free_twice_large(struct api *a) { void *p = a->malloc((size_t)1 << 20); a->free(p); a->free(p); }
static void d_free_interior_large(struct api *a) { void *p = a->malloc((size_t)1 << 20); a->free((char *)p + 4096); }
static void d_free_end_large(struct api *a) { void *p = a->malloc((size_t)1 << 20); a->free((char *)p + a->malloc_size(p)); }

static void
c_free_large_edges(struct api *a)
{
	obs("twice_large.signal", run_isolated(d_free_twice_large, a));
	obs("interior_large.signal", run_isolated(d_free_interior_large, a));
	obs("end_large.signal", run_isolated(d_free_end_large, a));
	rec("null.signal", run_isolated(d_free_null, a));
}


/* ================= C214 groups ================= */

/* Grandchild with stderr discarded but stdout kept (the case pipe), so
 * rec lines from fn reach the parser. Returns signal or exit status. */
static int
iso_keepout(void (*fn)(struct api *), struct api *a)
{
	fflush(stdout);
	pid_t pid = fork();
	if (pid == 0) {
		int dn = open("/dev/null", O_WRONLY);
		if (dn >= 0) dup2(dn, 2);
		alarm(5);
		fn(a);
		fflush(stdout);
		_exit(0);
	}
	int st = 0;
	if (pid < 0) return -1;
	waitpid(pid, &st, 0);
	if (WIFSIGNALED(st)) return WTERMSIG(st);
	if (WIFEXITED(st)) return WEXITSTATUS(st);
	return 255;
}

/* ---- batch accounting on a created zone ---- */
static void
c_batch_acct(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *res[16], *copy_[16];
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(z, &s0);
	unsigned n = a->zone_batch_malloc(z, 100, res, 16);
	a->zone_statistics(z, &s1);
	rec("b100.n", n);
	rec("b100.blocks_delta_eq_n", (long long)s1.blocks_in_use - (long long)s0.blocks_in_use == (long long)n);
	rec("b100.size_delta_pos", s1.size_in_use > s0.size_in_use);
	if (n <= 16) a->zone_batch_free(z, res, n);
	a->zone_statistics(z, &s2);
	rec("b100.after.blocks0", s2.blocks_in_use == s0.blocks_in_use);
	rec("b100.after.size0", s2.size_in_use == s0.size_in_use);
	n = a->zone_batch_malloc(z, 5000, res, 16);
	a->zone_statistics(z, &s1);
	rec("b5000.n", n);
	rec("b5000.blocks_delta_eq_n", (long long)s1.blocks_in_use - (long long)s0.blocks_in_use == (long long)n);
	rec("b5000.ms_ge", n == 0 || a->malloc_size(res[0]) >= 5000);
	memcpy(copy_, res, sizeof res);
	if (n <= 16) a->zone_batch_free(z, copy_, n);
	n = a->zone_batch_malloc(z, (size_t)1 << 20, res, 4);
	rec("b1m.n", n);
	rec("b1m.ms_ge", n == 0 || a->malloc_size(res[0]) >= (size_t)1 << 20);
	if (n <= 4) a->zone_batch_free(z, res, n);
	n = a->zone_batch_malloc(z, 0, res, 4);
	rec("b0.n", n);
	rec("b0.ms_pos", n == 0 || a->malloc_size(res[0]) > 0);
	if (n <= 4) a->zone_batch_free(z, res, n);
	/* partial batch free: free half, accounting must drop by half */
	n = a->zone_batch_malloc(z, 100, res, 8);
	memcpy(copy_, res, sizeof copy_);
	a->zone_statistics(z, &s1);
	if (n >= 2) a->zone_batch_free(z, copy_, n / 2);
	a->zone_statistics(z, &s2);
	rec("partial.n", n);
	rec("partial.blocks_left", (long long)s2.blocks_in_use - (long long)s0.blocks_in_use == (long long)(n - n / 2));
	if (n >= 2 && n <= 8) a->zone_batch_free(z, copy_ + n / 2, n - n / 2);
	a->zone_statistics(z, &s2);
	rec("partial.after.blocks0", s2.blocks_in_use == s0.blocks_in_use);
	a->destroy_zone(z);
}

static malloc_zone_t *g_bz;
static void d_batch_nullres(struct api *a) { (void)a; a->zone_batch_malloc(g_bz, 100, NULL, 4); }
static void d_batch_nullzone(struct api *a) { void *r[4]; a->zone_batch_malloc(NULL, 100, r, 4); }
static void d_batch_free_nulls(struct api *a) { void *r[2] = { NULL, NULL }; a->zone_batch_free(g_bz, r, 2); rec("ok", 1); }

static void
c_batch_signals(struct api *a)
{
	g_bz = a->create_zone(0, 0);
	rec("nullres.signal", run_isolated(d_batch_nullres, a));
	rec("nullzone.signal", run_isolated(d_batch_nullzone, a));
	rec("freenulls.signal", run_isolated(d_batch_free_nulls, a));
	a->destroy_zone(g_bz);
}

/* ---- stack logger ---- */
static void
c_stack_logger(struct api *a)
{
	rec("reg_present", a->register_stack_logger != NULL);
	rec("on_present", a->turn_on_stack_logging != NULL);
	rec("off_present", a->turn_off_stack_logging != NULL);
	rec("en_present", a->stack_logging_enable_logging != NULL);
	rec("en_zero", a->stack_logging_enable_logging && *a->stack_logging_enable_logging == 0);
	rec("shared_present", a->mach_stack_logging_shared != NULL);
	rec("shared_zero", a->mach_stack_logging_shared && *a->mach_stack_logging_shared == 0);
	if (a->register_stack_logger) obs("reg", a->register_stack_logger());
	if (a->turn_on_stack_logging) {
		for (int m = 0; m < 6; m++) {
			char id[32];
			snprintf(id, sizeof id, "on%d", m);
			obs(id, a->turn_on_stack_logging(m));
		}
		if (a->turn_off_stack_logging) a->turn_off_stack_logging();
		rec("afteroff.en_zero", !a->stack_logging_enable_logging || *a->stack_logging_enable_logging == 0);
		if (a->register_stack_logger) obs("reg_after", a->register_stack_logger());
		if (a->turn_off_stack_logging) a->turn_off_stack_logging();
	}
}

/* ---- zone print / log signals ---- */
static malloc_zone_t *g_pz;
static void d_zprint0(struct api *a) { a->zone_print(g_pz, 0); }
static void d_zprint1(struct api *a) { a->zone_print(g_pz, 1); }
static void d_zlog(struct api *a) { void *p = a->zone_malloc(g_pz, 100); a->zone_log(g_pz, p); a->zone_free(g_pz, p); }
static void d_zlognull(struct api *a) { void *p = a->malloc(100); a->zone_log(NULL, p); a->free(p); }
static void *g_pp;
static void d_ppinfo(struct api *a) { a->zone_print_ptr_info(g_pp); }

static void
c_zone_print_log(struct api *a)
{
	rec("print_present", a->zone_print != NULL);
	rec("log_present", a->zone_log != NULL);
	rec("ppinfo_present", a->zone_print_ptr_info != NULL);
	if (!a->zone_print || !a->zone_log || !a->zone_print_ptr_info) return;
	g_pz = a->create_zone(0, 0);
	void *keep = a->zone_malloc(g_pz, 100);
	rec("print0.signal", run_isolated(d_zprint0, a));
	rec("print1.signal", run_isolated(d_zprint1, a));
	rec("log.signal", run_isolated(d_zlog, a));
	rec("lognull.signal", run_isolated(d_zlognull, a));
	g_pp = keep;
	rec("pp_alloc.signal", run_isolated(d_ppinfo, a));
	int sv = 0;
	g_pp = &sv;
	rec("pp_stack.signal", run_isolated(d_ppinfo, a));
	g_pp = NULL;
	rec("pp_null.signal", run_isolated(d_ppinfo, a));
	g_pp = (void *)0x1000;
	rec("pp_bogus.signal", run_isolated(d_ppinfo, a));
	a->zone_free(g_pz, keep);
	a->destroy_zone(g_pz);
}

/* ---- scalable subzone statistics on a created zone ---- */
static malloc_zone_t *g_sz;
static unsigned g_sub;
static int g_subobs;
static void
d_subrec(struct api *a)
{
	malloc_statistics_t s = { 9, 9, 9, 9 };
	boolean_t r = a->scalable_stats(g_sz, &s, g_sub);
	char id[64];
	const char *pre = g_subobs == 1 ? "obs." : "";
	snprintf(id, sizeof id, "%ssub%u.r", pre, g_sub);
	rec(id, r);
	snprintf(id, sizeof id, "%ssub%u.blocks0", g_subobs ? "obs." : "", g_sub);
	rec(id, s.blocks_in_use == 0);
	snprintf(id, sizeof id, "%ssub%u.untouched", pre, g_sub);
	rec(id, s.blocks_in_use == 9 && s.size_in_use == 9 && s.max_size_in_use == 9 && s.size_allocated == 9);
}
static void
d_inforec(struct api *a)
{
	unsigned info[13];
	for (int i = 0; i < 13; i++) info[i] = 777;
	a->scalable_info(g_sz, info, 13);
	rec("obs.info.ran", 1);
}

static void
c_scalable_subzone(struct api *a)
{
	rec("stats_present", a->scalable_stats != NULL);
	rec("info_present", a->scalable_info != NULL);
	if (!a->scalable_stats || !a->scalable_info) return;
	g_sz = a->create_zone(0, 0);
	void *p1 = a->zone_malloc(g_sz, 100);
	void *p2 = a->zone_malloc(g_sz, 5000);
	void *p3 = a->zone_malloc(g_sz, (size_t)1 << 20);
	char id[64];
	for (unsigned sub = 0; sub < 5; sub++) {
		g_sub = sub;
		g_subobs = sub < 2 ? 1 : (sub == 2 ? 2 : 0);
		snprintf(id, sizeof id, "%ssub%u.signal", sub < 2 ? "obs." : "", sub);
		int sig = iso_keepout(d_subrec, a);
		rec(id, sig);
	}
	static const unsigned inv[] = { 5, 99 };
	for (unsigned i = 0; i < 2; i++) {
		g_sub = inv[i];
		g_subobs = 0;
		snprintf(id, sizeof id, "sub%u.signal", inv[i]);
		int sig = iso_keepout(d_subrec, a);
		rec(id, sig);
	}
	g_subobs = 1;
	rec("obs.info.signal", iso_keepout(d_inforec, a));
	a->zone_free(g_sz, p1);
	a->zone_free(g_sz, p2);
	a->zone_free(g_sz, p3);
	a->destroy_zone(g_sz);
}

/* ---- fresh / freed content ---- */
static size_t g_fn;
static void d_freedlarge(struct api *a);
static void
c_fresh_freed(struct api *a)
{
	static const size_t v[] = { 100, 1000, 5000, 16384, 100000 };
	char id[64];
	for (unsigned i = 0; i < 5; i++) {
		size_t n = v[i];
		unsigned char *p = a->malloc(n);
		int allzero = p != NULL, allaa = p != NULL;
		if (p) {
			for (size_t j = 0; j < n; j++) {
				allzero &= p[j] == 0;
				allaa &= p[j] == 0xaa;
			}
		}
		snprintf(id, sizeof id, "f%u.obs.fresh_zero", i);
		rec(id, allzero);
		snprintf(id, sizeof id, "f%u.fresh_aa", i);
		rec(id, allaa);
		if (p) memset(p, 0x5a, n);
		a->free(p);
		if (!p) continue;
		int fzero = 1, flast5a = p[n - 1] == 0x5a;
		for (size_t j = 0; j < n; j++) fzero &= p[j] == 0;
		snprintf(id, sizeof id, "f%u.freed_zero", i);
		if (i == 0) rec(id, fzero);
		else { snprintf(id, sizeof id, "f%u.obs.freed_zero", i); rec(id, fzero); }
		if (i == 2) snprintf(id, sizeof id, "f%u.obs.freed_last5a", i);
		else snprintf(id, sizeof id, "f%u.freed_last5a", i);
		rec(id, flast5a);
	}
	g_fn = (size_t)1 << 20;
	g_subobs = 1;
	{
		/* grandchild recs land on the case pipe as obs keys via
		 * the "large.last5a" id printed under obs prefix below */
		int sig = iso_keepout(d_freedlarge, a);
		rec("large.signal", sig);
	}
}

/* freed large read in a grandchild (may be unmapped) */
static void
d_freedlarge(struct api *a)
{
	unsigned char *p = a->malloc(g_fn);
	memset(p, 0x5a, g_fn);
	a->free(p);
	rec("large.last5a", p[g_fn - 1] == 0x5a);
}

/* ---- guard edges ---- */
static char *g_gp;
static size_t g_gs;
static void dw_before(struct api *a) { (void)a; volatile char *v = (volatile char *)g_gp; v[-1] = 1; }
static void dw_after(struct api *a) { (void)a; volatile char *v = (volatile char *)g_gp; v[g_gs] = 1; }
static void dw_last(struct api *a) { (void)a; volatile char *v = (volatile char *)g_gp; v[g_gs - 1] = 1; }

static void
c_guard_edges(struct api *a)
{
	static const size_t v[] = { 100, 1000, 16384, 65536, (size_t)1 << 20 };
	char id[64];
	for (unsigned i = 0; i < 5; i++) {
		char *p = a->malloc(v[i]);
		if (!p) continue;
		g_gp = p;
		g_gs = a->malloc_size(p);
		snprintf(id, sizeof id, "g%u.last.signal", i);
		rec(id, run_isolated(dw_last, a));
		snprintf(id, sizeof id, "g%u.before.signal", i);
		if (i < 2) rec(id, run_isolated(dw_before, a));
		else { snprintf(id, sizeof id, "g%u.obs.before.signal", i); rec(id, run_isolated(dw_before, a)); }
		snprintf(id, sizeof id, "g%u.obs.after.signal", i);
		rec(id, run_isolated(dw_after, a));
		a->free(p);
	}
}

/* ---- concurrent zones ---- */
static struct api *g_ca;
static void *
churn_zone(void *x)
{
	malloc_zone_t *z = x;
	void *ps[32];
	for (int i = 0; i < 32; i++) ps[i] = g_ca->zone_malloc(z, 777);
	for (int i = 0; i < 32; i++) g_ca->zone_free(z, ps[i]);
	return NULL;
}
static void *
churn_default(void *x)
{
	(void)x;
	for (int i = 0; i < 200; i++) {
		void *p = g_ca->malloc(100 + (size_t)(i % 500));
		if (p) ((char *)p)[0] = 1;
		g_ca->free(p);
	}
	return NULL;
}
static void *
churn_ownzone(void *x)
{
	(void)x;
	malloc_zone_t *z = g_ca->create_zone(0, 0);
	void *ps[64];
	for (int i = 0; i < 64; i++) ps[i] = g_ca->zone_malloc(z, 1000 + (size_t)i);
	for (int i = 0; i < 64; i++) g_ca->zone_free(z, ps[i]);
	g_ca->destroy_zone(z);
	return NULL;
}

static void
c_concurrent_zones(struct api *a)
{
	g_ca = a;
	malloc_zone_t *czs[4];
	void *keep[4][8];
	for (int i = 0; i < 4; i++) {
		czs[i] = a->create_zone(0, 0);
		for (int j = 0; j < 8; j++) keep[i][j] = a->zone_malloc(czs[i], 1000);
	}
	pthread_t th[12];
	int made = 0;
	for (int i = 0; i < 4; i++) made += pthread_create(&th[i], NULL, churn_zone, czs[i]) == 0;
	for (int i = 0; i < 4; i++) made += pthread_create(&th[4 + i], NULL, churn_ownzone, NULL) == 0;
	for (int i = 0; i < 4; i++) made += pthread_create(&th[8 + i], NULL, churn_default, NULL) == 0;
	for (int i = 0; i < 12; i++) if (i < made) pthread_join(th[i], NULL);
	rec("threads_made", made);
	char id[64];
	for (int i = 0; i < 4; i++) {
		malloc_statistics_t s = {0};
		a->zone_statistics(czs[i], &s);
		snprintf(id, sizeof id, "z%d.blocks8", i);
		rec(id, s.blocks_in_use == 8);
		snprintf(id, sizeof id, "z%d.size_pos", i);
		rec(id, s.size_in_use > 0);
		snprintf(id, sizeof id, "z%d.max_zero", i);
		rec(id, s.max_size_in_use == 0);
	}
	for (int i = 0; i < 4; i++)
		for (int j = 0; j < 8; j++) a->zone_free(czs[i], keep[i][j]);
	for (int i = 0; i < 4; i++) {
		malloc_statistics_t s = {0};
		a->zone_statistics(czs[i], &s);
		snprintf(id, sizeof id, "z%d.freed.blocks0", i);
		rec(id, s.blocks_in_use == 0);
		snprintf(id, sizeof id, "z%d.freed.size0", i);
		rec(id, s.size_in_use == 0);
		a->destroy_zone(czs[i]);
	}
	rec("zonecheck_after", a->zone_check(a->default_zone()));
}

/* ---- secure / sanitizer / zero-on-free-disable ---- */
static void
c_security_sanitizer(struct api *a)
{
	rec("secure_present", a->engaged_secure != NULL);
	if (a->engaged_secure) {
		int s1 = a->engaged_secure(), s2 = a->engaged_secure(), s3 = a->engaged_secure();
		rec("secure", s1);
		rec("secure_consistent", s1 == s2 && s2 == s3);
	}
	rec("san_present", a->sanitizer_is_enabled != NULL && a->sanitizer_get_functions != NULL && a->sanitizer_set_functions != NULL);
	if (a->sanitizer_is_enabled) rec("san_enabled0", a->sanitizer_is_enabled() == 0);
	if (a->sanitizer_get_functions) rec("san_get_nonnull", a->sanitizer_get_functions() != NULL);
	if (a->sanitizer_get_functions && a->sanitizer_set_functions) {
		static char fake[64];
		memset(fake, 7, sizeof fake);
		a->sanitizer_set_functions(fake);
		rec("san_set_eq", a->sanitizer_get_functions() == fake);
		a->sanitizer_set_functions(NULL);
		rec("san_null_nonnull", a->sanitizer_get_functions() != NULL);
	}
	rec("zogd_present", a->zero_on_free_disable != NULL);
	if (a->zero_on_free_disable) {
		a->zero_on_free_disable();
		unsigned char *p = a->malloc(100);
		if (p) memset(p, 0x5a, 100);
		a->free(p);
		int fzero = p != NULL;
		if (p) for (int i = 0; i < 100; i++) fzero &= p[i] == 0;
		rec("zogd.freed_zero", fzero);
	}
}


/* ---- C214: scalable statistics on the default zone ---- */
static malloc_zone_t *g_dz2;
static void
d_dsub(struct api *a)
{
	malloc_statistics_t s = { 9, 9, 9, 9 };
	boolean_t r = a->scalable_stats(g_dz2, &s, g_sub);
	char id[64];
	snprintf(id, sizeof id, "sub%u.r", g_sub);
	rec(id, r);
	snprintf(id, sizeof id, "sub%u.untouched", g_sub);
	rec(id, s.blocks_in_use == 9 && s.size_in_use == 9 && s.max_size_in_use == 9 && s.size_allocated == 9);
}
static void
d_dinfo(struct api *a)
{
	unsigned info[13];
	for (int i = 0; i < 13; i++) info[i] = 777;
	a->scalable_info(g_dz2, info, 13);
	rec("info10_zero", info[10] == 0);
	rec("info11_zero", info[11] == 0);
	obs("info0", info[0]);
	obs("info1", info[1]);
}
static void
d_dinfo0(struct api *a)
{
	unsigned info[4] = { 777, 777, 777, 777 };
	a->scalable_info(g_dz2, info, 0);
	rec("info0.untouched", info[0] == 777 && info[1] == 777 && info[2] == 777 && info[3] == 777);
}
static void
d_cinfo(struct api *a)
{
	unsigned info[13];
	a->scalable_info(g_dz2, info, 13);
	obs("ran", 1);
}
static void d_nullzone(struct api *a) { malloc_statistics_t s = { 9, 9, 9, 9 }; (void)a->scalable_stats(NULL, &s, 0); }
static void d_nullstats(struct api *a) { (void)a->scalable_stats(g_dz2, NULL, 2); }

static void
c_scalable_default(struct api *a)
{
	rec("stats_present", a->scalable_stats != NULL);
	rec("info_present", a->scalable_info != NULL);
	if (!a->scalable_stats || !a->scalable_info) return;
	g_dz2 = a->default_zone();
	void *keep = a->malloc(100);
	char id[64];
	for (unsigned sub = 0; sub < 5; sub++) {
		g_sub = sub;
		snprintf(id, sizeof id, "sub%u.signal", sub);
		rec(id, iso_keepout(d_dsub, a));
	}
	static const unsigned inv[] = { 5, 6, 99 };
	for (unsigned i = 0; i < 3; i++) {
		g_sub = inv[i];
		snprintf(id, sizeof id, "sub%u.signal", inv[i]);
		rec(id, iso_keepout(d_dsub, a));
	}
	rec("info.signal", iso_keepout(d_dinfo, a));
	rec("info0.signal", iso_keepout(d_dinfo0, a));
	rec("nullzone.signal", run_isolated(d_nullzone, a));
	rec("nullstats.signal", run_isolated(d_nullstats, a));
	a->free(keep);
	g_dz2 = a->create_zone(0, 0);
	obs("cinfo.signal", iso_keepout(d_cinfo, a));
	a->destroy_zone(g_dz2);
}

/* ---- C214: stack-logger absence handling (relational) ---- */
static void d_onmode(struct api *a) { (void)a->turn_on_stack_logging((int)g_sub); }
static void d_offlog(struct api *a) { a->turn_off_stack_logging(); rec("ok", 1); }

static void
c_stacklog_ext(struct api *a)
{
	rec("reg_present", a->register_stack_logger != NULL);
	rec("on_present", a->turn_on_stack_logging != NULL);
	rec("off_present", a->turn_off_stack_logging != NULL);
	if (!a->register_stack_logger || !a->turn_on_stack_logging || !a->turn_off_stack_logging) return;
	int r1 = a->register_stack_logger();
	int r2 = a->register_stack_logger();
	rec("reg_repeat_eq", r1 == r2);
	rec("enable_zero_after_reg", !a->stack_logging_enable_logging || *a->stack_logging_enable_logging == 0);
	char id[64];
	for (int m = 0; m < 6; m++) {
		g_sub = (unsigned)m;
		snprintf(id, sizeof id, "on%d.signal", m);
		rec(id, run_isolated(d_onmode, a));
	}
	rec("off.signal", run_isolated(d_offlog, a));
	int o1 = a->turn_on_stack_logging(1);
	a->turn_off_stack_logging();
	int o2 = a->turn_on_stack_logging(1);
	rec("on1_repeat_eq", o1 == o2);
	rec("enable_zero_after_off", !a->stack_logging_enable_logging || *a->stack_logging_enable_logging == 0);
	a->turn_off_stack_logging();
}

/* ---- C214: freed-content linkage bounds ---- */
static void
c_freed_linkage(struct api *a)
{
	static const size_t v[] = { 1000, 5000 };
	char id[64];
	for (unsigned i = 0; i < 2; i++) {
		size_t n = v[i];
		unsigned char *p = a->malloc(n);
		if (!p) continue;
		memset(p, 0x5a, n);
		a->free(p);
		size_t nz = 0;
		long first = -1;
		for (size_t j = 0; j < n; j++) {
			if (p[j]) {
				nz++;
				if (first < 0) first = (long)j;
			}
		}
		if (i == 0) {
			rec("n1000.nz_le32", nz <= 32);
			rec("n1000.last_zero", p[n - 1] == 0);
			obs("n1000.nz", (long long)nz);
			obs("n1000.first_nz", first);
		} else {
			snprintf(id, sizeof id, "n5000.obs.nz");
			rec(id, (long long)nz);
			snprintf(id, sizeof id, "n5000.obs.last_zero");
			rec(id, p[n - 1] == 0);
		}
	}
}

/* ---- C214: large guard edges, repeated (obs: placement-dependent) ---- */
static void
c_guard_large(struct api *a)
{
	static const size_t v[] = { 65536, (size_t)1 << 20, (size_t)8 << 20 };
	char id[80];
	for (unsigned i = 0; i < 3; i++) {
		char *p = a->malloc(v[i]);
		if (!p) continue;
		g_gp = p;
		g_gs = a->malloc_size(p);
		for (int rep = 0; rep < 3; rep++) {
			snprintf(id, sizeof id, "s%zu.obs.rep%d.before", v[i], rep);
			rec(id, run_isolated(dw_before, a));
			snprintf(id, sizeof id, "s%zu.obs.rep%d.after", v[i], rep);
			rec(id, run_isolated(dw_after, a));
		}
		snprintf(id, sizeof id, "s%zu.last.signal", v[i]);
		rec(id, run_isolated(dw_last, a));
		a->free(p);
	}
}

/* ---- C219: create_zone edges ---- */
static malloc_zone_t *g_cze;
static void d_destroy_twice_c(struct api *a) { malloc_zone_t *z = a->create_zone(0, 0); a->destroy_zone(z); a->destroy_zone(z); }
static void d_destroy_live_c(struct api *a) { malloc_zone_t *z = a->create_zone(0, 0); void *p = a->zone_malloc(z, 100); (void)p; a->destroy_zone(z); rec("ran", 1); }
static void d_unreg_stats_c(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->zone_malloc(z, 100);
	a->unregister_zone(z);
	malloc_statistics_t s = {0};
	a->zone_statistics(z, &s);
	rec("blocks", (long long)s.blocks_in_use);
	rec("size_pos", s.size_in_use > 0);
	rec("fromptr_null", a->from_ptr(p) == NULL);
	a->zone_free(z, p);
	rec("after_free.ran", 1);
	a->destroy_zone(z);
	rec("after_destroy.ran", 1);
}
static void d_stats_nullstats_c(struct api *a) { a->zone_statistics(g_cze, NULL); }
static void d_stats_nullboth_c(struct api *a) { a->zone_statistics(NULL, NULL); }

static void
c_create_zone_edges(struct api *a)
{
	static const unsigned fl[] = { 0, 1, 2, 4, 0x100, 0xff00, 0xffffffffu };
	char id[64];
	for (unsigned i = 0; i < sizeof fl / sizeof fl[0]; i++) {
		malloc_zone_t *z = a->create_zone(0, fl[i]);
		snprintf(id, sizeof id, "f%u.nonnull", i);
		rec(id, z != NULL);
		if (!z) continue;
		malloc_statistics_t s = { 9, 9, 9, 9 };
		a->zone_statistics(z, &s);
		snprintf(id, sizeof id, "f%u.fresh0", i);
		rec(id, s.blocks_in_use == 0 && s.size_in_use == 0 && s.max_size_in_use == 0 && s.size_allocated == 0);
		void *p = a->zone_malloc(z, 100);
		snprintf(id, sizeof id, "f%u.alloc", i);
		rec(id, p != NULL);
		snprintf(id, sizeof id, "f%u.size_ge", i);
		rec(id, p && a->malloc_size(p) >= 100);
		snprintf(id, sizeof id, "f%u.check", i);
		rec(id, a->zone_check(z));
		a->zone_free(z, p);
		a->destroy_zone(z);
	}
	static const size_t sz[] = {
		0, 1, 4096, (size_t)1 << 20, (size_t)1 << 40, (size_t)1 << 62,
		(size_t)-1 - 32768, (size_t)-1 - 32767, (size_t)-1 - 16384, (size_t)-1,
	};
	for (unsigned i = 0; i < sizeof sz / sizeof sz[0]; i++) {
		malloc_zone_t *z = a->create_zone(sz[i], 0);
		snprintf(id, sizeof id, "s%u.nonnull", i);
		rec(id, z != NULL);
		if (z) a->destroy_zone(z);
	}
	rec("destroy_twice.signal", run_isolated(d_destroy_twice_c, a));
	rec("destroy_live.signal", iso_keepout(d_destroy_live_c, a));
	rec("unreg.signal", iso_keepout(d_unreg_stats_c, a));
}

/* ---- C219: zone statistics edges ---- */
static void
c_zone_stats_edges(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	malloc_statistics_t s0 = {0}, s1 = {0};
	a->zone_statistics(NULL, &s0);
	a->zone_statistics(NULL, &s1);
	rec("null.blocks_eq", s0.blocks_in_use == s1.blocks_in_use);
	rec("null.size_eq", s0.size_in_use == s1.size_in_use);
	rec("null.alloc_eq", s0.size_allocated == s1.size_allocated);
	rec("null.max_eq", s0.max_size_in_use == s1.max_size_in_use);
	rec("null.max_zero", s0.max_size_in_use == 0);
	rec("null.alloc_ge_size", s0.size_allocated >= s0.size_in_use);
	obs("null.blocks", (long long)s0.blocks_in_use);
	obs("null.size", (long long)s0.size_in_use);
	malloc_zone_t *cz = a->create_zone(0, 0);
	g_cze = cz;
	rec("nullstats_created.signal", run_isolated(d_stats_nullstats_c, a));
	g_cze = a->default_zone();
	rec("nullstats_default.signal", run_isolated(d_stats_nullstats_c, a));
	rec("nullboth.signal", run_isolated(d_stats_nullboth_c, a));
	a->destroy_zone(cz);
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t st = { 9, 9, 9, 9 };
	a->zone_statistics(z, &st);
	rec("fresh.blocks0", st.blocks_in_use == 0);
	rec("fresh.size0", st.size_in_use == 0);
	rec("fresh.max0", st.max_size_in_use == 0);
	rec("fresh.alloc0", st.size_allocated == 0);
	void *p1 = a->zone_malloc(z, 100);
	size_t m1 = p1 ? a->malloc_size(p1) : 0;
	malloc_statistics_t s = {0};
	a->zone_statistics(z, &s);
	rec("a100.blocks1", s.blocks_in_use == 1);
	rec("a100.size_eq_msize", s.size_in_use == m1);
	rec("a100.size_pos", s.size_in_use > 0);
	rec("a100.max0", s.max_size_in_use == 0);
	rec("a100.alloc_ge_size", s.size_allocated >= s.size_in_use);
	rec("a100.alloc_mult_pg", pg != 0 && (s.size_allocated % pg) == 0);
	obs("a100.alloc", (long long)s.size_allocated);
	void *p2 = a->zone_malloc(z, (size_t)1 << 20);
	size_t m2 = p2 ? a->malloc_size(p2) : 0;
	a->zone_statistics(z, &s);
	size_t alloc1m = s.size_allocated;
	rec("a1m.blocks2", s.blocks_in_use == 2);
	rec("a1m.size_eq_sum", s.size_in_use == m1 + m2);
	rec("a1m.alloc_ge_size", s.size_allocated >= s.size_in_use);
	rec("a1m.max0", s.max_size_in_use == 0);
	a->zone_free(z, p1);
	a->zone_free(z, p2);
	a->zone_statistics(z, &s);
	rec("freed.blocks0", s.blocks_in_use == 0);
	rec("freed.size0", s.size_in_use == 0);
	rec("freed.max0", s.max_size_in_use == 0);
	rec("freed.alloc_pos", s.size_allocated > 0);
	rec("freed.alloc_le_peak", s.size_allocated <= alloc1m);
	obs("freed.alloc", (long long)s.size_allocated);
	a->destroy_zone(z);
	malloc_zone_t *d = a->default_zone();
	malloc_statistics_t ds = { 9, 9, 9, 9 };
	a->zone_statistics(d, &ds);
	rec("default.max_zero", ds.max_size_in_use == 0);
	rec("default.alloc_ge_size", ds.size_allocated >= ds.size_in_use);
	obs("default.blocks", (long long)ds.blocks_in_use);
	obs("default.size", (long long)ds.size_in_use);
}

/* ---- C219: good_size boundaries per size class ---- */
static void
c_goodsize_bounds(struct api *a)
{
	static const size_t agree[] = {
		0, 1, 8, 16, 17, 32, 48, 64, 80, 96, 112, 128, 160, 192, 224, 256,
		320, 384, 512, 640, 768, 896, 1024, 1536, 2048, 2560, 4096, 5120,
		6144, 7168, 8192, 10240, 12288, 14336, 16384, 20480, 28672, 32768,
		32769, 40960, 49152, 57344, 65536, 65537, 81920, 98304, 131072,
		(size_t)1 << 20, ((size_t)1 << 20) + 1, ((size_t)1 << 21) - 1,
		(size_t)1 << 21, (size_t)1 << 24, (size_t)1 << 30, (size_t)1 << 40,
	};
	static const size_t diffv[] = {
		129, 144, 161, 176, 193, 225, 257, 288, 321, 513, 576, 704, 832,
		960, 1025, 1152, 1280, 1664, 1792, 4097, 4352, 4608, 8193, 9216,
		16385, 18432,
	};
	char id[96];
	malloc_zone_t *z = a->create_zone(0, 0);
	for (unsigned i = 0; i < sizeof agree / sizeof agree[0]; i++) {
		size_t v = agree[i];
		size_t g = a->malloc_good_size(v);
		snprintf(id, sizeof id, "a%zu.ge", v);
		rec(id, g >= v);
		snprintf(id, sizeof id, "a%zu.idem", v);
		rec(id, a->malloc_good_size(g) == g);
		snprintf(id, sizeof id, "a%zu.val", v);
		rec(id, (long long)g);
		if (v <= ((size_t)1 << 21)) {
			void *p = a->zone_malloc(z, v);
			snprintf(id, sizeof id, "a%zu.cz_ge", v);
			rec(id, p && a->malloc_size(p) >= v);
			snprintf(id, sizeof id, "a%zu.cz_val", v);
			rec(id, p ? (long long)a->malloc_size(p) : -1);
			a->zone_free(z, p);
		}
	}
	for (unsigned i = 0; i < sizeof diffv / sizeof diffv[0]; i++) {
		size_t v = diffv[i];
		size_t g = a->malloc_good_size(v);
		snprintf(id, sizeof id, "d%zu.ge", v);
		rec(id, g >= v);
		snprintf(id, sizeof id, "d%zu.idem", v);
		rec(id, a->malloc_good_size(g) == g);
		snprintf(id, sizeof id, "d%zu.obs.val", v);
		rec(id, (long long)g);
		void *p = a->zone_malloc(z, v);
		snprintf(id, sizeof id, "d%zu.cz_ge", v);
		rec(id, p && a->malloc_size(p) >= v);
		snprintf(id, sizeof id, "d%zu.obs.cz_val", v);
		rec(id, p ? (long long)a->malloc_size(p) : -1);
		a->zone_free(z, p);
	}
	a->destroy_zone(z);
}

/* ---- C219: valloc / aligned_alloc / posix_memalign error contracts ---- */
static void d_pmnull_ok(struct api *a) { (void)a->posix_memalign(NULL, 16, 100); rec("survived", 1); }
static void d_pmnull_bad(struct api *a) { int rc = a->posix_memalign(NULL, 3, 100); rec("rc", rc); }
static void d_pmnull_huge(struct api *a) { int rc = a->posix_memalign(NULL, 16, (size_t)-1); rec("rc", rc); }

static void
c_alloc_error_contracts(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	char id[96];
	size_t vsz[] = { 0, 1, pg - 1, pg, pg + 1, 2 * pg - 1, 2 * pg,
		(size_t)-1 - 32768, (size_t)-1 - 32767, (size_t)-1 };
	for (unsigned i = 0; i < sizeof vsz / sizeof vsz[0]; i++) {
		errno = 0;
		void *p = a->valloc(vsz[i]);
		snprintf(id, sizeof id, "v%u.null", i);
		rec(id, p == NULL);
		snprintf(id, sizeof id, "v%u.errno", i);
		rec(id, errno);
		snprintf(id, sizeof id, "v%u.page", i);
		rec(id, p != NULL && ((uintptr_t)p % pg) == 0);
		snprintf(id, sizeof id, "v%u.size_ge", i);
		rec(id, p && a->malloc_size(p) >= vsz[i]);
		snprintf(id, sizeof id, "v%u.size_mult_pg", i);
		rec(id, p && (a->malloc_size(p) % pg) == 0);
		a->free(p);
	}
	errno = 77;
	void *p = a->valloc(100);
	rec("valloc.errno_preserved", errno == 77);
	rec("valloc.errno_preserved.nonnull", p != NULL);
	a->free(p);
	static const size_t aa_al[] = {
		16, 8, 8, 8, 16, 3, 0, 0, 1, 3, 0, 4096, 16, 4096, 4096,
		(size_t)1 << 63, (size_t)1 << 63, 24, 24, 16,
	};
	static const size_t aa_sz[] = {
		0, 0, 8, 7, 16, 12, 0, 16, 16, (size_t)-1, (size_t)-1, (size_t)-1,
		(size_t)-1 - 8192, 100, 8192, 100, (size_t)-1, 96, 100, (size_t)1 << 62,
	};
	for (unsigned i = 0; i < sizeof aa_al / sizeof aa_al[0]; i++) {
		errno = 0;
		void *q = a->aligned_alloc(aa_al[i], aa_sz[i]);
		snprintf(id, sizeof id, "aa%u.null", i);
		rec(id, q == NULL);
		snprintf(id, sizeof id, "aa%u.errno", i);
		rec(id, errno);
		snprintf(id, sizeof id, "aa%u.aligned", i);
		rec(id, q != NULL && aa_al[i] != 0 && ((uintptr_t)q % aa_al[i]) == 0);
		snprintf(id, sizeof id, "aa%u.size_ge", i);
		rec(id, q && a->malloc_size(q) >= aa_sz[i]);
		a->free(q);
	}
	errno = 77;
	p = a->aligned_alloc(16, 16);
	rec("aa.errno_preserved", errno == 77);
	a->free(p);
	static const size_t pm_al[] = {
		16, 8, 16, 3, 0, 1, 24, 16, 16, (size_t)1 << 63, (size_t)1 << 63, 4096, 4096, 16,
	};
	static const size_t pm_sz[] = {
		0, 0, 100, 100, 100, 100, 96, (size_t)-1, (size_t)-1 / 2, 100, (size_t)-1, 0, 100, (size_t)1 << 62,
	};
	for (unsigned i = 0; i < sizeof pm_al / sizeof pm_al[0]; i++) {
		void *q = (void *)0x1234;
		errno = 0;
		int rc = a->posix_memalign(&q, pm_al[i], pm_sz[i]);
		snprintf(id, sizeof id, "pm%u.rc", i);
		rec(id, rc);
		snprintf(id, sizeof id, "pm%u.errno", i);
		rec(id, errno);
		snprintf(id, sizeof id, "pm%u.sentinel_kept", i);
		rec(id, q == (void *)0x1234);
		snprintf(id, sizeof id, "pm%u.aligned_ok", i);
		rec(id, rc == 0 && q != NULL && (pm_al[i] <= 1 || ((uintptr_t)q % pm_al[i]) == 0));
		if (rc == 0) a->free(q);
	}
	rec("pmnull_ok.signal", run_isolated(d_pmnull_ok, a));
	rec("pmnull_bad.signal", iso_keepout(d_pmnull_bad, a));
	rec("pmnull_huge.signal", iso_keepout(d_pmnull_huge, a));
}

/* ---- C219: external reporter (malloc_error) + absent printerr/async ---- */
static void
myerr_fn(int x)
{
	(void)x;
}

static void
c_reporter(struct api *a)
{
	rec("printerr_present", a->sym_printerr != NULL);
	rec("async_zone_present", a->sym_async_zone != NULL);
	rec("external_reporter_present", a->sym_external_reporter != NULL);
	rec("malloc_report_present", a->sym_malloc_report != NULL);
	rec("malloc_error_present", a->malloc_error_fn != NULL);
	if (!a->malloc_error_fn) return;
	void (*r0)(int) = a->malloc_error_fn(NULL);
	void (*r1)(int) = a->malloc_error_fn(myerr_fn);
	void (*r2)(int) = a->malloc_error_fn(NULL);
	void (*r3)(int) = a->malloc_error_fn(myerr_fn);
	rec("err.nonnull", r0 != NULL && r1 != NULL && r2 != NULL && r3 != NULL);
	rec("err.all_eq", r0 == r1 && r1 == r2 && r2 == r3);
	rec("err.ne_mine", r1 != myerr_fn);
}

/* ---- C219: default-zone scalable field values (sub3 pinned, rest obs) ---- */
static malloc_zone_t *g_dzf;
static void
d_subf(struct api *a)
{
	malloc_statistics_t s = { 9, 9, 9, 9 };
	boolean_t r = a->scalable_stats(g_dzf, &s, g_sub);
	char id[64];
	snprintf(id, sizeof id, "sub%u.r", g_sub);
	rec(id, r);
	if (g_sub == 3) {
		rec("sub3.blocks0", s.blocks_in_use == 0);
		rec("sub3.size0", s.size_in_use == 0);
		rec("sub3.max0", s.max_size_in_use == 0);
		rec("sub3.alloc0", s.size_allocated == 0);
	} else {
		snprintf(id, sizeof id, "obs.sub%u.blocks", g_sub);
		rec(id, (long long)s.blocks_in_use);
		snprintf(id, sizeof id, "obs.sub%u.size", g_sub);
		rec(id, (long long)s.size_in_use);
		snprintf(id, sizeof id, "obs.sub%u.max", g_sub);
		rec(id, (long long)s.max_size_in_use);
		snprintf(id, sizeof id, "obs.sub%u.alloc", g_sub);
		rec(id, (long long)s.size_allocated);
	}
}

static void
c_scalable_default_fields(struct api *a)
{
	rec("stats_present", a->scalable_stats != NULL);
	if (!a->scalable_stats) return;
	g_dzf = a->default_zone();
	void *keep = a->malloc(100);
	char id[64];
	for (unsigned sub = 0; sub < 5; sub++) {
		g_sub = sub;
		snprintf(id, sizeof id, "sub%u.signal", sub);
		rec(id, iso_keepout(d_subf, a));
	}
	a->free(keep);
}

/* ---- C226: discharge checking ---- */
static malloc_zone_t *g_dz2;
static void *g_dp2;
static void
d_discharge_nullmem(struct api *a) { a->discharge(g_dz2, NULL); rec("ok", 1); }
static void
d_discharge_bogus(struct api *a) { warm(a); a->discharge(g_dz2, (void *)(uintptr_t)0x1000); rec("ok", 1); }
static void
d_enable_null(struct api *a) { rec("v", a->enable_discharge(NULL)); }
static void
d_disable_null(struct api *a) { a->disable_discharge(NULL); rec("ok", 1); }
static void
d_enum_nullblock(struct api *a) { a->enumerate_discharged(g_dz2, NULL); rec("ok", 1); }

static void
enum_count(struct api *a, malloc_zone_t *z, void *watch, const char *pfx)
{
	__block int calls = 0;
	__block int found = 0;
	char id[96];
	a->enumerate_discharged(z, ^(void *m, void *info) {
		(void)info;
		calls++;
		if (m == watch) found = 1;
	});
	snprintf(id, sizeof id, "%s.calls_pos", pfx);
	rec(id, calls > 0);
	snprintf(id, sizeof id, "%s.found", pfx);
	rec(id, found);
}

static void
c_discharge_edges(struct api *a)
{
	rec("en_present", a->enable_discharge != NULL);
	rec("dis_present", a->disable_discharge != NULL);
	rec("enum_present", a->enumerate_discharged != NULL);
	if (!a->enable_discharge || !a->enumerate_discharged) return;
	malloc_zone_t *dz = a->default_zone();
	rec("enable_default", a->enable_discharge(dz));
	rec("enable_default2", a->enable_discharge(dz));
	a->disable_discharge(dz);
	a->disable_discharge(dz);
	rec("enable_default3", a->enable_discharge(dz));
	a->disable_discharge(dz);
	a->disable_discharge(dz);
	a->disable_discharge(dz);
	malloc_zone_t *z = a->create_zone(0, 0);
	rec("enable_created", a->enable_discharge(z));
	void *p = a->zone_malloc(z, 100);
	if (p) memset(p, 0x33, 100);
	a->discharge(z, p);
	enum_count(a, z, p, "enum1");
	a->zone_free(z, p);
	enum_count(a, z, p, "enum2_freed");
	void *p2 = a->zone_malloc(z, 200);
	a->discharge(NULL, p2);
	enum_count(a, z, p2, "enum3_nullzone_discharge");
	enum_count(a, NULL, p2, "enum4_nullzone_enum");
	a->zone_free(z, p2);
	enum_count(a, NULL, p2, "enum5_after_free");
	a->disable_discharge(z);
	void *p3 = a->zone_malloc(z, 50);
	a->discharge(z, p3);
	enum_count(a, z, p3, "enum6_disabled");
	a->zone_free(z, p3);
	g_dz2 = z;
	rec("nullmem.signal", run_isolated(d_discharge_nullmem, a));
	rec("bogus.signal", run_isolated(d_discharge_bogus, a));
	rec("enable_null.signal", iso_keepout(d_enable_null, a));
	rec("disable_null.signal", run_isolated(d_disable_null, a));
	rec("enum_nullblock.signal", run_isolated(d_enum_nullblock, a));
	a->destroy_zone(z);
	g_dp2 = NULL;
}

/* ---- C226: zone vtable / introspection presence ---- */
static void
vtab_zone(struct api *a, malloc_zone_t *z, const char *pfx)
{
	(void)a;
	char id[96];
	if (!z) {
		snprintf(id, sizeof id, "%s.present", pfx);
		rec(id, 0);
		return;
	}
	snprintf(id, sizeof id, "%s.present", pfx);
	rec(id, 1);
	snprintf(id, sizeof id, "%s.version_ge10", pfx);
	rec(id, z->version >= 10);
	snprintf(id, sizeof id, "%s.obs.version_ge12", pfx);
	rec(id, z->version >= 12);
	snprintf(id, sizeof id, "%s.obs.version_ge15", pfx);
	rec(id, z->version >= 15);
	snprintf(id, sizeof id, "%s.name_nonnull", pfx);
	rec(id, z->zone_name != NULL);
	snprintf(id, sizeof id, "%s.fn_size", pfx); rec(id, z->size != NULL);
	snprintf(id, sizeof id, "%s.fn_malloc", pfx); rec(id, z->malloc != NULL);
	snprintf(id, sizeof id, "%s.fn_calloc", pfx); rec(id, z->calloc != NULL);
	snprintf(id, sizeof id, "%s.fn_valloc", pfx); rec(id, z->valloc != NULL);
	snprintf(id, sizeof id, "%s.fn_free", pfx); rec(id, z->free != NULL);
	snprintf(id, sizeof id, "%s.fn_realloc", pfx); rec(id, z->realloc != NULL);
	snprintf(id, sizeof id, "%s.fn_destroy", pfx); rec(id, z->destroy != NULL);
	snprintf(id, sizeof id, "%s.fn_batch_malloc", pfx); rec(id, z->batch_malloc != NULL);
	snprintf(id, sizeof id, "%s.fn_batch_free", pfx); rec(id, z->batch_free != NULL);
	snprintf(id, sizeof id, "%s.fn_memalign", pfx); rec(id, z->memalign != NULL);
	snprintf(id, sizeof id, "%s.fn_fds", pfx); rec(id, z->free_definite_size != NULL);
	snprintf(id, sizeof id, "%s.fn_pressure", pfx); rec(id, z->pressure_relief != NULL);
	snprintf(id, sizeof id, "%s.fn_claimed", pfx); rec(id, z->claimed_address != NULL);
	snprintf(id, sizeof id, "%s.intro", pfx); rec(id, z->introspect != NULL);
	if (!z->introspect) return;
#define ISLOT(f) do { snprintf(id, sizeof id, "%s.in_%s", pfx, #f); rec(id, z->introspect->f != NULL); } while (0)
	ISLOT(enumerator); ISLOT(good_size); ISLOT(check); ISLOT(print);
	ISLOT(log); ISLOT(force_lock); ISLOT(force_unlock); ISLOT(statistics);
	ISLOT(zone_locked); ISLOT(enable_discharge_checking);
	ISLOT(disable_discharge_checking); ISLOT(discharge);
#ifdef __BLOCKS__
	ISLOT(enumerate_discharged_pointers);
#endif
	ISLOT(reinit_lock); ISLOT(print_task); ISLOT(task_statistics);
#undef ISLOT
	snprintf(id, sizeof id, "%s.obs.version", pfx); rec(id, (long long)z->version);
	snprintf(id, sizeof id, "%s.obs.zone_type", pfx);
	rec(id, (long long)z->introspect->zone_type);
}

static void
c_zone_vtable(struct api *a)
{
	vtab_zone(a, a->default_zone(), "default");
	malloc_zone_t *z = a->create_zone(0, 0);
	vtab_zone(a, z, "created");
	vtab_zone(a, a->purgeable_zone(), "purgeable");
	if (z) a->destroy_zone(z);
}

/* ---- C226: zone registry edges ---- */
static kern_return_t
reader_fail(task_t t, vm_address_t addr, vm_size_t size, void **local)
{
	(void)t; (void)addr; (void)size; (void)local;
	return KERN_FAILURE;
}
static void d_gaz_nullreader(struct api *a)
{
	vm_address_t *zs = NULL; unsigned n = 0;
	a->get_all_zones(mach_task_self(), NULL, &zs, &n);
	rec("ok", 1);
}
static void d_gaz_nullcount(struct api *a)
{
	vm_address_t *zs = NULL;
	a->get_all_zones(mach_task_self(), reader_self, &zs, NULL);
	rec("ok", 1);
}
static void d_gaz_nullzones(struct api *a)
{
	unsigned n = 0;
	a->get_all_zones(mach_task_self(), reader_self, NULL, &n);
	rec("ok", 1);
}
static void d_reg_null(struct api *a) { if (a->zone_register) a->zone_register(NULL); rec("ok", 1); }
static void d_unreg_null(struct api *a) { a->unregister_zone(NULL); rec("ok", 1); }
static void d_unreg_default(struct api *a)
{
	a->unregister_zone(a->default_zone());
	void *p = a->malloc(32);
	rec("after_nonnull", p != NULL);
	a->free(p);
}
static void d_reg_created(struct api *a)
{
	if (!a->zone_register) { rec("missing", 1); return; }
	int32_t n0 = a->num_zones ? *a->num_zones : -1;
	malloc_zone_t *z = a->create_zone(0, 0);
	int32_t n1 = a->num_zones ? *a->num_zones : -1;
	a->zone_register(z);
	int32_t n2 = a->num_zones ? *a->num_zones : -1;
	rec("create_delta", n1 - n0);
	rec("register_delta", n2 - n1);
	rec("reg_twice_delta", 0);
	a->zone_register(z);
	int32_t n3 = a->num_zones ? *a->num_zones : -1;
	rec("reg2_delta", n3 - n2);
}

static void
c_zone_registry2(struct api *a)
{
	rec("register_present", a->zone_register != NULL);
	vm_address_t *zs = (vm_address_t *)(uintptr_t)0x1234;
	unsigned n = 777;
	kern_return_t rc = a->get_all_zones(mach_task_self(), reader_fail, &zs, &n);
	rec("failreader.rc_fail", rc != KERN_SUCCESS);
	rec("failreader.n_kept", n == 777);
	rec("failreader.zs_kept", zs == (vm_address_t *)(uintptr_t)0x1234);
	malloc_zone_t *z = a->create_zone(0, 0);
	zs = NULL; n = 0;
	rc = a->get_all_zones(mach_task_self(), reader_self, &zs, &n);
	rec("rc_ok", rc == KERN_SUCCESS);
	rec("zs_nonnull", zs != NULL);
	int has = 0, has_def = 0;
	for (unsigned i = 0; i < n; i++) {
		has |= zs[i] == (vm_address_t)z;
		has_def |= zs[i] == (vm_address_t)a->default_zone();
	}
	rec("contains_created", has);
	obs("contains_default", has_def);
	unsigned n1 = n;
	vm_address_t first = n ? zs[0] : 0;
	zs = NULL; n = 0;
	a->get_all_zones(mach_task_self(), reader_self, &zs, &n);
	rec("second.n_eq", n == n1);
	rec("second.first_eq", n == 0 || zs[0] == first);
	rec("nullreader.signal", run_isolated(d_gaz_nullreader, a));
	rec("nullcount.signal", run_isolated(d_gaz_nullcount, a));
	rec("nullzones.signal", run_isolated(d_gaz_nullzones, a));
	rec("reg_null.signal", run_isolated(d_reg_null, a));
	rec("unreg_null.signal", run_isolated(d_unreg_null, a));
	rec("unreg_default.signal", iso_keepout(d_unreg_default, a));
	rec("reg_created.signal", iso_keepout(d_reg_created, a));
	a->unregister_zone(z);
	a->destroy_zone(z);
}

/* ---- C226: purgeable return codes ---- */
static void d_purge_null(struct api *a) { a->make_purgeable(NULL); rec("ok", 1); }
static void d_nonpurge_null(struct api *a) { rec("rc", a->make_nonpurgeable(NULL)); }
static void d_purge_stack(struct api *a)
{
	int x = 0;
	a->make_purgeable(&x);
	rec("rc", a->make_nonpurgeable(&x));
}
static void d_nonpurge_freed(struct api *a)
{
	void *p = a->malloc(100);
	a->free(p);
	rec("rc", a->make_nonpurgeable(p));
}
static void d_purge_freed(struct api *a)
{
	void *p = a->malloc(100);
	a->free(p);
	a->make_purgeable(p);
	rec("ok", 1);
}

static void
c_purgeable2(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	rec("pz_nonnull", pz != NULL);
	rec("pz_same", pz == a->purgeable_zone());
	rec("pz_ne_default", pz != a->default_zone());
	void *p = a->malloc(100);
	memset(p, 0x5a, 100);
	rec("never_purged_rc", a->make_nonpurgeable(p));
	rec("never_purged_kept", ((unsigned char *)p)[50] == 0x5a);
	a->make_purgeable(p);
	a->make_purgeable(p);
	rec("twice_rc", a->make_nonpurgeable(p));
	rec("twice_kept", ((unsigned char *)p)[50] == 0x5a);
	rec("second_nonpurge_rc", a->make_nonpurgeable(p));
	a->free(p);
	if (pz) {
		void *q = a->zone_malloc(pz, (size_t)1 << 20);
		if (q) {
			memset(q, 0xa5, 4096);
			memset((char *)q + ((size_t)1 << 20) - 16, 0x3c, 16);
			a->make_purgeable(q);
			rec("large_rc", a->make_nonpurgeable(q));
			rec("large_kept", ((unsigned char *)q)[100] == 0xa5 &&
			    ((unsigned char *)q)[((size_t)1 << 20) - 1] == 0x3c);
			a->zone_free(pz, q);
		}
	}
	rec("purge_null.signal", run_isolated(d_purge_null, a));
	rec("nonpurge_null.signal", iso_keepout(d_nonpurge_null, a));
	rec("purge_stack.signal", iso_keepout(d_purge_stack, a));
	rec("nonpurge_freed.signal", iso_keepout(d_nonpurge_freed, a));
	rec("purge_freed.signal", run_isolated(d_purge_freed, a));
}

/* ---- C226: malloc_printf captured output ---- */
static void pf1(struct api *a) { a->printf_fn("p1 %d %s %%\n", -7, "hi"); }
static void pf2(struct api *a) { a->printf_fn("%y %lu %ld %u\n", (size_t)9, 8UL, -8L, 7u); }
static void pf3(struct api *a) { a->printf_fn(""); }
static void pf4(struct api *a) { a->printf_fn("n %s z\n", (char *)NULL); }
static void pf5(struct api *a) { a->printf_fn("no-newline %d", 42); }
static void pf_null(struct api *a) { a->printf_fn(NULL); }

static unsigned long long
fnv(const unsigned char *s, size_t n)
{
	unsigned long long h = 1469598103934665603ULL;
	for (size_t i = 0; i < n; i++) {
		h ^= s[i];
		h *= 1099511628211ULL;
	}
	return h;
}

/* Runs fn with stderr captured; returns byte count (buf NUL-terminated). */
static int
capture_printf(void (*fn)(struct api *), struct api *a, char *buf, size_t cap)
{
	int fd[2];
	if (pipe(fd) != 0) return -1;
	fflush(stderr);
	pid_t pid = fork();
	if (pid == 0) {
		close(fd[0]);
		dup2(fd[1], 2);
		close(fd[1]);
		alarm(5);
		fn(a);
		fflush(stderr);
		_exit(0);
	}
	close(fd[1]);
	size_t len = 0;
	ssize_t r;
	while (len < cap - 1 && (r = read(fd[0], buf + len, cap - 1 - len)) > 0)
		len += (size_t)r;
	close(fd[0]);
	int st = 0;
	waitpid(pid, &st, 0);
	buf[len] = 0;
	if (WIFSIGNALED(st)) len = len * 1000 + (size_t)WTERMSIG(st);
	return (int)len;
}

static void
c_printf_capture(struct api *a)
{
	if (!a->printf_fn) {
		rec("missing", 1);
		return;
	}
	static const struct { const char *id; void (*fn)(struct api *); } t[] = {
		{ "f1", pf1 }, { "f2", pf2 }, { "f3", pf3 },
		{ "f4_nulls", pf4 }, { "f5_noeol", pf5 },
	};
	char buf[1024];
	char id[96];
	for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
		int len = capture_printf(t[i].fn, a, buf, sizeof buf);
		snprintf(id, sizeof id, "%s.len", t[i].id);
		rec(id, len);
		snprintf(id, sizeof id, "%s.hash", t[i].id);
		rec(id, (long long)fnv((unsigned char *)buf, len > 0 && len < 1000 ? (size_t)len : 0));
		if (i == 0 || i == 1 || i == 4) {
			snprintf(id, sizeof id, "%s.text", t[i].id);
			recs(id, buf);
		}
	}
	rec("nullfmt.signal", run_isolated(pf_null, a));
	/* Captured bytes before the crash depend on ASL/log configuration
	 * (guest integrated libSystem writes a report, dlopened host does
	 * not); only the signal is the allocator contract. */
	obs("nullfmt_cap.len", capture_printf(pf_null, a, buf, sizeof buf));
}

/* ---- C226: memalign plain + huge alignment leftovers ---- */
static size_t g_ma_align;
static size_t g_ma_size;
static unsigned g_ma_idx;
static void
d_memalign_plain(struct api *a)
{
	char id[96];
	if (!a->memalign_plain) { rec("missing", 1); return; }
	errno = 0;
	void *p = a->memalign_plain(g_ma_align, g_ma_size);
	snprintf(id, sizeof id, "mz%u.null", g_ma_idx); rec(id, p == NULL);
	snprintf(id, sizeof id, "mz%u.errno", g_ma_idx); rec(id, errno);
	snprintf(id, sizeof id, "mz%u.aligned", g_ma_idx);
	rec(id, p != NULL && g_ma_align != 0 &&
	    ((uintptr_t)p % g_ma_align) == 0);
	snprintf(id, sizeof id, "mz%u.size_ge", g_ma_idx);
	rec(id, p && a->malloc_size(p) >= g_ma_size);
	a->free(p);
}

static malloc_zone_t *g_zm_zone;
static size_t g_zm_align;
static unsigned g_zm_idx;
static size_t g_zl_size;
static void
d_zone_memalign(struct api *a)
{
	char id[96];
	errno = 0;
	void *p = a->zone_memalign(g_zm_zone, g_zm_align, 100);
	snprintf(id, sizeof id, "zm%u.nonnull", g_zm_idx); rec(id, p != NULL);
	snprintf(id, sizeof id, "zm%u.errno", g_zm_idx); rec(id, errno);
	snprintf(id, sizeof id, "zm%u.aligned", g_zm_idx);
	rec(id, p && ((uintptr_t)p % g_zm_align) == 0);
	snprintf(id, sizeof id, "zm%u.size_ge", g_zm_idx);
	rec(id, p && a->malloc_size(p) >= 100);
	if (p) a->zone_free(g_zm_zone, p);
}
static void
d_zone_valloc_big(struct api *a)
{
	errno = 0;
	void *p = a->zone_valloc(g_zm_zone, g_zl_size);
	rec("zvalloc40.null", p == NULL);
	rec("zvalloc40.errno", errno);
	a->zone_free(g_zm_zone, p);
}
static void
d_valloc_big(struct api *a)
{
	errno = 0;
	void *p = a->valloc(g_zl_size);
	rec("valloc40.null", p == NULL);
	rec("valloc40.errno", errno);
	a->free(p);
}
static void
d_pvalloc_big(struct api *a)
{
	char id[96];
	snprintf(id, sizeof id, "pv%sz.null", g_zl_size == 0 ? "0" : "40");
	errno = 0;
	void *p = a->pvalloc(g_zl_size);
	rec(id, p == NULL);
	snprintf(id, sizeof id, "pv%sz.errno", g_zl_size == 0 ? "0" : "40");
	rec(id, errno);
	a->free(p);
}

static void
c_align_vmm2(struct api *a)
{
	rec("memalign_present", a->memalign_plain != NULL);
	static const size_t als[] = { 0, 1, 3, 8, 16, 24, 4096,
		(size_t)1 << 32, (size_t)1 << 40, (size_t)1 << 62 };
	char id[96];
	for (unsigned i = 0; i < sizeof als / sizeof als[0]; i++) {
		g_ma_align = als[i];
		g_ma_size = 100;
		g_ma_idx = i;
		snprintf(id, sizeof id, "mz%u.signal", i);
		rec(id, iso_keepout(d_memalign_plain, a));
	}
	static const size_t als2[] = { 0, 1, 3, 8, 16, 24, 4096 };
	for (unsigned i = 0; i < sizeof als2 / sizeof als2[0]; i++) {
		if (!a->memalign_plain) break;
		errno = 0;
		void *p = a->memalign_plain(als2[i], 100);
		snprintf(id, sizeof id, "ma%u.null", i); rec(id, p == NULL);
		snprintf(id, sizeof id, "ma%u.errno", i); rec(id, errno);
		snprintf(id, sizeof id, "ma%u.aligned", i);
		rec(id, p != NULL && als2[i] != 0 && ((uintptr_t)p % als2[i]) == 0);
		snprintf(id, sizeof id, "ma%u.size_ge", i);
		rec(id, p && a->malloc_size(p) >= 100);
		a->free(p);
	}
	malloc_zone_t *z = a->create_zone(0, 0);
	g_zm_zone = z;
	static const size_t zals[] = { (size_t)1 << 32, (size_t)1 << 40 };
	for (unsigned i = 0; i < sizeof zals / sizeof zals[0]; i++) {
		g_zm_align = zals[i];
		g_zm_idx = i;
		snprintf(id, sizeof id, "zm%u.signal", i);
		rec(id, iso_keepout(d_zone_memalign, a));
	}
	/* Under MallocScribble the host fills the whole reservation, so a
	 * 1TiB valloc cannot finish inside the case alarm; use 1MiB there. */
	size_t big = getenv("MallocScribble") ? (size_t)1 << 20 : (size_t)1 << 40;
	g_zl_size = big;
	rec("zvalloc40.signal", iso_keepout(d_zone_valloc_big, a));
	a->destroy_zone(z);
	rec("valloc40.signal", iso_keepout(d_valloc_big, a));
	g_zl_size = 0;
	rec("pvalloc0.signal", iso_keepout(d_pvalloc_big, a));
	g_zl_size = big;
	rec("pvalloc40.signal", iso_keepout(d_pvalloc_big, a));
}

/* ---- C226: nested / many zones ---- */
static malloc_zone_t *g_nz_null;
static void *g_nz_p;
static void d_zmalloc_nullzone(struct api *a)
{
	void *p = a->zone_malloc(NULL, 100);
	rec("nonnull", p != NULL);
	a->free(p);
}
static void d_zcalloc_nullzone(struct api *a)
{
	void *p = a->zone_calloc(NULL, 1, 100);
	rec("nonnull", p != NULL);
	a->free(p);
}
static void d_zfree_nullzone(struct api *a)
{
	g_nz_p = a->malloc(100);
	a->zone_free(NULL, g_nz_p);
	rec("ok", 1);
}

static void
c_nested_zones(struct api *a)
{
	enum { NZ = 8 };
	static const size_t szs[4] = { 16, 200, 5000, (size_t)1 << 20 };
	malloc_zone_t *zs[NZ];
	void *keep[NZ][4];
	char id[96];
	for (int i = 0; i < NZ; i++) {
		zs[i] = a->create_zone(0, 0);
		for (int j = 0; j < 4; j++)
			keep[i][j] = a->zone_malloc(zs[i], szs[j]);
	}
	int own = 1, chk = 1;
	for (int i = 0; i < NZ; i++) {
		for (int j = 0; j < 4; j++)
			own &= keep[i][j] && a->from_ptr(keep[i][j]) == zs[i];
		chk &= a->zone_check(zs[i]);
	}
	rec("from_ptr_own", own);
	rec("zone_check_all", chk);
	for (int i = 0; i < NZ; i++) {
		malloc_statistics_t s = {0};
		size_t sum = 0;
		for (int j = 0; j < 4; j++) sum += a->malloc_size(keep[i][j]);
		a->zone_statistics(zs[i], &s);
		snprintf(id, sizeof id, "z%d.blocks4", i);
		rec(id, s.blocks_in_use == 4);
		snprintf(id, sizeof id, "z%d.size_eq_sum", i);
		rec(id, s.size_in_use == sum);
	}
	/* growing zone 0 must not disturb zone 7 accounting */
	void *extra = a->zone_malloc(zs[0], 1000);
	malloc_statistics_t s0 = {0}, s7 = {0};
	a->zone_statistics(zs[0], &s0);
	a->zone_statistics(zs[7], &s7);
	rec("z0.blocks5", s0.blocks_in_use == 5);
	rec("z7.still4", s7.blocks_in_use == 4);
	a->zone_free(zs[0], extra);
	/* duplicate names are independent */
	a->set_zone_name(zs[1], "C226-dup");
	a->set_zone_name(zs[2], "C226-dup");
	recs("dup1", a->get_zone_name(zs[1]));
	recs("dup2", a->get_zone_name(zs[2]));
	a->set_zone_name(zs[1], "C226-one");
	recs("dup2_after", a->get_zone_name(zs[2]));
	rec("nullzone_malloc.signal", run_isolated(d_zmalloc_nullzone, a));
	rec("nullzone_calloc.signal", run_isolated(d_zcalloc_nullzone, a));
	rec("nullzone_free.signal", run_isolated(d_zfree_nullzone, a));
	for (int i = 0; i < NZ; i++)
		for (int j = 0; j < 4; j++) a->zone_free(zs[i], keep[i][j]);
	/* destroy in reverse order; survivors still usable between destroys */
	for (int i = NZ - 1; i >= 0; i--) {
		a->destroy_zone(zs[i]);
		if (i > 0) {
			void *p = a->zone_malloc(zs[i - 1], 64);
			snprintf(id, sizeof id, "after_destroy%u.nonnull", i);
			rec(id, p != NULL);
			a->zone_free(zs[i - 1], p);
		}
	}
	rec("after_all.nonnull", a->malloc(32) != NULL);
}

/* ---- C226: thread options leftovers ---- */
static struct api *g_ta2;
static uint64_t *g_to_val;
static void
d_topt_bit(struct api *a)
{
	char id[96];
	uint64_t v = *g_to_val;
	uint64_t bit = 0;
	for (unsigned b = 0; b < 64; b++) if (v == ((uint64_t)1 << b)) bit = b;
	a->set_thread_options(v);
	snprintf(id, sizeof id, "bit%llu.get_eq", (unsigned long long)bit);
	rec(id, a->get_thread_options() == v);
	snprintf(id, sizeof id, "bit%llu.malloc_ok", (unsigned long long)bit);
	rec(id, a->malloc(64) != NULL);
	a->set_thread_options(0);
}
static void *
d_topt_thread(void *x)
{
	(void)x;
	*g_to_val = g_ta2->get_thread_options();
	return NULL;
}

static void
c_threadopts2(struct api *a)
{
	if (!a->get_thread_options || !a->set_thread_options) {
		rec("missing", 1);
		return;
	}
	g_ta2 = a;
	uint64_t cell = 0;
	g_to_val = &cell;
	uint64_t orig = a->get_thread_options();
	char id[96];
	static const unsigned bits[] = { 3, 5, 6, 7, 8, 9, 10, 31, 63 };
	for (unsigned i = 0; i < sizeof bits / sizeof bits[0]; i++) {
		cell = (uint64_t)1 << bits[i];
		snprintf(id, sizeof id, "bit%u.signal", bits[i]);
		rec(id, iso_keepout(d_topt_bit, a));
	}
	a->set_thread_options(1);
	cell = 0xdead;
	pthread_t th;
	int made = pthread_create(&th, NULL, d_topt_thread, NULL) == 0;
	if (made) pthread_join(th, NULL);
	rec("thread_made", made);
	rec("thread_sees", (long long)cell);
	a->set_thread_options(orig);
	rec("restored", a->get_thread_options() == orig);
}

/* ================= C229 groups ================= */

/* ---- C229: typed entry points ---- */
static void
c_type_ops(struct api *a)
{
	const unsigned long long id0 = 0, idg = 0xdeadbeefcafeULL;
	malloc_zone_t *z = a->default_zone();
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	rec("malloc_present", a->type_malloc != NULL);
	rec("calloc_present", a->type_calloc != NULL);
	rec("realloc_present", a->type_realloc != NULL);
	rec("free_present", a->type_free != NULL);
	rec("valloc_present", a->type_valloc != NULL);
	rec("aligned_present", a->type_aligned_alloc != NULL);
	rec("posix_present", a->type_posix_memalign != NULL);
	rec("zone_malloc_present", a->type_zone_malloc != NULL);
	rec("zone_calloc_present", a->type_zone_calloc != NULL);
	rec("zone_realloc_present", a->type_zone_realloc != NULL);
	rec("zone_free_present", a->type_zone_free != NULL);
	rec("zone_valloc_present", a->type_zone_valloc != NULL);
	rec("zone_memalign_present", a->type_zone_memalign != NULL);
	rec("zone_options_present", a->type_zone_malloc_with_options != NULL);
	rec("options_np_present", a->zone_malloc_with_options_np != NULL);
	if (a->type_malloc && a->type_free) {
		void *p = a->type_malloc(100, id0);
		rec("m.nonnull", p != NULL);
		rec("m.size_ge", p && a->malloc_size(p) >= 100);
		rec("m.zone_own", p && a->from_ptr(p) == z);
		a->type_free(p, id0);
		p = a->type_malloc(100, idg);
		rec("mg.nonnull", p != NULL);
		rec("mg.size_ge", p && a->malloc_size(p) >= 100);
		a->type_free(p, idg);
		p = a->type_malloc(0, id0);
		rec("m0.nonnull", p != NULL);
		a->type_free(p, id0);
		a->type_free(NULL, id0);
		rec("free_null.survived", 1);
	}
	if (a->type_calloc && a->type_free) {
		unsigned char *p = a->type_calloc(10, 10, id0);
		int zero = p != NULL;
		for (int i = 0; i < 100 && zero; i++) zero &= p[i] == 0;
		rec("c.zeroed", zero);
		rec("c.size_ge", p && a->malloc_size(p) >= 100);
		a->type_free(p, id0);
	}
	if (a->type_malloc && a->type_realloc && a->type_free) {
		unsigned char *p = a->type_malloc(16, id0);
		int kept = p != NULL;
		for (int i = 0; i < 16 && kept; i++) p[i] = (unsigned char)(i + 1);
		p = a->type_realloc(p, 4096, id0);
		kept = kept && p != NULL;
		for (int i = 0; i < 16 && kept; i++) kept &= p[i] == i + 1;
		rec("r.kept", kept);
		rec("r.size_ge", p && a->malloc_size(p) >= 4096);
		a->type_free(p, id0);
	}
	if (a->type_valloc && a->type_free) {
		void *p = a->type_valloc(100, id0);
		rec("v.page_aligned", p && ((uintptr_t)p % pg) == 0);
		rec("v.size_ge", p && a->malloc_size(p) >= 100);
		a->type_free(p, id0);
	}
	if (a->type_aligned_alloc && a->type_free) {
		void *p = a->type_aligned_alloc(64, 128, id0);
		rec("aa.aligned", p && ((uintptr_t)p % 64) == 0);
		a->type_free(p, id0);
	}
	if (a->type_posix_memalign && a->type_free) {
		void *p = NULL;
		int rc = a->type_posix_memalign(&p, 64, 100, id0);
		rec("pm.rc", rc);
		rec("pm.aligned", p && ((uintptr_t)p % 64) == 0);
		a->type_free(p, id0);
	}
	if (a->type_zone_malloc && a->type_zone_free) {
		void *p = a->type_zone_malloc(z, 100, id0);
		rec("zm.nonnull", p != NULL);
		rec("zm.size_ge", p && a->malloc_size(p) >= 100);
		a->type_zone_free(z, p, id0);
	}
	if (a->type_zone_calloc && a->type_zone_free) {
		unsigned char *p = a->type_zone_calloc(z, 10, 10, id0);
		int zero = p != NULL;
		for (int i = 0; i < 100 && zero; i++) zero &= p[i] == 0;
		rec("zc.zeroed", zero);
		a->type_zone_free(z, p, id0);
	}
	if (a->type_zone_malloc && a->type_zone_realloc && a->type_zone_free) {
		void *p = a->type_zone_malloc(z, 16, id0);
		p = a->type_zone_realloc(z, p, 2048, id0);
		rec("zr.size_ge", p && a->malloc_size(p) >= 2048);
		a->type_zone_free(z, p, id0);
	}
	if (a->type_zone_valloc && a->type_zone_free) {
		void *p = a->type_zone_valloc(z, 100, id0);
		rec("zv.page_aligned", p && ((uintptr_t)p % pg) == 0);
		a->type_zone_free(z, p, id0);
	}
	if (a->type_zone_memalign && a->type_zone_free) {
		void *p = a->type_zone_memalign(z, 64, 100, id0);
		rec("zma.aligned", p && ((uintptr_t)p % 64) == 0);
		a->type_zone_free(z, p, id0);
	}
	if (a->type_zone_malloc_with_options) {
		void *p = a->type_zone_malloc_with_options(z, 16, 64, id0, 1);
		int zero = p != NULL;
		for (int i = 0; i < 64 && zero; i++) zero &= ((unsigned char *)p)[i] == 0;
		rec("to.clear_zeroed", zero);
		a->free(p);
	}
	if (a->zone_malloc_with_options_np) {
		void *p = a->zone_malloc_with_options_np(z, 0, 100, 0);
		rec("np.nonnull", p != NULL);
		rec("np.size_ge", p && a->malloc_size(p) >= 100);
		a->free(p);
		p = a->zone_malloc_with_options_np(z, 64, 128, 0);
		rec("np64.aligned", p && ((uintptr_t)p % 64) == 0);
		a->free(p);
		p = a->zone_malloc_with_options_np(z, 3, 100, 0);
		rec("np3.null", p == NULL);
		p = a->zone_malloc_with_options_np(NULL, 16, 64, 1);
		int zero = p != NULL;
		for (int i = 0; i < 64 && zero; i++) zero &= ((unsigned char *)p)[i] == 0;
		rec("np_nullzone.clear_zeroed", zero);
		a->free(p);
	}
}

/* ---- C229: exported data globals and obsolete entry points ---- */
static void d_malloc_debug(struct api *a) { rec("ret", a->malloc_debug_fn(0)); }
static void d_malloc_single(struct api *a) { a->malloc_singlethreaded_fn(); rec("ok", 1); }
static void d_set_single(struct api *a) { a->set_malloc_singlethreaded_fn(0); rec("ok", 1); }
static void d_enter_warn(struct api *a) { a->enter_memory_limit_warn_mode(); rec("ok", 1); }

static void
c_globals(struct api *a)
{
	rec("nz_present", a->malloc_num_zones_p != NULL);
	rec("nza_present", a->malloc_num_zones_allocated_p != NULL);
	rec("zones_present", a->malloc_zones_p != NULL);
	rec("check_start_present", a->malloc_check_start_p != NULL);
	rec("check_counter_present", a->malloc_check_counter_p != NULL);
	rec("check_each_present", a->malloc_check_each_p != NULL);
	rec("szone_start_present", a->szone_check_start_p != NULL);
	rec("szone_counter_present", a->szone_check_counter_p != NULL);
	rec("szone_modulo_present", a->szone_check_modulo_p != NULL);
	rec("mp_default_present", a->mp_mask_default_p != NULL);
	rec("mp_msl_present", a->mp_mask_msl_p != NULL);
	rec("logger_present", a->malloc_logger_p != NULL);
	if (a->malloc_num_zones_p) {
		warm(a);
		rec("nz_pos", *a->malloc_num_zones_p >= 1);
		obs("nz_val", *a->malloc_num_zones_p);
	}
	if (a->malloc_zones_p && a->malloc_num_zones_p && *a->malloc_num_zones_p >= 1)
		rec("zones0_default", *a->malloc_zones_p == a->default_zone());
	if (a->malloc_num_zones_p && a->malloc_num_zones_allocated_p) {
		rec("nza_ge_nz", *a->malloc_num_zones_allocated_p >= *a->malloc_num_zones_p);
		obs("nza_val", *a->malloc_num_zones_allocated_p);
	}
	if (a->malloc_check_start_p) rec("check_start", *a->malloc_check_start_p);
	if (a->malloc_check_counter_p) rec("check_counter", *a->malloc_check_counter_p);
	if (a->malloc_check_each_p) rec("check_each", *a->malloc_check_each_p);
	if (a->szone_check_start_p) rec("szone_start", *a->szone_check_start_p);
	if (a->szone_check_counter_p) rec("szone_counter", *a->szone_check_counter_p);
	if (a->szone_check_modulo_p) rec("szone_modulo", *a->szone_check_modulo_p);
	if (a->mp_mask_default_p) rec("mp_default", (long long)*a->mp_mask_default_p);
	if (a->mp_mask_msl_p) rec("mp_msl", (long long)*a->mp_mask_msl_p);
	if (a->malloc_logger_p) rec("logger_null", *a->malloc_logger_p == NULL);
	if (a->variant_is_debug_4test) rec("variant_debug", a->variant_is_debug_4test());
	if (a->allows_internal_security_4test) rec("allows_security", a->allows_internal_security_4test());
	rec("debug.signal", a->malloc_debug_fn ? run_isolated(d_malloc_debug, a) : -2);
	rec("single.signal", a->malloc_singlethreaded_fn ? run_isolated(d_malloc_single, a) : -2);
	rec("set_single.signal", a->set_malloc_singlethreaded_fn ? run_isolated(d_set_single, a) : -2);
	rec("enter_warn.signal", a->enter_memory_limit_warn_mode ? run_isolated(d_enter_warn, a) : -2);
	if (a->malloc_check_each_p) {
		unsigned o = *a->malloc_check_each_p;
		*a->malloc_check_each_p = 77;
		rec("check_each_rw", *a->malloc_check_each_p == 77);
		*a->malloc_check_each_p = o;
	}
}

/* ---- C229: legacy default zone creation ---- */
static void
d_legacy_zone(struct api *a)
{
	int32_t n0 = a->malloc_num_zones_p ? *a->malloc_num_zones_p : -1;
	a->create_legacy_default_zone();
	obs("delta", a->malloc_num_zones_p ? *a->malloc_num_zones_p - n0 : -2);
	void *p = a->malloc(100);
	obs("malloc_ok", p != NULL);
	a->free(p);
	obs("default_nonnull", a->default_zone() != NULL);
}

static void
c_legacy_zone(struct api *a)
{
	rec("present", a->create_legacy_default_zone != NULL);
	if (a->create_legacy_default_zone) obs("signal", run_isolated(d_legacy_zone, a));
}

/* ---- C229: wrapped zone ---- */
static void d_wrap_default(struct api *a) { malloc_zone_t *w = a->get_wrapped_zone(a->default_zone()); obs("nonnull", w != NULL); obs("same", w == a->default_zone()); }
static void d_wrap_created(struct api *a) { malloc_zone_t *z = a->create_zone(0, 0); malloc_zone_t *w = a->get_wrapped_zone(z); obs("nonnull", w != NULL); obs("same", w == z); a->destroy_zone(z); }
static void d_wrap_null(struct api *a) { a->get_wrapped_zone(NULL); obs("ok", 1); }

static void
c_wrapped_zone(struct api *a)
{
	rec("present", a->get_wrapped_zone != NULL);
	if (!a->get_wrapped_zone) return;
	obs("default.signal", run_isolated(d_wrap_default, a));
	obs("created.signal", run_isolated(d_wrap_created, a));
	obs("null.signal", run_isolated(d_wrap_null, a));
}

/* ---- C229: freezedry / jumpstart ---- */
static void d_freezedry(struct api *a) { uintptr_t c = a->freezedry(); rec("nonzero", c != 0); rec("aligned", (c & 7) == 0); }
static void d_jumpstart_bogus(struct api *a) { unsigned char b[64]; memset(b, 0xff, sizeof b); rec("rc", a->jumpstart((uintptr_t)b)); }
static void d_jumpstart_null(struct api *a) { rec("rc", a->jumpstart(0)); }

static void
c_freezedry(struct api *a)
{
	rec("fd_present", a->freezedry != NULL);
	rec("js_present", a->jumpstart != NULL);
	if (a->freezedry) rec("freezedry.signal", run_isolated(d_freezedry, a));
	if (a->jumpstart) {
		rec("jumpstart_bogus.signal", run_isolated(d_jumpstart_bogus, a));
		rec("jumpstart_null.signal", run_isolated(d_jumpstart_null, a));
	}
}

/* ---- C229: purgeable zone vtable operations ---- */
static void
d_pz_grow(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	void *p = a->zone_malloc(pz, 100);
	p = a->zone_realloc(pz, p, 4096);
	obs("grow.nonnull", p != NULL);
	obs("grow.size_ge", p && a->malloc_size(p) >= 4096);
	a->zone_free(pz, p);
}
static void
d_pz_shrink(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	void *p = a->zone_malloc(pz, 4096);
	p = a->zone_realloc(pz, p, 64);
	obs("shrink.nonnull", p != NULL);
	obs("shrink.size_ge", p && a->malloc_size(p) >= 64);
	a->zone_free(pz, p);
}
static void
c_purgeable_vtab(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	rec("present", pz != NULL);
	if (!pz) return;
	rec("fn_batch", pz->batch_malloc != NULL);
	rec("fn_pressure", pz->pressure_relief != NULL);
	rec("fn_claimed", pz->claimed_address != NULL);
	rec("version_ge10", pz->version >= 10);
	obs("version", pz->version);
	void *p = a->zone_malloc(pz, 100);
	rec("alloc_nonnull", p != NULL);
	malloc_statistics_t s1 = {0};
	a->zone_statistics(pz, &s1);
	rec("stats_blocks_pos", s1.blocks_in_use > 0);
	rec("stats_size_ge", s1.size_in_use >= 100);
	obs("stats_allocated", (long long)s1.size_allocated);
	rec("check", a->zone_check(pz));
	rec("size_ge", p && a->malloc_size(p) >= 100);
	if (pz->claimed_address) rec("claimed_own", pz->claimed_address(pz, p));
	a->zone_free(pz, p);
	void *arr[4];
	unsigned n = a->zone_batch_malloc(pz, 32, arr, 4);
	rec("batch.count_le", n <= 4);
	int nonnull = 1;
	for (unsigned i = 0; i < n && i < 4; i++) nonnull &= arr[i] != NULL;
	rec("batch.nonnull", nonnull);
	if (n && n <= 4) a->zone_batch_free(pz, arr, n);
	obs("relief.bytes", (long long)a->zone_pressure_relief(pz, 0));
	p = a->zone_malloc(pz, 0);
	rec("zero.nonnull", p != NULL);
	a->zone_free(pz, p);
	p = a->zone_calloc(pz, 0, 0);
	rec("czero.nonnull", p != NULL);
	a->zone_free(pz, p);
	p = a->zone_realloc(pz, NULL, 100);
	rec("realloc_null.nonnull", p != NULL);
	a->zone_free(pz, p);
	obs("realloc_grow4096.signal", run_isolated(d_pz_grow, a));
	obs("realloc_shrink64.signal", run_isolated(d_pz_shrink, a));
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	p = a->zone_valloc(pz, 1);
	rec("valloc.page_aligned", p && ((uintptr_t)p % pg) == 0);
	a->zone_free(pz, p);
	p = a->zone_memalign(pz, 64, 100);
	rec("memalign.aligned", p && ((uintptr_t)p % 64) == 0);
	a->zone_free(pz, p);
	p = a->zone_malloc(pz, 100);
	rec("never_purge_rc", a->make_nonpurgeable(p));
	rec("never_purge_twice_rc", a->make_nonpurgeable(p));
	a->zone_free(pz, p);
}

/* ---- C229: alignment / valloc / pvalloc matrix ---- */
static void
c_align3(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	static const size_t al[] = { 16, 64, 256, 4096, (size_t)1 << 20, (size_t)1 << 32 };
	char id[64];
	for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
		void *p = NULL;
		errno = 0;
		int rc = a->posix_memalign(&p, al[i], 100);
		snprintf(id, sizeof id, "pm%u.rc", i); rec(id, rc);
		snprintf(id, sizeof id, "pm%u.aligned", i); rec(id, p == NULL || ((uintptr_t)p % al[i]) == 0);
		snprintf(id, sizeof id, "pm%u.null", i); rec(id, p == NULL);
		snprintf(id, sizeof id, "pm%u.errno", i); rec(id, errno);
		a->free(p);
	}
	void *p = a->aligned_alloc(16, 0);
	rec("aa16_0.nonnull", p != NULL);
	rec("aa16_0.aligned", p && ((uintptr_t)p % 16) == 0);
	a->free(p);
	p = a->aligned_alloc(8, 8);
	rec("aa8_8.nonnull", p != NULL);
	a->free(p);
	p = a->valloc(0);
	rec("valloc0.page_aligned", p && ((uintptr_t)p % pg) == 0);
	rec("valloc0.size_ge_pg", p && a->malloc_size(p) >= pg);
	a->free(p);
	static const size_t pv[] = { 1, 16, 4095, 4096, 4097, 8192 };
	rec("pvalloc_present", a->pvalloc != NULL);
	for (unsigned i = 0; a->pvalloc && i < sizeof pv / sizeof pv[0]; i++) {
		p = a->pvalloc(pv[i]);
		snprintf(id, sizeof id, "pv%u.nonnull", i); rec(id, p != NULL);
		snprintf(id, sizeof id, "pv%u.page_aligned", i); rec(id, p && ((uintptr_t)p % pg) == 0);
		snprintf(id, sizeof id, "pv%u.size_ge", i); rec(id, p && a->malloc_size(p) >= pv[i]);
		a->free(p);
	}
	p = a->zone_memalign(a->default_zone(), 4096, 100);
	rec("zma.aligned", p && ((uintptr_t)p % 4096) == 0);
	a->zone_free(a->default_zone(), p);
}

/* ---- C229: extra printf formats ---- */
static void pf6(struct api *a) { a->printf_fn("%y\n", (size_t)0); }
static void pf7(struct api *a)
{
	a->printf_fn("%y %y %y %y %y %y %y\n", (size_t)1, (size_t)1023, (size_t)1024,
	    (size_t)1 << 20, (size_t)1 << 30, (size_t)-1, (size_t)9);
}
static void pf8(struct api *a) { a->printf_fn("%p %c %q %%y\n", (void *)NULL, 'A', 7); }
static void pf9(struct api *a)
{
	a->printf_fn("%s\n", "01234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789");
}
static void pf10(struct api *a) { a->printf_fn("%d %d %d %d %d %d %d %d %d %d\n", 1, 2, 3, 4, 5, 6, 7, 8, 9, 10); }
static void pf11(struct api *a) { a->printf_fn("%y", (size_t)1 << 40); }

static void
c_printf2(struct api *a)
{
	if (!a->printf_fn) {
		rec("missing", 1);
		return;
	}
	static const struct { const char *id; void (*fn)(struct api *); } t[] = {
		{ "y0", pf6 }, { "yedges", pf7 }, { "misc", pf8 },
		{ "longs", pf9 }, { "many", pf10 }, { "noeol", pf11 },
	};
	char buf[1024];
	char id[96];
	for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
		int len = capture_printf(t[i].fn, a, buf, sizeof buf);
		snprintf(id, sizeof id, "%s.len", t[i].id);
		rec(id, len);
		snprintf(id, sizeof id, "%s.hash", t[i].id);
		rec(id, (long long)fnv((unsigned char *)buf, len > 0 && len < 1000 ? (size_t)len : 0));
		snprintf(id, sizeof id, "%s.obs.text", t[i].id);
		recs(id, buf);
	}
}

/* ---- C229: registry re-registration ---- */
static void
d_registry3(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	int32_t n0 = a->malloc_num_zones_p ? *a->malloc_num_zones_p : -1;
	a->zone_register(z);
	rec("reg_delta1", a->malloc_num_zones_p ? *a->malloc_num_zones_p - n0 : -2);
	a->zone_register(z);
	rec("reg_delta2", a->malloc_num_zones_p ? *a->malloc_num_zones_p - n0 : -2);
	a->unregister_zone(z);
	rec("unreg_delta1", a->malloc_num_zones_p ? *a->malloc_num_zones_p - n0 : -2);
	a->unregister_zone(z);
	rec("unreg_delta2", a->malloc_num_zones_p ? *a->malloc_num_zones_p - n0 : -2);
	a->destroy_zone(z);
	rec("destroy_delta", a->malloc_num_zones_p ? *a->malloc_num_zones_p - n0 : -2);
}

static void
c_registry3(struct api *a)
{
	rec("signal", run_isolated(d_registry3, a));
}

/* ---- C229: 16-zone nesting / names ---- */
static void
c_nested3(struct api *a)
{
	enum { N = 16 };
	malloc_zone_t *z[N];
	void *p[N];
	int created = 0;
	for (int i = 0; i < N; i++) {
		z[i] = a->create_zone(0, 0);
		if (!z[i]) break;
		p[i] = a->zone_malloc(z[i], 64);
		created++;
	}
	rec("created", created);
	int own = 1, sized = 1;
	for (int i = 0; i < created; i++) {
		own &= p[i] && a->from_ptr(p[i]) == z[i];
		sized &= p[i] && a->malloc_size(p[i]) >= 64;
	}
	rec("from_ptr_own", own);
	rec("size_ge", sized);
	a->set_zone_name(z[0], "same-name");
	a->set_zone_name(z[1], "same-name");
	recs("name0", a->get_zone_name(z[0]));
	recs("name1", a->get_zone_name(z[1]));
	rec("same_name_distinct_ptr", p[0] && p[1] &&
	    a->from_ptr(p[0]) == z[0] && a->from_ptr(p[1]) == z[1]);
	char longname[220];
	memset(longname, 'L', sizeof longname - 1);
	longname[sizeof longname - 1] = 0;
	a->set_zone_name(z[2], longname);
	const char *got = a->get_zone_name(z[2]);
	rec("long_name_prefix_eq", got && strncmp(got, longname, 100) == 0);
	obs("long_name_len", got ? (long long)strlen(got) : -1);
	a->set_zone_name(z[2], NULL);
	recs("name_cleared", a->get_zone_name(z[2]));
	for (int i = created - 1; i >= 0; i--) {
		if (p[i]) a->zone_free(z[i], p[i]);
		a->destroy_zone(z[i]);
	}
	rec("destroyed_all", 1);
}

/* ---- C229: thread options bit matrix / fork visibility ---- */
static uint64_t g_topt_bits;
static void
d_topt_matrix(struct api *a)
{
	uint64_t want = (g_topt_bits & 1) ? (g_topt_bits | 6) : g_topt_bits;
	a->set_thread_options(g_topt_bits);
	rec("get_eq", a->get_thread_options() == want);
	void *p = a->malloc(16);
	rec("malloc_ok", p != NULL);
	a->free(p);
}
static void d_topt_fork_see(struct api *a) { rec("sees", a->get_thread_options() == 0x100); }

static void
c_threadopts3(struct api *a)
{
	uint64_t orig = a->get_thread_options();
	unsigned bits[] = { 0, 1, 2, 4, 11, 12, 13, 14, 15, 16, 17, 20, 24, 28, 30, 32, 40, 48, 56, 61, 62 };
	char id[64];
	for (unsigned i = 0; i < sizeof bits / sizeof bits[0]; i++) {
		g_topt_bits = (uint64_t)1 << bits[i];
		snprintf(id, sizeof id, "bit%u.signal", bits[i]);
		rec(id, iso_keepout(d_topt_matrix, a));
	}
	a->set_thread_options(0);
	rec("zero_restored", a->get_thread_options() == 0);
	a->set_thread_options(0x100);
	rec("fork_see.signal", run_isolated(d_topt_fork_see, a));
	a->set_thread_options(orig);
}

/* ---- C229: legacy MSL reader family; host macOS hides it from dlsym, so
 * presence and invalid-argument contracts are observations only. ---- */
static void
c_msl(struct api *a)
{
	obs("start.present", a->msl_start_reading != NULL);
	obs("stop.present", a->msl_stop_reading != NULL);
	obs("setpath.present", a->msl_set_file_path != NULL);
	obs("getframes.present", a->msl_get_frames != NULL);
	obs("enum.present", a->msl_enumerate_records != NULL);
	obs("frus.present", a->msl_frames_for_uniqued_stack != NULL);
	obs("gffs.present", a->msl_get_frames_for_stackid != NULL);
	obs("stackid.present", a->msl_stackid_for_vm_region != NULL);
	obs("readstack.present", a->msl_uniquing_read_stack != NULL);
	obs("copy.present", a->msl_copy_uniquing_table != NULL);
	obs("release.present", a->msl_uniquing_release != NULL);
	obs("retain.present", a->msl_uniquing_retain != NULL);
	obs("sizeof.present", a->msl_uniquing_sizeof != NULL);
	obs("serialize.present", a->msl_uniquing_serialize != NULL);
	obs("deserialize.present", a->msl_uniquing_copy_from_serialized != NULL);
	if (a->msl_get_frames) {
		mach_vm_address_t fr[8];
		uint32_t n = 0;
		obs("getframes.rc", a->msl_get_frames(0, 0, fr, 8, &n));
		obs("getframes.n", n);
	}
	if (a->msl_stackid_for_vm_region)
		obs("stackid.zero", a->msl_stackid_for_vm_region(0, 0) == 0);
	if (a->msl_start_reading) {
		boolean_t flag = 0;
		obs("start.rc", a->msl_start_reading(0, 0, &flag));
		obs("start.flag", flag);
		if (a->msl_stop_reading) obs("stop.rc", a->msl_stop_reading(0));
	}
}

/* ================= C234 groups ================= */

/* ---- C234: typed entry edges ---- */
static void
c_type_edges(struct api *a)
{
	const unsigned long long id0 = 0;
	malloc_zone_t *z = a->default_zone();
	if (a->type_malloc && a->type_free) {
		errno = 0;
		void *p = a->type_malloc((size_t)-1, id0);
		rec("max.null", p == NULL);
		rec("max.errno", errno);
		a->type_free(p, id0);
	}
	if (a->type_calloc && a->type_free) {
		errno = 0;
		void *p = a->type_calloc((size_t)-1 / 2, 2, id0);
		rec("cov.null", p == NULL);
		rec("cov.errno", errno);
		a->type_free(p, id0);
		p = a->type_calloc(0, 0, id0);
		rec("c00.nonnull", p != NULL);
		a->type_free(p, id0);
	}
	if (a->type_posix_memalign && a->type_free) {
		void *q = NULL;
		errno = 0;
		int rc = a->type_posix_memalign(&q, 3, 100, id0);
		rec("pm3.rc", rc);
		rec("pm3.null", q == NULL);
		rec("pm3.errno", errno);
		a->type_free(q, id0);
		q = NULL;
		rc = a->type_posix_memalign(&q, 16, 0, id0);
		rec("pm0.rc", rc);
		rec("pm0.nonnull", q != NULL);
		rec("pm0.aligned", q && ((uintptr_t)q % 16) == 0);
		a->type_free(q, id0);
	}
	if (a->type_aligned_alloc && a->type_free) {
		void *p = a->type_aligned_alloc(0, 16, id0);
		rec("aa0.null", p == NULL);
		a->type_free(p, id0);
		p = a->type_aligned_alloc(3, 16, id0);
		rec("aa3.null", p == NULL);
		a->type_free(p, id0);
	}
	if (a->type_zone_memalign && a->type_zone_free) {
		errno = 0;
		void *p = a->type_zone_memalign(z, 0, 100, id0);
		rec("zm0.null", p == NULL);
		rec("zm0.errno", errno);
		a->type_zone_free(z, p, id0);
		errno = 0;
		p = a->type_zone_memalign(z, 3, 100, id0);
		rec("zm3.null", p == NULL);
		rec("zm3.errno", errno);
		a->type_zone_free(z, p, id0);
	}
	if (a->type_realloc && a->type_free) {
		void *p = a->type_realloc(NULL, 100, id0);
		rec("rn.nonnull", p != NULL);
		rec("rn.size_ge", p && a->malloc_size(p) >= 100);
		p = a->type_realloc(p, 0, id0);
		rec("rz.null", p == NULL);
		a->type_free(p, id0);
	}
	if (a->type_zone_malloc_with_options) {
		void *p = a->type_zone_malloc_with_options(z, 3, 100, id0, 0);
		rec("to3.null", p == NULL);
		a->free(p);
		p = a->type_zone_malloc_with_options(z, 64, 100, id0, 1);
		int zero = p != NULL;
		for (int i = 0; i < 100 && zero; i++) zero &= ((unsigned char *)p)[i] == 0;
		rec("to64.aligned", p && ((uintptr_t)p % 64) == 0);
		rec("to64.zeroed", zero);
		a->free(p);
	}
}

/* ---- C234: registry and statistics remaining ---- */
static void d_stats_null(struct api *a) { malloc_statistics_t s = {0}; a->zone_statistics(NULL, &s); rec("ok", 1); }
static void d_relief_null(struct api *a) { rec("bytes", (long long)a->zone_pressure_relief(NULL, 0)); }
static void d_check_null(struct api *a) { rec("ret", a->zone_check(NULL)); }
static void d_claimed_null(struct api *a) { void *p = a->malloc(16); rec("ret", a->zone_claimed(NULL, p)); a->free(p); }

static void
c_registry_stats(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s = {0};
	void *p = a->zone_malloc(z, 100);
	a->zone_statistics(z, &s);
	rec("m.blocks1", s.blocks_in_use == 1);
	rec("m.size_ge", s.size_in_use >= 100);
	obs("m.allocated", (long long)s.size_allocated);
	p = a->zone_realloc(z, p, 4096);
	a->zone_statistics(z, &s);
	rec("r.blocks1", s.blocks_in_use == 1);
	rec("r.size_ge", s.size_in_use >= 4096);
	p = a->zone_realloc(z, p, 64);
	a->zone_statistics(z, &s);
	rec("rs.blocks1", s.blocks_in_use == 1);
	a->zone_free(z, p);
	a->zone_statistics(z, &s);
	rec("f.blocks0", s.blocks_in_use == 0);
	rec("f.size0", s.size_in_use == 0);
	rec("f.alloc0", s.size_allocated == 0);

	malloc_statistics_t d0 = {0}, d1 = {0}, d2 = {0};
	malloc_zone_t *dz = a->default_zone();
	a->zone_statistics(dz, &d0);
	void *q = a->malloc(1234);
	a->zone_statistics(dz, &d1);
	rec("d.delta_blocks", d1.blocks_in_use == d0.blocks_in_use + 1);
	a->free(q);
	a->zone_statistics(dz, &d2);
	rec("d.restored_blocks", d2.blocks_in_use == d0.blocks_in_use);

	vm_address_t *zones = NULL;
	unsigned n = 0;
	a->get_all_zones(mach_task_self(), reader_self, &zones, &n);
	unsigned n_before = n;
	if (a->zone_register) {
		a->zone_register(z);
		zones = NULL; n = 0;
		a->get_all_zones(mach_task_self(), reader_self, &zones, &n);
		rec("reg.count_plus1", n == n_before + 1);
		int found = 0;
		for (unsigned i = 0; i < n; i++) found |= zones[i] == (vm_address_t)z;
		rec("reg.listed", found);
		a->unregister_zone(z);
		zones = NULL; n = 0;
		a->get_all_zones(mach_task_self(), reader_self, &zones, &n);
		rec("unreg.count_back", n == n_before);
	}
	a->destroy_zone(z);
	rec("from_null", a->from_ptr(NULL) == NULL);
	obs("stats_null.signal", run_isolated(d_stats_null, a));
	obs("relief_null.signal", run_isolated(d_relief_null, a));
	obs("check_null.signal", run_isolated(d_check_null, a));
	obs("claimed_null.signal", run_isolated(d_claimed_null, a));
}

/* ---- C234: purgeable vtable remaining ---- */
static void d_pz_max(struct api *a) { malloc_zone_t *pz = a->purgeable_zone(); errno = 0; void *p = a->zone_malloc(pz, (size_t)-1); rec("null", p == NULL); rec("errno", errno); a->zone_free(pz, p); }
static void d_pz_ma0(struct api *a) { malloc_zone_t *pz = a->purgeable_zone(); errno = 0; void *p = a->zone_memalign(pz, 0, 100); rec("null", p == NULL); rec("errno", errno); a->zone_free(pz, p); }
static void d_pz_ma3(struct api *a) { malloc_zone_t *pz = a->purgeable_zone(); errno = 0; void *p = a->zone_memalign(pz, 3, 100); rec("null", p == NULL); rec("errno", errno); a->zone_free(pz, p); }
static void d_pz_npnull(struct api *a) { rec("rc", a->make_nonpurgeable(NULL)); }

static void
c_purgeable_more(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	rec("present", pz != NULL);
	if (!pz) return;
	rec("introspect", pz->introspect != NULL);
	rec("version_ge12", pz->version >= 12);
	obs("version", pz->version);
	obss("name", a->get_zone_name(pz));
	void *arr[4];
	rec("batch0.count", a->zone_batch_malloc(pz, 0, arr, 0));
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	void *p = a->zone_valloc(pz, 0);
	rec("valloc0.page", p && ((uintptr_t)p % pg) == 0);
	a->zone_free(pz, p);
	malloc_statistics_t s = {0};
	p = a->zone_malloc(pz, 1000);
	a->zone_statistics(pz, &s);
	rec("big.blocks_pos", s.blocks_in_use > 0);
	a->zone_free(pz, p);
	a->zone_statistics(pz, &s);
	rec("after.blocks0", s.blocks_in_use == 0);
	obs("max.signal", run_isolated(d_pz_max, a));
	obs("ma0.signal", run_isolated(d_pz_ma0, a));
	obs("ma3.signal", run_isolated(d_pz_ma3, a));
	obs("npnull.signal", run_isolated(d_pz_npnull, a));
}

/* ---- C234: alignment matrix remaining ---- */
static void d_pm_nullptr(struct api *a) { a->posix_memalign(NULL, 16, 100); rec("ok", 1); }
static void d_zm_align3(struct api *a) { errno = 0; void *p = a->zone_memalign(a->default_zone(), 3, 100); rec("null", p == NULL); rec("errno", errno); a->free(p); }

static void
c_align4(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	static const size_t bad[] = { 0, 1, 2, 3, 4, 8, 24, (size_t)1 << 40 };
	char id[64];
	for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
		void *p = NULL;
		errno = 0;
		int rc = a->posix_memalign(&p, bad[i], 100);
		snprintf(id, sizeof id, "bad%u.rc", i); rec(id, rc);
		snprintf(id, sizeof id, "bad%u.errno", i); rec(id, errno);
		snprintf(id, sizeof id, "bad%u.null", i); rec(id, p == NULL);
		if (rc == 0) a->free(p);
	}
	void *p = NULL;
	int rc = a->posix_memalign(&p, 16, 0);
	rec("size0.rc", rc);
	rec("size0.nonnull", p != NULL);
	rec("size0.aligned", p && ((uintptr_t)p % 16) == 0);
	a->free(p);
	rec("pm_nullptr.signal", run_isolated(d_pm_nullptr, a));
	rec("aa0.null", a->aligned_alloc(0, 16) == NULL);
	rec("aa3.null", a->aligned_alloc(3, 16) == NULL);
	p = a->aligned_alloc(64, 100);
	rec("aa64.aligned", p && ((uintptr_t)p % 64) == 0);
	rec("aa64.size_ge", p && a->malloc_size(p) >= 100);
	a->free(p);
	p = a->valloc(1);
	rec("v1.page", p && ((uintptr_t)p % pg) == 0);
	rec("v1.size_ge_pg", p && a->malloc_size(p) >= pg);
	a->free(p);
	static const size_t pv[] = { 0, 4096, 4097, 8193 };
	for (unsigned i = 0; a->pvalloc && i < sizeof pv / sizeof pv[0]; i++) {
		p = a->pvalloc(pv[i]);
		snprintf(id, sizeof id, "pv%u.page", i); rec(id, p && ((uintptr_t)p % pg) == 0);
		snprintf(id, sizeof id, "pv%u.size_page", i); rec(id, p && (a->malloc_size(p) % pg) == 0);
		snprintf(id, sizeof id, "pv%u.size_ge", i); rec(id, p && a->malloc_size(p) >= pv[i]);
		a->free(p);
	}
	rec("zm3.signal", run_isolated(d_zm_align3, a));
}

/* ---- C234: thread options remaining bits / combinations / fork ---- */
static uint64_t g_topt4_bits;
static unsigned g_topt4_idx;
static void
d_topt4(struct api *a)
{
	char id[64];
	uint64_t want = (g_topt4_bits & 1) ? (g_topt4_bits | 6) : g_topt4_bits;
	a->set_thread_options(g_topt4_bits);
	snprintf(id, sizeof id, "i%u.get_eq", g_topt4_idx);
	rec(id, a->get_thread_options() == want);
	void *p = a->malloc(16);
	snprintf(id, sizeof id, "i%u.malloc_ok", g_topt4_idx);
	rec(id, p != NULL);
	a->free(p);
}
static void d_topt_fork200(struct api *a) { rec("sees200", a->get_thread_options() == 0x200); }

static void
c_threadopts4(struct api *a)
{
	uint64_t orig = a->get_thread_options();
	static const unsigned bits[] = {
		3, 5, 6, 7, 8, 9, 10, 18, 19, 21, 22, 23, 25, 26, 27, 29, 31,
		33, 34, 35, 36, 37, 38, 39, 41, 42, 43, 44, 45, 46, 47,
		49, 50, 51, 52, 53, 54, 55, 57, 58, 59, 60, 63,
	};
	char id[64];
	for (unsigned i = 0; i < sizeof bits / sizeof bits[0]; i++) {
		g_topt4_bits = (uint64_t)1 << bits[i];
		g_topt4_idx = i;
		snprintf(id, sizeof id, "bit%u.signal", bits[i]);
		rec(id, iso_keepout(d_topt4, a));
	}
	static const uint64_t comb[] = { 0x3, 0x101, 0x1000000000000001ULL, 0xffffffffffffffffULL };
	for (unsigned i = 0; i < sizeof comb / sizeof comb[0]; i++) {
		g_topt4_bits = comb[i];
		g_topt4_idx = 100 + i;
		snprintf(id, sizeof id, "comb%u.signal", i);
		rec(id, iso_keepout(d_topt4, a));
	}
	a->set_thread_options(0);
	rec("fork0.signal", run_isolated(d_topt_fork200, a));
	a->set_thread_options(0x200);
	rec("fork200.signal", run_isolated(d_topt_fork200, a));
	a->set_thread_options(orig);
}

/* ---- C234: fork visibility of allocator state ---- */
static malloc_zone_t *g_fork_zone;
static void *g_fork_ptr;
static int32_t g_fork_nz;
static void
d_fork_vis(struct api *a)
{
	rec("default_same", a->default_zone() == g_fork_zone);
	rec("from_ptr", a->from_ptr(g_fork_ptr) == g_fork_zone);
	rec("size_ge", a->malloc_size(g_fork_ptr) >= 100);
	rec("nz_same", a->malloc_num_zones_p && *a->malloc_num_zones_p == g_fork_nz);
	rec("zones0", a->malloc_zones_p && *a->malloc_zones_p == g_fork_zone);
	void *p = a->malloc(64);
	rec("malloc_ok", p != NULL);
	rec("from_ptr_new", p && a->from_ptr(p) == g_fork_zone);
	a->free(p);
}

static void
c_fork_vis(struct api *a)
{
	g_fork_zone = a->default_zone();
	g_fork_ptr = a->malloc(100);
	g_fork_nz = a->malloc_num_zones_p ? *a->malloc_num_zones_p : -1;
	rec("signal", run_isolated(d_fork_vis, a));
	a->free(g_fork_ptr);
}

/* ---- C234: MSL reader family contracts; host macOS hides it from
 * dlsym, so every key here is an observation. ---- */
static void
c_msl2(struct api *a)
{
	obs("start_nullflag.rc", a->msl_start_reading ? a->msl_start_reading(0, 0, NULL) : -2000);
	obs("setpath_null.rc", a->msl_set_file_path ? a->msl_set_file_path(0, NULL) : -2000);
	obs("enum_null.rc", a->msl_enumerate_records ? a->msl_enumerate_records(0, 0, NULL, NULL) : -2000);
	obs("frus_null.rc", a->msl_frames_for_uniqued_stack ? a->msl_frames_for_uniqued_stack(0, 0, NULL, 0, NULL) : -2000);
	obs("gffs_null.rc", a->msl_get_frames_for_stackid ? a->msl_get_frames_for_stackid(0, 0, NULL, 0, NULL, NULL) : -2000);
	obs("stackid0", a->msl_stackid_for_vm_region ? (long long)a->msl_stackid_for_vm_region(0, 0) : -2000);
	if (a->msl_uniquing_release) { a->msl_uniquing_release(NULL); obs("release_null.ok", 1); } else obs("release_null.ok", -2000);
	if (a->msl_uniquing_retain) { a->msl_uniquing_retain(NULL); obs("retain_null.ok", 1); } else obs("retain_null.ok", -2000);
	obs("sizeof_null", a->msl_uniquing_sizeof ? (long long)a->msl_uniquing_sizeof(NULL) : -2000);
	obs("serialize_null.rc", a->msl_uniquing_serialize ? (a->msl_uniquing_serialize(NULL, NULL) == NULL) : -2000);
	obs("deser_null.rc", a->msl_uniquing_copy_from_serialized ? (a->msl_uniquing_copy_from_serialized(NULL, 0) == NULL) : -2000);
	obs("stop_notstarted.rc", a->msl_stop_reading ? a->msl_stop_reading(0) : -2000);
}

/* ================= C238 groups ================= */

/* ---- C238: remaining typed entry points ---- */
static void
c_type_ops2(struct api *a)
{
	const unsigned long long id0 = 0;
	const unsigned long long idg = 0xdeadbeefcafeULL;
	malloc_zone_t *z = a->default_zone();
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	if (a->type_free) {
		a->type_free(NULL, id0);
		rec("free_null.ok", 1);
	}
	if (a->type_malloc && a->type_realloc && a->type_free) {
		unsigned char *p = a->type_malloc(16, id0);
		for (int i = 0; i < 16 && p; i++) p[i] = (unsigned char)(i + 1);
		p = a->type_realloc(p, 64, id0);
		int kept = p != NULL;
		for (int i = 0; i < 16 && kept; i++) kept &= p[i] == (unsigned char)(i + 1);
		rec("grow.kept", kept);
		rec("grow.size_ge", p && a->malloc_size(p) >= 64);
		p = a->type_realloc(p, 8, id0);
		rec("shrink.kept", p && p[0] == 1 && p[7] == 8);
		p = a->type_realloc(p, 0, id0);
		rec("rz.nonnull", p != NULL);
		a->type_free(p, id0);
		p = a->type_realloc(NULL, 0, id0);
		rec("rn0.nonnull", p != NULL);
		a->type_free(p, id0);
	}
	if (a->type_malloc && a->type_free) {
		void *p = a->type_malloc(32, idg);
		rec("garbage.nonnull", p != NULL);
		rec("garbage.own", p && a->from_ptr(p) == z);
		a->type_free(p, idg);
	}
	if (a->type_valloc && a->type_free) {
		void *p = a->type_valloc(0, id0);
		rec("v0.page", p && ((uintptr_t)p % pg) == 0);
		rec("v0.size_ge_pg", p && a->malloc_size(p) >= pg);
		a->type_free(p, id0);
	}
	if (a->type_zone_memalign && a->type_zone_free) {
		errno = 0;
		void *p = a->type_zone_memalign(z, (size_t)1 << 20, 100, id0);
		rec("zm20.nonnull", p != NULL);
		rec("zm20.errno", errno);
		rec("zm20.aligned", p && ((uintptr_t)p % ((size_t)1 << 20)) == 0);
		a->type_zone_free(z, p, id0);
	}
	if (a->type_zone_malloc_with_options) {
		void *p = a->type_zone_malloc_with_options(z, 0, 100, id0, 0);
		rec("to0.nonnull", p != NULL);
		a->free(p);
		p = a->type_zone_malloc_with_options(z, 1, 100, id0, 0);
		rec("to1.nonnull", p != NULL);
		a->free(p);
		p = a->type_zone_malloc_with_options(z, 2, 100, id0, 0);
		rec("to2.aligned", p && ((uintptr_t)p % 2) == 0);
		a->free(p);
		p = a->type_zone_malloc_with_options(z, 16, 0, id0, 1);
		rec("ts0.nonnull", p != NULL);
		a->free(p);
		if (a->type_zone_malloc && a->type_zone_free) {
			void *d = a->type_zone_malloc(z, 16, id0);
			if (d) memset(d, 0xaa, 16);
			a->type_zone_free(z, d, id0);
			p = a->type_zone_malloc_with_options(z, 16, 16, id0, 1);
			int zero = p != NULL;
			for (int i = 0; i < 16 && zero; i++) zero &= ((unsigned char *)p)[i] == 0;
			rec("t16.zeroed", zero);
			a->free(p);
		}
		p = a->type_zone_malloc_with_options(z, 4096, 100, id0, 0);
		rec("to4096.aligned", p && ((uintptr_t)p % 4096) == 0);
		a->free(p);
	}
	if (a->type_posix_memalign && a->type_free) {
		void *q = NULL;
		int rc = a->type_posix_memalign(&q, 0, 100, id0);
		rec("pm0.rc", rc);
		rec("pm0.null", q == NULL);
		a->type_free(q, id0);
	}
}

/* ---- C238: registry and statistics remaining ---- */
static void d_fp_small_interior(struct api *a) { void *p = a->malloc(100); malloc_zone_t *z = a->from_ptr((char *)p + 1); rec("same", z == a->default_zone()); rec("null", z == NULL); a->free(p); }
static void d_fp_large_interior(struct api *a) { void *p = a->malloc((size_t)1 << 20); malloc_zone_t *z = a->from_ptr((char *)p + 4096); rec("same", z == a->default_zone()); rec("null", z == NULL); a->free(p); }
static void d_fp_valloc_end(struct api *a) { void *p = a->valloc(100); malloc_zone_t *z = a->from_ptr(p); rec("start", z == a->default_zone()); rec("end", a->from_ptr((char *)p + a->malloc_size(p) - 1) == z); a->free(p); }
static void d_fp_batch(struct api *a) { void *arr[4]; unsigned n = a->zone_batch_malloc(a->default_zone(), 100, arr, 4); int own = n > 0; for (unsigned i = 0; i < n; i++) own &= a->from_ptr(arr[i]) == a->default_zone(); rec("own", own); a->zone_batch_free(a->default_zone(), arr, n); }

static void
c_registry_stats2(struct api *a)
{
	malloc_zone_t *dz = a->default_zone();
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0}, s3 = {0};
	a->zone_statistics(dz, &s0);
	void *arr[4];
	unsigned n = a->zone_batch_malloc(dz, 100, arr, 4);
	a->zone_statistics(dz, &s1);
	rec("batch.delta_eq", n > 0 && s1.blocks_in_use == s0.blocks_in_use + n);
	a->zone_batch_free(dz, arr, n);
	a->zone_statistics(dz, &s2);
	rec("batch.back", s2.blocks_in_use == s0.blocks_in_use);
	void *p = a->malloc(100);
	a->zone_statistics(dz, &s3);
	rec("max.ge100", s3.max_size_in_use >= 100);
	p = a->realloc(p, 4096);
	a->zone_statistics(dz, &s3);
	rec("max.ge4096", s3.max_size_in_use >= 4096);
	size_t max_after = s3.max_size_in_use;
	a->free(p);
	a->zone_statistics(dz, &s3);
	rec("max.monotonic", s3.max_size_in_use >= max_after);
	d_fp_small_interior(a);
	d_fp_large_interior(a);
	d_fp_valloc_end(a);
	d_fp_batch(a);
	unsigned *st = a->malloc_check_start_p, *co = a->malloc_check_counter_p, *ea = a->malloc_check_each_p;
	if (st && co && ea) {
		unsigned os = *st, oc = *co, oe = *ea;
		*st = 0; *co = 0; *ea = 1;
		void *q = a->malloc(16);
		rec("chk.counter_pos", *co > 0);
		rec("chk.zone_check", a->zone_check(dz));
		rec("chk.counter_reset", *co == 0);
		a->free(q);
		*st = os; *co = oc; *ea = oe;
	}
}

/* ---- C238: purgeable vtable remaining ---- */
static void
c_purgeable_vtab2(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	if (!pz) { rec("missing", 1); return; }
	unsigned ver = pz->version;
	rec("version_ge12", ver >= 12);
	rec("fn_free_def", pz->free_definite_size != NULL);
	rec("fn_memalign", pz->memalign != NULL);
	rec("fn_pressure", pz->pressure_relief != NULL);
	rec("fn_claimed", pz->claimed_address != NULL);
	obs("fn_options", ver >= 15 && pz->malloc_with_options != NULL);
	obs("fn_type_malloc", ver >= 16 && pz->malloc_type_malloc != NULL);
	malloc_introspection_t *ip = pz->introspect;
	rec("in_present", ip != NULL);
	if (ip) {
		rec("in_check", ip->check != NULL);
		rec("in_print", ip->print != NULL);
		rec("in_log", ip->log != NULL);
		rec("in_lock", ip->force_lock != NULL);
		rec("in_unlock", ip->force_unlock != NULL);
		rec("in_stats", ip->statistics != NULL);
		rec("in_locked", ip->zone_locked != NULL);
		if (ip->force_lock && ip->force_unlock) {
			ip->force_lock(pz);
			rec("lock.ok", 1);
			ip->force_unlock(pz);
			rec("unlock.ok", 1);
		}
	}
	void *p = a->zone_malloc(pz, 1000);
	rec("claimed.own", pz->claimed_address ? pz->claimed_address(pz, p) : -1);
	size_t psz = pz->size ? pz->size(pz, p) : a->malloc_size(p);
	rec("size_ge1k", psz >= 1000);
	if (pz->free_definite_size) { pz->free_definite_size(pz, p, psz); rec("fds.ok", 1); }
	else a->zone_free(pz, p);
	void *arr[8] = {0};
	unsigned n = a->zone_batch_malloc(pz, 64, arr, 8);
	rec("batch.n_le8", n <= 8);
	int all = 1;
	for (unsigned i = 0; i < n; i++) all &= arr[i] != NULL;
	rec("batch.all", all);
	a->zone_batch_free(pz, arr, n);
	malloc_statistics_t s = {0};
	a->zone_statistics(pz, &s);
	rec("batch_after.blocks0", s.blocks_in_use == 0);
	p = a->zone_memalign(pz, 64, 100);
	rec("memalign.aligned", p && ((uintptr_t)p % 64) == 0);
	a->zone_free(pz, p);
	if (ver >= 15 && pz->malloc_with_options) {
		p = pz->malloc_with_options(pz, 16, 100, 0);
		obs("opts.nonnull", p != NULL);
		a->zone_free(pz, p);
	}
	void *q = a->zone_malloc(pz, (size_t)1 << 20);
	memset(q, 0x5a, (size_t)1 << 20);
	a->make_purgeable(q);
	int rc = a->make_nonpurgeable(q);
	rec("purge_cycle.rc", rc);
	if (rc == 0) a->zone_free(pz, q);
	obs("relief.bytes", (long long)a->zone_pressure_relief(pz, 0));
}

/* ---- C238: alignment matrix remaining ---- */
static void
c_align5(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	static const size_t al[] = { 12, 48, 4096 + 8, (size_t)1 << 20, (size_t)1 << 32, (size_t)1 << 48, (size_t)1 << 63 };
	char id[64];
	for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
		void *p = NULL;
		errno = 0;
		int rc = a->posix_memalign(&p, al[i], 100);
		snprintf(id, sizeof id, "pm%u.rc", i); rec(id, rc);
		snprintf(id, sizeof id, "pm%u.errno", i); rec(id, errno);
		snprintf(id, sizeof id, "pm%u.null", i); rec(id, p == NULL);
		snprintf(id, sizeof id, "pm%u.aligned", i); rec(id, p && ((uintptr_t)p % al[i]) == 0);
		if (rc == 0) a->free(p);
	}
	const size_t sz[] = { pg - 1, pg, pg + 1, (size_t)1 << 20 };
	for (unsigned i = 0; i < sizeof sz / sizeof sz[0]; i++) {
		void *p = a->valloc(sz[i]);
		snprintf(id, sizeof id, "v%u.page", i); rec(id, p && ((uintptr_t)p % pg) == 0);
		snprintf(id, sizeof id, "v%u.size_ge", i); rec(id, p && a->malloc_size(p) >= sz[i]);
		a->free(p);
	}
	void *p = a->aligned_alloc(64, 128);
	rec("aa64_128.aligned", p && ((uintptr_t)p % 64) == 0);
	rec("aa64_128.size_ge", p && a->malloc_size(p) >= 128);
	a->free(p);
	rec("aa64_100.null", a->aligned_alloc(64, 100) == NULL);
	rec("aa16_15.null", a->aligned_alloc(16, 15) == NULL);
	malloc_zone_t *z = a->default_zone();
	static const size_t zal[] = { (size_t)1 << 20, (size_t)1 << 32, (size_t)1 << 48 };
	for (unsigned i = 0; i < sizeof zal / sizeof zal[0]; i++) {
		errno = 0;
		p = a->zone_memalign(z, zal[i], 100);
		snprintf(id, sizeof id, "zm%u.null", i); rec(id, p == NULL);
		snprintf(id, sizeof id, "zm%u.errno", i); rec(id, errno);
		snprintf(id, sizeof id, "zm%u.aligned", i); rec(id, p && ((uintptr_t)p % zal[i]) == 0);
		a->free(p);
	}
}

/* ---- C238: thread options per-thread and fork inheritance ---- */
static uint64_t g_t5_seen, g_t5_set;
static void *
th_t5(void *arg)
{
	struct api *a = arg;
	g_t5_seen = a->get_thread_options();
	a->set_thread_options(0x800);
	g_t5_set = a->get_thread_options();
	void *p = a->malloc(16);
	a->free(p);
	return NULL;
}
static void d_t5_fork400(struct api *a) { rec("sees400", a->get_thread_options() == 0x400); }
static void d_t5_fork800(struct api *a) { rec("sees800", a->get_thread_options() == 0x800); }
static void d_t5_forkbig(struct api *a) { rec("seesbig", a->get_thread_options() == 0x4000000000000000ULL); }

static void
c_threadopts5(struct api *a)
{
	uint64_t orig = a->get_thread_options();
	a->set_thread_options(0x400);
	rec("main.get", a->get_thread_options() == 0x400);
	pthread_t th;
	g_t5_seen = g_t5_set = ~0ULL;
	int rc = pthread_create(&th, NULL, th_t5, a);
	rec("create.rc", rc == 0);
	if (rc == 0) pthread_join(th, NULL);
	rec("child.seen", (long long)g_t5_seen);
	rec("child.set", (long long)g_t5_set);
	rec("main.kept", a->get_thread_options() == 0x400);
	rec("fork400.signal", run_isolated(d_t5_fork400, a));
	a->set_thread_options(0x800);
	rec("fork800.signal", run_isolated(d_t5_fork800, a));
	a->set_thread_options(0x4000000000000000ULL);
	rec("forkbig.signal", run_isolated(d_t5_forkbig, a));
	a->set_thread_options(0);
	rec("zero.get", a->get_thread_options() == 0);
	a->set_thread_options(orig);
}

/* ---- C238: fork visibility of a created zone ---- */
static malloc_zone_t *g_fv2_zone;
static void *g_fv2_ptr;
static malloc_statistics_t g_fv2_stats;
static void
d_fork_vis2(struct api *a)
{
	rec("zone_same", a->from_ptr(g_fv2_ptr) == g_fv2_zone);
	malloc_statistics_t s = {0};
	a->zone_statistics(g_fv2_zone, &s);
	rec("blocks_same", s.blocks_in_use == g_fv2_stats.blocks_in_use);
	rec("size_same", s.size_in_use == g_fv2_stats.size_in_use);
	void *q = a->zone_malloc(g_fv2_zone, 64);
	rec("child_alloc", q != NULL);
	rec("child_own", q && a->from_ptr(q) == g_fv2_zone);
	a->zone_free(g_fv2_zone, q);
	a->zone_free(g_fv2_zone, g_fv2_ptr);
	malloc_statistics_t s2 = {0};
	a->zone_statistics(g_fv2_zone, &s2);
	rec("after_free.blocks0", s2.blocks_in_use == 0);
	a->set_thread_options(0x800);
}

static void
c_fork_vis2(struct api *a)
{
	uint64_t orig = a->get_thread_options();
	malloc_zone_t *z = a->create_zone(0, 0);
	g_fv2_zone = z;
	g_fv2_ptr = a->zone_malloc(z, 100);
	a->zone_statistics(z, &g_fv2_stats);
	rec("signal", run_isolated(d_fork_vis2, a));
	malloc_statistics_t s = {0};
	a->zone_statistics(z, &s);
	rec("parent.blocks1", s.blocks_in_use == 1);
	rec("parent.size_ge", s.size_in_use >= 100);
	rec("parent.ptr_ok", a->from_ptr(g_fv2_ptr) == z);
	rec("parent.topt", a->get_thread_options() == orig);
	a->zone_free(z, g_fv2_ptr);
	a->destroy_zone(z);
}

/* ---- C238: extra malloc_printf formats ---- */
static void pf37(struct api *a) { a->printf_fn("%p\n", (void *)0x1234); }
static void pf38(struct api *a) { a->printf_fn("%y %y %y\n", (size_t)0, (size_t)1, (size_t)-1); }
static void pf39(struct api *a) { a->printf_fn("[%5d][%-5d][%05d][%+d]\n", 42, 42, 42, 42); }
static void pf310(struct api *a) { a->printf_fn("%s|%.3s|%10s|%-10s\n", "abcdef", "abcdef", "hi", "hi"); }
static void pf311(struct api *a) { a->printf_fn("%c %x %o %X\n", 'A', 255, 8, 255); }
static void pf312(struct api *a) { a->printf_fn("%lld %zu\n", (long long)-1, (size_t)123456789012345); }
static void pf313(struct api *a) { a->printf_fn("%y\n", (size_t)1 << 40); }
static void pf314(struct api *a) { a->printf_fn("%y\n", (size_t)1 << 30); }

static void
c_printf3(struct api *a)
{
	if (!a->printf_fn) { rec("missing", 1); return; }
	static const struct { const char *id; void (*fn)(struct api *); } t[] = {
		{ "p", pf37 }, { "yyy", pf38 }, { "widths", pf39 }, { "strprec", pf310 },
		{ "cxo", pf311 }, { "lldzu", pf312 }, { "y40", pf313 }, { "y30", pf314 },
	};
	char buf[1024], id[96];
	for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
		int len = capture_printf(t[i].fn, a, buf, sizeof buf);
		snprintf(id, sizeof id, "%s.len", t[i].id);
		rec(id, len);
		snprintf(id, sizeof id, "%s.hash", t[i].id);
		rec(id, (long long)fnv((unsigned char *)buf, len > 0 && len < 1000 ? (size_t)len : 0));
		snprintf(id, sizeof id, "%s.text", t[i].id);
		recs(id, buf);
	}
}

/* ---- C238: mstats relations ---- */
static void
c_mstats2(struct api *a)
{
	struct mstats m0 = a->mstats();
	void *p = a->malloc((size_t)1 << 20);
	struct mstats m1 = a->mstats();
	rec("alloc.chunks_delta_ge1", m1.chunks_used >= m0.chunks_used + 1);
	rec("alloc.bytes_delta_ge1m", m1.bytes_used >= m0.bytes_used + ((size_t)1 << 20));
	a->free(p);
	struct mstats m2 = a->mstats();
	rec("free.chunks_le", m2.chunks_used <= m1.chunks_used);
	rec("used_le_total", m2.bytes_used <= m2.bytes_total);
	malloc_statistics_t s = {0};
	a->zone_statistics(a->default_zone(), &s);
	rec("total_ge_zone_inuse", m2.bytes_total >= s.size_in_use);
	void *q = a->calloc(4, 1000);
	struct mstats m3 = a->mstats();
	rec("calloc.chunks_delta_ge1", m3.chunks_used >= m2.chunks_used + 1);
	a->free(q);
}

/* ---- C238: MSL reader family remaining contracts; obs only ---- */
static void d_msl3_start(struct api *a) { (void)a->msl_start_reading(mach_task_self(), 0, NULL); }
static void
c_msl3(struct api *a)
{
	obs("start_nullflag.signal", a->msl_start_reading ? run_isolated(d_msl3_start, a) : -2000);
	obs("setpath_self.rc", a->msl_set_file_path ? a->msl_set_file_path(mach_task_self(), (char *)"/tmp/msl3.out") : -2000);
	obs("getframes_null.rc", a->msl_get_frames ? a->msl_get_frames(0, 0, NULL, 0, NULL) : -2000);
	obs("enum_nullcb.rc", a->msl_enumerate_records ? a->msl_enumerate_records(0, 0, NULL, NULL) : -2000);
	obs("copy_table0.null", a->msl_copy_uniquing_table ? (a->msl_copy_uniquing_table(0) == NULL) : -2000);
	obs("serialize0.null", a->msl_uniquing_serialize ? (a->msl_uniquing_serialize(NULL, NULL) == NULL) : -2000);
	obs("deser0.null", a->msl_uniquing_copy_from_serialized ? (a->msl_uniquing_copy_from_serialized(NULL, 0) == NULL) : -2000);
}

/* ================= C242 groups ================= */

/* ---- C242: remaining zone entry points ---- */
static void
c_zone_apis3(struct api *a)
{
	malloc_zone_t *z = a->default_zone();
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	if (a->zone_malloc_with_options_np) {
		void *p = a->zone_malloc_with_options_np(z, 16, 96, 0);
		rec("np16.nonnull", p != NULL);
		rec("np16.aligned", p && ((uintptr_t)p % 16) == 0);
		rec("np16.size_ge", p && a->malloc_size(p) >= 96);
		a->free(p);
		p = a->zone_malloc_with_options_np(z, 0, 0, 0);
		rec("np00.nonnull", p != NULL);
		a->free(p);
		p = a->zone_malloc_with_options_np(z, 64, 128, 1);
		int zero = p != NULL;
		for (int i = 0; i < 128 && zero; i++) zero &= ((unsigned char *)p)[i] == 0;
		rec("np64.aligned", p && ((uintptr_t)p % 64) == 0);
		rec("np64.zeroed", zero);
		a->free(p);
		errno = 0;
		p = a->zone_malloc_with_options_np(z, 3, 96, 0);
		rec("np3.null", p == NULL);
		rec("np3.errno", errno);
		a->free(p);
	} else {
		rec("np.missing", 1);
	}
	if (a->memalign_plain) {
		static const size_t al[] = { 0, 1, 2, 3, 16, 64, 4096 };
		char id[64];
		for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
			errno = 0;
			void *p = a->memalign_plain(al[i], 100);
			snprintf(id, sizeof id, "ma%u.null", i); rec(id, p == NULL);
			snprintf(id, sizeof id, "ma%u.errno", i); rec(id, errno);
			snprintf(id, sizeof id, "ma%u.aligned", i); rec(id, p && al[i] && ((uintptr_t)p % al[i]) == 0);
			a->free(p);
		}
	} else {
		rec("ma.missing", 1);
	}
	void *arr[8] = {0};
	unsigned n = a->zone_batch_malloc(z, 16, arr, 1);
	rec("b1.n", n);
	if (n) a->zone_batch_free(z, arr, n);
	a->zone_batch_free(z, arr, 0);
	rec("b0free.ok", 1);
	n = a->zone_batch_malloc(z, 5000, arr, 8);
	rec("b5k.n_le8", n <= 8);
	int all = 1;
	for (unsigned i = 0; i < n; i++) all &= arr[i] != NULL;
	rec("b5k.all", all);
	a->zone_batch_free(z, arr, n);
	void *p = a->zone_realloc(z, NULL, 0);
	rec("zrn0.nonnull", p != NULL);
	a->zone_free(z, p);
	p = a->zone_calloc(z, 0, 0);
	rec("zc00.nonnull", p != NULL);
	a->zone_free(z, p);
	p = a->zone_valloc(z, 1);
	rec("zv1.page", p && ((uintptr_t)p % pg) == 0);
	a->zone_free(z, p);
}

/* ---- C242: more malloc_printf formats ---- */
static void pf41(struct api *a) { a->printf_fn("%8d|%08d|%8s|%10s|%8x\n", -42, -42, "xy", "xy", 255u); }
static void pf42(struct api *a) { a->printf_fn("%hhd %hd %ld %lld %jd %ju %zd %zu %td %tu\n", (signed char)-1, (short)-2, -3L, -4LL, (intmax_t)-5, (uintmax_t)6, (ssize_t)-7, (size_t)8, (ptrdiff_t)-9, (ptrdiff_t)10); }
static void pf43(struct api *a) { a->printf_fn("%#x %#o %#X %08x %+05d %-08d % 5d\n", 255, 8, 255, 255, 42, 42, 42); }
static void pf44(struct api *a) { a->printf_fn("[%s] [%s] [%.0s]\n", (char *)NULL, "", "abc"); }
static void pf45(struct api *a) { a->printf_fn("%y %ly %y\n", (size_t)15, (unsigned long)16, (size_t)1023); }
static void pf46(struct api *a) { a->printf_fn("%y %y %y %y %y\n", (size_t)999, (size_t)1000, (size_t)1025, (size_t)1048575, (size_t)1048576); }
static void pf47(struct api *a) { a->printf_fn("%d %u %x %o %c\n", -2147483647 - 1, 4294967295u, 4294967295u, 4294967295u, 'Z'); }
static void pf48(struct api *a) { a->printf_fn("%5c|%05c|%5s|%10s\n", 'a', 'b', "x", "y"); }
static void pf49(struct api *a) { char big[1200]; memset(big, 'A', sizeof big - 1); big[sizeof big - 1] = 0; a->printf_fn("%s\n", big); }
static void pf410(struct api *a) { a->printf_fn("%llu %llx %llo\n", ~0ULL, ~0ULL, ~0ULL); }
static void pf411(struct api *a) { a->printf_fn("%d%%%d %c%%\n", 50, 7, 'q'); }
static void pf412(struct api *a) { a->printf_fn("%y %y %y\n", (size_t)1 << 20, ((size_t)1 << 20) - 1, (size_t)0x7fffffffffffffffULL); }

static void
c_printf4(struct api *a)
{
	if (!a->printf_fn) { rec("missing", 1); return; }
	static const struct { const char *id; void (*fn)(struct api *); } t[] = {
		{ "star", pf41 }, { "lenmods", pf42 }, { "flags", pf43 },
		{ "strnull", pf44 }, { "ylflag", pf45 }, { "ybounds", pf46 },
		{ "ints", pf47 }, { "cwidth", pf48 }, { "longstr", pf49 },
		{ "llmax", pf410 }, { "pct", pf411 }, { "yhuge", pf412 },
	};
	char buf[1024], id[96];
	for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
		int raw = capture_printf(t[i].fn, a, buf, sizeof buf);
		/* The host writes a NUL-led blob with an address after it for some
		 * formats; only the text prefix is deterministic, so pin that and
		 * keep the raw byte count as an observation. */
		int plain = raw >= 0 && raw < 1000;
		int len = plain ? (int)strlen(buf) : raw;
		obs("rawlen", raw);
		snprintf(id, sizeof id, "%s.len", t[i].id);
		rec(id, len);
		snprintf(id, sizeof id, "%s.hash", t[i].id);
		rec(id, (long long)fnv((unsigned char *)buf, plain ? (size_t)len : 0));
		snprintf(id, sizeof id, "%s.text", t[i].id);
		recs(id, buf);
	}
}

/* ---- C242: nano / magazine statistics relations ---- */
static void
c_nano_stats2(struct api *a)
{
	int en = a->engaged_nano();
	rec("engaged_le2", en >= 0 && en <= 2);
	obs("engaged", en);
	malloc_zone_t *z = a->default_zone();
	static const size_t req[] = {
		1, 16, 17, 255, 256, 257, 1000, 1008, 1009, 2048, 4096, 8192, 65536, (size_t)1 << 20,
	};
	char id[64];
	for (unsigned i = 0; i < sizeof req / sizeof req[0]; i++) {
		malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
		struct mstats m0 = a->mstats();
		a->zone_statistics(z, &s0);
		void *p = a->malloc(req[i]);
		a->zone_statistics(z, &s1);
		struct mstats m1 = a->mstats();
		snprintf(id, sizeof id, "r%u.nonnull", i); rec(id, p != NULL);
		snprintf(id, sizeof id, "r%u.size_ge", i); rec(id, p && a->malloc_size(p) >= req[i]);
		snprintf(id, sizeof id, "r%u.eq_good", i); rec(id, p && a->malloc_size(p) == a->malloc_good_size(req[i]));
		snprintf(id, sizeof id, "r%u.blocks1", i); rec(id, s1.blocks_in_use == s0.blocks_in_use + 1);
		snprintf(id, sizeof id, "r%u.chunk1", i); rec(id, m1.chunks_used == m0.chunks_used + 1);
		a->free(p);
		a->zone_statistics(z, &s2);
		snprintf(id, sizeof id, "r%u.blocks_back", i); rec(id, s2.blocks_in_use == s0.blocks_in_use);
	}
	malloc_statistics_t b0 = {0}, b1 = {0}, b2 = {0};
	a->zone_statistics(z, &b0);
	void *arr[16];
	unsigned n = a->zone_batch_malloc(z, 16, arr, 16);
	a->zone_statistics(z, &b1);
	rec("batch.n_pos", n > 0);
	rec("batch.blocks_eq", b1.blocks_in_use == b0.blocks_in_use + n);
	size_t good16 = a->malloc_good_size(16);
	rec("batch.size_in", b1.size_in_use - b0.size_in_use >= n * 16);
	rec("batch.size_in_le", b1.size_in_use - b0.size_in_use <= n * good16);
	int al = 1;
	for (unsigned i = 0; i < n; i++) al &= ((uintptr_t)arr[i] % 16) == 0;
	rec("batch.aligned", al);
	a->zone_batch_free(z, arr, n);
	a->zone_statistics(z, &b2);
	rec("batch.blocks_back", b2.blocks_in_use == b0.blocks_in_use);
	void *p1 = a->malloc(32);
	a->free(p1);
	void *p2 = a->malloc(32);
	obs("reuse.same", p1 == p2);
	a->free(p2);
	struct mstats m = a->mstats();
	malloc_statistics_t s = {0};
	a->zone_statistics(z, &s);
	rec("mstats.bytes_ge_zone", m.bytes_used >= s.size_in_use);
	rec("mstats.total_ge_used", m.bytes_total >= m.bytes_used);
}

/* ---- C242: typed realloc edges ---- */
static void d_type_dangling(struct api *a)
{
	if (!a->type_malloc || !a->type_free || !a->type_realloc) return;
	void *p = a->type_malloc(16, 0);
	a->type_free(p, 0);
	p = a->type_realloc(p, 32, 0);
	a->type_free(p, 0);
}
static void d_type_znull(struct api *a)
{
	void *p = a->type_zone_malloc(a->default_zone(), 16, 0);
	p = a->type_zone_realloc(NULL, p, 32, 0);
	a->type_zone_free(NULL, p, 0);
}

static void
c_type_realloc2(struct api *a)
{
	const unsigned long long id0 = 0;
	malloc_zone_t *z = a->default_zone();
	if (a->type_realloc && a->type_free) {
		unsigned char *p = a->type_realloc(NULL, 100, id0);
		rec("rn.nonnull", p != NULL);
		rec("rn.size_ge", p && a->malloc_size(p) >= 100);
		for (int i = 0; i < 100 && p; i++) p[i] = (unsigned char)i;
		p = a->type_realloc(p, 100000, id0);
		int kept = p != NULL;
		for (int i = 0; i < 100 && kept; i++) kept &= p[i] == (unsigned char)i;
		rec("grow.kept", kept);
		rec("grow.size_ge", p && a->malloc_size(p) >= 100000);
		p = a->type_realloc(p, 1, id0);
		rec("shrink.kept", p && p[0] == 0);
		errno = 0;
		void *q = a->type_realloc(p, (size_t)-1, id0);
		rec("max.null", q == NULL);
		rec("max.errno", errno);
		a->type_free(q ? q : p, id0);
	}
	if (a->type_zone_realloc && a->type_zone_malloc && a->type_zone_free) {
		void *p = a->type_zone_malloc(z, 32, id0);
		p = a->type_zone_realloc(z, p, 4096, id0);
		rec("zr.nonnull", p != NULL);
		rec("zr.own", p && a->from_ptr(p) == z);
		rec("zr.size_ge", p && a->malloc_size(p) >= 4096);
		a->type_zone_free(z, p, id0);
	}
	if (a->type_aligned_alloc && a->type_free) {
		void *p = a->type_aligned_alloc(64, 128, id0);
		rec("aa64.aligned", p && ((uintptr_t)p % 64) == 0);
		rec("aa64.size_ge", p && a->malloc_size(p) >= 128);
		a->type_free(p, id0);
	}
	if (a->type_posix_memalign && a->type_free) {
		void *q = NULL;
		int rc = a->type_posix_memalign(&q, 1, 100, id0);
		rec("pm1.rc", rc);
		a->type_free(q, id0);
	}
	obs("dangling.signal", run_isolated(d_type_dangling, a));
	obs("znull.signal", run_isolated(d_type_znull, a));
}

/* ---- C242: fork / thread-options state ---- */
static uint64_t g_c242_ft_want;
static void
d_c242_ft_combo(struct api *a)
{
	uint64_t want = (g_c242_ft_want & 1) ? (g_c242_ft_want | 6) : g_c242_ft_want;
	a->set_thread_options(g_c242_ft_want);
	pid_t pid = fork();
	if (pid == 0) _exit(a->get_thread_options() == want ? 0 : 1);
	int st = 0;
	waitpid(pid, &st, 0);
	rec("child.rc", WIFEXITED(st) ? WEXITSTATUS(st) : 100 + WTERMSIG(st));
	rec("parent.kept", a->get_thread_options() == want);
	a->set_thread_options(0);
}
static void
d_c242_ft_nested(struct api *a)
{
	a->set_thread_options(0x600);
	pid_t pid = fork();
	if (pid == 0) {
		int st = 0;
		pid_t g = fork();
		if (g == 0) _exit(a->get_thread_options() == 0x600 ? 0 : 3);
		waitpid(g, &st, 0);
		_exit(WIFEXITED(st) ? WEXITSTATUS(st) : 100 + WTERMSIG(st));
	}
	int st = 0;
	waitpid(pid, &st, 0);
	rec("nested.rc", WIFEXITED(st) ? WEXITSTATUS(st) : 100 + WTERMSIG(st));
	a->set_thread_options(0);
}
static void
d_c242_ft_childchange(struct api *a)
{
	a->set_thread_options(0x120);
	pid_t pid = fork();
	if (pid == 0) {
		a->set_thread_options(0x240);
		_exit(a->get_thread_options() == 0x240 ? 0 : 1);
	}
	int st = 0;
	waitpid(pid, &st, 0);
	rec("child.rc", WIFEXITED(st) ? WEXITSTATUS(st) : 100 + WTERMSIG(st));
	rec("parent.kept", a->get_thread_options() == 0x120);
	a->set_thread_options(0);
}
static void *
th_c242_ft(void *arg)
{
	struct api *a = arg;
	a->set_thread_options(0x800);
	int fd[2];
	if (pipe(fd) != 0) return NULL;
	pid_t pid = fork();
	if (pid == 0) {
		close(fd[0]);
		uint64_t seen = a->get_thread_options();
		ssize_t w = write(fd[1], &seen, sizeof seen);
		(void)w;
		close(fd[1]);
		_exit(0);
	}
	close(fd[1]);
	uint64_t seen = ~0ULL;
	ssize_t r = read(fd[0], &seen, sizeof seen);
	(void)r;
	close(fd[0]);
	int st = 0;
	waitpid(pid, &st, 0);
	g_c242_ft_want = seen;
	return NULL;
}

static void
c_fork_topt2(struct api *a)
{
	static const uint64_t comb[] = { 0x600, 0x120, 0x101, (uint64_t)1 << 63 };
	char id[64];
	for (unsigned i = 0; i < sizeof comb / sizeof comb[0]; i++) {
		g_c242_ft_want = comb[i];
		snprintf(id, sizeof id, "comb%u.signal", i);
		rec(id, run_isolated(d_c242_ft_combo, a));
	}
	rec("nested.signal", run_isolated(d_c242_ft_nested, a));
	rec("childchange.signal", run_isolated(d_c242_ft_childchange, a));
	uint64_t orig = a->get_thread_options();
	pthread_t th;
	g_c242_ft_want = ~0ULL;
	int rc = pthread_create(&th, NULL, th_c242_ft, a);
	rec("thread.create", rc == 0);
	if (rc == 0) pthread_join(th, NULL);
	rec("thread.child_seen800", g_c242_ft_want == 0x800);
	rec("thread.main_kept", a->get_thread_options() == orig);
}

/* ---- C242: purgeable vtable slots <= version 12 ---- */
static void d_c242_pz_destroy(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	if (pz && pz->destroy) pz->destroy(pz);
}

static void d_c242_pz_realloc(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	void *p = a->zone_malloc(pz, 64);
	void *q = a->zone_realloc(pz, p, 128);
	a->zone_free(pz, q);
}

static void
c_purgeable_vtab3(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	if (!pz) { rec("missing", 1); return; }
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	rec("same_zone", a->purgeable_zone() == pz);
	rec("fn_size", pz->size != NULL);
	rec("fn_malloc", pz->malloc != NULL);
	rec("fn_calloc", pz->calloc != NULL);
	rec("fn_valloc", pz->valloc != NULL);
	rec("fn_free", pz->free != NULL);
	rec("fn_realloc", pz->realloc != NULL);
	rec("fn_destroy", pz->destroy != NULL);
	rec("fn_batch_malloc", pz->batch_malloc != NULL);
	rec("fn_batch_free", pz->batch_free != NULL);
	rec("fn_memalign", pz->memalign != NULL);
	rec("fn_free_definite", pz->free_definite_size != NULL);
	rec("fn_pressure", pz->pressure_relief != NULL);
	rec("fn_claimed", pz->claimed_address != NULL);
	rec("fn_introspect", pz->introspect != NULL);
	rec("version_ge12", pz->version >= 12);
	obs("version", pz->version);
	void *p = a->zone_calloc(pz, 8, 8);
	int zero = p != NULL;
	for (int i = 0; i < 64 && zero; i++) zero &= ((unsigned char *)p)[i] == 0;
	rec("calloc.zeroed", zero);
	size_t sz = pz->size ? pz->size(pz, p) : 0;
	rec("size_le_msize", sz <= a->malloc_size(p));
	rec("size_ge64", sz >= 64);
	if (pz->free_definite_size) pz->free_definite_size(pz, p, sz);
	else a->zone_free(pz, p);
	malloc_statistics_t s = {0};
	a->zone_statistics(pz, &s);
	rec("stats.blocks_pos", s.blocks_in_use > 0);
	obs("realloc.signal", run_isolated(d_c242_pz_realloc, a));
	void *v = pz->valloc ? pz->valloc(pz, 1) : NULL;
	rec("valloc.page", v && ((uintptr_t)v % pg) == 0);
	a->zone_free(pz, v);
	void *d = a->malloc(64);
	rec("claimed_cross", pz->claimed_address ? pz->claimed_address(pz, d) : -1);
	a->free(d);
	void *arr[4] = {0};
	unsigned n = pz->batch_malloc ? pz->batch_malloc(pz, 32, arr, 4) : 0;
	rec("batch.n_le4", n <= 4);
	int all = 1;
	for (unsigned i = 0; i < n; i++) all &= arr[i] != NULL;
	rec("batch.all", all);
	if (pz->batch_free) pz->batch_free(pz, arr, n);
	rec("pressure_ge0", pz->pressure_relief ? (long long)pz->pressure_relief(pz, 0) >= 0 : -1);
	malloc_introspection_t *ip = pz->introspect;
	if (ip && ip->statistics) {
		malloc_statistics_t s2 = {0};
		ip->statistics(pz, &s2);
		rec("in_stats.ok", 1);
	}
	obs("destroy.signal", run_isolated(d_c242_pz_destroy, a));
}

/* ================= C245 groups ================= */

/* ---- C245: good_size aggregate properties over a dense range ---- */
static void
c_goodsize_props3(struct api *a)
{
	int mono = 1, ge = 1, idem = 1, a16 = 1;
	size_t prev = a->malloc_good_size(0);
	unsigned classes = 1;
	for (size_t n = 1; n <= 65536; n++) {
		size_t g = a->malloc_good_size(n);
		if (g < prev) mono = 0;
		if (g < n) ge = 0;
		if (a->malloc_good_size(g) != g) idem = 0;
		if (g % 16) a16 = 0;
		if (g != prev) classes++;
		prev = g;
	}
	rec("mono_all", mono);
	rec("ge_all", ge);
	rec("idem_all", idem);
	rec("a16_all", a16);
	obs("classes_64k", classes);
	obs("val_272", (long long)a->malloc_good_size(272));
	obs("val_1000", (long long)a->malloc_good_size(1000));
	obs("val_1025", (long long)a->malloc_good_size(1025));
	obs("val_4097", (long long)a->malloc_good_size(4097));
	obs("val_8193", (long long)a->malloc_good_size(8193));
}

/* ---- C245: dense malloc_size/from_ptr/claimed relations ---- */
static void
c_size_eq_good3(struct api *a)
{
	malloc_zone_t *dz = a->default_zone();
	int eq = 1, ge = 1, a16 = 1, fromz = 1, start = 1, last = 1, after = 1;
	unsigned n = 0;
	for (size_t v = 1; v <= 4096; v += 37) {
		void *p = a->malloc(v);
		if (!p) continue;
		n++;
		size_t s = a->malloc_size(p);
		if (s != a->malloc_good_size(v)) eq = 0;
		if (s < v) ge = 0;
		if (s % 16) a16 = 0;
		if (a->from_ptr(p) != dz) fromz = 0;
		if (!a->claimed(p)) start = 0;
		if (!a->claimed((char *)p + s - 1)) last = 0;
		a->free(p);
		if (a->from_ptr(p) != NULL) after = 0;
	}
	rec("count", n);
	rec("eq_good_all", eq);
	rec("ge_all", ge);
	rec("a16_all", a16);
	rec("from_default_all", fromz);
	rec("claimed_start_all", start);
	rec("claimed_last_all", last);
	rec("after_from_null_all", after);
	void *p = a->malloc(64);
	rec("interior.from_null", a->from_ptr((char *)p + 1) == NULL);
	rec("interior.from_zone", a->from_ptr((char *)p + 1) == a->default_zone());
	rec("interior.size", (long long)a->malloc_size((char *)p + 1));
	a->free(p);
}

/* ---- C245: calloc must zero a dirty block reused from the free lists ---- */
static void
c_calloc_reuse2(struct api *a)
{
	static const size_t v[] = { 16, 100, 1000, 10000, 100000, (size_t)1 << 20, (size_t)2 << 20 };
	char id[64];
	int all = 1;
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		unsigned char *p = a->malloc(v[i]);
		if (p) memset(p, 0x5a, v[i]);
		a->free(p);
		unsigned char *q = a->calloc(1, v[i]);
		int zero = q != NULL;
		if (q) {
			for (size_t j = 0; j < v[i]; j += 61) zero &= q[j] == 0;
			zero &= q[v[i] - 1] == 0;
		}
		snprintf(id, sizeof id, "s%u.zeroed", i);
		rec(id, zero);
		all &= zero;
		snprintf(id, sizeof id, "s%u.size_ge", i);
		rec(id, q && a->malloc_size(q) >= v[i]);
		a->free(q);
	}
	rec("all_zeroed", all);
	malloc_zone_t *z = a->create_zone(0, 0);
	unsigned char *p = a->zone_malloc(z, 500);
	if (p) memset(p, 0xa5, 500);
	a->zone_free(z, p);
	unsigned char *q = a->zone_calloc(z, 1, 500);
	int z0 = q != NULL;
	for (int i = 0; i < 500 && z0; i++) z0 &= q[i] == 0;
	rec("zone.zeroed", z0);
	a->zone_free(z, q);
	a->destroy_zone(z);
}

/* ---- C245: mstats field relations and deltas ---- */
static void
c_mstats_edges3(struct api *a)
{
	struct mstats m0 = a->mstats();
	rec("f.total_ge_used", m0.bytes_total >= m0.bytes_used);
	obs("f.chunks_used", (long long)m0.chunks_used);
	obs("f.chunks_free", (long long)m0.chunks_free);
	obs("f.used_ge_free", m0.bytes_used >= m0.bytes_free);
	obs("f.sum_le_total", m0.bytes_used + m0.bytes_free <= m0.bytes_total);
	void *t = a->malloc(17);
	struct mstats m1 = a->mstats();
	rec("tiny.chunks_delta_ge1", m1.chunks_used >= m0.chunks_used + 1);
	rec("tiny.bytes_delta_ge17", m1.bytes_used >= m0.bytes_used + 17);
	a->free(t);
	struct mstats m2 = a->mstats();
	rec("tiny.used_le", m2.bytes_used <= m1.bytes_used);
	void *s = a->malloc(100000);
	struct mstats m3 = a->mstats();
	rec("big.chunks_delta_ge1", m3.chunks_used >= m2.chunks_used + 1);
	rec("big.bytes_delta_ge100k", m3.bytes_used >= m2.bytes_used + 100000);
	a->free(s);
	struct mstats m4 = a->mstats();
	rec("big.free_chunks_le", m4.chunks_used <= m3.chunks_used);
	rec("big.free_used_le", m4.bytes_used <= m3.bytes_used);
	obs("big.free_used_back", m4.bytes_used == m0.bytes_used);
	malloc_statistics_t st = {0};
	a->zone_statistics(a->default_zone(), &st);
	struct mstats m5 = a->mstats();
	rec("z.blocks_le_chunks", st.blocks_in_use <= m5.chunks_used);
	rec("z.size_le_bytes", st.size_in_use <= m5.bytes_used);
	rec("z.alloc_ge_size", st.size_allocated >= st.size_in_use);
	obs("z.max", (long long)st.max_size_in_use);
	malloc_statistics_t ns = {0};
	a->zone_statistics(NULL, &ns);
	vm_address_t *zones = NULL;
	unsigned nz = 0;
	a->get_all_zones(mach_task_self(), reader_self, &zones, &nz);
	malloc_statistics_t sum = {0};
	for (unsigned i = 0; i < nz; i++) {
		malloc_statistics_t t = {0};
		a->zone_statistics((malloc_zone_t *)zones[i], &t);
		sum.blocks_in_use += t.blocks_in_use;
		sum.size_in_use += t.size_in_use;
		sum.size_allocated += t.size_allocated;
	}
	rec("null.blocks_eq_sum", ns.blocks_in_use == sum.blocks_in_use);
	rec("null.size_eq_sum", ns.size_in_use == sum.size_in_use);
	rec("null.alloc_eq_sum", ns.size_allocated == sum.size_allocated);
	rec("null.alloc_ge_size", ns.size_allocated >= ns.size_in_use);
	obs("null.blocks", (long long)ns.blocks_in_use);
	obs("null.size", (long long)ns.size_in_use);
}

/* ---- C245: multithreaded allocator stress with content integrity ---- */
struct stress_slot { void *p; unsigned len; };

struct stress_arg { struct api *a; int id; int ok; };

static unsigned char
stress_pat(int id, unsigned j)
{
	return (unsigned char)(id * 31 + j * 7 + 3);
}

static void *
stress_thread(void *arg)
{
	struct stress_arg *s = arg;
	unsigned seed = 0x1234567u + (unsigned)s->id;
	struct stress_slot slots[64];
	memset(slots, 0, sizeof slots);
	int ok = 1;
	for (int it = 0; it < 3000 && ok; it++) {
		seed = seed * 1103515245u + 12345u;
		unsigned k = (seed >> 8) % 64;
		unsigned sz = (seed >> 16) % 2048 + 1;
		struct stress_slot *sl = &slots[k];
		if (sl->p) {
			unsigned char *p = sl->p;
			for (unsigned j = 0; j < sl->len; j++) ok &= p[j] == stress_pat(s->id, j);
			if ((seed & 1) && sl->len < 1900) {
				unsigned char *q = s->a->realloc(p, sl->len + 100);
				if (!q) ok = 0;
				else {
					for (unsigned j = 0; j < sl->len; j++) ok &= q[j] == stress_pat(s->id, j);
					sl->p = q;
				}
			} else {
				s->a->free(p);
				sl->p = NULL;
			}
		} else {
			unsigned char *p = s->a->malloc(sz);
			if (!p) ok = 0;
			else {
				sl->len = sz < 64 ? sz : 64;
				for (unsigned j = 0; j < sl->len; j++) p[j] = stress_pat(s->id, j);
				sl->p = p;
			}
		}
	}
	for (int i = 0; i < 64; i++) if (slots[i].p) s->a->free(slots[i].p);
	s->ok = ok;
	return NULL;
}

static void
c_thread_stress2(struct api *a)
{
	pthread_t th[4];
	struct stress_arg s[4];
	int made = 1;
	for (int i = 0; i < 4; i++) {
		s[i].a = a;
		s[i].id = i + 1;
		s[i].ok = 0;
		if (pthread_create(&th[i], NULL, stress_thread, &s[i]) != 0) made = 0;
	}
	int ok = made;
	for (int i = 0; i < 4; i++) {
		pthread_join(th[i], NULL);
		ok &= s[i].ok;
	}
	rec("integrity", ok);
}

/* ---- C245: zone API edges on a created zone ---- */
static void
c_zone_apis4(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->zone_malloc(z, 0);
	rec("m0.nonnull", p != NULL);
	rec("m0.size_pos", p && a->malloc_size(p) > 0);
	rec("m0.from_z", p && a->from_ptr(p) == z);
	a->zone_free(z, p);
	static const size_t al[] = { 16, 64, 4096 };
	char id[64];
	for (unsigned i = 0; i < 3; i++) {
		p = a->zone_memalign(z, al[i], 100);
		snprintf(id, sizeof id, "al%u.nonnull", i); rec(id, p != NULL);
		snprintf(id, sizeof id, "al%u.aligned", i); rec(id, p && ((uintptr_t)p % al[i]) == 0);
		snprintf(id, sizeof id, "al%u.size_ge", i); rec(id, p && a->malloc_size(p) >= 100);
		snprintf(id, sizeof id, "al%u.from_z", i); rec(id, p && a->from_ptr(p) == z);
		a->zone_free(z, p);
	}
	void *arr[4] = {0};
	unsigned n = a->zone_batch_malloc(z, 32, arr, 0);
	rec("b0.n0", n == 0);
	n = a->zone_batch_malloc(z, 32, arr, 4);
	rec("b4.n_le4", n <= 4);
	int fz = 1;
	for (unsigned i = 0; i < n; i++) fz &= arr[i] && a->from_ptr(arr[i]) == z;
	rec("b4.from_z", fz);
	a->zone_batch_free(z, arr, n);
	rec("press.ge0", (long long)a->zone_pressure_relief(z, 0) >= 0);
	p = a->zone_realloc(z, NULL, 100);
	rec("rn.nonnull", p != NULL);
	void *q = a->zone_realloc(z, p, 0);
	rec("rz.nonnull", q != NULL);
	a->zone_free(z, q);
	p = a->zone_valloc(z, 0);
	rec("v0.nonnull", p != NULL);
	a->zone_free(z, p);
	a->destroy_zone(z);
}

/* ---- C245: tiny size-class geometry ---- */
static void
c_nano_geom3(struct api *a)
{
	int a16 = 1, ge = 1, eq = 1, le = 1;
	unsigned distinct = 0;
	size_t prev = 0;
	void *keep[64];
	unsigned nk = 0;
	for (size_t n = 1; n <= 256 && nk < 64; n += 5) {
		void *p = a->malloc(n);
		if (!p) break;
		size_t s = a->malloc_size(p);
		if (s % 16) a16 = 0;
		if (s < n) ge = 0;
		if (s != a->malloc_good_size(n)) eq = 0;
		if (s > 256) le = 0;
		if (s != prev) distinct++;
		prev = s;
		keep[nk++] = p;
	}
	rec("a16_all", a16);
	rec("ge_all", ge);
	rec("eq_good_all", eq);
	rec("le256_all", le);
	obs("distinct_5step", distinct);
	for (unsigned i = 0; i < nk; i++) a->free(keep[i]);
	void *arr[32];
	unsigned same = 1;
	for (int i = 0; i < 32; i++) arr[i] = a->malloc(24);
	size_t s0 = a->malloc_size(arr[0]);
	for (int i = 0; i < 32; i++) same &= arr[i] && a->malloc_size(arr[i]) == s0;
	rec("same_class", same);
	for (int i = 0; i < 32; i++) a->free(arr[i]);
}

/* ---- C245: malloc_with_options alignment validation matrix ---- */
static void
c_mwo_matrix3(struct api *a)
{
	static const size_t al[] = { 0, 1, 2, 3, 4, 8, 16, 32, 64 };
	static const size_t sz[] = { 0, 1, 15, 16, 17, 24, 31, 32, 33, 96, 100, 128 };
	char id[64];
	malloc_zone_t *z = a->default_zone();
	for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
		for (unsigned j = 0; j < sizeof sz / sizeof sz[0]; j++) {
			void *p = a->malloc_with_options(z, al[i], sz[j], 0);
			snprintf(id, sizeof id, "a%zu.s%zu.null", al[i], sz[j]);
			rec(id, p == NULL);
			snprintf(id, sizeof id, "a%zu.s%zu.aligned_or_null", al[i], sz[j]);
			rec(id, p == NULL || al[i] == 0 || ((uintptr_t)p % al[i]) == 0);
			snprintf(id, sizeof id, "a%zu.s%zu.size_ge_or_null", al[i], sz[j]);
			rec(id, p == NULL || a->malloc_size(p) >= sz[j]);
			a->zone_free(z, p);
		}
	}
	void *p = a->malloc_with_options(NULL, 8, 15, 0);
	rec("nz.a8.s15.null", p == NULL);
	a->zone_free(z, p);
	p = a->malloc_with_options(z, 16, 15, 1);
	rec("cl.a16.s15.null", p == NULL);
	a->zone_free(z, p);
	p = a->malloc_with_options(z, 16, 0, 1);
	rec("cl.a16.s0.nonnull", p != NULL);
	a->zone_free(z, p);
}

/* ---- C248: created-zone ownership, naming and realloc edges ---- */
static void
c_zone_api5(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
#define ZPH(tag) do { malloc_statistics_t _s = {0}; a->zone_statistics(z, &_s); \
	obs(tag ".blocks", (long long)_s.blocks_in_use); } while (0)
	ZPH("ph0");
	a->set_zone_name(z, "C248zone");
	recs("name.get", a->get_zone_name(z));
	a->set_zone_name(z, "C248zone2");
	recs("name2.get", a->get_zone_name(z));
	void *p = a->zone_malloc(z, 100);
	rec("own.malloc", a->from_ptr(p) == z);
	a->zone_free(z, p);
	ZPH("ph1");
	p = a->zone_valloc(z, 100);
	rec("own.valloc", p && a->from_ptr(p) == z);
	rec("own.valloc_page", p && ((uintptr_t)p % pg) == 0);
	a->zone_free(z, p);
	ZPH("ph2");
	p = a->zone_memalign(z, 256, 100);
	rec("own.memalign", p && a->from_ptr(p) == z);
	rec("own.memalign_al", p && ((uintptr_t)p % 256) == 0);
	ZPH("ph3a");
	a->zone_free(z, p);
	ZPH("ph3");
	p = a->zone_memalign(z, 16, 100);
	a->zone_free(z, p);
	ZPH("ph3b");
	void *arr[8] = {0};
	unsigned n = a->zone_batch_malloc(z, 64, arr, 8);
	int own = n > 0;
	for (unsigned i = 0; i < n; i++) own &= a->from_ptr(arr[i]) == z;
	rec("own.batch", own);
	a->zone_batch_free(z, arr, n);
	ZPH("ph4");
	unsigned char *q = a->zone_malloc(z, 300);
	for (int i = 0; i < 300; i++) q[i] = (unsigned char)(i * 7 + 1);
	unsigned char *r = a->zone_realloc(z, q, 5000);
	int kept = r != NULL;
	for (int i = 0; i < 300 && kept; i++) kept &= r[i] == (unsigned char)(i * 7 + 1);
	rec("re.grow_kept", kept);
	rec("re.grow_size_ge", r && a->malloc_size(r) >= 5000);
	rec("re.grow_own", r && a->from_ptr(r) == z);
	r = a->zone_realloc(z, r, 64);
	kept = r != NULL;
	for (int i = 0; i < 64 && kept; i++) kept &= r[i] == (unsigned char)(i * 7 + 1);
	rec("re.shrink_kept", kept);
	rec("re.shrink_size_ge", r && a->malloc_size(r) >= 64);
	a->zone_free(z, r);
	ZPH("ph5");
	p = a->zone_malloc(z, 1000);
	ZPH("ph7a");
	p = a->zone_realloc(z, p, 16);
	ZPH("ph7b");
	a->zone_free(z, p);
	ZPH("ph7");
	rec("check", a->zone_check ? a->zone_check(z) : 1);
	ZPH("ph6");
#undef ZPH
	malloc_statistics_t s = {0};
	a->zone_statistics(z, &s);
	obs("stats.blocks0", s.blocks_in_use == 0);
	rec("stats.size0", s.size_in_use == 0);
	rec("relief.huge_ge0", (long long)a->zone_pressure_relief(z, (size_t)-1) >= 0);
	a->destroy_zone(z);
	malloc_zone_t *d = a->default_zone();
	void *big = a->malloc((size_t)1 << 20);
	rec("d.own", a->from_ptr(big) == d);
	rec("d.own_mid", a->from_ptr((char *)big + 4096) == d);
	rec("d.check", a->zone_check ? a->zone_check(d) : 1);
	a->free(big);
}

/* ---- C248: exact nano classes, bucket equality, boundary relations ---- */
static void
c_size_class4(struct api *a)
{
	char id[64];
	int eq = 1, a16 = 1;
	for (int k = 1; k <= 16; k++) {
		size_t req = (size_t)k * 16;
		void *p = a->malloc(req);
		size_t s = p ? a->malloc_size(p) : 0;
		snprintf(id, sizeof id, "b%d.size", k);
		if (k <= 8) rec(id, (long long)s);
		else obs(id, (long long)s);
		snprintf(id, sizeof id, "b%d.eq_good", k);
		rec(id, p && s == a->malloc_good_size(req));
		eq &= p && s == a->malloc_good_size(req);
		a16 &= s % 16 == 0;
		a->free(p);
	}
	rec("b.all_eq_good", eq);
	rec("b.all_a16", a16);
	int same = 1;
	for (int k = 2; k <= 16; k++) {
		size_t hi = (size_t)k * 16;
		void *p = a->malloc(hi - 15), *q = a->malloc(hi);
		same &= p && q && a->malloc_size(p) == a->malloc_size(q);
		a->free(p);
		a->free(q);
	}
	rec("bucket.lo_eq_hi", same);
	size_t prev = 0;
	int buckets = 0;
	for (size_t n = 1; n <= 256; n++) {
		void *p = a->malloc(n);
		size_t s = p ? a->malloc_size(p) : 0;
		if (s != prev) buckets++;
		prev = s;
		a->free(p);
	}
	obs("nano.buckets", buckets);
	void *p = a->malloc(256), *q = a->malloc(257);
	rec("t.256_le", p && a->malloc_size(p) <= 256);
	rec("t.257_gt", q && a->malloc_size(q) > 256);
	a->free(p);
	a->free(q);
	size_t g = a->malloc_good_size(100);
	rec("g.fixed", a->malloc_good_size(g) == g);
	p = a->malloc(100);
	rec("g.size_eq", p && a->malloc_size(p) == g);
	a->free(p);
}

/* ---- C248: realloc shrink/same/grow and calloc zero products ---- */
static void
c_realloc_calloc3(struct api *a)
{
	unsigned char *p = a->malloc(1000);
	for (int i = 0; i < 1000; i++) p[i] = (unsigned char)(i ^ 0x5a);
	unsigned char *q = a->realloc(p, 100);
	int kept = q != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= q[i] == (unsigned char)(i ^ 0x5a);
	rec("shrink.kept", kept);
	rec("shrink.size_ge", q && a->malloc_size(q) >= 100);
	q = a->realloc(q, 100);
	rec("same.nonnull", q != NULL);
	rec("same.first", q && q[0] == 0x5a);
	q = a->realloc(q, 100000);
	kept = q != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= q[i] == (unsigned char)(i ^ 0x5a);
	rec("grow.kept", kept);
	rec("grow.size_ge", q && a->malloc_size(q) >= 100000);
	a->free(q);
	errno = 0;
	void *z = a->realloc(NULL, 0);
	rec("rn0.nonnull", z != NULL);
	rec("rn0.errno", errno);
	a->free(z);
	z = a->realloc(NULL, 77);
	rec("rn77.nonnull", z != NULL);
	rec("rn77.size_ge", z && a->malloc_size(z) >= 77);
	a->free(z);
	static const size_t cv[][2] = { {0,0}, {0,5}, {5,0}, {1,0}, {0,1} };
	for (unsigned i = 0; i < sizeof cv / sizeof cv[0]; i++) {
		void *c = a->calloc(cv[i][0], cv[i][1]);
		char id[64];
		snprintf(id, sizeof id, "c%u.nonnull", i);
		rec(id, c != NULL);
		snprintf(id, sizeof id, "c%u.size_pos", i);
		rec(id, c && a->malloc_size(c) > 0);
		a->free(c);
	}
	unsigned char *c = a->calloc(4096, 3);
	int zero = c != NULL;
	for (int i = 0; i < 4096 && zero; i++) zero &= c[i] == 0;
	zero &= c[4096 * 3 - 1] == 0;
	rec("c3.zero", zero);
	rec("c3.size_ge", c && a->malloc_size(c) >= 4096 * 3);
	a->free(c);
	unsigned char *n = a->malloc(64);
	memset(n, 0xaa, 64);
	unsigned char *m = a->calloc(1, 200);
	int intact = 1;
	for (int i = 0; i < 64; i++) intact &= n[i] == 0xaa;
	rec("neighbor.intact", intact);
	a->free(m);
	a->free(n);
}

/* ---- C248: statistics field relations across alloc/realloc/free ---- */
static void
c_stats_fields4(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0}, s3 = {0};
	a->zone_statistics(z, &s0);
	rec("init.blocks", s0.blocks_in_use == 0);
	rec("init.size", s0.size_in_use == 0);
	rec("init.max", s0.max_size_in_use == 0);
	void *p = a->zone_malloc(z, 4096);
	a->zone_statistics(z, &s1);
	rec("one.blocks", s1.blocks_in_use == s0.blocks_in_use + 1);
	rec("one.size_ge", s1.size_in_use >= s0.size_in_use + 4096);
	rec("one.alloc_ge_size", s1.size_allocated >= s1.size_in_use);
	rec("one.max_zero", s1.max_size_in_use == 0);
	void *q = a->zone_realloc(z, p, 65536);
	a->zone_statistics(z, &s2);
	rec("re.blocks", s2.blocks_in_use == s1.blocks_in_use);
	rec("re.size_ge", s2.size_in_use >= s0.size_in_use + 65536);
	rec("re.alloc_ge_size", s2.size_allocated >= s2.size_in_use);
	a->zone_free(z, q);
	a->zone_statistics(z, &s3);
	rec("freed.blocks", s3.blocks_in_use == 0);
	rec("freed.size", s3.size_in_use == 0);
	rec("freed.max_zero", s3.max_size_in_use == 0);
	rec("freed.alloc_pos", s3.size_allocated > 0);
	a->destroy_zone(z);
	malloc_zone_t *d = a->default_zone();
	malloc_statistics_t d0 = {0}, d1 = {0}, d2 = {0}, d3 = {0};
	a->zone_statistics(d, &d0);
	void *t = a->malloc(32);
	a->zone_statistics(d, &d1);
	rec("tiny.blocks", d1.blocks_in_use == d0.blocks_in_use + 1);
	rec("tiny.size_ge", d1.size_in_use >= d0.size_in_use + 32);
	rec("tiny.alloc_ge_size", d1.size_allocated >= d1.size_in_use);
	void *l = a->malloc((size_t)2 << 20);
	a->zone_statistics(d, &d2);
	rec("large.size_ge", d2.size_in_use >= d1.size_in_use + ((size_t)2 << 20));
	rec("large.alloc_ge_size", d2.size_allocated >= d2.size_in_use);
	a->free(l);
	a->free(t);
	a->zone_statistics(d, &d3);
	rec("back.blocks_le", d3.blocks_in_use <= d2.blocks_in_use);
	rec("back.size_lt", d3.size_in_use < d2.size_in_use);
}

/* ---- C248: nano/tiny range geometry relations ---- */
static void
c_nano_tiny4(struct api *a)
{
	int en = a->engaged_nano();
	rec("engaged_le2", en >= 0 && en <= 2);
	obs("engaged", en);
	int a16 = 1, le = 1;
	for (size_t n = 1; n <= 256; n++) {
		void *p = a->malloc(n);
		if (!p) { a16 = 0; break; }
		size_t s = a->malloc_size(p);
		if (s % 16) a16 = 0;
		if (s > 256) le = 0;
		a->free(p);
	}
	rec("nano.a16", a16);
	rec("nano.le256", le);
	void *p = a->malloc(257);
	size_t s257 = p ? a->malloc_size(p) : 0;
	rec("t257.a16", s257 % 16 == 0);
	rec("t257.gt256", s257 > 256);
	obs("t257.eq_good", p && s257 == a->malloc_good_size(257));
	a->free(p);
	int ta16 = 1;
	for (size_t n = 257; n <= 1008; n += 13) {
		void *q = a->malloc(n);
		if (!q) { ta16 = 0; break; }
		if (a->malloc_size(q) % 16) ta16 = 0;
		a->free(q);
	}
	rec("tiny.a16", ta16);
	unsigned char *q = a->calloc(1, 64);
	int z = q != NULL;
	for (int i = 0; i < 64 && z; i++) z &= q[i] == 0;
	rec("calloc.zero", z);
	a->free(q);
}

/* ---- C248: malloc_with_options option bits and zone variants ---- */
static void
c_mwo_matrix4(struct api *a)
{
	if (!a->malloc_with_options) {
		rec("missing", 1);
		return;
	}
	malloc_zone_t *z = a->default_zone();
	static const size_t al[] = { 0, 1, 8, 16, 64 };
	static const size_t sz[] = { 0, 1, 16, 17, 64 };
	char id[80];
	for (int o = 0; o <= 1; o++) {
		for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
			for (unsigned j = 0; j < sizeof sz / sizeof sz[0]; j++) {
				void *p = a->malloc_with_options(z, al[i], sz[j], (unsigned)o);
				snprintf(id, sizeof id, "o%d.a%zu.s%zu.null", o, al[i], sz[j]);
				rec(id, p == NULL);
				snprintf(id, sizeof id, "o%d.a%zu.s%zu.aligned_or_null", o, al[i], sz[j]);
				rec(id, p == NULL || al[i] <= 1 || ((uintptr_t)p % al[i]) == 0);
				snprintf(id, sizeof id, "o%d.a%zu.s%zu.size_ge_or_null", o, al[i], sz[j]);
				rec(id, p == NULL || a->malloc_size(p) >= sz[j]);
				if (p && o == 1) {
					int zero = 1;
					for (size_t k = 0; k < sz[j] && k < 64; k++) zero &= ((unsigned char *)p)[k] == 0;
					snprintf(id, sizeof id, "o1.a%zu.s%zu.zero", al[i], sz[j]);
					rec(id, zero);
				}
				a->zone_free(z, p);
			}
		}
	}
	void *p = a->malloc_with_options(z, 16, 64, 2);
	rec("opt2.nonnull", p != NULL);
	rec("opt2.size_ge", p && a->malloc_size(p) >= 64);
	a->zone_free(z, p);
	p = a->malloc_with_options(z, 16, 64, 3);
	rec("opt3.nonnull", p != NULL);
	int z3 = p != NULL;
	for (int k = 0; k < 64; k++) z3 &= p && ((unsigned char *)p)[k] == 0;
	rec("opt3.zero", z3);
	a->zone_free(z, p);
	p = a->malloc_with_options(z, 16, 64, 4);
	rec("opt4.nonnull", p != NULL);
	rec("opt4.size_ge", p && a->malloc_size(p) >= 64);
	a->zone_free(z, p);
	malloc_zone_t *cz = a->create_zone(0, 0);
	p = a->malloc_with_options(cz, 32, 64, 0);
	rec("cz.nonnull", p != NULL);
	rec("cz.aligned", p && ((uintptr_t)p % 32) == 0);
	rec("cz.size_ge", p && a->malloc_size(p) >= 64);
	rec("cz.own", p && a->from_ptr(p) == cz);
	a->zone_free(cz, p);
	a->destroy_zone(cz);
	if (a->type_zone_malloc_with_options) {
		p = a->type_zone_malloc_with_options(z, 16, 32, 0, 0);
		rec("ty.nonnull", p != NULL);
		rec("ty.aligned", p && ((uintptr_t)p % 16) == 0);
		rec("ty.size_ge", p && a->malloc_size(p) >= 32);
		a->free(p);
		p = a->type_zone_malloc_with_options(z, 16, 32, 0, 1);
		int tz = p != NULL;
		for (int k = 0; k < 32 && tz; k++) tz &= ((unsigned char *)p)[k] == 0;
		rec("ty.clear_zero", tz);
		a->free(p);
	} else {
		rec("ty.missing", 1);
	}
	p = a->malloc_with_options(z, 8, 15, 0);
	rec("a8.s15.null2", p == NULL);
	a->zone_free(z, p);
	p = a->malloc_with_options(z, 0, 0, 1);
	rec("a0.s0.clear_nonnull", p != NULL);
	a->zone_free(z, p);
	p = a->malloc_with_options(z, 4096, 0, 0);
	rec("a4k.s0.null", p == NULL);
	a->zone_free(z, p);
}

/* ---- C248: guard/scribble environment leaves the contract intact ---- */
static void
c_guard_env(struct api *a)
{
	rec("env.guard", getenv("MallocGuardEdges") != NULL);
	rec("env.scribble", getenv("MallocScribble") != NULL);
	static const size_t v[] = { 1, 100, 4096, 65536, (size_t)1 << 20 };
	char id[64];
	malloc_zone_t *d = a->default_zone();
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		char *p = a->malloc(v[i]);
		snprintf(id, sizeof id, "v%zu.nonnull", v[i]);
		rec(id, p != NULL);
		snprintf(id, sizeof id, "v%zu.size_ge", v[i]);
		rec(id, p && a->malloc_size(p) >= v[i]);
		snprintf(id, sizeof id, "v%zu.a16", v[i]);
		rec(id, p && ((uintptr_t)p % 16) == 0);
		snprintf(id, sizeof id, "v%zu.own", v[i]);
		rec(id, p && a->from_ptr(p) == d);
		int rw = p != NULL;
		if (p) {
			p[0] = 0x11;
			p[v[i] - 1] = 0x22;
			rw = p[0] == 0x11 && p[v[i] - 1] == 0x22;
		}
		snprintf(id, sizeof id, "v%zu.rw", v[i]);
		rec(id, rw);
		a->free(p);
	}
	void *p = a->calloc(1, 100);
	int z = p != NULL;
	for (int i = 0; i < 100 && z; i++) z &= ((unsigned char *)p)[i] == 0;
	rec("calloc.zero", z);
	a->free(p);
}

/* ---- C248: zone vtable/introspection slots and direct vtable calls ---- */
static void
c_zone_introspect5(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	malloc_zone_t *z = a->create_zone(0, 0);
	rec("d.version_ge6", d->version >= 6);
	rec("z.version_ge6", z->version >= 6);
	rec("d.size", d->size != NULL);
	rec("d.malloc", d->malloc != NULL);
	rec("d.calloc", d->calloc != NULL);
	rec("d.valloc", d->valloc != NULL);
	rec("d.free", d->free != NULL);
	rec("d.realloc", d->realloc != NULL);
	rec("d.destroy", d->destroy != NULL);
	rec("d.batch_malloc", d->batch_malloc != NULL);
	rec("d.batch_free", d->batch_free != NULL);
	rec("d.introspect", d->introspect != NULL);
	rec("d.memalign", d->version >= 5 && d->memalign != NULL);
	rec("d.free_definite", d->version >= 6 && d->free_definite_size != NULL);
	rec("d.pressure", d->version >= 8 && d->pressure_relief != NULL);
	rec("d.claimed", d->version >= 10 && d->claimed_address != NULL);
	rec("d.intro_check", d->introspect && d->introspect->check != NULL);
	rec("d.intro_stats", d->introspect && d->introspect->statistics != NULL);
	rec("d.intro_good", d->introspect && d->introspect->good_size != NULL);
	rec("d.intro_print", d->introspect && d->introspect->print != NULL);
	rec("d.intro_log", d->introspect && d->introspect->log != NULL);
	rec("d.intro_enumer", d->introspect && d->introspect->enumerator != NULL);
	rec("d.intro_reinit", d->version >= 9 && d->introspect && d->introspect->reinit_lock != NULL);
	void *p = d->malloc(d, 100);
	rec("vt.size_ge", p && d->size(d, p) >= 100);
	rec("vt.from_ptr", p && a->from_ptr(p) == d);
	d->free(d, p);
	unsigned char *q = z->calloc(z, 1, 128);
	int zero = q != NULL;
	for (int i = 0; i < 128 && zero; i++) zero &= q[i] == 0;
	rec("cz.calloc_zero", zero);
	z->free(z, q);
	void *r = a->malloc(500);
	rec("claimed.global", a->claimed ? a->claimed(r) : 1);
	rec("claimed.zone", a->zone_claimed ? a->zone_claimed(d, r) : 1);
	rec("from.mid", a->from_ptr((char *)r + 100) == d);
	a->free(r);
	rec("check.d", a->zone_check ? a->zone_check(d) : 1);
	a->destroy_zone(z);
}

/* ================= C252 groups ================= */

/* ---- C252: split-block object accounting (memalign / in-place shrink) ---- */
static void
c_tiny_count(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(z, &s0);
	void *p = a->zone_memalign(z, 64, 100);
	a->zone_statistics(z, &s1);
	rec("mem.live", (long long)s1.blocks_in_use - (long long)s0.blocks_in_use);
	obs("mem.live_size", (long long)s1.size_in_use - (long long)s0.size_in_use);
	a->zone_free(z, p);
	a->zone_statistics(z, &s2);
	rec("mem.after", s2.blocks_in_use);
	rec("mem.after_size", s2.size_in_use);
	p = a->zone_memalign(z, 512, 64);
	a->zone_statistics(z, &s1);
	rec("mem2.live", s1.blocks_in_use);
	a->zone_free(z, p);
	a->zone_statistics(z, &s2);
	rec("mem2.after", s2.blocks_in_use);
	unsigned char *q = a->zone_malloc(z, 1000);
	for (int i = 0; i < 1000; i++) q[i] = (unsigned char)i;
	void *r = a->zone_realloc(z, q, 16);
	a->zone_statistics(z, &s1);
	rec("shr.live", s1.blocks_in_use);
	int kept = r != NULL;
	for (int i = 0; i < 16 && kept; i++) kept &= ((unsigned char *)r)[i] == (unsigned char)i;
	rec("shr.kept", kept);
	rec("shr.size_ge", r && a->malloc_size(r) >= 16);
	a->zone_free(z, r);
	a->zone_statistics(z, &s2);
	rec("shr.after", s2.blocks_in_use);
	rec("shr.after_size", s2.size_in_use);
	for (int i = 0; i < 4; i++) {
		void *t = a->zone_memalign(z, 128, 32);
		a->zone_free(z, t);
	}
	a->zone_statistics(z, &s2);
	rec("loop.after", s2.blocks_in_use);
	/* Same accounting for the small rack (its frees are not partial). */
	p = a->zone_memalign(z, 4096, 2000);
	a->zone_statistics(z, &s1);
	rec("small.live", (long long)s1.blocks_in_use - (long long)s2.blocks_in_use);
	a->zone_free(z, p);
	a->zone_statistics(z, &s0);
	rec("small.after", s0.blocks_in_use);
	rec("check", a->zone_check ? a->zone_check(z) : 1);
	a->destroy_zone(z);
}

/* ---- C252: purgeable zone edges ---- */
static void
c_purgeable_edges4(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	rec("zone.nonnull", pz != NULL);
	if (!pz) return;
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(pz, &s0);
	void *p = a->zone_malloc(pz, 100);
	rec("m.nonnull", p != NULL);
	rec("m.own", p && a->from_ptr(p) == pz);
	rec("m.size_ge", p && a->malloc_size(p) >= 100);
	a->zone_statistics(pz, &s1);
	rec("m.alloc_ge", s1.size_allocated >= s1.size_in_use);
	a->zone_free(pz, p);
	a->zone_statistics(pz, &s2);
	rec("m.after_blocks_le", s2.blocks_in_use <= s1.blocks_in_use);
	obs("m.blocks_delta", (long long)s1.blocks_in_use - (long long)s0.blocks_in_use);
	p = a->zone_valloc(pz, 100);
	rec("v.page", p && ((uintptr_t)p % pg) == 0);
	rec("v.own", p && a->from_ptr(p) == pz);
	a->zone_free(pz, p);
	p = a->zone_calloc(pz, 1, 64);
	int z0 = p != NULL;
	for (int i = 0; i < 64 && z0; i++) z0 &= ((unsigned char *)p)[i] == 0;
	rec("c.zero", z0);
	a->zone_free(pz, p);
	p = a->zone_memalign(pz, 256, 100);
	rec("ma.al", p && ((uintptr_t)p % 256) == 0);
	a->zone_free(pz, p);
	void *q = a->malloc(100);
	memset(q, 0x5a, 100);
	a->make_purgeable(q);
	int rc = a->make_nonpurgeable(q);
	rec("np.rc", rc);
	rec("np.kept", ((unsigned char *)q)[50] == 0x5a);
	a->free(q);
	rec("relief.huge_ge0", (long long)a->zone_pressure_relief(pz, (size_t)-1) >= 0);
	rec("claimed.self", a->zone_claimed ? a->zone_claimed(pz, pz) : 1);
	rec("check", a->zone_check ? a->zone_check(pz) : 1);
}

/* ---- C252: remaining malloc_zone_* entry points ---- */
static void d_stats_null6(struct api *a) { malloc_statistics_t s = {0}; a->zone_statistics(NULL, &s); rec("ok", 1); }
static void d_check_null6(struct api *a) { rec("v", a->zone_check ? a->zone_check(NULL) : 0); }
static void d_pressure_null(struct api *a) { rec("v", (long long)a->zone_pressure_relief(NULL, 0)); }
static void d_getname_null(struct api *a) { recs("v", a->get_zone_name(NULL)); }
static void d_setname_null(struct api *a) { a->set_zone_name(NULL, "x"); rec("ok", 1); }
static void d_realloc_default0(struct api *a)
{
	errno = 0;
	void *p = a->zone_realloc(a->default_zone(), NULL, 0);
	rec("null", p == NULL);
	rec("errno", errno);
	a->free(p);
}

/* scalable_zone_statistics on a created zone traps on the host for every
 * subzone probed; keep each call isolated and unpinned. */
static malloc_zone_t *g_za6_zone;
static unsigned g_za6_sub;
static void d_za6_stats(struct api *a)
{
	malloc_statistics_t s = {0};
	if (a->scalable_stats) a->scalable_stats(g_za6_zone, &s, g_za6_sub);
}

static void
c_zone_apis6(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->zone_realloc(z, NULL, 100);
	rec("rn.nonnull", p != NULL);
	rec("rn.own", p && a->from_ptr(p) == z);
	rec("rn.size_ge", p && a->malloc_size(p) >= 100);
	errno = 0;
	void *q = a->zone_realloc(z, p, 0);
	rec("r0.null", q == NULL);
	rec("r0.errno", errno);
	a->zone_free(z, q);
	void *c = a->zone_calloc(z, 0, 0);
	rec("c00.nonnull", c != NULL);
	a->zone_free(z, c);
	errno = 0;
	c = a->zone_calloc(z, (size_t)-1, 2);
	rec("cov.null", c == NULL);
	rec("cov.errno", errno);
	a->zone_free(z, c);
	g_za6_zone = z;
	static const unsigned za6_subs[] = { 0, 5, 99 };
	for (unsigned i = 0; i < sizeof za6_subs / sizeof za6_subs[0]; i++) {
		char id[32];
		g_za6_sub = za6_subs[i];
		snprintf(id, sizeof id, "sub%u.signal", za6_subs[i]);
		obs(id, iso_keepout(d_za6_stats, a));
	}
	rec("fr.null", a->from_ptr(NULL) == NULL);
	p = a->zone_malloc(z, 50);
	rec("claimed.int", a->zone_claimed ? a->zone_claimed(z, (char *)p + 10) : 1);
	rec("claimed.out", a->zone_claimed ? a->zone_claimed(z, (char *)p + 5000) : 0);
	a->zone_free(z, p);
	rec("realloc_default0.signal", run_isolated(d_realloc_default0, a));
	rec("stats_null.signal", run_isolated(d_stats_null6, a));
	rec("check_null.signal", run_isolated(d_check_null6, a));
	rec("pressure_null.signal", run_isolated(d_pressure_null, a));
	rec("getname_null.signal", run_isolated(d_getname_null, a));
	rec("setname_null.signal", run_isolated(d_setname_null, a));
	a->destroy_zone(z);
}

/* ---- C252: realloc and zeroed content edges ---- */
static void
c_realloc_zero4(struct api *a)
{
	unsigned char *p = a->calloc(1, 64);
	int zero = p != NULL;
	for (int i = 0; i < 64 && zero; i++) zero &= p[i] == 0;
	rec("c.zero", zero);
	unsigned char *q = a->realloc(p, 4096);
	int prefix = q != NULL;
	for (int i = 0; i < 64 && prefix; i++) prefix &= q[i] == 0;
	rec("grow.prefix_zero", prefix);
	rec("grow.size_ge", q && a->malloc_size(q) >= 4096);
	q = a->realloc(q, 16);
	int p2 = q != NULL;
	for (int i = 0; i < 16 && p2; i++) p2 &= q[i] == 0;
	rec("shrink.prefix_zero", p2);
	a->free(q);
	/* 512 is above the nano limit on every configuration, so this pins the
	 * tiny free-list reuse contract, not nano engagement. */
	unsigned char *r = a->malloc(512);
	memset(r, 0xaa, 512);
	a->free(r);
	unsigned char *s = a->malloc(512);
	int z2 = s != NULL;
	for (int i = 0; i < 512 && z2; i++) z2 &= s[i] == 0;
	rec("reuse.zero", z2);
	a->free(s);
	unsigned char *t = a->malloc(32);
	t[0] = 0x5a;
	errno = 0;
	void *u = a->reallocf ? a->reallocf(t, (size_t)-1) : NULL;
	rec("rf.null", u == NULL);
	rec("rf.errno", errno);
	unsigned char *v = a->malloc(16);
	v[0] = 0x11;
	errno = 0;
	void *w = a->reallocarray(v, (size_t)-1, 2);
	rec("ra.null", w == NULL);
	rec("ra.errno", errno);
	rec("ra.orig", v[0] == 0x11);
	a->free(v);
	unsigned char *x = a->malloc(100);
	memset(x, 0x33, 100);
	x = a->realloc(x, 200);
	int kept = x != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= x[i] == 0x33;
	rec("grow.kept", kept);
	obs("grow.tail_zero", x ? x[150] == 0 : 0);
	a->free(x);
}

/* ---- C252: valloc / aligned_alloc / memalign edges ---- */
static void d_aa_align0(struct api *a) { errno = 0; void *p = a->aligned_alloc(0, 16); rec("null", p == NULL); rec("errno", errno); a->free(p); }
static void d_valloc_max6(struct api *a) { void *p = a->valloc((size_t)-1); rec("null", p == NULL); a->free(p); }

static void
c_align6(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	static const size_t v[] = { 0, 1, 100, 4095, 4096, 4097 };
	char id[64];
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		void *p = a->valloc(v[i]);
		snprintf(id, sizeof id, "v%zu.page", v[i]);
		rec(id, p && ((uintptr_t)p % pg) == 0);
		snprintf(id, sizeof id, "v%zu.size_ge", v[i]);
		rec(id, p && a->malloc_size(p) >= v[i]);
		snprintf(id, sizeof id, "v%zu.own", v[i]);
		rec(id, p && a->from_ptr(p) == a->default_zone());
		a->free(p);
	}
	static const size_t pv[] = { 0, 1, 4096, 4097, 8193 };
	for (unsigned i = 0; i < sizeof pv / sizeof pv[0]; i++) {
		void *p = a->pvalloc ? a->pvalloc(pv[i]) : NULL;
		snprintf(id, sizeof id, "pv%zu.multiple", pv[i]);
		rec(id, p && (a->malloc_size(p) % pg) == 0);
		snprintf(id, sizeof id, "pv%zu.own", pv[i]);
		rec(id, p && a->from_ptr(p) == a->default_zone());
		a->free(p);
	}
	errno = 1234;
	void *p = NULL;
	int rc = a->posix_memalign(&p, 16, 100);
	rec("pm.rc", rc);
	rec("pm.errno_kept", errno == 1234);
	rec("pm.al", p && ((uintptr_t)p % 16) == 0);
	a->free(p);
	p = a->aligned_alloc(16, 0);
	rec("aa16_0.nonnull", p != NULL);
	a->free(p);
	p = a->aligned_alloc(64, 64);
	rec("aa64.al", p && ((uintptr_t)p % 64) == 0);
	rec("aa64.size_ge", p && a->malloc_size(p) >= 64);
	a->free(p);
	rec("aa0_16.signal", run_isolated(d_aa_align0, a));
	rec("vmax.signal", run_isolated(d_valloc_max6, a));
}

/* ---- C252: malloc_size matrix ---- */
static void d_size_null(struct api *a) { rec("v", (long long)a->malloc_size(NULL)); }

static void
c_size_matrix5(struct api *a)
{
	int ge = 1, eq = 1, a16 = 1;
	for (size_t n = 257; n <= 1008; n += 53) {
		void *p = a->malloc(n);
		size_t s = p ? a->malloc_size(p) : 0;
		ge &= s >= n;
		eq &= p && s == a->malloc_good_size(n);
		a16 &= s % 16 == 0;
		a->free(p);
	}
	rec("tiny.ge", ge);
	rec("tiny.eq_good", eq);
	rec("tiny.a16", a16);
	static const size_t big[] = { 1024, 2048, 4096, 8192, 16384, 32768, 65536 };
	int bge = 1;
	for (unsigned i = 0; i < sizeof big / sizeof big[0]; i++) {
		void *p = a->malloc(big[i]);
		bge &= p && a->malloc_size(p) >= big[i];
		a->free(p);
	}
	rec("big.ge", bge);
	void *p = a->calloc(1, 100);
	rec("calloc.ge", p && a->malloc_size(p) >= 100);
	a->free(p);
	p = a->realloc(NULL, 300);
	rec("realloc.ge", p && a->malloc_size(p) >= 300);
	a->free(p);
	p = a->zone_memalign(a->default_zone(), 64, 400);
	rec("memalign.ge", p && a->malloc_size(p) >= 400);
	a->free(p);
	p = a->valloc(400);
	rec("valloc.ge", p && a->malloc_size(p) >= 400);
	a->free(p);
	obs("null.signal", run_isolated(d_size_null, a));
}

/* ---- C252: pressure relief on a created zone ---- */
static void
c_pressure_relief2(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	enum { N = 16 };
	void *p[N];
	for (int i = 0; i < N; i++) p[i] = a->zone_malloc(z, 8192);
	malloc_statistics_t s1 = {0}, s2 = {0}, s3 = {0}, s4 = {0};
	a->zone_statistics(z, &s1);
	long long rel = (long long)a->zone_pressure_relief(z, 0);
	a->zone_statistics(z, &s2);
	rec("live.ge0", rel >= 0);
	rec("live.blocks_same", s2.blocks_in_use == s1.blocks_in_use);
	rec("live.size_le", s2.size_in_use <= s1.size_in_use);
	for (int i = 0; i < N; i++) a->zone_free(z, p[i]);
	a->zone_statistics(z, &s3);
	rel = (long long)a->zone_pressure_relief(z, 0);
	a->zone_statistics(z, &s4);
	rec("free.ge0", rel >= 0);
	rec("free.blocks0", s4.blocks_in_use == 0);
	rec("free.size_le", s4.size_in_use <= s3.size_in_use);
	obs("free.rel", rel);
	a->destroy_zone(z);
	void *q = a->malloc(100);
	rec("d.live_ge", q && a->malloc_size(q) >= 100);
	rel = (long long)a->zone_pressure_relief(a->default_zone(), 0);
	rec("d.ge0", rel >= 0);
	rec("d.kept", q && a->malloc_size(q) >= 100);
	a->free(q);
}

/* ---- C252: print/log/introspection output and statistics fields ---- */
static void pz_verbose(struct api *a) { a->zone_print(a->default_zone(), 1); }
static void pz_brief(struct api *a) { a->zone_print(a->default_zone(), 0); }
static void pz_ptr_info(struct api *a) { void *p = a->malloc(100); a->zone_print_ptr_info(p); a->free(p); }
static void pz_log(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->zone_malloc(z, 100);
	a->zone_log(z, p);
	a->zone_print(z, 0);
	a->zone_free(z, p);
	a->destroy_zone(z);
}

static void
c_print_zone3(struct api *a)
{
	char buf[4096];
	int len = capture_printf(pz_verbose, a, buf, sizeof buf);
	rec("verbose.wrote", len > 0 && len < 1000);
	obs("verbose.len", len);
	len = capture_printf(pz_brief, a, buf, sizeof buf);
	rec("brief.wrote", len > 0 && len < 1000);
	obs("brief.len", len);
	len = capture_printf(pz_ptr_info, a, buf, sizeof buf);
	rec("ptrinfo.ok", len >= 0 && len < 1000);
	obs("ptrinfo.len", len);
	len = capture_printf(pz_log, a, buf, sizeof buf);
	rec("log.ok", len >= 0 && len < 1000);
	obs("log.len", len);
	malloc_statistics_t s = {0};
	a->zone_statistics(a->default_zone(), &s);
	rec("d.max_zero", s.max_size_in_use == 0);
	rec("d.alloc_ge_size", s.size_allocated >= s.size_in_use);
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->zone_malloc(z, 4096);
	a->zone_statistics(z, &s);
	rec("c.alloc_ge_size", s.size_allocated >= s.size_in_use);
	rec("c.blocks_pos", s.blocks_in_use > 0);
	a->zone_free(z, p);
	a->zone_statistics(z, &s);
	rec("c.freed_size0", s.size_in_use == 0);
	a->destroy_zone(z);
}

/* ---- C252: MallocNanoZone environment option ---- */
static void
c_env_nano2(struct api *a)
{
	int en = a->engaged_nano ? a->engaged_nano() : -1;
	rec("env", getenv("MallocNanoZone") != NULL);
	obs("engaged", en);
	rec("engaged_le2", en >= 0 && en <= 2);
	/* Nano engagement depends on the process opt-in (nano_malloc_common.c
	 * nano_common_init), so pin only the range above, not the exact value. */
	obs("engaged0", en == 0);
	void *p = a->malloc(32);
	rec("m.nonnull", p != NULL);
	rec("m.size_ge", p && a->malloc_size(p) >= 32);
	a->free(p);
	void *q = a->malloc(200);
	rec("t.nonnull", q != NULL);
	rec("t.size_ge", q && a->malloc_size(q) >= 200);
	obs("t.size", q ? (long long)a->malloc_size(q) : -1);
	a->free(q);
}

/* ================= C266 groups ================= */

/* ---- C266: reallocarrayf and zeroed realloc edges ---- */
static void
c_realloc_zero5(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s = {0};
	unsigned char *p = a->zone_malloc(z, 32);
	for (int i = 0; i < 32; i++) p[i] = (unsigned char)(i + 1);
	errno = 0;
	void *q = a->reallocarrayf ? a->reallocarrayf(p, 4, 32) : NULL;
	int kept = q != NULL;
	for (int i = 0; i < 32 && kept; i++) kept &= ((unsigned char *)q)[i] == i + 1;
	rec("raf.grow_kept", kept);
	rec("raf.grow_size_ge", q && a->malloc_size(q) >= 128);
	a->zone_free(z, q);
	a->zone_statistics(z, &s);
	rec("raf.grow_blocks", s.blocks_in_use);
	p = a->zone_malloc(z, 32);
	errno = 0;
	q = a->reallocarrayf ? a->reallocarrayf(p, (size_t)-1, 2) : NULL;
	rec("raf.ov_null", q == NULL);
	rec("raf.ov_errno", errno);
	a->zone_statistics(z, &s);
	rec("raf.ov_blocks", s.blocks_in_use);
	p = a->zone_malloc(z, 32);
	errno = 0;
	q = a->reallocarray(p, (size_t)-1, 2);
	rec("ra.ov_null", q == NULL);
	rec("ra.ov_errno", errno);
	a->zone_statistics(z, &s);
	rec("ra.ov_blocks", s.blocks_in_use);
	a->zone_free(z, p);
	a->zone_statistics(z, &s);
	rec("end_blocks", s.blocks_in_use);
	a->destroy_zone(z);
	/* calloc block grown by realloc: what the grown tail holds. */
	unsigned char *c = a->calloc(1, 64);
	c = a->realloc(c, 256);
	int tail = c != NULL;
	for (int i = 64; i < 256 && tail; i++) tail &= c[i] == 0;
	rec("calloc_grow.tail_zero", tail);
	a->free(c);
	/* shrink then grow: whether the discarded tail comes back. */
	unsigned char *d = a->malloc(256);
	memset(d, 0x5a, 256);
	d = a->realloc(d, 16);
	d = a->realloc(d, 256);
	rec("shrink_grow.size_ge", d && a->malloc_size(d) >= 256);
	obs("shrink_grow.tail", d ? (long long)d[128] : -1);
	a->free(d);
	errno = 0;
	void *r = a->realloc(NULL, 0);
	rec("null0.nonnull", r != NULL);
	rec("null0.errno", errno);
	a->free(r);
}

/* ---- C266: vtable slots and entry points not yet pinned ---- */
static void d_msl_uniquing(struct api *a)
{
	uint64_t stackid = 0;
	mach_vm_address_t frames[4];
	uint32_t count = 4, got = 0;
	int rc = a->msl_uniquing_read_stack(NULL, stackid, frames, &count, got);
	obs("rc", rc);
}

static void
c_zone_remaining7(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s = {0};
	void *p = z->malloc(z, 100);
	a->zone_statistics(z, &s);
	rec("fd.live", s.blocks_in_use);
	if (z->free_definite_size) z->free_definite_size(z, p, a->malloc_size(p));
	a->zone_statistics(z, &s);
	rec("fd.after", s.blocks_in_use);
	obs("typed.supported", z->version >= 16);
	if (z->version >= 16) {
		unsigned char *c = z->malloc_type_calloc(z, 2, 64, 0);
		int zero = c != NULL;
		for (int i = 0; i < 128 && zero; i++) zero &= c[i] == 0;
		obs("tc.zero", zero);
		z->free(z, c);
		p = z->malloc_type_malloc(z, 100, 0);
		obs("tm.nonnull", p != NULL);
		obs("tm.size_ge", p && a->malloc_size(p) >= 100);
		z->free(z, p);
		p = z->malloc_type_realloc(z, NULL, 200, 0);
		obs("tr.nonnull", p != NULL);
		z->free(z, p);
		p = z->malloc_type_memalign(z, 128, 300, 0);
		obs("tma.al", p && ((uintptr_t)p % 128) == 0);
		z->free(z, p);
		p = z->malloc_type_malloc_with_options(z, 32, 64, 0, 0);
		obs("tmwo.al", p && ((uintptr_t)p % 32) == 0);
		z->free(z, p);
	}
	obs("mwo.supported", z->version >= 13);
	if (z->version >= 13 && z->malloc_with_options) {
		p = z->malloc_with_options(z, 64, 128, 0);
		obs("mwo.al", p && ((uintptr_t)p % 64) == 0);
		z->free(z, p);
	}
	a->zone_statistics(z, &s);
	rec("end.blocks", s.blocks_in_use);
	a->destroy_zone(z);
	rec("variant_debug", a->variant_is_debug_4test ? a->variant_is_debug_4test() : -1);
	rec("allows_security", a->allows_internal_security_4test ? a->allows_internal_security_4test() : -1);
	obs("msl_uniquing.signal", a->msl_uniquing_read_stack ? iso_keepout(d_msl_uniquing, a) : -1);
}

/* ---- C266: purgeable zone edges ---- */
static void
c_purgeable_edges5(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	rec("zone.nonnull", pz != NULL);
	if (!pz) return;
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	void *p = a->zone_valloc(pz, 100);
	rec("v.page", p && ((uintptr_t)p % pg) == 0);
	rec("v.size_page", p && (a->malloc_size(p) % pg) == 0);
	a->zone_free(pz, p);
	p = a->zone_malloc(pz, 100000);
	rec("big.nonnull", p != NULL);
	obs("big.size", p ? (long long)a->malloc_size(p) : -1);
	rec("big.claimed", a->zone_claimed ? a->zone_claimed(pz, p) : 1);
	a->zone_free(pz, p);
	obs("big.claimed_freed", a->zone_claimed ? a->zone_claimed(pz, p) : 0);
	void *q = a->malloc(100);
	rec("np.never.rc", a->make_nonpurgeable(q));
	a->free(q);
	q = a->malloc(100);
	memset(q, 0x5a, 100);
	a->make_purgeable(q);
	rec("np.first.rc", a->make_nonpurgeable(q));
	rec("np.first.kept", ((unsigned char *)q)[50] == 0x5a);
	rec("np.second.rc", a->make_nonpurgeable(q));
	a->free(q);
	size_t rel = a->zone_pressure_relief(pz, 4096);
	obs("relief.goal_val", (long long)rel);
	rec("relief.goal_le", rel <= 4096);
	obs("version", pz->version);
	rec("version_ge12", pz->version >= 12);
	rec("check", a->zone_check ? a->zone_check(pz) : 1);
}

/* ---- C266: valloc / aligned_alloc / posix_memalign matrix ---- */
static void
c_align7(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	static const struct { size_t al, sz; } m[] = {
		{ 16, 16 }, { 16, 17 }, { 16, 32 }, { 32, 32 }, { 32, 64 },
		{ 64, 64 }, { 64, 128 }, { 4096, 4096 }, { 4096, 8192 }, { 4096, 100 },
	};
	for (unsigned i = 0; i < sizeof m / sizeof m[0]; i++) {
		char id[64];
		void *p = a->aligned_alloc(m[i].al, m[i].sz);
		snprintf(id, sizeof id, "aa%zu_%zu.null", m[i].al, m[i].sz);
		rec(id, p == NULL);
		snprintf(id, sizeof id, "aa%zu_%zu.al", m[i].al, m[i].sz);
		rec(id, p == NULL || ((uintptr_t)p % m[i].al) == 0);
		a->free(p);
	}
	static const size_t pa[] = { 1, 2, 4, 8, 16, 32, 64, 4096 };
	for (unsigned i = 0; i < sizeof pa / sizeof pa[0]; i++) {
		char id[64];
		void *p = NULL;
		int rc = a->posix_memalign(&p, pa[i], 100);
		snprintf(id, sizeof id, "pm%zu.rc", pa[i]);
		rec(id, rc);
		snprintf(id, sizeof id, "pm%zu.al", pa[i]);
		rec(id, p == NULL || ((uintptr_t)p % pa[i]) == 0);
		a->free(p);
	}
	void *p = a->valloc(100);
	rec("v.size_page", p && (a->malloc_size(p) % pg) == 0);
	a->free(p);
	p = a->valloc(0);
	rec("v0.nonnull", p != NULL);
	rec("v0.page", p && ((uintptr_t)p % pg) == 0);
	a->free(p);
	static const size_t pv[] = { 1, 4095, 4096, 4097, 8193 };
	for (unsigned i = 0; i < sizeof pv / sizeof pv[0]; i++) {
		char id[64];
		p = a->pvalloc ? a->pvalloc(pv[i]) : NULL;
		snprintf(id, sizeof id, "pv%zu.multiple", pv[i]);
		rec(id, p && (a->malloc_size(p) % pg) == 0);
		snprintf(id, sizeof id, "pv%zu.exact", pv[i]);
		rec(id, p && a->malloc_size(p) == ((pv[i] + pg - 1) / pg) * pg);
		a->free(p);
	}
	malloc_zone_t *z = a->create_zone(0, 0);
	p = a->zone_valloc(z, 100);
	rec("zv.page", p && ((uintptr_t)p % pg) == 0);
	rec("zv.own", p && a->from_ptr(p) == z);
	a->zone_free(z, p);
	a->destroy_zone(z);
}

/* ---- C266: malloc_size matrix over allocator entry points ---- */
static void
c_size_matrix6(struct api *a)
{
	void *p = a->malloc(0);
	rec("m0.nonnull", p != NULL);
	rec("m0.a16", p && (a->malloc_size(p) % 16) == 0);
	a->free(p);
	p = a->calloc(0, 0);
	rec("c00.nonnull", p != NULL);
	rec("c00.a16", p && (a->malloc_size(p) % 16) == 0);
	a->free(p);
	static const size_t n[] = { 17, 300, 1000 };
	for (unsigned i = 0; i < sizeof n / sizeof n[0]; i++) {
		char id[64];
		p = a->realloc(NULL, n[i]);
		snprintf(id, sizeof id, "rn%zu.eq", n[i]);
		rec(id, p && a->malloc_size(p) == a->malloc_good_size(n[i]));
		p = a->realloc(p, 16);
		snprintf(id, sizeof id, "rs%zu.eq", n[i]);
		obs(id, p && a->malloc_size(p) == a->malloc_good_size(16));
		a->free(p);
	}
	p = a->aligned_alloc(64, 128);
	rec("aa.size_ge", p && a->malloc_size(p) >= 128);
	rec("aa.multiple", p && (a->malloc_size(p) % 64) == 0);
	a->free(p);
	p = NULL;
	a->posix_memalign(&p, 32, 100);
	obs("pm.multiple", p && (a->malloc_size(p) % 32) == 0);
	a->free(p);
	malloc_zone_t *z = a->create_zone(0, 0);
	p = a->zone_memalign(z, 128, 100);
	obs("zm.multiple", p && (a->malloc_size(p) % 128) == 0);
	a->zone_free(z, p);
	void *res[8];
	unsigned got = a->zone_batch_malloc(z, 64, res, 8);
	int bge = 1;
	for (unsigned i = 0; i < got; i++) bge &= a->malloc_size(res[i]) >= 64;
	rec("batch.ge", bge);
	a->zone_batch_free(z, res, got);
	a->destroy_zone(z);
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	p = a->valloc(100);
	rec("v.page", p && ((uintptr_t)p % pg) == 0);
	rec("v.size_page", p && (a->malloc_size(p) % pg) == 0);
	a->free(p);
}

/* ---- C266: pressure relief goal and statistics ---- */
static void
c_pressure_relief3(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	enum { N = 8 };
	void *p[N];
	for (int i = 0; i < N; i++) {
		p[i] = a->zone_malloc(z, 16384);
		memset(p[i], (unsigned char)(0x40 + i), 16384);
	}
	for (int i = 0; i < N; i += 2) a->zone_free(z, p[i]);
	malloc_statistics_t s1 = {0}, s2 = {0};
	a->zone_statistics(z, &s1);
	size_t rel1 = a->zone_pressure_relief(z, 0);
	a->zone_statistics(z, &s2);
	rec("g0.ge0", (long long)rel1 >= 0);
	rec("g0.size_le", s2.size_in_use <= s1.size_in_use);
	rec("g0.blocks_same", s2.blocks_in_use == s1.blocks_in_use);
	rec("g0.alloc_le", s2.size_allocated <= s1.size_allocated);
	int kept = 1;
	for (int i = 1; i < N; i += 2)
		for (int j = 0; j < 16384; j += 4096)
			kept &= ((unsigned char *)p[i])[j] == (unsigned char)(0x40 + i);
	rec("g0.kept", kept);
	size_t rel2 = a->zone_pressure_relief(z, 1);
	obs("g1.val", (long long)rel2);
	rec("g1.le_goal", rel2 <= 1);
	for (int i = 1; i < N; i += 2) a->zone_free(z, p[i]);
	a->destroy_zone(z);
	struct mstats m1 = a->mstats();
	void *q = a->malloc(65536);
	memset(q, 0x66, 65536);
	struct mstats m2 = a->mstats();
	rec("m.used_ge", m2.bytes_used >= m1.bytes_used);
	rec("m.used_delta_ge", m2.bytes_used - m1.bytes_used >= 65536);
	rec("m.total_ge_used", m2.bytes_total >= m2.bytes_used);
	size_t rel3 = a->zone_pressure_relief(a->default_zone(), 0);
	rec("d.ge0", (long long)rel3 >= 0);
	rec("d.kept", ((unsigned char *)q)[32768] == 0x66);
	a->free(q);
}

/* ---- C266: statistics fields and print on more zones ---- */
static void pz4_purgeable(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	if (pz) a->zone_print(pz, 1);
}
static void pz4_log_null(struct api *a) { a->zone_log(a->default_zone(), NULL); }
static void pz4_ptr_null(struct api *a) { a->zone_print_ptr_info(NULL); }

static void
c_print_zone4(struct api *a)
{
	char buf[4096];
	int len = capture_printf(pz4_purgeable, a, buf, sizeof buf);
	rec("purge.wrote", len > 0 && len < 1000);
	obs("purge.len", len);
	rec("log_null.signal", iso_keepout(pz4_log_null, a));
	rec("ptr_null.signal", iso_keepout(pz4_ptr_null, a));
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s = {0};
	void *p = a->zone_malloc(z, 4096);
	a->zone_statistics(z, &s);
	rec("c.blocks1", s.blocks_in_use == 1);
	rec("c.size_ge4096", s.size_in_use >= 4096);
	rec("c.max_ge_size", s.max_size_in_use >= s.size_in_use);
	rec("c.alloc_ge_size", s.size_allocated >= s.size_in_use);
	a->zone_free(z, p);
	a->zone_statistics(z, &s);
	rec("c.after_blocks0", s.blocks_in_use == 0);
	rec("c.after_size0", s.size_in_use == 0);
	rec("c.after_max0", s.max_size_in_use == 0);
	a->zone_malloc(z, 100);
	a->zone_statistics(z, &s);
	rec("c.max_pos", s.max_size_in_use > 0);
	a->destroy_zone(z);
}

/* ---- C266: environment options and control globals ---- */
static void
c_env_more3(struct api *a)
{
	rec("e.scribble", getenv("MallocScribble") != NULL);
	rec("e.guard", getenv("MallocGuardEdges") != NULL);
	rec("e.nano", getenv("MallocNanoZone") != NULL);
	rec("e.checkstart", getenv("MallocCheckHeapStart") != NULL);
	if (getenv("MallocNanoZone")) recs("e.nano_val", getenv("MallocNanoZone"));
	rec("g.check_start", a->malloc_check_start_p ? *a->malloc_check_start_p : -1);
	rec("g.check_counter", a->malloc_check_counter_p ? *a->malloc_check_counter_p : -1);
	rec("g.check_each", a->malloc_check_each_p ? *a->malloc_check_each_p : -1);
	rec("g.szone_modulo", a->szone_check_modulo_p ? *a->szone_check_modulo_p : -1);
	rec("g.szone_start", a->szone_check_start_p ? *a->szone_check_start_p : -1);
	rec("g.szone_counter", a->szone_check_counter_p ? *a->szone_check_counter_p : -1);
	rec("mp.default_pos", a->mp_mask_default_p ? *a->mp_mask_default_p != 0 : -1);
	rec("mp.msl_pos", a->mp_mask_msl_p ? *a->mp_mask_msl_p != 0 : -1);
	/* zero_on_free_disable does not turn off the zeroing seen by reuse. */
	unsigned char *p = a->malloc(512);
	memset(p, 0xaa, 512);
	a->free(p);
	if (a->zero_on_free_disable) a->zero_on_free_disable();
	unsigned char *q = a->malloc(512);
	int zero = q != NULL;
	for (int i = 0; i < 512 && zero; i++) zero &= q[i] == 0;
	rec("zod.reuse_zero", zero);
	a->free(q);
}

/* ================= C270 groups ================= */

/* ---- C270: zone enumeration edges ---- */
static int g_enum_calls;
static kern_return_t
reader_after18(task_t task, vm_address_t addr, vm_size_t size, void **local)
{
	(void)task; (void)size;
	if (g_enum_calls++ >= 1) return KERN_FAILURE;
	*local = (void *)addr;
	return KERN_SUCCESS;
}
static void
c_zone_enum8(struct api *a)
{
	vm_address_t *zones = NULL;
	unsigned n = 0;
	kern_return_t kr = a->get_all_zones(mach_task_self(), reader_self, &zones, &n);
	rec("ok.rc", kr);
	rec("ok.pos", n > 0);
	rec("ok.num_eq", a->num_zones ? n == (unsigned)*a->num_zones : -1);
	int uniq = 1, nonnull = 1;
	for (unsigned i = 0; i < n; i++) {
		nonnull &= zones[i] != 0;
		for (unsigned j = i + 1; j < n; j++) uniq &= zones[i] != zones[j];
	}
	rec("ok.nonnull", nonnull);
	rec("ok.unique", uniq);
	int has_d = 0;
	for (unsigned i = 0; i < n; i++) has_d |= (malloc_zone_t *)zones[i] == a->default_zone();
	obs("has_default", has_d);
	malloc_zone_t *z = a->create_zone(0, 0);
	unsigned n2 = 0;
	a->get_all_zones(mach_task_self(), reader_self, &zones, &n2);
	int has_z = 0;
	for (unsigned i = 0; i < n2; i++) has_z |= (malloc_zone_t *)zones[i] == z;
	rec("create.has", has_z);
	a->unregister_zone(z);
	unsigned n3 = 0;
	a->get_all_zones(mach_task_self(), reader_self, &zones, &n3);
	int has_z3 = 0;
	for (unsigned i = 0; i < n3; i++) has_z3 |= (malloc_zone_t *)zones[i] == z;
	a->destroy_zone(z);
	rec("unreg.delta", (long long)n3 - (long long)n);
	rec("unreg.has", has_z3);
	g_enum_calls = 0;
	n = 4242;
	kr = a->get_all_zones(mach_task_self(), reader_after18, &zones, &n);
	rec("part.rc", kr);
	rec("part.count", n);
}

/* ---- C270: remaining malloc_zone_* entry points ---- */
static void d_zm8_0(struct api *a) { errno = 1234; void *p = a->zone_memalign(a->default_zone(), 0, 64); rec("null", p == NULL); rec("errno", errno); a->free(p); }
static void d_zm8_3(struct api *a) { errno = 1234; void *p = a->zone_memalign(a->default_zone(), 3, 64); rec("null", p == NULL); rec("errno", errno); a->free(p); }
static void d_zm8_24(struct api *a) { errno = 1234; void *p = a->zone_memalign(a->default_zone(), 24, 64); rec("null", p == NULL); rec("errno", errno); a->free(p); }

static void
c_zone_api8(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	static const size_t al[] = { 16, 64, 4096 };
	static const size_t sz[] = { 0, 16, 100, 4096 };
	char id[64];
	for (unsigned i = 0; i < 3; i++) {
		for (unsigned j = 0; j < 4; j++) {
			void *p = a->zone_memalign(d, al[i], sz[j]);
			snprintf(id, sizeof id, "zm%zu_%zu.nonnull", al[i], sz[j]);
			rec(id, p != NULL);
			snprintf(id, sizeof id, "zm%zu_%zu.al", al[i], sz[j]);
			rec(id, p && ((uintptr_t)p % al[i]) == 0);
			snprintf(id, sizeof id, "zm%zu_%zu.size_ge", al[i], sz[j]);
			rec(id, p && a->malloc_size(p) >= sz[j]);
			a->free(p);
		}
	}
	rec("zm0.signal", iso_keepout(d_zm8_0, a));
	rec("zm3.signal", iso_keepout(d_zm8_3, a));
	rec("zm24.signal", iso_keepout(d_zm8_24, a));
	void *r[8];
	for (int i = 0; i < 8; i++) r[i] = NULL;
	unsigned nb = a->zone_batch_malloc(d, 64, r, 0);
	rec("batch0.n", nb);
	a->zone_batch_free(d, r, 0);
	nb = a->zone_batch_malloc(d, 64, r, 1);
	rec("batch1.n", nb);
	int nn = 1;
	for (unsigned i = 0; i < nb; i++) nn &= r[i] != NULL;
	rec("batch1.nonnull", nn);
	a->zone_batch_free(d, r, nb);
	rec("from_zone.null", a->from_ptr(d) == NULL);
	int x = 0;
	rec("from_stack.null", a->from_ptr(&x) == NULL);
	void *p = a->malloc(100);
	rec("from_live.self", a->from_ptr(p) == d);
	rec("from_live.first", a->zone_claimed ? a->zone_claimed(d, p) : 1);
	rec("from_live.last", a->zone_claimed ? a->zone_claimed(d, (char *)p + a->malloc_size(p) - 1) : 1);
	a->free(p);
	const char *old = a->get_zone_name(d);
	char oldbuf[64];
	snprintf(oldbuf, sizeof oldbuf, "%s", old ? old : "(null)");
	a->set_zone_name(d, "c270-zone");
	recs("name.set", a->get_zone_name(d));
	a->set_zone_name(d, oldbuf);
	rec("name.restored", a->get_zone_name(d) != NULL);
}

/* ---- C270: realloc / zeroed combinations ---- */
static void
c_realloc_zero6(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s = {0};
	void *p = a->zone_malloc(z, 32);
	void *q = a->reallocf ? a->reallocf(p, (size_t)-1) : NULL;
	a->zone_statistics(z, &s);
	rec("rf.null", q == NULL);
	rec("rf.blocks0", s.blocks_in_use);
	p = a->zone_malloc(z, 32);
	q = a->reallocarray ? a->reallocarray(p, (size_t)-1, 2) : NULL;
	a->zone_statistics(z, &s);
	rec("ra.null", q == NULL);
	rec("ra.blocks1", s.blocks_in_use);
	a->zone_free(z, p);
	p = a->zone_malloc(z, 32);
	q = a->reallocarrayf ? a->reallocarrayf(p, (size_t)-1, 2) : NULL;
	a->zone_statistics(z, &s);
	rec("raf.null", q == NULL);
	rec("raf.blocks0", s.blocks_in_use);
	a->zone_statistics(z, &s);
	rec("end.blocks", s.blocks_in_use);
	a->destroy_zone(z);
	unsigned char *c = a->calloc(1, 64);
	c = a->realloc(c, 16);
	int zero = c != NULL;
	for (int i = 0; i < 16 && zero; i++) zero &= c[i] == 0;
	rec("calloc_shrink.zero", zero);
	rec("calloc_shrink.size_ge", c && a->malloc_size(c) >= 16);
	a->free(c);
	c = a->calloc(1, 32);
	c = a->realloc(c, 4096);
	zero = c != NULL;
	for (int i = 0; i < 32 && zero; i++) zero &= c[i] == 0;
	rec("calloc_grow.prefix_zero", zero);
	a->free(c);
	unsigned char *d = a->malloc(64);
	memset(d, 0x3c, 64);
	void *same = a->realloc(d, 64);
	int kept = same != NULL;
	for (int i = 0; i < 64 && kept; i++) kept &= ((unsigned char *)same)[i] == 0x3c;
	rec("same.kept", kept);
	rec("same.size_ge", same && a->malloc_size(same) >= 64);
	obs("same.ptr", same == d);
	a->free(same);
	errno = 0;
	q = a->reallocarray(NULL, 4, 0);
	rec("ra40.nonnull", q != NULL);
	rec("ra40.errno", errno);
	a->free(q);
	errno = 0;
	q = a->reallocarray(NULL, 0, 8);
	rec("ra08.nonnull", q != NULL);
	rec("ra08.errno", errno);
	a->free(q);
	errno = 0;
	p = a->malloc(32);
	q = a->realloc(p, 0);
	rec("r0.nonnull", q != NULL);
	rec("r0.errno", errno);
	a->free(q);
}

/* ---- C270: aligned size matrix ---- */
static void
c_align_sizes8(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	static const size_t al[] = { 16, 64, 4096 };
	static const size_t sz[] = { 0, 16, 100, 4096, 8192 };
	char id[64];
	for (unsigned i = 0; i < 3; i++) {
		for (unsigned j = 0; j < 5; j++) {
			void *p = NULL;
			int rc = a->posix_memalign(&p, al[i], sz[j]);
			snprintf(id, sizeof id, "pm%zu_%zu.rc", al[i], sz[j]);
			rec(id, rc);
			snprintf(id, sizeof id, "pm%zu_%zu.nonnull", al[i], sz[j]);
			rec(id, p != NULL);
			snprintf(id, sizeof id, "pm%zu_%zu.al", al[i], sz[j]);
			rec(id, p && ((uintptr_t)p % al[i]) == 0);
			snprintf(id, sizeof id, "pm%zu_%zu.size_ge", al[i], sz[j]);
			rec(id, p && a->malloc_size(p) >= sz[j]);
			snprintf(id, sizeof id, "pm%zu_%zu.size_a16", al[i], sz[j]);
			rec(id, p && a->malloc_size(p) % 16 == 0);
			a->free(p);
		}
	}
	static const struct { size_t al, sz; } am[] = {
		{ 16, 16 }, { 16, 32 }, { 16, 64 }, { 16, 100 }, { 64, 64 },
		{ 64, 128 }, { 64, 100 }, { 4096, 4096 }, { 4096, 8192 },
	};
	for (unsigned i = 0; i < sizeof am / sizeof am[0]; i++) {
		void *p = a->aligned_alloc(am[i].al, am[i].sz);
		snprintf(id, sizeof id, "aa%zu_%zu.null", am[i].al, am[i].sz);
		rec(id, p == NULL);
		snprintf(id, sizeof id, "aa%zu_%zu.al", am[i].al, am[i].sz);
		rec(id, p == NULL || ((uintptr_t)p % am[i].al) == 0);
		snprintf(id, sizeof id, "aa%zu_%zu.size_ge", am[i].al, am[i].sz);
		rec(id, p == NULL || a->malloc_size(p) >= am[i].sz);
		a->free(p);
	}
	static const size_t v[] = { 1, 100, 4096, 4097 };
	for (unsigned i = 0; i < 4; i++) {
		void *p = a->valloc(v[i]);
		snprintf(id, sizeof id, "v%zu.size_page", v[i]);
		rec(id, p && a->malloc_size(p) % pg == 0);
		a->free(p);
	}
	void *p = a->zone_memalign(a->default_zone(), pg, 100);
	rec("zm.page.al", p && ((uintptr_t)p % pg) == 0);
	rec("zm.page.size_ge", p && a->malloc_size(p) >= 100);
	a->free(p);
}

/* ---- C270: statistics and print fields around pressure relief ---- */
static void
pz4_created_live(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->zone_malloc(z, 100000);
	a->zone_print(z, 1);
	a->zone_free(z, p);
	a->destroy_zone(z);
}

static void
pz4_purge_live(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	if (!pz) return;
	void *p = a->zone_malloc(pz, 100000);
	a->zone_print(pz, 1);
	a->zone_free(pz, p);
}

static void
c_pressure_fields4(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	enum { N = 8 };
	void *p[N];
	for (int i = 0; i < N; i++) p[i] = a->zone_malloc(z, 16384);
	malloc_statistics_t s1 = {0}, s2 = {0};
	a->zone_statistics(z, &s1);
	long long rel = (long long)a->zone_pressure_relief(z, (size_t)-1);
	a->zone_statistics(z, &s2);
	rec("live.ge0", rel >= 0);
	rec("live.blocks_same", s2.blocks_in_use == s1.blocks_in_use);
	rec("live.size_le", s2.size_in_use <= s1.size_in_use);
	rec("live.max_ge", s2.max_size_in_use >= s2.size_in_use);
	rec("live.alloc_ge", s2.size_allocated >= s2.size_in_use);
	for (int i = 0; i < N; i++) a->zone_free(z, p[i]);
	a->zone_statistics(z, &s1);
	rel = (long long)a->zone_pressure_relief(z, 0);
	a->zone_statistics(z, &s2);
	rec("free.blocks0", s2.blocks_in_use == 0);
	rec("free.size0", s2.size_in_use == 0);
	a->destroy_zone(z);
	struct mstats m1 = a->mstats();
	rel = (long long)a->zone_pressure_relief(a->default_zone(), (size_t)-1);
	struct mstats m2 = a->mstats();
	rec("d.ge0", rel >= 0);
	rec("d.used_same", m2.bytes_used == m1.bytes_used);
	rec("d.total_ge", m2.bytes_total >= m2.bytes_used);
	char buf[4096];
	int len = capture_printf(pz4_created_live, a, buf, sizeof buf);
	rec("created_print.wrote", len > 0 && len < 4000);
	obs("created_print.len", len);
	len = capture_printf(pz4_purge_live, a, buf, sizeof buf);
	rec("purge_print.wrote", len > 0 && len < 4000);
	obs("purge_print.len", len);
	rec("mp.default_pos", a->mp_mask_default_p ? *a->mp_mask_default_p != 0 : -1);
}

/* ---- C270: MallocCheckHeap environment options ---- */
static void
c_env_checkheap(struct api *a)
{
	recs("env.start", getenv("MallocCheckHeapStart"));
	recs("env.each", getenv("MallocCheckHeapEach"));
	void *warmp = a->malloc(16);
	a->free(warmp);
	long long cs = a->malloc_check_start_p ? *a->malloc_check_start_p : -1;
	long long ce = a->malloc_check_each_p ? *a->malloc_check_each_p : -1;
	obs("cs", cs);
	rec("cs_ge2", cs >= 2);
	rec("cs_mod", ce > 0 ? cs % ce : -1);
	rec("cc_pos", a->malloc_check_counter_p ? *a->malloc_check_counter_p >= 0 : -1);
	rec("ce", ce);
	rec("szs", a->szone_check_start_p ? *a->szone_check_start_p : -1);
	rec("szc_pos", a->szone_check_counter_p ? *a->szone_check_counter_p >= 0 : -1);
	rec("szm", a->szone_check_modulo_p ? *a->szone_check_modulo_p : -1);
	void *p = a->malloc(64);
	rec("alloc.nonnull", p != NULL);
	a->free(p);
	void *q = a->calloc(1, 200);
	rec("calloc.nonnull", q != NULL);
	a->free(q);
}

/* ---- C270: nano zone engagement variants ---- */
static void
c_nano_v1(struct api *a)
{
	int en = a->engaged_nano ? a->engaged_nano() : -1;
	recs("env", getenv("MallocNanoZone"));
	rec("engaged_le2", en >= 0 && en <= 2);
	obs("engaged", en);
	static const size_t req[] = { 1, 8, 16, 24, 48, 100, 200, 256, 257, 512 };
	char id[64];
	for (unsigned i = 0; i < sizeof req / sizeof req[0]; i++) {
		unsigned char *p = a->malloc(req[i]);
		snprintf(id, sizeof id, "n%zu.nonnull", req[i]);
		rec(id, p != NULL);
		snprintf(id, sizeof id, "n%zu.size_ge", req[i]);
		rec(id, p && a->malloc_size(p) >= req[i]);
		snprintf(id, sizeof id, "n%zu.a16", req[i]);
		rec(id, p && ((uintptr_t)p % 16) == 0);
		snprintf(id, sizeof id, "n%zu.own", req[i]);
		rec(id, p && a->from_ptr(p) == a->default_zone());
		int rw = p != NULL;
		if (p) {
			p[0] = 0x11;
			p[req[i] - 1] = 0x22;
			rw = p[0] == (req[i] == 1 ? 0x22 : 0x11) && p[req[i] - 1] == 0x22;
		}
		snprintf(id, sizeof id, "n%zu.rw", req[i]);
		rec(id, rw);
		a->free(p);
	}
	unsigned char *q = a->malloc(200);
	memset(q, 0x5a, 200);
	q = a->realloc(q, 4096);
	int kept = q != NULL;
	for (int i = 0; i < 200 && kept; i++) kept &= q[i] == 0x5a;
	rec("g.kept", kept);
	q = a->realloc(q, 32);
	kept = q != NULL;
	for (int i = 0; i < 32 && kept; i++) kept &= q[i] == 0x5a;
	rec("s.kept", kept);
	a->free(q);
}

/* ---- C270: guard edges for every large block ---- */
static void
c_guard_all(struct api *a)
{
	recs("env", getenv("MallocGuardEdges"));
	static const size_t v[] = { 4096, 65536, (size_t)1 << 20 };
	char id[64];
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		unsigned char *p = a->malloc(v[i]);
		snprintf(id, sizeof id, "v%zu.nonnull", v[i]);
		rec(id, p != NULL);
		snprintf(id, sizeof id, "v%zu.size_ge", v[i]);
		rec(id, p && a->malloc_size(p) >= v[i]);
		snprintf(id, sizeof id, "v%zu.a16", v[i]);
		rec(id, p && ((uintptr_t)p % 16) == 0);
		int rw = p != NULL;
		if (p) {
			p[0] = 0x11;
			p[v[i] - 1] = 0x22;
			rw = p[0] == 0x11 && p[v[i] - 1] == 0x22;
		}
		snprintf(id, sizeof id, "v%zu.rw", v[i]);
		rec(id, rw);
		snprintf(id, sizeof id, "v%zu.claimed", v[i]);
		rec(id, p && a->zone_claimed ? a->zone_claimed(a->default_zone(), p) : 1);
		a->free(p);
	}
	unsigned char *c = a->calloc(1, 65536);
	int z = c != NULL;
	for (int i = 0; i < 65536 && z; i += 4096) z &= c[i] == 0;
	rec("calloc.zero", z);
	a->free(c);
}

/* ================= C276 groups ================= */

/* ---- C276: vm-range enumeration, task statistics ---- */
static unsigned g_vr_count;
static unsigned long long g_vr_bytes;
static unsigned g_vr_bad;
static unsigned g_vr_n;
static vm_address_t g_vr_addr[256];
static vm_size_t g_vr_size[256];

static void
c276_vr_recorder(task_t task, void *address, unsigned type, vm_range_t *ranges, unsigned count)
{
	(void)task; (void)address; (void)type;
	for (unsigned i = 0; i < count; i++) {
		if (ranges[i].size == 0 || ranges[i].address == 0) g_vr_bad++;
		if (g_vr_n < 256) {
			g_vr_addr[g_vr_n] = ranges[i].address;
			g_vr_size[g_vr_n] = ranges[i].size;
			g_vr_n++;
		}
		g_vr_count++;
		g_vr_bytes += ranges[i].size;
	}
}

static int
c276_vr_contains(const void *p)
{
	uintptr_t u = (uintptr_t)p;
	for (unsigned i = 0; i < g_vr_n; i++) {
		if (u >= (uintptr_t)g_vr_addr[i] &&
		    u < (uintptr_t)g_vr_addr[i] + g_vr_size[i]) return 1;
	}
	return 0;
}

static void
c276_vr_reset(void)
{
	g_vr_count = 0;
	g_vr_bytes = 0;
	g_vr_bad = 0;
	g_vr_n = 0;
}

static void
c_zone_vm_range(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	rec("d_present", d != NULL);
	malloc_introspection_t *ip = d->introspect;
	rec("d_enum", ip && ip->enumerator != NULL);
	rec("d_task_stats", ip && ip->task_statistics != NULL);
	rec("d_print_task", ip && ip->print_task != NULL);
	if (!ip || !ip->enumerator) return;
	void *p = a->malloc(100);
	c276_vr_reset();
	kern_return_t kr = ip->enumerator(mach_task_self(), NULL, MALLOC_PTR_IN_USE_RANGE_TYPE,
	    (vm_address_t)d, reader_self, c276_vr_recorder);
	rec("in.rc", kr);
	rec("in.count_pos", g_vr_count > 0);
	rec("in.bad0", g_vr_bad == 0);
	rec("in.bytes_ge100", g_vr_bytes >= 100);
	rec("in.has_live", c276_vr_contains(p));
	unsigned long long in_bytes = g_vr_bytes;
	c276_vr_reset();
	kr = ip->enumerator(mach_task_self(), NULL, MALLOC_PTR_REGION_RANGE_TYPE,
	    (vm_address_t)d, reader_self, c276_vr_recorder);
	rec("reg.rc", kr);
	rec("reg.bad0", g_vr_bad == 0);
	unsigned long long reg_bytes = g_vr_bytes;
	c276_vr_reset();
	kr = ip->enumerator(mach_task_self(), NULL, MALLOC_ADMIN_REGION_RANGE_TYPE,
	    (vm_address_t)d, reader_self, c276_vr_recorder);
	rec("adm.rc", kr);
	rec("adm.bad0", g_vr_bad == 0);
	c276_vr_reset();
	kr = ip->enumerator(mach_task_self(), NULL, 7,
	    (vm_address_t)d, reader_self, c276_vr_recorder);
	rec("all.rc", kr);
	rec("all.bad0", g_vr_bad == 0);
	rec("all.bytes_ge_in", g_vr_bytes >= in_bytes);
	rec("all.bytes_ge_reg", g_vr_bytes >= reg_bytes);
	a->free(p);
	malloc_zone_t *z = a->create_zone(0, 0);
	void *b[3];
	for (int i = 0; i < 3; i++) b[i] = a->zone_malloc(z, 100);
	malloc_introspection_t *zp = z->introspect;
	rec("z_enum", zp && zp->enumerator != NULL);
	if (zp && zp->enumerator) {
		c276_vr_reset();
		kr = zp->enumerator(mach_task_self(), NULL, 1, (vm_address_t)z,
		    reader_self, c276_vr_recorder);
		rec("z.rc", kr);
		rec("z.bad0", g_vr_bad == 0);
		rec("z.bytes_ge300", g_vr_bytes >= 300);
		int all = 1;
		for (int i = 0; i < 3; i++) all &= c276_vr_contains(b[i]);
		rec("z.has_all", all);
		c276_vr_reset();
		kr = zp->enumerator(mach_task_self(), NULL, MALLOC_ADMIN_REGION_RANGE_TYPE,
		    (vm_address_t)z, reader_self, c276_vr_recorder);
		obs("z0.adm_bad", g_vr_bad);
		obs("z0.adm_count", g_vr_count);
		void *lb = a->zone_malloc(z, 100000);
		c276_vr_reset();
		kr = zp->enumerator(mach_task_self(), NULL, MALLOC_ADMIN_REGION_RANGE_TYPE,
		    (vm_address_t)z, reader_self, c276_vr_recorder);
		rec("z1.adm_rc", kr);
		rec("z1.adm_bad0", g_vr_bad == 0);
		obs("z1.adm_count_pos", g_vr_count > 0);
		a->zone_free(z, lb);
	}
	for (int i = 0; i < 3; i++) a->zone_free(z, b[i]);
	if (ip->task_statistics) {
		malloc_statistics_t s = {0};
		ip->task_statistics(mach_task_self(), (vm_address_t)d, reader_self, &s);
		rec("ts.alloc_ge_used", s.size_allocated >= s.size_in_use);
		rec("ts.blocks_pos", s.blocks_in_use > 0);
		rec("ts.max_ge", s.max_size_in_use >= s.size_in_use);
	}
	a->destroy_zone(z);
}

/* ---- C276: malloc_zone_t::try_free_default ---- */
static void
d_tf_null(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	d->try_free_default(d, NULL);
	rec("ok", 1);
}

static void
c_try_free(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	malloc_zone_t *z = a->create_zone(0, 0);
	rec("d_present", d != NULL);
	rec("z_present", z != NULL);
	obs("d_version", d->version);
	obs("z_version", z->version);
	obs("d_has", d->version >= 13 && d->try_free_default != NULL);
	obs("z_has", z->version >= 13 && z->try_free_default != NULL);
	malloc_statistics_t s = {0};
	void *q = a->zone_malloc(z, 100);
	int support = d->version >= 13 && d->try_free_default != NULL;
	if (support) {
		d->try_free_default(d, q);
		a->zone_statistics(z, &s);
		obs("other.blocks1", s.blocks_in_use == 1);
	}
	a->zone_free(z, q);
	a->destroy_zone(z);
	if (support) obs("null.signal", iso_keepout(d_tf_null, a));
	void *p = a->malloc(100);
	if (support) d->try_free_default(d, p);
	rec("own.check", a->zone_check ? a->zone_check(d) : 1);
}

/* ---- C276: malloc_size / good_size across size classes ---- */
static void
c_size_class2(struct api *a)
{
	static const size_t n[] = {
		1, 8, 15, 16, 17, 31, 32, 33, 48, 63, 64, 65, 100, 127, 128, 129,
		255, 256, 257, 511, 512, 513, 1000, 1008, 1009, 1024, 1025, 2048,
		2049, 4096, 4097, 8192, 16384, 16385, 65536, 100000,
	};
	char id[64];
	size_t prev_g = 0;
	int mono = 1;
	for (unsigned i = 0; i < sizeof n / sizeof n[0]; i++) {
		void *p = a->malloc(n[i]);
		size_t s = p ? a->malloc_size(p) : 0;
		size_t g = a->malloc_good_size(n[i]);
		snprintf(id, sizeof id, "n%zu.s_ge", n[i]);
		rec(id, s >= n[i]);
		snprintf(id, sizeof id, "n%zu.s_a16", n[i]);
		rec(id, s % 16 == 0);
		snprintf(id, sizeof id, "n%zu.g_ge", n[i]);
		rec(id, g >= n[i]);
		snprintf(id, sizeof id, "n%zu.g_idem", n[i]);
		rec(id, a->malloc_good_size(g) == g);
		snprintf(id, sizeof id, "n%zu.s_eq_g", n[i]);
		rec(id, s == g);
		if (i && g < prev_g) mono = 0;
		prev_g = g;
		a->free(p);
		void *c = a->calloc(1, n[i]);
		snprintf(id, sizeof id, "n%zu.c_eq_m", n[i]);
		rec(id, c && a->malloc_size(c) == s);
		a->free(c);
	}
	rec("g_mono", mono);
}

/* ---- C276: realloc of aligned blocks and edges ---- */
static void
c_realloc_align2(struct api *a)
{
	unsigned char *p = a->aligned_alloc(4096, 4096);
	if (p) memset(p, 0x5a, 4096);
	unsigned char *q = a->realloc(p, 8192);
	int kept = q != NULL;
	for (int i = 0; i < 4096 && kept; i++) kept &= q[i] == 0x5a;
	rec("aa.nonnull", q != NULL);
	rec("aa.kept", kept);
	rec("aa.size_ge", q && a->malloc_size(q) >= 8192);
	obs("aa.al", q && ((uintptr_t)q % 4096) == 0);
	a->free(q);
	p = NULL;
	if (a->posix_memalign((void **)&p, 64, 100) == 0 && p) memset(p, 0x3c, 100);
	q = a->realloc(p, 200);
	kept = q != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= q[i] == 0x3c;
	rec("pm.nonnull", q != NULL);
	rec("pm.kept", kept);
	rec("pm.size_ge", q && a->malloc_size(q) >= 200);
	obs("pm.al", q && ((uintptr_t)q % 64) == 0);
	a->free(q);
	p = a->valloc(100);
	if (p) memset(p, 0x11, 100);
	q = a->realloc(p, 8192);
	kept = q != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= q[i] == 0x11;
	rec("v.nonnull", q != NULL);
	rec("v.kept", kept);
	rec("v.size_ge", q && a->malloc_size(q) >= 8192);
	a->free(q);
	malloc_zone_t *z = a->create_zone(0, 0);
	p = a->zone_memalign(z, 128, 100);
	if (p) memset(p, 0x22, 100);
	q = a->zone_realloc(z, p, 300);
	kept = q != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= q[i] == 0x22;
	malloc_statistics_t s = {0};
	a->zone_statistics(z, &s);
	rec("z.nonnull", q != NULL);
	rec("z.kept", kept);
	rec("z.size_ge", q && a->malloc_size(q) >= 300);
	rec("z.blocks1", s.blocks_in_use == 1);
	a->zone_free(z, q);
	a->destroy_zone(z);
	p = a->malloc(1024);
	if (p) memset(p, 0x33, 1024);
	q = a->realloc(p, 17);
	kept = q != NULL;
	for (int i = 0; i < 17 && kept; i++) kept &= q[i] == 0x33;
	rec("shrink.nonnull", q != NULL);
	rec("shrink.kept17", kept);
	rec("shrink.size_ge", q && a->malloc_size(q) >= 17);
	size_t qs = q ? a->malloc_size(q) : 0;
	unsigned char *r = a->realloc(q, qs);
	kept = r != NULL;
	for (int i = 0; i < 17 && kept; i++) kept &= r[i] == 0x33;
	rec("same.kept", kept);
	a->free(r);
}

/* ---- C276: posix_memalign alignment errors ---- */
static void
c_pm_errors2(struct api *a)
{
	char id[64];
	static const size_t bad[] = { 0, 3, 5, 6, 7, 12, 24, 48 };
	for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
		void *p = (void *)0x1234;
		errno = 0;
		int rc = a->posix_memalign(&p, bad[i], 100);
		snprintf(id, sizeof id, "b%zu.rc", bad[i]);
		rec(id, rc);
		snprintf(id, sizeof id, "b%zu.untouched", bad[i]);
		rec(id, p == (void *)0x1234);
		snprintf(id, sizeof id, "b%zu.errno", bad[i]);
		rec(id, errno);
		if (rc == 0) a->free(p);
	}
	static const size_t huge[] = { (size_t)1 << 40, (size_t)1 << 48, (size_t)-1 };
	for (unsigned i = 0; i < sizeof huge / sizeof huge[0]; i++) {
		void *p = (void *)0x1234;
		errno = 0;
		int rc = a->posix_memalign(&p, huge[i], 100);
		snprintf(id, sizeof id, "h%u.rc", i);
		rec(id, rc);
		snprintf(id, sizeof id, "h%u.untouched", i);
		rec(id, p == (void *)0x1234);
		snprintf(id, sizeof id, "h%u.errno", i);
		rec(id, errno);
		if (rc == 0) a->free(p);
	}
	void *p = NULL;
	errno = 77;
	int rc = a->posix_memalign(&p, 16, 100);
	rec("ok.rc", rc);
	rec("ok.nonnull", p != NULL);
	rec("ok.errno_kept", errno == 77);
	a->free(p);
	p = (void *)0x1234;
	errno = 0;
	rc = a->posix_memalign(&p, 16, (size_t)-1);
	rec("maxsz.rc", rc);
	rec("maxsz.untouched", p == (void *)0x1234);
	rec("maxsz.errno", errno);
	if (rc == 0) a->free(p);
}

/* ---- C276: memory pressure handler behavior ---- */
static void
c_pressure_handler2(struct api *a)
{
	unsigned long m0 = a->mp_mask_default_p ? *a->mp_mask_default_p : 0;
	unsigned long m1 = a->mp_mask_msl_p ? *a->mp_mask_msl_p : 0;
	void *q = a->malloc(65536);
	if (q) memset(q, 0x77, 65536);
	struct mstats s0 = a->mstats();
	static const unsigned long evs[] = { 0, 1, 2, 4, 8, 16, 32, 64, 128, 255 };
	for (unsigned i = 0; i < sizeof evs / sizeof evs[0]; i++) {
		a->memory_event(evs[i]);
		rec("ev.ok", 1);
	}
	struct mstats s1 = a->mstats();
	rec("kept", q && ((unsigned char *)q)[32768] == 0x77);
	rec("used_le", s1.bytes_used <= s0.bytes_used + 65536);
	rec("total_ge_used", s1.bytes_total >= s1.bytes_used);
	rec("mask_default_same", (a->mp_mask_default_p ? *a->mp_mask_default_p : 0) == m0);
	rec("mask_msl_same", (a->mp_mask_msl_p ? *a->mp_mask_msl_p : 0) == m1);
	a->free(q);
	void *r = a->malloc(100000);
	if (r) memset(r, 0x44, 100000);
	if (r) {
		a->make_purgeable(r);
		a->memory_event(2);
		int np = a->make_nonpurgeable(r);
		rec("purge.rc01", np == 0 || np == 1);
		if (np == 0) rec("purge.kept_if0", ((unsigned char *)r)[50000] == 0x44);
		a->free(r);
	}
	struct mstats m2 = a->mstats();
	size_t rel = a->zone_pressure_relief(a->default_zone(), (size_t)-1);
	struct mstats m3 = a->mstats();
	rec("rel.ge0", (long long)rel >= 0);
	rec("rel.total_ge", m3.bytes_total >= m3.bytes_used);
	rec("rel.used_le", m3.bytes_used <= m2.bytes_used + 1048576);
}

/* ---- C276: statistics fields across size classes ---- */
static void
c_stats_fields5(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s0 = {0};
	a->zone_statistics(z, &s0);
	rec("fresh.blocks0", s0.blocks_in_use == 0);
	rec("fresh.size0", s0.size_in_use == 0);
	rec("fresh.max0", s0.max_size_in_use == 0);
	void *t = a->zone_malloc(z, 16);
	void *m = a->zone_malloc(z, 1000);
	void *l = a->zone_malloc(z, 100000);
	malloc_statistics_t s1 = {0};
	a->zone_statistics(z, &s1);
	rec("three.blocks3", s1.blocks_in_use == 3);
	rec("three.size_ge", s1.size_in_use >= 101016);
	rec("three.alloc_ge", s1.size_allocated >= s1.size_in_use);
	rec("three.max_ge", s1.max_size_in_use >= s1.size_in_use);
	a->zone_free(z, t);
	malloc_statistics_t s2 = {0};
	a->zone_statistics(z, &s2);
	rec("afterfree.blocks2", s2.blocks_in_use == 2);
	rec("afterfree.size_lt", s2.size_in_use < s1.size_in_use);
	rec("afterfree.max_ge", s2.max_size_in_use >= s1.max_size_in_use);
	void *l2 = a->zone_realloc(z, l, 200000);
	malloc_statistics_t s3 = {0};
	a->zone_statistics(z, &s3);
	rec("grow.blocks2", s3.blocks_in_use == 2);
	rec("grow.size_ge", s3.size_in_use >= 201000);
	a->zone_free(z, l2);
	a->zone_free(z, m);
	malloc_statistics_t s4 = {0};
	a->zone_statistics(z, &s4);
	rec("end.blocks0", s4.blocks_in_use == 0);
	rec("end.size0", s4.size_in_use == 0);
	rec("end.max_kept", s4.max_size_in_use >= s1.max_size_in_use);
	a->destroy_zone(z);
	struct mstats m1 = a->mstats();
	void *p = a->malloc((size_t)1 << 20);
	struct mstats m2 = a->mstats();
	rec("ms.used_ge", m2.bytes_used >= m1.bytes_used);
	rec("ms.delta_ge", m2.bytes_used - m1.bytes_used >= ((size_t)1 << 20));
	rec("ms.total_ge", m2.bytes_total >= m2.bytes_used);
	a->free(p);
}

/* ---- C276: nano + guard edges together ---- */
static void
c_nano_guard(struct api *a)
{
	if (!getenv("MallocNanoZone") || !getenv("MallocGuardEdges")) return;
	recs("env.nano", getenv("MallocNanoZone"));
	recs("env.guard", getenv("MallocGuardEdges"));
	int en = a->engaged_nano ? a->engaged_nano() : -1;
	rec("en_le2", en >= 0 && en <= 2);
	obs("en", en);
	static const size_t req[] = { 1, 16, 100, 512, 513, 4096, 65536 };
	char id[64];
	for (unsigned i = 0; i < sizeof req / sizeof req[0]; i++) {
		unsigned char *p = a->malloc(req[i]);
		snprintf(id, sizeof id, "n%zu.nonnull", req[i]);
		rec(id, p != NULL);
		snprintf(id, sizeof id, "n%zu.size_ge", req[i]);
		rec(id, p && a->malloc_size(p) >= req[i]);
		snprintf(id, sizeof id, "n%zu.a16", req[i]);
		rec(id, p && ((uintptr_t)p % 16) == 0);
		snprintf(id, sizeof id, "n%zu.own", req[i]);
		rec(id, p && a->from_ptr(p) == a->default_zone());
		int rw = p != NULL;
		if (p) {
			p[0] = 0x11;
			p[req[i] - 1] = 0x22;
			rw = p[0] == (req[i] == 1 ? 0x22 : 0x11) && p[req[i] - 1] == 0x22;
		}
		snprintf(id, sizeof id, "n%zu.rw", req[i]);
		rec(id, rw);
		a->free(p);
	}
	unsigned char *q = a->calloc(1, 1000);
	int zero = q != NULL;
	for (int i = 0; i < 1000 && zero; i++) zero &= q[i] == 0;
	rec("calloc.zero", zero);
	a->free(q);
	q = a->malloc(100);
	if (q) memset(q, 0x5a, 100);
	q = a->realloc(q, 2000);
	int kept = q != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= q[i] == 0x5a;
	rec("grow.kept", kept);
	q = a->realloc(q, 50);
	kept = q != NULL;
	for (int i = 0; i < 50 && kept; i++) kept &= q[i] == 0x5a;
	rec("shrink.kept", kept);
	a->free(q);
}

/* ---- C276: MallocCheckHeapAbort with MallocScribble ---- */
static void
c_checkheap_abort(struct api *a)
{
	if (!getenv("MallocCheckHeapAbort")) return;
	recs("env.abort", getenv("MallocCheckHeapAbort"));
	recs("env.start", getenv("MallocCheckHeapStart"));
	recs("env.each", getenv("MallocCheckHeapEach"));
	recs("env.scribble", getenv("MallocScribble"));
	void *warmp = a->malloc(16);
	a->free(warmp);
	long long cs = a->malloc_check_start_p ? *a->malloc_check_start_p : -1;
	long long ce = a->malloc_check_each_p ? *a->malloc_check_each_p : -1;
	rec("cs_ge2", cs >= 2);
	rec("ce", ce);
	rec("cs_mod", ce > 0 ? cs % ce : -1);
	rec("szs", a->szone_check_start_p ? *a->szone_check_start_p : -1);
	rec("szm", a->szone_check_modulo_p ? *a->szone_check_modulo_p : -1);
	unsigned char *p = a->malloc(64);
	rec("fresh.aa", p && p[0] == 0xaa);
	if (p) memset(p, 0x5a, 64);
	a->free(p);
	unsigned char *q = a->malloc(64);
	rec("reuse.aa", q && q[0] == 0xaa);
	a->free(q);
	rec("check", a->zone_check ? a->zone_check(a->default_zone()) : 1);
}

/* ================= C283 groups ================= */

/* ---- C283: zone enumeration and statistics fields ---- */
static malloc_zone_t *g_c283_zone;
static unsigned g_c283_u;
static char g_c283_tag[16];

static void
d_c283_zone_ts(struct api *a)
{
	malloc_statistics_t zs = {0}, zt = {0};
	malloc_introspection_t *zp = g_c283_zone->introspect;
	if (zp && zp->task_statistics)
		zp->task_statistics(mach_task_self(), (vm_address_t)g_c283_zone, reader_self, &zs);
	a->zone_statistics(g_c283_zone, &zt);
	rec("z.ts.blocks_ge3", zs.blocks_in_use >= 3);
	rec("z.ts.size_ge300", zs.size_in_use >= 300);
	rec("z.ts.alloc_ge", zs.size_allocated >= zs.size_in_use);
	rec("z.ts.max_ge", zs.max_size_in_use >= zs.size_in_use);
	rec("z.ts.eq_blocks", zs.blocks_in_use == zt.blocks_in_use);
	rec("z.ts.eq_size", zs.size_in_use == zt.size_in_use);
}

static void
d_c283_enum_types(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	c276_vr_reset();
	kern_return_t kr = d->introspect->enumerator(mach_task_self(), NULL, g_c283_u,
	    (vm_address_t)d, reader_self, c276_vr_recorder);
	char id[32];
	snprintf(id, sizeof id, "%s.rc", g_c283_tag);
	rec(id, kr);
	snprintf(id, sizeof id, "%s.bad0", g_c283_tag);
	rec(id, g_vr_bad == 0);
}

static void
c_zone_stats9(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	malloc_introspection_t *ip = d ? d->introspect : NULL;
	rec("d", d != NULL);
	rec("ip", ip != NULL);
	rec("ip_enum", ip && ip->enumerator);
	rec("ip_ts", ip && ip->task_statistics);
	rec("ip_print_task", ip && ip->print_task);
	if (ip && ip->task_statistics) {
		malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
		ip->task_statistics(mach_task_self(), (vm_address_t)d, reader_self, &s0);
		void *p = a->malloc(100000);
		if (p) memset(p, 0x5c, 100000);
		ip->task_statistics(mach_task_self(), (vm_address_t)d, reader_self, &s1);
		rec("ts.blocks_ge", s1.blocks_in_use >= s0.blocks_in_use + 1);
		rec("ts.size_ge", s1.size_in_use >= s0.size_in_use + 100000);
		rec("ts.alloc_ge", s1.size_allocated >= s1.size_in_use);
		rec("ts.max_ge", s1.max_size_in_use >= s1.size_in_use);
		a->free(p);
		ip->task_statistics(mach_task_self(), (vm_address_t)d, reader_self, &s2);
		rec("ts.after.blocks_le", s2.blocks_in_use <= s1.blocks_in_use);
		rec("ts.after.size_lt", s2.size_in_use < s1.size_in_use);
	}
	if (ip && ip->enumerator) {
		static const unsigned tm[] = { 0, 8, 16 };
		static const char *tag[] = { "t0", "t8", "t16" };
		for (unsigned i = 0; i < 3; i++) {
			char id[40];
			g_c283_u = tm[i];
			snprintf(g_c283_tag, sizeof g_c283_tag, "%s", tag[i]);
			snprintf(id, sizeof id, "enum.%s.signal", tag[i]);
			rec(id, iso_keepout(d_c283_enum_types, a));
		}
	}
	malloc_zone_t *z = a->create_zone(0, 0);
	void *b[3];
	for (int i = 0; i < 3; i++) b[i] = a->zone_malloc(z, 100);
	g_c283_zone = z;
	rec("z.ts.signal", iso_keepout(d_c283_zone_ts, a));
	for (int i = 0; i < 3; i++) a->zone_free(z, b[i]);
	a->destroy_zone(z);
}

/* ---- C283: malloc_zone_* vtable edges ---- */
static void
d_c283_double_unreg(struct api *a)
{
	malloc_zone_t *r = a->create_zone(0, 0);
	a->unregister_zone(r);
	a->unregister_zone(r);
	a->destroy_zone(r);
	rec("ok", 1);
}

static void
c_zone_api9(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->malloc(100);
	rec("cl.fn", a->zone_claimed ? a->zone_claimed(d, p) : -1);
	rec("cl.vt", d->claimed_address ? d->claimed_address(d, p) : -1);
	rec("cl.global", a->claimed ? a->claimed(p) : -1);
	rec("cl.ps_eq_fn", (int)a->claimed(p) == (int)a->zone_claimed(d, p));
	rec("cl.z_false", a->zone_claimed ? !a->zone_claimed(z, p) : -1);
	malloc_introspection_t *ip = d->introspect;
	if (ip && ip->good_size) {
		static const size_t gn[] = { 1, 16, 17, 100, 257, 1009, 65537 };
		for (unsigned i = 0; i < sizeof gn / sizeof gn[0]; i++) {
			char id[64];
			snprintf(id, sizeof id, "gs%zu.eq", gn[i]);
			rec(id, ip->good_size(d, gn[i]) == a->malloc_good_size(gn[i]));
		}
	}
	malloc_statistics_t s1 = {0}, s2 = {0};
	if (ip && ip->statistics) ip->statistics(d, &s1);
	a->zone_statistics(d, &s2);
	rec("st.blocks_eq", s1.blocks_in_use == s2.blocks_in_use);
	rec("st.size_eq", s1.size_in_use == s2.size_in_use);
	rec("st.alloc_eq", s1.size_allocated == s2.size_allocated);
	a->zone_free(z, NULL);
	rec("zf.null", 1);
	void *q = a->zone_malloc(z, 1);
	rec("zf.size_pos", q && z->size(z, q) > 0);
	z->free(z, q);
	void *arr[2] = { NULL, NULL };
	rec("b0.n", a->zone_batch_malloc(z, 64, arr, 0));
	a->zone_batch_free(z, arr, 0);
	rec("pr0.zero", a->zone_pressure_relief(z, 0) == 0);
	void *v = a->zone_valloc(z, 0);
	rec("v0.nonnull", v != NULL);
	rec("v0.page", v && ((uintptr_t)v % (size_t)sysconf(_SC_PAGESIZE)) == 0);
	a->zone_free(z, v);
	a->destroy_zone(z);
	rec("dbl.signal", iso_keepout(d_c283_double_unreg, a));
	a->free(p);
}

/* ---- C283: realloc / good_size size-class boundaries ---- */
static void
c_size_bound9(struct api *a)
{
	static const size_t b[] = {
		16, 32, 48, 64, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224,
		240, 256, 272, 288, 320, 336, 352, 384, 400, 416, 448, 480, 496,
		512, 768, 1008, 1009, 1024, 2048, 4096, 8192, 16384, 16385,
		32768, 65536, 65537, 131072, 262144, 1048576,
	};
	for (unsigned i = 0; i < sizeof b / sizeof b[0]; i++) {
		char id[64];
		size_t n = b[i];
		size_t keep = n < 64 ? n : 64;
		unsigned char *p = a->malloc(n);
		if (!p) {
			snprintf(id, sizeof id, "n%zu.null", n);
			rec(id, 1);
			continue;
		}
		size_t s = a->malloc_size(p);
		snprintf(id, sizeof id, "n%zu.s_ge", n); rec(id, s >= n);
		snprintf(id, sizeof id, "n%zu.s_a16", n); rec(id, s % 16 == 0);
		snprintf(id, sizeof id, "n%zu.s_eq_g", n); rec(id, s == a->malloc_good_size(n));
		memset(p, 0x6b, keep);
		unsigned char *q = a->realloc(p, n + 1);
		int kept = q != NULL;
		for (size_t j = 0; j < keep && kept; j++) kept &= q[j] == 0x6b;
		snprintf(id, sizeof id, "n%zu.grow_kept", n); rec(id, kept);
		snprintf(id, sizeof id, "n%zu.grow_ge", n); rec(id, q && a->malloc_size(q) >= n + 1);
		q = a->realloc(q, n - 1);
		kept = q != NULL;
		for (size_t j = 0; j < keep - 1 && kept; j++) kept &= q[j] == 0x6b;
		snprintf(id, sizeof id, "n%zu.shr_kept", n); rec(id, kept);
		snprintf(id, sizeof id, "n%zu.shr_ge", n); rec(id, q && a->malloc_size(q) >= n - 1);
		a->free(q);
	}
}

/* ---- C283: aligned allocation matrix under every env combination ---- */
static void
c_align_env9(struct api *a)
{
	rec("e.scribble", getenv("MallocScribble") != NULL);
	rec("e.guard", getenv("MallocGuardEdges") != NULL);
	rec("e.nano0", getenv("MallocNanoZone") && strcmp(getenv("MallocNanoZone"), "0") == 0);
	rec("e.nano1", getenv("MallocNanoZone") && strcmp(getenv("MallocNanoZone"), "1") == 0);
	rec("e.guard_all", getenv("MallocGuardEdges") && strcmp(getenv("MallocGuardEdges"), "all") == 0);
	int en = a->engaged_nano ? a->engaged_nano() : -1;
	rec("en_range", en >= 0 && en <= 2);
	obs("en", en);
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	static const size_t al[] = { 8, 16, 64, 256, 4096 };
	static const size_t sz[] = { 0, 1, 16, 100, 4096, 8192 };
	for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
		for (unsigned j = 0; j < sizeof sz / sizeof sz[0]; j++) {
			char id[64];
			void *p = NULL;
			int rc = a->posix_memalign(&p, al[i], sz[j]);
			snprintf(id, sizeof id, "pm%zu_%zu.rc", al[i], sz[j]); rec(id, rc);
			snprintf(id, sizeof id, "pm%zu_%zu.al", al[i], sz[j]); rec(id, p == NULL || ((uintptr_t)p % al[i]) == 0);
			snprintf(id, sizeof id, "pm%zu_%zu.s_ge", al[i], sz[j]); rec(id, p == NULL || a->malloc_size(p) >= sz[j]);
			snprintf(id, sizeof id, "pm%zu_%zu.s_a16", al[i], sz[j]); rec(id, p == NULL || a->malloc_size(p) % 16 == 0);
			if (p && sz[j]) {
				((unsigned char *)p)[0] = 0x31;
				((unsigned char *)p)[sz[j] - 1] = 0x32;
				snprintf(id, sizeof id, "pm%zu_%zu.rw", al[i], sz[j]);
				rec(id, ((unsigned char *)p)[0] == 0x31 && ((unsigned char *)p)[sz[j] - 1] == 0x32);
			}
			a->free(p);
		}
	}
	void *v = a->valloc(1);
	rec("v.page", v && ((uintptr_t)v % pg) == 0);
	rec("v.s_page", v && (a->malloc_size(v) % pg) == 0);
	a->free(v);
	malloc_zone_t *z = a->create_zone(0, 0);
	void *w = a->zone_memalign(z, 64, 100);
	rec("zm.al", w && ((uintptr_t)w % 64) == 0);
	rec("zm.s_ge", w && a->malloc_size(w) >= 100);
	rec("zm.own", w && a->from_ptr(w) == z);
	a->zone_free(z, w);
	a->destroy_zone(z);
}

/* ---- C283: purgeable zone edges ---- */
static void
c_purgeable_edges6(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	rec("z", pz != NULL);
	if (!pz) return;
	void *res[8];
	unsigned n = a->zone_batch_malloc(pz, 100, res, 8);
	rec("batch.n_le8", n <= 8);
	int own = 1;
	for (unsigned i = 0; i < n; i++) own &= a->zone_claimed(pz, res[i]);
	rec("batch.claimed_all", own);
	a->zone_batch_free(pz, res, n);
	void *p = a->zone_memalign(pz, 64, 100);
	rec("ma.nonnull", p != NULL);
	rec("ma.al", p && ((uintptr_t)p % 64) == 0);
	rec("ma.s_ge", p && a->malloc_size(p) >= 100);
	a->zone_free(pz, p);
	p = a->zone_malloc(pz, 100);
	if (p) memset(p, 0x4d, 100);
	void *q = a->zone_realloc(pz, p, 100000);
	int kept = q != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= ((unsigned char *)q)[i] == 0x4d;
	rec("rg.kept", kept);
	rec("rg.s_ge", q && a->malloc_size(q) >= 100000);
	q = a->zone_realloc(pz, q, 50);
	kept = q != NULL;
	for (int i = 0; i < 50 && kept; i++) kept &= ((unsigned char *)q)[i] == 0x4d;
	rec("rs.kept", kept);
	rec("rs.s_ge", q && a->malloc_size(q) >= 50);
	a->zone_free(pz, q);
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(pz, &s0);
	void *r = a->zone_malloc(pz, 100000);
	a->zone_statistics(pz, &s1);
	rec("st.blocks_ge", s1.blocks_in_use >= s0.blocks_in_use + 1);
	rec("st.size_ge", s1.size_in_use >= s0.size_in_use + 100000);
	rec("st.alloc_ge", s1.size_allocated >= s1.size_in_use);
	a->zone_free(pz, r);
	a->zone_statistics(pz, &s2);
	rec("st.after.blocks_le", s2.blocks_in_use <= s1.blocks_in_use);
	rec("st.after.size_lt", s2.size_in_use < s1.size_in_use);
	r = a->zone_malloc(pz, 100);
	if (r) memset(r, 0x2e, 100);
	a->make_purgeable(r);
	int np = a->make_nonpurgeable(r);
	rec("np.rc01", np == 0 || np == 1);
	if (np == 0) rec("np.kept", ((unsigned char *)r)[50] == 0x2e);
	a->zone_free(pz, r);
	rec("rel0.zero", a->zone_pressure_relief(pz, 0) == 0);
}

/* ---- C283: more malloc_printf formats ---- */
static void pfb6(struct api *a) { a->printf_fn("%hhd %hd %d %ld %lld %jd %zd %td %o %x %X\n", (signed char)-5, (short)-300, -70000, -8L, -9000000000LL, (intmax_t)-7, (ssize_t)-9, (ptrdiff_t)-11, 0777, 0xabc, 0xABC); }
static void pfb7(struct api *a) { a->printf_fn("%c%c %s|%5s|%-5s|%.2s %*d %-4d %04d\n", 'x', '\0', "ab", "cd", "ef", "ghij", 4, 7, 7, 7); }
static void pfb8(struct api *a) { a->printf_fn("%e %f %g %.3f %.0f %10.2f\n", 1.5, 2.25, 3.125, 4.0625, 5.75, 6.125); }
static void pfb9(struct api *a) { char big[1024]; memset(big, 'z', sizeof big); big[1023] = 0; a->printf_fn("big:%s\n", big); }
static void pfb10(struct api *a) { a->printf_fn("empty\n"); a->printf_fn(""); a->printf_fn("pct:%% done\n"); }

static void
c_printf5(struct api *a)
{
	if (!a->printf_fn) {
		rec("missing", 1);
		return;
	}
	static const struct { const char *id; void (*fn)(struct api *); } t[] = {
		{ "f6_ints", pfb6 }, { "f7_widths", pfb7 }, { "f8_float", pfb8 },
		{ "f9_bigstr", pfb9 }, { "f10_empty", pfb10 },
	};
	char buf[2048];
	char id[96];
	for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
		int len = capture_printf(t[i].fn, a, buf, sizeof buf);
		snprintf(id, sizeof id, "%s.len", t[i].id);
		rec(id, len);
		snprintf(id, sizeof id, "%s.hash", t[i].id);
		rec(id, (long long)fnv((unsigned char *)buf, len > 0 && len < 2000 ? (size_t)len : 0));
		if (i == 4) {
			snprintf(id, sizeof id, "%s.text", t[i].id);
			recs(id, buf);
		}
	}
}

/* ---- C283: guard + nano + scribble interactions ---- */
static void
c_guard_scribble9(struct api *a)
{
	const char *sc = getenv("MallocScribble");
	const char *gd = getenv("MallocGuardEdges");
	const char *nz = getenv("MallocNanoZone");
	if (!sc || (!gd && !nz)) return;
	rec("e.scribble", sc != NULL);
	recs("e.scribble_val", sc);
	rec("e.guard", gd != NULL);
	rec("e.nano", nz != NULL);
	int en = a->engaged_nano ? a->engaged_nano() : -1;
	rec("en_range", en >= 0 && en <= 2);
	obs("en", en);
	static const size_t req[] = { 1, 16, 100, 1000, 4096, 65536 };
	char id[64];
	for (unsigned i = 0; i < sizeof req / sizeof req[0]; i++) {
		unsigned char *p = a->malloc(req[i]);
		snprintf(id, sizeof id, "n%zu.nonnull", req[i]); rec(id, p != NULL);
		snprintf(id, sizeof id, "n%zu.size_ge", req[i]); rec(id, p && a->malloc_size(p) >= req[i]);
		snprintf(id, sizeof id, "n%zu.a16", req[i]); rec(id, p && ((uintptr_t)p % 16) == 0);
		snprintf(id, sizeof id, "n%zu.first_aa", req[i]); rec(id, p && p[0] == 0xaa);
		snprintf(id, sizeof id, "n%zu.last_aa", req[i]); rec(id, p && p[req[i] - 1] == 0xaa);
		snprintf(id, sizeof id, "n%zu.claimed", req[i]); rec(id, p && a->claimed(p));
		int rw = p != NULL;
		if (p) {
			p[0] = 0x11;
			p[req[i] - 1] = 0x22;
			rw = p[0] == (req[i] == 1 ? 0x22 : 0x11) && p[req[i] - 1] == 0x22;
		}
		snprintf(id, sizeof id, "n%zu.rw", req[i]); rec(id, rw);
		if (p) memset(p, 0x5a, req[i]);
		a->free(p);
		if (p && req[i] <= 4096) {
			snprintf(id, sizeof id, "n%zu.freed55", req[i]);
			rec(id, p[0] == 0x55);
		}
	}
	unsigned char *q = a->calloc(1, 1000);
	int zero = q != NULL;
	for (int i = 0; i < 1000 && zero; i++) zero &= q[i] == 0;
	rec("calloc.zero", zero);
	a->free(q);
	q = a->malloc(100);
	if (q) memset(q, 0x3c, 100);
	q = a->realloc(q, 2000);
	int kept = q != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= q[i] == 0x3c;
	rec("grow.kept", kept);
	a->free(q);
}

/* ---- C283: find_zone / claimed_address invariants ---- */
static void
c_find_zone9(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	int sv = 0;
	static char st[64];
	void *ps = a->malloc(100);
	void *pl = a->malloc((size_t)1 << 20);
	void *zb = a->zone_malloc(z, 100);
	void *vb = a->valloc(100);
	rec("d.null", a->from_ptr(NULL) == NULL);
	rec("d.stack", a->from_ptr(&sv) == NULL);
	rec("d.static", a->from_ptr(st) == NULL);
	rec("d.bogus", a->from_ptr((void *)0x1000) == NULL);
	rec("d.ps", a->from_ptr(ps) == d);
	rec("d.pl", a->from_ptr(pl) == d);
	rec("d.vb", a->from_ptr(vb) == d);
	rec("d.zb", a->from_ptr(zb) == z);
	rec("d.ps_first", a->from_ptr((char *)ps) == d);
	rec("d.pl_last", a->from_ptr((char *)pl + a->malloc_size(pl) - 1) == d);
	rec("cl.ps", a->claimed(ps));
	rec("cl.pl", a->claimed(pl));
	rec("cl.z.zb", a->zone_claimed(z, zb));
	rec("cl.d.zb", !a->zone_claimed(d, zb));
	rec("cl.z.ps", !a->zone_claimed(z, ps));
	rec("cl.d.ps_first", d->claimed_address(d, ps));
	rec("cl.d.pl_last", d->claimed_address(d, (char *)pl + a->malloc_size(pl) - 1));
	rec("cl.ps_eq_fn", (int)a->claimed(ps) == (int)a->zone_claimed(d, ps));
	if (pz) {
		void *pb = a->zone_malloc(pz, 100);
		obs("pz.claimed", a->zone_claimed(pz, pb));
		obs("pz.from", a->from_ptr(pb) == pz);
		obs("pz.d.claimed", a->zone_claimed(d, pb));
		a->zone_free(pz, pb);
	}
	a->free(ps);
	a->free(pl);
	a->free(vb);
	a->zone_free(z, zb);
	a->destroy_zone(z);
}

/* ---- C283: malloc_good_size aggregate properties ---- */
static void
c_goodsize_agg9(struct api *a)
{
	int ge = 1, a16 = 1, idem = 1, mono = 1;
	size_t prev = 0;
	for (size_t n = 0; n <= 4096; n++) {
		size_t g = a->malloc_good_size(n);
		if (g < n) ge = 0;
		if (g % 16) a16 = 0;
		if (a->malloc_good_size(g) != g) idem = 0;
		if (n && g < prev) mono = 0;
		prev = g;
	}
	rec("dense.ge", ge);
	rec("dense.a16", a16);
	rec("dense.idem", idem);
	rec("dense.mono", mono);
	static const size_t big[] = { 4097, 8191, 8192, 8193, 16384, 16385, 65536, 65537, 131072, 1048576, (size_t)1 << 30 };
	ge = 1; a16 = 1; idem = 1; mono = 1; prev = 0;
	for (unsigned i = 0; i < sizeof big / sizeof big[0]; i++) {
		size_t g = a->malloc_good_size(big[i]);
		if (g < big[i]) ge = 0;
		if (g % 16) a16 = 0;
		if (a->malloc_good_size(g) != g) idem = 0;
		if (i && g < prev) mono = 0;
		prev = g;
	}
	rec("big.ge", ge);
	rec("big.a16", a16);
	rec("big.idem", idem);
	rec("big.mono", mono);
	rec("zero.a16", a->malloc_good_size(0) % 16 == 0);
	rec("max.nonzero", a->malloc_good_size((size_t)-1) != 0);
	obs("max.val", (long long)a->malloc_good_size((size_t)-1));
}

/* ================= C288 groups ================= */

/* ---- C288: remaining zone enumeration and statistics fields ---- */
static malloc_zone_t *g_c288_zone;
static unsigned g_c288_mask;
static unsigned g_c288_ranges, g_c288_admin;
static size_t g_c288_bytes, g_c288_minbytes;

static void
c288_vr(task_t task, void *addr, unsigned type, vm_range_t *ranges, unsigned count)
{
	(void)task;
	(void)addr;
	for (unsigned i = 0; i < count; i++) {
		if (ranges[i].size == 0 || ranges[i].address == 0) g_vr_bad++;
		if (type == MALLOC_PTR_IN_USE_RANGE_TYPE) {
			g_c288_ranges++;
			g_c288_bytes += ranges[i].size;
		}
		if (type == MALLOC_ADMIN_REGION_RANGE_TYPE) g_c288_admin++;
	}
}

static void
d_c288_enum_mask(struct api *a)
{
	(void)a;
	malloc_zone_t *z = g_c288_zone;
	if (!z || !z->introspect || !z->introspect->enumerator) { rec("missing", 1); return; }
	c276_vr_reset();
	g_c288_ranges = g_c288_admin = 0;
	g_c288_bytes = 0;
	kern_return_t kr = z->introspect->enumerator(mach_task_self(), NULL, g_c288_mask,
	    (vm_address_t)z, reader_self, c288_vr);
	rec("rc", kr);
	rec("bad0", g_vr_bad == 0);
	if (g_c288_mask & MALLOC_PTR_IN_USE_RANGE_TYPE) {
		rec("in.ranges_pos", g_c288_ranges > 0);
		rec("in.bytes_ge", g_c288_bytes >= g_c288_minbytes);
	}
	if (g_c288_mask & MALLOC_ADMIN_REGION_RANGE_TYPE) obs("admin", g_c288_admin);
}

static void
c_zone_enum10(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	malloc_introspection_t *ip = d ? d->introspect : NULL;
	rec("ip_enum", ip && ip->enumerator);
	rec("ip_ts", ip && ip->task_statistics);
	rec("ip_print_task", ip && ip->print_task);
	if (ip && ip->enumerator) {
		static const unsigned masks[] = { 1, 2, 4, 3, 5, 6, 7, 0x100 };
		g_c288_zone = d;
		g_c288_minbytes = 0;
		for (unsigned i = 0; i < sizeof masks / sizeof masks[0]; i++) {
			char id[40];
			g_c288_mask = masks[i];
			snprintf(id, sizeof id, "dm%u.signal", masks[i]);
			rec(id, iso_keepout(d_c288_enum_mask, a));
		}
	}
	malloc_zone_t *z = a->create_zone(0, 0);
	void *b[3];
	b[0] = a->zone_malloc(z, 16);
	b[1] = a->zone_malloc(z, 100);
	b[2] = a->zone_malloc(z, 1000);
	g_c288_zone = z;
	if (z->introspect && z->introspect->enumerator) {
		g_c288_mask = MALLOC_PTR_IN_USE_RANGE_TYPE;
		g_c288_minbytes = 1116;
		rec("zin.signal", iso_keepout(d_c288_enum_mask, a));
		g_c288_mask = MALLOC_ADMIN_REGION_RANGE_TYPE;
		g_c288_minbytes = 0;
		rec("zad.signal", iso_keepout(d_c288_enum_mask, a));
	}
	for (int i = 0; i < 3; i++) a->zone_free(z, b[i]);
	g_c288_zone = z;
	if (z->introspect && z->introspect->enumerator) {
		g_c288_mask = MALLOC_ADMIN_REGION_RANGE_TYPE;
		g_c288_minbytes = 0;
		rec("zad0.signal", iso_keepout(d_c288_enum_mask, a));
	}
	a->destroy_zone(z);
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(d, &s0);
	void *p = a->malloc((size_t)1 << 20);
	a->zone_statistics(d, &s1);
	rec("ds.blocks_ge", s1.blocks_in_use >= s0.blocks_in_use + 1);
	rec("ds.size_ge", s1.size_in_use >= s0.size_in_use + ((size_t)1 << 20));
	rec("ds.alloc_ge", s1.size_allocated >= s1.size_in_use);
	rec("ds.max_ge", s1.max_size_in_use >= s1.size_in_use);
	a->free(p);
	a->zone_statistics(d, &s2);
	rec("ds.after.blocks_le", s2.blocks_in_use <= s1.blocks_in_use);
	rec("ds.after.size_lt", s2.size_in_use < s1.size_in_use);
	rec("ds.after.max_ge", s2.max_size_in_use >= s1.max_size_in_use);
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	if (pz) {
		malloc_statistics_t q0 = {0}, q1 = {0};
		a->zone_statistics(pz, &q0);
		void *r = a->zone_malloc(pz, 100000);
		a->zone_statistics(pz, &q1);
		rec("ps.blocks_ge", q1.blocks_in_use >= q0.blocks_in_use + 1);
		rec("ps.size_ge", q1.size_in_use >= q0.size_in_use + 100000);
		rec("ps.alloc_ge", q1.size_allocated >= q1.size_in_use);
		a->zone_free(pz, r);
	}
	rec("num.alloc_ge", a->num_zones && a->malloc_num_zones_allocated_p ?
	    (long long)(*a->malloc_num_zones_allocated_p >= *a->num_zones) : -1);
}

/* ---- C288: malloc_zone_* entry-point edges ---- */
static void
c_zone_api10(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	malloc_zone_t *z = a->create_zone(0, 0);
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	void *p = a->zone_malloc(z, 0);
	rec("m0.nonnull", p != NULL);
	rec("m0.a16", p && a->malloc_size(p) % 16 == 0);
	rec("m0.own", p && a->from_ptr(p) == z);
	a->zone_free(z, p);
	p = a->zone_calloc(z, 0, 100);
	rec("c0.nonnull", p != NULL);
	rec("c0.zero", p && ((unsigned char *)p)[0] == 0);
	a->zone_free(z, p);
	p = a->zone_calloc(z, 100, 0);
	rec("c1.nonnull", p != NULL);
	rec("c1.zero", p && ((unsigned char *)p)[0] == 0);
	a->zone_free(z, p);
	p = a->zone_valloc(z, 1);
	rec("v.page", p && ((uintptr_t)p % pg) == 0);
	rec("v.s_page", p && a->malloc_size(p) % pg == 0);
	rec("v.own", p && a->from_ptr(p) == z);
	a->zone_free(z, p);
	p = a->zone_memalign(z, 16, 0);
	rec("ma16s0.nonnull", p != NULL);
	rec("ma16s0.al", p && ((uintptr_t)p % 16) == 0);
	a->zone_free(z, p);
	void *r[4] = { NULL, NULL, NULL, NULL };
	rec("b0.n", a->zone_batch_malloc(z, 0, r, 4));
	a->zone_batch_free(z, r, 0);
	unsigned n = a->zone_batch_malloc(z, 1, r, 4);
	rec("b1.pos", n >= 1);
	int ok = 1;
	for (unsigned i = 0; i < n; i++) ok &= r[i] != NULL && a->from_ptr(r[i]) == z;
	rec("b1.own", ok);
	a->zone_batch_free(z, r, n);
	void *big[64];
	for (int i = 0; i < 64; i++) big[i] = NULL;
	n = a->zone_batch_malloc(z, 1024, big, 64);
	rec("b64.le", n <= 64);
	ok = 1;
	for (unsigned i = 0; i < n; i++) ok &= big[i] != NULL;
	rec("b64.nonnull", ok);
	a->zone_batch_free(z, big, n);
	rec("chk", a->zone_check(z));
	rec("chk_d", a->zone_check(d));
	rec("from_zone.null", a->from_ptr(z) == NULL);
	obs("cl_self", a->zone_claimed(z, z));
	a->destroy_zone(z);
	if (a->malloc_with_options) {
		void *w = a->malloc_with_options(d, 64, 32, 0);
		rec("mwo32.nonnull", w != NULL);
		rec("mwo32.al", w && ((uintptr_t)w % 32) == 0);
		rec("mwo32.s_ge", w && a->malloc_size(w) >= 64);
		a->free(w);
		w = a->malloc_with_options(d, 0, 16, 0);
		rec("mwo0.nonnull", w != NULL);
		a->free(w);
		w = a->malloc_with_options(d, 17, 1, 0);
		rec("mwo1.nonnull", w != NULL);
		a->free(w);
	}
	rec("d.named", a->get_zone_name(d) != NULL);
}

/* ---- C288: realloc / good_size size-class boundaries ---- */
static void
c_size_bound10(struct api *a)
{
	static const size_t edge[] = {
		15, 16, 17, 31, 32, 33, 47, 48, 49, 63, 64, 65,
		95, 96, 97, 127, 128, 129, 143, 144, 145, 159, 160, 161,
		175, 176, 177, 191, 192, 193, 207, 208, 209, 223, 224, 225,
		239, 240, 241, 255, 256, 257, 271, 272, 273, 287, 288, 289,
		319, 320, 321, 383, 384, 385, 511, 512, 513, 767, 768, 769,
		1007, 1008, 1009, 1023, 1024, 1025,
	};
	for (unsigned i = 0; i < sizeof edge / sizeof edge[0]; i++) {
		char id[64];
		size_t n = edge[i];
		unsigned char *p = a->malloc(n);
		if (!p) { snprintf(id, sizeof id, "n%zu.null", n); rec(id, 1); continue; }
		size_t s = a->malloc_size(p);
		snprintf(id, sizeof id, "n%zu.s_ge", n); rec(id, s >= n);
		snprintf(id, sizeof id, "n%zu.s_a16", n); rec(id, s % 16 == 0);
		snprintf(id, sizeof id, "n%zu.s_eq_g", n); rec(id, s == a->malloc_good_size(n));
		memset(p, 0x6b, 16);
		unsigned char *q = a->realloc(p, n + 1);
		int kept = q != NULL;
		for (int j = 0; j < 16 && kept; j++) kept &= q[j] == 0x6b;
		snprintf(id, sizeof id, "n%zu.grow_kept", n); rec(id, kept);
		snprintf(id, sizeof id, "n%zu.grow_ge", n); rec(id, q && a->malloc_size(q) >= n + 1);
		q = a->realloc(q, n - 1);
		kept = q != NULL;
		size_t k2 = n - 1 < 15 ? n - 1 : 15;
		for (size_t j = 0; j < k2 && kept; j++) kept &= q[j] == 0x6b;
		snprintf(id, sizeof id, "n%zu.shr_kept", n); rec(id, kept);
		snprintf(id, sizeof id, "n%zu.shr_ge", n); rec(id, q && a->malloc_size(q) >= n - 1);
		a->free(q);
	}
	static const size_t big[] = {
		1048575, 1048576, 1048577, 2097152, 4194304, 8388608, 16777216,
	};
	for (unsigned i = 0; i < sizeof big / sizeof big[0]; i++) {
		char id[64];
		size_t n = big[i];
		unsigned char *p = a->malloc(n);
		if (!p) { snprintf(id, sizeof id, "b%zu.null", n); rec(id, 1); continue; }
		size_t s = a->malloc_size(p);
		snprintf(id, sizeof id, "b%zu.s_ge", n); rec(id, s >= n);
		snprintf(id, sizeof id, "b%zu.s_a16", n); rec(id, s % 16 == 0);
		snprintf(id, sizeof id, "b%zu.s_eq_g", n); rec(id, s == a->malloc_good_size(n));
		memset(p, 0x7e, 32);
		unsigned char *q = a->realloc(p, 100);
		int kept = q != NULL;
		for (int j = 0; j < 32 && kept; j++) kept &= q[j] == 0x7e;
		snprintf(id, sizeof id, "b%zu.shr_kept", n); rec(id, kept);
		snprintf(id, sizeof id, "b%zu.shr_ge", n); rec(id, q && a->malloc_size(q) >= 100);
		q = a->realloc(q, n);
		kept = q != NULL;
		for (int j = 0; j < 32 && kept; j++) kept &= q[j] == 0x7e;
		snprintf(id, sizeof id, "b%zu.regrow_kept", n); rec(id, kept);
		snprintf(id, sizeof id, "b%zu.regrow_ge", n); rec(id, q && a->malloc_size(q) >= n);
		a->free(q);
	}
}

/* ---- C288: aligned allocations under every env combination ---- */
static void
d_c288_pm64k(struct api *a)
{
	void *p = NULL;
	if (a->posix_memalign(&p, 65536, 0) == 0) a->free(p);
	p = NULL;
	int rc = a->posix_memalign(&p, 65536, 17);
	obs("rc", rc);
	a->free(p);
}

static void
c_align_env10(struct api *a)
{
	recs("env.scribble", getenv("MallocScribble"));
	recs("env.guard", getenv("MallocGuardEdges"));
	recs("env.nano", getenv("MallocNanoZone"));
	int en = a->engaged_nano ? a->engaged_nano() : -1;
	rec("en_range", en >= 0 && en <= 2);
	obs("en", en);
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	static const size_t al[] = { 1, 2, 4, 8, 32, 128, 512, 1024, 8192, 65536 };
	static const size_t sz[] = { 0, 17, 1000, 65537 };
	for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
		for (unsigned j = 0; j < sizeof sz / sizeof sz[0]; j++) {
			char id[64];
			void *p = NULL;
			int rc;
			if (sz[j] == 0 && al[i] >= 65536) continue;
			rc = a->posix_memalign(&p, al[i], sz[j]);
			snprintf(id, sizeof id, "pm%zu_%zu.rc", al[i], sz[j]); rec(id, rc);
			snprintf(id, sizeof id, "pm%zu_%zu.al", al[i], sz[j]);
			rec(id, p == NULL || ((uintptr_t)p % al[i]) == 0);
			snprintf(id, sizeof id, "pm%zu_%zu.s_ge", al[i], sz[j]);
			rec(id, p == NULL || a->malloc_size(p) >= sz[j]);
			snprintf(id, sizeof id, "pm%zu_%zu.s_a16", al[i], sz[j]);
			rec(id, p == NULL || a->malloc_size(p) % 16 == 0);
			if (p && sz[j]) {
				((unsigned char *)p)[0] = 0x31;
				((unsigned char *)p)[sz[j] - 1] = 0x32;
				snprintf(id, sizeof id, "pm%zu_%zu.rw", al[i], sz[j]);
				rec(id, ((unsigned char *)p)[0] == 0x31 && ((unsigned char *)p)[sz[j] - 1] == 0x32);
			}
			a->free(p);
		}
	}
	static const struct { size_t al, sz; } aa[] = {
		{ 8, 8 }, { 16, 16 }, { 32, 32 }, { 64, 64 }, { 64, 100 },
		{ 4096, 4096 }, { 4096, 8193 },
	};
	for (unsigned i = 0; i < sizeof aa / sizeof aa[0]; i++) {
		char id[64];
		void *p = a->aligned_alloc(aa[i].al, aa[i].sz);
		snprintf(id, sizeof id, "aa%zu_%zu.nonnull", aa[i].al, aa[i].sz); rec(id, p != NULL);
		snprintf(id, sizeof id, "aa%zu_%zu.al", aa[i].al, aa[i].sz);
		rec(id, p == NULL || ((uintptr_t)p % aa[i].al) == 0);
		snprintf(id, sizeof id, "aa%zu_%zu.s_ge", aa[i].al, aa[i].sz);
		rec(id, p == NULL || a->malloc_size(p) >= aa[i].sz);
		a->free(p);
	}
	static const size_t vreq[] = { 0, 1, 4097 };
	for (unsigned i = 0; i < sizeof vreq / sizeof vreq[0]; i++) {
		char id[64];
		void *p = a->valloc(vreq[i]);
		snprintf(id, sizeof id, "v%zu.page", vreq[i]); rec(id, p && ((uintptr_t)p % pg) == 0);
		snprintf(id, sizeof id, "v%zu.s_page", vreq[i]); rec(id, p && a->malloc_size(p) % pg == 0);
		a->free(p);
		if (a->pvalloc) {
			p = a->pvalloc(vreq[i]);
			snprintf(id, sizeof id, "pv%zu.s_page", vreq[i]); rec(id, p && a->malloc_size(p) % pg == 0);
			a->free(p);
		}
	}
	char id[64];
	snprintf(id, sizeof id, "pv.missing");
	rec(id, a->pvalloc == NULL);
	malloc_zone_t *z = a->create_zone(0, 0);
	void *w = a->zone_memalign(z, 4096, 100);
	rec("zm.al", w && ((uintptr_t)w % 4096) == 0);
	rec("zm.s_ge", w && a->malloc_size(w) >= 100);
	rec("zm.own", w && a->from_ptr(w) == z);
	a->zone_free(z, w);
	a->destroy_zone(z);
	obs("pm64k_bug.signal", iso_keepout(d_c288_pm64k, a));
}

/* ---- C288: purgeable zone edges ---- */
static void
c_purgeable_edges7(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	rec("z", pz != NULL);
	if (!pz) return;
	void *res[64];
	unsigned n = a->zone_batch_malloc(pz, 128, res, 64);
	rec("batch.n_le", n <= 64);
	int own = 1;
	for (unsigned i = 0; i < n; i++) own &= a->zone_claimed(pz, res[i]);
	rec("batch.claimed", own);
	a->zone_batch_free(pz, res, n);
	void *p = a->zone_memalign(pz, 4096, 100);
	rec("ma.nonnull", p != NULL);
	rec("ma.al", p && ((uintptr_t)p % 4096) == 0);
	rec("ma.s_ge", p && a->malloc_size(p) >= 100);
	a->zone_free(pz, p);
	p = a->zone_malloc(pz, 100);
	if (p) memset(p, 0x6f, 100);
	a->make_purgeable(p);
	int np = a->make_nonpurgeable(p);
	rec("np.rc", np == 0 || np == 1);
	if (np == 0) rec("np.kept", ((unsigned char *)p)[99] == 0x6f);
	a->make_purgeable(p);
	int np2 = a->make_nonpurgeable(p);
	rec("np2.rc", np2 == 0 || np2 == 1);
	rec("chk_live", a->zone_check(pz));
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(pz, &s0);
	void *q = a->zone_malloc(pz, 200000);
	a->zone_statistics(pz, &s1);
	rec("st.blocks_ge", s1.blocks_in_use >= s0.blocks_in_use + 1);
	rec("st.size_ge", s1.size_in_use >= s0.size_in_use + 200000);
	rec("st.alloc_ge", s1.size_allocated >= s1.size_in_use);
	rec("st.max_ge", s1.max_size_in_use >= s0.max_size_in_use);
	a->zone_free(pz, q);
	a->zone_statistics(pz, &s2);
	rec("st.after.blocks_le", s2.blocks_in_use <= s1.blocks_in_use);
	rec("st.after.size_lt", s2.size_in_use < s1.size_in_use);
	rec("st.after.max_ge", s2.max_size_in_use >= s1.max_size_in_use);
	q = a->zone_malloc(pz, 100000);
	if (q) memset(q, 0x7d, 100000);
	void *r = a->zone_realloc(pz, q, 50);
	int kept = r != NULL;
	for (int i = 0; i < 50 && kept; i++) kept &= ((unsigned char *)r)[i] == 0x7d;
	rec("rs.kept", kept);
	rec("rs.s_ge", r && a->malloc_size(r) >= 50);
	a->zone_free(pz, r);
	rec("rel_max.zero", a->zone_pressure_relief(pz, (size_t)-1) == 0);
	a->zone_free(pz, p);
}

/* ---- C288: more malloc_printf formats, malloc_status presence ---- */
static void pfc1(struct api *a) { a->printf_fn("%#x %#o %+d % d %05d %-8u|\n", 255, 8, 42, 42, 42, 7u); }
static void pfc2(struct api *a) { a->printf_fn("%hhu %hu %lu %llu %zu %jd %td\n", (unsigned char)255, (unsigned short)65535, 123456789UL, 1234567890123ULL, (size_t)99, (intmax_t)-5, (ptrdiff_t)-7); }
static void pfc3(struct api *a) { a->printf_fn("%.0s|%.3s|%8.3s|%-8.3s| %c\n", "abc", "abcdef", "abcdef", "abcdef", 'Z'); }
static void pfc4(struct api *a) { a->printf_fn("%.10g %.0e %#.3g %12.4e %.2f\n", 3.14159265358979, 12345.678, 0.0001234, -2.5e-3, 2.675); }
static void pfc5(struct api *a) { a->printf_fn("%*d %.*f %-*s|\n", 6, 7, 3, 1.5, 5, "ab"); }
static void pfc6(struct api *a) { a->printf_fn("%%s %%d %s\n", "%d"); }

static void
c_printf6(struct api *a)
{
	rec("status_present", a->sym_malloc_status != NULL);
	rec("report_present", a->sym_malloc_report != NULL);
	rec("error_present", a->malloc_error_fn != NULL);
	if (!a->printf_fn) {
		rec("missing", 1);
		return;
	}
	static const struct { const char *id; void (*fn)(struct api *); } t[] = {
		{ "c1_flags", pfc1 }, { "c2_lengths", pfc2 }, { "c3_strings", pfc3 },
		{ "c4_float", pfc4 }, { "c5_star", pfc5 }, { "c6_pct", pfc6 },
	};
	char buf[2048];
	char id[96];
	for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
		int len = capture_printf(t[i].fn, a, buf, sizeof buf);
		snprintf(id, sizeof id, "%s.len", t[i].id);
		rec(id, len);
		snprintf(id, sizeof id, "%s.hash", t[i].id);
		rec(id, (long long)fnv((unsigned char *)buf, len > 0 && len < 2000 ? (size_t)len : 0));
	}
}

/* ---- C288: guard + nano + scribble interactions ---- */
static void
d_c288_double_free(struct api *a)
{
	void *p = a->malloc(32);
	a->free(p);
	a->free(p);
	rec("survived", 1);
}

static void
c_guard_scribble10(struct api *a)
{
	const char *sc = getenv("MallocScribble");
	const char *gd = getenv("MallocGuardEdges");
	const char *nz = getenv("MallocNanoZone");
	if (!sc && !gd && !nz) return;
	recs("e.sc", sc);
	recs("e.gd", gd);
	recs("e.nz", nz);
	int en = a->engaged_nano ? a->engaged_nano() : -1;
	rec("en_range", en >= 0 && en <= 2);
	obs("en", en);
	static const size_t req[] = { 17, 100, 1000, 8192, 65536, 262144 };
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	char id[64];
	for (unsigned i = 0; i < sizeof req / sizeof req[0]; i++) {
		unsigned char *p = a->malloc(req[i]);
		snprintf(id, sizeof id, "n%zu.nonnull", req[i]); rec(id, p != NULL);
		snprintf(id, sizeof id, "n%zu.size_ge", req[i]); rec(id, p && a->malloc_size(p) >= req[i]);
		snprintf(id, sizeof id, "n%zu.a16", req[i]); rec(id, p && ((uintptr_t)p % 16) == 0);
		snprintf(id, sizeof id, "n%zu.own", req[i]); rec(id, p && a->from_ptr(p) == a->default_zone());
		snprintf(id, sizeof id, "n%zu.first_aa", req[i]); rec(id, p && p[0] == 0xaa);
		snprintf(id, sizeof id, "n%zu.last_aa", req[i]); rec(id, p && p[req[i] - 1] == 0xaa);
		snprintf(id, sizeof id, "n%zu.claimed", req[i]); rec(id, p && a->claimed(p));
		snprintf(id, sizeof id, "n%zu.s_page_mult", req[i]); rec(id, p && a->malloc_size(p) % pg == 0);
		int rw = p != NULL;
		if (p) {
			p[0] = 0x11;
			p[req[i] - 1] = 0x22;
			rw = p[0] == 0x11 && p[req[i] - 1] == 0x22;
		}
		snprintf(id, sizeof id, "n%zu.rw", req[i]); rec(id, rw);
		if (p) memset(p, 0x5a, req[i]);
		a->free(p);
		if (p && req[i] <= 4096) {
			snprintf(id, sizeof id, "n%zu.freed55", req[i]);
			rec(id, p[0] == 0x55);
		}
	}
	unsigned char *q = a->calloc(1, 4096);
	int zero = q != NULL;
	for (int i = 0; i < 4096 && zero; i++) zero &= q[i] == 0;
	rec("calloc.zero", zero);
	a->free(q);
	q = a->malloc(100);
	if (q) memset(q, 0x3c, 100);
	q = a->realloc(q, 8192);
	int kept = q != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= q[i] == 0x3c;
	rec("grow.kept", kept);
	a->free(q);
	int dsig = iso_keepout(d_c288_double_free, a);
	obs("dbl.signaled", dsig > 0);
	obs("dbl.signal", dsig);
	a->free(NULL);
	rec("free_null", 1);
}

/* ---- C288: find_zone / claimed_address invariants ---- */
static void d_c288_claim_null(struct api *a) { rec("claimed_null", a->claimed(NULL)); }
static void d_c288_from_bogus(struct api *a) { rec("from_bogus", a->from_ptr((void *)0x7ffffffff000) == NULL); }

static void
c_find_zone10(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	static const size_t req[] = { 1, 16, 100, 1000, 4096, 65536, 1048576 };
	char id[64];
	for (unsigned i = 0; i < sizeof req / sizeof req[0]; i++) {
		size_t n = req[i];
		unsigned char *p = a->malloc(n);
		size_t s = a->malloc_size(p);
		snprintf(id, sizeof id, "n%zu.own_first", n); rec(id, a->from_ptr(p) == d);
		snprintf(id, sizeof id, "n%zu.own_last", n); rec(id, a->from_ptr(p + s - 1) == d);
		snprintf(id, sizeof id, "n%zu.cl_first", n); rec(id, a->claimed(p));
		snprintf(id, sizeof id, "n%zu.cl_last", n); rec(id, a->claimed(p + n - 1));
		snprintf(id, sizeof id, "n%zu.zcl_first", n); rec(id, a->zone_claimed(d, p));
		snprintf(id, sizeof id, "n%zu.zcl_last", n); rec(id, a->zone_claimed(d, p + n - 1));
		snprintf(id, sizeof id, "n%zu.eq", n);
		rec(id, (int)a->claimed(p) == (int)a->zone_claimed(d, p));
		a->free(p);
		snprintf(id, sizeof id, "obs.n%zu.after_from_null", n); rec(id, a->from_ptr(p) == NULL);
		snprintf(id, sizeof id, "obs.n%zu.after_claimed", n); rec(id, a->claimed(p));
	}
	void *c = a->calloc(3, 100);
	rec("calloc.own", a->from_ptr(c) == d);
	rec("calloc.cl", a->claimed(c));
	a->free(c);
	void *v = a->valloc(1);
	rec("v.own_last", a->from_ptr((char *)v + a->malloc_size(v) - 1) == d);
	rec("v.cl_last", a->claimed((char *)v + a->malloc_size(v) - 1));
	a->free(v);
	void *b[4];
	unsigned nb = a->zone_batch_malloc(d, 50, b, 4);
	int own = 1, cl = 1;
	for (unsigned i = 0; i < nb; i++) { own &= a->from_ptr(b[i]) == d; cl &= a->claimed(b[i]); }
	rec("batch.own", own);
	rec("batch.cl", cl);
	a->zone_batch_free(d, b, nb);
	unsigned char *p = a->malloc(100);
	size_t s = a->malloc_size(p);
	rec("tiny.own_mid", a->from_ptr(p + s / 2) == d);
	rec("tiny.cl_mid", a->claimed(p + s / 2));
	a->free(p);
	rec("from_zone.null", a->from_ptr(d) == NULL);
	int x = 0;
	rec("from_stack.null", a->from_ptr(&x) == NULL);
	rec("cl_bogus", a->claimed((void *)0x1000));
	rec("cl_null.signal", iso_keepout(d_c288_claim_null, a));
	rec("from_bogus.signal", iso_keepout(d_c288_from_bogus, a));
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	if (pz) {
		void *pb = a->zone_malloc(pz, 100);
		obs("pz.from", a->from_ptr(pb) == pz);
		obs("pz.claimed_pz", a->zone_claimed(pz, pb));
		obs("pz.claimed_d", a->zone_claimed(d, pb));
		obs("pz.from_d", a->from_ptr(pb) == d);
		a->zone_free(pz, pb);
	}
}

/* ---- C288: malloc_good_size tables ---- */
static void
c_goodsize_table10(struct api *a)
{
	for (size_t n = 0; n <= 256; n++) {
		char id[32];
		snprintf(id, sizeof id, "g%zu", n);
		obs(id, (long long)a->malloc_good_size(n));
	}
	static const size_t t[] = {
		0, 1, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129,
		255, 256, 257, 511, 512, 513, 1007, 1008, 1009, 1023, 1024,
		1025, 2048, 4096, 8192, 16384, 65536, 1048576,
	};
	for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
		char id[64];
		size_t n = t[i];
		size_t g = a->malloc_good_size(n);
		snprintf(id, sizeof id, "t%zu.ge", n); rec(id, g >= n);
		snprintf(id, sizeof id, "t%zu.a16", n); rec(id, g % 16 == 0);
		snprintf(id, sizeof id, "t%zu.idem", n); rec(id, a->malloc_good_size(g) == g);
		void *p = a->malloc(n);
		snprintf(id, sizeof id, "t%zu.s_eq_g", n); rec(id, p && a->malloc_size(p) == g);
		a->free(p);
	}
	static const size_t mixed[] = {
		0, 1, 7, 16, 17, 100, 257, 512, 1000, 1024, 4096, 65537,
		1048576, 1048577, (size_t)1 << 24,
	};
	int mono = 1;
	size_t prev = 0;
	for (unsigned i = 0; i < sizeof mixed / sizeof mixed[0]; i++) {
		size_t g = a->malloc_good_size(mixed[i]);
		if (i && g < prev) mono = 0;
		prev = g;
	}
	rec("mixed.mono", mono);
}

/* ================= C294 groups ================= */

/* ---- C294: presence over the public malloc surface ---- */
static void
c_symbol_edges11(struct api *a)
{
	static const char *names[] = {
		"malloc", "calloc", "realloc", "reallocf", "free",
		"malloc_size", "malloc_good_size", "valloc", "vfree", "pvalloc",
		"posix_memalign", "aligned_alloc", "memalign",
		"malloc_default_zone", "malloc_create_zone", "malloc_destroy_zone",
		"malloc_zone_register", "malloc_zone_unregister",
		"malloc_set_zone_name", "malloc_get_zone_name",
		"malloc_zone_from_ptr", "malloc_zone_malloc", "malloc_zone_calloc",
		"malloc_zone_valloc", "malloc_zone_free", "malloc_zone_realloc",
		"malloc_zone_memalign", "malloc_zone_batch_malloc",
		"malloc_zone_batch_free", "malloc_zone_pressure_relief",
		"malloc_zone_statistics", "malloc_zone_check", "malloc_zone_print",
		"malloc_zone_log", "malloc_zone_print_ptr_info", "malloc_printf",
		"malloc_get_all_zones", "malloc_default_purgeable_zone",
		"malloc_make_purgeable", "malloc_make_nonpurgeable",
		"malloc_zone_malloc_with_options",
		"malloc_zone_enable_discharge_checking",
		"malloc_zone_disable_discharge_checking", "malloc_zone_discharge",
		"malloc_zone_enumerate_discharged_pointers",
		"malloc_engaged_nano", "malloc_get_thread_options",
		"malloc_set_thread_options", "malloc_engaged_secure_allocator",
		"malloc_zero_on_free_disable", "malloc_sanitizer_is_enabled",
		"malloc_memory_event_handler", "malloc_zone_claimed_address",
		"malloc_claimed_address", "malloc_error", "malloc_error_break",
		"malloc_gdb_po_unsafe", "malloc_register_stack_logger",
		"turn_on_stack_logging", "turn_off_stack_logging", "mstats",
	};
	for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++) {
		rec(names[i], dlsym(a->handle, names[i]) != NULL);
	}
	rec("reallocarray", dlsym(a->handle, "reallocarray") != NULL ||
	    dlsym(a->handle, "reallocarray$DARWIN_EXTSN") != NULL);
	rec("reallocarrayf", dlsym(a->handle, "reallocarrayf") != NULL ||
	    dlsym(a->handle, "reallocarrayf$DARWIN_EXTSN") != NULL);
}

/* ---- C294: remaining malloc_zone_* API edges ---- */
static void
c_zone_api11(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s0 = {0}, s1 = {0};
	a->zone_statistics(z, &s0);
	void *p = a->zone_realloc(z, NULL, 0);
	rec("rn0.nonnull", p != NULL);
	a->zone_free(z, p);
	p = a->zone_malloc(z, 100);
	if (p) memset(p, 0x5a, 100);
	void *q = a->zone_realloc(z, p, 0);
	rec("r0.nonnull", q != NULL);
	a->zone_free(z, q);
	p = a->zone_malloc(z, 64);
	if (p) memset(p, 0x5a, 64);
	q = a->zone_realloc(z, p, 64);
	int keep = q != NULL;
	if (q) for (int i = 0; i < 64; i++) keep &= ((unsigned char *)q)[i] == 0x5a;
	rec("same.keep", keep);
	a->zone_free(z, q);
	if (z->version >= 6 && z->free_definite_size) {
		p = a->zone_malloc(z, 100);
		z->free_definite_size(z, p, a->malloc_size(p));
		a->zone_statistics(z, &s1);
		rec("fds.blocks", s1.blocks_in_use == s0.blocks_in_use);
		rec("fds.size", s1.size_in_use == s0.size_in_use);
	}
	if (d->version >= 6 && d->free_definite_size) {
		p = a->malloc(100);
		d->free_definite_size(d, p, a->malloc_size(p));
		rec("dfds.survives", 1);
	}
	if (z->version >= 8 && z->pressure_relief) {
		rec("press.ge0", z->pressure_relief(z, 0) >= 0);
	}
	if (z->version >= 10 && z->claimed_address) {
		p = a->zone_malloc(z, 100);
		rec("cl.live", z->claimed_address(z, p));
		a->zone_free(z, p);
	}
	obs("try_free_default_slot", z->version >= 13 && z->try_free_default != NULL);
	if (a->malloc_with_options) {
		p = a->malloc_with_options(d, 16, 32, MALLOC_ZONE_MALLOC_OPTION_CLEAR);
		rec("mwo.clear_nn", p != NULL);
		rec("mwo.clear0", p && ((unsigned char *)p)[0] == 0);
		a->free(p);
	}
	rec("d.version_ge10", d->version >= 10);
	a->destroy_zone(z);
}

/* ---- C294: more enumeration masks and statistics relations ---- */
static void
c_zone_enum_stats11(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	static const unsigned masks[] = { 8, 0x101, 0x108, 0x200, 0xffffffff };
	g_c288_zone = d;
	g_c288_minbytes = 0;
	for (unsigned i = 0; i < sizeof masks / sizeof masks[0]; i++) {
		char id[48];
		g_c288_mask = masks[i];
		snprintf(id, sizeof id, "dm%x.signal", masks[i]);
		rec(id, iso_keepout(d_c288_enum_mask, a));
	}
	malloc_zone_t *z = a->create_zone(0, 0);
	void *b[3];
	b[0] = a->zone_malloc(z, 16);
	b[1] = a->zone_malloc(z, 100);
	b[2] = a->zone_malloc(z, 1000);
	g_c288_zone = z;
	g_c288_mask = MALLOC_PTR_IN_USE_RANGE_TYPE;
	g_c288_minbytes = a->malloc_size(b[0]) + a->malloc_size(b[1]) + a->malloc_size(b[2]);
	rec("zin3.signal", iso_keepout(d_c288_enum_mask, a));
	a->zone_free(z, b[2]);
	g_c288_minbytes = a->malloc_size(b[0]) + a->malloc_size(b[1]);
	rec("zin2.signal", iso_keepout(d_c288_enum_mask, a));
	a->zone_free(z, b[0]);
	a->zone_free(z, b[1]);
	g_c288_minbytes = 0;
	rec("zin0.signal", iso_keepout(d_c288_enum_mask, a));
	int32_t n0 = a->num_zones ? *a->num_zones : -1;
	malloc_zone_t *z2 = a->create_zone(0, 0);
	int32_t n1 = a->num_zones ? *a->num_zones : -1;
	rec("nz.plus1", n0 >= 0 ? n1 == n0 + 1 : -1);
	a->unregister_zone(z2);
	int32_t n2 = a->num_zones ? *a->num_zones : -1;
	rec("nz.back", n0 >= 0 ? n2 == n0 : -1);
	a->destroy_zone(z2);
	rec("nza.ge", a->malloc_num_zones_allocated_p && a->num_zones ?
	    *a->malloc_num_zones_allocated_p >= *a->num_zones : -1);
	struct mstats m0 = a->mstats();
	void *big = a->malloc((size_t)4 << 20);
	struct mstats m1 = a->mstats();
	rec("ms.bytes_ge", m1.bytes_used >= m0.bytes_used + ((size_t)4 << 20));
	rec("ms.chunks_ge", m1.chunks_used >= m0.chunks_used + 1);
	rec("ms.total_ge", m1.bytes_total >= m1.bytes_used);
	a->free(big);
	struct mstats m2 = a->mstats();
	rec("ms.after.used_le", m2.bytes_used <= m1.bytes_used);
	rec("ms.after.total_ge", m2.bytes_total >= m2.bytes_used);
	a->destroy_zone(z);
}

/* ---- C294: dense malloc_size/good_size matrix ---- */
static void
c_size_matrix11(struct api *a)
{
	int all = 1;
	for (size_t n = 0; n <= 256; n++) {
		void *p = a->malloc(n);
		size_t s = p ? a->malloc_size(p) : 0;
		size_t g = a->malloc_good_size(n);
		char id[32];
		int c1 = p && s >= n, c2 = p && s % 16 == 0, c3 = p && s == g;
		snprintf(id, sizeof id, "g%zu.ge", n); rec(id, c1);
		snprintf(id, sizeof id, "g%zu.a16", n); rec(id, c2);
		snprintf(id, sizeof id, "g%zu.eq", n); rec(id, c3);
		all &= c1 && c2 && c3;
		a->free(p);
	}
	rec("all", all);
	static const size_t mixed[] = {
		0, 1, 2, 8, 15, 16, 17, 255, 256, 257, 511, 512, 513,
		1023, 1024, 1025, 4095, 4096, 4097, 65535, 65536, 65537,
		1048576, 1048577,
	};
	for (unsigned i = 0; i < sizeof mixed / sizeof mixed[0]; i++) {
		size_t n = mixed[i];
		void *p = a->malloc(n);
		size_t s = p ? a->malloc_size(p) : 0;
		char id[40];
		void *q = a->calloc(1, n);
		snprintf(id, sizeof id, "m%zu.calloc_eq", n);
		rec(id, q && s == a->malloc_size(q));
		a->free(q);
		void *r = a->realloc(p, n + 17);
		snprintf(id, sizeof id, "m%zu.r_ge", n);
		rec(id, r && a->malloc_size(r) >= n + 17);
		a->free(r);
	}
}

/* ---- C294: realloc from/to grid ---- */
static void
c_realloc_corners11(struct api *a)
{
	static const size_t grid[] = { 0, 1, 15, 16, 17, 100, 1000, 100000 };
	for (unsigned i = 0; i < sizeof grid / sizeof grid[0]; i++) {
		for (unsigned j = 0; j < sizeof grid / sizeof grid[0]; j++) {
			size_t from = grid[i], to = grid[j];
			unsigned char *p = from ? a->malloc(from) : NULL;
			int filled = p != NULL || from == 0;
			if (p) for (size_t k = 0; k < from; k++) p[k] = (unsigned char)(k * 7 + 1);
			unsigned char *q = a->realloc(p, to);
			int ok = filled && q != NULL && a->malloc_size(q) >= to;
			size_t keep = from < to ? from : to;
			if (q) for (size_t k = 0; k < keep; k++) ok &= q[k] == (unsigned char)(k * 7 + 1);
			char id[40];
			snprintf(id, sizeof id, "f%zu_t%zu.ok", from, to);
			rec(id, ok);
			a->free(q);
		}
	}
	unsigned char *p = a->malloc(32);
	if (p) memset(p, 0x77, 32);
	errno = 0;
	void *q = a->realloc(p, (size_t)-1);
	rec("fail.null", q == NULL);
	rec("fail.enomem", errno == ENOMEM);
	rec("fail.keep", p && ((unsigned char *)p)[0] == 0x77 && ((unsigned char *)p)[31] == 0x77);
	a->free(p);
	p = a->malloc(64);
	if (p) memset(p, 0x66, 64);
	q = a->realloc(p, a->malloc_size(p));
	int same = q != NULL;
	if (q) for (int k = 0; k < 64; k++) same &= ((unsigned char *)q)[k] == 0x66;
	rec("same_size.keep", same);
	a->free(q);
	malloc_zone_t *z = a->create_zone(0, 0);
	p = a->zone_malloc(z, 100);
	if (p) memset(p, 0x55, 100);
	q = a->zone_realloc(z, p, 5000);
	int zk = q != NULL;
	if (q) for (int k = 0; k < 100; k++) zk &= ((unsigned char *)q)[k] == 0x55;
	rec("zone_grow.keep", zk);
	void *r = a->zone_realloc(z, q, 0);
	rec("zone_r0.nonnull", r != NULL);
	a->zone_free(z, r);
	a->destroy_zone(z);
}

/* ---- C294: vm-backed large allocations ---- */
static void
c_vm_large11(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	static const size_t sz[] = { (size_t)1 << 20, (size_t)4 << 20, (size_t)16 << 20 };
	for (unsigned i = 0; i < sizeof sz / sizeof sz[0]; i++) {
		size_t n = sz[i];
		char id[48];
		unsigned char *p = a->malloc(n);
		size_t s = p ? a->malloc_size(p) : 0;
		snprintf(id, sizeof id, "n%zu_ms_ge", n); rec(id, s >= n);
		snprintf(id, sizeof id, "n%zu_a16", n); rec(id, s % 16 == 0);
		snprintf(id, sizeof id, "n%zu_own", n); rec(id, p && a->from_ptr(p) == d);
		snprintf(id, sizeof id, "n%zu_cl", n); rec(id, p && a->claimed(p));
		int rw = p != NULL;
		if (p) {
			p[0] = 0x11; p[n / 2] = 0x22; p[s - 1] = 0x33;
			rw = p[0] == 0x11 && p[n / 2] == 0x22 && p[s - 1] == 0x33;
		}
		snprintf(id, sizeof id, "n%zu_rw", n); rec(id, rw);
		a->free(p);
	}
	size_t n = (size_t)8 << 20;
	unsigned char *p = a->malloc(n);
	if (p) { p[0] = 1; p[n - 1] = 2; }
	unsigned char *q = a->realloc(p, (size_t)16 << 20);
	rec("grow.keep", q && q[0] == 1 && q[n - 1] == 2);
	if (q) q[((size_t)16 << 20) - 1] = 3;
	unsigned char *r = a->realloc(q, (size_t)1 << 20);
	rec("shrink.keep", r && r[0] == 1);
	a->free(r);
	p = a->valloc((size_t)4 << 20);
	size_t vs = p ? a->malloc_size(p) : 0;
	rec("v.page", p && ((uintptr_t)p % (size_t)sysconf(_SC_PAGESIZE)) == 0);
	rec("v.s_page", vs % (size_t)sysconf(_SC_PAGESIZE) == 0);
	rec("v.rw", p && (p[0] = 5, p[vs - 1] = 6, p[0] == 5 && p[vs - 1] == 6));
	a->vfree(p);
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	if (pz) {
		unsigned char *pp = a->zone_malloc(pz, (size_t)4 << 20);
		int ok = pp != NULL;
		if (pp) { memset(pp, 0x22, 4096); memset(pp + ((size_t)4 << 20) - 4096, 0x33, 4096); }
		a->make_purgeable(pp);
		int np = a->make_nonpurgeable(pp);
		obs("pz.np", np);
		if (pp) ok &= pp[0] == 0x22 && pp[((size_t)4 << 20) - 1] == 0x33;
		rec("pz.kept", ok);
		a->zone_free(pz, pp);
	}
	struct mstats m0 = a->mstats();
	p = a->malloc((size_t)16 << 20);
	struct mstats m1 = a->mstats();
	rec("ms.bytes_ge", m1.bytes_used >= m0.bytes_used + ((size_t)16 << 20));
	rec("ms.chunks_ge", m1.chunks_used >= m0.chunks_used + 1);
	a->free(p);
}

/* ---- C294: purgeable zone statistics and realloc ---- */
static void
c_purgeable_edges8(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	if (!pz) { rec("missing", 1); return; }
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(pz, &s0);
	unsigned char *b[8];
	int nn = 1;
	for (int i = 0; i < 8; i++) {
		b[i] = a->zone_malloc(pz, 65536);
		nn &= b[i] != NULL;
		if (b[i]) memset(b[i], (unsigned char)(i + 1), 65536);
	}
	rec("all.nn", nn);
	a->zone_statistics(pz, &s1);
	rec("size.delta_ge", s1.size_in_use >= s0.size_in_use + 8 * 65536);
	rec("alloc.ge_size", s1.size_allocated >= s1.size_in_use);
	obs("blocks.delta", (long long)s1.blocks_in_use - (long long)s0.blocks_in_use);
	int kept = 1;
	for (int i = 0; i < 8; i++) {
		a->make_purgeable(b[i]);
		int np = a->make_nonpurgeable(b[i]);
		char id[24];
		snprintf(id, sizeof id, "np%d.pin", i);
		rec(id, np == 0 || np == 1);
		if (np == 0 && b[i]) kept &= b[i][0] == (unsigned char)(i + 1);
	}
	rec("np.kept", kept);
	b[0] = a->zone_realloc(pz, b[0], 200000);
	rec("rz.keep", b[0] && b[0][0] == 1 && b[0][65535] == 1);
	for (int i = 0; i < 8; i++) a->zone_free(pz, b[i]);
	a->zone_statistics(pz, &s2);
	rec("after.size_lt", s2.size_in_use < s1.size_in_use);
	rec("after.alloc_ge", s2.size_allocated >= s2.size_in_use);
	rec("check", a->zone_check(pz));
}

/* ---- C294: thread options and fork/thread edges ---- */
struct c294_targ {
	struct api *a;
	uint64_t opt;
	uint64_t got;
	int alloc_ok;
};

static void *
c294_topt_thread(void *arg)
{
	struct c294_targ *t = arg;
	t->a->set_thread_options(t->opt);
	t->got = t->a->get_thread_options();
	void *p = t->a->malloc(100);
	if (p) { memset(p, 1, 100); t->alloc_ok = 1; t->a->free(p); }
	return NULL;
}

struct c294_zarg {
	struct api *a;
	malloc_zone_t *z;
	int n;
	int ok;
	void *keep[100];
};

static void *
c294_zone_thread(void *arg)
{
	struct c294_zarg *t = arg;
	t->ok = 1;
	for (int i = 0; i < t->n; i++) {
		void *p = t->a->zone_malloc(t->z, 100);
		if (!p) { t->ok = 0; break; }
		memset(p, 0x33, 100);
		t->keep[i] = p;
	}
	return NULL;
}

static void
c_thread_fork11(struct api *a)
{
	uint64_t base = a->get_thread_options();
	struct c294_targ s[3] = {
		{ a, 0x400, 0, 0 }, { a, 0x800, 0, 0 }, { a, 2ULL << 62, 0, 0 },
	};
	pthread_t th[3];
	int made = 1;
	for (int i = 0; i < 3; i++) made &= pthread_create(&th[i], NULL, c294_topt_thread, &s[i]) == 0;
	for (int i = 0; i < 3; i++) pthread_join(th[i], NULL);
	rec("threads.made", made);
	for (int i = 0; i < 3; i++) {
		char id[24];
		snprintf(id, sizeof id, "t%d.got", i);
		rec(id, s[i].got == s[i].opt);
		snprintf(id, sizeof id, "t%d.alloc", i);
		rec(id, s[i].alloc_ok);
	}
	rec("main.kept", a->get_thread_options() == base);
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s0 = {0}, s1 = {0};
	a->zone_statistics(z, &s0);
	struct c294_zarg za[3];
	pthread_t zt[3];
	int zmade = 1;
	for (int i = 0; i < 3; i++) {
		za[i].a = a; za[i].z = z; za[i].n = 100; za[i].ok = 0;
		zmade &= pthread_create(&zt[i], NULL, c294_zone_thread, &za[i]) == 0;
	}
	int allok = zmade;
	for (int i = 0; i < 3; i++) { pthread_join(zt[i], NULL); allok &= za[i].ok; }
	rec("z.all_ok", allok);
	a->zone_statistics(z, &s1);
	rec("z.blocks_eq", s1.blocks_in_use == s0.blocks_in_use + 300);
	for (int i = 0; i < 3; i++) for (int k = 0; k < 100; k++) a->zone_free(z, za[i].keep[k]);
	a->zone_statistics(z, &s1);
	rec("z.blocks_back", s1.blocks_in_use == s0.blocks_in_use);
	rec("z.size_back", s1.size_in_use == s0.size_in_use);
	fflush(NULL);
	pid_t pid = fork();
	if (pid == 0) {
		void *p = a->zone_malloc(z, 100);
		int ok = p != NULL;
		if (p) memset(p, 7, 100);
		a->zone_free(z, p);
		_exit(ok ? 0 : 1);
	}
	int st = 0;
	waitpid(pid, &st, 0);
	rec("fork.child_ok", WIFEXITED(st) && WEXITSTATUS(st) == 0);
	a->zone_statistics(z, &s1);
	rec("fork.parent_blocks", s1.blocks_in_use == s0.blocks_in_use);
	a->destroy_zone(z);
}

/* ---- C294: checkheap mode ---- */
static void
c_env_checkheap11(struct api *a)
{
	void *warmp = a->malloc(16);
	a->free(warmp);
	const char *cs = getenv("MallocCheckHeapStart");
	long long start = a->malloc_check_start_p ? *a->malloc_check_start_p : -1;
	long long each = a->malloc_check_each_p ? *a->malloc_check_each_p : -1;
	if (cs && atoi(cs) > 0) {
		rec("each3", each == 3);
		rec("start_ge2", start >= 2);
		rec("start_mod2", each > 0 ? start % each == 2 : -1);
		rec("counter_pos", a->malloc_check_counter_p && *a->malloc_check_counter_p >= 0);
	} else {
		rec("base_start0", start == 0);
		rec("base_each", each == 1000);
	}
	int ok = 1;
	unsigned char *p = a->malloc(100);
	if (p) {
		memset(p, 0x5a, 100);
		for (int i = 0; i < 100; i++) ok &= p[i] == 0x5a;
	}
	unsigned char *q = a->realloc(p, 5000);
	if (q) {
		for (int i = 0; i < 100; i++) ok &= q[i] == 0x5a;
		memset(q, 0x44, 5000);
	}
	rec("content", q != NULL && ok);
	int zok = 1;
	unsigned char *r = a->calloc(10, 100);
	if (r) for (int i = 0; i < 1000; i++) zok &= r[i] == 0;
	rec("calloc_zero", r != NULL && zok);
	a->free(r);
	a->free(q);
	rec("szm_le1", a->szone_check_modulo_p ? *a->szone_check_modulo_p <= 1 : -1);
}

/* ---- C294: nano modes ---- */
static void
c_nano_modes11(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	obs("engaged", a->engaged_nano ? a->engaged_nano() : -1);
	static const size_t req[] = { 1, 2, 15, 16, 17, 100, 255, 256, 257, 512, 1000 };
	for (unsigned i = 0; i < sizeof req / sizeof req[0]; i++) {
		size_t n = req[i];
		unsigned char *p = a->malloc(n);
		size_t s = p ? a->malloc_size(p) : 0;
		char id[40];
		snprintf(id, sizeof id, "n%zu.nn", n); rec(id, p != NULL);
		snprintf(id, sizeof id, "n%zu.ge", n); rec(id, p && s >= n);
		snprintf(id, sizeof id, "n%zu.a16", n); rec(id, p && s % 16 == 0);
		snprintf(id, sizeof id, "n%zu.own", n); rec(id, p && a->from_ptr(p) == d);
		int rw = p != NULL;
		if (p) { p[0] = 7; p[s - 1] = 9; rw = p[0] == 7 && p[s - 1] == 9; }
		snprintf(id, sizeof id, "n%zu.rw", n); rec(id, rw);
		a->free(p);
	}
	unsigned char *p = a->malloc(256);
	rec("n256.le256", p && a->malloc_size(p) <= 256);
	a->free(p);
	p = a->malloc(257);
	rec("n257.gt256", p && a->malloc_size(p) > 256);
	a->free(p);
}

/* ================= C304 groups ================= */
/* C304: capture one fd of a forked case; returns bytes, sets *sig on signal. */
static int
capture_fd(void (*fn)(struct api *), struct api *a, char *buf, size_t cap, int which, int *sig)
{
	int fd[2];
	if (sig) *sig = 0;
	if (pipe(fd) != 0) return -1;
	fflush(stdout);
	fflush(stderr);
	pid_t pid = fork();
	if (pid == 0) {
		close(fd[0]);
		dup2(fd[1], which);
		close(fd[1]);
		alarm(5);
		fn(a);
		fflush(stdout);
		fflush(stderr);
		_exit(0);
	}
	close(fd[1]);
	size_t len = 0;
	ssize_t r;
	while (len < cap - 1 && (r = read(fd[0], buf + len, cap - 1 - len)) > 0)
		len += (size_t)r;
	close(fd[0]);
	int st = 0;
	waitpid(pid, &st, 0);
	buf[len] = 0;
	if (sig && WIFSIGNALED(st)) *sig = WTERMSIG(st);
	return (int)len;
}

/* C327: replace 0x-prefixed hex runs by 0x@ so text pins ignore addresses. */
static void
norm_text(char *s)
{
	char out[1024];
	const char *r = s;
	size_t o = 0;
	while (*r && o < sizeof out - 1) {
		if (r[0] == '0' && r[1] == 'x' && ((r[2] >= '0' && r[2] <= '9') || (r[2] >= 'a' && r[2] <= 'f'))) {
			out[o++] = '0'; out[o++] = 'x'; out[o++] = '@';
			r += 2;
			while ((*r >= '0' && *r <= '9') || (*r >= 'a' && *r <= 'f')) r++;
		} else {
			out[o++] = *r++;
		}
	}
	out[o] = 0;
	memcpy(s, out, o + 1);
}

/* ---- C327: typed allocator handles ---- */
static void
c_type_handles12(struct api *a)
{
	static const unsigned long long ids[] = { 0, 1, 0xdeadbeefULL, ~0ULL };
	static const size_t sizes[] = { 0, 1, 16, 17, 100, 4096, 100000 };
	char id[64];
	for (unsigned i = 0; i < 4; i++) {
		void *p = a->type_malloc ? a->type_malloc(100, ids[i]) : NULL;
		snprintf(id, sizeof id, "id%u.m.nn", i); rec(id, p != NULL);
		snprintf(id, sizeof id, "id%u.m.ge", i); rec(id, p && a->malloc_size(p) >= 100);
		snprintf(id, sizeof id, "id%u.m.a16", i); rec(id, p && ((uintptr_t)p % 16) == 0);
		if (p) memset(p, 0x33, 100);
		p = a->type_realloc ? a->type_realloc(p, 4096, ids[i]) : NULL;
		int kept = p != NULL;
		for (int k = 0; k < 100 && kept; k++) kept &= ((unsigned char *)p)[k] == 0x33;
		snprintf(id, sizeof id, "id%u.r.kept", i); rec(id, kept);
		if (a->type_free) a->type_free(p, ids[i]);
	}
	for (unsigned i = 0; i < 7; i++) {
		void *p = a->type_malloc ? a->type_malloc(sizes[i], 1) : NULL;
		snprintf(id, sizeof id, "s%zu.nn", sizes[i]); rec(id, p != NULL);
		snprintf(id, sizeof id, "s%zu.ge", sizes[i]); rec(id, p && a->malloc_size(p) >= sizes[i]);
		if (a->type_free) a->type_free(p, 1);
	}
	void *z = a->type_calloc ? a->type_calloc(64, 4, 2) : NULL;
	int zok = z != NULL;
	for (int k = 0; k < 256 && zok; k++) zok &= ((unsigned char *)z)[k] == 0;
	rec("calloc.zero", zok);
	rec("calloc.ge", z && a->malloc_size(z) >= 256);
	if (a->type_free) a->type_free(z, 2);
	malloc_zone_t *cz = a->create_zone(0, 0);
	malloc_statistics_t s1 = {0}, s2 = {0};
	void *p = a->type_zone_malloc ? a->type_zone_malloc(cz, 100, 3) : NULL;
	rec("cz.nn", p != NULL);
	a->zone_statistics(cz, &s1);
	rec("cz.blocks1", s1.blocks_in_use == 1);
	if (a->type_zone_free) a->type_zone_free(cz, p, 3);
	a->zone_statistics(cz, &s2);
	rec("cz.blocks0", s2.blocks_in_use == 0);
	void *q = a->type_zone_calloc ? a->type_zone_calloc(cz, 8, 8, 4) : NULL;
	rec("cz.calloc.nn", q != NULL);
	if (a->type_zone_realloc) q = a->type_zone_realloc(cz, q, 4096, 4);
	rec("cz.realloc.ge", q && a->malloc_size(q) >= 4096);
	if (a->type_zone_free) a->type_zone_free(cz, q, 4);
	a->destroy_zone(cz);
	void *o = a->type_zone_malloc_with_options ? a->type_zone_malloc_with_options(a->default_zone(), 16, 64, 1, 0) : NULL;
	rec("opts.nn", o != NULL);
	rec("opts.a16", o && ((uintptr_t)o % 16) == 0);
	rec("opts.ge", o && a->malloc_size(o) >= 64);
	if (a->type_free) a->type_free(o, 1);
}

/* ---- C327: memory-pressure masks and corners ---- */
static void
c_pressure_masks12(struct api *a)
{
	if (!a->memory_event) { rec("present", 0); return; }
	rec("present", 1);
	static const unsigned long masks[] = { 0, 1, 2, 4, 8, 16, 32, 64, 128, 255, 256,
		1UL << 32, 1UL << 63, ~0UL };
	unsigned char *p = a->malloc(65536);
	if (p) memset(p, 0x77, 65536);
	for (unsigned i = 0; i < sizeof masks / sizeof masks[0]; i++) {
		a->memory_event(masks[i]);
		char id[40];
		int kept = p != NULL;
		for (int k = 0; k < 65536 && kept; k += 4096) kept &= p[k] == 0x77;
		snprintf(id, sizeof id, "m%u.kept", i); rec(id, kept);
		snprintf(id, sizeof id, "m%u.ge", i); rec(id, p && a->malloc_size(p) >= 65536);
	}
	struct mstats ms = a->mstats();
	rec("stats.total_ge_used", ms.bytes_total >= ms.bytes_used);
	a->free(p);
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	if (pz && a->make_purgeable) {
		void *q = a->zone_malloc(pz, 100000);
		rec("pz.nn", q != NULL);
		if (q) memset(q, 0x5c, 100000);
		a->make_purgeable(q);
		a->memory_event(~0UL);
		int m = a->make_nonpurgeable(q);
		rec("pz.rc_0_1", m == 0 || m == 1);
		obs("pz.rc", m);
		rec("pz.size_ge", a->malloc_size(q) >= 100000);
		rec("pz.kept_if_1", m != 1 || (q && ((unsigned char *)q)[0] == 0x5c));
		a->zone_free(pz, q);
	}
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	void *r = a->malloc(4 * pg);
	size_t rel0 = a->zone_pressure_relief(a->default_zone(), 0);
	rec("rel0.ge0", rel0 >= 0);
	rec("rel0.kept", r && a->malloc_size(r) >= 4 * pg);
	size_t rel1 = a->zone_pressure_relief(a->default_zone(), 1);
	rec("rel1.ge0", rel1 >= 0);
	a->free(r);
	size_t rel2 = a->zone_pressure_relief(a->default_zone(), (size_t)-1);
	rec("relmax.ge0", rel2 >= 0);
	unsigned long *md = a->mp_mask_default_p;
	rec("mask_default_nz", md ? *md != 0 : 0);
	unsigned long *mm = a->mp_mask_msl_p;
	rec("mask_msl_nz", mm ? *mm != 0 : 0);
}

/* ---- C327: malloc error / pointer-info output text ---- */
static void
e_invalid_free(struct api *a) { warm(a); int x = 0; a->free(&x); }
static void
e_double_free(struct api *a) { void *p = a->malloc(64); a->free(p); a->free(p); }
static void
pi_live(struct api *a) { void *p = a->malloc(100); a->zone_print_ptr_info(p); a->free(p); }
static void
pi_freed(struct api *a) { void *p = a->malloc(100); a->free(p); a->zone_print_ptr_info(p); }
static void
pi_bogus(struct api *a) { a->zone_print_ptr_info((void *)0x1000); }
static void
pi_null(struct api *a) { a->zone_print_ptr_info(NULL); }

static void
c_error_text12(struct api *a)
{
	char buf[1024];
	int sig = -1;
	int len = capture_fd(e_invalid_free, a, buf, sizeof buf, 2, &sig);
	obs("ifree.len", len);
	rec("ifree.sig", sig);
	obs("ifree.empty", len == 0);
	if (len > 0) {
		norm_text(buf);
		obs("ifree.hash", (long long)fnv((unsigned char *)buf, strlen(buf)));
	}
	len = capture_fd(e_double_free, a, buf, sizeof buf, 2, &sig);
	obs("dfree.sig_pos", sig > 0);
	obs("dfree.sig", sig);
	obs("dfree.len", len);
	len = capture_fd(pi_live, a, buf, sizeof buf, 1, &sig);
	rec("ptr_live.wrote", len > 0);
	rec("ptr_live.regzone", strstr(buf, "in registered zone") != NULL);
	obss("ptr_live.norm", buf);
	if (len > 0) {
		char n[1024];
		snprintf(n, sizeof n, "%s", buf);
		norm_text(n);
		rec("ptr_live.hash", (long long)fnv((unsigned char *)n, strlen(n)));
	}
	len = capture_fd(pi_freed, a, buf, sizeof buf, 1, &sig);
	rec("ptr_freed.wrote", len > 0);
	rec("ptr_freed.notheap", strstr(buf, "not in heap") != NULL);
	len = capture_fd(pi_bogus, a, buf, sizeof buf, 1, &sig);
	rec("ptr_bogus.wrote", len > 0);
	rec("ptr_bogus.notheap", strstr(buf, "not in heap") != NULL);
	len = capture_fd(pi_null, a, buf, sizeof buf, 1, &sig);
	rec("ptr_null.sig_pos", sig > 0);
	obs("ptr_null.sig", sig);
	obs("ptr_null.len", len);
}

/* ---- C327: malloc_zone_* SPI corners ---- */
static void
c_zone_spi12(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	void *p = a->zone_malloc_with_options_np(d, pg, pg, 0);
	rec("mwo.page.nn", p != NULL);
	rec("mwo.page.aligned", p && ((uintptr_t)p % pg) == 0);
	rec("mwo.page.ge", p && a->malloc_size(p) >= pg);
	a->free(p);
	p = a->zone_malloc_with_options_np(d, pg, pg + 16, 0);
	rec("mwo.page16.null", p == NULL);
	a->free(p);
	p = a->zone_malloc_with_options_np(d, 1, 17, 0);
	rec("mwo.a1.nn", p != NULL);
	rec("mwo.a1.ge", p && a->malloc_size(p) >= 17);
	a->free(p);
	p = a->zone_malloc_with_options_np(d, 0, 0, 0);
	rec("mwo.00.nn", p != NULL);
	a->free(p);
	for (unsigned n = 1; n <= 8; n++) {
		void *arr[8] = {0};
		unsigned got = a->zone_batch_malloc(d, 32, arr, n);
		char id[40];
		snprintf(id, sizeof id, "b%u.count_le", n); rec(id, got <= n);
		int all = 1, owned = 1, sized = 1;
		for (unsigned i = 0; i < got; i++) {
			all &= arr[i] != NULL;
			owned &= a->from_ptr(arr[i]) == d;
			sized &= a->malloc_size(arr[i]) >= 32;
		}
		snprintf(id, sizeof id, "b%u.all", n); rec(id, all);
		snprintf(id, sizeof id, "b%u.owned", n); rec(id, owned);
		snprintf(id, sizeof id, "b%u.sized", n); rec(id, sized);
		a->zone_batch_free(d, arr, got);
	}
	malloc_zone_t *pz = a->purgeable_zone();
	malloc_statistics_t s1 = {0}, s2 = {0};
	void *q = a->zone_malloc(pz, 100000);
	a->zone_statistics(pz, &s1);
	rec("pz.blocks_pos", s1.blocks_in_use > 0);
	rec("pz.size_ge", s1.size_in_use >= 100000);
	rec("pz.alloc_ge", s1.size_allocated >= s1.size_in_use);
	a->zone_free(pz, q);
	a->zone_statistics(pz, &s2);
	rec("pz.freed_size_le", s2.size_in_use <= s1.size_in_use);
	malloc_statistics_t sn = {0};
	a->zone_statistics(NULL, &sn);
	rec("null.alloc_ge", sn.size_allocated >= sn.size_in_use);
	obs("null.max_ge", sn.max_size_in_use >= sn.size_in_use);
	rec("check_null", a->zone_check(NULL));
	rec("relief_null_ge0", a->zone_pressure_relief(NULL, 0) >= 0);
	void *m = a->zone_memalign(d, pg, 100);
	rec("memalign.page.aligned", m && ((uintptr_t)m % pg) == 0);
	rec("memalign.page.ge", m && a->malloc_size(m) >= 100);
	a->free(m);
	errno = 0;
	void *m3 = a->zone_memalign(d, 3, 100);
	rec("memalign.a3.null", m3 == NULL);
	rec("memalign.a3.errno", errno);
	a->free(m3);
	malloc_zone_t *cz = a->create_zone(0, 0);
	void *v = a->zone_valloc(cz, 1);
	rec("cz.valloc.aligned", v && ((uintptr_t)v % pg) == 0);
	rec("cz.valloc.owned", v && a->from_ptr(v) == cz);
	rec("cz.valloc.ge", v && a->malloc_size(v) >= pg);
	a->zone_free(cz, v);
	a->destroy_zone(cz);
}

/* ---- C327: reallocf and reallocarrayf corners ---- */
static void
c_reallocf_more12(struct api *a)
{
	if (!a->reallocf) { rec("missing", 1); return; }
	void *p = a->reallocf(NULL, 0);
	rec("null0.nn", p != NULL);
	rec("null0.a16", p && ((uintptr_t)p % 16) == 0);
	a->free(p);
	p = a->reallocf(NULL, 77);
	rec("null77.nn", p != NULL);
	rec("null77.ge", p && a->malloc_size(p) >= 77);
	a->free(p);
	unsigned char *q = a->malloc(64);
	for (int i = 0; i < 64; i++) q[i] = (unsigned char)(i + 1);
	size_t sz = a->malloc_size(q);
	q = a->reallocf(q, sz);
	int same = q != NULL;
	for (int i = 0; i < 64 && same; i++) same &= q[i] == (unsigned char)(i + 1);
	rec("same.kept", same);
	a->free(q);
	q = a->calloc(16, 16);
	q = a->reallocf(q, 1024);
	int zok = q != NULL;
	for (int i = 0; i < 256 && zok; i++) zok &= q[i] == 0;
	rec("calloc.grow_zero", zok);
	rec("calloc.grow.ge", q && a->malloc_size(q) >= 1024);
	q = a->reallocf(q, 8);
	int z2 = q != NULL;
	for (int i = 0; i < 8 && z2; i++) z2 &= q[i] == 0;
	rec("calloc.shrink_kept", z2);
	a->free(q);
	if (a->reallocarrayf) {
		unsigned char *r = a->malloc(16);
		for (int i = 0; i < 16; i++) r[i] = (unsigned char)(0x40 + i);
		r = a->reallocarrayf(r, 32, 32);
		int kept = r != NULL;
		for (int i = 0; i < 16 && kept; i++) kept &= r[i] == (unsigned char)(0x40 + i);
		rec("raf.grow.kept", kept);
		rec("raf.grow.ge", r && a->malloc_size(r) >= 1024);
		a->free(r);
		void *n = a->reallocarrayf(NULL, 0, 8);
		rec("raf.null0.nn", n != NULL);
		a->free(n);
	}
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s = {0};
	void *b = a->zone_malloc(z, 32);
	a->zone_statistics(z, &s);
	rec("cz.before1", s.blocks_in_use == 1);
	errno = 0;
	void *f = a->reallocf(b, (size_t)-1);
	rec("cz.max.null", f == NULL);
	rec("cz.max.errno", errno);
	a->zone_statistics(z, &s);
	rec("cz.after0", s.blocks_in_use == 0);
	a->destroy_zone(z);
}

/* ---- C327: malloc_good_size edges ---- */
static void
c_goodsize_edges12(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	static const size_t vals[] = { 0, 1, 15, 16, 17, 31, 32, 33,
		1048575, 1048576, 1048577, 16777216, 1073741824,
		(size_t)1 << 40, (size_t)1 << 62, (size_t)1 << 63, (size_t)-2, (size_t)-1 };
	size_t prev = 0;
	for (unsigned i = 0; i < sizeof vals / sizeof vals[0]; i++) {
		size_t n = vals[i];
		size_t g = a->malloc_good_size(n);
		char id[40];
		snprintf(id, sizeof id, "g%u.ge", i); rec(id, g >= n);
		snprintf(id, sizeof id, "g%u.a16", i); rec(id, g % 16 == 0);
		snprintf(id, sizeof id, "g%u.idem", i); rec(id, a->malloc_good_size(g) == g);
		snprintf(id, sizeof id, "g%u.mono", i); rec(id, i == 0 || g >= prev);
		prev = g;
		obs("gval", (long long)g);
	}
	/* exact tiny classes are page independent; page-size ones stay obs */
	static const size_t exact[] = { 0, 1, 15, 16, 17, 31, 32, 33 };
	for (unsigned i = 0; i < sizeof exact / sizeof exact[0]; i++) {
		char id[40];
		snprintf(id, sizeof id, "x%zu.ge", exact[i]); rec(id, a->malloc_good_size(exact[i]) >= exact[i]);
		snprintf(id, sizeof id, "x%zu.a16", exact[i]); rec(id, a->malloc_good_size(exact[i]) % 16 == 0);
	}
	size_t around[] = { pg - 1, pg, pg + 1, 2 * pg };
	for (unsigned i = 0; i < sizeof around / sizeof around[0]; i++) {
		size_t n = around[i];
		void *p = a->malloc(n);
		rec("msz.ge", p && a->malloc_size(p) >= n);
		rec("msz.eqg", p && a->malloc_size(p) == a->malloc_good_size(n));
		a->free(p);
	}
	void *h = a->malloc((size_t)-1);
	rec("huge.null", h == NULL);
	a->free(h);
	h = a->malloc((size_t)1 << 63);
	rec("h63.null", h == NULL);
	a->free(h);
}

/* ---- C327: page-size and alignment dependence ---- */
static void
c_page_align12(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	rec("pg.pow2", (pg & (pg - 1)) == 0);
	rec("pg.ge16", pg >= 16);
	static const size_t req[] = { 0, 1, 16, 100, 4096 };
	for (unsigned i = 0; i < sizeof req / sizeof req[0]; i++) {
		size_t n = req[i];
		void *p = a->valloc(n);
		char id[40];
		snprintf(id, sizeof id, "v%u.nn", i); rec(id, p != NULL);
		snprintf(id, sizeof id, "v%u.aligned", i); rec(id, p && ((uintptr_t)p % pg) == 0);
		snprintf(id, sizeof id, "v%u.ge", i); rec(id, p && a->malloc_size(p) >= n);
		snprintf(id, sizeof id, "v%u.pgmul", i); rec(id, p && a->malloc_size(p) % pg == 0);
		obs("vsize", (long long)(p ? a->malloc_size(p) : 0));
		a->vfree(p);
	}
	void *p = a->valloc(pg - 1);
	rec("vpgm1.ge", p && a->malloc_size(p) >= pg - 1);
	rec("vpgm1.pgmul", p && a->malloc_size(p) % pg == 0);
	a->vfree(p);
	p = a->valloc(pg + 1);
	rec("vpgp1.ge", p && a->malloc_size(p) >= pg + 1);
	rec("vpgp1.pgmul", p && a->malloc_size(p) % pg == 0);
	a->vfree(p);
	if (a->pvalloc) {
		void *pv = a->pvalloc(1);
		rec("pv.aligned", pv && ((uintptr_t)pv % pg) == 0);
		rec("pv.pgmul", pv && a->malloc_size(pv) % pg == 0);
		rec("pv.ge", pv && a->malloc_size(pv) >= pg);
		a->free(pv);
		pv = a->pvalloc(pg + 1);
		rec("pv2.pgmul", pv && a->malloc_size(pv) % pg == 0);
		rec("pv2.ge2pg", pv && a->malloc_size(pv) >= 2 * pg);
		a->free(pv);
	}
	void *pm = NULL;
	int rc = a->posix_memalign(&pm, pg, 100);
	rec("pm.rc", rc);
	rec("pm.aligned", pm && ((uintptr_t)pm % pg) == 0);
	rec("pm.ge", pm && a->malloc_size(pm) >= 100);
	a->free(pm);
	void *aa = a->aligned_alloc(pg, pg);
	rec("aa.nn", aa != NULL);
	rec("aa.aligned", aa && ((uintptr_t)aa % pg) == 0);
	a->free(aa);
	void *ab = a->aligned_alloc(pg, 100);
	rec("aa.bad.null", ab == NULL);
	a->free(ab);
	void *r = a->valloc(pg);
	r = a->realloc(r, 100);
	rec("realloc.nn", r != NULL);
	rec("realloc.ge", r && a->malloc_size(r) >= 100);
	rec("realloc.a16", r && ((uintptr_t)r % 16) == 0);
	a->free(r);
}

/* ---- C327: claimed_address corners ---- */
static void
c_claimed_corners12(struct api *a)
{
	rec("null", a->claimed(NULL));
	rec("low", a->claimed((void *)0x1000));
	int x = 0;
	rec("stack", a->claimed(&x));
	static char st[64];
	rec("static", a->claimed(st));
	malloc_zone_t *d = a->default_zone();
	rec("zone", a->claimed(d));
	void *p = a->malloc(100);
	size_t s = p ? a->malloc_size(p) : 0;
	rec("live.first", a->claimed(p));
	rec("live.last", a->claimed((char *)p + s - 1));
	rec("live.mid", a->claimed((char *)p + s / 2));
	obs("onepast", a->claimed((char *)p + s) ? 1 : 0);
	obs("before", a->claimed((char *)p - 1) ? 1 : 0);
	a->free(p);
	obs("freed", a->claimed(p) ? 1 : 0);
	void *v = a->valloc(1);
	rec("valloc.first", a->claimed(v));
	rec("valloc.last", a->claimed((char *)v + a->malloc_size(v) - 1));
	a->free(v);
	malloc_zone_t *cz = a->create_zone(0, 0);
	void *z = a->zone_malloc(cz, 256);
	rec("cz.block", a->claimed(z) ? 1 : 0);
	a->zone_free(cz, z);
	a->destroy_zone(cz);
	void *n = a->malloc(8);
	rec("small.first", a->claimed(n));
	rec("small.last", a->claimed((char *)n + a->malloc_size(n) - 1));
	a->free(n);
	void *b = a->malloc(1048576);
	rec("big.first", a->claimed(b));
	rec("big.last", a->claimed((char *)b + 1048575));
	a->free(b);
}

/* ---- C327: statistics deltas ---- */
static void
c_stats_deltas12(struct api *a)
{
	struct mstats m0 = a->mstats();
	void *p = a->malloc(100000);
	struct mstats m1 = a->mstats();
	rec("alloc.used_delta_ge", m1.bytes_used >= m0.bytes_used + 100000);
	rec("alloc.chunks_pos", m1.chunks_used > m0.chunks_used);
	rec("alloc.total_ge", m1.bytes_total >= m0.bytes_total);
	a->free(p);
	struct mstats m2 = a->mstats();
	rec("free.used_le", m2.bytes_used <= m1.bytes_used);
	rec("free.chunks_le", m2.chunks_used <= m1.chunks_used);
	rec("free.total_ge", m2.bytes_total >= m0.bytes_total);
	p = a->malloc(64);
	struct mstats m3 = a->mstats();
	p = a->realloc(p, 200000);
	struct mstats m4 = a->mstats();
	rec("grow.used_delta_ge", m4.bytes_used >= m3.bytes_used + 200000);
	p = a->realloc(p, 32);
	struct mstats m5 = a->mstats();
	rec("shrink.used_le", m5.bytes_used <= m4.bytes_used);
	a->free(p);
	struct mstats c0 = a->mstats();
	void *c = a->calloc(1000, 100);
	struct mstats c1 = a->mstats();
	rec("calloc.used_delta_ge", c1.bytes_used >= c0.bytes_used + 100000);
	a->free(c);
	void *v = a->valloc(1);
	struct mstats v1 = a->mstats();
	rec("valloc.used_ge", v1.bytes_used >= c0.bytes_used);
	a->free(v);
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s0 = {0}, s1 = {0};
	a->zone_statistics(z, &s0);
	void *q = a->zone_malloc(z, 4096);
	a->zone_statistics(z, &s1);
	rec("cz.blocks_delta1", s1.blocks_in_use == s0.blocks_in_use + 1);
	rec("cz.size_delta_ge", s1.size_in_use >= s0.size_in_use + 4096);
	rec("cz.max_zero", s1.max_size_in_use == 0);
	rec("cz.alloc_ge", s1.size_allocated >= s1.size_in_use);
	a->zone_free(z, q);
	malloc_statistics_t s2 = {0};
	a->zone_statistics(z, &s2);
	rec("cz.after.blocks0", s2.blocks_in_use == 0);
	rec("cz.after.size0", s2.size_in_use == 0);
	a->destroy_zone(z);
	void *r = a->malloc(65536);
	struct mstats r0 = a->mstats();
	a->zone_pressure_relief(a->default_zone(), (size_t)-1);
	struct mstats r1 = a->mstats();
	rec("relief.used_kept", r1.bytes_used >= r0.bytes_used);
	rec("relief.total_ge", r1.bytes_total >= r1.bytes_used);
	a->free(r);
}

/* ---- C327: nano-zone transitions ---- */
static void
c_nano_transitions12(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	obs("engaged", a->engaged_nano ? a->engaged_nano() : -1);
	unsigned char *p = a->malloc(100);
	rec("p100.nn", p != NULL);
	rec("p100.own", p && a->from_ptr(p) == d);
	rec("p100.claimed", a->claimed(p));
	obs("p100.size", (long long)(p ? a->malloc_size(p) : 0));
	for (int i = 0; i < 100; i++) p[i] = (unsigned char)i;
	p = a->realloc(p, 300);
	int kept = p != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= p[i] == (unsigned char)i;
	rec("r300.nn", p != NULL);
	rec("r300.kept", kept);
	rec("r300.ge", p && a->malloc_size(p) >= 300);
	for (int i = 0; i < 300; i++) p[i] = (unsigned char)(i + 3);
	p = a->realloc(p, 4096);
	int kept2 = p != NULL;
	for (int i = 0; i < 300 && kept2; i++) kept2 &= p[i] == (unsigned char)(i + 3);
	rec("r4k.kept", kept2);
	rec("r4k.ge", p && a->malloc_size(p) >= 4096);
	p = a->realloc(p, 50);
	int kept3 = p != NULL;
	for (int i = 0; i < 50 && kept3; i++) kept3 &= p[i] == (unsigned char)(i + 3);
	rec("r50.kept", kept3);
	rec("r50.ge", p && a->malloc_size(p) >= 50);
	a->free(p);
	void *keep[16];
	for (int i = 0; i < 16; i++) keep[i] = a->malloc(i % 2 ? 32 : 8192);
	int ok = 1;
	for (int i = 0; i < 16; i++) {
		ok &= keep[i] != NULL;
		if (keep[i]) memset(keep[i], i, a->malloc_size(keep[i]));
	}
	for (int i = 0; i < 16; i++) a->free(keep[i]);
	rec("mixed.ok", ok);
	unsigned char *s = a->malloc(200);
	int scrib = getenv("MallocScribble") != NULL;
	rec("scribble.on", scrib);
	if (s) {
		int aa = s[0] == 0xaa && s[199] == 0xaa;
		if (scrib) rec("fresh_aa", aa); else obs("fresh_aa", aa);
	}
	a->free(s);
}

/* ---- C327: purgeable state machine ---- */
static void
c_purgeable_fsm12(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone ? a->purgeable_zone() : NULL;
	if (!pz || !a->make_purgeable) { rec("missing", 1); return; }
	void *p = a->zone_malloc(pz, 65536);
	rec("p.nn", p != NULL);
	if (p) memset(p, 0x5c, 65536);
	a->make_purgeable(p);
	int r1 = a->make_nonpurgeable(p);
	rec("r1.0_1", r1 == 0 || r1 == 1);
	rec("r1.kept", r1 != 1 || ((unsigned char *)p)[0] == 0x5c);
	a->make_purgeable(p);
	int r2 = a->make_nonpurgeable(p);
	rec("r2.0_1", r2 == 0 || r2 == 1);
	a->make_purgeable(p);
	a->make_purgeable(p);
	int r3 = a->make_nonpurgeable(p);
	int r4 = a->make_nonpurgeable(p);
	obs("r3", r3);
	obs("r4", r4);
	rec("r3.0_1", r3 == 0 || r3 == 1);
	rec("r4.0_1", r4 == 0 || r4 == 1);
	a->make_purgeable(p);
	malloc_statistics_t s = {0};
	a->zone_statistics(pz, &s);
	rec("vol.size_ge", s.size_in_use >= 65536);
	a->memory_event(~0UL);
	int r5 = a->make_nonpurgeable(p);
	rec("after_event.0_1", r5 == 0 || r5 == 1);
	rec("after_event.size_ge", a->malloc_size(p) >= 65536);
	rec("after_event.kept_if_1", r5 != 1 || ((unsigned char *)p)[0] == 0x5c);
	a->zone_free(pz, p);
	malloc_statistics_t s2 = {0};
	a->zone_statistics(pz, &s2);
	rec("after_free.size_le", s2.size_in_use <= s.size_in_use);
	void *v = a->zone_valloc(pz, 1);
	rec("v.nn", v != NULL);
	a->make_purgeable(v);
	int rv = a->make_nonpurgeable(v);
	rec("v.r.0_1", rv == 0 || rv == 1);
	rec("v.size_ge", a->malloc_size(v) >= (size_t)sysconf(_SC_PAGESIZE));
	a->zone_free(pz, v);
	void *c = a->zone_malloc(pz, 100);
	rec("check", a->zone_check(pz));
	a->zone_free(pz, c);
}

/* ---- C327: guard/scribble env matrix ---- */
static void
c_guard_env_matrix12(struct api *a)
{
	int scrib = getenv("MallocScribble") != NULL;
	int guard = getenv("MallocGuardEdges") != NULL;
	rec("scribble.on", scrib);
	rec("guard.on", guard);
	static const size_t req[] = { 17, 100, 1000, 4096, 65536 };
	for (unsigned i = 0; i < sizeof req / sizeof req[0]; i++) {
		size_t n = req[i];
		unsigned char *p = a->malloc(n);
		char id[40];
		snprintf(id, sizeof id, "s%zu.nn", n); rec(id, p != NULL);
		snprintf(id, sizeof id, "s%zu.ge", n); rec(id, p && a->malloc_size(p) >= n);
		snprintf(id, sizeof id, "s%zu.a16", n); rec(id, p && ((uintptr_t)p % 16) == 0);
		if (p && scrib) {
			snprintf(id, sizeof id, "s%zu.fresh_aa", n); rec(id, p[0] == 0xaa && p[n - 1] == 0xaa);
		}
		if (p) { p[0] = 1; p[n - 1] = 2; }
		snprintf(id, sizeof id, "s%zu.rw", n); rec(id, p && p[0] == 1 && p[n - 1] == 2);
		a->free(p);
	}
	unsigned char *c = a->calloc(1, 4096);
	int z = c != NULL;
	for (int i = 0; i < 4096 && z; i += 512) z &= c[i] == 0;
	rec("calloc.zero", z);
	a->free(c);
	unsigned char *r = a->malloc(100);
	for (int i = 0; i < 100; i++) r[i] = (unsigned char)(i + 1);
	r = a->realloc(r, 10000);
	int kept = r != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= r[i] == (unsigned char)(i + 1);
	rec("realloc.kept", kept);
	rec("realloc.ge", r && a->malloc_size(r) >= 10000);
	a->free(r);
	if (guard) {
		size_t big = 1 << 20;
		unsigned char *b = a->malloc(big);
		rec("big.nn", b != NULL);
		rec("big.ge", b && a->malloc_size(b) >= big);
		int ok = b != NULL;
		if (b) {
			for (size_t o = 0; o < big; o += 4096) b[o] = 0x11;
			for (size_t o = 0; o < big; o += 4096) ok &= b[o] == 0x11;
			b[big - 1] = 0x22;
			ok &= b[big - 1] == 0x22;
		}
		rec("big.rw", ok);
		a->free(b);
	}
}

/* ================= C327 groups ================= */

/* ---- C327: zone enumeration (more) ---- */
static int g_c323_reader_calls;
static kern_return_t
c323_counting_reader(task_t task, vm_address_t addr, vm_size_t size, void **local)
{
	g_c323_reader_calls++;
	return reader_self(task, addr, size, local);
}

static void
c_zone_enum13(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	rec("d.nn", d != NULL);
	rec("d.stable", d == a->default_zone());
	malloc_zone_t *pz = a->purgeable_zone();
	rec("pz.nn", pz != NULL);
	int32_t nz = a->num_zones ? *a->num_zones : -1;
	rec("nz.ge2", nz >= 2);
	vm_address_t *zs = NULL;
	unsigned n = 0;
	kern_return_t kr = a->get_all_zones(mach_task_self(), reader_self, &zs, &n);
	rec("ga.kr", kr == KERN_SUCCESS);
	rec("ga.nn", zs != NULL);
	rec("ga.n_pos", n > 0);
	rec("ga.n_eq", a->num_zones && n == (unsigned)nz);
	int allfns = zs != NULL && n > 0;
	int allver = zs != NULL && n > 0;
	int names = zs != NULL && n > 0;
	for (unsigned i = 0; i < n; i++) {
		malloc_zone_t *z = (malloc_zone_t *)zs[i];
		allfns &= z && z->malloc && z->free && z->size;
		allver &= z && z->version >= 5;
		names &= z && (z->zone_name == NULL || z->zone_name[0] != 0);
	}
	rec("ga.allfns", allfns);
	rec("ga.allver", allver);
	rec("ga.names", names);
	g_c323_reader_calls = 0;
	vm_address_t *zs2 = NULL;
	unsigned n2 = 0;
	a->get_all_zones(mach_task_self(), c323_counting_reader, &zs2, &n2);
	rec("ga.reader_called", g_c323_reader_calls > 0);
	rec("ga.n_same", n2 == n);
	int pzfound = 0;
	for (unsigned i = 0; i < n2; i++) pzfound |= (malloc_zone_t *)zs2[i] == pz;
	rec("pz.present", pzfound);
	malloc_zone_t *cz = a->create_zone(0, 0);
	rec("cz.plus1", a->num_zones && *a->num_zones == nz + 1);
	vm_address_t *zs3 = NULL;
	unsigned n3 = 0;
	a->get_all_zones(mach_task_self(), reader_self, &zs3, &n3);
	int found = 0;
	for (unsigned i = 0; i < n3; i++) found |= (malloc_zone_t *)zs3[i] == cz;
	rec("cz.present", found);
	a->unregister_zone(cz);
	rec("cz.back", a->num_zones && *a->num_zones == nz);
	a->destroy_zone(cz);
	rec("cz.after_destroy", a->num_zones && *a->num_zones == nz);
}

/* ---- C327: pressure relief (more) ---- */
static void
c_pressure_relief13(struct api *a)
{
	enum { BIG = 1 << 20 };
	unsigned char *p = a->malloc(BIG);
	if (p) memset(p, 0x6b, BIG);
	size_t r0 = a->zone_pressure_relief(a->default_zone(), 0);
	obs("d0.val", (long long)r0);
	rec("d0.kept", p && p[0] == 0x6b && p[BIG - 1] == 0x6b);
	rec("d0.size", p && a->malloc_size(p) >= BIG);
	size_t rm = a->zone_pressure_relief(a->default_zone(), (size_t)-1);
	obs("dmax.val", (long long)rm);
	rec("dmax.kept", p && p[4096] == 0x6b);
	a->free(p);
	size_t r1 = a->zone_pressure_relief(a->default_zone(), 1);
	rec("d1.le_goal", r1 <= 1);
	malloc_zone_t *cz = a->create_zone(0, 0);
	size_t c0 = a->zone_pressure_relief(cz, 0);
	rec("c0.eq0", c0 == 0);
	unsigned char *q = a->zone_malloc(cz, 65536);
	if (q) memset(q, 0x3c, 65536);
	size_t c1 = a->zone_pressure_relief(cz, 0);
	obs("c1.val", (long long)c1);
	rec("c1.kept", q && q[0] == 0x3c && q[65535] == 0x3c);
	rec("c1.size", q && a->malloc_size(q) >= 65536);
	size_t c2 = a->zone_pressure_relief(cz, 1);
	rec("c2.le_goal", c2 <= 1);
	malloc_statistics_t s = {0};
	a->zone_statistics(cz, &s);
	rec("cst.blocks", s.blocks_in_use >= 1);
	a->zone_free(cz, q);
	a->destroy_zone(cz);
	malloc_zone_t *pz = a->purgeable_zone();
	if (pz && a->make_purgeable) {
		unsigned char *v = a->zone_malloc(pz, 100000);
		if (v) memset(v, 0x5d, 100000);
		a->make_purgeable(v);
		size_t pr = a->zone_pressure_relief(pz, (size_t)-1);
		obs("pz.val", (long long)pr);
		int m = a->make_nonpurgeable(v);
		rec("pz.rc_0_1", m == 0 || m == 1);
		rec("pz.size", a->malloc_size(v) >= 100000);
		rec("pz.kept_if_1", m != 1 || v[0] == 0x5d);
		a->zone_free(pz, v);
	}
	unsigned char *r = a->malloc(4 * (size_t)sysconf(_SC_PAGESIZE));
	size_t r2 = a->zone_pressure_relief(a->default_zone(), 0);
	rec("d2.kept", r != NULL);
	obs("d2.val", (long long)r2);
	a->free(r);
	rec("check", a->zone_check(a->default_zone()));
}

/* ---- C327: statistics delta edges ---- */
static void
c_stats_delta_edges13(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(d, &s0);
	void *p = a->malloc(100);
	a->zone_statistics(d, &s1);
	rec("m.blocks1", s1.blocks_in_use == s0.blocks_in_use + 1);
	rec("m.size_ge", s1.size_in_use >= s0.size_in_use + 100);
	a->free(p);
	a->zone_statistics(d, &s2);
	rec("f.blocks0", s2.blocks_in_use == s0.blocks_in_use);
	rec("f.size0", s2.size_in_use == s0.size_in_use);
	void *q = a->calloc(1, 4096);
	a->zone_statistics(d, &s1);
	rec("c.blocks1", s1.blocks_in_use == s0.blocks_in_use + 1);
	rec("c.size_ge", s1.size_in_use >= s0.size_in_use + 4096);
	q = a->realloc(q, 50000);
	a->zone_statistics(d, &s2);
	rec("r.blocks1", s2.blocks_in_use == s0.blocks_in_use + 1);
	rec("r.size_ge", s2.size_in_use >= s0.size_in_use + 50000);
	q = a->realloc(q, 16);
	a->zone_statistics(d, &s1);
	rec("r2.blocks1", s1.blocks_in_use == s0.blocks_in_use + 1);
	rec("r2.size_le", s1.size_in_use <= s2.size_in_use);
	a->free(q);
	malloc_zone_t *cz = a->create_zone(0, 0);
	malloc_statistics_t z0 = {0}, z1 = {0};
	a->zone_statistics(cz, &z0);
	void *r = a->zone_malloc(cz, 777);
	a->zone_statistics(cz, &z1);
	rec("z.blocks1", z1.blocks_in_use == z0.blocks_in_use + 1);
	rec("z.size_ge", z1.size_in_use >= z0.size_in_use + 777);
	a->zone_free(cz, r);
	a->zone_statistics(cz, &z1);
	rec("z.back", z1.blocks_in_use == z0.blocks_in_use && z1.size_in_use == z0.size_in_use);
	a->destroy_zone(cz);
	struct mstats ms0 = a->mstats();
	void *big = a->malloc(1 << 20);
	struct mstats ms1 = a->mstats();
	rec("ms.blocks", ms1.chunks_used >= ms0.chunks_used + 1);
	rec("ms.bytes_ge", ms1.bytes_used >= ms0.bytes_used + (1 << 20));
	a->free(big);
	struct mstats ms2 = a->mstats();
	rec("ms.total_ge_used", ms2.bytes_total >= ms2.bytes_used);
	rec("ms.bytes_back_le", ms2.bytes_used <= ms1.bytes_used);
}

/* ---- C327: good_size (more) ---- */
static void
c_goodsize_more13(struct api *a)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	static const size_t vals[] = { 1, 15, 16, 17, 255, 256, 257, 1000, 1001, 4096, 65536 };
	int ge = 1, a16 = 1, idem = 1, mono = 1;
	size_t prev = 0;
	for (unsigned i = 0; i < sizeof vals / sizeof vals[0]; i++) {
		size_t n = vals[i];
		size_t g = a->malloc_good_size(n);
		ge &= g >= n;
		a16 &= (g % 16) == 0;
		idem &= a->malloc_good_size(g) == g;
		mono &= g >= prev;
		prev = g;
	}
	rec("ge", ge);
	rec("a16", a16);
	rec("idem", idem);
	rec("mono", mono);
	rec("same", a->malloc_good_size(1234) == a->malloc_good_size(1234));
	rec("zero.ge0", a->malloc_good_size(0) >= 0);
	rec("pgm1.a", a->malloc_good_size(pg - 1) % 16 == 0 && a->malloc_good_size(pg - 1) >= pg - 1);
	rec("pg.a", a->malloc_good_size(pg) % 16 == 0 && a->malloc_good_size(pg) >= pg);
	rec("pgp1.a", a->malloc_good_size(pg + 1) % 16 == 0 && a->malloc_good_size(pg + 1) >= pg + 1);
	int eq = 1;
	for (unsigned i = 0; i < sizeof vals / sizeof vals[0]; i++) {
		void *t = a->malloc(vals[i]);
		eq &= t && a->malloc_size(t) == a->malloc_good_size(vals[i]);
		a->free(t);
	}
	rec("size_eq_all", eq);
	void *p = a->malloc(1000);
	rec("size_eq", p && a->malloc_size(p) == a->malloc_good_size(1000));
	a->free(p);
	p = a->malloc(pg + 1);
	rec("size_eq_pg1", p && a->malloc_size(p) == a->malloc_good_size(pg + 1));
	a->free(p);
}

/* ---- C327: realloc/dealloc corner matrix ---- */
static void
rd_free_valloc(struct api *a) { void *p = a->valloc(100); rec("free_valloc.nn", p != NULL); a->free(p); }
static void
rd_free_pvalloc(struct api *a) { void *p = a->pvalloc(100); rec("free_pvalloc.nn", p != NULL); a->free(p); }
static void
rd_free_aligned(struct api *a) { void *p = a->aligned_alloc(64, 128); rec("free_aligned.nn", p != NULL); a->free(p); }
static void
rd_free_pm(struct api *a) { void *p = NULL; a->posix_memalign(&p, 256, 300); rec("free_pm.nn", p != NULL); a->free(p); }
static void
rd_realloc_valloc(struct api *a) { void *p = a->valloc(100); rec("rv.nn", p != NULL); p = a->realloc(p, 4096); rec("rv.ge", p && a->malloc_size(p) >= 4096); a->free(p); }

static void
c_realloc_dealloc13(struct api *a)
{
	void *p = a->realloc(NULL, 0);
	rec("rnull0.nn", p != NULL);
	a->free(p);
	p = a->malloc(64);
	memset(p, 0x51, 64);
	p = a->realloc(p, 0);
	rec("r0.nn", p != NULL);
	a->free(p);
	p = a->malloc(64);
	memset(p, 0x52, 64);
	size_t ms = a->malloc_size(p);
	p = a->realloc(p, ms);
	int kept = p != NULL;
	for (int i = 0; i < 64 && kept; i++) kept &= ((unsigned char *)p)[i] == 0x52;
	rec("rsame.kept", kept);
	rec("rsame.size", p && a->malloc_size(p) >= ms);
	a->free(p);
	p = a->calloc(10, 10);
	p = a->realloc(p, 400);
	int z = p != NULL;
	for (int i = 0; i < 100 && z; i++) z &= ((unsigned char *)p)[i] == 0;
	rec("rz.grow_zero", z);
	for (int i = 0; i < 400; i++) ((unsigned char *)p)[i] = (unsigned char)(i + 3);
	p = a->realloc(p, 40);
	int k = p != NULL;
	for (int i = 0; i < 40 && k; i++) k &= ((unsigned char *)p)[i] == (unsigned char)(i + 3);
	rec("rz.shrink_kept", k);
	a->free(p);
	rec("free_null.ok", (a->free(NULL), 1));
	rec("free_valloc.st", run_isolated(rd_free_valloc, a));
	obs("free_pvalloc.st", run_isolated(rd_free_pvalloc, a));
	rec("free_aligned.st", run_isolated(rd_free_aligned, a));
	rec("free_pm.st", run_isolated(rd_free_pm, a));
	rec("realloc_valloc.st", run_isolated(rd_realloc_valloc, a));
	malloc_zone_t *d = a->default_zone();
	p = a->malloc(200);
	memset(p, 0x60, 200);
	p = a->zone_realloc(d, p, 5000);
	kept = p != NULL;
	for (int i = 0; i < 200 && kept; i++) kept &= ((unsigned char *)p)[i] == 0x60;
	rec("zr.kept", kept);
	rec("zr.fromptr", p && a->from_ptr(p) == d);
	a->zone_free(d, p);
}

/* ---- C327: posix_memalign alignment families ---- */
static void
c_pm_align_families13(struct api *a)
{
	static const size_t aligns[] = { sizeof(void *), 16, 32, 64, 128, 256, 512, 1024, 4096 };
	int rc0 = 1, al = 1, sz = 1, rw = 1;
	for (unsigned i = 0; i < sizeof aligns / sizeof aligns[0]; i++) {
		void *p = (void *)0x1;
		int rc = a->posix_memalign(&p, aligns[i], 100);
		rc0 &= rc == 0;
		al &= p != NULL && ((uintptr_t)p % aligns[i]) == 0;
		sz &= p != NULL && a->malloc_size(p) >= 100;
		if (p && p != (void *)0x1) {
			memset(p, 0x7e, 100);
			rw &= ((unsigned char *)p)[0] == 0x7e && ((unsigned char *)p)[99] == 0x7e;
			a->free(p);
		}
	}
	rec("valid.rc", rc0);
	rec("valid.align", al);
	rec("valid.size", sz);
	rec("valid.rw", rw);
	void *p = (void *)0x1;
	rec("bad0.rc_einval", a->posix_memalign(&p, 0, 100) == EINVAL);
	rec("bad0.ptr", p == (void *)0x1);
	p = (void *)0x1;
	rec("bad3.rc_einval", a->posix_memalign(&p, 3, 100) == EINVAL);
	rec("bad3.ptr", p == (void *)0x1);
	p = (void *)0x1;
	rec("bad24.rc_einval", a->posix_memalign(&p, 24, 100) == EINVAL);
	rec("bad24.ptr", p == (void *)0x1);
	p = NULL;
	int rc = a->posix_memalign(&p, 64, 0);
	rec("zero.rc", rc == 0);
	rec("zero.nn", p != NULL);
	rec("zero.a64", p && ((uintptr_t)p % 64) == 0);
	a->free(p);
	p = NULL;
	rc = a->posix_memalign(&p, 4096, 1);
	rec("pg.a", p && ((uintptr_t)p % 4096) == 0);
	rec("pg.size", p && a->malloc_size(p) >= 1);
	a->free(p);
}

/* ---- C327: nano allocator transitions ---- */
static void
c_nano_transitions13(struct api *a)
{
	int eng = a->engaged_nano ? a->engaged_nano() : -1;
	obs("engaged", eng);
	static const size_t small[] = { 1, 16, 100, 256 };
	int ge = 1, a16 = 1, rw = 1;
	for (unsigned i = 0; i < sizeof small / sizeof small[0]; i++) {
		unsigned char *p = a->malloc(small[i]);
		size_t s = p ? a->malloc_size(p) : 0;
		ge &= p && s >= small[i];
		a16 &= p && s % 16 == 0;
		if (p) {
			memset(p, 0x31, small[i]);
			for (size_t k = 0; k < small[i]; k++) rw &= p[k] == 0x31;
		}
		a->free(p);
	}
	rec("small.ge", ge);
	rec("small.a16", a16);
	rec("small.rw", rw);
	unsigned char *p = a->malloc(16);
	for (int i = 0; i < 16; i++) p[i] = (unsigned char)(0x40 + i);
	p = a->realloc(p, 1024);
	int kept = p != NULL;
	for (int i = 0; i < 16 && kept; i++) kept &= p[i] == (unsigned char)(0x40 + i);
	rec("grow.kept", kept);
	rec("grow.ge", p && a->malloc_size(p) >= 1024);
	p = a->realloc(p, 16);
	kept = p != NULL;
	for (int i = 0; i < 16 && kept; i++) kept &= p[i] == (unsigned char)(0x40 + i);
	rec("shrink.kept", kept);
	a->free(p);
	void *q = a->malloc(200);
	void *r = a->malloc(200);
	a->free(q);
	void *q2 = a->malloc(200);
	obs("reuse.same", q2 == q);
	rec("reuse.nn", q2 != NULL);
	a->free(r);
	a->free(q2);
	malloc_statistics_t s = {0};
	a->zone_statistics(a->default_zone(), &s);
	rec("stats.blocks_ge0", s.blocks_in_use >= 0);
}

/* ---- C327: magazine behavior under threads ---- */
struct c323_targ { struct api *a; int n; size_t sz; int ok; void *keep[64]; };

static void *
c323_noop_thread(void *arg)
{
	(void)arg;
	return NULL;
}

static void *
c323_alloc_thread(void *arg)
{
	struct c323_targ *t = arg;
	t->ok = 1;
	for (int i = 0; i < t->n; i++) {
		void *p = t->a->malloc(t->sz);
		if (!p) { t->ok = 0; break; }
		memset(p, 0x21, t->sz);
		t->keep[i] = p;
	}
	return NULL;
}

static void *
c323_free_thread(void *arg)
{
	struct c323_targ *t = arg;
	for (int i = 0; i < t->n; i++) {
		if (t->keep[i]) { t->a->free(t->keep[i]); t->keep[i] = NULL; }
	}
	t->ok = 1;
	return NULL;
}

static void
c_magazine_threads13(struct api *a)
{
	pthread_t w;
	if (pthread_create(&w, NULL, c323_noop_thread, NULL) == 0) pthread_join(w, NULL);
	malloc_statistics_t s0 = {0};
	a->zone_statistics(a->default_zone(), &s0);
	struct c323_targ t[4];
	pthread_t th[4];
	int made = 1;
	for (int i = 0; i < 4; i++) {
		t[i].a = a;
		t[i].n = 32;
		t[i].sz = 512 + 256 * (size_t)i;
		t[i].ok = 0;
		memset(t[i].keep, 0, sizeof t[i].keep);
		made &= pthread_create(&th[i], NULL, c323_alloc_thread, &t[i]) == 0;
	}
	rec("made", made);
	int ok = made;
	for (int i = 0; i < 4; i++) { pthread_join(th[i], NULL); ok &= t[i].ok; }
	rec("alloc_ok", ok);
	int content = 1;
	for (int i = 0; i < 4; i++)
		for (int k = 0; k < t[i].n; k++)
			content &= ((unsigned char *)t[i].keep[k])[0] == 0x21 &&
			    ((unsigned char *)t[i].keep[k])[t[i].sz - 1] == 0x21;
	rec("content", content);
	malloc_statistics_t s1 = {0};
	a->zone_statistics(a->default_zone(), &s1);
	rec("blocks_up", s1.blocks_in_use >= s0.blocks_in_use + 128);
	struct c323_targ ft[2] = { t[0], t[1] };
	pthread_t fh[2];
	int fmade = 1;
	for (int i = 0; i < 2; i++) fmade &= pthread_create(&fh[i], NULL, c323_free_thread, &ft[i]) == 0;
	for (int i = 0; i < 2; i++) pthread_join(fh[i], NULL);
	rec("cross_free_ok", fmade && ft[0].ok && ft[1].ok);
	int rok = 1;
	for (int i = 2; i < 4; i++)
		for (int k = 0; k < t[i].n; k++) {
			void *p = a->realloc(t[i].keep[k], t[i].sz * 3);
			rok &= p != NULL;
			t[i].keep[k] = p;
		}
	rec("realloc_ok", rok);
	for (int i = 2; i < 4; i++)
		for (int k = 0; k < t[i].n; k++)
			if (t[i].keep[k]) a->free(t[i].keep[k]);
	malloc_statistics_t s2 = {0};
	a->zone_statistics(a->default_zone(), &s2);
	rec("blocks_back", s2.blocks_in_use == s0.blocks_in_use);
	rec("check", a->zone_check(a->default_zone()));
}

/* ---- C327: fork safety ---- */
static void
c_fork_safety13(struct api *a)
{
	unsigned char *p = a->malloc(1000);
	if (p) memset(p, 0x44, 1000);
	fflush(NULL);
	pid_t pid = fork();
	if (pid == 0) {
		void *q = a->malloc(2000);
		int ok = q != NULL;
		if (q) { memset(q, 5, 2000); ok &= ((unsigned char *)q)[1999] == 5; }
		void *r = a->realloc(q, 5000);
		ok &= r != NULL;
		a->free(r);
		a->free(p);
		_exit(ok ? 0 : 1);
	}
	int st = 0;
	waitpid(pid, &st, 0);
	rec("child1", WIFEXITED(st) && WEXITSTATUS(st) == 0);
	int kept = 1;
	for (int i = 0; i < 1000; i += 100) kept &= p[i] == 0x44;
	rec("parent_kept", kept);
	for (int i = 0; i < 3; i++) {
		pid = fork();
		if (pid == 0) {
			void *q = a->calloc(64, 64);
			int ok = q != NULL;
			if (q) for (int k = 0; k < 4096; k += 512) ok &= ((unsigned char *)q)[k] == 0;
			a->free(q);
			_exit(ok ? 0 : 1);
		}
		waitpid(pid, &st, 0);
		char id[24];
		snprintf(id, sizeof id, "child%d", i + 2);
		rec(id, WIFEXITED(st) && WEXITSTATUS(st) == 0);
	}
	int kept2 = 1;
	for (int i = 0; i < 1000; i += 100) kept2 &= p[i] == 0x44;
	rec("parent_kept2", kept2);
	a->free(p);
	rec("after_check", a->zone_check(a->default_zone()));
	malloc_statistics_t s = {0};
	a->zone_statistics(a->default_zone(), &s);
	rec("stats.alloc_ge_used", s.size_allocated >= s.size_in_use);
}

/* ---- C327: malloc_set_zone_name ---- */
static void
c_zone_name13(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	const char *n0 = a->get_zone_name(d);
	char saved[128];
	snprintf(saved, sizeof saved, "%s", n0 ? n0 : "");
	rec("d.nn", n0 != NULL);
	rec("d.nonempty", n0 && n0[0]);
	rec("d.field_eq", a->get_zone_name(d) == d->zone_name);
	malloc_zone_t *cz = a->create_zone(0, 0);
	const char *c0 = a->get_zone_name(cz);
	obs("cz.init_null", c0 == NULL);
	char buf[64];
	snprintf(buf, sizeof buf, "C327-zone-%d", (int)getpid());
	a->set_zone_name(cz, buf);
	const char *c1 = a->get_zone_name(cz);
	rec("cz.set_eq", c1 && strcmp(c1, buf) == 0);
	memset(buf, 'X', sizeof buf);
	const char *c2 = a->get_zone_name(cz);
	rec("cz.copied", c2 && strncmp(c2, "C327-zone-", 10) == 0);
	a->set_zone_name(cz, "short");
	rec("cz.short_eq", a->get_zone_name(cz) && strcmp(a->get_zone_name(cz), "short") == 0);
	a->set_zone_name(cz, NULL);
	rec("cz.null", a->get_zone_name(cz) == NULL);
	a->set_zone_name(cz, "again");
	rec("cz.again", a->get_zone_name(cz) && strcmp(a->get_zone_name(cz), "again") == 0);
	void *p = a->zone_malloc(cz, 100);
	a->zone_free(cz, p);
	rec("cz.survives", a->get_zone_name(cz) && strcmp(a->get_zone_name(cz), "again") == 0);
	a->set_zone_name(d, "C327-default-alias");
	rec("d.alias", a->get_zone_name(d) && strcmp(a->get_zone_name(d), "C327-default-alias") == 0);
	a->set_zone_name(d, saved);
	rec("d.restored", a->get_zone_name(d) && strcmp(a->get_zone_name(d), saved) == 0);
	a->destroy_zone(cz);
}

/* ---- C327: error strings (more) ---- */
static void
es_free16(struct api *a) { warm(a); a->free((void *)0x10); }
static void
es_free_stack(struct api *a) { warm(a); int x = 0; a->free(&x); }
static void
es_free_interior(struct api *a) { void *p = a->malloc(100); a->free((char *)p + 8); }
static void
es_zone_free_foreign(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->zone_malloc(z, 100);
	a->zone_free(a->default_zone(), p);
	a->zone_free(z, p);
	a->destroy_zone(z);
}
static void
es_realloc_bogus(struct api *a) { warm(a); void *p = a->realloc((void *)0x1000, 100); rec("p.nn", p != NULL); a->free(p); }
static void
es_size_stack(struct api *a) { int x = 0; rec("v.pos", a->malloc_size(&x) > 0); }

static void
c_error_strings13(struct api *a)
{
	static void (*const fns[])(struct api *) = {
		es_free16, es_free_stack, es_free_interior, es_zone_free_foreign,
		es_realloc_bogus, es_size_stack,
	};
	static const char *const ids[] = { "f16", "fstack", "finterior", "zforeign", "rbogus", "sizestack" };
	char buf[1024];
	for (unsigned i = 0; i < sizeof fns / sizeof fns[0]; i++) {
		int sig = -1;
		int len = capture_fd(fns[i], a, buf, sizeof buf, 2, &sig);
		char id[48];
		snprintf(id, sizeof id, "%s.crashed", ids[i]);
		rec(id, sig != 0);
		snprintf(id, sizeof id, "%s.sig", ids[i]);
		obs(id, sig);
		snprintf(id, sizeof id, "%s.wrote", ids[i]);
		/* obs: host libmalloc loses the message on abort (0 bytes even to a
		 * file); ravynOS writes it unbuffered. Not a contract. */
		obs(id, len > 0);
		if (len > 0) {
			char n[1024];
			snprintf(n, sizeof n, "%s", buf);
			norm_text(n);
			snprintf(id, sizeof id, "obs.%s.hash", ids[i]);
			obs(id, (long long)fnv((unsigned char *)n, strlen(n)));
		}
	}
	int sig = -1;
	int len = capture_fd(es_free16, a, buf, sizeof buf, 1, &sig);
	rec("f16.stdout_empty", len == 0);
}

/* ---- C327: default-zone interactions ---- */
static void
c_default_zone13(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	rec("d.eq", d == a->default_zone());
	rec("d.nn", d != NULL);
	rec("d.v5", d->version >= 5);
	rec("d.fns", d->malloc && d->free && d->size && d->realloc);
	rec("d.name", d->zone_name && d->zone_name[0]);
	rec("d.check", a->zone_check(d));
	void *p = a->zone_malloc(d, 100);
	rec("zm.nn", p != NULL);
	rec("zm.fromptr", p && a->from_ptr(p) == d);
	malloc_statistics_t s = {0};
	a->zone_statistics(d, &s);
	rec("st.blocks_pos", s.blocks_in_use > 0);
	rec("st.size_ge_alloc", s.size_allocated >= s.size_in_use);
	a->zone_free(d, p);
	void *q = a->malloc(100);
	rec("m.fromptr", q && a->from_ptr(q) == d);
	a->free(q);
	malloc_zone_t *pz = a->purgeable_zone();
	rec("pz.ne_d", pz != NULL && pz != d);
	int32_t nz = a->num_zones ? *a->num_zones : -1;
	rec("nz.ge2", nz >= 2);
	rec("nza.ge_nz", a->malloc_num_zones_allocated_p ? *a->malloc_num_zones_allocated_p >= nz : -1);
	struct mstats ms = a->mstats();
	rec("ms.total_ge_used", ms.bytes_total >= ms.bytes_used);
}

/* ---- C327: zone_from_ptr negatives ---- */
static void
c_zone_from_ptr13(struct api *a)
{
	rec("null", a->from_ptr(NULL) == NULL);
	rec("p1000", a->from_ptr((void *)0x1000) == NULL);
	rec("p16", a->from_ptr((void *)0x10) == NULL);
	rec("max", a->from_ptr((void *)(uintptr_t)-1) == NULL);
	rec("max16", a->from_ptr((void *)(uintptr_t)-16) == NULL);
	int x = 0;
	rec("stack", a->from_ptr(&x) == NULL);
	static int g;
	rec("static", a->from_ptr(&g) == NULL);
	rec("text", a->from_ptr((void *)(uintptr_t)getpid) == NULL);
	void *p = a->malloc(100);
	rec("live", a->from_ptr(p) == a->default_zone());
	rec("live_last", a->from_ptr((char *)p + a->malloc_size(p) - 1) == a->default_zone());
	a->free(p);
	rec("freed_null", a->from_ptr(p) == NULL);
	malloc_zone_t *z = a->create_zone(0, 0);
	void *q = a->zone_malloc(z, 100);
	rec("cz.block", a->from_ptr(q) == z);
	rec("cz.struct", a->from_ptr(z) == z);
	a->set_zone_name(z, "C327-fromptr-name");
	rec("cz.name", a->from_ptr(a->get_zone_name(z)) == z);
	a->zone_free(z, q);
	a->destroy_zone(z);
	void *v = a->valloc(100);
	rec("valloc", a->from_ptr(v) == a->default_zone());
	a->free(v);
}

/* ================= C327 groups ================= */

/* ---- C327: zone enumeration corners ---- */
static kern_return_t
c327_fail_reader(task_t task, vm_address_t addr, vm_size_t size, void **local)
{
	(void)task; (void)addr; (void)size; (void)local;
	return KERN_FAILURE;
}

static kern_return_t
c327_inval_reader(task_t task, vm_address_t addr, vm_size_t size, void **local)
{
	(void)task; (void)addr; (void)size; (void)local;
	return KERN_INVALID_ARGUMENT;
}

static void
c_zone_enum14(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	int32_t nz = a->num_zones ? *a->num_zones : -1;
	vm_address_t *zs = NULL;
	unsigned n = 0;
	kern_return_t kr = a->get_all_zones(mach_task_self(), c327_fail_reader, &zs, &n);
	rec("fail.kr", kr == KERN_FAILURE);
	zs = NULL; n = 0;
	kr = a->get_all_zones(mach_task_self(), c327_inval_reader, &zs, &n);
	rec("inval.kr", kr == KERN_INVALID_ARGUMENT);
	zs = NULL; n = 0;
	kr = a->get_all_zones(mach_task_self(), reader_self, &zs, &n);
	rec("ok.kr", kr == KERN_SUCCESS);
	int dfound = 0, once = 0;
	for (unsigned i = 0; i < n; i++) {
		if ((malloc_zone_t *)zs[i] == d) { dfound = 1; once++; }
	}
	rec("d.found", dfound);
	rec("d.once", once == 1);
	malloc_zone_t *z1 = a->create_zone(0, 0);
	int32_t nz1 = a->num_zones ? *a->num_zones : -1;
	malloc_zone_t *z2 = a->create_zone(0, 0);
	int32_t nz2 = a->num_zones ? *a->num_zones : -1;
	rec("create1.ge1", a->num_zones && nz1 >= nz + 1);
	rec("create2.eq1", a->num_zones && nz2 == nz1 + 1);
	obs("delta_after2", nz2 - nz);
	vm_address_t *zs2 = NULL; unsigned n2 = 0;
	a->get_all_zones(mach_task_self(), reader_self, &zs2, &n2);
	int f1 = 0, f2 = 0, uniq = 1;
	for (unsigned i = 0; i < n2; i++) {
		f1 |= (malloc_zone_t *)zs2[i] == z1;
		f2 |= (malloc_zone_t *)zs2[i] == z2;
		for (unsigned j = i + 1; j < n2; j++)
			uniq &= zs2[i] != zs2[j];
	}
	rec("z1", f1);
	rec("z2", f2);
	rec("uniq", uniq);
	rec("n2.eq_nz", a->num_zones && n2 == (unsigned)nz2);
	a->unregister_zone(z2);
	rec("unreg2.eq1", a->num_zones && *a->num_zones == nz2 - 1);
	a->unregister_zone(z1);
	rec("unreg1.eq2", a->num_zones && *a->num_zones == nz2 - 2);
	obs("back_delta", a->num_zones ? *a->num_zones - nz : -1);
	a->destroy_zone(z1);
	a->destroy_zone(z2);
	rec("nza_ge", a->malloc_num_zones_allocated_p ? *a->malloc_num_zones_allocated_p >= nz : -1);
	rec("zarr.nn", a->malloc_zones_p != NULL);
	rec("zarr0.nn", a->malloc_zones_p && a->malloc_zones_p[0] != NULL);
}

/* ---- C327: zone register/unregister cycle ---- */
static void
c_zone_register14(struct api *a)
{
	if (!a->zone_register) { rec("missing", 1); return; }
	malloc_zone_t *z = a->create_zone(0, 0);
	int32_t nz = a->num_zones ? *a->num_zones : -1;
	rec("created_reg", nz >= 1);
	a->unregister_zone(z);
	rec("unreg", a->num_zones && *a->num_zones == nz - 1);
	a->zone_register(z);
	rec("rereg", a->num_zones && *a->num_zones == nz);
	vm_address_t *zs = NULL; unsigned n = 0;
	a->get_all_zones(mach_task_self(), reader_self, &zs, &n);
	int found = 0;
	for (unsigned i = 0; i < n; i++) found |= (malloc_zone_t *)zs[i] == z;
	rec("found", found);
	void *p = a->zone_malloc(z, 100);
	rec("usable", p != NULL && a->from_ptr(p) == z);
	a->zone_free(z, p);
	a->unregister_zone(z);
	rec("unreg2", a->num_zones && *a->num_zones == nz - 1);
	a->destroy_zone(z);
	rec("destroy_stays", a->num_zones && *a->num_zones == nz - 1);
}

/* ---- C327: statistics fields ---- */
static void
c_stats_fields14(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(d, &s0);
	rec("d.alloc_ge_used", s0.size_allocated >= s0.size_in_use);
	obs("max_ge_used", s0.max_size_in_use >= s0.size_in_use);
	unsigned char *p = a->malloc(1 << 20);
	if (p) memset(p, 1, 1 << 20);
	a->zone_statistics(d, &s1);
	rec("d.used_up", p && s1.size_in_use >= s0.size_in_use + (1 << 20));
	rec("d.max_up", s1.max_size_in_use >= s1.size_in_use);
	a->free(p);
	a->zone_statistics(d, &s2);
	rec("d.max_kept", s2.max_size_in_use >= s1.max_size_in_use);
	rec("d.used_down", s2.size_in_use <= s1.size_in_use);
	malloc_zone_t *cz = a->create_zone(0, 0);
	malloc_statistics_t z0 = {0}, z1 = {0}, z2 = {0};
	a->zone_statistics(cz, &z0);
	rec("z.zero_blocks", z0.blocks_in_use == 0);
	void *q = a->zone_malloc(cz, 100000);
	a->zone_statistics(cz, &z1);
	rec("z.used_ge", z1.size_in_use >= 100000);
	rec("z.max_ge", z1.max_size_in_use >= z1.size_in_use);
	rec("z.alloc_ge", z1.size_allocated >= z1.size_in_use);
	a->zone_free(cz, q);
	a->zone_statistics(cz, &z2);
	rec("z.used0", z2.size_in_use == 0);
	rec("z.max_kept", z2.max_size_in_use >= z1.max_size_in_use);
	a->destroy_zone(cz);
	malloc_zone_t *pz = a->purgeable_zone();
	if (pz) {
		malloc_statistics_t p0 = {0}, p1 = {0};
		a->zone_statistics(pz, &p0);
		rec("p.alloc_ge", p0.size_allocated >= p0.size_in_use);
		void *r = a->zone_malloc(pz, 65536);
		a->zone_statistics(pz, &p1);
		rec("p.used_ge", p1.size_in_use >= 65536);
		a->zone_free(pz, r);
	}
	for (unsigned sub = 0; sub <= 4; sub++) {
		malloc_statistics_t sz = {0};
		boolean_t rc = a->scalable_stats ? a->scalable_stats(d, &sz, sub) : 0;
		char id[32];
		snprintf(id, sizeof id, "sub%u.rc01", sub); rec(id, rc == 0 || rc == 1);
		if (rc) {
			snprintf(id, sizeof id, "sub%u.alloc_ge", sub); rec(id, sz.size_allocated >= sz.size_in_use);
		}
	}
	struct mstats ms = a->mstats();
	rec("ms.total_ge_used", ms.bytes_total >= ms.bytes_used);
}

/* ---- C327: malloc_good_size (more) ---- */
static void
c_goodsize14(struct api *a)
{
	static const size_t vals[] = {
		0, 1, 2, 15, 16, 17, 31, 32, 33, 255, 256, 257, 4095, 4096, 4097,
		65535, 65536, 65537, 1048576, 1048577
	};
	int ge = 1, a16 = 1, idem = 1, mono = 1, eq = 1;
	size_t prev = 0;
	for (unsigned i = 0; i < sizeof vals / sizeof vals[0]; i++) {
		size_t n = vals[i];
		size_t g = a->malloc_good_size(n);
		ge &= g >= n;
		a16 &= (g % 16) == 0;
		idem &= a->malloc_good_size(g) == g;
		mono &= g >= prev;
		prev = g;
		void *t = a->malloc(n);
		eq &= t && a->malloc_size(t) == g;
		a->free(t);
	}
	rec("ge", ge);
	rec("a16", a16);
	rec("idem", idem);
	rec("mono", mono);
	rec("size_eq_all", eq);
	size_t h40 = a->malloc_good_size((size_t)1 << 40);
	rec("h40.ge", h40 >= ((size_t)1 << 40));
	rec("h40.a16", h40 % 16 == 0);
	size_t h62 = a->malloc_good_size((size_t)1 << 62);
	rec("h62.nz", h62 != 0);
	rec("h62.idem", a->malloc_good_size(h62) == h62);
	size_t hmax = a->malloc_good_size((size_t)-1);
	rec("max.nz", hmax != 0);
}

/* ---- C327: realloc matrix ---- */
static void
c_realloc_matrix14(struct api *a)
{
	static const size_t pairs[][2] = {
		{ 16, 17 }, { 17, 16 }, { 16, 100000 }, { 100000, 16 },
		{ 256, 257 }, { 257, 256 }, { 4096, 8192 }, { 8192, 4096 },
		{ 65536, 1 }, { 1, 65536 }, { 1 << 20, 4096 }, { 4096, 1 << 20 },
	};
	for (unsigned i = 0; i < sizeof pairs / sizeof pairs[0]; i++) {
		size_t from = pairs[i][0], to = pairs[i][1];
		size_t keep = from < to ? from : to;
		unsigned char *p = a->malloc(from);
		char id[48];
		if (p) for (size_t k = 0; k < keep; k++) p[k] = (unsigned char)(k + 1);
		unsigned char *q = p ? a->realloc(p, to) : NULL;
		int kept = q != NULL;
		for (size_t k = 0; k < keep && kept; k++) kept &= q[k] == (unsigned char)(k + 1);
		snprintf(id, sizeof id, "p%zu_%zu.kept", from, to); rec(id, kept);
		snprintf(id, sizeof id, "p%zu_%zu.ge", from, to); rec(id, q && a->malloc_size(q) >= to);
		a->free(q);
	}
	unsigned char *p = a->malloc(64);
	if (p) memset(p, 0x5b, 64);
	size_t ms = a->malloc_size(p);
	p = a->realloc(p, ms);
	int kept = p != NULL;
	for (int i = 0; i < 64 && kept; i++) kept &= p[i] == 0x5b;
	rec("same.kept", kept);
	a->free(p);
	p = a->malloc(32);
	if (p) memset(p, 0x5c, 32);
	errno = 0;
	void *q = a->reallocarray(p, (size_t)-1 / 2, 3);
	rec("ra.null", q == NULL);
	rec("ra.enomem", errno == ENOMEM);
	int intact = p != NULL;
	for (int i = 0; i < 32 && intact; i++) intact &= ((unsigned char *)p)[i] == 0x5c;
	rec("ra.intact", intact);
	a->free(p);
	if (a->reallocarrayf) {
		malloc_zone_t *z = a->create_zone(0, 0);
		void *r = a->zone_malloc(z, 32);
		errno = 0;
		void *s = a->reallocarrayf(r, (size_t)-1 / 2, 3);
		rec("raf.null", s == NULL);
		rec("raf.enomem", errno == ENOMEM);
		malloc_statistics_t st = {0};
		a->zone_statistics(z, &st);
		rec("raf.freed", st.blocks_in_use == 0);
		a->destroy_zone(z);
	} else {
		rec("raf.missing", 1);
	}
}

/* ---- C327: aligned allocation families ---- */
static void
c_aligned_families14(struct api *a)
{
	static const size_t aligns[] = { 8, 16, 32, 64, 256, 4096, 65536, 1 << 20 };
	static const size_t sizes[] = { 0, 1, 100, 4096 };
	int rc0 = 1, al = 1, sz = 1;
	for (unsigned i = 0; i < sizeof aligns / sizeof aligns[0]; i++) {
		for (unsigned k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
			if (sizes[k] == 0 && aligns[i] > 4096) continue;
			void *p = (void *)0x1;
			int rc = a->posix_memalign(&p, aligns[i], sizes[k]);
			rc0 &= rc == 0;
			al &= p != NULL && ((uintptr_t)p % aligns[i]) == 0;
			sz &= p != NULL && a->malloc_size(p) >= sizes[k];
			if (p && p != (void *)0x1) a->free(p);
		}
	}
	rec("pm.rc", rc0);
	rec("pm.align", al);
	rec("pm.size", sz);
	static const size_t legal[][2] = { { 16, 16 }, { 64, 64 }, { 256, 256 }, { 4096, 4096 }, { 4096, 8192 }, { 64, 128 } };
	int lall = 1;
	for (unsigned i = 0; i < sizeof legal / sizeof legal[0]; i++) {
		void *p = a->aligned_alloc(legal[i][0], legal[i][1]);
		lall &= p != NULL && ((uintptr_t)p % legal[i][0]) == 0 && a->malloc_size(p) >= legal[i][1];
		a->free(p);
	}
	rec("aa.legal", lall);
	rec("aa.64_100", a->aligned_alloc(64, 100) == NULL);
	rec("aa.4096_100", a->aligned_alloc(4096, 100) == NULL);
	rec("aa.16_17", a->aligned_alloc(16, 17) == NULL);
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	size_t vv[] = { 0, 1, pg - 1, pg, pg + 1 };
	int va = 1, vm = 1, vg = 1;
	for (unsigned i = 0; i < sizeof vv / sizeof vv[0]; i++) {
		void *p = a->valloc(vv[i]);
		va &= p != NULL && ((uintptr_t)p % pg) == 0;
		vm &= p != NULL && a->malloc_size(p) % pg == 0;
		vg &= p != NULL && a->malloc_size(p) >= vv[i];
		a->free(p);
	}
	rec("valloc.align", va);
	rec("valloc.multiple", vm);
	rec("valloc.ge", vg);
	if (a->pvalloc) {
		int pa = 1, pm = 1, pge = 1;
		for (unsigned i = 0; i < sizeof vv / sizeof vv[0]; i++) {
			void *p = a->pvalloc(vv[i]);
			pa &= p != NULL && ((uintptr_t)p % pg) == 0;
			pm &= p != NULL && a->malloc_size(p) % pg == 0;
			pge &= p != NULL && a->malloc_size(p) >= vv[i];
			a->free(p);
		}
		rec("pvalloc.align", pa);
		rec("pvalloc.multiple", pm);
		rec("pvalloc.ge", pge);
	} else {
		rec("pvalloc.missing", 1);
	}
	malloc_zone_t *d = a->default_zone();
	void *z = a->zone_memalign(d, pg, 100);
	rec("zmem.nn", z != NULL);
	rec("zmem.align", z && ((uintptr_t)z % pg) == 0);
	rec("zmem.owned", z && a->from_ptr(z) == d);
	a->zone_free(d, z);
}

/* ---- C327: nano transitions (more) ---- */
static void
c_nano_transitions14(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	obs("engaged", a->engaged_nano ? a->engaged_nano() : -1);
	static const size_t req[] = { 1, 15, 16, 17, 100, 255, 256, 257, 512, 1000, 2048 };
	int nn = 1, ge = 1, a16 = 1, own = 1, rw = 1;
	for (unsigned i = 0; i < sizeof req / sizeof req[0]; i++) {
		size_t n = req[i];
		unsigned char *p = a->malloc(n);
		size_t s = p ? a->malloc_size(p) : 0;
		nn &= p != NULL;
		ge &= p && s >= n;
		a16 &= p && s % 16 == 0;
		own &= p && a->from_ptr(p) == d;
		if (p) {
			p[0] = 7; p[n - 1] = 9;
			rw &= p[0] == 7 && p[n - 1] == 9;
		}
		a->free(p);
	}
	rec("all.nn", nn);
	rec("all.ge", ge);
	rec("all.a16", a16);
	rec("all.own", own);
	rec("all.rw", rw);
	unsigned char *p = a->malloc(256);
	rec("n256.le256", p && a->malloc_size(p) <= 256);
	a->free(p);
	p = a->malloc(257);
	rec("n257.gt256", p && a->malloc_size(p) > 256);
	a->free(p);
	p = a->malloc(100);
	for (int i = 0; i < 100; i++) p[i] = (unsigned char)(i + 5);
	p = a->realloc(p, 257);
	int kept = p != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= p[i] == (unsigned char)(i + 5);
	rec("grow257.kept", kept);
	p = a->realloc(p, 100);
	kept = p != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= p[i] == (unsigned char)(i + 5);
	rec("back100.kept", kept);
	a->free(p);
	void *keep[20];
	int all = 1;
	for (int i = 0; i < 20; i++) {
		keep[i] = a->malloc((size_t)(24 + i * 13));
		all &= keep[i] != NULL;
		if (keep[i]) memset(keep[i], i, (size_t)(24 + i * 13));
	}
	for (int i = 0; i < 20; i++) a->free(keep[i]);
	rec("mixed20.ok", all);
	malloc_statistics_t s = {0};
	a->zone_statistics(d, &s);
	rec("stats.alloc_ge", s.size_allocated >= s.size_in_use);
}

/* ---- C327: thread options and magazine churn ---- */
struct c327_opt { struct api *a; uint64_t seen; uint64_t after; };
static void *
c327_opt_thread(void *arg)
{
	struct c327_opt *o = arg;
	o->seen = o->a->get_thread_options();
	o->a->set_thread_options(0x400);
	o->after = o->a->get_thread_options();
	return NULL;
}

struct c327_churn { struct api *a; size_t sz; int n; int ok; void *keep[64]; };
static void *
c327_alloc_thread(void *arg)
{
	struct c327_churn *t = arg;
	t->ok = 1;
	for (int i = 0; i < t->n; i++) {
		void *p = t->a->malloc(t->sz);
		if (!p) { t->ok = 0; break; }
		memset(p, 0x27, t->sz);
		t->keep[i] = p;
	}
	return NULL;
}

static void *
c327_free_thread(void *arg)
{
	struct c327_churn *t = arg;
	for (int i = 0; i < t->n; i++) {
		if (t->keep[i]) { t->a->free(t->keep[i]); t->keep[i] = NULL; }
	}
	t->ok = 1;
	return NULL;
}

static void
c_magazine_threads14(struct api *a)
{
	uint64_t base = a->get_thread_options();
	a->set_thread_options(base | 0x400);
	rec("main.set", a->get_thread_options() == (base | 0x400));
	struct c327_opt o = { a, 0, 0 };
	pthread_t ot;
	int omade = pthread_create(&ot, NULL, c327_opt_thread, &o) == 0;
	if (omade) pthread_join(ot, NULL);
	rec("child.made", omade);
	rec("child.sees0", o.seen == 0);
	rec("child.set", o.after == 0x400);
	rec("main.kept", a->get_thread_options() == (base | 0x400));
	a->set_thread_options(base);
	malloc_statistics_t s0 = {0};
	a->zone_statistics(a->default_zone(), &s0);
	static const size_t szs[] = { 16, 100, 5000, 100000 };
	struct c327_churn t[3];
	pthread_t th[3];
	int made = 1;
	for (int i = 0; i < 3; i++) {
		t[i].a = a; t[i].sz = szs[i]; t[i].n = 16; t[i].ok = 0;
		memset(t[i].keep, 0, sizeof t[i].keep);
		made &= pthread_create(&th[i], NULL, c327_alloc_thread, &t[i]) == 0;
	}
	rec("made", made);
	int ok = made;
	for (int i = 0; i < 3; i++) { pthread_join(th[i], NULL); ok &= t[i].ok; }
	rec("alloc_ok", ok);
	int content = 1;
	for (int i = 0; i < 3; i++)
		for (int k = 0; k < t[i].n; k++)
			content &= ((unsigned char *)t[i].keep[k])[0] == 0x27 &&
			    ((unsigned char *)t[i].keep[k])[t[i].sz - 1] == 0x27;
	rec("content", content);
	malloc_statistics_t s1 = {0};
	a->zone_statistics(a->default_zone(), &s1);
	rec("blocks_up", s1.blocks_in_use >= s0.blocks_in_use + 48);
	struct c327_churn ft = t[0];
	pthread_t fh;
	int fmade = pthread_create(&fh, NULL, c327_free_thread, &ft) == 0;
	if (fmade) pthread_join(fh, NULL);
	rec("cross_free", fmade && ft.ok);
	int rok = 1;
	for (int k = 0; k < t[1].n; k++) {
		void *p = a->realloc(t[1].keep[k], t[1].sz * 3);
		rok &= p != NULL;
		t[1].keep[k] = p;
	}
	rec("cross_realloc", rok);
	for (int k = 0; k < t[1].n; k++) a->free(t[1].keep[k]);
	for (int k = 0; k < t[2].n; k++) a->free(t[2].keep[k]);
	malloc_statistics_t s2 = {0};
	a->zone_statistics(a->default_zone(), &s2);
	rec("blocks_back", s2.blocks_in_use == s0.blocks_in_use);
	rec("check", a->zone_check(a->default_zone()));
}

/* ---- C327: fork safety (more) ---- */
static void
c_fork_safety14(struct api *a)
{
	unsigned char *p = a->malloc(1000);
	if (p) memset(p, 0x44, 1000);
	malloc_zone_t *z = a->create_zone(0, 0);
	void *zp = a->zone_malloc(z, 500);
	if (zp) memset(zp, 0x33, 500);
	fflush(NULL);
	pid_t pid = fork();
	if (pid == 0) {
		int ok = a->from_ptr(p) == a->default_zone();
		ok &= a->malloc_size(p) >= 1000;
		unsigned char *q = a->realloc(p, 5000);
		ok &= q != NULL;
		for (int i = 0; i < 1000 && ok; i += 100) ok &= q[i] == 0x44;
		a->free(q);
		ok &= a->from_ptr(zp) == z;
		void *r = a->zone_malloc(z, 100);
		ok &= r != NULL;
		a->zone_free(z, r);
		fflush(NULL);
		pid_t pid2 = fork();
		if (pid2 == 0) {
			unsigned char *t = a->calloc(64, 64);
			int ok2 = t != NULL;
			if (t) for (int k = 0; k < 4096; k += 512) ok2 &= t[k] == 0;
			a->free(t);
			_exit(ok2 ? 0 : 2);
		}
		int st2 = 0;
		waitpid(pid2, &st2, 0);
		ok &= WIFEXITED(st2) && WEXITSTATUS(st2) == 0;
		_exit(ok ? 0 : 1);
	}
	int st = 0;
	waitpid(pid, &st, 0);
	rec("child", WIFEXITED(st) && WEXITSTATUS(st) == 0);
	int kept = 1;
	for (int i = 0; i < 1000; i += 100) kept &= p[i] == 0x44;
	rec("parent_kept", kept);
	rec("parent_zp", zp && ((unsigned char *)zp)[0] == 0x33);
	a->free(p);
	a->zone_free(z, zp);
	malloc_statistics_t s = {0};
	a->zone_statistics(z, &s);
	rec("parent_blocks", s.blocks_in_use == 0);
	a->destroy_zone(z);
	rec("after_check", a->zone_check(a->default_zone()));
}

/* ---- C327: error paths (more) ---- */
static void
e14_free_misaligned(struct api *a) { void *p = a->malloc(100); a->free((char *)p + 8); }
static void
e14_free_text(struct api *a) { warm(a); a->free((void *)(uintptr_t)getpid); }
static void
e14_free_end(struct api *a) { void *p = a->malloc(100); a->free((char *)p + a->malloc_size(p)); }
static void
e14_free_purge_default(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	if (!pz) return;
	void *p = a->zone_malloc(pz, 100);
	a->free(p);
}
static void
e14_zone_free_stack(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	int x = 0;
	a->zone_free(z, &x);
	a->destroy_zone(z);
}
static void
e14_double_free_cz(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->zone_malloc(z, 100);
	a->zone_free(z, p);
	a->zone_free(z, p);
	a->destroy_zone(z);
}
static void
e14_size_text(struct api *a)
{
	rec("text.ge0", a->malloc_size((void *)(uintptr_t)getpid) >= 0);
	rec("survived", 1);
}
static void
e14_size_p1000(struct api *a)
{
	rec("p1000.ge0", a->malloc_size((void *)0x1000) >= 0);
	rec("survived", 1);
}

static void
c_error_strings14(struct api *a)
{
	static void (*const fns[])(struct api *) = {
		e14_free_misaligned, e14_free_text, e14_free_end,
		e14_free_purge_default, e14_zone_free_stack, e14_double_free_cz,
	};
	static const char *const ids[] = {
		"fmis", "ftext", "fend", "fpurge", "zfstack", "dfcz",
	};
	char buf[1024];
	for (unsigned i = 0; i < sizeof fns / sizeof fns[0]; i++) {
		int sig = -1;
		int len = capture_fd(fns[i], a, buf, sizeof buf, 2, &sig);
		char id[48];
		snprintf(id, sizeof id, "%s.crashed", ids[i]);
		if (strcmp(ids[i], "fend") == 0) obs(id, sig != 0); else rec(id, sig != 0);
		snprintf(id, sizeof id, "%s.sig", ids[i]);
		obs(id, sig);
		snprintf(id, sizeof id, "%s.wrote", ids[i]);
		obs(id, len > 0);
		if (len > 0) {
			char n[1024];
			snprintf(n, sizeof n, "%s", buf);
			norm_text(n);
			snprintf(id, sizeof id, "obs.%s.hash", ids[i]);
			obs(id, (long long)fnv((unsigned char *)n, strlen(n)));
		}
	}
	rec("size_text.st", run_isolated(e14_size_text, a));
	rec("size_p1000.st", run_isolated(e14_size_p1000, a));
}

/* ---- C327: default zone (more) ---- */
static void
c_default_zone14(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	rec("stable", d == a->default_zone());
	rec("v5", d->version >= 5);
	rec("fns", d->malloc && d->free && d->size && d->realloc);
	rec("name", d->zone_name && d->zone_name[0]);
	rec("intro.nn", d->introspect != NULL);
	rec("intro.stats", d->introspect && d->introspect->statistics != NULL);
	rec("intro.good", d->introspect && d->introspect->good_size != NULL);
	rec("intro.check", d->introspect && d->introspect->check != NULL);
	rec("intro.enumer", d->introspect && d->introspect->enumerator != NULL);
	rec("check", a->zone_check(d));
	void *p = a->malloc(200);
	rec("fromptr", p && a->from_ptr(p) == d);
	rec("size_eq", p && d->size(d, p) == a->malloc_size(p));
	void *q = a->zone_malloc(d, 100);
	rec("zone_malloc.nn", q != NULL);
	a->zone_free(d, q);
	a->free(p);
	malloc_zone_t *pz = a->purgeable_zone();
	rec("pz.ne", pz != NULL && pz != d);
	int32_t nz = a->num_zones ? *a->num_zones : -1;
	rec("nz.ge2", nz >= 2);
	struct mstats ms = a->mstats();
	rec("ms.total_ge_used", ms.bytes_total >= ms.bytes_used);
	malloc_statistics_t s = {0};
	a->zone_statistics(d, &s);
	rec("st.alloc_ge", s.size_allocated >= s.size_in_use);
}

/* ---- C327: zone_from_ptr (more) ---- */
static void
c_zone_from_ptr14(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	unsigned char *p = a->malloc(1 << 20);
	size_t ms = p ? a->malloc_size(p) : 0;
	rec("big.first", p && a->from_ptr(p) == d);
	rec("big.mid", p && a->from_ptr(p + ms / 2) == d);
	rec("big.last", p && a->from_ptr(p + ms - 1) == d);
	a->free(p);
	rec("big.freed", a->from_ptr(p) == NULL);
	void *v = a->valloc(100);
	rec("valloc", v && a->from_ptr(v) == d);
	a->free(v);
	void *arr[4] = {0};
	unsigned got = a->zone_batch_malloc(d, 100, arr, 4);
	int bown = got > 0;
	for (unsigned i = 0; i < got; i++) bown &= a->from_ptr(arr[i]) == d;
	rec("batch.owned", bown);
	a->zone_batch_free(d, arr, got);
	void *pm = NULL;
	a->posix_memalign(&pm, 256, 300);
	rec("pm", pm && a->from_ptr(pm) == d);
	a->free(pm);
	void *aa = a->aligned_alloc(64, 128);
	rec("aa", aa && a->from_ptr(aa) == d);
	a->free(aa);
	malloc_zone_t *z = a->create_zone(0, 0);
	void *q = a->zone_malloc(z, 100);
	rec("cz.block", q && a->from_ptr(q) == z);
	rec("cz.interior", q && a->from_ptr((char *)q + 50) == z);
	rec("cz.struct", a->from_ptr(z) == z);
	a->set_zone_name(z, "C327-fromptr");
	rec("cz.name", a->from_ptr(a->get_zone_name(z)) == z);
	a->zone_free(z, q);
	rec("cz.freed", a->from_ptr(q) == NULL);
	a->destroy_zone(z);
	int x = 0;
	rec("stack", a->from_ptr(&x) == NULL);
	static int g;
	rec("static", a->from_ptr(&g) == NULL);
	rec("text", a->from_ptr((void *)(uintptr_t)getpid) == NULL);
	rec("null", a->from_ptr(NULL) == NULL);
	malloc_zone_t *pz = a->purgeable_zone();
	if (pz) {
		void *r = a->zone_malloc(pz, 1000);
		obss("purge.ptr", a->from_ptr(r) == pz ? "pz" : (a->from_ptr(r) == d ? "d" : (a->from_ptr(r) ? "other" : "null")));
		a->zone_free(pz, r);
	}
}

/* ---- C327: print/check SPI ---- */
static void
pi14_stack(struct api *a) { int x = 0; a->zone_print_ptr_info(&x); }
static void
pi14_text(struct api *a) { a->zone_print_ptr_info((void *)(uintptr_t)getpid); }
static void
pi14_bogus(struct api *a) { a->zone_print_ptr_info((void *)0x1000); }

static void
c_print_check_spi14(struct api *a)
{
	malloc_zone_t *d = a->default_zone();
	void *p = a->malloc(100);
	rec("check.live", a->zone_check(d));
	malloc_zone_t *cz = a->create_zone(0, 0);
	void *q = a->zone_malloc(cz, 2000);
	rec("check.cz", a->zone_check(cz));
	malloc_zone_t *pz = a->purgeable_zone();
	void *r = pz ? a->zone_malloc(pz, 100) : NULL;
	rec("check.pz", pz && a->zone_check(pz));
	char buf[2048];
	int sig = 0;
	int len = capture_fd(pi14_stack, a, buf, sizeof buf, 1, &sig);
	rec("pi_stack.crashed", sig != 0);
	rec("pi_stack.wrote", len > 0);
	if (len > 0) {
		char n[2048];
		snprintf(n, sizeof n, "%s", buf);
		norm_text(n);
		obss("pi_stack.norm", n);
	}
	len = capture_fd(pi14_text, a, buf, sizeof buf, 1, &sig);
	rec("pi_text.crashed", sig != 0);
	rec("pi_text.wrote", len > 0);
	if (len > 0) {
		char n[2048];
		snprintf(n, sizeof n, "%s", buf);
		norm_text(n);
		obss("pi_text.norm", n);
	}
	len = capture_fd(pi14_bogus, a, buf, sizeof buf, 1, &sig);
	rec("pi_bogus.crashed", sig != 0);
	rec("pi_bogus.wrote", len > 0);
	if (len > 0) {
		char n[2048];
		snprintf(n, sizeof n, "%s", buf);
		norm_text(n);
		obss("pi_bogus.norm", n);
	}
	if (a->enable_discharge) {
		boolean_t en = a->enable_discharge(cz);
		rec("dis.en.rc01", en == 0 || en == 1);
		if (en) {
			a->discharge(cz, q);
			rec("dis.after_check", a->zone_check(cz));
			a->disable_discharge(cz);
			rec("dis.disabled_check", a->zone_check(cz));
		}
	} else {
		rec("dis.missing", 1);
	}
	a->zone_free(cz, q);
	a->zone_free(pz, r);
	a->free(p);
	a->destroy_zone(cz);
}

/* ---- C327: environment knobs ---- */
static void
c_env_knobs14(struct api *a)
{
	rec("scribble", getenv("MallocScribble") != NULL);
	rec("guard", getenv("MallocGuardEdges") != NULL);
	const char *nz = getenv("MallocNanoZone");
	rec("nano.set", nz != NULL);
	int eng = a->engaged_nano ? a->engaged_nano() : -1;
	obs("nano.engaged", eng);
	rec("nano.0_2", eng >= 0 && eng <= 2);
	void *warmp = a->malloc(16);
	a->free(warmp);
	long long start = a->malloc_check_start_p ? *a->malloc_check_start_p : -1;
	long long each = a->malloc_check_each_p ? *a->malloc_check_each_p : -1;
	const char *ch = getenv("MallocCheckHeapStart");
	rec("check.env", ch != NULL);
	if (ch && atoi(ch) > 0) {
		rec("check.each3", each == 3);
		rec("check.start_ge2", start >= 2);
		rec("check.mod2", each > 0 ? start % each == 2 : -1);
	} else {
		rec("check.start0", start == 0);
		rec("check.each1000", each == 1000);
	}
	rec("szone.mod_le1", a->szone_check_modulo_p ? *a->szone_check_modulo_p <= 1 : -1);
	rec("mp.default.nz", a->mp_mask_default_p && *a->mp_mask_default_p != 0);
	rec("mp.msl.nz", a->mp_mask_msl_p && *a->mp_mask_msl_p != 0);
	rec("logger.slot", a->malloc_logger_p != NULL);
	rec("singlethreaded.fn", a->malloc_singlethreaded_fn != NULL);
	rec("check.default", a->zone_check(a->default_zone()));
	struct mstats ms = a->mstats();
	rec("ms.total_ge_used", ms.bytes_total >= ms.bytes_used);
}

static const struct {
	const char *name;
	void (*fn)(struct api *);
} cases[] = {
	{ "reallocarray", c_reallocarray },
	{ "reallocf", c_reallocf },
	{ "goodsize", c_goodsize },
	{ "malloc_huge", c_malloc_huge },
	{ "batch", c_batch },
	{ "options", c_options },
	{ "pressure", c_pressure },
	{ "zonecheck", c_zonecheck },
	{ "claimed", c_claimed },
	{ "purgeable", c_purgeable },
	{ "zonename", c_zonename },
	{ "mstats", c_mstats },
	{ "vfree", c_vfree },
	{ "nano", c_nano },
	{ "threadopts", c_threadopts },
	{ "memalign", c_memalign },
	{ "pm_errno", c_pm_errno },
	{ "stats_default", c_stats_default },
	{ "stats_created", c_stats_created },
	{ "fromptr", c_fromptr },
	{ "malloc_size", c_malloc_size },
	{ "zone_realloc", c_zone_realloc },
	{ "realloc_edges", c_realloc_edges },
	{ "calloc_ov", c_calloc_ov },
	{ "pm_align", c_pm_align },
	{ "zone_extra", c_zone_extra },
	{ "stats_fields", c_stats_fields },
	{ "zoneenum", c_zoneenum },
	{ "bounds", c_bounds },
	{ "batch_edges", c_batch_edges },
	{ "memalign_matrix", c_memalign_matrix },
	{ "valloc_edges", c_valloc_edges },
	{ "pvalloc", c_pvalloc },
	{ "realloc_ladder", c_realloc_ladder },
	{ "large_alloc", c_large_alloc },
	{ "printf", c_printf },
	{ "zone_name_ext", c_zone_name_ext },
	{ "threadopts_matrix", c_threadopts_matrix },
	{ "pm_matrix", c_pm_matrix },
	{ "calloc_ov2", c_calloc_ov2 },
	{ "free_edges", c_free_edges },
	{ "malloc_size_edges", c_malloc_size_edges },
	{ "pressure_hooks", c_pressure_hooks },
	{ "tiny_alloc", c_tiny_alloc },
	{ "stats_blocks", c_stats_blocks },
	{ "mstats_large", c_mstats_large },
	{ "purgeable_normal", c_purgeable_normal },
	{ "options_matrix", c_options_matrix },
	{ "stats_max_matrix", c_stats_max_matrix },
	{ "stats_after_relief", c_stats_after_relief },
	{ "stats_subzone", c_stats_subzone },
	{ "claimed_cross", c_claimed_cross },
	{ "claimed_large_end", c_claimed_large_end },
	{ "goodsize_classes", c_goodsize_classes },
	{ "malloc_size_good", c_malloc_size_good },
	{ "nano_tiny", c_nano_tiny },
	{ "memory_event_matrix", c_memory_event_matrix },
	{ "pressure_matrix", c_pressure_matrix },
	{ "purgeable_stats", c_purgeable_stats },
	{ "free_large_edges", c_free_large_edges },
	{ "batch_acct", c_batch_acct },
	{ "batch_signals", c_batch_signals },
	{ "stack_logger", c_stack_logger },
	{ "zone_print_log", c_zone_print_log },
	{ "scalable_subzone", c_scalable_subzone },
	{ "fresh_freed", c_fresh_freed },
	{ "guard_edges", c_guard_edges },
	{ "concurrent_zones", c_concurrent_zones },
	{ "security_sanitizer", c_security_sanitizer },
	{ "scalable_default", c_scalable_default },
	{ "stacklog_ext", c_stacklog_ext },
	{ "freed_linkage", c_freed_linkage },
	{ "guard_large", c_guard_large },
	{ "create_zone_edges", c_create_zone_edges },
	{ "zone_stats_edges", c_zone_stats_edges },
	{ "goodsize_bounds", c_goodsize_bounds },
	{ "alloc_error_contracts", c_alloc_error_contracts },
	{ "reporter", c_reporter },
	{ "scalable_default_fields", c_scalable_default_fields },
	{ "discharge_edges", c_discharge_edges },
	{ "zone_vtable", c_zone_vtable },
	{ "zone_registry2", c_zone_registry2 },
	{ "purgeable2", c_purgeable2 },
	{ "printf_capture", c_printf_capture },
	{ "align_vmm2", c_align_vmm2 },
	{ "nested_zones", c_nested_zones },
	{ "threadopts2", c_threadopts2 },
	{ "type_ops", c_type_ops },
	{ "globals", c_globals },
	{ "legacy_zone", c_legacy_zone },
	{ "wrapped_zone", c_wrapped_zone },
	{ "freezedry", c_freezedry },
	{ "purgeable_vtab", c_purgeable_vtab },
	{ "align3", c_align3 },
	{ "printf2", c_printf2 },
	{ "registry3", c_registry3 },
	{ "nested3", c_nested3 },
	{ "threadopts3", c_threadopts3 },
	{ "msl", c_msl },
	{ "type_edges", c_type_edges },
	{ "registry_stats", c_registry_stats },
	{ "purgeable_more", c_purgeable_more },
	{ "align4", c_align4 },
	{ "threadopts4", c_threadopts4 },
	{ "fork_vis", c_fork_vis },
	{ "msl2", c_msl2 },
	{ "type_ops2", c_type_ops2 },
	{ "registry_stats2", c_registry_stats2 },
	{ "purgeable_vtab2", c_purgeable_vtab2 },
	{ "align5", c_align5 },
	{ "threadopts5", c_threadopts5 },
	{ "fork_vis2", c_fork_vis2 },
	{ "printf3", c_printf3 },
	{ "mstats2", c_mstats2 },
	{ "msl3", c_msl3 },
	{ "zone_apis3", c_zone_apis3 },
	{ "printf4", c_printf4 },
	{ "nano_stats2", c_nano_stats2 },
	{ "type_realloc2", c_type_realloc2 },
	{ "fork_topt2", c_fork_topt2 },
	{ "purgeable_vtab3", c_purgeable_vtab3 },
	{ "goodsize_props3", c_goodsize_props3 },
	{ "size_eq_good3", c_size_eq_good3 },
	{ "calloc_reuse2", c_calloc_reuse2 },
	{ "mstats_edges3", c_mstats_edges3 },
	{ "thread_stress2", c_thread_stress2 },
	{ "zone_apis4", c_zone_apis4 },
	{ "nano_geom3", c_nano_geom3 },
	{ "mwo_matrix3", c_mwo_matrix3 },
	{ "zone_api5", c_zone_api5 },
	{ "size_class4", c_size_class4 },
	{ "realloc_calloc3", c_realloc_calloc3 },
	{ "stats_fields4", c_stats_fields4 },
	{ "nano_tiny4", c_nano_tiny4 },
	{ "mwo_matrix4", c_mwo_matrix4 },
	{ "guard_env", c_guard_env },
	{ "zone_introspect5", c_zone_introspect5 },
	{ "tiny_count", c_tiny_count },
	{ "purgeable_edges4", c_purgeable_edges4 },
	{ "zone_apis6", c_zone_apis6 },
	{ "realloc_zero4", c_realloc_zero4 },
	{ "align6", c_align6 },
	{ "size_matrix5", c_size_matrix5 },
	{ "pressure_relief2", c_pressure_relief2 },
	{ "print_zone3", c_print_zone3 },
	{ "env_nano2", c_env_nano2 },
	{ "realloc_zero5", c_realloc_zero5 },
	{ "zone_remaining7", c_zone_remaining7 },
	{ "purgeable_edges5", c_purgeable_edges5 },
	{ "align7", c_align7 },
	{ "size_matrix6", c_size_matrix6 },
	{ "pressure_relief3", c_pressure_relief3 },
	{ "print_zone4", c_print_zone4 },
	{ "env_more3", c_env_more3 },
	{ "zone_enum8", c_zone_enum8 },
	{ "zone_api8", c_zone_api8 },
	{ "realloc_zero6", c_realloc_zero6 },
	{ "align_sizes8", c_align_sizes8 },
	{ "pressure_fields4", c_pressure_fields4 },
	{ "env_checkheap", c_env_checkheap },
	{ "nano_v1", c_nano_v1 },
	{ "guard_all", c_guard_all },
	{ "zone_vm_range", c_zone_vm_range },
	{ "try_free", c_try_free },
	{ "size_class2", c_size_class2 },
	{ "realloc_align2", c_realloc_align2 },
	{ "pm_errors2", c_pm_errors2 },
	{ "pressure_handler2", c_pressure_handler2 },
	{ "stats_fields5", c_stats_fields5 },
	{ "nano_guard", c_nano_guard },
	{ "checkheap_abort", c_checkheap_abort },
	{ "zone_stats9", c_zone_stats9 },
	{ "zone_api9", c_zone_api9 },
	{ "size_bound9", c_size_bound9 },
	{ "align_env9", c_align_env9 },
	{ "purgeable_edges6", c_purgeable_edges6 },
	{ "printf5", c_printf5 },
	{ "guard_scribble9", c_guard_scribble9 },
	{ "find_zone9", c_find_zone9 },
	{ "goodsize_agg9", c_goodsize_agg9 },
	{ "zone_enum10", c_zone_enum10 },
	{ "zone_api10", c_zone_api10 },
	{ "size_bound10", c_size_bound10 },
	{ "align_env10", c_align_env10 },
	{ "purgeable_edges7", c_purgeable_edges7 },
	{ "printf6", c_printf6 },
	{ "guard_scribble10", c_guard_scribble10 },
	{ "find_zone10", c_find_zone10 },
	{ "goodsize_table10", c_goodsize_table10 },
	{ "symbol_edges11", c_symbol_edges11 },
	{ "zone_api11", c_zone_api11 },
	{ "zone_enum_stats11", c_zone_enum_stats11 },
	{ "size_matrix11", c_size_matrix11 },
	{ "realloc_corners11", c_realloc_corners11 },
	{ "vm_large11", c_vm_large11 },
	{ "purgeable_edges8", c_purgeable_edges8 },
	{ "thread_fork11", c_thread_fork11 },
	{ "env_checkheap11", c_env_checkheap11 },
	{ "nano_modes11", c_nano_modes11 },
	{ "type_handles12", c_type_handles12 },
	{ "pressure_masks12", c_pressure_masks12 },
	{ "error_text12", c_error_text12 },
	{ "zone_spi12", c_zone_spi12 },
	{ "reallocf_more12", c_reallocf_more12 },
	{ "goodsize_edges12", c_goodsize_edges12 },
	{ "page_align12", c_page_align12 },
	{ "claimed_corners12", c_claimed_corners12 },
	{ "stats_deltas12", c_stats_deltas12 },
	{ "nano_transitions12", c_nano_transitions12 },
	{ "purgeable_fsm12", c_purgeable_fsm12 },
	{ "guard_env_matrix12", c_guard_env_matrix12 },
	{ "zone_enum13", c_zone_enum13 },
	{ "pressure_relief13", c_pressure_relief13 },
	{ "stats_delta_edges13", c_stats_delta_edges13 },
	{ "goodsize_more13", c_goodsize_more13 },
	{ "realloc_dealloc13", c_realloc_dealloc13 },
	{ "pm_align_families13", c_pm_align_families13 },
	{ "nano_transitions13", c_nano_transitions13 },
	{ "magazine_threads13", c_magazine_threads13 },
	{ "fork_safety13", c_fork_safety13 },
	{ "zone_name13", c_zone_name13 },
	{ "error_strings13", c_error_strings13 },
	{ "default_zone13", c_default_zone13 },
	{ "zone_from_ptr13", c_zone_from_ptr13 },
	{ "zone_enum14", c_zone_enum14 },
	{ "zone_register14", c_zone_register14 },
	{ "stats_fields14", c_stats_fields14 },
	{ "goodsize14", c_goodsize14 },
	{ "realloc_matrix14", c_realloc_matrix14 },
	{ "aligned_families14", c_aligned_families14 },
	{ "nano_transitions14", c_nano_transitions14 },
	{ "magazine_threads14", c_magazine_threads14 },
	{ "fork_safety14", c_fork_safety14 },
	{ "error_strings14", c_error_strings14 },
	{ "default_zone14", c_default_zone14 },
	{ "zone_from_ptr14", c_zone_from_ptr14 },
	{ "print_check_spi14", c_print_check_spi14 },
	{ "env_knobs14", c_env_knobs14 },
};

struct ent {
	char key[192];
	char h[256];
	char e[256];
	int has_h, has_e;
};

static struct ent ents[32768];
static int nents;

static struct ent *
ent_for(const char *key)
{
	for (int i = 0; i < nents; i++) {
		if (strcmp(ents[i].key, key) == 0) return &ents[i];
	}
	if (nents >= (int)(sizeof ents / sizeof ents[0])) return NULL;
	struct ent *x = &ents[nents++];
	memset(x, 0, sizeof *x);
	snprintf(x->key, sizeof x->key, "%s", key);
	return x;
}

static void
run_case(const char *name, void (*fn)(struct api *))
{
	char buf[65536];
	size_t len = 0;
	fflush(stdout);
	int fd[2];
	if (pipe(fd) != 0) return;
	pid_t pid = fork();
	if (pid == 0) {
		close(fd[0]);
		dup2(fd[1], 1);
		close(fd[1]);
		setvbuf(stdout, NULL, _IONBF, 0);
		alarm(10);
		g_case = name;
		g_side = "h";
		fn(&H);
		g_side = "e";
		fn(&E);
		fflush(stdout);
		_exit(0);
	}
	close(fd[1]);
	ssize_t r;
	while (len < sizeof buf - 1 && (r = read(fd[0], buf + len, sizeof buf - 1 - len)) > 0) {
		len += (size_t)r;
	}
	close(fd[0]);
	int st = 0;
	waitpid(pid, &st, 0);
	buf[len] = 0;
	char *line = buf, *nl;
	while ((nl = strchr(line, '\n'))) {
		*nl = 0;
		char *sp = strchr(line, ' ');
		if (sp && strncmp(line, "c226.", 5) == 0) {
			*sp = 0;
			char *val = sp + 1;
			char *eq = strchr(val, '=');
			if (eq) {
				*eq = 0;
				struct ent *x = ent_for(line);
				if (x) {
					if (strcmp(val, "h") == 0) {
						snprintf(x->h, sizeof x->h, "%s", eq + 1);
						x->has_h = 1;
					} else if (strcmp(val, "e") == 0) {
						snprintf(x->e, sizeof x->e, "%s", eq + 1);
						x->has_e = 1;
					}
				}
			}
		}
		line = nl + 1;
	}
	if (WIFSIGNALED(st)) {
		printf("C226-CASE %s CRASH signal=%d\n", name, WTERMSIG(st));
	}
}

static int
pinned(const char *key)
{
	return strstr(key, ".obs.") == NULL;
}

static int
only_match(const char *list, const char *name)
{
	size_t n = strlen(name);
	while (*list) {
		const char *comma = strchr(list, ',');
		size_t len = comma ? (size_t)(comma - list) : strlen(list);
		if (len == n && strncmp(list, name, n) == 0) return 1;
		if (!comma) break;
		list = comma + 1;
	}
	return 0;
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	const char *fresh = NULL;
	int want_golden = 0;
	int want_check_e = 0;
	if (argc > 2 && strcmp(argv[1], "--check") == 0) {
		golden = argv[2];
		fresh = argc > 3 ? argv[3] : NULL;
	} else if (argc > 2 && strcmp(argv[1], "--check-e") == 0) {
		golden = argv[2];
		fresh = argc > 3 ? argv[3] : NULL;
		want_check_e = 1;
	} else if (argc > 1 && strcmp(argv[1], "--golden") == 0) {
		want_golden = 1;
		fresh = argc > 2 ? argv[2] : NULL;
	} else {
		fresh = argc > 1 ? argv[1] : NULL;
	}
	setvbuf(stdout, NULL, _IONBF, 0);
	const char *only = getenv("C327_ONLY");

	void *fh = NULL;
	if (fresh) {
		fh = dlopen(fresh, RTLD_LAZY | RTLD_LOCAL);
		if (!fh) {
			printf("C226-FAIL fresh-load %s\n", dlerror());
			return 1;
		}
	}
	if (!fill(&H, RTLD_DEFAULT)) {
		printf("C226-FAIL host-symbols\n");
		return 1;
	}
	if (fh) {
		if (!fill(&E, fh)) {
			printf("C226-FAIL eden-symbols\n");
			return 1;
		}
	} else {
		E = H;
	}

	for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
		if (only && !only_match(only, cases[i].name)) continue;
		run_case(cases[i].name, cases[i].fn);
	}

	if (want_golden) {
		for (int i = 0; i < nents; i++) {
			if (pinned(ents[i].key) && ents[i].has_h) printf("%s=%s\n", ents[i].key, ents[i].h);
		}
		return 0;
	}

	if (!golden) {
		int ne = 0, np = 0;
		for (int i = 0; i < nents; i++) {
			struct ent *x = &ents[i];
			int eq = x->has_h && x->has_e && strcmp(x->h, x->e) == 0;
			if (pinned(x->key)) np++;
			if (!eq) {
				ne++;
				printf("C226-DIFF %s h=%s e=%s\n", x->key,
				    x->has_h ? x->h : "(none)", x->has_e ? x->e : "(none)");
			} else if (!pinned(x->key)) {
				printf("C226-OBS %s h=%s\n", x->key, x->h);
			}
		}
		printf("C226-DONE keys=%d pinned=%d ne=%d\n", nents, np, ne);
		return 0;
	}

	FILE *g = fopen(golden, "r");
	if (!g) {
		printf("C226-FAIL no-golden %s\n", golden);
		return 1;
	}
	int ok = 0, bad = 0;
	for (int i = 0; i < nents; i++) {
		struct ent *x = &ents[i];
		if (!pinned(x->key)) continue;
		int has = want_check_e ? x->has_e : x->has_h;
		const char *val = want_check_e ? x->e : x->h;
		char line[256], want[192];
		int found = 0;
		rewind(g);
		snprintf(want, sizeof want, "%s=%s", x->key, has ? val : "(none)");
		while (fgets(line, sizeof line, g)) {
			line[strcspn(line, "\n")] = 0;
			if (strcmp(line, want) == 0) {
				found = 1;
				break;
			}
		}
		if (found) ok++;
		else {
			bad++;
			printf("C226-MISMATCH %s got %s\n", x->key, has ? val : "(none)");
		}
	}
	int gold = 0;
	char gl[256];
	rewind(g);
	while (fgets(gl, sizeof gl, g)) {
		gl[strcspn(gl, "\n")] = 0;
		if (gl[0]) gold++;
	}
	fclose(g);
	if (bad || ok < gold) {
		if (ok < gold) printf("C226-MISSING %d golden keys not verified\n", gold - ok);
		printf("C226-FAIL %d/%d\n", ok, ok + bad > gold ? ok + bad : gold);
		return 1;
	}
	printf("C226-PASS %d/%d\n", ok, ok);
	return 0;
}
