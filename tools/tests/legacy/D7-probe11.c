/* D7 batch-11 host/guest parity probe (libmalloc + libpthread). */
#include <stdio.h>
#include <stdlib.h>
#include <dlfcn.h>

int
main(void)
{
	void *h = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY);
	unsigned long long (*get_opts)(void);
	void (*set_opts)(unsigned long long);
	void *(*aligned)(size_t, size_t, void *);
	int (*jit_supported)(void);
	int (*cpu_number)(void);
	int (*exiting)(void);
	void *p;

	setbuf(stdout, NULL);

	get_opts = (unsigned long long (*)(void))dlsym(h, "malloc_get_thread_options");
	set_opts = (void (*)(unsigned long long))dlsym(h, "malloc_set_thread_options");
	aligned = (void *(*)(size_t, size_t, void *))
	    dlsym(h, "malloc_type_aligned_alloc");
	jit_supported = (int (*)(void))
	    dlsym(h, "pthread_jit_write_protect_supported_np");
	cpu_number = (int (*)(void))dlsym(h, "pthread_cpu_number_np");
	exiting = (int (*)(void))dlsym(h, "pthread_self_is_exiting_np");

	printf("D7:malloc_options=%llu\n", get_opts());
	set_opts(0);
	p = aligned(16, 16, NULL);
	printf("D7:aligned_alloc_nonnull=%d aligned=%d\n", p != NULL,
	    p != NULL && ((unsigned long)p % 16) == 0);

	printf("D7:jit_supported=%d cpu_number=%d self_exiting=%d\n",
	    jit_supported(), cpu_number(), exiting());

	printf("D7:PROBE11-DONE\n");
	return 0;
}
