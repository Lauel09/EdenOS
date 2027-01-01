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

static bool dock_orient_is_vertical(dock_orientation_t o) {
    return (o == DOCK_ORIENT_LEFT || o == DOCK_ORIENT_RIGHT);
}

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

void dock_layout_compute_metrics_orient(dock_orientation_t orient, int disp_w, int disp_h,
                                        double backing_scale,
                                        const dock_style_layout_metrics_t *style_metrics,
                                        int tile_count, int sep_count, double tile_size_override_pt,
                                        float mag_boost, dock_layout_metrics_t *out) {
    if (!out)
        return;
    memset(out, 0, sizeof(*out));
    if (disp_w <= 0)
        disp_w = 1280;
    if (disp_h <= 0)
        disp_h = 800;
    if (sep_count < 0)
        sep_count = 0;
    if (mag_boost < 0.0f)
        mag_boost = 0.0f;

    bool vert = dock_orient_is_vertical(orient);
    double sc = hm_clamp_scale(backing_scale);
    double screen_w_pt = hm_px_to_pt((double)disp_w, sc);
    double screen_h_pt = hm_px_to_pt((double)disp_h, sc);
    double screen_axis_pt = vert ? screen_h_pt : screen_w_pt;
    int n = (tile_count > 0) ? tile_count : 1;

    double icon_pt = (tile_size_override_pt > 0.0)
                         ? tile_size_override_pt
                         : hm_dock_icon_size_pt(screen_axis_pt, (size_t)n);
    double gap_pt = DOCK_LAYOUT_TILE_GAP_PT;
    double sep_pt = DOCK_LAYOUT_SEP_GAP_PT;
    double pad_axis_pt = DOCK_LAYOUT_PAD_X_PT;
    double margin_axis_pt = DOCK_LAYOUT_MARGIN_X_PT;
    double mb_pt = (style_metrics && style_metrics->menu_bar_height_pt > 0.0)
                       ? style_metrics->menu_bar_height_pt
                       : HM_MENUBAR_HEIGHT_PT;
    double max_axis_pt = screen_axis_pt - margin_axis_pt * 2.0;
    if (vert)
        max_axis_pt -= mb_pt;
    if (max_axis_pt < DOCK_LAYOUT_MIN_WIDTH_PT)
        max_axis_pt = DOCK_LAYOUT_MIN_WIDTH_PT;

    double mag_headroom_pt = icon_pt * (double)mag_boost * 2.4;
    double rest_axis_pt = (double)n * icon_pt + (double)(n > 1 ? n - 1 : 0) * gap_pt +
                          (double)sep_count * sep_pt + pad_axis_pt * 2.0 + HM_SPACING_LG_PT;
    double needed_axis_pt = rest_axis_pt + mag_headroom_pt;

    if (needed_axis_pt > max_axis_pt && n > 0) {
        double avail_icons_pt = max_axis_pt - (double)sep_count * sep_pt - pad_axis_pt * 2.0 -
                                HM_SPACING_LG_PT - (double)(n > 1 ? n - 1 : 0) * HM_DOCK_PADDING_PT;
        double denom = (double)n + (double)mag_boost * 2.4;
        if (avail_icons_pt > 0.0 && denom > 0.0) {
            double shrunk = floor(avail_icons_pt / denom);
            if (shrunk < HM_MIN_HIT_TARGET_PT)
                shrunk = HM_MIN_HIT_TARGET_PT;
            if (shrunk < icon_pt) {
                icon_pt = shrunk;
                gap_pt = HM_DOCK_PADDING_PT;
            }
        }
        mag_headroom_pt = icon_pt * (double)mag_boost * 2.4;
        rest_axis_pt = (double)n * icon_pt + (double)(n > 1 ? n - 1 : 0) * gap_pt +
                       (double)sep_count * sep_pt + pad_axis_pt * 2.0 + HM_SPACING_LG_PT;
        needed_axis_pt = rest_axis_pt + mag_headroom_pt;
    }

    double dock_axis_pt = ceil(needed_axis_pt);
    if (dock_axis_pt < DOCK_LAYOUT_MIN_WIDTH_PT)
        dock_axis_pt = DOCK_LAYOUT_MIN_WIDTH_PT;
    if (dock_axis_pt > max_axis_pt)
        dock_axis_pt = max_axis_pt;

    double extra_cross_pt = style_metrics ? style_metrics->pill_extra_cross_pt : 6.0;
    double edge_margin_pt =
        style_metrics ? style_metrics->edge_margin_pt : HM_DOCK_BOTTOM_MARGIN_PT;
    double outer_pad_pt = style_metrics ? style_metrics->outer_pad_pt : HM_SPACING_XS_PT;
    double baseline_inset_pt = (style_metrics && style_metrics->baseline_inset_pt > 0.0)
                                   ? style_metrics->baseline_inset_pt
                                   : 12.0;

    double pill_thick_pt = icon_pt + HM_SPACING_MD_PT + extra_cross_pt;
    double mag_cross_pt = ceil(icon_pt * (double)mag_boost) + 42.0;
    double dock_cross_pt = ceil(pill_thick_pt + edge_margin_pt + mag_cross_pt);
    if (dock_cross_pt < DOCK_LAYOUT_MIN_HEIGHT_PT)
        dock_cross_pt = DOCK_LAYOUT_MIN_HEIGHT_PT;

    out->orientation = orient;
    out->backing_scale = sc;
    out->menu_bar_height_pt = mb_pt;
    out->edge_margin_pt = edge_margin_pt;
    out->outer_pad_pt = outer_pad_pt;
    out->pill_extra_cross_pt = extra_cross_pt;
    out->baseline_inset_pt = baseline_inset_pt;
    out->disp_w = disp_w;
    out->disp_h = disp_h;
    out->tile_base_px = hm_pt_to_px(icon_pt, sc);
    if (out->tile_base_px < 16)
        out->tile_base_px = 16;
    out->tile_gap_px = hm_pt_to_px(gap_pt, sc);
    out->sep_gap_px = hm_pt_to_px(sep_pt, sc);
    out->pad_axis_px = hm_pt_to_px(pad_axis_pt, sc);
    out->pill_thick_px = hm_pt_to_px(pill_thick_pt, sc);
    out->mag_radius_px = (float)hm_pt_to_px(DOCK_LAYOUT_MAG_RADIUS_PT, sc);
    out->mag_boost = mag_boost;

    int disp_axis_px = vert ? disp_h : disp_w;
    int disp_cross_px = vert ? disp_w : disp_h;

    int axis_len = hm_pt_to_px(dock_axis_pt, sc);
    int max_axis_px = disp_axis_px - hm_pt_to_px(HM_SPACING_LG_PT, sc);
    if (max_axis_px < hm_pt_to_px(DOCK_LAYOUT_MIN_WIDTH_PT, sc))
        max_axis_px = disp_axis_px;
    if (axis_len > max_axis_px)
        axis_len = max_axis_px;
    if (axis_len < hm_pt_to_px(DOCK_LAYOUT_MIN_WIDTH_PT, sc))
        axis_len = hm_pt_to_px(DOCK_LAYOUT_MIN_WIDTH_PT, sc);
    if (axis_len > disp_axis_px)
        axis_len = disp_axis_px;

    int cross_len = hm_pt_to_px(dock_cross_pt, sc);
    if (cross_len > disp_cross_px)
        cross_len = disp_cross_px;

    out->axis_len_px = axis_len;
    out->cross_len_px = cross_len;

    int edge_gap_px = (edge_margin_pt > 0.0) ? hm_pt_to_px(edge_margin_pt, sc) : 0;
    int outer_pad_px = (outer_pad_pt > 0.0) ? hm_pt_to_px(outer_pad_pt, sc) : 0;

    if (orient == DOCK_ORIENT_BOTTOM) {
        int new_x = (disp_w - axis_len) / 2;
        int new_y = disp_h - cross_len - outer_pad_px;
        if (new_y < 0)
            new_y = 0;
        int pill_y = cross_len - out->pill_thick_px - edge_gap_px;
        if (pill_y < 0)
            pill_y = 0;

        out->dock_x = new_x;
        out->dock_y = new_y;
        out->dock_w = axis_len;
        out->dock_h = cross_len;
        out->pill_cross_local = pill_y;

        HarmonyRectPt work_pt =
            hm_work_area_pt(screen_w_pt, screen_h_pt, pill_thick_pt + edge_margin_pt);
        int dr_y = hm_pt_to_px(work_pt.y + work_pt.height, sc);
        int dr_h = disp_h - dr_y;
        if (dr_h < out->pill_thick_px) {
            dr_y = new_y + pill_y;
            dr_h = out->pill_thick_px;
        }
        out->dock_rect.x = new_x;
        out->dock_rect.y = dr_y;
        out->dock_rect.w = axis_len;
        out->dock_rect.h = dr_h;
    } else if (orient == DOCK_ORIENT_LEFT) {
        int menu_px = hm_pt_to_px(mb_pt, sc);
        int new_x = outer_pad_px;
        int new_y = menu_px + ((disp_h - menu_px) - axis_len) / 2;
        if (new_y < menu_px)
            new_y = menu_px;
        int pill_x = edge_gap_px;

        out->dock_x = new_x;
        out->dock_y = new_y;
        out->dock_w = cross_len;
        out->dock_h = axis_len;
        out->pill_cross_local = pill_x;

        out->dock_rect.x = 0;
        out->dock_rect.y = new_y;
        out->dock_rect.w = new_x + pill_x + out->pill_thick_px;
        out->dock_rect.h = axis_len;
    } else {
        /* DOCK_ORIENT_RIGHT */
        int menu_px = hm_pt_to_px(mb_pt, sc);
        int new_x = disp_w - cross_len - outer_pad_px;
        if (new_x < 0)
            new_x = 0;
        int new_y = menu_px + ((disp_h - menu_px) - axis_len) / 2;
        if (new_y < menu_px)
            new_y = menu_px;
        int pill_x = cross_len - out->pill_thick_px - edge_gap_px;
        if (pill_x < 0)
            pill_x = 0;

        out->dock_x = new_x;
        out->dock_y = new_y;
        out->dock_w = cross_len;
        out->dock_h = axis_len;
        out->pill_cross_local = pill_x;

        out->dock_rect.x = new_x + pill_x;
        out->dock_rect.y = new_y;
        out->dock_rect.w = disp_w - (new_x + pill_x);
        out->dock_rect.h = axis_len;
    }

    out->pad_x_px = out->pad_axis_px;
    out->pill_h_px = out->pill_thick_px;
    out->pill_y_local = out->pill_cross_local;
}

