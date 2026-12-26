/* SPDX-License-Identifier: MPL-2.0
 *
 * reportcrash_mach_test.c:
 * Host ASan/UBSan unit test exercising the real production
 * CoreServices/ReportCrash/ReportCrashMach.h header (no shadow model).
 */

#include "../../../../CoreServices/ReportCrash/ReportCrashMach.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fails = 0;

static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond) {
        g_fails++;
    }
}

static size_t build_wire_exc_msg(uint8_t *buf, size_t cap, mach_msg_id_t msg_id,
                                 mach_port_t remote_port, mach_port_t thread_port,
                                 mach_port_t task_port, exception_type_t exc, uint32_t code_cnt,
                                 const int64_t *codes, bool with_state, int32_t flavor,
                                 uint32_t state_cnt, const uint32_t *state) {
    bool complex =
        (msg_id == RC_MACH_EXC_RAISE_ID || msg_id == RC_MACH_EXC_RAISE_STATE_IDENTITY_ID);
    memset(buf, 0, cap);

    size_t off = sizeof(mach_msg_header_t);
    if (complex) {
        mach_msg_body_t body;
        body.msgh_descriptor_count = 2;
        memcpy(buf + off, &body, sizeof(body));
        off += sizeof(body);

        mach_msg_port_descriptor_t d_th;
        memset(&d_th, 0, sizeof(d_th));
        d_th.name = thread_port;
        d_th.disposition = MACH_MSG_TYPE_PORT_SEND;
        d_th.type = MACH_MSG_PORT_DESCRIPTOR;
        memcpy(buf + off, &d_th, sizeof(d_th));
        off += sizeof(d_th);

        mach_msg_port_descriptor_t d_task;
        memset(&d_task, 0, sizeof(d_task));
        d_task.name = task_port;
        d_task.disposition = MACH_MSG_TYPE_PORT_SEND;
        d_task.type = MACH_MSG_PORT_DESCRIPTOR;
        memcpy(buf + off, &d_task, sizeof(d_task));
        off += sizeof(d_task);
    }

    NDR_record_t ndr = NDR_record;
    memcpy(buf + off, &ndr, sizeof(ndr));
    off += sizeof(ndr);

    memcpy(buf + off, &exc, sizeof(exc));
    off += sizeof(exc);

    mach_msg_type_number_t cc = (mach_msg_type_number_t)code_cnt;
    memcpy(buf + off, &cc, sizeof(cc));
    off += sizeof(cc);

    if (code_cnt > 0 && codes != NULL) {
        size_t cb = (size_t)code_cnt * sizeof(int64_t);
        memcpy(buf + off, codes, cb);
        off += cb;
    }

    if (with_state) {
        memcpy(buf + off, &flavor, sizeof(flavor));
        off += sizeof(flavor);

        mach_msg_type_number_t sc = (mach_msg_type_number_t)state_cnt;
        memcpy(buf + off, &sc, sizeof(sc));
        off += sizeof(sc);

        if (state_cnt > 0 && state != NULL) {
            size_t sb = (size_t)state_cnt * sizeof(uint32_t);
            memcpy(buf + off, state, sb);
            off += sb;
        }
    }

    mach_msg_header_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.msgh_bits = (complex ? MACH_MSGH_BITS_COMPLEX : 0u) |
                    MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, MACH_MSG_TYPE_PORT_SEND);
    hdr.msgh_size = (mach_msg_size_t)off;
    hdr.msgh_remote_port = remote_port;
    hdr.msgh_local_port = (mach_port_t)0x101u;
    hdr.msgh_id = msg_id;
    memcpy(buf, &hdr, sizeof(hdr));

    return off;
}

static void test_valid_2405(void) {
    uint8_t wire[RC_MACH_EXC_RCV_BUF_SIZE];
    int64_t codes[2] = {0x0b000001LL, 0x00000000deadbeefLL};
    size_t len = build_wire_exc_msg(wire, sizeof(wire), RC_MACH_EXC_RAISE_ID, (mach_port_t)0x2001u,
                                    (mach_port_t)0x3001u, (mach_port_t)0x4001u, EXC_BAD_ACCESS, 2,
                                    codes, false, 0, 0, NULL);

    rc_mach_exc_parsed_t p;
    bool ok = rc_mach_parse_exc_msg(wire, sizeof(wire), &p);
    check("2405-parse-ok", ok);
    check("2405-msgh-id", p.msgh_id == 2405);
    check("2405-has-ports", p.has_ports);
    check("2405-thread-port", p.thread_port == (mach_port_t)0x3001u);
    check("2405-task-port", p.task_port == (mach_port_t)0x4001u);
    check("2405-exception", p.exception == EXC_BAD_ACCESS);
    check("2405-codes", p.code_count == 2u && p.code[0] == codes[0] && p.code[1] == codes[1]);
    check("2405-no-state", !p.has_state);
    check("2405-wire-fits-2048", len < RC_MACH_EXC_RCV_BUF_SIZE);

    uint8_t rep[RC_MACH_EXC_RCV_BUF_SIZE];
    mach_msg_size_t rep_sz = 0;
    bool rok = rc_mach_build_exc_reply(&p, KERN_SUCCESS, rep, sizeof(rep), &rep_sz);
    check("2405-reply-ok", rok && rep_sz == (mach_msg_size_t)RC_MACH_REPLY_BASE_SIZE);

    mach_msg_header_t rhdr;
    kern_return_t rcode = KERN_FAILURE;
    memcpy(&rhdr, rep, sizeof(rhdr));
    memcpy(&rcode, rep + sizeof(mach_msg_header_t) + sizeof(NDR_record_t), sizeof(rcode));
    check("2405-reply-id-2505", rhdr.msgh_id == 2505);
    check("2405-reply-retcode", rcode == KERN_SUCCESS);
    check("2405-reply-remote", rhdr.msgh_remote_port == (mach_port_t)0x2001u);
}

