/* SPDX-License-Identifier: MPL-2.0
 * C63 differential probe: libsystem_platform/darwin/malloc/coreservices
 * residual exports. Host golden committed beside; guest-only lines
 * (host crashes/fails in-probe) live in C63-probe.variants.txt.
 */
#include <dlfcn.h>
#include <errno.h>
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static char outbuf[1048576];
static size_t outlen;
static int check_mode;
static const char *golden_path, *variants_path;

static void emit(const char *fmt, ...)
{
	va_list ap; int n;
	va_start(ap, fmt);
	n = vsnprintf(outbuf + outlen, sizeof(outbuf) - outlen, fmt, ap);
	va_end(ap);
	if (n > 0)
		outlen += (size_t)n < sizeof(outbuf) - outlen ? (size_t)n : sizeof(outbuf) - outlen - 1;
}
static void line(const char *name, const char *fmt, ...)
{
	char tmp[1024]; va_list ap;
	va_start(ap, fmt); vsnprintf(tmp, sizeof(tmp), fmt, ap); va_end(ap);
	emit("c63.%s=%s\n", name, tmp);
}
static void *PF, *DA, *MA, *CS;
#define SYM(h, n) dlsym(h, n)
static int present(void *h, const char *sym)
{
	return h && (dlsym(h, sym) || (sym[0] == '_' && dlsym(h, sym + 1)));
}
static void presence(void *h, const char *libname, const char *const *syms, unsigned n)
{
	unsigned i;
	line(libname, "load=%d", h != NULL);
	for (i = 0; i < n; i++)
		line(syms[i], "present=%d", present(h, syms[i]));
}

