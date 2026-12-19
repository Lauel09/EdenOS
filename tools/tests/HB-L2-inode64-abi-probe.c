/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-L2-inode64-abi-probe.c — Host-vs-guest x86_64 $INODE64 ABI verification probe.
 *
 * Verifies exact macOS x86_64 64-bit-inode struct layouts (struct stat, struct dirent,
 * struct statfs) and exercises the $INODE64 libc/libsystem_kernel entrypoints:
 *   stat, fstat, lstat, fstatat, opendir, fdopendir, readdir, scandir, alphasort,
 *   statfs, fstatfs, getfsstat.
 *
 * Build (x86_64):
 *   clang -O2 -arch x86_64 -mmacosx-version-min=10.15 -o hb-l2-inode64-abi-probe \
 *       tools/tests/HB-L2-inode64-abi-probe.c
 */
#define _DARWIN_USE_64_BIT_INODE 1
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_fails = 0;

static void check(int cond, const char *name, const char *detail) {
    if (cond) {
        printf("  PASS  %s\n", name);
    } else {
        printf("  FAIL  %s (%s)\n", name, detail ? detail : "mismatch");
        g_fails++;
    }
}

int main(void) {
    char msg[256];

    /* 1. Compile-time & runtime x86_64 64-bit-inode struct layout verification */
    snprintf(msg, sizeof(msg), "sizeof(ino_t)=%zu expected=8", sizeof(ino_t));
    check(sizeof(ino_t) == 8, "abi.sizeof_ino_t", msg);

    snprintf(msg, sizeof(msg), "sizeof(struct stat)=%zu expected=144", sizeof(struct stat));
    check(sizeof(struct stat) == 144, "abi.sizeof_stat", msg);

    snprintf(msg, sizeof(msg), "offsets dev=%zu mode=%zu nlink=%zu ino=%zu uid=%zu gid=%zu size=%zu blocks=%zu blksize=%zu",
             offsetof(struct stat, st_dev), offsetof(struct stat, st_mode),
             offsetof(struct stat, st_nlink), offsetof(struct stat, st_ino),
             offsetof(struct stat, st_uid), offsetof(struct stat, st_gid),
             offsetof(struct stat, st_size), offsetof(struct stat, st_blocks),
             offsetof(struct stat, st_blksize));
    check(offsetof(struct stat, st_dev) == 0 &&
          offsetof(struct stat, st_mode) == 4 &&
          offsetof(struct stat, st_nlink) == 6 &&
          offsetof(struct stat, st_ino) == 8 &&
          offsetof(struct stat, st_uid) == 16 &&
          offsetof(struct stat, st_gid) == 20 &&
          offsetof(struct stat, st_size) == 96 &&
          offsetof(struct stat, st_blocks) == 104 &&
          offsetof(struct stat, st_blksize) == 112,
          "abi.offsetof_stat", msg);

    snprintf(msg, sizeof(msg), "sizeof(struct dirent)=%zu expected=1048", sizeof(struct dirent));
    check(sizeof(struct dirent) == 1048, "abi.sizeof_dirent", msg);

    snprintf(msg, sizeof(msg), "offsets ino=%zu seekoff=%zu reclen=%zu namlen=%zu type=%zu name=%zu",
             offsetof(struct dirent, d_ino), offsetof(struct dirent, d_seekoff),
             offsetof(struct dirent, d_reclen), offsetof(struct dirent, d_namlen),
             offsetof(struct dirent, d_type), offsetof(struct dirent, d_name));
    check(offsetof(struct dirent, d_ino) == 0 &&
          offsetof(struct dirent, d_seekoff) == 8 &&
          offsetof(struct dirent, d_reclen) == 16 &&
          offsetof(struct dirent, d_namlen) == 18 &&
          offsetof(struct dirent, d_type) == 20 &&
          offsetof(struct dirent, d_name) == 21,
          "abi.offsetof_dirent", msg);

    snprintf(msg, sizeof(msg), "sizeof(struct statfs)=%zu expected=2168", sizeof(struct statfs));
    check(sizeof(struct statfs) == 2168, "abi.sizeof_statfs", msg);

    snprintf(msg, sizeof(msg), "offsets bsize=%zu fstype=%zu mnton=%zu mntfrom=%zu",
             offsetof(struct statfs, f_bsize), offsetof(struct statfs, f_fstypename),
             offsetof(struct statfs, f_mntonname), offsetof(struct statfs, f_mntfromname));
    check(offsetof(struct statfs, f_bsize) == 0 &&
          offsetof(struct statfs, f_fstypename) == 72 &&
          offsetof(struct statfs, f_mntonname) == 88 &&
          offsetof(struct statfs, f_mntfromname) == 1112,
          "abi.offsetof_statfs", msg);

    /* 2. Runtime $INODE64 syscall & libc entrypoint checks */
    char tmpdir[] = "/tmp/hb-l2-inode64-XXXXXX";
    if (!mkdtemp(tmpdir)) {
        snprintf(msg, sizeof(msg), "mkdtemp errno=%d", errno);
        check(0, "setup.mkdtemp", msg);
        printf("INODE64_ABI_PROBE_DONE fails=%d\n", g_fails);
        return 1;
    }

    char filepath[512], linkpath[512];
    snprintf(filepath, sizeof(filepath), "%s/hello.txt", tmpdir);
    snprintf(linkpath, sizeof(linkpath), "%s/link.txt", tmpdir);

    const char *payload = "inode64-abi-test\n";
    size_t payload_len = strlen(payload);
    int fd = open(filepath, O_CREAT | O_RDWR | O_TRUNC, 0644);
    check(fd >= 0, "setup.open", strerror(errno));
    if (fd >= 0) {
        ssize_t nw = write(fd, payload, payload_len);
        check(nw == (ssize_t)payload_len, "setup.write", "short write");
    }
    check(symlink("hello.txt", linkpath) == 0, "setup.symlink", strerror(errno));

    struct stat st_path, st_fd, st_lnk, st_at;
    memset(&st_path, 0xA5, sizeof(st_path));
    memset(&st_fd, 0xA5, sizeof(st_fd));
    memset(&st_lnk, 0xA5, sizeof(st_lnk));
    memset(&st_at, 0xA5, sizeof(st_at));

    int rc = stat(filepath, &st_path);
    snprintf(msg, sizeof(msg), "rc=%d mode=0%o size=%lld ino=%llu",
             rc, st_path.st_mode, (long long)st_path.st_size, (unsigned long long)st_path.st_ino);
    check(rc == 0 && S_ISREG(st_path.st_mode) && st_path.st_size == (off_t)payload_len && st_path.st_ino != 0,
          "syscall.stat$INODE64", msg);

    rc = fstat(fd, &st_fd);
    snprintf(msg, sizeof(msg), "rc=%d ino=%llu/%llu size=%lld/%lld dev=%d/%d",
             rc, (unsigned long long)st_fd.st_ino, (unsigned long long)st_path.st_ino,
             (long long)st_fd.st_size, (long long)st_path.st_size, st_fd.st_dev, st_path.st_dev);
    check(rc == 0 && st_fd.st_ino == st_path.st_ino && st_fd.st_size == st_path.st_size &&
          st_fd.st_dev == st_path.st_dev && S_ISREG(st_fd.st_mode),
          "syscall.fstat$INODE64", msg);

    rc = lstat(linkpath, &st_lnk);
    snprintf(msg, sizeof(msg), "rc=%d mode=0%o ino=%llu",
             rc, st_lnk.st_mode, (unsigned long long)st_lnk.st_ino);
    check(rc == 0 && S_ISLNK(st_lnk.st_mode) && st_lnk.st_ino != 0 && st_lnk.st_ino != st_path.st_ino,
          "syscall.lstat$INODE64", msg);

    int dirfd = open(tmpdir, O_RDONLY | O_DIRECTORY);
    check(dirfd >= 0, "setup.open_dir", strerror(errno));

    rc = fstatat(dirfd, "hello.txt", &st_at, 0);
    snprintf(msg, sizeof(msg), "rc=%d ino=%llu/%llu size=%lld",
             rc, (unsigned long long)st_at.st_ino, (unsigned long long)st_path.st_ino,
             (long long)st_at.st_size);
    check(rc == 0 && st_at.st_ino == st_path.st_ino && st_at.st_size == st_path.st_size,
          "syscall.fstatat$INODE64", msg);

    /* opendir$INODE64 + readdir$INODE64 */
    DIR *d1 = opendir(tmpdir);
    int found_hello = 0, found_link = 0;
    if (d1) {
        struct dirent *de;
        while ((de = readdir(d1)) != NULL) {
            if (strcmp(de->d_name, "hello.txt") == 0 && de->d_ino == st_path.st_ino &&
                de->d_namlen == strlen("hello.txt")) {
                found_hello = 1;
            }
            if (strcmp(de->d_name, "link.txt") == 0 && de->d_ino == st_lnk.st_ino &&
                de->d_namlen == strlen("link.txt")) {
                found_link = 1;
            }
        }
        closedir(d1);
    }
    snprintf(msg, sizeof(msg), "d1=%p hello=%d link=%d", (void *)d1, found_hello, found_link);
    check(d1 != NULL && found_hello && found_link, "libc.opendir_readdir$INODE64", msg);

    /* fdopendir$INODE64 + readdir$INODE64 */
    int dup_dfd = dup(dirfd);
    DIR *d2 = (dup_dfd >= 0) ? fdopendir(dup_dfd) : NULL;
    int f2_hello = 0, f2_link = 0;
    if (d2) {
        struct dirent *de;
        while ((de = readdir(d2)) != NULL) {
            if (strcmp(de->d_name, "hello.txt") == 0 && de->d_ino == st_path.st_ino)
                f2_hello = 1;
            if (strcmp(de->d_name, "link.txt") == 0 && de->d_ino == st_lnk.st_ino)
                f2_link = 1;
        }
        closedir(d2);
    } else if (dup_dfd >= 0) {
        close(dup_dfd);
    }
    snprintf(msg, sizeof(msg), "d2=%p hello=%d link=%d", (void *)d2, f2_hello, f2_link);
    check(d2 != NULL && f2_hello && f2_link, "libc.fdopendir_readdir$INODE64", msg);

    /* scandir$INODE64 + alphasort$INODE64 */
    struct dirent **namelist = NULL;
    int nsc = scandir(tmpdir, &namelist, NULL, alphasort);
    int sc_hello = 0, sc_link = 0;
    if (nsc > 0 && namelist) {
        for (int i = 0; i < nsc; i++) {
            if (strcmp(namelist[i]->d_name, "hello.txt") == 0 && namelist[i]->d_ino == st_path.st_ino)
                sc_hello = 1;
            if (strcmp(namelist[i]->d_name, "link.txt") == 0 && namelist[i]->d_ino == st_lnk.st_ino)
                sc_link = 1;
            free(namelist[i]);
        }
        free(namelist);
    }
    snprintf(msg, sizeof(msg), "nsc=%d hello=%d link=%d", nsc, sc_hello, sc_link);
    check(nsc >= 4 && sc_hello && sc_link, "libc.scandir_alphasort$INODE64", msg);

    /* statfs$INODE64, fstatfs$INODE64, getfsstat$INODE64 */
    struct statfs sfs, fsfs;
    memset(&sfs, 0, sizeof(sfs));
    memset(&fsfs, 0, sizeof(fsfs));
    rc = statfs("/", &sfs);
    snprintf(msg, sizeof(msg), "rc=%d bsize=%u fstype='%s' mnton='%s'",
             rc, sfs.f_bsize, sfs.f_fstypename, sfs.f_mntonname);
    check(rc == 0 && sfs.f_bsize > 0 && sfs.f_fstypename[0] != '\0' && strcmp(sfs.f_mntonname, "/") == 0,
          "syscall.statfs$INODE64", msg);

    rc = fstatfs(fd, &fsfs);
    snprintf(msg, sizeof(msg), "rc=%d bsize=%u fstype='%s' mnton='%s'",
             rc, fsfs.f_bsize, fsfs.f_fstypename, fsfs.f_mntonname);
    check(rc == 0 && fsfs.f_bsize > 0 && fsfs.f_fstypename[0] != '\0' && fsfs.f_mntonname[0] == '/',
          "syscall.fstatfs$INODE64", msg);

    int nfs = getfsstat(NULL, 0, MNT_NOWAIT);
    int nfs2 = -1;
    if (nfs > 0) {
        struct statfs *fsbuf = calloc((size_t)nfs, sizeof(struct statfs));
        if (fsbuf) {
            nfs2 = getfsstat(fsbuf, (int)((size_t)nfs * sizeof(struct statfs)), MNT_NOWAIT);
            free(fsbuf);
        }
    }
    snprintf(msg, sizeof(msg), "nfs=%d nfs2=%d", nfs, nfs2);
    check(nfs >= 1 && nfs2 >= 1, "syscall.getfsstat$INODE64", msg);

    if (dirfd >= 0) close(dirfd);
    if (fd >= 0) close(fd);
    unlink(linkpath);
    unlink(filepath);
    rmdir(tmpdir);

    printf("INODE64_ABI_PROBE_DONE fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
