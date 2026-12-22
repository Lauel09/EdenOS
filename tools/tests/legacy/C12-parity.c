/*
 * C12-parity.c - CANON Phase 1 host/guest differential probe for
 * file-system and process-info syscalls (<2s, no network).
 *
 * One binary, built with the host SDK and run unmodified in the guest.
 * Every line is "C12 <section> <check> key=value..."; the classifier
 * tools/tests/C12-parity-classify.py compares host and guest output per
 * check.  Nothing here depends on pid, time, hostname or the executable's
 * own path except as documented variants (see Docs/compat/C12.md).
 *
 * Usage: C12-parity            (uses /tmp/c12probe)
 *        C12-parity child ...  (internal: re-exec modes for spawn checks)
 */
#define _DARWIN_C_SOURCE 1
#include <copyfile.h>
#include <dirent.h>
#include <dlfcn.h>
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
#include <sys/attr.h>
#include <sys/clonefile.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <unistd.h>
#if defined(__has_include)
#if __has_include(<libproc.h>)
#include <libproc.h>
#endif
#endif
#ifndef PROC_PIDLISTFDS
#define PROC_PIDLISTFDS 1
struct proc_fdinfo { int32_t proc_fd; uint32_t proc_fdtype; };
#endif
#ifndef PROC_PIDTBSDINFO
struct proc_bsdinfo {
	uint32_t pbi_flags, pbi_status, pbi_xstatus, pbi_pid, pbi_ppid;
	uid_t pbi_uid;
	gid_t pbi_gid;
	uid_t pbi_ruid;
	gid_t pbi_rgid;
	uid_t pbi_svuid;
	gid_t pbi_svgid;
	uint32_t rfu_1;
	char pbi_comm[MAXCOMLEN];
	char pbi_name[2 * MAXCOMLEN];
	uint32_t pbi_nfiles;
	uint32_t pbi_pgid, pbi_pjobc;
	uint32_t e_tdev, e_tpgid;
	int32_t pbi_nice;
	uint64_t pbi_start_tvsec, pbi_start_tvusec;
};
#define PROC_PIDTBSDINFO 3
#endif
#ifndef PROC_PIDTASKINFO
struct proc_taskinfo {
	uint64_t pti_virtual_size, pti_resident_size;
	uint64_t pti_total_user, pti_total_system;
	uint64_t pti_threads_user, pti_threads_system;
	int32_t pti_policy, pti_faults, pti_pageins, pti_cow_faults;
	int32_t pti_messages_sent, pti_messages_received;
	int32_t pti_syscalls_mach, pti_syscalls_unix, pti_csw, pti_threadnum;
	int32_t pti_numrunning, pti_priority;
};
#define PROC_PIDTASKINFO 4
#endif


extern char **environ;

#define BASE "/tmp/c12probe"

static const char *g_base = BASE;
static char g_realbase[PATH_MAX];
static char g_self[PATH_MAX];

static void
P(const char *fmt, ...)
{
	va_list ap;

	fputs("C12 ", stdout);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	fputc('\n', stdout);
}

static const char *
base_of(const char *p)
{
	const char *s = strrchr(p, '/');

	return s ? s + 1 : p;
}

static void
mkfile(const char *path, const void *data, size_t n, mode_t mode)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);

	if (fd < 0) {
		P("setup open %s errno=%d", base_of(path), errno);
		return;
	}
	if (n != 0 && write(fd, data, n) != (ssize_t)n)
		P("setup write %s errno=%d", base_of(path), errno);
	if (fchmod(fd, mode) != 0)
		P("setup chmod %s errno=%d", base_of(path), errno);
	close(fd);
}

static void
rm_rf(const char *path)
{
	struct stat st;

	if (lstat(path, &st) != 0)
		return;
	if (S_ISDIR(st.st_mode)) {
		DIR *d = opendir(path);

		if (d != NULL) {
			struct dirent *de;

			while ((de = readdir(d)) != NULL) {
				char child[PATH_MAX];

				if (strcmp(de->d_name, ".") == 0 ||
				    strcmp(de->d_name, "..") == 0)
					continue;
				snprintf(child, sizeof(child), "%s/%s", path,
				    de->d_name);
				rm_rf(child);
			}
			closedir(d);
		}
		rmdir(path);
	} else {
		unlink(path);
	}
}

static int
file_eq(const char *a, const char *b)
{
	int fa = open(a, O_RDONLY), fb = open(b, O_RDONLY);
	int eq = 1;
	unsigned char ba[8192], bb[8192];

	if (fa < 0 || fb < 0) {
		if (fa >= 0)
			close(fa);
		if (fb >= 0)
			close(fb);
		return 0;
	}
	for (;;) {
		ssize_t na = read(fa, ba, sizeof(ba));
		ssize_t nb = read(fb, bb, sizeof(bb));

		if (na != nb || na < 0 || memcmp(ba, bb, na) != 0) {
			eq = 0;
			break;
		}
		if (na == 0)
			break;
	}
	close(fa);
	close(fb);
	return eq;
}

static uint32_t
get32(const unsigned char *p, size_t off)
{
	uint32_t v;

	memcpy(&v, p + off, sizeof(v));
	return v;
}

static mode_t
mode_of(const char *path)
{
	struct stat st;

	if (lstat(path, &st) != 0)
		return 0;
	return st.st_mode & 07777;
}

static int
type_of(const char *path)
{
	struct stat st;

	if (lstat(path, &st) != 0)
		return -1;
	if (S_ISREG(st.st_mode))
		return 1;
	if (S_ISLNK(st.st_mode))
		return 2;
	if (S_ISDIR(st.st_mode))
		return 3;
	return 4;
}

static int
xattr_eq(const char *path, const char *name, const char *want)
{
	char buf[64];
	ssize_t n = getxattr(path, name, buf, sizeof(buf), 0, 0);

	if (n < 0)
		return 0;
	return (size_t)n == strlen(want) && memcmp(buf, want, (size_t)n) == 0;
}

/* F_GETPATH prints the canonical absolute path; strip the (realpath'd) base so
 * the check is about the syscall's behaviour, not where the probe was run. */
static const char *
rel_path(const char *got)
{
	size_t n = strlen(g_realbase);

	if (strncmp(got, g_realbase, n) == 0 && got[n] == '/')
		return got + n + 1;
	return got;
}

/* ---------------------------------------------------------------- clonefile */

