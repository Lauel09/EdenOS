#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>

#include <mach/mach.h>
#include <mach/mach_traps.h>
#include <mach/task_special_ports.h>

typedef __UINT64_TYPE__ stub_uint64_t;

/*
 * liblaunch keeps the bootstrap port in this global (defined as a tentative
 * MACH_PORT_NULL in libsystem_kernel's mach_init.c).  Nothing on the current
 * boot path calls bootstrap_init(), so launchd's forked children inherit a
 * null port and _vproc_post_fork_ping() sends to MACH_PORT_NULL.  Capture the
 * task's special port here instead: init.c calls _libxpc_initializer() in
 * every process, and xpc_atfork_child() refreshes it in a fork child.
 */
extern mach_port_t bootstrap_port;

/*
 * Keep this glue internal to the umbrella.  Each name below is exported by
 * the reexported sublibrary that owns it on macOS (libsystem_configuration,
 * libsystem_trace, libxpc), so a hidden definition lets the umbrella's own
 * init path keep working without shadowing the sublibrary's export.
 */
#define LIBSYSTEM_LOCAL __attribute__((visibility("hidden")))

LIBSYSTEM_LOCAL void
_libSC_info_fork_child(void)
{
}

LIBSYSTEM_LOCAL void
_libSC_info_fork_parent(void)
{
}

LIBSYSTEM_LOCAL void
_libSC_info_fork_prepare(void)
{
}

void
_libtrace_fork_child(void)
{
}

LIBSYSTEM_LOCAL void
_libtrace_init(void)
{
}

LIBSYSTEM_LOCAL void
_libxpc_initializer(void)
{
	mach_port_t bp = MACH_PORT_NULL;

	if (task_get_special_port(task_self_trap(), TASK_BOOTSTRAP_PORT, &bp) != KERN_SUCCESS) {
		bp = MACH_PORT_NULL;
	}
	bootstrap_port = bp;
}

void
cc_atfork_child(void)
{
}

void
cc_atfork_parent(void)
{
}

void
cc_atfork_prepare(void)
{
}

LIBSYSTEM_LOCAL void
xpc_atfork_child(void)
{
	mach_port_t bp = MACH_PORT_NULL;

	if (task_get_special_port(task_self_trap(), TASK_BOOTSTRAP_PORT, &bp) != KERN_SUCCESS) {
		bp = MACH_PORT_NULL;
	}
	bootstrap_port = bp;
}

LIBSYSTEM_LOCAL void
xpc_atfork_parent(void)
{
}

LIBSYSTEM_LOCAL void
xpc_atfork_prepare(void)
{
}

