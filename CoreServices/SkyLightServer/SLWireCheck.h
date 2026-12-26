/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Pure-C request validation rules for SkyLightServer's window wire routines.
 * Values follow the host-measured window-server facts (P1-LIVE-80 slice 2a). */
#ifndef SL_WIRE_CHECK_H
#define SL_WIRE_CHECK_H

#include <stdint.h>
#include <string.h>

#define SL_WIRE_COMPLEX_BIT 0x80000000u
#define SL_WIRE_ERR_BAD_ARGS (-304)
#define SL_WIRE_ERR_BAD_TYPE (-300)
#define SL_WIRE_ERR_FAILURE 1000
#define SL_WIRE_ERR_ILLEGAL_ARG 1001

static inline int sl_wire_is_complex(uint32_t bits) {
    return (bits & SL_WIRE_COMPLEX_BIT) != 0;
}

/* Simple request shape: not complex and exactly the expected byte size. */
static inline int32_t sl_wire_simple_error(uint32_t bits, uint32_t size, uint32_t want_size) {
    if (sl_wire_is_complex(bits) || size != want_size)
        return SL_WIRE_ERR_BAD_ARGS;
    return 0;
}

/* Out-of-line descriptor word 2: deallocate, copy, pad, type. */
static inline int sl_wire_desc_type_ok(uint32_t flags, int require_copy) {
    if (((flags >> 24) & 0xffu) != 1u)
        return 0;
    if (require_copy && ((flags >> 8) & 0xffu) == 0u)
        return 0;
    return 1;
}

/* CreateWindow (30263): 76-byte complex request with one OOL region, type 2/3/5. */
static inline int32_t sl_wire_create_error(uint32_t bits, uint32_t msg_size, uint32_t desc_count,
                                           uint32_t desc_flags, uint32_t desc_size,
                                           uint32_t region_size, int32_t window_type) {
    if (!sl_wire_is_complex(bits) || msg_size != 76u || desc_count != 1u)
        return SL_WIRE_ERR_BAD_ARGS;
    if (!sl_wire_desc_type_ok(desc_flags, 1) || desc_size != region_size)
        return SL_WIRE_ERR_BAD_TYPE;
    if (window_type == 0 || window_type == 1)
        return SL_WIRE_ERR_FAILURE;
    if (window_type != 2 && window_type != 3 && window_type != 5)
        return SL_WIRE_ERR_ILLEGAL_ARG;
    return 0;
}

/* ShapeWindow (30242): 88-byte complex request with two OOL regions; the
 * second region may be empty. Repeated sizes must match descriptor sizes. */
static inline int32_t sl_wire_shape_error(uint32_t bits, uint32_t msg_size, uint32_t desc_count,
                                          uint32_t desc1_flags, uint32_t desc1_size,
                                          uint32_t desc2_flags, uint32_t desc2_size,
                                          uint32_t rep1_size, uint32_t rep2_size) {
    if (!sl_wire_is_complex(bits) || msg_size != 88u || desc_count != 2u)
        return SL_WIRE_ERR_BAD_ARGS;
    if (!sl_wire_desc_type_ok(desc1_flags, 0) || !sl_wire_desc_type_ok(desc2_flags, 0))
        return SL_WIRE_ERR_BAD_TYPE;
    if (desc1_size != rep1_size || desc2_size != rep2_size)
        return SL_WIRE_ERR_BAD_TYPE;
    return 0;
}

/* MoveWindowList (30008): variable simple request, 0x2c + 4n bytes. */
static inline int32_t sl_wire_move_list_error(uint32_t bits, uint32_t msg_size, uint32_t n) {
    if (sl_wire_is_complex(bits) || msg_size < 0x2cu || n > 0x400u || msg_size != 0x2cu + 4u * n)
        return SL_WIRE_ERR_BAD_ARGS;
    if (n == 0u)
        return SL_WIRE_ERR_FAILURE;
    return 0;
}

/* WarpCursorPosition (30124) interval check: after warping, 0 <= interval <= 10. */
static inline int sl_wire_warp_interval_ok(float interval) {
    return interval >= 0.0f && interval <= 10.0f;
}

/* A request connection has rights on a window only when it created it; an
 * internal port without a connection record is not restricted. */
static inline int sl_wire_holds_rights(int has_window, int same_owner, int no_connection) {
    return has_window && (same_owner || no_connection);
}

/* SubLevel requests narrow the level to a signed 16-bit short and queries
 * return it sign-extended to 32 bits. */
static inline int16_t sl_wire_sublevel_from_level(int32_t level) {
    return (int16_t)(level & 0xffff);
}

static inline int32_t sl_wire_sublevel_reply(int16_t sublevel) {
    return (int32_t)sublevel;
}

/* Reply bodies start after the 24-byte Mach header: 8-byte NDR (0, 1), then
 * the 32-bit return code, then the payload. */
static inline void sl_wire_body_header(uint8_t *body, int32_t ret) {
    uint32_t ndr[2] = {0u, 1u};
    memcpy(body, ndr, sizeof(ndr));
    memcpy(body + 8, &ret, sizeof(ret));
}

static inline void sl_wire_fill_value_body(uint8_t *body, int32_t ret, uint32_t bits) {
    sl_wire_body_header(body, ret);
    memcpy(body + 12, &bits, sizeof(bits));
}

static inline void sl_wire_fill_frame_bounds_body(uint8_t *body, int32_t ret, double x, double y,
                                                  double w, double h) {
    sl_wire_body_header(body, ret);
    memcpy(body + 12, &x, sizeof(x));
    memcpy(body + 20, &y, sizeof(y));
    memcpy(body + 28, &w, sizeof(w));
    memcpy(body + 36, &h, sizeof(h));
}

#endif /* SL_WIRE_CHECK_H */
