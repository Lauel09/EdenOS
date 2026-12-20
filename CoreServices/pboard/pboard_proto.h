/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Mach IPC wire protocol and client helpers for EdenOS /usr/libexec/pboard.
 * Service name: com.apple.pasteboard.1
 */

#ifndef EDEN_PBOARD_PROTO_H
#define EDEN_PBOARD_PROTO_H

#include "store.h"

#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PBOARD_MACH_SERVICE "com.apple.pasteboard.1"

#define PBOARD_MSG_ID_REQ      0x50420001
#define PBOARD_MSG_ID_REP      0x50420002
#define PBOARD_MSG_ID_REG_PORT 0x50420003
#define PBOARD_MSG_ID_CB_REQ   0x50420010
#define PBOARD_MSG_ID_CB_REP   0x50420011

#define PBOARD_NAME_MAX 128
#define PBOARD_UTI_MAX  128

typedef enum {
    PB_OP_PING = 1,
    PB_OP_OPEN = 2,
    PB_OP_RELEASE_UNIQUE = 3,
    PB_OP_SYNC = 4,
    PB_OP_CLEAR = 5,
    PB_OP_PUT_FLAVOR = 6,
    PB_OP_GET_ITEM_COUNT = 7,
    PB_OP_GET_ITEM_ID = 8,
    PB_OP_COPY_FLAVORS = 9,
    PB_OP_GET_FLAVOR_FLAGS = 10,
    PB_OP_GET_FLAVOR_DATA = 11,
    PB_OP_REGISTER_PROMISE_PORT = 12,
    PB_OP_SET_DROP_DESTINATION = 13,
    PB_OP_GET_DROP_DESTINATION = 14
} pb_op_t;

typedef struct {
    mach_msg_header_t hdr;
    mach_msg_body_t body;
    mach_msg_ool_descriptor_t ool;
    uint32_t op;
    uint32_t flags;
    uint32_t index;
    uint32_t data_len;
    uint64_t item_id;
    uint64_t known_gen;
    uint64_t client_peer_id;
    char name[PBOARD_NAME_MAX];
    char uti[PBOARD_UTI_MAX];
} pb_mach_req_t;

typedef struct {
    mach_msg_header_t hdr;
    mach_msg_body_t body;
    mach_msg_ool_descriptor_t ool;
    int32_t status;
    uint32_t u32_val;
    uint32_t flags;
    uint32_t data_len;
    uint64_t change_count;
    uint64_t item_id;
    char name[PBOARD_NAME_MAX];
} pb_mach_rep_t;

typedef struct {
    pb_mach_rep_t msg;
    mach_msg_trailer_t trailer;
} pb_mach_rep_rcv_t;

typedef struct {
    mach_msg_header_t hdr;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t callback_port;
    uint64_t client_peer_id;
} pb_mach_reg_port_req_t;

typedef struct {
    mach_msg_header_t hdr;
    uint64_t item_id;
    char name[PBOARD_NAME_MAX];
    char uti[PBOARD_UTI_MAX];
} pb_mach_cb_req_t;

typedef struct {
    mach_msg_header_t hdr;
    mach_msg_body_t body;
    mach_msg_ool_descriptor_t ool;
    int32_t status;
    uint32_t data_len;
} pb_mach_cb_rep_t;

typedef struct {
    pb_mach_cb_rep_t msg;
    mach_msg_trailer_t trailer;
} pb_mach_cb_rep_rcv_t;

static inline kern_return_t pboard_client_connect(mach_port_t *out_port) {
    if (!out_port) return KERN_INVALID_ARGUMENT;
    *out_port = MACH_PORT_NULL;
    return bootstrap_look_up(bootstrap_port, PBOARD_MACH_SERVICE, out_port);
}

