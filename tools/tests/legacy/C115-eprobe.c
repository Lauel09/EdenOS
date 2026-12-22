/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C115 environment probe: setenv/putenv/unsetenv/getenv edge cases
 * left by C110 (NULL and empty names, '=' in the name, overwrite
 * flag semantics, putenv without '=', empty values, sequential
 * state). Statements are strictly sequenced so evaluation order
 * can never leak between checks. Names that could exist in the
 * harness environment are unset first; the NULL-value forms crash
 * the host and are not probed.
 */
#include "C115-probe.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern char **environ;

static const char *
env_or_null(const char *name)
{
	const char *v = getenv(name);

	return v != NULL ? v : "null";
}

static int
env_count_with(const char *prefix)
{
	size_t plen = strlen(prefix);
	int n = 0;
	char **e;

	for (e = environ; e != NULL && *e != NULL; e++)
		if (strncmp(*e, prefix, plen) == 0)
			n++;
	return n;
}

int
main(int argc, char **argv)
{
	char pe1[] = "C115E_A=one";
	char pe2[] = "C115E_B";
	char pe3[] = "C115E_A=two";
	int r;

	unsetenv("C115E_A");
	unsetenv("C115E_B");
	unsetenv("C115E_C");

	/* NULL / empty / '=' names */
	errno = 0;
	r = setenv(NULL, "v", 1);
	line("v.setenv_nullname", "%d/%d", r, errno);
	errno = 0;
	r = setenv("", "v", 1);
	line("v.setenv_emptyname", "%d/%d", r, errno);
	errno = 0;
	r = setenv("C115E=X", "v", 1);
	line("v.setenv_eqname", "%d/%d", r, errno);
	line_str("v.getenv_eqname", env_or_null("C115E=X"));
	line_str("v.getenv_eqname_head", env_or_null("C115E"));
	errno = 0;
	r = unsetenv(NULL);
	line("v.unsetenv_null", "%d/%d", r, errno);
	errno = 0;
	r = unsetenv("");
	line("v.unsetenv_empty", "%d/%d", r, errno);
	errno = 0;
	r = unsetenv("C115E=X");
	line("v.unsetenv_eqname", "%d/%d", r, errno);

	/* overwrite flag semantics, sequenced */
	r = setenv("C115E_A", "v1", 0);
	line("v.set1", "%d/%s", r, env_or_null("C115E_A"));
	r = setenv("C115E_A", "v2", 0);
	line("v.set_nooverwrite", "%d/%s", r, env_or_null("C115E_A"));
	r = setenv("C115E_A", "v2", 1);
	line("v.set_overwrite", "%d/%s", r, env_or_null("C115E_A"));
	r = setenv("C115E_A", "", 1);
	line_str("v.set_emptyval", env_or_null("C115E_A"));
	line("v.set_emptyval_nonnull", "%d", getenv("C115E_A") != NULL);

	/* putenv forms */
	errno = 0;
	r = putenv(pe2);
	line("v.putenv_noeq", "%d/%d/%s", r, errno, env_or_null("C115E_B"));
	r = putenv(pe1);
	line("v.putenv_a1", "%d/%s", r, env_or_null("C115E_A"));
	r = putenv(pe3);
	line("v.putenv_a2_replaces", "%d/%s", r, env_or_null("C115E_A"));
	pe3[8] = 'X';
	line("v.putenv_string_mutated", "%s", env_or_null("C115E_A"));
	line("v.count_a_entries", "%d", env_count_with("C115E_A="));

	/* unsetenv state transitions */
	r = unsetenv("C115E_A");
	line("v.unset_a", "%d/%s/%d", r, env_or_null("C115E_A"),
	    env_count_with("C115E_A="));
	r = unsetenv("C115E_A");
	line("v.unset_a_again", "%d/%s", r, env_or_null("C115E_A"));
	r = setenv("C115E_C", "see", 1);
	line("v.set_c", "%d/%s", r, env_or_null("C115E_C"));
	r = unsetenv("C115E_C");
	line("v.unset_c", "%d/%s", r, env_or_null("C115E_C"));

	/* getprogname-free sanity: a freshly set pair is found by name */
	line_str("v.final_b", env_or_null("C115E_B"));

	return c115_finish(argc, argv, "C115-E");
}