static const char *const sym_platform[] = { "_OSAtomicAdd32", "_OSAtomicAdd32Barrier", "_OSAtomicAdd64", "_OSAtomicAdd64Barrier", "_OSAtomicAnd32", "_OSAtomicAnd32Barrier", "_OSAtomicAnd32Orig", "_OSAtomicAnd32OrigBarrier", "_OSAtomicCompareAndSwap32", "_OSAtomicCompareAndSwap32Barrier", "_OSAtomicCompareAndSwap64", "_OSAtomicCompareAndSwap64Barrier", "_OSAtomicCompareAndSwapInt", "_OSAtomicCompareAndSwapIntBarrier", "_OSAtomicCompareAndSwapLong", "_OSAtomicCompareAndSwapLongBarrier", "_OSAtomicCompareAndSwapPtr", "_OSAtomicCompareAndSwapPtrBarrier", "_OSAtomicDecrement32", "_OSAtomicDecrement32Barrier", "_OSAtomicDecrement64", "_OSAtomicDecrement64Barrier", "_OSAtomicDequeue", "_OSAtomicEnqueue", "_OSAtomicFifoDequeue", "_OSAtomicFifoEnqueue", "_OSAtomicIncrement32", "_OSAtomicIncrement32Barrier", "_OSAtomicIncrement64", "_OSAtomicIncrement64Barrier", "_OSAtomicOr32", "_OSAtomicOr32Barrier", "_OSAtomicOr32Orig", "_OSAtomicOr32OrigBarrier", "_OSAtomicTestAndClear", "_OSAtomicTestAndClearBarrier", "_OSAtomicTestAndSet", "_OSAtomicTestAndSetBarrier", "_OSAtomicXor32", "_OSAtomicXor32Barrier", "_OSAtomicXor32Orig", "_OSAtomicXor32OrigBarrier", "_OSMemoryBarrier", "_OSSpinLockLock", "_OSSpinLockTry", "_OSSpinLockUnlock", "__OSSpinLockLockSlow", "___bzero", "___libplatform_init", "___os_log_simple_offset", "___os_once_reset", "___platform_sigaction", "___sme_memchr", "___sme_memcpy", "___sme_memmove", "___sme_memset", "__ctx_done", "__longjmp", "__os_alloc_once", "__os_lock_type_eliding", "__os_lock_type_handoff", "__os_lock_type_nospin", "__os_lock_type_spin", "__os_lock_type_transactional", "__os_lock_type_unfair", "__os_log_simple", "__os_log_simple_parse", "__os_log_simple_parse_identifiers", "__os_log_simple_parse_message", "__os_log_simple_parse_subsystem", "__os_log_simple_parse_timestamp", "__os_log_simple_parse_type", "__os_log_simple_reinit_4launchd", "__os_log_simple_send", "__os_log_simple_shim", "__os_nospin_lock_lock", "__os_nospin_lock_trylock", "__os_nospin_lock_unlock", "__os_once", "__os_semaphore_create", "__os_semaphore_dispose", "__os_semaphore_signal", "__os_semaphore_wait", "__platform_bzero", "__platform_memccpy", "__platform_memchr", "__platform_memcmp", "__platform_memcmp_zero_aligned8", "__platform_memmove", "__platform_memset", "__platform_memset_pattern16", "__platform_memset_pattern4", "__platform_memset_pattern8", "__platform_strchr", "__platform_strcmp", "__platform_strcpy", "__platform_strlcat", "__platform_strlcpy", "__platform_strlen", "__platform_strncmp", "__platform_strncpy", "__platform_strnlen", "__platform_strstr", "__setjmp", "__simple_asl_get_fd", "__simple_asl_log", "__simple_asl_log_prog", "__simple_asl_msg_new", "__simple_asl_msg_set", "__simple_asl_send", "__simple_dprintf", "__simple_esappend", "__simple_esprintf", "__simple_getenv", "__simple_put", "__simple_putline", "__simple_salloc", "__simple_sappend", "__simple_sfree", "__simple_snprintf", "__simple_sprintf", "__simple_sresize", "__simple_string", "__simple_vdprintf", "__simple_vesprintf", "__simple_vsnprintf", "__simple_vsprintf", "__spin_lock", "__spin_lock_try", "__spin_unlock", "_ffs", "_ffsl", "_ffsll", "_fls", "_flsl", "_flsll", "_getcontext", "_longjmp", "_makecontext", "_os_lock_lock", "_os_lock_trylock", "_os_lock_unlock", "_os_log_simple_now", "_os_log_simple_type_from_asl", "_os_security_config_get", "_os_security_config_get_for_proc", "_os_security_config_get_for_task", "_os_sync_wait_on_address", "_os_sync_wait_on_address_with_deadline", "_os_sync_wait_on_address_with_timeout", "_os_sync_wake_by_address_all", "_os_sync_wake_by_address_any", "_os_unfair_lock_assert_not_owner", "_os_unfair_lock_assert_owner", "_os_unfair_lock_lock", "_os_unfair_lock_lock_no_tsd", "_os_unfair_lock_lock_with_flags", "_os_unfair_lock_lock_with_options", "_os_unfair_lock_trylock", "_os_unfair_lock_trylock_with_options", "_os_unfair_lock_unlock", "_os_unfair_lock_unlock_no_tsd", "_os_unfair_recursive_lock_lock_with_options", "_os_unfair_recursive_lock_owned", "_os_unfair_recursive_lock_trylock", "_os_unfair_recursive_lock_tryunlock4objc", "_os_unfair_recursive_lock_unlock", "_os_unfair_recursive_lock_unlock_forked_child", "_setcontext", "_setjmp", "_siglongjmp", "_sigsetjmp", "_spin_lock", "_spin_lock_try", "_spin_unlock", "_swapcontext", "_sys_cache_control", "_sys_dcache_flush", "_sys_icache_invalidate", "_timingsafe_enable_if_supported", "_timingsafe_restore_if_supported" };
static const char *const sym_darwin[] = { "___libdarwin_init", "___os_temporary_resource_shortage", "_claimfd_np", "_close_drop_np", "_close_drop_optional_np", "_crfprintf_np", "_dirstat_np", "_dirstatat_np", "_dup_np", "_err_np", "_errc_np", "_fcheck_np", "_memdup2_np", "_memdup_np", "_os_assert_mach", "_os_assert_mach_port_status", "_os_boot_arg_string_to_int", "_os_boot_mode_query", "_os_crash_get_reporter_port_array", "_os_crash_port_array_deallocate", "_os_crash_set_reporter_port", "_os_crash_spawnattr_set_reporter_port", "_os_enumerate_boot_args", "_os_enumerate_boot_args_b", "_os_enumerate_boot_args_from_buffer", "_os_enumerate_boot_args_from_buffer_b", "_os_flagset_copy_string", "_os_localtime_file", "_os_mach_msg_copy_description", "_os_mach_msg_get_audit_trailer", "_os_mach_msg_get_context_trailer", "_os_mach_msg_get_trailer", "_os_mach_msg_trailer_copy_description", "_os_mach_port_copy_description", "_os_parse_boot_arg_from_buffer_int", "_os_parse_boot_arg_from_buffer_string", "_os_parse_boot_arg_int", "_os_parse_boot_arg_string", "_os_simple_hash", "_os_simple_hash_string", "_os_simple_hash_string_with_seed", "_os_simple_hash_with_seed", "_os_subcommand_fprintf", "_os_subcommand_main", "_os_subcommand_vfprintf", "_os_variant_allows_internal_security_policies", "_os_variant_allows_security_research", "_os_variant_check", "_os_variant_copy_description", "_os_variant_has_factory_content", "_os_variant_has_internal_content", "_os_variant_has_internal_diagnostics", "_os_variant_has_internal_ui", "_os_variant_init_4launchd", "_os_variant_is_basesystem", "_os_variant_is_darwinos", "_os_variant_is_recovery", "_os_variant_uses_ephemeral_storage", "_realpath_np", "_strerror_np", "_strexit_np", "_symerror_np", "_symexit_np", "_sysctl_get_data_np", "_sysctlbyname_get_data_np", "_sysexit_np", "_vcrfprintf_np", "_verr_np", "_verrc_np", "_vwarn_np", "_vwfprintf_np", "_warn_np", "_wfprintf_np", "_xferfd_np", "_zsnprintf_np" };
static const char *const sym_malloc[] = { "___mach_stack_logging_shared_memory_address", "___malloc_init", "___malloc_late_init", "__malloc_fork_child", "__malloc_fork_parent", "__malloc_fork_prepare", "__malloc_no_asl_log", "__os_cpu_number_override", "_aligned_alloc", "_calloc", "_free", "_mag_set_thread_index", "_malloc", "_malloc_allows_internal_security_4test", "_malloc_check_counter", "_malloc_check_each", "_malloc_check_start", "_malloc_claimed_address", "_malloc_create_legacy_default_zone", "_malloc_create_zone", "_malloc_debug", "_malloc_default_purgeable_zone", "_malloc_default_zone", "_malloc_destroy_zone", "_malloc_engaged_nano", "_malloc_engaged_secure_allocator", "_malloc_enter_process_memory_limit_warn_mode", "_malloc_error", "_malloc_freezedry", "_malloc_get_all_zones", "_malloc_get_thread_options", "_malloc_get_wrapped_zone", "_malloc_get_zone_name", "_malloc_good_size", "_malloc_jumpstart", "_malloc_logger", "_malloc_make_nonpurgeable", "_malloc_make_purgeable", "_malloc_memory_event_handler", "_malloc_memorypressure_mask_default_4libdispatch", "_malloc_memorypressure_mask_msl_4libdispatch", "_malloc_num_zones", "_malloc_num_zones_allocated", "_malloc_printf", "_malloc_register_stack_logger", "_malloc_sanitizer_get_functions", "_malloc_sanitizer_is_enabled", "_malloc_sanitizer_set_functions", "_malloc_set_thread_options", "_malloc_set_zone_name", "_malloc_singlethreaded", "_malloc_size", "_malloc_type_aligned_alloc", "_malloc_type_calloc", "_malloc_type_free", "_malloc_type_malloc", "_malloc_type_posix_memalign", "_malloc_type_realloc", "_malloc_type_valloc", "_malloc_type_zone_calloc", "_malloc_type_zone_free", "_malloc_type_zone_malloc", "_malloc_type_zone_malloc_with_options", "_malloc_type_zone_malloc_with_options_internal", "_malloc_type_zone_memalign", "_malloc_type_zone_realloc", "_malloc_type_zone_valloc", "_malloc_variant_is_debug_4test", "_malloc_zero_on_free_disable", "_malloc_zone_batch_free", "_malloc_zone_batch_malloc", "_malloc_zone_calloc", "_malloc_zone_check", "_malloc_zone_claimed_address", "_malloc_zone_disable_discharge_checking", "_malloc_zone_discharge", "_malloc_zone_enable_discharge_checking", "_malloc_zone_enumerate_discharged_pointers", "_malloc_zone_free", "_malloc_zone_from_ptr", "_malloc_zone_log", "_malloc_zone_malloc", "_malloc_zone_malloc_with_options", "_malloc_zone_malloc_with_options_np", "_malloc_zone_memalign", "_malloc_zone_pressure_relief", "_malloc_zone_print", "_malloc_zone_print_ptr_info", "_malloc_zone_realloc", "_malloc_zone_register", "_malloc_zone_statistics", "_malloc_zone_unregister", "_malloc_zone_valloc", "_malloc_zones", "_mstats", "_pgm_extract_report_from_corpse", "_posix_memalign", "_realloc", "_reallocarray$DARWIN_EXTSN", "_reallocarrayf$DARWIN_EXTSN", "_reallocf", "_sanitizer_diagnose_fault_from_crash_reporter", "_scalable_zone_info", "_scalable_zone_statistics", "_set_malloc_singlethreaded", "_stack_logging_enable_logging", "_szone_check_counter", "_szone_check_modulo", "_szone_check_start", "_tiny_print_region_free_list", "_turn_off_stack_logging", "_turn_on_stack_logging", "_valloc", "_vfree", "_xzm_malloc_zone_introspect", "_xzm_ptr_lookup_4test", "_xzm_type_choose_ptr_bucket_4test", "_zeroify_scalable_zone" };
static const char *const sym_coreservices[] = { "_NSGetNextSearchPathEnumeration", "_NSStartSearchPathEnumeration", "_NSStartSearchPathEnumerationPrivate", "___user_local_dirname", "___user_relative_dirname", "___user_relative_dirname_with_hints", "__dirhelper", "__dirhelper_relative", "__dirhelper_relative_with_hints", "__dirhelper_remove_test", "__dirhelper_test", "__get_user_dir_suffix", "__idle_exit", "__libcoreservices_fork_child", "__set_user_dir_suffix", "_sysdir_get_next_search_path_enumeration", "_sysdir_start_search_path_enumeration", "_sysdir_start_search_path_enumeration_private" };

