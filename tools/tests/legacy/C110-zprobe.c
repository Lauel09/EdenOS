/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C110 runtime probe: setjmp/longjmp ABI and values, atexit LIFO order in a
 * child, popen/pclose and system status encoding, hsearch, radixsort,
 * insque/remque, lsearch/lfind, setenv/putenv/unsetenv.
 */
#include "C110-probe.h"

#include <errno.h>
#include <locale.h>
#include <search.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

static jmp_buf g_env;
static sigjmp_buf g_senv;
static volatile int g_n;

static int
cmp_str_p(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

struct node { struct node *next; struct node *prev; int v; };

int
main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");

	line("jmp.size", "jmp=%zu sigjmp=%zu",
	    sizeof(jmp_buf), sizeof(sigjmp_buf));
	{
		int r = setjmp(g_env);

		line_n("setjmp.%d", r, "n=%d", (int)g_n);
		if (r == 0) {
			g_n = 1;
			longjmp(g_env, 5);
		}
	}
	g_n = 0;
	{
		int r = setjmp(g_env);

		line_n("setjmp.zero.%d", r, "n=%d", (int)g_n);
		if (r == 0) {
			g_n = 2;
			longjmp(g_env, 0);
		}
	}
	{
		int r = sigsetjmp(g_senv, 1);

		line_n("sigsetjmp.%d", r, "");
		if (r == 0) {
			g_n = 3;
			siglongjmp(g_senv, 7);
		}
	}

	/* atexit handlers run LIFO: collect their order through a pipe */
	{
		int fds[2];
		pid_t pid;
		int st = 0;
		char got[16];
		ssize_t n;

		if (pipe(fds) == 0) {
			pid = fork();
			if (pid == 0) {
				close(fds[0]);
				dup2(fds[1], STDOUT_FILENO);
				close(fds[1]);
				{
					void wr1(void), wr2(void), wr3(void);

					atexit(wr1);
					atexit(wr2);
					atexit(wr3);
				}
				exit(0);
			}
			close(fds[1]);
			n = read(fds[0], got, sizeof got - 1);
			if (n < 0)
				n = 0;
			got[n] = 0;
			close(fds[0]);
			waitpid(pid, &st, 0);
			line("atexit.order", "[%s] status=%d", got,
			    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		}
	}

	/* popen/pclose and system status encoding */
	{
		FILE *p = popen("/bin/sh -c 'printf hi'", "r");
		char out[16];
		size_t n = p ? fread(out, 1, sizeof out - 1, p) : 0;
		int st = p ? pclose(p) : -1;

		out[n] = 0;
		line("popen", "[%s] status=%d", out,
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}
	{
		int st = system("/bin/sh -c 'exit 3'");

		line("system", "status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}

	/* hsearch */
	{
		ENTRY e, *r;

		line("hcreate", "%d", hcreate(16));
		e.key = strdup("alpha");
		e.data = (void *)1;
		r = hsearch(e, ENTER);
		line("hsearch.enter", "ok=%d", r != NULL && r->data == (void *)1);
		e.key = strdup("beta");
		e.data = (void *)2;
		hsearch(e, ENTER);
		e.key = "alpha";
		r = hsearch(e, FIND);
		line("hsearch.find", "data=%ld", r ? (long)r->data : -1L);
		e.key = "gamma";
		r = hsearch(e, FIND);
		line("hsearch.miss", "null=%d", r == NULL);
		hdestroy();
	}

	/* radixsort family */
	{
		const char *v[5] = { "pear", "apple", "fig", "banana", "kiwi" };
		radixsort((const unsigned char **)v, 5, NULL, 0);
		line("radixsort", "%s %s %s %s %s", v[0], v[1], v[2], v[3], v[4]);
		{
			const char *w[5] = { "b2", "a1", "b1", "a2", "c0" };
			sradixsort((const unsigned char **)w, 5, NULL, 0);
			line("sradixsort", "%s %s %s %s %s", w[0], w[1], w[2],
			    w[3], w[4]);
		}
	}

	/* insque/remque */
	{
		struct node a, b, c, *p;

		memset(&a, 0, sizeof a);
		memset(&b, 0, sizeof b);
		memset(&c, 0, sizeof c);
		a.v = 1;
		b.v = 2;
		c.v = 3;
		insque(&a, NULL);
		insque(&b, &a);
		insque(&c, &b);
		{
			char seq[32];
			int o = 0;

			for (p = &a; p; p = p->next)
				o += snprintf(seq + o, sizeof seq - (size_t)o, "%d", p->v);
			line("insque", "[%s]", seq);
		}
		remque(&b);
		{
			char seq[32];
			int o = 0;

			for (p = &a; p; p = p->next)
				o += snprintf(seq + o, sizeof seq - (size_t)o, "%d", p->v);
			line("remque", "[%s]", seq);
		}
	}

	/* lsearch/lfind */
	{
		const char *tab[8] = { "b", "a", "c" };
		size_t n = 3;
		const char *key = "c";

		line("lfind.hit", "off=%ld", (long)((const char **)lfind(&key,
		    tab, &n, sizeof tab[0], cmp_str_p) - tab));
		key = "d";
		line("lfind.miss", "null=%d", lfind(&key, tab, &n,
		    sizeof tab[0], cmp_str_p) == NULL);
		line("lsearch.add", "off=%ld n=%zu", (long)((const char **)lsearch(
		    &key, tab, &n, sizeof tab[0], cmp_str_p) - tab), n);
	}

	/* environment manipulation */
	{
		char pe[] = "C110PE=put";

		line("setenv", "%d", setenv("C110SE", "one", 1));
		line("setenv.get", "%s", getenv("C110SE"));
		line("setenv.over", "%d", setenv("C110SE", "two", 0));
		line("setenv.over.get", "%s", getenv("C110SE"));
		line("putenv", "%d", putenv(pe));
		line("putenv.get", "%s", getenv("C110PE"));
		line("unsetenv", "%d", unsetenv("C110SE"));
		line("unsetenv.get", "null=%d", getenv("C110SE") == NULL);
		unsetenv("C110PE");
	}

	return c110_finish(argc, argv, "C110-Z");
}

void
wr1(void)
{
	write(STDOUT_FILENO, "1", 1);
}

void
wr2(void)
{
	write(STDOUT_FILENO, "2", 1);
}

void
wr3(void)
{
	write(STDOUT_FILENO, "3", 1);
}
