/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockDrag.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void dock_drag_free_ext_paths(dock_drag_state_t *d) {
    if (!d || !d->ext_paths)
        return;
    for (int i = 0; i < d->ext_path_count; i++)
        free(d->ext_paths[i]);
    free(d->ext_paths);
    d->ext_paths = NULL;
    d->ext_path_count = 0;
}

void dock_drag_init(dock_drag_state_t *d) {
    if (!d)
        return;
    memset(d, 0, sizeof(*d));
    d->orig_idx = -1;
    d->insert_idx = -1;
    d->section_start = -1;
    d->section_end = -1;
    d->ext_hover_tile_idx = -1;
    d->spring_tile_idx = -1;
}

void dock_drag_cancel(dock_drag_state_t *d) {
    if (!d)
        return;
    dock_drag_free_ext_paths(d);
    dock_drag_init(d);
}

bool dock_drag_is_active(const dock_drag_state_t *d) {
    return d != NULL && (d->mode == DOCK_DRAG_INTERNAL || d->mode == DOCK_DRAG_EXTERNAL);
}

bool dock_drag_is_internal(const dock_drag_state_t *d) {
    return d != NULL && d->mode == DOCK_DRAG_INTERNAL;
}

bool dock_drag_is_external(const dock_drag_state_t *d) {
    return d != NULL && d->mode == DOCK_DRAG_EXTERNAL;
}

static bool dock_drag_tile_matches(const dock_drag_state_t *d, const dock_drag_tile_ref_t *t) {
    if (!d || !t)
        return false;
    if (d->tile_wid != 0)
        return (t->wid == d->tile_wid);
    if (t->wid != 0 && d->tile_type == DOCK_TILE_MINIMIZED)
        return false;
    if (d->tile_path[0] != '\0')
        return (t->path && t->path[0] != '\0' && strcmp(d->tile_path, t->path) == 0);
    if (d->tile_name[0] != '\0')
        return (t->name && t->name[0] != '\0' && strcmp(d->tile_name, t->name) == 0);
    return false;
}

bool dock_drag_begin_pending(dock_drag_state_t *d, int tile_idx, const dock_drag_tile_ref_t *tile,
                             int x_px, int y_px) {
    if (!d || !tile || tile_idx < 0)
        return false;
    /* Trash is anchored at the far right and cannot be dragged or removed. */
    if (tile->type == DOCK_TILE_TRASH)
        return false;
    dock_drag_cancel(d);
    d->mode = DOCK_DRAG_PENDING;
    d->down_x_px = x_px;
    d->down_y_px = y_px;
    d->cur_x_px = x_px;
    d->cur_y_px = y_px;
    d->orig_idx = tile_idx;
    d->insert_idx = tile_idx;
    d->tile_type = tile->type;
    d->tile_section = tile->section;
    d->tile_is_pinned = tile->is_pinned;
    d->tile_wid = (tile->type == DOCK_TILE_MINIMIZED) ? tile->wid : 0u;
    if (tile->path) {
        strncpy(d->tile_path, tile->path, sizeof(d->tile_path) - 1);
        d->tile_path[sizeof(d->tile_path) - 1] = '\0';
    }
    if (tile->name) {
        strncpy(d->tile_name, tile->name, sizeof(d->tile_name) - 1);
        d->tile_name[sizeof(d->tile_name) - 1] = '\0';
    }
    return true;
}

static void dock_drag_compute_section_bounds(dock_drag_state_t *d,
                                             const dock_drag_tile_ref_t *tiles, int tile_count) {
    d->section_start = -1;
    d->section_end = -1;
    for (int i = 0; i < tile_count; i++) {
        if (tiles[i].type == DOCK_TILE_TRASH)
            continue;
        if (d->tile_section == DOCK_SECTION_APPS) {
            if (tiles[i].section == DOCK_SECTION_APPS && tiles[i].is_pinned) {
                if (d->section_start < 0)
                    d->section_start = i;
                d->section_end = i;
            }
        } else if (d->tile_section == DOCK_SECTION_OTHERS) {
            if (tiles[i].section == DOCK_SECTION_OTHERS && tiles[i].type == DOCK_TILE_FOLDER) {
                if (d->section_start < 0)
                    d->section_start = i;
                d->section_end = i;
            }
        }
    }
}

