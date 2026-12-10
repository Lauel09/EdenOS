/*
 * D7: Libsystem export-gap batch 10 — Libc symbols.
 *
 * Clean-room from (1) SDK headers (string.h, stdlib.h, signal.h, unistd.h)
 * and (2) host behaviour probes (tools/tests/D7-probe10.c):
 *   strchrnul("abc",'b') - "abc" == 1; ('z') == 3
 *   getenv_copy_np returns a malloc'd copy of the variable
 *   environ_lock_np/unlock_np are void no-ops
 *   bsd_signal returns a usable handler (not SIG_ERR)
 *   brk(NULL) == (void*)-1 with ENOMEM  [Apple OSS Libc emulated/brk.c]
 * Apple: Libc (APSL 2.0); brk logic ported from the in-tree Apple OSS copy.
 */
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

char *
strchrnul(const char *s, int c)
{
	while (*s != '\0' && *s != (char)c)
		s++;
	return __DECONST(char *, s);
}

char *
getenv_copy_np(const char *name)
{
	const char *value = getenv(name);

	return value != NULL ? strdup(value) : NULL;
}

void
environ_lock_np(void)
{
}

void
environ_unlock_np(void)
{
}

void (*
bsd_signal(int sig, void (*handler)(int)))(int)
{
	return signal(sig, handler);
}

void *
brk(const void *addr)
{
	(void)addr;
	errno = ENOMEM;
	return (void *)-1;
}
