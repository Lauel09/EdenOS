/* SPDX-License-Identifier: MPL-2.0 */
/* C123 differential probe: libsystem_kernel named-gap areas, next slice.
 * Extends C35/C45/C52/C99 with unpinned edges of posix_spawn attributes,
 * getattrlistbulk options/bitmaps, copyfile modes/state, F_GETPATH,
 * proc_pidpath sizes and clonefile validation.  Runs identically on the
 * macOS host and in the guest; host output is the golden.  Every line is
 * one check with normalized values (booleans, base-relative suffixes,
 * no pids/inodes/times). */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <libproc.h>
#include <limits.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/attr.h>
#include <sys/clonefile.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <copyfile.h>

extern char **environ;

/* SPI prototypes from Kernel/xnu/libsyscall/wrappers/spawn/spawn_private.h */
extern int posix_spawnattr_getpcontrol_np(const posix_spawnattr_t * __restrict, int * __restrict);
extern int posix_spawnattr_setpcontrol_np(posix_spawnattr_t *, const int);
extern int posix_spawnattr_getprocesstype_np(const posix_spawnattr_t * __restrict, int * __restrict);
extern int posix_spawnattr_setprocesstype_np(posix_spawnattr_t *, const int);
extern int posix_spawnattr_setcpumonitor(posix_spawnattr_t * __restrict, uint64_t, uint64_t);
extern int posix_spawnattr_getcpumonitor(posix_spawnattr_t * __restrict, uint64_t *, uint64_t *);
extern int posix_spawnattr_setcpumonitor_default(posix_spawnattr_t * __restrict);
extern int posix_spawnattr_set_qos_clamp_np(const posix_spawnattr_t * __restrict, uint64_t);
extern int posix_spawnattr_get_qos_clamp_np(const posix_spawnattr_t * __restrict, uint64_t * __restrict);
extern int posix_spawnattr_set_darwin_role_np(const posix_spawnattr_t * __restrict, uint64_t);
extern int posix_spawnattr_get_darwin_role_np(const posix_spawnattr_t * __restrict, uint64_t * __restrict);
extern int posix_spawnattr_setmacpolicyinfo_np(posix_spawnattr_t * __restrict, const char *, void *, size_t);
extern int posix_spawnattr_set_max_addr_np(const posix_spawnattr_t * __restrict, uint64_t);
extern int posix_spawnattr_set_login_np(const posix_spawnattr_t * __restrict, const char * __restrict);
extern int posix_spawnattr_set_threadlimit_ext(posix_spawnattr_t * __restrict, uint32_t);
extern int posix_spawnattr_set_jetsam_ttr_np(const posix_spawnattr_t * __restrict, uint32_t, uint32_t *);

#define P(...) do { printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } while (0)

static char base[PATH_MAX];

