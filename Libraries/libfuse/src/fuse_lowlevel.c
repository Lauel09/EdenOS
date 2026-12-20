/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * fuse_lowlevel.c - Low-level FUSE 7.x wire reply and dirent helpers
 * for EdenOS libfuse.
 */

#include <dirent.h>
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/uio.h>
#include <unistd.h>

#include <fuse/fuse_lowlevel.h>

void
fuse_stat_to_attr(const struct stat *st, struct fuse_attr *attr)
{
    memset(attr, 0, sizeof(*attr));
    if (!st) return;

    attr->ino       = st->st_ino;
    attr->size      = (uint64_t)st->st_size;
    attr->blocks    = (uint64_t)st->st_blocks;
    attr->atime     = (uint64_t)st->st_atimespec.tv_sec;
    attr->atimensec = (uint32_t)st->st_atimespec.tv_nsec;
    attr->mtime     = (uint64_t)st->st_mtimespec.tv_sec;
    attr->mtimensec = (uint32_t)st->st_mtimespec.tv_nsec;
    attr->ctime     = (uint64_t)st->st_ctimespec.tv_sec;
    attr->ctimensec = (uint32_t)st->st_ctimespec.tv_nsec;
    attr->mode      = st->st_mode;
    attr->nlink     = st->st_nlink;
    attr->uid       = st->st_uid;
    attr->gid       = st->st_gid;
    attr->rdev      = (uint32_t)st->st_rdev;
    attr->blksize   = st->st_blksize ? (uint32_t)st->st_blksize : 4096u;
}

static int
send_reply_raw(fuse_req_t req, int err, const void *payload, size_t len)
{
    if (!req || !req->ch) return -EINVAL;
    int fd = fuse_chan_fd(req->ch);
    if (fd < 0) return -EBADF;

    struct fuse_out_header oh;
    oh.len    = (uint32_t)(sizeof(oh) + (err ? 0 : len));
    oh.error  = err ? -abs(err) : 0;
    oh.unique = req->unique;

    struct iovec iov[2];
    int iovcnt = 1;
    iov[0].iov_base = &oh;
    iov[0].iov_len  = sizeof(oh);
    if (!err && payload && len > 0) {
        iov[1].iov_base = (void *)payload;
        iov[1].iov_len  = len;
        iovcnt = 2;
    }

    ssize_t n = writev(fd, iov, iovcnt);
    if (n < 0) return -errno;
    return 0;
}

int
fuse_reply_err(fuse_req_t req, int err)
{
    return send_reply_raw(req, err, NULL, 0);
}

void
fuse_reply_none(fuse_req_t req)
{
    (void)req;
}

static void
fill_entry_out(const struct fuse_entry_param *e, struct fuse_entry_out *eo)
{
    memset(eo, 0, sizeof(*eo));
    eo->nodeid           = e->ino;
    eo->generation       = e->generation;
    eo->entry_valid      = (uint64_t)e->entry_timeout;
    eo->entry_valid_nsec = (uint32_t)((e->entry_timeout - (double)eo->entry_valid) * 1e9);
    eo->attr_valid       = (uint64_t)e->attr_timeout;
    eo->attr_valid_nsec  = (uint32_t)((e->attr_timeout - (double)eo->attr_valid) * 1e9);
    fuse_stat_to_attr(&e->attr, &eo->attr);
    if (eo->attr.ino == 0) eo->attr.ino = e->ino;
}

int
fuse_reply_entry(fuse_req_t req, const struct fuse_entry_param *e)
{
    struct fuse_entry_out eo;
    fill_entry_out(e, &eo);
    return send_reply_raw(req, 0, &eo, sizeof(eo));
}

int
fuse_reply_create(fuse_req_t req, const struct fuse_entry_param *e,
                  const struct fuse_file_info *fi)
{
    struct {
        struct fuse_entry_out eo;
        struct fuse_open_out  oo;
    } resp;
    memset(&resp, 0, sizeof(resp));
    fill_entry_out(e, &resp.eo);
    if (fi) {
        resp.oo.fh = fi->fh;
    }
    return send_reply_raw(req, 0, &resp, sizeof(resp));
}

