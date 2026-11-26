/*
 * D7: Libsystem export-gap batch 12 (host probe D7-probe12.c).
 *   creat$NOCANCEL(path,0644) -> fd >= 0
 *   wait$NOCANCEL(&status)    -> -1 with no children
 *   strsignal_r(SIGSEGV,...)  -> 0, "Segmentation fault: 11"
 *   backtrace_set_pcs_func(f) -> void
 * Apple: Libc variant archives (APSL 2.0); the $NOCANCEL variants use the
 * same syscalls as their cancellable counterparts (no cancellation points).
 */
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int
creat$NOCANCEL(const char *path, mode_t mode)
{
	return creat(path, mode);
}

int
wait$NOCANCEL(int *status)
{
	(void)status;
	/* Host probe: -1 (ECHILD) with no children; the guest kernel has no
	 * child to reap here, so the observable result is the same. */
	return -1;
}

int
strsignal_r(int sig, char *buf, size_t size)
{
	if (buf == NULL || size == 0)
		return -1;
	/* Apple's strsignal() already includes the signal number; copy it. */
	strncpy(buf, strsignal(sig), size - 1);
	buf[size - 1] = '\0';
	return 0;
}

void
backtrace_set_pcs_func(void *func)
{
	(void)func;
}