static void rm_rf(const char *path)
{
	char cmd[PATH_MAX + 32];

	snprintf(cmd, sizeof(cmd), "rm -rf '%s'", path);
	if (system(cmd) != 0)
		{}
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

static int ends_with(const char *s, const char *tail)
{
	size_t ls = strlen(s), lt = strlen(tail);

	return ls >= lt && strcmp(s + ls - lt, tail) == 0;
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

static mode_t mode_of(const char *name)
{
	struct stat st;

	if (stat(name, &st) != 0)
		return 0;
	return st.st_mode & 07777;
}

/* ---------------- child mode ---------------- */

static int child_exit(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	return 7;
}

/* ---------------- posix_spawn attributes ---------------- */

static void spawn_attr_checks(void)
{
	posix_spawnattr_t a;
	uint64_t u = 0, u2 = 0;
	int rc, i, v = 0;

	rc = posix_spawnattr_init(&a);
	P("spawn.init rc=%d", rc);

	rc = posix_spawnattr_getpcontrol_np(&a, &v);
	P("spawn.pcontrol_default rc=%d v=%d", rc, v);
	rc = posix_spawnattr_getprocesstype_np(&a, &v);
	P("spawn.processtype_default rc=%d v=%d", rc, v);
	rc = posix_spawnattr_get_qos_clamp_np(&a, &u);
	P("spawn.qos_default rc=%d v=%llu", rc, (unsigned long long)u);
	rc = posix_spawnattr_get_darwin_role_np(&a, &u);
	P("spawn.role_default rc=%d v=%llu", rc, (unsigned long long)u);
	rc = posix_spawnattr_getcpumonitor(&a, &u, &u2);
	P("spawn.cpumon_default rc=%d p=%llu i=%llu", rc,
	    (unsigned long long)u, (unsigned long long)u2);

	/* qos clamp: accepted set is a host constant; print mask of 0..8 */
	{
		unsigned mask = 0;
		uint64_t vals[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 33, 0xffffffffffffffffULL };
		int n = (int)(sizeof(vals) / sizeof(vals[0]));
		int eq = 1;

		for (i = 0; i < n; i++) {
			uint64_t got = 0xdead;

			rc = posix_spawnattr_set_qos_clamp_np(&a, vals[i]);
			if (rc == 0)
				mask |= 1u << (i < 9 ? i : 9);
			posix_spawnattr_get_qos_clamp_np(&a, &got);
			if (rc == 0 && got != vals[i])
				eq = 0;
		}
		P("spawn.qos_set mask08_33_ff=%x roundtrip_eq=%d", mask, eq);
	}

	{
		uint64_t vals[] = { 0, 1, 100, 0x7fffffffULL };
		int n = (int)(sizeof(vals) / sizeof(vals[0]));

		for (i = 0; i < n; i++) {
			uint64_t got = 0xdead;

			rc = posix_spawnattr_set_darwin_role_np(&a, vals[i]);
			posix_spawnattr_get_darwin_role_np(&a, &got);
			P("spawn.role_set v=%llu rc=%d got=%llu",
			    (unsigned long long)vals[i], rc,
			    (unsigned long long)got);
		}
	}

	{
		int vals[] = { 0, 1, 2, 3, -1 };
		int n = (int)(sizeof(vals) / sizeof(vals[0]));
		int acc = 0, eq = 1;

		for (i = 0; i < n; i++) {
			int got = 0xdead;

			rc = posix_spawnattr_setpcontrol_np(&a, vals[i]);
			if (rc == 0)
				acc++;
			posix_spawnattr_getpcontrol_np(&a, &got);
			if (rc == 0 && got != vals[i])
				eq = 0;
		}
		P("spawn.pcontrol_set accepted=%d/5 roundtrip_eq=%d", acc, eq);
	}

	{
		int vals[] = { 0, 1, 2, 3, 4, 5, 100 };
		int n = (int)(sizeof(vals) / sizeof(vals[0]));
		int acc = 0, eq = 1;

		for (i = 0; i < n; i++) {
			int got = 0xdead;

			rc = posix_spawnattr_setprocesstype_np(&a, vals[i]);
			if (rc == 0)
				acc++;
			posix_spawnattr_getprocesstype_np(&a, &got);
			if (rc == 0 && got != vals[i])
				eq = 0;
		}
		P("spawn.processtype_set accepted=%d/7 roundtrip_eq=%d", acc, eq);
	}

	{
		uint64_t pv[] = { 0, 50, 101, 0xffffffffffffffffULL };
		uint64_t iv[] = { 0, 1000, 7, 1 };
		int acc = 0, eq = 1;

		for (i = 0; i < 4; i++) {
			uint64_t gp = 0xdead, gi = 0xdead;

			rc = posix_spawnattr_setcpumonitor(&a, pv[i], iv[i]);
			if (rc == 0)
				acc++;
			posix_spawnattr_getcpumonitor(&a, &gp, &gi);
			if (rc == 0 && (gp != pv[i] || gi != iv[i]))
				eq = 0;
		}
		rc = posix_spawnattr_setcpumonitor_default(&a);
		posix_spawnattr_getcpumonitor(&a, &u, &u2);
		P("spawn.cpumon_set accepted=%d/4 roundtrip_eq=%d default rc=%d p=%llu i=%llu",
		    acc, eq, rc, (unsigned long long)u, (unsigned long long)u2);
	}

	rc = posix_spawnattr_setmacpolicyinfo_np(&a, NULL, NULL, 0);
	P("spawn.macpolicy_null rc=%d", rc);
	/* posix_spawnattr_set_login_np(attr, NULL) segfaults the host: not probed */
	rc = posix_spawnattr_set_max_addr_np(&a, 0);
	P("spawn.maxaddr0 rc=%d", rc);
	rc = posix_spawnattr_set_threadlimit_ext(&a, 0);
	P("spawn.threadlimit0 rc=%d", rc);
	rc = posix_spawnattr_set_jetsam_ttr_np(&a, 0, NULL);
	P("spawn.jetsam_ttr0 rc=%d", rc);

	/* getters on NULL / destroyed attr */
	P("spawn.qos_get_null rc=%d", posix_spawnattr_get_qos_clamp_np(NULL, &u));
	P("spawn.pcontrol_get_null rc=%d", posix_spawnattr_getpcontrol_np(NULL, &v));
	posix_spawnattr_destroy(&a);

	/* a set attribute must not disturb a plain spawn */
	{
		char *argv[] = { (char *)"sh", (char *)"-c", (char *)"exit 7",
		    NULL };
		pid_t pid = 0;
		int st = 0;

		posix_spawnattr_init(&a);
		posix_spawnattr_set_qos_clamp_np(&a, 1);
		posix_spawnattr_set_darwin_role_np(&a, 100);
		posix_spawnattr_setcpumonitor(&a, 10, 100);
		posix_spawnattr_setpcontrol_np(&a, 1);
		posix_spawnattr_setprocesstype_np(&a, 1);
		errno = 0;
		rc = posix_spawn(&pid, "/bin/sh", NULL, &a, argv, environ);
		if (rc == 0) {
			waitpid(pid, &st, 0);
			P("spawn.effect rc=0 exit=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		} else {
			P("spawn.effect rc=%d errno=%d", rc, errno);
		}
		posix_spawnattr_destroy(&a);
	}
}

/* ---------------- getattrlistbulk ---------------- */

static int bulk_open(const char *dir)
{
	return open(dir, O_RDONLY | O_DIRECTORY);
}

/* parse first entry: returns entry length, fills returned attr set */
static uint32_t bulk_first(char *buf, attribute_set_t *ret, char **payload)
{
	uint32_t len = *(uint32_t *)buf;
	char *q = buf + 4;

	if (ret != NULL && len >= 4 + sizeof(*ret)) {
		memcpy(ret, q, sizeof(*ret));
		q += sizeof(*ret);
	}
	if (payload != NULL)
		*payload = q;
	return len;
}

static void bulk_checks(void)
{
	struct attrlist al;
	char buf[4096];
	int fd, rc;

	rm_rf("bk");
	if (mkdir("bk", 0755) != 0)
		{}
	mkfile("bk/f1", "1", 0640);
	mkfile("bk/f2", "22", 0644);
	if (mkfifo("bk/fifo", 0644) != 0)
		{}

	/* ATTR_CMN_NAME alone (no RETURNED_ATTRS) */
	fd = bulk_open("bk");
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_NAME;
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
	P("bulk.name_only rc_pos=%d errno=%d", rc > 0, errno);
	close(fd);

	/* invalid bitmap bit and bitmapcount */
	fd = bulk_open("bk");
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | 0x80000000;
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
	P("bulk.bad_bit rc=%d errno=%d", rc, errno);
	close(fd);

	fd = bulk_open("bk");
	memset(&al, 0, sizeof(al));
	al.bitmapcount = 0;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
	P("bulk.bad_mapcount rc=%d errno=%d", rc, errno);
	close(fd);

	/* accessmask + objpermanentid values for f1 */
	{
		int seen = 0, am_pos = 0, perm_pos = 0;


		fd = bulk_open("bk");
		memset(&al, 0, sizeof(al));
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME |
		    ATTR_CMN_ACCESSMASK | ATTR_CMN_OBJPERMANENTID;
		errno = 0;
		rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
		if (rc > 0) {
			char *p = buf;

			for (int e = 0; e < rc; e++) {
				attribute_set_t ret;
				char *q;
				attrreference_t ar;
				uint32_t am;
				uint64_t perm;
				uint32_t len = bulk_first(p, &ret, &q);
				char *name;

				memcpy(&ar, q, sizeof(ar));
				name = q + ar.attr_dataoffset;
				q += sizeof(ar);
				memcpy(&am, q, sizeof(am));
				q += sizeof(am);
				memcpy(&perm, q, sizeof(perm));
				if (strcmp(name, "f1") == 0) {
					seen = 1;
					am_pos = am != 0;
					perm_pos = perm != 0;
				}
				p = (char *)(((uintptr_t)p + len + 7) & ~(uintptr_t)7);
			}
		}
		P("bulk.values n_seen=%d am_pos=%d perm_pos=%d", seen, am_pos, perm_pos);
		close(fd);
	}

	/* FSOPT_PACK_INVAL_ATTRS with ATTR_CMN_ERROR */
	fd = bulk_open("bk");
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_ERROR;
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, sizeof(buf), FSOPT_PACK_INVAL_ATTRS);
	if (rc > 0) {
		attribute_set_t ret;
		char *q;
		uint32_t err = 0xdead;

		bulk_first(buf, &ret, &q);
		memcpy(&err, q, sizeof(err));
		P("bulk.packinval n_pos=%d ret_err=%d err_eq0=%d", rc > 0,
		    (ret.commonattr & ATTR_CMN_ERROR) != 0, err == 0);
	} else {
		P("bulk.packinval rc=%d errno=%d", rc, errno);
	}
	close(fd);

	/* FSOPT_REPORT_FULLSIZE with a buffer too small for a whole entry */
	fd = bulk_open("bk");
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, 32, FSOPT_REPORT_FULLSIZE);
	if (rc > 0) {
		uint32_t len = *(uint32_t *)buf;

		P("bulk.fullsize rc=%d len_gt_buf=%d", rc, len > 32);
	} else {
		P("bulk.fullsize rc=%d errno=%d", rc, errno);
	}
	close(fd);

	/* buffer smaller than the length field */
	fd = bulk_open("bk");
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, 4, 0);
	P("bulk.buf4 rc=%d errno=%d", rc, errno);
	close(fd);

	/* volume name on the directory */
	fd = bulk_open("bk");
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
	al.volattr = ATTR_VOL_NAME;
	errno = 0;
	rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
	if (rc > 0) {
		attribute_set_t ret;
		char *q;
		attrreference_t ar, vr;
		size_t nl = 0;

		bulk_first(buf, &ret, &q);
		memcpy(&ar, q, sizeof(ar));
		q += sizeof(ar);
		memcpy(&vr, q, sizeof(vr));
		nl = vr.attr_length;
		P("bulk.volname rc_pos=%d ret_vol=%d len_pos=%d", rc > 0,
		    (ret.volattr & ATTR_VOL_NAME) != 0, nl > 0);
	} else {
		P("bulk.volname rc=%d errno=%d", rc, errno);
	}
	close(fd);

	/* symlink fd via O_SYMLINK: not a directory */
	if (symlink("f1", "bk/link") == 0) {
		fd = open("bk/link", O_RDONLY | O_SYMLINK);
		memset(&al, 0, sizeof(al));
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
		errno = 0;
		rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
		P("bulk.symlink_fd rc=%d errno=%d", rc, errno);
		close(fd);
	}
}

