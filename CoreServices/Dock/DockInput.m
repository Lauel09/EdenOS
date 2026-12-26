/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

static uint32_t dock_combine_buttons(uint64_t sid, uint32_t mask) {
    int idx = -1;
    for (int i = 0; i < g_btn_sender_count; i++) {
        if (g_btn_senders[i] == sid) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        if (g_btn_sender_count < 4)
            idx = g_btn_sender_count++;
        else
            idx = 0;
        g_btn_senders[idx] = sid;
    }
    g_btn_masks[idx] = mask;
    uint32_t combined = 0;
    for (int i = 0; i < g_btn_sender_count; i++)
        combined |= g_btn_masks[i];
    return combined;
}

int dock_query_cursor(int *out_x, int *out_y) {
    if (g_carender == MACH_PORT_NULL)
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
    u.req.header.msgh_remote_port = g_carender;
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

static int dock_input_clear_if_locked(void) {
    int allowed = 1;
    int cleared = 0;
    pthread_mutex_lock(&g_lock);
    if (g_screen_locked) {
        dock_hover_state_t hst = {
            .hover_active = g_hover_active,
            .hover_local_x = g_hover_local_x,
            .hover_idx = g_hover_idx,
            .press_idx = g_press_idx,
            .hover_render_pending = g_hover_render_pending,
            .hover_render_urgent = g_hover_render_urgent,
        };
        allowed = dock_lock_guard_pointer(NULL, g_screen_locked, &hst, &cleared);
        g_hover_active = hst.hover_active;
        g_hover_local_x = hst.hover_local_x;
        g_hover_idx = hst.hover_idx;
        g_press_idx = hst.press_idx;
        g_hover_render_pending = hst.hover_render_pending;
        g_hover_render_urgent = hst.hover_render_urgent;
        g_prev_btn = 0;
        g_btn_sender_count = 0;
        g_ctrl_left = 0;
        g_ctrl_right = 0;
    }
    pthread_mutex_unlock(&g_lock);
    if (!allowed) {
        dock_disarm_hover_watchdog();
        if (cleared)
            dock_signal_event(DOCK_DIRTY_RENDER);
    }
    return allowed;
}

static void dock_handle_left_click(int sx, int sy) {
    if (!dock_input_clear_if_locked())
        return;

    /* 1. If context menu is open, handle item click or outside dismiss */
    int ctx_act = CTX_ACT_NONE;
    dock_tile_t ctx_tgt;
    memset(&ctx_tgt, 0, sizeof(ctx_tgt));
    int handled_ctx = 0;

    pthread_mutex_lock(&g_lock);
    if (g_ctx_open) {
        if (sx >= g_ctx_x && sx < g_ctx_x + g_ctx_w && sy >= g_ctx_y && sy < g_ctx_y + g_ctx_h) {
            double sc = hm_clamp_scale(g_backing_scale);
            HSUIPointPt pt = {hm_px_to_pt((double)(sx - g_ctx_x), sc),
                              hm_px_to_pt((double)(sy - g_ctx_y), sc)};
            int hit = HSUIControlsHitTest(&g_ctx_layout, pt);
            if (hit >= 0 && hit < g_ctx_item_count && !g_ctx_items[hit].is_sep &&
                g_ctx_items[hit].enabled) {
                ctx_act = g_ctx_items[hit].action;
                ctx_tgt = g_ctx_target;
            }
        }
        handled_ctx = 1;
    }
    pthread_mutex_unlock(&g_lock);

    if (handled_ctx) {
        dock_close_ctx();
        if (ctx_act != CTX_ACT_NONE)
            dock_execute_ctx_action(ctx_act, &ctx_tgt);
        return;
    }

    /* 2. If /Applications or ~/Downloads stack popup is open, handle app click or outside dismiss */
    dock_tile_t stack_launch;
    int do_stack_launch = 0;
    int handled_stack = 0;
    pthread_mutex_lock(&g_lock);
    if (g_stack_open) {
        if (sx >= g_stack_x && sx < g_stack_x + g_stack_w && sy >= g_stack_y &&
            sy < g_stack_y + g_stack_h) {
            double sc = hm_clamp_scale(g_backing_scale);
            int pad_x = hm_pt_to_px((double)STACK_PAD_X, sc);
            int pad_y = hm_pt_to_px((double)STACK_PAD_Y, sc);
            int hdr_h = hm_pt_to_px((double)STACK_HEADER_H, sc);
            int cell_w = hm_pt_to_px((double)STACK_CELL_W, sc);
            int cell_h = hm_pt_to_px((double)STACK_CELL_H, sc);
            int lx = sx - g_stack_x - pad_x;
            int ly = sy - (g_stack_y + hdr_h + pad_y);
            if (lx >= 0 && ly >= 0 && cell_w > 0 && cell_h > 0) {
                int col = lx / cell_w;
                int row = ly / cell_h;
                int idx = row * STACK_COLS + col;
                if (col >= 0 && col < STACK_COLS && idx >= 0 && idx < g_stack_app_count) {
                    memset(&stack_launch, 0, sizeof(stack_launch));
                    strncpy(stack_launch.name, g_stack_apps[idx].name,
                            sizeof(stack_launch.name) - 1);
                    strncpy(stack_launch.app_path, g_stack_apps[idx].app_path,
                            sizeof(stack_launch.app_path) - 1);
                    populate_tile_from_bundle(&stack_launch, g_stack_apps[idx].app_path);
                    do_stack_launch = 1;
                }
            }
        }
        handled_stack = 1;
    }
    pthread_mutex_unlock(&g_lock);

    if (handled_stack) {
        dock_close_stack();
        if (do_stack_launch)
            dock_launch_tile_async(&stack_launch, 1);
        return;
    }

    /* 3. Regular Dock tile click */
    dock_tile_t chosen;
    int launch = 0;
    int open_stack = 0;
    dock_tile_kind_t stack_kind = DOCK_TILE_STACK_APPS;
    int need_render = 0;
    int arm_wd = 0;
    int disarm_wd = 0;
    pthread_mutex_lock(&g_lock);
    if (g_screen_locked) {
        dock_hover_state_t hst = {
            .hover_active = g_hover_active,
            .hover_local_x = g_hover_local_x,
            .hover_idx = g_hover_idx,
            .press_idx = g_press_idx,
            .hover_render_pending = g_hover_render_pending,
            .hover_render_urgent = g_hover_render_urgent,
        };
        (void)dock_lock_guard_pointer(NULL, g_screen_locked, &hst, &need_render);
        g_hover_active = hst.hover_active;
        g_hover_local_x = hst.hover_local_x;
        g_hover_idx = hst.hover_idx;
        g_press_idx = hst.press_idx;
        g_hover_render_pending = hst.hover_render_pending;
        g_hover_render_urgent = hst.hover_render_urgent;
        disarm_wd = 1;
        pthread_mutex_unlock(&g_lock);
        dock_disarm_hover_watchdog();
        if (need_render)
            dock_render();
        return;
    }
    if (dock_in_band_locked(sx, sy)) {
        g_hover_active = 1;
        g_hover_local_x = sx - g_dock_x;
        dock_compute_layout_locked();
        arm_wd = 1;
    }
    int idx = dock_hit_tile_locked(sx, sy);
    if (idx >= 0) {
        if (g_tiles[idx].kind == DOCK_TILE_STACK_APPS ||
            g_tiles[idx].kind == DOCK_TILE_STACK_DOWNLOADS) {
            g_hover_idx = idx;
            stack_kind = g_tiles[idx].kind;
            open_stack = 1;
            arm_wd = 0;
            disarm_wd = 1;
        } else {
            chosen = g_tiles[idx];
            g_press_idx = idx;
            g_hover_idx = idx;
            need_render = 1;
            launch = 1;
        }
    } else if (g_hover_active || g_hover_idx != -1 || g_press_idx != -1) {
        g_hover_active = 0;
        g_hover_local_x = -1;
        g_hover_idx = -1;
        g_press_idx = -1;
        need_render = 1;
        arm_wd = 0;
        disarm_wd = 1;
    }
    pthread_mutex_unlock(&g_lock);

    if (disarm_wd)
        dock_disarm_hover_watchdog();
    else if (arm_wd)
        dock_sync_hover_watchdog(1, 0, 0, 0);

    if (open_stack) {
        dock_open_stack(stack_kind);
        return;
    }
    if (need_render)
        dock_render();
    if (launch)
        dock_launch_tile_async(&chosen, !chosen.is_running);
}

static void dock_handle_right_click(int sx, int sy) {
    if (!dock_input_clear_if_locked())
        return;

    int open_idx = -1;
    pthread_mutex_lock(&g_lock);
    if (g_screen_locked) {
        pthread_mutex_unlock(&g_lock);
        dock_disarm_hover_watchdog();
        return;
    }
    if (dock_in_band_locked(sx, sy)) {
        g_hover_active = 1;
        g_hover_local_x = sx - g_dock_x;
        dock_compute_layout_locked();
    }
    int idx = dock_hit_tile_locked(sx, sy);
    if (idx >= 0 && g_tiles[idx].kind != DOCK_TILE_STACK_APPS &&
        g_tiles[idx].kind != DOCK_TILE_STACK_DOWNLOADS) {
        g_hover_idx = idx;
        open_idx = idx;
    }
    pthread_mutex_unlock(&g_lock);

    if (open_idx >= 0) {
        dock_open_ctx(open_idx);
    } else {
        dock_close_ctx();
        dock_close_stack();
    }
}

void dock_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event) {
    (void)target;
    (void)refcon;
    (void)sender;
    if (!event)
        return;

    if (!dock_input_clear_if_locked())
        return;

    uint32_t etype = (uint32_t)IOHIDEventGetType(event);
    if (etype == kIOHIDEventTypeKeyboard) {
        int64_t usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        int64_t down = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
        if (usage == 0xE0)
            g_ctrl_left = (down != 0);
        else if (usage == 0xE4)
            g_ctrl_right = (down != 0);
        else if (usage == 0x29 && down != 0) {
            /* Escape key dismisses context menu and stack popup via overlay coordinator */
            dock_overlay_escape_async();
        }
        return;
    }

    if (etype != kIOHIDEventTypePointer)
        return;

    double rx = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerX);
    double ry = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerY);
    uint32_t btn = (uint32_t)IOHIDEventGetIntegerValue(event, kIOHIDEventFieldPointerButtonMask);
    uint64_t sid = IOHIDEventGetSenderID(event);
    /* A mouse delta such as (1,0) also lies within 0..1, so only the flag can tell. */
    int absolute = (IOHIDEventGetEventFlags(event) & kIOHIDEventOptionIsAbsolute) != 0;
    if (absolute && (rx != 0.0 || ry != 0.0)) {
        int max_x = (g_disp_w > 1) ? (g_disp_w - 1) : 0;
        int max_y = (g_disp_h > 1) ? (g_disp_h - 1) : 0;
        g_cur_x = (int)llround(rx * (double)max_x);
        g_cur_y = (int)llround(ry * (double)max_y);
        if (g_cur_x < 0)
            g_cur_x = 0;
        if (g_cur_y < 0)
            g_cur_y = 0;
        if (g_cur_x > max_x)
            g_cur_x = max_x;
        if (g_cur_y > max_y)
            g_cur_y = max_y;
        g_last_hid_move_ms = g_last_abs_hid_ms = dock_now_ms();
    } else if (rx != 0.0 || ry != 0.0) {
        g_cur_x += (int)llround(rx);
        g_cur_y += (int)llround(ry);
        if (g_cur_x < 0)
            g_cur_x = 0;
        if (g_cur_y < 0)
            g_cur_y = 0;
        if (g_cur_x >= g_disp_w)
            g_cur_x = g_disp_w - 1;
        if (g_cur_y >= g_disp_h)
            g_cur_y = g_disp_h - 1;
        g_last_hid_move_ms = dock_now_ms();
    }

    uint32_t combined = dock_combine_buttons(sid, btn);
    int left_down = (combined & 1u) && !(g_prev_btn & 1u);
    int left_up = !(combined & 1u) && (g_prev_btn & 1u);
    int right_down = (combined & 2u) && !(g_prev_btn & 2u);
    g_prev_btn = combined;

    if (right_down || (left_down && (g_ctrl_left || g_ctrl_right))) {
        if (g_last_abs_hid_ms == 0 || (dock_now_ms() - g_last_abs_hid_ms > 2000)) {
            int qx = g_cur_x, qy = g_cur_y;
            if (dock_query_cursor(&qx, &qy) == 0) {
                g_cur_x = qx;
                g_cur_y = qy;
            }
        }
        dock_handle_right_click(g_cur_x, g_cur_y);
        return;
    }
    if (left_down) {
        if (g_last_abs_hid_ms == 0 || (dock_now_ms() - g_last_abs_hid_ms > 2000)) {
            int qx = g_cur_x, qy = g_cur_y;
            if (dock_query_cursor(&qx, &qy) == 0) {
                g_cur_x = qx;
                g_cur_y = qy;
            }
        }
        dock_handle_left_click(g_cur_x, g_cur_y);
        return;
    }
    if (left_up) {
        int need_render = 0;
        pthread_mutex_lock(&g_lock);
        if (g_press_idx != -1) {
            g_press_idx = -1;
            need_render = 1;
        }
        pthread_mutex_unlock(&g_lock);
        if (need_render)
            dock_render();
        return;
    }

    /* Hover tracking for Context Menu */
    if (g_ctx_open) {
        int need_ctx_render = 0;
        pthread_mutex_lock(&g_lock);
        if (g_ctx_open) {
            int nr = -1;
            if (g_cur_x >= g_ctx_x && g_cur_x < g_ctx_x + g_ctx_w && g_cur_y >= g_ctx_y &&
                g_cur_y < g_ctx_y + g_ctx_h) {
                double sc = hm_clamp_scale(g_backing_scale);
                HSUIPointPt pt = {hm_px_to_pt((double)(g_cur_x - g_ctx_x), sc),
                                  hm_px_to_pt((double)(g_cur_y - g_ctx_y), sc)};
                int hit = HSUIControlsHitTest(&g_ctx_layout, pt);
                if (hit >= 0 && hit < g_ctx_item_count && !g_ctx_items[hit].is_sep &&
                    g_ctx_items[hit].enabled) {
                    nr = hit;
                }
            }
            if (nr != g_ctx_hover_row) {
                g_ctx_hover_row = nr;
                need_ctx_render = 1;
            }
        }
        pthread_mutex_unlock(&g_lock);
        if (need_ctx_render)
            dock_render_ctx();
        return;
    }

    /* Hover tracking for /Applications & ~/Downloads Stack Popup */
    if (g_stack_open) {
        int need_stack_render = 0;
        pthread_mutex_lock(&g_lock);
        if (g_stack_open) {
            int ns = -1;
            if (g_cur_x >= g_stack_x && g_cur_x < g_stack_x + g_stack_w && g_cur_y >= g_stack_y &&
                g_cur_y < g_stack_y + g_stack_h) {
                double sc = hm_clamp_scale(g_backing_scale);
                int pad_x = hm_pt_to_px((double)STACK_PAD_X, sc);
                int pad_y = hm_pt_to_px((double)STACK_PAD_Y, sc);
                int hdr_h = hm_pt_to_px((double)STACK_HEADER_H, sc);
                int cell_w = hm_pt_to_px((double)STACK_CELL_W, sc);
                int cell_h = hm_pt_to_px((double)STACK_CELL_H, sc);
                int lx = g_cur_x - g_stack_x - pad_x;
                int ly = g_cur_y - (g_stack_y + hdr_h + pad_y);
                if (lx >= 0 && ly >= 0 && cell_w > 0 && cell_h > 0) {
                    int col = lx / cell_w;
                    int row = ly / cell_h;
                    int idx = row * STACK_COLS + col;
                    if (col >= 0 && col < STACK_COLS && idx >= 0 && idx < g_stack_app_count)
                        ns = idx;
                }
            }
            if (ns != g_stack_hover_idx) {
                g_stack_hover_idx = ns;
                need_stack_render = 1;
            }
        }
        pthread_mutex_unlock(&g_lock);
        if (need_stack_render)
            dock_render_stack();
        return;
    }

    /* Fast-path pointer motion outside Dock band when not hovering */
    int wake_loop = 0;
    int hover_now = 0;
    int ctx_open_now = 0;
    int stack_open_now = 0;
    int locked_now = 0;
    pthread_mutex_lock(&g_lock);
    if (g_screen_locked) {
        dock_hover_state_t hst = {
            .hover_active = g_hover_active,
            .hover_local_x = g_hover_local_x,
            .hover_idx = g_hover_idx,
            .press_idx = g_press_idx,
            .hover_render_pending = g_hover_render_pending,
            .hover_render_urgent = g_hover_render_urgent,
        };
        int cleared = 0;
        (void)dock_lock_guard_pointer(NULL, g_screen_locked, &hst, &cleared);
        g_hover_active = hst.hover_active;
        g_hover_local_x = hst.hover_local_x;
        g_hover_idx = hst.hover_idx;
        g_press_idx = hst.press_idx;
        g_hover_render_pending = hst.hover_render_pending;
        g_hover_render_urgent = hst.hover_render_urgent;
        pthread_mutex_unlock(&g_lock);
        dock_disarm_hover_watchdog();
        if (cleared)
            dock_signal_event(DOCK_DIRTY_RENDER);
        return;
    }
    int in_band = dock_in_band_locked(g_cur_x, g_cur_y);
    if (!g_hover_active && !in_band) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    if (in_band) {
        int new_lx = g_cur_x - g_dock_x;
        int old_hover = g_hover_idx;
        int old_lx = g_hover_local_x;
        int was_active = g_hover_active;
        g_hover_active = 1;
        g_hover_local_x = new_lx;
        dock_compute_layout_locked();
        g_hover_idx = dock_hit_tile_locked(g_cur_x, g_cur_y);
        if (!was_active || g_hover_idx != old_hover || abs(new_lx - old_lx) >= 2) {
            int was_pending = g_hover_render_pending;
            g_hover_render_pending = 1;
            if (!was_active || g_hover_idx != old_hover) {
                g_hover_render_urgent = 1;
            }
            if (!was_pending) {
                wake_loop = 1;
            }
        }
    } else if (g_hover_active) {
        int was_pending = g_hover_render_pending;
        g_hover_active = 0;
        g_hover_local_x = -1;
        g_hover_idx = -1;
        g_hover_render_pending = 1;
        g_hover_render_urgent = 1;
        if (!was_pending) {
            wake_loop = 1;
        }
    }
    hover_now = g_hover_active;
    ctx_open_now = g_ctx_open;
    stack_open_now = g_stack_open;
    locked_now = g_screen_locked;
    pthread_mutex_unlock(&g_lock);
    dock_sync_hover_watchdog(hover_now, ctx_open_now, stack_open_now, locked_now);
    if (wake_loop) {
        dock_signal_event(DOCK_DIRTY_HOVER);
    }
}
