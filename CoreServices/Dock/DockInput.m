/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

static uint32_t dock_combine_buttons(dock_state_t *dock, uint64_t sid, uint32_t mask) {
    int idx = -1;
    for (int i = 0; i < dock->btn_sender_count; i++) {
        if (dock->btn_senders[i] == sid) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        if (dock->btn_sender_count < 4)
            idx = dock->btn_sender_count++;
        else
            idx = 0;
        dock->btn_senders[idx] = sid;
    }
    dock->btn_masks[idx] = mask;
    uint32_t combined = 0;
    for (int i = 0; i < dock->btn_sender_count; i++)
        combined |= dock->btn_masks[i];
    return combined;
}

int dock_query_cursor(dock_state_t *dock, int *out_x, int *out_y) {
    if (!dock || dock->carender == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    union {
        ca_msg_desktop_ctrl_req_t req;
        ca_msg_desktop_ctrl_rep_t rep;
        uint8_t pad[sizeof(ca_msg_desktop_ctrl_rep_t) + 64];
    } u;
    memset(&u, 0, sizeof(u));
    u.req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    u.req.header.msgh_size = sizeof(u.req);
    u.req.header.msgh_remote_port = dock->carender;
    u.req.header.msgh_local_port = reply;
    u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    u.req.action = CA_DESKTOP_ACT_QUERY;
    int rc = -1;
    if (mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                 sizeof(u.req), sizeof(u), reply, 400, MACH_PORT_NULL) == KERN_SUCCESS &&
        u.rep.status == 0) {
        *out_x = u.rep.cursor_x;
        *out_y = u.rep.cursor_y;
        rc = 0;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int dock_input_clear_if_locked(dock_state_t *dock) {
    int allowed = 1;
    int cleared = 0;
    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked) {
        dock_hover_state_t hst = {
            .hover_active = dock->hover_active,
            .hover_local_x = dock->hover_local_axis,
            .hover_idx = dock->hover_idx,
            .press_idx = dock->press_idx,
            .hover_render_pending = 0,
            .hover_render_urgent = 0,
        };
        allowed = dock_lock_guard_pointer(NULL, dock->screen_locked, &hst, &cleared);
        dock->hover_active = hst.hover_active;
        dock->hover_local_axis = hst.hover_local_x;
        dock->hover_idx = hst.hover_idx;
        dock->press_idx = hst.press_idx;
        dock_press_reset(&dock->press_state);
        dock_drag_cancel(&dock->drag);
        (void)dock_divider_cancel_drag(&dock->divider, false, NULL);
        dock->confirm_open = 0;
        dock->pointer_dirty = 0;
        dock_anim_cancel_hover(&dock->anim);
        dock->prev_btn = 0;
        dock->btn_sender_count = 0;
        dock->ctrl_left = 0;
        dock->ctrl_right = 0;
    }
    pthread_mutex_unlock(&dock->lock);
    if (!allowed) {
        dock_disarm_hover_watchdog(dock);
        if (cleared)
            dock_signal_event(dock, DOCK_DIRTY_RENDER);
    }
    return allowed;
}

static bool dock_hit_divider_locked(const dock_state_t *dock, int sx, int sy) {
    if (!dock || dock->tile_count <= 1)
        return false;
    dock_layout_tile_t ltiles[DOCK_MAX_TILES];
    int count = (dock->tile_count > DOCK_MAX_TILES) ? DOCK_MAX_TILES : dock->tile_count;
    bool vert = (dock->metrics.orientation != DOCK_ORIENT_BOTTOM);
    for (int i = 0; i < count; i++) {
        ltiles[i].group = (int)dock->tiles[i].section;
        ltiles[i].base_axis = vert ? dock->tiles[i].base_y : dock->tiles[i].base_x;
        ltiles[i].local_axis = vert ? dock->tiles[i].local_y : dock->tiles[i].local_x;
        ltiles[i].base_x = dock->tiles[i].base_x;
        ltiles[i].local_x = dock->tiles[i].local_x;
        ltiles[i].base_y = dock->tiles[i].base_y;
        ltiles[i].local_y = dock->tiles[i].local_y;
        ltiles[i].draw_size = dock->tiles[i].draw_size;
        ltiles[i].scale = dock->tiles[i].scale;
    }
    return dock_divider_hit(&dock->metrics, ltiles, count, &dock->pill_local, sx, sy);
}

/* Mouse down: handle overlay clicks/dismissals; divider drag; for Dock tiles only show the
 * pressed highlight (launch/open happens on mouse up over the same tile). */
static void dock_handle_left_down(dock_state_t *dock, int sx, int sy) {
    if (!dock_input_clear_if_locked(dock))
        return;

    /* 0. Empty Trash confirmation dialog click or outside cancel */
    int confirm_open = 0;
    pthread_mutex_lock(&dock->lock);
    confirm_open = dock->confirm_open;
    pthread_mutex_unlock(&dock->lock);
    if (confirm_open) {
        dock_confirm_handle_click(dock, sx, sy);
        return;
    }

    /* 1. Context menu (and optional submenu) click or outside dismiss */
    int ctx_act = CTX_ACT_NONE;
    int keep_ctx_for_submenu = 0;
    int submenu_row = -1;
    dock_tile_t ctx_tgt;
    memset(&ctx_tgt, 0, sizeof(ctx_tgt));
    int handled_ctx = 0;

    pthread_mutex_lock(&dock->lock);
    if (dock->ctx_open) {
        double sc = hm_clamp_scale(dock->backing_scale);
        if (dock->sub_open && sx >= dock->sub_x && sx < dock->sub_x + dock->sub_w &&
            sy >= dock->sub_y && sy < dock->sub_y + dock->sub_h) {
            HSUIPointPt spt = {hm_px_to_pt((double)(sx - dock->sub_x), sc),
                               hm_px_to_pt((double)(sy - dock->sub_y), sc)};
            int shit = HSUIControlsHitTest(&dock->sub_layout, spt);
            if (shit >= 0 && shit < dock->sub_item_count && !dock->sub_items[shit].is_sep &&
                dock->sub_items[shit].enabled) {
                ctx_act = dock->sub_items[shit].action;
                ctx_tgt = dock->ctx_target;
            }
        } else if (sx >= dock->ctx_x && sx < dock->ctx_x + dock->ctx_w && sy >= dock->ctx_y &&
                   sy < dock->ctx_y + dock->ctx_h) {
            HSUIPointPt pt = {hm_px_to_pt((double)(sx - dock->ctx_x), sc),
                              hm_px_to_pt((double)(sy - dock->ctx_y), sc)};
            int hit = HSUIControlsHitTest(&dock->ctx_layout, pt);
            if (hit >= 0 && hit < dock->ctx_item_count && !dock->ctx_items[hit].is_sep &&
                dock->ctx_items[hit].enabled) {
                if (dock->ctx_items[hit].action == CTX_ACT_SUBMENU_POSITION) {
                    keep_ctx_for_submenu = 1;
                    submenu_row = hit;
                } else {
                    ctx_act = dock->ctx_items[hit].action;
                    ctx_tgt = dock->ctx_target;
                }
            }
        }
        handled_ctx = 1;
    }
    pthread_mutex_unlock(&dock->lock);

    if (handled_ctx) {
        if (keep_ctx_for_submenu) {
            dock_open_position_submenu(dock, submenu_row);
            return;
        }
        dock_close_ctx(dock);
        if (ctx_act != CTX_ACT_NONE)
            dock_execute_ctx_action(dock, ctx_act, &ctx_tgt);
        return;
    }

    /* 2. Generic folder stack popup click or outside dismiss */
    dock_tile_t stack_launch;
    char stack_folder_open[256];
    stack_folder_open[0] = '\0';
    int do_stack_launch = 0;
    int handled_stack = 0;
    pthread_mutex_lock(&dock->lock);
    if (dock->stack_open) {
        if (sx >= dock->stack_x && sx < dock->stack_x + dock->stack_w && sy >= dock->stack_y &&
            sy < dock->stack_y + dock->stack_h) {
            double sc = hm_clamp_scale(dock->backing_scale);
            int pad_x = hm_pt_to_px((double)STACK_PAD_X, sc);
            int pad_y = hm_pt_to_px((double)STACK_PAD_Y, sc);
            int hdr_h = hm_pt_to_px((double)STACK_HEADER_H, sc);
            int cell_w = hm_pt_to_px((double)STACK_CELL_W, sc);
            int cell_h = hm_pt_to_px((double)STACK_CELL_H, sc);
            int lx = sx - dock->stack_x - pad_x;
            int ly = sy - (dock->stack_y + hdr_h + pad_y);
            if (lx >= 0 && ly >= 0 && cell_w > 0 && cell_h > 0) {
                int col = lx / cell_w;
                int row = ly / cell_h;
                int idx = row * STACK_COLS + col;
                if (col >= 0 && col < STACK_COLS && idx >= 0 && idx < dock->stack_item_count) {
                    if (dock->stack_items[idx].is_dir && !dock->stack_items[idx].is_app_bundle) {
                        snprintf(stack_folder_open, sizeof(stack_folder_open), "%s",
                                 dock->stack_items[idx].path);
                    } else {
                        memset(&stack_launch, 0, sizeof(stack_launch));
                        stack_launch.type = DOCK_TILE_APP;
                        strncpy(stack_launch.name, dock->stack_items[idx].name,
                                sizeof(stack_launch.name) - 1);
                        strncpy(stack_launch.app_path, dock->stack_items[idx].path,
                                sizeof(stack_launch.app_path) - 1);
                        if (dock->stack_items[idx].is_app_bundle)
                            populate_tile_from_bundle(&stack_launch, dock->stack_items[idx].path);
                        do_stack_launch = 1;
                    }
                }
            }
        }
        handled_stack = 1;
    }
    pthread_mutex_unlock(&dock->lock);

    if (handled_stack) {
        dock_close_stack(dock);
        if (stack_folder_open[0])
            dock_open_folder_in_atlas(dock, stack_folder_open);
        else if (do_stack_launch)
            dock_launch_tile_async(dock, &stack_launch, 1);
        return;
    }

    /* 3. Regular Dock tile press (shows pressed state only; release launches) */
    int need_render = 0;
    int arm_wd = 0;
    int disarm_wd = 0;
    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked) {
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock->press_idx = -1;
        dock_press_reset(&dock->press_state);
        dock_anim_cancel_hover(&dock->anim);
        pthread_mutex_unlock(&dock->lock);
        dock_disarm_hover_watchdog(dock);
        dock_render(dock);
        return;
    }
    if (dock_hit_divider_locked(dock, sx, sy)) {
        dock_divider_begin_drag(&dock->divider, dock->prefs.orientation, sx, sy,
                                dock->prefs.tile_size_pt);
        dock_press_reset(&dock->press_state);
        dock->press_idx = -1;
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    if (dock_in_band_locked(dock, sx, sy)) {
        int local_axis = (dock->metrics.orientation == DOCK_ORIENT_BOTTOM)
                             ? (sx - dock->metrics.dock_x)
                             : (sy - dock->metrics.dock_y);
        dock->hover_active = 1;
        dock->hover_local_axis = local_axis;
        dock_anim_set_hover(&dock->anim, true, (double)local_axis, dock_anim_now_ns());
        dock_compute_layout_locked(dock);
        arm_wd = 1;
    }
    int idx = dock_hit_tile_locked(dock, sx, sy);
    if (idx >= 0 && idx < dock->tile_count) {
        const dock_tile_t *t = &dock->tiles[idx];
        uint32_t id_wid = (t->type == DOCK_TILE_MINIMIZED) ? t->wid : 0u;
        (void)dock_press_begin(&dock->press_state, idx, t->app_path, t->name, id_wid);
        dock->press_idx = dock_press_visual_idx(&dock->press_state);
        dock->hover_idx = idx;
        dock_drag_tile_ref_t dref = {
            .type = t->type,
            .section = t->section,
            .is_pinned = t->is_pinned,
            .wid = id_wid,
            .path = t->app_path,
            .name = t->name,
            .base_axis_px =
                (dock->metrics.orientation == DOCK_ORIENT_BOTTOM) ? t->base_x : t->base_y,
        };
        (void)dock_drag_begin_pending(&dock->drag, idx, &dref, sx, sy);
        need_render = 1;
    } else if (dock->hover_active || dock->hover_idx != -1 || dock->press_idx != -1) {
        dock_press_reset(&dock->press_state);
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock->press_idx = -1;
        dock_anim_set_hover(&dock->anim, false, 0.0, dock_anim_now_ns());
        need_render = 1;
        arm_wd = 0;
        disarm_wd = 1;
    }
    pthread_mutex_unlock(&dock->lock);

    if (disarm_wd)
        dock_disarm_hover_watchdog(dock);
    else if (arm_wd)
        dock_sync_hover_watchdog(dock, 1, 0, 0, 0);

    if (need_render)
        dock_render(dock);
}

/* Mouse up: launch / activate / open folder stack only if released over the
 * same uncancelled tile that received mouse down. */
static void dock_handle_left_up(dock_state_t *dock, int sx, int sy) {
    if (!dock_input_clear_if_locked(dock))
        return;

    /* 0. Complete an active divider resize drag and persist immediately. */
    int was_divider_drag = 0;
    pthread_mutex_lock(&dock->lock);
    if (dock->divider.dragging) {
        dock_divider_end_drag(&dock->divider);
        dock_prefs_clamp(&dock->prefs);
        dock_save_prefs_locked(dock);
        was_divider_drag = 1;
    }
    pthread_mutex_unlock(&dock->lock);
    if (was_divider_drag) {
        dock_render(dock);
        return;
    }

    /* 1. Complete an active internal drag (never launches the app). */
    int was_drag = 0;
    pthread_mutex_lock(&dock->lock);
    if (dock_drag_is_internal(&dock->drag)) {
        was_drag = 1;
        dock_tile_section_t dsec = dock->drag.tile_section;
        char dpath[PATH_MAX];
        snprintf(dpath, sizeof(dpath), "%s", dock->drag.tile_path);
        int from_idx = -1, to_idx = -1;
        dock_drag_drop_action_t act = dock_drag_finish_internal(&dock->drag, &from_idx, &to_idx);
        dock_press_reset(&dock->press_state);
        dock->press_idx = -1;

        if (act == DOCK_DROP_REORDER) {
            if (dsec == DOCK_SECTION_APPS && from_idx >= 0 && to_idx >= 0 &&
                from_idx < dock->pinned_count && to_idx < dock->pinned_count) {
                if (dock_drag_reorder_strings(dock->pinned_paths, dock->pinned_count, from_idx,
                                              to_idx)) {
                    dock_save_prefs_locked(dock);
                    dock_rebuild_tiles_locked(
                        dock, dock->has_last_win_list ? &dock->last_win_list : NULL);
                }
            } else if (dsec == DOCK_SECTION_OTHERS) {
                int f_from = -1, f_to = -1, f_cur = 0;
                for (int i = 0; i < dock->tile_count; i++) {
                    if (dock->tiles[i].type == DOCK_TILE_FOLDER) {
                        if (i == from_idx)
                            f_from = f_cur;
                        if (i == to_idx)
                            f_to = f_cur;
                        f_cur++;
                    }
                }
                if (dock_drag_reorder_folders(dock->pinned_folders, dock->pinned_folder_labels,
                                              dock->pinned_folder_count, f_from, f_to)) {
                    dock_save_prefs_locked(dock);
                    dock_rebuild_tiles_locked(
                        dock, dock->has_last_win_list ? &dock->last_win_list : NULL);
                }
            }
        } else if (act == DOCK_DROP_REMOVE && dpath[0]) {
            if (dsec == DOCK_SECTION_APPS) {
                dock_remove_pin_path_locked(dock, dpath);
                dock_save_prefs_locked(dock);
                dock_rebuild_tiles_locked(dock,
                                          dock->has_last_win_list ? &dock->last_win_list : NULL);
            } else if (dsec == DOCK_SECTION_OTHERS) {
                for (int i = 0; i < dock->pinned_folder_count; i++) {
                    if (strcmp(dock->pinned_folders[i], dpath) == 0) {
                        dock_drag_remove_folder(dock->pinned_folders, dock->pinned_folder_labels,
                                                &dock->pinned_folder_count, i);
                        dock_save_prefs_locked(dock);
                        dock_rebuild_tiles_locked(
                            dock, dock->has_last_win_list ? &dock->last_win_list : NULL);
                        break;
                    }
                }
            }
        }
    } else if (dock->drag.mode == DOCK_DRAG_PENDING) {
        dock_drag_cancel(&dock->drag);
    }
    pthread_mutex_unlock(&dock->lock);

    if (was_drag) {
        dock_drag_hide_ghost(dock);
        dock_render(dock);
        return;
    }

    dock_tile_t chosen;
    memset(&chosen, 0, sizeof(chosen));
    int launch = 0;
    int open_stack_idx = -1;
    int open_trash = 0;
    char trash_dir[PATH_MAX] = "";
    int need_render = 0;
    int disarm_wd = 0;

    pthread_mutex_lock(&dock->lock);
    int had_press = (dock->press_idx != -1 || dock->press_state.active);
    int release_idx = dock_in_band_locked(dock, sx, sy) ? dock_hit_tile_locked(dock, sx, sy) : -1;
    const char *rel_path = NULL;
    const char *rel_name = NULL;
    uint32_t rel_wid = 0u;
    if (release_idx >= 0 && release_idx < dock->tile_count) {
        const dock_tile_t *rt = &dock->tiles[release_idx];
        rel_path = rt->app_path;
        rel_name = rt->name;
        rel_wid = (rt->type == DOCK_TILE_MINIMIZED) ? rt->wid : 0u;
    }
    int act_idx = dock_press_release(&dock->press_state, release_idx, rel_path, rel_name, rel_wid);
    if (dock->press_idx != -1) {
        dock->press_idx = -1;
        need_render = 1;
    } else if (had_press) {
        need_render = 1;
    }

    if (!dock->screen_locked && act_idx >= 0 && act_idx < dock->tile_count) {
        if (dock->tiles[act_idx].type == DOCK_TILE_TRASH) {
            dock->hover_idx = act_idx;
            open_trash = 1;
            snprintf(trash_dir, sizeof(trash_dir), "%s", dock->trash_dir);
            disarm_wd = 1;
        } else if (dock->tiles[act_idx].type == DOCK_TILE_FOLDER) {
            dock->hover_idx = act_idx;
            open_stack_idx = act_idx;
            disarm_wd = 1;
        } else {
            chosen = dock->tiles[act_idx];
            dock->hover_idx = act_idx;
            launch = 1;
        }
    }
    pthread_mutex_unlock(&dock->lock);

    if (disarm_wd)
        dock_disarm_hover_watchdog(dock);
    if (open_trash) {
        if (need_render)
            dock_render(dock);
        if (trash_dir[0])
            dock_open_folder_in_atlas(dock, trash_dir);
        return;
    }
    if (open_stack_idx >= 0) {
        if (need_render)
            dock_render(dock);
        dock_open_stack_for_tile(dock, open_stack_idx);
        return;
    }
    if (need_render)
        dock_render(dock);
    if (launch)
        dock_launch_tile_async(dock, &chosen, !chosen.is_running);
}

static void dock_handle_right_click(dock_state_t *dock, int sx, int sy) {
    if (!dock_input_clear_if_locked(dock))
        return;

    int open_idx = -1;
    int open_divider = 0;
    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked) {
        pthread_mutex_unlock(&dock->lock);
        dock_disarm_hover_watchdog(dock);
        return;
    }
    dock_press_reset(&dock->press_state);
    dock->press_idx = -1;
    if (dock_hit_divider_locked(dock, sx, sy)) {
        open_divider = 1;
    } else {
        if (dock_in_band_locked(dock, sx, sy)) {
            int local_axis = (dock->metrics.orientation == DOCK_ORIENT_BOTTOM)
                                 ? (sx - dock->metrics.dock_x)
                                 : (sy - dock->metrics.dock_y);
            dock->hover_active = 1;
            dock->hover_local_axis = local_axis;
            dock_anim_set_hover(&dock->anim, true, (double)local_axis, dock_anim_now_ns());
            dock_compute_layout_locked(dock);
        }
        int idx = dock_hit_tile_locked(dock, sx, sy);
        if (idx >= 0 && dock->tiles[idx].type != DOCK_TILE_FOLDER) {
            dock->hover_idx = idx;
            open_idx = idx;
        }
    }
    pthread_mutex_unlock(&dock->lock);

    if (open_divider) {
        dock_open_divider_ctx(dock, sx, sy);
    } else if (open_idx >= 0) {
        dock_open_ctx(dock, open_idx);
    } else {
        dock_close_ctx(dock);
        dock_close_stack(dock);
    }
}