void dock_layout_compute_metrics(int disp_w, int disp_h, double backing_scale,
                                 const dock_style_layout_metrics_t *style_metrics, int tile_count,
                                 int sep_count, dock_layout_metrics_t *out) {
    dock_layout_compute_metrics_orient(DOCK_ORIENT_BOTTOM, disp_w, disp_h, backing_scale,
                                       style_metrics, tile_count, sep_count, 0.0,
                                       DOCK_LAYOUT_MAG_BOOST, out);
}

static dock_layout_rect_t dock_layout_pill_rect_from_axis_span(const dock_layout_metrics_t *m,
                                                               int start_edge, int end_edge) {
    int edge_inset = hm_pt_to_px(DOCK_LAYOUT_EDGE_INSET_PT, m->backing_scale);
    if (edge_inset * 2 >= m->axis_len_px)
        edge_inset = 0;
    if (start_edge < edge_inset)
        start_edge = edge_inset;
    if (end_edge > m->axis_len_px - edge_inset)
        end_edge = m->axis_len_px - edge_inset;
    if (end_edge < start_edge)
        end_edge = start_edge;

    dock_layout_rect_t r;
    if (dock_orient_is_vertical(m->orientation)) {
        r.x = m->pill_cross_local;
        r.y = start_edge;
        r.w = m->pill_thick_px;
        r.h = end_edge - start_edge;
    } else {
        r.x = start_edge;
        r.y = m->pill_cross_local;
        r.w = end_edge - start_edge;
        r.h = m->pill_thick_px;
    }
    return r;
}