static double dock_drag_perp_distance_pt(int x_px, int y_px, double scale,
                                         const dock_layout_metrics_t *m) {
    if (!m || scale <= 0.0)
        return 0.0;
    if (m->orientation == DOCK_ORIENT_BOTTOM) {
        int pill_top = m->dock_y + m->pill_y_local;
        int pill_bot = pill_top + m->pill_h_px;
        if (y_px < pill_top)
            return (double)(pill_top - y_px) / scale;
        if (y_px > pill_bot)
            return (double)(y_px - pill_bot) / scale;
        return 0.0;
    }
    int pill_left = m->dock_x + m->pill_y_local;
    int pill_right = pill_left + m->pill_thick_px;
    if (x_px < pill_left)
        return (double)(pill_left - x_px) / scale;
    if (x_px > pill_right)
        return (double)(x_px - pill_right) / scale;
    return 0.0;
}

bool dock_drag_update_internal(dock_drag_state_t *d, int x_px, int y_px, double scale,
                               const dock_layout_metrics_t *m, const dock_drag_tile_ref_t *tiles,
                               int tile_count) {
    if (!d || (d->mode != DOCK_DRAG_PENDING && d->mode != DOCK_DRAG_INTERNAL))
        return false;
    if (scale <= 0.0)
        scale = 1.0;

    bool changed = (x_px != d->cur_x_px || y_px != d->cur_y_px);
    d->cur_x_px = x_px;
    d->cur_y_px = y_px;

    if (d->mode == DOCK_DRAG_PENDING) {
        double dx_pt = (double)(x_px - d->down_x_px) / scale;
        double dy_pt = (double)(y_px - d->down_y_px) / scale;
        double dist_pt = hypot(dx_pt, dy_pt);
        if (dist_pt < DOCK_DRAG_THRESHOLD_PT)
            return false;
        d->mode = DOCK_DRAG_INTERNAL;
        d->gap_progress = 0.0;
        changed = true;
    }

    if (!m || !tiles || tile_count <= 0)
        return changed;

    dock_drag_compute_section_bounds(d, tiles, tile_count);

    double perp_pt = dock_drag_perp_distance_pt(x_px, y_px, scale, m);
    int next_remove =
        (d->tile_is_pinned && d->tile_type != DOCK_TILE_TRASH &&
         perp_pt >= DOCK_DRAG_REMOVE_DIST_PT)
            ? 1
            : 0;
    if (next_remove != d->will_remove) {
        d->will_remove = next_remove;
        changed = true;
    }

    int local_axis =
        (m->orientation == DOCK_ORIENT_BOTTOM) ? (x_px - m->dock_x) : (y_px - m->dock_y);

    if (d->section_start >= 0 && d->section_end >= d->section_start) {
        int best = d->section_start;
        for (int i = d->section_start; i <= d->section_end; i++) {
            if (local_axis >= tiles[i].base_axis_px)
                best = i;
        }
        if (best != d->insert_idx) {
            d->insert_idx = best;
            changed = true;
        }
        d->gap_axis_target = (double)tiles[best].base_axis_px;
        if (d->gap_axis_current == 0.0)
            d->gap_axis_current = d->gap_axis_target;
    }

    return changed;
}

bool dock_drag_reconcile_tiles(dock_drag_state_t *d, const dock_drag_tile_ref_t *tiles,
                               int tile_count) {
    if (!d || (d->mode != DOCK_DRAG_PENDING && d->mode != DOCK_DRAG_INTERNAL))
        return false;

    int found = -1;
    for (int i = 0; i < tile_count; i++) {
        if (dock_drag_tile_matches(d, &tiles[i])) {
            found = i;
            break;
        }
    }
    if (found < 0) {
        /* Dragged tile itself vanished mid-drag (e.g. unpinned app quit): cancel cleanly. */
        dock_drag_cancel(d);
        return true;
    }

    d->orig_idx = found;
    dock_drag_compute_section_bounds(d, tiles, tile_count);
    if (d->section_start >= 0 && d->section_end >= d->section_start) {
        if (d->insert_idx < d->section_start)
            d->insert_idx = d->section_start;
        if (d->insert_idx > d->section_end)
            d->insert_idx = d->section_end;
    } else {
        d->insert_idx = found;
    }
    return false;
}