/* Called at most once per 60 Hz frame from main.m after querying SkyLightServer's
 * authoritative cursor position (qx, qy). Updates hover targets and cancels any
 * active press if the pointer moved off the pressed tile. */
bool dock_process_pointer_frame(dock_state_t *dock, int qx, int qy, uint64_t now_ns) {
    if (!dock)
        return false;

    /* 0. Empty Trash confirmation dialog hover */
    int need_confirm_render = 0;
    int confirm_open_now = 0;
    pthread_mutex_lock(&dock->lock);
    dock->cur_x = qx;
    dock->cur_y = qy;
    confirm_open_now = dock->confirm_open;
    if (dock->confirm_open) {
        int hb = dock_confirm_hit_button_locked(dock, qx, qy);
        if (hb != dock->confirm_hover_btn) {
            dock->confirm_hover_btn = hb;
            need_confirm_render = 1;
        }
    }
    pthread_mutex_unlock(&dock->lock);
    if (confirm_open_now) {
        if (need_confirm_render)
            dock_render_confirm(dock);
        return false;
    }

    /* 1. Context menu & submenu hover */
    int need_ctx_render = 0;
    int need_sub_render = 0;
    int open_sub_row = -1;
    int close_sub = 0;
    int ctx_open_now = 0;
    pthread_mutex_lock(&dock->lock);
    ctx_open_now = dock->ctx_open;
    if (dock->ctx_open) {
        double sc = hm_clamp_scale(dock->backing_scale);
        int in_sub = (dock->sub_open && qx >= dock->sub_x && qx < dock->sub_x + dock->sub_w &&
                      qy >= dock->sub_y && qy < dock->sub_y + dock->sub_h);
        if (in_sub) {
            HSUIPointPt spt = {hm_px_to_pt((double)(qx - dock->sub_x), sc),
                               hm_px_to_pt((double)(qy - dock->sub_y), sc)};
            int sr = HSUIControlsHitTest(&dock->sub_layout, spt);
            if (sr < 0 || sr >= dock->sub_item_count || dock->sub_items[sr].is_sep ||
                !dock->sub_items[sr].enabled)
                sr = -1;
            if (sr != dock->sub_hover_row) {
                dock->sub_hover_row = sr;
                need_sub_render = 1;
            }
        } else {
            if (dock->sub_open && dock->sub_hover_row != -1) {
                dock->sub_hover_row = -1;
                need_sub_render = 1;
            }
            int nr = -1;
            if (qx >= dock->ctx_x && qx < dock->ctx_x + dock->ctx_w && qy >= dock->ctx_y &&
                qy < dock->ctx_y + dock->ctx_h) {
                HSUIPointPt pt = {hm_px_to_pt((double)(qx - dock->ctx_x), sc),
                                  hm_px_to_pt((double)(qy - dock->ctx_y), sc)};
                int hit = HSUIControlsHitTest(&dock->ctx_layout, pt);
                if (hit >= 0 && hit < dock->ctx_item_count && !dock->ctx_items[hit].is_sep &&
                    dock->ctx_items[hit].enabled) {
                    nr = hit;
                }
            }
            if (nr != dock->ctx_hover_row) {
                dock->ctx_hover_row = nr;
                need_ctx_render = 1;
            }
            if (nr >= 0 && dock->ctx_items[nr].action == CTX_ACT_SUBMENU_POSITION) {
                if (!dock->sub_open)
                    open_sub_row = nr;
            } else if (nr >= 0 && dock->sub_open) {
                close_sub = 1;
            }
        }
    }
    pthread_mutex_unlock(&dock->lock);
    if (ctx_open_now) {
        if (need_ctx_render)
            dock_render_ctx(dock);
        if (open_sub_row >= 0)
            dock_open_position_submenu(dock, open_sub_row);
        else if (close_sub)
            dock_close_submenu(dock);
        else if (need_sub_render)
            dock_render_submenu(dock);
        return false;
    }

    /* 2. Folder stack popup hover */
    int need_stack_render = 0;
    int stack_open_now = 0;
    pthread_mutex_lock(&dock->lock);
    stack_open_now = dock->stack_open;
    if (dock->stack_open) {
        int ns = -1;
        if (qx >= dock->stack_x && qx < dock->stack_x + dock->stack_w && qy >= dock->stack_y &&
            qy < dock->stack_y + dock->stack_h) {
            double sc = hm_clamp_scale(dock->backing_scale);
            int pad_x = hm_pt_to_px((double)STACK_PAD_X, sc);
            int pad_y = hm_pt_to_px((double)STACK_PAD_Y, sc);
            int hdr_h = hm_pt_to_px((double)STACK_HEADER_H, sc);
            int cell_w = hm_pt_to_px((double)STACK_CELL_W, sc);
            int cell_h = hm_pt_to_px((double)STACK_CELL_H, sc);
            int lx = qx - dock->stack_x - pad_x;
            int ly = qy - (dock->stack_y + hdr_h + pad_y);
            if (lx >= 0 && ly >= 0 && cell_w > 0 && cell_h > 0) {
                int col = lx / cell_w;
                int row = ly / cell_h;
                int idx = row * STACK_COLS + col;
                if (col >= 0 && col < STACK_COLS && idx >= 0 && idx < dock->stack_item_count)
                    ns = idx;
            }
        }
        if (ns != dock->stack_hover_idx) {
            dock->stack_hover_idx = ns;
            need_stack_render = 1;
        }
    }
    pthread_mutex_unlock(&dock->lock);
    if (stack_open_now) {
        if (need_stack_render)
            dock_render_stack(dock);
        return false;
    }

    /* 3. Main Dock hover & press-drag move-off cancellation */
    bool need_render = false;
    int hover_now = 0;
    int locked_now = 0;
    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked) {
        int had_hover = (dock->hover_active || dock->hover_idx != -1 || dock->press_idx != -1);
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock->press_idx = -1;
        dock_press_reset(&dock->press_state);
        dock_drag_cancel(&dock->drag);
        dock_anim_cancel_hover(&dock->anim);
        pthread_mutex_unlock(&dock->lock);
        dock_drag_hide_ghost(dock);
        dock_disarm_hover_watchdog(dock);
        return had_hover != 0;
    }

    /* 3-pre. Divider live drag-to-resize (single 60 Hz frame clock) */
    if (dock->divider.dragging) {
        double sc = hm_clamp_scale(dock->backing_scale);
        double next_sz =
            dock_divider_update_drag(&dock->divider, dock->prefs.orientation, sc, qx, qy);
        if (fabs(next_sz - dock->prefs.tile_size_pt) >= 0.5) {
            dock->prefs.tile_size_pt = next_sz;
            if (dock->prefs.large_size_pt < next_sz)
                dock->prefs.large_size_pt = next_sz;
            dock->last_icon_hash = 0;
            dock->dock_bounds_dirty = 1;
            dock->dock_rect_dirty = 1;
            need_render = true;
        }
        pthread_mutex_unlock(&dock->lock);
        return need_render;
    }

    /* 3a. Active / pending internal drag: promote >= 6pt, update insertion gap & ghost */
    int update_ghost = 0;
    if (dock->drag.mode == DOCK_DRAG_PENDING || dock->drag.mode == DOCK_DRAG_INTERNAL) {
        dock_drag_tile_ref_t refs[DOCK_MAX_TILES];
        int rn = dock_build_drag_tile_refs_locked(dock, refs, DOCK_MAX_TILES);
        double sc = hm_clamp_scale(dock->backing_scale);
        bool was_int = dock_drag_is_internal(&dock->drag);
        if (dock_drag_update_internal(&dock->drag, qx, qy, sc, &dock->metrics, refs, rn)) {
            need_render = true;
        }
        if (dock_drag_is_internal(&dock->drag)) {
            if (!was_int) {
                /* Promoted to drag: cancel press so mouse-up never launches. */
                dock_press_reset(&dock->press_state);
                dock->press_idx = -1;
                need_render = true;
            }
            update_ghost = 1;
        }
    }

    int in_band = dock_in_band_locked(dock, qx, qy);

    /* Update auto-hide reveal target using the same SkyLightServer cursor read. */
    if (dock->prefs.autohide) {
        bool at_edge = dock_autohide_pointer_at_edge(dock->prefs.orientation, dock->disp_w,
                                                     dock->disp_h, qx, qy);
        bool hold = (dock->ctx_open || dock->stack_open || dock->confirm_open ||
                     dock_drag_is_active(&dock->drag) || dock->divider.dragging);
        if (dock_autohide_update(&dock->autohide, 1, at_edge, in_band != 0, hold, now_ns))
            need_render = true;
        if (dock->autohide.reveal_current < 0.15)
            in_band = 0;
    }
    int hit_idx = -1;
    if (in_band) {
        int new_axis = (dock->metrics.orientation == DOCK_ORIENT_BOTTOM)
                           ? (qx - dock->metrics.dock_x)
                           : (qy - dock->metrics.dock_y);
        int old_hover = dock->hover_idx;
        dock->hover_active = 1;
        dock->hover_local_axis = new_axis;
        dock_anim_set_hover(&dock->anim, true, (double)new_axis, now_ns);
        dock_compute_layout_locked(dock);
        hit_idx = dock_hit_tile_locked(dock, qx, qy);
        dock->hover_idx = hit_idx;
        if (dock->hover_idx != old_hover)
            need_render = true;
    } else if (dock->hover_active) {
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock_anim_set_hover(&dock->anim, false, 0.0, now_ns);
        need_render = true;
    }

    if (dock->press_state.active) {
        const char *h_path = NULL;
        const char *h_name = NULL;
        uint32_t h_wid = 0u;
        if (hit_idx >= 0 && hit_idx < dock->tile_count) {
            const dock_tile_t *ht = &dock->tiles[hit_idx];
            h_path = ht->app_path;
            h_name = ht->name;
            h_wid = (ht->type == DOCK_TILE_MINIMIZED) ? ht->wid : 0u;
        }
        if (dock_press_move(&dock->press_state, hit_idx, h_path, h_name, h_wid)) {
            dock->press_idx = dock_press_visual_idx(&dock->press_state);
            need_render = true;
        }
    }

    hover_now = dock->hover_active;
    ctx_open_now = dock->ctx_open;
    stack_open_now = dock->stack_open;
    locked_now = dock->screen_locked;
    pthread_mutex_unlock(&dock->lock);

    if (update_ghost)
        dock_drag_update_ghost(dock);

    dock_sync_hover_watchdog(dock, hover_now, ctx_open_now, stack_open_now, locked_now);
    return need_render;
}