void dock_layout_compute_tiles_anim(const dock_layout_metrics_t *m, const int *groups, int count,
                                    float mag_factor, float hover_axis_pos,
                                    dock_layout_tile_t *out_tiles,
                                    dock_layout_rect_t *out_pill_local,
                                    dock_layout_rect_t *out_rest_pill_local) {
    if (!m)
        return;
    if (mag_factor < 0.0f)
        mag_factor = 0.0f;
    if (mag_factor > 1.0f)
        mag_factor = 1.0f;

    if (count <= 0 || !groups || !out_tiles) {
        dock_layout_rect_t empty = dock_layout_pill_rect_from_axis_span(m, 0, 0);
        if (out_pill_local)
            *out_pill_local = empty;
        if (out_rest_pill_local)
            *out_rest_pill_local = empty;
        return;
    }

    bool vert = dock_orient_is_vertical(m->orientation);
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

    int rx = (m->axis_len_px > total_rest + m->pad_axis_px * 2) ? (m->axis_len_px - total_rest) / 2
                                                                : m->pad_axis_px;
    prev_group = -1;
    for (int i = 0; i < count; i++) {
        int grp = groups[i];
        if (prev_group != -1 && grp != prev_group)
            rx += m->sep_gap_px;
        prev_group = grp;
        out_tiles[i].group = grp;
        out_tiles[i].base_axis = rx + m->tile_base_px / 2;
        rx += m->tile_base_px + m->tile_gap_px;
    }

    int *raw_c = (int *)calloc((size_t)count, sizeof(int));
    if (!raw_c)
        return;

    int total_mag = 0;
    prev_group = -1;
    float eff_boost = m->mag_boost * mag_factor;
    for (int i = 0; i < count; i++) {
        float sc = 1.0f;
        if (eff_boost > 1e-4f && hover_axis_pos >= 0.0f && m->mag_radius_px > 0.0f) {
            float d = fabsf(hover_axis_pos - (float)out_tiles[i].base_axis);
            if (d < m->mag_radius_px) {
                /* Raised-cosine bell: smooth C1 curve matching macOS Dock feel. */
                float w = 0.5f * (1.0f + cosf((float)M_PI * (d / m->mag_radius_px)));
                sc = 1.0f + eff_boost * w;
            }
        }
        out_tiles[i].scale = sc;
        out_tiles[i].draw_size = (int)llroundf((float)m->tile_base_px * sc);

        int grp = groups[i];
        if (prev_group != -1 && grp != prev_group)
            total_mag += m->sep_gap_px;
        prev_group = grp;
        raw_c[i] = total_mag + out_tiles[i].draw_size / 2;
        total_mag += out_tiles[i].draw_size;
        if (i + 1 < count)
            total_mag += m->tile_gap_px;
    }

    int edge_inset = hm_pt_to_px(DOCK_LAYOUT_EDGE_INSET_PT, m->backing_scale);
    int centered = (m->axis_len_px > total_mag + m->pad_axis_px * 2)
                       ? (m->axis_len_px - total_mag) / 2
                       : m->pad_axis_px;
    int delta = centered;
    if (eff_boost > 1e-4f && hover_axis_pos >= 0.0f) {
        int h = 0;
        float best_d = fabsf(hover_axis_pos - (float)out_tiles[0].base_axis);
        for (int i = 1; i < count; i++) {
            float d = fabsf(hover_axis_pos - (float)out_tiles[i].base_axis);
            if (d < best_d) {
                best_d = d;
                h = i;
            }
        }
        double half_rest = (double)m->tile_base_px * 0.5;
        double rel = (double)hover_axis_pos - (double)out_tiles[h].base_axis;
        if (rel < -half_rest)
            rel = -half_rest;
        if (rel > half_rest)
            rel = half_rest;
        double t = (m->tile_base_px > 0) ? (rel / (double)m->tile_base_px) : 0.0;
        int anchored = (int)llround((double)hover_axis_pos - (double)raw_c[h] -
                                    t * (double)out_tiles[h].draw_size);
        int min_delta = m->pad_axis_px + edge_inset;
        int max_delta = m->axis_len_px - m->pad_axis_px - edge_inset - total_mag;
        if (min_delta <= max_delta) {
            if (anchored < min_delta)
                anchored = min_delta;
            if (anchored > max_delta)
                anchored = max_delta;
            /* Blend smoothly between centered and pointer-anchored as mag_factor eases 0..1. */
            delta =
                (int)llround((double)centered + (double)mag_factor * (double)(anchored - centered));
        }
    }

    int cross_center = m->pill_cross_local + m->pill_thick_px / 2;
    for (int i = 0; i < count; i++) {
        out_tiles[i].local_axis = delta + raw_c[i];
        if (vert) {
            out_tiles[i].base_x = cross_center;
            out_tiles[i].local_x = cross_center;
            out_tiles[i].base_y = out_tiles[i].base_axis;
            out_tiles[i].local_y = out_tiles[i].local_axis;
        } else {
            out_tiles[i].base_x = out_tiles[i].base_axis;
            out_tiles[i].local_x = out_tiles[i].local_axis;
            out_tiles[i].base_y = cross_center;
            out_tiles[i].local_y = cross_center;
        }
    }
    free(raw_c);

    int rest_start = (out_tiles[0].base_axis - m->tile_base_px / 2) - m->pad_axis_px;
    int rest_end = (out_tiles[count - 1].base_axis + m->tile_base_px / 2) + m->pad_axis_px;
    dock_layout_rect_t rest_pill = dock_layout_pill_rect_from_axis_span(m, rest_start, rest_end);

    int cur_start = (out_tiles[0].local_axis - out_tiles[0].draw_size / 2) - m->pad_axis_px;
    int cur_end =
        (out_tiles[count - 1].local_axis + out_tiles[count - 1].draw_size / 2) + m->pad_axis_px;
    dock_layout_rect_t cur_pill = dock_layout_pill_rect_from_axis_span(m, cur_start, cur_end);

    if (out_pill_local)
        *out_pill_local = cur_pill;
    if (out_rest_pill_local)
        *out_rest_pill_local = rest_pill;
}