static void
section_clonefile(void)
{
	char p1[PATH_MAX], p2[PATH_MAX];
	int rc, e, fd, dfd;

	snprintf(p1, sizeof(p1), "%s/file1.txt", g_base);
	snprintf(p2, sizeof(p2), "%s/clone1", g_base);

	errno = 0;
	rc = clonefile(p1, p2, 0);
	e = errno;
	P("clonefile file rc=%d errno=%d content=%d mode=%o", rc, rc ? e : 0,
	    rc == 0 ? file_eq(p1, p2) : -1, rc == 0 ? mode_of(p2) : 0);

	errno = 0;
	rc = clonefile(p1, p2, 0);
	e = errno;
	P("clonefile exists rc=%d errno=%d", rc, rc ? e : 0);

	errno = 0;
	rc = clonefile("/tmp/c12probe-missing", "/tmp/c12probe-clone2", 0);
	e = errno;
	P("clonefile missing rc=%d errno=%d", rc, rc ? e : 0);

	errno = 0;
	rc = clonefile(g_base, "/tmp/c12probe-clonedir", 0);
	e = errno;
	P("clonefile dir rc=%d errno=%d type=%d", rc, rc ? e : 0,
	    rc == 0 ? type_of("/tmp/c12probe-clonedir") : -1);
	rm_rf("/tmp/c12probe-clonedir");

	snprintf(p2, sizeof(p2), "%s/clone3", g_base);
	snprintf(p1, sizeof(p1), "%s/link", g_base);
	errno = 0;
	rc = clonefile(p1, p2, 0);
	e = errno;
	P("clonefile symlink rc=%d errno=%d type=%d content=%d", rc, rc ? e : 0,
	    rc == 0 ? type_of(p2) : -1,
	    rc == 0 ? file_eq(p2, BASE "/file1.txt") : -1);

	snprintf(p2, sizeof(p2), "%s/clone4", g_base);
	errno = 0;
	rc = clonefile(p1, p2, CLONE_NOFOLLOW);
	e = errno;
	P("clonefile nofollow rc=%d errno=%d type=%d", rc, rc ? e : 0,
	    rc == 0 ? type_of(p2) : -1);
	if (rc == 0)
		unlink(p2);

	snprintf(p1, sizeof(p1), "%s/file1.txt", g_base);
	fd = open(p1, O_RDONLY);
	dfd = open(g_base, O_RDONLY | O_DIRECTORY);
	errno = 0;
	rc = fclonefileat(fd, dfd, "clone5", 0);
	e = errno;
	snprintf(p2, sizeof(p2), "%s/clone5", g_base);
	P("fclonefileat fd rc=%d errno=%d content=%d", rc, rc ? e : 0,
	    rc == 0 ? file_eq(p1, p2) : -1);
	errno = 0;
	rc = fclonefileat(fd, dfd, "../clone6", 0);
	e = errno;
	P("fclonefileat dotdot rc=%d errno=%d type=%d", rc, rc ? e : 0,
	    rc == 0 ? type_of("/tmp/clone6") : -1);
	if (rc == 0)
		unlink("/tmp/clone6");

	{
		int pp[2];

		if (pipe(pp) == 0) {
			errno = 0;
			rc = fclonefileat(pp[0], dfd, "clone7", 0);
			e = errno;
			P("fclonefileat pipe rc=%d errno=%d", rc, rc ? e : 0);
			close(pp[0]);
			close(pp[1]);
		}
	}
	if (fd >= 0)
		close(fd);
	if (dfd >= 0)
		close(dfd);
}

/* --------------------------------------------------------------- getattrlist */

struct common_want {
	uint32_t returned;
	uint32_t objtype;
	uint32_t accessmask;
	uint32_t flags;
	uint32_t owner;
	uint32_t grp;
	char name[64];
};

static int
common_parse(const unsigned char *b, struct common_want *w)
{
	uint32_t want = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE |
	    ATTR_CMN_ACCESSMASK | ATTR_CMN_FLAGS | ATTR_CMN_OWNERID | ATTR_CMN_GRPID;
	int32_t off;
	uint32_t len;

	memset(w, 0, sizeof(*w));
	/* The buffer always starts with a u32 length, then the attribute set. */
	w->returned = get32(b, 4);
	off = 4 + 20;
	/* NAME: attrreference_t, offset relative to the reference itself */
	{
		int32_t dataoff;
		const char *s;

		memcpy(&dataoff, b + off, sizeof(dataoff));
		memcpy(&len, b + off + 4, sizeof(len));
		s = (const char *)(b + off) + dataoff;
		if (len > 0 && len < sizeof(w->name)) {
			memcpy(w->name, s, len - 1);
			w->name[len - 1] = '\0';
		}
		off += 8;
	}
	w->objtype = get32(b, off);
	off += 4;
	w->owner = get32(b, off);
	off += 4;
	w->grp = get32(b, off);
	off += 4;
	w->accessmask = get32(b, off);
	off += 4;
	w->flags = get32(b, off);
	return (w->returned & (want & ~ATTR_CMN_RETURNED_ATTRS)) ==
	    (want & ~ATTR_CMN_RETURNED_ATTRS) ? 1 : 0;
}