static void test_valid_2406(void) {
    uint8_t wire[RC_MACH_EXC_RCV_BUF_SIZE];
    int64_t codes[2] = {1LL, 0x1234LL};
    uint32_t state[68];
    for (uint32_t i = 0; i < 68u; i++) {
        state[i] = 0xA5000000u + i;
    }

    size_t len = build_wire_exc_msg(wire, sizeof(wire), RC_MACH_EXC_RAISE_STATE_ID,
                                    (mach_port_t)0x2002u, MACH_PORT_NULL, MACH_PORT_NULL,
                                    EXC_BAD_INSTRUCTION, 2, codes, true, 6, 68u, state);
    check("2406-wire-fits-2048", len < RC_MACH_EXC_RCV_BUF_SIZE);

    rc_mach_exc_parsed_t p;
    bool ok = rc_mach_parse_exc_msg(wire, sizeof(wire), &p);
    check("2406-parse-ok", ok);
    check("2406-no-ports",
          !p.has_ports && p.thread_port == MACH_PORT_NULL && p.task_port == MACH_PORT_NULL);
    check("2406-has-state", p.has_state && p.state_flavor == 6 && p.state_count == 68u);
    check("2406-state-words", p.state[0] == 0xA5000000u && p.state[67] == 0xA5000043u);

    uint8_t rep[RC_MACH_EXC_RCV_BUF_SIZE];
    mach_msg_size_t rep_sz = 0;
    bool rok = rc_mach_build_exc_reply(&p, KERN_SUCCESS, rep, sizeof(rep), &rep_sz);
    size_t expect_sz = RC_MACH_REPLY_BASE_SIZE + sizeof(int32_t) + sizeof(mach_msg_type_number_t) +
                       68u * sizeof(uint32_t);
    check("2406-reply-ok", rok && rep_sz == (mach_msg_size_t)expect_sz);

    mach_msg_header_t rhdr;
    int32_t rflavor = 0;
    mach_msg_type_number_t rcnt = 0;
    uint32_t rlast = 0;
    memcpy(&rhdr, rep, sizeof(rhdr));
    memcpy(&rflavor, rep + RC_MACH_REPLY_BASE_SIZE, sizeof(rflavor));
    memcpy(&rcnt, rep + RC_MACH_REPLY_BASE_SIZE + sizeof(int32_t), sizeof(rcnt));
    memcpy(&rlast, rep + expect_sz - sizeof(uint32_t), sizeof(rlast));
    check("2406-reply-id-2506", rhdr.msgh_id == 2506);
    check("2406-reply-state-echo", rflavor == 6 && rcnt == 68u && rlast == 0xA5000043u);
}

static void test_valid_2407(void) {
    uint8_t wire[RC_MACH_EXC_RCV_BUF_SIZE];
    int64_t codes[1] = {0x42LL};
    uint32_t state[42];
    for (uint32_t i = 0; i < 42u; i++) {
        state[i] = 0x5A000000u + i;
    }

    size_t len = build_wire_exc_msg(wire, sizeof(wire), RC_MACH_EXC_RAISE_STATE_IDENTITY_ID,
                                    (mach_port_t)0x2003u, (mach_port_t)0x3003u,
                                    (mach_port_t)0x4003u, EXC_CRASH, 1, codes, true, 4, 42u, state);
    check("2407-wire-fits-2048", len < RC_MACH_EXC_RCV_BUF_SIZE);

    rc_mach_exc_parsed_t p;
    bool ok = rc_mach_parse_exc_msg(wire, sizeof(wire), &p);
    check("2407-parse-ok", ok);
    check("2407-ports", p.has_ports && p.thread_port == (mach_port_t)0x3003u &&
                            p.task_port == (mach_port_t)0x4003u);
    check("2407-codes", p.code_count == 1u && p.code[0] == 0x42LL && p.code[1] == 0LL);
    check("2407-state",
          p.has_state && p.state_flavor == 4 && p.state_count == 42u && p.state[41] == 0x5A000029u);

    uint8_t rep[RC_MACH_EXC_RCV_BUF_SIZE];
    mach_msg_size_t rep_sz = 0;
    bool rok = rc_mach_build_exc_reply(&p, KERN_SUCCESS, rep, sizeof(rep), &rep_sz);
    mach_msg_header_t rhdr;
    memcpy(&rhdr, rep, sizeof(rhdr));
    check("2407-reply-id-2507", rok && rhdr.msgh_id == 2507);

    /* Error reply on 2407 must be compact 36-byte MIG error reply */
    mach_msg_size_t err_sz = 0;
    bool eok = rc_mach_build_exc_reply(&p, KERN_FAILURE, rep, sizeof(rep), &err_sz);
    kern_return_t erc = KERN_SUCCESS;
    memcpy(&erc, rep + sizeof(mach_msg_header_t) + sizeof(NDR_record_t), sizeof(erc));
    check("2407-error-reply-compact",
          eok && err_sz == (mach_msg_size_t)RC_MACH_REPLY_BASE_SIZE && erc == KERN_FAILURE);
}

