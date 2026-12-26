/* SPDX-License-Identifier: MPL-2.0
 *
 * ReportCrashMach.h: Pure-C Mach exception message parser and MIG reply builder
 * for com.apple.ReportCrash (host EXC_MASK_CORPSE_NOTIFY + Mach bootstrap
 * service for Crashpad/Breakpad handoff).
 *
 * Supports 64-bit MACH_EXCEPTION_CODES MIG routines:
 *   - 2405: mach_exception_raise (EXCEPTION_DEFAULT | MACH_EXCEPTION_CODES)
 *   - 2406: mach_exception_raise_state (EXCEPTION_STATE | MACH_EXCEPTION_CODES)
 *   - 2407: mach_exception_raise_state_identity
 *           (EXCEPTION_STATE_IDENTITY | MACH_EXCEPTION_CODES)
 */

#ifndef REPORTCRASH_MACH_H
#define REPORTCRASH_MACH_H

#include <mach/exception_types.h>
#include <mach/kern_return.h>
#include <mach/mach.h>
#include <mach/message.h>
#include <mach/mig_errors.h>
#include <mach/ndr.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define RC_MACH_EXC_RAISE_ID 2405
#define RC_MACH_EXC_RAISE_STATE_ID 2406
#define RC_MACH_EXC_RAISE_STATE_IDENTITY_ID 2407
#define RC_MACH_EXC_REPLY_OFFSET 100

#define RC_MACH_EXC_MAX_CODES 2u
#define RC_MACH_EXC_RCV_BUF_SIZE 2048u
#define RC_MACH_EXC_MAX_RCV_BUF_SIZE (64u * 1024u)
#define RC_MACH_EXC_MAX_STATE_WORDS 256u

#define RC_MACH_REPLY_BASE_SIZE                                                                    \
    (sizeof(mach_msg_header_t) + sizeof(NDR_record_t) + sizeof(kern_return_t))

/* Compute the receive buffer size needed after MACH_RCV_TOO_LARGE, including
 * trailer overhead and rejecting messages above RC_MACH_EXC_MAX_RCV_BUF_SIZE.
 * Returns 0 if reported_size is invalid, overflows, or exceeds the cap. */
static inline size_t rc_mach_compute_large_rcv_size(mach_msg_size_t reported_size,
                                                    size_t trailer_size) {
    if (reported_size < sizeof(mach_msg_header_t)) {
        return 0u;
    }
    if ((size_t)reported_size > RC_MACH_EXC_MAX_RCV_BUF_SIZE ||
        trailer_size > RC_MACH_EXC_MAX_RCV_BUF_SIZE - (size_t)reported_size) {
        return 0u;
    }
    size_t need = (size_t)reported_size + trailer_size;
    size_t aligned = (need + 7u) & ~(size_t)7u;
    if (aligned < need || aligned > RC_MACH_EXC_MAX_RCV_BUF_SIZE) {
        return need;
    }
    return aligned;
}

typedef struct rc_mach_exc_parsed {
    mach_msg_id_t msgh_id;
    mach_msg_bits_t msgh_bits;
    mach_port_t remote_port;
    mach_port_t local_port;
    mach_port_t thread_port;
    mach_port_t task_port;
    bool has_ports;
    exception_type_t exception;
    uint32_t code_count;
    int64_t code[RC_MACH_EXC_MAX_CODES];
    bool has_state;
    int32_t state_flavor;
    uint32_t state_count;
    uint32_t state[RC_MACH_EXC_MAX_STATE_WORDS];
} rc_mach_exc_parsed_t;

/* Extract received thread/task port send rights from a complex Mach message
 * with exactly 2 port descriptors (2405/2407). Messages with any other
 * descriptor count are rejected so callers destroy all descriptors via
 * mach_msg_destroy() without misparsing or leaking rights. */