static void
section_getattrlist(void)
{
	struct attrlist al;
	unsigned char buf[512];
	char path[PATH_MAX];
	int rc, e, ok;
	struct common_want w;

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE |
	    ATTR_CMN_ACCESSMASK | ATTR_CMN_FLAGS | ATTR_CMN_OWNERID | ATTR_CMN_GRPID;
	snprintf(path, sizeof(path), "%s/file1.txt", g_base);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlist(path, &al, buf, sizeof(buf), 0);
	e = errno;
	ok = rc == 0 ? common_parse(buf, &w) : 0;
	{
		struct stat st;
		int owner_ok = 0, grp_ok = 0, owner_self = 0;

		if (ok && stat(path, &st) == 0) {
			owner_ok = w.owner == st.st_uid;
			grp_ok = w.grp == st.st_gid;
			owner_self = w.owner == getuid();
		}
		P("getattrlist file rc=%d errno=%d returned_ok=%d name=%s objtype=%u accessmask=%o flags=%u owner_self=%d owner_ok=%d grp_ok=%d",
		    rc, rc ? e : 0, ok, ok ? w.name : "-", ok ? w.objtype : 0,
		    ok ? w.accessmask : 0, ok ? w.flags : 0, owner_self,
		    owner_ok, grp_ok);
	}

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE;
	al.commonattr |= ATTR_CMN_ERROR;
	errno = 0;
	rc = getattrlist("/tmp/c12probe-missing", &al, buf, sizeof(buf), 0);
	e = errno;
	P("getattrlist missing rc=%d errno=%d", rc, rc ? e : 0);

	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE;
	errno = 0;
	rc = getattrlist(path, &al, buf, 8, 0);
	e = errno;
	P("getattrlist smallbuf rc=%d errno=%d", rc, rc ? e : 0);

	al.bitmapcount = 0;
	errno = 0;
	rc = getattrlist(path, &al, buf, sizeof(buf), 0);
	e = errno;
	P("getattrlist badbitmap rc=%d errno=%d", rc, rc ? e : 0);

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE;
	snprintf(path, sizeof(path), "%s/link", g_base);
	errno = 0;
	rc = getattrlist(path, &al, buf, sizeof(buf), FSOPT_NOFOLLOW);
	e = errno;
	{
		uint32_t objtype = 0;
		const char *nm = "-";

		if (rc == 0) {
			attrreference_t ref;

			memcpy(&ref, buf + 24, sizeof(ref));
			nm = (const char *)(buf + 24) + ref.attr_dataoffset;
			objtype = get32(buf, 32);
		}
		P("getattrlist nofollow rc=%d errno=%d name=%s objtype=%u", rc,
		    rc ? e : 0, nm, objtype);
	}

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS;
	al.volattr = ATTR_VOL_INFO | ATTR_VOL_FSTYPENAME | ATTR_VOL_MOUNTFLAGS;
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlist("/", &al, buf, sizeof(buf), 0);
	e = errno;
	{
		attribute_set_t set;
		const char *fstype = "-";
		uint32_t mflags = 0;

		if (rc == 0) {
			size_t off = 4 + sizeof(attribute_set_t);

			memcpy(&set, buf + 4, sizeof(set));
			if (set.volattr & ATTR_VOL_MOUNTFLAGS) {
				mflags = get32(buf, off);
				off += 4;
			}
			if (set.volattr & ATTR_VOL_FSTYPENAME) {
				attrreference_t ref;

				memcpy(&ref, buf + off, sizeof(ref));
				fstype = (const char *)(buf + off) +
				    ref.attr_dataoffset;
			}
		}
		P("getattrlist vol rc=%d errno=%d fstypename=%s local=%d",
		    rc, rc ? e : 0, fstype, rc == 0 ? !!(mflags & MNT_LOCAL) : 0);
	}
}

/* ----------------------------------------------------------- getattrlistbulk */

static void
section_attrlistbulk(void)
{
	struct attrlist al;
	unsigned char buf[2048];
	char path[PATH_MAX];
	int dfd, rc, e, n1, n2;
	char names[256];
	unsigned types[8];
	int ntypes = 0;

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE;
	snprintf(path, sizeof(path), "%s/dir", g_base);
	dfd = open(path, O_RDONLY | O_DIRECTORY);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	n1 = getattrlistbulk(dfd, &al, buf, sizeof(buf), 0);
	e = errno;
	names[0] = '\0';
	if (n1 > 0) {
		size_t off = 0;
		int i;

		for (i = 0; i < n1; i++) {
			uint32_t elen;
			int32_t dataoff;
			uint32_t len;
			const char *s;
			char tmp[64];

			memcpy(&elen, buf + off, sizeof(elen));
			memcpy(&dataoff, buf + off + 4 + 20, sizeof(dataoff));
			memcpy(&len, buf + off + 4 + 20 + 4, sizeof(len));
			s = (const char *)(buf + off + 4 + 20) + dataoff;
			snprintf(tmp, sizeof(tmp), "%.*s", (int)(len - 1), s);
			if (names[0] != '\0')
				strncat(names, ",", sizeof(names) - strlen(names) - 1);
			strncat(names, tmp, sizeof(names) - strlen(names) - 1);
			types[ntypes++] = get32(buf, off + 4 + 20 + 8);
			off += elen;
		}
		{
			char tok[8][64];
			int nt = 0, j;
			char *save = names;
			char *comma;

			while (nt < 8 && (comma = strchr(save, ',')) != NULL) {
				*comma = '\0';
				snprintf(tok[nt++], sizeof(tok[0]), "%s", save);
				save = comma + 1;
			}
			if (nt < 8)
				snprintf(tok[nt++], sizeof(tok[0]), "%s", save);
			for (i = 0; i < nt; i++)
				for (j = i + 1; j < nt; j++)
					if (strcmp(tok[j], tok[i]) < 0) {
						char t[64];

						memcpy(t, tok[i], sizeof(t));
						memcpy(tok[i], tok[j], sizeof(t));
						memcpy(tok[j], t, sizeof(t));
					}
			names[0] = '\0';
			for (i = 0; i < nt; i++) {
				if (names[0] != '\0')
					strncat(names, ",",
					    sizeof(names) - strlen(names) - 1);
				strncat(names, tok[i],
				    sizeof(names) - strlen(names) - 1);
			}
		}
	}
	errno = 0;
	n2 = getattrlistbulk(dfd, &al, buf, sizeof(buf), 0);
	e = errno;
	{
		int i, j;

		for (i = 0; i < ntypes; i++)
			for (j = i + 1; j < ntypes; j++)
				if (types[j] < types[i]) {
					unsigned t = types[i];

					types[i] = types[j];
					types[j] = t;
				}
	}
	P("attrlistbulk dir n1=%d n2=%d names=%s types=%u,%u,%u", n1, n2,
	    names, ntypes > 0 ? types[0] : 0, ntypes > 1 ? types[1] : 0,
	    ntypes > 2 ? types[2] : 0);

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_NAME | ATTR_CMN_OBJTYPE;
	errno = 0;
	rc = getattrlistbulk(dfd, &al, buf, sizeof(buf), 0);
	e = errno;
	P("attrlistbulk no-returned rc=%d errno=%d", rc, rc ? e : 0);

	if (dfd >= 0)
		close(dfd);
}

/* ----------------------------------------------------------------- copyfile */

typedef int (*copyfile_fn)(const char *, const char *, void *, int);

static copyfile_fn g_copyfile;

