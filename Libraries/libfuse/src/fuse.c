/*
 * SPDX-License-Identifier: ISC
 *
 * Copyright (c) 2013 Sylvestre Gallon <ccna.syl@gmail.com>
 * High-level FUSE 7.x event loop and path/inode table ported from
 * OpenBSD lib/libfuse/fuse.c & fuse_ops.c (ISC) for EdenOS EdenFUSE.
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 */

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <fuse/fuse.h>
#include <fuse/fuse_lowlevel.h>

#define FUSE_NODE_BUCKETS 256u

struct fuse_vnode {
    uint64_t           nodeid;
    uint64_t           parent_id;
    char              *name;
    uint64_t           nlookup;
    struct fuse_vnode *hash_next;
};

struct fuse {
    struct fuse_chan      *ch;
    struct fuse_operations op;
    void                  *user_data;
    volatile int           exited;
    int                    inited;
    uint64_t               next_ino;
    struct fuse_vnode     *nodes[FUSE_NODE_BUCKETS];
};

static _Thread_local struct fuse_context tls_ctx;
static struct fuse *volatile g_sig_fuse = NULL;

struct fuse_context *
fuse_get_context(void)
{
    return &tls_ctx;
}

static inline uint32_t
node_bucket(uint64_t id)
{
    return (uint32_t)((id ^ (id >> 16)) % FUSE_NODE_BUCKETS);
}

static struct fuse_vnode *
node_find(struct fuse *f, uint64_t id)
{
    for (struct fuse_vnode *vn = f->nodes[node_bucket(id)]; vn; vn = vn->hash_next) {
        if (vn->nodeid == id) return vn;
    }
    return NULL;
}

static struct fuse_vnode *
node_find_child(struct fuse *f, uint64_t parent_id, const char *name)
{
    for (uint32_t i = 0; i < FUSE_NODE_BUCKETS; i++) {
        for (struct fuse_vnode *vn = f->nodes[i]; vn; vn = vn->hash_next) {
            if (vn->parent_id == parent_id && vn->name && strcmp(vn->name, name) == 0) {
                return vn;
            }
        }
    }
    return NULL;
}

static struct fuse_vnode *
node_get_or_add(struct fuse *f, uint64_t parent_id, const char *name)
{
    struct fuse_vnode *vn = node_find_child(f, parent_id, name);
    if (vn) {
        vn->nlookup++;
        return vn;
    }
    vn = calloc(1, sizeof(*vn));
    if (!vn) return NULL;
    vn->nodeid = f->next_ino++;
    vn->parent_id = parent_id;
    vn->name = strdup(name);
    vn->nlookup = 1;
    uint32_t b = node_bucket(vn->nodeid);
    vn->hash_next = f->nodes[b];
    f->nodes[b] = vn;
    return vn;
}

static void
node_remove(struct fuse *f, uint64_t id)
{
    if (id == FUSE_ROOT_ID) return;
    uint32_t b = node_bucket(id);
    struct fuse_vnode **pp = &f->nodes[b];
    while (*pp) {
        if ((*pp)->nodeid == id) {
            struct fuse_vnode *victim = *pp;
            *pp = victim->hash_next;
            free(victim->name);
            free(victim);
            return;
        }
        pp = &(*pp)->hash_next;
    }
}

static int
node_build_path(struct fuse *f, uint64_t id, char *out, size_t outsz)
{
    if (id == FUSE_ROOT_ID) {
        strlcpy(out, "/", outsz);
        return 0;
    }
    const char *parts[128];
    int depth = 0;
    uint64_t cur = id;
    while (cur != FUSE_ROOT_ID && depth < 128) {
        struct fuse_vnode *vn = node_find(f, cur);
        if (!vn || !vn->name) return -ENOENT;
        parts[depth++] = vn->name;
        cur = vn->parent_id;
    }
    if (cur != FUSE_ROOT_ID) return -ENAMETOOLONG;

    size_t pos = 0;
    out[0] = '\0';
    for (int i = depth - 1; i >= 0; i--) {
        size_t nlen = strlen(parts[i]);
        if (pos + 1 + nlen + 1 > outsz) return -ENAMETOOLONG;
        out[pos++] = '/';
        memcpy(out + pos, parts[i], nlen);
        pos += nlen;
        out[pos] = '\0';
    }
    return 0;
}

