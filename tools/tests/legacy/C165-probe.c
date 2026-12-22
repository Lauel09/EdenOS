/* SPDX-License-Identifier: MPL-2.0 */
/* C165 differential probe: libsystem_kernel CANON Phase 1 candidates
 * (posix_spawn attrs, clonefile family, getattrlistbulk, copyfile,
 * F_GETPATH, proc_pidpath).  Each case runs in a fork so a crash is one
 * line.  Prints deterministic codes, errnos and booleans only - no
 * pids, paths or pointers.
 * Usage: C165-probe [--check <golden>]
 *        C165-probe --child-pgid | --child-mask */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/attr.h>
#include <sys/wait.h>
#include <sys/param.h>
#include <mach-o/dyld.h>
#include <copyfile.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <unistd.h>

extern char **environ;

static FILE *g_out;
static char g_td[PATH_MAX];

static void
emit(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vfprintf(g_out, fmt, ap);
	va_end(ap);
	fputc('\n', g_out);
}

static void
case_run(const char *name, void (*fn)(void))
{
	pid_t pid;
	int st;

	fflush(g_out);
	pid = fork();
	if (pid == 0) {
		fn();
		fflush(g_out);
		_exit(0);
	}
	if (pid < 0) {
		emit("%s fork_errno=%d", name, errno);
		return;
	}
	if (waitpid(pid, &st, 0) != pid) {
		emit("%s wait_errno=%d", name, errno);
		return;
	}
	if (WIFSIGNALED(st)) {
		emit("%s signal=%d", name, WTERMSIG(st));
	} else if (WEXITSTATUS(st) != 0) {
		emit("%s exit=%d", name, WEXITSTATUS(st));
	}
}

static void
case_dir(const char *name)
{
	char buf[PATH_MAX];

	snprintf(buf, sizeof(buf), "%s/%s", g_td, name);
	mkdir(buf, 0700);
	if (chdir(buf) != 0) {
		emit("%s chdir_errno=%d", name, errno);
	}
}

static int
write_file(const char *path, const char *data, mode_t mode)
{
	int fd;
	size_t len = strlen(data);
	ssize_t n;

	fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, mode);
	if (fd < 0) {
		return -1;
	}
	n = write(fd, data, len);
	close(fd);
	return n == (ssize_t)len ? 0 : -1;
}

static int
file_eq(const char *path, const char *data)
{
	char buf[256];
	int fd;
	ssize_t n;

	fd = open(path, O_RDONLY);
	if (fd < 0) {
		return 0;
	}
	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n < 0) {
		return 0;
	}
	buf[n] = '\0';
	return strcmp(buf, data) == 0;
}

static void *
sym(const char *name)
{
	return dlsym(RTLD_DEFAULT, name);
}

