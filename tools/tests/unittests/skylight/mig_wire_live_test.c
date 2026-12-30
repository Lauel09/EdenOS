/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * mig_wire_live_test.c -- Live Mach MIG wire verification for the 25
 * SkyLightServer handlers (30011, 30014, 30051-30052, 30063/68/70,
 * 30090-30109, 30121, 30134-30140, 32000-32019) against
 * Docs/specs/skylight-wire-facts.md.
 *
 * Restores all mutated server state (cursor scale, key focus, cursor
 * visibility, surfaces, and test windows) on exit.
 */

#include <mach/mach.h>
#include <mach/ndr.h>
#include <math.h>
#include <servers/bootstrap.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MIG_ERR_TYPE (-300)
#define MIG_ERR_BAD_ARGS (-304)
#define CG_ERR_FAILURE 1000
#define CG_ERR_ILLEGAL_ARG 1001
#define CG_ERR_INVALID_CONN 1002
#define CG_ERR_ALREADY_FOCUS 1010
#define PROC_NOT_FOUND (-600)

static int g_checks = 0;
static int g_fails = 0;

static void chk(const char *label, int cond) {
    g_checks++;
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", label);
        g_fails++;
    } else {
        printf("PASS %s\n", label);
    }
}

static uint32_t read_u32(const void *buf, size_t off) {
    uint32_t v = 0;
    memcpy(&v, (const uint8_t *)buf + off, sizeof(v));
    return v;
}

static int32_t read_i32(const void *buf, size_t off) {
    int32_t v = 0;
    memcpy(&v, (const uint8_t *)buf + off, sizeof(v));
    return v;
}

static float read_f32(const void *buf, size_t off) {
    float v = 0.0f;
    memcpy(&v, (const uint8_t *)buf + off, sizeof(v));
    return v;
}

static void write_u32(void *buf, size_t off, uint32_t v) {
    memcpy((uint8_t *)buf + off, &v, sizeof(v));
}

static void write_i32(void *buf, size_t off, int32_t v) {
    memcpy((uint8_t *)buf + off, &v, sizeof(v));
}

static void write_f32(void *buf, size_t off, float v) {
    memcpy((uint8_t *)buf + off, &v, sizeof(v));
}

static void write_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xffu);
    p[1] = (uint8_t)((v >> 16) & 0xffu);
    p[2] = (uint8_t)((v >> 8) & 0xffu);
    p[3] = (uint8_t)(v & 0xffu);
}

static kern_return_t mig_rpc(mach_port_t target, void *req, size_t req_sz, mach_msg_id_t id,
                             int is_complex, void *rep, size_t rep_cap, mach_msg_size_t *out_sz,
                             mach_msg_id_t *out_id, mach_msg_bits_t *out_bits) {
    mach_port_t reply = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply);
    if (kr != KERN_SUCCESS)
        return kr;

    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE, 0,
                                      is_complex ? MACH_MSGH_BITS_COMPLEX : 0);
    h->msgh_size = (mach_msg_size_t)req_sz;
    h->msgh_remote_port = target;
    h->msgh_local_port = reply;
    h->msgh_voucher_port = MACH_PORT_NULL;
    h->msgh_id = id;

    kr = mach_msg(h, MACH_SEND_MSG, (mach_msg_size_t)req_sz, 0, MACH_PORT_NULL, 5000,
                  MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        memset(rep, 0, rep_cap);
        kr = mach_msg((mach_msg_header_t *)rep, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
                      (mach_msg_size_t)rep_cap, reply, 5000, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);

    if (kr == KERN_SUCCESS) {
        mach_msg_header_t *rh = (mach_msg_header_t *)rep;
        if (out_sz)
            *out_sz = rh->msgh_size;
        if (out_id)
            *out_id = rh->msgh_id;
        if (out_bits)
            *out_bits = rh->msgh_bits;
    }
    return kr;
}

static int simple_retcode(mach_port_t target, void *req, size_t req_sz, mach_msg_id_t id,
                          int32_t *out_rc, mach_msg_size_t *out_sz, void *rep_out,
                          size_t rep_out_sz) {
    uint8_t rep[256];
    mach_msg_size_t rsz = 0;
    mach_msg_id_t rid = 0;
    mach_msg_bits_t rbits = 0;
    kern_return_t kr = mig_rpc(target, req, req_sz, id, 0, rep, sizeof(rep), &rsz, &rid, &rbits);
    if (kr != KERN_SUCCESS)
        return -1;
    if (rid != id + 100 || (rbits & MACH_MSGH_BITS_COMPLEX) != 0 || rsz < 36)
        return -2;
    if (out_rc)
        *out_rc = read_i32(rep, 0x20);
    if (out_sz)
        *out_sz = rsz;
    if (rep_out && rep_out_sz > 0) {
        size_t n = rsz < rep_out_sz ? rsz : rep_out_sz;
        memcpy(rep_out, rep, n);
    }
    return 0;
}

