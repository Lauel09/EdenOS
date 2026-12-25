/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

void *dock_ipc_thread(void *arg) {
    mach_port_t svc = *(mach_port_t *)arg;
    unsigned char buf[1024];
    while (!g_stop) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, sizeof(buf));
        kern_return_t kr =
            mach_msg(h, MACH_RCV_MSG, 0, sizeof(buf), svc, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS)
            break;
        if (g_stop)
            break;

        if (h->msgh_id == DOCK_MSG_SET_BADGE) {
            dock_msg_set_badge_req_t *req = (dock_msg_set_badge_req_t *)h;
            const char *key = req->bundle_id[0] ? req->bundle_id : req->app_name;
            pthread_mutex_lock(&g_lock);
            int slot = -1;
            for (int i = 0; i < 16; i++) {
                if (g_badges[i].used && strcasecmp(g_badges[i].key, key) == 0) {
                    slot = i;
                    break;
                }
                if (!g_badges[i].used && slot < 0)
                    slot = i;
            }
            if (slot >= 0 && key[0] != '\0') {
                g_badges[slot].used = 1;
                strncpy(g_badges[slot].key, key, sizeof(g_badges[slot].key) - 1);
                strncpy(g_badges[slot].badge, req->badge, DOCK_BADGE_MAX - 1);
            }
            pthread_mutex_unlock(&g_lock);

            ca_msg_win_list_rep_t wl;
            memset(&wl, 0, sizeof(wl));
            int wl_ok = (dock_sls_win_list(&wl) == 0);

            pthread_mutex_lock(&g_lock);
            if (wl_ok) {
                g_last_win_list = wl;
                g_has_last_win_list = 1;
                dock_rebuild_tiles_locked(&wl);
            } else {
                for (int i = 0; i < g_tile_count; i++) {
                    if (g_tiles[i].kind != DOCK_TILE_STACK_APPS &&
                        g_tiles[i].kind != DOCK_TILE_STACK_DOWNLOADS) {
                        const char *b = lookup_badge_locked(g_tiles[i].bundle_id, g_tiles[i].name);
                        strncpy(g_tiles[i].badge, b, DOCK_BADGE_MAX - 1);
                    }
                }
            }
            uint32_t tc = (uint32_t)g_tile_count;
            pthread_mutex_unlock(&g_lock);

            if (wl_ok) {
                dock_clear_retry(DOCK_DIRTY_WIN_LIST);
                dock_watch_running_tiles();
            } else {
                dock_schedule_retry(DOCK_DIRTY_WIN_LIST);
            }
            dock_signal_event(DOCK_DIRTY_RENDER | DOCK_DIRTY_IPC_BADGE);
            fprintf(stderr, "DOCK: NSDockTile badge key=%s badge='%s'\n", key, req->badge);

            dock_msg_set_badge_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = DOCK_MSG_SET_BADGE + 100;
            rep.status = 0;
            rep.tile_count = tc;
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == DOCK_MSG_QUERY) {
            ca_msg_win_list_rep_t wl;
            memset(&wl, 0, sizeof(wl));
            int wl_ok = (dock_sls_win_list(&wl) == 0);
            dock_msg_query_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = DOCK_MSG_QUERY + 100;
            pthread_mutex_lock(&g_lock);
            if (wl_ok) {
                g_last_win_list = wl;
                g_has_last_win_list = 1;
                dock_rebuild_tiles_locked(&wl);
            }
            rep.dock_x = g_dock_x;
            rep.dock_y = g_dock_y;
            rep.dock_w = g_dock_w;
            rep.dock_h = g_dock_h;
            uint32_t out_n = 0;
            for (int i = 0; i < g_tile_count && out_n < 16; i++) {
                if (g_tiles[i].kind == DOCK_TILE_STACK_APPS ||
                    g_tiles[i].kind == DOCK_TILE_STACK_DOWNLOADS)
                    continue;
                if (g_tiles[i].is_running)
                    rep.running_count++;
                if (g_tiles[i].is_minimized)
                    rep.minimized_count++;
                rep.tile_centers_x[out_n] = g_dock_x + g_tiles[i].local_x;
                strncpy(rep.tile_names[out_n], g_tiles[i].name, 31);
                strncpy(rep.tile_badges[out_n], g_tiles[i].badge, 15);
                out_n++;
            }
            rep.tile_count = out_n;
            pthread_mutex_unlock(&g_lock);
            if (wl_ok) {
                dock_clear_retry(DOCK_DIRTY_WIN_LIST);
                dock_watch_running_tiles();
                dock_signal_event(DOCK_DIRTY_RENDER);
            } else {
                dock_schedule_retry(DOCK_DIRTY_WIN_LIST);
            }
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        }
    }
    return NULL;
}
