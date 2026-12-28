/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Issue #215: ReportCrash must not follow symlinks in user report folders. */

#include "ReportCrashFile.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_fails = 0;
static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static int read_file(const char *path, char *buf, size_t cap) {
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return -1;
    ssize_t n = read(fd, buf, cap - 1);
    close(fd);
    if (n < 0)
        return -1;
    buf[n] = '\0';
    return (int)n;
}

int main(void) {
    char root_tmp[] = "/tmp/reportcrash-file.XXXXXX";
    if (!mkdtemp(root_tmp))
        return 2;
    char root[PATH_MAX];
    if (!realpath(root_tmp, root))
        return 2;
    char reports[PATH_MAX + 32], target[PATH_MAX + 32], linkpath[PATH_MAX + 64];
    char finalpath[PATH_MAX + 64];
    snprintf(reports, sizeof(reports), "%s/reports", root);
    snprintf(target, sizeof(target), "%s/target.txt", root);
    if (mkdir(reports, 0700) != 0)
        return 2;
    int tfd = open(target, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (tfd < 0)
        return 2;
    if (write(tfd, "KEEP", 4) != 4)
        return 2;
    close(tfd);

    const char *final_name = "testproc-2026-12-28-120000.ips";
    snprintf(linkpath, sizeof(linkpath), "%s/%s.tmp", reports, final_name);
    if (symlink(target, linkpath) != 0)
        return 2;

    int dirfd = rc_open_dir_nofollow(reports);
    check("open_report_dir", dirfd >= 0);
    char tmp_name[256] = {0};
    int fd = rc_open_temp_nofollow(dirfd, "testproc", tmp_name, sizeof(tmp_name));
    check("create_unique_temp",
          fd >= 0 && tmp_name[0] != '\0' && strcmp(tmp_name, "testproc") != 0);
    const char *body = "{\"report\":true}\n";
    check("write_temp", write(fd, body, strlen(body)) == (ssize_t)strlen(body));
    check("finalize_fd", rc_finalize_report_fd(fd, true, getuid(), getgid()) == 0);
    close(fd);
    check("commit_temp", rc_commit_report_at(dirfd, tmp_name, final_name) == 0);
    close(dirfd);

    char tbuf[64] = {0};
    read_file(target, tbuf, sizeof(tbuf));
    struct stat tst;
    stat(target, &tst);
    check("symlink_target_unchanged", strcmp(tbuf, "KEEP") == 0 && (tst.st_mode & 0777) == 0600);
    struct stat lst;
    lstat(linkpath, &lst);
    check("predictable_symlink_untouched", S_ISLNK(lst.st_mode));

    snprintf(finalpath, sizeof(finalpath), "%s/%s", reports, final_name);
    char rbuf[64] = {0};
    read_file(finalpath, rbuf, sizeof(rbuf));
    struct stat rst;
    stat(finalpath, &rst);
    check("normal_report_written",
          strcmp(rbuf, body) == 0 && (rst.st_mode & 0777) == 0644 && rst.st_uid == getuid());

    char linkdir[PATH_MAX + 32];
    snprintf(linkdir, sizeof(linkdir), "%s/alias", root);
    symlink(reports, linkdir);
    check("symlink_dir_refused", rc_open_dir_nofollow(linkdir) < 0);

    unlink(linkdir);
    unlink(linkpath);
    unlink(finalpath);
    unlink(target);
    rmdir(reports);
    rmdir(root);
    printf("reportcrash_file_test fails=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
