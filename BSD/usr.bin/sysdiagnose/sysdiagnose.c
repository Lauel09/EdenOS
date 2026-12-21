// SPDX-License-Identifier: MPL-2.0
// BSD/usr.bin/sysdiagnose/sysdiagnose.c
// Local-only diagnostic archive orchestrator using in-tree libarchive + zlib.
// Zero cloud uploads, zero background daemons, strictly on-demand.

#include <archive.h>
#include <archive_entry.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

static void
usage(void)
{
    fprintf(stderr,
        "usage: sysdiagnose [-b] [-f destination_dir]\n"
        "  -b           batch mode (non-interactive)\n"
        "  -f <dir>     write archive to <dir> (default /var/tmp)\n");
}

static int
mkdir_p(const char *path, mode_t mode)
{
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    if (len == 0) return -1;
    if (tmp[len - 1] == '/') tmp[len - 1] = '\0';

    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
    return 0;
}

static int
run_to_file(const char *out_path, char *const argv[], int timeout_sec)
{
    if (access(argv[0], X_OK) != 0) {
        FILE *fp = fopen(out_path, "w");
        if (fp) {
            fprintf(fp, "# %s not available (errno=%d)\n", argv[0], errno);
            fclose(fp);
        }
        return -1;
    }

    int fd = open(out_path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd < 0) return -1;

    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, fd, STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&fa, fd, STDERR_FILENO);

    pid_t pid = 0;
    int rc = posix_spawn(&pid, argv[0], &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    close(fd);
    if (rc != 0) return -1;

    int status = 0;
    int waited_ms = 0;
    int max_ms = timeout_sec * 1000;
    while (waited_ms < max_ms) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        if (w < 0) return -1;
        usleep(50000);
        waited_ms += 50;
    }
    kill(pid, SIGTERM);
    usleep(100000);
    if (waitpid(pid, &status, WNOHANG) == 0) {
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
    }
    return -1;
}

static int
run_cmd_quiet(char *const argv[], int timeout_sec)
{
    if (access(argv[0], X_OK) != 0) return -1;

    int devnull = open("/dev/null", O_WRONLY);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    if (devnull >= 0) {
        posix_spawn_file_actions_adddup2(&fa, devnull, STDOUT_FILENO);
        posix_spawn_file_actions_adddup2(&fa, devnull, STDERR_FILENO);
    }

    pid_t pid = 0;
    int rc = posix_spawn(&pid, argv[0], &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    if (devnull >= 0) close(devnull);
    if (rc != 0) return -1;

    int status = 0;
    int waited_ms = 0;
    int max_ms = timeout_sec * 1000;
    while (waited_ms < max_ms) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        if (w < 0) return -1;
        usleep(50000);
        waited_ms += 50;
    }
    kill(pid, SIGTERM);
    usleep(100000);
    if (waitpid(pid, &status, WNOHANG) == 0) {
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
    }
    return -1;
}

static void
copy_file_simple(const char *src, const char *dst)
{
    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) return;
    int out_fd = open(dst, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (out_fd < 0) {
        close(in_fd);
        return;
    }
    char buf[16384];
    ssize_t n;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(out_fd, buf + off, (size_t)(n - off));
            if (w <= 0) break;
            off += w;
        }
    }
    close(out_fd);
    close(in_fd);
}

static void
collect_ips_reports(const char *src_dir, const char *dst_dir, int *count, int max_count)
{
    DIR *d = opendir(src_dir);
    if (!d) return;
    mkdir_p(dst_dir, 0755);

    struct dirent *de;
    while ((de = readdir(d)) != NULL && *count < max_count) {
        size_t len = strlen(de->d_name);
        if (len < 4 || strcmp(de->d_name + len - 4, ".ips") != 0) continue;
        char src[PATH_MAX], dst[PATH_MAX];
        snprintf(src, sizeof(src), "%s/%s", src_dir, de->d_name);
        snprintf(dst, sizeof(dst), "%s/%s", dst_dir, de->d_name);
        copy_file_simple(src, dst);
        (*count)++;
    }
    closedir(d);
}

