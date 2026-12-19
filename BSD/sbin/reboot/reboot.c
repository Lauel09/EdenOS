/*-
 * Copyright (c) 1980, 1986, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * Extended for EdenOS P7-T6: graceful SIGTERM -> bounded 1s grace -> SIGKILL
 * user process teardown, non-root filesystem unmount, clean HFS+ sync, and
 * clean reboot(2) / halt / poweroff.
 */

#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/reboot.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

#ifndef RB_POWEROFF
#define RB_POWEROFF RB_HALT
#endif

static uint64_t
monotonic_ms(void)
{
	struct timespec ts;
	if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
		return 0;
	}
	return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

static size_t
collect_user_pids(pid_t *out, size_t max_pids, pid_t mypid)
{
	int mib[3] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL };
	size_t len = 0;

	if (sysctl(mib, 3, NULL, &len, NULL, 0) != 0 || len == 0) {
		return 0;
	}
	/* Pad for races while fetching process list. */
	len += len / 4 + sizeof(struct kinfo_proc) * 16;
	struct kinfo_proc *kp = malloc(len);
	if (kp == NULL) {
		return 0;
	}
	if (sysctl(mib, 3, kp, &len, NULL, 0) != 0) {
		free(kp);
		return 0;
	}

	size_t nproc = len / sizeof(struct kinfo_proc);
	size_t count = 0;
	for (size_t i = 0; i < nproc && count < max_pids; i++) {
		pid_t pid = kp[i].kp_proc.p_pid;
		if (pid <= 1 || pid == mypid) {
			continue;
		}
		if (kp[i].kp_proc.p_stat == SZOMB) {
			continue;
		}
		out[count++] = pid;
	}
	free(kp);
	return count;
}

static void
terminate_user_processes(void)
{
	pid_t mypid = getpid();
	pid_t pids[1024];
	size_t count = collect_user_pids(pids, 1024, mypid);

	if (count == 0) {
		return;
	}

	/* Phase 1: send SIGTERM to all user processes (excluding PID 1 and self). */
	for (size_t i = 0; i < count; i++) {
		(void)kill(pids[i], SIGTERM);
	}

	/* Phase 2: poll up to a bounded 1s grace window for clean exit. */
	uint64_t deadline = monotonic_ms() + 1000ULL;
	size_t remaining = count;
	while (remaining > 0 && monotonic_ms() < deadline) {
		usleep(25000); /* 25 ms */
		remaining = collect_user_pids(pids, 1024, mypid);
	}

	/* Phase 3: SIGKILL any remaining stragglers (excluding PID 1 and self). */
	if (remaining > 0) {
		for (size_t i = 0; i < remaining; i++) {
			(void)kill(pids[i], SIGKILL);
		}
		uint64_t kill_deadline = monotonic_ms() + 200ULL;
		while (monotonic_ms() < kill_deadline) {
			if (collect_user_pids(pids, 1024, mypid) == 0) {
				break;
			}
			usleep(10000);
		}
	}
}

static void
unmount_non_root_filesystems(void)
{
	int count = getfsstat(NULL, 0, MNT_NOWAIT);
	if (count <= 0) {
		return;
	}
	size_t bufsize = (size_t)count * sizeof(struct statfs);
	struct statfs *mnts = malloc(bufsize);
	if (mnts == NULL) {
		return;
	}
	count = getfsstat(mnts, (int)bufsize, MNT_NOWAIT);
	if (count <= 0) {
		free(mnts);
		return;
	}

	/* Unmount in reverse mount order, skipping "/" (root HFS+) and "/dev" last. */
	for (int i = count - 1; i >= 0; i--) {
		const char *mnt = mnts[i].f_mntonname;
		if (strcmp(mnt, "/") == 0 || strcmp(mnt, "/dev") == 0) {
			continue;
		}
		if (unmount(mnt, 0) != 0) {
			(void)unmount(mnt, MNT_FORCE);
		}
	}
	free(mnts);
}

int
main(int argc, char *argv[])
{
	const char *prog;
	int ch, howto = RB_AUTOBOOT;
	bool nosync = false;
	bool quick = false;

	prog = strrchr(argv[0], '/');
	prog = prog ? prog + 1 : argv[0];

	if (strcmp(prog, "halt") == 0) {
		howto = RB_HALT;
	} else if (strcmp(prog, "poweroff") == 0) {
		howto = RB_HALT | RB_POWEROFF;
	}

	while ((ch = getopt(argc, argv, "dlnpq")) != -1) {
		switch (ch) {
		case 'd':
			break;
		case 'l':
			break;
		case 'n':
			nosync = true;
			howto |= RB_NOSYNC;
			break;
		case 'p':
			howto |= RB_HALT | RB_POWEROFF;
			break;
		case 'q':
			quick = true;
			howto |= RB_QUICK;
			break;
		default:
			fprintf(stderr, "usage: %s [-dlnpq]\n", prog);
			return 1;
		}
	}

	if (geteuid() != 0) {
		fprintf(stderr, "%s: Operation not permitted\n", prog);
		return 1;
	}

	/* Protect ourselves from signals during shutdown. */
	signal(SIGTERM, SIG_IGN);
	signal(SIGHUP, SIG_IGN);
	signal(SIGINT, SIG_IGN);
	signal(SIGTSTP, SIG_IGN);

	if (!quick && !nosync) {
		/* Quiesce PID 1 (launchd) so KeepAlive daemons do not respawn mid-shutdown. */
		(void)kill(1, SIGTSTP);
		usleep(50000);
		terminate_user_processes();
		sync();
		unmount_non_root_filesystems();
		sync();
		usleep(100000); /* 100 ms settle for HFS+ journal/buffer flush */
		sync();
	} else if (!nosync) {
		sync();
	}

	if (reboot(howto) == -1) {
		perror(prog);
		return 1;
	}

	for (;;) {
		pause();
	}
}