void dock_layout_compute_tiles(const dock_layout_metrics_t *m, const int *groups, int count,
                               int hover_active, int hover_local_x, dock_layout_tile_t *out_tiles,
                               dock_layout_rect_t *out_pill_local,
                               dock_layout_rect_t *out_rest_pill_local) {
    dock_layout_compute_tiles_anim(m, groups, count, hover_active ? 1.0f : 0.0f,
                                   (float)hover_local_x, out_tiles, out_pill_local,
                                   out_rest_pill_local);
}

void dock_layout_compute_input_rect(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles,
                                    int count, const dock_layout_rect_t *pill_local,
                                    int hover_active, dock_layout_rect_t *out_input_rect) {
    if (!m || !pill_local || !out_input_rect)
        return;

    dock_layout_rect_t ir = *pill_local;
    if (hover_active && tiles && count > 0) {
        if (!dock_orient_is_vertical(m->orientation)) {
            int max_sz = m->tile_base_px;
            for (int i = 0; i < count; i++) {
                if (tiles[i].draw_size > max_sz)
                    max_sz = tiles[i].draw_size;
            }
            int hover_top =
                dock_layout_tile_top_local_px(m, max_sz, 1) - hm_pt_to_px(4.0, m->backing_scale);
            if (hover_top < 0)
                hover_top = 0;
            if (hover_top < ir.y) {
                ir.h += (ir.y - hover_top);
                ir.y = hover_top;
            }
        } else {
            int extra = hm_pt_to_px(DOCK_LAYOUT_HOVER_BAND_EXTRA_PT, m->backing_scale);
            if (m->orientation == DOCK_ORIENT_LEFT) {
                ir.w += extra;
                if (ir.x + ir.w > m->dock_w)
                    ir.w = m->dock_w - ir.x;
            } else {
                int new_x = ir.x - extra;
                if (new_x < 0)
                    new_x = 0;
                ir.w += (ir.x - new_x);
                ir.x = new_x;
            }
        }
    }

    if (ir.x < 0) {
        ir.w += ir.x;
        ir.x = 0;
    }
    if (ir.y < 0) {
        ir.h += ir.y;
        ir.y = 0;
    }
    if (ir.x + ir.w > m->dock_w)
        ir.w = m->dock_w - ir.x;
    if (ir.y + ir.h > m->dock_h)
        ir.h = m->dock_h - ir.y;
    if (ir.w < 0)
        ir.w = 0;
    if (ir.h < 0)
        ir.h = 0;
    *out_input_rect = ir;
}

