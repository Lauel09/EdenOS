/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "../../../../CoreServices/SkyLightServer/SLWireCheck.h"
#include "../../../../CoreServices/SkyLightServer/SLCursorWire.h"
#include "../../../../CoreServices/SkyLightServer/SLTransitionWire.h"
#include "../../../../CoreServices/SkyLightServer/SLSessionWire.h"
#include "../../../../CoreServices/SkyLightServer/SLTapWire.h"
#include "../../../../CoreServices/SkyLightServer/SLNotifyWire.h"
#include "../../../../CoreServices/SkyLightServer/SLHotkeyWire.h"
#include "../../../../CoreServices/SkyLightServer/SLSpaceWire.h"

typedef struct win_test_ctx {
    uint32_t ids[8];
    int n;
} win_test_ctx_t;

static int test_win_exists(void *ctx, uint32_t wid) {
    const win_test_ctx_t *wc = (const win_test_ctx_t *)ctx;
    for (int i = 0; i < wc->n; i++)
        if (wc->ids[i] == wid)
            return 1;
    return 0;
}

static void test_simple_error(void) {
    assert(sl_wire_simple_error(0x131513u, 44u, 44u) == 0);
    assert(sl_wire_simple_error(0x131513u, 36u, 44u) == SL_WIRE_ERR_BAD_ARGS);
    assert(sl_wire_simple_error(0x80131513u, 44u, 44u) == SL_WIRE_ERR_BAD_ARGS);
    assert(sl_wire_simple_error(0x131513u, 40u, 36u) == SL_WIRE_ERR_BAD_ARGS);
    assert(sl_wire_simple_error(SL_WIRE_COMPLEX_BIT, 36u, 36u) == SL_WIRE_ERR_BAD_ARGS);
}

static void test_desc_type(void) {
    assert(sl_wire_desc_type_ok(0x01000101u, 1) == 1);
    assert(sl_wire_desc_type_ok(0x01000101u, 0) == 1);
    assert(sl_wire_desc_type_ok(0x00000101u, 0) == 0);
    assert(sl_wire_desc_type_ok(0x01aa0101u, 0) == 1);
    assert(sl_wire_desc_type_ok(0x01000001u, 1) == 0);
}

static void test_create_window_rules(void) {
    const uint32_t bits = 0x80131513u;
    const uint32_t okflags = 0x01000101u;
    assert(sl_wire_create_error(bits, 76u, 1u, okflags, 36u, 36u, 2) == 0);
    assert(sl_wire_create_error(bits, 76u, 1u, okflags, 36u, 36u, 3) == 0);
    assert(sl_wire_create_error(bits, 76u, 1u, okflags, 36u, 36u, 5) == 0);

    assert(sl_wire_create_error(0x00001513u, 76u, 1u, okflags, 36u, 36u, 2) ==
           SL_WIRE_ERR_BAD_ARGS);
    assert(sl_wire_create_error(bits, 72u, 1u, okflags, 36u, 36u, 2) == SL_WIRE_ERR_BAD_ARGS);
    assert(sl_wire_create_error(bits, 76u, 2u, okflags, 36u, 36u, 2) == SL_WIRE_ERR_BAD_ARGS);

    assert(sl_wire_create_error(bits, 76u, 1u, 0x00000101u, 36u, 36u, 2) == SL_WIRE_ERR_BAD_TYPE);
    assert(sl_wire_create_error(bits, 76u, 1u, 0x01000001u, 36u, 36u, 2) == SL_WIRE_ERR_BAD_TYPE);
    assert(sl_wire_create_error(bits, 76u, 1u, okflags, 36u, 32u, 2) == SL_WIRE_ERR_BAD_TYPE);

    assert(sl_wire_create_error(bits, 76u, 1u, okflags, 36u, 36u, 0) == SL_WIRE_ERR_FAILURE);
    assert(sl_wire_create_error(bits, 76u, 1u, okflags, 36u, 36u, 1) == SL_WIRE_ERR_FAILURE);
    assert(sl_wire_create_error(bits, 76u, 1u, okflags, 36u, 36u, 4) == SL_WIRE_ERR_ILLEGAL_ARG);
    assert(sl_wire_create_error(bits, 76u, 1u, okflags, 36u, 36u, -1) == SL_WIRE_ERR_ILLEGAL_ARG);

    /* Shape/type errors win over the window-type check. */
    assert(sl_wire_create_error(bits, 76u, 1u, okflags, 36u, 32u, 0) == SL_WIRE_ERR_BAD_TYPE);
}

static void test_shape_window_rules(void) {
    const uint32_t bits = 0x80131513u;
    const uint32_t okflags = 0x01000101u;
    const uint32_t client_second = 0x01aa0101u;
    assert(sl_wire_shape_error(bits, 88u, 2u, okflags, 36u, client_second, 0u, 36u, 0u) == 0);
    assert(sl_wire_shape_error(bits, 88u, 2u, okflags, 36u, okflags, 36u, 36u, 36u) == 0);

    assert(sl_wire_shape_error(0x00001513u, 88u, 2u, okflags, 36u, client_second, 0u, 36u, 0u) ==
           SL_WIRE_ERR_BAD_ARGS);
    assert(sl_wire_shape_error(bits, 76u, 2u, okflags, 36u, client_second, 0u, 36u, 0u) ==
           SL_WIRE_ERR_BAD_ARGS);
    assert(sl_wire_shape_error(bits, 88u, 1u, okflags, 36u, client_second, 0u, 36u, 0u) ==
           SL_WIRE_ERR_BAD_ARGS);

    assert(sl_wire_shape_error(bits, 88u, 2u, 0x00000101u, 36u, client_second, 0u, 36u, 0u) ==
           SL_WIRE_ERR_BAD_TYPE);
    assert(sl_wire_shape_error(bits, 88u, 2u, okflags, 36u, 0x02000101u, 0u, 36u, 0u) ==
           SL_WIRE_ERR_BAD_TYPE);
    assert(sl_wire_shape_error(bits, 88u, 2u, okflags, 36u, client_second, 0u, 32u, 0u) ==
           SL_WIRE_ERR_BAD_TYPE);
    assert(sl_wire_shape_error(bits, 88u, 2u, okflags, 36u, client_second, 1u, 36u, 0u) ==
           SL_WIRE_ERR_BAD_TYPE);
}

static void test_move_list_rules(void) {
    assert(sl_wire_move_list_error(0x131513u, 0x2cu + 4u * 3u, 3u) == 0);
    assert(sl_wire_move_list_error(0x131513u, 0x2cu + 4u * 0x400u, 0x400u) == 0);
    assert(sl_wire_move_list_error(0x131513u, 0x2cu, 0u) == SL_WIRE_ERR_FAILURE);
    assert(sl_wire_move_list_error(0x131513u, 0x2cu + 8u, 3u) == SL_WIRE_ERR_BAD_ARGS);
    assert(sl_wire_move_list_error(0x131513u, 0x28u, 0u) == SL_WIRE_ERR_BAD_ARGS);
    assert(sl_wire_move_list_error(0x131513u, 0x2cu + 4u * 0x401u, 0x401u) == SL_WIRE_ERR_BAD_ARGS);
    assert(sl_wire_move_list_error(0x80131513u, 0x2cu + 4u, 1u) == SL_WIRE_ERR_BAD_ARGS);
}

static void test_warp_interval(void) {
    assert(sl_wire_warp_interval_ok(0.0f) == 1);
    assert(sl_wire_warp_interval_ok(10.0f) == 1);
    assert(sl_wire_warp_interval_ok(5.5f) == 1);
    assert(sl_wire_warp_interval_ok(-0.001f) == 0);
    assert(sl_wire_warp_interval_ok(10.001f) == 0);
    assert(sl_wire_warp_interval_ok(NAN) == 0);
    assert(sl_wire_warp_interval_ok(INFINITY) == 0);
}

static void test_rights(void) {
    assert(sl_wire_holds_rights(0, 0, 0) == 0);
    assert(sl_wire_holds_rights(1, 0, 0) == 0);
    assert(sl_wire_holds_rights(1, 1, 0) == 1);
    assert(sl_wire_holds_rights(1, 0, 1) == 1);
}

static void test_sublevel(void) {
    assert(sl_wire_sublevel_from_level(0x12345) == (int16_t)0x2345);
    assert(sl_wire_sublevel_from_level(-1) == (int16_t)-1);
    assert(sl_wire_sublevel_from_level(0x1ffff) == (int16_t)-1);
    assert(sl_wire_sublevel_reply((int16_t)-1) == -1);
    assert(sl_wire_sublevel_reply((int16_t)0x2345) == 0x2345);
    assert(sl_wire_sublevel_reply((int16_t)-32768) == -32768);
}