static void
section_copyfile(void)
{
	void *dl;
	char src[PATH_MAX], dst[PATH_MAX];

	dl = dlopen("/usr/lib/system/libcopyfile.dylib", RTLD_NOW | RTLD_LOCAL);
	if (dl == NULL)
		dl = dlopen("/usr/lib/libcopyfile.dylib", RTLD_NOW | RTLD_LOCAL);
	if (dl != NULL)
		g_copyfile = (copyfile_fn)dlsym(dl, "copyfile");
	if (g_copyfile == NULL)
		g_copyfile = (copyfile_fn)dlsym(RTLD_DEFAULT, "copyfile");
	P("copyfile available=%d", g_copyfile != NULL);
	if (g_copyfile == NULL)
		return;

	snprintf(src, sizeof(src), "%s/file2.bin", g_base);
	setxattr(src, "user.c12", "xval", 4, 0, 0);

	snprintf(dst, sizeof(dst), "%s/copy-all", g_base);
	errno = 0;
	{
		int rc = g_copyfile(src, dst, NULL, COPYFILE_ALL);
		int e = errno;

		P("copyfile all rc=%d errno=%d content=%d mode=%o xattr=%d",
		    rc, rc ? e : 0, rc == 0 ? file_eq(src, dst) : -1,
		    rc == 0 ? mode_of(dst) : 0,
		    rc == 0 ? xattr_eq(dst, "user.c12", "xval") : -1);
	}

	snprintf(dst, sizeof(dst), "%s/copy-data", g_base);
	errno = 0;
	{
		int rc = g_copyfile(src, dst, NULL, COPYFILE_DATA);
		int e = errno;

		P("copyfile data rc=%d errno=%d content=%d mode=%o",
		    rc, rc ? e : 0, rc == 0 ? file_eq(src, dst) : -1,
		    rc == 0 ? mode_of(dst) : 0);
	}

	snprintf(dst, sizeof(dst), "%s/copy-xattr", g_base);
	errno = 0;
	{
		int rc = g_copyfile(src, dst, NULL, COPYFILE_XATTR);
		int e = errno;
		struct stat st;

		memset(&st, 0, sizeof(st));
		if (rc == 0)
			stat(dst, &st);
		P("copyfile xattr rc=%d errno=%d xattr=%d size=%lld",
		    rc, rc ? e : 0, rc == 0 ? xattr_eq(dst, "user.c12", "xval") : -1,
		    rc == 0 ? (long long)st.st_size : -1);
	}

	snprintf(dst, sizeof(dst), "%s/copy-meta", g_base);
	errno = 0;
	{
		int rc = g_copyfile(src, dst, NULL, COPYFILE_METADATA);
		int e = errno;
		struct stat st;

		memset(&st, 0, sizeof(st));
		if (rc == 0)
			stat(dst, &st);
		P("copyfile metadata rc=%d errno=%d mode=%o size=%lld",
		    rc, rc ? e : 0, rc == 0 ? mode_of(dst) : 0,
		    rc == 0 ? (long long)st.st_size : -1);
	}

	snprintf(dst, sizeof(dst), "%s/copy-clone", g_base);
	errno = 0;
	{
		int rc = g_copyfile(src, dst, NULL, COPYFILE_ALL | COPYFILE_CLONE);
		int e = errno;

		P("copyfile clone rc=%d errno=%d content=%d", rc, rc ? e : 0,
		    rc == 0 ? file_eq(src, dst) : -1);
	}

	snprintf(dst, sizeof(dst), "%s/copy-cloneforce", g_base);
	errno = 0;
	{
		int rc = g_copyfile(src, dst, NULL,
		    COPYFILE_ALL | COPYFILE_CLONE_FORCE);
		int e = errno;

		P("copyfile cloneforce rc=%d errno=%d content=%d", rc, rc ? e : 0,
		    rc == 0 ? file_eq(src, dst) : -1);
	}

	{
		char dsrc[PATH_MAX], ddst[PATH_MAX];

		snprintf(dsrc, sizeof(dsrc), "%s/dir", g_base);
		snprintf(ddst, sizeof(ddst), "%s/copydir", g_base);
		errno = 0;
		{
			int rc = g_copyfile(dsrc, ddst, NULL,
			    COPYFILE_ALL | COPYFILE_RECURSIVE);
			int e = errno;
			int files = 0, content = 1;

			if (rc == 0) {
				DIR *d = opendir(ddst);
				struct dirent *de;

				while (d != NULL && (de = readdir(d)) != NULL) {
					char a[PATH_MAX], b[PATH_MAX];
					struct stat st;

					if (de->d_name[0] == '.')
						continue;
					snprintf(a, sizeof(a), "%s/%s", dsrc,
					    de->d_name);
					snprintf(b, sizeof(b), "%s/%s", ddst,
					    de->d_name);
					if (stat(b, &st) == 0 && S_ISREG(st.st_mode)) {
						files++;
						if (!file_eq(a, b))
							content = 0;
					}
				}
				if (d != NULL)
					closedir(d);
			}
			P("copyfile recursive rc=%d errno=%d files=%d content=%d",
			    rc, rc ? e : 0, files, content);
		}
	}

	snprintf(dst, sizeof(dst), "%s/copy-all", g_base);
	errno = 0;
	{
		int rc = g_copyfile(src, dst, NULL, COPYFILE_DATA | COPYFILE_EXCL);
		int e = errno;

		P("copyfile excl rc=%d errno=%d", rc, rc ? e : 0);
	}

	errno = 0;
	{
		int rc = g_copyfile("/tmp/c12probe-missing", BASE "/copy-none",
		    NULL, COPYFILE_ALL);
		int e = errno;

		P("copyfile missing rc=%d errno=%d", rc, rc ? e : 0);
	}
}

/* ----------------------------------------------------------------- F_GETPATH */

static void
section_getpath(void)
{
	char path[PATH_MAX], got[PATH_MAX];
	int fd, rc, e;

	snprintf(path, sizeof(path), "%s/file1.txt", g_base);
	fd = open(path, O_RDONLY);
	memset(got, 0, sizeof(got));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, got);
	e = errno;
	P("getpath file rc=%d errno=%d rel=%s", rc, rc ? e : 0,
	    rc == 0 ? rel_path(got) : "-");
	if (fd >= 0)
		close(fd);

	snprintf(path, sizeof(path), "%s/dir", g_base);
	fd = open(path, O_RDONLY | O_DIRECTORY);
	memset(got, 0, sizeof(got));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, got);
	e = errno;
	P("getpath dir rc=%d errno=%d rel=%s", rc, rc ? e : 0,
	    rc == 0 ? rel_path(got) : "-");
	if (fd >= 0)
		close(fd);

	snprintf(path, sizeof(path), "%s/link", g_base);
	fd = open(path, O_RDONLY);
	memset(got, 0, sizeof(got));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, got);
	e = errno;
	P("getpath followed-link rc=%d errno=%d rel=%s", rc, rc ? e : 0,
	    rc == 0 ? rel_path(got) : "-");
	if (fd >= 0)
		close(fd);

#ifdef O_SYMLINK
	fd = open(path, O_RDONLY | O_SYMLINK);
	memset(got, 0, sizeof(got));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, got);
	e = errno;
	P("getpath symlink-fd rc=%d errno=%d rel=%s", rc, rc ? e : 0,
	    rc == 0 ? rel_path(got) : "-");
	if (fd >= 0)
		close(fd);
