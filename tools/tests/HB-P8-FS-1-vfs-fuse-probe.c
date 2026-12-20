/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-P8-FS-1-vfs-fuse-probe.c - Comprehensive guest verification probe for:
 *   1. IOVirtIOFS (--virtiofs <mnt> [--max-bulk-ms N]):
 *      a. com.apple.quarantine + custom xattr round-trip & execve() FREEDOM policy
 *      b. symlink/readlink/lstat, hardlink (matching st_ino/st_nlink), O_EXCL, O_TRUNC, rename
 *      c. UBC mmap(PROT_READ|PROT_WRITE, MAP_SHARED) <-> read()/write() byte-for-byte coherency
 *      d. getattrlistbulk(2) over 500 files (exact count, < 50 ms on HVF)
 *      e. fcntl(fd, F_FULLFSYNC) == 0 + kqueue EVFILT_VNODE (NOTE_WRITE, NOTE_RENAME, NOTE_DELETE)
 *   2. EdenFUSE (--edenfuse <mnt>):
 *      Full create/write/read/stat/readdir/xattr/mmap/unlink/rename/statfs bit-for-bit round-trip
 *   3. --hello: helper mode invoked via execve() to verify quarantined binary execution.
 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/attr.h>
#include <sys/event.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <time.h>
#include <unistd.h>

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static int copy_file(const char *src, const char *dst, mode_t mode) {
    int in = open(src, O_RDONLY);
    if (in < 0) return -1;
    int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, mode);
    if (out < 0) { close(in); return -1; }
    uint8_t buf[16384];
    ssize_t n;
    while ((n = read(in, buf, sizeof(buf))) > 0) {
        ssize_t w = 0;
        while (w < n) {
            ssize_t r = write(out, buf + w, (size_t)(n - w));
            if (r <= 0) { close(in); close(out); return -1; }
            w += r;
        }
    }
    close(in);
    close(out);
    if (chmod(dst, mode) < 0) return -1;
    return (n < 0) ? -1 : 0;
}

