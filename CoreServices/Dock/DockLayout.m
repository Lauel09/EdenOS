/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

void dock_update_metrics_locked(void) {
    double sc = hm_clamp_scale(g_backing_scale);
    double screen_w_pt = hm_px_to_pt((double)g_disp_w, sc);
    double screen_h_pt = hm_px_to_pt((double)g_disp_h, sc);
    int n = (g_tile_count > 0) ? g_tile_count : 1;

    int sep_count = 0;
    int prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED)      ? 0
                  : (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1
                                                             : 2;
        if (prev_group != -1 && grp != prev_group)
            sep_count++;
        prev_group = grp;
    }

    double icon_pt = hm_dock_icon_size_pt(screen_w_pt, (size_t)n);
    double gap_pt = 10.0;
    double sep_pt = 14.0;
    double pad_x_pt = 16.0;
    double margin_x_pt = 16.0;
    double max_dock_w_pt = screen_w_pt - margin_x_pt * 2.0;
    if (max_dock_w_pt < 160.0)
        max_dock_w_pt = 160.0;

    double mag_headroom_pt = icon_pt * (double)DOCK_MAG_BOOST * 2.4;
    double rest_w_pt = (double)n * icon_pt + (double)(n > 1 ? n - 1 : 0) * gap_pt +
                       (double)sep_count * sep_pt + pad_x_pt * 2.0 + 16.0;
    double needed_w_pt = rest_w_pt + mag_headroom_pt;

    if (needed_w_pt > max_dock_w_pt && n > 0) {
        double avail_icons_pt = max_dock_w_pt - (double)sep_count * sep_pt - pad_x_pt * 2.0 - 16.0 -
                                (double)(n > 1 ? n - 1 : 0) * HM_DOCK_PADDING_PT;
        double denom = (double)n + (double)DOCK_MAG_BOOST * 2.4;
        if (avail_icons_pt > 0.0 && denom > 0.0) {
            double shrunk = floor(avail_icons_pt / denom);
            if (shrunk < HM_MIN_HIT_TARGET_PT)
                shrunk = HM_MIN_HIT_TARGET_PT;
            if (shrunk < icon_pt) {
                icon_pt = shrunk;
                gap_pt = HM_DOCK_PADDING_PT;
            }
        }
        mag_headroom_pt = icon_pt * (double)DOCK_MAG_BOOST * 2.4;
        rest_w_pt = (double)n * icon_pt + (double)(n > 1 ? n - 1 : 0) * gap_pt +
                    (double)sep_count * sep_pt + pad_x_pt * 2.0 + 16.0;
        needed_w_pt = rest_w_pt + mag_headroom_pt;
    }

    double dock_w_pt = ceil(needed_w_pt);
    if (dock_w_pt < 160.0)
        dock_w_pt = 160.0;
    if (dock_w_pt > max_dock_w_pt)
        dock_w_pt = max_dock_w_pt;

    int is_classic = (g_harmony_family == CUIHarmonyThemeFamilyClassic);
    double pill_h_pt = is_classic ? (icon_pt + 12.0) : (icon_pt + 18.0);
    double bottom_margin_pt = is_classic ? 0.0 : HM_DOCK_BOTTOM_MARGIN_PT;
    double mag_top_pt = ceil(icon_pt * (double)DOCK_MAG_BOOST) + 42.0;
    double dock_h_pt = ceil(pill_h_pt + bottom_margin_pt + mag_top_pt);
    if (dock_h_pt < 128.0)
        dock_h_pt = 128.0;

    HarmonyRectPt work_pt = hm_work_area_pt(screen_w_pt, screen_h_pt, pill_h_pt + bottom_margin_pt);

    g_tile_base_px = hm_pt_to_px(icon_pt, sc);
    if (g_tile_base_px < 16)
        g_tile_base_px = 16;
    g_tile_gap_px = hm_pt_to_px(gap_pt, sc);
    g_sep_gap_px = hm_pt_to_px(sep_pt, sc);
    g_pad_x_px = hm_pt_to_px(pad_x_pt, sc);
    g_pill_h_px = hm_pt_to_px(pill_h_pt, sc);
    g_mag_radius_px = (float)hm_pt_to_px(112.0, sc);

    int new_w = hm_pt_to_px(dock_w_pt, sc);
    int max_w_px = g_disp_w - hm_pt_to_px(16.0, sc);
    if (max_w_px < hm_pt_to_px(160.0, sc))
        max_w_px = g_disp_w;
    if (new_w > max_w_px)
        new_w = max_w_px;
    if (new_w < hm_pt_to_px(160.0, sc))
        new_w = hm_pt_to_px(160.0, sc);
    if (new_w > g_disp_w)
        new_w = g_disp_w;
    int new_h = hm_pt_to_px(dock_h_pt, sc);
    if (new_h > g_disp_h)
        new_h = g_disp_h;
    int new_x = (g_disp_w - new_w) / 2;
    int new_y = g_disp_h - new_h - (is_classic ? 0 : hm_pt_to_px(4.0, sc));
    if (new_y < 0)
        new_y = 0;
    g_pill_y_local = is_classic ? (new_h - g_pill_h_px)
                                : (new_h - g_pill_h_px - hm_pt_to_px(HM_DOCK_BOTTOM_MARGIN_PT, sc));
    if (g_pill_y_local < 0)
        g_pill_y_local = 0;

    if (new_w != g_dock_w || new_h != g_dock_h || new_x != g_dock_x || new_y != g_dock_y) {
        if (g_hover_active && g_hover_local_x >= 0) {
            int abs_hx = g_dock_x + g_hover_local_x;
            g_hover_local_x = abs_hx - new_x;
        }
        g_dock_x = new_x;
        g_dock_y = new_y;
        g_dock_w = new_w;
        g_dock_h = new_h;
        g_dock_bounds_dirty = 1;
    }

    int dr_x = g_dock_x;
    int dr_y = hm_pt_to_px(work_pt.y + work_pt.height, sc);
    int dr_w = g_dock_w;
    int dr_h = g_disp_h - dr_y;
    if (dr_h < g_pill_h_px) {
        dr_y = g_dock_y + g_pill_y_local;
        dr_h = g_pill_h_px;
    }
    if (dr_x != g_dock_rect_x || dr_y != g_dock_rect_y || dr_w != g_dock_rect_w ||
        dr_h != g_dock_rect_h) {
        g_desired_dock_rect_x = dr_x;
        g_desired_dock_rect_y = dr_y;
        g_desired_dock_rect_w = dr_w;
        g_desired_dock_rect_h = dr_h;
        g_dock_rect_dirty = 1;
    }
}