#endif

	errno = 0;
	rc = fcntl(-1, F_GETPATH, got);
	e = errno;
	P("getpath badfd rc=%d errno=%d", rc, rc ? e : 0);

	fd = open(g_base, O_RDONLY | O_DIRECTORY);
	errno = 0;
	rc = fcntl(fd, F_GETPATH, NULL);
	e = errno;
	P("getpath nullbuf rc=%d errno=%d", rc, rc ? e : 0);
	if (fd >= 0)
		close(fd);
}

/* --------------------------------------------------------------------- xattr */

static void
section_xattr(void)
{
	char path[PATH_MAX];
	int fd, rc, e;
	char buf[64];
	char name[140];

	snprintf(path, sizeof(path), "%s/xfile", g_base);
	fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
	errno = 0;
	rc = fsetxattr(fd, "user.c12", "value1", 6, 0, 0);
	e = errno;
	P("xattr set rc=%d errno=%d", rc, rc ? e : 0);

	errno = 0;
	rc = (int)fgetxattr(fd, "user.c12", NULL, 0, 0, 0);
	e = errno;
	P("xattr get size rc=%d errno=%d", rc, rc < 0 ? e : 0);

	errno = 0;
	rc = (int)fgetxattr(fd, "user.c12", buf, 3, 0, 0);
	e = errno;
	P("xattr get small rc=%d errno=%d", rc, rc < 0 ? e : 0);

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = (int)fgetxattr(fd, "user.c12", buf, sizeof(buf), 0, 0);
	e = errno;
	P("xattr get rc=%d errno=%d value=%s", rc, rc < 0 ? e : 0,
	    rc >= 0 ? buf : "-");

	errno = 0;
	rc = fsetxattr(fd, "user.c12", "v2", 2, 0, XATTR_CREATE);
	e = errno;
	P("xattr create-exists rc=%d errno=%d", rc, rc ? e : 0);

	errno = 0;
	rc = fsetxattr(fd, "user.none", "v", 1, 0, XATTR_REPLACE);
	e = errno;
	P("xattr replace-missing rc=%d errno=%d", rc, rc ? e : 0);

	errno = 0;
	rc = (int)flistxattr(fd, NULL, 0, 0);
	e = errno;
	{
		int list_total = rc;

		P("xattr list size rc_pos=%d errno=%d", rc > 0, rc < 0 ? e : 0);
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = (int)flistxattr(fd, buf, sizeof(buf), 0);
		e = errno;
		{
			int count_user = 0, sum = 0;
			size_t uoff = 0, ulen = 0;

			if (rc > 0) {
				size_t off = 0;

				while (off < (size_t)rc) {
					const char *nm = buf + off;
					size_t l = strlen(nm);

					sum += (int)l + 1;
					if (strncmp(nm, "user.", 5) == 0) {
						count_user++;
						uoff = off;
						ulen = l;
					}
					off += l + 1;
				}
			}
			P("xattr list rc_pos=%d errno=%d user_count=%d user_name=%s user_len=%d sum_ok=%d",
			    rc > 0 ? 1 : 0, rc < 0 ? e : 0, count_user,
			    count_user > 0 ? buf + uoff : "-",
			    (int)(count_user > 0 ? ulen : 0),
			    rc > 0 && sum == list_total);
		}
	}



	errno = 0;
	rc = fremovexattr(fd, "user.c12", 0);
	e = errno;
	P("xattr remove rc=%d errno=%d", rc, rc ? e : 0);

	errno = 0;
	rc = fremovexattr(fd, "user.c12", 0);
	e = errno;
	P("xattr remove-again rc=%d errno=%d", rc, rc ? e : 0);

	errno = 0;
	rc = (int)fgetxattr(fd, "user.c12", buf, sizeof(buf), 0, 0);
	e = errno;
	P("xattr get-missing rc=%d errno=%d", rc, rc < 0 ? e : 0);

	errno = 0;
	rc = setxattr("/tmp/c12probe-missing", "user.c12", "v", 1, 0, 0);
	e = errno;
	P("xattr set-missing rc=%d errno=%d", rc, rc ? e : 0);

	memset(name, 'n', sizeof(name));
	memcpy(name, "user.", 5);
	name[sizeof(name) - 1] = '\0';
	errno = 0;
	rc = fsetxattr(fd, name, "v", 1, 0, 0);
	e = errno;
	P("xattr long-name rc=%d errno=%d", rc, rc ? e : 0);

	snprintf(path, sizeof(path), "%s/link", g_base);
	errno = 0;
	rc = setxattr(path, "user.c12", "lv", 2, 0, XATTR_NOFOLLOW);
	e = errno;
	P("xattr symlink-nofollow rc=%d errno=%d", rc, rc ? e : 0);

	if (fd >= 0)
		close(fd);
}

/* ------------------------------------------------------------------- chflags */

static void
section_chflags(void)
{
	char path[PATH_MAX];
	int rc, e;
	struct stat st;

	snprintf(path, sizeof(path), "%s/file1.txt", g_base);
	errno = 0;
	rc = chflags(path, UF_NODUMP | UF_HIDDEN);
	e = errno;
	memset(&st, 0, sizeof(st));
	stat(path, &st);
	P("chflags set rc=%d errno=%d flags=%x", rc, rc ? e : 0,
	    rc == 0 ? (unsigned)st.st_flags : 0);

	errno = 0;
	rc = chflags(path, 0);
	e = errno;
	stat(path, &st);
	P("chflags clear rc=%d errno=%d flags=%x", rc, rc ? e : 0,
	    rc == 0 ? (unsigned)st.st_flags : 0);

	errno = 0;
	rc = chflags("/tmp/c12probe-missing", UF_NODUMP);
	e = errno;
	P("chflags missing rc=%d errno=%d", rc, rc ? e : 0);

	{
		int fd = open(path, O_RDONLY);

		errno = 0;
		rc = fchflags(fd, UF_NODUMP);
		e = errno;
		fstat(fd, &st);
		P("fchflags rc=%d errno=%d flags=%x", rc, rc ? e : 0,
		    rc == 0 ? (unsigned)st.st_flags : 0);
		if (fd >= 0)
			close(fd);
		chflags(path, 0);
	}

	snprintf(path, sizeof(path), "%s/link", g_base);
	errno = 0;
	rc = lchflags(path, UF_NODUMP);
	e = errno;
	lstat(path, &st);
	P("lchflags symlink rc=%d errno=%d flags=%x", rc, rc ? e : 0,
	    rc == 0 ? (unsigned)st.st_flags : 0);
	if (rc == 0)
		lchflags(path, 0);
}