static void test_reply_bodies(void) {
    uint8_t body[44];
    memset(body, 0xa5, sizeof(body));
    sl_wire_fill_value_body(body, 0, 0x3f800000u);
    uint32_t ndr[2], ret, bits;
    memcpy(ndr, body, sizeof(ndr));
    memcpy(&ret, body + 8, sizeof(ret));
    memcpy(&bits, body + 12, sizeof(bits));
    assert(ndr[0] == 0 && ndr[1] == 1 && ret == 0 && bits == 0x3f800000u);

    memset(body, 0xa5, sizeof(body));
    sl_wire_fill_value_body(body, 1000, 0);
    memcpy(&ret, body + 8, sizeof(ret));
    memcpy(&bits, body + 12, sizeof(bits));
    assert(ret == 1000 && bits == 0);

    double in[4] = {12.5, -3.25, 800.75, 600.125};
    memset(body, 0xa5, sizeof(body));
    sl_wire_fill_frame_bounds_body(body, 0, in[0], in[1], in[2], in[3]);
    double out[4];
    memcpy(out, body + 12, 8);
    memcpy((uint8_t *)out + 8, body + 20, 8);
    memcpy((uint8_t *)out + 16, body + 28, 8);
    memcpy((uint8_t *)out + 24, body + 36, 8);
    memcpy(&ret, body + 8, sizeof(ret));
    assert(ret == 0);
    for (int i = 0; i < 4; i++)
        assert(out[i] == in[i]);
}

static uint32_t put32(uint8_t *p, uint32_t off, uint32_t v) {
    memcpy(p + off, &v, 4);
    return v;
}

static void build_register_msg(uint8_t *msg, uint32_t *msg_size, uint32_t name_len,
                               uint32_t desc_size, uint32_t pixel_count_field,
                               uint32_t bitmap_count) {
    memset(msg, 0, 0x200);
    uint32_t pad = (name_len + 3u) & ~3u;
    uint32_t cnt = bitmap_count * 4u;
    uint32_t size = pad + cnt * 4u + 100u;
    put32(msg, 0x18, 1u);
    msg[0x27] = 1;
    put32(msg, 0x28, desc_size);
    put32(msg, 0x38, name_len);
    memcpy(msg + 0x3c, "test.cursor", 12);
    uint8_t *b = msg + 0x3c + pad;
    b[0] = 0;
    b[4] = 1;
    float geom[4] = {1.5f, 2.5f, 3.5f, 4.5f};
    memcpy(b + 8, geom, 16);
    put32(b, 0x20, cnt);
    put32(b, 0x24, 2u);
    put32(b, 0x28, 2u);
    put32(b, 0x2c, 0u);
    put32(b, 0x30, 0u);
    put32(b, 0x24 + cnt * 4u, pixel_count_field);
    *msg_size = size;
}

static void test_cursor_registry(void) {
    sl_cursor_registry_t reg;
    sl_cursor_registry_init(&reg);
    uint8_t msg[0x200];
    uint32_t size = 0;
    build_register_msg(msg, &size, 11u, 16u, 4u, 1u);
    uint8_t pixels[16];
    for (int i = 0; i < 16; i++)
        pixels[i] = (uint8_t)(0x10 + i);
    uint32_t cid = 99;
    assert(sl_cursor_register(&reg, 7, msg, size, 0x80131513u, pixels, sizeof(pixels), &cid) == 0);
    assert(cid == 1);
    sl_cursor_record_t *r = sl_cursor_registry_find(&reg, 7, "test.cursor");
    assert(r != NULL && r->used && r->owner == 7 && r->session == 0 && r->bitmap_count == 1);
    assert(r->geometry[0] == 1.5f && r->geometry[1] == 2.5f && r->geometry[2] == 3.5f &&
           r->geometry[3] == 4.5f);
    assert(r->bitmaps[0].w == 2 && r->bitmaps[0].h == 2);
    assert(memcmp(r->bitmaps[0].px, pixels, 16) == 0);

    /* Duplicate name replaces the connection's record, keeping geometry. */
    pixels[0] = 0xee;
    build_register_msg(msg, &size, 11u, 16u, 4u, 1u);
    assert(sl_cursor_register(&reg, 7, msg, size, 0x80131513u, pixels, sizeof(pixels), &cid) == 0);
    r = sl_cursor_registry_find(&reg, 7, "test.cursor");
    assert(r != NULL && r->bitmaps[0].px[0] == 0xee);

    /* Get reply layout. */
    uint8_t req[128];
    memset(req, 0, sizeof(req));
    uint32_t nlen = 11u, pad = 12u, req_size = 0x2cu + pad;
    put32(req, 0x24, nlen);
    memcpy(req + 0x28, "test.cursor", 12);
    put32(req, 0x28 + pad, 0x40u);
    uint8_t *out_msg = NULL, *out_ool = NULL;
    uint32_t out_msgsize = 0, out_oolsize = 0;
    assert(sl_cursor_get_reply(&reg, 7, req, req_size, 0, &out_msg, &out_msgsize, &out_ool,
                               &out_oolsize) == 0);
    assert(out_msgsize == 0x54u + 16u && out_oolsize == 16u);
    assert(sl_cursor_rd32(out_msg + 0x18) == 1u);
    assert(out_msg[0x24] == 1 && out_msg[0x25] == 1 && out_msg[0x27] == 1);
    assert(sl_cursor_rd32(out_msg + 0x28) == 16u);
    assert(sl_cursor_rd32(out_msg + 0x4c) == 4u);
    assert(sl_cursor_rd32(out_msg + 0x50) == 2u && sl_cursor_rd32(out_msg + 0x54) == 2u);
    assert(sl_cursor_rd32(out_msg + 0x58) == 0u && sl_cursor_rd32(out_msg + 0x5c) == 4u);
    assert(sl_cursor_rd32(out_msg + 0x60) == 16u);
    float g0;
    memcpy(&g0, out_msg + 0x34, 4);
    assert(g0 == 1.5f);
    assert(out_ool[0] == 0xee);
    free(out_msg);
    free(out_ool);

    /* Get errors: unknown name 1007, small buffer 1001, missing name terminator -304. */
    put32(req, 0x28, 0);
    assert(sl_cursor_get_reply(&reg, 7, req, req_size, 0, &out_msg, &out_msgsize, &out_ool,
                               &out_oolsize) == 1007);
    put32(req, 0x28, 0x40u);
    put32(req, 0x28 + pad, 0u);
    assert(sl_cursor_get_reply(&reg, 7, req, req_size, 0, &out_msg, &out_msgsize, &out_ool,
                               &out_oolsize) == 1001);
    put32(req, 0x28 + pad, 0x40u);
    assert(sl_cursor_get_reply(&reg, 7, req, req_size - 1u, 0, &out_msg, &out_msgsize, &out_ool,
                               &out_oolsize) == -304);
    assert(sl_cursor_get_reply(&reg, 7, req, req_size, 0x80000000u, &out_msg, &out_msgsize,
                               &out_ool, &out_oolsize) == -304);

    /* Register errors: bitmap overruns pixels 1001, bad descriptor type -300, bad size -304. */
    build_register_msg(msg, &size, 11u, 4u, 1u, 1u);
    assert(sl_cursor_register(&reg, 8, msg, size, 0x80131513u, pixels, 4u, &cid) == 1001);
    build_register_msg(msg, &size, 11u, 16u, 4u, 1u);
    msg[0x27] = 2;
    assert(sl_cursor_register(&reg, 8, msg, size, 0x80131513u, pixels, 16u, &cid) == -300);
    build_register_msg(msg, &size, 11u, 16u, 4u, 1u);
    assert(sl_cursor_register(&reg, 8, msg, size - 4u, 0x80131513u, pixels, 16u, &cid) == -304);
    build_register_msg(msg, &size, 11u, 16u, 4u, 1u);
    assert(sl_cursor_register(&reg, 8, msg, size, 0x00131513u, pixels, 16u, &cid) == -304);

    /* Per-connection cleanup leaves other owners and session records. */
    build_register_msg(msg, &size, 11u, 16u, 4u, 1u);
    assert(sl_cursor_register(&reg, 9, msg, size, 0x80131513u, pixels, 16u, &cid) == 0);
    build_register_msg(msg, &size, 11u, 16u, 4u, 1u);
    uint8_t *b = msg + 0x3c + 12;
    b[0] = 1;
    assert(sl_cursor_register(&reg, 10, msg, size, 0x80131513u, pixels, 16u, &cid) == 0);
    sl_cursor_registry_owner_cleanup(&reg, 9);
    for (int i = 0; i < SL_CURSOR_RECORDS; i++)
        assert(!(reg.records[i].used && reg.records[i].owner == 9 && !reg.records[i].session));
    assert(sl_cursor_registry_find(&reg, 7, "test.cursor") != NULL);
    assert(sl_cursor_registry_find(&reg, 11, "test.cursor") != NULL);
    for (int i = 0; i < SL_CURSOR_RECORDS; i++)
        if (reg.records[i].used)
            sl_cursor_record_clear(&reg.records[i]);
}