typedef bool (^enumblk_t)(const char *name, const char *value);

static void platform_sec(void)
{
	uint64_t (*get)(void) = (void *)SYM(PF, "os_security_config_get");
	int (*fp)(int, uint64_t *) = (void *)SYM(PF, "os_security_config_get_for_proc");
	int (*ft)(int, uint64_t *) = (void *)SYM(PF, "os_security_config_get_for_task");
	uint64_t c;
	int r;
	line("sec.get", "%llx", (unsigned long long)get());
	c = 999; r = fp((int)getpid(), &c);
	line("sec.forproc_self", "%d,%llx", r, (unsigned long long)c);
	c = 999; r = fp(999999, &c);
	line("sec.forproc_big_r", "%d", r);
	c = 999; r = ft((int)mach_task_self(), &c);
	line("sec.fortask_self", "%d,%llx", r, (unsigned long long)c);
	c = 999; r = ft(MACH_PORT_NULL, &c);
	line("sec.fortask_null_r", "%d", r);
}
static void platform_ts(void)
{
	uint64_t (*en)(void) = (void *)SYM(PF, "timingsafe_enable_if_supported");
	void (*re)(uint64_t) = (void *)SYM(PF, "timingsafe_restore_if_supported");
	uint64_t t = en();
	line("ts.token", "%llx", (unsigned long long)t);
	re(t); re(0);
	line("ts.survived", "1");
}
static void platform_type(void)
{
	int (*f)(int) = (void *)SYM(PF, "os_log_simple_type_from_asl");
	char buf[256] = "";
	int i;
	for (i = -1; i <= 9; i++) {
		char one[32];
		snprintf(one, sizeof(one), "%d:%d,", i, f(i));
		strncat(buf, one, sizeof(buf) - strlen(buf) - 1);
	}
	line("type_from_asl", "%s", buf);
}
static void platform_misc(void)
{
	uint64_t (*now)(void) = (void *)SYM(PF, "os_log_simple_now");
	uint64_t a = now(), b = now();
	line("now.pos", "%d", a > 0);
	line("now.mono", "%d", b >= a);
	((void (*)(void))SYM(PF, "_os_log_simple_reinit_4launchd"))();
	line("reinit.survived", "1");
	((void (*)(int, const char *, const char *))SYM(PF, "_simple_asl_log"))(6, "c63fac", "msg");
	{
		int fd = ((int (*)(void))SYM(PF, "_simple_asl_get_fd"))();
		line("aslfd.valid", "%d", fd >= 0);
	}
}
/* child crash-class probes: memcmp_zero, enumerate_plain */
static void run_child(const char *name, void (*fn)(int wfd))
{
	int pfd[2], st = 0;
	pid_t pid;
	char buf[1024];
	ssize_t total = 0, r;
	if (pipe(pfd) != 0) { line(name, "nopipe"); return; }
	pid = fork();
	if (pid == 0) {
		close(pfd[0]);
		fn(pfd[1]);
		_exit(0);
	}
	close(pfd[1]);
	while ((r = read(pfd[0], buf + total, sizeof(buf) - 1 - (size_t)total)) > 0)
		total += r;
	close(pfd[0]);
	waitpid(pid, &st, 0);
	buf[total] = 0;
	if (total > 0) {
		char *save = NULL, *ln;
		for (ln = strtok_r(buf, "\n", &save); ln; ln = strtok_r(NULL, "\n", &save)) {
			char *eq = strchr(ln, '=');
			if (eq) { *eq = 0; line(ln, "%s", eq + 1); }
		}
	}
	line(name, "child_crashed=%d", WIFSIGNALED(st) ? 1 : 0);
}
static void child_memcmp(int wfd)
{
	int (*f)(const void *, const void *, size_t) =
	    (void *)SYM(PF, "_platform_memcmp_zero_aligned8");
	char *z = calloc(1, 8192), *a = calloc(1, 8192), *b = calloc(1, 8192);
	char out[256];
	int n;
	memset(a, 'a', 8192); memset(b, 'a', 8192);
	n = snprintf(out, sizeof(out), "memcmp.eq0=%d\nmemcmp.zvs_neg=%d\n",
	    f(a, b, 8192) == 0, f(z, a, 8192) < 0);
	memset(b, 'b', 8192);
	n += snprintf(out + n, sizeof(out) - n, "memcmp.diff_lt=%d\nmemcmp.diff_gt=%d\n",
	    f(a, b, 8192) < 0, f(b, a, 8192) > 0);
	if (write(wfd, out, (size_t)n) < 0) _exit(2);
}
static int ecb_ctx(void *ctx, const char *name, const char *value)
{
	int *cnt = ctx;
	(*cnt)++;
	(void)name; (void)value;
	return 1;
}
static void child_enum_plain(int wfd)
{
	int cnt = 0;
	char out[64];
	int n;
	((void (*)(void *, void *))SYM(DA, "os_enumerate_boot_args"))(&cnt, (void *)ecb_ctx);
	n = snprintf(out, sizeof(out), "enum_plain.cnt_pos=%d\n", cnt > 0);
	if (write(wfd, out, (size_t)n) < 0) _exit(2);
}
static void child_variant_init(int wfd)
{
	(void)wfd;
	((void (*)(void))SYM(DA, "os_variant_init_4launchd"))();
}

