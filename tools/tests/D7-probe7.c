/* D7 batch-7 host/guest parity probe (kernel/sandbox/trace/XPC SPIs). */
#include <stdio.h>
#include <stddef.h>
#include <dlfcn.h>
#include <mach/processor_set.h>
#include <mach/mach_vm.h>
#include <launch.h>
#include <xpc/xpc.h>

extern int sandbox_init_with_parameters(const char *, unsigned long,
    const char * const *, char **);
extern int _os_trace_write(void);
extern int amfi_launch_constraint_set_spawnattr(void *, void *);
extern const void *_xpc_type_mach_send;

int
main(void)
{
	void *tasks[4];
	unsigned int count = 4;
	unsigned long addr = 0;
	int cur = 0, max = 0;
	char *err = NULL;
	void *h = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY);
	int (*pst)(void *, int, void **, unsigned int *) =
	    (int (*)(void *, int, void **, unsigned int *))
	    dlsym(h, "processor_set_tasks_with_flavor");
	int (*remap)(void *, void *, unsigned long, unsigned long, int, void *,
	    unsigned long, int, void *, void *, int) =
	    (int (*)(void *, void *, unsigned long, unsigned long, int, void *,
	    unsigned long, int, void *, void *, int))
	    dlsym(h, "mach_vm_remap_new");
	int *sockets = NULL;
	size_t nsockets = 0;
	int r;

	setbuf(stdout, NULL);

	r = pst(NULL, 0, tasks, &count);
	printf("D7:processor_set_tasks r=%d count=%u\n", r, count);
	r = remap(NULL, &addr, 4096, 0, 1, NULL, 0, 0, &cur, &max, 0);
	printf("D7:mach_vm_remap_new r=%d\n", r);

	r = sandbox_init_with_parameters("(version 1)", 0, NULL, &err);
	printf("D7:sandbox_init r=%d err_null=%d\n", r, err == NULL);

	printf("D7:os_trace_write=%d\n", _os_trace_write());
	printf("D7:amfi_spawnattr=%d\n",
	    amfi_launch_constraint_set_spawnattr(NULL, NULL));
	printf("D7:launch_activate_socket=%d\n",
	    launch_activate_socket("com.d7.nonexistent", &sockets, &nsockets));
	const char *(*type_name)(const void *) =
	    (const char *(*)(const void *))dlsym(RTLD_DEFAULT, "xpc_type_get_name");
	printf("D7:mach_send_type=%s\n",
	    type_name ? type_name(&_xpc_type_mach_send) : "(no xpc_type_get_name)");

	printf("D7:PROBE7-DONE\n");
	return 0;
}