static void test_transition_registry(void) {
    sl_transition_registry_t reg;
    sl_transition_registry_init(&reg);
    assert(sl_transition_style_normalize(0) == 0);
    assert(sl_transition_style_normalize(9) == 9);
    assert(sl_transition_style_normalize(10) == -1);
    assert(sl_transition_style_normalize(0x10000000u) == 1);
    assert(sl_transition_style_normalize(0x10000002u) == 1);
    assert(sl_transition_style_normalize(0x10000001u) == 0);
    assert(sl_transition_style_normalize(0x10000003u) == 9);
    assert(sl_transition_style_normalize(0x10000004u) == -1);

    uint32_t id = 99;
    float opt[3] = {0.25f, 0.5f, 0.75f};
    assert(sl_transition_new(&reg, 5, 0, 1, 42, opt, 100.0, &id) == 0 && id == 0);
    assert(sl_transition_new(&reg, 5, 0x10000000u, 3, 42, opt, 100.0, &id) == 0 && id == 1);
    assert(sl_transition_new(&reg, 5, 12, 0, 0, opt, 100.0, &id) == 1001);
    int i = sl_transition_find(&reg, 1);
    assert(i >= 0 && reg.records[i].style == 1 && reg.records[i].window == 42 &&
           reg.records[i].flags == 3 && reg.records[i].options[2] == 0.75f);
    assert(reg.records[i].deadline == 102.0);

    assert(sl_transition_invoke(&reg, 99, 1.0f, 100.0) == 1003);
    assert(sl_transition_invoke(&reg, 1, 1.5f, 100.0) == 0);
    i = sl_transition_find(&reg, 1);
    assert(i >= 0 && reg.records[i].deadline == 101.5);
    assert(sl_transition_poll(&reg, 101.0, NULL, 0, NULL) == 501);
    uint32_t done[4];
    int ndone = 0;
    assert(sl_transition_poll(&reg, 101.5, done, 4, &ndone) == -1);
    assert(ndone == 1 && done[0] == 1 && sl_transition_find(&reg, 1) < 0);

    assert(sl_transition_new(&reg, 6, 2, 0, 0, opt, 200.0, &id) == 0);
    assert(sl_transition_release(&reg, id) == 0);
    assert(sl_transition_release(&reg, id) == 1003);
    uint32_t id7 = 0, id8 = 0;
    assert(sl_transition_new(&reg, 7, 2, 0, 0, opt, 200.0, &id7) == 0);
    assert(sl_transition_new(&reg, 8, 2, 0, 0, opt, 200.0, &id8) == 0);
    sl_transition_owner_cleanup(&reg, 7);
    assert(sl_transition_find(&reg, id7) < 0);
    assert(sl_transition_find(&reg, id8) >= 0);

    /* Table full answers 1004. */
    sl_transition_registry_init(&reg);
    for (int k = 0; k < SL_TRANSITION_MAX; k++) {
        assert(sl_transition_new(&reg, 1, 1, 0, 0, opt, 300.0, &id) == 0 && id == (uint32_t)k + 1);
    }
    assert(sl_transition_new(&reg, 1, 1, 0, 0, opt, 300.0, &id) == 1004);
    assert(sl_transition_new(&reg, 1, 0, 0, 0, opt, 300.0, &id) == 0 && id == 0);
}

static void test_session_wire(void) {
    uint8_t msg[0x200];
    memset(msg, 0, sizeof(msg));
    const char *name = "Demo";
    uint32_t nlen = 4, pad = 4, size = 0x4c + pad;
    sl_sess_wr32(msg + 0x20, 0x1111u);
    sl_sess_wr32(msg + 0x24, 0x2222u);
    sl_sess_wr32(msg + 0x28, 7u);
    sl_sess_wr32(msg + 0x30, 2u);
    sl_sess_wr32(msg + 0x34, 123u);
    sl_sess_wr32(msg + 0x3c, nlen);
    memcpy(msg + 0x40, name, nlen);
    msg[0x40 + pad] = 1;
    sl_app_registration_t reg;
    assert(sl_app_create_validate(msg, size, 0x1313u, &reg) == 0);
    assert(reg.psn_hi == 0x1111u && reg.psn_lo == 0x2222u && reg.session_id == 7u &&
           reg.app_type == 2u && reg.pid == 123u && strcmp(reg.name, "Demo") == 0);
    assert(sl_app_create_validate(msg, size, 0x80131513u, &reg) == -304);
    assert(sl_app_create_validate(msg, size - 4, 0x1313u, &reg) == -304);
    assert(sl_app_create_validate(msg, 0x4cu - 4, 0x1313u, &reg) == -304);
    sl_sess_wr32(msg + 0x3c, 0x81u);
    assert(sl_app_create_validate(msg, 0x4c + 0x84, 0x1313u, &reg) == -304);
    sl_sess_wr32(msg + 0x3c, nlen);
    sl_sess_wr32(msg + 0x30, 0u);
    assert(sl_app_create_validate(msg, size, 0x1313u, &reg) == -50);
    sl_sess_wr32(msg + 0x30, 5u);
    assert(sl_app_create_validate(msg, size, 0x1313u, &reg) == -50);
    sl_sess_wr32(msg + 0x30, 1u);
    sl_sess_wr32(msg + 0x28, 0u);
    assert(sl_app_create_validate(msg, size, 0x1313u, &reg) == -50);
    sl_sess_wr32(msg + 0x28, 7u);
    sl_sess_wr32(msg + 0x34, 1u);
    msg[0x40 + pad] = 0;
    assert(sl_app_create_validate(msg, size, 0x1313u, &reg) == -50);
    msg[0x40 + pad] = 1;
    assert(sl_app_create_validate(msg, size, 0x1313u, &reg) == 0);
    /* A zero-length name is rejected even though the shape is valid. */
    sl_sess_wr32(msg + 0x3c, 0u);
    assert(sl_app_create_validate(msg, 0x4cu, 0x1313u, &reg) == -50);
    sl_sess_wr32(msg + 0x3c, nlen);
    msg[0x40] = 0;
    assert(sl_app_create_validate(msg, size, 0x1313u, &reg) == -50);

    sl_conn_props_t props;
    sl_conn_props_init(&props);
    uint8_t pmsg[0x100];
    uint8_t ool[8] = {'h', 'e', 'l', 'l', 'o', 0, 0, 0};
    uint32_t keyn = 3u, keypad = 4u;
    memset(pmsg, 0, sizeof(pmsg));
    sl_sess_wr32(pmsg + 0x18, 1u);
    pmsg[0x27] = 1;
    sl_sess_wr32(pmsg + 0x28, 5u);
    sl_sess_wr32(pmsg + 0x34, 9u);
    sl_sess_wr32(pmsg + 0x3c, keyn);
    memcpy(pmsg + 0x40, "abc", keyn);
    sl_sess_wr32(pmsg + 0x40 + keypad, 5u);
    assert(sl_conn_prop_set(&props, pmsg, 0x44u + keypad, 0x80131513u, ool, 5u) == 0);
    assert(sl_conn_prop_set(&props, pmsg, 0x44u + keypad, 0x13u, ool, 5u) == -304);
    pmsg[0x27] = 2;
    assert(sl_conn_prop_set(&props, pmsg, 0x44u + keypad, 0x80131513u, ool, 5u) == -300);
    pmsg[0x27] = 1;
    assert(sl_conn_prop_set(&props, pmsg, 0x44u + keypad, 0x80131513u, ool, 4u) == -304);
    sl_sess_wr32(pmsg + 0x40 + keypad, 6u);
    assert(sl_conn_prop_set(&props, pmsg, 0x44u + keypad, 0x80131513u, ool, 5u) == -300);
    sl_sess_wr32(pmsg + 0x40 + keypad, 5u);
    assert(sl_conn_prop_set(&props, pmsg, 0x44u + keypad - 4u, 0x80131513u, ool, 5u) == -304);
    sl_sess_wr32(pmsg + 0x3c, 0x81u);
    assert(sl_conn_prop_set(&props, pmsg, 0x44u + 0x84u, 0x80131513u, ool, 5u) == -304);
    sl_sess_wr32(pmsg + 0x3c, keyn);

    uint8_t gmsg[0x100];
    uint8_t hdr[0x38];
    const uint8_t *data = NULL;
    uint32_t dl = 0;
    memset(gmsg, 0, sizeof(gmsg));
    sl_sess_wr32(gmsg + 0x20, 9u);
    sl_sess_wr32(gmsg + 0x28, 3u);
    memcpy(gmsg + 0x2c, "abc", 3u);
    assert(sl_conn_prop_get(&props, gmsg, 0x2cu + 4u, 0x13u, hdr, &data, &dl) == 0);
    assert(dl == 5u && data != NULL && memcmp(data, "hello", 5u) == 0);
    assert(hdr[0x18] == 1u && hdr[0x24] == 1 && hdr[0x25] == 1 && hdr[0x27] == 1);
    assert(hdr[0x28] == 5u && hdr[0x2c] == 0 && hdr[0x2d] == 1 && hdr[0x34] == 5u);
    assert(sl_conn_prop_get(&props, gmsg, 0x2cu + 4u, 0x80131513u, hdr, &data, &dl) == -304);
    assert(sl_conn_prop_get(&props, gmsg, 0x2cu + 3u, 0x13u, hdr, &data, &dl) == -304);
    sl_sess_wr32(gmsg + 0x20, 10u);
    assert(sl_conn_prop_get(&props, gmsg, 0x2cu + 4u, 0x13u, hdr, &data, &dl) == 0);
    assert(dl == 0u && data == NULL && hdr[0x28] == 0u);
    sl_sess_wr32(gmsg + 0x20, 9u);

    /* Same (cid,key) replaces the stored bytes. */
    uint8_t ool2[6] = {'w', 'o', 'r', 'l', 'd', '!'};
    sl_sess_wr32(pmsg + 0x28, 6u);
    sl_sess_wr32(pmsg + 0x40 + keypad, 6u);
    assert(sl_conn_prop_set(&props, pmsg, 0x44u + keypad, 0x80131513u, ool2, 6u) == 0);
    assert(sl_conn_prop_get(&props, gmsg, 0x2cu + 4u, 0x13u, hdr, &data, &dl) == 0);
    assert(dl == 6u && memcmp(data, "world!", 6u) == 0);

    /* Fill the table: 128 slots total; the 129th distinct entry answers 1000. */
    for (uint32_t i = 1; i < SL_CONN_PROP_SLOTS; i++) {
        sl_sess_wr32(pmsg + 0x34, i + 100u);
        sl_sess_wr32(pmsg + 0x3c, 1u);
        memcpy(pmsg + 0x40, "x", 1u);
        sl_sess_wr32(pmsg + 0x40 + 4u, 6u);
        assert(sl_conn_prop_set(&props, pmsg, 0x48u, 0x80131513u, ool2, 6u) == 0);
    }
    sl_sess_wr32(pmsg + 0x34, 999u);
    assert(sl_conn_prop_set(&props, pmsg, 0x48u, 0x80131513u, ool2, 6u) == 1000);
    sl_conn_props_clear(&props);
}

