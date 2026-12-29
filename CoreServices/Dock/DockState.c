/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockState.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int dock_hex_val(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F')
        return 10 + (c - 'A');
    return -1;
}

bool dock_decode_file_url_path(const char *url_or_path, char *out_path, size_t out_sz) {
    if (!out_path || out_sz == 0)
        return false;
    out_path[0] = '\0';
    if (!url_or_path || !url_or_path[0])
        return false;

    const char *src = url_or_path;
    if (strncmp(src, "file://localhost", 16) == 0)
        src += 16;
    else if (strncmp(src, "file://", 7) == 0)
        src += 7;

    size_t pos = 0;
    size_t i = 0;
    for (; src[i] != '\0'; i++) {
        char ch = src[i];
        if (ch == '%' && src[i + 1] != '\0' && src[i + 2] != '\0') {
            int hi = dock_hex_val(src[i + 1]);
            int lo = dock_hex_val(src[i + 2]);
            if (hi >= 0 && lo >= 0) {
                ch = (char)((hi << 4) | lo);
                i += 2;
            }
        }
        if (pos + 1 >= out_sz) {
            /* Only allow trailing slashes beyond capacity; never silently truncate a path. */
            if (ch == '/') {
                size_t j = i + 1;
                while (src[j] == '/')
                    j++;
                if (src[j] == '\0')
                    break;
            }
            out_path[0] = '\0';
            return false;
        }
        out_path[pos++] = ch;
    }
    while (pos > 1 && out_path[pos - 1] == '/')
        pos--;
    out_path[pos] = '\0';
    return pos > 0;
}

static void dock_sanitize_field(char *dst, size_t dst_sz, const char *src) {
    if (!dst || dst_sz == 0)
        return;
    size_t pos = 0;
    if (src) {
        for (size_t i = 0; src[i] != '\0' && pos + 1 < dst_sz; i++) {
            unsigned char c = (unsigned char)src[i];
            if (c == '\t' || c == '\n' || c == '\r')
                dst[pos++] = ' ';
            else if (c >= 0x20)
                dst[pos++] = (char)c;
        }
    }
    dst[pos] = '\0';
}

bool dock_minimized_cache_save(const char *path, const dock_min_cache_entry_t *entries, int count) {
    if (!path || !path[0])
        return false;
    if (count < 0)
        count = 0;
    if (count > DOCK_MAX_MINIMIZED_CACHE)
        count = DOCK_MAX_MINIMIZED_CACHE;

    char tmp_path[512];
    int n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%d", path, (int)getpid());
    if (n <= 0 || (size_t)n >= sizeof(tmp_path))
        return false;

    FILE *f = fopen(tmp_path, "w");
    if (!f)
        return false;

    fprintf(f, "v1\n");
    for (int i = 0; i < count; i++) {
        if (entries[i].wid == 0)
            continue;
        char app[64], title[128], bid[64], apath[256];
        dock_sanitize_field(app, sizeof(app), entries[i].app_name);
        dock_sanitize_field(title, sizeof(title), entries[i].win_title);
        dock_sanitize_field(bid, sizeof(bid), entries[i].bundle_id);
        dock_sanitize_field(apath, sizeof(apath), entries[i].app_path);
        fprintf(f, "%u\t%d\t%s\t%s\t%s\t%s\n", entries[i].wid, (int)entries[i].pid, app, title, bid,
                apath);
    }
    int ok = (ferror(f) == 0);
    if (fclose(f) != 0)
        ok = 0;
    if (!ok) {
        (void)unlink(tmp_path);
        return false;
    }
    if (rename(tmp_path, path) != 0) {
        (void)unlink(tmp_path);
        return false;
    }
    return true;
}

static char *dock_next_tab(char *p) {
    if (!p)
        return NULL;
    char *t = strchr(p, '\t');
    if (t) {
        *t = '\0';
        return t + 1;
    }
    return NULL;
}