static void
case_fgetpath(void)
{
	char buf[PATH_MAX], cwd[PATH_MAX];
	int fd, r, suffix;

	case_dir("fgetpath");
	if (getcwd(cwd, sizeof(cwd)) == NULL) {
		cwd[0] = '\0';
	}
	fd = open(".", O_RDONLY);
	memset(buf, 0, sizeof(buf));
	r = fcntl(fd, F_GETPATH, buf);
	emit("fgetpath.dot r=%d eq_cwd=%d", r, r == 0 && strcmp(buf, cwd) == 0);
	close(fd);

	write_file("f1", "x", 0644);
	fd = open("f1", O_RDONLY);
	memset(buf, 0, sizeof(buf));
	r = fcntl(fd, F_GETPATH, buf);
	suffix = r == 0 && strlen(buf) >= 3 && strcmp(buf + strlen(buf) - 3, "/f1") == 0;
	emit("fgetpath.file r=%d suffix=%d", r, suffix);
	unlink("f1");
	memset(buf, 0, sizeof(buf));
	r = fcntl(fd, F_GETPATH, buf);
	suffix = r == 0 && strlen(buf) >= 3 && strcmp(buf + strlen(buf) - 3, "/f1") == 0;
	emit("fgetpath.unlinked r=%d suffix=%d", r, suffix);
	errno = 0;
	r = fcntl(-1, F_GETPATH, buf);
	emit("fgetpath.badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_GETPATH, (char *)NULL);
	emit("fgetpath.nullbuf r=%d errno=%d", r, errno);
	close(fd);
}

static void
case_procpidpath(void)
{
	int (*pp)(int, void *, uint32_t);
	char buf[PATH_MAX], exe[PATH_MAX], real[PATH_MAX], *rp;
	uint32_t sz = sizeof(exe);
	int r, eq, r_eq_len;

	case_dir("procpidpath");
	pp = (int (*)(int, void *, uint32_t))sym("proc_pidpath");
	if (pp == NULL) {
		emit("procpidpath missing");
		return;
	}
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		exe[0] = '\0';
	}
	rp = realpath(exe, real);
	if (rp == NULL) {
		strlcpy(real, exe, sizeof(real));
	}

	memset(buf, 0, sizeof(buf));
	errno = 0;
	r = pp(getpid(), buf, sizeof(buf));
	eq = strcmp(buf, real) == 0;
	r_eq_len = r == (int)strlen(buf);
	emit("procpidpath.self errno=%d eq=%d r_eq_len=%d",
	    errno, eq, r_eq_len);

	errno = 0;
	r = pp(getpid(), buf, 1);
	emit("procpidpath.tiny r=%d errno=%d", r, errno);

	errno = 0;
	r = pp(-1, buf, sizeof(buf));
	emit("procpidpath.badpid r=%d errno=%d", r, errno);

	errno = 0;
	r = pp(0x7ffffff0, buf, sizeof(buf));
	emit("procpidpath.nopid r=%d errno=%d", r, errno);

	errno = 0;
	r = pp(getpid(), NULL, 0);
	emit("procpidpath.null r=%d errno=%d", r, errno);
}

static void
case_misc(void)
{
	uint64_t vals[4] = { 0, 1, 12345, ~(uint64_t)0 };
	unsigned int pvals[8] = { 0, 1, 0x35, 0x100, 0xffffffffu,
	    0x00060100, 0x0006ff00, 0x00010001 };
	size_t i;
	extern uint64_t kdebug_timestamp_from_absolute(uint64_t);
	extern uint64_t kdebug_timestamp_from_continuous(uint64_t);
	extern unsigned int mach_msg_priority_encode(uint8_t, uint8_t, int);
	extern unsigned int mach_msg_priority_qos(unsigned int);
	extern int mach_msg_priority_relpri(unsigned int);
	extern unsigned int mach_msg_priority_overide_qos(unsigned int);
	extern int mach_msg_priority_is_pthread_priority(unsigned int);

	for (i = 0; i < 4; i++) {
		uint64_t t = vals[i];

		emit("misc.kdebug_abs t_eq=%d",
		    kdebug_timestamp_from_absolute(t) == t);
		emit("misc.kdebug_cont t_eq=%d",
		    kdebug_timestamp_from_continuous(t) == t);
	}
	emit("misc.prio_encode e=0x%x", mach_msg_priority_encode(5, 2, 3));
	emit("misc.prio_encode2 e=0x%x", mach_msg_priority_encode(0, 0, 0));
	emit("misc.prio_encode3 e=0x%x", mach_msg_priority_encode(1, 7, 1));
	emit("misc.prio_encode4 e=0x%x", mach_msg_priority_encode(7, 6, 0x100));
	for (i = 0; i < 8; i++) {
		unsigned int p = pvals[i];

		emit("misc.prio p=0x%x qos=0x%x relpri=%d overide=0x%x is_pth=%d",
		    p, mach_msg_priority_qos(p), mach_msg_priority_relpri(p),
		    mach_msg_priority_overide_qos(p),
		    mach_msg_priority_is_pthread_priority(p));
	}
}