/* An event keeps the pointer position sampled when it was generated. Resolve an
 * absolute pointer event from that position so a delayed callback cannot apply
 * a click to wherever the pointer has since moved. */
static int dock_pointer_event_point(dock_state_t *dock, IOHIDEventRef event, int button_changed,
                                    int *out_x, int *out_y) {
    double rx = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerX);
    double ry = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerY);
    int absolute = (IOHIDEventGetEventFlags(event) & kIOHIDEventOptionIsAbsolute) != 0;
    if (!absolute)
        return 0;
    pthread_mutex_lock(&dock->lock);
    int max_x = (dock->disp_w > 1) ? (dock->disp_w - 1) : 0;
    int max_y = (dock->disp_h > 1) ? (dock->disp_h - 1) : 0;
    int live_x = dock->cur_x;
    int live_y = dock->cur_y;
    pthread_mutex_unlock(&dock->lock);
    /* Match SkyLightServer: a button-only tablet SYN packet may carry (0,0).
     * Otherwise (0,0) is a valid absolute corner event. */
    if (rx == 0.0 && ry == 0.0 && button_changed && (live_x > 8 || live_y > 8))
        return 0;
    int x = (int)llround(rx * (double)max_x);
    int y = (int)llround(ry * (double)max_y);
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    if (x > max_x)
        x = max_x;
    if (y > max_y)
        y = max_y;
    *out_x = x;
    *out_y = y;
    return 1;
}

