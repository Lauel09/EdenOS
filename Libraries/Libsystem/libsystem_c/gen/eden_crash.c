/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenOS crash diagnostics.
 *
 * Installed for every process from libsystem_c: on a fatal signal, print the
 * signal name, fault address and up to 12 stack frames (image+offset) to
 * stderr (the serial console in the guest), once per process, then re-raise
 * the signal with its default disposition.
 */

#include <dlfcn.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/ucontext.h>
#include <unistd.h>

#define EDEN_CRASH_FRAMES 12
#define EDEN_CRASH_ALTSTACK_SIZE (64 * 1024)
#define EDEN_CRASH_MAX_STACK ((uintptr_t)16 * 1024 * 1024)

static char _eden_crash_altstack[EDEN_CRASH_ALTSTACK_SIZE];
static volatile int _eden_crash_claimed;

static void
_eden_crash_write(int fd, const char *s, size_t n)
{
	while (n > 0) {
		ssize_t w = write(fd, s, n);
		if (w <= 0) {
			return;
		}
		s += w;
		n -= (size_t)w;
	}
}

static void
_eden_crash_puts(int fd, const char *s)
{
	_eden_crash_write(fd, s, strlen(s));
}

static void
_eden_crash_hex(int fd, uintptr_t v)
{
	static const char digits[] = "0123456789abcdef";
	char buf[2 + sizeof(v) * 2];
	size_t i = sizeof(buf);

	do {
		buf[--i] = digits[v & 0xf];
		v >>= 4;
	} while (v != 0);
	buf[--i] = 'x';
	buf[--i] = '0';
	_eden_crash_write(fd, buf + i, sizeof(buf) - i);
}

static void
_eden_crash_dec(int fd, unsigned int v)
{
	char buf[12];
	size_t i = sizeof(buf);

	do {
		buf[--i] = (char)('0' + v % 10);
		v /= 10;
	} while (v != 0);
	_eden_crash_write(fd, buf + i, sizeof(buf) - i);
}

static const char *
_eden_crash_signame(int sig)
{
	switch (sig) {
	case SIGSEGV: return "SIGSEGV";
	case SIGBUS:  return "SIGBUS";
	case SIGILL:  return "SIGILL";
	case SIGFPE:  return "SIGFPE";
	case SIGABRT: return "SIGABRT";
	case SIGTRAP: return "SIGTRAP";
	default:      return "SIG?";
	}
}

static int
_eden_crash_has_addr(int sig)
{
	return sig == SIGSEGV || sig == SIGBUS || sig == SIGILL || sig == SIGFPE;
}

static void
_eden_crash_frame(int fd, int index, uintptr_t pc)
{
	Dl_info info;
	const char *image = "?";
	uintptr_t offset = pc;

	if (pc != 0 && dladdr((void *)pc, &info) != 0) {
		if (info.dli_fname != NULL) {
			const char *slash = strrchr(info.dli_fname, '/');
			image = slash != NULL ? slash + 1 : info.dli_fname;
		}
		if (info.dli_fbase != NULL) {
			offset = pc - (uintptr_t)info.dli_fbase;
		}
	}
	_eden_crash_puts(fd, "[EDEN-FATAL] frame ");
	_eden_crash_dec(fd, (unsigned int)index);
	_eden_crash_puts(fd, " ");
	_eden_crash_puts(fd, image);
	_eden_crash_puts(fd, "+");
	_eden_crash_hex(fd, offset);
	_eden_crash_puts(fd, "\n");
}

static void
_eden_crash_handler(int sig, siginfo_t *si, void *context)
{
	if (__sync_bool_compare_and_swap(&_eden_crash_claimed, 0, 1)) {
		ucontext_t *uc = (ucontext_t *)context;
		uintptr_t pc = 0, sp = 0, fp = 0;
		int fd = STDERR_FILENO;

#if defined(__arm64__)
		if (uc != NULL && uc->uc_mcontext != NULL) {
			pc = (uintptr_t)uc->uc_mcontext->__ss.__pc;
			sp = (uintptr_t)uc->uc_mcontext->__ss.__sp;
			fp = (uintptr_t)uc->uc_mcontext->__ss.__fp;
		}
#elif defined(__x86_64__)
		if (uc != NULL && uc->uc_mcontext != NULL) {
			pc = (uintptr_t)uc->uc_mcontext->__ss.__rip;
			sp = (uintptr_t)uc->uc_mcontext->__ss.__rsp;
			fp = (uintptr_t)uc->uc_mcontext->__ss.__rbp;
		}
#else
		(void)uc;
#endif

		_eden_crash_puts(fd, "[EDEN-FATAL] signal=");
		_eden_crash_puts(fd, _eden_crash_signame(sig));
		_eden_crash_puts(fd, "(");
		_eden_crash_dec(fd, (unsigned int)sig);
		_eden_crash_puts(fd, ") addr=");
		if (si != NULL && _eden_crash_has_addr(sig)) {
			_eden_crash_hex(fd, (uintptr_t)si->si_addr);
		} else {
			_eden_crash_puts(fd, "-");
		}
		_eden_crash_puts(fd, "\n");

		for (int i = 0; i < EDEN_CRASH_FRAMES; i++) {
			_eden_crash_frame(fd, i, pc);
			if (fp == 0 || (fp & (sizeof(uintptr_t) - 1)) != 0 ||
			    fp < sp || fp >= sp + EDEN_CRASH_MAX_STACK) {
				break;
			}
			const uintptr_t *record = (const uintptr_t *)fp;
			uintptr_t next_fp = record[0];
			uintptr_t return_pc = record[1];
			if (next_fp <= fp || return_pc == 0) {
				break;
			}
			fp = next_fp;
			pc = return_pc;
		}
	}

	struct sigaction dfl;
	memset(&dfl, 0, sizeof(dfl));
	dfl.sa_handler = SIG_DFL;
	sigemptyset(&dfl.sa_mask);
	sigaction(sig, &dfl, NULL);

	sigset_t unblock;
	sigemptyset(&unblock);
	sigaddset(&unblock, sig);
	sigprocmask(SIG_UNBLOCK, &unblock, NULL);

	raise(sig);
	_exit(128 + sig);
}

static void
_eden_crash_install(int sig)
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = _eden_crash_handler;
	sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
	sigemptyset(&sa.sa_mask);
	sigaction(sig, &sa, NULL);
}

/*
 * Called from _libc_initializer(): a constructor here would make dyld refuse
 * the image ("initializer ... that does not link with libSystem.dylib").
 */
void
_eden_crash_init(void)
{
	stack_t ss;

	ss.ss_sp = _eden_crash_altstack;
	ss.ss_size = sizeof(_eden_crash_altstack);
	ss.ss_flags = 0;
	sigaltstack(&ss, NULL);

	_eden_crash_install(SIGSEGV);
	_eden_crash_install(SIGBUS);
	_eden_crash_install(SIGILL);
	_eden_crash_install(SIGFPE);
	_eden_crash_install(SIGABRT);
	_eden_crash_install(SIGTRAP);
}
