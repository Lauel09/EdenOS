/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C110 regex probe: regcomp error codes and regerror text, ERE/BRE matches
 * with groups, REG_NEWLINE/NOTBOL/NOTEOL/STARTEND/PEND/ENHANCED/NOSUB,
 * regex_t ABI fields and regcomp write bounds.
 */
#include "C110-probe.h"

#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <regex.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct rcase {
	const char *name;
	const char *pat;
	int cflags;
	const char *subj;
	int eflags;
	int nmatch;
};

static void
one(const struct rcase *c)
{
	regex_t re;
	regmatch_t pm[4];
	char msg[256];
	int r, i;

	memset(&re, 0, sizeof re);
	for (i = 0; i < 4; i++) {
		pm[i].rm_so = -2;
		pm[i].rm_eo = -2;
	}
	errno = 0;
	r = regcomp(&re, c->pat, c->cflags);
	if (r != 0) {
		memset(msg, 0, sizeof msg);
		regerror(r, &re, msg, sizeof msg);
		line(c->name, "cerr=%d errno=%d msg=[%s]", r, errno, msg);
		return;
	}
	r = regexec(&re, c->subj, (size_t)c->nmatch, pm, c->eflags);
	if (r != 0) {
		line(c->name, "exec=%d nsub=%zu", r, re.re_nsub);
	} else {
		char buf[256];
		int o = 0;

		for (i = 0; i < c->nmatch && i < 4; i++)
			o += snprintf(buf + o, sizeof buf - (size_t)o, "%d:%ld,%ld ",
			    i, (long)pm[i].rm_so, (long)pm[i].rm_eo);
		line(c->name, "exec=0 nsub=%zu %s", re.re_nsub, buf);
	}
	regfree(&re);
}

static void
errtext(int err)
{
	char big[512], small[8];
	size_t need, need0;

	memset(big, 0, sizeof big);
	memset(small, 'Z', sizeof small);
	need = regerror(err, NULL, big, sizeof big);
	need0 = regerror(err, NULL, small, 0);
	regerror(err, NULL, small, 4);
	small[7] = 0;
	line_n("err.%d", err, "need=%zu need0=%zu big=[%s] small=[%s]", need,
	    need0, big, small);
}

