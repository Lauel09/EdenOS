/* SPDX-License-Identifier: MPL-2.0 */
/* C45 differential probe: deep libsystem_kernel/libc surface.
 * posix_spawn attribute/port/flag matrix, clonefile family, getattrlistbulk,
 * copyfile state machine, F_GETPATH variants, proc_pidpath sizes.
 * Runs identically on the host Mac and in the EdenOS guest; the host
 * output is the golden.  Every line is one check with normalized values
 * (booleans instead of pointers, pids, times and absolute paths). */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <libproc.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/attr.h>
#include <sys/clonefile.h>
#include <sys/socket.h>
#include <sys/vnode.h>
#include <sys/fileport.h>
#include <mach/mach.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <copyfile.h>

extern char **environ;
extern int posix_spawn_file_actions_add_fileportdup2_np(posix_spawn_file_actions_t * __restrict, mach_port_t, int);

#define P(...) do { printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } while (0)

static char base[PATH_MAX];
static char exe[PATH_MAX];

static void rm_rf(const char *path)
{
	char cmd[PATH_MAX + 32];

	snprintf(cmd, sizeof(cmd), "rm -rf '%s'", path);
	if (system(cmd) != 0)
		{}
}

static int is_open(int fd)
{
	return fcntl(fd, F_GETFD) >= 0;
}

static const char *no_private(const char *p)
{
	if (strncmp(p, "/System/Volumes/Data", 20) == 0)
		p += 20;
	return strncmp(p, "/private", 8) == 0 ? p + 8 : p;
}

static void suffix_of(const char *path, char *out, size_t outsz)
{
	const char *pp, *bb;
	size_t bl;

	if (path == NULL) {
		snprintf(out, outsz, "null");
		return;
	}
	pp = no_private(path);
	bb = no_private(base);
	bl = strlen(bb);
	if (strncmp(pp, bb, bl) == 0)
		snprintf(out, outsz, "%s", pp[bl] ? pp + bl : ".");
	else
		snprintf(out, outsz, "outside");
}

static void mkfile(const char *name, const char *data, mode_t mode)
{
	int fd = open(name, O_CREAT | O_WRONLY | O_TRUNC, mode);

	if (fd >= 0) {
		if (write(fd, data, strlen(data)) < 0)
			{}
		close(fd);
	}
}

static int file_eq(const char *name, const char *data)
{
	char buf[256];
	int fd = open(name, O_RDONLY);
	ssize_t n;

	if (fd < 0)
		return 0;
	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n < 0)
		return 0;
	buf[n] = 0;
	return strcmp(buf, data) == 0;
}

/* ---------------- child modes ---------------- */

static int child_report(int argc, char **argv)
{
	unsigned fds = 0;
	char fd5[32] = "closed";
	char cwd[PATH_MAX] = "err";
	int i;

	if (argc > 2)
		snprintf(base, sizeof(base), "%s", argv[2]);
	for (i = 0; i < 10; i++)
		if (is_open(i))
			fds |= 1u << i;
	if (is_open(5)) {
		char b[16];
		ssize_t n = pread(5, b, sizeof(b) - 1, 0);

		if (n < 0)
			n = 0;
		b[n] = 0;
		for (i = 0; b[i]; i++)
			if (b[i] == '\n')
				b[i] = 0;
		snprintf(fd5, sizeof(fd5), "%s", b);
	}
	if (getcwd(cwd, sizeof(cwd)) != NULL) {
		char sfx[PATH_MAX];

		suffix_of(cwd, sfx, sizeof(sfx));
		snprintf(cwd, sizeof(cwd), "%s", sfx);
	} else
		snprintf(cwd, sizeof(cwd), "errno%d", errno);
	(void)fds;
	dprintf(1, "fd5=%s fd7=%d fd8=%d cwd=%s sid_eq=%d pgid_eq=%d",
	    fd5, is_open(7), is_open(8), cwd, getsid(0) == getpid(),
	    getpgrp() == getpid());
	if (argc > 3)
		dprintf(1, " mask1=%d", sigismember((sigset_t *)argv[3], SIGUSR1));
	dprintf(1, "\n");
	return 0;
}

/* ---------------- posix_spawn ---------------- */

struct cap {
	int r, w;
};

static int cap_open(struct cap *c)
{
	int p[2];

	if (pipe(p) != 0)
		return -1;
	c->r = p[0];
	c->w = p[1];
	return 0;
}

static void cap_read(struct cap *c, char *buf, size_t bufsz)
{
	ssize_t n;
	size_t off = 0;

	buf[0] = 0;
	while (off < bufsz - 1 &&
	    (n = read(c->r, buf + off, bufsz - 1 - off)) > 0)
		off += (size_t)n;
	buf[off] = 0;
	while (off > 0 && (buf[off - 1] == '\n' || buf[off - 1] == '\r'))
		buf[--off] = 0;
}

typedef void (*attr_fn)(posix_spawnattr_t *);
typedef void (*fa_fn)(posix_spawn_file_actions_t *);

