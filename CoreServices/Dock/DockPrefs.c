/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockPrefs.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void dock_prefs_init_defaults(dock_prefs_t *p) {
    if (!p)
        return;
    p->orientation = DOCK_ORIENT_BOTTOM;
    p->tile_size_pt = DOCK_TILE_SIZE_DEFAULT_PT;
    p->magnification = 1;
    p->large_size_pt = DOCK_LARGE_SIZE_DEFAULT_PT;
    p->autohide = 0;
    p->show_recents = 1;
}

void dock_prefs_clamp(dock_prefs_t *p) {
    if (!p)
        return;
    if (p->orientation != DOCK_ORIENT_BOTTOM && p->orientation != DOCK_ORIENT_LEFT &&
        p->orientation != DOCK_ORIENT_RIGHT) {
        p->orientation = DOCK_ORIENT_BOTTOM;
    }
    if (!isfinite(p->tile_size_pt) || p->tile_size_pt < DOCK_TILE_SIZE_MIN_PT)
        p->tile_size_pt = DOCK_TILE_SIZE_MIN_PT;
    if (p->tile_size_pt > DOCK_TILE_SIZE_MAX_PT)
        p->tile_size_pt = DOCK_TILE_SIZE_MAX_PT;

    if (!isfinite(p->large_size_pt) || p->large_size_pt < p->tile_size_pt)
        p->large_size_pt = p->tile_size_pt;
    if (p->large_size_pt > DOCK_TILE_SIZE_MAX_PT)
        p->large_size_pt = DOCK_TILE_SIZE_MAX_PT;

    p->magnification = p->magnification ? 1 : 0;
    p->autohide = p->autohide ? 1 : 0;
    p->show_recents = p->show_recents ? 1 : 0;
}

float dock_prefs_mag_boost(const dock_prefs_t *p) {
    if (!p || !p->magnification || p->tile_size_pt <= 0.0)
        return 0.0f;
    if (p->large_size_pt <= p->tile_size_pt)
        return 0.0f;
    double boost = (p->large_size_pt - p->tile_size_pt) / p->tile_size_pt;
    if (boost > 1.5)
        boost = 1.5;
    return (float)boost;
}

const char *dock_prefs_orient_to_str(dock_orientation_t o) {
    switch (o) {
    case DOCK_ORIENT_LEFT:
        return "left";
    case DOCK_ORIENT_RIGHT:
        return "right";
    case DOCK_ORIENT_BOTTOM:
    default:
        return "bottom";
    }
}

dock_orientation_t dock_prefs_orient_from_str(const char *s) {
    if (!s || !s[0])
        return DOCK_ORIENT_BOTTOM;
    if (strcasecmp(s, "left") == 0)
        return DOCK_ORIENT_LEFT;
    if (strcasecmp(s, "right") == 0)
        return DOCK_ORIENT_RIGHT;
    return DOCK_ORIENT_BOTTOM;
}

/* ---- Auto-Hide State Machine ---- */

void dock_autohide_init(dock_autohide_state_t *ah, int autohide_enabled) {
    if (!ah)
        return;
    memset(ah, 0, sizeof(*ah));
    ah->reveal_current = autohide_enabled ? 0.0 : 1.0;
    ah->reveal_target = ah->reveal_current;
}

void dock_autohide_set_enabled(dock_autohide_state_t *ah, int autohide_enabled) {
    if (!ah)
        return;
    ah->reveal_target = autohide_enabled ? 0.0 : 1.0;
    ah->edge_waiting = 0;
    ah->edge_enter_ns = 0;
}

bool dock_autohide_is_active(const dock_autohide_state_t *ah) {
    if (!ah)
        return false;
    if (ah->edge_waiting)
        return true;
    return fabs(ah->reveal_current - ah->reveal_target) > DOCK_AUTOHIDE_EPSILON;
}

bool dock_autohide_pointer_at_edge(dock_orientation_t orient, int disp_w, int disp_h, int x_px,
                                   int y_px) {
    if (disp_w <= 0 || disp_h <= 0)
        return false;
    if (orient == DOCK_ORIENT_LEFT)
        return (x_px <= DOCK_AUTOHIDE_EDGE_PX);
    if (orient == DOCK_ORIENT_RIGHT)
        return (x_px >= disp_w - 1 - DOCK_AUTOHIDE_EDGE_PX);
    return (y_px >= disp_h - 1 - DOCK_AUTOHIDE_EDGE_PX);
}

