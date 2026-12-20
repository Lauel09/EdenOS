/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-P8-FS-1-memfs.c - Minimal in-memory FUSE filesystem built against
 * EdenOS /usr/lib/libfuse.dylib for P8-FS-1 EdenFUSE verification.
 */

#define FUSE_USE_VERSION 26

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#include <fuse.h>

#define MAX_NODES  256
#define MAX_XATTRS 16

struct mem_xattr {
    char   *name;
    char   *val;
    size_t  len;
};

struct mem_node {
    int              used;
    char             path[256];
    mode_t           mode;
    uid_t            uid;
    gid_t            gid;
    ino_t            ino;
    nlink_t          nlink;
    time_t           mtime;
    uint8_t         *data;
    size_t           size;
    size_t           cap;
    struct mem_xattr xattrs[MAX_XATTRS];
};

static struct mem_node g_nodes[MAX_NODES];
static ino_t g_next_ino = 2;

static struct mem_node *find_node(const char *path) {
    for (int i = 0; i < MAX_NODES; i++) {
        if (g_nodes[i].used && strcmp(g_nodes[i].path, path) == 0) {
            return &g_nodes[i];
        }
    }
    return NULL;
}

static struct mem_node *alloc_node(const char *path, mode_t mode) {
    for (int i = 0; i < MAX_NODES; i++) {
        if (!g_nodes[i].used) {
            struct mem_node *n = &g_nodes[i];
            memset(n, 0, sizeof(*n));
            n->used  = 1;
            strlcpy(n->path, path, sizeof(n->path));
            n->mode  = mode;
            n->uid   = getuid();
            n->gid   = getgid();
            n->ino   = (strcmp(path, "/") == 0) ? 1 : g_next_ino++;
            n->nlink = S_ISDIR(mode) ? 2 : 1;
            n->mtime = time(NULL);
            return n;
        }
    }
    return NULL;
}

static void free_node(struct mem_node *n) {
    if (!n || !n->used) return;
    free(n->data);
    for (int i = 0; i < MAX_XATTRS; i++) {
        free(n->xattrs[i].name);
        free(n->xattrs[i].val);
    }
    memset(n, 0, sizeof(*n));
}

static int memfs_getattr(const char *path, struct stat *st) {
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    memset(st, 0, sizeof(*st));
    st->st_ino   = n->ino;
    st->st_mode  = n->mode;
    st->st_nlink = n->nlink;
    st->st_uid   = n->uid;
    st->st_gid   = n->gid;
    st->st_size  = (off_t)n->size;
    st->st_blocks = (blkcnt_t)((n->size + 511) / 512);
    st->st_blksize = 4096;
    st->st_atimespec.tv_sec = n->mtime;
    st->st_mtimespec.tv_sec = n->mtime;
    st->st_ctimespec.tv_sec = n->mtime;
    return 0;
}

static int memfs_readdir(const char *path, void *buf, fuse_fill_dir_t filler,
                         off_t offset, struct fuse_file_info *fi) {
    (void)offset; (void)fi;
    struct mem_node *dir = find_node(path);
    if (!dir) return -ENOENT;
    if (!S_ISDIR(dir->mode)) return -ENOTDIR;

    struct stat st;
    memfs_getattr(path, &st);
    filler(buf, ".", &st, 0);
    filler(buf, "..", &st, 0);

    size_t plen = strlen(path);
    int is_root = (strcmp(path, "/") == 0);

    for (int i = 0; i < MAX_NODES; i++) {
        if (!g_nodes[i].used || strcmp(g_nodes[i].path, "/") == 0) continue;
        const char *p = g_nodes[i].path;
        const char *child = NULL;
        if (is_root) {
            if (p[0] == '/' && strchr(p + 1, '/') == NULL) {
                child = p + 1;
            }
        } else {
            if (strncmp(p, path, plen) == 0 && p[plen] == '/' &&
                strchr(p + plen + 1, '/') == NULL) {
                child = p + plen + 1;
            }
        }
        if (child && child[0] != '\0') {
            struct stat cst;
            memfs_getattr(p, &cst);
            if (filler(buf, child, &cst, 0) != 0) break;
        }
    }
    return 0;
}

static int memfs_create(const char *path, mode_t mode, struct fuse_file_info *fi) {
    if (find_node(path)) return -EEXIST;
    struct mem_node *n = alloc_node(path, S_IFREG | (mode & 07777));
    if (!n) return -ENOSPC;
    fi->fh = n->ino;
    return 0;
}

static int memfs_open(const char *path, struct fuse_file_info *fi) {
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    fi->fh = n->ino;
    return 0;
}

static int memfs_read(const char *path, char *buf, size_t size, off_t offset,
                      struct fuse_file_info *fi) {
    (void)fi;
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    if (offset < 0 || (size_t)offset >= n->size) return 0;
    size_t avail = n->size - (size_t)offset;
    if (size > avail) size = avail;
    memcpy(buf, n->data + offset, size);
    return (int)size;
}

static int memfs_write(const char *path, const char *buf, size_t size, off_t offset,
                       struct fuse_file_info *fi) {
    (void)fi;
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    if (offset < 0) return -EINVAL;
    size_t end = (size_t)offset + size;
    if (end > n->cap) {
        size_t ncap = end < 4096 ? 4096 : (end * 2);
        uint8_t *nd = realloc(n->data, ncap);
        if (!nd) return -ENOMEM;
        if (ncap > n->cap) memset(nd + n->cap, 0, ncap - n->cap);
        n->data = nd;
        n->cap  = ncap;
    }
    memcpy(n->data + offset, buf, size);
    if (end > n->size) n->size = end;
    n->mtime = time(NULL);
    return (int)size;
}