static void spawn_case(const char *label, short flags, attr_fn af, fa_fn ff,
    int mode)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t attr;
	struct cap c;
	char buf[512];
	char *argv[] = { exe, "report", base, NULL };
	int rc, st = 0;
	pid_t pid = 0;

	if (cap_open(&c) != 0) {
		P("spawn.%s: pipe_fail", label);
		return;
	}
	posix_spawn_file_actions_init(&fa);
	posix_spawnattr_init(&attr);
	posix_spawn_file_actions_adddup2(&fa, c.w, 1);
	posix_spawn_file_actions_addclose(&fa, c.r);
	if (ff != NULL)
		ff(&fa);
	if (af != NULL)
		af(&attr);
	if (flags >= 0)
		posix_spawnattr_setflags(&attr, flags);
	errno = 0;
	if (mode == 1) {
		/* SETEXEC: run in a forked child, it must become the probe */
		pid = fork();
		if (pid == 0) {
			short f = flags | POSIX_SPAWN_SETEXEC;
			pid_t dummy = 0;

			posix_spawnattr_setflags(&attr, f);
			rc = posix_spawn(&dummy, exe, &fa, &attr, argv, environ);
			_exit(rc == 0 ? 0 : (errno ? errno : rc));
		}
		close(c.w);
		c.w = -1;
		cap_read(&c, buf, sizeof(buf));
		close(c.r);
		waitpid(pid, &st, 0);
		P("spawn.%s: status=%d exited=%d code=%d out=%s", label, st,
		    WIFEXITED(st), WIFEXITED(st) ? WEXITSTATUS(st) : -1, buf);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
		return;
	}
	rc = posix_spawn(&pid, exe, &fa, &attr, argv, environ);
	errno = rc ? errno : 0;
	if (rc == 0 && mode == 2) {
		/* START_SUSPENDED: child must stop before running */
		int stopped = 0;

		alarm(5);
		if (waitpid(pid, &st, WUNTRACED) == pid && WIFSTOPPED(st))
			stopped = 1;
		alarm(0);
		kill(pid, SIGKILL);
		waitpid(pid, &st, 0);
		close(c.r);
		if (c.w >= 0)
			close(c.w);
		P("spawn.%s: rc=%d errno=%d stopped=%d", label, rc, errno,
		    stopped);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
		return;
	}
	if (c.w >= 0)
		close(c.w);
	cap_read(&c, buf, sizeof(buf));
	close(c.r);
	if (rc == 0) {
		waitpid(pid, &st, 0);
		P("spawn.%s: rc=0 errno=0 status=%d out=%s", label, st, buf);
	} else {
		P("spawn.%s: rc=%d errno=%d", label, rc, errno);
	}
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&attr);
}

static int g_fd5 = -1;
static int g_fd7 = -1;

static void af_cloexec_inherit(posix_spawn_file_actions_t *fa)
{
	posix_spawn_file_actions_addinherit_np(fa, 5);
}

static void af_addopen(posix_spawn_file_actions_t *fa)
{
	posix_spawn_file_actions_addopen(fa, 7, "extra.txt", O_RDONLY, 0);
}

static void af_chdir(posix_spawn_file_actions_t *fa)
{
	posix_spawn_file_actions_addchdir(fa, base);
}

static void af_chdir_np(posix_spawn_file_actions_t *fa)
{
	posix_spawn_file_actions_addchdir_np(fa, base);
}

static void af_chdir_missing(posix_spawn_file_actions_t *fa)
{
	posix_spawn_file_actions_addchdir_np(fa, "/nonexistent-c45-dir");
}

static void af_fchdir(posix_spawn_file_actions_t *fa)
{
	posix_spawn_file_actions_addfchdir(fa, g_fd7);
}

static void af_fchdir_bad(posix_spawn_file_actions_t *fa)
{
	posix_spawn_file_actions_addfchdir_np(fa, 999);
}

static void af_fileport(posix_spawn_file_actions_t *fa)
{
	mach_port_t port = MACH_PORT_NULL;

	if (fileport_makeport(g_fd5, &port) != 0)
		return;
	posix_spawn_file_actions_add_fileportdup2_np(fa, port, 8);
}

static void af_addinherit_bad(posix_spawn_file_actions_t *fa)
{
	posix_spawn_file_actions_addinherit_np(fa, 9);
}

static void at_pgroup(posix_spawnattr_t *attr)
{
	posix_spawnattr_setpgroup(attr, 0);
}

static void at_binpref(posix_spawnattr_t *attr)
{
	cpu_type_t pref = CPU_TYPE_ARM64;
	size_t n = 0;

	posix_spawnattr_setbinpref_np(attr, 1, &pref, &n);
}

static void at_exceptionports(posix_spawnattr_t *attr)
{
	posix_spawnattr_setexceptionports_np(attr, 0, MACH_PORT_NULL,
	    EXCEPTION_DEFAULT, 0);
}