bool dock_autohide_update(dock_autohide_state_t *ah, int enabled, bool at_edge, bool in_dock,
                          bool hold_visible, uint64_t now_ns) {
    if (!ah)
        return false;
    double prev_target = ah->reveal_target;
    int prev_wait = ah->edge_waiting;

    if (!enabled) {
        ah->reveal_target = 1.0;
        ah->edge_waiting = 0;
        ah->edge_enter_ns = 0;
    } else if (hold_visible || (in_dock && ah->reveal_current > 0.05)) {
        ah->reveal_target = 1.0;
        ah->edge_waiting = 0;
        ah->edge_enter_ns = 0;
    } else if (at_edge) {
        if (ah->reveal_target < 0.5) {
            if (!ah->edge_waiting) {
                ah->edge_waiting = 1;
                ah->edge_enter_ns = now_ns;
            } else if (now_ns >= ah->edge_enter_ns &&
                       (now_ns - ah->edge_enter_ns) >= DOCK_AUTOHIDE_DELAY_NS) {
                ah->reveal_target = 1.0;
                ah->edge_waiting = 0;
            }
        }
    } else {
        ah->reveal_target = 0.0;
        ah->edge_waiting = 0;
        ah->edge_enter_ns = 0;
    }

    return (ah->reveal_target != prev_target || ah->edge_waiting != prev_wait);
}

bool dock_autohide_step(dock_autohide_state_t *ah, double dt_sec, uint64_t now_ns) {
    if (!ah)
        return false;
    bool changed = false;

    if (ah->edge_waiting && now_ns >= ah->edge_enter_ns &&
        (now_ns - ah->edge_enter_ns) >= DOCK_AUTOHIDE_DELAY_NS) {
        ah->reveal_target = 1.0;
        ah->edge_waiting = 0;
        changed = true;
    }

    double diff = ah->reveal_target - ah->reveal_current;
    if (fabs(diff) > DOCK_AUTOHIDE_EPSILON) {
        double alpha = (dt_sec > 0.0) ? (1.0 - exp(-dt_sec / DOCK_AUTOHIDE_TAU_SEC)) : 0.0;
        double next = ah->reveal_current + diff * alpha;
        if (fabs(ah->reveal_target - next) <= DOCK_AUTOHIDE_EPSILON)
            next = ah->reveal_target;
        if (next < 0.0)
            next = 0.0;
        if (next > 1.0)
            next = 1.0;
        if (fabs(next - ah->reveal_current) > 1e-5) {
            ah->reveal_current = next;
            changed = true;
        }
    } else if (ah->reveal_current != ah->reveal_target) {
        ah->reveal_current = ah->reveal_target;
        changed = true;
    }
    return changed;
}

int dock_autohide_offset_px(dock_orientation_t orient, double reveal_current, int dock_cross_px) {
    if (dock_cross_px <= 0)
        return 0;
    if (reveal_current >= 0.999)
        return 0;
    if (reveal_current < 0.0)
        reveal_current = 0.0;
    int slide = (int)llround((1.0 - reveal_current) * (double)dock_cross_px);
    if (orient == DOCK_ORIENT_LEFT)
        return -slide;
    return slide;
}

/* ---- Divider Hit-Test & Drag-to-Resize ---- */

bool dock_divider_hit(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles, int count,
                      const dock_layout_rect_t *pill_local, int sx, int sy) {
    if (!m || !tiles || count <= 1 || !pill_local)
        return false;
    int px = m->dock_x + pill_local->x;
    int py = m->dock_y + pill_local->y;
    if (sx < px || sx >= px + pill_local->w || sy < py || sy >= py + pill_local->h)
        return false;

    bool vert = (m->orientation == DOCK_ORIENT_LEFT || m->orientation == DOCK_ORIENT_RIGHT);
    int local_axis = vert ? (sy - m->dock_y) : (sx - m->dock_x);
    int half_hit = (m->sep_gap_px + m->tile_gap_px) / 2;
    if (half_hit < 6)
        half_hit = 6;

    int prev_grp = tiles[0].group;
    for (int i = 1; i < count; i++) {
        if (tiles[i].group != prev_grp) {
            int sep_center = (tiles[i - 1].local_axis + tiles[i].local_axis) / 2;
            if (abs(local_axis - sep_center) <= half_hit)
                return true;
            prev_grp = tiles[i].group;
        }
    }
    return false;
}

