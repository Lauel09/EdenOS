/*
 * EdenFUSE.h - /dev/fuse character device and FUSE 7.x VFS mount interface.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef _EDENFUSE_H_
#define _EDENFUSE_H_

#include <stdint.h>
#include <sys/types.h>
#include <sys/ioccom.h>

#define EDENFUSE_MOUNT_MAGIC 0x45465553u /* "EFUS" */
#define EDENFUSE_FSNAME_MAX  64

/* ioctl on /dev/fuse fd to query its cloned minor unit number */
#define EDENFUSE_IOC_GET_MINOR _IOR('F', 1, int)

struct edenfuse_mount_args {
    uint32_t magic;
    int32_t  fd;        /* Open /dev/fuse fd (fallback if minor < 0) */
    int32_t  minor;     /* Cloned /dev/fuse minor unit (preferred, >= 0) */
    uint32_t flags;     /* Mount option flags */
    uint32_t max_read;  /* Max read size (0 = default 65536) */
    uint32_t max_write; /* Max write size (0 = default 65536) */
    char     fsname[EDENFUSE_FSNAME_MAX];
};

#define EDENFUSE_MNT_ALLOW_OTHER  (1u << 0)
#define EDENFUSE_MNT_DEFAULT_PERM (1u << 1)

#ifdef KERNEL

#include "fuse_kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EDENFUSE_MAX_DEVS    16
#define EDENFUSE_MAX_PAYLOAD (131072u + 4096u)

struct edenfuse_dev;

int  edenfuse_dev_register(void);
void edenfuse_dev_unregister(void);

int  edenfuse_vfs_register(void);
void edenfuse_vfs_unregister(void);

/* Session attachment from mount() / detach from unmount() */
struct edenfuse_dev *edenfuse_dev_attach(int minor);
void                 edenfuse_dev_detach(struct edenfuse_dev *dev, int mark_dead);
int                  edenfuse_dev_is_dead(struct edenfuse_dev *dev);
void                 edenfuse_dev_mark_dead(struct edenfuse_dev *dev);

/* FUSE_INIT state */
int  edenfuse_dev_ensure_init(struct edenfuse_dev *dev);
uint32_t edenfuse_dev_init_flags(struct edenfuse_dev *dev);
uint32_t edenfuse_dev_max_write(struct edenfuse_dev *dev);

/* Synchronous FUSE 7.x RPC over /dev/fuse */
int edenfuse_rpc(struct edenfuse_dev *dev,
                 uint32_t opcode,
                 uint64_t nodeid,
                 uint32_t uid,
                 uint32_t gid,
                 uint32_t pid,
                 const void *in_payload,
                 uint32_t in_len,
                 void *out_payload,
                 uint32_t out_cap,
                 uint32_t *out_actual);

/* Asynchronous one-way FUSE message (e.g., FUSE_FORGET) */
int edenfuse_send_oneway(struct edenfuse_dev *dev,
                         uint32_t opcode,
                         uint64_t nodeid,
                         const void *in_payload,
                         uint32_t in_len);

#ifdef __cplusplus
}
#endif

#endif /* KERNEL */
#endif /* _EDENFUSE_H_ */