static void test_spawn(void)
{
	posix_spawnattr_t attr;
	posix_spawn_file_actions_t fa;
	short all = 0;
	int fd;

	mkfile("extra.txt", "extra", 0644);
	fd = open("extra.txt", O_RDONLY);
	if (fd >= 0 && fd != 5) {
		dup2(fd, 5);
		close(fd);
	}
	g_fd5 = 5;
	g_fd7 = open(base, O_RDONLY);

	/* pure userspace flag round-trips */
	posix_spawnattr_init(&attr);
	{
		const short bits[] = { 0x0001, 0x0002, 0x0004, 0x0008, 0x0010,
		    0x0020, 0x0040, 0x0080, 0x0400, 0x0800, 0x4000 };
		int i, ok = 1;

		for (i = 0; i < (int)(sizeof(bits) / sizeof(bits[0])); i++) {
			short got = 0;

			posix_spawnattr_setflags(&attr, bits[i]);
			posix_spawnattr_getflags(&attr, &got);
			if (got != bits[i])
				ok = 0;
		}
		P("spawn.attr_roundtrip: all_eq=%d", ok);
	}
	posix_spawnattr_destroy(&attr);

	P("spawn.setflags_null: rc=%d", posix_spawnattr_setflags(NULL, 0));

	spawn_case("basic", 0, NULL, NULL, 0);
	spawn_case("cloexec_inherit", POSIX_SPAWN_CLOEXEC_DEFAULT, NULL,
	    af_cloexec_inherit, 0);
	spawn_case("cloexec_noinherit", POSIX_SPAWN_CLOEXEC_DEFAULT, NULL,
	    NULL, 0);
	spawn_case("addinherit_badfd", 0, NULL, af_addinherit_bad, 0);
	spawn_case("addopen", 0, NULL, af_addopen, 0);
	spawn_case("addchdir", 0, NULL, af_chdir, 0);
	spawn_case("addchdir_np", 0, NULL, af_chdir_np, 0);
	spawn_case("addchdir_missing", 0, NULL, af_chdir_missing, 0);
	spawn_case("addfchdir", 0, NULL, af_fchdir, 0);
	spawn_case("addfchdir_badfd", 0, NULL, af_fchdir_bad, 0);
	spawn_case("fileportdup2", POSIX_SPAWN_CLOEXEC_DEFAULT, NULL,
	    af_fileport, 0);
	spawn_case("setsid", POSIX_SPAWN_SETSID, NULL, NULL, 0);
	spawn_case("pgroup", POSIX_SPAWN_SETPGROUP, at_pgroup, NULL, 0);
	spawn_case("binpref", 0, at_binpref, NULL, 0);
	spawn_case("exceptionports", 0, at_exceptionports, NULL, 0);
	spawn_case("reslide", _POSIX_SPAWN_RESLIDE, NULL, NULL, 0);
	spawn_case("flag_0x2000", 0x2000, NULL, NULL, 0);
	spawn_case("start_suspended", POSIX_SPAWN_START_SUSPENDED, NULL, NULL,
	    2);
	spawn_case("setexec", 0, NULL, NULL, 1);

	/* spawnp resolves through PATH */
	{
		char *argv[] = { (char *)"sh", (char *)"-c",
		    (char *)"exit 7", NULL };
		pid_t pid = 0;
		int rc, st = 0;

		errno = 0;
		rc = posix_spawnp(&pid, "sh", NULL, NULL, argv, environ);
		if (rc == 0) {
			waitpid(pid, &st, 0);
			P("spawn.spawnp: rc=0 exit=%d", WEXITSTATUS(st));
		} else {
			P("spawn.spawnp: rc=%d errno=%d", rc, errno);
		}
	}

	/* attribute setters round-trip where getters exist */
	posix_spawnattr_init(&attr);
	{
		int rc1, rc2, rc3;
		cpu_type_t bp = CPU_TYPE_ARM64;
		size_t bn = 0;
		short got = 0;

		rc1 = posix_spawnattr_setbinpref_np(&attr, 1, &bp, &bn);
		rc2 = posix_spawnattr_getbinpref_np(&attr, 1, &bp, &bn);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETEXEC);
		posix_spawnattr_getflags(&attr, &got);
		rc3 = (got == POSIX_SPAWN_SETEXEC);
		P("spawn.binpref_roundtrip: set=%d get=%d n_eq1=%d flag_eq=%d",
		    rc1, rc2, bn == 1, rc3);
	}
	posix_spawnattr_destroy(&attr);

	/* file actions on a NULL/invalid object */
	P("spawn.fa_addopen_null: rc=%d",
	    posix_spawn_file_actions_addopen(NULL, 1, "x", O_RDONLY, 0));
	posix_spawn_file_actions_init(&fa);
	P("spawn.fa_addclose_bad: rc=%d",
	    posix_spawn_file_actions_addclose(&fa, -1));
	P("spawn.fa_adddup2_neg: rc=%d",
	    posix_spawn_file_actions_adddup2(&fa, -1, 3));
	P("spawn.fa_addinherit_neg: rc=%d",
	    posix_spawn_file_actions_addinherit_np(&fa, -1));
	posix_spawn_file_actions_destroy(&fa);
	(void)all;
}

/* ---------------- clonefile ---------------- */