static mach_port_t lookup_windowserver(void) {
    mach_port_t p = MACH_PORT_NULL;
    for (int i = 0; i < 60; i++) {
        if (bootstrap_look_up(bootstrap_port, "com.apple.windowserver.active", &p) ==
                KERN_SUCCESS &&
            p != MACH_PORT_NULL)
            return p;
        usleep(100000);
    }
    return MACH_PORT_NULL;
}

/* Encode a single-rect CGS region (36 bytes) per skylight-wire-facts.md. */
static void make_rect_region(int32_t rgn[9], int32_t x, int32_t y, int32_t w, int32_t h) {
    rgn[0] = (int32_t)0x80000000u;
    rgn[1] = 2;
    rgn[2] = y;
    rgn[3] = 4;
    rgn[4] = x;
    rgn[5] = x + w;
    rgn[6] = y + h;
    rgn[7] = 2;
    rgn[8] = 0x7fffffff;
}

typedef struct test_conn {
    mach_port_t port;
    mach_port_t mem_port;
    mach_port_t client_a;
    mach_port_t client_b;
    uint32_t cid;
} test_conn_t;

static void destroy_conn(test_conn_t *c) {
    if (c->port != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), c->port);
        c->port = MACH_PORT_NULL;
    }
    if (c->mem_port != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), c->mem_port);
        c->mem_port = MACH_PORT_NULL;
    }
    if (c->client_a != MACH_PORT_NULL) {
        mach_port_mod_refs(mach_task_self(), c->client_a, MACH_PORT_RIGHT_RECEIVE, -1);
        c->client_a = MACH_PORT_NULL;
    }
    if (c->client_b != MACH_PORT_NULL) {
        mach_port_mod_refs(mach_task_self(), c->client_b, MACH_PORT_RIGHT_RECEIVE, -1);
        c->client_b = MACH_PORT_NULL;
    }
    c->cid = 0;
}

static int open_conn_32000(mach_port_t srv, const char *name, test_conn_t *out) {
    memset(out, 0, sizeof(*out));
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &out->client_a) !=
            KERN_SUCCESS ||
        mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &out->client_b) !=
            KERN_SUCCESS) {
        destroy_conn(out);
        return -1;
    }

    uint32_t name_len = (uint32_t)(strlen(name) + 1u);
    uint32_t name_pad = (name_len + 3u) & ~3u;
    size_t req_sz = 0x54u + name_pad;
    uint8_t req[256];
    memset(req, 0, sizeof(req));

    write_u32(req, 0x18, 2u); /* descriptor_count = 2 */
    mach_msg_port_descriptor_t da;
    memset(&da, 0, sizeof(da));
    da.name = out->client_a;
    da.disposition = MACH_MSG_TYPE_MAKE_SEND;
    da.type = MACH_MSG_PORT_DESCRIPTOR;
    memcpy(req + 0x1c, &da, sizeof(da));

    mach_msg_port_descriptor_t db;
    memset(&db, 0, sizeof(db));
    db.name = out->client_b;
    db.disposition = MACH_MSG_TYPE_MAKE_SEND;
    db.type = MACH_MSG_PORT_DESCRIPTOR;
    memcpy(req + 0x28, &db, sizeof(db));

    memcpy(req + 0x34, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x3c, 0u);
    write_u32(req, 0x40, name_len);
    memcpy(req + 0x44, name, name_len);

    uint8_t rep[256];
    mach_msg_size_t rsz = 0;
    mach_msg_id_t rid = 0;
    mach_msg_bits_t rbits = 0;
    kern_return_t kr = mig_rpc(srv, req, req_sz, 32000, 1, rep, sizeof(rep), &rsz, &rid, &rbits);
    if (kr != KERN_SUCCESS || rid != 32100 || !(rbits & MACH_MSGH_BITS_COMPLEX) || rsz != 0x40u) {
        destroy_conn(out);
        return -2;
    }
    if (read_u32(rep, 0x18) != 2u) {
        destroy_conn(out);
        return -3;
    }
    mach_msg_port_descriptor_t rp0, rp1;
    memcpy(&rp0, rep + 0x1c, sizeof(rp0));
    memcpy(&rp1, rep + 0x28, sizeof(rp1));
    out->port = rp0.name;
    out->mem_port = rp1.name;
    out->cid = read_u32(rep, 0x3c);
    if (out->port == MACH_PORT_NULL || out->mem_port == MACH_PORT_NULL || out->cid == 0) {
        destroy_conn(out);
        return -4;
    }
    return 0;
}

