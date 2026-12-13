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

/* Apple /bin/kill -l prints the signal NAME for each numeric argument.
 * The standalone /bin/kill already does this (BSD/bin/kill/kill.c); the
 * shell builtin shim must too. */
static const char *
signame(int num)
{
	size_t i;

	for (i = 0; i < sizeof(sigmap) / sizeof(sigmap[0]); i++) {
		if (sigmap[i].num == num)
			return (sigmap[i].name);
	}
	return (NULL);
}

int
killcmd(int argc, char **argv)
{
	int numsig = SIGTERM;
	int errors = 0;
	int list = 0;
	int i;
	pid_t pid;
	char *ep;

	/* Manual parse: libc getopt globals (optind/place) persist across
	 * builtin invocations in this process, so "kill -0 pid" misparsed
	 * into kill(pid, SIGTERM) on later calls. Support -0, -9, -NAME,
	 * -s NAME, -s NUM and -l like the standalone /bin/kill. */
	for (i = 1; i < argc; i++) {
		const char *a = argv[i];
		const char *sigstr;
		int n;

		if (a[0] != '-' || a[1] == '\0')
			break;
		if (strcmp(a, "--") == 0) {
			i++;
			break;
		}
		if (strcmp(a, "-l") == 0) {
			list = 1;
			continue;
		}
		if (strcmp(a, "-s") == 0) {
			if (++i >= argc) {
				fprintf(stderr,
				    "usage: kill [-s signal] pid ...\n");
				return (2);
			}
			sigstr = argv[i];
		} else if (a[1] == 's' && a[2] != '\0' && signum(a + 1) < 0) {
			sigstr = a + 2;
		} else {
			sigstr = a + 1;
		}
		n = signum(sigstr);
		if (n < 0) {
			long v = strtol(sigstr, &ep, 10);

			if (*sigstr == '\0' || *ep != '\0' ||
			    v < 0 || v >= NSIG) {
				fprintf(stderr, "kill: %s: invalid "
				    "signal specification\n", sigstr);
				return (2);
			}
			n = (int)v;
		}
		numsig = n;
	}
	argc -= i;
	argv += i;

	if (list) {
		for (; *argv != NULL; argv++) {
			const char *name;
			long n = strtol(*argv, &ep, 10);

			if (**argv == '\0' || *ep != '\0' || n <= 0 ||
			    (name = signame((int)n)) == NULL) {
				fprintf(stderr,
				    "kill: %s: invalid signal specification\n",
				    *argv);
				errors = 1;
				continue;
			}
			/* sh runs builtins in a subshell that exits via _exit();
			 * stdio must be flushed here or the name is lost. */
			printf("%s\n", name);
			fflush(stdout);
		}
		return (errors ? 2 : 0);
	}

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