static inline pb_status_t pboard_call(mach_port_t service_port,
                                      pb_mach_req_t *req,
                                      const void *ool_in, size_t ool_in_len,
                                      pb_mach_rep_t *rep_out,
                                      uint8_t **ool_out, size_t *ool_out_len) {
    if (service_port == MACH_PORT_NULL || !req || !rep_out) {
        return PB_ERR_INVALID_ARG;
    }
    if (ool_out) *ool_out = NULL;
    if (ool_out_len) *ool_out_len = 0;

    mach_port_t reply_port = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(),
                                          MACH_PORT_RIGHT_RECEIVE, &reply_port);
    if (kr != KERN_SUCCESS) return PB_ERR_NO_MEM;

    req->hdr.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                         MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
                                        MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req->hdr.msgh_size = sizeof(*req);
    req->hdr.msgh_remote_port = service_port;
    req->hdr.msgh_local_port = reply_port;
    req->hdr.msgh_id = PBOARD_MSG_ID_REQ;

    req->body.msgh_descriptor_count = 1;
    req->ool.address = (void *)(ool_in && ool_in_len > 0 ? ool_in : NULL);
    req->ool.size = (mach_msg_size_t)ool_in_len;
    req->ool.deallocate = FALSE;
    req->ool.copy = MACH_MSG_VIRTUAL_COPY;
    req->ool.type = MACH_MSG_OOL_DESCRIPTOR;
    req->data_len = (uint32_t)ool_in_len;
    if (req->client_peer_id == 0) {
        req->client_peer_id = (uint64_t)getpid();
    }

    kr = mach_msg(&req->hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                  sizeof(*req), 0, MACH_PORT_NULL, 5000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
        return PB_ERR_PROMISE_FAILED;
    }

    pb_mach_rep_rcv_t rcv;
    memset(&rcv, 0, sizeof(rcv));
    kr = mach_msg(&rcv.msg.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  0, sizeof(rcv), reply_port, 5000, MACH_PORT_NULL);
    mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
    if (kr != KERN_SUCCESS) {
        return PB_ERR_PROMISE_FAILED;
    }

    *rep_out = rcv.msg;
    if (rcv.msg.body.msgh_descriptor_count == 1 &&
        rcv.msg.ool.address != NULL && rcv.msg.ool.size > 0) {
        size_t sz = rcv.msg.ool.size;
        if (ool_out) {
            uint8_t *copy = (uint8_t *)malloc(sz + 1);
            if (copy) {
                memcpy(copy, rcv.msg.ool.address, sz);
                copy[sz] = '\0';
                *ool_out = copy;
                if (ool_out_len) *ool_out_len = sz;
            }
        }
        vm_deallocate(mach_task_self(), (vm_address_t)rcv.msg.ool.address, sz);
    }
    return (pb_status_t)rcv.msg.status;
}

static inline pb_status_t pboard_client_open(mach_port_t svc, const char *name,
                                             char *out_name, size_t out_cap,
                                             uint64_t *out_change_count) {
    pb_mach_req_t req;
    pb_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op = PB_OP_OPEN;
    if (name) snprintf(req.name, sizeof(req.name), "%s", name);
    pb_status_t st = pboard_call(svc, &req, NULL, 0, &rep, NULL, NULL);
    if (st == PB_OK) {
        if (out_name && out_cap > 0) snprintf(out_name, out_cap, "%s", rep.name);
        if (out_change_count) *out_change_count = rep.change_count;
    }
    return st;
}

static inline pb_status_t pboard_client_sync(mach_port_t svc, const char *name,
                                             uint64_t known_gen,
                                             uint64_t *out_change_count,
                                             uint32_t *out_sync_flags) {
    pb_mach_req_t req;
    pb_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op = PB_OP_SYNC;
    req.known_gen = known_gen;
    if (name) snprintf(req.name, sizeof(req.name), "%s", name);
    pb_status_t st = pboard_call(svc, &req, NULL, 0, &rep, NULL, NULL);
    if (st == PB_OK) {
        if (out_change_count) *out_change_count = rep.change_count;
        if (out_sync_flags) *out_sync_flags = rep.flags;
    }
    return st;
}