/* -------------------------------------------------------------------- statfs */

static void
section_statfs(void)
{
	struct statfs sf;
	int rc, e;

	memset(&sf, 0, sizeof(sf));
	errno = 0;
	rc = statfs(g_base, &sf);
	e = errno;
	P("statfs base rc=%d errno=%d fstypename=%s bsize=%u iosize=%u local=%d ro=%d",
	    rc, rc ? e : 0, rc == 0 ? sf.f_fstypename : "-",
	    rc == 0 ? sf.f_bsize : 0, rc == 0 ? sf.f_iosize : 0,
	    rc == 0 ? !!(sf.f_flags & MNT_LOCAL) : 0,
	    rc == 0 ? !!(sf.f_flags & MNT_RDONLY) : 0);

	memset(&sf, 0, sizeof(sf));
	errno = 0;
	rc = statfs("/tmp/c12probe-missing", &sf);
	e = errno;
	P("statfs missing rc=%d errno=%d", rc, rc ? e : 0);

	memset(&sf, 0, sizeof(sf));
	errno = 0;
	rc = statfs("/", &sf);
	e = errno;
	P("statfs root rc=%d errno=%d fstypename=%s mnton=%s", rc, rc ? e : 0,
	    rc == 0 ? sf.f_fstypename : "-", rc == 0 ? sf.f_mntonname : "-");
}

/* ---------------------------------------------------------------------- proc */

static void
section_proc(void)
{
	char buf[PATH_MAX];
	int rc, e;
	struct proc_bsdinfo pbi;
	struct proc_taskinfo pti;

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getpid(), buf, sizeof(buf));
	e = errno;
	P("proc_pidpath self rc=%d errno=%d base=%s", rc, rc < 0 ? e : 0,
	    rc > 0 ? base_of(buf) : "-");

	memset(&pbi, 0, sizeof(pbi));
	errno = 0;
	rc = proc_pidinfo(getpid(), PROC_PIDTBSDINFO, 0, &pbi, sizeof(pbi));
	e = errno;
	P("proc_pidinfo bsdinfo rc=%d want=%d errno=%d comm=%s uid_self=%d gid_self=%d ppid_valid=%d",
	    rc, (int)sizeof(pbi), rc < 0 ? e : 0, pbi.pbi_comm,
	    pbi.pbi_uid == getuid(), pbi.pbi_gid == getgid(), pbi.pbi_ppid > 0);

	memset(&pti, 0, sizeof(pti));
	errno = 0;
	rc = proc_pidinfo(getpid(), PROC_PIDTASKINFO, 0, &pti, sizeof(pti));
	e = errno;
	P("proc_pidinfo taskinfo rc=%d want=%d errno=%d resident_pos=%d virt_pos=%d threads_pos=%d",
	    rc, (int)sizeof(pti), rc < 0 ? e : 0, pti.pti_resident_size > 0,
	    pti.pti_virtual_size > 0, pti.pti_threadnum >= 1);

	{
		char fdbuf[4096];
		struct proc_fdinfo *fds = (struct proc_fdinfo *)fdbuf;
		int count, i, has012 = 1, uniq = 1;

		memset(fdbuf, 0, sizeof(fdbuf));
		errno = 0;
		rc = proc_pidinfo(getpid(), PROC_PIDLISTFDS, 0, fdbuf,
		    sizeof(fdbuf));
		e = errno;
		count = rc > 0 ? rc / (int)sizeof(struct proc_fdinfo) : 0;
		for (i = 0; i < 3; i++) {
			int j, found = 0;

			for (j = 0; j < count; j++)
				if (fds[j].proc_fd == i)
					found = 1;
			has012 &= found;
		}
		for (i = 0; i < count; i++) {
			int j;

			for (j = i + 1; j < count; j++)
				if (fds[i].proc_fd == fds[j].proc_fd)
					uniq = 0;
		}
		P("proc_pidinfo listfds rc_mod=%d count_min3=%d has012=%d uniq=%d errno=%d",
		    rc > 0 ? rc % (int)sizeof(struct proc_fdinfo) : -1,
		    count >= 3, has012, uniq, rc < 0 ? e : 0);
	}

	errno = 0;
	rc = proc_pidinfo(getpid(), 99999, 0, buf, sizeof(buf));
	e = errno;
	P("proc_pidinfo badflavor rc=%d errno=%d", rc, rc ? e : 0);

	errno = 0;
	rc = proc_pidinfo(999999, PROC_PIDTBSDINFO, 0, &pbi, sizeof(pbi));
	e = errno;
	P("proc_pidinfo badpid rc=%d errno=%d", rc, rc ? e : 0);

	errno = 0;
	rc = proc_pidpath(999999, buf, sizeof(buf));
	e = errno;
	P("proc_pidpath badpid rc=%d errno=%d", rc, rc < 0 ? e : 0);

	errno = 0;
	rc = proc_pidpath(getpid(), buf, 4);
	e = errno;
	P("proc_pidpath smallbuf rc=%d errno=%d", rc, rc < 0 ? e : 0);
}

/* --------------------------------------------------------------------- spawn */

static char
fd_type(int fd)
{
	struct stat st;

	if (fcntl(fd, F_GETFD) < 0)
		return '-';
	if (fstat(fd, &st) != 0)
		return '?';
	if (S_ISCHR(st.st_mode))
		return 'c';
	if (S_ISREG(st.st_mode))
		return 'f';
	if (S_ISFIFO(st.st_mode))
		return 'p';
	if (S_ISSOCK(st.st_mode))
		return 's';
	if (S_ISDIR(st.st_mode))
		return 'd';
	return '?';
}

static void
fd_table_mask(char *out)
{
	int fd;

	for (fd = 0; fd <= 9; fd++)
		out[fd] = fd_type(fd);
	out[10] = '\0';
}

static void
fd_desc(int fd, char *out, size_t cap)
{
	char path[PATH_MAX];

	if (fd_type(fd) == 'f' && fcntl(fd, F_GETPATH, path) == 0)
		snprintf(out, cap, "%s", base_of(path));
	else
		snprintf(out, cap, "%c", fd_type(fd));
}