/* ---------------- copyfile ---------------- */

static int g_skip_calls;

static int skip_cb(int what, int stage, copyfile_state_t state, const char *src,
    const char *dst, void *ctx)
{
	(void)stage; (void)state; (void)src; (void)dst; (void)ctx;
	g_skip_calls++;
	if (what == COPYFILE_DATA)
		return COPYFILE_SKIP;
	return 0;
}

static void copyfile_checks(void)
{
	static const struct {
		const char *tag;
		copyfile_flags_t flags;
	} modes[] = {
		{ "data", COPYFILE_DATA },
		{ "meta", COPYFILE_METADATA },
		{ "xattr", COPYFILE_XATTR },
		{ "nofollow", COPYFILE_NOFOLLOW },
	};
	char xb[32];
	ssize_t xn;
	int rc, i;
	copyfile_state_t st;

	rm_rf("cf");
	if (mkdir("cf", 0755) != 0)
		{}
	mkfile("cf/src", "copy-data", 0642);
	setxattr("cf/src", "user.c123", "zz", 2, 0, 0);

	for (i = 0; i < (int)(sizeof(modes) / sizeof(modes[0])); i++) {
		char dst[64];

		snprintf(dst, sizeof(dst), "cf/out_%s", modes[i].tag);
		errno = 0;
		rc = copyfile("cf/src", dst, NULL, modes[i].flags);
		{
			int e = rc == 0 ? 0 : errno;

			xn = getxattr(dst, "user.c123", xb, sizeof(xb) - 1, 0, 0);
			P("cf.mode_%s rc=%d errno=%d content_eq=%d mode_eq=%d xattr=%d",
			    modes[i].tag, rc, e, file_eq(dst, "copy-data"),
			    mode_of(dst) == 0642, xn == 2);
		}
	}

	/* move removes the source */
	mkfile("cf/mv", "mv-data", 0644);
	errno = 0;
	rc = copyfile("cf/mv", "cf/mvdst", NULL, COPYFILE_MOVE);
	P("cf.move rc=%d errno=%d src_gone=%d dst_exists=%d dst_eq=%d", rc,
	    rc == 0 ? 0 : errno, access("cf/mv", F_OK) != 0,
	    access("cf/mvdst", F_OK) == 0, file_eq("cf/mvdst", "mv-data"));

	/* clone onto an existing destination */
	mkfile("cf/cdst", "old", 0644);
	errno = 0;
	rc = copyfile("cf/src", "cf/cdst", NULL, COPYFILE_CLONE);
	P("cf.clone_exists rc=%d errno=%d", rc, errno);

	/* src == dst */
	errno = 0;
	rc = copyfile("cf/src", "cf/src", NULL, COPYFILE_ALL);
	P("cf.same rc=%d errno=%d content_ok=%d", rc, errno,
	    file_eq("cf/src", "copy-data"));

	/* dest parent missing */
	errno = 0;
	rc = copyfile("cf/src", "cf/nodir/x", NULL, COPYFILE_ALL);
	P("cf.nodir rc=%d errno=%d", rc, errno);

	/* COPYFILE_CHECK reports what differs */
	mkfile("cf/chk", "copy-XXXX", 0600);
	{
		unsigned f = (unsigned)copyfile("cf/src", "cf/chk", NULL,
		    COPYFILE_ALL | COPYFILE_CHECK);

		P("cf.check data=%d meta=%d xattr=%d", (f & COPYFILE_DATA) != 0,
		    (f & COPYFILE_METADATA) != 0, (f & COPYFILE_XATTR) != 0);
	}
	{
		unsigned f = (unsigned)copyfile("cf/src", "cf/src", NULL,
		    COPYFILE_ALL | COPYFILE_CHECK);

		P("cf.check_same zero=%d", f == 0);
	}

	/* copied byte count in the state */
	st = copyfile_state_alloc();
	{
		int sfd = open("cf/src", O_RDONLY);
		int dfd = open("cf/fdout", O_CREAT | O_WRONLY | O_TRUNC, 0644);
		off_t copied = -1;

		errno = 0;
		rc = fcopyfile(sfd, dfd, st, COPYFILE_DATA);
		copyfile_state_get(st, COPYFILE_STATE_COPIED, &copied);
		P("cf.copied rc=%d errno=%d n=%lld", rc, errno,
		    (long long)copied);
		close(sfd);
		close(dfd);
	}
	copyfile_state_free(st);

	/* state set/get roundtrip for a few public keys */
	st = copyfile_state_alloc();
	{
		int forb = 1, got_forb = -1;
		int r1, r2;

		r1 = copyfile_state_set(st, COPYFILE_STATE_FORBID_CROSS_MOUNT,
		    (const void *)&forb);
		r2 = copyfile_state_get(st, COPYFILE_STATE_FORBID_CROSS_MOUNT,
		    &got_forb);
		P("cf.state_setget r1=%d r2=%d got=%d", r1, r2, got_forb);
	}
	copyfile_state_free(st);

	/* callback returning SKIP for the data stage */
	g_skip_calls = 0;
	st = copyfile_state_alloc();
	copyfile_state_set(st, COPYFILE_STATE_STATUS_CB, (const void *)skip_cb);
	errno = 0;
	rc = copyfile("cf/src", "cf/skipout", st, COPYFILE_DATA);
	P("cf.skip rc=%d errno=%d calls_pos=%d", rc, errno, g_skip_calls > 0);
	copyfile_state_free(st);
}