static void dock_click_point(dock_state_t *dock, IOHIDEventRef event, int button_changed,
                             int *out_x, int *out_y) {
    int x = 0, y = 0;
    if (!dock_pointer_event_point(dock, event, button_changed, &x, &y) &&
        dock_query_cursor(dock, &x, &y) != 0) {
        pthread_mutex_lock(&dock->lock);
        x = dock->cur_x;
        y = dock->cur_y;
        pthread_mutex_unlock(&dock->lock);
    }
    pthread_mutex_lock(&dock->lock);
    dock->cur_x = x;
    dock->cur_y = y;
    pthread_mutex_unlock(&dock->lock);
    *out_x = x;
    *out_y = y;
}

void dock_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event) {
    (void)refcon;
    (void)sender;
    dock_state_t *dock = (dock_state_t *)target;
    if (!dock || !event)
        return;

    if (!dock_input_clear_if_locked(dock))
        return;

    uint32_t etype = (uint32_t)IOHIDEventGetType(event);
    if (etype == kIOHIDEventTypeKeyboard) {
        int64_t usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        int64_t down = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
        if (usage == 0xE0)
            dock->ctrl_left = (down != 0);
        else if (usage == 0xE4)
            dock->ctrl_right = (down != 0);
        else if (usage == 0x29 && down != 0) {
            int cancelled_drag = 0;
            int cancelled_divider = 0;
            int was_confirm = 0;
            pthread_mutex_lock(&dock->lock);
            if (dock->drag.mode != DOCK_DRAG_NONE) {
                dock_drag_cancel(&dock->drag);
                dock_press_reset(&dock->press_state);
                dock->press_idx = -1;
                cancelled_drag = 1;
            }
            if (dock_divider_cancel_drag(&dock->divider, true, &dock->prefs.tile_size_pt)) {
                dock_prefs_clamp(&dock->prefs);
                dock->last_icon_hash = 0;
                dock->dock_bounds_dirty = 1;
                dock->dock_rect_dirty = 1;
                cancelled_divider = 1;
            }
            if (dock->confirm_open)
                was_confirm = 1;
            pthread_mutex_unlock(&dock->lock);
            if (cancelled_drag) {
                dock_drag_hide_ghost(dock);
                dock_signal_event(dock, DOCK_DIRTY_RENDER);
            } else if (cancelled_divider) {
                dock_signal_event(dock, DOCK_DIRTY_RENDER);
            }
            if (was_confirm)
                dock_close_empty_trash_confirm(dock);
            dock_overlay_escape_async(dock);
        }
        return;
    }

    if (etype != kIOHIDEventTypePointer)
        return;

    uint32_t btn = (uint32_t)IOHIDEventGetIntegerValue(event, kIOHIDEventFieldPointerButtonMask);
    uint64_t sid = IOHIDEventGetSenderID(event);
    uint32_t prev_btn = dock->prev_btn;
    uint32_t combined = dock_combine_buttons(dock, sid, btn);
    int left_down = (combined & 1u) && !(prev_btn & 1u);
    int left_up = !(combined & 1u) && (prev_btn & 1u);
    int right_down = (combined & 2u) && !(prev_btn & 2u);
    int button_changed = (combined != prev_btn);
    dock->prev_btn = combined;

    if (right_down || (left_down && (dock->ctrl_left || dock->ctrl_right))) {
        int sx = 0, sy = 0;
        dock_click_point(dock, event, button_changed, &sx, &sy);
        dock_handle_right_click(dock, sx, sy);
        return;
    }
    if (left_down) {
        int sx = 0, sy = 0;
        dock_click_point(dock, event, button_changed, &sx, &sy);
        dock_handle_left_down(dock, sx, sy);
        return;
    }
    if (left_up) {
        int sx = 0, sy = 0;
        dock_click_point(dock, event, button_changed, &sx, &sy);
        dock_handle_left_up(dock, sx, sy);
        return;
    }

    /* Pointer motion: never accumulate relative deltas and never redraw here.
     * Mark pointer_dirty so the single 60 Hz frame clock queries SkyLightServer's
     * cursor position at most once per frame. */
    pthread_mutex_lock(&dock->lock);
    dock->pointer_dirty = 1;
    pthread_mutex_unlock(&dock->lock);
    dock_signal_event(dock, DOCK_DIRTY_HOVER);
}