int
fuse_reply_attr(fuse_req_t req, const struct stat *attr, double attr_timeout)
{
    struct fuse_attr_out ao;
    memset(&ao, 0, sizeof(ao));
    ao.attr_valid      = (uint64_t)attr_timeout;
    ao.attr_valid_nsec = (uint32_t)((attr_timeout - (double)ao.attr_valid) * 1e9);
    fuse_stat_to_attr(attr, &ao.attr);
    return send_reply_raw(req, 0, &ao, sizeof(ao));
}

int
fuse_reply_readlink(fuse_req_t req, const char *link)
{
    size_t len = link ? strlen(link) : 0;
    return send_reply_raw(req, 0, link, len);
}

int
fuse_reply_open(fuse_req_t req, const struct fuse_file_info *fi)
{
    struct fuse_open_out oo;
    memset(&oo, 0, sizeof(oo));
    if (fi) oo.fh = fi->fh;
    return send_reply_raw(req, 0, &oo, sizeof(oo));
}

int
fuse_reply_write(fuse_req_t req, size_t count)
{
    struct fuse_write_out wo;
    wo.size    = (uint32_t)count;
    wo.padding = 0;
    return send_reply_raw(req, 0, &wo, sizeof(wo));
}

int
fuse_reply_buf(fuse_req_t req, const char *buf, size_t size)
{
    return send_reply_raw(req, 0, buf, size);
}

int
fuse_reply_statfs(fuse_req_t req, const struct statvfs *stbuf)
{
    struct fuse_statfs_out sfo;
    memset(&sfo, 0, sizeof(sfo));
    if (stbuf) {
        sfo.st.blocks  = stbuf->f_blocks;
        sfo.st.bfree   = stbuf->f_bfree;
        sfo.st.bavail  = stbuf->f_bavail;
        sfo.st.files   = stbuf->f_files;
        sfo.st.ffree   = stbuf->f_ffree;
        sfo.st.bsize   = (uint32_t)(stbuf->f_bsize ? stbuf->f_bsize : 4096);
        sfo.st.namelen = (uint32_t)(stbuf->f_namemax ? stbuf->f_namemax : 255);
        sfo.st.frsize  = (uint32_t)(stbuf->f_frsize ? stbuf->f_frsize : sfo.st.bsize);
    }
    return send_reply_raw(req, 0, &sfo, sizeof(sfo));
}

int
fuse_reply_xattr(fuse_req_t req, size_t count)
{
    struct fuse_getxattr_out go;
    go.size    = (uint32_t)count;
    go.padding = 0;
    return send_reply_raw(req, 0, &go, sizeof(go));
}

size_t
fuse_add_direntry(fuse_req_t req, char *buf, size_t bufsize,
                  const char *name, const struct stat *stbuf, off_t off)
{
    (void)req;
    size_t namelen = strlen(name);
    size_t entsize = FUSE_DIRENT_ALIGN(FUSE_NAME_OFFSET + namelen);
    if (!buf || entsize > bufsize) {
        return entsize;
    }

    struct fuse_dirent *de = (struct fuse_dirent *)buf;
    memset(buf, 0, entsize);
    de->ino     = stbuf ? stbuf->st_ino : 0;
    de->off     = (uint64_t)off;
    de->namelen = (uint32_t)namelen;
    de->type    = stbuf ? (uint32_t)IFTODT(stbuf->st_mode) : DT_UNKNOWN;
    memcpy(de->name, name, namelen);
    return entsize;
}

size_t
fuse_add_direntry_plus(fuse_req_t req, char *buf, size_t bufsize,
                       const char *name, const struct fuse_entry_param *e,
                       off_t off)
{
    (void)req;
    size_t namelen = strlen(name);
    size_t entsize = FUSE_DIRENT_ALIGN(FUSE_NAME_OFFSET_DIRENTPLUS + namelen);
    if (!buf || entsize > bufsize) {
        return entsize;
    }

    struct fuse_direntplus *dp = (struct fuse_direntplus *)buf;
    memset(buf, 0, entsize);
    if (e) {
        fill_entry_out(e, &dp->entry_out);
        dp->dirent.ino  = e->attr.st_ino ? e->attr.st_ino : e->ino;
        dp->dirent.type = (uint32_t)IFTODT(e->attr.st_mode);
    }
    dp->dirent.off     = (uint64_t)off;
    dp->dirent.namelen = (uint32_t)namelen;
    memcpy(dp->dirent.name, name, namelen);
    return entsize;
}
