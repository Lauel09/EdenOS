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

    /* A home directory reached through a symlink (like /var -> /private/var)
     * must be resolved first so reports are still written. */
    char realvar[PATH_MAX + 32], varlink[PATH_MAX + 32], vhome[PATH_MAX + 32];
    char varuser[PATH_MAX + 32], varusers[PATH_MAX + 32], varuserdir[PATH_MAX + 64];
    snprintf(realvar, sizeof(realvar), "%s/realvar", root);
    snprintf(varlink, sizeof(varlink), "%s/var", root);
    if (mkdir(realvar, 0700) != 0 || symlink(realvar, varlink) != 0)
        return 2;
    snprintf(varusers, sizeof(varusers), "%s/users", realvar);
    snprintf(varuser, sizeof(varuser), "%s/users/eden", realvar);
    if (mkdir(varusers, 0700) != 0 || mkdir(varuser, 0700) != 0)
        return 2;
    snprintf(vhome, sizeof(vhome), "%s/users/eden", varlink);
    char resolved_home_dir[PATH_MAX + 64] = {0};
    int vfd = rc_open_user_report_dir(vhome, getuid(), getgid(), 0700, resolved_home_dir,
                                      sizeof(resolved_home_dir));
    check("home_through_symlink_ok", vfd >= 0);
    snprintf(varuserdir, sizeof(varuserdir), "%s/Library/Logs/DiagnosticReports", varuser);
    struct stat vst;
    check("home_through_symlink_creates_user_dir",
          vfd >= 0 && strcmp(resolved_home_dir, varuserdir) == 0 && fstat(vfd, &vst) == 0 &&
              S_ISDIR(vst.st_mode) && (vst.st_mode & 0777) == 0700);
    char vreport[PATH_MAX + 64] = {0};
    if (vfd >= 0) {
        char vtmp[256] = {0};
        int wfd = rc_open_temp_nofollow(vfd, "symhome", vtmp, sizeof(vtmp));
        const char *vbody = "{\"ok\":true}\n";
        bool wrote = wfd >= 0 && write(wfd, vbody, strlen(vbody)) == (ssize_t)strlen(vbody) &&
                     rc_finalize_report_fd(wfd, false, 0, 0) == 0;
        if (wfd >= 0)
            close(wfd);
        bool committed = wrote && rc_commit_report_at(vfd, vtmp, "symhome-report.ips") == 0;
        snprintf(vreport, sizeof(vreport), "%s/symhome-report.ips", varuserdir);
        struct stat rvst;
        check("home_through_symlink_report_committed",
              committed && stat(vreport, &rvst) == 0 && (rvst.st_mode & 0777) == 0644);
        close(vfd);
    }

    /* A symlink below the home folder must not be followed. */
    char home2[PATH_MAX + 32], outside[PATH_MAX + 32], liblink[PATH_MAX + 64];
    snprintf(home2, sizeof(home2), "%s/home2", root);
    snprintf(outside, sizeof(outside), "%s/outside", root);
    snprintf(liblink, sizeof(liblink), "%s/Library", home2);
    if (mkdir(home2, 0700) != 0 || mkdir(outside, 0700) != 0 || symlink(outside, liblink) != 0)
        return 2;
    check("symlink_below_home_refused",
          rc_open_user_report_dir(home2, getuid(), getgid(), 0700, NULL, 0) < 0);
    char outside_logs[PATH_MAX + 64];
    snprintf(outside_logs, sizeof(outside_logs), "%s/Logs", outside);
    struct stat ost;
    check("symlink_below_home_not_traversed", lstat(outside_logs, &ost) != 0);

    /* Retention deletes only regular reports through the directory fd and
     * ignores symlinks instead of following them. */
    char retdir[PATH_MAX + 32], target2[PATH_MAX + 32], plink[PATH_MAX + 64];
    snprintf(retdir, sizeof(retdir), "%s/retdir", root);
    snprintf(target2, sizeof(target2), "%s/ret-target.txt", root);
    snprintf(plink, sizeof(plink), "%s/proc-00-old.ips", retdir);
    if (mkdir(retdir, 0700) != 0)
        return 2;
    int t2 = open(target2, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (t2 < 0 || write(t2, "KEEP", 4) != 4)
        return 2;
    close(t2);
    int rfd = rc_open_dir_nofollow(retdir);
    if (rfd < 0 || symlink(target2, plink) != 0)
        return 2;
    const char *names[3] = {"proc-01-old.ips", "proc-02-mid.ips", "proc-03-new.ips"};
    for (int i = 0; i < 3; i++) {
        char fp[PATH_MAX + 64];
        snprintf(fp, sizeof(fp), "%s/%s", retdir, names[i]);
        int f = open(fp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (f < 0)
            return 2;
        close(f);
        struct timespec ts[2];
        ts[0].tv_sec = ts[1].tv_sec = 1700000000 + i * 10;
        ts[0].tv_nsec = ts[1].tv_nsec = 0;
        utimensat(AT_FDCWD, fp, ts, 0);
    }
    rc_enforce_retention_cap_fd(rfd, "proc", 2);
    close(rfd);
    char oldp[PATH_MAX + 64], midp[PATH_MAX + 64], newp[PATH_MAX + 64];
    snprintf(oldp, sizeof(oldp), "%s/%s", retdir, names[0]);
    snprintf(midp, sizeof(midp), "%s/%s", retdir, names[1]);
    snprintf(newp, sizeof(newp), "%s/%s", retdir, names[2]);
    struct stat st_old, st_mid, st_new, st_link, st_target;
    check("retention_removes_oldest",
          lstat(oldp, &st_old) != 0 && lstat(midp, &st_mid) == 0 && lstat(newp, &st_new) == 0);
    check("retention_ignores_symlink", lstat(plink, &st_link) == 0 && S_ISLNK(st_link.st_mode) &&
                                           lstat(target2, &st_target) == 0 &&
                                           S_ISREG(st_target.st_mode));
    unlink(plink);
    unlink(midp);
    unlink(newp);
    unlink(target2);
    rmdir(retdir);
    unlink(liblink);
    rmdir(outside);
    unlink(varlink);
    if (vreport[0])
        unlink(vreport);
    rmdir(varuserdir);
    rmdir(varuser);
    rmdir(varusers);
    rmdir(realvar);
    rmdir(home2);

    unlink(linkdir);
    unlink(linkpath);
    unlink(finalpath);
    unlink(target);
    rmdir(reports);
    rmdir(root);
    printf("reportcrash_file_test fails=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
