// SPDX-License-Identifier: MPL-2.0
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

static int fails;
static void ck(const char *name, int ok)
{
	printf("%s %s\n", ok ? "ok" : "FAIL", name);
	if (!ok)
		fails++;
}
static int si(const char *n, long *out)
{
	int v = -999;
	size_t l = sizeof(v);
	int rc = sysctlbyname(n, &v, &l, NULL, 0);
	*out = v;
	return rc;
}
static long sc(int n)
{
	errno = 0;
	return sysconf(n);
}

int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	long v, v2;
	struct rlimit rl;
	long perproc = -1, maxfiles = -1;

	/* ---- sweep: kern.* int sysctls (machine-independent constants) ---- */
	ck("ctl.osrevision", si("kern.osrevision", &v) == 0 && v == 199506);
	printf("val.osrevision %ld\n", v);
	ck("ctl.posix1version", si("kern.posix1version", &v) == 0 && v == 200112);
	ck("ctl.ngroups", si("kern.ngroups", &v) == 0 && v == 16);
	ck("ctl.job_control", si("kern.job_control", &v) == 0 && v == 1);
	ck("ctl.saved_ids", si("kern.saved_ids", &v) == 0 && v == 1);
	ck("ctl.securelevel", si("kern.securelevel", &v) == 0 && v == 0);
	printf("val.securelevel %ld\n", v);
	(void)si("kern.aiomax", &v);
	printf("val.aiomax %ld\n", v);
	(void)si("kern.aioprocmax", &v);
	printf("val.aioprocmax %ld\n", v);
	(void)si("kern.aiothreads", &v);
	printf("val.aiothreads %ld\n", v);
	(void)si("kern.coredump", &v);
	printf("val.coredump %ld\n", v);
	(void)si("kern.sugid_coredump", &v);
	printf("val.sugid_coredump %ld\n", v);
	ck("ctl.netboot", si("kern.netboot", &v) == 0 && v == 0);
	ck("ctl.safeboot", si("kern.safeboot", &v) == 0 && v == 0);
	printf("val.safeboot %ld\n", v);
	ck("ctl.speculative_reads_disabled",
	    si("kern.speculative_reads_disabled", &v) == 0 && v == 0);
	printf("val.speculative_reads_disabled %ld\n", v);
	ck("ctl.argmax", si("kern.argmax", &v) == 0 && v == 1048576);
	(void)si("kern.maxfilesperproc", &perproc);
	(void)si("kern.maxfiles", &maxfiles);
	printf("val.perproc %ld val.maxfiles %ld\n", perproc, maxfiles);
	ck("ctl.maxfiles_relation", perproc > 0 && maxfiles >= perproc);
	{
		char b[64];
		size_t l = sizeof(b);
		int rc = sysctlbyname("kern.ostype", b, &l, NULL, 0);
		printf("val.ostype [%s]\n", rc == 0 ? b : "?");
		ck("ctl.ostype_darwin", rc == 0 && strcmp(b, "Darwin") == 0);
		l = sizeof(b);
		rc = sysctlbyname("hw.machine", b, &l, NULL, 0);
		printf("val.hw_machine [%s]\n", rc == 0 ? b : "?");
		ck("ctl.hw_machine_arm64", rc == 0 && strcmp(b, "arm64") == 0);
	}
	{
		const char *absent[] = { "kern.maxpartitions", "kern.osreldate",
			"kern.shreg_privatizable", "kern.nx_protection" };
		for (size_t i = 0; i < sizeof(absent) / sizeof(absent[0]); i++) {
			long t;
			int rc = si(absent[i], &t);
			int en = errno;
			char nm[96];
			printf("val.absent %s rc %d errno %d val %ld\n", absent[i], rc, en, t);
			snprintf(nm, sizeof(nm), "ctl.absent_%s", absent[i] + 5);
			ck(nm, rc != 0 && en == ENOENT);
		}
	}
	(void)si("kern.hostid", &v);
	printf("val.hostid %ld\n", v);
	(void)si("kern.maxproc", &v); (void)si("kern.maxprocperuid", &v2);
	printf("val.maxproc %ld val.maxprocperuid %ld\n", v, v2);
	(void)si("kern.maxvnodes", &v);
	printf("val.maxvnodes %ld\n", v);
	(void)si("hw.ncpu", &v);
	printf("val.hw_ncpu %ld\n", v);

	/* ---- sweep: sysconf, kernel-owned values ---- */
	ck("sysconf.argmax", sc(_SC_ARG_MAX) == 1048576);
	ck("sysconf.ngroups_max", sc(_SC_NGROUPS_MAX) == 16);
	ck("sysconf.version", sc(_SC_VERSION) == 200112);
	(void)si("kern.posix1version", &v);
	ck("sysconf.version_eq_ctl", sc(_SC_VERSION) == v);
	ck("sysconf.saved_ids", sc(_SC_SAVED_IDS) == 1);
	printf("val.sc_aio_max %ld\n", sc(_SC_AIO_MAX));
	(void)si("kern.aiomax", &v);
	ck("sysconf.aio_eq_ctl", sc(_SC_AIO_MAX) == v && sc(_SC_AIO_LISTIO_MAX) == v);
	ck("sysconf.clk_tck", sc(_SC_CLK_TCK) == 100);
	if (getrlimit(RLIMIT_NOFILE, &rl) == 0) {
		printf("val.rlim_nofile_cur %llu\n", (unsigned long long)rl.rlim_cur);
		ck("sysconf.open_max_eq_cur", sc(_SC_OPEN_MAX) == (long)rl.rlim_cur);
		ck("sysconf.stream_max_eq_cur", sc(_SC_STREAM_MAX) == (long)rl.rlim_cur);
	} else {
		ck("sysconf.open_max_eq_cur", 0);
	}
	if (getrlimit(RLIMIT_NPROC, &rl) == 0)
		ck("sysconf.child_max_eq_nproc_cur", sc(_SC_CHILD_MAX) == (long)rl.rlim_cur);
	else
		ck("sysconf.child_max_eq_nproc_cur", 0);
	(void)si("hw.pagesize", &v);
	printf("val.hw_pagesize %ld val.getpagesize %d\n", v, getpagesize());
	ck("sysconf.pagesize_eq_hw", sc(_SC_PAGESIZE) == v && v == getpagesize());

	/* userspace-owned sysconf diagnostics (host-pinned vals, not ck) */
	printf("val.sc_job_control %ld\n", sc(_SC_JOB_CONTROL));
	printf("val.sc_2_version %ld\n", sc(_SC_2_VERSION));
	printf("val.sc_xopen_version %ld\n", sc(_SC_XOPEN_VERSION));
	printf("val.sc_xopen_unix %ld\n", sc(_SC_XOPEN_UNIX));
	printf("val.sc_pass_max %ld\n", sc(_SC_PASS_MAX));
	printf("val.sc_tty_name_max %ld\n", sc(_SC_TTY_NAME_MAX));
	printf("val.sc_host_name_max %ld\n", sc(_SC_HOST_NAME_MAX));
	printf("val.sc_login_name_max %ld\n", sc(_SC_LOGIN_NAME_MAX));
	printf("val.sc_symloop_max %ld\n", sc(_SC_SYMLOOP_MAX));
	printf("val.sc_thread_threads_max %ld\n", sc(_SC_THREAD_THREADS_MAX));
	printf("val.sc_thread_destructor_iterations %ld\n",
	    sc(_SC_THREAD_DESTRUCTOR_ITERATIONS));
	printf("val.sc_thread_keys_max %ld\n", sc(_SC_THREAD_KEYS_MAX));
	printf("val.sc_thread_stack_min %ld\n", sc(_SC_THREAD_STACK_MIN));
	printf("val.sc_sem_value_max %ld\n", sc(_SC_SEM_VALUE_MAX));
	printf("val.sc_xopen_crypt %ld\n", sc(_SC_XOPEN_CRYPT));
	printf("val.sc_xopen_enh_i18n %ld\n", sc(_SC_XOPEN_ENH_I18N));
	printf("val.sc_xopen_shm %ld\n", sc(_SC_XOPEN_SHM));
	printf("val.sc_xopen_legacy %ld\n", sc(_SC_XOPEN_LEGACY));
	printf("val.sc_xopen_realtime %ld\n", sc(_SC_XOPEN_REALTIME));
	printf("val.sc_aio_prio_delta_max %ld\n", sc(_SC_AIO_PRIO_DELTA_MAX));

	/* ---- section A: fdalloc/dup2/F_DUPFD cap = min(cur, maxfilesperproc) ---- */
	if (perproc <= 0 || maxfiles <= perproc) {
		ck("fd.section", 0);
		printf("K15-DONE fails=%d\n", fails);
		return fails != 0;
	}
	if (getrlimit(RLIMIT_NOFILE, &rl) != 0) {
		ck("fd.getrlimit", 0);
		printf("K15-DONE fails=%d\n", fails);
		return fails != 0;
	}
	{
		long target = perproc + (maxfiles - perproc) / 2;
		struct rlimit want = rl;
		int src, r;
		want.rlim_cur = (rlim_t)target;
		if (geteuid() == 0 && want.rlim_max < (rlim_t)target)
			want.rlim_max = (rlim_t)target;
		r = setrlimit(RLIMIT_NOFILE, &want);
		printf("val.fd_setrlimit rc %d errno %d target %ld\n", r, r ? errno : 0, target);
		(void)getrlimit(RLIMIT_NOFILE, &rl);
		printf("val.fd_cur %llu dt %d\n", (unsigned long long)rl.rlim_cur,
		    getdtablesize());
		ck("fd.dt_eq_perproc", getdtablesize() == (int)perproc);
		ck("fd.cur_raised", rl.rlim_cur == (rlim_t)target);

		src = open("/dev/null", O_RDONLY);
		ck("fd.open_src", src >= 0);
		if (src < 0) {
			printf("K15-DONE fails=%d\n", fails);
			return fails != 0;
		}
		errno = 0;
		r = dup2(src, (int)(perproc - 1));
		printf("val.dup2_perproc_minus1 rc %d errno %d\n", r, errno);
		ck("fd.dup2_perproc_minus1_ok", r == (int)(perproc - 1));
		if (r >= 0)
			close(r);
		errno = 0;
		r = dup2(src, (int)perproc);
		printf("val.dup2_perproc rc %d errno %d\n", r, errno);
		ck("fd.dup2_perproc_ebadf", r == -1 && errno == EBADF);
		if (r >= 0)
			close(r);
		errno = 0;
		r = dup2(src, (int)target);
		printf("val.dup2_target rc %d errno %d\n", r, errno);
		ck("fd.dup2_target_ebadf", r == -1 && errno == EBADF);
		if (r >= 0)
			close(r);

		errno = 0;
		r = fcntl(src, F_DUPFD, (int)(perproc - 1));
		printf("val.dupfd_perproc_minus1 rc %d errno %d\n", r, errno);
		ck("fd.dupfd_perproc_minus1_ok", r == (int)(perproc - 1));
		if (r >= 0)
			close(r);
		errno = 0;
		r = fcntl(src, F_DUPFD, (int)perproc);
		printf("val.dupfd_perproc rc %d errno %d\n", r, errno);
		ck("fd.dupfd_perproc_einval", r == -1 && errno == EINVAL);
		if (r >= 0)
			close(r);
		errno = 0;
		r = fcntl(src, F_DUPFD, (int)target);
		printf("val.dupfd_target rc %d errno %d\n", r, errno);
		ck("fd.dupfd_target_einval", r == -1 && errno == EINVAL);
		if (r >= 0)
			close(r);

		/* fill via dup2 to sequential free slots; first failure at perproc */
		{
			long fail_at = -1;
			int fail_errno = 0;
			long occupied = 0;
			unsigned char *init = calloc((size_t)perproc, 1);
			for (long i = 0; i < perproc; i++)
				if (fcntl((int)i, F_GETFD) != -1)
					init[i] = 1;
			for (long i = 0; i <= perproc; i++) {
				if (i < perproc && init[i]) {
					occupied++;
					continue;
				}
				errno = 0;
				r = dup2(src, (int)i);
				if (r < 0) {
					fail_at = i;
					fail_errno = errno;
					break;
				}
				occupied++;
			}
			printf("val.fd_fill occupied %ld fail_at %ld errno %d\n",
			    occupied, fail_at, fail_errno);
			ck("fd.fill_first_fail_at_perproc",
			    fail_at == perproc && fail_errno == EBADF);
			ck("fd.fill_occupied_eq_perproc", occupied == perproc);
			for (long i = 0; i < perproc; i++)
				if (!init[i])
					close((int)i);
			free(init);
		}

		/* ---- section B: fdavail via SCM_RIGHTS EMSGSIZE ---- */
		{
			int sv[2];
			int ok = socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0;
			ck("fdavail.socketpair", ok);
			if (ok) {
				int sfds[20];
				int i;
				for (i = 0; i < 20; i++)
					sfds[i] = src;
				/* positive control: 3 fds received fine */
				{
					char cbuf[CMSG_SPACE(sizeof(int) * 3)];
					char byte = 'x', rb = 0;
					struct iovec iov = { .iov_base = &byte, .iov_len = 1 };
					struct iovec riov = { .iov_base = &rb, .iov_len = 1 };
					struct msghdr m, rm;
					struct cmsghdr *c;
					ssize_t sr, rr;
					memset(&m, 0, sizeof(m));
					m.msg_iov = &iov; m.msg_iovlen = 1;
					m.msg_control = cbuf; m.msg_controllen = sizeof(cbuf);
					c = CMSG_FIRSTHDR(&m);
					c->cmsg_level = SOL_SOCKET; c->cmsg_type = SCM_RIGHTS;
					c->cmsg_len = CMSG_LEN(sizeof(int) * 3);
					memcpy(CMSG_DATA(c), sfds, sizeof(int) * 3);
					sr = sendmsg(sv[0], &m, 0);
					memset(&rm, 0, sizeof(rm));
					memset(cbuf, 0, sizeof(cbuf));
					rm.msg_iov = &riov; rm.msg_iovlen = 1;
					rm.msg_control = cbuf; rm.msg_controllen = sizeof(cbuf);
					errno = 0;
					rr = sr > 0 ? recvmsg(sv[1], &rm, 0) : -1;
					printf("val.fdsend3 send %zd recv %zd errno %d\n", sr, rr, errno);
					ck("fdavail.send3_ok", sr == 1 && rr == 1);
					if (rr > 0) {
						for (c = CMSG_FIRSTHDR(&rm); c;
						    c = CMSG_NXTHDR(&rm, c)) {
							if (c->cmsg_level == SOL_SOCKET &&
							    c->cmsg_type == SCM_RIGHTS) {
								int *p = (int *)CMSG_DATA(c);
								size_t n = (c->cmsg_len - CMSG_LEN(0)) / sizeof(int);
								ck("fdavail.send3_count", n == 3);
								for (size_t k = 0; k < n; k++)
									close(p[k]);
							}
						}
					}
				}
				/* fill to perproc-6 (5 free below perproc), send 20 */
				unsigned char *init2 = calloc((size_t)perproc, 1);
				for (long i2 = 0; i2 < perproc; i2++)
					if (fcntl((int)i2, F_GETFD) != -1)
						init2[i2] = 1;
				for (long i2 = 0; i2 <= perproc - 6; i2++) {
					if (init2[i2])
						continue;
					(void)dup2(src, (int)i2);
				}
				{
					char cbuf[CMSG_SPACE(sizeof(sfds))];
					char byte = 'y', rb = 0;
					struct iovec iov = { .iov_base = &byte, .iov_len = 1 };
					struct iovec riov = { .iov_base = &rb, .iov_len = 1 };
					struct msghdr m, rm;
					struct cmsghdr *c;
					ssize_t sr, rr;
					memset(&m, 0, sizeof(m));
					m.msg_iov = &iov; m.msg_iovlen = 1;
					m.msg_control = cbuf; m.msg_controllen = sizeof(cbuf);
					c = CMSG_FIRSTHDR(&m);
					c->cmsg_level = SOL_SOCKET; c->cmsg_type = SCM_RIGHTS;
					c->cmsg_len = CMSG_LEN(sizeof(sfds));
					memcpy(CMSG_DATA(c), sfds, sizeof(sfds));
					sr = sendmsg(sv[0], &m, 0);
					memset(&rm, 0, sizeof(rm));
					memset(cbuf, 0, sizeof(cbuf));
					rm.msg_iov = &riov; rm.msg_iovlen = 1;
					rm.msg_control = cbuf; rm.msg_controllen = sizeof(cbuf);
					errno = 0;
					rr = sr > 0 ? recvmsg(sv[1], &rm, 0) : -1;
					printf("val.fdsend20 send %zd recv %zd errno %d\n", sr, rr, errno);
					ck("fdavail.send20_emsgsize", sr == 1 && rr == -1 && errno == EMSGSIZE);
					if (rr > 0) {
						struct cmsghdr *cc;
						for (cc = CMSG_FIRSTHDR(&rm); cc; cc = CMSG_NXTHDR(&rm, cc)) {
							if (cc->cmsg_level == SOL_SOCKET &&
							    cc->cmsg_type == SCM_RIGHTS) {
								int *p = (int *)CMSG_DATA(cc);
								size_t n = (cc->cmsg_len - CMSG_LEN(0)) / sizeof(int);
								for (size_t k = 0; k < n; k++)
									close(p[k]);
							}
						}
					}
				}
				for (long i2 = 0; i2 < perproc; i2++)
					if (!init2[i2])
						close((int)i2);
				free(init2);
				close(sv[0]);
				close(sv[1]);
			}
		}
		close(src);
	}
	printf("K15-DONE fails=%d\n", fails);
	return fails != 0;
}
