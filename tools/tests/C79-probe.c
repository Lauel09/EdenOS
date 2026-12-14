/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C79: the libSystem.B umbrella must not shadow a symbol that one of its
 * reexported sublibraries owns.  Each name here is exported by a sublibrary
 * on macOS; resolving it through a binary that links only -lSystem must give
 * the same defining image on the host and in the guest.
 */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

extern void p_keymgr_initializer(void) __asm("___keymgr_initializer");
extern void p_libSC_info_fork_prepare(void) __asm("__libSC_info_fork_prepare");
extern void p_libSC_info_fork_parent(void) __asm("__libSC_info_fork_parent");
extern void p_libSC_info_fork_child(void) __asm("__libSC_info_fork_child");
extern void p_libtrace_init(void) __asm("__libtrace_init");
extern void p_libxpc_initializer(void) __asm("__libxpc_initializer");
extern void p_cc_clear(void) __asm("_cc_clear");
extern void p_xpc_atfork_prepare(void) __asm("_xpc_atfork_prepare");
extern void p_xpc_atfork_parent(void) __asm("_xpc_atfork_parent");
extern void p_xpc_atfork_child(void) __asm("_xpc_atfork_child");
extern void p_mach_init_routine(void) __asm("_mach_init_routine");
extern void p_crashreporter_info(void) __asm("___crashreporter_info__");
extern void p_init_after_boot_tasks(void) __asm("_libSystem_init_after_boot_tasks_4launchd");

static int failures;

static void
check(const char *sym, void *p)
{
	Dl_info di;
	const char *image = "?";
	if (p != NULL && dladdr(p, &di) != 0 && di.dli_fname != NULL) {
		const char *slash = strrchr(di.dli_fname, '/');
		image = slash ? slash + 1 : di.dli_fname;
	}
	printf("C79 %s %s\n", sym, p != NULL ? image : "NULL");
	if (p == NULL)
		failures++;
}

#define CHECK(fn, sym) check(sym, (void *)&fn)

int
main(void)
{
	CHECK(p_keymgr_initializer, "___keymgr_initializer");
	CHECK(p_libSC_info_fork_prepare, "__libSC_info_fork_prepare");
	CHECK(p_libSC_info_fork_parent, "__libSC_info_fork_parent");
	CHECK(p_libSC_info_fork_child, "__libSC_info_fork_child");
	CHECK(p_libtrace_init, "__libtrace_init");
	CHECK(p_libxpc_initializer, "__libxpc_initializer");
	CHECK(p_cc_clear, "_cc_clear");
	CHECK(p_xpc_atfork_prepare, "_xpc_atfork_prepare");
	CHECK(p_xpc_atfork_parent, "_xpc_atfork_parent");
	CHECK(p_xpc_atfork_child, "_xpc_atfork_child");
	CHECK(p_mach_init_routine, "_mach_init_routine");
	CHECK(p_crashreporter_info, "___crashreporter_info__");
	CHECK(p_init_after_boot_tasks, "_libSystem_init_after_boot_tasks_4launchd");
	printf("C79:DONE failures=%d\n", failures);
	return failures != 0;
}