int
main(int argc, char **argv)
{
	static const struct rcase cases[] = {
	    { "re.lit", "abc", REG_EXTENDED, "xxabcxx", 0, 1 },
	    { "re.dot", "a.c", REG_EXTENDED, "abc", 0, 1 },
	    { "re.anch", "^abc$", REG_EXTENDED, "abc", 0, 1 },
	    { "re.anch.nl", "^abc$", REG_EXTENDED | REG_NEWLINE, "x\nabc\ny", 0, 1 },
	    { "re.anch.nl2", "^abc$", REG_EXTENDED | REG_NEWLINE, "xabc\ny", 0, 1 },
	    { "re.star", "a*", REG_EXTENDED, "baaac", 0, 2 },
	    { "re.plus", "a+", REG_EXTENDED, "caaab", 0, 2 },
	    { "re.grp", "(ab)+", REG_EXTENDED, "xababab", 0, 3 },
	    { "re.altstar", "(a|b)*", REG_EXTENDED, "abba", 0, 3 },
	    { "re.unmatched", "(a)(b)?", REG_EXTENDED, "a", 0, 3 },
	    { "re.brace", "a{2,3}", REG_EXTENDED, "aaaa", 0, 1 },
	    { "re.alpha", "[[:alpha:]]+", REG_EXTENDED, "12ab34", 0, 1 },
	    { "re.nonalpha", "[^[:digit:]]+", REG_EXTENDED, "12ab34", 0, 1 },
	    { "re.word", "\\<abc\\>", REG_EXTENDED, "x abc y", 0, 1 },
	    { "re.bound", "\\babc\\b", REG_EXTENDED, "x abc y", 0, 1 },
	    { "re.backref", "(a)\\1", REG_EXTENDED, "xaa", 0, 3 },
	    { "re.backref.bre", "(a)\\1", 0, "xaa", 0, 3 },
	    { "re.empty", "", REG_EXTENDED, "abc", 0, 1 },
	    { "re.bad.paren", "(", REG_EXTENDED, "", 0, 1 },
	    { "re.bad.rparen", ")", REG_EXTENDED, "", 0, 1 },
	    { "re.bad.star", "*", REG_EXTENDED, "", 0, 1 },
	    { "re.bad.brack", "[", REG_EXTENDED, "", 0, 1 },
	    { "re.bad.range", "[z-a]", REG_EXTENDED, "", 0, 1 },
	    { "re.bad.esc", "\\", REG_EXTENDED, "", 0, 1 },
	    { "re.bad.count", "a{2,1}", REG_EXTENDED, "", 0, 1 },
	    { "re.bad.lparen", "(a", REG_EXTENDED, "", 0, 1 },
	    { "re.bad.class", "[[:foo:]]", REG_EXTENDED, "", 0, 1 },
	    { "re.bad.subexp", "\\1", REG_EXTENDED, "", 0, 1 },
	    { "re.bad.brace", "a{1", REG_EXTENDED, "", 0, 1 },
	    { "re.icase", "AbC", REG_EXTENDED | REG_ICASE, "xabcx", 0, 1 },
	    { "re.nosub", "(a)(b)", REG_EXTENDED | REG_NOSUB, "ab", 0, 4 },
	    { "re.nmatch0", "(a)(b)", REG_EXTENDED, "ab", 0, 0 },
	    { "re.notbol", "^abc", REG_EXTENDED, "abc", REG_NOTBOL, 1 },
	    { "re.noteol", "abc$", REG_EXTENDED, "abc", REG_NOTEOL, 1 },
	    { "re.startend", "cd", REG_EXTENDED, "ab\0cd", REG_STARTEND, 1 },
	    { "re.enh.d", "\\d+", REG_EXTENDED | REG_ENHANCED, "123", 0, 1 },
	    { "re.enh.d.off", "\\d+", REG_EXTENDED, "123", 0, 1 },
	};
	size_t i;
	regex_t re;
	char raw[sizeof(regex_t) + 64];
	char pend[] = "abcdef";

	setlocale(LC_ALL, "C");

	line("re.size", "sizeof=%zu nsub=%zu endp=%zu g=%zu",
	    sizeof(regex_t), offsetof(regex_t, re_nsub),
	    offsetof(regex_t, re_endp), offsetof(regex_t, re_g));
	for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
		if (strcmp(cases[i].name, "re.startend") == 0) {
			regmatch_t pm;

			pm.rm_so = 3;
			pm.rm_eo = 5;
			memset(&re, 0, sizeof re);
			if (regcomp(&re, cases[i].pat, cases[i].cflags) == 0) {
				int r = regexec(&re, cases[i].subj, 1, &pm,
				    REG_STARTEND);

				line("re.startend", "exec=%d so=%ld eo=%ld", r,
				    (long)pm.rm_so, (long)pm.rm_eo);
				regfree(&re);
			}
			continue;
		}
		one(&cases[i]);
	}

	/* REG_PEND: the pattern ends at re_endp, not at a NUL */
	memset(&re, 0, sizeof re);
	re.re_endp = pend + 3;
	{
		int r = regcomp(&re, pend, REG_EXTENDED | REG_PEND);

		line("re.pend", "cerr=%d nsub=%zu exec=%d", r, re.re_nsub,
		    r == 0 ? regexec(&re, "abc", 0, NULL, 0) : -9);
		if (r == 0)
			regfree(&re);
	}

	/* regcomp must not write past sizeof(regex_t) as the SDK defines it */
	memset(raw, 'Q', sizeof raw);
	{
		int r = regcomp((regex_t *)raw, "(a)(b)(c)", REG_EXTENDED);
		int untouched = 1, j;

		for (j = (int)sizeof(regex_t); j < (int)sizeof raw; j++)
			if (raw[j] != 'Q')
				untouched = 0;
		line("re.guard", "cerr=%d untouched=%d", r, untouched);
		if (r == 0)
			regfree((regex_t *)raw);
	}

	for (i = 1; i <= 17; i++)
		errtext((int)i);
	errtext(0);
	errtext(4096);

	return c110_finish(argc, argv, "C110-R");
}
