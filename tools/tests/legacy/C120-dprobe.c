/* SPDX-License-Identifier: MPL-2.0 */
#define _DARWIN_C_SOURCE 1
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/statvfs.h>
#include <utime.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <crt_externs.h>
#include <db.h>
#include <ndbm.h>
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include "C120-probe.h"

extern int __cxa_atexit(void (*)(void *), void *, void *);

static int cxa_fd = -1;

static void
cxa_out(void *arg)
{
	const char *tag = arg;

	(void)write(cxa_fd, tag, strlen(tag));
}

static void
cxa_h1(void *a) { cxa_out(a); }
static void
cxa_h2(void *a) { cxa_out(a); }
static void
cxa_h3(void *a) { cxa_out(a); }

static int
cmp_int(void *ctx, const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	(void)ctx;
	return x < y ? -1 : x > y ? 1 : 0;
}

static int
cmp_base(const void *a, const void *b)
{
	return cmp_int(NULL, a, b);
}

static int
run_child(const char *path, char *const argv[], int use_wait3)
{
	pid_t pid;
	int st = 0;
	struct rusage ru;

	memset(&ru, 0, sizeof ru);
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		execv(path, argv);
		printf("c120.exec.fail_errno=%d\n", errno);
		_exit(41);
	}
	if (use_wait3) {
		pid_t w = wait3(&st, 0, &ru);
		line("exec.wait3_pid_ok", "%d", w == pid);
		line("exec.wait3_exited", "%d code=%d", WIFEXITED(st),
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		line("exec.wait3_maxrss_pos", "%d", ru.ru_maxrss > 0);
	} else {
		(void)waitpid(pid, &st, 0);
	}
	return st;
}