static uint32_t create_window_30263(mach_port_t conn_port, int32_t x, int32_t y, int32_t w,
                                    int32_t h) {
    int32_t rgn[9];
    make_rect_region(rgn, x, y, w, h);

    uint8_t req[76];
    memset(req, 0, sizeof(req));
    write_u32(req, 0x18, 1u);
    mach_msg_ool_descriptor_t ool;
    memset(&ool, 0, sizeof(ool));
    ool.address = rgn;
    ool.deallocate = FALSE;
    ool.copy = MACH_MSG_VIRTUAL_COPY;
    ool.type = MACH_MSG_OOL_DESCRIPTOR;
    ool.size = (mach_msg_size_t)sizeof(rgn);
    memcpy(req + 0x1c, &ool, sizeof(ool));

    memcpy(req + 0x2c, &NDR_record, sizeof(NDR_record));
    write_i32(req, 0x34, 2); /* window_type = 2 */
    write_u32(req, 0x38, (uint32_t)sizeof(rgn));
    write_u32(req, 0x3c, 0u);

    uint8_t rep[256];
    mach_msg_size_t rsz = 0;
    mach_msg_id_t rid = 0;
    mach_msg_bits_t rbits = 0;
    kern_return_t kr =
        mig_rpc(conn_port, req, sizeof(req), 30263, 1, rep, sizeof(rep), &rsz, &rid, &rbits);
    if (kr != KERN_SUCCESS || rid != 30363 || !(rbits & MACH_MSGH_BITS_COMPLEX) || rsz != 68u)
        return 0;
    mach_msg_port_descriptor_t shp;
    memcpy(&shp, rep + 0x1c, sizeof(shp));
    if (shp.name != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), shp.name);
    return read_u32(rep, 0x30);
}

static void terminate_window_30005(mach_port_t conn_port, uint32_t wid) {
    if (conn_port == MACH_PORT_NULL || wid == 0)
        return;
    uint8_t req[36];
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, wid);
    int32_t rc = 0;
    (void)simple_retcode(conn_port, req, sizeof(req), 30005, &rc, NULL, NULL, 0);
}

static int get_cursor_scale_30135(mach_port_t port, float *out_scale) {
    uint8_t req[24];
    memset(req, 0, sizeof(req));
    uint8_t rep[64];
    int32_t rc = -1;
    mach_msg_size_t rsz = 0;
    if (simple_retcode(port, req, sizeof(req), 30135, &rc, &rsz, rep, sizeof(rep)) != 0)
        return -1;
    if (rc != 0 || rsz != 40u)
        return -2;
    *out_scale = read_f32(rep, 0x24);
    return 0;
}

static int set_cursor_scale_30134(mach_port_t port, float scale) {
    uint8_t req[36];
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_f32(req, 0x20, scale);
    int32_t rc = -1;
    mach_msg_size_t rsz = 0;
    if (simple_retcode(port, req, sizeof(req), 30134, &rc, &rsz, NULL, 0) != 0)
        return -1;
    return (rc == 0 && rsz == 36u) ? 0 : -2;
}

static int order_window_list_30011(mach_port_t port, uint32_t n, const uint32_t *wids,
                                   uint32_t m, const int32_t *ops, uint32_t k,
                                   const uint32_t *rels, int32_t *out_rc) {
    uint8_t req[256];
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    size_t off = 0x20;
    write_u32(req, off, n);
    off += 4;
    for (uint32_t i = 0; i < n; i++) {
        write_u32(req, off, wids[i]);
        off += 4;
    }
    write_u32(req, off, m);
    off += 4;
    for (uint32_t i = 0; i < m; i++) {
        write_i32(req, off, ops[i]);
        off += 4;
    }
    write_u32(req, off, k);
    off += 4;
    for (uint32_t i = 0; i < k; i++) {
        write_u32(req, off, rels[i]);
        off += 4;
    }
    return simple_retcode(port, req, off, 30011, out_rc, NULL, NULL, 0);
}

static int get_count_u32(mach_port_t port, mach_msg_id_t id, uint32_t cid, uint32_t *out_val) {
    uint8_t req[36];
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, cid);
    uint8_t rep[64];
    int32_t rc = -1;
    mach_msg_size_t rsz = 0;
    if (simple_retcode(port, req, sizeof(req), id, &rc, &rsz, rep, sizeof(rep)) != 0)
        return -1;
    if (rc != 0 || rsz != 40u)
        return -2;
    *out_val = read_u32(rep, 0x24);
    return 0;
}

static int find_window_30014(mach_port_t port, int32_t px, int32_t py, uint32_t *out_wid,
                             uint32_t *out_owner) {
    uint8_t req[56];
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_i32(req, 0x28, px);
    write_i32(req, 0x2c, py);
    uint8_t rep[64];
    int32_t rc = -1;
    mach_msg_size_t rsz = 0;
    if (simple_retcode(port, req, sizeof(req), 30014, &rc, &rsz, rep, sizeof(rep)) != 0)
        return -1;
    if (rc != 0 || rsz != 52u)
        return -2;
    *out_wid = read_u32(rep, 0x2c);
    *out_owner = read_u32(rep, 0x30);
    return 0;
}