static void darwin_boot(void)
{
	int (*s2i)(const char *, int64_t *) = (void *)SYM(DA, "os_boot_arg_string_to_int");
	int (*pbi)(const char *, const char *, int64_t *) =
	    (void *)SYM(DA, "os_parse_boot_arg_from_buffer_int");
	int (*pbs)(const char *, const char *, char *, size_t) =
	    (void *)SYM(DA, "os_parse_boot_arg_from_buffer_string");
	const char *buf = "a=1 b=0x10 -v c=hello d plain";
	int64_t v; int r; char out[64];
	struct { const char *s; } cases[] = {{"42"},{"0x10"},{"abc"},{"-3"},{""},{"12x"},{" 42"}};
	unsigned i;
	for (i = 0; i < sizeof(cases)/sizeof(cases[0]); i++) {
		v = -7; r = s2i(cases[i].s, &v);
		line("bootstr", "%d,%lld", r, (long long)v);
	}
	{
		const char *keys[] = {"a","b","-v","c","d","plain","zz"};
		for (i = 0; i < 7; i++) {
			v = -7; r = pbi(buf, keys[i], &v);
			line("bootbuf_int", "%d,%lld", r, (long long)v);
		}
		for (i = 0; i < 7; i++) {
			memset(out, 'x', sizeof(out)); out[sizeof(out)-1] = 0;
			r = pbs(buf, keys[i], out, sizeof(out));
			line("bootbuf_str", "%d,%s", r, r ? out : "");
		}
	}
}
static char enum_collect[1024];
static int enum_stop_after;
static bool enum_cb(const char *name, const char *value)
{
	strncat(enum_collect, "[", sizeof(enum_collect) - strlen(enum_collect) - 1);
	strncat(enum_collect, name, sizeof(enum_collect) - strlen(enum_collect) - 1);
	strncat(enum_collect, "]=", sizeof(enum_collect) - strlen(enum_collect) - 1);
	strncat(enum_collect, value ? value : "(null)",
	    sizeof(enum_collect) - strlen(enum_collect) - 1);
	strncat(enum_collect, ";", sizeof(enum_collect) - strlen(enum_collect) - 1);
	return enum_stop_after == 0 || --enum_stop_after > 0;
}
static void darwin_enum(void)
{
	void (*fb)(const char *, enumblk_t) =
	    (void *)SYM(DA, "os_enumerate_boot_args_from_buffer_b");
	void (*eb)(enumblk_t) = (void *)SYM(DA, "os_enumerate_boot_args_b");
	enum_stop_after = 0;
	enum_collect[0] = 0;
	fb("a=1 -v c=hello d", ^bool(const char *n, const char *v){ return enum_cb(n, v); });
	line("enum_fb", "%s", enum_collect);
	enum_collect[0] = 0;
	fb("", ^bool(const char *n, const char *v){ return enum_cb(n, v); });
	line("enum_fb_empty", "%s", enum_collect);
	enum_collect[0] = 0;
	fb("  a=1  ", ^bool(const char *n, const char *v){ return enum_cb(n, v); });
	line("enum_fb_spaces", "%s", enum_collect);
	enum_stop_after = 2;
	enum_collect[0] = 0;
	fb("a=1 b=2 c=3", ^bool(const char *n, const char *v){ return enum_cb(n, v); });
	line("enum_fb_stop2", "%s", enum_collect);
	enum_stop_after = 0;
	{
		__block int cnt = 0;
		eb(^bool(const char *n, const char *v){ cnt++; (void)n; (void)v; return true; });
		line("enum_b.cnt_pos", "%d", cnt > 0);
	}
}
static void darwin_variant(void)
{
	char *d;
	line("variant.secresearch", "%d",
	    ((int (*)(void))SYM(DA, "os_variant_allows_security_research"))());
	d = ((char *(*)(void))SYM(DA, "os_variant_copy_description"))();
	line("variant.desc", "%s", d ? d : "(null)");
	if (d) free(d);
}

