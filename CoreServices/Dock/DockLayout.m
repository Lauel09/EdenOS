/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"
#include "DockStyle.h"

static int dock_tile_group_for_tile(const dock_tile_t *t) {
    if (!t)
        return DOCK_SECTION_APPS;
    return (int)t->section;
}

void dock_update_metrics_locked(dock_state_t *dock) {
    if (!dock)
        return;
    int groups[DOCK_MAX_TILES];
    int count = (dock->tile_count > DOCK_MAX_TILES) ? DOCK_MAX_TILES : dock->tile_count;
    if (count < 0)
        count = 0;
    for (int i = 0; i < count; i++)
        groups[i] = dock_tile_group_for_tile(&dock->tiles[i]);
    int sep_count = dock_layout_count_separators(groups, count);
    dock_style_layout_metrics_t style_metrics;
    dock_style_for_theme(&dock->theme)
        ->layout_metrics(&dock->theme, dock->prefs.orientation, &style_metrics);

    dock_layout_metrics_t old_m = dock->metrics;
    dock_layout_metrics_t m;
    dock->orientation = dock->prefs.orientation;
    float mag_boost = dock_prefs_mag_boost(&dock->prefs);
    dock_layout_compute_metrics_orient(dock->prefs.orientation, dock->disp_w, dock->disp_h,
                                       dock->backing_scale, &style_metrics, count, sep_count,
                                       dock->prefs.tile_size_pt, mag_boost, &m);

    /* Apply auto-hide slide offset along the cross axis (no second timer). */
    if (dock->prefs.autohide) {
        int slide = dock_autohide_offset_px(m.orientation, dock->autohide.reveal_current,
                                            m.cross_len_px);
        if (m.orientation == DOCK_ORIENT_BOTTOM)
            m.dock_y += slide;
        else
            m.dock_x += slide;
        /* When auto-hide is enabled, report zero reserved dock rect so windows use full screen. */
        m.dock_rect = (dock_layout_rect_t){0, 0, 0, 0};
    }
    dock->metrics = m;

    if (m.dock_w != old_m.dock_w || m.dock_h != old_m.dock_h || m.dock_x != old_m.dock_x ||
        m.dock_y != old_m.dock_y) {
        int delta_axis = (m.orientation == DOCK_ORIENT_BOTTOM) ? (old_m.dock_x - m.dock_x)
                                                               : (old_m.dock_y - m.dock_y);
        if (dock->hover_active && dock->hover_local_axis >= 0) {
            dock->hover_local_axis += delta_axis;
        }
        dock_anim_shift_pointer(&dock->anim, (double)delta_axis);
        dock->dock_bounds_dirty = 1;
    }

    if (m.dock_rect.x != dock->dock_rect_applied.x || m.dock_rect.y != dock->dock_rect_applied.y ||
        m.dock_rect.w != dock->dock_rect_applied.w || m.dock_rect.h != dock->dock_rect_applied.h) {
        dock->desired_dock_rect = m.dock_rect;
        dock->dock_rect_dirty = 1;
    }
}

void dock_sync_window_bounds(dock_state_t *dock) {
    if (!dock)
        return;
    int do_bounds = 0, do_rect = 0;
    int dx = 0, dy = 0, dw = 0, dh = 0;
    dock_layout_rect_t r = {0, 0, 0, 0};
    double sc = 1.0;
    HSUISurfaceWindow *icon_win = NULL;
    CGSConnectionID cid = 0;

    pthread_mutex_lock(&dock->lock);
    sc = hm_clamp_scale(dock->backing_scale);
    icon_win = dock->icon_win;
    cid = dock->cid;
    if (dock->dock_bounds_dirty) {
        dock->dock_bounds_dirty = 0;
        do_bounds = 1;
        dx = dock->metrics.dock_x;
        dy = dock->metrics.dock_y;
        dw = dock->metrics.dock_w;
        dh = dock->metrics.dock_h;
        dock->icon_input_rect_applied.w = -1;
        dock->last_icon_hash = 0; /* force full icon redraw after bounds resize */
    }
    if (dock->dock_rect_dirty) {
        dock->dock_rect_dirty = 0;
        do_rect = 1;
        r = dock->desired_dock_rect;
    }
    pthread_mutex_unlock(&dock->lock);

    if (do_bounds && icon_win != NULL && dw > 0 && dh > 0) {
        (void)HSUISurfaceWindowSetFrame(icon_win, hm_px_to_pt((double)dx, sc),
                                        hm_px_to_pt((double)dy, sc), hm_px_to_pt((double)dw, sc),
                                        hm_px_to_pt((double)dh, sc), sc);
    }
    if (do_rect && cid != 0) {
        (void)SLSSetDockRect(cid,
                             CGRectMake((CGFloat)r.x, (CGFloat)r.y, (CGFloat)r.w, (CGFloat)r.h));
        pthread_mutex_lock(&dock->lock);
        dock->dock_rect_applied = r;
        pthread_mutex_unlock(&dock->lock);
    }
}