static int
join_path(struct fuse *f, uint64_t parent_id, const char *name, char *out, size_t outsz)
{
    char ppath[PATH_MAX];
    int err = node_build_path(f, parent_id, ppath, sizeof(ppath));
    if (err != 0) return err;
    if (strcmp(ppath, "/") == 0) {
        int n = snprintf(out, outsz, "/%s", name);
        return (n < 0 || (size_t)n >= outsz) ? -ENAMETOOLONG : 0;
    }
    int n = snprintf(out, outsz, "%s/%s", ppath, name);
    return (n < 0 || (size_t)n >= outsz) ? -ENAMETOOLONG : 0;
}

/* =========================================================================
 * Directory Filler Context
 * ========================================================================= */

struct readdir_ctx {
    struct fuse *f;
    fuse_req_t   req;
    uint64_t     dir_id;
    char        *buf;
    size_t       cap;
    size_t       used;
    off_t        skip_off;
    off_t        cur_idx;
    int          plus;
};

static int
hl_fill_dir(void *vctx, const char *name, const struct stat *stbuf, off_t off)
{
    struct readdir_ctx *rc = (struct readdir_ctx *)vctx;
    rc->cur_idx++;
    off_t next_off = off ? off : rc->cur_idx;

    if (rc->skip_off > 0 && next_off <= rc->skip_off) {
        return 0;
    }

    struct stat st;
    if (stbuf) {
        st = *stbuf;
    } else {
        memset(&st, 0, sizeof(st));
        st.st_mode = S_IFREG | 0644;
    }

    size_t added = 0;
    if (rc->plus) {
        struct fuse_entry_param e;
        memset(&e, 0, sizeof(e));
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
            e.ino = (strcmp(name, ".") == 0) ? rc->dir_id : FUSE_ROOT_ID;
            st.st_mode = S_IFDIR | 0755;
        } else {
            struct fuse_vnode *vn = node_get_or_add(rc->f, rc->dir_id, name);
            e.ino = vn ? vn->nodeid : (uint64_t)rc->cur_idx;
            if (!stbuf && rc->f->op.getattr) {
                char full[PATH_MAX];
                if (join_path(rc->f, rc->dir_id, name, full, sizeof(full)) == 0) {
                    (void)rc->f->op.getattr(full, &st);
                }
            }
        }
        if (st.st_ino == 0) st.st_ino = e.ino;
        e.attr = st;
        e.attr_timeout = 1.0;
        e.entry_timeout = 1.0;
        added = fuse_add_direntry_plus(rc->req, rc->buf + rc->used,
                                       rc->cap - rc->used, name, &e, next_off);
    } else {
        if (st.st_ino == 0) st.st_ino = (ino_t)next_off;
        added = fuse_add_direntry(rc->req, rc->buf + rc->used,
                                  rc->cap - rc->used, name, &st, next_off);
    }

    if (rc->used + added > rc->cap) {
        return 1; /* Buffer full */
    }
    rc->used += added;
    return 0;
}

/* =========================================================================
 * Request Dispatch
 * ========================================================================= */

