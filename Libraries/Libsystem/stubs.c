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

void
__keymgr_initializer(void)
{
}

void
_libSC_info_fork_child(void)
{
}

void
_libSC_info_fork_parent(void)
{
}

void
_libSC_info_fork_prepare(void)
{
}

void
_libtrace_fork_child(void)
{
}

void
_libtrace_init(void)
{
}

void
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

void
xpc_atfork_child(void)
{
	mach_port_t bp = MACH_PORT_NULL;

	if (task_get_special_port(task_self_trap(), TASK_BOOTSTRAP_PORT, &bp) != KERN_SUCCESS) {
		bp = MACH_PORT_NULL;
	}
	bootstrap_port = bp;
}

void
xpc_atfork_parent(void)
{
}

void
xpc_atfork_prepare(void)
{
}

