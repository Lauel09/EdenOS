/*
 * C5-limits.c - CANON Phase 1 host/guest differential probe for
 * getrlimit/setrlimit/sysconf and errno/strerror values.
 * Fixed output only. <2s.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

static const struct {
	int res;
	const char *name;
} lims[] = {
	{ RLIMIT_CPU, "cpu" },
	{ RLIMIT_FSIZE, "fsize" },
	{ RLIMIT_DATA, "data" },
	{ RLIMIT_STACK, "stack" },
	{ RLIMIT_CORE, "core" },
	{ RLIMIT_RSS, "rss" },
	{ RLIMIT_MEMLOCK, "memlock" },
	{ RLIMIT_NPROC, "nproc" },
	{ RLIMIT_NOFILE, "nofile" },
	{ RLIMIT_AS, "as" },
#ifdef RLIMIT_NPTS
	{ RLIMIT_NPTS, "npts" },
#endif
};

static const struct {
	int name;
	const char *label;
} scs[] = {
	{ _SC_PAGESIZE, "pagesize" },
	{ _SC_PAGE_SIZE, "page_size" },
	{ _SC_CLK_TCK, "clk_tck" },
	{ _SC_VERSION, "version" },
	{ _SC_ARG_MAX, "arg_max" },
	{ _SC_CHILD_MAX, "child_max" },
	{ _SC_OPEN_MAX, "open_max" },
	{ _SC_NGROUPS_MAX, "ngroups_max" },
	{ _SC_SYMLOOP_MAX, "symloop_max" },
	{ _SC_LOGIN_NAME_MAX, "login_name_max" },
	{ _SC_TTY_NAME_MAX, "tty_name_max" },
	{ _SC_HOST_NAME_MAX, "host_name_max" },
	{ _SC_LINE_MAX, "line_max" },
	{ _SC_NPROCESSORS_ONLN, "nproc_onln" },
	{ _SC_NPROCESSORS_CONF, "nproc_conf" },
	{ _SC_PHYS_PAGES, "phys_pages" },
};

static const int errnos[] = {
	EPERM, ENOENT, ESRCH, EINTR, EIO, ENXIO, E2BIG, ENOEXEC, EBADF, ECHILD,
	EAGAIN, ENOMEM, EACCES, EFAULT, EBUSY, EEXIST, EXDEV, ENODEV, ENOTDIR,
	EISDIR, EINVAL, ENFILE, EMFILE, ENOTTY, ETXTBSY, EFBIG, ENOSPC, ESPIPE,
	EROFS, EMLINK, EPIPE, EDOM, ERANGE, EDEADLK, ENAMETOOLONG, ENOLCK,
	ENOSYS, ENOTEMPTY, ELOOP, ENOTSUP, EPROTO, EOVERFLOW, ECANCELED,
	EOWNERDEAD, ENOTRECOVERABLE, EILSEQ, ESTALE, EDQUOT, ENOLINK,
	EPROCLIM, EMULTIHOP, EBADRPC, ERPCMISMATCH, EPROGUNAVAIL,
	EPROGMISMATCH, EPROCUNAVAIL, EFTYPE, EAUTH, ENEEDAUTH, EPWROFF,
	EDEVERR, EBADEXEC, EBADARCH, ESHLIBVERS, EBADMACHO,
};

int
main(void)
{
	size_t i;
	int rc;

	alarm(10);
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C5LIM-BEGIN\n");

	for (i = 0; i < sizeof(lims) / sizeof(lims[0]); i++) {
		struct rlimit rl;

		memset(&rl, 0, sizeof(rl));
		errno = 0;
		rc = getrlimit(lims[i].res, &rl);
		printf("C5LIM rlimit %s rc=%d errno=%d cur=%llu max=%llu cur_le_max=%d inf=%d\n",
		    lims[i].name, rc, rc ? errno : 0,
		    (unsigned long long)rl.rlim_cur,
		    (unsigned long long)rl.rlim_max,
		    rl.rlim_cur <= rl.rlim_max ||
		    rl.rlim_max == RLIM_INFINITY,
		    rl.rlim_cur == RLIM_INFINITY);
	}

	errno = 0;
	rc = getrlimit(9999, NULL);
	printf("C5LIM getrlimit-bad rc=%d errno=%d einval=%d\n", rc, errno,
	    errno == EINVAL);

	{
		struct rlimit rl, orig, now;

		getrlimit(RLIMIT_NOFILE, &orig);
		rl.rlim_cur = 512;
		rl.rlim_max = orig.rlim_max;
		errno = 0;
		rc = setrlimit(RLIMIT_NOFILE, &rl);
		getrlimit(RLIMIT_NOFILE, &now);
		printf("C5LIM setrlimit-finite rc=%d errno=%d took=%d\n", rc,
		    rc ? errno : 0, now.rlim_cur == 512);
		setrlimit(RLIMIT_NOFILE, &orig);

		rl.rlim_cur = orig.rlim_max;
		rl.rlim_max = orig.rlim_max;
		errno = 0;
		rc = setrlimit(RLIMIT_NOFILE, &rl);
		getrlimit(RLIMIT_NOFILE, &now);
		printf("C5LIM setrlimit-infinity rc=%d errno=%d took=%d\n", rc,
		    rc ? errno : 0, now.rlim_cur == orig.rlim_max);
		setrlimit(RLIMIT_NOFILE, &orig);
		if (orig.rlim_max != RLIM_INFINITY) {
			rl.rlim_cur = orig.rlim_max;
			rl.rlim_max = orig.rlim_max + 1;
			errno = 0;
			rc = setrlimit(RLIMIT_NOFILE, &rl);
			printf("C5LIM setrlimit-above-max rc=%d errno=%d einval=%d\n",
			    rc, errno, errno == EINVAL);
		} else {
			printf("C5LIM setrlimit-above-max skipped=1\n");
		}
		errno = 0;
		rc = setrlimit(9999, &rl);
		printf("C5LIM setrlimit-bad rc=%d errno=%d einval=%d\n", rc,
		    errno, errno == EINVAL);
	}

	for (i = 0; i < sizeof(scs) / sizeof(scs[0]); i++) {
		long v;

		errno = 0;
		v = sysconf(scs[i].name);
		printf("C5LIM sysconf %s v=%ld errno=%d\n", scs[i].label, v,
		    v == -1 ? errno : 0);
	}
	errno = 0;
	rc = (int)sysconf(-1);
	printf("C5LIM sysconf-bad v=%d errno=%d einval=%d\n", rc, errno,
	    errno == EINVAL);

	for (i = 0; i < sizeof(errnos) / sizeof(errnos[0]); i++)
		printf("C5LIM strerror %d=%s\n", errnos[i],
		    strerror(errnos[i]));
	printf("C5LIM strerror 12345=%s\n", strerror(12345));

	printf("C5LIM-END\n");
	return 0;
}
