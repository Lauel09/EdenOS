/*
 * SPDX-License-Identifier: ISC
 *
 * Copyright (c) 2013 Sylvestre Gallon <ccna.syl@gmail.com>
 * Ported from OpenBSD lib/libfuse/fuse.h for EdenOS.
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 */

#ifndef _FUSE_H_
#define _FUSE_H_

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <fcntl.h>
#include <utime.h>
#include <time.h>

#include <fuse/fuse_common.h>
#include <fuse/fuse_opt.h>

#ifdef __cplusplus
extern "C" {
#endif

struct fuse;

struct fuse_context {
    struct fuse *fuse;
    uid_t        uid;
    gid_t        gid;
    pid_t        pid;
    void        *private_data;
    mode_t       umask;
};

typedef int (*fuse_fill_dir_t)(void *buf, const char *name,
                               const struct stat *stbuf, off_t off);

struct fuse_operations {
    int  (*getattr)(const char *, struct stat *);
    int  (*readlink)(const char *, char *, size_t);
    int  (*mknod)(const char *, mode_t, dev_t);
    int  (*mkdir)(const char *, mode_t);
    int  (*unlink)(const char *);
    int  (*rmdir)(const char *);
    int  (*symlink)(const char *, const char *);
    int  (*rename)(const char *, const char *);
    int  (*link)(const char *, const char *);
    int  (*chmod)(const char *, mode_t);
    int  (*chown)(const char *, uid_t, gid_t);
    int  (*truncate)(const char *, off_t);
    int  (*open)(const char *, struct fuse_file_info *);
    int  (*read)(const char *, char *, size_t, off_t, struct fuse_file_info *);
    int  (*write)(const char *, const char *, size_t, off_t, struct fuse_file_info *);
    int  (*statfs)(const char *, struct statvfs *);
    int  (*flush)(const char *, struct fuse_file_info *);
    int  (*release)(const char *, struct fuse_file_info *);
    int  (*fsync)(const char *, int, struct fuse_file_info *);
    int  (*setxattr)(const char *, const char *, const char *, size_t, int);
    int  (*getxattr)(const char *, const char *, char *, size_t);
    int  (*listxattr)(const char *, char *, size_t);
    int  (*removexattr)(const char *, const char *);
    int  (*opendir)(const char *, struct fuse_file_info *);
    int  (*readdir)(const char *, void *, fuse_fill_dir_t, off_t, struct fuse_file_info *);
    int  (*releasedir)(const char *, struct fuse_file_info *);
    int  (*fsyncdir)(const char *, int, struct fuse_file_info *);
    void *(*init)(struct fuse_conn_info *conn);
    void (*destroy)(void *);
    int  (*access)(const char *, int);
    int  (*create)(const char *, mode_t, struct fuse_file_info *);
    int  (*ftruncate)(const char *, off_t, struct fuse_file_info *);
    int  (*fgetattr)(const char *, struct stat *, struct fuse_file_info *);
    int  (*utimens)(const char *, const struct timespec tv[2]);
};

struct fuse        *fuse_new(struct fuse_chan *ch, struct fuse_args *args,
                             const struct fuse_operations *op, size_t op_size,
                             void *user_data);
void                fuse_destroy(struct fuse *f);
int                 fuse_loop(struct fuse *f);
int                 fuse_loop_mt(struct fuse *f);
void                fuse_exit(struct fuse *f);
struct fuse_context *fuse_get_context(void);

int                 fuse_parse_cmdline(struct fuse_args *args,
                                       char **mountpoint,
                                       int *multithreaded,
                                       int *foreground);

int                 fuse_main_real(int argc, char *argv[],
                                   const struct fuse_operations *op,
                                   size_t op_size, void *user_data);

#define fuse_main(argc, argv, op, user_data) \
    fuse_main_real(argc, argv, op, sizeof(*(op)), user_data)

#ifdef __cplusplus
}
#endif

#endif /* _FUSE_H_ */
