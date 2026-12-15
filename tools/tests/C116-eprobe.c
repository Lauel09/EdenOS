/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C116 eprobe: environment state edges beyond C115-eprobe (value with
 * '=', unsetenv/getenv interplay, environ entry-count deltas),
 * getsubopt tokenisation and wordexp shapes.
 */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wordexp.h>

#include "C116-probe.h"

extern char **environ;

static int
env_count(void)
{
	int n = 0;
	char **e;

	for (e = environ; e && *e; e++)
		n++;
	return n;
}

static void
test_env(void)
{
	const char *v;
	int before, after, r;

	unsetenv("C116X");
	v = getenv("C116X");
	line("env.absent", "%d", v == NULL);
	before = env_count();
	r = setenv("C116X", "a=b=c", 1);
	after = env_count();
	v = getenv("C116X");
	line("env.eqvalue", "%d/%s/%d", r, v ? v : "null", after - before);
	r = setenv("C116X", "", 1);
	v = getenv("C116X");
	line("env.emptyval", "%d/%s/%d", r, v ? v : "null", v != NULL);
	r = unsetenv("C116X");
	after = env_count();
	v = getenv("C116X");
	line("env.unset", "%d/%d/%d", r, v == NULL, before - after);
	r = unsetenv("C116X");
	line("env.unset_again", "%d", r);
	r = unsetenv("C116NOSUCH");
	line("env.unset_missing", "%d", r);
	/* putenv with '=' inside the value portion */
	{
		static char buf[] = "C116Y=p=q";

		r = putenv(buf);
		v = getenv("C116Y");
		line("env.putenv_eq", "%d/%s", r, v ? v : "null");
		buf[6] = 'Z';
		v = getenv("C116Y");
		line("env.putenv_alias", "%s", v ? v : "null");
		unsetenv("C116Y");
	}
	/* name lookup is exact, not prefix */
	setenv("C116LONGNAME", "v", 1);
	line("env.prefix_miss", "%d", getenv("C116LONG") == NULL);
	line("env.prefix_hit", "%d", getenv("C116LONGNAME") != NULL);
	unsetenv("C116LONGNAME");
}

static void
test_getsubopt(void)
{
	char *base = strdup("alpha,beta=gamma,delta");
	char *s = base;
	char **next = &s;
	char *val = NULL;
	char *const opts[] = { "alpha", "beta", "gamma", "delta", NULL };
	int i, r;

	for (i = 0; i < 5; i++) {
		val = NULL;
		r = getsubopt(next, opts, &val);
		line_n("sub.opt%d", i, "%d/%s/%s", r,
		    val ? val : "null", *next ? *next : "null");
	}
	free(base);
	/* unknown token comes back -1 and moves past it */
	base = strdup("zzz,alpha");
	s = base;
	next = &s;
	val = NULL;
	r = getsubopt(next, opts, &val);
	line("sub.unknown", "%d/%s/%s", r, val ? val : "null", *next);
	r = getsubopt(next, opts, &val);
	line("sub.unknown_next", "%d/%s", r, *next ? *next : "null");
	free(base);
	/* empty value after '=' */
	base = strdup("beta=");
	s = base;
	next = &s;
	val = NULL;
	r = getsubopt(next, opts, &val);
	line("sub.emptyval", "%d/%s/%d", r, val ? val : "null",
	    val != NULL && val[0] == 0);
	free(base);
}

static void
test_wordexp(void)
{
	wordexp_t we;
	int er;

	er = wordexp("a b  c", &we, 0);
	line("wx.simple", "%d/%zu/%s/%s/%s", er, we.we_wordc,
	    we.we_wordc > 0 ? we.we_wordv[0] : "-",
	    we.we_wordc > 1 ? we.we_wordv[1] : "-",
	    we.we_wordc > 2 ? we.we_wordv[2] : "-");
	if (er == 0)
		wordfree(&we);
	er = wordexp("a 'b c' d", &we, 0);
	line("wx.quoted", "%d/%zu/%s", er, we.we_wordc,
	    we.we_wordc > 1 ? we.we_wordv[1] : "-");
	if (er == 0)
		wordfree(&we);
	er = wordexp("a 'unterminated", &we, 0);
	line("wx.badquote", "%d", er);
	if (er == 0)
		wordfree(&we);
	er = wordexp("a $(x)", &we, WRDE_NOCMD);
	line("wx.nocmd", "%d", er);
	if (er == 0)
		wordfree(&we);
	er = wordexp("", &we, 0);
	line("wx.empty", "%d/%zu", er, we.we_wordc);
	if (er == 0)
		wordfree(&we);
}

int
main(int argc, char **argv)
{
	test_env();
	test_getsubopt();
	test_wordexp();
	return c116_finish(argc, argv, "C116EP");
}
