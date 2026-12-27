/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

static int dock_min_pidpath_cb(pid_t pid, char *buf, size_t buf_sz, void *ctx) {
    (void)ctx;
    if (!g_proc_pidpath_fn || pid <= 0 || !buf || buf_sz == 0)
        return 0;
    return g_proc_pidpath_fn((int)pid, buf, (uint32_t)buf_sz);
}

static bool dock_min_exists_cb(const char *path, void *ctx) {
    (void)ctx;
    return (path && path[0] && access(path, F_OK) == 0);
}

#define DOCK_INFO_CACHE_MAX 32
typedef struct {
    int used;
    char bundle[256];
    time_t mtime;
    off_t size;
    int background;
} dock_info_cache_t;
static pthread_mutex_t g_info_cache_lock = PTHREAD_MUTEX_INITIALIZER;
static dock_info_cache_t g_info_cache[DOCK_INFO_CACHE_MAX];
static unsigned g_info_cache_next;

static CFDictionaryRef dock_load_info_plist(const char *plist_path) {
    int fd = open(plist_path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return NULL;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
        st.st_size > 1024 * 1024) {
        close(fd);
        return NULL;
    }
    size_t sz = (size_t)st.st_size;
    uint8_t *buf = (uint8_t *)malloc(sz);
    if (!buf) {
        close(fd);
        return NULL;
    }
    size_t got = 0;
    while (got < sz) {
        ssize_t n = read(fd, buf + got, sz - got);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        got += (size_t)n;
    }
    close(fd);
    if (got != sz) {
        free(buf);
        return NULL;
    }
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, buf, (CFIndex)sz);
    free(buf);
    if (!data)
        return NULL;
    CFPropertyListRef plist = CFPropertyListCreateWithData(kCFAllocatorDefault, data,
                                                           kCFPropertyListImmutable, NULL, NULL);
    CFRelease(data);
    if (!plist)
        return NULL;
    if (CFGetTypeID(plist) != CFDictionaryGetTypeID()) {
        CFRelease(plist);
        return NULL;
    }
    return (CFDictionaryRef)plist;
}

static bool dock_plist_bool_value(CFDictionaryRef dict, CFStringRef key) {
    if (!dict || !key)
        return false;
    CFTypeRef value = CFDictionaryGetValue(dict, key);
    if (!value)
        return false;
    if (CFGetTypeID(value) == CFBooleanGetTypeID())
        return CFBooleanGetValue((CFBooleanRef)value) ? true : false;
    if (CFGetTypeID(value) == CFNumberGetTypeID()) {
        int iv = 0;
        if (CFNumberGetValue((CFNumberRef)value, kCFNumberIntType, &iv))
            return iv != 0;
        return false;
    }
    if (CFGetTypeID(value) == CFStringGetTypeID()) {
        CFStringRef s = (CFStringRef)value;
        return CFStringCompare(s, CFSTR("true"), kCFCompareCaseInsensitive) == kCFCompareEqualTo ||
               CFStringCompare(s, CFSTR("yes"), kCFCompareCaseInsensitive) == kCFCompareEqualTo ||
               CFStringCompare(s, CFSTR("1"), 0) == kCFCompareEqualTo;
    }
    return false;
}

static bool dock_bundle_plist_is_background(const char *bundle_path) {
    if (!bundle_path || !bundle_path[0])
        return false;
    char plist_path[384];
    snprintf(plist_path, sizeof(plist_path), "%s/Contents/Info.plist", bundle_path);
    struct stat st;
    if (stat(plist_path, &st) != 0 || !S_ISREG(st.st_mode))
        return false;

    pthread_mutex_lock(&g_info_cache_lock);
    int slot = -1, free_slot = -1;
    for (int i = 0; i < DOCK_INFO_CACHE_MAX; i++) {
        if (g_info_cache[i].used && strcmp(g_info_cache[i].bundle, bundle_path) == 0) {
            slot = i;
            break;
        }
        if (!g_info_cache[i].used && free_slot < 0)
            free_slot = i;
    }
    if (slot >= 0 && g_info_cache[slot].mtime == st.st_mtime &&
        g_info_cache[slot].size == st.st_size) {
        bool cached = g_info_cache[slot].background != 0;
        pthread_mutex_unlock(&g_info_cache_lock);
        return cached;
    }
    pthread_mutex_unlock(&g_info_cache_lock);

    bool background = false;
    CFDictionaryRef dict = dock_load_info_plist(plist_path);
    if (dict) {
        background = dock_plist_bool_value(dict, CFSTR("LSUIElement")) ||
                     dock_plist_bool_value(dict, CFSTR("LSBackgroundOnly"));
        CFRelease(dict);
    }

    pthread_mutex_lock(&g_info_cache_lock);
    if (slot < 0) {
        slot = (free_slot >= 0) ? free_slot : (int)(g_info_cache_next++ % DOCK_INFO_CACHE_MAX);
    }
    memset(&g_info_cache[slot], 0, sizeof(g_info_cache[slot]));
    g_info_cache[slot].used = 1;
    strncpy(g_info_cache[slot].bundle, bundle_path, sizeof(g_info_cache[slot].bundle) - 1);
    g_info_cache[slot].mtime = st.st_mtime;
    g_info_cache[slot].size = st.st_size;
    g_info_cache[slot].background = background ? 1 : 0;
    pthread_mutex_unlock(&g_info_cache_lock);
    return background;
}