dock_drag_drop_action_t dock_drag_finish_internal(dock_drag_state_t *d, int *out_from_idx,
                                                  int *out_to_idx) {
    if (out_from_idx)
        *out_from_idx = -1;
    if (out_to_idx)
        *out_to_idx = -1;
    if (!d || d->mode != DOCK_DRAG_INTERNAL) {
        if (d && d->mode == DOCK_DRAG_PENDING)
            dock_drag_cancel(d);
        return DOCK_DROP_NONE;
    }

    dock_drag_drop_action_t act = DOCK_DROP_NONE;
    int from_idx = d->orig_idx;
    int to_idx = d->insert_idx;

    if (d->will_remove && d->tile_is_pinned && d->tile_type != DOCK_TILE_TRASH) {
        act = DOCK_DROP_REMOVE;
    } else if (d->tile_is_pinned && d->section_start >= 0 && from_idx >= d->section_start &&
               from_idx <= d->section_end && to_idx >= d->section_start &&
               to_idx <= d->section_end && from_idx != to_idx) {
        act = DOCK_DROP_REORDER;
        if (out_from_idx)
            *out_from_idx = from_idx;
        if (out_to_idx)
            *out_to_idx = to_idx;
    }

    dock_drag_cancel(d);
    return act;
}

void dock_drag_begin_external(dock_drag_state_t *d, uint32_t session_id, const char *const *paths,
                              int path_count, bool all_apps) {
    if (!d)
        return;
    dock_drag_cancel(d);
    d->mode = DOCK_DRAG_EXTERNAL;
    d->ext_session_id = session_id;
    d->ext_all_apps = all_apps ? 1 : 0;
    if (path_count <= 0 || !paths)
        return;
    char **arr = (char **)calloc((size_t)path_count, sizeof(char *));
    if (!arr)
        return;
    int got = 0;
    for (int i = 0; i < path_count; i++) {
        if (!paths[i] || !paths[i][0]) {
            d->ext_had_skipped = 1;
            continue;
        }
        char *dup = strdup(paths[i]);
        if (!dup) {
            d->ext_had_skipped = 1;
            break;
        }
        arr[got++] = dup;
    }
    if (got == 0) {
        free(arr);
        return;
    }
    d->ext_paths = arr;
    d->ext_path_count = got;
}

static bool dock_drag_paths_cross_device(const char *src_path, const char *dst_dir) {
    if (!src_path || !src_path[0] || !dst_dir || !dst_dir[0])
        return false;
    struct stat sst, dst;
    if (lstat(src_path, &sst) != 0 || stat(dst_dir, &dst) != 0)
        return false;
    return (sst.st_dev != dst.st_dev);
}

