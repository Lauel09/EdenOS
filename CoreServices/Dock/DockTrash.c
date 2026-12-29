/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockTrash.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

bool dock_trash_dir_path(char *out, size_t out_sz) {
    if (!out || out_sz == 0)
        return false;
    const char *home = getenv("HOME");
    if (!home || !home[0])
        home = "/var/root";
    int n = snprintf(out, out_sz, "%s/.Trash", home);
    if (n <= 0 || (size_t)n >= out_sz)
        return false;
    (void)mkdir(out, 0700);
    return true;
}

int dock_trash_count_items(const char *trash_dir) {
    if (!trash_dir || !trash_dir[0])
        return 0;
    DIR *dir = opendir(trash_dir);
    if (!dir)
        return 0;
    int count = 0;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0 ||
            strcmp(de->d_name, ".DS_Store") == 0)
            continue;
        count++;
    }
    closedir(dir);
    return count;
}

static bool dock_copy_regular_file(const char *src, const char *dst, mode_t mode) {
    int in_fd = open(src, O_RDONLY | O_CLOEXEC);
    if (in_fd < 0)
        return false;
    int out_fd = open(dst, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode & 0777);
    if (out_fd < 0) {
        close(in_fd);
        return false;
    }
    char buf[16384];
    bool ok = true;
    for (;;) {
        ssize_t r = read(in_fd, buf, sizeof(buf));
        if (r < 0) {
            if (errno == EINTR)
                continue;
            ok = false;
            break;
        }
        if (r == 0)
            break;
        ssize_t off = 0;
        while (off < r) {
            ssize_t w = write(out_fd, buf + off, (size_t)(r - off));
            if (w < 0) {
                if (errno == EINTR)
                    continue;
                ok = false;
                break;
            }
            off += w;
        }
        if (!ok)
            break;
    }
    if (close(out_fd) != 0)
        ok = false;
    close(in_fd);
    if (!ok)
        (void)unlink(dst);
    return ok;
}

static bool dock_remove_tree(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0)
        return (errno == ENOENT);
    if (!S_ISDIR(st.st_mode))
        return (unlink(path) == 0);
    DIR *dir = opendir(path);
    if (!dir)
        return false;
    bool ok = true;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        char child[PATH_MAX];
        int n = snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
        if (n <= 0 || (size_t)n >= sizeof(child)) {
            ok = false;
            continue;
        }
        if (!dock_remove_tree(child))
            ok = false;
    }
    closedir(dir);
    if (rmdir(path) != 0)
        ok = false;
    return ok;
}

static bool dock_copy_tree(const char *src, const char *dst) {
    struct stat st;
    if (lstat(src, &st) != 0)
        return false;
    if (S_ISLNK(st.st_mode)) {
        char target[PATH_MAX];
        ssize_t len = readlink(src, target, sizeof(target) - 1);
        if (len < 0)
            return false;
        target[len] = '\0';
        return (symlink(target, dst) == 0);
    }
    if (S_ISREG(st.st_mode))
        return dock_copy_regular_file(src, dst, st.st_mode);
    if (!S_ISDIR(st.st_mode))
        return false;
    if (mkdir(dst, st.st_mode & 0777) != 0)
        return false;
    DIR *dir = opendir(src);
    if (!dir)
        return false;
    bool ok = true;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        char sc[PATH_MAX], dc[PATH_MAX];
        int n1 = snprintf(sc, sizeof(sc), "%s/%s", src, de->d_name);
        int n2 = snprintf(dc, sizeof(dc), "%s/%s", dst, de->d_name);
        if (n1 <= 0 || (size_t)n1 >= sizeof(sc) || n2 <= 0 || (size_t)n2 >= sizeof(dc)) {
            ok = false;
            break;
        }
        if (!dock_copy_tree(sc, dc)) {
            ok = false;
            break;
        }
    }
    closedir(dir);
    return ok;
}

static bool dock_make_unique_dest(const char *dst_dir, const char *base_name, char *out,
                                  size_t out_sz) {
    int n = snprintf(out, out_sz, "%s/%s", dst_dir, base_name);
    if (n <= 0 || (size_t)n >= out_sz)
        return false;
    struct stat st;
    if (lstat(out, &st) != 0 && errno == ENOENT)
        return true;

    const char *dot = strrchr(base_name, '.');
    size_t stem_len = (dot && dot != base_name) ? (size_t)(dot - base_name) : strlen(base_name);
    const char *ext = (dot && dot != base_name) ? dot : "";

    for (int k = 2; k <= 9999; k++) {
        n = snprintf(out, out_sz, "%s/%.*s %d%s", dst_dir, (int)stem_len, base_name, k, ext);
        if (n <= 0 || (size_t)n >= out_sz)
            return false;
        if (lstat(out, &st) != 0 && errno == ENOENT)
            return true;
    }
    return false;
}