static void build_tap_msg(uint8_t *msg, uint32_t place, uint32_t options, uint32_t mask,
                          uint64_t target, uint32_t port) {
    memset(msg, 0, 0x44);
    sl_tap_wr32(msg + 0x18, 1u);
    msg[0x26] = 0x11;
    sl_tap_wr32(msg + 0x1c, port);
    sl_tap_wr32(msg + 0x30, place);
    memcpy(msg + 0x34, &target, 8);
    sl_tap_wr32(msg + 0x3c, options);
    sl_tap_wr32(msg + 0x40, mask);
}

static void test_tap_registry(void) {
    sl_tap_registry_t reg;
    sl_tap_registry_init(&reg);
    assert(reg.next_id == 1 && reg.timeout == 1.0f);
    uint8_t msg[0x44];
    build_tap_msg(msg, 2, 1, 0x1234u, 0xaabbccddeeff0011ULL, 77u);
    assert(sl_tap_place_validate(msg, 0x44, 0x80131513u) == 0);
    assert(sl_tap_place_validate(msg, 0x44, 0x131513u) == -304);
    assert(sl_tap_place_validate(msg, 0x40, 0x80131513u) == -304);
    msg[0x26] = 0x10;
    assert(sl_tap_place_validate(msg, 0x44, 0x80131513u) == -300);
    msg[0x26] = 0x11;
    sl_tap_wr32(msg + 0x30, 3u);
    assert(sl_tap_place_validate(msg, 0x44, 0x80131513u) == 1000);
    sl_tap_wr32(msg + 0x30, 2u);

    uint32_t id = 0, mask = 0;
    assert(sl_tap_place(&reg, msg, 5, 42, &id, &mask) == 0 && id == 1 && mask == 0x1234u);
    sl_tap_record_t *t = sl_tap_find(&reg, 1);
    assert(t != NULL && t->owner == 5 && t->pid == 42 && t->placement == 2 && t->options == 1 &&
           t->target == 0xaabbccddeeff0011ULL && t->port == 77u && t->enabled == 1);
    sl_tap_wr32(msg + 0x30, 0);
    sl_tap_wr32(msg + 0x40, 0x80u);
    assert(sl_tap_place(&reg, msg, 5, 42, &id, &mask) == 0 && id == 2 && mask == 0x80u);
    assert(sl_tap_place(&reg, msg, 6, 43, &id, &mask) == 0 && id == 3);

    uint32_t enabled = 99;
    assert(sl_tap_is_enabled(&reg, 99, &enabled) == 1007);
    assert(sl_tap_is_enabled(&reg, 1, &enabled) == 0 && enabled == 1u);
    assert(sl_tap_enable(&reg, 1, 0) == 0);
    assert(sl_tap_is_enabled(&reg, 1, &enabled) == 0 && enabled == 0u);
    assert(sl_tap_enable(&reg, 0, 0) == 0);
    assert(sl_tap_is_enabled(&reg, 2, &enabled) == 0 && enabled == 0u);
    assert(sl_tap_enable(&reg, 0, 1) == 0);
    assert(sl_tap_is_enabled(&reg, 3, &enabled) == 0 && enabled == 1u);
    assert(sl_tap_enable(&reg, 77, 1) == 1007);

    assert(sl_tap_count(&reg) == 3u);
    uint8_t list[3 * SL_TAP_ENTRY_BYTES];
    memset(list, 0, sizeof(list));
    assert(sl_tap_list_fill(&reg, list) == 3u);
    assert(sl_tap_rd32(list + 0) == 1u && sl_tap_rd32(list + 4) == 2u &&
           sl_tap_rd32(list + 0x10) == 0x1234u && sl_tap_rd32(list + 0x1c) == 1u);
    assert(memcmp(list + 0x20, "\x11\x00\xff\xee\xdd\xcc\xbb\xaa", 8) == 0);
    assert(sl_tap_rd32(list + 0x34) == 2u && sl_tap_rd32(list + 0x34 + 0x10) == 0x80u);

    /* Enabling all taps affects the list entries' flag. */
    assert(sl_tap_enable(&reg, 0, 0) == 0);
    assert(sl_tap_list_fill(&reg, list) == 3u);
    assert(sl_tap_rd32(list + 0x1c) == 0u && sl_tap_rd32(list + 0x34 + 0x1c) == 0u);

    sl_tap_set_timeout(&reg, 12.5f);
    assert(reg.timeout == 10.0f);
    sl_tap_set_timeout(&reg, -3.0f);
    assert(reg.timeout == 0.0f);
    float nanv = 0.0f;
    nanv = nanv / nanv;
    reg.timeout = 1.0f;
    sl_tap_set_timeout(&reg, nanv);
    assert(reg.timeout == 0.0f);

    /* Flow control: two in-flight events hold pointer motion; acking seq 1
     * leaves one in flight and lets the held motion flush. */
    sl_tap_note_sent(&reg, 1, 10, 1000.0);
    sl_tap_note_sent(&reg, 1, 11, 1001.0);
    t = sl_tap_find(&reg, 1);
    assert(t != NULL && t->ninfl == 2 && t->acked_any == 0);
    uint8_t motion[4] = {1, 2, 3, 4};
    assert(sl_tap_hold_motion(&reg, 1, motion, 4, 1002.0) == 1);
    assert(t->held_n == 4u);
    assert(sl_tap_ack(&reg, 1, 10, 1003.0) == 1);
    assert(t->acked_any == 1 && t->ninfl == 1 && t->infl[0] == 11u);
    const uint8_t *held = NULL;
    uint32_t held_n = 0;
    assert(sl_tap_take_held(&reg, 1, &held, &held_n) == 1 && held_n == 4u &&
           memcmp(held, motion, 4) == 0);
    assert(t->held_n == 0u);
    assert(sl_tap_take_held(&reg, 1, &held, &held_n) == 0);

    /* Stale in-flight ids expire; held motion reports 0 so the caller flushes it. */
    sl_tap_note_sent(&reg, 1, 12, 1002.0);
    assert(sl_tap_hold_motion(&reg, 1, motion, 4, 1003.0) == 1);
    assert(sl_tap_poll(&reg, 1003.0, NULL) == 1498);
    uint64_t expired = 0;
    assert(sl_tap_poll(&reg, 2600.0, &expired) == 0 && expired != 0);
    t = sl_tap_find(&reg, 1);
    assert(t != NULL && t->ninfl == 0 && t->held_n == 4u);
    assert(sl_tap_take_held(&reg, 1, &held, &held_n) == 1 && held_n == 4u);
    sl_tap_note_sent(&reg, 1, 14, 3000.0);
    sl_tap_note_sent(&reg, 1, 15, 3001.0);
    assert(sl_tap_hold_motion(&reg, 1, motion, 4, 3002.0) == 1);
    assert(sl_tap_poll(&reg, 3002.0, NULL) == 1498);
    assert(sl_tap_poll(&reg, 4498.0, NULL) == 2);
    expired = 0;
    assert(sl_tap_poll(&reg, 4500.0, &expired) == 0 && expired != 0);

    /* Release removes every tap of the same owner, and owner cleanup removes the rest. */
    sl_tap_record_t *kept = sl_tap_find(&reg, 2);
    assert(kept != NULL);
    assert(sl_tap_release(&reg, 1) == 0);
    assert(sl_tap_find(&reg, 1) == NULL && sl_tap_find(&reg, 2) == NULL);
    assert(sl_tap_find(&reg, 3) != NULL);
    assert(sl_tap_release(&reg, 1) == 1007);
    sl_tap_owner_cleanup(&reg, 6);
    assert(sl_tap_count(&reg) == 0u);

    /* Table full answers 1000. */
    for (int i = 0; i < SL_TAP_MAX; i++)
        assert(sl_tap_place(&reg, msg, 1, 1, &id, &mask) == 0 && id == (uint32_t)i + 4);
    assert(sl_tap_place(&reg, msg, 1, 1, &id, &mask) == 1000);
}

