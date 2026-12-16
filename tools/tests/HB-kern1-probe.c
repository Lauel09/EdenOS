// SPDX-License-Identifier: MPL-2.0
// HB-kern1 probe: differential verification of Phase 1 kernel parity batch + tzdata.
#include <aio.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/ptrace.h>
#include <time.h>
#include <unistd.h>

#ifndef MADV_ZERO
#define MADV_ZERO 11
#endif
#ifndef MAP_32BIT
#define MAP_32BIT 0x8000
#endif

static char *g_alt;
static size_t g_altsz;
static volatile int g_onstack;

static void
onstack_handler(int sig)
{
	char local;
	uintptr_t p = (uintptr_t)&local;
	uintptr_t lo = (uintptr_t)g_alt;
	(void)sig;
	if (p >= lo && p < lo + g_altsz)
		g_onstack = 1;
}

int
main(void)
{
	int fails = 0;

	/* 1. aio lio_listio LIO_WAIT with SIGEV_NONE */
	{
		char path[] = "/tmp/hb-aio-XXXXXX";
		int fd = mkstemp(path);
		char buf[4] = {0};
		struct aiocb cb;
		struct aiocb *list[1] = { &cb };
		struct sigevent sev;
		int r = -1, e = 0;

		if (fd >= 0) {
			(void)write(fd, "abc", 3);
			memset(&cb, 0, sizeof(cb));
			cb.aio_fildes = fd;
			cb.aio_buf = buf;
			cb.aio_nbytes = 3;
			cb.aio_offset = 0;
			cb.aio_lio_opcode = LIO_READ;
			cb.aio_sigevent.sigev_notify = SIGEV_NONE;
			memset(&sev, 0, sizeof(sev));
			sev.sigev_notify = SIGEV_NONE;
			errno = 0;
			r = lio_listio(LIO_WAIT, list, 1, &sev);
			e = errno;
			close(fd);
			unlink(path);
		}
		int ok = (r == 0 && e == 0 && memcmp(buf, "abc", 3) == 0);
		printf("HB-KERN1 CHECK aio_lio_wait_none %s r=%d errno=%d eq=%d\n",
		    ok ? "PASS" : "FAIL", r, e, memcmp(buf, "abc", 3) == 0);
		if (!ok) fails++;
	}

	/* 2. mmap MAP_32BIT -> ENOMEM on arm64 */
	{
		size_t pg = (size_t)getpagesize();
		errno = 0;
		void *p = mmap(NULL, pg, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE | MAP_32BIT, -1, 0);
		int e = errno;
		int ok = (p == MAP_FAILED && e == ENOMEM);
		if (p != MAP_FAILED)
			munmap(p, pg);
		printf("HB-KERN1 CHECK mmap_map32 %s ok=%d errno=%d\n",
		    ok ? "PASS" : "FAIL", ok, e);
		if (!ok) fails++;
	}

	/* 3. madvise MADV_ZERO (11) */
	{
		size_t pg = (size_t)getpagesize();
		char *p = mmap(NULL, pg, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		int r = -1, e = 0, z = 0;
		if (p != MAP_FAILED) {
			p[0] = 9;
			p[pg - 1] = 7;
			errno = 0;
			r = madvise(p, pg, MADV_ZERO);
			e = errno;
			z = (p[0] == 0 && p[pg - 1] == 0);
			munmap(p, pg);
		}
		int ok = (r == 0 && z == 1);
		printf("HB-KERN1 CHECK madv_zero %s r=%d errno=%d zeroed=%d\n",
		    ok ? "PASS" : "FAIL", r, e, z);
		if (!ok) fails++;
	}

	/* 4. mach_port_request_notification MACH_PORT_NULL / NO_SENDERS -> KERN_INVALID_ARGUMENT (4) */
	{
		mach_port_t prev = MACH_PORT_NULL;
		kern_return_t kr = mach_port_request_notification(mach_task_self(),
		    MACH_PORT_NULL, MACH_NOTIFY_NO_SENDERS, 0, MACH_PORT_NULL,
		    MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
		int ok = (kr == KERN_INVALID_ARGUMENT);
		printf("HB-KERN1 CHECK mnotify_null %s kr=%d\n",
		    ok ? "PASS" : "FAIL", kr);
		if (!ok) fails++;
	}

	/* 5. ptrace PT_ATTACH self -> EINVAL (22), not ENOTSUP (45) */
	{
		errno = 0;
		int r = ptrace(PT_ATTACH, getpid(), 0, 0);
		int e = errno;
		int ok = (r == -1 && e == EINVAL);
		printf("HB-KERN1 CHECK ptrace_attach_self %s r=%d errno=%d\n",
		    ok ? "PASS" : "FAIL", r, e);
		if (!ok) fails++;
	}

	/* 6. SA_ONSTACK signal delivery */
	{
		stack_t st;
		struct sigaction sa;
		g_altsz = 64 * 1024;
		g_alt = malloc(g_altsz);
		g_onstack = 0;
		memset(&st, 0, sizeof(st));
		st.ss_sp = g_alt;
		st.ss_size = g_altsz;
		sigaltstack(&st, NULL);
		memset(&sa, 0, sizeof(sa));
		sa.sa_handler = onstack_handler;
		sigemptyset(&sa.sa_mask);
		sa.sa_flags = SA_ONSTACK;
		sigaction(SIGUSR1, &sa, NULL);
		raise(SIGUSR1);
		int ok = (g_onstack == 1);
		printf("HB-KERN1 CHECK sa_onstack %s in_alt=%d\n",
		    ok ? "PASS" : "FAIL", g_onstack);
		if (!ok) fails++;
		free(g_alt);
	}

	/* 7. tzdata /var/db/timezone/zoneinfo */
	{
		time_t t = 1710000000; /* 2024-03-09 16:00:00 UTC -> EST -18000 */
		struct tm tm;
		setenv("TZ", ":America/New_York", 1);
		tzset();
		localtime_r(&t, &tm);
		int ok = (tm.tm_gmtoff == -18000 && tm.tm_hour == 11);
		printf("HB-KERN1 CHECK tzdata_ny %s off=%ld hour=%d\n",
		    ok ? "PASS" : "FAIL", tm.tm_gmtoff, tm.tm_hour);
		if (!ok) fails++;
	}

	if (fails == 0) {
		printf("HB-KERN1-PASS\n");
		return 0;
	}
	printf("HB-KERN1-FAIL fails=%d\n", fails);
	return 1;
}