int dock_layout_in_band(const dock_layout_metrics_t *m, const dock_layout_rect_t *pill_local,
                        int hover_active, int sx, int sy) {
    if (!m || !pill_local || pill_local->w <= 0 || pill_local->h <= 0)
        return 0;

    int extra = hover_active ? hm_pt_to_px(DOCK_LAYOUT_HOVER_BAND_EXTRA_PT, m->backing_scale) : 0;
    int px0 = m->dock_x + pill_local->x;
    int py0 = m->dock_y + pill_local->y;
    int px1 = px0 + pill_local->w;
    int py1 = py0 + pill_local->h;

    if (m->orientation == DOCK_ORIENT_BOTTOM) {
        int baseline_px = hm_pt_to_px(m->baseline_inset_pt, m->backing_scale);
        int icon_top = m->dock_y + m->dock_h - baseline_px - m->tile_base_px;
        int top_edge = (icon_top < py0) ? icon_top : py0;
        int band_top = top_edge - extra;
        if (band_top < m->dock_y)
            band_top = m->dock_y;
        return (sx >= px0 && sx < px1 && sy >= band_top && sy < m->dock_y + m->dock_h);
    }
    if (m->orientation == DOCK_ORIENT_LEFT) {
        int band_right = px1 + extra;
        if (band_right > m->dock_x + m->dock_w)
            band_right = m->dock_x + m->dock_w;
        return (sx >= m->dock_x && sx < band_right && sy >= py0 && sy < py1);
    }
    int band_left = px0 - extra;
    if (band_left < m->dock_x)
        band_left = m->dock_x;
    return (sx >= band_left && sx < m->dock_x + m->dock_w && sy >= py0 && sy < py1);
}

