/* D7 batch-8 host/guest parity probe (trace/XPC/kernel SPIs). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <xpc/xpc.h>

int
main(void)
{
	void *h = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY);
	void *(*log_create)(const char *, const char *);
	void *(*shmem_create)(void *, size_t);
	size_t (*shmem_map)(void *, void **);
	int (*policy)(int, int, int);
	void *(*debug_info)(int);
	int (*openat_auth)(int, const char *, int, ...);
	vm_address_t region_addr = 0;
	char *region;
	void *sh, *mapped = NULL;
	size_t mapped_len;

	setbuf(stdout, NULL);

	log_create = (void *(*)(const char *, const char *))
	    dlsym(h, "_os_log_create");
	printf("D7:os_log_create_nonnull=%d\n",
	    log_create("d7", "cat") != NULL);

	shmem_create = (void *(*)(void *, size_t))
	    dlsym(h, "xpc_shmem_create");
	shmem_map = (size_t (*)(void *, void **))
	    dlsym(h, "xpc_shmem_map");
	vm_allocate(mach_task_self(), &region_addr, 4096, TRUE);
	region = (char *)region_addr;
	region[0] = 'Z';
	sh = shmem_create(region, 4096);
	mapped_len = shmem_map(sh, &mapped);
	printf("D7:shmem len=%zu same=%d first=%c\n", mapped_len,
	    mapped == region, mapped ? *(char *)mapped : '?');
	vm_deallocate(mach_task_self(), region_addr, 4096);

	policy = (int (*)(int, int, int))dlsym(h, "coalition_policy_get");
	debug_info = (void *(*)(int))dlsym(h, "coalition_info_debug_info");
	openat_auth = (int (*)(int, const char *, int, ...))
	    dlsym(h, "openat_authenticated_np");
	printf("D7:coalition_policy=%d debug_info_sentinel=%d\n",
	    policy(0, 0, 0), debug_info(0) == (void *)-1);
	printf("D7:openat_authenticated=%d\n", openat_auth(-1, "/tmp", 0));

	printf("D7:PROBE8-DONE\n");
	return 0;
}