static void malloc_section(void)
{
	int (*bucket)(malloc_zone_t *, size_t) =
	    (void *)SYM(MA, "xzm_type_choose_ptr_bucket_4test");
	malloc_zone_t *zone = malloc_zone_from_ptr(malloc(16));
	size_t sizes[] = {0, 16, 128, 4096, 65536, 1048576};
	unsigned i;
	char buf[256] = "";
	for (i = 0; i < 6; i++) {
		char one[32];
		snprintf(one, sizeof(one), "%zu:%d,", sizes[i], bucket(zone, sizes[i]));
		strncat(buf, one, sizeof(buf) - strlen(buf) - 1);
	}
	line("malloc.bucket", "%s", buf);
	{
		void *p = malloc(32);
		void *r = ((void *(*)(void *))SYM(MA, "xzm_ptr_lookup_4test"))(p);
		line("malloc.ptrlookup_null", "%d", r == NULL);
	}
}

static int dh_shape(const char *buf, char last)
{
	size_t n = strlen(buf);
	return strncmp(buf, "/var/folders/", 13) == 0 && n >= 2 &&
	    buf[n-2] == last && buf[n-1] == '/';
}
static void coreservices_section(void)
{
	char *(*get_suf)(void) = (void *)SYM(CS, "_get_user_dir_suffix");
	int (*set_suf)(const char *) = (void *)SYM(CS, "_set_user_dir_suffix");
	char *(*dh)(int, char *, size_t) = (void *)SYM(CS, "_dirhelper");
	char buf[1024];
	char *s, *r;
	int rr;
	s = get_suf();
	line("suf.initial_null", "%d", s == NULL);
	rr = set_suf("com.example.test");
	line("suf.set", "%d", rr);
	s = get_suf();
	line("suf.get", "%s", s ? s : "(null)");
	rr = set_suf(NULL);
	line("suf.clear", "%d", rr);
	s = get_suf();
	line("suf.after_null", "%d", s == NULL);
	memset(buf, 0, sizeof(buf)); errno = 0;
	r = dh(0, buf, sizeof(buf));
	line("dh0.null", "%d", r == NULL);
	if (r) line("dh0.shape", "%d", dh_shape(buf, '0'));
	memset(buf, 0, sizeof(buf));
	r = dh(1, buf, sizeof(buf));
	line("dh1.null", "%d", r == NULL);
	if (r) line("dh1.shape", "%d", dh_shape(buf, 'T'));
	memset(buf, 0, sizeof(buf));
	r = dh(2, buf, sizeof(buf));
	line("dh2.null", "%d", r == NULL);
	if (r) line("dh2.shape", "%d", dh_shape(buf, 'C'));
	memset(buf, 0, sizeof(buf)); errno = 0;
	r = dh(3, buf, sizeof(buf));
	line("dh3.null_errno_pos", "%d,%d", r == NULL, errno != 0);
	line("dh_test", "%d", ((int (*)(int))SYM(CS, "_dirhelper_test"))(0));
	line("dh_remtest", "%d", ((int (*)(int))SYM(CS, "_dirhelper_remove_test"))(0));
	((void (*)(void))SYM(CS, "_libcoreservices_fork_child"))();
	line("fork_child.survived", "1");
}
static void sysdir_section(void)
{
	unsigned (*start)(unsigned, unsigned) =
	    (void *)SYM(CS, "sysdir_start_search_path_enumeration_private");
	unsigned (*next)(unsigned, char *) =
	    (void *)SYM(CS, "sysdir_get_next_search_path_enumeration");
	unsigned (*nstart)(unsigned, unsigned) =
	    (void *)SYM(CS, "NSStartSearchPathEnumerationPrivate");
	unsigned (*nnext)(unsigned, char *) =
	    (void *)SYM(CS, "NSGetNextSearchPathEnumeration");
	char path[1024], joined[2048] = "";
	unsigned st;
	int guard;
	st = start(5, 1);
	line("priv.start_nz", "%d", st != 0);
	path[0] = 0;
	st = next(st, path);
	line("priv.path1", "%s", path);
	line("priv.next_nz", "%d", st != 0);
	path[0] = 0;
	st = next(st, path);
	line("priv.end", "%d,%s", st == 0, path);
	st = start(5, 15);
	guard = 0;
	while (guard++ < 8) {
		path[0] = 0;
		st = next(st, path);
		if (!st && !path[0]) break;
		strncat(joined, path, sizeof(joined) - strlen(joined) - 1);
		strncat(joined, ";", sizeof(joined) - strlen(joined) - 1);
		if (!path[0]) break;
	}
	line("priv.all", "%s", joined);
	st = nstart(5, 1);
	path[0] = 0;
	st = nnext(st, path);
	line("priv.ns_path", "%s", path);
}

