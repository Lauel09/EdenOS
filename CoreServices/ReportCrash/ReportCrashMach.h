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

#endif /* REPORTCRASH_MACH_H */
