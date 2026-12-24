/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "../../../../CoreServices/SkyLightServer/SLWireCheck.h"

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
    printf("PASS p1_live80_wire_validate_test\n");
    return 0;
}