void dock_sync_window_bounds(void) {
    int do_bounds = 0, do_rect = 0;
    int dx = 0, dy = 0, dw = 0, dh = 0;
    int rx = 0, ry = 0, rw = 0, rh = 0;
    double sc = 1.0;
    HSUISurfaceWindow *icon_win = NULL;

    pthread_mutex_lock(&g_lock);
    sc = hm_clamp_scale(g_backing_scale);
    icon_win = g_icon_win;
    if (g_dock_bounds_dirty) {
        g_dock_bounds_dirty = 0;
        do_bounds = 1;
        dx = g_dock_x;
        dy = g_dock_y;
        dw = g_dock_w;
        dh = g_dock_h;
    }
    if (g_dock_rect_dirty) {
        g_dock_rect_dirty = 0;
        do_rect = 1;
        rx = g_desired_dock_rect_x;
        ry = g_desired_dock_rect_y;
        rw = g_desired_dock_rect_w;
        rh = g_desired_dock_rect_h;
    }
    pthread_mutex_unlock(&g_lock);

    if (do_bounds && icon_win != NULL && dw > 0 && dh > 0) {
        (void)HSUISurfaceWindowSetFrame(icon_win, hm_px_to_pt((double)dx, sc),
                                        hm_px_to_pt((double)dy, sc), hm_px_to_pt((double)dw, sc),
                                        hm_px_to_pt((double)dh, sc), sc);
    }
    if (do_rect && g_cid != 0) {
        (void)SLSSetDockRect(g_cid, CGRectMake((CGFloat)rx, (CGFloat)ry, (CGFloat)rw, (CGFloat)rh));
        pthread_mutex_lock(&g_lock);
        g_dock_rect_x = rx;
        g_dock_rect_y = ry;
        g_dock_rect_w = rw;
        g_dock_rect_h = rh;
        pthread_mutex_unlock(&g_lock);
    }
}