static int memfs_truncate(const char *path, off_t size) {
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    if (size < 0) return -EINVAL;
    if ((size_t)size > n->cap) {
        uint8_t *nd = realloc(n->data, (size_t)size);
        if (!nd) return -ENOMEM;
        memset(nd + n->cap, 0, (size_t)size - n->cap);
        n->data = nd;
        n->cap = (size_t)size;
    }
    if ((size_t)size > n->size) {
        memset(n->data + n->size, 0, (size_t)size - n->size);
    }
    n->size = (size_t)size;
    n->mtime = time(NULL);
    return 0;
}

static int memfs_mkdir(const char *path, mode_t mode) {
    if (find_node(path)) return -EEXIST;
    struct mem_node *n = alloc_node(path, S_IFDIR | (mode & 07777));
    return n ? 0 : -ENOSPC;
}

static int memfs_unlink(const char *path) {
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    if (S_ISDIR(n->mode)) return -EISDIR;
    free_node(n);
    return 0;
}

static int memfs_rmdir(const char *path) {
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    if (!S_ISDIR(n->mode)) return -ENOTDIR;
    free_node(n);
    return 0;
}

static int memfs_rename(const char *from, const char *to) {
    struct mem_node *src = find_node(from);
    if (!src) return -ENOENT;
    struct mem_node *dst = find_node(to);
    if (dst && dst != src) free_node(dst);
    strlcpy(src->path, to, sizeof(src->path));
    src->mtime = time(NULL);
    return 0;
}

static int memfs_chmod(const char *path, mode_t mode) {
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    n->mode = (n->mode & S_IFMT) | (mode & 07777);
    return 0;
}

static int memfs_statfs(const char *path, struct statvfs *st) {
    (void)path;
    memset(st, 0, sizeof(*st));
    st->f_bsize   = 4096;
    st->f_frsize  = 4096;
    st->f_blocks  = 16384;
    st->f_bfree   = 16000;
    st->f_bavail  = 16000;
    st->f_files   = MAX_NODES;
    st->f_ffree   = MAX_NODES - 1;
    st->f_namemax = 255;
    return 0;
}

static int memfs_setxattr(const char *path, const char *name, const char *val,
                          size_t size, int flags) {
    (void)flags;
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    int free_slot = -1;
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (n->xattrs[i].name && strcmp(n->xattrs[i].name, name) == 0) {
            free(n->xattrs[i].val);
            n->xattrs[i].val = malloc(size ? size : 1);
            if (!n->xattrs[i].val) return -ENOMEM;
            if (size) memcpy(n->xattrs[i].val, val, size);
            n->xattrs[i].len = size;
            return 0;
        }
        if (!n->xattrs[i].name && free_slot < 0) free_slot = i;
    }
    if (free_slot < 0) return -ENOSPC;
    n->xattrs[free_slot].name = strdup(name);
    n->xattrs[free_slot].val  = malloc(size ? size : 1);
    if (!n->xattrs[free_slot].name || !n->xattrs[free_slot].val) return -ENOMEM;
    if (size) memcpy(n->xattrs[free_slot].val, val, size);
    n->xattrs[free_slot].len = size;
    return 0;
}

static int memfs_getxattr(const char *path, const char *name, char *val, size_t size) {
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (n->xattrs[i].name && strcmp(n->xattrs[i].name, name) == 0) {
            if (size == 0) return (int)n->xattrs[i].len;
            if (size < n->xattrs[i].len) return -ERANGE;
            if (n->xattrs[i].len) memcpy(val, n->xattrs[i].val, n->xattrs[i].len);
            return (int)n->xattrs[i].len;
        }
    }
    return -ENOATTR;
}

static int memfs_listxattr(const char *path, char *list, size_t size) {
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    size_t total = 0;
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (n->xattrs[i].name) total += strlen(n->xattrs[i].name) + 1;
    }
    if (size == 0) return (int)total;
    if (size < total) return -ERANGE;
    size_t pos = 0;
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (n->xattrs[i].name) {
            size_t l = strlen(n->xattrs[i].name) + 1;
            memcpy(list + pos, n->xattrs[i].name, l);
            pos += l;
        }
    }
    return (int)total;
}

static int memfs_removexattr(const char *path, const char *name) {
    struct mem_node *n = find_node(path);
    if (!n) return -ENOENT;
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (n->xattrs[i].name && strcmp(n->xattrs[i].name, name) == 0) {
            free(n->xattrs[i].name);
            free(n->xattrs[i].val);
            n->xattrs[i].name = NULL;
            n->xattrs[i].val  = NULL;
            n->xattrs[i].len  = 0;
            return 0;
        }
    }
    return -ENOATTR;
}

static int memfs_fsync(const char *path, int datasync, struct fuse_file_info *fi) {
    (void)path; (void)datasync; (void)fi;
    return 0;
}

static const struct fuse_operations memfs_ops = {
    .getattr     = memfs_getattr,
    .readdir     = memfs_readdir,
    .create      = memfs_create,
    .open        = memfs_open,
    .read        = memfs_read,
    .write       = memfs_write,
    .truncate    = memfs_truncate,
    .mkdir       = memfs_mkdir,
    .unlink      = memfs_unlink,
    .rmdir       = memfs_rmdir,
    .rename      = memfs_rename,
    .chmod       = memfs_chmod,
    .statfs      = memfs_statfs,
    .setxattr    = memfs_setxattr,
    .getxattr    = memfs_getxattr,
    .listxattr   = memfs_listxattr,
    .removexattr = memfs_removexattr,
    .fsync       = memfs_fsync,
};

int main(int argc, char **argv) {
    alloc_node("/", S_IFDIR | 0755);
    return fuse_main(argc, argv, &memfs_ops, NULL);
}
