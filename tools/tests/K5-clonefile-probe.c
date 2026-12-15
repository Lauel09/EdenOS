// SPDX-License-Identifier: MPL-2.0
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/attr.h>
#include <sys/clonefile.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

static int fails = 0;

static void check(const char *name, int cond) {
	if (cond) {
		printf("K5-CHECK %s PASS\n", name);
	} else {
		printf("K5-CHECK %s FAIL (errno=%d %s)\n", name, errno, strerror(errno));
		fails++;
	}
}

static int read_all(const char *path, unsigned char *buf, size_t cap, size_t *out_len) {
	int fd = open(path, O_RDONLY);
	if (fd < 0) return -1;
	size_t off = 0;
	while (off < cap) {
		ssize_t n = read(fd, buf + off, cap - off);
		if (n < 0) { close(fd); return -1; }
		if (n == 0) break;
		off += (size_t)n;
	}
	close(fd);
	*out_len = off;
	return 0;
}

int main(void) {
	const char *base = "/tmp/k5_clone_test";
	char p1[256], p2[256], p3[256], l1[256], l2[256], d1[256], d2[256], df1[256], df2[256], sub1[256], sub2[256], sf1[256], sf2[256];
	snprintf(p1, sizeof(p1), "%s/src.bin", base);
	snprintf(p2, sizeof(p2), "%s/dst.bin", base);
	snprintf(p3, sizeof(p3), "%s/fdst.bin", base);
	snprintf(l1, sizeof(l1), "%s/link1", base);
	snprintf(l2, sizeof(l2), "%s/link2", base);
	snprintf(d1, sizeof(d1), "%s/dir1", base);
	snprintf(d2, sizeof(d2), "%s/dir2", base);
	snprintf(df1, sizeof(df1), "%s/a.txt", d1);
	snprintf(df2, sizeof(df2), "%s/a.txt", d2);
	snprintf(sub1, sizeof(sub1), "%s/sub", d1);
	snprintf(sub2, sizeof(sub2), "%s/sub", d2);
	snprintf(sf1, sizeof(sf1), "%s/b.txt", sub1);
	snprintf(sf2, sizeof(sf2), "%s/b.txt", sub2);

	mkdir(base, 0755);
	unlink(p1); unlink(p2); unlink(p3); unlink(l1); unlink(l2);
	unlink(sf1); unlink(sf2); rmdir(sub1); rmdir(sub2);
	unlink(df1); unlink(df2); rmdir(d1); rmdir(d2);

	struct attrlist al;
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.volattr = ATTR_VOL_INFO | ATTR_VOL_CAPABILITIES;
	struct {
		uint32_t len;
		vol_capabilities_attr_t cap;
	} vbuf;
	memset(&vbuf, 0, sizeof(vbuf));
	int gr = getattrlist("/", &al, &vbuf, sizeof(vbuf), 0);
	check("vol_cap_clone", gr == 0 && (vbuf.cap.capabilities[VOL_CAPABILITIES_INTERFACES] & VOL_CAP_INT_CLONE) != 0);

	size_t biglen = 140000;
	unsigned char *wbuf = malloc(biglen);
	unsigned char *rbuf = malloc(biglen + 16);
	for (size_t i = 0; i < biglen; i++) wbuf[i] = (unsigned char)((i * 31 + 7) & 0xff);

	int fd = open(p1, O_CREAT | O_TRUNC | O_RDWR, 0640);
	check("create_src", fd >= 0 && write(fd, wbuf, biglen) == (ssize_t)biglen);
	if (fd >= 0) close(fd);
	chmod(p1, 0640);
	const char *xval = "eden-k5-xattr-value";
	check("setxattr_src", setxattr(p1, "user.k5test", xval, strlen(xval), 0, 0) == 0);

	struct stat st_src;
	stat(p1, &st_src);

	errno = 0;
	check("clonefile_reg", clonefile(p1, p2, 0) == 0);

	size_t rlen = 0;
	int rrc = read_all(p2, rbuf, biglen + 16, &rlen);
	check("clonefile_reg_data", rrc == 0 && rlen == biglen && memcmp(wbuf, rbuf, biglen) == 0);

	struct stat st_dst;
	int sr = stat(p2, &st_dst);
	check("clonefile_reg_meta", sr == 0 && (st_dst.st_mode & 0777) == 0640 && st_dst.st_ino != st_src.st_ino);

	char xgot[64];
	memset(xgot, 0, sizeof(xgot));
	ssize_t xlen = getxattr(p2, "user.k5test", xgot, sizeof(xgot), 0, 0);
	check("clonefile_reg_xattr", xlen == (ssize_t)strlen(xval) && memcmp(xgot, xval, strlen(xval)) == 0);

	int dfd = open(p2, O_WRONLY);
	if (dfd >= 0) {
		unsigned char flipped = (unsigned char)(wbuf[0] ^ 0xff);
		(void)pwrite(dfd, &flipped, 1, 0);
		close(dfd);
	}
	rrc = read_all(p1, rbuf, biglen + 16, &rlen);
	check("clonefile_reg_indep", rrc == 0 && rlen == biglen && rbuf[0] == wbuf[0]);

	errno = 0;
	check("clonefile_eexist", clonefile(p1, p2, 0) == -1 && errno == EEXIST);
	errno = 0;
	check("clonefile_enoent", clonefile("/tmp/k5_no_such_src_xyz", p3, 0) == -1 && errno == ENOENT);

	int sfd = open(p1, O_RDONLY);
	errno = 0;
	check("fclonefileat_reg", sfd >= 0 && fclonefileat(sfd, AT_FDCWD, p3, 0) == 0);
	if (sfd >= 0) close(sfd);
	rrc = read_all(p3, rbuf, biglen + 16, &rlen);
	check("fclonefileat_data", rrc == 0 && rlen == biglen && memcmp(wbuf, rbuf, biglen) == 0);

	check("symlink_src", symlink("src.bin", l1) == 0);
	errno = 0;
	check("clonefile_symlink", clonefile(l1, l2, CLONE_NOFOLLOW) == 0);
	char ltarget[128];
	ssize_t llen = readlink(l2, ltarget, sizeof(ltarget) - 1);
	if (llen >= 0) ltarget[llen] = '\0';
	check("clonefile_symlink_target", llen == 7 && strcmp(ltarget, "src.bin") == 0);

	mkdir(d1, 0755);
	mkdir(sub1, 0755);
	int fd1 = open(df1, O_CREAT | O_TRUNC | O_WRONLY, 0644);
	if (fd1 >= 0) { (void)write(fd1, "hello-dir", 9); close(fd1); }
	int fd2 = open(sf1, O_CREAT | O_TRUNC | O_WRONLY, 0644);
	if (fd2 >= 0) { (void)write(fd2, "nested-ok", 9); close(fd2); }
	errno = 0;
	check("clonefile_dir", clonefile(d1, d2, 0) == 0);
	rrc = read_all(df2, rbuf, 64, &rlen);
	check("clonefile_dir_file", rrc == 0 && rlen == 9 && memcmp(rbuf, "hello-dir", 9) == 0);
	rrc = read_all(sf2, rbuf, 64, &rlen);
	check("clonefile_dir_nested", rrc == 0 && rlen == 9 && memcmp(rbuf, "nested-ok", 9) == 0);

	char selfdst[256];
	snprintf(selfdst, sizeof(selfdst), "%s/into_self", sub1);
	errno = 0;
	check("clonefile_dir_self_einval", clonefile(d1, selfdst, 0) == -1 && errno == EINVAL);

	free(wbuf);
	free(rbuf);
	unlink(p1); unlink(p2); unlink(p3); unlink(l1); unlink(l2);
	unlink(sf1); unlink(sf2); rmdir(sub1); rmdir(sub2);
	unlink(df1); unlink(df2); rmdir(d1); rmdir(d2);
	rmdir(base);

	if (fails == 0) {
		printf("K5-CLONEFILE-PASS\n");
		return 0;
	}
	printf("K5-CLONEFILE-FAIL fails=%d\n", fails);
	return 1;
}