void dock_compute_layout_locked(void) {
    dock_update_metrics_locked();

    /* Compute resting positions first */
    int total_rest = 0;
    int prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED)      ? 0
                  : (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1
                                                             : 2;
        if (prev_group != -1 && grp != prev_group)
            total_rest += g_sep_gap_px;
        prev_group = grp;
        total_rest += g_tile_base_px;
        if (i + 1 < g_tile_count)
            total_rest += g_tile_gap_px;
    }
    int rx = (g_dock_w > total_rest + g_pad_x_px * 2) ? (g_dock_w - total_rest) / 2 : g_pad_x_px;
    prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED)      ? 0
                  : (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1
                                                             : 2;
        if (prev_group != -1 && grp != prev_group)
            rx += g_sep_gap_px;
        prev_group = grp;
        g_tiles[i].base_x = rx + g_tile_base_px / 2;
        rx += g_tile_base_px + g_tile_gap_px;
    }

    /* Parabolic hover magnification around g_hover_local_x */
    int raw_cx[DOCK_MAX_TILES];
    int total_mag = 0;
    prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        float sc = 1.0f;
        if (g_hover_active && g_hover_local_x >= 0) {
            float d = fabsf((float)(g_hover_local_x - g_tiles[i].base_x));
            if (d < g_mag_radius_px) {
                float u = 1.0f - (d / g_mag_radius_px);
                sc = 1.0f + DOCK_MAG_BOOST * (u * u);
            }
        }
        g_tiles[i].scale = sc;
        g_tiles[i].draw_size = (int)llroundf((float)g_tile_base_px * sc);

        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED)      ? 0
                  : (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1
                                                             : 2;
        if (prev_group != -1 && grp != prev_group)
            total_mag += g_sep_gap_px;
        prev_group = grp;
        raw_cx[i] = total_mag + g_tiles[i].draw_size / 2;
        total_mag += g_tiles[i].draw_size;
        if (i + 1 < g_tile_count)
            total_mag += g_tile_gap_px;
    }

    /* Pointer-anchored layout: keep the hovered tile strictly under g_hover_local_x
     * (0 pt drift) while neighbors expand smoothly left and right. */
    int delta = (g_dock_w > total_mag + g_pad_x_px * 2) ? (g_dock_w - total_mag) / 2 : g_pad_x_px;
    if (g_hover_active && g_hover_local_x >= 0 && g_tile_count > 0) {
        int h = 0;
        int best_d = abs(g_hover_local_x - g_tiles[0].base_x);
        for (int i = 1; i < g_tile_count; i++) {
            int d = abs(g_hover_local_x - g_tiles[i].base_x);
            if (d < best_d) {
                best_d = d;
                h = i;
            }
        }
        double half_rest = (double)g_tile_base_px * 0.5;
        double rel = (double)(g_hover_local_x - g_tiles[h].base_x);
        if (rel < -half_rest)
            rel = -half_rest;
        if (rel > half_rest)
            rel = half_rest;
        double t = (g_tile_base_px > 0) ? (rel / (double)g_tile_base_px) : 0.0;
        int anchored = (int)llround((double)g_hover_local_x - (double)raw_cx[h] -
                                    t * (double)g_tiles[h].draw_size);
        int min_delta = g_pad_x_px + 6;
        int max_delta = g_dock_w - g_pad_x_px - 6 - total_mag;
        if (min_delta <= max_delta) {
            if (anchored < min_delta)
                anchored = min_delta;
            if (anchored > max_delta)
                anchored = max_delta;
            delta = anchored;
        } else {
            delta = (g_dock_w - total_mag) / 2;
        }
    }

    for (int i = 0; i < g_tile_count; i++) {
        g_tiles[i].local_x = raw_cx[i] + delta;
    }
}

