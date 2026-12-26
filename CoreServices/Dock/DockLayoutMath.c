/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockLayoutMath.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int dock_layout_count_separators(const int *groups, int count) {
    if (!groups || count <= 1)
        return 0;
    int sep_count = 0;
    int prev_group = groups[0];
    for (int i = 1; i < count; i++) {
        if (groups[i] != prev_group)
            sep_count++;
        prev_group = groups[i];
    }
    return sep_count;
}

void dock_layout_compute_metrics(int disp_w, int disp_h, double backing_scale, int is_classic,
                                 int tile_count, int sep_count, dock_layout_metrics_t *out) {
    if (!out)
        return;
    memset(out, 0, sizeof(*out));
    if (disp_w <= 0)
        disp_w = 1280;
    if (disp_h <= 0)
        disp_h = 800;
    if (sep_count < 0)
        sep_count = 0;

    double sc = hm_clamp_scale(backing_scale);
    double screen_w_pt = hm_px_to_pt((double)disp_w, sc);
    double screen_h_pt = hm_px_to_pt((double)disp_h, sc);
    int n = (tile_count > 0) ? tile_count : 1;

    double icon_pt = hm_dock_icon_size_pt(screen_w_pt, (size_t)n);
    double gap_pt = DOCK_LAYOUT_TILE_GAP_PT;
    double sep_pt = DOCK_LAYOUT_SEP_GAP_PT;
    double pad_x_pt = DOCK_LAYOUT_PAD_X_PT;
    double margin_x_pt = DOCK_LAYOUT_MARGIN_X_PT;
    double max_dock_w_pt = screen_w_pt - margin_x_pt * 2.0;
    if (max_dock_w_pt < DOCK_LAYOUT_MIN_WIDTH_PT)
        max_dock_w_pt = DOCK_LAYOUT_MIN_WIDTH_PT;

    double mag_headroom_pt = icon_pt * (double)DOCK_LAYOUT_MAG_BOOST * 2.4;
    double rest_w_pt = (double)n * icon_pt + (double)(n > 1 ? n - 1 : 0) * gap_pt +
                       (double)sep_count * sep_pt + pad_x_pt * 2.0 + HM_SPACING_LG_PT;
    double needed_w_pt = rest_w_pt + mag_headroom_pt;

    if (needed_w_pt > max_dock_w_pt && n > 0) {
        double avail_icons_pt = max_dock_w_pt - (double)sep_count * sep_pt - pad_x_pt * 2.0 -
                                HM_SPACING_LG_PT - (double)(n > 1 ? n - 1 : 0) * HM_DOCK_PADDING_PT;
        double denom = (double)n + (double)DOCK_LAYOUT_MAG_BOOST * 2.4;
        if (avail_icons_pt > 0.0 && denom > 0.0) {
            double shrunk = floor(avail_icons_pt / denom);
            if (shrunk < HM_MIN_HIT_TARGET_PT)
                shrunk = HM_MIN_HIT_TARGET_PT;
            if (shrunk < icon_pt) {
                icon_pt = shrunk;
                gap_pt = HM_DOCK_PADDING_PT;
            }
        }
        mag_headroom_pt = icon_pt * (double)DOCK_LAYOUT_MAG_BOOST * 2.4;
        rest_w_pt = (double)n * icon_pt + (double)(n > 1 ? n - 1 : 0) * gap_pt +
                    (double)sep_count * sep_pt + pad_x_pt * 2.0 + HM_SPACING_LG_PT;
        needed_w_pt = rest_w_pt + mag_headroom_pt;
    }

    double dock_w_pt = ceil(needed_w_pt);
    if (dock_w_pt < DOCK_LAYOUT_MIN_WIDTH_PT)
        dock_w_pt = DOCK_LAYOUT_MIN_WIDTH_PT;
    if (dock_w_pt > max_dock_w_pt)
        dock_w_pt = max_dock_w_pt;

    double pill_h_pt =
        is_classic ? (icon_pt + HM_SPACING_MD_PT) : (icon_pt + HM_SPACING_MD_PT + 6.0);
    double bottom_margin_pt = is_classic ? 0.0 : HM_DOCK_BOTTOM_MARGIN_PT;
    double mag_top_pt = ceil(icon_pt * (double)DOCK_LAYOUT_MAG_BOOST) + 42.0;
    double dock_h_pt = ceil(pill_h_pt + bottom_margin_pt + mag_top_pt);
    if (dock_h_pt < DOCK_LAYOUT_MIN_HEIGHT_PT)
        dock_h_pt = DOCK_LAYOUT_MIN_HEIGHT_PT;

    HarmonyRectPt work_pt = hm_work_area_pt(screen_w_pt, screen_h_pt, pill_h_pt + bottom_margin_pt);

    out->backing_scale = sc;
    out->is_classic = is_classic ? 1 : 0;
    out->tile_base_px = hm_pt_to_px(icon_pt, sc);
    if (out->tile_base_px < 16)
        out->tile_base_px = 16;
    out->tile_gap_px = hm_pt_to_px(gap_pt, sc);
    out->sep_gap_px = hm_pt_to_px(sep_pt, sc);
    out->pad_x_px = hm_pt_to_px(pad_x_pt, sc);
    out->pill_h_px = hm_pt_to_px(pill_h_pt, sc);
    out->mag_radius_px = (float)hm_pt_to_px(DOCK_LAYOUT_MAG_RADIUS_PT, sc);

    int new_w = hm_pt_to_px(dock_w_pt, sc);
    int max_w_px = disp_w - hm_pt_to_px(HM_SPACING_LG_PT, sc);
    if (max_w_px < hm_pt_to_px(DOCK_LAYOUT_MIN_WIDTH_PT, sc))
        max_w_px = disp_w;
    if (new_w > max_w_px)
        new_w = max_w_px;
    if (new_w < hm_pt_to_px(DOCK_LAYOUT_MIN_WIDTH_PT, sc))
        new_w = hm_pt_to_px(DOCK_LAYOUT_MIN_WIDTH_PT, sc);
    if (new_w > disp_w)
        new_w = disp_w;

    int new_h = hm_pt_to_px(dock_h_pt, sc);
    if (new_h > disp_h)
        new_h = disp_h;

    int new_x = (disp_w - new_w) / 2;
    int new_y = disp_h - new_h - (is_classic ? 0 : hm_pt_to_px(HM_SPACING_XS_PT, sc));
    if (new_y < 0)
        new_y = 0;

    int pill_y_local = is_classic
                           ? (new_h - out->pill_h_px)
                           : (new_h - out->pill_h_px - hm_pt_to_px(HM_DOCK_BOTTOM_MARGIN_PT, sc));
    if (pill_y_local < 0)
        pill_y_local = 0;

    out->dock_x = new_x;
    out->dock_y = new_y;
    out->dock_w = new_w;
    out->dock_h = new_h;
    out->pill_y_local = pill_y_local;

    int dr_y = hm_pt_to_px(work_pt.y + work_pt.height, sc);
    int dr_h = disp_h - dr_y;
    if (dr_h < out->pill_h_px) {
        dr_y = new_y + pill_y_local;
        dr_h = out->pill_h_px;
    }
    out->dock_rect.x = new_x;
    out->dock_rect.y = dr_y;
    out->dock_rect.w = new_w;
    out->dock_rect.h = dr_h;
}