static inline pb_status_t pboard_client_clear(mach_port_t svc, const char *name,
                                              uint64_t *out_change_count) {
    pb_mach_req_t req;
    pb_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op = PB_OP_CLEAR;
    if (name) snprintf(req.name, sizeof(req.name), "%s", name);
    pb_status_t st = pboard_call(svc, &req, NULL, 0, &rep, NULL, NULL);
    if (st == PB_OK && out_change_count) {
        *out_change_count = rep.change_count;
    }
    return st;
}

static inline pb_status_t pboard_client_put_flavor(mach_port_t svc, const char *name,
                                                   uint64_t item_id, const char *uti,
                                                   const void *data, size_t data_len,
                                                   uint32_t flags) {
    pb_mach_req_t req;
    pb_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op = PB_OP_PUT_FLAVOR;
    req.item_id = item_id;
    req.flags = flags;
    if (name) snprintf(req.name, sizeof(req.name), "%s", name);
    if (uti) snprintf(req.uti, sizeof(req.uti), "%s", uti);
    return pboard_call(svc, &req, data, data_len, &rep, NULL, NULL);
}

static inline pb_status_t pboard_client_get_item_count(mach_port_t svc, const char *name,
                                                       uint32_t *out_count) {
    pb_mach_req_t req;
    pb_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op = PB_OP_GET_ITEM_COUNT;
    if (name) snprintf(req.name, sizeof(req.name), "%s", name);
    pb_status_t st = pboard_call(svc, &req, NULL, 0, &rep, NULL, NULL);
    if (st == PB_OK && out_count) *out_count = rep.u32_val;
    return st;
}

static inline pb_status_t pboard_client_get_item_id(mach_port_t svc, const char *name,
                                                    uint32_t index, uint64_t *out_item_id) {
    pb_mach_req_t req;
    pb_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op = PB_OP_GET_ITEM_ID;
    req.index = index;
    if (name) snprintf(req.name, sizeof(req.name), "%s", name);
    pb_status_t st = pboard_call(svc, &req, NULL, 0, &rep, NULL, NULL);
    if (st == PB_OK && out_item_id) *out_item_id = rep.item_id;
    return st;
}

static inline pb_status_t pboard_client_get_flavor_data(mach_port_t svc, const char *name,
                                                        uint64_t item_id, const char *uti,
                                                        uint8_t **out_data, size_t *out_len,
                                                        uint32_t *out_flags) {
    pb_mach_req_t req;
    pb_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op = PB_OP_GET_FLAVOR_DATA;
    req.item_id = item_id;
    if (name) snprintf(req.name, sizeof(req.name), "%s", name);
    if (uti) snprintf(req.uti, sizeof(req.uti), "%s", uti);
    pb_status_t st = pboard_call(svc, &req, NULL, 0, &rep, out_data, out_len);
    if (st == PB_OK && out_flags) *out_flags = rep.flags;
    return st;
}

static inline pb_status_t pboard_client_copy_flavors(mach_port_t svc, const char *name,
                                                     uint64_t item_id,
                                                     char ***out_utis, uint32_t *out_count) {
    if (out_utis) *out_utis = NULL;
    if (out_count) *out_count = 0;
    pb_mach_req_t req;
    pb_mach_rep_t rep;
    uint8_t *buf = NULL;
    size_t len = 0;
    memset(&req, 0, sizeof(req));
    req.op = PB_OP_COPY_FLAVORS;
    req.item_id = item_id;
    if (name) snprintf(req.name, sizeof(req.name), "%s", name);
    pb_status_t st = pboard_call(svc, &req, NULL, 0, &rep, &buf, &len);
    if (st != PB_OK) {
        free(buf);
        return st;
    }
    uint32_t count = rep.u32_val;
    if (count == 0 || !buf || len == 0) {
        free(buf);
        return PB_OK;
    }
    char **list = (char **)calloc(count, sizeof(char *));
    if (!list) {
        free(buf);
        return PB_ERR_NO_MEM;
    }
    uint32_t parsed = 0;
    size_t off = 0;
    while (off < len && parsed < count) {
        const char *s = (const char *)(buf + off);
        size_t slen = strnlen(s, len - off);
        char *dup = (char *)malloc(slen + 1);
        if (!dup) {
            for (uint32_t i = 0; i < parsed; i++) free(list[i]);
            free(list);
            free(buf);
            return PB_ERR_NO_MEM;
        }
        memcpy(dup, s, slen);
        dup[slen] = '\0';
        list[parsed++] = dup;
        off += slen + 1;
    }
    free(buf);
    if (out_utis) *out_utis = list;
    else {
        for (uint32_t i = 0; i < parsed; i++) free(list[i]);
        free(list);
    }
    if (out_count) *out_count = parsed;
    return PB_OK;
}

