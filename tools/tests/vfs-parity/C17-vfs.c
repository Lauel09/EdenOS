#define __APPLE_API_UNSTABLE 1
#include <sys/attr.h>
#include <sys/clonefile.h>
#include <sys/fsgetpath.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <copyfile.h>
#include <errno.h>
#include <fcntl.h>
#include <libproc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* renamex_np flags (SDK <sys/stdio.h> not included to avoid conflicts) */
#ifndef RENAME_SECLUDE
#define RENAME_SECLUDE 0x00000001u
#define RENAME_SWAP 0x00000002u
#define RENAME_EXCL 0x00000004u
#endif
int renamex_np(const char *, const char *, unsigned int);
int renameatx_np(int, const char *, int, const char *, unsigned int);

static const char *base_of(const char *p)
{
	const char *s = strrchr(p, '/');
	return s ? s + 1 : p;
}

static int
write_file(const char *path, const char *data, mode_t mode)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0)
		return -1;
	if (write(fd, data, strlen(data)) < 0) {
		close(fd);
		return -1;
	}
	close(fd);
	if (mode)
		chmod(path, mode);
	return 0;
}

static int
read_match(const char *path, const char *expect)
{
	char buf[256];
	int fd = open(path, O_RDONLY);
	ssize_t n;
	if (fd < 0)
		return 0;
	memset(buf, 0, sizeof(buf));
	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	return n >= 0 && (size_t)n == strlen(expect) &&
	    memcmp(buf, expect, (size_t)n) == 0;
}

static int
exists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0;
}

static void
path_join(char *dst, size_t cap, const char *dir, const char *name)
{
	snprintf(dst, cap, "%s/%s", dir, name);
}

static const char *
suff_match(const char *path, const char *suffix)
{
	size_t lp = strlen(path), ls = strlen(suffix);
	return lp >= ls && strcmp(path + lp - ls, suffix) == 0 ? "1" : "0";
}

/* parsed getattrlist single-file result */
struct al_one {
	int64_t fileid;
	uint32_t objtype;
	uint64_t datalen;
	char name[64];
};

static int
parse_al_one(const char *buf, struct al_one *out)
{
	const unsigned char *b = (const unsigned char *)buf;
	const attribute_set_t *ret;
	const struct attrreference *ref;
	uint32_t entrysize;

	memset(out, 0, sizeof(*out));
	entrysize = *(const uint32_t *)(b);
	if (entrysize < 24)
		return -1;
	ret = (const attribute_set_t *)(b + 4);
	(void)ret;
	ref = (const struct attrreference *)(b + 24);
	{
		const unsigned char *p = b + 24 + sizeof(*ref);
		uint32_t objtype = *(const uint32_t *)p; p += 4;
		uint64_t fileid = *(const uint64_t *)p; p += 8;
		uint64_t datalen = *(const uint64_t *)p; p += 8;
		const char *nm = (const char *)b + 24 + ref->attr_dataoffset;
		if (ref->attr_length == 0 || ref->attr_length > sizeof(out->name) - 1)
			return -1;
		memcpy(out->name, nm, ref->attr_length - 1);
		out->name[ref->attr_length - 1] = '\0';
		out->objtype = objtype;
		out->fileid = (int64_t)fileid;
		out->datalen = datalen;
	}
	return 0;
}

