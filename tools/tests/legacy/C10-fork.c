/*
 * C10 fork probe: differential host/guest check that fork(2) still runs the
 * user pthread_atfork handlers after the _do_fork(bool) refactor, keeps
 * separate address spaces, and reports the child's exit status.
 * The child records its atfork-child view in the exit code (42 ok, 43 no).
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile int shared_var = 1;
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
	int status = 0;
	pid_t pid;

	pthread_atfork(ap, apa, ac);
	pid = fork();
	if (pid == 0) {
		shared_var = 2;
		_exit(atfork_child_n == 1 ? 42 : 43);
	}
	if (pid < 0) {
		printf("fork failed\n");
		return 1;
	}
	if (waitpid(pid, &status, 0) != pid) {
		printf("waitpid failed\n");
		return 1;
	}
	printf("prepare_in_parent=%d\n", atfork_prepare_n);
	printf("parent_in_parent=%d\n", atfork_parent_n);
	printf("child_in_parent=%d\n", atfork_child_n);
	printf("shared_var=%d\n", shared_var);
	printf("exited=%d status=%d\n", WIFEXITED(status), WIFEXITED(status) ? WEXITSTATUS(status) : -1);
	return 0;
}
