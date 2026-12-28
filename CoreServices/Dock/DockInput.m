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

static void dock_handle_left_click(dock_state_t *dock, int sx, int sy) {
    if (!dock_input_clear_if_locked(dock))
        return;

    /* 1. Context menu click or outside dismiss */
    int ctx_act = CTX_ACT_NONE;
    dock_tile_t ctx_tgt;
    memset(&ctx_tgt, 0, sizeof(ctx_tgt));
    int handled_ctx = 0;

    pthread_mutex_lock(&dock->lock);
    if (dock->ctx_open) {
        if (sx >= dock->ctx_x && sx < dock->ctx_x + dock->ctx_w && sy >= dock->ctx_y &&
            sy < dock->ctx_y + dock->ctx_h) {
            double sc = hm_clamp_scale(dock->backing_scale);
            HSUIPointPt pt = {hm_px_to_pt((double)(sx - dock->ctx_x), sc),
                              hm_px_to_pt((double)(sy - dock->ctx_y), sc)};
            int hit = HSUIControlsHitTest(&dock->ctx_layout, pt);
            if (hit >= 0 && hit < dock->ctx_item_count && !dock->ctx_items[hit].is_sep &&
                dock->ctx_items[hit].enabled) {
                ctx_act = dock->ctx_items[hit].action;
                ctx_tgt = dock->ctx_target;
            }
        }
        handled_ctx = 1;
    }
    pthread_mutex_unlock(&dock->lock);

    if (handled_ctx) {
        dock_close_ctx(dock);
        if (ctx_act != CTX_ACT_NONE)
            dock_execute_ctx_action(dock, ctx_act, &ctx_tgt);
        return;
    }

    /* 2. Generic folder stack popup click or outside dismiss */
    dock_tile_t stack_launch;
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
        handled_stack = 1;
    }
    pthread_mutex_unlock(&dock->lock);

    if (handled_stack) {
        dock_close_stack(dock);
        if (do_stack_launch)
            dock_launch_tile_async(dock, &stack_launch, 1);
        return;
    }

    /* 3. Regular Dock tile click */
    dock_tile_t chosen;
    int launch = 0;
    int open_stack_idx = -1;
    int need_render = 0;
    int arm_wd = 0;
    int disarm_wd = 0;
    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked) {
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock->press_idx = -1;
        dock_anim_cancel_hover(&dock->anim);
        pthread_mutex_unlock(&dock->lock);
        dock_disarm_hover_watchdog(dock);
        dock_render(dock);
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
    if (idx >= 0) {
        if (dock->tiles[idx].type == DOCK_TILE_FOLDER) {
            dock->hover_idx = idx;
            open_stack_idx = idx;
            arm_wd = 0;
            disarm_wd = 1;
        } else {
            chosen = dock->tiles[idx];
            dock->press_idx = idx;
            dock->hover_idx = idx;
            need_render = 1;
            launch = 1;
        }
    } else if (dock->hover_active || dock->hover_idx != -1 || dock->press_idx != -1) {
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

    if (open_stack_idx >= 0) {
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
    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked) {
        pthread_mutex_unlock(&dock->lock);
        dock_disarm_hover_watchdog(dock);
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
    }
    int idx = dock_hit_tile_locked(dock, sx, sy);
    if (idx >= 0 && dock->tiles[idx].type != DOCK_TILE_FOLDER &&
        dock->tiles[idx].type != DOCK_TILE_TRASH) {
        dock->hover_idx = idx;
        open_idx = idx;
    }
    pthread_mutex_unlock(&dock->lock);

    if (open_idx >= 0) {
        dock_open_ctx(dock, open_idx);
    } else {
        dock_close_ctx(dock);
        dock_close_stack(dock);
    }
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
        else if (usage == 0x29 && down != 0)
            dock_overlay_escape_async(dock);
        return;
    }

    if (etype != kIOHIDEventTypePointer)
        return;

    double rx = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerX);
    double ry = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerY);
    uint32_t btn = (uint32_t)IOHIDEventGetIntegerValue(event, kIOHIDEventFieldPointerButtonMask);
    uint64_t sid = IOHIDEventGetSenderID(event);
    int absolute = (IOHIDEventGetEventFlags(event) & kIOHIDEventOptionIsAbsolute) != 0;

    if (absolute && (rx != 0.0 || ry != 0.0)) {
        int max_x = (dock->disp_w > 1) ? (dock->disp_w - 1) : 0;
        int max_y = (dock->disp_h > 1) ? (dock->disp_h - 1) : 0;
        dock->cur_x = (int)llround(rx * (double)max_x);
        dock->cur_y = (int)llround(ry * (double)max_y);
        if (dock->cur_x < 0)
            dock->cur_x = 0;
        if (dock->cur_y < 0)
            dock->cur_y = 0;
        if (dock->cur_x > max_x)
            dock->cur_x = max_x;
        if (dock->cur_y > max_y)
            dock->cur_y = max_y;
        dock->last_hid_move_ms = dock->last_abs_hid_ms = dock_now_ms();
    } else if (rx != 0.0 || ry != 0.0) {
        dock->cur_x += (int)llround(rx);
        dock->cur_y += (int)llround(ry);
        if (dock->cur_x < 0)
            dock->cur_x = 0;
        if (dock->cur_y < 0)
            dock->cur_y = 0;
        if (dock->cur_x >= dock->disp_w)
            dock->cur_x = dock->disp_w - 1;
        if (dock->cur_y >= dock->disp_h)
            dock->cur_y = dock->disp_h - 1;
        dock->last_hid_move_ms = dock_now_ms();
    }

    uint32_t combined = dock_combine_buttons(dock, sid, btn);
    int left_down = (combined & 1u) && !(dock->prev_btn & 1u);
    int left_up = !(combined & 1u) && (dock->prev_btn & 1u);
    int right_down = (combined & 2u) && !(dock->prev_btn & 2u);
    dock->prev_btn = combined;

    if (right_down || (left_down && (dock->ctrl_left || dock->ctrl_right))) {
        if (dock->last_abs_hid_ms == 0 || (dock_now_ms() - dock->last_abs_hid_ms > 2000)) {
            int qx = dock->cur_x, qy = dock->cur_y;
            if (dock_query_cursor(dock, &qx, &qy) == 0) {
                dock->cur_x = qx;
                dock->cur_y = qy;
            }
        }
        dock_handle_right_click(dock, dock->cur_x, dock->cur_y);
        return;
    }
    if (left_down) {
        if (dock->last_abs_hid_ms == 0 || (dock_now_ms() - dock->last_abs_hid_ms > 2000)) {
            int qx = dock->cur_x, qy = dock->cur_y;
            if (dock_query_cursor(dock, &qx, &qy) == 0) {
                dock->cur_x = qx;
                dock->cur_y = qy;
            }
        }
        dock_handle_left_click(dock, dock->cur_x, dock->cur_y);
        return;
    }
    if (left_up) {
        int need_render = 0;
        pthread_mutex_lock(&dock->lock);
        if (dock->press_idx != -1) {
            dock->press_idx = -1;
            need_render = 1;
        }
        pthread_mutex_unlock(&dock->lock);
        if (need_render)
            dock_render(dock);
        return;
    }

    /* Hover tracking for Context Menu */
    if (dock->ctx_open) {
        int need_ctx_render = 0;
        pthread_mutex_lock(&dock->lock);
        if (dock->ctx_open) {
            int nr = -1;
            if (dock->cur_x >= dock->ctx_x && dock->cur_x < dock->ctx_x + dock->ctx_w &&
                dock->cur_y >= dock->ctx_y && dock->cur_y < dock->ctx_y + dock->ctx_h) {
                double sc = hm_clamp_scale(dock->backing_scale);
                HSUIPointPt pt = {hm_px_to_pt((double)(dock->cur_x - dock->ctx_x), sc),
                                  hm_px_to_pt((double)(dock->cur_y - dock->ctx_y), sc)};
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
        }
        pthread_mutex_unlock(&dock->lock);
        if (need_ctx_render)
            dock_render_ctx(dock);
        return;
    }

    /* Hover tracking for generic folder Stack Popup */
    if (dock->stack_open) {
        int need_stack_render = 0;
        pthread_mutex_lock(&dock->lock);
        if (dock->stack_open) {
            int ns = -1;
            if (dock->cur_x >= dock->stack_x && dock->cur_x < dock->stack_x + dock->stack_w &&
                dock->cur_y >= dock->stack_y && dock->cur_y < dock->stack_y + dock->stack_h) {
                double sc = hm_clamp_scale(dock->backing_scale);
                int pad_x = hm_pt_to_px((double)STACK_PAD_X, sc);
                int pad_y = hm_pt_to_px((double)STACK_PAD_Y, sc);
                int hdr_h = hm_pt_to_px((double)STACK_HEADER_H, sc);
                int cell_w = hm_pt_to_px((double)STACK_CELL_W, sc);
                int cell_h = hm_pt_to_px((double)STACK_CELL_H, sc);
                int lx = dock->cur_x - dock->stack_x - pad_x;
                int ly = dock->cur_y - (dock->stack_y + hdr_h + pad_y);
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
        if (need_stack_render)
            dock_render_stack(dock);
        return;
    }

    /* Fast-path pointer motion outside Dock band when not hovering */
    int wake_loop = 0;
    int hover_now = 0;
    int ctx_open_now = 0;
    int stack_open_now = 0;
    int locked_now = 0;
    uint64_t now_ns = dock_anim_now_ns();

    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked) {
        int had_hover = (dock->hover_active || dock->hover_idx != -1 || dock->press_idx != -1);
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock->press_idx = -1;
        dock_anim_cancel_hover(&dock->anim);
        pthread_mutex_unlock(&dock->lock);
        dock_disarm_hover_watchdog(dock);
        if (had_hover)
            dock_signal_event(dock, DOCK_DIRTY_RENDER);
        return;
    }

    int in_band = dock_in_band_locked(dock, dock->cur_x, dock->cur_y);
    if (!dock->hover_active && !in_band && !dock_anim_is_active(&dock->anim)) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }

    if (in_band) {
        int new_axis = (dock->metrics.orientation == DOCK_ORIENT_BOTTOM)
                           ? (dock->cur_x - dock->metrics.dock_x)
                           : (dock->cur_y - dock->metrics.dock_y);
        int old_hover = dock->hover_idx;
        int old_axis = dock->hover_local_axis;
        int was_active = dock->hover_active;
        dock->hover_active = 1;
        dock->hover_local_axis = new_axis;
        dock_anim_set_hover(&dock->anim, true, (double)new_axis, now_ns);
        dock_compute_layout_locked(dock);
        dock->hover_idx = dock_hit_tile_locked(dock, dock->cur_x, dock->cur_y);
        if (!was_active || dock->hover_idx != old_hover || abs(new_axis - old_axis) >= 1) {
            wake_loop = 1;
        }
    } else if (dock->hover_active) {
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock_anim_set_hover(&dock->anim, false, 0.0, now_ns);
        wake_loop = 1;
    }

    hover_now = dock->hover_active;
    ctx_open_now = dock->ctx_open;
    stack_open_now = dock->stack_open;
    locked_now = dock->screen_locked;
    pthread_mutex_unlock(&dock->lock);

    dock_sync_hover_watchdog(dock, hover_now, ctx_open_now, stack_open_now, locked_now);
    if (wake_loop)
        dock_signal_event(dock, DOCK_DIRTY_HOVER);
}