static void
check_getattrlist(const char *root, const char *src)
{
	struct attrlist al;
	char buf[8192];
	struct al_one one;
	int rc;
	char missing[1024], linkp[1024];

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME |
	    ATTR_CMN_OBJTYPE | ATTR_CMN_FILEID;
	al.fileattr = ATTR_FILE_DATALENGTH;

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlist(src, &al, buf, sizeof(buf), 0);
	if (rc == 0 && parse_al_one(buf, &one) == 0) {
		printf("C17V getattrlist rc=0 name=%s objtype=%u datalen=%llu fileid_nonzero=%d\n",
		    one.name, one.objtype, (unsigned long long)one.datalen,
		    one.fileid != 0);
	} else {
		printf("C17V getattrlist rc=%d errno=%d\n", rc, errno);
	}

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlist(root, &al, buf, sizeof(buf), 0);
	if (rc == 0 && parse_al_one(buf, &one) == 0) {
		printf("C17V getattrlist-dir rc=0 objtype=%u datalen_pos=%d\n",
		    one.objtype, one.datalen > 0);
	} else {
		printf("C17V getattrlist-dir rc=%d errno=%d\n", rc, errno);
	}

	path_join(linkp, sizeof(linkp), root, "alink");
	unlink(linkp);
	symlink("src.txt", linkp);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlist(linkp, &al, buf, sizeof(buf), FSOPT_NOFOLLOW);
	if (rc == 0 && parse_al_one(buf, &one) == 0) {
		printf("C17V getattrlist-link-nofollow rc=0 objtype=%u name=%s\n",
		    one.objtype, one.name);
	} else {
		printf("C17V getattrlist-link-nofollow rc=%d errno=%d\n", rc, errno);
	}

	path_join(missing, sizeof(missing), root, "no-such-file");
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlist(missing, &al, buf, sizeof(buf), 0);
	printf("C17V getattrlist-missing rc=%d errno=%d\n", rc, errno);

	{
		struct attrlist bad;
		memset(&bad, 0, sizeof(bad));
		bad.bitmapcount = ATTR_BIT_MAP_COUNT;
		bad.commonattr = ATTR_CMN_NAME;
		bad.volattr = ATTR_VOL_NAME;
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = getattrlist(src, &bad, buf, sizeof(buf), 0);
		printf("C17V getattrlist-volattr rc=%d errno=%d\n", rc, errno);
	}

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlist(src, &al, buf, 4, 0);
	printf("C17V getattrlist-tinybuf rc=%d errno=%d\n", rc, errno);

	memset(&al, 0, sizeof(al));
	al.bitmapcount = 0;
	al.commonattr = ATTR_CMN_NAME;
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = getattrlist(src, &al, buf, sizeof(buf), 0);
	printf("C17V getattrlist-badbitmap rc=%d errno=%d\n", rc, errno);
}

static int
cmp_str(const void *a, const void *b)
{
	return strcmp((const char *)a, (const char *)b);
}

