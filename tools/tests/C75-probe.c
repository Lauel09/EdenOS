/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C75: every library the host libSystem.B.dylib re-exports must be reachable
 * from a binary that links only -lSystem, and each symbol must resolve to the
 * same defining image on the host and in the guest.
 */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

extern void c75_cache_create(void) __asm("_cache_create");
extern void c75_CC_MD4(void) __asm("_CC_MD4");
extern void c75_atomic_compare_exchange(void) __asm("___atomic_compare_exchange");
extern void c75_copyfile(void) __asm("_copyfile");
extern void c75_cc_abort(void) __asm("_cc_abort");
extern void c75_dispatch_begin_NSAutoReleasePool(void) __asm("__dispatch_begin_NSAutoReleasePool");
extern void c75_dyld_atfork_prepare(void) __asm("__dyld_atfork_prepare");
extern void c75_keymgr_get_and_lock_processwide_ptr(void) __asm("__keymgr_get_and_lock_processwide_ptr");
extern void c75_getsectbyname(void) __asm("_getsectbyname");
extern void c75_qtn_file_alloc(void) __asm("__qtn_file_alloc");
extern void c75_removefile_init_random(void) __asm("___removefile_init_random");
extern void c75_asl_fork_child(void) __asm("__asl_fork_child");
extern void c75_Block_copy(void) __asm("__Block_copy");
extern void c75_mb_cur_max(void) __asm("____mb_cur_max");
extern void c75_os_map_128_clear(void) __asm("_os_map_128_clear");
extern void c75_dns_configuration_ack(void) __asm("__dns_configuration_ack");
extern void c75_container_init(void) __asm("__container_init");
extern void c75_user_local_dirname(void) __asm("___user_local_dirname");
extern void c75_libdarwin_init(void) __asm("___libdarwin_init");
extern void c75_DarwinDirectoryGetGeneration(void) __asm("_DarwinDirectoryGetGeneration");
extern void c75_DNSServiceAddRecord(void) __asm("_DNSServiceAddRecord");
extern void c75_eligibility_domain_for_name(void) __asm("_os_eligibility_domain_for_name");
extern void c75_os_feature_enabled_impl(void) __asm("__os_feature_enabled_impl");
extern void c75_dn_skipname(void) __asm("___dn_skipname");
extern void c75_sigwait_nocancel(void) __asm("_____sigwait_nocancel");
extern void c75_ceilf16(void) __asm("___ceilf16");
extern void c75_malloc_init(void) __asm("___malloc_init");
extern void c75_ne_copy_cached_bundle_identifier_for_uuid(void) __asm("_ne_copy_cached_bundle_identifier_for_uuid");
extern void c75_notify_check(void) __asm("_notify_check");
extern void c75_bzero(void) __asm("___bzero");
extern void c75_pthread_init(void) __asm("___pthread_init");
extern void c75_sandbox_in_a_container(void) __asm("__sandbox_in_a_container");
extern void c75_asan_abi_address_is_poisoned(void) __asm("___asan_abi_address_is_poisoned");
extern void c75_libsecinit_initializer(void) __asm("__libsecinit_initializer");
extern void c75_symptom_framework_init(void) __asm("_symptom_framework_init");
extern void c75_os_log_create(void) __asm("__os_log_create");
extern void c75_os_trial_factor_has_impl(void) __asm("__os_trial_factor_has_impl");
extern void c75_register_frame(void) __asm("___register_frame");
extern void c75_xpc_connection_create(void) __asm("_xpc_connection_create");
extern void c75_mach_init_routine(void) __asm("_mach_init_routine");
extern void c75_crashreporter_info(void) __asm("___crashreporter_info__");
extern void c75_init_after_boot_tasks_4launchd(void) __asm("_libSystem_init_after_boot_tasks_4launchd");

static int failures;