static bool dock_pid_bundle_path(pid_t pid, char *bundle, size_t cap) {
    if (pid <= 0 || !g_proc_pidpath_fn || !bundle || cap == 0)
        return false;
    char exe[512];
    if (dock_min_pidpath_cb(pid, exe, sizeof(exe), NULL) <= 0)
        return false;
    const char *marker = strstr(exe, "/Contents/MacOS/");
    if (!marker)
        return false;
    size_t blen = (size_t)(marker - exe);
    if (blen == 0 || blen >= cap)
        return false;
    memcpy(bundle, exe, blen);
    bundle[blen] = '\0';
    return true;
}

#define DOCK_POLICY_CACHE_MAX 32
typedef struct {
    pid_t pid;
    int policy; /* -1 unknown, 0 regular, 1 accessory, 2 prohibited */
} dock_policy_cache_t;
static dock_policy_cache_t g_policy_cache[DOCK_POLICY_CACHE_MAX];
static int g_policy_cache_count;

static void dock_app_policy_cache_clear(void) {
    g_policy_cache_count = 0;
}

static int dock_pid_current_policy(pid_t pid) {
    if (pid <= 0)
        return -1;
    for (int i = 0; i < g_policy_cache_count; i++) {
        if (g_policy_cache[i].pid == pid)
            return g_policy_cache[i].policy;
    }
    int policy = -1;
    if (SLSGetApplicationActivationPolicy(SLSMainConnectionID(), pid, &policy) !=
            kSLSErrorSuccess ||
        policy < 0 || policy > 2)
        policy = -1;
    if (g_policy_cache_count < DOCK_POLICY_CACHE_MAX) {
        g_policy_cache[g_policy_cache_count].pid = pid;
        g_policy_cache[g_policy_cache_count].policy = policy;
        g_policy_cache_count++;
    }
    return policy;
}

/* Follow the app's current activation policy when one has been reported by
 * AppKit, otherwise fall back to the bundle's real Info.plist. */
static bool dock_app_is_background(pid_t pid, const char *bundle_path) {
    int policy = dock_pid_current_policy(pid);
    if (policy >= 0)
        return policy != 0;
    char bundle[384];
    if ((!bundle_path || !bundle_path[0]) && dock_pid_bundle_path(pid, bundle, sizeof(bundle)))
        bundle_path = bundle;
    if (bundle_path && bundle_path[0])
        return dock_bundle_plist_is_background(bundle_path);
    return false;
}

/* Window-ID -> (PID, app_name) owner cache populated from CA_MSG_WM_QUERY.
 * AppKit client-side-decorated windows omit SLSSetWindowTitle so wi->title is empty;
 * tracking focused_wid -> (active_pid, active_app) groups them accurately under their app. */
#define DOCK_WID_OWNER_MAX 64
typedef struct dock_wid_owner {
    uint32_t wid;
    pid_t pid;
    char app_name[CA_TITLE_MAX];
} dock_wid_owner_t;

static pthread_mutex_t g_owner_lock = PTHREAD_MUTEX_INITIALIZER;
static dock_wid_owner_t g_wid_owners[DOCK_WID_OWNER_MAX];

void dock_owner_record(uint32_t wid, pid_t pid, const char *app_name) {
    if (wid == 0 || (pid <= 0 && (!app_name || !app_name[0])))
        return;
    pthread_mutex_lock(&g_owner_lock);
    int slot = -1;
    for (int i = 0; i < DOCK_WID_OWNER_MAX; i++) {
        if (g_wid_owners[i].wid == wid) {
            slot = i;
            break;
        }
        if (g_wid_owners[i].wid == 0 && slot < 0)
            slot = i;
    }
    if (slot < 0)
        slot = DOCK_WID_OWNER_MAX - 1;
    g_wid_owners[slot].wid = wid;
    if (pid > 0)
        g_wid_owners[slot].pid = pid;
    if (app_name && app_name[0]) {
        strncpy(g_wid_owners[slot].app_name, app_name, sizeof(g_wid_owners[slot].app_name) - 1);
        g_wid_owners[slot].app_name[sizeof(g_wid_owners[slot].app_name) - 1] = '\0';
    }
    pthread_mutex_unlock(&g_owner_lock);
}