static void test_invalid_and_port_extraction(void) {
    rc_mach_exc_parsed_t p;

    /* NULL / short buffer */
    check("null-buf-rejected", !rc_mach_parse_exc_msg(NULL, 64, &p));
    uint8_t tiny[8] = {0};
    check("tiny-buf-rejected", !rc_mach_parse_exc_msg(tiny, sizeof(tiny), &p));

    /* Unknown msgh_id -> parse false, MIG_BAD_ID reply still buildable */
    uint8_t wire[RC_MACH_EXC_RCV_BUF_SIZE];
    int64_t codes[2] = {0, 0};
    (void)build_wire_exc_msg(wire, sizeof(wire), 9999, (mach_port_t)0x2009u, MACH_PORT_NULL,
                             MACH_PORT_NULL, EXC_CRASH, 2, codes, false, 0, 0, NULL);
    check("unknown-id-rejected", !rc_mach_parse_exc_msg(wire, sizeof(wire), &p));
    uint8_t rep[128];
    mach_msg_size_t rep_sz = 0;
    bool rok = rc_mach_build_exc_reply(&p, MIG_BAD_ID, rep, sizeof(rep), &rep_sz);
    mach_msg_header_t rhdr;
    kern_return_t rcode = KERN_SUCCESS;
    memcpy(&rhdr, rep, sizeof(rhdr));
    memcpy(&rcode, rep + sizeof(mach_msg_header_t) + sizeof(NDR_record_t), sizeof(rcode));
    check("unknown-id-mig-bad-id-reply", rok && rhdr.msgh_id == 10099 && rcode == MIG_BAD_ID &&
                                             rep_sz == (mach_msg_size_t)RC_MACH_REPLY_BASE_SIZE);

    /* Truncated 2405 AFTER port descriptors: parse must fail, BUT ports must still be extracted */
    (void)build_wire_exc_msg(wire, sizeof(wire), RC_MACH_EXC_RAISE_ID, (mach_port_t)0x2010u,
                             (mach_port_t)0x3010u, (mach_port_t)0x4010u, EXC_CRASH, 2, codes, false,
                             0, 0, NULL);
    mach_msg_header_t hdr;
    memcpy(&hdr, wire, sizeof(hdr));
    hdr.msgh_size = (mach_msg_size_t)(sizeof(mach_msg_header_t) + sizeof(mach_msg_body_t) +
                                      2u * sizeof(mach_msg_port_descriptor_t) + 4u);
    memcpy(wire, &hdr, sizeof(hdr));
    check("truncated-2405-rejected", !rc_mach_parse_exc_msg(wire, sizeof(wire), &p));
    check("truncated-2405-ports-extracted", p.has_ports && p.thread_port == (mach_port_t)0x3010u &&
                                                p.task_port == (mach_port_t)0x4010u);

    /* Excessive codeCnt > 2 */
    (void)build_wire_exc_msg(wire, sizeof(wire), RC_MACH_EXC_RAISE_ID, (mach_port_t)0x2011u,
                             (mach_port_t)0x3011u, (mach_port_t)0x4011u, EXC_CRASH, 2, codes, false,
                             0, 0, NULL);
    mach_msg_type_number_t bad_cc = 99u;
    size_t cc_off = sizeof(mach_msg_header_t) + sizeof(mach_msg_body_t) +
                    2u * sizeof(mach_msg_port_descriptor_t) + sizeof(NDR_record_t) +
                    sizeof(exception_type_t);
    memcpy(wire + cc_off, &bad_cc, sizeof(bad_cc));
    check("bad-codecnt-rejected", !rc_mach_parse_exc_msg(wire, sizeof(wire), &p));

    /* Reply with MACH_PORT_NULL remote_port or undersized buffer rejected */
    p.remote_port = MACH_PORT_NULL;
    check("null-remote-reply-rejected",
          !rc_mach_build_exc_reply(&p, KERN_SUCCESS, rep, sizeof(rep), &rep_sz));
    p.remote_port = (mach_port_t)0x2012u;
    check("small-reply-buf-rejected",
          !rc_mach_build_exc_reply(&p, KERN_SUCCESS, rep, 16u, &rep_sz));

    check("rcv-buf-size-2048", RC_MACH_EXC_RCV_BUF_SIZE == 2048u);
}