int dock_layout_hit_tile(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles, int count,
                         const dock_layout_rect_t *pill_local, int hover_active, int sx, int sy) {
    if (!m || !tiles || count <= 0 || !pill_local)
        return -1;
    if (!dock_layout_in_band(m, pill_local, hover_active, sx, sy))
        return -1;

    bool vert = dock_orient_is_vertical(m->orientation);
    int local_axis = vert ? (sy - m->dock_y) : (sx - m->dock_x);
    int half_gap = m->tile_gap_px / 2;
    int best = -1;
    int best_dist = 1000000;

    for (int i = 0; i < count; i++) {
        int half_span = tiles[i].draw_size / 2 + half_gap;
        int dist = abs(local_axis - tiles[i].local_axis);
        if (dist <= half_span && dist < best_dist) {
            best = i;
            best_dist = dist;
        }
    }
    return best;
}

int dock_layout_tile_shows_running_dot(dock_tile_type_t type, int is_running) {
    if (!is_running)
        return 0;
    return (type == DOCK_TILE_APP || type == DOCK_TILE_RECENT_APP) ? 1 : 0;
}

int dock_layout_tile_top_local_px(const dock_layout_metrics_t *m, int draw_size_px, int hovered) {
    if (!m)
        return 0;
    double sc = hm_clamp_scale(m->backing_scale);
    double pill_y_pt = (double)m->pill_cross_local / sc;
    double pill_h_pt = (double)m->pill_thick_px / sc;
    double baseline_y_pt =
        pill_y_pt + pill_h_pt - (m->baseline_inset_pt > 0.0 ? m->baseline_inset_pt : 12.0);
    double min_ty_pt = DOCK_LAYOUT_MIN_TILE_TOP_PT;
    double sz_pt = (double)draw_size_px / sc;
    double hover_lift_pt = hovered ? -2.0 : 0.0;
    double ty_pt = baseline_y_pt - sz_pt + hover_lift_pt;
    if (ty_pt < min_ty_pt)
        ty_pt = min_ty_pt;
    return hm_pt_to_px(ty_pt, sc);
}

