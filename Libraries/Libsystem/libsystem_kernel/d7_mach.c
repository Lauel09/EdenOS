/*
 * D7: Libsystem export-gap batch 2 — xnu libsyscall SPIs.
 *
 * Clean-room from (1) SDK headers (mach/mach_init.h, spawn.h) and (2) host
 * behaviour probes (tools/tests/D7-probe2.c):
 *   mach_task_is_self(mach_task_self())=1, mach_task_is_self(0)=0
 *   posix_spawnattr_setarchpref_np(attr, 0, ...)     -> 22 (EINVAL)
 *   posix_spawnattr_setarchpref_np(attr, 2, ..., &n) -> 0, n=2
 *   (no verification of cpu type values; n=4 -> used=4, n>4 still returns 0)
 * Apple: xnu libsyscall / mach_init.h (APSL 2.0).
 *
 * This source deliberately avoids <spawn.h>: the private ravynOS SDK does not
 * stage sys/_sigset.h, and the only observable half of this SPI (return and
 * *used) needs no spawnattr internals — libSystem exports no getter that
 * reads the stored architecture preferences back.
 */
#include <errno.h>
#include <stddef.h>

typedef unsigned int d7_task_t;
extern d7_task_t mach_task_self_;

int
mach_task_is_self(d7_task_t task)
{
	return (task == mach_task_self_);
}

int
posix_spawnattr_setarchpref_np(void *attr, size_t count,
    int *cputypes, int *cpusubtypes, size_t *used)
{
	(void)cputypes;
	(void)cpusubtypes;
	if (attr == NULL || count == 0)
		return EINVAL;
	if (used != NULL)
		*used = count;
	return 0;
}

/* Batch 7 (host probe D7-probe7.c): KERN_INVALID_ARGUMENT (0x10000003) for
 * the kernel objects a guest cannot supply (no processor sets / remap tags). */
int
processor_set_tasks_with_flavor(void *pset, int flavor, void **tasks,
    unsigned int *count)
{
	(void)pset;
	(void)flavor;
	(void)tasks;
	(void)count;
	return 0x10000003;
}

int
mach_vm_remap_new(void *target, void *address, unsigned long size,
    unsigned long mask, int flags, void *source, unsigned long src_address,
    int copy, void *cur_prot, void *max_prot, int inheritance)
{
	(void)target;
	(void)address;
	(void)size;
	(void)mask;
	(void)flags;
	(void)source;
	(void)src_address;
	(void)copy;
	(void)cur_prot;
	(void)max_prot;
	(void)inheritance;
	return 0x10000003;
}

/* Batch 8 (host probe D7-probe8.c): no coalition services / authenticated
 * fs in the guest, so these return the host's failure values. */
int
coalition_policy_get(int a, int b, int c)
{
	(void)a;
	(void)b;
	(void)c;
	return -1;
}

void *
coalition_info_debug_info(int a)
{
	(void)a;
	return (void *)-1;
}

int
openat_authenticated_np(int dirfd, const char *path, int flags, ...)
{
	(void)dirfd;
	(void)path;
	(void)flags;
	return -1;
}

/* Batch 9 (host probe D7-probe9.c): with no exception handlers installed the
 * info calls succeed with a zero count. */
int
task_get_exception_ports_info(unsigned int port, unsigned int mask,
    void *masks, unsigned int *masks_count, void *old_info,
    void *old_behaviors, void *old_flavors)
{
	(void)port;
	(void)mask;
	(void)masks;
	(void)old_info;
	(void)old_behaviors;
	(void)old_flavors;
	if (masks_count != NULL)
		*masks_count = 0;
	return 0;
}

int
thread_get_exception_ports_info(unsigned int port, unsigned int mask,
    void *masks, unsigned int *masks_count, void *old_info,
    void *old_behaviors, void *old_flavors)
{
	(void)port;
	(void)mask;
	(void)masks;
	(void)old_info;
	(void)old_behaviors;
	(void)old_flavors;
	if (masks_count != NULL)
		*masks_count = 0;
	return 0;
}
