/*
 * C10 vfork probe: differential host/guest check of vfork(2) semantics.
 * On macOS 26 vfork() is fork(): the child does not share the parent's
 * address space, the parent is not blocked, and user pthread_atfork
 * handlers are skipped. The child _exit's (or execs) as a vfork child must.
 */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile int shared_var = 1;
static volatile int child_seen = 0;
static volatile pid_t child_pid_v = -1;
static volatile pid_t child_ppid_v = -1;
static volatile int atfork_prepare_n = 0;
static volatile int atfork_parent_n = 0;
static volatile int atfork_child_n = 0;

static void
ap(void)
{
	atfork_prepare_n++;
}

static void
apa(void)
{
	atfork_parent_n++;
}

static void
ac(void)
{
	atfork_child_n++;
}

int
main(void)
{
	pid_t parent = getpid();
	struct timeval t0, t1;
	int status = 0;
	long post_ms;
	pid_t pid;

	pthread_atfork(ap, apa, ac);

	gettimeofday(&t0, NULL);
	pid = vfork();
	gettimeofday(&t1, NULL);
	if (pid == 0) {
		child_seen = 1;
		child_pid_v = getpid();
		child_ppid_v = getppid();
		shared_var = 2;
		usleep(200000);
		_exit(7);
	}
	if (pid < 0) {
		printf("vfork errno=%d\n", errno);
		return 1;
	}
	if (waitpid(pid, &status, 0) != pid) {
		printf("waitpid failed errno=%d\n", errno);
		return 1;
	}
	post_ms = (t1.tv_sec - t0.tv_sec) * 1000L + (t1.tv_usec - t0.tv_usec) / 1000L;
	printf("ret_child_zero=%d\n", child_seen);
	printf("child_pid_ne_parent=%d\n", child_pid_v != parent);
	printf("child_ppid_eq_parent=%d\n", child_ppid_v == parent);
	printf("shared_var=%d\n", shared_var);
	printf("exited=%d status=%d\n", WIFEXITED(status), WIFEXITED(status) ? WEXITSTATUS(status) : -1);
	printf("parent_not_blocked=%d\n", post_ms < 150);
	printf("user_atfork_called=%d\n", atfork_prepare_n || atfork_parent_n || atfork_child_n);

	pid = vfork();
	if (pid == 0) {
		execl("/bin/sh", "sh", "-c", "exit 3", (char *)NULL);
		_exit(127);
	}
	waitpid(pid, &status, 0);
	printf("exec_status=%d\n", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
	return 0;
}