const char *dock_tile_kind_str(dock_tile_kind_t k) {
    switch (k) {
    case DOCK_TILE_PINNED:
        return "pinned";
    case DOCK_TILE_TRANSIENT:
        return "transient";
    case DOCK_TILE_MINIMIZED:
        return "minimized";
    case DOCK_TILE_STACK_APPS:
        return "stack_apps";
    case DOCK_TILE_STACK_DOWNLOADS:
        return "stack_downloads";
    default:
        return "unknown";
    }
}

size_t dock_json_append_escaped(char *dst, size_t pos, size_t cap, const char *s) {
    if (!s)
        s = "";
    for (; *s != '\0' && pos + 2 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            if (pos + 3 >= cap)
                break;
            dst[pos++] = '\\';
            dst[pos++] = (char)c;
        } else if (c < 0x20) {
            dst[pos++] = ' ';
        } else {
            dst[pos++] = (char)c;
        }
    }
    if (pos < cap)
        dst[pos] = '\0';
    return pos;
}

void dock_emit_layout_log_locked(void) {
    static char s_last_layout[4096] = "";
    if (g_wid == 0 || g_tile_count <= 0 || g_dock_w <= 0 || g_pill_h_px <= 0)
        return;

    double sc = hm_clamp_scale(g_backing_scale);
    int edge_inset = hm_pt_to_px(6.0, sc);
    int left_edge = g_tiles[0].base_x - g_tile_base_px / 2 - g_pad_x_px;
    int right_edge = g_tiles[g_tile_count - 1].base_x + g_tile_base_px / 2 + g_pad_x_px;
    if (left_edge < edge_inset)
        left_edge = edge_inset;
    if (right_edge > g_dock_w - edge_inset)
        right_edge = g_dock_w - edge_inset;
    int pill_x_px = g_dock_x + left_edge;
    int pill_y_px = g_dock_y + g_pill_y_local;
    int pill_w_px =
        (right_edge > left_edge) ? (right_edge - left_edge) : (g_dock_w - edge_inset * 2);
    int pill_h_px = g_pill_h_px;
    int tile_cy_px = g_dock_y + g_pill_y_local + g_pill_h_px / 2 - hm_pt_to_px(2.0, sc);

    int px = (int)llround((double)pill_x_px / sc);
    int py = (int)llround((double)pill_y_px / sc);
    int pw = (int)llround((double)pill_w_px / sc);
    int ph = (int)llround((double)pill_h_px / sc);
    int tw = (int)llround((double)g_tile_base_px / sc);
    int cy = (int)llround((double)tile_cy_px / sc);

    char buf[4096];
    size_t cap = sizeof(buf);
    int n = snprintf(buf, cap,
                     "DOCK-LAYOUT {\"scale\":%.1f,\"tile_w\":%d,\"tile_cy\":%d,"
                     "\"pill\":[%d,%d,%d,%d],\"tiles\":[",
                     sc, tw, cy, px, py, pw, ph);
    if (n <= 0 || (size_t)n >= cap)
        return;
    size_t pos = (size_t)n;
    for (int i = 0; i < g_tile_count; i++) {
        int cx = (int)llround((double)(g_dock_x + g_tiles[i].base_x) / sc);
        int w = snprintf(buf + pos, cap - pos, "%s{\"name\":\"", (i > 0) ? "," : "");
        if (w <= 0 || pos + (size_t)w >= cap - 64)
            return;
        pos += (size_t)w;
        pos = dock_json_append_escaped(buf, pos, cap - 64, g_tiles[i].name);
        w = snprintf(buf + pos, cap - pos, "\",\"kind\":\"%s\",\"cx\":%d,\"min\":%d}",
                     dock_tile_kind_str(g_tiles[i].kind), cx, g_tiles[i].is_minimized ? 1 : 0);
        if (w <= 0 || pos + (size_t)w >= cap - 8)
            return;
        pos += (size_t)w;
    }
    int tail = snprintf(buf + pos, cap - pos, "]}\n");
    if (tail <= 0 || pos + (size_t)tail >= cap)
        return;
    pos += (size_t)tail;

    if (strcmp(buf, s_last_layout) == 0)
        return;
    memcpy(s_last_layout, buf, pos + 1);

    fprintf(stderr, "%s", buf);
    int cfd = open("/dev/console", O_WRONLY | O_NOCTTY | O_NONBLOCK);
    if (cfd >= 0) {
        ssize_t wr = write(cfd, buf, pos);
        (void)wr;
        close(cfd);
    }
}