static void
check_bulk(const char *root, const char *src)
{
	char bdir[1024];
	struct attrlist al;
	char buf[8192];
	char names[16][64];
	uint32_t types[16];
	int i, rc, dfd;

	path_join(bdir, sizeof(bdir), root, "bulk");
	mkdir(bdir, 0755);
	{
		static const char *fn[3] = { "alpha.txt", "beta.txt", "gamma" };
		static const char *fc[3] = { "aa", "", "ggg" };
		for (i = 0; i < 3; i++) {
			char p[1024];
			path_join(p, sizeof(p), bdir, fn[i]);
			write_file(p, fc[i], 0);
		}
	}

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME |
	    ATTR_CMN_OBJTYPE;
	al.fileattr = ATTR_FILE_DATALENGTH;

	dfd = open(bdir, O_RDONLY);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = dfd >= 0 ? getattrlistbulk(dfd, &al, buf, sizeof(buf), 0) : -1;
	if (rc > 0) {
		const unsigned char *p = (const unsigned char *)buf;
		int n = 0;
		while (n < rc && n < 16) {
			uint32_t sz = *(const uint32_t *)p;
			const struct attrreference *ref;
			const unsigned char *q;
			uint32_t len;
			if (sz < 24)
				break;
			ref = (const struct attrreference *)(p + 24);
			q = p + 24 + sizeof(*ref);
			types[n] = *(const uint32_t *)q;
			len = ref->attr_length;
			if (len == 0 || len > 63)
				len = 63;
			memcpy(names[n], p + 24 + ref->attr_dataoffset, len - 1);
			names[n][len - 1] = '\0';
			p += sz;
			n++;
		}
		qsort(names, (size_t)n, 64, cmp_str);
		printf("C17V getattrlistbulk rc=%d errno=0 count=%d names=%s,%s,%s types_first=%u\n",
		    rc, rc, n > 0 ? names[0] : "-", n > 1 ? names[1] : "-",
		    n > 2 ? names[2] : "-", n > 0 ? types[0] : 0);
		/* second call on same fd: EOF semantics */
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = getattrlistbulk(dfd, &al, buf, sizeof(buf), 0);
		printf("C17V getattrlistbulk-eof rc=%d errno=%d\n", rc, errno);
	} else {
		printf("C17V getattrlistbulk rc=%d errno=%d\n", rc, errno);
	}
	if (dfd >= 0)
		close(dfd);

	dfd = open(src, O_RDONLY);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = dfd >= 0 ? getattrlistbulk(dfd, &al, buf, sizeof(buf), 0) : -1;
	printf("C17V getattrlistbulk-notdir rc=%d errno=%d\n", rc, errno);
	if (dfd >= 0)
		close(dfd);

	dfd = open(bdir, O_RDONLY);
	{
		struct attrlist bad;
		memset(&bad, 0, sizeof(bad));
		bad.bitmapcount = ATTR_BIT_MAP_COUNT;
		bad.commonattr = ATTR_CMN_NAME;
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = dfd >= 0 ? getattrlistbulk(dfd, &bad, buf, sizeof(buf), 0) : -1;
		printf("C17V getattrlistbulk-noreturned rc=%d errno=%d\n", rc, errno);
	}
	errno = 0;
	rc = dfd >= 0 ? getattrlistbulk(dfd, &al, buf, 4, 0) : -1;
	printf("C17V getattrlistbulk-tinybuf rc=%d errno=%d\n", rc, errno);
	errno = 0;
	rc = getattrlistbulk(9999, &al, buf, sizeof(buf), 0);
	printf("C17V getattrlistbulk-badfd rc=%d errno=%d\n", rc, errno);
	if (dfd >= 0)
		close(dfd);
}

static void
check_clone(const char *root, const char *src)
{
	char dst[1024], miss[1024], df[1024];
	int rc, fd, dfd;

	path_join(dst, sizeof(dst), root, "clone-dst.txt");
	unlink(dst);
	errno = 0;
	rc = clonefile(src, dst, 0);
	printf("C17V clonefile rc=%d errno=%d dst_content=%d\n", rc, errno,
	    rc == 0 ? read_match(dst, "hello-c17\n") : exists(dst));

	write_file(dst, "pre", 0);
	errno = 0;
	rc = clonefile(src, dst, 0);
	printf("C17V clonefile-exists rc=%d errno=%d dst_unchanged=%d\n", rc, errno,
	    read_match(dst, "pre"));

	path_join(miss, sizeof(miss), root, "no-such-src");
	path_join(df, sizeof(df), root, "clone-miss-dst.txt");
	unlink(df);
	errno = 0;
	rc = clonefile(miss, df, 0);
	printf("C17V clonefile-missing rc=%d errno=%d dst_created=%d\n", rc,
	    errno, exists(df));

	path_join(dst, sizeof(dst), root, "clone-badflags.txt");
	unlink(dst);
	errno = 0;
	rc = clonefile(src, dst, 0x8000);
	printf("C17V clonefile-badflags rc=%d errno=%d dst_created=%d\n", rc,
	    errno, exists(dst));

	path_join(dst, sizeof(dst), root, "clone-aclflag.txt");
	unlink(dst);
	errno = 0;
	rc = clonefile(src, dst, CLONE_ACL);
	printf("C17V clonefile-aclflag rc=%d errno=%d dst_created=%d\n", rc,
	    errno, exists(dst));

	path_join(df, sizeof(df), root, "sdir");
	mkdir(df, 0755);
	{
		char inner[1024], d2[1024];
		path_join(inner, sizeof(inner), df, "inner.txt");
		write_file(inner, "in", 0);
		path_join(d2, sizeof(d2), root, "clone-dir-dst");
		errno = 0;
		rc = clonefile(df, d2, 0);
		printf("C17V clonefile-dir rc=%d errno=%d dst_isdir=%d\n", rc, errno,
		    exists(d2));
	}

	dfd = open(root, O_RDONLY);
	path_join(dst, sizeof(dst), root, "cloneat-dst.txt");
	unlink(dst);
	errno = 0;
	rc = dfd >= 0 ? clonefileat(dfd, "src.txt", dfd, "cloneat-dst.txt", 0) : -1;
	printf("C17V clonefileat rc=%d errno=%d dst_content=%d\n", rc, errno,
	    rc == 0 ? read_match(dst, "hello-c17\n") : exists(dst));
	errno = 0;
	rc = clonefileat(9999, "src.txt", dfd, "cloneat-bad.txt", 0);
	printf("C17V clonefileat-badfd rc=%d errno=%d\n", rc, errno);
	if (dfd >= 0)
		close(dfd);

	fd = open(src, O_RDONLY);
	path_join(dst, sizeof(dst), root, "fclone-dst.txt");
	unlink(dst);
	errno = 0;
	rc = fd >= 0 ? fclonefileat(fd, AT_FDCWD, dst, 0) : -1;
	printf("C17V fclonefileat rc=%d errno=%d dst_content=%d\n", rc, errno,
	    rc == 0 ? read_match(dst, "hello-c17\n") : exists(dst));
	if (fd >= 0)
		close(fd);

	fd = open(src, O_WRONLY);
	path_join(dst, sizeof(dst), root, "fclone-wo-dst.txt");
	unlink(dst);
	errno = 0;
	rc = fd >= 0 ? fclonefileat(fd, AT_FDCWD, dst, 0) : -1;
	printf("C17V fclonefileat-writeonly rc=%d errno=%d\n", rc, errno);
	if (fd >= 0)
		close(fd);
}