static inline void rc_mach_extract_ports(const uint8_t *bytes, size_t msg_len,
                                         mach_msg_bits_t msgh_bits, mach_port_t *out_thread,
                                         mach_port_t *out_task, bool *out_has_ports) {
    *out_thread = MACH_PORT_NULL;
    *out_task = MACH_PORT_NULL;
    *out_has_ports = false;

    if ((msgh_bits & MACH_MSGH_BITS_COMPLEX) == 0) {
        return;
    }

    size_t body_off = sizeof(mach_msg_header_t);
    if (msg_len < body_off + sizeof(mach_msg_body_t)) {
        return;
    }

    mach_msg_body_t body;
    memcpy(&body, bytes + body_off, sizeof(body));
    if (body.msgh_descriptor_count != 2u) {
        return;
    }

    size_t desc_off = body_off + sizeof(mach_msg_body_t);
    if (msg_len < desc_off + 2u * sizeof(mach_msg_port_descriptor_t)) {
        return;
    }

    mach_msg_port_descriptor_t th_desc;
    mach_msg_port_descriptor_t task_desc;
    memcpy(&th_desc, bytes + desc_off, sizeof(th_desc));
    memcpy(&task_desc, bytes + desc_off + sizeof(th_desc), sizeof(task_desc));

    if (th_desc.type == MACH_MSG_PORT_DESCRIPTOR && task_desc.type == MACH_MSG_PORT_DESCRIPTOR) {
        *out_thread = th_desc.name;
        *out_task = task_desc.name;
        *out_has_ports = true;
    }
}

/* Parse a received 64-bit mach_exc MIG request (2405, 2406, or 2407).
 * Always populates header metadata and any received port descriptors in *out
 * when a valid header is present, even if parsing returns false. */
static inline bool rc_mach_parse_exc_msg(const void *buf, size_t buf_len,
                                         rc_mach_exc_parsed_t *out) {
    if (!buf || !out) {
        return false;
    }
    memset(out, 0, sizeof(*out));

    if (buf_len < sizeof(mach_msg_header_t)) {
        return false;
    }

    const uint8_t *bytes = (const uint8_t *)buf;
    mach_msg_header_t hdr;
    memcpy(&hdr, bytes, sizeof(hdr));

    if (hdr.msgh_size < sizeof(mach_msg_header_t) || hdr.msgh_size > buf_len) {
        return false;
    }

    size_t msg_len = (size_t)hdr.msgh_size;
    out->msgh_id = hdr.msgh_id;
    out->msgh_bits = hdr.msgh_bits;
    out->remote_port = hdr.msgh_remote_port;
    out->local_port = hdr.msgh_local_port;

    rc_mach_extract_ports(bytes, msg_len, hdr.msgh_bits, &out->thread_port, &out->task_port,
                          &out->has_ports);

    size_t off = 0;
    bool expect_state = false;

    switch (hdr.msgh_id) {
    case RC_MACH_EXC_RAISE_ID:
        if (!out->has_ports) {
            return false;
        }
        off = sizeof(mach_msg_header_t) + sizeof(mach_msg_body_t) +
              2u * sizeof(mach_msg_port_descriptor_t);
        break;
    case RC_MACH_EXC_RAISE_STATE_ID:
        if ((hdr.msgh_bits & MACH_MSGH_BITS_COMPLEX) != 0) {
            return false;
        }
        off = sizeof(mach_msg_header_t);
        expect_state = true;
        break;
    case RC_MACH_EXC_RAISE_STATE_IDENTITY_ID:
        if (!out->has_ports) {
            return false;
        }
        off = sizeof(mach_msg_header_t) + sizeof(mach_msg_body_t) +
              2u * sizeof(mach_msg_port_descriptor_t);
        expect_state = true;
        break;
    default:
        return false;
    }

    size_t fixed_need =
        sizeof(NDR_record_t) + sizeof(exception_type_t) + sizeof(mach_msg_type_number_t);
    if (off > msg_len || msg_len - off < fixed_need) {
        return false;
    }

    off += sizeof(NDR_record_t);

    exception_type_t exc = 0;
    mach_msg_type_number_t code_cnt = 0;
    memcpy(&exc, bytes + off, sizeof(exc));
    off += sizeof(exc);
    memcpy(&code_cnt, bytes + off, sizeof(code_cnt));
    off += sizeof(code_cnt);

    if (code_cnt > RC_MACH_EXC_MAX_CODES) {
        return false;
    }

    size_t codes_bytes = (size_t)code_cnt * sizeof(int64_t);
    if (msg_len - off < codes_bytes) {
        return false;
    }
    if (codes_bytes > 0) {
        memcpy(out->code, bytes + off, codes_bytes);
        off += codes_bytes;
    }

    out->exception = exc;
    out->code_count = (uint32_t)code_cnt;

    if (expect_state) {
        size_t state_hdr_need = sizeof(int32_t) + sizeof(mach_msg_type_number_t);
        if (msg_len - off < state_hdr_need) {
            return false;
        }

        int32_t flavor = 0;
        mach_msg_type_number_t state_cnt = 0;
        memcpy(&flavor, bytes + off, sizeof(flavor));
        off += sizeof(flavor);
        memcpy(&state_cnt, bytes + off, sizeof(state_cnt));
        off += sizeof(state_cnt);

        if (state_cnt > RC_MACH_EXC_MAX_STATE_WORDS) {
            return false;
        }

        size_t state_bytes = (size_t)state_cnt * sizeof(uint32_t);
        if (msg_len - off < state_bytes) {
            return false;
        }
        if (state_bytes > 0) {
            memcpy(out->state, bytes + off, state_bytes);
        }

        out->has_state = true;
        out->state_flavor = flavor;
        out->state_count = (uint32_t)state_cnt;
    }

    return true;
}

