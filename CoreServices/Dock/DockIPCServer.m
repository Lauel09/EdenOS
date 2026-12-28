/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

void *dock_ipc_thread(void *arg) {
    dock_ipc_thread_arg_t *tctx = (dock_ipc_thread_arg_t *)arg;
    if (!tctx || !tctx->dock)
        return NULL;
    dock_state_t *dock = tctx->dock;
    mach_port_t svc = tctx->svc;
    unsigned char buf[1024];

    while (!g_dock_stop) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, sizeof(buf));
        kern_return_t kr =
            mach_msg(h, MACH_RCV_MSG, 0, sizeof(buf), svc, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS)
            break;
        if (g_dock_stop)
            break;

        if (h->msgh_id == DOCK_MSG_SET_BADGE) {
            dock_msg_set_badge_req_t *req = (dock_msg_set_badge_req_t *)h;
            const char *key = req->bundle_id[0] ? req->bundle_id : req->app_name;
            pthread_mutex_lock(&dock->lock);
            int slot = -1;
            for (int i = 0; i < DOCK_MAX_BADGES; i++) {
                if (dock->badges[i].used && strcasecmp(dock->badges[i].key, key) == 0) {
                    slot = i;
                    break;
                }
                if (!dock->badges[i].used && slot < 0)
                    slot = i;
            }
            if (slot >= 0 && key[0] != '\0') {
                dock->badges[slot].used = 1;
                strncpy(dock->badges[slot].key, key, sizeof(dock->badges[slot].key) - 1);
                dock->badges[slot].key[sizeof(dock->badges[slot].key) - 1] = '\0';
                strncpy(dock->badges[slot].badge, req->badge, DOCK_BADGE_MAX - 1);
                dock->badges[slot].badge[DOCK_BADGE_MAX - 1] = '\0';
            }
            pthread_mutex_unlock(&dock->lock);

            ca_msg_win_list_rep_t wl;
            memset(&wl, 0, sizeof(wl));
            int wl_ok = (dock_sls_win_list(dock, &wl) == 0);

            pthread_mutex_lock(&dock->lock);
            if (wl_ok) {
                dock->last_win_list = wl;
                dock->has_last_win_list = 1;
                dock_rebuild_tiles_locked(dock, &wl);
            } else {
                for (int i = 0; i < dock->tile_count; i++) {
                    if (dock->tiles[i].type == DOCK_TILE_APP ||
                        dock->tiles[i].type == DOCK_TILE_RECENT_APP ||
                        dock->tiles[i].type == DOCK_TILE_MINIMIZED) {
                        const char *b = lookup_badge_locked(dock, dock->tiles[i].bundle_id,
                                                            dock->tiles[i].name);
                        strncpy(dock->tiles[i].badge, b, DOCK_BADGE_MAX - 1);
                        dock->tiles[i].badge[DOCK_BADGE_MAX - 1] = '\0';
                    }
                }
            }
            uint32_t tc = (uint32_t)dock->tile_count;
            pthread_mutex_unlock(&dock->lock);

            if (wl_ok) {
                dock_clear_retry(dock, DOCK_DIRTY_WIN_LIST);
                dock_watch_running_tiles(dock);
            } else {
                dock_schedule_retry(dock, DOCK_DIRTY_WIN_LIST);
            }
            dock_signal_event(dock, DOCK_DIRTY_RENDER | DOCK_DIRTY_IPC_BADGE);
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
            int wl_ok = (dock_sls_win_list(dock, &wl) == 0);
            dock_msg_query_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = DOCK_MSG_QUERY + 100;
            pthread_mutex_lock(&dock->lock);
            if (wl_ok) {
                dock->last_win_list = wl;
                dock->has_last_win_list = 1;
                dock_rebuild_tiles_locked(dock, &wl);
            }
            rep.dock_x = dock->metrics.dock_x;
            rep.dock_y = dock->metrics.dock_y;
            rep.dock_w = dock->metrics.dock_w;
            rep.dock_h = dock->metrics.dock_h;
            uint32_t out_n = 0;
            for (int i = 0; i < dock->tile_count && out_n < 16; i++) {
                if (dock->tiles[i].type == DOCK_TILE_FOLDER ||
                    dock->tiles[i].type == DOCK_TILE_TRASH)
                    continue;
                if (dock->tiles[i].is_running)
                    rep.running_count++;
                if (dock->tiles[i].is_minimized)
                    rep.minimized_count++;
                rep.tile_centers_x[out_n] = dock->metrics.dock_x + dock->tiles[i].local_x;
                strncpy(rep.tile_names[out_n], dock->tiles[i].name, 31);
                strncpy(rep.tile_badges[out_n], dock->tiles[i].badge, 15);
                out_n++;
            }
            rep.tile_count = out_n;
            pthread_mutex_unlock(&dock->lock);
            if (wl_ok) {
                dock_clear_retry(dock, DOCK_DIRTY_WIN_LIST);
                dock_watch_running_tiles(dock);
                dock_signal_event(dock, DOCK_DIRTY_RENDER);
            } else {
                dock_schedule_retry(dock, DOCK_DIRTY_WIN_LIST);
            }
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        }
    }
    return NULL;
}