static void
check_copy(const char *root, const char *src)
{
	char dst[1024];
	int rc, sfd, dfd;
	struct stat st_src, st_dst;
	copyfile_state_t state;
	uint32_t cloned = 99;

	path_join(dst, sizeof(dst), root, "copy-dst.txt");
	unlink(dst);
	state = copyfile_state_alloc();
	errno = 0;
	rc = copyfile(src, dst, state, COPYFILE_ALL);
	printf("C17V copyfile rc=%d errno=%d content=%d mode_match=%d\n", rc,
	    errno, rc == 0 ? read_match(dst, "hello-c17\n") : 0,
	    rc == 0 && stat(src, &st_src) == 0 && stat(dst, &st_dst) == 0 &&
		(st_src.st_mode & 0777) == (st_dst.st_mode & 0777));
	if (state) {
		if (copyfile_state_get(state, COPYFILE_STATE_WAS_CLONED, &cloned) == 0)
			printf("C17V copyfile-wascloned cloned=%u\n", cloned);
		else
			printf("C17V copyfile-wascloned cloned=-1\n");
		copyfile_state_free(state);
	}

	path_join(dst, sizeof(dst), root, "copy-clone-force.txt");
	unlink(dst);
	errno = 0;
	rc = copyfile(src, dst, NULL, COPYFILE_ALL | COPYFILE_CLONE_FORCE);
	printf("C17V copyfile-cloneforce rc=%d errno=%d content=%d\n", rc, errno,
	    rc == 0 ? read_match(dst, "hello-c17\n") : exists(dst));

	path_join(dst, sizeof(dst), root, "copy-clone.txt");
	unlink(dst);
	errno = 0;
	rc = copyfile(src, dst, NULL, COPYFILE_ALL | COPYFILE_CLONE);
	printf("C17V copyfile-clone rc=%d errno=%d content=%d\n", rc, errno,
	    rc == 0 ? read_match(dst, "hello-c17\n") : exists(dst));

	write_file(dst, "pre", 0);
	errno = 0;
	rc = copyfile(src, dst, NULL, COPYFILE_ALL | COPYFILE_EXCL);
	printf("C17V copyfile-excl rc=%d errno=%d dst_unchanged=%d\n", rc, errno,
	    read_match(dst, "pre"));

	path_join(dst, sizeof(dst), root, "copy-miss-dst.txt");
	unlink(dst);
	errno = 0;
	rc = copyfile("/nonexistent-c17-src", dst, NULL, COPYFILE_ALL);
	printf("C17V copyfile-missing rc=%d errno=%d dst_created=%d\n", rc,
	    errno, exists(dst));

	sfd = open(src, O_RDONLY);
	path_join(dst, sizeof(dst), root, "fcopy-dst.txt");
	unlink(dst);
	dfd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	errno = 0;
	rc = (sfd >= 0 && dfd >= 0) ? fcopyfile(sfd, dfd, NULL, COPYFILE_DATA) : -1;
	printf("C17V fcopyfile rc=%d errno=%d content=%d\n", rc, errno,
	    rc == 0 ? read_match(dst, "hello-c17\n") : 0);
	if (sfd >= 0)
		close(sfd);
	if (dfd >= 0)
		close(dfd);
}

