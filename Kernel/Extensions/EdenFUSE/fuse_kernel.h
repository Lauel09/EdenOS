/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * FUSE 7.x kernel/userspace wire protocol definitions.
 * Ported from FreeBSD sys/fs/fusefs/fuse_kernel.h (BSD-2-Clause) for EdenOS.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 */

#ifndef _EDENFUSE_FUSE_KERNEL_H_
#define _EDENFUSE_FUSE_KERNEL_H_

#include <stdint.h>

#define FUSE_KERNEL_VERSION       7
#define FUSE_KERNEL_MINOR_VERSION 31
#define FUSE_ROOT_ID              1

/* FUSE opcodes */
enum fuse_opcode {
    FUSE_LOOKUP          = 1,
    FUSE_FORGET          = 2,
    FUSE_GETATTR         = 3,
    FUSE_SETATTR         = 4,
    FUSE_READLINK        = 5,
    FUSE_SYMLINK         = 6,
    FUSE_MKNOD           = 8,
    FUSE_MKDIR           = 9,
    FUSE_UNLINK          = 10,
    FUSE_RMDIR           = 11,
    FUSE_RENAME          = 12,
    FUSE_LINK            = 13,
    FUSE_OPEN            = 14,
    FUSE_READ            = 15,
    FUSE_WRITE           = 16,
    FUSE_STATFS          = 17,
    FUSE_RELEASE         = 18,
    FUSE_FSYNC           = 20,
    FUSE_SETXATTR        = 21,
    FUSE_GETXATTR        = 22,
    FUSE_LISTXATTR       = 23,
    FUSE_REMOVEXATTR     = 24,
    FUSE_FLUSH           = 25,
    FUSE_INIT            = 26,
    FUSE_OPENDIR         = 27,
    FUSE_READDIR         = 28,
    FUSE_RELEASEDIR      = 29,
    FUSE_FSYNCDIR        = 30,
    FUSE_ACCESS          = 34,
    FUSE_CREATE          = 35,
    FUSE_DESTROY         = 38,
    FUSE_FALLOCATE       = 43,
    FUSE_READDIRPLUS     = 44,
    FUSE_RENAME2         = 45,
    FUSE_LSEEK           = 46,
    FUSE_COPY_FILE_RANGE = 47,
};

/* FUSE_INIT flags */
#define FUSE_ASYNC_READ          (1u << 0)
#define FUSE_POSIX_LOCKS         (1u << 1)
#define FUSE_FILE_OPS            (1u << 2)
#define FUSE_ATOMIC_O_TRUNC      (1u << 3)
#define FUSE_EXPORT_SUPPORT      (1u << 4)
#define FUSE_BIG_WRITES          (1u << 5)
#define FUSE_DONT_MASK           (1u << 6)
#define FUSE_DO_READDIRPLUS      (1u << 13)
#define FUSE_READDIRPLUS_AUTO    (1u << 14)

/* FATTR_* mask bits for FUSE_SETATTR */
#define FATTR_MODE      (1u << 0)
#define FATTR_UID       (1u << 1)
#define FATTR_GID       (1u << 2)
#define FATTR_SIZE      (1u << 3)
#define FATTR_ATIME     (1u << 4)
#define FATTR_MTIME     (1u << 5)
#define FATTR_FH        (1u << 6)
#define FATTR_ATIME_NOW (1u << 7)
#define FATTR_MTIME_NOW (1u << 8)
#define FATTR_LOCKOWNER (1u << 9)
#define FATTR_CTIME     (1u << 10)

struct fuse_attr {
    uint64_t ino;
    uint64_t size;
    uint64_t blocks;
    uint64_t atime;
    uint64_t mtime;
    uint64_t ctime;
    uint32_t atimensec;
    uint32_t mtimensec;
    uint32_t ctimensec;
    uint32_t mode;
    uint32_t nlink;
    uint32_t uid;
    uint32_t gid;
    uint32_t rdev;
    uint32_t blksize;
    uint32_t flags;
};

struct fuse_kstatfs {
    uint64_t blocks;
    uint64_t bfree;
    uint64_t bavail;
    uint64_t files;
    uint64_t ffree;
    uint32_t bsize;
    uint32_t namelen;
    uint32_t frsize;
    uint32_t padding;
    uint32_t spare[6];
};

struct fuse_in_header {
    uint32_t len;
    uint32_t opcode;
    uint64_t unique;
    uint64_t nodeid;
    uint32_t uid;
    uint32_t gid;
    uint32_t pid;
    uint32_t padding;
};

struct fuse_out_header {
    uint32_t len;
    int32_t  error;
    uint64_t unique;
};

struct fuse_entry_out {
    uint64_t nodeid;
    uint64_t generation;
    uint64_t entry_valid;
    uint64_t attr_valid;
    uint32_t entry_valid_nsec;
    uint32_t attr_valid_nsec;
    struct fuse_attr attr;
};

