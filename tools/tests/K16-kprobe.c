// SPDX-License-Identifier: MPL-2.0
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <unistd.h>

static int fails;
static void ck(const char *name, int ok)
{
	printf("%s %s\n", ok ? "ok" : "FAIL", name);
	if (!ok)
		fails++;
}
static int sctl_int(const char *n, long *out)
{
	int v = -999;
	size_t l = sizeof(v);
	int rc = sysctlbyname(n, &v, &l, NULL, 0);
	*out = v;
	return rc;
}
static int sctl_quad(const char *n, long long *out)
{
	long long v = -999;
	size_t l = sizeof(v);
	int rc = sysctlbyname(n, &v, &l, NULL, 0);
	*out = v;
	return rc;
}
static int getl(int which, struct rlimit *rl, int *en)
{
	errno = 0;
	int r = getrlimit(which, rl);
	*en = errno;
	return r;
}
static int setl(int which, unsigned long long cur, unsigned long long mx, int *en)
{
	struct rlimit w = { .rlim_cur = cur, .rlim_max = mx };
	errno = 0;
	int r = setrlimit(which, &w);
	*en = errno;
	return r;
}

int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	const unsigned long long INF = (unsigned long long)RLIM_INFINITY;
	struct rlimit rl, orig[9];
	int en, r, root = geteuid() == 0;
	long perproc = -1, maxfiles = -1, peruid = -1, maxproc = -1;

	printf("val.euid %d\n", (int)geteuid());
	for (int i = 0; i < 9; i++) {
		getl(i, &orig[i], &en);
		printf("val.dflt.%d cur %llu max %llu\n", i,
		    (unsigned long long)orig[i].rlim_cur,
		    (unsigned long long)orig[i].rlim_max);
	}
	ck("dflt.cpu_inf", orig[RLIMIT_CPU].rlim_cur == INF && orig[RLIMIT_CPU].rlim_max == INF);
	ck("dflt.fsize_inf", orig[RLIMIT_FSIZE].rlim_cur == INF && orig[RLIMIT_FSIZE].rlim_max == INF);
	ck("dflt.data_inf", orig[RLIMIT_DATA].rlim_cur == INF && orig[RLIMIT_DATA].rlim_max == INF);
	ck("dflt.as_inf", orig[RLIMIT_AS].rlim_cur == INF && orig[RLIMIT_AS].rlim_max == INF);
	ck("dflt.memlock_inf", orig[RLIMIT_MEMLOCK].rlim_cur == INF && orig[RLIMIT_MEMLOCK].rlim_max == INF);
	ck("dflt.core_0_inf", orig[RLIMIT_CORE].rlim_cur == 0 && orig[RLIMIT_CORE].rlim_max == INF);
	ck("dflt.stack_cur", orig[RLIMIT_STACK].rlim_cur == 8372224ULL);
	ck("dflt.stack_max", orig[RLIMIT_STACK].rlim_max == 67092480ULL);
	ck("dflt.nofile_max_inf", orig[RLIMIT_NOFILE].rlim_max == INF);
	printf("val.nofile_cur %llu\n", (unsigned long long)orig[RLIMIT_NOFILE].rlim_cur);
	ck("dflt.rss_alias_eq_as", orig[RLIMIT_AS].rlim_cur == orig[RLIMIT_RSS].rlim_cur &&
	    orig[RLIMIT_AS].rlim_max == orig[RLIMIT_RSS].rlim_max);

	(void)sctl_int("kern.maxfilesperproc", &perproc);
	(void)sctl_int("kern.maxfiles", &maxfiles);
	(void)sctl_int("kern.maxprocperuid", &peruid);
	(void)sctl_int("kern.maxproc", &maxproc);
	printf("val.perproc %ld maxfiles %ld peruid %ld maxproc %ld\n",
	    perproc, maxfiles, peruid, maxproc);
	ck("rel.nproc_cur_eq_peruid", peruid > 0 &&
	    orig[RLIMIT_NPROC].rlim_cur == (unsigned long long)peruid);
	ck("rel.nproc_max_ge_cur", orig[RLIMIT_NPROC].rlim_max >= orig[RLIMIT_NPROC].rlim_cur);
	ck("rel.maxproc_ge_peruid", maxproc >= peruid && peruid > 0);
	ck("rel.maxfiles_ge_perproc", maxfiles >= perproc && perproc > 0);

	r = getl(9, &rl, &en);
	ck("getbad.9_einval", r == -1 && en == EINVAL);
	r = getl(10, &rl, &en);
	ck("getbad.10_einval", r == -1 && en == EINVAL);
	r = getl(-1, &rl, &en);
	ck("getbad.neg1_einval", r == -1 && en == EINVAL);
	r = setl(9, 1, 1, &en);
	ck("setbad.9_einval", r == -1 && en == EINVAL);
	r = setl(RLIMIT_NOFILE, 100, 50, &en);
	printf("val.set_cur_gt_max rc %d errno %d\n", r, en);
	ck("seterr.cur_gt_max_einval", r == -1 && en == EINVAL);
	r = setl(RLIMIT_NOFILE | _RLIMIT_POSIX_FLAG, 100, 50, &en);
	ck("seterr.cur_gt_max_posix_einval", r == -1 && en == EINVAL);

	/* NOFILE: raising soft above kern.maxfilesperproc sticks (host, non-root).
	 * Guest runs as root; root path clamps only above kern.maxfiles, and
	 * perproc+1024 < maxfiles on both, so same observable. */
	if (perproc > 0) {
		unsigned long long tgt = (unsigned long long)(perproc + 1024);
		unsigned long long omx = orig[RLIMIT_NOFILE].rlim_max;
		unsigned long long ocur = orig[RLIMIT_NOFILE].rlim_cur;
		r = setl(RLIMIT_NOFILE, tgt, omx, &en);
		getl(RLIMIT_NOFILE, &rl, &en);
		printf("val.nofile_raise rc %d cur %llu\n", r, (unsigned long long)rl.rlim_cur);
		ck("nofile.raise_above_perproc_sticks", r == 0 && rl.rlim_cur == tgt);
		ck("nofile.dt_eq_perproc", getdtablesize() == (int)perproc);
		r = setl(RLIMIT_NOFILE | _RLIMIT_POSIX_FLAG, tgt, omx, &en);
		getl(RLIMIT_NOFILE, &rl, &en);
		printf("val.nofile_posix_raise rc %d errno %d cur %llu\n", r, en,
		    (unsigned long long)rl.rlim_cur);
		ck("nofile.posix_raise_sticks", r == 0 && rl.rlim_cur == tgt);
		r = setl(RLIMIT_NOFILE, ocur, omx, &en);
		ck("nofile.restore", r == 0);
	} else {
		ck("nofile.section", 0);
	}

	/* NPROC: set cur=max=kern.maxprocperuid sticks */
	if (peruid > 0) {
		r = setl(RLIMIT_NPROC, (unsigned long long)peruid,
		    (unsigned long long)peruid, &en);
		getl(RLIMIT_NPROC, &rl, &en);
		printf("val.nproc_set rc %d errno %d cur %llu max %llu\n", r, en,
		    (unsigned long long)rl.rlim_cur, (unsigned long long)rl.rlim_max);
		ck("nproc.set_peruid_sticks", r == 0 &&
		    rl.rlim_cur == (unsigned long long)peruid &&
		    rl.rlim_max == (unsigned long long)peruid);
	}

	/* STACK huge sets are privilege-branched: host non-root EPERM (raise
	 * over hard needs suser, checked first); guest root clamps (non-posix)
	 * or EINVAL (posix). Run huge tests on the pristine stack first:
	 * guest r1 showed regrow-after-shrink returning EINVAL (root-only
	 * sequence, not host-pinnable; host root is unobservable here). */
	{
		unsigned long long ocur = orig[RLIMIT_STACK].rlim_cur;
		unsigned long long omx = orig[RLIMIT_STACK].rlim_max;
		r = setl(RLIMIT_STACK | _RLIMIT_POSIX_FLAG, 1ULL << 60, 1ULL << 60, &en);
		printf("val.stack_posix_huge rc %d errno %d root %d\n", r, en, root);
		if (root)
			ck("stack.posix_huge_einval_root", r == -1 && en == EINVAL);
		else
			ck("stack.posix_huge_eperm_nonroot", r == -1 && en == EPERM);
		int sen;
		r = setl(RLIMIT_STACK, 1ULL << 60, 1ULL << 60, &sen);
		getl(RLIMIT_STACK, &rl, &en);
		printf("val.stack_huge rc %d errno %d cur %llu max %llu root %d\n", r, sen,
		    (unsigned long long)rl.rlim_cur, (unsigned long long)rl.rlim_max, root);
		if (root)
			ck("stack.huge_einval_root", r == -1 && sen == EINVAL);
		else
			ck("stack.huge_eperm_nonroot", r == -1 && sen == EPERM);
		if (root) {
			/* diagnostic: max-only raise (no grow/shrink) */
			int en2;
			r = setl(RLIMIT_STACK, ocur, 1ULL << 60, &en2);
			getl(RLIMIT_STACK, &rl, &en);
			printf("val.stack_maxonly_huge rc %d errno %d cur %llu max %llu\n",
			    r, en2, (unsigned long long)rl.rlim_cur,
			    (unsigned long long)rl.rlim_max);
		}
		r = setl(RLIMIT_STACK, omx, omx, &en);
		printf("val.stack_grow rc %d errno %d\n", r, en);
		ck("stack.grow_to_max_ok", r == 0);
		r = setl(RLIMIT_STACK, ocur, omx, &en);
		ck("stack.restore_cur", r == 0);
	}

	/* DATA: INF sticks (maxdmap is RLIM_INFINITY on arm64 host and tree) */
	r = setl(RLIMIT_DATA, INF, INF, &en);
	getl(RLIMIT_DATA, &rl, &en);
	ck("data.set_inf_sticks", r == 0 && rl.rlim_cur == INF && rl.rlim_max == INF);

	/* CPU / MEMLOCK / AS / CORE finite sets (restore after each) */
	r = setl(RLIMIT_CPU, 3600, INF, &en);
	getl(RLIMIT_CPU, &rl, &en);
	ck("cpu.set_cur_3600", r == 0 && rl.rlim_cur == 3600);
	r = setl(RLIMIT_CPU, INF, INF, &en);
	ck("cpu.restore_inf", r == 0);
	r = setl(RLIMIT_MEMLOCK, 1048576, INF, &en);
	getl(RLIMIT_MEMLOCK, &rl, &en);
	ck("memlock.set_cur_1m", r == 0 && rl.rlim_cur == 1048576);
	r = setl(RLIMIT_MEMLOCK, INF, INF, &en);
	ck("memlock.restore_inf", r == 0);
	r = setl(RLIMIT_AS, 1ULL << 40, INF, &en);
	getl(RLIMIT_AS, &rl, &en);
	ck("as.set_cur_1tb", r == 0 && rl.rlim_cur == (1ULL << 40));
	r = setl(RLIMIT_AS, INF, INF, &en);
	ck("as.restore_inf", r == 0);
	r = setl(RLIMIT_CORE, 1048576, INF, &en);
	getl(RLIMIT_CORE, &rl, &en);
	ck("core.set_cur_1m", r == 0 && rl.rlim_cur == 1048576);
	r = setl(RLIMIT_CORE, 0, INF, &en);
	ck("core.restore_0", r == 0);

	/* coredump + sysv sysctl presence (host-pinned) */
	{
		long v;
		r = sctl_int("kern.coredump", &v);
		printf("val.coredump rc %d errno %d val %ld\n", r, errno, v);
		ck("ctl.coredump_registered", (r == 0 && v == 1) ||
		    (r != 0 && errno == ENOTSUP));
		r = sctl_int("kern.sugid_coredump", &v);
		printf("val.sugid_coredump rc %d errno %d val %ld\n", r, errno, v);
		ck("ctl.sugid_coredump_registered", (r == 0 && v == 0) ||
		    (r != 0 && errno == ENOTSUP));
		r = sctl_int("kern.coredumpunit", &v);
		ck("ctl.coredumpunit_absent", r != 0 && errno == ENOENT);
		r = sctl_int("kern.corecount", &v);
		ck("ctl.corecount_absent", r != 0 && errno == ENOENT);
	}
	{
		/* SysV sysctls are config-gated in the embedded guest (see
		 * Docs/K16.md); pin internal consistency: all-present with
		 * host values, or all-absent ENOENT. */
		long long q;
		int present = 0, absent = 0;
		const char *names[] = { "kern.sysv.shmmin", "kern.sysv.shmmax",
		    "kern.sysv.shmmni", "kern.sysv.shmseg", "kern.sysv.shmall" };
		for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
			r = sctl_quad(names[i], &q);
			printf("val.sysv %s rc %d errno %d val %lld\n", names[i], r, errno, q);
			if (r == 0)
				present++;
			else if (errno == ENOENT)
				absent++;
		}
		ck("sysv.consistent", present == 5 || absent == 5);
		errno = 0;
		long scv = sysconf(_SC_XOPEN_SHM);
		printf("val.sc_xopen_shm %ld errno %d\n", scv, errno);
		ck("sysconf.xopen_shm_consistent",
		    (present == 5 && scv == 1) || (absent == 5 && scv == -1));
	}
	{
		char b[128];
		size_t l = sizeof(b);
		r = sysctlbyname("kern.corefile", b, &l, NULL, 0);
		printf("val.corefile rc %d errno %d [%s]\n", r, errno, r == 0 ? b : "?");
		ck("ctl.corefile_present", r == 0);
	}

	/* FSIZE last: lowering hard max is irreversible for non-root */
	r = setl(RLIMIT_FSIZE, 1000000, 1000000, &en);
	getl(RLIMIT_FSIZE, &rl, &en);
	ck("fsize.set_both_1m", r == 0 && rl.rlim_cur == 1000000 && rl.rlim_max == 1000000);
	r = setl(RLIMIT_FSIZE, INF, 1000000, &en);
	printf("val.fsize_raise_over_max rc %d errno %d\n", r, en);
	ck("fsize.raise_cur_over_max_einval", r == -1 && en == EINVAL);

	printf("K16-DONE fails=%d\n", fails);
	return fails != 0;
}