dock_drag_drop_action_t dock_drag_update_external(dock_drag_state_t *d, int x_px, int y_px,
                                                  const dock_layout_metrics_t *m,
                                                  const dock_drag_tile_ref_t *tiles, int tile_count,
                                                  int hit_tile_idx, uint32_t allowed_ops,
                                                  uint64_t now_ns) {
    if (!d || d->mode != DOCK_DRAG_EXTERNAL)
        return DOCK_DROP_NONE;
    d->cur_x_px = x_px;
    d->cur_y_px = y_px;
    d->ext_hover_tile_idx = hit_tile_idx;
    d->ext_action = DOCK_DROP_NONE;

    if (d->ext_path_count <= 0 || !d->ext_paths || !tiles || tile_count <= 0) {
        d->spring_tile_idx = -1;
        d->spring_triggered = 0;
        return DOCK_DROP_NONE;
    }

    bool allow_copy = (allowed_ops == 0u) || ((allowed_ops & DOCK_DRAG_OP_COPY) != 0u);
    bool allow_move = (allowed_ops == 0u) || ((allowed_ops & DOCK_DRAG_OP_MOVE) != 0u);

    if (hit_tile_idx >= 0 && hit_tile_idx < tile_count) {
        const dock_drag_tile_ref_t *ht = &tiles[hit_tile_idx];
        if (ht->type == DOCK_TILE_TRASH) {
            d->ext_action = allow_move ? DOCK_DROP_MOVE_TO_TRASH : DOCK_DROP_NONE;
            d->spring_tile_idx = -1;
            d->spring_triggered = 0;
            return d->ext_action;
        }
        if (ht->type == DOCK_TILE_FOLDER) {
            bool cross_dev = dock_drag_paths_cross_device(d->ext_paths[0], ht->path);
            if (cross_dev) {
                /* macOS rule: dragging onto a folder on another volume copies, never moves. */
                d->ext_action = allow_copy ? DOCK_DROP_COPY_TO_FOLDER : DOCK_DROP_NONE;
            } else if (allow_move) {
                d->ext_action = DOCK_DROP_MOVE_TO_FOLDER;
            } else if (allow_copy) {
                d->ext_action = DOCK_DROP_COPY_TO_FOLDER;
            } else {
                d->ext_action = DOCK_DROP_NONE;
            }
            if (d->ext_action != DOCK_DROP_NONE) {
                if (d->spring_tile_idx != hit_tile_idx) {
                    d->spring_tile_idx = hit_tile_idx;
                    d->spring_start_ns = now_ns;
                    d->spring_triggered = 0;
                }
            } else {
                d->spring_tile_idx = -1;
                d->spring_triggered = 0;
            }
            return d->ext_action;
        }
        if (ht->type == DOCK_TILE_APP || ht->type == DOCK_TILE_RECENT_APP) {
            d->spring_tile_idx = -1;
            d->spring_triggered = 0;
            if (!allow_copy && !allow_move)
                return DOCK_DROP_NONE;
            if (d->ext_all_apps) {
                /* Dragging an .app bundle into the Apps section pins it at that slot. */
                d->ext_action = DOCK_DROP_PIN_APP;
                d->insert_idx = hit_tile_idx;
                d->gap_axis_target = (double)ht->base_axis_px;
            } else {
                d->ext_action = DOCK_DROP_OPEN_WITH_APP;
            }
            return d->ext_action;
        }
    }

    /* Dropped in gap / pill band of Apps section with .app bundle -> pin app */
    d->spring_tile_idx = -1;
    d->spring_triggered = 0;
    if (d->ext_all_apps && (allow_copy || allow_move) && m != NULL) {
        int local_axis =
            (m->orientation == DOCK_ORIENT_BOTTOM) ? (x_px - m->dock_x) : (y_px - m->dock_y);
        int last_app = -1;
        for (int i = 0; i < tile_count; i++) {
            if (tiles[i].section == DOCK_SECTION_APPS && tiles[i].is_pinned) {
                last_app = i;
                if (local_axis < tiles[i].base_axis_px) {
                    d->insert_idx = i;
                    d->gap_axis_target = (double)tiles[i].base_axis_px;
                    d->ext_action = DOCK_DROP_PIN_APP;
                    return d->ext_action;
                }
            }
        }
        d->insert_idx = last_app + 1;
        d->ext_action = DOCK_DROP_PIN_APP;
    }
    return d->ext_action;
}

