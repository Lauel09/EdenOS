/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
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

static void test_rights(void) {
    assert(sl_wire_holds_rights(0, 0, 0) == 0);
    assert(sl_wire_holds_rights(1, 0, 0) == 0);
    assert(sl_wire_holds_rights(1, 1, 0) == 1);
    assert(sl_wire_holds_rights(1, 0, 1) == 1);
}

int main(void) {
    test_simple_error();
    test_desc_type();
    test_create_window_rules();
    test_shape_window_rules();
    test_rights();
    printf("PASS p1_live80_wire_validate_test\n");
    return 0;
}