static void
case_getattrlistbulk(void)
{
	struct attrlist al;
	char buf[4096];
	int fd, n, total = 0, calls = 0, last = -1, err = 0;

	case_dir("galb");
	mkdir("d", 0700);
	write_file("d/a", "a", 0644);
	write_file("d/b", "bb", 0644);
	write_file("d/c", "ccc", 0644);
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE;

	fd = open("d", O_RDONLY);
	errno = 0;
	while ((n = getattrlistbulk(fd, &al, buf, sizeof(buf), 0)) > 0) {
		total += n;
		calls++;
		last = n;
		if (calls > 8) {
			break;
		}
	}
	if (n < 0) {
		err = errno;
	}
	emit("galb.read calls=%d total=%d last=%d final=%d errno=%d",
	    calls, total, last, n, err);
	close(fd);

	fd = open("d", O_RDONLY);
	errno = 0;
	n = getattrlistbulk(fd, &al, buf, 4, 0);
	emit("galb.small n=%d errno=%d", n, errno);
	close(fd);

	fd = open("d/a", O_RDONLY);
	errno = 0;
	n = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
	emit("galb.file n=%d errno=%d", n, errno);
	close(fd);

	errno = 0;
	n = getattrlistbulk(-1, &al, buf, sizeof(buf), 0);
	emit("galb.badfd n=%d errno=%d", n, errno);
}

static void
case_copyfile(void)
{
	int (*cp)(const char *, const char *, void *, uint32_t);
	int (*fc)(int, int, void *, uint32_t);
	void *(*sa)(void);
	int (*sf)(void *);
	struct stat ss, ds;
	int r, sfd, dfd, mode_eq = 0;
	void *st;

	case_dir("copyfile");
	cp = (int (*)(const char *, const char *, void *, uint32_t))sym("copyfile");
	fc = (int (*)(int, int, void *, uint32_t))sym("fcopyfile");
	sa = (void *(*)(void))sym("copyfile_state_alloc");
	sf = (int (*)(void *))sym("copyfile_state_free");
	if (cp == NULL) {
		emit("copyfile missing");
		return;
	}
	write_file("src", "hello", 0640);

	errno = 0;
	r = cp("src", "dst", NULL, COPYFILE_ALL);
	stat("src", &ss);
	stat("dst", &ds);
	mode_eq = (ss.st_mode & 07777) == (ds.st_mode & 07777);
	emit("copyfile.all r=%d errno=%d content=%d mode_eq=%d",
	    r, errno, file_eq("dst", "hello"), mode_eq);

	errno = 0;
	r = cp("src", "dst", NULL, COPYFILE_EXCL);
	emit("copyfile.excl r=%d errno=%d", r, errno);

	errno = 0;
	r = cp("missing", "dst2", NULL, COPYFILE_ALL);
	emit("copyfile.missing r=%d errno=%d", r, errno);

	errno = 0;
	r = cp("src", "dst2", NULL, COPYFILE_DATA);
	emit("copyfile.data r=%d errno=%d content=%d",
	    r, errno, file_eq("dst2", "hello"));

	if (fc != NULL && sa != NULL && sf != NULL) {
		sfd = open("src", O_RDONLY);
		dfd = open("dst3", O_CREAT | O_TRUNC | O_WRONLY, 0644);
		st = sa();
		errno = 0;
		r = fc(sfd, dfd, st, COPYFILE_DATA);
		emit("copyfile.fcopy r=%d errno=%d content=%d",
		    r, errno, file_eq("dst3", "hello"));
		sf(st);
		close(sfd);
		close(dfd);
	} else {
		emit("copyfile.fcopy missing");
	}
}