static dock_layout_rect_t dock_layout_pill_rect_from_span(const dock_layout_metrics_t *m,
                                                          int left_edge, int right_edge) {
    dock_layout_rect_t r = {0, m->pill_y_local, 0, m->pill_h_px};
    int edge_inset = hm_pt_to_px(DOCK_LAYOUT_EDGE_INSET_PT, m->backing_scale);
    if (edge_inset * 2 >= m->dock_w)
        edge_inset = 0;
    if (left_edge < edge_inset)
        left_edge = edge_inset;
    if (right_edge > m->dock_w - edge_inset)
        right_edge = m->dock_w - edge_inset;
    if (right_edge < left_edge)
        right_edge = left_edge;
    r.x = left_edge;
    r.y = m->pill_y_local;
    r.w = right_edge - left_edge;
    r.h = m->pill_h_px;
    return r;
}

void dock_layout_compute_tiles(const dock_layout_metrics_t *m, const int *groups, int count,
                               int hover_active, int hover_local_x, dock_layout_tile_t *out_tiles,
                               dock_layout_rect_t *out_pill_local,
                               dock_layout_rect_t *out_rest_pill_local) {
    if (!m)
        return;
    if (count <= 0 || !groups || !out_tiles) {
        dock_layout_rect_t empty = {0, m->pill_y_local, 0, m->pill_h_px};
        if (out_pill_local)
            *out_pill_local = empty;
        if (out_rest_pill_local)
            *out_rest_pill_local = empty;
        return;
    }

    int total_rest = 0;
    int prev_group = -1;
    for (int i = 0; i < count; i++) {
        int grp = groups[i];
        if (prev_group != -1 && grp != prev_group)
            total_rest += m->sep_gap_px;
        prev_group = grp;
        total_rest += m->tile_base_px;
        if (i + 1 < count)
            total_rest += m->tile_gap_px;
    }

    int rx =
        (m->dock_w > total_rest + m->pad_x_px * 2) ? (m->dock_w - total_rest) / 2 : m->pad_x_px;
    prev_group = -1;
    for (int i = 0; i < count; i++) {
        int grp = groups[i];
        if (prev_group != -1 && grp != prev_group)
            rx += m->sep_gap_px;
        prev_group = grp;
        out_tiles[i].group = grp;
        out_tiles[i].base_x = rx + m->tile_base_px / 2;
        rx += m->tile_base_px + m->tile_gap_px;
    }

    int *raw_cx = (int *)calloc((size_t)count, sizeof(int));
    if (!raw_cx)
        return;

    int total_mag = 0;
    prev_group = -1;
    for (int i = 0; i < count; i++) {
        float sc = 1.0f;
        if (hover_active && hover_local_x >= 0 && m->mag_radius_px > 0.0f) {
            float d = fabsf((float)(hover_local_x - out_tiles[i].base_x));
            if (d < m->mag_radius_px) {
                float u = 1.0f - (d / m->mag_radius_px);
                sc = 1.0f + DOCK_LAYOUT_MAG_BOOST * (u * u);
            }
        }
        out_tiles[i].scale = sc;
        out_tiles[i].draw_size = (int)llroundf((float)m->tile_base_px * sc);

        int grp = groups[i];
        if (prev_group != -1 && grp != prev_group)
            total_mag += m->sep_gap_px;
        prev_group = grp;
        raw_cx[i] = total_mag + out_tiles[i].draw_size / 2;
        total_mag += out_tiles[i].draw_size;
        if (i + 1 < count)
            total_mag += m->tile_gap_px;
    }

    int edge_inset = hm_pt_to_px(DOCK_LAYOUT_EDGE_INSET_PT, m->backing_scale);
    int delta =
        (m->dock_w > total_mag + m->pad_x_px * 2) ? (m->dock_w - total_mag) / 2 : m->pad_x_px;
    if (hover_active && hover_local_x >= 0) {
        int h = 0;
        int best_d = abs(hover_local_x - out_tiles[0].base_x);
        for (int i = 1; i < count; i++) {
            int d = abs(hover_local_x - out_tiles[i].base_x);
            if (d < best_d) {
                best_d = d;
                h = i;
            }
        }
        double half_rest = (double)m->tile_base_px * 0.5;
        double rel = (double)(hover_local_x - out_tiles[h].base_x);
        if (rel < -half_rest)
            rel = -half_rest;
        if (rel > half_rest)
            rel = half_rest;
        double t = (m->tile_base_px > 0) ? (rel / (double)m->tile_base_px) : 0.0;
        int anchored = (int)llround((double)hover_local_x - (double)raw_cx[h] -
                                    t * (double)out_tiles[h].draw_size);
        int min_delta = m->pad_x_px + edge_inset;
        int max_delta = m->dock_w - m->pad_x_px - edge_inset - total_mag;
        if (min_delta <= max_delta) {
            if (anchored < min_delta)
                anchored = min_delta;
            if (anchored > max_delta)
                anchored = max_delta;
            delta = anchored;
        } else {
            delta = (m->dock_w - total_mag) / 2;
        }
    }

    for (int i = 0; i < count; i++) {
        out_tiles[i].local_x = raw_cx[i] + delta;
    }
    free(raw_cx);

    int rest_left = out_tiles[0].base_x - m->tile_base_px / 2 - m->pad_x_px;
    int rest_right = out_tiles[count - 1].base_x + (m->tile_base_px + 1) / 2 + m->pad_x_px;
    dock_layout_rect_t rest_pill = dock_layout_pill_rect_from_span(m, rest_left, rest_right);

    int cur_left = out_tiles[0].local_x - out_tiles[0].draw_size / 2 - m->pad_x_px;
    int cur_right =
        out_tiles[count - 1].local_x + (out_tiles[count - 1].draw_size + 1) / 2 + m->pad_x_px;
    dock_layout_rect_t cur_pill = dock_layout_pill_rect_from_span(m, cur_left, cur_right);

    if (out_rest_pill_local)
        *out_rest_pill_local = rest_pill;
    if (out_pill_local)
        *out_pill_local = cur_pill;
}