static void
check_fcntl_paths(const char *root, const char *src)
{
	char buf[1024];
	int rc, fd, pfd[2];

	fd = open(src, O_RDONLY);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = fd >= 0 ? fcntl(fd, F_GETPATH, buf) : -1;
	printf("C17V F_GETPATH rc=%d errno=%d basename=%s suffix=%s\n", rc,
	    errno, rc == 0 ? base_of(buf) : "-", rc == 0 ? suff_match(buf, "/c17vfs/src.txt") : "-");
	if (fd >= 0)
		close(fd);

	fd = open(root, O_RDONLY);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = fd >= 0 ? fcntl(fd, F_GETPATH, buf) : -1;
	printf("C17V F_GETPATH-dir rc=%d errno=%d basename=%s\n", rc, errno,
	    rc == 0 ? base_of(buf) : "-");
	if (fd >= 0)
		close(fd);

	if (pipe(pfd) == 0) {
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = fcntl(pfd[0], F_GETPATH, buf);
		printf("C17V F_GETPATH-pipe rc=%d errno=%d\n", rc, errno);
		close(pfd[0]);
		close(pfd[1]);
	}

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = fcntl(9999, F_GETPATH, buf);
	printf("C17V F_GETPATH-badfd rc=%d errno=%d\n", rc, errno);

	fd = open(src, O_RDWR);
	errno = 0;
	rc = fd >= 0 ? fcntl(fd, F_FULLFSYNC, 0) : -1;
	printf("C17V F_FULLFSYNC rc=%d errno=%d\n", rc, errno);
	if (fd >= 0)
		close(fd);

	fd = open(src, O_RDONLY);
	errno = 0;
	rc = fd >= 0 ? fcntl(fd, F_FULLFSYNC, 0) : -1;
	printf("C17V F_FULLFSYNC-rdonly rc=%d errno=%d\n", rc, errno);
	if (fd >= 0)
		close(fd);

	if (pipe(pfd) == 0) {
		errno = 0;
		rc = fcntl(pfd[0], F_FULLFSYNC, 0);
		printf("C17V F_FULLFSYNC-pipe rc=%d errno=%d\n", rc, errno);
		close(pfd[0]);
		close(pfd[1]);
	}

	fd = open(root, O_RDONLY);
	errno = 0;
	rc = fd >= 0 ? fcntl(fd, F_FULLFSYNC, 0) : -1;
	printf("C17V F_FULLFSYNC-dir rc=%d errno=%d\n", rc, errno);
	if (fd >= 0)
		close(fd);
}

