/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C112 pwd/group/login probe: the *_r database lookups, enumeration,
 * getgrouplist/getgroups sizing semantics, getlogin/cuserid consistency,
 * getusershell, and host-identity query consistency. Database-content
 * values that legitimately differ between the host and the guest image
 * (passwd field, shell path) are pinned as predicates, not exact text.
 */
#include "C112-probe.h"

#include <errno.h>
#include <grp.h>
#include <pwd.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <unistd.h>

static int
contains_gid(const gid_t *g, int n, gid_t want)
{
	int i;

	for (i = 0; i < n; i++)
		if (g[i] == want)
			return 1;
	return 0;
}

static void
null_name_child(const char *which)
{
	int pfd[2], st;
	pid_t pid;
	char buf[256], out[128];
	ssize_t n;
	int got = 0;

	if (pipe(pfd) != 0)
		return;
	pid = fork();
	if (pid == 0) {
		struct passwd pw;
		struct group gr;
		struct passwd *pp = (void *)1;
		struct group *gg = (void *)1;
		char tb[1024];
		int rc;

		close(pfd[0]);
		alarm(3);
		if (which[0] == 'p')
			rc = getpwnam_r(NULL, &pw, tb, sizeof tb, &pp);
		else
			rc = getgrnam_r(NULL, &gr, tb, sizeof tb, &gg);
		dprintf(pfd[1], "rc=%d resnull=%d", rc,
		    which[0] == 'p' ? pp == NULL : gg == NULL);
		_exit(0);
	}
	close(pfd[1]);
	for (;;) {
		n = read(pfd[0], buf + got, sizeof buf - 1 - (size_t)got);
		if (n <= 0)
			break;
		got += (int)n;
		if (got >= (int)sizeof buf - 1)
			break;
	}
	close(pfd[0]);
	waitpid(pid, &st, 0);
	buf[got] = 0;
	snprintf(out, sizeof out, "signal=%d %s",
	    WIFSIGNALED(st) ? WTERMSIG(st) : 0, buf);
	line(which, "%s", out);
}