int dock_layout_tile_shows_running_dot(dock_tile_kind_t kind, int is_running) {
    if (!is_running)
        return 0;
    return (kind == DOCK_TILE_PINNED || kind == DOCK_TILE_TRANSIENT) ? 1 : 0;
}

int dock_layout_tile_top_local_px(const dock_layout_metrics_t *m, int draw_size_px, int hovered) {
    if (!m)
        return 0;
    double sc = hm_clamp_scale(m->backing_scale);
    int baseline_y = m->pill_y_local + m->pill_h_px - hm_pt_to_px(m->is_classic ? 9.0 : 11.0, sc);
    int min_ty = hm_pt_to_px(DOCK_LAYOUT_MIN_TILE_TOP_PT, sc);
    int lift = hovered ? hm_pt_to_px(2.0, sc) : 0;
    int ty = baseline_y - draw_size_px - lift;
    if (ty < min_ty)
        ty = min_ty;
    return ty;
}

void dock_layout_popup_rect(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles,
                            int count, int hover_idx, int disp_w, int anchor_x_screen, int popup_w,
                            int popup_h, dock_layout_rect_t *out_rect) {
    if (!out_rect)
        return;
    memset(out_rect, 0, sizeof(*out_rect));
    if (!m || popup_w <= 0 || popup_h <= 0)
        return;

    double sc = hm_clamp_scale(m->backing_scale);
    int margin = hm_pt_to_px(8.0, sc);
    int menubar_h = hm_pt_to_px(HM_MENUBAR_HEIGHT_PT, sc);

    int px = anchor_x_screen - popup_w / 2;
    if (disp_w > 0 && px + popup_w > disp_w - margin)
        px = disp_w - popup_w - margin;
    if (px < margin)
        px = margin;

    int top_local = m->pill_y_local;
    if (tiles != NULL && count > 0) {
        int pad_x = hm_pt_to_px(4.0, sc);
        int pop_l_local = px - m->dock_x - pad_x;
        int pop_r_local = px + popup_w - m->dock_x + pad_x;
        for (int i = 0; i < count; i++) {
            int tile_l = tiles[i].local_x - tiles[i].draw_size / 2;
            int tile_r = tiles[i].local_x + (tiles[i].draw_size + 1) / 2;
            if (tile_r >= pop_l_local && tile_l <= pop_r_local) {
                int tile_top =
                    dock_layout_tile_top_local_px(m, tiles[i].draw_size, (i == hover_idx));
                if (tile_top < top_local)
                    top_local = tile_top;
            }
        }
    }

    int py = m->dock_y + top_local - popup_h - hm_pt_to_px(DOCK_LAYOUT_POPUP_GAP_PT, sc);
    if (py < menubar_h + margin)
        py = menubar_h + margin;

    out_rect->x = px;
    out_rect->y = py;
    out_rect->w = popup_w;
    out_rect->h = popup_h;
}