static int flush_surface_30097(mach_port_t port, uint32_t wid, uint32_t sid, const void *rgn,
                               uint32_t ool_sz, uint32_t arg_sz, int32_t *out_rc) {
    uint8_t req[72];
    memset(req, 0, sizeof(req));
    write_u32(req, 0x18, 1u);
    mach_msg_ool_descriptor_t ool;
    memset(&ool, 0, sizeof(ool));
    ool.address = (void *)rgn;
    ool.deallocate = FALSE;
    ool.copy = MACH_MSG_VIRTUAL_COPY;
    ool.type = MACH_MSG_OOL_DESCRIPTOR;
    ool.size = ool_sz;
    memcpy(req + 0x1c, &ool, sizeof(ool));
    memcpy(req + 0x2c, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x34, wid);
    write_u32(req, 0x38, sid);
    write_u32(req, 0x3c, 0u);
    write_u32(req, 0x40, 0u);
    write_u32(req, 0x44, arg_sz);

    uint8_t rep[64];
    mach_msg_size_t rsz = 0;
    mach_msg_id_t rid = 0;
    mach_msg_bits_t rbits = 0;
    kern_return_t kr =
        mig_rpc(port, req, sizeof(req), 30097, 1, rep, sizeof(rep), &rsz, &rid, &rbits);
    if (kr != KERN_SUCCESS || rid != 30197 || rsz != 36u)
        return -1;
    *out_rc = read_i32(rep, 0x20);
    return 0;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    mach_port_t srv = lookup_windowserver();
    chk("bootstrap_windowserver", srv != MACH_PORT_NULL);
    if (srv == MACH_PORT_NULL)
        return 1;

    test_conn_t c1 = {0}, c2 = {0};
    uint32_t wid1 = 0, wid2 = 0;
    uint32_t sid1 = 0;
    uint32_t tid1 = 0, tid2 = 0;
    int saved_scale = 0;
    float orig_scale = 1.0f;
    int32_t rc = 0;
    mach_msg_size_t rsz = 0;
    uint8_t req[256], rep[256];

    /* --- 1. 32000 NewConnectionPort + error checks --- */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    chk("32000_noncomplex_bad_args",
        simple_retcode(srv, req, 0x54u, 32000, &rc, &rsz, NULL, 0) == 0 && rc == MIG_ERR_BAD_ARGS);

    chk("32000_open_conn1", open_conn_32000(srv, "mig-wire-c1", &c1) == 0);
    chk("32000_open_conn2", open_conn_32000(srv, "mig-wire-c2", &c2) == 0);
    chk("32000_distinct_cids", c1.cid != 0 && c2.cid != 0 && c1.cid != c2.cid);
    if (c1.port == MACH_PORT_NULL || c2.port == MACH_PORT_NULL)
        goto cleanup;

    /* --- 2. 32001 ConnectionGetPIDAndVersion --- */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, c1.cid);
    chk("32001_pid_match",
        simple_retcode(c1.port, req, 36u, 32001, &rc, &rsz, rep, sizeof(rep)) == 0 && rc == 0 &&
            rsz == 0x2cu && read_i32(rep, 0x24) == (int32_t)getpid());

    write_u32(req, 0x20, 0xdeadbeefu);
    chk("32001_unknown_conn_1002",
        simple_retcode(c1.port, req, 36u, 32001, &rc, &rsz, NULL, 0) == 0 &&
            rc == CG_ERR_INVALID_CONN && rsz == 36u);

    chk("32001_bad_size",
        simple_retcode(c1.port, req, 40u, 32001, &rc, NULL, NULL, 0) == 0 &&
            rc == MIG_ERR_BAD_ARGS);

    /* --- 3. 30063/30068 window counts + 30263 create + 30011/30014 order/find --- */
    uint32_t cnt = 99, onscr = 99;
    chk("30063_initial_zero", get_count_u32(c1.port, 30063, c1.cid, &cnt) == 0 && cnt == 0);
    chk("30068_initial_zero", get_count_u32(c1.port, 30068, c1.cid, &onscr) == 0 && onscr == 0);

    wid1 = create_window_30263(c1.port, 120, 120, 140, 140);
    wid2 = create_window_30263(c1.port, 160, 160, 140, 140);
    chk("30263_create_two_windows", wid1 != 0 && wid2 != 0 && wid1 != wid2);
    if (wid1 == 0 || wid2 == 0)
        goto cleanup;

    chk("30063_after_create_two", get_count_u32(c1.port, 30063, c1.cid, &cnt) == 0 && cnt == 2);
    chk("30068_before_order_zero",
        get_count_u32(c1.port, 30068, c1.cid, &onscr) == 0 && onscr == 0);

    uint32_t wlist[2] = {wid1, wid2};
    int32_t ops_in[2] = {1, 1};
    uint32_t rels_zero[2] = {0, 0};
    chk("30011_order_two_in",
        order_window_list_30011(c1.port, 2, wlist, 2, ops_in, 2, rels_zero, &rc) == 0 && rc == 0);
    chk("30068_after_order_two", get_count_u32(c1.port, 30068, c1.cid, &onscr) == 0 && onscr == 2);

    uint32_t fwid = 0, fown = 0;
    chk("30014_find_overlap_wid2_top",
        find_window_30014(c1.port, 200, 200, &fwid, &fown) == 0 && fwid == wid2 &&
            fown == c1.cid);

    /* Raise wid1 above wid2 via 30011 and verify FindWindow reflects new z-order. */
    uint32_t w1_arr[1] = {wid1};
    int32_t op_above[1] = {1};
    uint32_t rel_w2[1] = {wid2};
    chk("30011_raise_wid1_above_wid2",
        order_window_list_30011(c1.port, 1, w1_arr, 1, op_above, 1, rel_w2, &rc) == 0 && rc == 0);
    chk("30014_find_overlap_wid1_top",
        find_window_30014(c1.port, 200, 200, &fwid, &fown) == 0 && fwid == wid1 &&
            fown == c1.cid);

    /* 30011 error cases + order out */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    chk("30011_bad_size",
        simple_retcode(c1.port, req, 36u, 30011, &rc, NULL, NULL, 0) == 0 &&
            rc == MIG_ERR_BAD_ARGS);
    chk("30014_bad_size",
        simple_retcode(c1.port, req, 36u, 30014, &rc, NULL, NULL, 0) == 0 &&
            rc == MIG_ERR_BAD_ARGS);

    int32_t ops_out[2] = {0, 0};
    chk("30011_order_two_out",
        order_window_list_30011(c1.port, 2, wlist, 2, ops_out, 2, rels_zero, &rc) == 0 && rc == 0);
    chk("30068_after_order_out_zero",
        get_count_u32(c1.port, 30068, c1.cid, &onscr) == 0 && onscr == 0);

    /* --- 4. 30051 SetWindowEventMask + 30052 GetWindowEventMask --- */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, wid1);
    write_u32(req, 0x24, 0x13579u);
    chk("30051_set_mask_owner",
        simple_retcode(c1.port, req, 40u, 30051, &rc, &rsz, NULL, 0) == 0 && rc == 0 && rsz == 36u);

    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, wid1);
    chk("30052_get_mask",
        simple_retcode(c1.port, req, 36u, 30052, &rc, &rsz, rep, sizeof(rep)) == 0 && rc == 0 &&
            rsz == 40u && read_u32(rep, 0x24) == 0x13579u);

    /* Non-owner c2 must not modify wid1's event mask. */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, wid1);
    write_u32(req, 0x24, 0x24680u);
    chk("30051_non_owner_ignored",
        simple_retcode(c2.port, req, 40u, 30051, &rc, NULL, NULL, 0) == 0 && rc == 0);
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, wid1);
    chk("30052_mask_unchanged_after_non_owner",
        simple_retcode(c1.port, req, 36u, 30052, &rc, &rsz, rep, sizeof(rep)) == 0 && rc == 0 &&
            read_u32(rep, 0x24) == 0x13579u);

    /* --- 5. 30070 GetWindowOwner --- */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, wid1);
    chk("30070_owner_from_c1",
        simple_retcode(c1.port, req, 36u, 30070, &rc, &rsz, rep, sizeof(rep)) == 0 && rc == 0 &&
            rsz == 48u && read_u32(rep, 0x24) == c1.cid && read_u32(rep, 0x28) != 0 &&
            read_u32(rep, 0x2c) == 0);
    chk("30070_owner_from_c2_no_rights",
        simple_retcode(c2.port, req, 36u, 30070, &rc, &rsz, rep, sizeof(rep)) == 0 && rc == 0 &&
            rsz == 48u && read_u32(rep, 0x24) == c1.cid && read_u32(rep, 0x28) == 0 &&
            read_u32(rep, 0x2c) == 0);
    write_u32(req, 0x20, 0x7fffffffu);
    chk("30070_unknown_wid_1000",
        simple_retcode(c1.port, req, 36u, 30070, &rc, &rsz, NULL, 0) == 0 &&
            rc == CG_ERR_FAILURE && rsz == 36u);

    /* --- 6. Surfaces: 30090, 30093, 30109, 30097, 30091 --- */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, wid1);
    chk("30090_add_surface_no_rights_1000",
        simple_retcode(c2.port, req, 36u, 30090, &rc, &rsz, NULL, 0) == 0 &&
            rc == CG_ERR_FAILURE && rsz == 36u);
    chk("30090_add_surface_ok",
        simple_retcode(c1.port, req, 36u, 30090, &rc, &rsz, rep, sizeof(rep)) == 0 && rc == 0 &&
            rsz == 40u && (sid1 = read_u32(rep, 0x24)) != 0);

    if (sid1 != 0) {
        /* 30093 BindSurface kind=4 + 30109 GetSurfaceBinding */
        memset(req, 0, sizeof(req));
        memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
        write_u32(req, 0x20, wid1);
        write_u32(req, 0x24, sid1);
        write_i32(req, 0x28, 4);
        write_u32(req, 0x2c, 0u);
        write_u32(req, 0x30, 0x4242u);
        chk("30093_bind_kind4",
            simple_retcode(c1.port, req, 52u, 30093, &rc, &rsz, NULL, 0) == 0 && rc == 0 &&
                rsz == 36u);
        chk("30093_bind_no_rights_1000",
            simple_retcode(c2.port, req, 52u, 30093, &rc, NULL, NULL, 0) == 0 &&
                rc == CG_ERR_FAILURE);

        memset(req, 0, sizeof(req));
        memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
        write_u32(req, 0x20, wid1);
        write_u32(req, 0x24, sid1);
        chk("30109_get_binding_kind4",
            simple_retcode(c1.port, req, 40u, 30109, &rc, &rsz, rep, sizeof(rep)) == 0 && rc == 0 &&
                rsz == 48u && read_i32(rep, 0x24) == 4 && read_u32(rep, 0x28) == 0u &&
                read_u32(rep, 0x2c) == 0x4242u);

        /* 30093 kind=3 -> 1001, kind=0 -> unbind */
        memset(req, 0, sizeof(req));
        memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
        write_u32(req, 0x20, wid1);
        write_u32(req, 0x24, sid1);
        write_i32(req, 0x28, 3);
        chk("30093_bind_kind3_1001",
            simple_retcode(c1.port, req, 52u, 30093, &rc, NULL, NULL, 0) == 0 &&
                rc == CG_ERR_ILLEGAL_ARG);

        write_i32(req, 0x28, 0);
        chk("30093_unbind_kind0",
            simple_retcode(c1.port, req, 52u, 30093, &rc, NULL, NULL, 0) == 0 && rc == 0);

        /* 30097 FlushSurface: empty region, valid region, errors */
        int32_t fl_rgn[9];
        make_rect_region(fl_rgn, 0, 0, 64, 64);
        chk("30097_flush_empty_region",
            flush_surface_30097(c1.port, wid1, sid1, NULL, 0u, 0u, &rc) == 0 && rc == 0);
        chk("30097_flush_valid_region",
            flush_surface_30097(c1.port, wid1, sid1, fl_rgn, (uint32_t)sizeof(fl_rgn),
                                (uint32_t)sizeof(fl_rgn), &rc) == 0 &&
                rc == 0);
        chk("30097_flush_unknown_win_1000",
            flush_surface_30097(c1.port, 0x7fffffffu, sid1, NULL, 0u, 0u, &rc) == 0 &&
                rc == CG_ERR_FAILURE);
        chk("30097_flush_unknown_surf_1001",
            flush_surface_30097(c1.port, wid1, 0x7fffffffu, NULL, 0u, 0u, &rc) == 0 &&
                rc == CG_ERR_ILLEGAL_ARG);
        chk("30097_flush_size_mismatch_type_err",
            flush_surface_30097(c1.port, wid1, sid1, fl_rgn, (uint32_t)sizeof(fl_rgn), 16u, &rc) ==
                    0 &&
                rc == MIG_ERR_TYPE);

        /* 30091 RemoveSurface */
        memset(req, 0, sizeof(req));
        memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
        write_u32(req, 0x20, wid1);
        write_u32(req, 0x24, sid1);
        chk("30091_remove_no_rights_1000",
            simple_retcode(c2.port, req, 40u, 30091, &rc, NULL, NULL, 0) == 0 &&
                rc == CG_ERR_FAILURE);
        chk("30091_remove_ok",
            simple_retcode(c1.port, req, 40u, 30091, &rc, &rsz, NULL, 0) == 0 && rc == 0 &&
                rsz == 36u);
        chk("30109_after_remove_1000",
            simple_retcode(c1.port, req, 40u, 30109, &rc, &rsz, NULL, 0) == 0 &&
                rc == CG_ERR_FAILURE && rsz == 36u);
        chk("30091_remove_unknown_ignored",
            simple_retcode(c1.port, req, 40u, 30091, &rc, NULL, NULL, 0) == 0 && rc == 0);
        sid1 = 0;
    }

    /* --- 7. 30121 PostEventRecord --- */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    /* Valid benign modern big-endian event record: version=2, field 0x37 (type) = 0 (Null) */
    uint8_t ev[12];
    write_be32(ev + 0, 2u);
    write_be32(ev + 4, 0x00014037u);
    write_be32(ev + 8, 0u);
    write_u32(req, 0x34, (uint32_t)sizeof(ev));
    memcpy(req + 0x38, ev, sizeof(ev));
    chk("30121_post_valid_null_event",
        simple_retcode(c1.port, req, 0x38u + sizeof(ev), 30121, &rc, &rsz, NULL, 0) == 0 &&
            rc == 0 && rsz == 36u);

    /* Empty record -> 1001 */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x34, 0u);
    chk("30121_empty_record_1001",
        simple_retcode(c1.port, req, 0x38u, 30121, &rc, NULL, NULL, 0) == 0 &&
            rc == CG_ERR_ILLEGAL_ARG);

    /* Undecodable record -> 1000 */
    write_u32(req, 0x34, 4u);
    write_be32(req + 0x38, 0xdeadbeefu);
    chk("30121_undecodable_1000",
        simple_retcode(c1.port, req, 0x3cu, 30121, &rc, NULL, NULL, 0) == 0 &&
            rc == CG_ERR_FAILURE);

    /* Bad size -> -304 */
    write_u32(req, 0x34, 12u);
    chk("30121_bad_size",
        simple_retcode(c1.port, req, 0x3cu, 30121, &rc, NULL, NULL, 0) == 0 &&
            rc == MIG_ERR_BAD_ARGS);

    /* --- 8. 30134 SetCursorScale & 30135 GetCursorScale (restored on exit) --- */
    if (get_cursor_scale_30135(c1.port, &orig_scale) == 0 && orig_scale > 0.0f &&
        orig_scale < 16.0f) {
        saved_scale = 1;
    }
    chk("30135_get_initial_scale", saved_scale == 1);
    if (saved_scale) {
        float cur = 0.0f;
        chk("30134_set_scale_2_5", set_cursor_scale_30134(c1.port, 2.5f) == 0);
        chk("30135_readback_2_5",
            get_cursor_scale_30135(c1.port, &cur) == 0 && fabsf(cur - 2.5f) < 0.001f);
        chk("30134_ignore_zero", set_cursor_scale_30134(c1.port, 0.0f) == 0);
        chk("30134_ignore_16", set_cursor_scale_30134(c1.port, 16.0f) == 0);
        chk("30135_unchanged_after_invalid",
            get_cursor_scale_30135(c1.port, &cur) == 0 && fabsf(cur - 2.5f) < 0.001f);
        chk("30134_restore_orig", set_cursor_scale_30134(c1.port, orig_scale) == 0);
        chk("30135_readback_orig",
            get_cursor_scale_30135(c1.port, &cur) == 0 && fabsf(cur - orig_scale) < 0.001f);
    }

    /* --- 9. Key focus: 30136, 30137, 30138, 30139, 30140 --- */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, 0u);
    chk("30137_unknown_conn_neg600",
        simple_retcode(srv, req, 0x24u, 30137, &rc, &rsz, NULL, 0) == 0 &&
            rc == PROC_NOT_FOUND && rsz == 36u);

    chk("30137_steal_c1",
        simple_retcode(c1.port, req, 0x24u, 30137, &rc, &rsz, rep, sizeof(rep)) == 0 && rc == 0 &&
            rsz == 0x28u && (tid1 = read_u32(rep, 0x24)) >= 0x65u);

    /* 30139 GetKeyFocusProcess + 30140 GetTypingFocusProcess */
    memset(req, 0, sizeof(req));
    chk("30139_get_key_focus_proc",
        simple_retcode(c1.port, req, 24u, 30139, &rc, &rsz, rep, sizeof(rep)) == 0 && rc == 0 &&
            rsz == 0x30u && read_u32(rep, 0x28) == (uint32_t)getpid() && rep[0x2c] == 0u);
    chk("30140_get_typing_focus_proc",
        simple_retcode(c1.port, req, 24u, 30140, &rc, &rsz, rep, sizeof(rep)) == 0 && rc == 0 &&
            rsz == 0x28u && read_i32(rep, 0x24) == (int32_t)getpid());

    /* Duplicate steal by same holder -> 1010; same-process bit 9 -> 1010 */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, 0u);
    chk("30137_duplicate_steal_1010",
        simple_retcode(c1.port, req, 0x24u, 30137, &rc, &rsz, NULL, 0) == 0 &&
            rc == CG_ERR_ALREADY_FOCUS && rsz == 36u);
    write_u32(req, 0x20, 0x200u);
    chk("30137_same_proc_bit9_1010",
        simple_retcode(c2.port, req, 0x24u, 30137, &rc, &rsz, NULL, 0) == 0 &&
            rc == CG_ERR_ALREADY_FOCUS && rsz == 36u);

    /* Second connection steals -> new theft id */
    write_u32(req, 0x20, 0u);
    chk("30137_steal_c2",
        simple_retcode(c2.port, req, 0x24u, 30137, &rc, &rsz, rep, sizeof(rep)) == 0 && rc == 0 &&
            rsz == 0x28u && (tid2 = read_u32(rep, 0x24)) >= 0x65u && tid2 != tid1);

    /* 30138 Release both theft ids */
    write_u32(req, 0x20, tid2);
    chk("30138_release_c2",
        simple_retcode(c2.port, req, 0x24u, 30138, &rc, &rsz, NULL, 0) == 0 && rc == 0 &&
            rsz == 36u);
    tid2 = 0;

    write_u32(req, 0x20, tid1);
    chk("30138_release_c1",
        simple_retcode(c1.port, req, 0x24u, 30138, &rc, &rsz, NULL, 0) == 0 && rc == 0 &&
            rsz == 36u);
    tid1 = 0;

    /* 30136 ModifyKeyFocus acquire then release */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    req[0x20] = 0u;
    write_u32(req, 0x24, 0u);
    chk("30136_modify_acquire",
        simple_retcode(c1.port, req, 0x28u, 30136, &rc, &rsz, NULL, 0) == 0 && rc == 0 &&
            rsz == 36u);
    req[0x20] = 1u;
    chk("30136_modify_release",
        simple_retcode(c1.port, req, 0x28u, 30136, &rc, &rsz, NULL, 0) == 0 && rc == 0 &&
            rsz == 36u);

    /* --- 10. Cursor visibility: 32016, 32017, 32018, 32019 --- */
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, 0xdeadbeefu);
    chk("32016_hide_unknown_1000",
        simple_retcode(c1.port, req, 0x24u, 32016, &rc, NULL, NULL, 0) == 0 &&
            rc == CG_ERR_FAILURE);
    chk("32018_obscure_unknown_1001",
        simple_retcode(c1.port, req, 0x24u, 32018, &rc, NULL, NULL, 0) == 0 &&
            rc == CG_ERR_ILLEGAL_ARG);

    write_u32(req, 0x20, c1.cid);
    chk("32016_hide_c1",
        simple_retcode(c1.port, req, 0x24u, 32016, &rc, &rsz, NULL, 0) == 0 && rc == 0 &&
            rsz == 36u);
    chk("32016_hide_c1_again",
        simple_retcode(c1.port, req, 0x24u, 32016, &rc, NULL, NULL, 0) == 0 && rc == 0);
    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, c1.cid);
    req[0x24] = 1u; /* force show clears hide count */
    chk("32017_force_show_c1",
        simple_retcode(c1.port, req, 0x28u, 32017, &rc, &rsz, NULL, 0) == 0 && rc == 0 &&
            rsz == 36u);

    memset(req, 0, sizeof(req));
    memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
    write_u32(req, 0x20, c1.cid);
    chk("32018_obscure_c1",
        simple_retcode(c1.port, req, 0x24u, 32018, &rc, &rsz, NULL, 0) == 0 && rc == 0 &&
            rsz == 36u);
    chk("32019_reveal_c1",
        simple_retcode(c1.port, req, 0x24u, 32019, &rc, &rsz, NULL, 0) == 0 && rc == 0 &&
            rsz == 36u);