static void test_descriptor_counts_and_oversized(void) {
    rc_mach_exc_parsed_t p;
    uint8_t wire[RC_MACH_EXC_RCV_BUF_SIZE];
    int64_t codes[2] = {0x11LL, 0x22LL};

    /* descriptor_count == 1 must be rejected for 2405 and 2407 */
    (void)build_wire_exc_msg(wire, sizeof(wire), RC_MACH_EXC_RAISE_ID, (mach_port_t)0x2020u,
                             (mach_port_t)0x3020u, (mach_port_t)0x4020u, EXC_CRASH, 2, codes, false,
                             0, 0, NULL);
    mach_msg_body_t body1;
    body1.msgh_descriptor_count = 1u;
    memcpy(wire + sizeof(mach_msg_header_t), &body1, sizeof(body1));
    check("desc-count-1-2405-rejected", !rc_mach_parse_exc_msg(wire, sizeof(wire), &p));
    check("desc-count-1-2405-no-ports",
          !p.has_ports && p.thread_port == MACH_PORT_NULL && p.task_port == MACH_PORT_NULL);

    /* descriptor_count == 3 must be rejected (no misparse of 3rd descriptor) */
    uint8_t wire3[RC_MACH_EXC_RCV_BUF_SIZE];
    memset(wire3, 0, sizeof(wire3));
    size_t off = sizeof(mach_msg_header_t);
    mach_msg_body_t body3;
    body3.msgh_descriptor_count = 3u;
    memcpy(wire3 + off, &body3, sizeof(body3));
    off += sizeof(body3);
    for (uint32_t i = 0; i < 3u; i++) {
        mach_msg_port_descriptor_t d;
        memset(&d, 0, sizeof(d));
        d.name = (mach_port_t)(0x5000u + i);
        d.disposition = MACH_MSG_TYPE_PORT_SEND;
        d.type = MACH_MSG_PORT_DESCRIPTOR;
        memcpy(wire3 + off, &d, sizeof(d));
        off += sizeof(d);
    }
    NDR_record_t ndr = NDR_record;
    memcpy(wire3 + off, &ndr, sizeof(ndr));
    off += sizeof(ndr);
    exception_type_t exc = EXC_CRASH;
    memcpy(wire3 + off, &exc, sizeof(exc));
    off += sizeof(exc);
    mach_msg_type_number_t cc = 2u;
    memcpy(wire3 + off, &cc, sizeof(cc));
    off += sizeof(cc);
    memcpy(wire3 + off, codes, sizeof(codes));
    off += sizeof(codes);

    mach_msg_header_t hdr3;
    memset(&hdr3, 0, sizeof(hdr3));
    hdr3.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                     MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, MACH_MSG_TYPE_PORT_SEND);
    hdr3.msgh_size = (mach_msg_size_t)off;
    hdr3.msgh_remote_port = (mach_port_t)0x2021u;
    hdr3.msgh_local_port = (mach_port_t)0x101u;
    hdr3.msgh_id = RC_MACH_EXC_RAISE_ID;
    memcpy(wire3, &hdr3, sizeof(hdr3));

    check("desc-count-3-2405-rejected", !rc_mach_parse_exc_msg(wire3, sizeof(wire3), &p));
    check("desc-count-3-2405-no-ports",
          !p.has_ports && p.thread_port == MACH_PORT_NULL && p.task_port == MACH_PORT_NULL);

    hdr3.msgh_id = RC_MACH_EXC_RAISE_STATE_IDENTITY_ID;
    memcpy(wire3, &hdr3, sizeof(hdr3));
    check("desc-count-3-2407-rejected", !rc_mach_parse_exc_msg(wire3, sizeof(wire3), &p));
    check("desc-count-3-2407-no-ports",
          !p.has_ports && p.thread_port == MACH_PORT_NULL && p.task_port == MACH_PORT_NULL);

    /* Oversized message sizing helper (MACH_RCV_TOO_LARGE handling) */
    size_t sz_4k = rc_mach_compute_large_rcv_size(4096u, MAX_TRAILER_SIZE);
    check("oversized-4k-valid",
          sz_4k >= 4096u + MAX_TRAILER_SIZE && sz_4k <= RC_MACH_EXC_MAX_RCV_BUF_SIZE);

    mach_msg_size_t max_payload =
        (mach_msg_size_t)(RC_MACH_EXC_MAX_RCV_BUF_SIZE - MAX_TRAILER_SIZE);
    size_t sz_cap = rc_mach_compute_large_rcv_size(max_payload, MAX_TRAILER_SIZE);
    check("oversized-at-cap-valid", sz_cap == RC_MACH_EXC_MAX_RCV_BUF_SIZE);

    size_t sz_over = rc_mach_compute_large_rcv_size(max_payload + 1u, MAX_TRAILER_SIZE);
    check("oversized-above-cap-rejected", sz_over == 0u);

    size_t sz_huge = rc_mach_compute_large_rcv_size(UINT32_MAX, MAX_TRAILER_SIZE);
    check("oversized-uint32max-rejected", sz_huge == 0u);

    size_t sz_tiny = rc_mach_compute_large_rcv_size(4u, MAX_TRAILER_SIZE);
    check("oversized-tiny-rejected", sz_tiny == 0u);

    /* Valid 2405 message inside a >2048-byte dynamically-sized receive buffer */
    uint8_t big_wire[4096];
    size_t base_len = build_wire_exc_msg(
        big_wire, sizeof(big_wire), RC_MACH_EXC_RAISE_ID, (mach_port_t)0x2030u,
        (mach_port_t)0x3030u, (mach_port_t)0x4030u, EXC_BAD_ACCESS, 2, codes, false, 0, 0, NULL);
    mach_msg_header_t big_hdr;
    memcpy(&big_hdr, big_wire, sizeof(big_hdr));
    big_hdr.msgh_size = 3072u;
    memcpy(big_wire, &big_hdr, sizeof(big_hdr));
    check("oversized-wire-parse-ok",
          base_len < 3072u && rc_mach_parse_exc_msg(big_wire, sizeof(big_wire), &p));
    check("oversized-wire-ports", p.has_ports && p.thread_port == (mach_port_t)0x3030u &&
                                      p.task_port == (mach_port_t)0x4030u &&
                                      p.exception == EXC_BAD_ACCESS);
}