static char *read_file(const char *path, size_t *len)
{
	FILE *f = fopen(path, "rb");
	char *buf; long n;
	if (!f) return NULL;
	fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
	buf = malloc((size_t)n + 1);
	if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
	if (buf) buf[n] = 0;
	if (len) *len = (size_t)n;
	fclose(f);
	return buf;
}
static int split_lines(char *buf, char **lines, int max)
{
	int n = 0; char *p = buf;
	while (p && *p && n < max) {
		char *nl = strchr(p, '\n');
		size_t l;
		if (nl) *nl = 0;
		l = strlen(p);
		if (l && p[l-1] == '\r') p[l-1] = 0;
		if (*p) lines[n++] = p;
		p = nl ? nl + 1 : NULL;
	}
	return n;
}
static int check_output(void)
{
	int diffs = 0, variants = 0, matched = 0;
	char *gbuf = read_file(golden_path, NULL);
	char *vbuf = variants_path ? read_file(variants_path, NULL) : NULL;
	static char *gold[4096], *got[4096], *var[1024];
	int ng, no, nv, x, y;
	if (!gbuf) { printf("C63-CHECK FAIL cannot read golden %s\n", golden_path); return 1; }
	ng = split_lines(gbuf, gold, 4096);
	no = split_lines(outbuf, got, 4096);
	nv = vbuf ? split_lines(vbuf, var, 1024) : 0;
	for (x = 0; x < ng; x++)
		for (y = 0; y < no; y++)
			if (gold[x] && got[y] && strcmp(gold[x], got[y]) == 0) {
				gold[x] = got[y] = NULL; matched++; break;
			}
	for (y = 0; y < no; y++) {
		int isv = 0, k, len; char *eq;
		if (!got[y]) continue;
		for (k = 0; k < nv; k++)
			if (var[k][0] != '#' && strcmp(var[k], got[y]) == 0) { isv = 1; break; }
		if (!isv) { printf("C63-DIFF extra=%s\n", got[y]); diffs++; continue; }
		eq = strchr(got[y], '=');
		len = eq ? (int)(eq - got[y]) : (int)strlen(got[y]);
		for (x = 0; x < ng; x++)
			if (gold[x] && strncmp(gold[x], got[y], (size_t)len) == 0 && gold[x][len] == '=') {
				gold[x] = NULL; break;
			}
		printf("C63-VARIANT %s\n", got[y]);
		variants++;
	}
	for (x = 0; x < ng; x++)
		if (gold[x]) { printf("C63-DIFF missing=%s\n", gold[x]); diffs++; }
	if (diffs) {
		printf("C63-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n", ng, matched, diffs, variants);
		return 1;
	}
	printf("C63-CHECK PASS n=%d matched=%d variants=%d\n", ng, matched, variants);
	return 0;
}