cleanup:
    /* Restore all live desktop state even on early failure. */
    if (saved_scale && c1.port != MACH_PORT_NULL)
        (void)set_cursor_scale_30134(c1.port, orig_scale);
    if (tid2 != 0 && c2.port != MACH_PORT_NULL) {
        memset(req, 0, sizeof(req));
        memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
        write_u32(req, 0x20, tid2);
        (void)simple_retcode(c2.port, req, 0x24u, 30138, &rc, NULL, NULL, 0);
    }
    if (tid1 != 0 && c1.port != MACH_PORT_NULL) {
        memset(req, 0, sizeof(req));
        memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
        write_u32(req, 0x20, tid1);
        (void)simple_retcode(c1.port, req, 0x24u, 30138, &rc, NULL, NULL, 0);
    }
    if (c1.port != MACH_PORT_NULL && c1.cid != 0) {
        memset(req, 0, sizeof(req));
        memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
        write_u32(req, 0x20, c1.cid);
        req[0x24] = 1u;
        (void)simple_retcode(c1.port, req, 0x28u, 32017, &rc, NULL, NULL, 0);
        memset(req, 0, sizeof(req));
        memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
        write_u32(req, 0x20, c1.cid);
        (void)simple_retcode(c1.port, req, 0x24u, 32019, &rc, NULL, NULL, 0);
    }
    if (sid1 != 0 && wid1 != 0 && c1.port != MACH_PORT_NULL) {
        memset(req, 0, sizeof(req));
        memcpy(req + 0x18, &NDR_record, sizeof(NDR_record));
        write_u32(req, 0x20, wid1);
        write_u32(req, 0x24, sid1);
        (void)simple_retcode(c1.port, req, 40u, 30091, &rc, NULL, NULL, 0);
    }
    terminate_window_30005(c1.port, wid2);
    terminate_window_30005(c1.port, wid1);
    destroy_conn(&c2);
    destroy_conn(&c1);
    mach_port_deallocate(mach_task_self(), srv);

    printf("SUMMARY mig_wire_live_test checks=%d fails=%d\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