static void
child_report(const char *mode, const char *test)
{
	char line[1024];
	char f5[32] = "-", f7[32] = "-";
	char fmask[11], d3[64], d5[64], d7[64], d9[64];
	int fd0, fd1, fd2, fd3, fd5, fd7, fd9;
	struct sigaction sa;
	sigset_t mask;
	char cwd[PATH_MAX];
	int cwd_sub = 0, pgid_self = 0, usr2_blocked = 0;
	const char *s1 = "?";

	if (strcmp(mode, "sync") == 0) {
		char c = 'R';

		if (write(4, &c, 1) != 1)
			_exit(9);
		if (read(3, &c, 1) != 1)
			_exit(9);
		_exit(0);
	}
	if (strcmp(mode, "exit7") == 0)
		_exit(7);

	fd_table_mask(fmask);
	fd_desc(3, d3, sizeof(d3));
	fd_desc(5, d5, sizeof(d5));
	fd_desc(7, d7, sizeof(d7));
	fd_desc(9, d9, sizeof(d9));
	fd0 = fcntl(0, F_GETFD) >= 0;
	fd1 = fcntl(1, F_GETFD) >= 0;
	fd2 = fcntl(2, F_GETFD) >= 0;
	fd3 = fcntl(3, F_GETFD) >= 0;
	fd5 = fcntl(5, F_GETFD) >= 0;
	fd7 = fcntl(7, F_GETFD) >= 0;
	fd9 = fcntl(9, F_GETFD) >= 0;
	if (fd5) {
		char b[32];
		ssize_t n = pread(5, b, sizeof(b) - 1, 0);
		size_t i, j = 0;

		if (n > 0) {
			b[n] = '\0';
			for (i = 0; i < (size_t)n && j < sizeof(f5) - 1; i++)
				if ((b[i] >= 'A' && b[i] <= 'Z') ||
				    (b[i] >= 'a' && b[i] <= 'z') ||
				    (b[i] >= '0' && b[i] <= '9'))
					f5[j++] = b[i];
			f5[j] = '\0';
		}
	}
	if (fd7) {
		char b[32];
		ssize_t n = pread(7, b, sizeof(b) - 1, 0);
		size_t i, j = 0;

		if (n > 0) {
			b[n] = '\0';
			for (i = 0; i < (size_t)n && j < sizeof(f7) - 1; i++)
				if ((b[i] >= 'A' && b[i] <= 'Z') ||
				    (b[i] >= 'a' && b[i] <= 'z') ||
				    (b[i] >= '0' && b[i] <= '9'))
					f7[j++] = b[i];
			f7[j] = '\0';
		}
	}
	memset(&sa, 0, sizeof(sa));
	if (sigaction(SIGUSR1, NULL, &sa) == 0)
		s1 = sa.sa_handler == SIG_DFL ? "DFL" :
		    sa.sa_handler == SIG_IGN ? "IGN" : "HDL";
	sigemptyset(&mask);
	sigprocmask(SIG_SETMASK, NULL, &mask);
	usr2_blocked = sigismember(&mask, SIGUSR2) == 1;
	pgid_self = getpgrp() == getpid();
	memset(cwd, 0, sizeof(cwd));
	if (getcwd(cwd, sizeof(cwd)) != NULL) {
		char want[PATH_MAX];

		if (realpath(BASE "/sub", want) != NULL)
			cwd_sub = strcmp(cwd, want) == 0;
	}

	snprintf(line, sizeof(line),
	    "C12 child %s fd0=%d fd1=%d fd2=%d fd3=%d fd5=%d fd7=%d fd9=%d fd5data=%s fd7data=%s sigusr1=%s usr2_blocked=%d pgid_self=%d cwd_sub=%d fdt=%s d3=%s d5=%s d7=%s d9=%s",
	    test, fd0, fd1, fd2, fd3, fd5, fd7, fd9, f5, f7, s1,
	    usr2_blocked, pgid_self, cwd_sub, fmask, d3, d5, d7, d9);
	printf("%s\n", line);
	exit(0);
}

static void
run_spawn(const char *test, const char *mode, posix_spawn_file_actions_t *fa,
    posix_spawnattr_t *attr)
{
	char *argv[5];
	pid_t pid = 0;
	int rc, e, status = 0;

	argv[0] = g_self;
	argv[1] = (char *)"child";
	argv[2] = (char *)mode;
	argv[3] = (char *)test;
	argv[4] = NULL;
	{
		char fmask[11];

		fd_table_mask(fmask);
		P("pre %s fdt=%s", test, fmask);
	}
	errno = 0;
	rc = posix_spawn(&pid, g_self, fa, attr, argv, environ);
	e = errno;
	if (rc == 0) {
		if (waitpid(pid, &status, 0) < 0)
			status = -1;
	}
	P("spawn %s rc=%d errno=%d exit=%d", test, rc, rc ? e : 0,
	    rc == 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1);
}

static void
close_extra(void)
{
	int fd;

	for (fd = 3; fd <= 9; fd++)
		close(fd);
}