dock_layout_rect_t dock_layout_tile_visual_rect_with_reflection(
    const dock_layout_metrics_t *m, const dock_layout_tile_t *tile, int hovered, int pressed,
    double bounce_offset_pt, int has_badge, double reflection_h_pt) {
    dock_layout_rect_t empty = {0, 0, 0, 0};
    if (!m || !tile || tile->draw_size <= 0)
        return empty;

    double sc = hm_clamp_scale(m->backing_scale);
    double sz_pt = (double)tile->draw_size / sc;
    double cx_pt = (double)tile->local_x / sc;
    double pill_y_pt = (double)m->pill_cross_local / sc;
    double pill_h_pt = (double)m->pill_thick_px / sc;
    double baseline_y_pt =
        pill_y_pt + pill_h_pt - (m->baseline_inset_pt > 0.0 ? m->baseline_inset_pt : 12.0);
    double min_ty_pt = DOCK_LAYOUT_MIN_TILE_TOP_PT;
    double ty_pt =
        baseline_y_pt - sz_pt + (pressed ? 2.0 : 0.0) + bounce_offset_pt + (hovered ? -2.0 : 0.0);
    if (ty_pt < min_ty_pt)
        ty_pt = min_ty_pt;

    double x0_pt = cx_pt - sz_pt * 0.5 - 3.0;
    double y0_pt = ty_pt - (has_badge ? 10.0 : 3.0);
    double x1_pt = cx_pt + sz_pt * 0.5 + (has_badge ? 18.0 : 3.0);
    double y1_pt = pill_y_pt + pill_h_pt;
    if (m->orientation == DOCK_ORIENT_BOTTOM && reflection_h_pt > 0.0) {
        double refl_bottom_pt = ty_pt + sz_pt + reflection_h_pt;
        if (refl_bottom_pt > y1_pt)
            y1_pt = refl_bottom_pt;
    }

    dock_layout_rect_t r;
    r.x = (int)floor(x0_pt * sc);
    r.y = (int)floor(y0_pt * sc);
    int rx1 = (int)ceil(x1_pt * sc);
    int ry1 = (int)ceil(y1_pt * sc);
    r.w = rx1 - r.x;
    r.h = ry1 - r.y;
    return dock_layout_rect_expand_clamp(r, 2, m->dock_w, m->dock_h);
}

dock_layout_rect_t dock_layout_tile_visual_rect(const dock_layout_metrics_t *m,
                                                const dock_layout_tile_t *tile, int hovered,
                                                int pressed, double bounce_offset_pt,
                                                int has_badge) {
    return dock_layout_tile_visual_rect_with_reflection(m, tile, hovered, pressed, bounce_offset_pt,
                                                        has_badge, 0.0);
}

dock_layout_rect_t dock_layout_rect_union(dock_layout_rect_t a, dock_layout_rect_t b) {
    if (a.w <= 0 || a.h <= 0)
        return b;
    if (b.w <= 0 || b.h <= 0)
        return a;
    int x0 = (a.x < b.x) ? a.x : b.x;
    int y0 = (a.y < b.y) ? a.y : b.y;
    int x1 = (a.x + a.w > b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
    int y1 = (a.y + a.h > b.y + b.h) ? (a.y + a.h) : (b.y + b.h);
    dock_layout_rect_t u = {x0, y0, x1 - x0, y1 - y0};
    return u;
}

dock_layout_rect_t dock_layout_rect_expand_clamp(dock_layout_rect_t r, int pad_px, int max_w,
                                                 int max_h) {
    if (r.w <= 0 || r.h <= 0 || max_w <= 0 || max_h <= 0) {
        dock_layout_rect_t z = {0, 0, 0, 0};
        return z;
    }
    int x0 = r.x - pad_px;
    int y0 = r.y - pad_px;
    int x1 = r.x + r.w + pad_px;
    int y1 = r.y + r.h + pad_px;
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > max_w)
        x1 = max_w;
    if (y1 > max_h)
        y1 = max_h;
    if (x1 <= x0 || y1 <= y0) {
        dock_layout_rect_t z = {0, 0, 0, 0};
        return z;
    }
    dock_layout_rect_t out = {x0, y0, x1 - x0, y1 - y0};
    return out;
}