void dock_layout_compute_input_rect(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles,
                                    int count, const dock_layout_rect_t *pill_local,
                                    int hover_active, dock_layout_rect_t *out_input_rect) {
    if (!out_input_rect)
        return;
    memset(out_input_rect, 0, sizeof(*out_input_rect));
    if (!m || !pill_local || count <= 0 || pill_local->w <= 0 || pill_local->h <= 0)
        return;

    int x0 = pill_local->x;
    int x1 = pill_local->x + pill_local->w;
    if (x0 < 0)
        x0 = 0;
    if (x1 > m->dock_w)
        x1 = m->dock_w;
    if (x1 <= x0)
        return;

    int bottom_y = pill_local->y + pill_local->h;
    if (bottom_y > m->dock_h)
        bottom_y = m->dock_h;

    int top_y = pill_local->y;
    if (hover_active) {
        double sc = hm_clamp_scale(m->backing_scale);
        int hover_top = pill_local->y - hm_pt_to_px(DOCK_LAYOUT_HOVER_BAND_EXTRA_PT, sc);
        if (hover_top < top_y)
            top_y = hover_top;
        if (tiles != NULL) {
            for (int i = 0; i < count; i++) {
                int ty = dock_layout_tile_top_local_px(m, tiles[i].draw_size, 1);
                if (ty < top_y)
                    top_y = ty;
            }
        }
    }
    if (top_y < 0)
        top_y = 0;
    if (bottom_y <= top_y)
        return;

    out_input_rect->x = x0;
    out_input_rect->y = top_y;
    out_input_rect->w = x1 - x0;
    out_input_rect->h = bottom_y - top_y;
}

