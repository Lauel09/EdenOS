/* SPDX-License-Identifier: MPL-2.0 */
/*
 * fseventsd_proto.h - Shared IPC wire protocol between /usr/libexec/fseventsd
 *                     and FSEvents.framework clients.
 */
#ifndef _FSEVENTSD_PROTO_H_
#define _FSEVENTSD_PROTO_H_

#include <stdint.h>

#define FSED_SOCK_PATH_DEFAULT "/var/run/fseventsd.sock"
#define FSED_DB_DIR_DEFAULT    "/var/db/fseventsd"

#define FSED_MAGIC   0x46534544u /* 'FSED' */
#define FSED_VERSION 1u

#define FSED_MAX_PAYLOAD (4u * 1024u * 1024u)

/* Request types (client -> fseventsd) */
enum {
    FSED_REQ_PING                    = 1,
    FSED_REQ_SUBSCRIBE               = 2,
    FSED_REQ_FLUSH                   = 3,
    FSED_REQ_GET_CURRENT_ID          = 4,
    FSED_REQ_GET_DEV_UUID            = 5,
    FSED_REQ_GET_LAST_ID_BEFORE_TIME = 6,
    FSED_REQ_PURGE_EVENTS            = 7,
};

/* Response / server-push message types (fseventsd -> client) */
enum {
    FSED_RESP_OK          = 100,
    FSED_RESP_ERR         = 101,
    FSED_RESP_SUBSCRIBED  = 102,
    FSED_RESP_FLUSHED     = 103,
    FSED_RESP_EVENT_ID    = 104,
    FSED_RESP_UUID        = 105,
    FSED_MSG_EVENT_BATCH  = 200,
};

/* Framed message header (16 bytes, little-endian) */
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t type;
    uint16_t version;
    uint32_t length;
    uint32_t seq;
} fsed_hdr_t;

/* FSED_REQ_SUBSCRIBE payload header */
typedef struct __attribute__((packed)) {
    uint64_t since_when;
    uint32_t create_flags;
    uint32_t latency_ms;
    int32_t  device;
    int32_t  client_pid;
    uint32_t num_paths;
    uint32_t num_exclusions;
    /* Followed by num_paths entries of { uint16_t len; char bytes[len]; }
     * and num_exclusions entries of { uint16_t len; char bytes[len]; }. */
} fsed_subscribe_req_t;

/* FSED_RESP_SUBSCRIBED / FSED_RESP_FLUSHED / FSED_RESP_EVENT_ID payload */
typedef struct __attribute__((packed)) {
    uint64_t event_id;
} fsed_event_id_resp_t;

/* FSED_REQ_GET_DEV_UUID payload */
typedef struct __attribute__((packed)) {
    int32_t dev;
    int32_t reserved;
} fsed_dev_req_t;

/* FSED_RESP_UUID payload */
typedef struct __attribute__((packed)) {
    uint8_t uuid[16];
} fsed_uuid_resp_t;

/* FSED_REQ_GET_LAST_ID_BEFORE_TIME payload */
typedef struct __attribute__((packed)) {
    int32_t dev;
    int32_t reserved;
    double  unix_time;
} fsed_time_req_t;

/* FSED_REQ_PURGE_EVENTS payload */
typedef struct __attribute__((packed)) {
    int32_t  dev;
    int32_t  reserved;
    uint64_t up_to_event_id;
} fsed_purge_req_t;

/* FSED_RESP_OK / FSED_RESP_ERR payload */
typedef struct __attribute__((packed)) {
    int32_t status;
    int32_t reserved;
} fsed_status_resp_t;

/* FSED_MSG_EVENT_BATCH payload header */
typedef struct __attribute__((packed)) {
    uint32_t count;
    uint32_t reserved;
    /* Followed by `count` records of fsed_event_rec_t + path bytes */
} fsed_event_batch_hdr_t;

typedef struct __attribute__((packed)) {
    uint64_t event_id;
    uint64_t file_id;
    uint32_t flags;
    int32_t  origin_pid;
    uint16_t path_len;
    uint16_t reserved;
    /* Followed by path_len bytes of UTF-8 path (not NUL-terminated) */
} fsed_event_rec_t;

#endif /* _FSEVENTSD_PROTO_H_ */