/* Build a MIG reply message (msgh_id = req->msgh_id + 100) into reply_buf.
 * For 2406/2407 with ret_code == KERN_SUCCESS, includes flavor + new_stateCnt
 * + echoed thread state so Crashpad/XNU state-returning callers succeed. */
static inline bool rc_mach_build_exc_reply(const rc_mach_exc_parsed_t *req, kern_return_t ret_code,
                                           void *reply_buf, size_t reply_cap,
                                           mach_msg_size_t *out_size) {
    if (!req || !reply_buf || !out_size) {
        return false;
    }
    *out_size = 0;

    if (req->remote_port == MACH_PORT_NULL) {
        return false;
    }

    bool include_state =
        (ret_code == KERN_SUCCESS) && (req->msgh_id == RC_MACH_EXC_RAISE_STATE_ID ||
                                       req->msgh_id == RC_MACH_EXC_RAISE_STATE_IDENTITY_ID);

    uint32_t state_words = 0;
    if (include_state && req->has_state) {
        if (req->state_count > RC_MACH_EXC_MAX_STATE_WORDS) {
            return false;
        }
        state_words = req->state_count;
    }

    size_t total_size = RC_MACH_REPLY_BASE_SIZE;
    if (include_state) {
        total_size += sizeof(int32_t) + sizeof(mach_msg_type_number_t) +
                      (size_t)state_words * sizeof(uint32_t);
    }

    if (total_size > reply_cap) {
        return false;
    }

    uint8_t *out = (uint8_t *)reply_buf;
    memset(out, 0, total_size);

    mach_msg_header_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSGH_BITS_REMOTE(req->msgh_bits), 0);
    hdr.msgh_size = (mach_msg_size_t)total_size;
    hdr.msgh_remote_port = req->remote_port;
    hdr.msgh_local_port = MACH_PORT_NULL;
    hdr.msgh_id = req->msgh_id + RC_MACH_EXC_REPLY_OFFSET;

    size_t off = 0;
    memcpy(out + off, &hdr, sizeof(hdr));
    off += sizeof(hdr);

    NDR_record_t ndr = NDR_record;
    memcpy(out + off, &ndr, sizeof(ndr));
    off += sizeof(ndr);

    memcpy(out + off, &ret_code, sizeof(ret_code));
    off += sizeof(ret_code);

    if (include_state) {
        int32_t flavor = req->has_state ? req->state_flavor : THREAD_STATE_NONE;
        mach_msg_type_number_t new_state_cnt = (mach_msg_type_number_t)state_words;
        memcpy(out + off, &flavor, sizeof(flavor));
        off += sizeof(flavor);
        memcpy(out + off, &new_state_cnt, sizeof(new_state_cnt));
        off += sizeof(new_state_cnt);
        if (state_words > 0) {
            memcpy(out + off, req->state, (size_t)state_words * sizeof(uint32_t));
        }
    }

    *out_size = (mach_msg_size_t)total_size;
    return true;
}