static kern_return_t send_sized_msg(mach_port_t dst, size_t msg_size, mach_msg_id_t msg_id,
                                    uint64_t tail_sentinel) {
    uint8_t *buf = calloc(1, msg_size);
    if (!buf) {
        return KERN_RESOURCE_SHORTAGE;
    }
    mach_msg_header_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
    hdr.msgh_size = (mach_msg_size_t)msg_size;
    hdr.msgh_remote_port = dst;
    hdr.msgh_local_port = MACH_PORT_NULL;
    hdr.msgh_id = msg_id;
    memcpy(buf, &hdr, sizeof(hdr));
    if (msg_size >= sizeof(mach_msg_header_t) + sizeof(tail_sentinel)) {
        memcpy(buf + msg_size - sizeof(tail_sentinel), &tail_sentinel, sizeof(tail_sentinel));
    }

    kern_return_t kr = mach_msg((mach_msg_header_t *)(void *)buf, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                (mach_msg_size_t)msg_size, 0, MACH_PORT_NULL, 100, MACH_PORT_NULL);
    free(buf);
    return kr;
}

static kern_return_t send_live_2405_msg(mach_port_t dst, mach_port_t reply_port,
                                        mach_port_t th_send, mach_port_t task_send,
                                        const int64_t codes[2]) {
    uint8_t buf[RC_MACH_EXC_RCV_BUF_SIZE];
    memset(buf, 0, sizeof(buf));

    size_t off = sizeof(mach_msg_header_t);
    mach_msg_body_t body;
    body.msgh_descriptor_count = 2u;
    memcpy(buf + off, &body, sizeof(body));
    off += sizeof(body);

    mach_msg_port_descriptor_t d_th;
    memset(&d_th, 0, sizeof(d_th));
    d_th.name = th_send;
    d_th.disposition = MACH_MSG_TYPE_COPY_SEND;
    d_th.type = MACH_MSG_PORT_DESCRIPTOR;
    memcpy(buf + off, &d_th, sizeof(d_th));
    off += sizeof(d_th);

    mach_msg_port_descriptor_t d_task;
    memset(&d_task, 0, sizeof(d_task));
    d_task.name = task_send;
    d_task.disposition = MACH_MSG_TYPE_COPY_SEND;
    d_task.type = MACH_MSG_PORT_DESCRIPTOR;
    memcpy(buf + off, &d_task, sizeof(d_task));
    off += sizeof(d_task);

    NDR_record_t ndr = NDR_record;
    memcpy(buf + off, &ndr, sizeof(ndr));
    off += sizeof(ndr);

    exception_type_t exc = EXC_BAD_ACCESS;
    memcpy(buf + off, &exc, sizeof(exc));
    off += sizeof(exc);

    mach_msg_type_number_t cc = 2u;
    memcpy(buf + off, &cc, sizeof(cc));
    off += sizeof(cc);

    memcpy(buf + off, codes, 2u * sizeof(int64_t));
    off += 2u * sizeof(int64_t);

    mach_msg_header_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                    MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    hdr.msgh_size = (mach_msg_size_t)off;
    hdr.msgh_remote_port = dst;
    hdr.msgh_local_port = reply_port;
    hdr.msgh_id = RC_MACH_EXC_RAISE_ID;
    memcpy(buf, &hdr, sizeof(hdr));

    return mach_msg((mach_msg_header_t *)(void *)buf, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                    (mach_msg_size_t)off, 0, MACH_PORT_NULL, 100, MACH_PORT_NULL);
}

