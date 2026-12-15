/*
 * C29: libsystem_c export gaps vs host SDK .tbd (arm64-macos).
 *
 * Host-probe facts (tools/tests/C29-probe.c, macOS 26.3.1 arm64):
 *   __cxa_thread_atexit(f,arg,dso) returns 0; the destructor runs at
 *   thread exit.  The in-tree implementation in stdlib/FreeBSD/atexit.c
 *   is guarded to __i386__/__x86_64__ only, leaving arm64 without it.
 *   _atexit_receipt() returned NULL from the main executable both
 *   before and after atexit()/__cxa_atexit() registrations.
 *   at_quick_exit handlers run in LIFO order from quick_exit() and
 *   atexit handlers do not run; quick_exit preserves the exit code.
 *   stravis(dst,src,VIS_SAFE) encodes per byte (UTF-8 input becomes
 *   one \M-x group per byte) and returns the output length.
 *   backtrace_async returns a positive count and stores 0 to task_id.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern void _tlv_atexit(void (*)(void *), void *);
extern int __sigsuspend_nocancel(sigset_t);
extern int strvis(char *, const char *, int);
extern int backtrace(void **, int);

#if defined(__arm64__)
/* Superset ABI: 2-arg callers ignore the third register, 3-arg
 * callers (host probe) read the 0 return.  The dso handle is not
 * needed by _tlv_atexit (per-TLV registration in libdyld). */
int
__cxa_thread_atexit(void (*func)(void *), void *arg, void *dso_handle)
{
	(void)dso_handle;
	_tlv_atexit(func, arg);
	return 0;
}
#endif /* __arm64__ */

int
_atexit_receipt(void)
{
	/* darwin/atexit_receipt.c in-tree is an empty file; the host
	 * returns 0 for the main executable (probe above). */
	return 0;
}

/* C11 quick exit: dyld/libc run at_quick_exit handlers LIFO, then
 * terminate without atexit handlers or stdio flushing. */
struct c29_quick_handler {
	void (*func)(void);
	struct c29_quick_handler *next;
};

static struct c29_quick_handler *c29_quick_handlers;

int
at_quick_exit(void (*func)(void))
{
	struct c29_quick_handler *h;

	if (func == NULL)
		return -1;
	h = (struct c29_quick_handler *)malloc(sizeof(*h));
	if (h == NULL)
		return -1;
	h->func = func;
	h->next = c29_quick_handlers;
	c29_quick_handlers = h;
	return 0;
}

void
quick_exit(int status)
{
	struct c29_quick_handler *h;

	for (h = c29_quick_handlers; h != NULL; h = h->next)
		h->func();
	_exit(status);
	__builtin_unreachable();
}

int
stravis(char **outp, const char *src, int flags)
{
	size_t len;
	char *dst;
	int ret;

	if (outp == NULL) {
		errno = EFAULT;
		return -1;
	}
	if (src == NULL)
		src = "";
	len = strlen(src);
	dst = (char *)malloc(len * 4 + 1);
	if (dst == NULL) {
		errno = ENOMEM;
		return -1;
	}
	ret = strvis(dst, src, flags);
	*outp = dst;
	return ret;
}

size_t
backtrace_async(void **array, size_t length, uint32_t *task_id)
{
	int n;

	if (task_id != NULL)
		*task_id = 0;
	if (array == NULL || length == 0) {
		errno = EINVAL;
		return 0;
	}
	n = backtrace(array, (int)length);
	return n > 0 ? (size_t)n : 0;
}

int pause$NOCANCEL(void);

int
pause$NOCANCEL(void)
{
	sigset_t set = 0;

	/* Calling pause() here would recurse via __DARWIN_ALIAS_C(pause);
	 * __sigsuspend_nocancel takes sigset_t by value (syscalls.master 410). */
	sigprocmask(0, NULL, &set);
	return __sigsuspend_nocancel(set);
}