static void
case_clonefile(void)
{
	int (*cf)(const char *, const char *, uint32_t);
	int (*cfa)(int, const char *, int, const char *, uint32_t);
	int (*fcfa)(int, int, const char *, uint32_t);
	struct stat ss, ds;
	int r, fd, mode_eq = 0;

	case_dir("clonefile");
	cf = (int (*)(const char *, const char *, uint32_t))sym("clonefile");
	cfa = (int (*)(int, const char *, int, const char *, uint32_t))sym("clonefileat");
	fcfa = (int (*)(int, int, const char *, uint32_t))sym("fclonefileat");
	if (cf == NULL) {
		emit("clonefile missing");
		return;
	}
	write_file("src", "hello", 0640);

	errno = 0;
	r = cf("src", "dst", 0);
	stat("src", &ss);
	stat("dst", &ds);
	mode_eq = (ss.st_mode & 07777) == (ds.st_mode & 07777);
	emit("clonefile.basic r=%d errno=%d content=%d mode_eq=%d",
	    r, errno, file_eq("dst", "hello"), mode_eq);

	errno = 0;
	r = cf("src", "dst", 0);
	emit("clonefile.exist r=%d errno=%d", r, errno);

	errno = 0;
	r = cf("missing", "dst2", 0);
	emit("clonefile.missing r=%d errno=%d", r, errno);

	errno = 0;
	r = cf("src", "dst3", 0x40000000);
	emit("clonefile.badflag r=%d errno=%d", r, errno);

	if (cfa != NULL) {
		errno = 0;
		r = cfa(AT_FDCWD, "src", AT_FDCWD, "dst4", 0);
		emit("clonefileat.basic r=%d errno=%d content=%d",
		    r, errno, file_eq("dst4", "hello"));
	} else {
		emit("clonefileat missing");
	}

	if (fcfa != NULL) {
		fd = open("src", O_RDONLY);
		errno = 0;
		r = fcfa(fd, AT_FDCWD, "dst5", 0);
		emit("fclonefileat.basic r=%d errno=%d content=%d",
		    r, errno, file_eq("dst5", "hello"));
		close(fd);
	} else {
		emit("fclonefileat missing");
	}
}

