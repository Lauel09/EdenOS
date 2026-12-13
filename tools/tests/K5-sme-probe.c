// SPDX-License-Identifier: MPL-2.0
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static void
sme_touch(void)
{
	__asm__ volatile(".arch armv9-a+sme\n\t"
	    "smstart za\n\t"
	    "smstop\n\t" ::: "memory");
}

int
main(void)
{
	pid_t pid = fork();
	if (pid < 0) {
		perror("fork");
		return 1;
	}
	if (pid == 0) {
		signal(SIGILL, SIG_DFL);
		sme_touch();
		_exit(42);
	}
	int status = 0;
	if (waitpid(pid, &status, 0) < 0) {
		perror("waitpid");
		return 1;
	}
	if (WIFEXITED(status)) {
		printf("SMEPROBE-DONE exited=%d\n", WEXITSTATUS(status));
	} else if (WIFSIGNALED(status)) {
		printf("SMEPROBE-DONE signaled=%d\n", WTERMSIG(status));
	} else {
		printf("SMEPROBE-DONE status=0x%x\n", status);
	}
	return 0;
}