static void test_notify_wire(void) {
    uint8_t msg[0x100];
    memset(msg, 0, sizeof(msg));
    sl_notify_interests_t list;
    sl_sess_wr32(msg + 0x20, 2u);
    sl_sess_wr32(msg + 0x24, 100u);
    sl_sess_wr32(msg + 0x28, 115u);
    assert(sl_notify_parse_conn(msg, 0x24u + 8u, 0x1313u, &list) == 0);
    assert(list.count == 2 && list.ids[0] == 100u && list.ids[1] == 115u);
    assert(sl_notify_wants(&list, 100u) && !sl_notify_wants(&list, 114u));
    assert(sl_notify_parse_conn(msg, 0x24u + 8u, 0x80131513u, &list) == -304);
    assert(sl_notify_parse_conn(msg, 0x24u + 4u, 0x1313u, &list) == -304);
    sl_sess_wr32(msg + 0x20, SL_NOTIFY_MAX + 1);
    assert(sl_notify_parse_conn(msg, 0x24u + 4u * (SL_NOTIFY_MAX + 1), 0x1313u, &list) == -304);

    memset(msg, 0, sizeof(msg));
    sl_sess_wr32(msg + 0x20, 2u);
    sl_sess_wr32(msg + 0x24, 1u);
    sl_sess_wr32(msg + 0x28, 124u);
    assert(sl_notify_parse_proc(msg, 0x28u + 4u, 0x1313u, &list) == 0);
    assert(list.mode == 2u && list.count == 1 && list.ids[0] == 124u);
    assert(sl_notify_parse_proc(msg, 0x28u + 8u, 0x1313u, &list) == -304);
    assert(sl_notify_parse_proc(msg, 0x28u + 4u, 0x80131513u, &list) == -304);

    /* The 115 (0x73) notification must carry exactly four flag bytes. */
    assert(sl_notify_payload_ok(115u, 4u) == 1);
    assert(sl_notify_payload_ok(115u, 0u) == 0);
    assert(sl_notify_payload_ok(115u, 1u) == 0);
    assert(sl_notify_payload_ok(115u, 8u) == 0);
    assert(sl_notify_payload_ok(124u, 8u) == 1);
    assert(sl_notify_payload_ok(124u, 4u) == 0);
    assert(sl_notify_payload_ok(100u, 0u) == 1);

    sl_notify_event_t plan[6];
    uint64_t seed = sl_notify_seed_next(13);
    assert(seed == 14u);
    assert(sl_notify_seed_next(UINT64_MAX) == 1u);
    int n = sl_notify_display_plan(seed, 0x7000u, 0, plan, 6);
    assert(n == 4);
    assert(plan[0].id == 124u && plan[0].len == 8u && memcmp(plan[0].payload, &seed, 8) == 0);
    assert(plan[1].id == 100u && plan[1].len == 0u);
    assert(plan[2].id == 114u && plan[2].len == 0u);
    assert(plan[3].id == 115u && plan[3].len == 4u);
    uint32_t flags = 0;
    memcpy(&flags, plan[3].payload, 4);
    assert(flags == 0x7000u);

    n = sl_notify_display_plan(seed, 0x7000u, 1, plan, 6);
    assert(n == 5 && plan[1].id == 112u && plan[4].id == 115u);
    n = sl_notify_display_plan(seed, 0x7000u, 2, plan, 6);
    assert(n == 5 && plan[1].id == 113u && plan[4].id == 115u);
    n = sl_notify_display_plan(seed, 0x7000u, 3, plan, 6);
    assert(n == 1 && plan[0].id == 121u && plan[0].len == 0u);
    /* A short caller buffer receives only the requested prefix. */
    n = sl_notify_display_plan(seed, 0u, 0, plan, 2);
    assert(n == 4);
}

static void test_hotkey_wire(void) {
    sl_hotkey_registry_t reg;
    sl_hotkey_registry_init(&reg);
    uint32_t key = 0, mods = 0, flags = 0;
    assert(sl_hotkey_sym_value(&reg, 0, &key, &mods, &flags) == 0);
    assert(key == 65535u && mods == 53u && flags == 1572864u);
    assert(sl_hotkey_sym_is_enabled(&reg, 0) == 1);
    assert(sl_hotkey_sym_is_enabled(&reg, 3) == 1); /* invalid value but enabled */
    assert(sl_hotkey_sym_value(&reg, 3, &key, &mods, &flags) == 1007);
    assert(sl_hotkey_sym_value(&reg, SL_HOTKEY_SYM_COUNT, &key, &mods, &flags) == 1007);
    assert(sl_hotkey_sym_is_enabled(&reg, SL_HOTKEY_SYM_COUNT) == 0);
    assert(sl_hotkey_get(&reg, 5, 100, &key, &mods, &flags) == 1007);
    assert(sl_hotkey_is_enabled(&reg, 5, 100) == 1);

    uint64_t id1 = 0x1122334455667788ULL;
    assert(sl_hotkey_set(&reg, 5, id1, 0x10001u, 0x10002u, 0x12345678u) == 0);
    assert(sl_hotkey_get(&reg, 5, id1, &key, &mods, &flags) == 0);
    assert(key == 1u && mods == 2u && flags == 0x12345678u);
    uint32_t type = 0;
    assert(sl_hotkey_get_type(&reg, 5, id1, &type) == 0 && type == 6u);
    assert(sl_hotkey_get_type(&reg, 5, 999, &type) == 0 && type == 6u);
    assert(sl_hotkey_set_type(&reg, 5, id1, 0x11u) == 0);
    assert(sl_hotkey_get_type(&reg, 5, id1, &type) == 0 && type == 0x17u);
    assert(sl_hotkey_set_type(&reg, 5, id1, 0u) == 0);
    assert(sl_hotkey_get_type(&reg, 5, id1, &type) == 0 && type == 6u);
    assert(sl_hotkey_set_type(&reg, 5, 999, 1u) == 1007);
    assert(sl_hotkey_is_enabled(&reg, 5, id1) == 1);
    assert(sl_hotkey_set_enabled(&reg, 5, id1, 0) == 0);
    assert(sl_hotkey_is_enabled(&reg, 5, id1) == 0);
    assert(sl_hotkey_set_enabled(&reg, 5, 999, 0) == 1007);

    uint32_t match_owner = 0;
    uint64_t match_id = 0;
    assert(sl_hotkey_match(&reg, 2u, 0x100000u, &match_owner, &match_id) == 0);
    assert(sl_hotkey_set_enabled(&reg, 5, id1, 1) == 0);
    assert(sl_hotkey_match(&reg, 2u, (0x12345678u & SL_HOTKEY_MOD_MASK) | 0x00200001u, &match_owner,
                           &match_id) == 1);
    assert(match_owner == 5u && match_id == id1);

    /* A symbolic registration takes priority over per-connection hot keys. */
    uint64_t id2 = 222;
    assert(sl_hotkey_sym_option(&reg, 5, id2, 0) == 0);
    assert(sl_hotkey_sym_option(&reg, 5, id2, SL_HOTKEY_SYM_COUNT) == 1001);
    assert(sl_hotkey_match(&reg, 53u, 0x180000u, &match_owner, &match_id) == 1);
    assert(match_owner == 5u && match_id == id2);
    assert(sl_hotkey_sym_set_enabled(&reg, 0, 0) == 0);
    assert(sl_hotkey_match(&reg, 53u, 0x180000u, &match_owner, &match_id) == 0);
    assert(sl_hotkey_sym_set_enabled(&reg, 0, 1) == 0);
    assert(sl_hotkey_match(&reg, 53u, 0x180000u, &match_owner, &match_id) == 1);

    /* Symbolic value edits and enable state. */
    assert(sl_hotkey_sym_set_value(&reg, 5, 0, 0, 0) == 1001);
    assert(sl_hotkey_sym_set_value(&reg, SL_HOTKEY_SYM_COUNT, 1, 2, 3) == 1001);
    assert(sl_hotkey_sym_set_value(&reg, 5, 0x10041u, 0x10042u, 0xabcdu) == 0);
    assert(sl_hotkey_sym_value(&reg, 5, &key, &mods, &flags) == 0);
    assert(key == 0x41u && mods == 0x42u && flags == 0xabcdu);
    assert(sl_hotkey_sym_set_enabled(&reg, 5, 0) == 0);
    assert(sl_hotkey_sym_is_enabled(&reg, 5) == 0);
    assert(sl_hotkey_sym_set_enabled(&reg, 5, 1) == 0);
    assert(sl_hotkey_sym_is_enabled(&reg, 5) == 1);
    assert(sl_hotkey_sym_set_enabled(&reg, SL_HOTKEY_SYM_COUNT, 1) == 1001);

    /* Per-connection operating mode. */
    assert(sl_hotkey_get_mode(&reg, 5) == 0u);
    sl_hotkey_set_mode(&reg, 5, 3);
    sl_hotkey_set_mode(&reg, 5, 4);
    assert(sl_hotkey_get_mode(&reg, 5) == 4u);
    assert(sl_hotkey_get_mode(&reg, 6) == 0u);

    /* Remove drops the hot key and any symbolic registrations carrying its id. */
    assert(sl_hotkey_remove(&reg, 5, id2) == 0);
    assert(sl_hotkey_match(&reg, 53u, 0x180000u, &match_owner, &match_id) == 0);
    assert(sl_hotkey_remove(&reg, 5, id2) == 1007);
    assert(sl_hotkey_remove(&reg, 5, id1) == 0);
    assert(sl_hotkey_get(&reg, 5, id1, NULL, NULL, NULL) == 1007);

    /* Symbolic registration table full answers 1000 after replacing same (owner,sym). */
    for (uint32_t i = 0; i < SL_HOTKEY_SYMREG_MAX; i++) {
        assert(sl_hotkey_sym_option(&reg, 7, 1000u + i, i) == 0);
    }
    assert(sl_hotkey_sym_option(&reg, 7, 5000, 0) == 0); /* replaces existing owner+sym */
    assert(sl_hotkey_sym_option(&reg, 8, 6000, 1) == 1000);

    /* Owner cleanup clears hot keys, modes and symbolic registrations. */
    sl_hotkey_owner_cleanup(&reg, 7);
    sl_hotkey_owner_cleanup(&reg, 8);
    assert(sl_hotkey_set(&reg, 9, 77, 1, 2, 3) == 0);
    sl_hotkey_set_mode(&reg, 9, 2);
    assert(sl_hotkey_sym_option(&reg, 9, 78, 4) == 0);
    sl_hotkey_owner_cleanup(&reg, 9);
    assert(sl_hotkey_get(&reg, 9, 77, NULL, NULL, NULL) == 1007);
    assert(sl_hotkey_get_mode(&reg, 9) == 0u);
    assert(sl_hotkey_get(&reg, 5, id1, NULL, NULL, NULL) == 1007);
}