static void
case_spawnattrs(void)
{
	posix_spawnattr_t at;
	short fl = -1;
	pid_t pg = -1;
	sigset_t ss, gs;
	int r;
	int (*lt)(void *, uint64_t);
	int (*cb)(void *, uint64_t);
	int (*sap)(void *, size_t, void *, size_t *);
	int (*gap)(void *, size_t, void *, size_t *);
	cpu_type_t pref[2] = { CPU_TYPE_ARM64, CPU_TYPE_X86_64 };
	cpu_type_t got[2] = { 0, 0 };
	size_t count, gotcount = 0;

	case_dir("spawnattrs");
	r = posix_spawnattr_init(&at);
	emit("spawnattr.init r=%d", r);
	r = posix_spawnattr_getflags(&at, &fl);
	emit("spawnattr.getflags0 r=%d fl=%d", r, fl);
	r = posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK);
	emit("spawnattr.setflags r=%d", r);
	r = posix_spawnattr_getflags(&at, &fl);
	emit("spawnattr.getflags1 r=%d eq=%d", r,
	    fl == (POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK));
	r = posix_spawnattr_setpgroup(&at, 4321);
	r |= posix_spawnattr_getpgroup(&at, &pg);
	emit("spawnattr.pgroup r=%d eq=%d", r, pg == 4321);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	r = posix_spawnattr_setsigmask(&at, &ss);
	r |= posix_spawnattr_getsigmask(&at, &gs);
	emit("spawnattr.sigmask r=%d eq=%d", r, sigismember(&gs, SIGUSR1));
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR2);
	r = posix_spawnattr_setsigdefault(&at, &ss);
	r |= posix_spawnattr_getsigdefault(&at, &gs);
	emit("spawnattr.sigdefault r=%d eq=%d", r, sigismember(&gs, SIGUSR2));

	lt = (int (*)(void *, uint64_t))sym("posix_spawnattr_set_launch_type_np");
	cb = (int (*)(void *, uint64_t))sym("posix_spawnattr_set_crash_behavior_np");
	sap = (int (*)(void *, size_t, void *, size_t *))sym("posix_spawnattr_setarchpref_np");
	gap = (int (*)(void *, size_t, void *, size_t *))sym("posix_spawnattr_getarchpref_np");
	if (lt != NULL) {
		uint64_t vals[4] = { 0, 1, 2, 0xffffffffULL };
		size_t i;

		errno = 0;
		r = lt(NULL, 0);
		emit("spawnattr.launch_null r=%d errno=%d", r, errno);
		for (i = 0; i < 4; i++) {
			posix_spawnattr_t a2;

			posix_spawnattr_init(&a2);
			r = lt(&a2, vals[i]);
			emit("spawnattr.launch_v=%llu r=%d",
			    (unsigned long long)vals[i], r);
			posix_spawnattr_destroy(&a2);
		}
	} else {
		emit("spawnattr.launch missing");
	}
	if (cb != NULL) {
		uint64_t vals[4] = { 0, 1, 2, 0xffffffffULL };
		size_t i;

		errno = 0;
		r = cb(NULL, 0);
		emit("spawnattr.crash_null r=%d errno=%d", r, errno);
		for (i = 0; i < 4; i++) {
			posix_spawnattr_t a2;

			posix_spawnattr_init(&a2);
			r = cb(&a2, vals[i]);
			emit("spawnattr.crash_v=%llu r=%d",
			    (unsigned long long)vals[i], r);
			posix_spawnattr_destroy(&a2);
		}
	} else {
		emit("spawnattr.crash missing");
	}
	if (sap != NULL && gap != NULL) {
		count = 2;
		r = sap(&at, 2, pref, &count);
		emit("spawnattr.setarchpref r=%d count=%zu", r, count);
		count = 2;
		r = gap(&at, 2, got, &gotcount);
		emit("spawnattr.getarchpref r=%d count=%zu eq=%d", r, gotcount,
		    gotcount == 2 && got[0] == pref[0] && got[1] == pref[1]);
		count = 0;
		r = sap(&at, 0, pref, &count);
		emit("spawnattr.setarchpref0 r=%d count=%zu", r, count);
		count = 0;
		r = gap(&at, 0, got, &gotcount);
		emit("spawnattr.getarchpref0 r=%d count=%zu", r, gotcount);
		pref[0] = (cpu_type_t)0x1234;
		count = 1;
		r = sap(&at, 1, pref, &count);
		emit("spawnattr.setarchpref_bad r=%d count=%zu", r, count);
	} else {
		emit("spawnattr.archpref missing");
	}

	posix_spawnattr_destroy(&at);
	errno = 0;
	r = posix_spawnattr_getflags(&at, &fl);
	emit("spawnattr.destroyed r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawnattr_setflags(NULL, 0);
	emit("spawnattr.null_setflags r=%d errno=%d", r, errno);
}

