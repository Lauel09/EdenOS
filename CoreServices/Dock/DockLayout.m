/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

static int dock_tile_group_for_kind(dock_tile_kind_t k) {
    if (k == DOCK_TILE_PINNED)
        return 0;
    if (k == DOCK_TILE_TRANSIENT)
        return 1;
    return 2;
}

void dock_update_metrics_locked(void) {
    int groups[DOCK_MAX_TILES];
    int count = (g_tile_count > DOCK_MAX_TILES) ? DOCK_MAX_TILES : g_tile_count;
    if (count < 0)
        count = 0;
    for (int i = 0; i < count; i++)
        groups[i] = dock_tile_group_for_kind(g_tiles[i].kind);
    int sep_count = dock_layout_count_separators(groups, count);
    int is_classic = (g_harmony_family == CUIHarmonyThemeFamilyClassic) ? 1 : 0;

    dock_layout_metrics_t m;
    dock_layout_compute_metrics(g_disp_w, g_disp_h, g_backing_scale, is_classic, count, sep_count,
                                &m);
    g_layout_metrics = m;

    g_tile_base_px = m.tile_base_px;
    g_tile_gap_px = m.tile_gap_px;
    g_sep_gap_px = m.sep_gap_px;
    g_pad_x_px = m.pad_x_px;
    g_pill_h_px = m.pill_h_px;
    g_pill_y_local = m.pill_y_local;
    g_mag_radius_px = m.mag_radius_px;

    if (m.dock_w != g_dock_w || m.dock_h != g_dock_h || m.dock_x != g_dock_x ||
        m.dock_y != g_dock_y) {
        if (g_hover_active && g_hover_local_x >= 0) {
            int abs_hx = g_dock_x + g_hover_local_x;
            g_hover_local_x = abs_hx - m.dock_x;
        }
        g_dock_x = m.dock_x;
        g_dock_y = m.dock_y;
        g_dock_w = m.dock_w;
        g_dock_h = m.dock_h;
        g_dock_bounds_dirty = 1;
    }

    if (m.dock_rect.x != g_dock_rect_x || m.dock_rect.y != g_dock_rect_y ||
        m.dock_rect.w != g_dock_rect_w || m.dock_rect.h != g_dock_rect_h) {
        g_desired_dock_rect_x = m.dock_rect.x;
        g_desired_dock_rect_y = m.dock_rect.y;
        g_desired_dock_rect_w = m.dock_rect.w;
        g_desired_dock_rect_h = m.dock_rect.h;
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
        /* Re-apply SLSSetWindowInputRect whenever the overlay window bounds change. */
        g_icon_input_rect_applied.w = -1;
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

    int count = (g_tile_count > DOCK_MAX_TILES) ? DOCK_MAX_TILES : g_tile_count;
    if (count < 0)
        count = 0;
    int groups[DOCK_MAX_TILES];
    dock_layout_tile_t ltiles[DOCK_MAX_TILES];
    for (int i = 0; i < count; i++)
        groups[i] = dock_tile_group_for_kind(g_tiles[i].kind);

    dock_layout_compute_tiles(&g_layout_metrics, groups, count, g_hover_active, g_hover_local_x,
                              ltiles, &g_pill_local_rect, &g_rest_pill_local_rect);
    for (int i = 0; i < count; i++) {
        g_tiles[i].base_x = ltiles[i].base_x;
        g_tiles[i].local_x = ltiles[i].local_x;
        g_tiles[i].draw_size = ltiles[i].draw_size;
        g_tiles[i].scale = ltiles[i].scale;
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
    if (g_wid == 0 || g_tile_count <= 0 || g_dock_w <= 0 || g_pill_h_px <= 0 ||
        g_rest_pill_local_rect.w <= 0)
        return;

    double sc = hm_clamp_scale(g_backing_scale);
    int pill_x_px = g_dock_x + g_rest_pill_local_rect.x;
    int pill_y_px = g_dock_y + g_rest_pill_local_rect.y;
    int pill_w_px = g_rest_pill_local_rect.w;
    int pill_h_px = g_rest_pill_local_rect.h;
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
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_pill_local_rect.x);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_pill_local_rect.y);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_pill_local_rect.w);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_pill_local_rect.h);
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
    return dock_layout_in_band(&g_layout_metrics, &g_pill_local_rect, g_hover_active, sx, sy);
}

int dock_hit_tile_locked(int sx, int sy) {
    int count = (g_tile_count > DOCK_MAX_TILES) ? DOCK_MAX_TILES : g_tile_count;
    if (count <= 0)
        return -1;
    dock_layout_tile_t ltiles[DOCK_MAX_TILES];
    for (int i = 0; i < count; i++) {
        ltiles[i].group = dock_tile_group_for_kind(g_tiles[i].kind);
        ltiles[i].base_x = g_tiles[i].base_x;
        ltiles[i].local_x = g_tiles[i].local_x;
        ltiles[i].draw_size = g_tiles[i].draw_size;
        ltiles[i].scale = g_tiles[i].scale;
    }
    return dock_layout_hit_tile(&g_layout_metrics, ltiles, count, &g_pill_local_rect,
                                g_hover_active, sx, sy);
}