static void test_space_wire(void) {
    sl_space_registry_t reg;
    memset(&reg, 0, sizeof(reg));
    sl_space_init(&reg);
    assert(sl_space_find(&reg, 1) == 0);
    assert(reg.spaces[0].alpha == 1.0f && reg.spaces[0].shown == 1);
    assert(sl_space_destroy(&reg, 1) == SL_SPACE_ERR_ILLEGAL_ARG);
    assert(sl_space_destroy(&reg, 99) == SL_SPACE_ERR_ILLEGAL_ARG);

    uint64_t id2 = 0;
    assert(sl_space_create(&reg, 0, 7, &id2) == 0 && id2 == 2);
    assert(sl_space_get_type(&reg, id2) == 0);
    assert(sl_space_with_name(&reg, "desk") == 0);
    const uint8_t nm[] = "desk";
    assert(sl_space_set_name(&reg, id2, nm, 4) == 0);
    assert(sl_space_with_name(&reg, "desk") == id2);
    assert(sl_space_with_name(&reg, "other") == 0);

    /* Name wire shape: non-complex, pad4(n)+0x30, id at 0x20, n at 0x2c. */
    uint8_t m[0x200];
    memset(m, 0, sizeof(m));
    sl_space_wr64(m + 0x20, 2);
    sl_space_wr32(m + 0x2c, 4);
    memcpy(m + 0x30, "desk", 4);
    uint64_t sid = 0;
    const uint8_t *np = NULL;
    uint32_t nlen = 0;
    assert(sl_space_set_name_parse(m, 0x1313u, 0x34u, &sid, &np, &nlen) == 0);
    assert(sid == 2 && nlen == 4 && np[0] == 'd');
    assert(sl_space_set_name_parse(m, 0x1313u, 0x30u, NULL, NULL, NULL) == SL_SPACE_ERR_BAD_ARGS);
    assert(sl_space_set_name_parse(m, 0x80131513u, 0x34u, NULL, NULL, NULL) ==
           SL_SPACE_ERR_BAD_ARGS);
    sl_space_wr32(m + 0x2c, 0x401);
    assert(sl_space_set_name_parse(m, 0x1313u, 0x34u, NULL, NULL, NULL) == SL_SPACE_ERR_BAD_ARGS);

    /* Values: stored opaque bytes copy back as set; default encodes the four keys. */
    uint8_t *blob = NULL;
    uint32_t blen = 0;
    assert(sl_space_copy_values(&reg, id2, &blob, &blen) == 0 && blob != NULL);
    bp_node_t *node = NULL;
    assert(bp_decode(blob, blen, &node) == 0 && node->type == BP_DICT);
    assert(bp_dict_get(node, "id64")->u.i == 2);
    assert(bp_dict_get(node, "ManagedSpaceID")->u.i == 2);
    assert(bp_dict_get(node, "type")->u.i == 0);
    assert(strcmp(bp_dict_get(node, "uuid")->u.str.utf8, "") == 0);
    bp_free(node);
    free(blob);
    assert(sl_space_copy_values(&reg, 99, &blob, &blen) == SL_SPACE_ERR_UNKNOWN);

    bp_node_t *vd = bp_new_dict();
    assert(bp_dict_set(vd, "alpha", bp_new_int(5)) == 0);
    assert(bp_dict_set(vd, "beta", bp_new_int(6)) == 0);
    uint8_t *vb = NULL;
    size_t vn = 0;
    assert(bp_encode(vd, &vb, &vn) == 0);
    bp_free(vd);
    assert(sl_space_set_values(&reg, id2, vb, (uint32_t)vn) == 0);
    free(vb);
    uint8_t *raw = NULL;
    uint32_t rawlen = 0;
    assert(sl_space_copy_values(&reg, id2, &raw, &rawlen) == 0);
    assert(rawlen == vn);
    bp_node_t *ra = NULL;
    assert(bp_decode(raw, rawlen, &ra) == 0 && bp_dict_get(ra, "beta") != NULL);
    bp_free(ra);
    free(raw);

    bp_node_t *ka = bp_new_array();
    assert(bp_array_push(ka, bp_new_cstr("alpha")) == 0);
    uint8_t *kb = NULL;
    size_t kn = 0;
    assert(bp_encode(ka, &kb, &kn) == 0);
    bp_free(ka);
    assert(sl_space_remove_values_for_keys(&reg, id2, kb, (uint32_t)kn) == 0);
    free(kb);
    raw = NULL;
    assert(sl_space_copy_values(&reg, id2, &raw, &rawlen) == 0);
    ra = NULL;
    assert(bp_decode(raw, rawlen, &ra) == 0);
    assert(bp_dict_get(ra, "alpha") == NULL && bp_dict_get(ra, "beta") != NULL);
    bp_free(ra);
    free(raw);

    /* Owners truncate to 32, remove one, and keep insertion order. */
    uint8_t owners[4 * 40];
    for (int i = 0; i < 40; i++)
        sl_space_wr32(owners + 4 * i, 100u + (uint32_t)i);
    assert(sl_space_set_owners(&reg, id2, owners, 40) == 0);
    assert(reg.spaces[1].nown == 32);
    uint8_t outowners[4 * 32];
    uint32_t outn = 0;
    assert(sl_space_copy_owners(&reg, id2, outowners, sizeof(outowners), &outn) == 0);
    assert(outn == 128 && sl_space_rd32(outowners + 124) == 131);
    assert(sl_space_copy_owners(&reg, 99, outowners, sizeof(outowners), &outn) == 0 && outn == 0);
    assert(sl_space_remove_owner(&reg, id2, 105) == 0);
    assert(sl_space_copy_owners(&reg, id2, outowners, sizeof(outowners), &outn) == 0);
    assert(outn == 31 * 4 && sl_space_rd32(outowners + 4 * 5) == 106);

    /* Shape storage and managed display region. */
    const uint8_t sh[] = {1, 2, 3, 4, 5, 6};
    assert(sl_space_set_shape(&reg, id2, sh, sizeof(sh)) == 0);
    uint8_t shape[128];
    uint32_t sn = 0;
    assert(sl_space_copy_shape(&reg, id2, 0, 800, 600, shape, sizeof(shape), &sn) == 0);
    assert(sn == sizeof(sh) && memcmp(shape, sh, sn) == 0);
    assert(sl_space_copy_shape(&reg, id2, 1, 800, 600, shape, sizeof(shape), &sn) == 0);
    assert(sn == 36 && sl_space_rd32(shape) == 0x80000000u && sl_space_rd32(shape + 20) == 800 &&
           sl_space_rd32(shape + 24) == 600 && sl_space_rd32(shape + 32) == 0x7fffffffu);
    assert(sl_space_copy_shape(&reg, 99, 0, 0, 0, shape, sizeof(shape), &sn) ==
           SL_SPACE_ERR_UNKNOWN);
    assert(sl_space_copy_shape(&reg, 99, 1, 0, 0, shape, sizeof(shape), &sn) ==
           SL_SPACE_ERR_UNKNOWN);

    /* Alpha coercion. */
    assert(sl_space_set_alpha(&reg, id2, NAN) == 0);
    float alpha = 0;
    assert(sl_space_get_alpha(&reg, id2, &alpha) == 0 && alpha == 1.0f);
    assert(sl_space_set_alpha(&reg, id2, -2.0f) == 0);
    assert(sl_space_get_alpha(&reg, id2, &alpha) == 0 && alpha == 0.0f);
    assert(sl_space_set_alpha(&reg, id2, 3.0f) == 0);
    assert(sl_space_get_alpha(&reg, id2, &alpha) == 0 && alpha == 1.0f);
    assert(sl_space_get_alpha(&reg, 99, &alpha) == SL_SPACE_ERR_UNKNOWN);

    /* CopySpaces bit semantics: bit 2 gates, bit 0 shown, bit 1 hidden. */
    uint64_t ids[16];
    uint32_t nc = 0;
    assert(sl_space_copy_ids(&reg, 7, ids, 16, &nc) == 0 && nc == 2 && ids[0] == 1 && ids[1] == 2);
    assert(sl_space_copy_ids(&reg, 6, ids, 16, &nc) == 0 && nc == 1 && ids[0] == 2);
    assert(sl_space_copy_ids(&reg, 5, ids, 16, &nc) == 0 && nc == 1 && ids[0] == 1);
    assert(sl_space_copy_ids(&reg, 3, ids, 16, &nc) == 0 && nc == 0);
    assert(sl_space_is_menubar_visible(&reg, id2) == 1);
    assert(sl_space_is_menubar_visible(&reg, 99) == 0);

    double bounds[4];
    sl_space_revealed_menubar_bounds(&reg, id2, 1280, bounds);
    assert(bounds[0] == 0 && bounds[1] == 0 && bounds[2] == 1280 && bounds[3] == 24);
    sl_space_revealed_menubar_bounds(&reg, 99, 1280, bounds);
    assert(isinf(bounds[0]) && bounds[0] > 0 && isinf(bounds[1]) && bounds[2] == 0);
    float mb_alpha = 0, mb_extra = 0;
    uint8_t mb_hidden = 1;
    uint32_t mb_flags = 1;
    sl_space_get_menubar(&reg, 1280, bounds, &mb_alpha, &mb_hidden, &mb_flags, &mb_extra);
    assert(bounds[2] == 1280 && mb_alpha == 1.0f && mb_hidden == 0 && mb_flags == 0 &&
           mb_extra == -1.0f);

    /* Display current-space changes: type 0 needs the stand-in UUID, type 4 any UUID. */
    uint8_t uuid[16];
    memcpy(uuid, sl_space_display_uuid(), 16);
    uint8_t other_uuid[16];
    memset(other_uuid, 0xaa, sizeof(other_uuid));
    uint64_t id3 = 0, id4 = 0;
    assert(sl_space_create(&reg, 0, 7, &id3) == 0 && id3 == 3);
    assert(sl_space_display_set_current(&reg, uuid, id3) == 0);
    assert(reg.spaces[0].shown == 0 && reg.spaces[2].shown == 1);
    assert(sl_space_display_set_current(&reg, other_uuid, id2) == 0);
    assert(reg.spaces[2].shown == 1);
    assert(sl_space_display_allows_window(&reg, other_uuid, id2) == SL_SPACE_ERR_FAILURE);
    assert(sl_space_display_allows_window(&reg, uuid, id2) == 0);
    assert(sl_space_display_allows_window(&reg, uuid, id3) == 1);
    assert(sl_space_create(&reg, SL_SPACE_FULLSCREEN, 7, &id4) == 0 && id4 == 4);
    assert(sl_space_display_set_current(&reg, other_uuid, id4) == 0);
    assert(reg.spaces[3].shown == 1 && sl_space_active_space(&reg) == 4);
    assert(sl_space_display_allows_window(&reg, uuid, id4) == 1);
    assert(sl_space_is_menubar_visible(&reg, id4) == 1);
    sl_space_get_menubar(&reg, 1280, bounds, &mb_alpha, &mb_hidden, &mb_flags, &mb_extra);
    assert(bounds[2] == 1280 && bounds[3] == 24);

    /* Managed display plist and SpaceCopyValues plist decode. */
    uint8_t *plist = NULL;
    uint32_t plen = 0;
    assert(sl_space_copy_managed_display_spaces(&reg, &plist, &plen) == 0 && plist != NULL);
    bp_node_t *root = NULL;
    assert(bp_decode(plist, plen, &root) == 0 && root->type == BP_ARRAY);
    assert(root->u.arr.count == 1 && root->u.arr.items[0]->type == BP_DICT);
    bp_node_t *disp = root->u.arr.items[0];
    assert(strcmp(bp_dict_get(disp, "Display Identifier")->u.str.utf8, SL_SPACE_DISPLAY_UUID) == 0);
    const bp_node_t *cur = bp_dict_get(disp, "Current Space");
    const bp_node_t *sps = bp_dict_get(disp, "Spaces");
    assert(cur->type == BP_DICT && cur->type == BP_DICT && sps->type == BP_ARRAY);
    assert(sps->u.arr.count == 4); /* spaces 1, 2, 3 (type 0) and 4 (type 4) */
    bp_free(root);
    free(plist);

    /* Session space state: one 20-byte record naming the default space. */
    uint8_t rec[0x14];
    uint32_t cnt = 0;
    sl_space_session_state_record(rec, 9, &cnt);
    assert(cnt == 1 && sl_space_rd64(rec) == 1 && sl_space_rd32(rec + 8) == 1);

    /* Membership pairs, moves and owner cleanup. */
    win_test_ctx_t wc = {{200, 201, 202}, 3};
    uint8_t wids[12];
    sl_space_wr32(wids, 200);
    sl_space_wr32(wids + 4, 201);
    sl_space_wr32(wids + 8, 999);
    uint8_t sids[16];
    sl_space_wr64(sids, 2);
    sl_space_wr64(sids + 8, 3);
    sl_space_add_remove_pairs(&reg, 1, wids, 3, sids, 2, &wc, test_win_exists);
    assert(sl_space_mem_slot(&reg, 200, 2) >= 0 && sl_space_mem_slot(&reg, 200, 3) >= 0);
    assert(sl_space_mem_slot(&reg, 201, 2) >= 0 && sl_space_mem_slot(&reg, 999, 2) < 0);
    assert(sl_space_of_window(&reg, 200) == 2);
    sl_space_add_remove_pairs(&reg, 0, wids, 3, sids, 2, &wc, test_win_exists);
    assert(sl_space_mem_slot(&reg, 200, 2) < 0 && sl_space_mem_slot(&reg, 200, 3) < 0);
    assert(sl_space_of_window(&reg, 200) == 1);
    sl_space_add_remove_pairs(&reg, 1, wids, 1, sids, 2, &wc, test_win_exists);
    sl_space_move_windows(&reg, 3, wids, 2, &wc, test_win_exists);
    assert(sl_space_mem_slot(&reg, 200, 2) < 0 && sl_space_mem_slot(&reg, 200, 3) >= 0);
    assert(sl_space_of_window(&reg, 200) == 3);
    assert(sl_space_destroy(&reg, 3) == 0);
    assert(sl_space_mem_slot(&reg, 200, 3) < 0);

    assert(sl_space_create(&reg, 2, 42, &id2) == 0 && id2 == 5);
    sl_space_owner_cleanup(&reg, 42);
    assert(sl_space_find(&reg, 5) < 0);
    assert(sl_space_find(&reg, 1) >= 0);

    /* Request parsing errors and shapes. */
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1);
    m[0x27] = 1;
    sl_space_wr32(m + 0x28, 8);
    sl_space_wr32(m + 0x34, 3);
    sl_space_wr32(m + 0x38, 8);
    uint32_t type = 0, osz = 0;
    assert(sl_space_create_parse(m, 0x80131513u, 0x3cu, &type, &osz) == 0);
    assert(type == 3 && osz == 8);
    assert(sl_space_create_parse(m, 0x131513u, 0x3cu, &type, &osz) == SL_SPACE_ERR_BAD_ARGS);
    assert(sl_space_create_parse(m, 0x80131513u, 0x38u, &type, &osz) == SL_SPACE_ERR_BAD_ARGS);
    m[0x27] = 0;
    assert(sl_space_create_parse(m, 0x80131513u, 0x3cu, &type, &osz) == SL_SPACE_ERR_BAD_TYPE);
    m[0x27] = 1;
    sl_space_wr32(m + 0x38, 4);
    assert(sl_space_create_parse(m, 0x80131513u, 0x3cu, &type, &osz) == SL_SPACE_ERR_BAD_TYPE);

    /* SpaceWithName decodes an OOL bplist string. */
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1);
    sl_space_wr32(m + 0x28, 0);
    m[0x27] = 1;
    bp_node_t *name_node = bp_new_cstr("named");
    uint8_t *sb = NULL;
    size_t sbl = 0;
    assert(bp_encode(name_node, &sb, &sbl) == 0);
    bp_free(name_node);
    sl_space_wr32(m + 0x28, (uint32_t)sbl);
    sl_space_wr32(m + 0x34, (uint32_t)sbl);
    char name_out[SL_SPACE_NAME_MAX];
    assert(sl_space_with_name_parse(m, 0x80131513u, 0x38u, sb, (uint32_t)sbl, name_out) == 0);
    assert(strcmp(name_out, "named") == 0);
    assert(sl_space_with_name_parse(m, 0x80131513u, 0x38u, sb, (uint32_t)sbl - 1, name_out) ==
           SL_SPACE_ERR_BAD_ARGS);
    sl_space_wr32(m + 0x34, (uint32_t)sbl + 4);
    assert(sl_space_with_name_parse(m, 0x80131513u, 0x38u, sb, (uint32_t)sbl, name_out) ==
           SL_SPACE_ERR_BAD_TYPE);
    free(sb);

    /* Owners / values / shape OOL id parsing. */
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1);
    sl_space_wr32(m + 0x28, 12);
    m[0x27] = 1;
    sl_space_wr64(m + 0x34, 2);
    uint64_t pid = 0;
    sl_space_wr32(m + 0x3c, 12);
    assert(sl_space_wire_id_ool_parse(m, 0x80131513u, 0x40u, 0x40u, 0x34, 0x3c, &pid, &osz) == 0);
    assert(pid == 2 && osz == 12);
    sl_space_wr32(m + 0x3c, 11);
    assert(sl_space_wire_id_ool_parse(m, 0x80131513u, 0x40u, 0x40u, 0x34, 0x3c, &pid, &osz) ==
           SL_SPACE_ERR_BAD_TYPE);
    uint32_t own_count = 0;
    assert(sl_space_set_owners_parse(m, 0x80131513u, 0x40u, &pid, &own_count, &osz) ==
           SL_SPACE_ERR_BAD_TYPE);
    sl_space_wr32(m + 0x3c, 3);
    assert(sl_space_set_owners_parse(m, 0x80131513u, 0x40u, &pid, &own_count, &osz) == 0);
    assert(pid == 2 && own_count == 3 && osz == 12);

    /* Two OOL arrays (AddWindowsToSpaces): count/type checks and count relations. */
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 2);
    m[0x27] = 1;
    m[0x37] = 1;
    sl_space_wr32(m + 0x28, 8);
    sl_space_wr32(m + 0x38, 16);
    sl_space_wr32(m + 0x44, 2);
    sl_space_wr32(m + 0x48, 2);
    uint32_t s1 = 0, s2 = 0;
    assert(sl_space_pair_ool_parse(m, 0x80131513u, 0x4cu, &s1, &s2) == 0);
    assert(s1 == 8 && s2 == 16);
    sl_space_wr32(m + 0x48, 1);
    assert(sl_space_pair_ool_parse(m, 0x80131513u, 0x4cu, &s1, &s2) == SL_SPACE_ERR_BAD_TYPE);
    sl_space_wr32(m + 0x48, 2);
    m[0x37] = 0;
    assert(sl_space_pair_ool_parse(m, 0x80131513u, 0x4cu, &s1, &s2) == SL_SPACE_ERR_BAD_TYPE);

    /* ShowSpaces/HideSpaces, WillSwitchSpaces, MoveManagedSpaceToDisplayIndex. */
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1);
    sl_space_wr32(m + 0x28, 16);
    m[0x27] = 1;
    sl_space_wr32(m + 0x34, 2);
    uint32_t count = 0;
    assert(sl_space_show_parse(m, 0x80131513u, 0x38u, &count, &osz) == 0);
    assert(count == 2 && osz == 16);
    sl_space_wr32(m + 0x34, 1);
    assert(sl_space_show_parse(m, 0x80131513u, 0x38u, &count, &osz) == SL_SPACE_ERR_BAD_TYPE);

    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1);
    m[0x27] = 1;
    sl_space_wr32(m + 0x28, 16);
    sl_space_wr32(m + 0x34, 2);
    assert(sl_space_will_switch_parse(m, 0x80131513u, 0x38u, &count) == 0 && count == 2);
    sl_space_wr32(m + 0x34, 3);
    assert(sl_space_will_switch_parse(m, 0x80131513u, 0x38u, &count) == SL_SPACE_ERR_BAD_TYPE);

    memset(m, 0, sizeof(m));
    sl_space_wr64(m + 0x20, 2);
    sl_space_wr32(m + 0x2c, 4);
    memcpy(m + 0x30, "disp", 4);
    uint32_t nlen2 = 0;
    assert(sl_space_move_display_index_parse(m, 0x1313u, 0x38u, &sid, &nlen2) == 0);
    assert(sid == 2 && nlen2 == 4);
    sl_space_wr32(m + 0x2c, 0);
    assert(sl_space_move_display_index_parse(m, 0x1313u, 0x34u, &sid, &nlen2) ==
           SL_SPACE_ERR_FAILURE);
    sl_space_wr32(m + 0x2c, 0x81);
    assert(sl_space_move_display_index_parse(m, 0x1313u, 0x34u, &sid, &nlen2) ==
           SL_SPACE_ERR_BAD_ARGS);

    /* MoveWindowsToManagedSpace and SpaceAddWindowsAndRemoveFromSpaces shapes. */
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1);
    m[0x27] = 1;
    sl_space_wr32(m + 0x28, 8);
    sl_space_wr32(m + 0x34, 2);
    sl_space_wr64(m + 0x38, 3);
    assert(sl_space_move_windows_parse(m, 0x80131513u, 0x40u, &sid, &count) == 0);
    assert(sid == 3 && count == 2);
    sl_space_wr32(m + 0x34, 1);
    assert(sl_space_move_windows_parse(m, 0x80131513u, 0x40u, &sid, &count) ==
           SL_SPACE_ERR_BAD_TYPE);

    memset(m, 0, sizeof(m));
    sl_space_wr64(m + 0x20, 2);
    sl_space_wr32(m + 0x28, 2);
    sl_space_wr32(m + 0x2c, 200);
    sl_space_wr32(m + 0x30, 201);
    sl_space_wr32(m + 0x34, 0);
    assert(sl_space_add_windows_one_parse(m, 0x1313u, 0x38u, &sid, &count) == 0);
    assert(sid == 2 && count == 2);
    assert(sl_space_add_windows_one_parse(m, 0x1313u, 0x34u, &sid, &count) ==
           SL_SPACE_ERR_BAD_ARGS);
    sl_space_wr32(m + 0x28, 0x401);
    assert(sl_space_add_windows_one_parse(m, 0x1313u, 0x38u, &sid, &count) ==
           SL_SPACE_ERR_BAD_ARGS);

    /* u64 reply body: NDR, retcode, then the 8-byte value. */
    uint8_t body[20];
    sl_space_fill_u64_reply(body, 0, 0x1122334455667788ULL);
    uint32_t r0, r1, ret;
    uint64_t val;
    memcpy(&r0, body, 4);
    memcpy(&r1, body + 4, 4);
    memcpy(&ret, body + 8, 4);
    memcpy(&val, body + 12, 8);
    assert(r0 == 0 && r1 == 1 && ret == 0 && val == 0x1122334455667788ULL);
    sl_space_fill_u64_reply(body, 1000, 0);
    memcpy(&ret, body + 8, 4);
    memcpy(&val, body + 12, 8);
    assert(ret == 1000 && val == 0);
    sl_space_get_transform(&reg, 1, m);
    memcpy(&r0, m + 0x18, 4);
    memcpy(&r1, m + 0x1c, 4);
    float a = 0, d = 0;
    memcpy(&a, m + 0x24, 4);
    memcpy(&d, m + 0x30, 4);
    assert(r0 == 0 && r1 == 1 && a == 1.0f && d == 1.0f && m[0x3c] == 1);
}

int main(void) {
    test_simple_error();
    test_desc_type();
    test_create_window_rules();
    test_shape_window_rules();
    test_move_list_rules();
    test_warp_interval();
    test_rights();
    test_sublevel();
    test_reply_bodies();
    test_cursor_registry();
    test_transition_registry();
    test_session_wire();
    test_tap_registry();
    test_notify_wire();
    test_hotkey_wire();
    test_space_wire();
    printf("PASS p1_live80_wire_validate_test\n");
    return 0;
}
