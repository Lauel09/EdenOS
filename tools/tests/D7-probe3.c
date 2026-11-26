/* D7 batch-3 host/guest parity probe (libsystem_trace SPIs). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern int _os_trace_is_development_build(void);
extern int _os_trace_get_mode_for_pid(unsigned int);
extern int _os_trace_set_mode_for_pid(unsigned int, unsigned int);
extern void _os_trace_set_diagnostic_flags(unsigned int);
extern void *_os_trace_malloc_typed(unsigned long, const char *, int);
extern void *_os_trace_calloc_typed(unsigned long, unsigned long, const char *, int);
extern void *_os_trace_realloc_typed(void *, unsigned long, const char *, int);
extern void *_os_trace_zalloc_typed(unsigned long, const char *, int);

int
main(void)
{
	int dev, mode, setmode;
	void *p;
	char zeroed;

	setbuf(stdout, NULL);

	dev = _os_trace_is_development_build();
	mode = _os_trace_get_mode_for_pid(0);
	setmode = _os_trace_set_mode_for_pid((unsigned int)getpid(), 0);
	_os_trace_set_diagnostic_flags(0);
	printf("D7:trace_dev=%d getmode=%d setmode=%d flags=ok\n",
	    dev, mode, setmode);

	p = _os_trace_malloc_typed(32, "d7", 7);
	printf("D7:malloc_typed_nonnull=%d\n", p != NULL);
	free(p);

	p = _os_trace_calloc_typed(4, 8, "d7", 7);
	zeroed = ((char *)p)[0];
	printf("D7:calloc_typed_nonnull=%d first_zero=%d\n", p != NULL, zeroed == 0);
	free(p);

	p = _os_trace_realloc_typed(malloc(16), 64, "d7", 7);
	printf("D7:realloc_typed_nonnull=%d\n", p != NULL);
	free(p);

	p = _os_trace_zalloc_typed(32, "d7", 7);
	zeroed = ((char *)p)[31];
	printf("D7:zalloc_typed_nonnull=%d last_zero=%d\n", p != NULL, zeroed == 0);
	free(p);

	printf("D7:PROBE3-DONE\n");
	return 0;
}