static inline pb_status_t pboard_client_register_promise_port(mach_port_t svc,
                                                              mach_port_t callback_recv_port) {
    if (svc == MACH_PORT_NULL || callback_recv_port == MACH_PORT_NULL) {
        return PB_ERR_INVALID_ARG;
    }
    mach_port_t reply_port = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(),
                                          MACH_PORT_RIGHT_RECEIVE, &reply_port);
    if (kr != KERN_SUCCESS) return PB_ERR_NO_MEM;

    pb_mach_reg_port_req_t req;
    memset(&req, 0, sizeof(req));
    req.hdr.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                        MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
                                       MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.hdr.msgh_size = sizeof(req);
    req.hdr.msgh_remote_port = svc;
    req.hdr.msgh_local_port = reply_port;
    req.hdr.msgh_id = PBOARD_MSG_ID_REG_PORT;
    req.body.msgh_descriptor_count = 1;
    req.callback_port.name = callback_recv_port;
    req.callback_port.disposition = MACH_MSG_TYPE_MAKE_SEND;
    req.callback_port.type = MACH_MSG_PORT_DESCRIPTOR;
    req.client_peer_id = (uint64_t)getpid();

    kr = mach_msg(&req.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                  sizeof(req), 0, MACH_PORT_NULL, 5000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
        return PB_ERR_PROMISE_FAILED;
    }

    pb_mach_rep_rcv_t rcv;
    memset(&rcv, 0, sizeof(rcv));
    kr = mach_msg(&rcv.msg.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  0, sizeof(rcv), reply_port, 5000, MACH_PORT_NULL);
    mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
    if (kr != KERN_SUCCESS) return PB_ERR_PROMISE_FAILED;
    return (pb_status_t)rcv.msg.status;
}

static inline pb_status_t pboard_client_set_drop_destination(mach_port_t svc,
                                                             const char *name,
                                                             const char *url_str) {
    pb_mach_req_t req;
    pb_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op = PB_OP_SET_DROP_DESTINATION;
    if (name) snprintf(req.name, sizeof(req.name), "%s", name);
    size_t len = url_str ? strlen(url_str) : 0;
    return pboard_call(svc, &req, url_str, len, &rep, NULL, NULL);
}

static inline pb_status_t pboard_client_get_drop_destination(mach_port_t svc,
                                                             const char *name,
                                                             char *out_url,
                                                             size_t out_cap) {
    if (!out_url || out_cap == 0) return PB_ERR_INVALID_ARG;
    out_url[0] = '\0';
    pb_mach_req_t req;
    pb_mach_rep_t rep;
    uint8_t *buf = NULL;
    size_t len = 0;
    memset(&req, 0, sizeof(req));
    req.op = PB_OP_GET_DROP_DESTINATION;
    if (name) snprintf(req.name, sizeof(req.name), "%s", name);
    pb_status_t st = pboard_call(svc, &req, NULL, 0, &rep, &buf, &len);
    if (st == PB_OK && buf && len > 0) {
        size_t copy_len = (len < out_cap - 1) ? len : (out_cap - 1);
        memcpy(out_url, buf, copy_len);
        out_url[copy_len] = '\0';
    }
    free(buf);
    return st;
}

#endif /* EDEN_PBOARD_PROTO_H */