void dock_compute_layout_locked(dock_state_t *dock) {
    if (!dock)
        return;
    dock_update_metrics_locked(dock);

    int count = (dock->tile_count > DOCK_MAX_TILES) ? DOCK_MAX_TILES : dock->tile_count;
    if (count < 0)
        count = 0;
    int groups[DOCK_MAX_TILES];
    dock_layout_tile_t ltiles[DOCK_MAX_TILES];
    for (int i = 0; i < count; i++)
        groups[i] = dock_tile_group_for_tile(&dock->tiles[i]);

    float mag_factor = (float)dock->anim.mag_current;
    float hover_axis = dock->anim.pointer_valid ? (float)dock->anim.pointer_current
                                                : (float)dock->hover_local_axis;
    dock_layout_compute_tiles_anim(&dock->metrics, groups, count, mag_factor, hover_axis, ltiles,
                                   &dock->pill_local, &dock->rest_pill_local);
    for (int i = 0; i < count; i++) {
        dock->tiles[i].base_x = ltiles[i].base_x;
        dock->tiles[i].local_x = ltiles[i].local_x;
        dock->tiles[i].base_y = ltiles[i].base_y;
        dock->tiles[i].local_y = ltiles[i].local_y;
        dock->tiles[i].draw_size = ltiles[i].draw_size;
        dock->tiles[i].scale = ltiles[i].scale;
    }
}

int dock_in_band_locked(const dock_state_t *dock, int sx, int sy) {
    if (!dock)
        return 0;
    if (!dock_layout_in_band(&dock->metrics, &dock->pill_local, dock->hover_active, sx, sy))
        return 0;
    if (dock->hover_active)
        return 1;

    /* Check rendered Dock shape (pill corners, trapezoid shelf, or side strip),
     * while still allowing hits on icons that protrude above the shelf back edge. */
    double sc = hm_clamp_scale(dock->metrics.backing_scale);
    HSUIRectPt pill_pt = HSUIRectMake(
        hm_px_to_pt((double)(dock->metrics.dock_x + dock->pill_local.x), sc),
        hm_px_to_pt((double)(dock->metrics.dock_y + dock->pill_local.y), sc),
        hm_px_to_pt((double)dock->pill_local.w, sc),
        hm_px_to_pt((double)dock->pill_local.h, sc));
    double sx_pt = hm_px_to_pt((double)sx, sc);
    double sy_pt = hm_px_to_pt((double)sy, sc);
    if (dock_style_for_theme(&dock->theme)
            ->hit_shape(&dock->theme, dock->metrics.orientation, pill_pt, sx_pt, sy_pt)) {
        return 1;
    }
    return (dock_hit_tile_locked(dock, sx, sy) >= 0) ? 1 : 0;
}

int dock_hit_tile_locked(const dock_state_t *dock, int sx, int sy) {
    if (!dock || dock->tile_count <= 0)
        return -1;
    int count = (dock->tile_count > DOCK_MAX_TILES) ? DOCK_MAX_TILES : dock->tile_count;
    dock_layout_tile_t ltiles[DOCK_MAX_TILES];
    for (int i = 0; i < count; i++) {
        ltiles[i].group = dock_tile_group_for_tile(&dock->tiles[i]);
        ltiles[i].base_axis = (dock->metrics.orientation == DOCK_ORIENT_BOTTOM)
                                  ? dock->tiles[i].base_x
                                  : dock->tiles[i].base_y;
        ltiles[i].local_axis = (dock->metrics.orientation == DOCK_ORIENT_BOTTOM)
                                   ? dock->tiles[i].local_x
                                   : dock->tiles[i].local_y;
        ltiles[i].base_x = dock->tiles[i].base_x;
        ltiles[i].local_x = dock->tiles[i].local_x;
        ltiles[i].base_y = dock->tiles[i].base_y;
        ltiles[i].local_y = dock->tiles[i].local_y;
        ltiles[i].draw_size = dock->tiles[i].draw_size;
        ltiles[i].scale = dock->tiles[i].scale;
    }
    return dock_layout_hit_tile(&dock->metrics, ltiles, count, &dock->pill_local,
                                dock->hover_active, sx, sy);
}