static int
archive_add_tree(struct archive *a, const char *root_fs, const char *rel_prefix)
{
    struct stat st;
    if (lstat(root_fs, &st) != 0) return 0;

    struct archive_entry *entry = archive_entry_new();
    if (!entry) return -1;

    archive_entry_set_pathname(entry, rel_prefix);
    archive_entry_copy_stat(entry, &st);

    if (S_ISDIR(st.st_mode)) {
        archive_entry_set_size(entry, 0);
        if (archive_write_header(a, entry) != ARCHIVE_OK) {
            archive_entry_free(entry);
            return -1;
        }
        archive_entry_free(entry);

        DIR *d = opendir(root_fs);
        if (!d) return 0;
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
            char child_fs[PATH_MAX], child_rel[PATH_MAX];
            snprintf(child_fs, sizeof(child_fs), "%s/%s", root_fs, de->d_name);
            snprintf(child_rel, sizeof(child_rel), "%s/%s", rel_prefix, de->d_name);
            if (archive_add_tree(a, child_fs, child_rel) != 0) {
                closedir(d);
                return -1;
            }
        }
        closedir(d);
        return 0;
    }

    if (S_ISREG(st.st_mode)) {
        if (archive_write_header(a, entry) != ARCHIVE_OK) {
            archive_entry_free(entry);
            return -1;
        }
        int fd = open(root_fs, O_RDONLY);
        if (fd >= 0) {
            char buf[32768];
            ssize_t n;
            while ((n = read(fd, buf, sizeof(buf))) > 0) {
                if (archive_write_data(a, buf, (size_t)n) < 0) {
                    close(fd);
                    archive_entry_free(entry);
                    return -1;
                }
            }
            close(fd);
        }
    }
    archive_entry_free(entry);
    return 0;
}

static void
rm_rf(const char *path)
{
    struct stat st;
    if (lstat(path, &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(path);
        if (d) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL) {
                if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
                char child[PATH_MAX];
                snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
                rm_rf(child);
            }
            closedir(d);
        }
        rmdir(path);
    } else {
        unlink(path);
    }
}