bool dock_drag_step(dock_drag_state_t *d, double dt_sec, uint64_t now_ns,
                    int *out_spring_tile_idx) {
    if (out_spring_tile_idx)
        *out_spring_tile_idx = -1;
    if (!d || !dock_drag_is_active(d))
        return false;

    bool changed = false;
    double alpha = (dt_sec > 0.0) ? (1.0 - exp(-dt_sec / DOCK_DRAG_GAP_TAU_SEC)) : 0.0;

    double target_open =
        (d->mode == DOCK_DRAG_INTERNAL && !d->will_remove) ||
                (d->mode == DOCK_DRAG_EXTERNAL && d->ext_action == DOCK_DROP_PIN_APP)
            ? 1.0
            : 0.0;
    double diff = target_open - d->gap_progress;
    if (fabs(diff) > 0.005) {
        double next = d->gap_progress + diff * alpha;
        if (fabs(target_open - next) <= 0.005)
            next = target_open;
        if (fabs(next - d->gap_progress) > 1e-5) {
            d->gap_progress = next;
            changed = true;
        }
    }

    double adiff = d->gap_axis_target - d->gap_axis_current;
    if (fabs(adiff) > 0.5) {
        double next_a = d->gap_axis_current + adiff * alpha;
        if (fabs(d->gap_axis_target - next_a) <= 0.5)
            next_a = d->gap_axis_target;
        if (fabs(next_a - d->gap_axis_current) > 1e-4) {
            d->gap_axis_current = next_a;
            changed = true;
        }
    }

    /* Spring-loaded folder dwell check on the single monotonic frame clock. */
    if (d->mode == DOCK_DRAG_EXTERNAL && d->spring_tile_idx >= 0 && !d->spring_triggered &&
        now_ns >= d->spring_start_ns &&
        (now_ns - d->spring_start_ns) >= DOCK_DRAG_SPRING_DWELL_NS) {
        d->spring_triggered = 1;
        if (out_spring_tile_idx)
            *out_spring_tile_idx = d->spring_tile_idx;
        changed = true;
    }

    return changed;
}

bool dock_drag_reorder_strings(char items[][256], int count, int from_idx, int to_idx) {
    if (!items || count <= 1 || from_idx < 0 || from_idx >= count || to_idx < 0 ||
        to_idx >= count || from_idx == to_idx)
        return false;
    char tmp[256];
    memcpy(tmp, items[from_idx], sizeof(tmp));
    if (from_idx < to_idx) {
        for (int i = from_idx; i < to_idx; i++)
            memcpy(items[i], items[i + 1], sizeof(tmp));
    } else {
        for (int i = from_idx; i > to_idx; i--)
            memcpy(items[i], items[i - 1], sizeof(tmp));
    }
    memcpy(items[to_idx], tmp, sizeof(tmp));
    return true;
}

bool dock_drag_reorder_folders(char paths[][256], char labels[][64], int count, int from_idx,
                               int to_idx) {
    if (!paths || !labels || count <= 1 || from_idx < 0 || from_idx >= count || to_idx < 0 ||
        to_idx >= count || from_idx == to_idx)
        return false;
    char ptmp[256];
    char ltmp[64];
    memcpy(ptmp, paths[from_idx], sizeof(ptmp));
    memcpy(ltmp, labels[from_idx], sizeof(ltmp));
    if (from_idx < to_idx) {
        for (int i = from_idx; i < to_idx; i++) {
            memcpy(paths[i], paths[i + 1], sizeof(ptmp));
            memcpy(labels[i], labels[i + 1], sizeof(ltmp));
        }
    } else {
        for (int i = from_idx; i > to_idx; i--) {
            memcpy(paths[i], paths[i - 1], sizeof(ptmp));
            memcpy(labels[i], labels[i - 1], sizeof(ltmp));
        }
    }
    memcpy(paths[to_idx], ptmp, sizeof(ptmp));
    memcpy(labels[to_idx], ltmp, sizeof(ltmp));
    return true;
}

bool dock_drag_remove_string(char items[][256], int *count, int idx) {
    if (!items || !count || *count <= 0 || idx < 0 || idx >= *count)
        return false;
    for (int i = idx; i + 1 < *count; i++)
        memcpy(items[i], items[i + 1], 256);
    (*count)--;
    return true;
}

bool dock_drag_remove_folder(char paths[][256], char labels[][64], int *count, int idx) {
    if (!paths || !labels || !count || *count <= 0 || idx < 0 || idx >= *count)
        return false;
    for (int i = idx; i + 1 < *count; i++) {
        memcpy(paths[i], paths[i + 1], 256);
        memcpy(labels[i], labels[i + 1], 64);
    }
    (*count)--;
    return true;
}