static void
case_spawnapply(void)
{
	posix_spawnattr_t at;
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);
	char *argv[3];
	pid_t pid;
	int st, r;

	case_dir("spawnapply");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("spawnapply noexe");
		return;
	}
	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
	posix_spawnattr_setpgroup(&at, 0);
	argv[0] = exe;
	argv[1] = "--child-pgid";
	argv[2] = NULL;
	errno = 0;
	r = posix_spawn(&pid, exe, NULL, &at, argv, environ);
	emit("spawnapply.pgid r=%d errno=%d", r, errno);
	if (r == 0) {
		waitpid(pid, &st, 0);
		emit("spawnapply.pgid child_exit=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}
	posix_spawnattr_destroy(&at);
}

static void
rm_rf(const char *path)
{
	struct stat sb;
	char cmd[PATH_MAX + 16];

	if (lstat(path, &sb) != 0) {
		return;
	}
	if (S_ISDIR(sb.st_mode)) {
		/* Small fixed tree: let the shell do it, path is ours. */
		snprintf(cmd, sizeof(cmd), "rm -rf '%s'", path);
		if (system(cmd) != 0) {
			/* nothing to do */
		}
	} else {
		unlink(path);
	}
}

static void
emit_cases(void)
{
	snprintf(g_td, sizeof(g_td), "/tmp/C165.XXXXXX");
	if (mkdtemp(g_td) == NULL) {
		printf("C165 FAIL reason=mkdtemp errno=%d\n", errno);
		return;
	}
	case_run("fgetpath", case_fgetpath);
	case_run("procpidpath", case_procpidpath);
	case_run("galb", case_getattrlistbulk);
	case_run("copyfile", case_copyfile);
	case_run("clonefile", case_clonefile);
	case_run("spawnattrs", case_spawnattrs);
	case_run("spawnapply", case_spawnapply);
	case_run("misc", case_misc);
	rm_rf(g_td);
}

static int
capture(char *out, size_t outsz)
{
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);
	int fds[2], st;
	pid_t pid;
	ssize_t n;
	size_t off = 0;

	if (_NSGetExecutablePath(exe, &sz) != 0) {
		return -1;
	}
	if (pipe(fds) != 0) {
		return -1;
	}
	pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], 1);
		close(fds[1]);
		execl(exe, exe, "--emit", (char *)NULL);
		_exit(127);
	}
	close(fds[1]);
	while (off < outsz - 1 && (n = read(fds[0], out + off, outsz - 1 - off)) > 0) {
		off += n;
	}
	out[off] = '\0';
	close(fds[0]);
	if (waitpid(pid, &st, 0) != pid || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
		return -1;
	}
	return (int)off;
}

static int
run_check(const char *golden)
{
	char *mine = NULL, *g = NULL;
	size_t glen = 0;
	FILE *gf;
	int n = 0, diffs = 0;

	mine = malloc(1 << 20);
	if (mine == NULL || capture(mine, 1 << 20) < 0) {
		printf("C165-CHECK FAIL reason=capture\n");
		free(mine);
		return 1;
	}

	gf = fopen(golden, "r");
	if (gf == NULL) {
		printf("C165-CHECK FAIL reason=golden_open errno=%d\n", errno);
		free(mine);
		return 1;
	}
	if (fseek(gf, 0, SEEK_END) != 0) {
		fclose(gf);
		free(mine);
		return 1;
	}
	glen = (size_t)ftell(gf);
	rewind(gf);
	g = malloc(glen + 1);
	if (g == NULL || fread(g, 1, glen, gf) != glen) {
		fclose(gf);
		free(g);
		free(mine);
		return 1;
	}
	g[glen] = '\0';
	fclose(gf);

	{
		char *msave = NULL, *gl = g, *gsave = NULL;
		char *mline, *geline;

		for (;;) {
			mline = strtok_r(mine, "\n", &msave);
			mine = NULL;
			geline = strtok_r(gl, "\n", &gsave);
			gl = NULL;
			if (mline == NULL && geline == NULL) {
				break;
			}
			n++;
			if (mline == NULL || geline == NULL || strcmp(mline, geline) != 0) {
				diffs++;
				if (diffs <= 8) {
					printf("C165-DIFF %d mine=[%s] golden=[%s]\n", n,
					    mline != NULL ? mline : "<eof>",
					    geline != NULL ? geline : "<eof>");
				}
			}
		}
	}
	if (diffs == 0) {
		printf("C165-CHECK PASS n=%d\n", n);
	} else {
		printf("C165-CHECK FAIL n=%d diffs=%d\n", n, diffs);
	}
	free(g);
	free(mine);
	return diffs == 0 ? 0 : 1;
}

int
main(int argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "--child-pgid") == 0) {
		return getpid() == getpgrp() ? 0 : 3;
	}
	if (argc > 1 && strcmp(argv[1], "--check") == 0 && argc > 2) {
		return run_check(argv[2]);
	}

	g_out = stdout;
	emit_cases();
	return 0;
}