int main(int argc, char **argv)
{
	int x;
	for (x = 1; x < argc; x++) {
		if (strcmp(argv[x], "--check") == 0 && x + 1 < argc) {
			check_mode = 1;
			golden_path = argv[++x];
			if (x + 1 < argc && strncmp(argv[x+1], "--", 2) != 0)
				variants_path = argv[++x];
		} else {
			fprintf(stderr, "usage: %s [--check golden [variants]]\n", argv[0]);
			return 2;
		}
	}
	alarm(120);
	setvbuf(stdout, NULL, _IONBF, 0);
	PF = dlopen("/usr/lib/system/libsystem_platform.dylib", RTLD_LAZY);
	DA = dlopen("/usr/lib/system/libsystem_darwin.dylib", RTLD_LAZY);
	MA = dlopen("/usr/lib/system/libsystem_malloc.dylib", RTLD_LAZY);
	CS = dlopen("/usr/lib/system/libsystem_coreservices.dylib", RTLD_LAZY);
	presence(PF, "platform", sym_platform, sizeof(sym_platform)/sizeof(sym_platform[0]));
	presence(DA, "darwin", sym_darwin, sizeof(sym_darwin)/sizeof(sym_darwin[0]));
	presence(MA, "malloc", sym_malloc, sizeof(sym_malloc)/sizeof(sym_malloc[0]));
	presence(CS, "coreservices", sym_coreservices, sizeof(sym_coreservices)/sizeof(sym_coreservices[0]));
	if (PF) {
		platform_sec();
		platform_ts();
		platform_type();
		platform_misc();
		run_child("memcmp", child_memcmp);
	}
	if (DA) {
		darwin_boot();
		darwin_enum();
		darwin_variant();
		run_child("enum_plain", child_enum_plain);
		run_child("variant_init", child_variant_init);
	}
	if (MA)
		malloc_section();
	if (CS) {
		coreservices_section();
		sysdir_section();
	}
	line("end", "1");
	fputs(outbuf, stdout);
	return check_mode ? check_output() : 0;
}