void dock_divider_begin_drag(dock_divider_state_t *div, dock_orientation_t orient, int sx, int sy,
                             double current_tile_size_pt) {
    if (!div)
        return;
    div->dragging = 1;
    div->start_cross_px = (orient == DOCK_ORIENT_BOTTOM) ? sy : sx;
    div->start_tile_size_pt = current_tile_size_pt;
}

double dock_divider_update_drag(const dock_divider_state_t *div, dock_orientation_t orient,
                                double scale, int sx, int sy) {
    if (!div || !div->dragging)
        return DOCK_TILE_SIZE_DEFAULT_PT;
    if (scale <= 0.0)
        scale = 1.0;
    int cur_cross = (orient == DOCK_ORIENT_BOTTOM) ? sy : sx;
    double delta_pt = 0.0;
    if (orient == DOCK_ORIENT_BOTTOM) {
        /* Dragging UP increases tile size; dragging DOWN shrinks it. */
        delta_pt = (double)(div->start_cross_px - cur_cross) / scale;
    } else if (orient == DOCK_ORIENT_LEFT) {
        /* Dragging RIGHT increases tile size; dragging LEFT shrinks it. */
        delta_pt = (double)(cur_cross - div->start_cross_px) / scale;
    } else {
        /* DOCK_ORIENT_RIGHT: dragging LEFT increases tile size. */
        delta_pt = (double)(div->start_cross_px - cur_cross) / scale;
    }
    double sz = div->start_tile_size_pt + delta_pt;
    if (sz < DOCK_TILE_SIZE_MIN_PT)
        sz = DOCK_TILE_SIZE_MIN_PT;
    if (sz > DOCK_TILE_SIZE_MAX_PT)
        sz = DOCK_TILE_SIZE_MAX_PT;
    return floor(sz + 0.5);
}

void dock_divider_end_drag(dock_divider_state_t *div) {
    if (!div)
        return;
    div->dragging = 0;
}

bool dock_divider_cancel_drag(dock_divider_state_t *div, bool restore_size,
                              double *io_tile_size_pt) {
    if (!div || !div->dragging)
        return false;
    div->dragging = 0;
    if (restore_size && io_tile_size_pt && div->start_tile_size_pt >= DOCK_TILE_SIZE_MIN_PT)
        *io_tile_size_pt = div->start_tile_size_pt;
    return true;
}

/* ---- Recent Applications Ring ---- */

bool dock_recents_record(char recents[][256], int *count, int max_count, const char *app_path) {
    if (!recents || !count || max_count <= 0 || !app_path || !app_path[0])
        return false;
    int existing = -1;
    for (int i = 0; i < *count; i++) {
        if (strcmp(recents[i], app_path) == 0) {
            existing = i;
            break;
        }
    }
    if (existing == 0)
        return false;
    int shift_from = (existing > 0) ? existing : ((*count < max_count) ? (*count) : (max_count - 1));
    if (existing < 0 && *count < max_count)
        (*count)++;
    for (int i = shift_from; i > 0; i--)
        memcpy(recents[i], recents[i - 1], 256);
    strncpy(recents[0], app_path, 255);
    recents[0][255] = '\0';
    return true;
}

bool dock_recents_remove(char recents[][256], int *count, const char *app_path) {
    if (!recents || !count || *count <= 0 || !app_path || !app_path[0])
        return false;
    for (int i = 0; i < *count; i++) {
        if (strcmp(recents[i], app_path) == 0) {
            for (int j = i; j + 1 < *count; j++)
                memcpy(recents[j], recents[j + 1], 256);
            (*count)--;
            return true;
        }
    }
    return false;
}
