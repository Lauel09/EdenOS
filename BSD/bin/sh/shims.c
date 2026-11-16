#include "shims.h"
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <strings.h>

struct sigmap {
	const char *name;
	int num;
};

static const struct sigmap sigmap[] = {
	{ "HUP",	SIGHUP },
	{ "INT",	SIGINT },
	{ "QUIT",	SIGQUIT },
	{ "ILL",	SIGILL },
	{ "TRAP",	SIGTRAP },
	{ "ABRT",	SIGABRT },
	{ "BUS",	SIGBUS },
	{ "FPE",	SIGFPE },
	{ "KILL",	SIGKILL },
	{ "USR1",	SIGUSR1 },
	{ "SEGV",	SIGSEGV },
	{ "USR2",	SIGUSR2 },
	{ "PIPE",	SIGPIPE },
	{ "ALRM",	SIGALRM },
	{ "TERM",	SIGTERM },
	{ "CHLD",	SIGCHLD },
	{ "CONT",	SIGCONT },
	{ "STOP",	SIGSTOP },
	{ "TSTP",	SIGTSTP },
	{ "TTIN",	SIGTTIN },
	{ "TTOU",	SIGTTOU },
};

static int
signum(const char *name)
{
	const char *s = name;
	size_t i;

	if (strncasecmp(s, "SIG", 3) == 0)
		s += 3;
	for (i = 0; i < sizeof(sigmap) / sizeof(sigmap[0]); i++) {
		if (strcasecmp(sigmap[i].name, s) == 0)
			return (sigmap[i].num);
	}
	return (-1);
}

int
killcmd(int argc, char **argv)
{
	int numsig = SIGTERM;
	int errors = 0;
	int ch;
	pid_t pid;
	char *ep;

	while ((ch = getopt(argc, argv, "s:")) != -1) {
		switch (ch) {
		case 's':
			numsig = signum(optarg);
			if (numsig < 0)
				return (2);
			break;
		default:
			fprintf(stderr, "usage: kill [-s signal] pid ...\n");
			return (2);
		}
	}
	argc -= optind;
	argv += optind;

	if (argc == 0) {
		fprintf(stderr, "usage: kill [-s signal] pid ...\n");
		return (2);
	}

	for (; *argv != NULL; argc--, argv++) {
		pid = (pid_t)strtol(*argv, &ep, 10);
		if (**argv == '\0' || *ep != '\0') {
			fprintf(stderr, "kill: illegal process id: %s\n", *argv);
			errors = 1;
			continue;
		}
		if (kill(pid, numsig) == -1) {
			fprintf(stderr, "kill: %s: %s\n", *argv, strerror(errno));
			errors = 1;
		}
	}
	return (errors ? 1 : 0);
}

void printfcmd(void)
{
}

void testcmd(void)
{
}

char *
strchrnul(char * s, char ch)
{
	char * result = strchr(s, ch);
	if (!result)
		return &s[strlen(s)];
	return result;
}

int
eaccess(const char *p, int mode)
{
	return access(p, mode);
}

void *
reallocarray(void * p, size_t n, size_t size)
{
	return realloc(p, n * size);
}

int
qsort_s(void * base, size_t nmemb, size_t size, fn_t * compar, void * thunk)
{
	if (nmemb > RSIZE_MAX || size > RSIZE_MAX)
		return EINVAL;
	if (nmemb > 0 && compar == NULL)
		return EINVAL;
	//qsort_r(base, nmemb, size, compar, thunk);
	return 0;
}