static void
check_fsgetpath(const char *root, const char *src)
{
	struct statfs sfs;
	struct stat st;
	struct attrlist al;
	char buf[8192];
	char abuf[8192];
	struct al_one one;
	uint64_t fileid = 0;
	ssize_t rc;

	memset(&sfs, 0, sizeof(sfs));
	if (statfs(root, &sfs) != 0) {
		printf("C17V fsgetpath statfs rc=-1 errno=%d\n", errno);
		return;
	}
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME |
	    ATTR_CMN_OBJTYPE | ATTR_CMN_FILEID;
	al.fileattr = 0;
	if (getattrlist(src, &al, abuf, sizeof(abuf), 0) == 0 &&
	    parse_al_one(abuf, &one) == 0)
		fileid = (uint64_t)one.fileid;
	if (fileid == 0 && stat(src, &st) == 0)
		fileid = (uint64_t)st.st_ino;

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = fsgetpath(buf, sizeof(buf), &sfs.f_fsid, fileid);
	printf("C17V fsgetpath pos=%d errno=%d match=%d suffix=%s len_ok=%d\n",
	    rc > 0, errno, rc > 0 && strcmp(base_of(buf), "src.txt") == 0,
	    rc > 0 ? suff_match(buf, "/c17vfs/src.txt") : "-",
	    rc > 0 && (size_t)rc == strlen(buf) + 1);
	if (rc <= 0 && stat(src, &st) == 0 && (uint64_t)st.st_ino != fileid) {
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = fsgetpath(buf, sizeof(buf), &sfs.f_fsid, (uint64_t)st.st_ino);
		printf("C17V fsgetpath-bystatino pos=%d errno=%d match=%d\n", rc > 0,
		    errno, rc > 0 && strcmp(base_of(buf), "src.txt") == 0);
	}

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = fsgetpath(buf, sizeof(buf), &sfs.f_fsid, 2);
	printf("C17V fsgetpath-root pos=%d errno=%d isabs=%d\n", rc > 0, errno,
	    rc > 0 && buf[0] == '/');

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = fsgetpath(buf, sizeof(buf), &sfs.f_fsid, 999999999ULL);
	printf("C17V fsgetpath-badobj rc=%zd errno=%d\n", rc, errno);

	{
		fsid_t zero;
		memset(&zero, 0, sizeof(zero));
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = fsgetpath(buf, sizeof(buf), &zero, fileid);
		printf("C17V fsgetpath-badfsid rc=%zd errno=%d\n", rc, errno);
	}

	errno = 0;
	rc = fsgetpath(buf, 0, &sfs.f_fsid, fileid);
	printf("C17V fsgetpath-zerobuf rc=%zd errno=%d\n", rc, errno);

	errno = 0;
	rc = fsgetpath(buf, 1048576, &sfs.f_fsid, fileid);
	printf("C17V fsgetpath-bigbuf rc=%zd errno=%d\n", rc, errno);
}

