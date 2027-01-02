/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * Host ASan/UBSan unit tests for CoreServices/Dock/DockLayoutMath.c:
 *   1. Content-sized pill width grows/shrinks strictly with tile count (no bloated floor)
 *   2. Resolution independence across 1.0x, 1.5x, 2.0x in Modern and Classic themes
 *   3. Parabolic hover magnification pointer anchoring (0-drift under hovered tile center)
 *   4. Hit areas: exact tile hit, half-gap nearest neighbor, separator dead-zone,
 *      empty space above pill at rest, and empty margins left/right of pill
 *   5. SLSSetWindowInputRect geometry: strictly pill_local at rest (excludes empty top
 *      and side margins), expands vertically upward to cover magnified icons on hover
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "DockLayoutMath.h"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, fmt, ...)                                                                      \
    do {                                                                                           \
        if (cond) {                                                                                \
            g_pass++;                                                                              \
        } else {                                                                                   \
            g_fail++;                                                                              \
            fprintf(stderr, "FAIL [%s:%d]: " fmt "\n", __func__, __LINE__, ##__VA_ARGS__);         \
        }                                                                                          \
    } while (0)

static void test_separator_counting(void) {
    int g0[] = {0, 0, 0, 0};
    int g1[] = {0, 0, 2, 2};
    int g2[] = {0, 0, 1, 1, 2, 2};
    CHECK(dock_layout_count_separators(NULL, 0) == 0, "null groups");
    CHECK(dock_layout_count_separators(g0, 1) == 0, "single tile");
    CHECK(dock_layout_count_separators(g0, 4) == 0, "single group");
    CHECK(dock_layout_count_separators(g1, 4) == 1, "two groups -> 1 separator");
    CHECK(dock_layout_count_separators(g2, 6) == 2, "three groups -> 2 separators");
}

static void test_content_sized_pill_and_scales(void) {
    const double scales[] = {1.0, 1.5, 2.0};
    const int counts[] = {1, 3, 7, 14};

    for (int classic = 0; classic <= 1; classic++) {
        for (size_t si = 0; si < sizeof(scales) / sizeof(scales[0]); si++) {
            double sc = scales[si];
            int disp_w = (int)llround(1280.0 * sc);
            int disp_h = (int)llround(800.0 * sc);
            int prev_pill_w = 0;

            for (size_t ci = 0; ci < sizeof(counts) / sizeof(counts[0]); ci++) {
                int n = counts[ci];
                int groups[16];
                for (int i = 0; i < n; i++)
                    groups[i] = (i >= n - 2 && n >= 4) ? 2 : 0;
                int seps = dock_layout_count_separators(groups, n);

                dock_layout_metrics_t m;
                dock_style_layout_metrics_t shelf_sm = {0.0, 0.0, 0.0, 8.0,       9.0,
                                                        9.0, 4.5, 6.0, 1.0 / 6.0, 0.0};
                dock_layout_compute_metrics(disp_w, disp_h, sc, classic ? &shelf_sm : NULL, n, seps,
                                            &m);

                dock_layout_tile_t tiles[16];
                dock_layout_rect_t pill, rest_pill;
                dock_layout_compute_tiles(&m, groups, n, 0, -1, tiles, &pill, &rest_pill);

                CHECK(pill.x == rest_pill.x && pill.y == rest_pill.y && pill.w == rest_pill.w &&
                          pill.h == rest_pill.h,
                      "at rest pill == rest_pill (classic=%d sc=%.1f n=%d)", classic, sc, n);

                int expected_content_w = n * m.tile_base_px +
                                         (n > 1 ? (n - 1) * m.tile_gap_px : 0) +
                                         seps * m.sep_gap_px + m.pad_x_px * 2;
                CHECK(abs(pill.w - expected_content_w) <= 2,
                      "pill width matches content (classic=%d sc=%.1f n=%d got=%d exp=%d)", classic,
                      sc, n, pill.w, expected_content_w);

                CHECK(pill.w > prev_pill_w,
                      "pill grows strictly with tile count (classic=%d sc=%.1f n=%d w=%d prev=%d)",
                      classic, sc, n, pill.w, prev_pill_w);
                prev_pill_w = pill.w;

                /* Pill must be centered within dock overlay window within 1px */
                int left_margin = pill.x;
                int right_margin = m.dock_w - (pill.x + pill.w);
                CHECK(abs(left_margin - right_margin) <= 2,
                      "pill horizontally centered (classic=%d sc=%.1f n=%d L=%d R=%d)", classic, sc,
                      n, left_margin, right_margin);

                /* Empty magnification headroom must exist above the pill */
                CHECK(pill.y > 0, "headroom above pill exists (classic=%d sc=%.1f n=%d y=%d)",
                      classic, sc, n, pill.y);

                /* Classic sits flush at screen bottom; Modern floats by HM_DOCK_BOTTOM_MARGIN_PT */
                int pill_bottom_screen = m.dock_y + pill.y + pill.h;
                if (classic) {
                    CHECK(pill_bottom_screen == disp_h,
                          "classic pill flush with bottom (sc=%.1f bottom=%d disp_h=%d)", sc,
                          pill_bottom_screen, disp_h);
                } else {
                    CHECK(pill_bottom_screen < disp_h,
                          "modern pill floats above bottom (sc=%.1f bottom=%d disp_h=%d)", sc,
                          pill_bottom_screen, disp_h);
                }
            }
        }
    }
}

static void test_input_rect_excludes_empty_space(void) {
    const double scales[] = {1.0, 1.5, 2.0};
    int groups[] = {0, 0, 0, 0, 0, 2, 2};
    int n = (int)(sizeof(groups) / sizeof(groups[0]));
    int seps = dock_layout_count_separators(groups, n);

    for (size_t si = 0; si < sizeof(scales) / sizeof(scales[0]); si++) {
        double sc = scales[si];
        int disp_w = (int)llround(1280.0 * sc);
        int disp_h = (int)llround(800.0 * sc);

        dock_layout_metrics_t m;
        dock_layout_compute_metrics(disp_w, disp_h, sc, NULL, n, seps, &m);

        dock_layout_tile_t rest_tiles[8];
        dock_layout_rect_t rest_pill, rest_pill_copy, rest_input;
        dock_layout_compute_tiles(&m, groups, n, 0, -1, rest_tiles, &rest_pill, &rest_pill_copy);
        dock_layout_compute_input_rect(&m, rest_tiles, n, &rest_pill, 0, &rest_input);

        /* At rest: input rect == pill_local exactly */
        CHECK(rest_input.x == rest_pill.x && rest_input.y == rest_pill.y &&
                  rest_input.w == rest_pill.w && rest_input.h == rest_pill.h,
              "rest input rect equals pill_local (sc=%.1f got=%d,%d,%d,%d exp=%d,%d,%d,%d)", sc,
              rest_input.x, rest_input.y, rest_input.w, rest_input.h, rest_pill.x, rest_pill.y,
              rest_pill.w, rest_pill.h);

        /* Empty headroom above pill (y=0 .. pill.y-1) is excluded from input rect */
        CHECK(rest_input.y >= hm_pt_to_px(20.0, sc),
              "empty space above pill excluded at rest (sc=%.1f input_y=%d)", sc, rest_input.y);

        /* Left and right margins outside pill are excluded from input rect */
        CHECK(rest_input.x > 0 && (rest_input.x + rest_input.w) < m.dock_w,
              "side margins excluded at rest (sc=%.1f x=%d w=%d dock_w=%d)", sc, rest_input.x,
              rest_input.w, m.dock_w);

        /* While hovering over middle tile: input rect expands upward to cover magnified tile */
        int hover_x = rest_tiles[2].base_x;
        dock_layout_tile_t hov_tiles[8];
        dock_layout_rect_t hov_pill, hov_rest_pill, hov_input;
        dock_layout_compute_tiles(&m, groups, n, 1, hover_x, hov_tiles, &hov_pill, &hov_rest_pill);
        dock_layout_compute_input_rect(&m, hov_tiles, n, &hov_pill, 1, &hov_input);

        CHECK(hov_input.y < rest_input.y,
              "hover input rect expands upward (sc=%.1f hov_y=%d rest_y=%d)", sc, hov_input.y,
              rest_input.y);
        CHECK(hov_input.x == hov_pill.x && hov_input.w == hov_pill.w,
              "hover input rect horizontal bounds match magnified pill (sc=%.1f)", sc);
        CHECK(hov_pill.w > rest_pill.w, "magnified pill widens cleanly (sc=%.1f hov=%d rest=%d)",
              sc, hov_pill.w, rest_pill.w);
    }
}

static void test_hover_anchoring_and_hit_testing(void) {
    const double scales[] = {1.0, 2.0};
    int groups[] = {0, 0, 0, 1, 2, 2};
    int n = (int)(sizeof(groups) / sizeof(groups[0]));
    int seps = dock_layout_count_separators(groups, n);

    for (size_t si = 0; si < sizeof(scales) / sizeof(scales[0]); si++) {
        double sc = scales[si];
        int disp_w = (int)llround(1280.0 * sc);
        int disp_h = (int)llround(800.0 * sc);

        dock_layout_metrics_t m;
        dock_layout_compute_metrics(disp_w, disp_h, sc, NULL, n, seps, &m);

        dock_layout_tile_t rest_tiles[8];
        dock_layout_rect_t rest_pill, unused_pill;
        dock_layout_compute_tiles(&m, groups, n, 0, -1, rest_tiles, &rest_pill, &unused_pill);

        int mid_y = m.dock_y + rest_pill.y + rest_pill.h / 2;

        /* 1. Every tile center hits itself at rest */
        for (int i = 0; i < n; i++) {
            int sx = m.dock_x + rest_tiles[i].local_x;
            int hit = dock_layout_hit_tile(&m, rest_tiles, n, &rest_pill, 0, sx, mid_y);
            CHECK(hit == i, "rest tile center hit (sc=%.1f tile=%d got=%d)", sc, i, hit);
        }

        /* 2. Empty space above pill at rest returns -1 (not in band) */
        int above_y = m.dock_y + rest_pill.y - 2;
        CHECK(!dock_layout_in_band(&m, &rest_pill, 0, m.dock_x + rest_tiles[2].local_x, above_y),
              "above pill excluded from hit band at rest (sc=%.1f)", sc);
        CHECK(dock_layout_hit_tile(&m, rest_tiles, n, &rest_pill, 0,
                                   m.dock_x + rest_tiles[2].local_x, above_y) == -1,
              "above pill hit returns -1 at rest (sc=%.1f)", sc);

        /* 3. Empty space left/right of pill returns -1 */
        int left_out = m.dock_x + rest_pill.x - 2;
        int right_out = m.dock_x + rest_pill.x + rest_pill.w + 2;
        CHECK(dock_layout_hit_tile(&m, rest_tiles, n, &rest_pill, 0, left_out, mid_y) == -1,
              "left margin returns -1 (sc=%.1f)", sc);
        CHECK(dock_layout_hit_tile(&m, rest_tiles, n, &rest_pill, 0, right_out, mid_y) == -1,
              "right margin returns -1 (sc=%.1f)", sc);

        /* 4. Midpoint of a group separator returns -1 (never steals clicks across separator) */
        int sep_mid_local = (rest_tiles[2].local_x + rest_tiles[3].local_x) / 2;
        int sep_hit =
            dock_layout_hit_tile(&m, rest_tiles, n, &rest_pill, 0, m.dock_x + sep_mid_local, mid_y);
        CHECK(sep_hit == -1, "separator midpoint returns -1 (sc=%.1f got=%d)", sc, sep_hit);

        /* 5. Parabolic hover magnification anchors hovered tile center to cursor (<=1px drift) */
        int target = 2;
        int hover_lx = rest_tiles[target].base_x;
        dock_layout_tile_t hov_tiles[8];
        dock_layout_rect_t hov_pill, hov_rest;
        dock_layout_compute_tiles(&m, groups, n, 1, hover_lx, hov_tiles, &hov_pill, &hov_rest);

        CHECK(abs(hov_tiles[target].local_x - hover_lx) <= 1,
              "hovered tile center anchored to pointer (sc=%.1f got=%d exp=%d)", sc,
              hov_tiles[target].local_x, hover_lx);
        CHECK(hov_tiles[target].draw_size > m.tile_base_px,
              "hovered tile magnifies (sc=%.1f sz=%d base=%d)", sc, hov_tiles[target].draw_size,
              m.tile_base_px);
        CHECK(hov_tiles[target].draw_size > hov_tiles[0].draw_size,
              "hovered tile larger than distant tile (sc=%.1f)", sc);

        /* 6. While hovering, point slightly above pill over magnified icon hits hovered tile */
        int mag_top_y = m.dock_y + hov_pill.y - hm_pt_to_px(8.0, sc);
        CHECK(dock_layout_in_band(&m, &hov_pill, 1, m.dock_x + hover_lx, mag_top_y),
              "hover band covers magnified icon crown (sc=%.1f)", sc);
        CHECK(dock_layout_hit_tile(&m, hov_tiles, n, &hov_pill, 1, m.dock_x + hover_lx,
                                   mag_top_y) == target,
              "clicking magnified icon crown hits hovered tile (sc=%.1f)", sc);
    }
}

static void test_popup_clears_magnified_icons(void) {
    const double scales[] = {1.0, 1.5, 2.0};
    int groups[] = {0, 0, 0, 0, 1, 2, 2};
    int n = (int)(sizeof(groups) / sizeof(groups[0]));
    int seps = dock_layout_count_separators(groups, n);

    for (int classic = 0; classic <= 1; classic++) {
        for (size_t si = 0; si < sizeof(scales) / sizeof(scales[0]); si++) {
            double sc = scales[si];
            int disp_w = (int)llround(1280.0 * sc);
            int disp_h = (int)llround(800.0 * sc);
            int min_gap_px = hm_pt_to_px(DOCK_LAYOUT_POPUP_GAP_PT, sc);

            dock_layout_metrics_t m;
            dock_style_layout_metrics_t shelf_sm = {0.0, 0.0, 0.0, 8.0,       9.0,
                                                    9.0, 4.5, 6.0, 1.0 / 6.0, 0.0};
            dock_layout_compute_metrics(disp_w, disp_h, sc, classic ? &shelf_sm : NULL, n, seps,
                                        &m);

            dock_layout_tile_t rest_tiles[8];
            dock_layout_rect_t rest_pill, unused_pill;
            dock_layout_compute_tiles(&m, groups, n, 0, -1, rest_tiles, &rest_pill, &unused_pill);

            /* Case A: context menu over hovered middle tile (idx=2);
             * Case B: stack popover over hovered rightmost stack tile (idx=n-1). */
            struct {
                const char *kind;
                int idx;
                double w_pt;
                double h_pt;
            } cases[2] = {
                {"ctx_menu", 2, 224.0, 148.0},
                {"stack", n - 1, 280.0, 152.0},
            };

            for (int ci = 0; ci < 2; ci++) {
                int idx = cases[ci].idx;
                int hover_lx = rest_tiles[idx].base_x;
                dock_layout_tile_t hov_tiles[8];
                dock_layout_rect_t hov_pill, hov_rest;
                dock_layout_compute_tiles(&m, groups, n, 1, hover_lx, hov_tiles, &hov_pill,
                                          &hov_rest);

                int pop_w = hm_pt_to_px(cases[ci].w_pt, sc);
                int pop_h = hm_pt_to_px(cases[ci].h_pt, sc);
                int anchor_x = m.dock_x + hov_tiles[idx].local_x;
                dock_layout_rect_t pop;
                dock_layout_popup_rect(&m, hov_tiles, n, idx, disp_w, anchor_x, pop_w, pop_h, &pop);

                int pop_bottom = pop.y + pop.h;
                int hov_top_screen =
                    m.dock_y + dock_layout_tile_top_local_px(&m, hov_tiles[idx].draw_size, 1);
                int gap = hov_top_screen - pop_bottom;
                CHECK(gap >= min_gap_px - 1,
                      "%s clears magnified hovered tile (classic=%d sc=%.1f gap=%d min=%d)",
                      cases[ci].kind, classic, sc, gap, min_gap_px);

                /* Must also clear every horizontally overlapping neighbor tile */
                int span_left = pop.x - m.dock_x;
                int span_right = pop.x + pop.w - m.dock_x;
                for (int i = 0; i < n; i++) {
                    int half = hov_tiles[i].draw_size / 2;
                    if (hov_tiles[i].local_x + half < span_left ||
                        hov_tiles[i].local_x - half > span_right)
                        continue;
                    int t_top = m.dock_y +
                                dock_layout_tile_top_local_px(&m, hov_tiles[i].draw_size, i == idx);
                    int n_gap = t_top - pop_bottom;
                    CHECK(n_gap >= min_gap_px - 1,
                          "%s clears overlapping tile %d (classic=%d sc=%.1f gap=%d min=%d)",
                          cases[ci].kind, i, classic, sc, n_gap, min_gap_px);
                }

                /* And clear the Dock pill itself */
                int pill_top_screen = m.dock_y + hov_pill.y;
                CHECK(pill_top_screen - pop_bottom >= min_gap_px - 1,
                      "%s clears Dock pill (classic=%d sc=%.1f gap=%d min=%d)", cases[ci].kind,
                      classic, sc, pill_top_screen - pop_bottom, min_gap_px);
            }
        }
    }
}

static void test_running_dot_policy(void) {
    /* App and recent-app tiles show running dot iff running */
    CHECK(dock_layout_tile_shows_running_dot(DOCK_TILE_APP, 1) == 1,
          "running app shows running dot");
    CHECK(dock_layout_tile_shows_running_dot(DOCK_TILE_APP, 0) == 0,
          "stopped app hides running dot");
    CHECK(dock_layout_tile_shows_running_dot(DOCK_TILE_RECENT_APP, 1) == 1,
          "running recent app shows running dot");
    CHECK(dock_layout_tile_shows_running_dot(DOCK_TILE_RECENT_APP, 0) == 0,
          "stopped recent app hides running dot");

    /* Minimized window tiles NEVER show a running dot, even if is_running==1 */
    CHECK(dock_layout_tile_shows_running_dot(DOCK_TILE_MINIMIZED, 1) == 0,
          "minimized window tile must not show running dot");
    CHECK(dock_layout_tile_shows_running_dot(DOCK_TILE_MINIMIZED, 0) == 0,
          "minimized window tile (is_running=0) must not show running dot");

    /* Folders, files, and Trash never show a running dot */
    CHECK(dock_layout_tile_shows_running_dot(DOCK_TILE_FOLDER, 1) == 0,
          "folder tile must not show running dot");
    CHECK(dock_layout_tile_shows_running_dot(DOCK_TILE_FILE, 1) == 0,
          "file tile must not show running dot");
    CHECK(dock_layout_tile_shows_running_dot(DOCK_TILE_TRASH, 1) == 0,
          "Trash tile must not show running dot");
}

static void test_axis_generic_orientations(void) {
    int groups[] = {0, 0, 0, 1, 2, 2};
    int n = (int)(sizeof(groups) / sizeof(groups[0]));
    int seps = dock_layout_count_separators(groups, n);

    const dock_orientation_t orients[] = {DOCK_ORIENT_BOTTOM, DOCK_ORIENT_LEFT, DOCK_ORIENT_RIGHT};
    for (size_t oi = 0; oi < sizeof(orients) / sizeof(orients[0]); oi++) {
        dock_layout_metrics_t m;
        dock_layout_compute_metrics_orient(orients[oi], 1920, 1080, 1.0, NULL, n, seps, 0.0,
                                           DOCK_LAYOUT_MAG_BOOST, &m);
        dock_layout_tile_t tiles[8];
        dock_layout_rect_t pill, rest_pill;
        dock_layout_compute_tiles_anim(&m, groups, n, 0.0f, -1.0f, tiles, &pill, &rest_pill);
        CHECK(pill.w > 0 && pill.h > 0, "orientation %d produces non-empty pill", (int)orients[oi]);
        for (int i = 0; i < n; i++) {
            int sx = m.dock_x + tiles[i].local_x;
            int sy = m.dock_y + tiles[i].local_y;
            CHECK(dock_layout_hit_tile(&m, tiles, n, &pill, 0, sx, sy) == i,
                  "orientation %d hits tile %d at center", (int)orients[oi], i);
        }
        if (orients[oi] == DOCK_ORIENT_LEFT)
            CHECK(m.dock_x < 20, "left dock anchored near left edge");
        if (orients[oi] == DOCK_ORIENT_RIGHT)
            CHECK(m.dock_x + m.dock_w >= 1900, "right dock anchored near right edge");
    }
}

int main(void) {
    test_separator_counting();
    test_content_sized_pill_and_scales();
    test_input_rect_excludes_empty_space();
    test_hover_anchoring_and_hit_testing();
    test_popup_clears_magnified_icons();
    test_running_dot_policy();
    test_axis_generic_orientations();

    printf("dock_layout_hit_test: pass=%d fail=%d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
