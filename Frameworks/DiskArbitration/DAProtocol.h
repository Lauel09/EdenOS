/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * DiskArbitration internal IPC protocol shared between
 * DiskArbitration.framework and diskarbitrationd.
 */

#ifndef __DISKARBITRATION_PROTOCOL_H__
#define __DISKARBITRATION_PROTOCOL_H__

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <sys/types.h>
#include <unistd.h>
#include <errno.h>

#define DA_SOCK_PATH    "/var/run/diskarbitrationd.sock"
#define DA_MACH_SERVICE "com.apple.DiskArbitration.diskarbitrationd"
#define DA_PROTO_MAGIC  0x44415242u /* 'DARB' */
#define DA_MAX_PAYLOAD  (4u * 1024u * 1024u)

/* Approval callback bitmask flags */
#define DA_APPROVAL_MOUNT   (1u << 0)
#define DA_APPROVAL_UNMOUNT (1u << 1)
#define DA_APPROVAL_EJECT   (1u << 2)

enum {
    DA_MSG_PING              = 1,
    DA_MSG_LIST_DISKS        = 2,
    DA_MSG_GET_DISK_DESC     = 3,
    DA_MSG_SUBSCRIBE         = 4,
    DA_MSG_MOUNT             = 5,
    DA_MSG_UNMOUNT           = 6,
    DA_MSG_EJECT             = 7,
    DA_MSG_CLAIM             = 8,
    DA_MSG_UNCLAIM           = 9,
    DA_MSG_IS_CLAIMED        = 10,
    DA_MSG_RENAME            = 11,
    DA_MSG_REGISTER_APPROVAL = 12,

    DA_MSG_REPLY             = 100,

    DA_EVT_DISK_APPEARED     = 200,
    DA_EVT_DISK_DISAPPEARED  = 201,
    DA_EVT_DISK_DESC_CHANGED = 202,

    DA_EVT_APPROVAL_MOUNT    = 210,
    DA_EVT_APPROVAL_UNMOUNT  = 211,
    DA_EVT_APPROVAL_EJECT    = 212,
    DA_MSG_APPROVAL_REPLY    = 213
};

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t type;
    uint32_t req_id;
    uint32_t payload_len;
} da_msg_hdr_t;

static inline int da_write_full(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, p + off, len - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        off += (size_t)n;
    }
    return 0;
}

static inline int da_read_full(int fd, void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = read(fd, p + off, len - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        off += (size_t)n;
    }
    return 0;
}

static inline int da_send_frame(int fd, uint32_t type, uint32_t req_id,
                                const void *payload, uint32_t len) {
    da_msg_hdr_t hdr;
    hdr.magic = DA_PROTO_MAGIC;
    hdr.type = type;
    hdr.req_id = req_id;
    hdr.payload_len = len;
    if (da_write_full(fd, &hdr, sizeof(hdr)) != 0) return -1;
    if (len > 0 && payload != NULL) {
        if (da_write_full(fd, payload, len) != 0) return -1;
    }
    return 0;
}

#endif /* __DISKARBITRATION_PROTOCOL_H__ */