int dock_layout_in_band(const dock_layout_metrics_t *m, const dock_layout_rect_t *pill_local,
                        int hover_active, int sx, int sy) {
    if (!m || m->dock_w <= 0 || m->dock_h <= 0)
        return 0;

    int left_x = m->dock_x;
    int right_x = m->dock_x + m->dock_w;
    int top_y = m->dock_y + m->pill_y_local;
    int bottom_y = m->dock_y + m->pill_y_local + m->pill_h_px;

    if (pill_local && pill_local->w > 0 && pill_local->h > 0) {
        left_x = m->dock_x + pill_local->x;
        right_x = left_x + pill_local->w;
        top_y = m->dock_y + pill_local->y;
        bottom_y = top_y + pill_local->h;
    }
    if (hover_active) {
        double sc = hm_clamp_scale(m->backing_scale);
        int extra_top = top_y - hm_pt_to_px(DOCK_LAYOUT_HOVER_BAND_EXTRA_PT, sc);
        if (extra_top < m->dock_y)
            extra_top = m->dock_y;
        top_y = extra_top;
        if (bottom_y < m->dock_y + m->dock_h)
            bottom_y = m->dock_y + m->dock_h;
    }

    return (sx >= left_x && sx < right_x && sy >= top_y && sy < bottom_y);
}

int dock_layout_hit_tile(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles, int count,
                         const dock_layout_rect_t *pill_local, int hover_active, int sx, int sy) {
    if (!m || !tiles || count <= 0)
        return -1;
    if (!dock_layout_in_band(m, pill_local, hover_active, sx, sy))
        return -1;

    int lx = sx - m->dock_x;

    /* Pass 1: exact hit inside rendered icon bounds [local_x - sz/2, local_x + (sz+1)/2] */
    for (int i = 0; i < count; i++) {
        int left = tiles[i].local_x - tiles[i].draw_size / 2;
        int right = tiles[i].local_x + (tiles[i].draw_size + 1) / 2;
        if (lx >= left && lx <= right)
            return i;
    }

    /* Pass 2: inter-tile gap nearest-neighbor strictly within half-gap (never steals across separators) */
    int best = -1;
    int best_dist = 0x7fffffff;
    int gap_half = m->tile_gap_px / 2;
    for (int i = 0; i < count; i++) {
        int d = abs(lx - tiles[i].local_x);
        int max_d = tiles[i].draw_size / 2 + gap_half;
        if (d <= max_d && d < best_dist) {
            best_dist = d;
            best = i;
        }
    }
    return best;
}
