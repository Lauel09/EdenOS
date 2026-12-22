/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C110 POSIX-extension probe: ACL text/round-trip on a temp file, setmode/
 * getmode, strtofflags/fflagstostr, vis/unvis, getsubopt, sigset ops and
 * signal() return values, reallocarray/reallocf, mktemp.
 */
#include "C110-probe.h"

#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vis.h>
#include <sys/acl.h>
#include <sys/stat.h>
#include <sys/types.h>

static volatile sig_atomic_t got_sig;

static void
on_usr1(int sig)
{
	got_sig++;
}

static void
acl_text(const char *name, acl_t a)
{
	char *t = a ? acl_to_text(a, NULL) : NULL;

	line(name, "null=%d [%s]", a == NULL, esc(t));
	if (t)
		acl_free(t);
}

int
main(int argc, char **argv)
{
	char tmpl[] = "/tmp/c110aclXXXXXX";
	int fd = mkstemp(tmpl);

	setvbuf(stdout, NULL, _IONBF, 0);
	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");

	/* ACL: build entries, convert to text, set on a file and read back */
	{
		acl_t a = acl_init(4), b;
		acl_entry_t e;
		acl_permset_t ps;
		char *t;

		line("acl.init", "ok=%d", a != NULL);
		if (a) {
			line("acl.create", "%d", acl_create_entry(&a, &e));
			line("acl.tag", "%d", acl_set_tag_type(e, ACL_EXTENDED_DENY));
			acl_get_permset(e, &ps);
			acl_clear_perms(ps);
			acl_add_perm(ps, ACL_DELETE);
			acl_set_permset(e, ps);
			t = acl_to_text(a, NULL);
			line("acl.text.everyone", "[%s]", esc(t));
			acl_free(t);
			line("acl.valid", "%d", acl_valid(a));
			b = acl_from_text("group allow read");
			acl_text("acl.roundtrip.group", b);
			b = acl_from_text("user:501 deny write");
			acl_text("acl.roundtrip.user", b);
			line("acl.fromtext.bad", "null=%d",
			    acl_from_text("bogus: acl") == NULL);
			acl_free(a);
			a = NULL;
			if (b)
				acl_free(b);
		}
	}
	if (fd >= 0) {
		acl_t a = acl_from_text("everyone deny delete"), got;
		char *t;

		errno = 0;
		line("acl.set", "%d errno=%d", a ? acl_set_file(tmpl, ACL_TYPE_EXTENDED, a) : -1, errno);
		got = acl_get_file(tmpl, ACL_TYPE_EXTENDED);
		t = got ? acl_to_text(got, NULL) : NULL;
		line("acl.file.text", "[%s]", esc(t));
		if (t)
			acl_free(t);
		line("acl.valid.file", "%d", got ? acl_valid(got) : -1);
		if (got) {
			line("acl.entry.count", "%d", acl_get_entry(got, ACL_FIRST_ENTRY, &(acl_entry_t){0}));
			acl_free(got);
		}
		if (a) {
			acl_t c = acl_dup(a);

			line("acl.dup", "ok=%d", c != NULL);
			if (c)
				acl_free(c);
			acl_free(a);
		}
		close(fd);
		unlink(tmpl);
	}

	/* setmode/getmode: Apple's symbolic mode parser */
	{
		static const char *specs[] = { "u+rwx,g-w,o=", "a+x", "u+s", "g+s+t",
		    "=rwx", "ug=rx,o-r" };
		int i;

		for (i = 0; i < 6; i++) {
			void *m = setmode(specs[i]);

			line_n("setmode.%d", i, "null=%d mode=%07o", m == NULL,
			    m ? (unsigned)getmode(m, 0777) : 0);
			if (m)
				free(m);
		}
	}

	/* file flags text */
	{
		char *s = strdup("uchg,nodump");
		unsigned long set = 0, clear = 0;
		char *p = s;
		int r = strtofflags(&p, &set, &clear);
		char *txt = fflagstostr((u_int)set);

		line("flags.parse", "r=%d set=%08x clear=%08x", r, set, clear);
		line("flags.text", "[%s]", txt ? txt : "null");
		free(txt);
		free(s);
	}

	/* vis/unvis */
	{
		char out[64], back[64];
		static const char data[] = "a b\t\n\\\001z";

		strvis(out, data, VIS_WHITE);
		line("vis.white", "[%s]", esc(out));
		strunvis(back, out);
		line("unvis.white", "same=%d", strcmp(back, data) == 0);
		strvis(out, data, VIS_CSTYLE | VIS_NL);
		line("vis.cstyle", "[%s]", esc(out));
		strvis(out, data, VIS_OCTAL | VIS_TAB);
		line("vis.octal", "[%s]", esc(out));
		strnvis(out, sizeof out, data, VIS_WHITE);
		line("vis.n", "[%s]", esc(out));
		strnunvis(out, sizeof out, out);
		line("unvis.n", "same=%d", strcmp(out, data) == 0);
	}

	/* getsubopt */
	{
		char buf[] = "a=1,b,c=3,d";
		char *p = buf, *val;
		char *const keys[] = { "a", "c", "e", NULL };
		int i, o = 0;
		char seq[128];

		while ((i = getsubopt(&p, keys, &val)) != -1)
			o += snprintf(seq + o, sizeof seq - (size_t)o,
			    "%d:%s:%ld ", i, val ? val : "", (long)(p - buf));
		line("getsubopt", "[%s] left=%ld", seq, (long)(p - buf));
	}

	/* sigset operations and their raw representation */
	{
		sigset_t s, t;

		sigemptyset(&s);
		line("sigset.size", "%zu", sizeof s);
		sigaddset(&s, SIGINT);
		sigaddset(&s, SIGUSR1);
		line("sigset.member", "%d %d %d", sigismember(&s, SIGINT) != 0,
		    sigismember(&s, SIGUSR1) != 0, sigismember(&s, SIGTERM) != 0);
		sigfillset(&t);
		sigdelset(&t, SIGTERM);
		line("sigset.full", "%d", sigismember(&t, SIGTERM) == 0);

		line("signal.old.usr1", "%d", signal(SIGUSR1, SIG_IGN) == SIG_DFL);
		line("signal.old.usr2", "%d", signal(SIGUSR2, SIG_IGN) == SIG_DFL);
		signal(SIGUSR1, SIG_DFL);
		signal(SIGUSR2, SIG_DFL);
		{
			struct sigaction sa;

			memset(&sa, 0, sizeof sa);
			sa.sa_handler = on_usr1;
			sigemptyset(&sa.sa_mask);
			line("sigaction.set", "%d", sigaction(SIGUSR1, &sa, NULL));
			raise(SIGUSR1);
			line("sigaction.got", "%d", (int)got_sig);
		}
	}

	/* allocation helper */
	{
		int *v = malloc(4 * sizeof(int));

		v = reallocf(v, 8 * sizeof(int));
		line("reallocf", "ok=%d", v != NULL);
		free(v);
	}

	/* mktemp keeps the template shape */
	{
		char t[] = "/tmp/c110mtXXXXXX";

		mktemp(t);
		line("mktemp", "len=%zu prefix=%d", strlen(t),
		    strncmp(t, "/tmp/c110mt", 11) == 0);
	}

	return c110_finish(argc, argv, "C110-A");
}