static void
section_spawn(void)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t attr;
	sigset_t set;
	char path[PATH_MAX];
	int fd, rc, e;

	snprintf(path, sizeof(path), "%s/spawnfile", g_base);
	mkfile(path, "OPENED", 6, 0644);

	close_extra();
	fd = open(BASE "/inherit", O_RDONLY | O_CREAT, 0600);
	if (fd >= 0) {
		dup2(fd, 9);
		if (fd != 9)
			close(fd);
	}
	run_spawn("basic", "fds", NULL, NULL);
	close(9);

	close_extra();
	fd = open(BASE "/inherit", O_RDONLY | O_CREAT, 0600);
	if (fd >= 0) {
		dup2(fd, 9);
		if (fd != 9)
			close(fd);
	}
	posix_spawnattr_init(&attr);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
	posix_spawn_file_actions_init(&fa);
	/* CLOEXEC_DEFAULT closes even fds 0-2; keep stdout so the child
	 * can report what it observed. */
	posix_spawn_file_actions_adddup2(&fa, 1, 1);
	run_spawn("cloexec", "fds", &fa, &attr);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&attr);
	close(9);

	close_extra();
	signal(SIGUSR1, SIG_IGN);
	posix_spawnattr_init(&attr);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	posix_spawnattr_setsigdefault(&attr, &set);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF);
	run_spawn("sigdef", "fds", NULL, &attr);
	posix_spawnattr_destroy(&attr);

	posix_spawnattr_init(&attr);
	posix_spawnattr_setsigdefault(&attr, &set);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF);
	run_spawn("sigdef-empty", "fds", NULL, &attr);
	posix_spawnattr_destroy(&attr);
	signal(SIGUSR1, SIG_DFL);

	posix_spawnattr_init(&attr);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	posix_spawnattr_setsigmask(&attr, &set);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK);
	run_spawn("sigmask", "fds", NULL, &attr);
	posix_spawnattr_destroy(&attr);

	close_extra();
	posix_spawnattr_init(&attr);
	posix_spawnattr_setpgroup(&attr, 0);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
	run_spawn("pgroup", "fds", NULL, &attr);
	posix_spawnattr_destroy(&attr);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 5, path, O_RDONLY, 0);
	posix_spawn_file_actions_adddup2(&fa, 1, 1);
	posix_spawnattr_init(&attr);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
	run_spawn("open", "fds", &fa, &attr);
	posix_spawnattr_destroy(&attr);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 5, path, O_RDONLY, 0);
	posix_spawn_file_actions_adddup2(&fa, 5, 7);
	posix_spawn_file_actions_adddup2(&fa, 1, 1);
	posix_spawnattr_init(&attr);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
	run_spawn("dup2", "fds", &fa, &attr);
	posix_spawnattr_destroy(&attr);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 5, path, O_RDONLY, 0);
	posix_spawn_file_actions_addclose(&fa, 5);
	posix_spawn_file_actions_adddup2(&fa, 1, 1);
	posix_spawnattr_init(&attr);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
	run_spawn("close", "fds", &fa, &attr);
	posix_spawnattr_destroy(&attr);
	posix_spawn_file_actions_destroy(&fa);

	close_extra();
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addchdir_np(&fa, BASE "/sub");
	run_spawn("chdir", "fds", &fa, NULL);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addchdir_np(&fa, "/tmp/c12probe-missing");
	run_spawn("chdir-missing", "fds", &fa, NULL);
	posix_spawn_file_actions_destroy(&fa);

	run_spawn("exit7", "exit7", NULL, NULL);

	{
		char *argv[2];

		argv[0] = (char *)"/nonexistent/c12-nope";
		argv[1] = NULL;
		errno = 0;
		rc = posix_spawn(NULL, argv[0], NULL, NULL, argv, environ);
		e = errno;
		P("spawn missing rc=%d errno=%d", rc, rc ? e : 0);

		argv[0] = (char *)"c12-nope-xyz";
		errno = 0;
		rc = posix_spawnp(NULL, argv[0], NULL, NULL, argv, environ);
		e = errno;
		P("spawnp missing rc=%d errno=%d", rc, rc ? e : 0);
	}

	posix_spawnattr_init(&attr);
	errno = 0;
	rc = posix_spawnattr_setflags(&attr, 0xdead);
	e = errno;
	P("spawnattr badflags rc=%d errno=%d", rc, rc ? e : 0);
	posix_spawnattr_destroy(&attr);

	posix_spawn_file_actions_init(&fa);
	errno = 0;
	rc = posix_spawn_file_actions_addclose(&fa, -1);
	e = errno;
	P("spawnfa badclose rc=%d errno=%d", rc, rc ? e : 0);
	errno = 0;
	rc = posix_spawn_file_actions_adddup2(&fa, -1, 5);
	e = errno;
	P("spawnfa baddup2 rc=%d errno=%d", rc, rc ? e : 0);
	posix_spawn_file_actions_destroy(&fa);
}

/* ---------------------------------------------------------- proc_pidpath child */

static void
check_proc_pidpath_child(void)
{
	int p2c[2], c2p[2];
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t attr;
	pid_t pid = 0;
	char *argv[5];
	char c = 0;
	char buf[PATH_MAX];
	int rc, e, status = 0;

	if (pipe(p2c) != 0 || pipe(c2p) != 0) {
		P("proc_pidpath child setup=0");
		return;
	}
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, p2c[0], 3);
	posix_spawn_file_actions_adddup2(&fa, c2p[1], 4);
	posix_spawnattr_init(&attr);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
	argv[0] = g_self;
	argv[1] = (char *)"child";
	argv[2] = (char *)"sync";
	argv[3] = (char *)"sync";
	argv[4] = NULL;
	errno = 0;
	rc = posix_spawn(&pid, g_self, &fa, &attr, argv, environ);
	e = errno;
	posix_spawnattr_destroy(&attr);
	posix_spawn_file_actions_destroy(&fa);
	close(p2c[0]);
	close(c2p[1]);
	if (rc != 0) {
		P("proc_pidpath child spawn rc=%d errno=%d", rc, e);
		close(p2c[1]);
		close(c2p[0]);
		return;
	}
	if (read(c2p[0], &c, 1) != 1)
		c = 0;
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(pid, buf, sizeof(buf));
	e = errno;
	P("proc_pidpath child rc=%d errno=%d base=%s", rc, rc < 0 ? e : 0,
	    rc > 0 ? base_of(buf) : "-");
	write(p2c[1], "X", 1);
	waitpid(pid, &status, 0);
	P("proc_pidpath child wait exit=%d", WIFEXITED(status) ?
	    WEXITSTATUS(status) : -1);
	close(p2c[1]);
	close(c2p[0]);
}

/* --------------------------------------------------------------------- setup */

static void
setup(void)
{
	int i;

	rm_rf(BASE);
	mkdir(BASE, 0755);
	mkdir(BASE "/dir", 0755);
	mkdir(BASE "/sub", 0755);
	if (realpath(BASE, g_realbase) == NULL)
		snprintf(g_realbase, sizeof(g_realbase), "%s", BASE);
	mkfile(BASE "/file1.txt", "hello c12\n", 10, 0640);
	{
		unsigned char data[4096];

		for (i = 0; i < (int)sizeof(data); i++)
			data[i] = (unsigned char)((i * 37) & 0xff);
		mkfile(BASE "/file2.bin", data, sizeof(data), 0644);
	}
	mkfile(BASE "/dir/a.txt", "A", 1, 0644);
	mkfile(BASE "/dir/b.txt", "BB", 2, 0600);
	{
		unsigned char data[300];

		for (i = 0; i < (int)sizeof(data); i++)
			data[i] = (unsigned char)(i & 0xff);
		mkfile(BASE "/dir/c.bin", data, sizeof(data), 0644);
	}
	symlink("file1.txt", BASE "/link");
}

int
main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (argc >= 4 && strcmp(argv[1], "child") == 0)
		child_report(argv[2], argv[3]);
	if (realpath(argv[0], g_self) == NULL)
		snprintf(g_self, sizeof(g_self), "%s", argv[0]);

	close_extra();
	printf("C12PARITY-BEGIN\n");
	{
		char fmask[11];

		fd_table_mask(fmask);
		P("startup fdt=%s", fmask);
	}
	setup();
	section_clonefile();
	section_getattrlist();
	section_attrlistbulk();
	section_copyfile();
	section_getpath();
	section_xattr();
	section_chflags();
	section_statfs();
	section_proc();
	check_proc_pidpath_child();
	section_spawn();
	rm_rf(BASE);
	printf("C12PARITY-END\n");
	return 0;
}
