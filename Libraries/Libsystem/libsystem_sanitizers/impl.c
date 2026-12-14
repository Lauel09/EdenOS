/* SPDX-License-Identifier: MPL-2.0 */
/* libsystem_sanitizers: SDK tbd exports (no version). Host probe in the
 * uninitialized state: report_present/address_is_poisoned/region_is_poisoned
 * are 0, fake stack / stack_malloc_n are NULL, load_n/exp_load_n return 0,
 * store_n is check-only (does not write), poison/unpoison have no effect,
 * memcpy/memmove/memset perform the plain operation. Mach-O names are
 * Apple's: C __asan_* (Mach-O ___asan_*), _sanitizers_init, and
 * sanitizers_* for the remaining _sanitizers_* exports. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "../eden_unimpl.h"

char sanitizers_report_globals[64];

void _sanitizers_init(void)
{
}

int __asan_report_present(void)
{
	return 0;
}

int __asan_abi_address_is_poisoned(const void *addr)
{
	(void)addr;
	return 0;
}

int __asan_abi_region_is_poisoned(const void *addr, size_t size)
{
	(void)addr;
	(void)size;
	return 0;
}

int __asan_abi_addr_is_in_fake_stack(const void *addr)
{
	(void)addr;
	return 0;
}

void *__asan_abi_get_current_fake_stack(void)
{
	return NULL;
}

void *__asan_abi_stack_malloc_n(size_t size, size_t align)
{
	(void)size;
	(void)align;
	return NULL;
}

void *__asan_abi_stack_malloc_always_n(size_t size, size_t align)
{
	(void)size;
	(void)align;
	return NULL;
}

void __asan_abi_stack_free_n(void *addr, size_t size, size_t align)
{
	(void)addr;
	(void)size;
	(void)align;
}

uintptr_t __asan_abi_load_n(const void *addr, size_t size)
{
	(void)addr;
	(void)size;
	return 0;
}

uintptr_t __asan_abi_exp_load_n(const void *addr, size_t size)
{
	(void)addr;
	(void)size;
	return 0;
}

void __asan_abi_store_n(void *addr, uintptr_t val, size_t size)
{
	(void)addr;
	(void)val;
	(void)size;
}

void __asan_abi_exp_store_n(void *addr, uintptr_t val, size_t size)
{
	(void)addr;
	(void)val;
	(void)size;
}

void __asan_abi_report_load_n(const void *addr, size_t size)
{
	(void)addr;
	(void)size;
}

void __asan_abi_report_store_n(void *addr, size_t size)
{
	(void)addr;
	(void)size;
}

void __asan_abi_report_exp_load_n(const void *addr, size_t size)
{
	(void)addr;
	(void)size;
}

void __asan_abi_report_exp_store_n(void *addr, size_t size)
{
	(void)addr;
	(void)size;
}

void *__asan_abi_memcpy(void *dst, const void *src, size_t n)
{
	return memcpy(dst, src, n);
}

void *__asan_abi_memmove(void *dst, const void *src, size_t n)
{
	return memmove(dst, src, n);
}

void *__asan_abi_memset(void *dst, int c, size_t n)
{
	return memset(dst, c, n);
}

void __asan_abi_poison_memory_region(void *addr, size_t size)
{
	(void)addr;
	(void)size;
}

void __asan_abi_unpoison_memory_region(void *addr, size_t size)
{
	(void)addr;
	(void)size;
}

void __asan_abi_poison_stack_memory(void *addr, size_t size)
{
	(void)addr;
	(void)size;
}

void __asan_abi_unpoison_stack_memory(void *addr, size_t size)
{
	(void)addr;
	(void)size;
}

void __asan_abi_alloca_poison(void *addr, size_t size)
{
	(void)addr;
	(void)size;
}

void __asan_abi_allocas_unpoison(void)
{
}

void __asan_abi_poison_intra_object_redzone(void *addr, size_t left,
    size_t right)
{
	(void)addr;
	(void)left;
	(void)right;
}

void __asan_abi_unpoison_intra_object_redzone(void *addr, size_t size)
{
	(void)addr;
	(void)size;
}

void __asan_abi_poison_cxx_array_cookie(void *addr)
{
	(void)addr;
}

void __asan_abi_load_cxx_array_cookie(void *addr, size_t size)
{
	(void)addr;
	(void)size;
}

void __asan_abi_set_shadow_xx_n(void *addr, size_t size, int val)
{
	(void)addr;
	(void)size;
	(void)val;
}

void __asan_abi_register_globals(void *globals, size_t n)
{
	(void)globals;
	(void)n;
}

void __asan_abi_register_image_globals(void *globals, size_t n)
{
	(void)globals;
	(void)n;
}

void __asan_abi_register_elf_globals(void *globals, size_t n)
{
	(void)globals;
	(void)n;
}

void __asan_abi_unregister_globals(void *globals, size_t n)
{
	(void)globals;
	(void)n;
}

void __asan_abi_unregister_image_globals(void *globals, size_t n)
{
	(void)globals;
	(void)n;
}

void __asan_abi_unregister_elf_globals(void *globals, size_t n)
{
	(void)globals;
	(void)n;
}

void __asan_abi_init(void)
{
}

void __asan_abi_before_dynamic_init(void)
{
}

void __asan_abi_after_dynamic_init(void)
{
}

void __asan_abi_handle_no_return(void)
{
}

void *__asan_get_alloc_stack(void)
{
	return NULL;
}

void *__asan_get_free_stack(void)
{
	return NULL;
}

uintptr_t __asan_get_report_access_size(void)
{
	return 0;
}

uintptr_t __asan_get_report_access_type(void)
{
	return 0;
}

void *__asan_get_report_address(void)
{
	return NULL;
}

void *__asan_get_report_bp(void)
{
	return NULL;
}

void *__asan_get_report_description(void)
{
	return NULL;
}

void *__asan_get_report_pc(void)
{
	return NULL;
}

void *__asan_get_report_sp(void)
{
	return NULL;
}

void *__asan_get_shadow_mapping(void)
{
	return NULL;
}

void *__asan_locate_address(const void *addr)
{
	(void)addr;
	return NULL;
}

uintptr_t sanitizers_address_on_report(const void *addr)
{
	EDEN_UNIMPL_LOG("libsystem_sanitizers", sanitizers_address_on_report);
	(void)addr;
	return 0;
}

long sanitizers_diagnose_memory_error(const void *addr, size_t size,
    int is_write)
{
	EDEN_UNIMPL_LOG("libsystem_sanitizers",
	    sanitizers_diagnose_memory_error);
	(void)addr;
	(void)size;
	(void)is_write;
	return 0;
}

long sanitizers_testonly_diagnose_error(const void *addr)
{
	EDEN_UNIMPL_LOG("libsystem_sanitizers",
	    sanitizers_testonly_diagnose_error);
	(void)addr;
	return 0;
}

void *sanitizers_testonly_get_shadow_address(const void *addr)
{
	return (void *)(uintptr_t)((uintptr_t)addr >> 3);
}