static void test_clonefile(void)
{
	int rc, err;
	struct stat st;
	char xv[32];
	ssize_t xn;
	int dirfd, srcfd;

	rm_rf("cl");
	mkdir("cl", 0755);
	mkfile("cl/src.txt", "clone-data", 0640);
	setxattr("cl/src.txt", "user.c45", "xv", 2, 0, 0);

	errno = 0;
	rc = clonefile("cl/src.txt", "cl/dst.txt", 0);
	err = errno;
	if (rc == 0) {
		snprintf(xv, sizeof(xv), "none");
		xn = getxattr("cl/dst.txt", "user.c45", xv, sizeof(xv) - 1, 0, 0);
		if (xn >= 0)
			xv[xn] = 0;
		if (stat("cl/dst.txt", &st) != 0)
			memset(&st, 0, sizeof(st));
		P("clone.basic: rc=0 errno=0 content_eq=%d mode_eq=%d xattr_eq=%d",
		    file_eq("cl/dst.txt", "clone-data"),
		    (st.st_mode & 07777) == 0640, xn == 2 && strcmp(xv, "xv") == 0);
	} else {
		P("clone.basic: rc=%d errno=%d", rc, err);
	}

	errno = 0;
	rc = clonefile("cl/src.txt", "cl/dst.txt", 0);
	P("clone.exists: rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = clonefile("cl/missing.txt", "cl/x.txt", 0);
	P("clone.missing: rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = clonefile("cl/src.txt", "cl/badflags.txt", 0x8000);
	P("clone.badflags: rc=%d errno=%d", rc, errno);

	symlink("src.txt", "cl/link");
	errno = 0;
	rc = clonefile("cl/link", "cl/follow.txt", 0);
	err = errno;
	if (rc == 0) {
		if (lstat("cl/follow.txt", &st) != 0)
			memset(&st, 0, sizeof(st));
		P("clone.follow: rc=0 errno=0 is_link=%d", S_ISLNK(st.st_mode));
	} else {
		P("clone.follow: rc=%d errno=%d", rc, err);
	}
	errno = 0;
	rc = clonefile("cl/link", "cl/nofollow.txt", CLONE_NOFOLLOW);
	err = errno;
	if (rc == 0) {
		if (lstat("cl/nofollow.txt", &st) != 0)
			memset(&st, 0, sizeof(st));
		P("clone.nofollow: rc=0 errno=0 is_link=%d", S_ISLNK(st.st_mode));
	} else {
		P("clone.nofollow: rc=%d errno=%d", rc, err);
	}

	mkdir("cl/dir", 0755);
	mkfile("cl/dir/f", "f", 0644);
	errno = 0;
	rc = clonefile("cl/dir", "cl/dircopy", 0);
	err = errno;
	if (rc == 0) {
		P("clone.dir: rc=0 errno=0 is_dir=%d file_eq=%d",
		    stat("cl/dircopy", &st) == 0 && S_ISDIR(st.st_mode),
		    file_eq("cl/dircopy/f", "f"));
	} else {
		P("clone.dir: rc=%d errno=%d", rc, err);
	}

	errno = 0;
	rc = clonefile("cl/src.txt", "cl/src.txt", 0);
	P("clone.same: rc=%d errno=%d", rc, errno);

	dirfd = open("cl", O_RDONLY);
	errno = 0;
	rc = clonefileat(dirfd, "src.txt", dirfd, "at.txt", 0);
	err = errno;
	if (rc == 0)
		P("clone.at: rc=0 errno=0 content_eq=%d",
		    file_eq("cl/at.txt", "clone-data"));
	else
		P("clone.at: rc=%d errno=%d", rc, err);

	errno = 0;
	rc = clonefileat(-1, "src.txt", dirfd, "atbad.txt", 0);
	P("clone.at_badfd: rc=%d errno=%d", rc, errno);

	srcfd = open("cl/src.txt", O_RDONLY);
	errno = 0;
	rc = fclonefileat(srcfd, dirfd, "fd.txt", 0);
	err = errno;
	if (rc == 0)
		P("clone.fd: rc=0 errno=0 content_eq=%d",
		    file_eq("cl/fd.txt", "clone-data"));
	else
		P("clone.fd: rc=%d errno=%d", rc, err);

	errno = 0;
	rc = fclonefileat(-1, dirfd, "fdbad.txt", 0);
	P("clone.fd_badsrc: rc=%d errno=%d", rc, errno);

	close(srcfd);
	close(dirfd);
}

/* ---------------- getattrlistbulk ---------------- */

struct bulkrec {
	char name[128];
	uint32_t type;
	attribute_set_t ret;
};

static int bulk_parse(char *buf, int nentries, struct bulkrec *out, int max)
{
	int count = 0;
	char *p = buf;

	while (count < nentries && count < max) {
		uint32_t len = *(uint32_t *)p;
		char *q = p + 4;
		char *e;

		if (len < 4)
			break;
		e = p + len;
		memset(&out[count], 0, sizeof(out[count]));
		if (q + sizeof(attribute_set_t) <= e) {
			memcpy(&out[count].ret, q, sizeof(attribute_set_t));
			q += sizeof(attribute_set_t);
		}
		if ((out[count].ret.commonattr & ATTR_CMN_NAME) &&
		    q + sizeof(attrreference_t) <= e) {
			attrreference_t ar;
			char *arbase = q;

			memcpy(&ar, q, sizeof(ar));
			q += sizeof(ar);
			if (ar.attr_length > 0 && ar.attr_length < sizeof(out[count].name)) {
				memcpy(out[count].name, arbase + ar.attr_dataoffset,
				    ar.attr_length);
				out[count].name[ar.attr_length] = 0;
			}
		}
		if ((out[count].ret.commonattr & ATTR_CMN_OBJTYPE) &&
		    q + sizeof(uint32_t) <= e) {
			memcpy(&out[count].type, q, sizeof(uint32_t));
			q += sizeof(uint32_t);
		}
		count++;
		p = (char *)(((uintptr_t)e + 7) & ~(uintptr_t)7);
	}
	return count;
}

static int name_cmp(const void *a, const void *b)
{
	return strcmp(((const struct bulkrec *)a)->name,
	    ((const struct bulkrec *)b)->name);
}

static void test_bulk(void)
{
	struct attrlist al;
	char buf[4096];
	struct bulkrec rec[8];
	int fd, rc, i, n;
	struct statfs sf;
	char names[3][16] = { "a.txt", "b.txt", "c.txt" };

	rm_rf("bk");
	mkdir("bk", 0755);
	for (i = 0; i < 3; i++)
		mkfile(names[i][0] == 'a' ? "bk/a.txt" :
		    (names[i][0] == 'b' ? "bk/b.txt" : "bk/c.txt"), "xx", 0644);
	symlink("a.txt", "bk/link");

	fd = open("bk", O_RDONLY | O_DIRECTORY);
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
	if (rc > 0) {
		n = bulk_parse(buf, rc, rec, 8);
		for (i = 0; i < n; i++)
			rec[i].type = 0;
		qsort(rec, (size_t)n, sizeof(rec[0]), name_cmp);
		P("bulk.names: n=%d a=%d b=%d c=%d link=%d", n,
		    n > 0 && strcmp(rec[0].name, "a.txt") == 0,
		    n > 1 && strcmp(rec[1].name, "b.txt") == 0,
		    n > 2 && strcmp(rec[2].name, "c.txt") == 0,
		    n > 3 && strcmp(rec[3].name, "link") == 0);
		errno = 0;
		rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
		P("bulk.eof: rc=%d errno=%d", rc, errno);
	} else {
		P("bulk.names: rc=%d errno=%d", rc, errno);
		P("bulk.eof: skipped");
	}

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE;
	lseek(fd, 0, SEEK_SET);
	/*
	 * getattrlistbulk keeps its own position on the fd; reopen for a
	 * fresh enumeration.
	 */
	close(fd);
	fd = open("bk", O_RDONLY | O_DIRECTORY);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
	if (rc > 0) {
		n = bulk_parse(buf, rc, rec, 8);
		int files = 0, links = 0, ret_ok = 1;

		for (i = 0; i < n; i++) {
			if (rec[i].type == VREG)
				files++;
			if (rec[i].type == VLNK)
				links++;
			if (!(rec[i].ret.commonattr & ATTR_CMN_OBJTYPE))
				ret_ok = 0;
		}
		P("bulk.objtype: n=%d files=%d links=%d ret_ok=%d", n, files,
		    links, ret_ok);
	} else {
		P("bulk.objtype: rc=%d errno=%d", rc, errno);
	}

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_FILEID;
	close(fd);
	fd = open("bk", O_RDONLY | O_DIRECTORY);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
	if (rc > 0) {
		uint64_t id = 0;
		int id_pos = 1;

		n = bulk_parse(buf, rc, rec, 8);
		/* fileid follows the name reference in the first entry */
		{
			char *p = buf;
			uint32_t len = *(uint32_t *)p;
			char *q = p + 4 + sizeof(attribute_set_t);
			attrreference_t ar;

			memcpy(&ar, q, sizeof(ar));
			q += sizeof(ar);
			if (len >= 4 + sizeof(attribute_set_t) + sizeof(ar) +
			    sizeof(uint64_t)) {
				memcpy(&id, q, sizeof(id));
				id_pos = id != 0;
			}
		}
		P("bulk.fileid: n=%d id_pos=%d", n, id_pos);
	} else {
		P("bulk.fileid: rc=%d errno=%d", rc, errno);
	}

	/* volume attributes on the directory */
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
	al.volattr = ATTR_VOL_FSTYPE;
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
	if (rc > 0) {
		uint32_t fstype = 0;
		int got = 0;
		char *p = buf;
		uint32_t len = *(uint32_t *)p;
		char *q = p + 4 + sizeof(attribute_set_t);
		attrreference_t ar;

		memcpy(&ar, q, sizeof(ar));
		q += sizeof(ar);
		if (len >= 4 + sizeof(attribute_set_t) + sizeof(ar) +
		    sizeof(uint32_t)) {
			memcpy(&fstype, q, sizeof(fstype));
			got = 1;
		}
		if (statfs(".", &sf) == 0)
			P("bulk.vol: rc_pos=%d got=%d fstype_eq=%d", rc > 0, got,
			    got && fstype == (uint32_t)sf.f_type);
		else
			P("bulk.vol: rc_pos=%d got=%d fstype_eq=0", rc > 0, got);
	} else {
		P("bulk.vol: rc=%d errno=%d", rc, errno);
	}

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
	lseek(fd, 0, SEEK_SET);
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, 8, 0);
	P("bulk.tinybuf: rc=%d err_class=%s", rc,
	    errno == ERANGE ? "range" : (errno == EINVAL ? "inval" : "other"));

	{
		int rfd = open("bk/a.txt", O_RDONLY);

		memset(&al, 0, sizeof(al));
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
		errno = 0;
		rc = getattrlistbulk(rfd, &al, buf, sizeof(buf), 0);
		P("bulk.notdir: rc=%d errno=%d", rc, errno);
		close(rfd);
	}

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
	errno = 0;
	rc = getattrlistbulk(-1, &al, buf, sizeof(buf), 0);
	P("bulk.badfd: rc=%d errno=%d", rc, errno);
	close(fd);
}

/* ---------------- copyfile ---------------- */

static int g_cb_count;
static int g_cb_quit_at;
static void *g_cb_ctx;

static int cf_cb(int what, int stage, copyfile_state_t state, const char *src,
    const char *dst, void *ctx)
{
	(void)what;
	(void)stage;
	(void)state;
	(void)src;
	(void)dst;
	if (ctx != g_cb_ctx)
		g_cb_ctx = (void *)-1;
	g_cb_count++;
	if (g_cb_quit_at > 0 && g_cb_count >= g_cb_quit_at)
		return COPYFILE_QUIT;
	return 0;
}

static void test_copyfile(void)
{
	int rc, err;
	char buf[64];
	copyfile_state_t st;
	ssize_t n;

	rm_rf("cf");
	mkdir("cf", 0755);
	mkfile("cf/src", "copy-data", 0642);
	setxattr("cf/src", "user.c45", "yy", 2, 0, 0);

	errno = 0;
	rc = copyfile("cf/src", "cf/dst", NULL, COPYFILE_ALL);
	P("cf.data: rc=%d errno=%d content_eq=%d", rc, errno,
	    file_eq("cf/dst", "copy-data"));

	errno = 0;
	rc = copyfile("cf/src", "cf/dst", NULL, COPYFILE_ALL);
	P("cf.excl: rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = copyfile("cf/src", "cf/dst", NULL, COPYFILE_ALL | COPYFILE_EXCL);
	P("cf.excl_flag: rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = copyfile("cf/src", "cf/dst", NULL, COPYFILE_ALL | COPYFILE_UNLINK);
	P("cf.unlink: rc=%d errno=%d", rc, errno);

	mkfile("cf/dst", "different", 0600);
	{
		uint32_t flags = copyfile("cf/src", "cf/dst", NULL,
		    COPYFILE_CHECK);

		P("cf.check: nonzero=%d data_bit=%d", flags != 0,
		    (flags & COPYFILE_DATA) != 0);
	}

	g_cb_count = 0;
	g_cb_quit_at = 0;
	g_cb_ctx = (void *)&st;
	st = copyfile_state_alloc();
	rc = copyfile_state_set(st, COPYFILE_STATE_STATUS_CB, (const void *)cf_cb);
	rc = copyfile_state_set(st, COPYFILE_STATE_STATUS_CTX, g_cb_ctx);
	{
		void *cb_seen = NULL, *ctx_seen = NULL;

		errno = 0;
		rc = copyfile("cf/src", "cf/cb", st, COPYFILE_ALL);
		copyfile_state_get(st, COPYFILE_STATE_STATUS_CB, &cb_seen);
		copyfile_state_get(st, COPYFILE_STATE_STATUS_CTX, &ctx_seen);
		P("cf.callback: rc=%d errno=%d calls_pos=%d cb_eq=%d ctx_eq=%d",
		    rc, errno, g_cb_count > 0, cb_seen == (void *)cf_cb,
		    ctx_seen == g_cb_ctx);
	}
	copyfile_state_free(st);

	g_cb_count = 0;
	g_cb_quit_at = 1;
	g_cb_ctx = NULL;
	st = copyfile_state_alloc();
	copyfile_state_set(st, COPYFILE_STATE_STATUS_CB, (const void *)cf_cb);
	errno = 0;
	rc = copyfile("cf/src", "cf/quit", st, COPYFILE_ALL);
	P("cf.callback_quit: canceled=%d calls_pos=%d",
	    rc == -1 && errno == ECANCELED, g_cb_count > 0);
	copyfile_state_free(st);

	st = copyfile_state_alloc();
	{
		int sfd = open("cf/src", O_RDONLY);
		int dfd = open("cf/fd", O_CREAT | O_WRONLY | O_TRUNC, 0644);
		int got_s = -1, got_d = -1;

		errno = 0;
		rc = fcopyfile(sfd, dfd, st, COPYFILE_DATA);
		copyfile_state_get(st, COPYFILE_STATE_SRC_FD, &got_s);
		copyfile_state_get(st, COPYFILE_STATE_DST_FD, &got_d);
		P("cf.fcopyfile: rc=%d errno=%d src_eq=%d dst_eq=%d content_eq=%d",
		    rc, errno, got_s == sfd, got_d == dfd,
		    file_eq("cf/fd", "copy-data"));
		close(sfd);
		close(dfd);
	}
	copyfile_state_free(st);

	errno = 0;
	rc = copyfile("cf/src", "cf/clone", NULL, COPYFILE_CLONE);
	P("cf.clone: rc=%d errno=%d content_eq=%d", rc, errno,
	    rc == 0 ? file_eq("cf/clone", "copy-data") : -1);

	errno = 0;
	rc = copyfile("cf/src", "cf/cloneforce", NULL, COPYFILE_CLONE_FORCE);
	P("cf.clone_force: rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = copyfile("cf/missing", "cf/x", NULL, COPYFILE_ALL);
	P("cf.missing: rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = copyfile("cf/src", "cf", NULL, COPYFILE_ALL);
	P("cf.dstdir: rc=%d errno=%d", rc, errno);

	/* xattr propagation */
	n = getxattr("cf/dst", "user.c45", buf, sizeof(buf) - 1, 0, 0);
	if (n >= 0)
		buf[n] = 0;
	P("cf.xattr: got=%zd eq=%d", n, n == 2 && strcmp(buf, "yy") == 0);

	errno = 0;
	rc = copyfile("cf/src", "cf/dataonly", NULL, COPYFILE_DATA);
	{
		struct stat st2;

		if (stat("cf/dataonly", &st2) != 0)
			memset(&st2, 0, sizeof(st2));
		P("cf.dataonly: rc=%d errno=%d mode_mask=%d", rc, errno,
		    (st2.st_mode & 07777) == 0642);
	}
	(void)err;
}

/* ---------------- F_GETPATH ---------------- */

static void test_getpath(void)
{
	char path[PATH_MAX], sfx[PATH_MAX];
	int fd, p[2], sv[2], rc, err;

	rm_rf("gp");
	mkdir("gp", 0755);
	mkfile("gp/f", "x", 0644);

	fd = open("gp/f", O_RDONLY);
	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, path);
	suffix_of(rc == 0 ? path : NULL, sfx, sizeof(sfx));
	P("path.file: rc=%d sfx=%s errno=%d", rc, sfx, errno);
	close(fd);

	fd = open("gp", O_RDONLY);
	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, path);
	suffix_of(rc == 0 ? path : NULL, sfx, sizeof(sfx));
	P("path.dir: rc=%d sfx=%s errno=%d", rc, sfx, errno);
	close(fd);

	mkfile("gp/unlinked", "x", 0644);
	fd = open("gp/unlinked", O_RDONLY);
	unlink("gp/unlinked");
	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, path);
	suffix_of(rc == 0 ? path : NULL, sfx, sizeof(sfx));
	P("path.unlinked: rc=%d sfx=%s errno=%d", rc, sfx, errno);
	close(fd);

	if (pipe(p) == 0) {
		memset(path, 0, sizeof(path));
		errno = 0;
		rc = fcntl(p[0], F_GETPATH, path);
		P("path.pipe: rc=%d errno=%d", rc, errno);
		close(p[0]);
		close(p[1]);
	}
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0) {
		memset(path, 0, sizeof(path));
		errno = 0;
		rc = fcntl(sv[0], F_GETPATH, path);
		P("path.socket: rc=%d errno=%d", rc, errno);
		close(sv[0]);
		close(sv[1]);
	}

	fd = open("/dev/null", O_RDONLY);
	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, path);
	P("path.devnull: rc=%d eq=%d errno=%d", rc,
	    rc == 0 && strcmp(path, "/dev/null") == 0, errno);
	close(fd);

	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(-1, F_GETPATH, path);
	P("path.badfd: rc=%d errno=%d", rc, errno);

	fd = open("gp/f", O_RDONLY);
	errno = 0;
	rc = fcntl(fd, F_GETPATH, NULL);
	P("path.null: rc=%d errno=%d", rc, errno);

	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH_NOFIRMLINK, path);
	suffix_of(rc == 0 ? path : NULL, sfx, sizeof(sfx));
	P("path.nofirmlink: rc=%d sfx=%s errno=%d", rc, sfx, errno);

	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH_MTMINFO, path);
	suffix_of(rc == 0 ? path : NULL, sfx, sizeof(sfx));
	P("path.mtminfo: rc=%d sfx=%s errno=%d", rc, sfx, errno);

	/* rename behind an open fd: F_GETPATH follows the vnode name */
	rename("gp/f", "gp/g");
	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, path);
	{
		size_t l = strlen(path);

		P("path.renamed: rc=%d ends_g=%d errno=%d", rc,
		    l > 0 && path[l - 1] == 'g', errno);
	}
	close(fd);
	(void)err;
}