static void
check(const char *lib, const char *sym, void *p)
{
	Dl_info di;
	const char *image = "?";
	if (p != NULL && dladdr(p, &di) != 0 && di.dli_fname != NULL) {
		const char *slash = strrchr(di.dli_fname, '/');
		image = slash ? slash + 1 : di.dli_fname;
	}
	printf("C75 %s %s %s\n", lib, sym, p != NULL ? image : "NULL");
	if (p == NULL) {
		failures++;
	}
}

#define CHECK(lib, fn) check(lib, #fn, (void *)&fn)

int
main(void)
{
	CHECK("libcache.dylib", c75_cache_create);
	CHECK("libcommonCrypto.dylib", c75_CC_MD4);
	CHECK("libcompiler_rt.dylib", c75_atomic_compare_exchange);
	CHECK("libcopyfile.dylib", c75_copyfile);
	CHECK("libcorecrypto.dylib", c75_cc_abort);
	CHECK("libdispatch.dylib", c75_dispatch_begin_NSAutoReleasePool);
	CHECK("libdyld.dylib", c75_dyld_atfork_prepare);
	CHECK("libkeymgr.dylib", c75_keymgr_get_and_lock_processwide_ptr);
	CHECK("libmacho.dylib", c75_getsectbyname);
	CHECK("libquarantine.dylib", c75_qtn_file_alloc);
	CHECK("libremovefile.dylib", c75_removefile_init_random);
	CHECK("libsystem_asl.dylib", c75_asl_fork_child);
	CHECK("libsystem_blocks.dylib", c75_Block_copy);
	CHECK("libsystem_c.dylib", c75_mb_cur_max);
	CHECK("libsystem_collections.dylib", c75_os_map_128_clear);
	CHECK("libsystem_configuration.dylib", c75_dns_configuration_ack);
	CHECK("libsystem_containermanager.dylib", c75_container_init);
	CHECK("libsystem_coreservices.dylib", c75_user_local_dirname);
	CHECK("libsystem_darwin.dylib", c75_libdarwin_init);
	CHECK("libsystem_darwindirectory.dylib", c75_DarwinDirectoryGetGeneration);
	CHECK("libsystem_dnssd.dylib", c75_DNSServiceAddRecord);
	CHECK("libsystem_eligibility.dylib", c75_eligibility_domain_for_name);
	CHECK("libsystem_featureflags.dylib", c75_os_feature_enabled_impl);
	CHECK("libsystem_info.dylib", c75_dn_skipname);
	CHECK("libsystem_kernel.dylib", c75_sigwait_nocancel);
	CHECK("libsystem_m.dylib", c75_ceilf16);
	CHECK("libsystem_malloc.dylib", c75_malloc_init);
	CHECK("libsystem_networkextension.dylib", c75_ne_copy_cached_bundle_identifier_for_uuid);
	CHECK("libsystem_notify.dylib", c75_notify_check);
	CHECK("libsystem_platform.dylib", c75_bzero);
	CHECK("libsystem_pthread.dylib", c75_pthread_init);
	CHECK("libsystem_sandbox.dylib", c75_sandbox_in_a_container);
	CHECK("libsystem_sanitizers.dylib", c75_asan_abi_address_is_poisoned);
	CHECK("libsystem_secinit.dylib", c75_libsecinit_initializer);
	CHECK("libsystem_symptoms.dylib", c75_symptom_framework_init);
	CHECK("libsystem_trace.dylib", c75_os_log_create);
	CHECK("libsystem_trial.dylib", c75_os_trial_factor_has_impl);
	CHECK("libunwind.dylib", c75_register_frame);
	CHECK("libxpc.dylib", c75_xpc_connection_create);
	CHECK("libSystem.B.dylib", c75_mach_init_routine);
	CHECK("libSystem.B.dylib", c75_crashreporter_info);
	CHECK("libSystem.B.dylib", c75_init_after_boot_tasks_4launchd);
	printf("C75:DONE failures=%d\n", failures);
	return failures != 0;
}