int dock_owner_lookup(uint32_t wid, pid_t *out_pid, char *out_app, size_t out_sz) {
    if (out_pid)
        *out_pid = 0;
    if (out_app && out_sz > 0)
        out_app[0] = '\0';
    if (wid == 0)
        return 0;
    int found = 0;
    pthread_mutex_lock(&g_owner_lock);
    for (int i = 0; i < DOCK_WID_OWNER_MAX; i++) {
        if (g_wid_owners[i].wid == wid) {
            if (out_pid)
                *out_pid = g_wid_owners[i].pid;
            if (out_app && out_sz > 0) {
                strncpy(out_app, g_wid_owners[i].app_name, out_sz - 1);
                out_app[out_sz - 1] = '\0';
            }
            found = 1;
            break;
        }
    }
    pthread_mutex_unlock(&g_owner_lock);
    return found;
}

void dock_owner_prune(const ca_msg_win_list_rep_t *wl) {
    if (!wl)
        return;
    pthread_mutex_lock(&g_owner_lock);
    for (int i = 0; i < DOCK_WID_OWNER_MAX; i++) {
        if (g_wid_owners[i].wid == 0)
            continue;
        int alive = 0;
        for (uint32_t j = 0; j < wl->count; j++) {
            if (wl->wins[j].wid == g_wid_owners[i].wid) {
                alive = 1;
                break;
            }
        }
        if (!alive)
            memset(&g_wid_owners[i], 0, sizeof(g_wid_owners[i]));
    }
    pthread_mutex_unlock(&g_owner_lock);
}

int dock_sls_win_list(ca_msg_win_list_rep_t *out) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_list_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_LIST;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2500, MACH_PORT_NULL) == KERN_SUCCESS) {
        struct {
            ca_msg_win_list_rep_t rep;
            mach_msg_trailer_t trailer;
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     2500, MACH_PORT_NULL) == KERN_SUCCESS &&
            rbuf.rep.header.msgh_id == CA_MSG_WIN_LIST + 100 && rbuf.rep.status == 0) {
            *out = rbuf.rep;
            rc = 0;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    if (rc == 0) {
        for (uint32_t i = 0; i < out->count; i++) {
            const ca_win_info_t *wi = &out->wins[i];
            if (wi->owner_pid > 0 || wi->app_name[0] != '\0') {
                dock_owner_record(wi->wid, (pid_t)wi->owner_pid, wi->app_name);
            }
        }
    }
    return rc;
}

int dock_sls_activate(uint32_t wid, const char *title) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_activate_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_ACTIVATE;
    req.wid = wid;
    req.unminimize = 1;
    if (title)
        strncpy(req.title, title, CA_TITLE_MAX - 1);
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_activate_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     2500, MACH_PORT_NULL) == KERN_SUCCESS)
            rc = rbuf.rep.status;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

/* ---- Process PID / Bundle Resolution via sysctl(KERN_PROC_ALL) ---- */

int dock_window_is_aux_or_hidden(const ca_win_info_t *wi) {
    if (!wi || wi->wid == 0)
        return 1;
    if (!wi->onscreen)
        return 1;
    if (wi->w < 32 || wi->h < 32)
        return 1;
    /* Allow client-side-decorated AppKit windows (titled=0, title="") if full-sized or owned */
    if (!wi->titled && !wi->title[0]) {
        if (wi->w < 160 || wi->h < 100) {
            if (wi->owner_pid <= 0 && !wi->app_name[0] &&
                !dock_owner_lookup(wi->wid, NULL, NULL, 0))
                return 1;
        }
    }
    return 0;
}

int dock_title_matches_tile(const char *title, const dock_tile_t *t) {
    if (!title || !title[0] || !t)
        return 0;
    if (t->name[0] &&
        (strncasecmp(title, t->name, strlen(t->name)) == 0 || strcasestr(title, t->name) != NULL))
        return 1;
    if (t->exec_name[0] && strcasestr(title, t->exec_name) != NULL)
        return 1;
    if (t->win_title[0] && strcasecmp(title, t->win_title) == 0)
        return 1;

    /* Known EdenOS app window title conventions (Atlas/Filer, System Settings, Alacritty) */
    int is_atlas = (strcasestr(t->bundle_id, "finder") != NULL ||
                    strcasecmp(t->name, "Atlas") == 0 || strcasecmp(t->name, "Filer") == 0);
    if (is_atlas) {
        if (strcasestr(title, "Atlas") != NULL || strcasestr(title, "Filer") != NULL ||
            strcasestr(title, "Finder") != NULL || strcasecmp(title, "Info") == 0 ||
            dock_str_has_suffix_ci(title, " Info"))
            return 1;
    }
    int is_settings = (strcasestr(t->bundle_id, "systempreferences") != NULL ||
                       strcasestr(t->name, "Settings") != NULL);
    if (is_settings) {
        if (strcasestr(title, "System Settings") != NULL ||
            strcasestr(title, "SystemSettings") != NULL ||
            strcasestr(title, "System Preferences") != NULL ||
            strcasestr(title, "Change Password") != NULL)
            return 1;
    }
    int is_alacritty =
        (strcasestr(t->bundle_id, "alacritty") != NULL || strcasecmp(t->name, "Alacritty") == 0 ||
         strcasecmp(t->name, "Terminal") == 0);
    if (is_alacritty) {
        if (strcasestr(title, "Alacritty") != NULL || strcasestr(title, "Terminal") != NULL ||
            strcasecmp(title, "zsh") == 0 || strcasecmp(title, "bash") == 0 ||
            strcasecmp(title, "sh") == 0 || strcasecmp(title, "fish") == 0 ||
            strcasecmp(title, "login") == 0 || strcasestr(title, "root@") != NULL ||
            strcasestr(title, "eden@") != NULL || strstr(title, ":~") != NULL ||
            dock_str_has_prefix_ci(title, "~/") || strcmp(title, "~") == 0)
            return 1;
    }
    return 0;
}

