/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * fuse_lowlevel.h - Low-level FUSE 7.x wire helpers for EdenOS libfuse.
 * Provides zero-overhead FUSE 7.x request/reply encoding for native userspace
 * filesystems (exFAT, APFS, sshfs, etc.) without GPL/LGPL dependencies.
 */

#ifndef _FUSE_LOWLEVEL_H_
#define _FUSE_LOWLEVEL_H_

#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <fuse/fuse_common.h>
#include <fuse/fuse_kernel.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t fuse_ino_t;

typedef struct fuse_req {
    struct fuse_chan *ch;
    uint64_t          unique;
    uint64_t          nodeid;
    uint32_t          opcode;
    uid_t             uid;
    gid_t             gid;
    pid_t             pid;
} *fuse_req_t;

struct fuse_entry_param {
    fuse_ino_t  ino;
    uint64_t    generation;
    struct stat attr;
    double      attr_timeout;
    double      entry_timeout;
};

void   fuse_stat_to_attr(const struct stat *st, struct fuse_attr *attr);

int    fuse_reply_err(fuse_req_t req, int err);
void   fuse_reply_none(fuse_req_t req);
int    fuse_reply_entry(fuse_req_t req, const struct fuse_entry_param *e);
int    fuse_reply_create(fuse_req_t req, const struct fuse_entry_param *e,
                         const struct fuse_file_info *fi);
int    fuse_reply_attr(fuse_req_t req, const struct stat *attr, double attr_timeout);
int    fuse_reply_readlink(fuse_req_t req, const char *link);
int    fuse_reply_open(fuse_req_t req, const struct fuse_file_info *fi);
int    fuse_reply_write(fuse_req_t req, size_t count);
int    fuse_reply_buf(fuse_req_t req, const char *buf, size_t size);
int    fuse_reply_statfs(fuse_req_t req, const struct statvfs *stbuf);
int    fuse_reply_xattr(fuse_req_t req, size_t count);

size_t fuse_add_direntry(fuse_req_t req, char *buf, size_t bufsize,
                         const char *name, const struct stat *stbuf, off_t off);
size_t fuse_add_direntry_plus(fuse_req_t req, char *buf, size_t bufsize,
                              const char *name, const struct fuse_entry_param *e,
                              off_t off);

#ifdef __cplusplus
}
#endif

#endif /* _FUSE_LOWLEVEL_H_ */