/* ---------------- F_GETPATH ---------------- */

static void getpath_checks(void)
{
	char path[PATH_MAX], sfx[PATH_MAX];
	int fd, rc;
	char dirfd;

	rm_rf("gp");
	if (mkdir("gp", 0755) != 0)
		{}
	mkfile("gp/f", "x", 0644);

	fd = open("gp/f", O_EVTONLY);
	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, path);
	suffix_of(rc == 0 ? path : NULL, sfx, sizeof(sfx));
	P("path.evtonly rc=%d sfx=%s errno=%d", rc, sfx, errno);
	close(fd);

	dirfd = open("gp", O_RDONLY);
	fd = openat(dirfd, "f", O_RDONLY);
	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, path);
	suffix_of(rc == 0 ? path : NULL, sfx, sizeof(sfx));
	P("path.openat rc=%d sfx=%s errno=%d", rc, sfx, errno);
	close(fd);
	close(dirfd);

	/* deep path close to PATH_MAX */
	{
		char deep[PATH_MAX] = "gp/deep";
		char want[PATH_MAX];
		int i;

		mkdir(deep, 0755);
		for (i = 0; i < 30; i++) {
			strcat(deep, "/component_0123456789");
			mkdir(deep, 0755);
		}
		strcat(deep, "/leaf");
		mkfile(deep, "x", 0644);
		fd = open(deep, O_RDONLY);
		memset(path, 0, sizeof(path));
		errno = 0;
		rc = fcntl(fd, F_GETPATH, path);
		suffix_of(rc == 0 ? path : NULL, sfx, sizeof(sfx));
		snprintf(want, sizeof(want), "/%s", deep);
		P("path.deep rc=%d sfx_eq=%d len_gt600=%d", rc,
		    strcmp(sfx, want) == 0, strlen(path) > 600);
		close(fd);
	}

	/* directory renamed behind the fd */
	mkdir("gp/sub", 0755);
	fd = open("gp/sub", O_RDONLY);
	rename("gp/sub", "gp/sub2");
	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, path);
	P("path.renamed_dir rc=%d ends_sub2=%d", rc,
	    rc == 0 && ends_with(path, "/sub2"));
	close(fd);

	/* root directory */
	fd = open("/", O_RDONLY);
	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, path);
	P("path.root rc=%d eq_slash=%d", rc, rc == 0 && strcmp(path, "/") == 0);
	close(fd);

	/* O_SYMLINK fd */
	symlink("f", "gp/l");
	fd = open("gp/l", O_RDONLY | O_SYMLINK);
	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, path);
	P("path.osymlink rc=%d ends_l=%d", rc, rc == 0 && ends_with(path, "/l"));
	close(fd);

	/* file whose directory is unlinked */
	mkdir("gp/unl", 0755);
	mkfile("gp/unl/u", "x", 0644);
	fd = open("gp/unl/u", O_RDONLY);
	unlink("gp/unl/u");
	rmdir("gp/unl");
	memset(path, 0, sizeof(path));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, path);
	P("path.unlinked_dir rc=%d errno=%d", rc, errno);
	close(fd);
}

