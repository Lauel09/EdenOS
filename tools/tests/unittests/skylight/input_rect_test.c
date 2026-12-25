/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include <limits.h>
#include <stdint.h>
#include <stdio.h>

#include "../../../../CoreServices/SkyLightServer/CARenderProto.h"
#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

static int g_fails = 0;

#define EXPECT_EQ(a, b, msg)                                                                       \
    do {                                                                                           \
        if ((a) != (b)) {                                                                          \
            fprintf(stderr, "FAIL: %s (got %lld, expected %lld)\n", (msg), (long long)(a),         \
                    (long long)(b));                                                               \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

int main(void) {
    /* Protocol constants and wire-struct sanity. */
    EXPECT_EQ(CA_MSG_WIN_SET_INPUT_RECT, 50142, "msg id matches 50142");
    EXPECT_EQ(sizeof(ca_msg_win_set_input_rect_req_t) >=
                  sizeof(mach_msg_header_t) + sizeof(uint32_t) * 2 + sizeof(int32_t) * 4,
              1, "req struct covers all fields");

    /* Disabled input rect: full window remains interactive everywhere. */
    EXPECT_EQ(sls_window_input_rect_contains(100, 100, 200, 200, 0, 10, 10, 50, 50), 1,
              "disabled input rect allows hit");

    /* Non-positive width/height also clears custom input rect. */
    EXPECT_EQ(sls_window_input_rect_contains(100, 100, 200, 200, 1, 10, 10, 0, 50), 1,
              "zero width falls back to full window");
    EXPECT_EQ(sls_window_input_rect_contains(100, 100, 200, 200, 1, 10, 10, 50, 0), 1,
              "zero height falls back to full window");
    EXPECT_EQ(sls_window_input_rect_contains(100, 100, 200, 200, 1, 10, 10, -10, 50), 1,
              "negative width falls back to full window");

    /* Dock-style window at (300, 680) with 40px magnification headroom above
     * a pill at window-local (24, 40, 600, 68) => global [324, 924) x [720, 788). */
    const int32_t wx = 300;
    const int32_t wy = 680;
    const int32_t ix = 24;
    const int32_t iy = 40;
    const int32_t iw = 600;
    const int32_t ih = 68;

    /* Transparent headroom above pill passes click through. */
    EXPECT_EQ(sls_window_input_rect_contains(500, 700, wx, wy, 1, ix, iy, iw, ih), 0,
              "headroom above pill passes through");
    EXPECT_EQ(sls_window_input_rect_contains(324, 719, wx, wy, 1, ix, iy, iw, ih), 0,
              "1px above top edge passes through");

    /* Side transparent padding passes click through. */
    EXPECT_EQ(sls_window_input_rect_contains(323, 750, wx, wy, 1, ix, iy, iw, ih), 0,
              "1px left of pill passes through");
    EXPECT_EQ(sls_window_input_rect_contains(924, 750, wx, wy, 1, ix, iy, iw, ih), 0,
              "right edge is exclusive");
    EXPECT_EQ(sls_window_input_rect_contains(500, 788, wx, wy, 1, ix, iy, iw, ih), 0,
              "bottom edge is exclusive");

    /* Inclusive corners and interior hit. */
    EXPECT_EQ(sls_window_input_rect_contains(324, 720, wx, wy, 1, ix, iy, iw, ih), 1,
              "top-left inclusive hits");
    EXPECT_EQ(sls_window_input_rect_contains(923, 787, wx, wy, 1, ix, iy, iw, ih), 1,
              "bottom-right inside hits");
    EXPECT_EQ(sls_window_input_rect_contains(600, 750, wx, wy, 1, ix, iy, iw, ih), 1,
              "center hits");

    /* Negative local offset works cleanly without UB. */
    EXPECT_EQ(sls_window_input_rect_contains(295, 675, wx, wy, 1, -10, -10, 20, 20), 1,
              "negative local offset inside hits");
    EXPECT_EQ(sls_window_input_rect_contains(310, 675, wx, wy, 1, -10, -10, 20, 20), 0,
              "negative local offset right edge exclusive");

    /* Extreme int32 coordinates do not trigger signed-integer overflow under UBSan. */
    EXPECT_EQ(sls_window_input_rect_contains(INT32_MAX, INT32_MAX, INT32_MAX - 10, INT32_MAX - 10,
                                             1, 5, 5, 100, 100),
              1, "near INT32_MAX no overflow hit");
    EXPECT_EQ(sls_window_input_rect_contains(INT32_MIN, INT32_MIN, INT32_MIN + 10, INT32_MIN + 10,
                                             1, -5, -5, 100, 100),
              0, "near INT32_MIN no overflow miss");

    if (g_fails == 0)
        printf("input_rect_test: PASS\n");
    return g_fails ? 1 : 0;
}
