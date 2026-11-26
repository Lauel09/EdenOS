/* D7 batch-9 host/guest parity probe (Mach info + libmacho + sandbox). */
#include <stdio.h>
#include <stdlib.h>
#include <dlfcn.h>
#include <mach/mach.h>

extern char *sandbox_extension_issue_file_to_self(const char *, int, const char *);

int
main(void)
{
	void *h = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY);
	int (*task_info)(unsigned, unsigned, void *, unsigned *, void *, void *, void *);
	int (*thread_info)(unsigned, unsigned, void *, unsigned *, void *, void *, void *);
	unsigned int masks_count = 7;
	char *name = NULL, *server = NULL;
	char *ext;

	setbuf(stdout, NULL);

	task_info = (int (*)(unsigned, unsigned, void *, unsigned *, void *, void *, void *))
	    dlsym(h, "task_get_exception_ports_info");
	thread_info = (int (*)(unsigned, unsigned, void *, unsigned *, void *, void *, void *))
	    dlsym(h, "thread_get_exception_ports_info");
	printf("D7:task_exc r=%d cnt=%u\n",
	    task_info(mach_task_self(), 0, NULL, &masks_count, NULL, NULL, NULL),
	    masks_count);
	masks_count = 7;
	printf("D7:thread_exc r=%d cnt=%u\n",
	    thread_info(mach_thread_self(), 0, NULL, &masks_count, NULL, NULL, NULL),
	    masks_count);

	slot_name(CPU_TYPE_X86_64, CPU_SUBTYPE_X86_64_ALL, &name, &server);
	printf("D7:slot_x86_64 name=%s server=%s\n",
	    name ? name : "(null)", server ? server : "(null)");
	name = server = NULL;
	slot_name(CPU_TYPE_ARM64, 0, &name, &server);
	printf("D7:slot_arm64 name=%s server=%s\n",
	    name ? name : "(null)", server ? server : "(null)");

	ext = sandbox_extension_issue_file_to_self("com.d7.test", 0, "/tmp");
	printf("D7:sandbox_extension=%s\n", ext ? ext : "(null)");

	printf("D7:PROBE9-DONE\n");
	return 0;
}