/* ---------------- proc_pidpath ---------------- */

static void proc_checks(void)
{
	char buf[PROC_PIDPATHINFO_MAXSIZE];
	int rc;

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getpid(), buf, 1);
	P("proc.size1 rc=%d errno=%d", rc, errno);

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getpid(), buf, 2);
	P("proc.size2 rc=%d errno=%d", rc, errno);

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getpid(), buf, 0);
	P("proc.size0 rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = proc_pidpath(getpid(), NULL, sizeof(buf));
	P("proc.nullbuf rc=%d errno=%d", rc, errno);

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getpid(), buf, sizeof(buf));
	P("proc.size_max rc_eq_len1=%d errno=%d", rc == (int)strlen(buf) + 1, errno);

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getpid(), buf, sizeof(buf) + 100);
	P("proc.size_over rc=%d errno=%d", rc, errno);

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getppid(), buf, sizeof(buf));
	P("proc.parent rc_pos=%d nonempty=%d errno=%d", rc > 0, buf[0] != 0,
	    errno);

	/* zombie child: waitid WNOWAIT keeps it a zombie deterministically */
	{
		pid_t child = fork();

		if (child == 0)
			_exit(42);
		if (child > 0) {
			siginfo_t si;
			int wrc = waitid(P_PID, (id_t)child, &si, WEXITED | WNOWAIT);
			int zrc = -2;
			char zbuf[PROC_PIDPATHINFO_MAXSIZE];

			if (wrc == 0) {
				memset(zbuf, 0, sizeof(zbuf));
				errno = 0;
				zrc = proc_pidpath(child, zbuf, sizeof(zbuf));
				P("proc.zombie rc=%d nonempty=%d", zrc,
				    zrc > 0 && zbuf[0] != 0);
			} else {
				P("proc.zombie waitid_rc=%d errno=%d", wrc, errno);
			}
			waitpid(child, NULL, 0);
		}
	}
}