typedef struct drain_inject_ctx {
    mach_port_t port_to_drain;
    int called;
    kern_return_t pre_drain_kr;
} drain_inject_ctx_t;

/* Simulates an allocation failure combined with a concurrent dequeue of the
 * oversized head message on target_port, so the production drain path in
 * rc_mach_rcv_port_set_msg() dequeues the queued valid 2405 message with
 * dkr == KERN_SUCCESS and must preserve it instead of dropping it. */
static void *inject_pre_drain_and_fail_alloc(size_t size, void *ctx) {
    (void)size;
    drain_inject_ctx_t *dctx = (drain_inject_ctx_t *)ctx;
    dctx->called++;

    union {
        mach_msg_header_t hdr;
        uint8_t raw[RC_MACH_EXC_RCV_BUF_SIZE];
    } tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.hdr.msgh_size = sizeof(tmp);
    tmp.hdr.msgh_local_port = dctx->port_to_drain;
    dctx->pre_drain_kr = mach_msg(&tmp.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(tmp),
                                  dctx->port_to_drain, 0, MACH_PORT_NULL);
    return NULL;
}

static void verify_2405_reply_roundtrip(mach_port_t self, mach_port_t reply_port,
                                        const rc_mach_exc_parsed_t *p, const char *sent_check,
                                        const char *rcvd_check) {
    uint8_t rep[RC_MACH_EXC_RCV_BUF_SIZE];
    mach_msg_size_t rep_sz = 0;
    bool rok = rc_mach_build_exc_reply(p, KERN_SUCCESS, rep, sizeof(rep), &rep_sz);
    kern_return_t skr =
        rok ? mach_msg((mach_msg_header_t *)(void *)rep, MACH_SEND_MSG | MACH_SEND_TIMEOUT, rep_sz,
                       0, MACH_PORT_NULL, 100, MACH_PORT_NULL)
            : KERN_FAILURE;
    check(sent_check, skr == KERN_SUCCESS);

    union {
        mach_msg_header_t hdr;
        uint8_t raw[128];
    } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));
    kern_return_t rkr = mach_msg(&rbuf.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf),
                                 reply_port, 100, MACH_PORT_NULL);
    kern_return_t rep_rc = KERN_FAILURE;
    if (rkr == KERN_SUCCESS) {
        memcpy(&rep_rc, rbuf.raw + sizeof(mach_msg_header_t) + sizeof(NDR_record_t),
               sizeof(rep_rc));
    }
    check(rcvd_check, rkr == KERN_SUCCESS && rbuf.hdr.msgh_id == 2505 && rep_rc == KERN_SUCCESS);

    if (MACH_PORT_VALID(p->thread_port)) {
        (void)mach_port_deallocate(self, p->thread_port);
    }
    if (MACH_PORT_VALID(p->task_port)) {
        (void)mach_port_deallocate(self, p->task_port);
    }
    if (skr != KERN_SUCCESS && MACH_PORT_VALID(p->remote_port)) {
        (void)mach_port_deallocate(self, p->remote_port);
    }
}