static int test_xattr_and_freedom(const char *mnt, const char *self_path) {
    char p[512];
    snprintf(p, sizeof(p), "%s/xattr_test.bin", mnt);
    unlink(p);

    if (copy_file(self_path, p, 0755) != 0) {
        printf("FAIL [xattr]: copy_file(%s -> %s) errno=%d\n", self_path, p, errno);
        return 1;
    }

    const char *qval = "0081;65a1b2c3;Safari;12345678-1234-1234-1234-1234567890AB";
    const char *cval = "p8-fs-1-custom-xattr-value";

    if (setxattr(p, "com.apple.quarantine", qval, strlen(qval), 0, 0) != 0) {
        printf("FAIL [xattr]: setxattr(com.apple.quarantine) errno=%d\n", errno);
        return 1;
    }
    if (setxattr(p, "user.eden.test", cval, strlen(cval), 0, 0) != 0) {
        printf("FAIL [xattr]: setxattr(user.eden.test) errno=%d\n", errno);
        return 1;
    }

    char buf[256];
    memset(buf, 0, sizeof(buf));
    ssize_t qn = getxattr(p, "com.apple.quarantine", buf, sizeof(buf) - 1, 0, 0);
    if (qn != (ssize_t)strlen(qval) || memcmp(buf, qval, (size_t)qn) != 0) {
        printf("FAIL [xattr]: getxattr(quarantine) got=%zd '%s'\n", qn, buf);
        return 1;
    }

    memset(buf, 0, sizeof(buf));
    ssize_t cn = getxattr(p, "user.eden.test", buf, sizeof(buf) - 1, 0, 0);
    if (cn != (ssize_t)strlen(cval) || memcmp(buf, cval, (size_t)cn) != 0) {
        printf("FAIL [xattr]: getxattr(custom) got=%zd '%s'\n", cn, buf);
        return 1;
    }

    char lbuf[1024];
    memset(lbuf, 0, sizeof(lbuf));
    ssize_t ln = listxattr(p, lbuf, sizeof(lbuf), 0);
    if (ln <= 0) {
        printf("FAIL [xattr]: listxattr returned %zd errno=%d\n", ln, errno);
        return 1;
    }
    int found_q = 0, found_c = 0;
    for (ssize_t off = 0; off < ln; ) {
        const char *name = lbuf + off;
        if (strcmp(name, "com.apple.quarantine") == 0) found_q = 1;
        if (strcmp(name, "user.eden.test") == 0) found_c = 1;
        off += (ssize_t)strlen(name) + 1;
    }
    if (!found_q || !found_c) {
        printf("FAIL [xattr]: listxattr missing entries found_q=%d found_c=%d\n", found_q, found_c);
        return 1;
    }

    /* FREEDOM Policy: execve() of a quarantined binary MUST succeed */
    pid_t pid = fork();
    if (pid < 0) {
        printf("FAIL [freedom]: fork failed errno=%d\n", errno);
        return 1;
    }
    if (pid == 0) {
        char *argv[] = { p, "--hello", NULL };
        char *envp[] = { NULL };
        execve(p, argv, envp);
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 42) {
        printf("FAIL [freedom]: quarantined execve failed status=0x%x\n", status);
        return 1;
    }

    if (removexattr(p, "user.eden.test", 0) != 0) {
        printf("FAIL [xattr]: removexattr(custom) errno=%d\n", errno);
        return 1;
    }
    if (getxattr(p, "user.eden.test", buf, sizeof(buf), 0, 0) >= 0) {
        printf("FAIL [xattr]: custom xattr still present after removexattr\n");
        return 1;
    }
    if (removexattr(p, "com.apple.quarantine", 0) != 0) {
        printf("FAIL [xattr]: removexattr(quarantine) errno=%d\n", errno);
        return 1;
    }

    unlink(p);
    printf("PASS [virtiofs] CHECK1_XATTR_FREEDOM: quarantine+custom round-trip + execve(quarantined)=OK\n");
    return 0;
}