void dock_layout_popup_rect(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles,
                            int count, int hover_idx, int disp_w, int anchor_axis_screen,
                            int popup_w, int popup_h, dock_layout_rect_t *out_rect) {
    if (!m || !out_rect)
        return;

    double sc = hm_clamp_scale(m->backing_scale);
    double mb_pt = (m->menu_bar_height_pt > 0.0) ? m->menu_bar_height_pt : HM_MENUBAR_HEIGHT_PT;
    int edge_pad = hm_pt_to_px(8.0, sc);
    int gap_px = hm_pt_to_px(DOCK_LAYOUT_POPUP_GAP_PT, sc);
    int menu_top = hm_pt_to_px(mb_pt + 4.0, sc);
    int eff_disp_w = (disp_w > 0) ? disp_w : m->disp_w;
    int eff_disp_h = (m->disp_h > 0) ? m->disp_h : 1080;

    if (m->orientation == DOCK_ORIENT_LEFT || m->orientation == DOCK_ORIENT_RIGHT) {
        int py = anchor_axis_screen - popup_h / 2;
        if (py < menu_top)
            py = menu_top;
        if (eff_disp_h > 0 && py + popup_h > eff_disp_h - edge_pad)
            py = eff_disp_h - edge_pad - popup_h;
        if (py < menu_top)
            py = menu_top;

        int px = 0;
        if (m->orientation == DOCK_ORIENT_LEFT) {
            int clearance_right = m->dock_x + m->pill_cross_local + m->pill_thick_px;
            if (tiles && count > 0) {
                int span_top = py - m->dock_y;
                int span_bot = py + popup_h - m->dock_y;
                for (int i = 0; i < count; i++) {
                    int half = tiles[i].draw_size / 2;
                    int t_top = tiles[i].local_y - half;
                    int t_bot = tiles[i].local_y + half;
                    if (t_bot < span_top || t_top > span_bot)
                        continue;
                    int t_right = m->dock_x + tiles[i].local_x + half;
                    if (t_right > clearance_right)
                        clearance_right = t_right;
                }
            }
            px = clearance_right + gap_px;
        } else {
            int clearance_left = m->dock_x + m->pill_cross_local;
            if (tiles && count > 0) {
                int span_top = py - m->dock_y;
                int span_bot = py + popup_h - m->dock_y;
                for (int i = 0; i < count; i++) {
                    int half = tiles[i].draw_size / 2;
                    int t_top = tiles[i].local_y - half;
                    int t_bot = tiles[i].local_y + half;
                    if (t_bot < span_top || t_top > span_bot)
                        continue;
                    int t_left = m->dock_x + tiles[i].local_x - half;
                    if (t_left < clearance_left)
                        clearance_left = t_left;
                }
            }
            px = clearance_left - popup_w - gap_px;
        }
        if (px < edge_pad)
            px = edge_pad;
        if (eff_disp_w > 0 && px + popup_w > eff_disp_w - edge_pad)
            px = eff_disp_w - edge_pad - popup_w;
        if (px < 0)
            px = 0;

        out_rect->x = px;
        out_rect->y = py;
        out_rect->w = popup_w;
        out_rect->h = popup_h;
        return;
    }

    int px = anchor_axis_screen - popup_w / 2;
    if (px < edge_pad)
        px = edge_pad;
    if (eff_disp_w > 0 && px + popup_w > eff_disp_w - edge_pad)
        px = eff_disp_w - edge_pad - popup_w;
    if (px < 0)
        px = 0;

    int clearance_top = m->dock_y + m->pill_cross_local;
    if (tiles && count > 0) {
        int span_left = px - m->dock_x;
        int span_right = px + popup_w - m->dock_x;
        for (int i = 0; i < count; i++) {
            int half = tiles[i].draw_size / 2;
            int t_left = tiles[i].local_x - half;
            int t_right = tiles[i].local_x + half;
            if (t_right < span_left || t_left > span_right)
                continue;
            int t_top =
                m->dock_y + dock_layout_tile_top_local_px(m, tiles[i].draw_size, i == hover_idx);
            if (t_top < clearance_top)
                clearance_top = t_top;
        }
    }

    int py = clearance_top - popup_h - gap_px;
    if (py < menu_top)
        py = menu_top;

    out_rect->x = px;
    out_rect->y = py;
    out_rect->w = popup_w;
    out_rect->h = popup_h;
}