static void dock_tile_attach_window(dock_tile_t *t, const ca_win_info_t *wi, pid_t owner_pid) {
    if (!t || !wi || wi->wid == 0)
        return;
    t->is_running = 1;
    int seen = 0;
    for (int k = 0; k < t->wid_count; k++) {
        if (t->wids[k] == wi->wid) {
            seen = 1;
            break;
        }
    }
    if (!seen && t->wid_count < DOCK_MAX_TILE_WIDS)
        t->wids[t->wid_count++] = wi->wid;
    if (t->wid == 0 || wi->focused || (wi->titled && wi->title[0] && !t->win_title[0])) {
        t->wid = wi->wid;
        if (wi->title[0]) {
            strncpy(t->win_title, wi->title, sizeof(t->win_title) - 1);
            t->win_title[sizeof(t->win_title) - 1] = '\0';
        }
    }
    if (owner_pid > 0)
        t->pid = owner_pid;
    else if (t->pid == 0) {
        if (t->app_path[0])
            t->pid = dock_find_pid_for_app_path(t->app_path, t->exec_name);
        if (t->pid == 0)
            t->pid = dock_find_pid_for_app(t->name, t->exec_name, NULL, 0);
    }
}

void dock_rebuild_tiles_locked(const ca_msg_win_list_rep_t *wl) {
    dock_init_pinned_apps_locked();
    g_tile_count = 0;
    dock_app_policy_cache_clear();
    dock_owner_prune(wl);

    /* 1. Pinned apps (from com.apple.dock.plist or default Alacritty-first list) */
    for (int i = 0; i < g_pinned_count && g_tile_count < DOCK_MAX_TILES - 4; i++) {
        if (access(g_pinned_paths[i], F_OK) != 0)
            continue;
        dock_tile_t *t = &g_tiles[g_tile_count++];
        memset(t, 0, sizeof(*t));
        t->used = 1;
        t->kind = DOCK_TILE_PINNED;
        t->is_pinned = 1;
        populate_tile_from_bundle(t, g_pinned_paths[i]);
        dock_icon_entry_t *ic = dock_load_icon_locked(t->app_path);
        t->icon_src = ic ? ic->source_kind : 0;
    }

    /* 2. Match running windows from SkyLightServer -> group by app under pinned or transient tile */
    if (wl != NULL) {
        for (uint32_t i = 0; i < wl->count; i++) {
            const ca_win_info_t *wi = &wl->wins[i];
            if (wi->minimized || dock_window_is_aux_or_hidden(wi))
                continue;
            pid_t opid = (wi->owner_pid > 0) ? (pid_t)wi->owner_pid : 0;
            char oapp[CA_TITLE_MAX] = "";
            if (wi->app_name[0]) {
                strncpy(oapp, wi->app_name, sizeof(oapp) - 1);
                oapp[sizeof(oapp) - 1] = '\0';
            }
            if (opid <= 0 || !oapp[0]) {
                pid_t cpid = 0;
                char capp[CA_TITLE_MAX] = "";
                if (dock_owner_lookup(wi->wid, &cpid, capp, sizeof(capp))) {
                    if (opid <= 0 && cpid > 0)
                        opid = cpid;
                    if (!oapp[0] && capp[0]) {
                        strncpy(oapp, capp, sizeof(oapp) - 1);
                        oapp[sizeof(oapp) - 1] = '\0';
                    }
                }
            }

            /* #151: accessory/background apps (e.g. Beacon) get no Dock tile. */
            if (dock_app_is_background(opid, NULL))
                continue;

            int matched = 0;
            for (int j = 0; j < g_tile_count; j++) {
                if (g_tiles[j].kind != DOCK_TILE_PINNED && g_tiles[j].kind != DOCK_TILE_TRANSIENT)
                    continue;
                int path_match = -1;
                if (opid > 0 && g_tiles[j].app_path[0]) {
                    path_match =
                        dock_pid_matches_app_path(opid, g_tiles[j].app_path, g_tiles[j].exec_name);
                    if (path_match == 0)
                        continue;
                }
                if (path_match == 1 || (opid > 0 && g_tiles[j].pid == opid) ||
                    (oapp[0] && dock_title_matches_tile(oapp, &g_tiles[j])) ||
                    (wi->title[0] && dock_title_matches_tile(wi->title, &g_tiles[j]))) {
                    dock_tile_attach_window(&g_tiles[j], wi, opid);
                    matched = 1;
                    break;
                }
            }
            if (matched)
                continue;

            const char *eff_name = oapp[0] ? oapp : wi->title;
            /* Never spawn a generic blank "App" tile for untitled helper/backing windows */
            if (!eff_name[0]) {
                for (int j = 0; j < g_tile_count; j++) {
                    if (g_tiles[j].kind != DOCK_TILE_PINNED || g_tiles[j].wid != 0)
                        continue;
                    pid_t rp = 0;
                    if (g_tiles[j].app_path[0])
                        rp = dock_find_pid_for_app_path(g_tiles[j].app_path, g_tiles[j].exec_name);
                    if (rp <= 0)
                        rp = dock_find_pid_for_app(g_tiles[j].name, g_tiles[j].exec_name, NULL, 0);
                    if (rp > 0) {
                        dock_tile_attach_window(&g_tiles[j], wi, rp);
                        break;
                    }
                }
                continue;
            }

            /* Resolve PID/bundle before creating a transient tile so multi-window apps group cleanly */
            char bpath[256] = "";
            pid_t wpid =
                opid > 0 ? opid : dock_find_pid_for_app(eff_name, NULL, bpath, sizeof(bpath));
            if (!bpath[0]) {
                static const char *const app_dirs[] = {
                    "/Applications", "/System/Applications", "/System/Library/CoreServices",
                    "/Applications/Utilities", "/usr/local/share"};
                for (size_t di = 0; di < sizeof(app_dirs) / sizeof(app_dirs[0]); di++) {
                    char cand[256];
                    snprintf(cand, sizeof(cand), "%s/%s.app", app_dirs[di], eff_name);
                    if (access(cand, F_OK) == 0) {
                        strncpy(bpath, cand, sizeof(bpath) - 1);
                        break;
                    }
                }
            }
            /* #151: also filter by resolved PID or bundle path when SkyLight
             * did not report owner_pid (e.g. panel launched from a shell). */
            if (dock_app_is_background(wpid, bpath[0] ? bpath : NULL))
                continue;
            for (int j = 0; j < g_tile_count; j++) {
                if (g_tiles[j].kind != DOCK_TILE_PINNED && g_tiles[j].kind != DOCK_TILE_TRANSIENT)
                    continue;
                if ((wpid > 0 && g_tiles[j].pid == wpid) ||
                    (bpath[0] && g_tiles[j].app_path[0] &&
                     strcmp(g_tiles[j].app_path, bpath) == 0)) {
                    dock_tile_attach_window(&g_tiles[j], wi, wpid);
                    matched = 1;
                    break;
                }
            }
            if (!matched && g_tile_count < DOCK_MAX_TILES - 2) {
                dock_tile_t *t = &g_tiles[g_tile_count++];
                memset(t, 0, sizeof(*t));
                t->used = 1;
                t->kind = DOCK_TILE_TRANSIENT;
                t->is_pinned = 0;
                t->pid = wpid;
                strncpy(t->name, eff_name, sizeof(t->name) - 1);
                dock_color_for_name(t->name, &t->cr, &t->cg, &t->cb);
                if (bpath[0]) {
                    populate_tile_from_bundle(t, bpath);
                    dock_icon_entry_t *ic = dock_load_icon_locked(t->app_path);
                    t->icon_src = ic ? ic->source_kind : 0;
                }
                dock_tile_attach_window(t, wi, wpid);
            }
        }
    }

    /* 2b. Keep pinned apps that survived a SkyLightServer restart visible & quittable */
    dock_mark_surviving_pinned_tiles_locked();

    /* 3. Minimized window tiles (right of divider) */
    if (wl != NULL) {
        int base_app_count = g_tile_count;
        for (uint32_t i = 0; i < wl->count && g_tile_count < DOCK_MAX_TILES - 2; i++) {
            const ca_win_info_t *wi = &wl->wins[i];
            if (!wi->minimized)
                continue;
            pid_t opid = (wi->owner_pid > 0) ? (pid_t)wi->owner_pid : 0;
            char oapp[CA_TITLE_MAX] = "";
            if (wi->app_name[0]) {
                strncpy(oapp, wi->app_name, sizeof(oapp) - 1);
                oapp[sizeof(oapp) - 1] = '\0';
            }
            if (opid <= 0 || !oapp[0]) {
                pid_t cpid = 0;
                char capp[CA_TITLE_MAX] = "";
                if (dock_owner_lookup(wi->wid, &cpid, capp, sizeof(capp))) {
                    if (opid <= 0 && cpid > 0)
                        opid = cpid;
                    if (!oapp[0] && capp[0]) {
                        strncpy(oapp, capp, sizeof(oapp) - 1);
                        oapp[sizeof(oapp) - 1] = '\0';
                    }
                }
            }
            /* #151: never create minimized tiles for background-only panels. */
            if (dock_app_is_background(opid, NULL))
                continue;
            dock_tile_t *t = &g_tiles[g_tile_count++];
            memset(t, 0, sizeof(*t));
            t->used = 1;
            t->kind = DOCK_TILE_MINIMIZED;
            t->is_minimized = 1;
            t->is_running = 1;
            t->wid = wi->wid;
            t->pid = opid;
            t->cr = 104;
            t->cg = 118;
            t->cb = 138;
            if (wi->title[0]) {
                strncpy(t->win_title, wi->title, sizeof(t->win_title) - 1);
            }
            if (oapp[0]) {
                strncpy(t->app_name, oapp, sizeof(t->app_name) - 1);
                t->app_name[sizeof(t->app_name) - 1] = '\0';
            }

            int owner_matched = 0;
            for (int j = 0; j < base_app_count; j++) {
                if (g_tiles[j].kind != DOCK_TILE_PINNED && g_tiles[j].kind != DOCK_TILE_TRANSIENT)
                    continue;
                int path_match = -1;
                if (opid > 0 && g_tiles[j].app_path[0]) {
                    path_match =
                        dock_pid_matches_app_path(opid, g_tiles[j].app_path, g_tiles[j].exec_name);
                    if (path_match == 0)
                        continue;
                }
                if (path_match == 1 || (opid > 0 && g_tiles[j].pid == opid) ||
                    (oapp[0] && dock_title_matches_tile(oapp, &g_tiles[j])) ||
                    (wi->title[0] && dock_title_matches_tile(wi->title, &g_tiles[j]))) {
                    /* Keep the app's own tile marked running even when its only
                     * window is minimized (the minimized tile itself draws no dot). */
                    g_tiles[j].is_running = 1;
                    if (g_tiles[j].pid <= 0 && opid > 0)
                        g_tiles[j].pid = opid;
                    if (t->pid <= 0)
                        t->pid = g_tiles[j].pid;
                    if (g_tiles[j].name[0]) {
                        strncpy(t->app_name, g_tiles[j].name, sizeof(t->app_name) - 1);
                        t->app_name[sizeof(t->app_name) - 1] = '\0';
                    }
                    strncpy(t->exec_name, g_tiles[j].exec_name, sizeof(t->exec_name) - 1);
                    strncpy(t->bundle_id, g_tiles[j].bundle_id, sizeof(t->bundle_id) - 1);
                    strncpy(t->app_path, g_tiles[j].app_path, sizeof(t->app_path) - 1);
                    t->icon_src = g_tiles[j].icon_src;
                    t->cr = g_tiles[j].cr;
                    t->cg = g_tiles[j].cg;
                    t->cb = g_tiles[j].cb;
                    owner_matched = 1;
                    break;
                }
            }
            if (!owner_matched) {
                char bpath[256] = "";
                char resolved_app[64] = "";
                (void)dock_resolve_minimized_bundle_path(
                    t->pid, t->app_name, wi->title, dock_min_pidpath_cb, dock_min_exists_cb, NULL,
                    bpath, sizeof(bpath), resolved_app, sizeof(resolved_app));
                if (resolved_app[0] && !t->app_name[0]) {
                    strncpy(t->app_name, resolved_app, sizeof(t->app_name) - 1);
                    t->app_name[sizeof(t->app_name) - 1] = '\0';
                }
                if (!bpath[0]) {
                    const char *lookup_name = t->app_name[0] ? t->app_name : wi->title;
                    if (lookup_name[0]) {
                        pid_t wpid = dock_find_pid_for_app(lookup_name, NULL, bpath, sizeof(bpath));
                        if (t->pid <= 0 && wpid > 0)
                            t->pid = wpid;
                    }
                }
                if (bpath[0]) {
                    populate_tile_from_bundle(t, bpath);
                    if (t->name[0]) {
                        strncpy(t->app_name, t->name, sizeof(t->app_name) - 1);
                        t->app_name[sizeof(t->app_name) - 1] = '\0';
                    }
                    dock_icon_entry_t *ic = dock_load_icon_locked(t->app_path);
                    t->icon_src = ic ? ic->source_kind : 0;
                }
            }
            if (dock_app_is_background(t->pid, t->app_path[0] ? t->app_path : NULL)) {
                g_tile_count--;
                continue;
            }
            dock_format_minimized_label(wi->title, t->app_name, t->name, sizeof(t->name));
        }
    }

    /* 4. /Applications & ~/Downloads Stack tiles on the right side of the Dock */
    if (g_tile_count < DOCK_MAX_TILES - 1) {
        dock_tile_t *st = &g_tiles[g_tile_count++];
        memset(st, 0, sizeof(*st));
        st->used = 1;
        st->kind = DOCK_TILE_STACK_APPS;
        st->is_pinned = 1;
        strncpy(st->name, "Applications", sizeof(st->name) - 1);
        strncpy(st->app_path, "/Applications", sizeof(st->app_path) - 1);
        st->cr = 52;
        st->cg = 148;
        st->cb = 242;
    }
    if (g_tile_count < DOCK_MAX_TILES) {
        const char *home = getenv("HOME");
        if (!home || !home[0])
            home = "/var/root";
        dock_tile_t *dl = &g_tiles[g_tile_count++];
        memset(dl, 0, sizeof(*dl));
        dl->used = 1;
        dl->kind = DOCK_TILE_STACK_DOWNLOADS;
        dl->is_pinned = 1;
        strncpy(dl->name, "Downloads", sizeof(dl->name) - 1);
        snprintf(dl->app_path, sizeof(dl->app_path), "%s/Downloads", home);
        dl->cr = 62;
        dl->cg = 166;
        dl->cb = 244;
    }

    /* 5. Stop launch bounce cleanly once the launched app is running */
    if (g_bounce_active) {
        for (int i = 0; i < g_tile_count; i++) {
            if (g_tiles[i].is_running &&
                ((g_bounce_path[0] && strcmp(g_tiles[i].app_path, g_bounce_path) == 0) ||
                 (g_bounce_name[0] && strcasecmp(g_tiles[i].name, g_bounce_name) == 0))) {
                g_bounce_active = 0;
                g_bounce_offset_y = 0;
                fprintf(stderr, "DOCK: launch bounce complete app=%s (window appeared)\n",
                        g_tiles[i].name);
                break;
            }
        }
    }

    /* 6. Clamp/reset stale hover, press, and context-menu state when tile set changes */
    if (!g_hover_active || g_hover_idx >= g_tile_count) {
        g_hover_idx = -1;
        if (!g_hover_active)
            g_hover_local_x = -1;
    }
    if (g_press_idx >= g_tile_count)
        g_press_idx = -1;
    if (g_ctx_open &&
        (g_ctx_target.kind == DOCK_TILE_TRANSIENT || g_ctx_target.kind == DOCK_TILE_MINIMIZED)) {
        int still_exists = 0;
        for (int i = 0; i < g_tile_count; i++) {
            if (g_tiles[i].wid == g_ctx_target.wid && g_ctx_target.wid != 0) {
                still_exists = 1;
                break;
            }
        }
        if (!still_exists) {
            g_ctx_open = 0;
            g_ctx_tile_idx = -1;
            g_ctx_hover_row = -1;
            g_ctx_needs_order_out = 1;
        }
    }

    /* 7. Apply NSDockTile badges & compute layout */
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind != DOCK_TILE_STACK_APPS &&
            g_tiles[i].kind != DOCK_TILE_STACK_DOWNLOADS) {
            const char *b = lookup_badge_locked(g_tiles[i].bundle_id, g_tiles[i].name);
            strncpy(g_tiles[i].badge, b, DOCK_BADGE_MAX - 1);
        }
    }
    dock_compute_layout_locked();
}

