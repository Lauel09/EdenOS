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

    /* CA_MSG_WIN_LIST reply + maximum Mach trailer stays within 4096 bytes. */
    EXPECT_EQ(sizeof(ca_msg_win_list_rep_t) + sizeof(mach_msg_max_trailer_t) <= 4096u, 1,
              "win_list reply + max trailer <= 4096 bytes");

    /* CA_WIN_LIST_FOR_INPUT with query point respects input_rect without altering frame. */
    sls_winlist_source_t src[4];
    memset(src, 0, sizeof(src));
    /* Bottom window (app B): (100, 100, 500, 400) */
    src[0].used = 1;
    src[0].wid = 50u;
    src[0].owner_id = 0xB2u;
    src[0].owner_pid = 200;
    src[0].x = 100;
    src[0].y = 100;
    src[0].w = 500;
    src[0].h = 400;
    src[0].onscreen = 1;
    src[0].has_surface = 1;
    src[0].level = 0;
    src[0].z_order = 1u;

    /* Top window (app A) below level 20: full frame (100, 100, 500, 400),
     * input_rect restricted to left strip local (0, 0, 120, 400). */
    src[1].used = 1;
    src[1].wid = 60u;
    src[1].owner_id = 0xA1u;
    src[1].owner_pid = 100;
    src[1].x = 100;
    src[1].y = 100;
    src[1].w = 500;
    src[1].h = 400;
    src[1].has_input_rect = 1;
    src[1].input_x = 0;
    src[1].input_y = 0;
    src[1].input_w = 120;
    src[1].input_h = 400;
    src[1].onscreen = 1;
    src[1].has_surface = 1;
    src[1].level = 5;
    src[1].z_order = 2u;

    ca_win_info_t wins[CA_WIN_LIST_MAX];
    /* Query point inside top window's input_rect (150, 200): top window included with FULL frame.
     */
    uint32_t n = sls_build_win_list_entries(src, 2u, 60u, 1, 1, 150, 200, 1280u, 800u, NULL, 0, 0,
                                            NULL, wins, CA_WIN_LIST_MAX);
    EXPECT_EQ(n, 2u, "inside input_rect includes both windows");
    EXPECT_EQ(wins[1].wid, 60u, "top window stays topmost inside input_rect");
    EXPECT_EQ(wins[1].x, 100, "top window x frame preserved");
    EXPECT_EQ(wins[1].y, 100, "top window y frame preserved");
    EXPECT_EQ(wins[1].w, 500, "top window w frame preserved (not cropped to input_rect)");
    EXPECT_EQ(wins[1].h, 400, "top window h frame preserved");

    /* Query point in top window's excluded area (350, 200): top window omitted, app B exposed. */
    n = sls_build_win_list_entries(src, 2u, 60u, 1, 1, 350, 200, 1280u, 800u, NULL, 0, 0, NULL,
                                   wins, CA_WIN_LIST_MAX);
    EXPECT_EQ(n, 1u, "excluded area omits top window");
    EXPECT_EQ(wins[0].wid, 50u, "underneath app B window is exposed in excluded area");

    /* Without query point (drag capture or non-input list), top window remains with full frame. */
    n = sls_build_win_list_entries(src, 2u, 60u, 1, 0, 350, 200, 1280u, 800u, NULL, 0, 0, NULL,
                                   wins, CA_WIN_LIST_MAX);
    EXPECT_EQ(n, 2u, "for_input without query point keeps top window for capture sync");
    EXPECT_EQ(wins[1].wid, 60u, "top window present without query point");

    /* High-level overlay (Dock-style, level >= 20) with an input_rect: an input query
     * at a point inside its input_rect includes it as topmost so normal windows beneath
     * do not claim clicks routed to the overlay. Outside the input_rect it is omitted. */
    src[2].used = 1;
    src[2].wid = 70u;
    src[2].owner_id = 0xD1u;
    src[2].owner_pid = 300;
    src[2].x = 0;
    src[2].y = 300;
    src[2].w = 1280;
    src[2].h = 200;
    src[2].has_input_rect = 1;
    src[2].input_x = 10;
    src[2].input_y = 10;
    src[2].input_w = 200;
    src[2].input_h = 100;
    src[2].onscreen = 1;
    src[2].has_surface = 1;
    src[2].level = 21;
    src[2].z_order = 10u;

    n = sls_build_win_list_entries(src, 3u, 60u, 1, 1, 150, 350, 1280u, 800u, NULL, 0, 0, NULL,
                                   wins, CA_WIN_LIST_MAX);
    EXPECT_EQ(n, 3u, "input query inside overlay input_rect includes overlay");
    EXPECT_EQ(wins[2].wid, 70u, "overlay is topmost in level-sorted input list");
    EXPECT_EQ(wins[2].level, 21, "overlay keeps its high level");

    n = sls_build_win_list_entries(src, 3u, 60u, 1, 1, 150, 450, 1280u, 800u, NULL, 0, 0, NULL,
                                   wins, CA_WIN_LIST_MAX);
    EXPECT_EQ(n, 2u, "input query outside overlay input_rect omits overlay");

    n = sls_build_win_list_entries(src, 3u, 60u, 0, 0, 150, 350, 1280u, 800u, NULL, 0, 0, NULL,
                                   wins, CA_WIN_LIST_MAX);
    EXPECT_EQ(n, 2u, "non-input window list still omits level >= 20 overlay");

    /* Click-through overlay (tooltip / drag-image-like level >= 20 window with
     * ignoresMouseEvents) must not block input queries to normal windows below. */
    src[3].used = 1;
    src[3].wid = 80u;
    src[3].owner_id = 0xE1u;
    src[3].owner_pid = 400;
    src[3].x = 100;
    src[3].y = 100;
    src[3].w = 500;
    src[3].h = 400;
    src[3].onscreen = 1;
    src[3].has_surface = 1;
    src[3].level = 101; /* tooltip-like popup */
    src[3].ignores_mouse_events = 1;
    src[3].z_order = 20u;

    n = sls_build_win_list_entries(src, 4u, 60u, 1, 1, 300, 200, 1280u, 800u, NULL, 0, 0, NULL,
                                   wins, CA_WIN_LIST_MAX);
    EXPECT_EQ(n, 1u, "click-through tooltip window is omitted from input query");
    EXPECT_EQ(wins[0].wid, 50u, "window beneath click-through tooltip remains exposed");

    src[3].level = 21; /* drag-image-like level >= 20 click-through overlay */
    n = sls_build_win_list_entries(src, 4u, 60u, 1, 1, 300, 200, 1280u, 800u, NULL, 0, 0, NULL,
                                   wins, CA_WIN_LIST_MAX);
    EXPECT_EQ(n, 1u, "click-through level >= 20 overlay is omitted from input query");
    EXPECT_EQ(wins[0].wid, 50u, "window beneath click-through drag overlay remains exposed");

    /* Non-click-through level >= 20 overlay still blocks clicks as before. */
    src[3].ignores_mouse_events = 0;
    n = sls_build_win_list_entries(src, 4u, 60u, 1, 1, 300, 200, 1280u, 800u, NULL, 0, 0, NULL,
                                   wins, CA_WIN_LIST_MAX);
    EXPECT_EQ(n, 2u, "interactive overlay remains in input query");
    EXPECT_EQ(wins[1].wid, 80u, "interactive overlay is topmost at query point");

    /* Click-through also applies to ordinary windows below level 20. */
    src[1].ignores_mouse_events = 1;
    n = sls_build_win_list_entries(src, 3u, 60u, 1, 1, 150, 200, 1280u, 800u, NULL, 0, 0, NULL,
                                   wins, CA_WIN_LIST_MAX);
    EXPECT_EQ(n, 1u, "click-through normal window is omitted from input query");
    EXPECT_EQ(wins[0].wid, 50u, "click-through normal window exposes window beneath");
    src[1].ignores_mouse_events = 0;

    if (g_fails == 0)
        printf("input_rect_test: PASS\n");
    return g_fails ? 1 : 0;
}