static void
check_rename(const char *root)
{
	char a[1024], b[1024], c[1024], d[1024];
	int rc, dfd1, dfd2;

	path_join(a, sizeof(a), root, "ren-a.txt");
	path_join(b, sizeof(b), root, "ren-b.txt");
	write_file(a, "AAA", 0);
	unlink(b);
	errno = 0;
	rc = renamex_np(a, b, 0);
	printf("C17V renamex rc=%d errno=%d a_gone=%d content=%d\n", rc, errno,
	    !exists(a), exists(b) ? read_match(b, "AAA") : 0);

	path_join(c, sizeof(c), root, "ren-c.txt");
	write_file(c, "CCC", 0);
	errno = 0;
	rc = renamex_np(b, c, RENAME_EXCL);
	printf("C17V renamex-excl rc=%d errno=%d dst_unchanged=%d\n", rc, errno,
	    read_match(c, "CCC"));

	errno = 0;
	rc = renamex_np(b, c, RENAME_SWAP);
	printf("C17V renamex-swap rc=%d errno=%d swapped=%d\n", rc, errno,
	    read_match(b, "CCC") && read_match(c, "AAA"));

	write_file(b, "B1B", 0);
	write_file(c, "C1C", 0);
	errno = 0;
	rc = renamex_np(b, c, RENAME_SECLUDE);
	printf("C17V renamex-seclude rc=%d errno=%d b_gone=%d c_content=%d\n", rc,
	    errno, !exists(b), read_match(c, "B1B") ? 1 : read_match(c, "C1C") ? 2 : 0);

	write_file(b, "MMM", 0);
	path_join(d, sizeof(d), root, "ren-d.txt");
	unlink(d);
	errno = 0;
	rc = renamex_np(b, d, RENAME_EXCL);
	printf("C17V renamex-excl-new rc=%d errno=%d content=%d b_gone=%d\n", rc, errno,
	    read_match(d, "MMM"), !exists(b));

	errno = 0;
	rc = renamex_np("/nonexistent-c17", d, 0);
	printf("C17V renamex-missing rc=%d errno=%d\n", rc, errno);

	errno = 0;
	rc = renamex_np(d, b, 0x80000000u);
	printf("C17V renamex-badflags rc=%d errno=%d\n", rc, errno);

	errno = 0;
	rc = renamex_np(d, "/nonexistent-dir-c17/x", RENAME_SWAP);
	printf("C17V renamex-swap-missingdst rc=%d errno=%d\n", rc, errno);

	dfd1 = open(root, O_RDONLY);
	dfd2 = open(root, O_RDONLY);
	write_file(d, "DDD", 0);
	write_file(c, "CCC", 0);
	errno = 0;
	rc = (dfd1 >= 0 && dfd2 >= 0) ?
	    renameatx_np(dfd1, "ren-d.txt", dfd2, "ren-c.txt", RENAME_SWAP) : -1;
	printf("C17V renameatx-swap rc=%d errno=%d swapped=%d\n", rc, errno,
	    read_match(d, "CCC") && read_match(c, "DDD"));

	errno = 0;
	rc = renameatx_np(9999, "ren-d.txt", dfd2, "ren-x.txt", 0);
	printf("C17V renameatx-badfd rc=%d errno=%d\n", rc, errno);
	if (dfd1 >= 0)
		close(dfd1);
	if (dfd2 >= 0)
		close(dfd2);
}

static void
check_proc(void)
{
	char buf[1024];
	int rc;

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getpid(), buf, sizeof(buf));
	printf("C17V proc_pidpath-self pos=%d len_ok=%d basename=%s\n", rc > 0,
	    rc > 0 && (size_t)rc == strlen(buf), rc > 0 ? base_of(buf) : "-");

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(1, buf, sizeof(buf));
	printf("C17V proc_pidpath-pid1 pos=%d nonempty=%d\n", rc > 0,
	    rc > 0 && buf[0] != '\0');

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getppid(), buf, sizeof(buf));
	printf("C17V proc_pidpath-ppid pos=%d nonempty=%d\n", rc > 0,
	    rc > 0 && buf[0] != '\0');

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(999999, buf, sizeof(buf));
	printf("C17V proc_pidpath-badpid rc=%d errno=%d\n", rc, errno);

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getpid(), buf, 8);
	printf("C17V proc_pidpath-smallbuf rc=%d errno=%d\n", rc, errno);
}

int
main(int argc, char **argv)
{
	const char *base = argc > 1 ? argv[1] : "/tmp";
	char root[1024], src[1024];
	struct statfs sfs;
	int fd;

	printf("C17V-BEGIN\n");
	snprintf(root, sizeof(root), "%s/c17vfs", base);
	mkdir(root, 0755);
	memset(&sfs, 0, sizeof(sfs));
	if (statfs(root, &sfs) == 0)
		printf("C17V fstype name=%s\n", sfs.f_fstypename);
	else
		printf("C17V fstype rc=-1 errno=%d\n", errno);

	path_join(src, sizeof(src), root, "src.txt");
	fd = open(src, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		printf("C17V setup rc=-1 errno=%d\n", errno);
		printf("C17V-END\n");
		return 1;
	}
	(void)!write(fd, "hello-c17\n", 10);
	close(fd);
	chmod(src, 0640);

	check_getattrlist(root, src);
	check_bulk(root, src);
	check_clone(root, src);
	check_copy(root, src);
	check_fcntl_paths(root, src);
	check_fsgetpath(root, src);
	check_rename(root);
	check_proc();

	printf("C17V-END\n");
	return 0;
}