void dock_write_ready_file_locked(void) {
    static char s_last_ready[8192] = "";
    char buf[8192];
    size_t pos = 0;
    size_t cap = sizeof(buf);
#define READY_APPEND(...)                                                                          \
    do {                                                                                           \
        if (pos < cap) {                                                                           \
            int _n = snprintf(buf + pos, cap - pos, __VA_ARGS__);                                  \
            if (_n > 0)                                                                            \
                pos += ((size_t)_n < (cap - pos)) ? (size_t)_n : (cap - pos - 1);                  \
        }                                                                                          \
    } while (0)

    int app_tile_count = 0;
    int stack_idx = -1;
    int downloads_idx = -1;
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind == DOCK_TILE_STACK_APPS)
            stack_idx = i;
        else if (g_tiles[i].kind == DOCK_TILE_STACK_DOWNLOADS)
            downloads_idx = i;
        else
            app_tile_count++;
    }
    READY_APPEND(
        "ready=1 pid=%d x=%d y=%d w=%d h=%d disp_w=%d disp_h=%d scale=%.1f tiles=%d dark=%d "
        "hover=%d bounce=%d ctx=%d stack=%d\n",
        (int)getpid(), g_dock_x, g_dock_y, g_dock_w, g_dock_h, g_disp_w, g_disp_h, g_backing_scale,
        app_tile_count, g_dark_mode, g_hover_idx, g_bounce_active, g_ctx_open, g_stack_open);
    double sc = hm_clamp_scale(g_backing_scale);
    int tile_cy = g_dock_y + g_pill_y_local + g_pill_h_px / 2 - hm_pt_to_px(2.0, sc);
    int ti = 0;
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind == DOCK_TILE_STACK_APPS || g_tiles[i].kind == DOCK_TILE_STACK_DOWNLOADS)
            continue;
        READY_APPEND("tile[%d]=%s cx=%d cy=%d running=%d min=%d badge=%s pinned=%d scale=%.2f "
                     "icon_src=%d pid=%d wid=%u wids=%d\n",
                     ti++, g_tiles[i].name, g_dock_x + g_tiles[i].local_x, tile_cy,
                     g_tiles[i].is_running, g_tiles[i].is_minimized, g_tiles[i].badge,
                     g_tiles[i].is_pinned, g_tiles[i].scale, g_tiles[i].icon_src,
                     (int)g_tiles[i].pid, g_tiles[i].wid, g_tiles[i].wid_count);
    }
    if (stack_idx >= 0) {
        int apps_open = (g_stack_open && g_stack_kind == DOCK_TILE_STACK_APPS) ? 1 : 0;
        READY_APPEND(
            "stack=Applications cx=%d cy=%d open=%d items=%d popup_x=%d popup_y=%d popup_w=%d "
            "popup_h=%d\n",
            g_dock_x + g_tiles[stack_idx].local_x, tile_cy, apps_open,
            apps_open ? g_stack_app_count : 0, g_stack_x, g_stack_y, g_stack_w, g_stack_h);
        if (apps_open) {
            for (int si = 0; si < g_stack_app_count; si++) {
                const char *hid =
                    dock_harmony_icon_id(g_stack_apps[si].name, g_stack_apps[si].bundle_id);
                READY_APPEND("stack_item[%d]=%s bundle_id=%s icon_src=%d harmony=%s\n", si,
                             g_stack_apps[si].name,
                             g_stack_apps[si].bundle_id[0] ? g_stack_apps[si].bundle_id : "-",
                             g_stack_apps[si].icon_src, hid ? hid : "-");
            }
        }
    }
    if (downloads_idx >= 0) {
        int dl_open = (g_stack_open && g_stack_kind == DOCK_TILE_STACK_DOWNLOADS) ? 1 : 0;
        READY_APPEND("stack_downloads=Downloads cx=%d cy=%d open=%d items=%d popup_x=%d popup_y=%d "
                     "popup_w=%d popup_h=%d\n",
                     g_dock_x + g_tiles[downloads_idx].local_x, tile_cy, dl_open,
                     dl_open ? g_stack_app_count : 0, g_stack_x, g_stack_y, g_stack_w, g_stack_h);
    }
    if (g_hover_idx >= 0 && g_hover_idx < g_tile_count) {
        READY_APPEND("tooltip visible=1 text=%s scale=%.2f\n", g_tiles[g_hover_idx].name,
                     g_tiles[g_hover_idx].scale);
    }
    if (g_ctx_open) {
        READY_APPEND("ctx_menu open=1 tile=%s x=%d y=%d w=%d h=%d items=%d\n", g_ctx_target.name,
                     g_ctx_x, g_ctx_y, g_ctx_w, g_ctx_h, g_ctx_item_count);
        for (int i = 0; i < g_ctx_item_count; i++) {
            if (!g_ctx_items[i].is_sep) {
                READY_APPEND("ctx_item[%d]=%s action=%d cx=%d cy=%d\n", i, g_ctx_items[i].label,
                             g_ctx_items[i].action, g_ctx_x + g_ctx_w / 2,
                             g_ctx_y + (g_ctx_items[i].y0 + g_ctx_items[i].y1) / 2);
            }
        }
    }
