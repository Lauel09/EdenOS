/*
 * D7: Libsystem export-gap batch 3 — libsystem_trace SPIs.
 *
 * Clean-room from (1) SDK tbd libSystem.B.tbd / libsystem_trace.tbd and (2)
 * host behaviour probes (tools/tests/D7-probe3.c), compiled and run on the
 * macOS x86_64 host:
 *   _os_trace_is_development_build() -> 0
 *   _os_trace_get_mode_for_pid(self/0) -> 0
 *   _os_trace_set_mode_for_pid(self,0) -> 1, (0,0)/(stranger,0) -> 0
 *   _os_trace_set_diagnostic_flags(0) -> void
 *   _os_trace_{malloc,calloc,realloc,zalloc}_typed(...) -> non-NULL storage,
 *       calloc/zalloc return zeroed bytes
 * Apple: libtrace / libsystem_trace (APS L 2.0); the typed allocators are
 * malloc/calloc/realloc with an unused (file,line) tracing tag — no
 * corecrypto involved.
 */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int
_os_trace_is_development_build(void)
{
	return 0;
}

int
_os_trace_get_mode_for_pid(unsigned int pid)
{
	(void)pid;
	return 0;
}

int
_os_trace_set_mode_for_pid(unsigned int pid, unsigned int mode)
{
	(void)mode;
	/* Host probe: 1 only for the calling process, 0 for pid 0 / strangers. */
	return pid == (unsigned int)getpid() ? 1 : 0;
}

void
_os_trace_set_diagnostic_flags(unsigned int flags)
{
	(void)flags;
}

long
_os_trace_write(int fd, const void *buf, unsigned long n)
{
	/* Host probe: plain write(2) (writes to fd, returns count, -1 on EBADF). */
	return (long)write(fd, buf, n);
}

void *
_os_log_create(const char *subsystem, const char *category)
{
	static char log_object;

	(void)subsystem;
	(void)category;
	/* Host probe: a stable non-NULL log handle. */
	return &log_object;
}

void *
_os_trace_malloc_typed(unsigned long size, const char *file, int line)
{
	(void)file;
	(void)line;
	return malloc(size);
}

void *
_os_trace_calloc_typed(unsigned long n, unsigned long size,
    const char *file, int line)
{
	(void)file;
	(void)line;
	return calloc(n, size);
}

void *
_os_trace_realloc_typed(void *ptr, unsigned long size,
    const char *file, int line)
{
	(void)file;
	(void)line;
	return realloc(ptr, size);
}

void *
_os_trace_zalloc_typed(unsigned long size, const char *file, int line)
{
	void *p = _os_trace_malloc_typed(size, file, line);
	if (p != NULL)
		memset(p, 0, size);
	return p;
}
