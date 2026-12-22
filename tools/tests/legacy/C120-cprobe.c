/* SPDX-License-Identifier: MPL-2.0 */
#define _DARWIN_C_SOURCE 1
#include <crt_externs.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <net/if_dl.h>
#include <net/if.h>
#include <runetype.h>
#include <unistd.h>
#include "C120-probe.h"

extern char *suboptarg;

static const char *
base_of(const char *path)
{
	const char *b = path ? strrchr(path, '/') : NULL;
	return b ? b + 1 : (path ? path : "");
}

static void
link_case(const char *name, const char *input)
{
	struct sockaddr_dl s;
	char bytes[128];
	int i;

	memset(&s, 0, sizeof(s));
	s.sdl_len = sizeof(s);
	s.sdl_family = AF_LINK;
	s.sdl_type = 6;
	link_addr(input, &s);
	bytes[0] = 0;
	for (i = 0; i < s.sdl_alen; i++)
		snprintf(bytes + strlen(bytes), sizeof(bytes) - strlen(bytes),
		    "%02x,", (unsigned char)LLADDR(&s)[i]);
	line(name, "nlen=%d alen=%d bytes=%s", s.sdl_nlen, s.sdl_alen, bytes);
}

int
main(int argc, char **argv)
{
	/* cgetcap family on a private termcap-like file */
	{
		const char *capfile = "/tmp/c120cap.txt";
		FILE *f = fopen(capfile, "w");
		char *cap = NULL;
		char *dbp[2];
		char *v = NULL;
		long num;
		int r;

		fputs("term1|first term:\\\n\t:am:mi:li#24:co#80:str=hello:bd@:xx#5:bl=^G:\n", f);
		fputs("term2|second:\\\n\t:li#99:\n", f);
		fclose(f);
		dbp[0] = (char *)capfile;
		dbp[1] = NULL;
		r = cgetent(&cap, dbp, "term1");
		line("cap.cgetent_ret", "%d", r);
		line_str("cap.buf", cap);
		line("cap.flag_am", "%d", cgetcap(cap, "am", ':') != NULL);
		line("cap.flag_mi", "%d", cgetcap(cap, "mi", ':') != NULL);
		line("cap.flag_missing", "%d", cgetcap(cap, "zz", ':') != NULL);
		line("cap.li_colon", "%d", cgetcap(cap, "li", ':') != NULL);
		line("cap.li_hash", "%d", cgetcap(cap, "li", '#') != NULL);
		line("cap.bd_excluded", "%d", cgetcap(cap, "bd", ':') != NULL);
		line("cap.xx_hash", "%d", cgetcap(cap, "xx", '#') != NULL);
		num = -7;
		r = cgetnum(cap, "li", &num);
		line("cap.cgetnum_li", "%d num=%ld", r, num);
		num = -7;
		r = cgetnum(cap, "co", &num);
		line("cap.cgetnum_co", "%d num=%ld", r, num);
		num = 4242;
		r = cgetnum(cap, "str", &num);
		line("cap.cgetnum_str", "%d num=%ld", r, num);
		r = cgetnum(cap, "missing", &num);
		line("cap.cgetnum_missing", "%d num=%ld", r, num);
		v = NULL;
		r = cgetstr(cap, "str", &v);
		line("cap.cgetstr_str", "%d", r);
		line_str("cap.str_val", v);
		free(v);
		v = NULL;
		r = cgetstr(cap, "bl", &v);
		line("cap.cgetstr_bl_ret", "%d byte=%d len=%zu", r,
		    v ? (unsigned char)v[0] : -1, v ? strlen(v) : 0);
		free(v);
		v = NULL;
		r = cgetustr(cap, "bl", &v);
		line("cap.cgetustr_bl_ret", "%d bytes=%02x%02x len=%zu", r,
		    v ? (unsigned char)v[0] : 0, v ? (unsigned char)v[1] : 0,
		    v ? strlen(v) : 0);
		free(v);
		v = NULL;
		r = cgetstr(cap, "missing", &v);
		line("cap.cgetstr_missing", "%d ptrnull=%d", r, v == NULL);
		line("cap.cgetmatch_t1", "%d", cgetmatch(cap, "term1"));
		line("cap.cgetmatch_t2", "%d", cgetmatch(cap, "term2"));
		line("cap.cgetmatch_alias", "%d", cgetmatch(cap, "first term"));
		free(cap);
		cap = NULL;
		r = cgetent(&cap, dbp, "nosuchterm");
		line("cap.cgetent_missing", "%d bufnull=%d", r, cap == NULL);
		{
			char *bad[2] = { "/tmp/c120nope999.txt", NULL };
			r = cgetent(&cap, bad, "term1");
			line("cap.cgetent_nofile", "%d bufnull=%d", r, cap == NULL);
		}
		/* cgetset/cgetfirst/cgetnext sequence (host quirk: first buf untouched) */
		line("cap.cgetset_t1", "%d", cgetset("term1"));
		{
			char *c1 = (char *)"init";
			r = cgetfirst(&c1, dbp);
			line("cap.cgetfirst_ret", "%d buf_unchanged=%d", r,
			    strcmp(c1, "init") == 0);
			if (strcmp(c1, "init") != 0)
				free(c1);
		}
		{
			char *c2 = NULL;
			r = cgetnext(&c2, dbp);
			line("cap.cgetnext_ret", "%d", r);
			line_str("cap.cgetnext_buf", c2);
			free(c2);
		}
		{
			char *c3 = (char *)"init";
			r = cgetnext(&c3, dbp);
			line("cap.cgetnext2_ret", "%d buf_unchanged=%d", r,
			    strcmp(c3, "init") == 0);
			if (strcmp(c3, "init") != 0)
				free(c3);
		}
		line("cap.cgetclose", "%d", cgetclose());
		unlink(capfile);
	}

	/* getsubopt + suboptarg data symbol */
	{
		char sb[128];
		char *opts, *val = NULL;
		const char *toks[] = { "alpha", "beta", "gamma", NULL };
		int r;

		strcpy(sb, "alpha=1,beta,gamma=xyz,");
		opts = sb;
		r = getsubopt(&opts, (char *const *)toks, &val);
		line("subopt.alpha", "%d val=%s arg=%s", r, val ? val : "null",
		    suboptarg ? suboptarg : "null");
		r = getsubopt(&opts, (char *const *)toks, &val);
		line("subopt.beta", "%d valnull=%d arg=%s", r, val == NULL,
		    suboptarg ? suboptarg : "null");
		r = getsubopt(&opts, (char *const *)toks, &val);
		line("subopt.gamma", "%d val=%s arg=%s", r, val ? val : "null",
		    suboptarg ? suboptarg : "null");
		val = (char *)"init";
		r = getsubopt(&opts, (char *const *)toks, &val);
		line("subopt.exhausted", "%d val=%s", r, val ? val : "null");
		strcpy(sb, "unknown=5,");
		opts = sb;
		val = (char *)"init";
		r = getsubopt(&opts, (char *const *)toks, &val);
		line("subopt.unknown", "%d val=%s arg=%s", r, val ? val : "null",
		    suboptarg ? suboptarg : "null");
	}

	/* link_ntoa / link_addr (net/if_dl.h) */
	{
		unsigned char ea[6] = { 0x00, 0x1a, 0x2b, 0x3c, 0x4d, 0x5e };
		struct sockaddr_dl s;

		memset(&s, 0, sizeof(s));
		s.sdl_len = sizeof(s);
		s.sdl_family = AF_LINK;
		s.sdl_type = 6;
		s.sdl_alen = 6;
		memcpy(LLADDR(&s), ea, 6);
		line_str("link.ntoa_plain", link_ntoa(&s));
		memset(&s, 0, sizeof(s));
		s.sdl_len = sizeof(s);
		s.sdl_family = AF_LINK;
		s.sdl_type = 6;
		memcpy(s.sdl_data, "eth0", 4);
		s.sdl_nlen = 4;
		s.sdl_alen = 3;
		memcpy(s.sdl_data + 4, ea, 3);
		line_str("link.ntoa_named", link_ntoa(&s));
		memset(&s, 0, sizeof(s));
		s.sdl_len = sizeof(s);
		s.sdl_family = AF_LINK;
		line_str("link.ntoa_empty", link_ntoa(&s));
	}
	link_case("link.addr_6", "0:1a:2b:3c:4d:5e");
	link_case("link.addr_named", "en0:aa:bb:cc");
	link_case("link.addr_hexname", "ff:10:20:30");
	link_case("link.addr_two", "x:zz");
	link_case("link.addr_roll", "n:1:2:3:4:5:6:7:8:9:a:b:c");

	/* sys_siglist / sys_nerr / strsignal basics (data symbols) */
	line("sig.sys_nerr", "%d", sys_nerr);
	line("sig.sys_siglist_1", "%s", sys_siglist[1]);
	line("sig.sys_siglist_2", "%s", sys_siglist[2]);
	line("sig.sys_siglist_9", "%s", sys_siglist[9]);
	{
		int i, last = 0;
		for (i = 1; i < NSIG; i++)
			if (sys_siglist[i])
				last = i;
		line("sig.sys_siglist_last", "%d %s", last, sys_siglist[last]);
	}

	/* sigblock/sigsetmask/sighold/sigrelse/sigignore (compat-43) */
	{
		sigset_t cur;
		int old, old2;

		sigprocmask(SIG_UNBLOCK, NULL, &cur);
		(void)cur;
		old = sigblock(sigmask(SIGINT) | sigmask(SIGTERM));
		sigprocmask(SIG_BLOCK, NULL, &cur);
		line("oldsig.block_old", "%d int=%d term=%d", old,
		    (old & sigmask(SIGINT)) != 0, (old & sigmask(SIGTERM)) != 0);
		line("oldsig.blocked", "%d%d", sigismember(&cur, SIGINT),
		    sigismember(&cur, SIGTERM));
		old2 = sigsetmask(old);
		line("oldsig.setmask_ret_blocked", "%d%d",
		    (old2 & sigmask(SIGINT)) != 0, (old2 & sigmask(SIGTERM)) != 0);
		sigprocmask(SIG_BLOCK, NULL, &cur);
		line("oldsig.after_restore", "%d%d", sigismember(&cur, SIGINT),
		    sigismember(&cur, SIGTERM));
		line("oldsig.sighold", "%d", sighold(SIGINT));
		sigprocmask(SIG_BLOCK, NULL, &cur);
		line("oldsig.after_sighold", "%d", sigismember(&cur, SIGINT));
		line("oldsig.sigrelse", "%d", sigrelse(SIGINT));
		sigprocmask(SIG_BLOCK, NULL, &cur);
		line("oldsig.after_sigrelse", "%d", sigismember(&cur, SIGINT));
		line("oldsig.sigignore", "%d", sigignore(SIGUSR1));
		{
			struct sigaction sa;
			sigaction(SIGUSR1, NULL, &sa);
			line("oldsig.usr1_ign", "%d", sa.sa_handler == SIG_IGN);
		}
		{
			struct sigvec nv, ov, qv;
			memset(&nv, 0, sizeof(nv));
			memset(&ov, 0xff, sizeof(ov));
			nv.sv_handler = SIG_IGN;
			nv.sv_mask = 0;
			nv.sv_flags = 0;
			line("oldsig.sigvec", "%d old_dfl=%d",
			    sigvec(SIGUSR2, &nv, &ov), ov.sv_handler == SIG_DFL);
			memset(&qv, 0, sizeof(qv));
			sigvec(SIGUSR2, NULL, &qv);
			line("oldsig.sigvec_now_ign", "%d", qv.sv_handler == SIG_IGN);
			errno = 0;
			line("oldsig.sigvec_bad", "%d errno=%d",
			    sigvec(999, &nv, &ov), errno);
		}
		line("oldsig.siginterrupt_on", "%d", siginterrupt(SIGUSR2, 1));
		{
			struct sigaction sa;
			sigaction(SIGUSR2, NULL, &sa);
			line("oldsig.restart_after_on", "%d",
			    (sa.sa_flags & SA_RESTART) != 0);
		}
		line("oldsig.siginterrupt_off", "%d", siginterrupt(SIGUSR2, 0));
		{
			struct sigaction sa;
			sigaction(SIGUSR2, NULL, &sa);
			line("oldsig.restart_after_off", "%d",
			    (sa.sa_flags & SA_RESTART) != 0);
		}
	}

	/* NSGet* (crt_externs.h) */
	line("nsget.argc_ok", "%d", *_NSGetArgc() >= 1 && *_NSGetArgv() != NULL);
	line_str("nsget.progname_base", base_of(*_NSGetProgname()));
	{
		char **e, **envp;
		int found_path = 0;
		envp = *_NSGetEnviron();
		for (e = envp; e && *e; e++)
			if (strncmp(*e, "PATH=", 5) == 0)
				found_path = 1;
		line("nsget.environ_path", "%d nonnull=%d", found_path,
		    _NSGetEnviron() != NULL);
	}

	/* rune locale data symbols */
	line("rune.current_nonnull", "%d", _CurrentRuneLocale != NULL);
	line("rune.default_nonnull", "%d", (const void *)&_DefaultRuneLocale != NULL);
	line("rune.same_obj", "%d",
	    (const void *)_CurrentRuneLocale == (const void *)&_DefaultRuneLocale);
	if (_CurrentRuneLocale) {
		line_str("rune.magic", _CurrentRuneLocale->__magic);
		line_str("rune.encoding", _CurrentRuneLocale->__encoding);
		line("rune.invalid", "%d", _CurrentRuneLocale->__invalid_rune);
	}
	line("rune.mb_cur_max", "%d", (int)MB_CUR_MAX);

	return c120_finish(argc, argv, "C120CP");
}