#undef READY_APPEND

    if (strcmp(buf, s_last_ready) == 0)
        return;
    memcpy(s_last_ready, buf, pos + 1);

    FILE *f = fopen("/tmp/dock.ready", "w");
    if (!f)
        return;
    (void)fwrite(buf, 1, pos, f);
    fclose(f);
}

uint32_t hash_win_list(const ca_msg_win_list_rep_t *wl) {
    uint32_t h = 2166136261u;
    h = (h ^ wl->count) * 16777619u;
    h = (h ^ wl->focused_wid) * 16777619u;
    for (uint32_t i = 0; i < wl->count; i++) {
        h = (h ^ wl->wins[i].wid) * 16777619u;
        h = (h ^ wl->wins[i].minimized) * 16777619u;
        h = (h ^ wl->wins[i].onscreen) * 16777619u;
        h = (h ^ (uint32_t)wl->wins[i].level) * 16777619u;
        h = (h ^ (uint32_t)wl->wins[i].owner_pid) * 16777619u;
        for (const char *p = wl->wins[i].title; *p; p++)
            h = (h ^ (unsigned char)*p) * 16777619u;
        for (const char *p = wl->wins[i].app_name; *p; p++)
            h = (h ^ (unsigned char)*p) * 16777619u;
    }
    return h;
}