typedef struct rc_mach_rcv_opts {
    mach_msg_option_t extra_rcv_opts;
    mach_msg_timeout_t rcv_timeout;
    /* Optional allocator override for testing allocation-failure / drain paths.
     * When NULL, malloc() is used. Non-NULL returns must be free()-compatible. */
    void *(*alloc_fn)(size_t size, void *ctx);
    void *alloc_ctx;
} rc_mach_rcv_opts_t;

typedef struct rc_mach_rcv_result {
    uint8_t *msg_buf;
    mach_msg_header_t *msg_hdr;
    size_t msg_buf_cap;
    bool heap_allocated;
    bool drained_oversized;
    bool large_rcv_failed;
    mach_port_t target_port;
    mach_msg_size_t reported_size;
    size_t large_rcv_size;
    kern_return_t kr;
    kern_return_t drain_kr;
} rc_mach_rcv_result_t;

static inline void rc_mach_rcv_result_cleanup(rc_mach_rcv_result_t *res) {
    if (!res) {
        return;
    }
    if (res->heap_allocated && res->msg_buf != NULL) {
        free(res->msg_buf);
    }
    res->msg_buf = NULL;
    res->msg_hdr = NULL;
    res->msg_buf_cap = 0u;
    res->heap_allocated = false;
}

/* Receive a Mach message from port_set using inline_buf for normal messages,
 * dynamically reallocating up to RC_MACH_EXC_MAX_RCV_BUF_SIZE on
 * MACH_RCV_TOO_LARGE, and draining only the identified target_port when the
 * message exceeds the cap or allocation fails. If the drain receive dequeues a
 * normal-sized message (dkr == KERN_SUCCESS), preserve and return it. */