int
main(int argc, char **argv)
{
	char self[PATH_MAX];
	uint32_t sz = sizeof self;
	mode_t oldumask;

	if (argc > 2 && strcmp(argv[1], "--child") == 0)
		exit(7);
	oldumask = umask(0);
	(void)oldumask;

	{
		char dbdir[] = "/tmp/c120dbXXXXXX";

		if (mkdtemp(dbdir)) {
			char p1[PATH_MAX], p2[PATH_MAX];
			DB *db;
			DBT k, v;
			int r;

			snprintf(p1, sizeof p1, "%s/btree.db", dbdir);
			snprintf(p2, sizeof p2, "%s/hash.db", dbdir);
			db = dbopen(p1, O_RDWR | O_CREAT, 0600, DB_BTREE, NULL);
			line("db.btree_open", "%d", db != NULL);
			if (db) {
				memset(&k, 0, sizeof k);
				memset(&v, 0, sizeof v);
				k.data = (void *)"k1"; k.size = 3;
				v.data = (void *)"v1x"; v.size = 4;
				line("db.put1", "%d", db->put(db, &k, &v, 0));
				v.data = (void *)"v1y";
				line("db.put_dup", "%d", db->put(db, &k, &v, 0));
				memset(&v, 0, sizeof v);
				r = db->get(db, &k, &v, 0);
				line("db.get", "%d val=%s size=%u", r,
				    r == 0 ? (char *)v.data : "-", r == 0 ? v.size : 0);
				k.data = (void *)"nope"; k.size = 5;
				v.data = NULL; v.size = 0;
				line("db.get_missing", "%d", db->get(db, &k, &v, 0));
				k.data = (void *)"k1"; k.size = 3;
				line("db.del", "%d", db->del(db, &k, 0));
				line("db.get_deleted", "%d", db->get(db, &k, &v, 0));
				line("db.seq_empty", "%d", db->seq(db, &k, &v, R_FIRST));
				line("db.close", "%d", db->close(db));
			}
			db = dbopen(p2, O_RDWR | O_CREAT, 0600, DB_HASH, NULL);
			line("db.hash_open", "%d", db != NULL);
			if (db) {
				memset(&k, 0, sizeof k);
				memset(&v, 0, sizeof v);
				k.data = (void *)"a"; k.size = 1;
				v.data = (void *)"1"; v.size = 2;
				line("db.hash_put", "%d", db->put(db, &k, &v, 0));
				memset(&v, 0, sizeof v);
				r = db->get(db, &k, &v, 0);
				line("db.hash_get", "%d val=%s", r,
				    r == 0 ? (char *)v.data : "-");
				line("db.hash_close", "%d", db->close(db));
			}
			errno = 0;
			db = dbopen(p1, O_RDWR, 0600, (DBTYPE)99, NULL);
			line("db.bad_type", "%d errno=%d", db == NULL, errno);
		} else {
			line("db.mkdtemp", "0");
		}
		(void)rmdir(dbdir);
	}

	{
		char dbmdir[] = "/tmp/c120dbmXXXXXX";

		if (mkdtemp(dbmdir)) {
			char p[PATH_MAX];
			DBM *d;
			datum key, val, got;
			int n = 0;

			snprintf(p, sizeof p, "%s/m.db", dbmdir);
			d = dbm_open(p, O_RDWR | O_CREAT, 0600);
			line("dbm.open", "%d", d != NULL);
			if (d) {
				key.dptr = (void *)"k2"; key.dsize = 2;
				val.dptr = (void *)"vv"; val.dsize = 2;
				line("dbm.insert", "%d", dbm_store(d, key, val, DBM_INSERT));
				line("dbm.insert_dup", "%d", dbm_store(d, key, val, DBM_INSERT));
				val.dptr = (void *)"v2";
				line("dbm.replace", "%d", dbm_store(d, key, val, DBM_REPLACE));
				got = dbm_fetch(d, key);
				line("dbm.fetch", "ptr=%d size=%d val=%.*s", got.dptr != NULL,
				    got.dsize, got.dptr ? (int)got.dsize : 0,
				    got.dptr ? (char *)got.dptr : "-");
				key.dptr = (void *)"missing"; key.dsize = 7;
				got = dbm_fetch(d, key);
				line("dbm.fetch_missing", "ptr=%d size=%d",
				    got.dptr != NULL, got.dsize);
				{
					datum k3;
					k3.dptr = (void *)"k3"; k3.dsize = 2;
					dbm_store(d, k3, val, DBM_INSERT);
				}
				for (key = dbm_firstkey(d); key.dptr != NULL;
				    key = dbm_nextkey(d))
					n++;
				line("dbm.iter_count", "%d", n);
				key.dptr = (void *)"k2"; key.dsize = 2;
				line("dbm.delete", "%d", dbm_delete(d, key));
				line("dbm.error", "%d", dbm_error(d));
				line("dbm.clearerr", "%d", dbm_clearerr(d));
				dbm_close(d);
			}
		}
		(void)rmdir(dbmdir);
	}

	{
		struct statvfs sv;

		errno = 0;
		line("statvfs.tmp", "%d errno=%d", statvfs("/tmp", &sv), errno);
		line("statvfs.namemax", "%lu", (unsigned long)sv.f_namemax);
		line("statvfs.shape", "bsize_pos=%d frsize_pos=%d blocks_pos=%d bfree_le=%d",
		    sv.f_bsize > 0, sv.f_frsize > 0, sv.f_blocks > 0,
		    sv.f_bfree <= sv.f_blocks);
		{
			int fd = open("/tmp", O_RDONLY);
			struct statvfs fsv;

			errno = 0;
			line("fstatvfs.tmp", "%d errno=%d", fstatvfs(fd, &fsv), errno);
			line("fstatvfs.namemax_eq", "%d", fsv.f_namemax == sv.f_namemax);
			line("fstatvfs.shape", "bsize_pos=%d frsize_pos=%d",
			    fsv.f_bsize > 0, fsv.f_frsize > 0);
			close(fd);
		}
	}

	{
		int a1[5] = { 5, 3, 9, 1, 7 };
		int a2[5] = { 5, 3, 9, 1, 7 };
		int i;

		{
			int (*base)(const void *, const void *) = cmp_base;
			psort(a1, 5, sizeof(int), base);
		}
		line("sort.psort", "%d%d%d%d%d", a1[0], a1[1], a1[2], a1[3], a1[4]);
		qsort_b(a2, 5, sizeof(int), ^int(const void *x, const void *y) {
			int p = *(const int *)x, q = *(const int *)y;
			return p < q ? -1 : p > q ? 1 : 0;
		});
		for (i = 0; i < 5; i++)
			line_n("sort.qsort_b_%d", i, "%d", a2[i]);
	}

	{
		char tmpl[] = "/tmp/c120utXXXXXX";
		int fd = mkstemp(tmpl);
		struct timeval tv[2] = { { 1000000, 0 }, { 2000000, 0 } };
		struct utimbuf ub = { 1000000, 2000000 };
		struct stat st;
		char lp[PATH_MAX];

		close(fd);
		errno = 0;
		line("utime.set", "%d errno=%d", utime(tmpl, &ub), errno);
		stat(tmpl, &st);
		line("utime.st", "atime=%ld mtime=%ld", (long)st.st_atime,
		    (long)st.st_mtime);
		line("utime.null", "%d", utime(tmpl, NULL));
		stat(tmpl, &st);
		line("utime.null_now", "atime_gt=%d mtime_gt=%d",
		    (long)st.st_atime > 1000000, (long)st.st_mtime > 2000000);
		snprintf(lp, sizeof lp, "%s.link", tmpl);
		if (symlink(tmpl, lp) == 0) {
			line("lutimes.set", "%d", lutimes(lp, tv));
			lstat(lp, &st);
			line("lutimes.link_st", "atime=%ld mtime=%ld",
			    (long)st.st_atime, (long)st.st_mtime);
			stat(tmpl, &st);
			line("lutimes.target_mtime_kept", "%d",
			    (long)st.st_mtime > 2000000);
			unlink(lp);
		}
		errno = 0;
		line("utime.missing", "%d errno=%d", utime("/tmp/c120nope999", &ub), errno);
		unlink(tmpl);
	}

	{
		int sv[2];
		uid_t u = (uid_t)-1;
		gid_t g = (gid_t)-1;

		line("peer.socketpair", "%d", socketpair(AF_UNIX, SOCK_STREAM, 0, sv));
		line("peer.getpeereid", "%d", getpeereid(sv[0], &u, &g));
		line("peer.same_user", "%d", u == getuid() && g == getgid());
		errno = 0;
		line("peer.badfd", "%d errno=%d", getpeereid(999, &u, &g), errno);
		errno = 0;
		line("sockatmark.fresh", "%d errno=%d", sockatmark(sv[0]), errno);
		close(sv[0]);
		close(sv[1]);
	}

	{
		char tmpl[] = "/tmp/c120lkXXXXXX";
		int fd = mkstemp(tmpl);
		pid_t pid;
		int st;

		line("lockf.lock", "%d", lockf(fd, F_LOCK, 0));
		fflush(stdout);
		pid = fork();
		if (pid == 0)
			_exit(lockf(fd, F_TLOCK, 0) == 0 ? 0 : errno);
		waitpid(pid, &st, 0);
		line("lockf.child_tlock_errno", "%d", WEXITSTATUS(st));
		line("lockf.unlock", "%d", lockf(fd, F_ULOCK, 0));
		fflush(stdout);
		pid = fork();
		if (pid == 0)
			_exit(lockf(fd, F_TLOCK, 0) == 0 ? 0 : errno);
		waitpid(pid, &st, 0);
		line("lockf.child_after_errno", "%d", WEXITSTATUS(st));
		close(fd);
		unlink(tmpl);
	}

	{
		char path[PATH_MAX], dir[PATH_MAX], tmp[PATH_MAX];
		const char *base;
		char *av[4];

		line("exec.selfpath", "%d",
		    _NSGetExecutablePath(self, &sz) == 0);
		snprintf(tmp, sizeof tmp, "%s", self);
		snprintf(dir, sizeof dir, "%s", dirname(tmp));
		base = strrchr(self, '/');
		base = base ? base + 1 : self;
		av[0] = (char *)base;
		av[1] = (char *)"--child";
		av[2] = (char *)"execv";
		av[3] = NULL;
		snprintf(path, sizeof path, "%s/%s", dir, base);
		{
			int st = run_child(path, av, 1);
			line("exec.execv_exited", "%d code=%d", WIFEXITED(st),
			    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		}
		{
			char *eav[4];
			char *envp[2];
			char pathenv[PATH_MAX];

			eav[0] = (char *)base;
			eav[1] = (char *)"--child";
			eav[2] = (char *)"execle";
			eav[3] = NULL;
			snprintf(pathenv, sizeof pathenv, "PATH=%s", dir);
			envp[0] = pathenv;
			envp[1] = NULL;
			{
				pid_t pid;
				int st;

				fflush(stdout);
				pid = fork();
				if (pid == 0) {
					execle(path, base, "--child", "execle", (char *)NULL, envp);
					printf("c120.exec.le_fail=%d\n", errno);
					fflush(stdout);
					_exit(41);
				}
				waitpid(pid, &st, 0);
				line("exec.execle_exited", "%d code=%d", WIFEXITED(st),
				    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
			}
		}
		{
			char *pav[4];
			pid_t pid;
			int st;

			pav[0] = (char *)base;
			pav[1] = (char *)"--child";
			pav[2] = (char *)"execlp";
			pav[3] = NULL;
			setenv("PATH", dir, 1);
			fflush(stdout);
			pid = fork();
			if (pid == 0) {
				execlp(base, base, "--child", "execlp", (char *)NULL);
				printf("c120.exec.lp_fail=%d\n", errno);
				fflush(stdout);
				_exit(41);
			}
			waitpid(pid, &st, 0);
			line("exec.execlp_exited", "%d code=%d", WIFEXITED(st),
			    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		}
		{
			char *pav[4];
			pid_t pid;
			int st;

			pav[0] = (char *)base;
			pav[1] = (char *)"--child";
			pav[2] = (char *)"execvP";
			pav[3] = NULL;
			fflush(stdout);
			pid = fork();
			if (pid == 0) {
				execvP(base, dir, pav);
				printf("c120.exec.vP_fail=%d\n", errno);
				fflush(stdout);
				_exit(41);
			}
			waitpid(pid, &st, 0);
			line("exec.execvP_exited", "%d code=%d", WIFEXITED(st),
			    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		}
		{
			pid_t pid;
			int st;

			fflush(stdout);
			pid = fork();
			if (pid == 0) {
				execlp("c120nope999", "c120nope999", (char *)NULL);
				_exit(errno);
			}
			waitpid(pid, &st, 0);
			line("exec.missing_exited", "%d errno_code=%d", WIFEXITED(st),
			    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		}
	}

	{
		int fds[2];
		pid_t pid;
		int st, n;
		char order[64];

		memset(order, 0, sizeof order);
		line("cxa.pipe", "%d", pipe(fds));
		fflush(stdout);
		pid = fork();
		if (pid == 0) {
			close(fds[0]);
			cxa_fd = fds[1];
			__cxa_atexit(cxa_h1, (void *)"h1", NULL);
			__cxa_atexit(cxa_h2, (void *)"h2", NULL);
			__cxa_atexit(cxa_h3, (void *)"h3", NULL);
			exit(0);
		}
		close(fds[1]);
		n = (int)read(fds[0], order, sizeof order - 1);
		close(fds[0]);
		waitpid(pid, &st, 0);
		line("cxa.order", "%s len=%d", order, n);
	}

	{
		pid_t pid;
		int st;

		fflush(stdout);
		pid = fork();
		if (pid == 0) {
			__assert_rtn("c120func", "C120-dprobe.c", 42, "c120msg");
			_exit(0);
		}
		waitpid(pid, &st, 0);
		line("assert.child", "signaled=%d signo=%d",
		    WIFSIGNALED(st), WIFSIGNALED(st) ? WTERMSIG(st) : -1);
	}

	{
		char xdir[] = "/tmp/c120xdirXXXXXX";
		char xfifo[PATH_MAX];
		char xfile[PATH_MAX];
		filesec_t fs = filesec_init();
		mode_t mm = 0755;
		struct stat st;

		if (mkdtemp(xdir)) {
			char xsub[PATH_MAX];

			snprintf(xsub, sizeof xsub, "%s/sub", xdir);
			line("x_np.filesec", "%d", fs != NULL);
			line("x_np.set_mode_dir", "%d",
			    filesec_set_property(fs, FILESEC_MODE, &mm));
			line("x_np.mkdirx", "%d", mkdirx_np(xsub, fs));
			stat(xsub, &st);
			line("x_np.dir_mode", "%o isdir=%d", st.st_mode & 07777,
			    S_ISDIR(st.st_mode));
			snprintf(xfifo, sizeof xfifo, "%s/fifo", xdir);
			mm = 0640;
			filesec_set_property(fs, FILESEC_MODE, &mm);
			line("x_np.mkfifox", "%d", mkfifox_np(xfifo, fs));
			stat(xfifo, &st);
			line("x_np.fifo_mode", "%o isfifo=%d", st.st_mode & 07777,
			    S_ISFIFO(st.st_mode));
			snprintf(xfile, sizeof xfile, "%s/file", xdir);
			{
				int xfd = open(xfile, O_CREAT | O_WRONLY, 0600);
				close(xfd);
			}
			mm = 04755;
			filesec_set_property(fs, FILESEC_MODE, &mm);
			line("x_np.chmodx", "%d", chmodx_np(xfile, fs));
			stat(xfile, &st);
			line("x_np.file_mode", "%o", st.st_mode & 07777);
			filesec_free(fs);
			unlink(xfile);
			unlink(xfifo);
			rmdir(xsub);
			rmdir(xdir);
		}
	}

	return c120_finish(argc, argv, "C120DP");
}
