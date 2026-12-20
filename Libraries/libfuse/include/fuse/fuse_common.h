/*
 * SPDX-License-Identifier: ISC
 *
 * fuse_common.h - Common FUSE data structures for EdenOS libfuse.
 * Derived from OpenBSD lib/libfuse (ISC).
 */

#ifndef _FUSE_COMMON_H_
#define _FUSE_COMMON_H_

#include <stdint.h>
#include <sys/types.h>
#include <fuse/fuse_opt.h>

#ifndef FUSE_USE_VERSION
#define FUSE_USE_VERSION 26
#endif

#define FUSE_MAJOR_VERSION 2
#define FUSE_MINOR_VERSION 9
#define FUSE_MAKE_VERSION(maj, min) ((maj) * 10 + (min))
#define FUSE_VERSION FUSE_MAKE_VERSION(FUSE_MAJOR_VERSION, FUSE_MINOR_VERSION)

#ifdef __cplusplus
extern "C" {
#endif

struct fuse_file_info {
    int          flags;
    unsigned long fh_old;
    int          writepage;
    unsigned int direct_io : 1;
    unsigned int keep_cache : 1;
    unsigned int flush : 1;
    unsigned int nonseekable : 1;
    unsigned int padding : 28;
    uint64_t     fh;
    uint64_t     lock_owner;
};

struct fuse_conn_info {
    unsigned proto_major;
    unsigned proto_minor;
    unsigned async_read;
    unsigned max_write;
    unsigned max_readahead;
    unsigned capable;
    unsigned want;
    unsigned max_background;
    unsigned congestion_threshold;
    unsigned reserved[23];
};

struct fuse_chan;

struct fuse_chan *fuse_mount(const char *mountpoint, struct fuse_args *args);
void              fuse_unmount(const char *mountpoint, struct fuse_chan *ch);
int               fuse_chan_fd(struct fuse_chan *ch);
size_t            fuse_chan_bufsize(struct fuse_chan *ch);
int               fuse_version(void);
int               fuse_daemonize(int foreground);

#ifdef __cplusplus
}
#endif

#endif /* _FUSE_COMMON_H_ */