static void test_port_set_oversized_drain_regression(void) {
    mach_port_t self = mach_task_self();
    mach_port_t th_self = mach_thread_self();
    mach_port_t port_a = MACH_PORT_NULL;
    mach_port_t port_b = MACH_PORT_NULL;
    mach_port_t reply_port = MACH_PORT_NULL;
    mach_port_t port_set = MACH_PORT_NULL;

    kern_return_t kr = mach_port_allocate(self, MACH_PORT_RIGHT_RECEIVE, &port_a);
    kr |= mach_port_insert_right(self, port_a, port_a, MACH_MSG_TYPE_MAKE_SEND);
    kr |= mach_port_allocate(self, MACH_PORT_RIGHT_RECEIVE, &port_b);
    kr |= mach_port_insert_right(self, port_b, port_b, MACH_MSG_TYPE_MAKE_SEND);
    kr |= mach_port_allocate(self, MACH_PORT_RIGHT_RECEIVE, &reply_port);
    kr |= mach_port_allocate(self, MACH_PORT_RIGHT_PORT_SET, &port_set);
    kr |= mach_port_move_member(self, port_a, port_set);
    kr |= mach_port_move_member(self, port_b, port_set);
    check("portset-setup-ok", kr == KERN_SUCCESS);
    if (kr != KERN_SUCCESS) {
        goto cleanup;
    }

    const size_t oversized_sz = RC_MACH_EXC_MAX_RCV_BUF_SIZE + 4096u;
    const size_t medium_sz = 4096u;
    const uint64_t medium_sentinel = 0xfeedfacecafebeefULL;
    const int64_t codes[2] = {0x0b000001LL, 0x00000000cafebabeLL};
    const rc_mach_rcv_opts_t rcv_opts = {
        .extra_rcv_opts = MACH_RCV_TIMEOUT,
        .rcv_timeout = 100,
        .alloc_fn = NULL,
        .alloc_ctx = NULL,
    };

    union {
        mach_msg_header_t hdr;
        uint8_t raw[RC_MACH_EXC_RCV_BUF_SIZE];
    } rcv_buf;
    rc_mach_rcv_result_t res;

    /* Case A: Oversized (>64 KiB) msg on port_a + valid 2405 msg on port_b.
     * Production rc_mach_rcv_port_set_msg() must drain port_a only and leave
     * port_b's 2405 message intact for the next receive + 2505 reply. */
    check("portset-case-a-send-oversized-a",
          send_sized_msg(port_a, oversized_sz, 9001, 0ULL) == KERN_SUCCESS);
    check("portset-case-a-send-valid-2405-b",
          send_live_2405_msg(port_b, reply_port, th_self, self, codes) == KERN_SUCCESS);

    kr = rc_mach_rcv_port_set_msg(port_set, &rcv_buf.hdr, sizeof(rcv_buf), &rcv_opts, &res);
    check("portset-case-a-drained-port-a-only",
          kr == MACH_RCV_TOO_LARGE && res.drained_oversized && res.drain_kr == MACH_RCV_TOO_LARGE &&
              res.target_port == port_a && !res.heap_allocated &&
              res.reported_size >= oversized_sz);
    rc_mach_rcv_result_cleanup(&res);

    kr = rc_mach_rcv_port_set_msg(port_set, &rcv_buf.hdr, sizeof(rcv_buf), &rcv_opts, &res);
    check("portset-case-a-port-b-2405-received", kr == KERN_SUCCESS && res.msg_hdr != NULL &&
                                                     res.msg_hdr->msgh_local_port == port_b &&
                                                     !res.heap_allocated && !res.drained_oversized);

    rc_mach_exc_parsed_t p;
    bool ok = (kr == KERN_SUCCESS) && rc_mach_parse_exc_msg(res.msg_buf, res.msg_buf_cap, &p);
    check("portset-case-a-port-b-2405-parsed-intact",
          ok && p.msgh_id == RC_MACH_EXC_RAISE_ID && p.has_ports && p.exception == EXC_BAD_ACCESS &&
              p.code_count == 2u && p.code[0] == codes[0] && p.code[1] == codes[1]);
    if (ok) {
        verify_2405_reply_roundtrip(self, reply_port, &p, "portset-case-a-port-b-2505-reply-sent",
                                    "portset-case-a-port-b-2505-reply-received");
    }
    rc_mach_rcv_result_cleanup(&res);

    /* Case B: Medium (>2 KiB, <=64 KiB) msg on port_a.
     * Production rc_mach_rcv_port_set_msg() must dynamically reallocate and
     * receive the complete message cleanly with zero leaks. */
    check("portset-case-b-send-medium-a",
          send_sized_msg(port_a, medium_sz, 9002, medium_sentinel) == KERN_SUCCESS);

    kr = rc_mach_rcv_port_set_msg(port_set, &rcv_buf.hdr, sizeof(rcv_buf), &rcv_opts, &res);
    uint64_t got_sentinel = 0ULL;
    if (kr == KERN_SUCCESS && res.msg_buf != NULL && res.msg_buf_cap >= medium_sz) {
        memcpy(&got_sentinel, res.msg_buf + medium_sz - sizeof(got_sentinel), sizeof(got_sentinel));
    }
    check("portset-case-b-medium-reallocated-intact",
          kr == KERN_SUCCESS && res.heap_allocated && res.msg_buf != rcv_buf.raw &&
              res.msg_buf_cap >= medium_sz && !res.drained_oversized && res.target_port == port_a &&
              res.msg_hdr != NULL && res.msg_hdr->msgh_id == 9002 &&
              res.msg_hdr->msgh_size == medium_sz && got_sentinel == medium_sentinel);
    rc_mach_rcv_result_cleanup(&res);

    /* Case C: dkr == KERN_SUCCESS preservation during drain path.
     * Enqueue a medium msg followed by a valid 2405 msg on port_a; inject
     * alloc failure after draining the medium head msg so the production drain
     * receive on target_port dequeues the valid 2405 msg with dkr == KERN_SUCCESS
     * and must return it intact rather than dropping it. */
    check("portset-case-c-send-medium-head-a",
          send_sized_msg(port_a, medium_sz, 9003, 0ULL) == KERN_SUCCESS);
    check("portset-case-c-send-valid-2405-tail-a",
          send_live_2405_msg(port_a, reply_port, th_self, self, codes) == KERN_SUCCESS);

    drain_inject_ctx_t dctx = {
        .port_to_drain = port_a,
        .called = 0,
        .pre_drain_kr = KERN_FAILURE,
    };
    const rc_mach_rcv_opts_t inject_opts = {
        .extra_rcv_opts = MACH_RCV_TIMEOUT,
        .rcv_timeout = 100,
        .alloc_fn = inject_pre_drain_and_fail_alloc,
        .alloc_ctx = &dctx,
    };

    kr = rc_mach_rcv_port_set_msg(port_set, &rcv_buf.hdr, sizeof(rcv_buf), &inject_opts, &res);
    check("portset-case-c-inject-ran", dctx.called == 1 && dctx.pre_drain_kr == MACH_RCV_TOO_LARGE);
    check("portset-case-c-dkr-success-preserved",
          kr == KERN_SUCCESS && res.drain_kr == KERN_SUCCESS && !res.drained_oversized &&
              !res.heap_allocated && res.target_port == port_a && res.msg_hdr != NULL &&
              res.msg_hdr->msgh_local_port == port_a);

    rc_mach_exc_parsed_t p3;
    bool ok3 = (kr == KERN_SUCCESS) && rc_mach_parse_exc_msg(res.msg_buf, res.msg_buf_cap, &p3);
    check("portset-case-c-preserved-2405-parsed-intact",
          ok3 && p3.msgh_id == RC_MACH_EXC_RAISE_ID && p3.has_ports &&
              p3.exception == EXC_BAD_ACCESS && p3.code_count == 2u && p3.code[0] == codes[0] &&
              p3.code[1] == codes[1]);
    if (ok3) {
        verify_2405_reply_roundtrip(self, reply_port, &p3, "portset-case-c-preserved-2505-sent",
                                    "portset-case-c-preserved-2505-received");
    }
    rc_mach_rcv_result_cleanup(&res);

cleanup:
    if (MACH_PORT_VALID(port_set)) {
        (void)mach_port_mod_refs(self, port_set, MACH_PORT_RIGHT_PORT_SET, -1);
    }
    if (MACH_PORT_VALID(port_a)) {
        (void)mach_port_deallocate(self, port_a);
        (void)mach_port_mod_refs(self, port_a, MACH_PORT_RIGHT_RECEIVE, -1);
    }
    if (MACH_PORT_VALID(port_b)) {
        (void)mach_port_deallocate(self, port_b);
        (void)mach_port_mod_refs(self, port_b, MACH_PORT_RIGHT_RECEIVE, -1);
    }
    if (MACH_PORT_VALID(reply_port)) {
        (void)mach_port_mod_refs(self, reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
    }
    if (MACH_PORT_VALID(th_self)) {
        (void)mach_port_deallocate(self, th_self);
    }
}

static void test_select_faulting_thread(void) {
    /* Reproduces VSCodium crash: 24 threads, EXC_CORPSE_NOTIFY arrives with
     * thread_port of thread 0 (id=388, last thread to exit), while kcdata
     * TASK_CRASHINFO_CRASHED_THREADID identifies thread 22 (id=426). */
    uint64_t tids[24];
    mach_port_t ports[24];
    for (uint32_t i = 0; i < 24u; i++) {
        tids[i] = 388u + i;
        ports[i] = (mach_port_t)(0x1000u + i);
    }
    tids[22] = 426u;

    check("faulting-thread-crashed-tid-beats-thread-port",
          rc_select_faulting_thread(tids, ports, 24u, 426u, ports[0]) == 22);

    /* When crashed_tid is 0 (absent), fall back to thread_port. */
    check("faulting-thread-fallback-to-thread-port",
          rc_select_faulting_thread(tids, ports, 24u, 0u, ports[5]) == 5);

    /* When crashed_tid is non-zero but not found in tids, fall back to thread_port. */
    check("faulting-thread-unmatched-tid-fallback-to-port",
          rc_select_faulting_thread(tids, ports, 24u, 99999u, ports[7]) == 7);

    /* When neither matches, fall back to thread 0. */
    check("faulting-thread-fallback-to-zero",
          rc_select_faulting_thread(tids, ports, 24u, 99999u, MACH_PORT_NULL) == 0);

    /* Empty thread list returns -1. */
    check("faulting-thread-empty-returns-neg1",
          rc_select_faulting_thread(tids, ports, 0u, 426u, ports[0]) == -1);
}

int main(void) {
    test_valid_2405();
    test_valid_2406();
    test_valid_2407();
    test_invalid_and_port_extraction();
    test_descriptor_counts_and_oversized();
    test_port_set_oversized_drain_regression();
    test_select_faulting_thread();

    if (g_fails == 0) {
        printf("PASS: reportcrash_mach_test (FAILS=0)\n");
        return 0;
    }
    printf("FAIL: reportcrash_mach_test (FAILS=%d)\n", g_fails);
    return 1;
}