bool dock_move_item_to_dir(const char *src_path, const char *dst_dir, char *out_dest,
                           size_t out_dest_sz) {
    if (out_dest && out_dest_sz > 0)
        out_dest[0] = '\0';
    if (!src_path || !src_path[0] || !dst_dir || !dst_dir[0])
        return false;
    if (strcmp(src_path, "/") == 0)
        return false;

    char clean_src[PATH_MAX];
    strncpy(clean_src, src_path, sizeof(clean_src) - 1);
    clean_src[sizeof(clean_src) - 1] = '\0';
    size_t slen = strlen(clean_src);
    while (slen > 1 && clean_src[slen - 1] == '/')
        clean_src[--slen] = '\0';

    struct stat src_st;
    if (lstat(clean_src, &src_st) != 0)
        return false;

    /* Ensure dst_dir exists and is a directory. */
    (void)mkdir(dst_dir, 0700);
    struct stat dst_st;
    if (stat(dst_dir, &dst_st) != 0 || !S_ISDIR(dst_st.st_mode))
        return false;

    /* Refuse moving a directory into itself or into a descendant. */
    char rsrc[PATH_MAX], rdst[PATH_MAX];
    if (realpath(clean_src, rsrc) && realpath(dst_dir, rdst)) {
        size_t rslen = strlen(rsrc);
        if (strcmp(rsrc, rdst) == 0 ||
            (strncmp(rdst, rsrc, rslen) == 0 && rdst[rslen] == '/')) {
            return false;
        }
    }

    const char *slash = strrchr(clean_src, '/');
    const char *base = slash ? (slash + 1) : clean_src;
    if (!base[0] || strcmp(base, ".") == 0 || strcmp(base, "..") == 0)
        return false;

    char dest[PATH_MAX];
    if (!dock_make_unique_dest(dst_dir, base, dest, sizeof(dest)))
        return false;

    if (rename(clean_src, dest) == 0) {
        if (out_dest && out_dest_sz > 0) {
            strncpy(out_dest, dest, out_dest_sz - 1);
            out_dest[out_dest_sz - 1] = '\0';
        }
        return true;
    }

    if (errno == EXDEV) {
        if (!dock_copy_tree(clean_src, dest)) {
            (void)dock_remove_tree(dest);
            return false;
        }
        if (!dock_remove_tree(clean_src)) {
            /* Keep destination copy safe; report failure only if source still intact. */
            return false;
        }
        if (out_dest && out_dest_sz > 0) {
            strncpy(out_dest, dest, out_dest_sz - 1);
            out_dest[out_dest_sz - 1] = '\0';
        }
        return true;
    }
    return false;
}

bool dock_trash_move_item(const char *src_path, const char *trash_dir, char *out_dest,
                          size_t out_dest_sz) {
    if (!src_path || !src_path[0] || !trash_dir || !trash_dir[0])
        return false;
    const char *home = getenv("HOME");
    if (home && home[0] && strcmp(src_path, home) == 0)
        return false;
    return dock_move_item_to_dir(src_path, trash_dir, out_dest, out_dest_sz);
}

bool dock_trash_empty_dir(const char *trash_dir) {
    if (!trash_dir || !trash_dir[0] || strcmp(trash_dir, "/") == 0)
        return false;
    DIR *dir = opendir(trash_dir);
    if (!dir)
        return false;
    bool ok = true;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        char child[PATH_MAX];
        int n = snprintf(child, sizeof(child), "%s/%s", trash_dir, de->d_name);
        if (n <= 0 || (size_t)n >= sizeof(child)) {
            ok = false;
            continue;
        }
        if (!dock_remove_tree(child))
            ok = false;
    }
    closedir(dir);
    return ok;
}

bool dock_trash_path_is_app_bundle(const char *path) {
    if (!path || !path[0])
        return false;
    size_t len = strlen(path);
    while (len > 1 && path[len - 1] == '/')
        len--;
    if (len <= 4 || strncasecmp(path + len - 4, ".app", 4) != 0)
        return false;
    struct stat st;
    return (stat(path, &st) == 0 && S_ISDIR(st.st_mode));
}