static void
dispatch_request(struct fuse *f, const uint8_t *buf, size_t len)
{
    if (len < sizeof(struct fuse_in_header)) return;
    const struct fuse_in_header *ih = (const struct fuse_in_header *)buf;
    const uint8_t *in = buf + sizeof(*ih);
    size_t in_len = (ih->len > sizeof(*ih)) ? (ih->len - sizeof(*ih)) : 0;

    struct fuse_req req_obj;
    req_obj.ch     = f->ch;
    req_obj.unique = ih->unique;
    req_obj.nodeid = ih->nodeid;
    req_obj.opcode = ih->opcode;
    req_obj.uid    = ih->uid;
    req_obj.gid    = ih->gid;
    req_obj.pid    = (pid_t)ih->pid;
    fuse_req_t req = &req_obj;

    tls_ctx.fuse         = f;
    tls_ctx.uid          = ih->uid;
    tls_ctx.gid          = ih->gid;
    tls_ctx.pid          = (pid_t)ih->pid;
    tls_ctx.private_data = f->user_data;

    char path[PATH_MAX];

    switch (ih->opcode) {
    case FUSE_INIT: {
        const struct fuse_init_in *ii = (const struct fuse_init_in *)in;
        struct fuse_conn_info conn;
        memset(&conn, 0, sizeof(conn));
        conn.proto_major   = ii->major;
        conn.proto_minor   = ii->minor;
        conn.max_readahead = ii->max_readahead;
        conn.max_write     = 65536;
        conn.capable       = ii->flags;
        conn.want          = ii->flags & (FUSE_ATOMIC_O_TRUNC | FUSE_DO_READDIRPLUS | FUSE_BIG_WRITES);
        if (f->op.init) {
            f->user_data = f->op.init(&conn);
            tls_ctx.private_data = f->user_data;
        }
        f->inited = 1;

        struct fuse_init_out io;
        memset(&io, 0, sizeof(io));
        io.major         = FUSE_KERNEL_VERSION;
        io.minor         = FUSE_KERNEL_MINOR_VERSION;
        io.max_readahead = conn.max_readahead;
        io.flags         = conn.want;
        io.max_write     = conn.max_write ? conn.max_write : 65536;
        fuse_reply_buf(req, (const char *)&io, sizeof(io));
        break;
    }

    case FUSE_DESTROY: {
        if (f->op.destroy) {
            f->op.destroy(f->user_data);
        }
        fuse_reply_err(req, 0);
        f->exited = 1;
        break;
    }

    case FUSE_FORGET: {
        const struct fuse_forget_in *fi = (const struct fuse_forget_in *)in;
        struct fuse_vnode *vn = node_find(f, ih->nodeid);
        if (vn && ih->nodeid != FUSE_ROOT_ID) {
            if (vn->nlookup <= fi->nlookup) {
                node_remove(f, ih->nodeid);
            } else {
                vn->nlookup -= fi->nlookup;
            }
        }
        fuse_reply_none(req);
        break;
    }

    case FUSE_LOOKUP: {
        if (!f->op.getattr) { fuse_reply_err(req, ENOSYS); break; }
        const char *name = (const char *)in;
        int err = join_path(f, ih->nodeid, name, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }

        struct stat st;
        memset(&st, 0, sizeof(st));
        err = f->op.getattr(path, &st);
        if (err != 0) { fuse_reply_err(req, -err); break; }

        struct fuse_vnode *vn = node_get_or_add(f, ih->nodeid, name);
        if (!vn) { fuse_reply_err(req, ENOMEM); break; }
        if (st.st_ino == 0) st.st_ino = vn->nodeid;

        struct fuse_entry_param e;
        memset(&e, 0, sizeof(e));
        e.ino = vn->nodeid;
        e.attr = st;
        e.attr_timeout = 1.0;
        e.entry_timeout = 1.0;
        fuse_reply_entry(req, &e);
        break;
    }

    case FUSE_GETATTR: {
        if (!f->op.getattr) { fuse_reply_err(req, ENOSYS); break; }
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        struct stat st;
        memset(&st, 0, sizeof(st));
        err = f->op.getattr(path, &st);
        if (err != 0) { fuse_reply_err(req, -err); break; }
        if (st.st_ino == 0) st.st_ino = ih->nodeid;
        fuse_reply_attr(req, &st, 1.0);
        break;
    }

    case FUSE_SETATTR: {
        const struct fuse_setattr_in *si = (const struct fuse_setattr_in *)in;
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }

        if ((si->valid & FATTR_MODE) && f->op.chmod) {
            err = f->op.chmod(path, (mode_t)(si->mode & 07777));
            if (err != 0) { fuse_reply_err(req, -err); break; }
        }
        if ((si->valid & (FATTR_UID | FATTR_GID)) && f->op.chown) {
            uid_t u = (si->valid & FATTR_UID) ? si->uid : (uid_t)-1;
            gid_t g = (si->valid & FATTR_GID) ? si->gid : (gid_t)-1;
            err = f->op.chown(path, u, g);
            if (err != 0) { fuse_reply_err(req, -err); break; }
        }
        if ((si->valid & FATTR_SIZE) && f->op.truncate) {
            err = f->op.truncate(path, (off_t)si->size);
            if (err != 0) { fuse_reply_err(req, -err); break; }
        }
        if ((si->valid & (FATTR_ATIME | FATTR_MTIME)) && f->op.utimens) {
            struct timespec tv[2];
            tv[0].tv_sec = (time_t)si->atime; tv[0].tv_nsec = (long)si->atimensec;
            tv[1].tv_sec = (time_t)si->mtime; tv[1].tv_nsec = (long)si->mtimensec;
            err = f->op.utimens(path, tv);
            if (err != 0) { fuse_reply_err(req, -err); break; }
        }

        struct stat st;
        memset(&st, 0, sizeof(st));
        if (f->op.getattr) {
            err = f->op.getattr(path, &st);
            if (err != 0) { fuse_reply_err(req, -err); break; }
        }
        if (st.st_ino == 0) st.st_ino = ih->nodeid;
        fuse_reply_attr(req, &st, 1.0);
        break;
    }

    case FUSE_OPEN: {
        const struct fuse_open_in *oi = (const struct fuse_open_in *)in;
        struct fuse_file_info fi;
        memset(&fi, 0, sizeof(fi));
        fi.flags = (int)oi->flags;
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        if (f->op.open) {
            err = f->op.open(path, &fi);
            if (err != 0) { fuse_reply_err(req, -err); break; }
        }
        fuse_reply_open(req, &fi);
        break;
    }

    case FUSE_CREATE: {
        const struct fuse_create_in *ci = (const struct fuse_create_in *)in;
        const char *name = (const char *)(in + sizeof(*ci));
        int err = join_path(f, ih->nodeid, name, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }

        struct fuse_file_info fi;
        memset(&fi, 0, sizeof(fi));
        fi.flags = (int)ci->flags;

        if (f->op.create) {
            err = f->op.create(path, (mode_t)ci->mode, &fi);
        } else if (f->op.mknod) {
            err = f->op.mknod(path, (mode_t)(S_IFREG | (ci->mode & 07777)), 0);
            if (err == 0 && f->op.open) {
                err = f->op.open(path, &fi);
            }
        } else {
            err = -ENOSYS;
        }
        if (err != 0) { fuse_reply_err(req, -err); break; }

        struct stat st;
        memset(&st, 0, sizeof(st));
        if (f->op.getattr) (void)f->op.getattr(path, &st);
        struct fuse_vnode *vn = node_get_or_add(f, ih->nodeid, name);
        if (!vn) { fuse_reply_err(req, ENOMEM); break; }
        if (st.st_ino == 0) st.st_ino = vn->nodeid;
        if ((st.st_mode & S_IFMT) == 0) st.st_mode = S_IFREG | (ci->mode & 07777);

        struct fuse_entry_param e;
        memset(&e, 0, sizeof(e));
        e.ino = vn->nodeid;
        e.attr = st;
        e.attr_timeout = 1.0;
        e.entry_timeout = 1.0;
        fuse_reply_create(req, &e, &fi);
        break;
    }

    case FUSE_READ: {
        if (!f->op.read) { fuse_reply_err(req, ENOSYS); break; }
        const struct fuse_read_in *ri = (const struct fuse_read_in *)in;
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }

        char *rbuf = malloc(ri->size ? ri->size : 1);
        if (!rbuf) { fuse_reply_err(req, ENOMEM); break; }
        struct fuse_file_info fi;
        memset(&fi, 0, sizeof(fi));
        fi.fh = ri->fh;
        int n = f->op.read(path, rbuf, ri->size, (off_t)ri->offset, &fi);
        if (n < 0) {
            fuse_reply_err(req, -n);
        } else {
            fuse_reply_buf(req, rbuf, (size_t)n);
        }
        free(rbuf);
        break;
    }

    case FUSE_WRITE: {
        if (!f->op.write) { fuse_reply_err(req, ENOSYS); break; }
        const struct fuse_write_in *wi = (const struct fuse_write_in *)in;
        const char *wdata = (const char *)(in + sizeof(*wi));
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }

        struct fuse_file_info fi;
        memset(&fi, 0, sizeof(fi));
        fi.fh = wi->fh;
        int n = f->op.write(path, wdata, wi->size, (off_t)wi->offset, &fi);
        if (n < 0) {
            fuse_reply_err(req, -n);
        } else {
            fuse_reply_write(req, (size_t)n);
        }
        break;
    }

    case FUSE_RELEASE: {
        const struct fuse_release_in *ri = (const struct fuse_release_in *)in;
        if (f->op.release && node_build_path(f, ih->nodeid, path, sizeof(path)) == 0) {
            struct fuse_file_info fi;
            memset(&fi, 0, sizeof(fi));
            fi.fh = ri->fh;
            fi.flags = (int)ri->flags;
            (void)f->op.release(path, &fi);
        }
        fuse_reply_err(req, 0);
        break;
    }

    case FUSE_OPENDIR: {
        const struct fuse_open_in *oi = (const struct fuse_open_in *)in;
        struct fuse_file_info fi;
        memset(&fi, 0, sizeof(fi));
        fi.flags = (int)oi->flags;
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        if (f->op.opendir) {
            err = f->op.opendir(path, &fi);
            if (err != 0) { fuse_reply_err(req, -err); break; }
        }
        fuse_reply_open(req, &fi);
        break;
    }

    case FUSE_READDIR:
    case FUSE_READDIRPLUS: {
        if (!f->op.readdir) { fuse_reply_err(req, ENOSYS); break; }
        const struct fuse_read_in *ri = (const struct fuse_read_in *)in;
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }

        char *dbuf = malloc(ri->size ? ri->size : 1);
        if (!dbuf) { fuse_reply_err(req, ENOMEM); break; }

        struct fuse_file_info fi;
        memset(&fi, 0, sizeof(fi));
        fi.fh = ri->fh;

        struct readdir_ctx rctx;
        memset(&rctx, 0, sizeof(rctx));
        rctx.f        = f;
        rctx.req      = req;
        rctx.dir_id   = ih->nodeid;
        rctx.buf      = dbuf;
        rctx.cap      = ri->size;
        rctx.skip_off = (off_t)ri->offset;
        rctx.plus     = (ih->opcode == FUSE_READDIRPLUS) ? 1 : 0;

        err = f->op.readdir(path, &rctx, hl_fill_dir, (off_t)ri->offset, &fi);
        if (err != 0) {
            fuse_reply_err(req, -err);
        } else {
            fuse_reply_buf(req, dbuf, rctx.used);
        }
        free(dbuf);
        break;
    }

    case FUSE_RELEASEDIR: {
        const struct fuse_release_in *ri = (const struct fuse_release_in *)in;
        if (f->op.releasedir && node_build_path(f, ih->nodeid, path, sizeof(path)) == 0) {
            struct fuse_file_info fi;
            memset(&fi, 0, sizeof(fi));
            fi.fh = ri->fh;
            (void)f->op.releasedir(path, &fi);
        }
        fuse_reply_err(req, 0);
        break;
    }

    case FUSE_MKDIR: {
        if (!f->op.mkdir) { fuse_reply_err(req, ENOSYS); break; }
        const struct fuse_mkdir_in *mi = (const struct fuse_mkdir_in *)in;
        const char *name = (const char *)(in + sizeof(*mi));
        int err = join_path(f, ih->nodeid, name, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        err = f->op.mkdir(path, (mode_t)mi->mode);
        if (err != 0) { fuse_reply_err(req, -err); break; }

        struct stat st;
        memset(&st, 0, sizeof(st));
        if (f->op.getattr) (void)f->op.getattr(path, &st);
        struct fuse_vnode *vn = node_get_or_add(f, ih->nodeid, name);
        if (!vn) { fuse_reply_err(req, ENOMEM); break; }
        if (st.st_ino == 0) st.st_ino = vn->nodeid;
        if ((st.st_mode & S_IFMT) == 0) st.st_mode = S_IFDIR | (mi->mode & 07777);

        struct fuse_entry_param e;
        memset(&e, 0, sizeof(e));
        e.ino = vn->nodeid;
        e.attr = st;
        e.attr_timeout = 1.0;
        e.entry_timeout = 1.0;
        fuse_reply_entry(req, &e);
        break;
    }

    case FUSE_UNLINK: {
        if (!f->op.unlink) { fuse_reply_err(req, ENOSYS); break; }
        const char *name = (const char *)in;
        int err = join_path(f, ih->nodeid, name, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        err = f->op.unlink(path);
        if (err == 0) {
            struct fuse_vnode *vn = node_find_child(f, ih->nodeid, name);
            if (vn) node_remove(f, vn->nodeid);
        }
        fuse_reply_err(req, err ? -err : 0);
        break;
    }

    case FUSE_RMDIR: {
        if (!f->op.rmdir) { fuse_reply_err(req, ENOSYS); break; }
        const char *name = (const char *)in;
        int err = join_path(f, ih->nodeid, name, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        err = f->op.rmdir(path);
        if (err == 0) {
            struct fuse_vnode *vn = node_find_child(f, ih->nodeid, name);
            if (vn) node_remove(f, vn->nodeid);
        }
        fuse_reply_err(req, err ? -err : 0);
        break;
    }

    case FUSE_RENAME:
    case FUSE_RENAME2: {
        if (!f->op.rename) { fuse_reply_err(req, ENOSYS); break; }
        uint64_t newdir = 0;
        const char *oldname = NULL;
        if (ih->opcode == FUSE_RENAME2) {
            const struct fuse_rename2_in *r2 = (const struct fuse_rename2_in *)in;
            newdir = r2->newdir;
            oldname = (const char *)(in + sizeof(*r2));
        } else {
            const struct fuse_rename_in *r1 = (const struct fuse_rename_in *)in;
            newdir = r1->newdir;
            oldname = (const char *)(in + sizeof(*r1));
        }
        const char *newname = oldname + strlen(oldname) + 1;
        char oldpath[PATH_MAX], newpath[PATH_MAX];
        int err = join_path(f, ih->nodeid, oldname, oldpath, sizeof(oldpath));
        if (err == 0) err = join_path(f, newdir, newname, newpath, sizeof(newpath));
        if (err != 0) { fuse_reply_err(req, -err); break; }

        err = f->op.rename(oldpath, newpath);
        if (err == 0) {
            struct fuse_vnode *dst = node_find_child(f, newdir, newname);
            if (dst) node_remove(f, dst->nodeid);
            struct fuse_vnode *src = node_find_child(f, ih->nodeid, oldname);
            if (src) {
                src->parent_id = newdir;
                free(src->name);
                src->name = strdup(newname);
            }
        }
        fuse_reply_err(req, err ? -err : 0);
        break;
    }

    case FUSE_SYMLINK: {
        if (!f->op.symlink) { fuse_reply_err(req, ENOSYS); break; }
        const char *name = (const char *)in;
        const char *target = name + strlen(name) + 1;
        int err = join_path(f, ih->nodeid, name, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        err = f->op.symlink(target, path);
        if (err != 0) { fuse_reply_err(req, -err); break; }

        struct stat st;
        memset(&st, 0, sizeof(st));
        if (f->op.getattr) (void)f->op.getattr(path, &st);
        struct fuse_vnode *vn = node_get_or_add(f, ih->nodeid, name);
        if (!vn) { fuse_reply_err(req, ENOMEM); break; }
        if (st.st_ino == 0) st.st_ino = vn->nodeid;
        if ((st.st_mode & S_IFMT) == 0) st.st_mode = S_IFLNK | 0777;

        struct fuse_entry_param e;
        memset(&e, 0, sizeof(e));
        e.ino = vn->nodeid;
        e.attr = st;
        e.attr_timeout = 1.0;
        e.entry_timeout = 1.0;
        fuse_reply_entry(req, &e);
        break;
    }

    case FUSE_READLINK: {
        if (!f->op.readlink) { fuse_reply_err(req, ENOSYS); break; }
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        char target[PATH_MAX];
        memset(target, 0, sizeof(target));
        err = f->op.readlink(path, target, sizeof(target));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        fuse_reply_readlink(req, target);
        break;
    }

    case FUSE_LINK: {
        if (!f->op.link) { fuse_reply_err(req, ENOSYS); break; }
        const struct fuse_link_in *li = (const struct fuse_link_in *)in;
        const char *newname = (const char *)(in + sizeof(*li));
        char oldpath[PATH_MAX], newpath[PATH_MAX];
        int err = node_build_path(f, li->oldnodeid, oldpath, sizeof(oldpath));
        if (err == 0) err = join_path(f, ih->nodeid, newname, newpath, sizeof(newpath));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        err = f->op.link(oldpath, newpath);
        if (err != 0) { fuse_reply_err(req, -err); break; }

        struct stat st;
        memset(&st, 0, sizeof(st));
        if (f->op.getattr) (void)f->op.getattr(newpath, &st);
        struct fuse_entry_param e;
        memset(&e, 0, sizeof(e));
        e.ino = li->oldnodeid;
        e.attr = st;
        e.attr_timeout = 1.0;
        e.entry_timeout = 1.0;
        fuse_reply_entry(req, &e);
        break;
    }

    case FUSE_MKNOD: {
        if (!f->op.mknod) { fuse_reply_err(req, ENOSYS); break; }
        const struct fuse_mknod_in *mi = (const struct fuse_mknod_in *)in;
        const char *name = (const char *)(in + sizeof(*mi));
        int err = join_path(f, ih->nodeid, name, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        err = f->op.mknod(path, (mode_t)mi->mode, (dev_t)mi->rdev);
        if (err != 0) { fuse_reply_err(req, -err); break; }

        struct stat st;
        memset(&st, 0, sizeof(st));
        if (f->op.getattr) (void)f->op.getattr(path, &st);
        struct fuse_vnode *vn = node_get_or_add(f, ih->nodeid, name);
        if (!vn) { fuse_reply_err(req, ENOMEM); break; }
        if (st.st_ino == 0) st.st_ino = vn->nodeid;
        struct fuse_entry_param e;
        memset(&e, 0, sizeof(e));
        e.ino = vn->nodeid;
        e.attr = st;
        e.attr_timeout = 1.0;
        e.entry_timeout = 1.0;
        fuse_reply_entry(req, &e);
        break;
    }

    case FUSE_FSYNC: {
        const struct fuse_fsync_in *fi_in = (const struct fuse_fsync_in *)in;
        int err = 0;
        if (f->op.fsync && node_build_path(f, ih->nodeid, path, sizeof(path)) == 0) {
            struct fuse_file_info fi;
            memset(&fi, 0, sizeof(fi));
            fi.fh = fi_in->fh;
            err = f->op.fsync(path, (int)(fi_in->fsync_flags & 1), &fi);
        }
        fuse_reply_err(req, err ? -err : 0);
        break;
    }

    case FUSE_STATFS: {
        struct statvfs stv;
        memset(&stv, 0, sizeof(stv));
        stv.f_bsize   = 4096;
        stv.f_frsize  = 4096;
        stv.f_blocks  = 65536;
        stv.f_bfree   = 32768;
        stv.f_bavail  = 32768;
        stv.f_files   = 16384;
        stv.f_ffree   = 8192;
        stv.f_namemax = 255;
        if (f->op.statfs) {
            int err = f->op.statfs("/", &stv);
            if (err != 0) { fuse_reply_err(req, -err); break; }
        }
        fuse_reply_statfs(req, &stv);
        break;
    }

    case FUSE_GETXATTR: {
        if (!f->op.getxattr) { fuse_reply_err(req, ENOSYS); break; }
        const struct fuse_getxattr_in *gi = (const struct fuse_getxattr_in *)in;
        const char *xname = (const char *)(in + sizeof(*gi));
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }

        if (gi->size == 0) {
            int n = f->op.getxattr(path, xname, NULL, 0);
            if (n < 0) fuse_reply_err(req, -n);
            else       fuse_reply_xattr(req, (size_t)n);
        } else {
            char *xbuf = malloc(gi->size);
            if (!xbuf) { fuse_reply_err(req, ENOMEM); break; }
            int n = f->op.getxattr(path, xname, xbuf, gi->size);
            if (n < 0) fuse_reply_err(req, -n);
            else       fuse_reply_buf(req, xbuf, (size_t)n);
            free(xbuf);
        }
        break;
    }

    case FUSE_SETXATTR: {
        if (!f->op.setxattr) { fuse_reply_err(req, ENOSYS); break; }
        const struct fuse_setxattr_in *si = (const struct fuse_setxattr_in *)in;
        const char *xname = (const char *)(in + sizeof(*si));
        const char *xval  = xname + strlen(xname) + 1;
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        err = f->op.setxattr(path, xname, xval, si->size, (int)si->flags);
        fuse_reply_err(req, err ? -err : 0);
        break;
    }

    case FUSE_LISTXATTR: {
        if (!f->op.listxattr) { fuse_reply_err(req, ENOSYS); break; }
        const struct fuse_getxattr_in *gi = (const struct fuse_getxattr_in *)in;
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }

        if (gi->size == 0) {
            int n = f->op.listxattr(path, NULL, 0);
            if (n < 0) fuse_reply_err(req, -n);
            else       fuse_reply_xattr(req, (size_t)n);
        } else {
            char *xbuf = malloc(gi->size);
            if (!xbuf) { fuse_reply_err(req, ENOMEM); break; }
            int n = f->op.listxattr(path, xbuf, gi->size);
            if (n < 0) fuse_reply_err(req, -n);
            else       fuse_reply_buf(req, xbuf, (size_t)n);
            free(xbuf);
        }
        break;
    }

    case FUSE_REMOVEXATTR: {
        if (!f->op.removexattr) { fuse_reply_err(req, ENOSYS); break; }
        const char *xname = (const char *)in;
        int err = node_build_path(f, ih->nodeid, path, sizeof(path));
        if (err != 0) { fuse_reply_err(req, -err); break; }
        err = f->op.removexattr(path, xname);
        fuse_reply_err(req, err ? -err : 0);
        break;
    }

    default:
        (void)in_len;
        fuse_reply_err(req, ENOSYS);
        break;
    }
}

/* =========================================================================
 * Public High-Level API
 * ========================================================================= */

struct fuse *
fuse_new(struct fuse_chan *ch, struct fuse_args *args,
         const struct fuse_operations *op, size_t op_size, void *user_data)
{
    (void)args;
    if (!ch || !op) return NULL;

    struct fuse *f = calloc(1, sizeof(*f));
    if (!f) return NULL;

    f->ch = ch;
    size_t cp = (op_size < sizeof(f->op)) ? op_size : sizeof(f->op);
    memcpy(&f->op, op, cp);
    f->user_data = user_data;
    f->next_ino = 2;
    return f;
}

void
fuse_destroy(struct fuse *f)
{
    if (!f) return;
    for (uint32_t i = 0; i < FUSE_NODE_BUCKETS; i++) {
        struct fuse_vnode *vn = f->nodes[i];
        while (vn) {
            struct fuse_vnode *next = vn->hash_next;
            free(vn->name);
            free(vn);
            vn = next;
        }
    }
    free(f);
}

void
fuse_exit(struct fuse *f)
{
    if (f) f->exited = 1;
}

int
fuse_loop(struct fuse *f)
{
    if (!f || !f->ch) return -1;
    int fd = fuse_chan_fd(f->ch);
    size_t bsz = fuse_chan_bufsize(f->ch);
    uint8_t *buf = malloc(bsz);
    if (!buf) return -1;

    int rc = 0;
    while (!f->exited) {
        ssize_t n = read(fd, buf, bsz);
        if (n == 0) {
            /* Clean EOF from /dev/fuse on unmount */
            break;
        }
        if (n < 0) {
            if (errno == EINTR) {
                if (f->exited) break;
                continue;
            }
            if (errno == ENODEV || errno == EBADF) {
                break;
            }
            rc = -1;
            break;
        }
        dispatch_request(f, buf, (size_t)n);
    }

    free(buf);
    return rc;
}

int
fuse_loop_mt(struct fuse *f)
{
    return fuse_loop(f);
}

static void
sig_exit_handler(int sig)
{
    (void)sig;
    if (g_sig_fuse) {
        g_sig_fuse->exited = 1;
    }
}

int
fuse_main_real(int argc, char *argv[], const struct fuse_operations *op,
               size_t op_size, void *user_data)
{
    struct fuse_args args = FUSE_ARGS_INIT(argc, argv);
    char *mountpoint = NULL;
    int mt = 0, fg = 0;

    if (fuse_parse_cmdline(&args, &mountpoint, &mt, &fg) != 0 || !mountpoint) {
        fuse_opt_free_args(&args);
        free(mountpoint);
        return 1;
    }

    struct fuse_chan *ch = fuse_mount(mountpoint, &args);
    if (!ch) {
        fuse_opt_free_args(&args);
        free(mountpoint);
        return 1;
    }

    struct fuse *f = fuse_new(ch, &args, op, op_size, user_data);
    if (!f) {
        fuse_unmount(mountpoint, ch);
        fuse_opt_free_args(&args);
        free(mountpoint);
        return 1;
    }

    if (fuse_daemonize(fg) != 0) {
        fuse_destroy(f);
        fuse_unmount(mountpoint, ch);
        fuse_opt_free_args(&args);
        free(mountpoint);
        return 1;
    }

    g_sig_fuse = f;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sig_exit_handler;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    int rc = fuse_loop(f);

    g_sig_fuse = NULL;
    fuse_destroy(f);
    fuse_unmount(mountpoint, ch);
    fuse_opt_free_args(&args);
    free(mountpoint);
    return (rc == 0) ? 0 : 1;
}