int
main(int argc, char **argv)
{
    const char *out_dir = "/var/tmp";
    bool batch = false;

    int ch;
    while ((ch = getopt(argc, argv, "bf:h")) != -1) {
        switch (ch) {
        case 'b': batch = true; break;
        case 'f': out_dir = optarg; break;
        case 'h': usage(); return 0;
        default:  usage(); return 2;
        }
    }
    (void)batch;

    if (mkdir_p(out_dir, 0755) != 0) {
        fprintf(stderr, "sysdiagnose: cannot create %s: %s\n", out_dir, strerror(errno));
        return 1;
    }

    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char stamp[64];
    strftime(stamp, sizeof(stamp), "%Y.%m.%d_%H-%M-%S", &tm_now);

    char base_name[128];
    snprintf(base_name, sizeof(base_name), "sysdiagnose_%s", stamp);

    char stage_dir[PATH_MAX];
    snprintf(stage_dir, sizeof(stage_dir), "/tmp/.%s_%d", base_name, (int)getpid());
    if (mkdir_p(stage_dir, 0755) != 0) {
        fprintf(stderr, "sysdiagnose: cannot create staging dir %s: %s\n", stage_dir, strerror(errno));
        return 1;
    }

    char path[PATH_MAX];

    // 1. Unified log archive via /usr/bin/log collect
    snprintf(path, sizeof(path), "%s/system_logs.logarchive", stage_dir);
    {
        char *cmd[] = { "/usr/bin/log", "collect", "--last", "15m", "--output", path, NULL };
        if (run_cmd_quiet(cmd, 15) != 0) {
            mkdir_p(path, 0755);
            char note[PATH_MAX];
            snprintf(note, sizeof(note), "%s/Info.plist", path);
            FILE *fp = fopen(note, "w");
            if (fp) {
                fputs("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                      "<plist version=\"1.0\"><dict><key>Note</key>"
                      "<string>log collect unavailable or empty</string></dict></plist>\n", fp);
                fclose(fp);
            }
        }
    }

    // 2. Recent .ips crash reports
    snprintf(path, sizeof(path), "%s/DiagnosticReports", stage_dir);
    {
        int ips_count = 0;
        collect_ips_reports("/Library/Logs/DiagnosticReports", path, &ips_count, 20);
        collect_ips_reports("/var/tmp", path, &ips_count, 20);
    }

    // 3. Spindump snapshot
    snprintf(path, sizeof(path), "%s/spindump.txt", stage_dir);
    {
        char *cmd[] = { "/usr/bin/spindump", "-notarget", "1", "50", "-file", path, NULL };
        if (run_cmd_quiet(cmd, 15) != 0) {
            char *fallback[] = { "/usr/bin/spindump", "-notarget", "1", "50", NULL };
            run_to_file(path, fallback, 15);
        }
    }

    // 4. Powermetrics JSON snapshot
    snprintf(path, sizeof(path), "%s/powermetrics.json", stage_dir);
    {
        char *cmd[] = {
            "/usr/bin/powermetrics", "-n", "1", "-i", "150", "-f", "json",
            "--samplers", "cpu_power,tasks,disk,network,thermal,gpu", "-o", path, NULL
        };
        if (run_cmd_quiet(cmd, 10) != 0) {
            run_to_file(path, cmd, 10);
        }
    }

    // 5. vm_stat, sysctl, launchctl, ps, netstat, ioreg
    snprintf(path, sizeof(path), "%s/vm_stat.txt", stage_dir);
    {
        char *cmd[] = { "/usr/bin/vm_stat", NULL };
        if (access(cmd[0], X_OK) == 0) run_to_file(path, cmd, 5);
        else {
            char *fb[] = { "/usr/sbin/sysctl", "vm", NULL };
            run_to_file(path, fb, 5);
        }
    }

    snprintf(path, sizeof(path), "%s/sysctl.txt", stage_dir);
    {
        char *cmd[] = { "/usr/sbin/sysctl", "-a", NULL };
        if (access(cmd[0], X_OK) == 0) run_to_file(path, cmd, 10);
        else {
            char *fb[] = { "/sbin/sysctl", "-a", NULL };
            run_to_file(path, fb, 10);
        }
    }

    snprintf(path, sizeof(path), "%s/launchctl.txt", stage_dir);
    {
        char *cmd[] = { "/bin/launchctl", "list", NULL };
        run_to_file(path, cmd, 5);
    }

    snprintf(path, sizeof(path), "%s/ps.txt", stage_dir);
    {
        char *cmd[] = { "/bin/ps", "auxww", NULL };
        run_to_file(path, cmd, 5);
    }

    snprintf(path, sizeof(path), "%s/netstat.txt", stage_dir);
    {
        char *cmd[] = { "/usr/sbin/netstat", "-ibn", NULL };
        if (access(cmd[0], X_OK) == 0) run_to_file(path, cmd, 5);
        else {
            char *fb[] = { "/usr/bin/netstat", "-ibn", NULL };
            run_to_file(path, fb, 5);
        }
    }

    snprintf(path, sizeof(path), "%s/ioreg.txt", stage_dir);
    {
        char *cmd[] = { "/usr/sbin/ioreg", "-l", NULL };
        run_to_file(path, cmd, 10);
    }

    // 6. 1-second kdebug trace summary via /usr/bin/latency
    snprintf(path, sizeof(path), "%s/kdebug_summary.txt", stage_dir);
    {
        char *cmd[] = { "/usr/bin/latency", "-m", "-t", "1", NULL };
        run_to_file(path, cmd, 8);
    }

    // 7. Package into .tar.gz using in-tree libarchive + zlib
    char archive_path[PATH_MAX];
    snprintf(archive_path, sizeof(archive_path), "%s/%s.tar.gz", out_dir, base_name);

    struct archive *a = archive_write_new();
    if (!a) {
        fprintf(stderr, "sysdiagnose: archive_write_new failed\n");
        rm_rf(stage_dir);
        return 1;
    }
    archive_write_add_filter_gzip(a);
    archive_write_set_format_pax_restricted(a);

    if (archive_write_open_filename(a, archive_path) != ARCHIVE_OK) {
        fprintf(stderr, "sysdiagnose: archive_write_open_filename(%s): %s\n",
                archive_path, archive_error_string(a));
        archive_write_free(a);
        rm_rf(stage_dir);
        return 1;
    }

    int arc_rc = archive_add_tree(a, stage_dir, base_name);
    archive_write_close(a);
    archive_write_free(a);
    rm_rf(stage_dir);

    if (arc_rc != 0) {
        fprintf(stderr, "sysdiagnose: failed while writing archive\n");
        unlink(archive_path);
        return 1;
    }

    printf("%s\n", archive_path);
    return 0;
}