/* ---- High-Craft macOS Rounded-Squircle & CoreUI Vector Icon Rendering ---- */

uint64_t dock_fnv1a_u64(uint64_t h, uint64_t v) {
    h ^= v;
    h *= 1099511628211ULL;
    return h;
}

uint64_t dock_layout_hash_locked(void) {
    uint64_t h = 1469598103934665603ULL;
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_hover_active);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_hover_idx);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_press_idx);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_bounce_active);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_bounce_offset_y);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_dark_mode);
    h = dock_fnv1a_u64(h, (uint64_t)g_harmony_family);
    h = dock_fnv1a_u64(h, (uint64_t)g_harmony_accent);
    h = dock_fnv1a_u64(h, (uint64_t)g_harmony_blur);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_tile_count);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_dock_x);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_dock_y);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_dock_w);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_dock_h);
    for (int i = 0; i < g_tile_count; i++) {
        const dock_tile_t *t = &g_tiles[i];
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->local_x);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->draw_size);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->is_running);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->is_minimized);
        for (const char *p = t->badge; *p; p++) {
            h = dock_fnv1a_u64(h, (uint64_t)(unsigned char)*p);
        }
    }
    return h;
}

int dock_in_band_locked(int sx, int sy) {
    double sc = hm_clamp_scale(g_backing_scale);
    int top_y = g_dock_y + g_pill_y_local - hm_pt_to_px(18.0, sc);
    return (sy >= top_y && sy < g_dock_y + g_dock_h && sx >= g_dock_x && sx < g_dock_x + g_dock_w);
}

int dock_hit_tile_locked(int sx, int sy) {
    if (!dock_in_band_locked(sx, sy) || g_tile_count <= 0)
        return -1;
    int lx = sx - g_dock_x;

    /* Pass 1: exact hit inside rendered icon bounds [local_x - sz/2, local_x + (sz+1)/2] */
    for (int i = 0; i < g_tile_count; i++) {
        int left = g_tiles[i].local_x - g_tiles[i].draw_size / 2;
        int right = g_tiles[i].local_x + (g_tiles[i].draw_size + 1) / 2;
        if (lx >= left && lx <= right)
            return i;
    }

    /* Pass 2: inter-tile gap nearest-neighbor strictly within half-gap (never steals across separators) */
    int best = -1;
    int best_dist = 0x7fffffff;
    int gap_half = g_tile_gap_px / 2;
    for (int i = 0; i < g_tile_count; i++) {
        int d = abs(lx - g_tiles[i].local_x);
        int max_d = g_tiles[i].draw_size / 2 + gap_half;
        if (d <= max_d && d < best_dist) {
            best_dist = d;
            best = i;
        }
    }
    return best;
}
