/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef EDEN_REPORTCRASH_FILE_H
#define EDEN_REPORTCRASH_FILE_H

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

/* Open a directory path without following symlinks in any component. */
static inline int rc_open_dir_nofollow(const char *path) {
    if (!path || path[0] != '/') {
        errno = EINVAL;
        return -1;
    }
    int fd = open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    const char *p = path;
    while (*p == '/')
        p++;
    while (*p) {
        const char *slash = strchr(p, '/');
        size_t len = slash ? (size_t)(slash - p) : strlen(p);
        if (len >= NAME_MAX) {
            close(fd);
            errno = ENAMETOOLONG;
            return -1;
        }
        char comp[NAME_MAX + 1];
        memcpy(comp, p, len);
        comp[len] = '\0';
        int next = openat(fd, comp, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (next < 0) {
            int saved = errno;
            close(fd);
            errno = saved;
            return -1;
        }
        close(fd);
        fd = next;
        p += len;
        while (*p == '/')
            p++;
    }
    return fd;
}

/* Resolve the home folder itself, then open the canonical directory without
 * following any further links. */
static inline int rc_open_home_dir(const char *home_dir, char *resolved_out, size_t resolved_size) {
    if (!home_dir || home_dir[0] != '/') {
        errno = EINVAL;
        return -1;
    }
    char resolved[PATH_MAX];
    if (!realpath(home_dir, resolved))
        return -1;
    if (resolved_out && resolved_size > 0 && strlen(resolved) >= resolved_size) {
        errno = ENAMETOOLONG;
        return -1;
    }
    int fd = rc_open_dir_nofollow(resolved);
    if (fd < 0)
        return -1;
    if (resolved_out && resolved_size > 0)
        snprintf(resolved_out, resolved_size, "%s", resolved);
    return fd;
}

/* Open or create one directory below the home folder without following links. */
static inline int rc_open_or_create_user_subdir(int parent_fd, const char *name, mode_t mode,
                                                uid_t uid, gid_t gid) {
    bool created = false;
    int fd = openat(parent_fd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) {
        if (errno != ENOENT)
            return -1;
        if (mkdirat(parent_fd, name, mode) == 0)
            created = true;
        else if (errno != EEXIST)
            return -1;
        fd = openat(parent_fd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0)
            return -1;
    }
    if (created) {
        (void)fchmod(fd, mode);
        if (geteuid() == 0)
            (void)fchown(fd, uid, gid);
    }
    return fd;
}

/* Open (creating as needed) ~<user>/Library/Logs/DiagnosticReports without
 * following links below the resolved home folder. */
static inline int rc_open_user_report_dir(const char *home_dir, uid_t uid, gid_t gid, mode_t mode,
                                          char *resolved_out, size_t resolved_size) {
    char home_resolved[PATH_MAX];
    int fd = rc_open_home_dir(home_dir, home_resolved, sizeof(home_resolved));
    if (fd < 0)
        return -1;
    static const char *const components[] = {"Library", "Logs", "DiagnosticReports"};
    for (size_t i = 0; i < sizeof(components) / sizeof(components[0]); i++) {
        int next = rc_open_or_create_user_subdir(fd, components[i], mode, uid, gid);
        int saved = errno;
        close(fd);
        if (next < 0) {
            errno = saved;
            return -1;
        }
        fd = next;
    }
    if (resolved_out && resolved_size > 0) {
        int n = snprintf(resolved_out, resolved_size, "%s/Library/Logs/DiagnosticReports",
                         home_resolved);
        if (n < 0 || (size_t)n >= resolved_size) {
            close(fd);
            errno = ENAMETOOLONG;
            return -1;
        }
    }
    return fd;
}

/* Create a unique, exclusive temporary report file inside an open directory. */
static inline int rc_open_temp_nofollow(int dirfd, const char *tag, char *name_out,
                                        size_t name_size) {
    if (dirfd < 0 || !tag || !name_out || name_size == 0) {
        errno = EINVAL;
        return -1;
    }
    for (int attempt = 0; attempt < 64; attempt++) {
        uint32_t rnd = arc4random();
        int n = snprintf(name_out, name_size, ".%s-%08x.tmp", tag, rnd);
        if (n <= 0 || (size_t)n >= name_size) {
            errno = ENAMETOOLONG;
            return -1;
        }
        int fd =
            openat(dirfd, name_out, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd >= 0)
            return fd;
        if (errno != EEXIST)
            return -1;
    }
    errno = EEXIST;
    return -1;
}

/* Apply final report mode/owner by file descriptor, never by path. */
static inline int rc_finalize_report_fd(int fd, bool chown_user, uid_t uid, gid_t gid) {
    if (fd < 0) {
        errno = EBADF;
        return -1;
    }
    if (chown_user && fchown(fd, uid, gid) != 0)
        return -1;
    return fchmod(fd, 0644);
}

/* Atomically move the verified temp file to its final name. */
static inline int rc_commit_report_at(int dirfd, const char *tmp_name, const char *final_name) {
    if (dirfd < 0 || !tmp_name || !final_name) {
        errno = EINVAL;
        return -1;
    }
    return renameat(dirfd, tmp_name, dirfd, final_name);
}

/* Remove old reports through the open directory descriptor, never by path. */
struct rc_ips_entry {
    char name[NAME_MAX + 1];
    time_t mtime;
};

static inline int rc_cmp_ips_newest_first(const void *a, const void *b) {
    const struct rc_ips_entry *fa = (const struct rc_ips_entry *)a;
    const struct rc_ips_entry *fb = (const struct rc_ips_entry *)b;
    if (fb->mtime > fa->mtime)
        return 1;
    if (fb->mtime < fa->mtime)
        return -1;
    return strcmp(fb->name, fa->name);
}

static inline void rc_enforce_retention_cap_fd(int dirfd, const char *safe_proc, size_t cap) {
    if (dirfd < 0 || !safe_proc)
        return;
    int dupfd = fcntl(dirfd, F_DUPFD_CLOEXEC, 0);
    if (dupfd < 0)
        return;
    DIR *d = fdopendir(dupfd);
    if (!d) {
        close(dupfd);
        return;
    }

    char prefix[80];
    snprintf(prefix, sizeof(prefix), "%s-", safe_proc);
    size_t plen = strlen(prefix);

    struct rc_ips_entry *list = NULL;
    size_t count = 0, alloc = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        const char *name = de->d_name;
        size_t nlen = strlen(name);
        if (nlen <= plen + 4 || nlen > NAME_MAX)
            continue;
        if (strncmp(name, prefix, plen) != 0)
            continue;
        if (strcmp(name + nlen - 4, ".ips") != 0)
            continue;
        struct stat st;
        if (fstatat(dirfd, name, &st, AT_SYMLINK_NOFOLLOW) != 0)
            continue;
        if (!S_ISREG(st.st_mode))
            continue;
        if (count >= alloc) {
            size_t nalloc = alloc ? alloc * 2 : 32;
            struct rc_ips_entry *nl = realloc(list, nalloc * sizeof(*nl));
            if (!nl)
                break;
            list = nl;
            alloc = nalloc;
        }
        snprintf(list[count].name, sizeof(list[count].name), "%s", name);
        list[count].mtime = st.st_mtime;
        count++;
    }
    closedir(d);

    if (count > cap) {
        qsort(list, count, sizeof(*list), rc_cmp_ips_newest_first);
        for (size_t i = cap; i < count; i++)
            (void)unlinkat(dirfd, list[i].name, 0);
    }
    free(list);
}

#endif /* EDEN_REPORTCRASH_FILE_H */