static int test_posix_namespace(const char *mnt) {
    char f1[512], f2[512], sym[512], hl[512], ren[512];
    snprintf(f1,  sizeof(f1),  "%s/ns_excl.txt", mnt);
    snprintf(f2,  sizeof(f2),  "%s/ns_trunc.txt", mnt);
    snprintf(sym, sizeof(sym), "%s/ns_symlink", mnt);
    snprintf(hl,  sizeof(hl),  "%s/ns_hardlink", mnt);
    snprintf(ren, sizeof(ren), "%s/ns_renamed.txt", mnt);

    unlink(f1); unlink(f2); unlink(sym); unlink(hl); unlink(ren);

    /* O_EXCL atomic create */
    int fd = open(f1, O_RDWR | O_CREAT | O_EXCL, 0644);
    if (fd < 0) { printf("FAIL [posix]: O_EXCL create failed errno=%d\n", errno); return 1; }
    const char *msg = "hello-posix-namespace";
    if (write(fd, msg, strlen(msg)) != (ssize_t)strlen(msg)) { close(fd); return 1; }
    close(fd);

    int fd_dup = open(f1, O_RDWR | O_CREAT | O_EXCL, 0644);
    if (fd_dup >= 0 || errno != EEXIST) {
        if (fd_dup >= 0) close(fd_dup);
        printf("FAIL [posix]: second O_EXCL did not fail with EEXIST (fd=%d errno=%d)\n", fd_dup, errno);
        return 1;
    }

    /* Symlink + readlink + lstat */
    if (symlink("ns_excl.txt", sym) != 0) {
        printf("FAIL [posix]: symlink failed errno=%d\n", errno);
        return 1;
    }
    struct stat lst;
    if (lstat(sym, &lst) != 0 || !S_ISLNK(lst.st_mode)) {
        printf("FAIL [posix]: lstat not S_ISLNK mode=0%o errno=%d\n", lst.st_mode, errno);
        return 1;
    }
    char rtarget[256];
    ssize_t rl = readlink(sym, rtarget, sizeof(rtarget) - 1);
    if (rl < 0) { printf("FAIL [posix]: readlink failed errno=%d\n", errno); return 1; }
    rtarget[rl] = '\0';
    if (strcmp(rtarget, "ns_excl.txt") != 0) {
        printf("FAIL [posix]: readlink got '%s'\n", rtarget);
        return 1;
    }

    /* Hardlink + matching st_ino / st_nlink */
    if (link(f1, hl) != 0) {
        printf("FAIL [posix]: link failed errno=%d\n", errno);
        return 1;
    }
    struct stat st1, st2;
    if (stat(f1, &st1) != 0 || stat(hl, &st2) != 0) {
        printf("FAIL [posix]: stat after link failed errno=%d\n", errno);
        return 1;
    }
    if (st1.st_ino != st2.st_ino || st1.st_nlink < 2 || st2.st_nlink < 2) {
        printf("FAIL [posix]: hardlink mismatch ino1=%llu ino2=%llu nlink1=%u nlink2=%u\n",
               (unsigned long long)st1.st_ino, (unsigned long long)st2.st_ino,
               (unsigned)st1.st_nlink, (unsigned)st2.st_nlink);
        return 1;
    }

    /* O_TRUNC */
    fd = open(f2, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return 1;
    write(fd, "0123456789abcdef", 16);
    close(fd);
    fd = open(f2, O_WRONLY | O_TRUNC);
    if (fd < 0) { printf("FAIL [posix]: O_TRUNC reopen failed errno=%d\n", errno); return 1; }
    close(fd);
    struct stat st_tr;
    if (stat(f2, &st_tr) != 0 || st_tr.st_size != 0) {
        printf("FAIL [posix]: O_TRUNC size=%lld != 0\n", (long long)st_tr.st_size);
        return 1;
    }

    /* rename() */
    if (rename(f1, ren) != 0) {
        printf("FAIL [posix]: rename failed errno=%d\n", errno);
        return 1;
    }
    if (access(f1, F_OK) == 0) {
        printf("FAIL [posix]: old path still exists after rename\n");
        return 1;
    }
    fd = open(ren, O_RDONLY);
    if (fd < 0) { printf("FAIL [posix]: open renamed failed errno=%d\n", errno); return 1; }
    char rbuf[64];
    memset(rbuf, 0, sizeof(rbuf));
    ssize_t rn = read(fd, rbuf, sizeof(rbuf) - 1);
    close(fd);
    if (rn != (ssize_t)strlen(msg) || strcmp(rbuf, msg) != 0) {
        printf("FAIL [posix]: renamed content mismatch '%s'\n", rbuf);
        return 1;
    }

    unlink(sym); unlink(hl); unlink(f2); unlink(ren);
    printf("PASS [virtiofs] CHECK2_POSIX_NAMESPACE: symlink+hardlink+O_EXCL+O_TRUNC+rename=OK\n");
    return 0;
}

static int test_ubc_mmap_coherency(const char *mnt, const char *tag) {
    char p[512];
    snprintf(p, sizeof(p), "%s/mmap_coherency.bin", mnt);
    unlink(p);

    const size_t sz = 32768;
    int fd = open(p, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { printf("FAIL [%s/mmap]: open errno=%d\n", tag, errno); return 1; }

    uint8_t *patA = malloc(sz);
    uint8_t *patB = malloc(sz);
    uint8_t *patC = malloc(sz);
    uint8_t *rbuf = malloc(sz);
    if (!patA || !patB || !patC || !rbuf) return 1;

    for (size_t i = 0; i < sz; i++) {
        patA[i] = (uint8_t)((i * 7 + 0x11) & 0xff);
        patB[i] = (uint8_t)((i * 13 + 0x5A) & 0xff);
        patC[i] = (uint8_t)((i * 29 + 0xA5) & 0xff);
    }

    if (pwrite(fd, patA, sz, 0) != (ssize_t)sz) {
        printf("FAIL [%s/mmap]: initial pwrite failed errno=%d\n", tag, errno);
        close(fd); return 1;
    }

    uint8_t *map = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        printf("FAIL [%s/mmap]: mmap failed errno=%d\n", tag, errno);
        close(fd); return 1;
    }

    /* 1. Verify write() -> mmap visibility */
    if (memcmp(map, patA, sz) != 0) {
        printf("FAIL [%s/mmap]: write()->mmap mismatch\n", tag);
        munmap(map, sz); close(fd); return 1;
    }

    /* 2. Modify via MAP_SHARED -> verify pread() sees byte-for-byte */
    memcpy(map, patB, sz);
    if (msync(map, sz, MS_SYNC) != 0) {
        printf("FAIL [%s/mmap]: msync failed errno=%d\n", tag, errno);
        munmap(map, sz); close(fd); return 1;
    }
    memset(rbuf, 0, sz);
    if (pread(fd, rbuf, sz, 0) != (ssize_t)sz || memcmp(rbuf, patB, sz) != 0) {
        printf("FAIL [%s/mmap]: mmap->pread mismatch\n", tag);
        munmap(map, sz); close(fd); return 1;
    }

    /* 3. Modify via pwrite() -> verify MAP_SHARED sees byte-for-byte */
    if (pwrite(fd, patC, sz, 0) != (ssize_t)sz) {
        printf("FAIL [%s/mmap]: pwrite(patC) failed errno=%d\n", tag, errno);
        munmap(map, sz); close(fd); return 1;
    }
    if (memcmp(map, patC, sz) != 0) {
        printf("FAIL [%s/mmap]: pwrite()->mmap mismatch\n", tag);
        munmap(map, sz); close(fd); return 1;
    }

    munmap(map, sz);
    close(fd);
    unlink(p);
    free(patA); free(patB); free(patC); free(rbuf);
    printf("PASS [%s] CHECK3_UBC_MMAP_COHERENCY: 32KiB MAP_SHARED<->read/write bit-exact\n", tag);
    return 0;
}

static int test_getattrlistbulk_500(const char *mnt, int max_ms) {
    char dir[512];
    snprintf(dir, sizeof(dir), "%s/bulk500", mnt);
    mkdir(dir, 0755);

    const int N = 500;
    for (int i = 0; i < N; i++) {
        char fp[512];
        snprintf(fp, sizeof(fp), "%s/f_%03d.dat", dir, i);
        int fd = open(fp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) {
            printf("FAIL [bulk500]: create %s errno=%d\n", fp, errno);
            return 1;
        }
        close(fd);
    }

    int dfd = open(dir, O_RDONLY | O_DIRECTORY);
    if (dfd < 0) {
        printf("FAIL [bulk500]: open dir errno=%d\n", errno);
        return 1;
    }

    struct attrlist al;
    memset(&al, 0, sizeof(al));
    al.bitmapcount = ATTR_BIT_MAP_COUNT;
    al.commonattr  = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE | ATTR_CMN_FILEID;

    uint8_t seen[500];
    memset(seen, 0, sizeof(seen));
    uint8_t buf[65536];
    int total = 0;

    uint64_t t0 = now_ns();
    for (;;) {
        int cnt = getattrlistbulk(dfd, &al, buf, sizeof(buf), 0);
        if (cnt < 0) {
            printf("FAIL [bulk500]: getattrlistbulk errno=%d\n", errno);
            close(dfd);
            return 1;
        }
        if (cnt == 0) break;

        uint8_t *p = buf;
        for (int i = 0; i < cnt; i++) {
            uint32_t rec_len = *(uint32_t *)p;
            attribute_set_t ret_attrs = *(attribute_set_t *)(p + sizeof(uint32_t));
            uint8_t *f = p + sizeof(uint32_t) + sizeof(attribute_set_t);
            const char *name = NULL;
            if (ret_attrs.commonattr & ATTR_CMN_NAME) {
                attrreference_t *ar = (attrreference_t *)f;
                name = (const char *)f + ar->attr_dataoffset;
            }
            if (name && strncmp(name, "f_", 2) == 0) {
                int idx = atoi(name + 2);
                if (idx >= 0 && idx < N) {
                    if (seen[idx] == 0) total++;
                    seen[idx]++;
                }
            }
            p += rec_len;
        }
    }
    uint64_t elapsed_ms = (now_ns() - t0) / 1000000ULL;
    close(dfd);

    for (int i = 0; i < N; i++) {
        char fp[512];
        snprintf(fp, sizeof(fp), "%s/f_%03d.dat", dir, i);
        unlink(fp);
    }
    rmdir(dir);

    if (total != N) {
        printf("FAIL [bulk500]: expected %d entries, got %d (elapsed=%llums)\n",
               N, total, (unsigned long long)elapsed_ms);
        return 1;
    }
    if (max_ms > 0 && (int)elapsed_ms >= max_ms) {
        printf("FAIL [bulk500]: elapsed=%llums >= limit %dms\n",
               (unsigned long long)elapsed_ms, max_ms);
        return 1;
    }

    printf("PASS [virtiofs] CHECK4_GETATTRLISTBULK_500: count=%d elapsed_ms=%llu\n",
           total, (unsigned long long)elapsed_ms);
    return 0;
}

static int test_fullfsync_and_kqueue(const char *mnt) {
    char p[512], p2[512];
    snprintf(p,  sizeof(p),  "%s/kq_test.txt", mnt);
    snprintf(p2, sizeof(p2), "%s/kq_test_renamed.txt", mnt);
    unlink(p); unlink(p2);

    int fd = open(p, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { printf("FAIL [kq]: open errno=%d\n", errno); return 1; }

    /* F_FULLFSYNC */
    if (write(fd, "sync-data", 9) != 9) { close(fd); return 1; }
    if (fcntl(fd, F_FULLFSYNC) != 0) {
        printf("FAIL [fullfsync]: fcntl(F_FULLFSYNC) failed errno=%d\n", errno);
        close(fd); return 1;
    }

    int kq = kqueue();
    if (kq < 0) { printf("FAIL [kq]: kqueue() errno=%d\n", errno); close(fd); return 1; }

    struct kevent ev, out;
    EV_SET(&ev, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
           NOTE_WRITE | NOTE_RENAME | NOTE_DELETE, 0, NULL);
    if (kevent(kq, &ev, 1, NULL, 0, NULL) != 0) {
        printf("FAIL [kq]: kevent register errno=%d\n", errno);
        close(kq); close(fd); return 1;
    }

    struct timespec to = { 2, 0 };

    /* 1. NOTE_WRITE */
    if (write(fd, "-more", 5) != 5) { close(kq); close(fd); return 1; }
    memset(&out, 0, sizeof(out));
    int n = kevent(kq, NULL, 0, &out, 1, &to);
    if (n != 1 || !(out.fflags & NOTE_WRITE)) {
        printf("FAIL [kq]: NOTE_WRITE not received (n=%d fflags=0x%x)\n", n, out.fflags);
        close(kq); close(fd); return 1;
    }

    /* 2. NOTE_RENAME */
    if (rename(p, p2) != 0) { close(kq); close(fd); return 1; }
    memset(&out, 0, sizeof(out));
    n = kevent(kq, NULL, 0, &out, 1, &to);
    if (n != 1 || !(out.fflags & NOTE_RENAME)) {
        printf("FAIL [kq]: NOTE_RENAME not received (n=%d fflags=0x%x)\n", n, out.fflags);
        close(kq); close(fd); return 1;
    }

    /* 3. NOTE_DELETE */
    if (unlink(p2) != 0) { close(kq); close(fd); return 1; }
    memset(&out, 0, sizeof(out));
    n = kevent(kq, NULL, 0, &out, 1, &to);
    if (n != 1 || !(out.fflags & NOTE_DELETE)) {
        printf("FAIL [kq]: NOTE_DELETE not received (n=%d fflags=0x%x)\n", n, out.fflags);
        close(kq); close(fd); return 1;
    }

    close(kq);
    close(fd);
    printf("PASS [virtiofs] CHECK5_FULLFSYNC_KQUEUE: F_FULLFSYNC=0 + EVFILT_VNODE(WRITE|RENAME|DELETE)=OK\n");
    return 0;
}

static int test_edenfuse_roundtrip(const char *mnt) {
    int fails = 0;
    char f1[512], f2[512], sub[512];
    snprintf(f1,  sizeof(f1),  "%s/fuse_alpha.txt", mnt);
    snprintf(f2,  sizeof(f2),  "%s/fuse_beta.txt", mnt);
    snprintf(sub, sizeof(sub), "%s/fuse_subdir", mnt);

    /* 1. statfs */
    struct statfs sfs;
    if (statfs(mnt, &sfs) != 0) {
        printf("FAIL [edenfuse]: statfs errno=%d\n", errno);
        return 1;
    }
    if (strcmp(sfs.f_fstypename, "fuse") != 0) {
        printf("FAIL [edenfuse]: fstypename='%s' != 'fuse'\n", sfs.f_fstypename);
        return 1;
    }

    /* 2. create / write / read / stat */
    const char *payload = "EdenFUSE-libfuse-bit-exact-payload-0123456789ABCDEF";
    int fd = open(f1, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { printf("FAIL [edenfuse]: create errno=%d\n", errno); return 1; }
    if (write(fd, payload, strlen(payload)) != (ssize_t)strlen(payload)) {
        printf("FAIL [edenfuse]: write errno=%d\n", errno); close(fd); return 1;
    }
    close(fd);

    struct stat st;
    if (stat(f1, &st) != 0 || st.st_size != (off_t)strlen(payload)) {
        printf("FAIL [edenfuse]: stat size=%lld errno=%d\n", (long long)st.st_size, errno);
        return 1;
    }

    char rbuf[128];
    memset(rbuf, 0, sizeof(rbuf));
    fd = open(f1, O_RDONLY);
    if (fd < 0 || read(fd, rbuf, sizeof(rbuf) - 1) != (ssize_t)strlen(payload) ||
        strcmp(rbuf, payload) != 0) {
        printf("FAIL [edenfuse]: read mismatch '%s'\n", rbuf);
        if (fd >= 0) close(fd);
        return 1;
    }
    close(fd);

    /* 3. mkdir + readdir */
    if (mkdir(sub, 0755) != 0) {
        printf("FAIL [edenfuse]: mkdir errno=%d\n", errno);
        return 1;
    }
    DIR *dp = opendir(mnt);
    if (!dp) { printf("FAIL [edenfuse]: opendir errno=%d\n", errno); return 1; }
    int saw_f1 = 0, saw_sub = 0;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, "fuse_alpha.txt") == 0) saw_f1 = 1;
        if (strcmp(de->d_name, "fuse_subdir") == 0) saw_sub = 1;
    }
    closedir(dp);
    if (!saw_f1 || !saw_sub) {
        printf("FAIL [edenfuse]: readdir missing entries f1=%d sub=%d\n", saw_f1, saw_sub);
        return 1;
    }

    /* 4. xattr round-trip */
    const char *xval = "edenfuse-xattr-ok";
    if (setxattr(f1, "user.fuse.key", xval, strlen(xval), 0, 0) != 0) {
        printf("FAIL [edenfuse]: setxattr errno=%d\n", errno);
        return 1;
    }
    memset(rbuf, 0, sizeof(rbuf));
    ssize_t xn = getxattr(f1, "user.fuse.key", rbuf, sizeof(rbuf) - 1, 0, 0);
    if (xn != (ssize_t)strlen(xval) || strcmp(rbuf, xval) != 0) {
        printf("FAIL [edenfuse]: getxattr got=%zd '%s'\n", xn, rbuf);
        return 1;
    }
    char lbuf[256];
    ssize_t ln = listxattr(f1, lbuf, sizeof(lbuf), 0);
    if (ln <= 0 || strstr(lbuf, "user.fuse.key") == NULL) {
        printf("FAIL [edenfuse]: listxattr failed ln=%zd\n", ln);
        return 1;
    }
    if (removexattr(f1, "user.fuse.key", 0) != 0) {
        printf("FAIL [edenfuse]: removexattr errno=%d\n", errno);
        return 1;
    }

    /* 5. UBC mmap coherency on EdenFUSE */
    fails += test_ubc_mmap_coherency(mnt, "edenfuse");

    /* 6. rename + unlink + rmdir */
    if (rename(f1, f2) != 0) {
        printf("FAIL [edenfuse]: rename errno=%d\n", errno);
        return 1;
    }
    if (access(f1, F_OK) == 0 || access(f2, F_OK) != 0) {
        printf("FAIL [edenfuse]: post-rename visibility check failed\n");
        return 1;
    }
    if (unlink(f2) != 0) { printf("FAIL [edenfuse]: unlink errno=%d\n", errno); return 1; }
    if (rmdir(sub) != 0) { printf("FAIL [edenfuse]: rmdir errno=%d\n", errno); return 1; }

    if (fails == 0) {
        printf("PASS [edenfuse] EDENFUSE_ROUNDTRIP: create+write+read+stat+readdir+xattr+mmap+rename+unlink+statfs=OK\n");
    }
    return fails;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "--hello") == 0) {
        printf("QUARANTINE-EXEC-OK\n");
        return 42;
    }

    if (argc >= 3 && strcmp(argv[1], "--virtiofs") == 0) {
        const char *mnt = argv[2];
        int max_bulk_ms = 0;
        for (int i = 3; i + 1 < argc; i++) {
            if (strcmp(argv[i], "--max-bulk-ms") == 0) {
                max_bulk_ms = atoi(argv[i + 1]);
            }
        }
        int fails = 0;
        fails += test_xattr_and_freedom(mnt, argv[0]);
        fails += test_posix_namespace(mnt);
        fails += test_ubc_mmap_coherency(mnt, "virtiofs");
        fails += test_getattrlistbulk_500(mnt, max_bulk_ms);
        fails += test_fullfsync_and_kqueue(mnt);
        printf("VIRTIOFS-P8-FS-1: %s FAILS=%d\n", fails == 0 ? "PASS" : "FAIL", fails);
        return fails == 0 ? 0 : 1;
    }

    if (argc >= 3 && strcmp(argv[1], "--edenfuse") == 0) {
        int fails = test_edenfuse_roundtrip(argv[2]);
        printf("EDENFUSE-P8-FS-1: %s FAILS=%d\n", fails == 0 ? "PASS" : "FAIL", fails);
        return fails == 0 ? 0 : 1;
    }

    if (argc >= 3 && strcmp(argv[1], "--unmount") == 0) {
        if (unmount(argv[2], 0) != 0) {
            fprintf(stderr, "unmount(%s) failed errno=%d\n", argv[2], errno);
            return 1;
        }
        return 0;
    }

    fprintf(stderr, "Usage: %s --virtiofs <mnt> [--max-bulk-ms N] | --edenfuse <mnt> | --unmount <mnt> | --hello\n", argv[0]);
    return 2;
}