const char *dock_tile_type_str(dock_tile_type_t t, int is_pinned) {
    switch (t) {
    case DOCK_TILE_APP:
        return is_pinned ? "pinned" : "transient";
    case DOCK_TILE_RECENT_APP:
        return "recent";
    case DOCK_TILE_FOLDER:
        return "folder";
    case DOCK_TILE_FILE:
        return "file";
    case DOCK_TILE_MINIMIZED:
        return "minimized";
    case DOCK_TILE_TRASH:
        return "trash";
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

void dock_emit_layout_log_locked(const dock_state_t *dock) {
    static char s_last_layout[4096] = "";
    if (!dock || dock->wid == 0 || dock->tile_count <= 0 || dock->metrics.dock_w <= 0 ||
        dock->metrics.pill_thick_px <= 0 || dock->rest_pill_local.w <= 0)
        return;

    double sc = hm_clamp_scale(dock->backing_scale);
    int pill_x_px = dock->metrics.dock_x + dock->rest_pill_local.x;
    int pill_y_px = dock->metrics.dock_y + dock->rest_pill_local.y;
    int pill_w_px = dock->rest_pill_local.w;
    int pill_h_px = dock->rest_pill_local.h;
    int tile_cy_px = dock->metrics.dock_y + dock->metrics.pill_y_local +
                     dock->metrics.pill_h_px / 2 - hm_pt_to_px(2.0, sc);

    int px = (int)llround((double)pill_x_px / sc);
    int py = (int)llround((double)pill_y_px / sc);
    int pw = (int)llround((double)pill_w_px / sc);
    int ph = (int)llround((double)pill_h_px / sc);
    int tw = (int)llround((double)dock->metrics.tile_base_px / sc);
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
    for (int i = 0; i < dock->tile_count; i++) {
        int cx = (int)llround((double)(dock->metrics.dock_x + dock->tiles[i].base_x) / sc);
        int w = snprintf(buf + pos, cap - pos, "%s{\"name\":\"", (i > 0) ? "," : "");
        if (w <= 0 || pos + (size_t)w >= cap - 64)
            return;
        pos += (size_t)w;
        pos = dock_json_append_escaped(buf, pos, cap - 64, dock->tiles[i].name);
        w = snprintf(buf + pos, cap - pos, "\",\"kind\":\"%s\",\"cx\":%d,\"min\":%d}",
                     dock_tile_type_str(dock->tiles[i].type, dock->tiles[i].is_pinned), cx,
                     dock->tiles[i].is_minimized ? 1 : 0);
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

uint64_t dock_layout_hash_locked(const dock_state_t *dock) {
    if (!dock)
        return 0;
    uint64_t h = 1469598103934665603ULL;
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->hover_active);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->hover_idx);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->press_idx);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->drag.mode);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->drag.orig_idx);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->drag.insert_idx);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->drag.will_remove);
    h = dock_fnv1a_u64(h, (uint64_t)(int64_t)llround(dock->drag.gap_progress * 100.0));
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->drag.ext_hover_tile_idx);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->trash_item_count);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->prefs.orientation);
    h = dock_fnv1a_u64(h, (uint64_t)(int64_t)llround(dock->prefs.tile_size_pt * 10.0));
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->prefs.magnification);
    h = dock_fnv1a_u64(h, (uint64_t)(int64_t)llround(dock->prefs.large_size_pt * 10.0));
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->prefs.autohide);
    h = dock_fnv1a_u64(h, (uint64_t)(int64_t)llround(dock->autohide.reveal_current * 100.0));
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock_anim_has_active_bounce(&dock->anim));
    h = dock_fnv1a_u64(h, (uint64_t)dock->theme_gen);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->tile_count);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->metrics.dock_x);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->metrics.dock_y);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->metrics.dock_w);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->metrics.dock_h);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->pill_local.x);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->pill_local.y);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->pill_local.w);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)dock->pill_local.h);
    for (int i = 0; i < dock->tile_count; i++) {
        const dock_tile_t *t = &dock->tiles[i];
        double bpt = dock_anim_bounce_offset_for(&dock->anim, t->name, t->app_path);
        h = dock_fnv1a_u64(h, (uint64_t)(int64_t)llround(bpt * 10.0));
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->type);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->section);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->local_x);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->local_y);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->draw_size);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->is_running);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->is_minimized);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->icon_src);
        for (const char *p = t->name; *p; p++)
            h = dock_fnv1a_u64(h, (unsigned char)*p);
        for (const char *p = t->badge; *p; p++)
            h = dock_fnv1a_u64(h, (unsigned char)*p);
    }
    return h;
}