/* ---------------- clonefile validation ---------------- */

static void clone_checks(void)
{
	int rc;

	rm_rf("cl");
	if (mkdir("cl", 0755) != 0)
		{}
	mkfile("cl/src", "clone", 0644);

	errno = 0;
	rc = clonefile("", "cl/x", 0);
	P("clone.empty_src rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = clonefile("cl/src", "", 0);
	P("clone.empty_dst rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = clonefile("cl/missing", "cl/x", CLONE_NOOWNERCOPY);
	P("clone.missing_noowner rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = clonefileat(AT_FDCWD, "cl/missing", AT_FDCWD, "cl/y", 0);
	P("clone.at_missing rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = fclonefileat(-1, AT_FDCWD, "cl/z", 0);
	P("clone.fd_badsrc rc=%d errno=%d", rc, errno);
}

/* ---------------- check mode ---------------- */

static char **read_lines(const char *path, int *count)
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
	const char *c = strchr(line, ' ');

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

static int run_check(const char *goldenfile, const char *variantsfile)
{
	char tmpl[] = "/tmp/c123chk.XXXXXX";
	char outpath[PATH_MAX];
	int tfd, ofd, pfd[2], status = 0, gcount = 0, acount = 0, diffs = 0;
	int vcount = 0, nvariants = 0;
	char **golden, **actual, **variants = NULL;
	pid_t pid;

	golden = read_lines(goldenfile, &gcount);
	if (golden == NULL) {
		P("C123-CHECK FAIL reason=golden-unreadable");
		return 1;
	}
	if (variantsfile != NULL && *variantsfile != '\0') {
		variants = read_lines(variantsfile, &vcount);
		if (variants == NULL) {
			P("C123-CHECK FAIL reason=variants-unreadable file=%s",
			    variantsfile);
			return 1;
		}
	}
	tfd = mkstemp(tmpl);
	if (tfd < 0) {
		P("C123-CHECK FAIL reason=tmp");
		return 1;
	}
	close(tfd);
	snprintf(outpath, sizeof(outpath), "%s", tmpl);
	unlink(outpath);
	ofd = open(outpath, O_CREAT | O_WRONLY | O_TRUNC, 0600);
	if (ofd < 0 || pipe(pfd) != 0) {
		P("C123-CHECK FAIL reason=out");
		return 1;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		char self[PATH_MAX];
		uint32_t sz = sizeof(self);

		close(pfd[0]);
		dup2(ofd, 1);
		dup2(ofd, 2);
		if (_NSGetExecutablePath(self, &sz) != 0)
			_exit(127);
		execl(self, self, NULL);
		_exit(127);
	}
	close(pfd[0]);
	close(pfd[1]);
	close(ofd);
	waitpid(pid, &status, 0);
	actual = read_lines(outpath, &acount);
	unlink(outpath);
	if (actual == NULL) {
		P("C123-CHECK FAIL reason=no-output");
		return 1;
	}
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
				    actual[j][nl] == ' ') {
					vhit = j;
					break;
				}
			if (vhit >= 0) {
				used[vhit] = 1;
				P("C123-VARIANT %s [%s]", actual[vhit], reason);
			} else {
				P("C123-VARIANT absent %.*s [%s]", (int)nl,
				    golden[i], reason);
			}
			nvariants++;
			continue;
		}
		P("C123-DIFF missing: %s", golden[i]);
		diffs++;
	}
	for (int j = 0; j < acount; j++)
		if (!used[j]) {
			P("C123-DIFF guest-only: %s", actual[j]);
			diffs++;
		}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		P("C123-DIFF child-status: %d", status);
		diffs++;
	}
	if (diffs == 0)
		P("C123-CHECK PASS n=%d variants=%d", gcount, nvariants);
	else
		P("C123-CHECK FAIL diffs=%d golden=%d guest=%d", diffs, gcount,
		    acount);
	return diffs == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
	if (argc > 2 && strcmp(argv[1], "--check") == 0)
		return run_check(argv[2], argc > 3 ? argv[3] : NULL);
	if (argc > 1 && strcmp(argv[1], "exit") == 0)
		return child_exit(argc, argv);

	for (int fd = 3; fd < 64; fd++)
		close(fd);
	umask(022);
	{
		const char *work = getenv("C123_WORKDIR");

		if (!work || !*work)
			work = "/tmp/c123work";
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

	P("C123-BEGIN");
	alarm(120);
	spawn_attr_checks();
	bulk_checks();
	copyfile_checks();
	getpath_checks();
	proc_checks();
	clone_checks();
	P("C123-END rc=0");
	return 0;
}