/* ---------------- proc_pidpath ---------------- */

static void test_proc(void)
{
	char buf[PROC_PIDPATHINFO_MAXSIZE];
	char small[16];
	int rc;
	pid_t me = getpid();
	const char *eb = strrchr(exe, '/') ? strrchr(exe, '/') + 1 : exe;

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(me, buf, sizeof(buf));
	P("proc.self: rc_pos=%d base_eq=%d errno=%d", rc > 0,
	    rc > 0 && strcmp(strrchr(buf, '/') ? strrchr(buf, '/') + 1 : buf,
	    eb) == 0, errno);

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(1, buf, sizeof(buf));
	{
		size_t l = strlen(buf);

		P("proc.pid1: rc_pos=%d ends_launchd=%d errno=%d", rc > 0,
		    l >= 7 && strcmp(buf + l - 7, "launchd") == 0, errno);
	}

	memset(small, 0, sizeof(small));
	errno = 0;
	rc = proc_pidpath(me, small, sizeof(small));
	P("proc.small16: rc=%d errno=%d", rc, errno);

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(me, buf, 1024);
	P("proc.buf1024: rc_pos=%d errno=%d", rc > 0, errno);

	errno = 0;
	rc = proc_pidpath(99999, buf, sizeof(buf));
	P("proc.badpid: rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = proc_pidpath(-1, buf, sizeof(buf));
	P("proc.negpid: rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = proc_pidpath(0, buf, sizeof(buf));
	P("proc.pid0: rc_pos=%d errno=%d", rc > 0, errno);

	{
		pid_t child = fork();

		if (child == 0) {
			pause();
			_exit(0);
		}
		usleep(20000);
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = proc_pidpath(child, buf, sizeof(buf));
		{
			size_t l = strlen(buf);

			P("proc.child: rc_pos=%d ends_exe=%d errno=%d", rc > 0,
			    l >= strlen(eb) && strcmp(buf + l - strlen(eb), eb) == 0,
			    errno);
		}
		kill(child, SIGKILL);
		waitpid(child, NULL, 0);
	}

	{
		struct proc_vnodepathinfo vi;
		char sfx[PATH_MAX];
		int n;

		memset(&vi, 0, sizeof(vi));
		n = proc_pidinfo(me, PROC_PIDVNODEPATHINFO, 0, &vi, sizeof(vi));
		suffix_of(vi.pvi_cdir.vip_path, sfx, sizeof(sfx));
		P("proc.vnode: info=%d cwd_suffix=%s", n == (int)sizeof(vi), sfx);
	}
}


/* ---------------- check mode ---------------- */

static char **
read_lines(const char *path, int *count)
{
	FILE *f = fopen(path, "r");
	char **v = NULL;
	char buf[4096];
	int n = 0, cap = 0;

	*count = 0;
	if (f == NULL)
		return NULL;
	while (fgets(buf, sizeof(buf), f)) {
		size_t l = strlen(buf);

		while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r'))
			buf[--l] = 0;
		if (n == cap) {
			cap = cap ? cap * 2 : 128;
			v = realloc(v, (size_t)cap * sizeof(*v));
		}
		v[n++] = strdup(buf);
	}
	fclose(f);
	*count = n;
	return v;
}

static size_t
check_name_len(const char *line)
{
	const char *c = strchr(line, ':');

	return c ? (size_t)(c - line) : strlen(line);
}

static int
match_variant(char **variants, int vcount, const char *golden,
    const char **reason)
{
	for (int i = 0; i < vcount; i++) {
		const char *line = variants[i];
		const char *tab = strchr(line, '\t');
		size_t len = tab ? (size_t)(tab - line) : strlen(line);

		if (strlen(golden) == len && strncmp(golden, line, len) == 0) {
			*reason = tab ? tab + 1 : "no reason";
			return 1;
		}
	}
	return 0;
}

static int
run_check(const char *goldenfile, const char *variantsfile)
{
	char tmpl[] = "/tmp/c45check.XXXXXX";
	char exepath[PATH_MAX];
	uint32_t sz = sizeof(exepath);
	int fd, status = 0, gcount = 0, acount = 0, diffs = 0, nvariants = 0;
	int vcount = 0;
	char **variants = NULL;
	pid_t pid;

	if (_NSGetExecutablePath(exepath, &sz) != 0) {
		P("C45-CHECK FAIL reason=exe-path");
		return 2;
	}
	{
		char realexe[PATH_MAX];

		if (realpath(exepath, realexe) != NULL)
			snprintf(exepath, sizeof(exepath), "%s", realexe);
	}
	char **golden = read_lines(goldenfile, &gcount);
	if (golden == NULL || gcount == 0) {
		P("C45-CHECK FAIL reason=golden-unreadable file=%s", goldenfile);
		return 2;
	}
	if (variantsfile != NULL && *variantsfile != '\0') {
		variants = read_lines(variantsfile, &vcount);
		if (variants == NULL) {
			P("C45-CHECK FAIL reason=variants-unreadable file=%s",
			    variantsfile);
			return 2;
		}
	}
	fd = mkstemp(tmpl);
	if (fd < 0) {
		P("C45-CHECK FAIL reason=mkstemp errno=%d", errno);
		return 2;
	}
	pid = fork();
	if (pid == 0) {
		dup2(fd, STDOUT_FILENO);
		close(fd);
		execl(exepath, exepath, (char *)NULL);
		_exit(127);
	}
	close(fd);
	waitpid(pid, &status, 0);

	char **actual = read_lines(tmpl, &acount);
	unlink(tmpl);
	if (actual == NULL) {
		P("C45-CHECK FAIL reason=no-output status=%d", status);
		return 2;
	}
	for (int i = 0; i < acount; i++)
		P("%s", actual[i]);

	int *used = calloc((size_t)acount, sizeof(int));
	for (int i = 0; i < gcount; i++) {
		int hit = -1;
		for (int j = 0; j < acount; j++)
			if (!used[j] && strcmp(golden[i], actual[j]) == 0) {
				hit = j;
				break;
			}
		if (hit >= 0) {
			used[hit] = 1;
			continue;
		}
		const char *reason = NULL;
		if (match_variant(variants, vcount, golden[i], &reason)) {
			size_t nl = check_name_len(golden[i]);
			int vhit = -1;

			for (int j = 0; j < acount; j++)
				if (!used[j] && check_name_len(actual[j]) == nl &&
				    strncmp(actual[j], golden[i], nl) == 0 &&
				    actual[j][nl] == ':') {
					vhit = j;
					break;
				}
			if (vhit >= 0) {
				used[vhit] = 1;
				P("C45-VARIANT %s [%s]", actual[vhit], reason);
			} else {
				P("C45-VARIANT absent %.*s [%s]", (int)nl,
				    golden[i], reason);
			}
			nvariants++;
			continue;
		}
		P("C45-DIFF missing: %s", golden[i]);
		diffs++;
	}
	for (int j = 0; j < acount; j++)
		if (!used[j]) {
			P("C45-DIFF guest-only: %s", actual[j]);
			diffs++;
		}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		P("C45-DIFF child-status: %d", status);
		diffs++;
	}
	if (diffs == 0)
		P("C45-CHECK PASS n=%d variants=%d", gcount, nvariants);
	else
		P("C45-CHECK FAIL diffs=%d golden=%d guest=%d", diffs,
		    gcount, acount);
	return diffs == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
	uint32_t sz = sizeof(exe);

	if (argc > 2 && strcmp(argv[1], "--check") == 0)
		return run_check(argv[2], argc > 3 ? argv[3] : NULL);
	if (argc > 1 && strcmp(argv[1], "report") == 0)
		return child_report(argc, argv);

	if (_NSGetExecutablePath(exe, &sz) != 0) {
		printf("exe-path-fail\n");
		return 2;
	}
	{
		char real[PATH_MAX];

		if (realpath(exe, real))
			snprintf(exe, sizeof(exe), "%s", real);
	}
	for (int fd = 3; fd < 64; fd++)
		close(fd);
	umask(022);

	{
		const char *work = getenv("C45_WORKDIR");

		if (!work || !*work)
			work = "/tmp/c45work";
		rm_rf(work);
		if (mkdir(work, 0755) != 0 && errno != EEXIST) {
			printf("mkdir-fail errno=%d\n", errno);
			return 2;
		}
		if (chdir(work) != 0 || getcwd(base, sizeof(base)) == NULL) {
			printf("base-fail\n");
			return 2;
		}

	}

	P("C45-BEGIN");
	alarm(60);
	test_spawn();
	test_clonefile();
	test_bulk();
	test_copyfile();
	test_getpath();
	test_proc();
	P("C45-END rc=0");
	return 0;
}