int
main(int argc, char **argv)
{
	struct passwd pw, *pp;
	struct group gr, *gg;
	char buf[4096];
	int rc, n1, n2, seen_root, seen_nobody, seen_wheel;
	gid_t groups[64];
	int ng;

	line("pw.off.name", "%zu", offsetof(struct passwd, pw_name));
	line("pw.off.passwd", "%zu", offsetof(struct passwd, pw_passwd));
	line("pw.off.uid", "%zu", offsetof(struct passwd, pw_uid));
	line("pw.off.gid", "%zu", offsetof(struct passwd, pw_gid));
	line("pw.off.change", "%zu", offsetof(struct passwd, pw_change));
	line("pw.off.class", "%zu", offsetof(struct passwd, pw_class));
	line("pw.off.gecos", "%zu", offsetof(struct passwd, pw_gecos));
	line("pw.off.dir", "%zu", offsetof(struct passwd, pw_dir));
	line("pw.off.expire", "%zu", offsetof(struct passwd, pw_expire));
	line("pw.off.shell", "%zu", offsetof(struct passwd, pw_shell));
	line("pw.sizeof", "%zu", sizeof(struct passwd));
	line("gr.off.name", "%zu", offsetof(struct group, gr_name));
	line("gr.off.passwd", "%zu", offsetof(struct group, gr_passwd));
	line("gr.off.gid", "%zu", offsetof(struct group, gr_gid));
	line("gr.off.mem", "%zu", offsetof(struct group, gr_mem));
	line("gr.sizeof", "%zu", sizeof(struct group));

	pp = NULL;
	rc = getpwnam_r("root", &pw, buf, sizeof buf, &pp);
	line("pw_r.root.rc", "%d", rc);
	line("pw_r.root.reseq", "%d", pp == &pw);
	if (pp == &pw) {
		line_str("pw_r.root.name", pw.pw_name);
		line("pw_r.root.uid", "%u", (unsigned)pw.pw_uid);
		line("pw_r.root.gid", "%u", (unsigned)pw.pw_gid);
		line_str("pw_r.root.gecos", pw.pw_gecos);
		line_str("pw_r.root.dir", pw.pw_dir);
		line("pw_r.root.passwd_short", "%d",
		    pw.pw_passwd != NULL && strlen(pw.pw_passwd) <= 1);
		line("pw_r.root.shell_abs", "%d",
		    pw.pw_shell != NULL && pw.pw_shell[0] == '/' &&
		    pw.pw_shell[1] != 0);
		line("pw_r.root.class_nonnull", "%d", pw.pw_class != NULL);
	}
	pp = (void *)1;
	rc = getpwnam_r("c112-no-such-user", &pw, buf, sizeof buf, &pp);
	line("pw_r.missing.rc", "%d", rc);
	line("pw_r.missing.resnull", "%d", pp == NULL);
	pp = (void *)1;
	rc = getpwnam_r("root", &pw, buf, 8, &pp);
	line("pw_r.small.rc", "%d", rc);
	line("pw_r.small.resnull", "%d", pp == NULL);
	pp = NULL;
	rc = getpwuid_r(0, &pw, buf, sizeof buf, &pp);
	line("pwuid_r.0.rc", "%d", rc);
	line("pwuid_r.0.name", "%s", pp ? pw.pw_name : "null");
	line("pwuid_r.0.uid", "%u", pp ? (unsigned)pw.pw_uid : 9999u);
	pp = (void *)1;
	rc = getpwuid_r(999999, &pw, buf, sizeof buf, &pp);
	line("pwuid_r.missing.rc", "%d", rc);
	line("pwuid_r.missing.resnull", "%d", pp == NULL);
	line("pw.nonr.root_name", "%s",
	    getpwnam("root") ? getpwnam("root")->pw_name : "null");
	line("pw.nonr.uid0_name", "%s",
	    getpwuid(0) ? getpwuid(0)->pw_name : "null");
	line("pw.nonr.missing_null", "%d", getpwnam("c112-no-such-user") == NULL);
	line("pw.nonr.missing_uid_null", "%d", getpwuid(999999) == NULL);
	null_name_child("pw_r.nullname");

	gg = NULL;
	rc = getgrnam_r("wheel", &gr, buf, sizeof buf, &gg);
	line("gr_r.wheel.rc", "%d", rc);
	line("gr_r.wheel.reseq", "%d", gg == &gr);
	if (gg == &gr) {
		line_str("gr_r.wheel.name", gr.gr_name);
		line("gr_r.wheel.gid", "%u", (unsigned)gr.gr_gid);
		line("gr_r.wheel.passwd_short", "%d",
		    gr.gr_passwd != NULL && strlen(gr.gr_passwd) <= 1);
		line("gr_r.wheel.mem0_root", "%d",
		    gr.gr_mem != NULL && gr.gr_mem[0] &&
		    strcmp(gr.gr_mem[0], "root") == 0);
		line("gr_r.wheel.mem1_null", "%d",
		    gr.gr_mem != NULL && gr.gr_mem[1] == NULL);
	}
	gg = (void *)1;
	rc = getgrnam_r("c112-no-such-group", &gr, buf, sizeof buf, &gg);
	line("gr_r.missing.rc", "%d", rc);
	line("gr_r.missing.resnull", "%d", gg == NULL);
	gg = (void *)1;
	rc = getgrnam_r("wheel", &gr, buf, 8, &gg);
	line("gr_r.small.rc", "%d", rc);
	line("gr_r.small.resnull", "%d", gg == NULL);
	gg = NULL;
	rc = getgrgid_r(0, &gr, buf, sizeof buf, &gg);
	line("grgid_r.0.rc", "%d", rc);
	line("grgid_r.0.name", "%s", gg ? gr.gr_name : "null");
	line("grgid_r.0.gid", "%u", gg ? (unsigned)gr.gr_gid : 9999u);
	gg = (void *)1;
	rc = getgrgid_r(999999, &gr, buf, sizeof buf, &gg);
	line("grgid_r.missing.rc", "%d", rc);
	line("grgid_r.missing.resnull", "%d", gg == NULL);
	line("gr.nonr.wheel_name", "%s",
	    getgrnam("wheel") ? getgrnam("wheel")->gr_name : "null");
	line("gr.nonr.gid0_name", "%s",
	    getgrgid(0) ? getgrgid(0)->gr_name : "null");
	line("gr.nonr.missing_null", "%d", getgrnam("c112-no-such-group") == NULL);
	null_name_child("gr_r.nullname");

	setpwent();
	n1 = 0; seen_root = 0; seen_nobody = 0;
	for (;;) {
		struct passwd *e = getpwent();
		if (!e)
			break;
		n1++;
		if (e->pw_name && strcmp(e->pw_name, "root") == 0)
			seen_root = 1;
		if (e->pw_name && strcmp(e->pw_name, "nobody") == 0)
			seen_nobody = 1;
		if (n1 >= 10000)
			break;
	}
	endpwent();
	setpwent();
	n2 = 0;
	while (getpwent() != NULL && n2 < 10000)
		n2++;
	endpwent();
	line("pw_enum.count_ge1", "%d", n1 >= 1);
	line("pw_enum.count_stable", "%d", n1 == n2);
	line("pw_enum.seen_root", "%d", seen_root);
	line("pw_enum.seen_nobody", "%d", seen_nobody);

	{
		int src = setgroupent(1);
		line("gr_enum.setgroupent1", "%d", src);
	}
	n1 = 0; seen_wheel = 0;
	for (;;) {
		struct group *e = getgrent();
		if (!e)
			break;
		n1++;
		if (e->gr_name && strcmp(e->gr_name, "wheel") == 0)
			seen_wheel = 1;
		if (n1 >= 10000)
			break;
	}
	endgrent();
	setgroupent(1);
	n2 = 0;
	while (getgrent() != NULL && n2 < 10000)
		n2++;
	endgrent();
	line("gr_enum.count_ge1", "%d", n1 >= 1);
	line("gr_enum.count_stable", "%d", n1 == n2);
	line("gr_enum.seen_wheel", "%d", seen_wheel);

	ng = 0;
	rc = getgrouplist("root", 0, groups, &ng);
	line("grouplist.root.zero.rc", "%d", rc);
	line("grouplist.root.zero.ng", "%d", ng);
	ng = 64;
	memset(groups, 0, sizeof groups);
	rc = getgrouplist("root", 0, groups, &ng);
	line("grouplist.root.big.rc", "%d", rc);
	line("grouplist.root.big.ng_ge1", "%d", ng >= 1);
	line("grouplist.root.big.has0", "%d", contains_gid(groups, ng, 0));
	line("grouplist.root.big.first0", "%d", ng >= 1 && groups[0] == 0);
	{
		int need = ng, ng2 = need - 1, rc2 = -99, ok;
		if (need > 1) {
			rc2 = getgrouplist("root", 0, groups, &ng2);
			ok = (rc2 == -1 && ng2 == need - 1);
		} else {
			ng2 = 1;
			rc2 = getgrouplist("root", 0, groups, &ng2);
			ok = (rc2 == 0 && ng2 == 1);
		}
		line("grouplist.root.small.consistent", "%d", ok);
	}
	ng = 64;
	rc = getgrouplist("c112-no-such-user", 0, groups, &ng);
	line("grouplist.missing.rc", "%d", rc);
	line("grouplist.missing.ng", "%d", ng);

	{
		gid_t gg2[64];
		int n0, nbig, nsmall, e;
		n0 = getgroups(0, NULL);
		nbig = getgroups(64, gg2);
		line("groups.zero_eq_big", "%d", n0 == nbig);
		line("groups.big_ge0", "%d", nbig >= 0);
		line("groups.first_is_gid", "%d",
		    nbig >= 1 && gg2[0] == getgid());
		line("groups.has_gid", "%d",
		    nbig >= 1 && contains_gid(gg2, nbig, getgid()));
		errno = 0;
		if (nbig > 1) {
			nsmall = getgroups(nbig - 1, gg2);
			e = errno;
			line("groups.small.consistent", "%d",
			    nsmall == -1 && e == EINVAL);
		} else {
			nsmall = getgroups(64, gg2);
			line("groups.small.consistent", "%d", nsmall == nbig);
		}
		errno = 0;
		nsmall = getgroups(-1, gg2);
		line("groups.neg.rc", "%d", nsmall);
		line("groups.neg.errno", "%d", errno);
	}

	{
		const char *lg = getlogin();
		char lbuf[128];
		int lrc, src;
		memset(lbuf, 0, sizeof lbuf);
		lrc = getlogin_r(lbuf, sizeof lbuf);
		line("login.r_consistent", "%d",
		    lg ? (lrc == 0 && strcmp(lbuf, lg) == 0) : (lrc != 0));
		memset(lbuf, 0, sizeof lbuf);
		src = getlogin_r(lbuf, 2);
		line("login.r_small_consistent", "%d",
		    lg ? (src == ERANGE) : (src != 0));
		line("login.static_same", "%d", getlogin() == getlogin());
	}

	setusershell();
	n1 = 0; seen_root = 0;
	for (;;) {
		char *s = getusershell();
		if (!s)
			break;
		n1++;
		if (strcmp(s, "/bin/sh") == 0)
			seen_root = 1;
		if (n1 >= 100)
			break;
	}
	endusershell();
	setusershell();
	n2 = 0;
	while (getusershell() != NULL && n2 < 100)
		n2++;
	endusershell();
	line("shells.count_ge3", "%d", n1 >= 3);
	line("shells.count_stable", "%d", n1 == n2);
	line("shells.seen_sh", "%d", seen_root);

	{
		struct passwd *rootpw = getpwuid(0);
		line("id.root_pw_uid0", "%d", rootpw && rootpw->pw_uid == 0);
		line("id.root_pw_name", "%d",
		    rootpw && rootpw->pw_name &&
		    strcmp(rootpw->pw_name, "root") == 0);
	}
	{
		int hv = -1;
		size_t hl = sizeof hv;
		int src = sysctlbyname("kern.hostid", &hv, &hl, NULL, 0);
		line("hostid.sysctl_rc", "%d", src);
		line("hostid.eq_sysctl32", "%d",
		    (unsigned)(long)gethostid() == (unsigned)hv);
	}
	{
		char hn[256], hn2[256], hn4[4];
		int ps = 0;
		size_t hl = sizeof ps;
		line("hostname.rc", "%d", gethostname(hn, sizeof hn));
		line("hostname.len_pos", "%d", strlen(hn) > 0);
		hl = sizeof hn2;
		line("hostname.eq_sysctl", "%d",
		    sysctlbyname("kern.hostname", hn2, &hl, NULL, 0) == 0 &&
		    strcmp(hn, hn2) == 0);
		hl = sizeof ps;
		memset(hn4, 0, sizeof hn4);
		line("hostname.small_rc", "%d", gethostname(hn4, sizeof hn4));
		line("hostname.small_prefix", "%d",
		    strncmp(hn4, hn, 3) == 0);
		hl = sizeof ps;
		sysctlbyname("hw.pagesize", &ps, &hl, NULL, 0);
		line("pagesize.val", "%d", getpagesize());
		line("pagesize.eq_sysctl", "%d", getpagesize() == ps);
	}
	{
		int mp = 0;
		size_t hl = sizeof mp;
		struct rlimit rl;
		sysctlbyname("kern.maxfilesperproc", &mp, &hl, NULL, 0);
		line("dtablesize.pos", "%d", getdtablesize() > 0);
		line("dtablesize.eq_min_rlimit_perproc", "%d",
		    getrlimit(RLIMIT_NOFILE, &rl) == 0 &&
		    getdtablesize() ==
		    (int)(rl.rlim_cur < (rlim_t)mp ? rl.rlim_cur : mp));
	}
	{
		int av = -1;
		size_t hl = sizeof av;
		line("argmax.sysconf_eq_sysctl", "%d",
		    sysctlbyname("kern.argmax", &av, &hl, NULL, 0) == 0 &&
		    sysconf(_SC_ARG_MAX) == av);
	}

	return c112_finish(argc, argv, "C112-P");
}
