/* SPDX-License-Identifier: MPL-2.0 */
/* SIGSEGV/SIGBUS/SIGPIPE backtrace dylib for the Homebrew gate (no debugger
 * in the guest): DYLD_INSERT_LIBRARIES=/usr/local/lib/libb11bt.dylib <cmd>
 * prints an "B11-BT" backtrace and the faulting pc/lr, then exits 139.
 * libobjc installs its own fatal handlers in a constructor, so a detached
 * thread keeps re-asserting ours for the first 60s of the process. */

#include <execinfo.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/ucontext.h>

static const int sigs[] = { SIGSEGV, SIGBUS, SIGABRT, SIGPIPE, SIGILL };

static void bt_handler(int sig, siginfo_t *si, void *uctx)
{
	void *frames[40];
	int n;
	ucontext_t *uc = (ucontext_t *)uctx;

	dprintf(2, "B11-BT signal=%d addr=%p pc=%p lr=%p\n", sig, si ? si->si_addr : 0,
	    (void *)uc->uc_mcontext->__ss.__pc, (void *)uc->uc_mcontext->__ss.__lr);
	dprintf(2, "B11-BT x0=%p x1=%p x2=%p x3=%p x4=%p x5=%p x6=%p x7=%p\n",
	    (void *)uc->uc_mcontext->__ss.__x[0], (void *)uc->uc_mcontext->__ss.__x[1],
	    (void *)uc->uc_mcontext->__ss.__x[2], (void *)uc->uc_mcontext->__ss.__x[3],
	    (void *)uc->uc_mcontext->__ss.__x[4], (void *)uc->uc_mcontext->__ss.__x[5],
	    (void *)uc->uc_mcontext->__ss.__x[6], (void *)uc->uc_mcontext->__ss.__x[7]);
	dprintf(2, "B11-BT x8=%p x9=%p x19=%p x20=%p x21=%p x22=%p fp=%p sp=%p\n",
	    (void *)uc->uc_mcontext->__ss.__x[8], (void *)uc->uc_mcontext->__ss.__x[9],
	    (void *)uc->uc_mcontext->__ss.__x[19], (void *)uc->uc_mcontext->__ss.__x[20],
	    (void *)uc->uc_mcontext->__ss.__x[21], (void *)uc->uc_mcontext->__ss.__x[22],
	    (void *)uc->uc_mcontext->__ss.__fp, (void *)uc->uc_mcontext->__ss.__sp);
	n = backtrace(frames, 40);
	backtrace_symbols_fd(frames, n, 2);
	_exit(139);
}

static void install_handlers(void)
{
	struct sigaction sa;
	size_t i;

	sa.sa_sigaction = bt_handler;
	sa.sa_flags = SA_SIGINFO;
	sigemptyset(&sa.sa_mask);
	for (i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++)
		sigaction(sigs[i], &sa, NULL);
}

static void *reinstall_loop(void *arg)
{
	int i;

	(void)arg;
	for (i = 0; i < 600; i++) {
		install_handlers();
		usleep(100000);
	}
	return NULL;
}

__attribute__((constructor)) static void bt_init(void)
{
	pthread_t t;

	install_handlers();
	if (pthread_create(&t, NULL, reinstall_loop, NULL) == 0)
		pthread_detach(t);
}
