/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef EDEN_REPORTCRASH_FILE_H
#define EDEN_REPORTCRASH_FILE_H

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

#endif /* EDEN_REPORTCRASH_FILE_H */