int dock_minimized_cache_load(const char *path, dock_min_cache_entry_t *out_entries,
                              int max_count) {
    if (!path || !path[0] || !out_entries || max_count <= 0)
        return 0;

    FILE *f = fopen(path, "r");
    if (!f)
        return 0;

    char line[640];
    if (!fgets(line, sizeof(line), f) || strncmp(line, "v1", 2) != 0) {
        fclose(f);
        return 0;
    }

    int count = 0;
    while (count < max_count && fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';
        if (len == 0)
            continue;

        char *p_wid = line;
        char *p_pid = dock_next_tab(p_wid);
        char *p_app = dock_next_tab(p_pid);
        char *p_title = dock_next_tab(p_app);
        char *p_bid = dock_next_tab(p_title);
        char *p_path = dock_next_tab(p_bid);
        if (!p_pid || !p_app || !p_title || !p_bid || !p_path)
            continue;

        unsigned long wid = strtoul(p_wid, NULL, 10);
        long pid = strtol(p_pid, NULL, 10);
        if (wid == 0)
            continue;

        dock_min_cache_entry_t *e = &out_entries[count++];
        memset(e, 0, sizeof(*e));
        e->wid = (uint32_t)wid;
        e->pid = (pid_t)pid;
        strncpy(e->app_name, p_app, sizeof(e->app_name) - 1);
        strncpy(e->win_title, p_title, sizeof(e->win_title) - 1);
        strncpy(e->bundle_id, p_bid, sizeof(e->bundle_id) - 1);
        strncpy(e->app_path, p_path, sizeof(e->app_path) - 1);
    }
    fclose(f);
    return count;
}

void dock_press_reset(dock_press_state_t *p) {
    if (!p)
        return;
    memset(p, 0, sizeof(*p));
    p->tile_idx = -1;
}

bool dock_press_matches_tile(const dock_press_state_t *p, const char *path, const char *name,
                             uint32_t wid) {
    if (!p || !p->active || p->cancelled)
        return false;
    if (p->tile_wid != 0)
        return (wid == p->tile_wid);
    if (wid != 0)
        return false;
    if (p->tile_path[0] != '\0')
        return (path && path[0] != '\0' && strcmp(p->tile_path, path) == 0);
    if (p->tile_name[0] != '\0')
        return (name && name[0] != '\0' && strcmp(p->tile_name, name) == 0);
    return false;
}

bool dock_press_begin(dock_press_state_t *p, int tile_idx, const char *path, const char *name,
                      uint32_t wid) {
    if (!p)
        return false;
    if (tile_idx < 0 || ((!path || !path[0]) && (!name || !name[0]) && wid == 0)) {
        dock_press_reset(p);
        return false;
    }
    memset(p, 0, sizeof(*p));
    p->active = 1;
    p->cancelled = 0;
    p->tile_idx = tile_idx;
    p->tile_wid = wid;
    if (path) {
        strncpy(p->tile_path, path, sizeof(p->tile_path) - 1);
        p->tile_path[sizeof(p->tile_path) - 1] = '\0';
    }
    if (name) {
        strncpy(p->tile_name, name, sizeof(p->tile_name) - 1);
        p->tile_name[sizeof(p->tile_name) - 1] = '\0';
    }
    return true;
}

bool dock_press_move(dock_press_state_t *p, int hover_tile_idx, const char *path, const char *name,
                     uint32_t wid) {
    if (!p || !p->active || p->cancelled)
        return false;
    int new_idx = -1;
    if (hover_tile_idx >= 0 && dock_press_matches_tile(p, path, name, wid))
        new_idx = hover_tile_idx;
    if (new_idx == p->tile_idx)
        return false;
    p->tile_idx = new_idx;
    return true;
}

int dock_press_release(dock_press_state_t *p, int release_tile_idx, const char *path,
                       const char *name, uint32_t wid) {
    if (!p)
        return -1;
    int launch_idx = -1;
    if (p->active && !p->cancelled && release_tile_idx >= 0 &&
        dock_press_matches_tile(p, path, name, wid)) {
        launch_idx = release_tile_idx;
    }
    dock_press_reset(p);
    return launch_idx;
}

int dock_press_visual_idx(const dock_press_state_t *p) {
    if (!p || !p->active || p->cancelled)
        return -1;
    return p->tile_idx;
}