static inline kern_return_t
rc_mach_rcv_port_set_msg(mach_port_t port_set, mach_msg_header_t *inline_buf, size_t inline_cap,
                         const rc_mach_rcv_opts_t *opts, rc_mach_rcv_result_t *out) {
    if (!inline_buf || !out || inline_cap < sizeof(mach_msg_header_t) ||
        inline_cap > (size_t)UINT32_MAX) {
        if (out) {
            memset(out, 0, sizeof(*out));
            out->kr = KERN_INVALID_ARGUMENT;
        }
        return KERN_INVALID_ARGUMENT;
    }

    memset(out, 0, sizeof(*out));

    mach_msg_option_t extra_opts = opts ? opts->extra_rcv_opts : 0;
    mach_msg_timeout_t timeout = opts ? opts->rcv_timeout : MACH_MSG_TIMEOUT_NONE;

    uint8_t *ibuf = (uint8_t *)inline_buf;
    memset(ibuf, 0, inline_cap);
    inline_buf->msgh_size = (mach_msg_size_t)inline_cap;
    inline_buf->msgh_local_port = port_set;

    kern_return_t kr =
        mach_msg(inline_buf, MACH_RCV_MSG | MACH_RCV_LARGE | MACH_RCV_LARGE_IDENTITY | extra_opts,
                 0, (mach_msg_size_t)inline_cap, port_set, timeout, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        out->msg_buf = ibuf;
        out->msg_hdr = inline_buf;
        out->msg_buf_cap = inline_cap;
        out->heap_allocated = false;
        out->target_port = inline_buf->msgh_local_port;
        out->kr = KERN_SUCCESS;
        return KERN_SUCCESS;
    }

    if (kr != MACH_RCV_TOO_LARGE) {
        out->kr = kr;
        return kr;
    }

    mach_msg_size_t reported_size = inline_buf->msgh_size;
    mach_port_t target_port =
        MACH_PORT_VALID(inline_buf->msgh_local_port) ? inline_buf->msgh_local_port : port_set;
    out->reported_size = reported_size;
    out->target_port = target_port;

    size_t need = rc_mach_compute_large_rcv_size(reported_size, MAX_TRAILER_SIZE);
    uint8_t *dyn_buf = NULL;
    if (need > 0u) {
        dyn_buf = (opts && opts->alloc_fn) ? (uint8_t *)opts->alloc_fn(need, opts->alloc_ctx)
                                           : (uint8_t *)malloc(need);
    }

    if (dyn_buf != NULL) {
        memset(dyn_buf, 0, need);
        mach_msg_header_t *dhdr = (mach_msg_header_t *)(void *)dyn_buf;
        dhdr->msgh_size = (mach_msg_size_t)need;
        dhdr->msgh_local_port = target_port;
        kr = mach_msg(dhdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, (mach_msg_size_t)need, target_port,
                      0, MACH_PORT_NULL);
        if (kr == KERN_SUCCESS) {
            out->msg_buf = dyn_buf;
            out->msg_hdr = dhdr;
            out->msg_buf_cap = need;
            out->heap_allocated = true;
            out->kr = KERN_SUCCESS;
            return KERN_SUCCESS;
        }
        free(dyn_buf);
        out->large_rcv_failed = true;
        out->large_rcv_size = need;
        out->kr = kr;
        return kr;
    }

    /* Exceeds cap or allocation failed: drain only target_port without
     * MACH_RCV_LARGE so the kernel dequeues and destroys the oversized
     * message instead of spinning forever or dropping another port's
     * valid message. If a normal-sized message was dequeued instead
     * (dkr == KERN_SUCCESS), preserve and return it. */
    memset(ibuf, 0, inline_cap);
    inline_buf->msgh_size = (mach_msg_size_t)inline_cap;
    inline_buf->msgh_local_port = target_port;
    kern_return_t dkr = mach_msg(inline_buf, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
                                 (mach_msg_size_t)inline_cap, target_port, 0, MACH_PORT_NULL);
    out->drain_kr = dkr;
    if (dkr == KERN_SUCCESS) {
        out->msg_buf = ibuf;
        out->msg_hdr = inline_buf;
        out->msg_buf_cap = inline_cap;
        out->heap_allocated = false;
        out->drained_oversized = false;
        out->kr = KERN_SUCCESS;
        return KERN_SUCCESS;
    }

    out->drained_oversized = true;
    out->kr = MACH_RCV_TOO_LARGE;
    return MACH_RCV_TOO_LARGE;
}

/* Select the faulting thread index from a task_threads() snapshot.
 * Priority:
 *   1. Thread whose Mach thread_id matches kcdata TASK_CRASHINFO_CRASHED_THREADID
 *      (crashed_tid != 0).
 *   2. Thread whose Mach port matches the EXC_CORPSE_NOTIFY thread_port.
 *   3. Thread 0 if any threads exist, otherwise -1.
 */
static inline int32_t rc_select_faulting_thread(const uint64_t *tids, const mach_port_t *ports,
                                                uint32_t nthreads, uint64_t crashed_tid,
                                                mach_port_t thread_port) {
    if (crashed_tid != 0 && tids != NULL) {
        for (uint32_t t = 0; t < nthreads; t++) {
            if (tids[t] == crashed_tid) {
                return (int32_t)t;
            }
        }
    }
    if (MACH_PORT_VALID(thread_port) && ports != NULL) {
        for (uint32_t t = 0; t < nthreads; t++) {
            if (ports[t] == thread_port) {
                return (int32_t)t;
            }
        }
    }
    return nthreads > 0 ? 0 : -1;
}

#endif /* REPORTCRASH_MACH_H */
