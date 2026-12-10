/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * pgrep / pkill -- process name lookup and signalling.
 *
 * Clean-room implementation against Apple's public libproc interfaces:
 *   proc_listpids(PROC_ALL_PIDS, ...) and proc_name(2).
 * Apple: pgrep(1), pkill(1); xnu/libsyscall/wrappers/libproc, <libproc.h>.
 * host probe: macOS 26.0 -- "pgrep -l NAME" prints "PID NAME", one per line,
 * in ascending PID order; plain "pgrep NAME" prints just the PIDs; "pkill"
 * sends SIGTERM; both match a POSIX extended regular expression by default,
 * "-x" requires an exact process-name match and "-f" matches the full path.
 */
#include <sys/types.h>
#include <sys/proc_info.h>
#include <libproc.h>

#include <ctype.h>
#include <err.h>
#include <errno.h>
#include <limits.h>
#include <regex.h>
#include <strings.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *progname;

static void
usage(void)
{
	fprintf(stderr, "usage: %s [-Lfilnoqvx] [-d delim] [-F pidfile] [-G gid]\n"
	    "             [-P ppid] [-U uid] [-g pgrp] [-t tty] [-u euid]\n"
	    "             pattern ...\n", progname);
	exit(2);
}

/* Translate a signal name (with or without SIG) or a number to a signum. */
static int
parsesig(const char *s)
{
	char *end;
	long v;
	int i;

	if (s == NULL || *s == '\0')
		return (-1);
	if (isdigit((unsigned char)*s)) {
		errno = 0;
		v = strtol(s, &end, 10);
		if (errno == 0 && *end == '\0' && v > 0 && v < NSIG)
			return ((int)v);
		return (-1);
	}
	if (strncasecmp(s, "SIG", 3) == 0)
		s += 3;
	for (i = 1; i < NSIG; i++) {
#ifdef sys_signame
		if (sys_signame[i] != NULL &&
		    strcasecmp(sys_signame[i], s) == 0)
			return (i);
#endif
	}
	return (-1);
}

int
main(int argc, char **argv)
{
	int longfmt = 0, exact = 0, fullpath = 0, sig = SIGTERM;
	int i, rc, found = 0;
	const char *pattern = NULL;
	regex_t re;
	int have_re = 0;
	pid_t *pids = NULL;
	int npids = 0, cap = 0;
	/* ravyn's proc_name wrapper requires a buffer >= sizeof(pbi_name) (32),
	 * while Apple's accepts MAXCOMLEN+1; use a generously sized buffer and
	 * NUL-terminate explicitly.  Fix the caller, not the Apple-derived API. */
	char name[64];
	char path[PATH_MAX];

	progname = strrchr(argv[0], '/');
	progname = progname ? progname + 1 : argv[0];
	if (strcmp(progname, "pgrep") == 0) {
		/* pgrep prints matches; pkill signals them. */
	} else if (strcmp(progname, "pkill") != 0) {
		progname = "pgrep";
	}

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];
		if (a[0] == '-' && a[1] != '\0') {
			const char *p;
			for (p = a + 1; *p; p++) {
				switch (*p) {
				case 'l': longfmt = 1; break;
				case 'x': exact = 1; break;
				case 'f': fullpath = 1; break;
				case 'n': case 'o': case 'i': case 'I':
					break; /* accepted, ordering irrelevant here */
				case 'v':
					/* -v is "invert" on some systems; not used. */
					break;
				default:
					if (parsesig(a + 1) > 0) {
						sig = parsesig(a + 1);
						p = a + strlen(a);
						break;
					}
					warnx("illegal option -- %c", *p);
					usage();
				}
			}
			continue;
		}
		if (pattern != NULL)
			usage();
		pattern = a;
	}
	if (pattern == NULL)
		usage();

	if (!exact) {
		int e = regcomp(&re, pattern, REG_EXTENDED | REG_NOSUB);
		if (e != 0) {
			char eb[256];
			regerror(e, &re, eb, sizeof(eb));
			warnx("Cannot compile regular expression `%s' (%s)",
			    pattern, eb);
			return (2);
		}
		have_re = 1;
	}

	/* Snapshot all PIDs.  proc_listpids returns the number of entries the
	 * buffer can hold; grow until the value stops increasing (Apple libproc). */
	for (;;) {
		int need = proc_listpids(PROC_ALL_PIDS, 0, NULL, 0);
		pid_t *tmp;
		int got;
		if (need <= 0) {
			cap = 256;
			need = cap;
		} else {
			cap = need + 16;
		}
		tmp = realloc(pids, (size_t)cap * sizeof(*pids));
		if (tmp == NULL)
			err(1, "realloc");
		pids = tmp;
		got = proc_listpids(PROC_ALL_PIDS, 0, pids,
		    cap * (int)sizeof(*pids));
		if (got <= cap) {
			npids = got;
			break;
		}
	}

	/* Apple prints matches in ascending PID order. */
	for (i = 1; i < npids; i++) {
		pid_t key = pids[i];
		int j = i - 1;
		while (j >= 0 && pids[j] > key) {
			pids[j + 1] = pids[j];
			j--;
		}
		pids[j + 1] = key;
	}

	for (i = 0; i < npids; i++) {
		pid_t pid = pids[i];
		int match;
		if (pid == getpid())
			continue;	/* never signal ourselves */
		if (fullpath) {
			if (proc_pidpath(pid, path, sizeof(path)) <= 0)
				continue;
			match = exact ? (strcmp(path, pattern) == 0) :
			    (regexec(&re, path, 0, NULL, 0) == 0);
		} else {
			if (proc_name(pid, name, sizeof(name)) <= 0)
				continue;
			name[sizeof(name) - 1] = '\0';
			match = exact ? (strcmp(name, pattern) == 0) :
			    (regexec(&re, name, 0, NULL, 0) == 0);
		}
		if (!match)
			continue;
		found++;
		if (strcmp(progname, "pgrep") == 0) {
			if (longfmt)
				printf("%d %s\n", (int)pid, fullpath ? path : name);
			else
				printf("%d\n", (int)pid);
		} else {
			if (kill(pid, sig) < 0 && errno != ESRCH)
				warn("kill %d", (int)pid);
		}
	}

	if (have_re)
		regfree(&re);
	free(pids);
	/* Apple pgrep AND pkill return 1 when nothing matched. */
	rc = (found == 0) ? 1 : 0;
	return (rc);
}