struct fuse_forget_in {
    uint64_t nlookup;
};

struct fuse_getattr_in {
    uint32_t getattr_flags;
    uint32_t dummy;
    uint64_t fh;
};

struct fuse_attr_out {
    uint64_t attr_valid;
    uint32_t attr_valid_nsec;
    uint32_t dummy;
    struct fuse_attr attr;
};

struct fuse_mknod_in {
    uint32_t mode;
    uint32_t rdev;
    uint32_t umask;
    uint32_t padding;
};

struct fuse_mkdir_in {
    uint32_t mode;
    uint32_t umask;
};

struct fuse_rename_in {
    uint64_t newdir;
};

struct fuse_rename2_in {
    uint64_t newdir;
    uint32_t flags;
    uint32_t padding;
};

struct fuse_link_in {
    uint64_t oldnodeid;
};

struct fuse_setattr_in {
    uint32_t valid;
    uint32_t padding;
    uint64_t fh;
    uint64_t size;
    uint64_t lock_owner;
    uint64_t atime;
    uint64_t mtime;
    uint64_t ctime;
    uint32_t atimensec;
    uint32_t mtimensec;
    uint32_t ctimensec;
    uint32_t mode;
    uint32_t unused4;
    uint32_t uid;
    uint32_t gid;
    uint32_t unused5;
};

struct fuse_open_in {
    uint32_t flags;
    uint32_t open_flags;
};

struct fuse_create_in {
    uint32_t flags;
    uint32_t mode;
    uint32_t umask;
    uint32_t open_flags;
};

struct fuse_open_out {
    uint64_t fh;
    uint32_t open_flags;
    uint32_t padding;
};

struct fuse_release_in {
    uint64_t fh;
    uint32_t flags;
    uint32_t release_flags;
    uint64_t lock_owner;
};

struct fuse_flush_in {
    uint64_t fh;
    uint32_t unused;
    uint32_t padding;
    uint64_t lock_owner;
};

struct fuse_read_in {
    uint64_t fh;
    uint64_t offset;
    uint32_t size;
    uint32_t read_flags;
    uint64_t lock_owner;
    uint32_t flags;
    uint32_t padding;
};

struct fuse_write_in {
    uint64_t fh;
    uint64_t offset;
    uint32_t size;
    uint32_t write_flags;
    uint64_t lock_owner;
    uint32_t flags;
    uint32_t padding;
};

struct fuse_write_out {
    uint32_t size;
    uint32_t padding;
};

struct fuse_statfs_out {
    struct fuse_kstatfs st;
};

struct fuse_fsync_in {
    uint64_t fh;
    uint32_t fsync_flags;
    uint32_t padding;
};

struct fuse_setxattr_in {
    uint32_t size;
    uint32_t flags;
};

struct fuse_getxattr_in {
    uint32_t size;
    uint32_t padding;
};

struct fuse_getxattr_out {
    uint32_t size;
    uint32_t padding;
};

struct fuse_init_in {
    uint32_t major;
    uint32_t minor;
    uint32_t max_readahead;
    uint32_t flags;
};

struct fuse_init_out {
    uint32_t major;
    uint32_t minor;
    uint32_t max_readahead;
    uint32_t flags;
    uint16_t max_background;
    uint16_t congestion_threshold;
    uint32_t max_write;
    uint32_t time_gran;
    uint16_t max_pages;
    uint16_t map_alignment;
    uint32_t unused[8];
};

struct fuse_fallocate_in {
    uint64_t fh;
    uint64_t offset;
    uint64_t length;
    uint32_t mode;
    uint32_t padding;
};

struct fuse_dirent {
    uint64_t ino;
    uint64_t off;
    uint32_t namelen;
    uint32_t type;
    char     name[];
};

#define FUSE_NAME_OFFSET offsetof(struct fuse_dirent, name)
#define FUSE_DIRENT_ALIGN(x) (((x) + sizeof(uint64_t) - 1) & ~(sizeof(uint64_t) - 1))
#define FUSE_DIRENT_SIZE(d) FUSE_DIRENT_ALIGN(FUSE_NAME_OFFSET + (d)->namelen)

struct fuse_direntplus {
    struct fuse_entry_out entry_out;
    struct fuse_dirent    dirent;
};

#define FUSE_NAME_OFFSET_DIRENTPLUS offsetof(struct fuse_direntplus, dirent.name)
#define FUSE_DIRENTPLUS_SIZE(d) \
    FUSE_DIRENT_ALIGN(FUSE_NAME_OFFSET_DIRENTPLUS + (d)->dirent.namelen)

#endif /* _EDENFUSE_FUSE_KERNEL_H_ */
