/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

static int dock_min_pidpath_cb(pid_t pid, char *buf, size_t buf_sz, void *ctx) {
    dock_state_t *dock = (dock_state_t *)ctx;
    if (!dock || !dock->proc_pidpath_fn || pid <= 0 || !buf || buf_sz == 0)
        return 0;
    return dock->proc_pidpath_fn((int)pid, buf, (uint32_t)buf_sz);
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

static bool dock_pid_bundle_path(dock_state_t *dock, pid_t pid, char *bundle, size_t cap) {
    if (!dock || pid <= 0 || !dock->proc_pidpath_fn || !bundle || cap == 0)
        return false;
    char exe[512];
    if (dock_min_pidpath_cb(pid, exe, sizeof(exe), dock) <= 0)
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
static bool dock_app_is_background(dock_state_t *dock, pid_t pid, const char *bundle_path) {
    int policy = dock_pid_current_policy(pid);
    if (policy >= 0)
        return policy != 0;
    char bundle[384];
    if ((!bundle_path || !bundle_path[0]) &&
        dock_pid_bundle_path(dock, pid, bundle, sizeof(bundle)))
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

int dock_sls_win_list(dock_state_t *dock, ca_msg_win_list_rep_t *out) {
    if (!dock || dock->carender == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_list_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = dock->carender;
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

int dock_sls_activate(dock_state_t *dock, uint32_t wid, const char *title) {
    if (!dock || dock->carender == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_activate_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = dock->carender;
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

    /* Known EdenOS app window title conventions (Atlas/Filer, System Settings, Terminal) */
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
    int is_terminal =
        (strcasestr(t->bundle_id, "terminal") != NULL || strcasestr(t->bundle_id, "alacritty") != NULL ||
         strcasecmp(t->name, "Terminal") == 0 || strcasecmp(t->name, "Alacritty") == 0);
    if (is_terminal) {
        if (strcasestr(title, "Terminal") != NULL || strcasestr(title, "Alacritty") != NULL ||
            strcasestr(title, "-zsh") != NULL || strcasestr(title, "-sh") != NULL ||
            strcasecmp(title, "zsh") == 0 || strcasecmp(title, "bash") == 0 ||
            strcasecmp(title, "sh") == 0 || strcasecmp(title, "fish") == 0 ||
            strcasecmp(title, "login") == 0 || strcasestr(title, "root@") != NULL ||
            strcasestr(title, "eden@") != NULL || strstr(title, ":~") != NULL ||
            dock_str_has_prefix_ci(title, "~/") || strcmp(title, "~") == 0)
            return 1;
    }
    return 0;
}

static void dock_tile_attach_window(dock_state_t *dock, dock_tile_t *t, const ca_win_info_t *wi,
                                    pid_t owner_pid) {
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
            t->pid = dock_find_pid_for_app_path(dock, t->app_path, t->exec_name);
        if (t->pid == 0)
            t->pid = dock_find_pid_for_app(dock, t->name, t->exec_name, NULL, 0);
    }
}

static void dock_min_cache_path(char *buf, size_t sz) {
    snprintf(buf, sz, "/tmp/dock-minimized-%u.tsv", (unsigned)getuid());
}

static const dock_min_cache_entry_t *dock_find_min_cache(const dock_state_t *dock, uint32_t wid) {
    if (!dock || wid == 0)
        return NULL;
    for (int i = 0; i < dock->min_cache_count; i++) {
        if (dock->min_cache[i].wid == wid)
            return &dock->min_cache[i];
    }
    return NULL;
}

void dock_rebuild_tiles_locked(dock_state_t *dock, const ca_msg_win_list_rep_t *wl) {
    if (!dock)
        return;
    dock_init_pinned_apps_locked(dock);
    dock->tile_count = 0;
    dock_app_policy_cache_clear();
    dock_owner_prune(wl);

    /* 1. Pinned apps (from com.apple.dock.plist or default Terminal-first list) */
    for (int i = 0; i < dock->pinned_count && dock->tile_count < DOCK_MAX_TILES - 4; i++) {
        if (access(dock->pinned_paths[i], F_OK) != 0)
            continue;
        dock_tile_t *t = &dock->tiles[dock->tile_count++];
        memset(t, 0, sizeof(*t));
        t->used = 1;
        t->type = DOCK_TILE_APP;
        t->section = DOCK_SECTION_APPS;
        t->is_pinned = 1;
        populate_tile_from_bundle(t, dock->pinned_paths[i]);
        dock_icon_entry_t *ic = dock_load_icon_locked(dock, t->app_path);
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
            if (dock_app_is_background(dock, opid, NULL))
                continue;

            int matched = 0;
            for (int j = 0; j < dock->tile_count; j++) {
                if (dock->tiles[j].type != DOCK_TILE_APP)
                    continue;
                int path_match = -1;
                if (opid > 0 && dock->tiles[j].app_path[0]) {
                    path_match = dock_pid_matches_app_path(dock, opid, dock->tiles[j].app_path,
                                                           dock->tiles[j].exec_name);
                    if (path_match == 0)
                        continue;
                }
                if (path_match == 1 || (opid > 0 && dock->tiles[j].pid == opid) ||
                    (oapp[0] && dock_title_matches_tile(oapp, &dock->tiles[j])) ||
                    (wi->title[0] && dock_title_matches_tile(wi->title, &dock->tiles[j]))) {
                    dock_tile_attach_window(dock, &dock->tiles[j], wi, opid);
                    matched = 1;
                    break;
                }
            }
            if (matched)
                continue;

            const char *eff_name = oapp[0] ? oapp : wi->title;
            if (!eff_name[0]) {
                for (int j = 0; j < dock->tile_count; j++) {
                    if (dock->tiles[j].type != DOCK_TILE_APP || !dock->tiles[j].is_pinned ||
                        dock->tiles[j].wid != 0)
                        continue;
                    pid_t rp = 0;
                    if (dock->tiles[j].app_path[0])
                        rp = dock_find_pid_for_app_path(dock, dock->tiles[j].app_path,
                                                        dock->tiles[j].exec_name);
                    if (rp <= 0)
                        rp = dock_find_pid_for_app(dock, dock->tiles[j].name,
                                                   dock->tiles[j].exec_name, NULL, 0);
                    if (rp > 0) {
                        dock_tile_attach_window(dock, &dock->tiles[j], wi, rp);
                        break;
                    }
                }
                continue;
            }

            char bpath[256] = "";
            pid_t wpid =
                opid > 0 ? opid : dock_find_pid_for_app(dock, eff_name, NULL, bpath, sizeof(bpath));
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
            if (dock_app_is_background(dock, wpid, bpath[0] ? bpath : NULL))
                continue;
            for (int j = 0; j < dock->tile_count; j++) {
                if (dock->tiles[j].type != DOCK_TILE_APP)
                    continue;
                if ((wpid > 0 && dock->tiles[j].pid == wpid) ||
                    (bpath[0] && dock->tiles[j].app_path[0] &&
                     strcmp(dock->tiles[j].app_path, bpath) == 0)) {
                    dock_tile_attach_window(dock, &dock->tiles[j], wi, wpid);
                    matched = 1;
                    break;
                }
            }
            if (!matched && dock->tile_count < DOCK_MAX_TILES - 2) {
                dock_tile_t *t = &dock->tiles[dock->tile_count++];
                memset(t, 0, sizeof(*t));
                t->used = 1;
                t->type = DOCK_TILE_APP;
                t->section = DOCK_SECTION_RECENTS;
                t->is_pinned = 0;
                t->pid = wpid;
                strncpy(t->name, eff_name, sizeof(t->name) - 1);
                dock_color_for_name(t->name, &t->cr, &t->cg, &t->cb);
                if (bpath[0]) {
                    populate_tile_from_bundle(t, bpath);
                    dock_icon_entry_t *ic = dock_load_icon_locked(dock, t->app_path);
                    t->icon_src = ic ? ic->source_kind : 0;
                }
                dock_tile_attach_window(dock, t, wi, wpid);
            }
        }

        /* Record recent non-pinned app ONLY when focused_wid activates a new app window
         * (never on routine tile refreshes), and persist when the recents list changes. */
        if (wl->focused_wid != 0 && wl->focused_wid != dock->last_focused_wid) {
            dock->last_focused_wid = wl->focused_wid;
            for (int j = 0; j < dock->tile_count; j++) {
                const dock_tile_t *ft = &dock->tiles[j];
                if (ft->type != DOCK_TILE_APP || ft->is_pinned || !ft->app_path[0])
                    continue;
                int owns_focus = (ft->wid == wl->focused_wid);
                for (int k = 0; !owns_focus && k < ft->wid_count; k++) {
                    if (ft->wids[k] == wl->focused_wid)
                        owns_focus = 1;
                }
                if (owns_focus) {
                    if (dock_recents_record(dock->recent_paths, &dock->recent_count,
                                            DOCK_MAX_RECENTS, ft->app_path)) {
                        dock_save_prefs_locked(dock);
                    }
                    break;
                }
            }
        }
    }

    /* 2b. Keep pinned apps that survived a SkyLightServer restart visible & quittable */
    dock_mark_surviving_pinned_tiles_locked(dock);

    /* 2c. Recent non-pinned applications (max 3 in DOCK_SECTION_RECENTS when show_recents=1) */
    if (dock->prefs.show_recents) {
        int rec_shown = 0;
        for (int r = 0;
             r < dock->recent_count && rec_shown < DOCK_MAX_RECENTS &&
             dock->tile_count < DOCK_MAX_TILES - 3;
             r++) {
            const char *rpath = dock->recent_paths[r];
            if (!rpath[0] || access(rpath, F_OK) != 0)
                continue;
            int already = 0;
            for (int j = 0; j < dock->tile_count; j++) {
                if (dock->tiles[j].app_path[0] && strcmp(dock->tiles[j].app_path, rpath) == 0) {
                    already = 1;
                    break;
                }
            }
            if (already)
                continue;
            dock_tile_t *rt = &dock->tiles[dock->tile_count++];
            memset(rt, 0, sizeof(*rt));
            rt->used = 1;
            rt->type = DOCK_TILE_RECENT_APP;
            rt->section = DOCK_SECTION_RECENTS;
            rt->is_pinned = 0;
            populate_tile_from_bundle(rt, rpath);
            dock_icon_entry_t *ic = dock_load_icon_locked(dock, rt->app_path);
            rt->icon_src = ic ? ic->source_kind : 0;
            rec_shown++;
        }
    }

    /* 3. Minimized window tiles (in DOCK_SECTION_OTHERS, reconciled with restart cache) */
    dock_min_cache_entry_t fresh_min[DOCK_MAX_MINIMIZED_CACHE];
    int fresh_min_count = 0;

    if (wl != NULL) {
        int base_app_count = dock->tile_count;
        for (uint32_t i = 0; i < wl->count && dock->tile_count < DOCK_MAX_TILES - 2; i++) {
            const ca_win_info_t *wi = &wl->wins[i];
            if (!wi->minimized)
                continue;
            const dock_min_cache_entry_t *cached = dock_find_min_cache(dock, wi->wid);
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
            if (cached) {
                if (opid <= 0 && cached->pid > 0)
                    opid = cached->pid;
                if (!oapp[0] && cached->app_name[0])
                    snprintf(oapp, sizeof(oapp), "%s", cached->app_name);
            }
            /* #151: never create minimized tiles for background-only panels. */
            if (dock_app_is_background(dock, opid, NULL))
                continue;
            dock_tile_t *t = &dock->tiles[dock->tile_count++];
            memset(t, 0, sizeof(*t));
            t->used = 1;
            t->type = DOCK_TILE_MINIMIZED;
            t->section = DOCK_SECTION_OTHERS;
            t->is_minimized = 1;
            t->is_running = 1;
            t->wid = wi->wid;
            t->pid = opid;
            t->cr = 104;
            t->cg = 118;
            t->cb = 138;
            if (wi->title[0]) {
                strncpy(t->win_title, wi->title, sizeof(t->win_title) - 1);
            } else if (cached && cached->win_title[0]) {
                strncpy(t->win_title, cached->win_title, sizeof(t->win_title) - 1);
            }
            if (oapp[0]) {
                strncpy(t->app_name, oapp, sizeof(t->app_name) - 1);
                t->app_name[sizeof(t->app_name) - 1] = '\0';
            }

            int owner_matched = 0;
            for (int j = 0; j < base_app_count; j++) {
                if (dock->tiles[j].type != DOCK_TILE_APP)
                    continue;
                int path_match = -1;
                if (opid > 0 && dock->tiles[j].app_path[0]) {
                    path_match = dock_pid_matches_app_path(dock, opid, dock->tiles[j].app_path,
                                                           dock->tiles[j].exec_name);
                    if (path_match == 0)
                        continue;
                }
                if (path_match == 1 || (opid > 0 && dock->tiles[j].pid == opid) ||
                    (oapp[0] && dock_title_matches_tile(oapp, &dock->tiles[j])) ||
                    (t->win_title[0] && dock_title_matches_tile(t->win_title, &dock->tiles[j]))) {
                    dock->tiles[j].is_running = 1;
                    if (dock->tiles[j].pid <= 0 && opid > 0)
                        dock->tiles[j].pid = opid;
                    if (t->pid <= 0)
                        t->pid = dock->tiles[j].pid;
                    if (dock->tiles[j].name[0]) {
                        strncpy(t->app_name, dock->tiles[j].name, sizeof(t->app_name) - 1);
                        t->app_name[sizeof(t->app_name) - 1] = '\0';
                    }
                    strncpy(t->exec_name, dock->tiles[j].exec_name, sizeof(t->exec_name) - 1);
                    strncpy(t->bundle_id, dock->tiles[j].bundle_id, sizeof(t->bundle_id) - 1);
                    strncpy(t->app_path, dock->tiles[j].app_path, sizeof(t->app_path) - 1);
                    t->icon_src = dock->tiles[j].icon_src;
                    t->cr = dock->tiles[j].cr;
                    t->cg = dock->tiles[j].cg;
                    t->cb = dock->tiles[j].cb;
                    owner_matched = 1;
                    break;
                }
            }
            if (!owner_matched) {
                char bpath[256] = "";
                char resolved_app[64] = "";
                if (cached && cached->app_path[0] && access(cached->app_path, F_OK) == 0)
                    snprintf(bpath, sizeof(bpath), "%s", cached->app_path);
                if (!bpath[0]) {
                    (void)dock_resolve_minimized_bundle_path(
                        t->pid, t->app_name, t->win_title, dock_min_pidpath_cb, dock_min_exists_cb,
                        dock, bpath, sizeof(bpath), resolved_app, sizeof(resolved_app));
                }
                if (resolved_app[0] && !t->app_name[0]) {
                    strncpy(t->app_name, resolved_app, sizeof(t->app_name) - 1);
                    t->app_name[sizeof(t->app_name) - 1] = '\0';
                }
                if (!bpath[0]) {
                    const char *lookup_name = t->app_name[0] ? t->app_name : t->win_title;
                    if (lookup_name[0]) {
                        pid_t wpid =
                            dock_find_pid_for_app(dock, lookup_name, NULL, bpath, sizeof(bpath));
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
                    dock_icon_entry_t *ic = dock_load_icon_locked(dock, t->app_path);
                    t->icon_src = ic ? ic->source_kind : 0;
                }
            }
            if (dock_app_is_background(dock, t->pid, t->app_path[0] ? t->app_path : NULL)) {
                dock->tile_count--;
                continue;
            }
            dock_format_minimized_label(t->win_title, t->app_name, t->name, sizeof(t->name));

            if (fresh_min_count < DOCK_MAX_MINIMIZED_CACHE) {
                dock_min_cache_entry_t *me = &fresh_min[fresh_min_count++];
                memset(me, 0, sizeof(*me));
                me->wid = t->wid;
                me->pid = t->pid;
                snprintf(me->app_name, sizeof(me->app_name), "%s", t->app_name);
                snprintf(me->win_title, sizeof(me->win_title), "%s", t->win_title);
                snprintf(me->bundle_id, sizeof(me->bundle_id), "%s", t->bundle_id);
                snprintf(me->app_path, sizeof(me->app_path), "%s", t->app_path);
            }
        }

        /* Persist minimized metadata cache whenever the minimized list changes. */
        int cache_changed = (fresh_min_count != dock->min_cache_count);
        if (!cache_changed && fresh_min_count > 0) {
            cache_changed = (memcmp(fresh_min, dock->min_cache,
                                    (size_t)fresh_min_count * sizeof(fresh_min[0])) != 0);
        }
        if (cache_changed) {
            dock->min_cache_count = fresh_min_count;
            if (fresh_min_count > 0) {
                memcpy(dock->min_cache, fresh_min, (size_t)fresh_min_count * sizeof(fresh_min[0]));
            }
            char cpath[256];
            dock_min_cache_path(cpath, sizeof(cpath));
            (void)dock_minimized_cache_save(cpath, dock->min_cache, dock->min_cache_count);
        }
    } else if (dock->min_cache_count > 0) {
        /* Startup before SkyLight win_list succeeds: restore cached minimized tiles
         * so restarting Dock never loses minimized items. */
        for (int i = 0; i < dock->min_cache_count && dock->tile_count < DOCK_MAX_TILES - 2; i++) {
            const dock_min_cache_entry_t *me = &dock->min_cache[i];
            if (me->wid == 0)
                continue;
            dock_tile_t *t = &dock->tiles[dock->tile_count++];
            memset(t, 0, sizeof(*t));
            t->used = 1;
            t->type = DOCK_TILE_MINIMIZED;
            t->section = DOCK_SECTION_OTHERS;
            t->is_minimized = 1;
            t->is_running = 1;
            t->wid = me->wid;
            t->pid = me->pid;
            snprintf(t->app_name, sizeof(t->app_name), "%s", me->app_name);
            snprintf(t->win_title, sizeof(t->win_title), "%s", me->win_title);
            snprintf(t->bundle_id, sizeof(t->bundle_id), "%s", me->bundle_id);
            snprintf(t->app_path, sizeof(t->app_path), "%s", me->app_path);
            if (t->app_path[0] && access(t->app_path, F_OK) == 0) {
                dock_icon_entry_t *ic = dock_load_icon_locked(dock, t->app_path);
                t->icon_src = ic ? ic->source_kind : 0;
            }
            dock_format_minimized_label(t->win_title, t->app_name, t->name, sizeof(t->name));
        }
    }

    /* 4. Pinned folder tiles in DOCK_SECTION_OTHERS (unified DOCK_TILE_FOLDER, no special cases) */
    for (int i = 0; i < dock->pinned_folder_count && dock->tile_count < DOCK_MAX_TILES; i++) {
        dock_tile_t *ft = &dock->tiles[dock->tile_count++];
        memset(ft, 0, sizeof(*ft));
        ft->used = 1;
        ft->type = DOCK_TILE_FOLDER;
        ft->section = DOCK_SECTION_OTHERS;
        ft->is_pinned = 1;
        snprintf(ft->name, sizeof(ft->name), "%s", dock->pinned_folder_labels[i]);
        snprintf(ft->app_path, sizeof(ft->app_path), "%s", dock->pinned_folders[i]);
        dock_color_for_name(ft->name, &ft->cr, &ft->cg, &ft->cb);
    }

    /* 4b. Trash tile anchored at the far end of DOCK_SECTION_OTHERS */
    if (dock->tile_count < DOCK_MAX_TILES) {
        dock_tile_t *tr = &dock->tiles[dock->tile_count++];
        memset(tr, 0, sizeof(*tr));
        tr->used = 1;
        tr->type = DOCK_TILE_TRASH;
        tr->section = DOCK_SECTION_OTHERS;
        tr->is_pinned = 1;
        snprintf(tr->name, sizeof(tr->name), "Trash");
        snprintf(tr->app_path, sizeof(tr->app_path), "%s", dock->trash_dir);
        tr->icon_src = (dock->trash_item_count > 0) ? 1 : 0;
        dock_color_for_name(tr->name, &tr->cr, &tr->cg, &tr->cb);
    }

    /* 5. Smoothly finish each app's launch bounce once its window is running */
    if (dock_anim_has_active_bounce(&dock->anim)) {
        for (int i = 0; i < dock->tile_count; i++) {
            if (!dock->tiles[i].is_running)
                continue;
            if (dock_anim_bounce_offset_for(&dock->anim, dock->tiles[i].name,
                                            dock->tiles[i].app_path) < 0.0 ||
                dock_anim_has_active_bounce(&dock->anim)) {
                /* Stop only this app's bounce entry; other launching apps keep bouncing. */
                for (int bi = 0; bi < DOCK_ANIM_MAX_BOUNCES; bi++) {
                    const dock_bounce_entry_t *b = &dock->anim.bounces[bi];
                    if (!b->active || b->stopping)
                        continue;
                    if ((b->path[0] && strcmp(dock->tiles[i].app_path, b->path) == 0) ||
                        (b->name[0] && strcasecmp(dock->tiles[i].name, b->name) == 0)) {
                        dock_anim_stop_bounce_for(&dock->anim, dock->tiles[i].name,
                                                  dock->tiles[i].app_path, false);
                        fprintf(stderr, "DOCK: launch bounce completing app=%s (window appeared)\n",
                                dock->tiles[i].name);
                    }
                }
            }
        }
    }

    /* 6. Clamp/reset stale hover, press, and context-menu state when tile set changes */
    if (!dock->hover_active || dock->hover_idx >= dock->tile_count) {
        dock->hover_idx = -1;
        if (!dock->hover_active)
            dock->hover_local_axis = -1;
    }
    if (dock->press_state.active && !dock->press_state.cancelled) {
        int pidx = dock->press_state.tile_idx;
        int match_idx = -1;
        int visual = -1;
        for (int i = 0; i < dock->tile_count; i++) {
            const dock_tile_t *pt = &dock->tiles[i];
            uint32_t pwid = (pt->type == DOCK_TILE_MINIMIZED) ? pt->wid : 0u;
            if (!dock_press_matches_tile(&dock->press_state, pt->app_path, pt->name, pwid))
                continue;
            if (match_idx < 0)
                match_idx = i;
            if (i == pidx) {
                visual = i;
                break;
            }
        }
        if (match_idx < 0) {
            dock->press_state.cancelled = 1;
            dock->press_state.tile_idx = -1;
            dock->press_idx = -1;
        } else {
            if (visual < 0 && dock->hover_idx == match_idx)
                visual = match_idx;
            dock->press_state.tile_idx = visual;
            dock->press_idx = dock_press_visual_idx(&dock->press_state);
        }
    } else if (dock->press_idx >= dock->tile_count) {
        dock->press_idx = -1;
    }
    if (dock->ctx_open && (!dock->ctx_target.is_pinned || dock->ctx_target.is_minimized)) {
        int still_exists = 0;
        for (int i = 0; i < dock->tile_count; i++) {
            if (dock->tiles[i].wid == dock->ctx_target.wid && dock->ctx_target.wid != 0) {
                still_exists = 1;
                break;
            }
        }
        if (!still_exists) {
            dock->ctx_open = 0;
            dock->ctx_tile_idx = -1;
            dock->ctx_hover_row = -1;
            dock->ctx_needs_order_out = 1;
        }
    }

    /* 7. Apply NSDockTile badges, compute layout, and reconcile any active drag */
    for (int i = 0; i < dock->tile_count; i++) {
        if (dock->tiles[i].type == DOCK_TILE_APP || dock->tiles[i].type == DOCK_TILE_RECENT_APP ||
            dock->tiles[i].type == DOCK_TILE_MINIMIZED) {
            const char *b =
                lookup_badge_locked(dock, dock->tiles[i].bundle_id, dock->tiles[i].name);
            strncpy(dock->tiles[i].badge, b, DOCK_BADGE_MAX - 1);
            dock->tiles[i].badge[DOCK_BADGE_MAX - 1] = '\0';
        }
    }
    dock_compute_layout_locked(dock);
    if (dock->drag.mode == DOCK_DRAG_PENDING || dock->drag.mode == DOCK_DRAG_INTERNAL) {
        dock_drag_tile_ref_t refs[DOCK_MAX_TILES];
        int rn = dock_build_drag_tile_refs_locked(dock, refs, DOCK_MAX_TILES);
        (void)dock_drag_reconcile_tiles(&dock->drag, refs, rn);
    }
}

void dock_write_ready_file_snapshot(dock_state_t *dock) {
    if (!dock)
        return;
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

    pthread_mutex_lock(&dock->lock);
    int app_tile_count = 0;
    int apps_folder_idx = -1;
    int dl_folder_idx = -1;
    int trash_idx = -1;
    for (int i = 0; i < dock->tile_count; i++) {
        if (dock->tiles[i].type == DOCK_TILE_TRASH) {
            trash_idx = i;
        } else if (dock->tiles[i].type == DOCK_TILE_FOLDER) {
            if (strcasecmp(dock->tiles[i].name, "Applications") == 0)
                apps_folder_idx = i;
            else if (strcasecmp(dock->tiles[i].name, "Downloads") == 0)
                dl_folder_idx = i;
        } else {
            app_tile_count++;
        }
    }
    READY_APPEND(
        "ready=1 pid=%d x=%d y=%d w=%d h=%d disp_w=%d disp_h=%d scale=%.1f tiles=%d dark=%d "
        "hover=%d bounce=%d ctx=%d stack=%d drag=%d trash_items=%d orient=%s tilesize=%.0f "
        "mag=%d autohide=%d reveal=%.2f recents=%d\n",
        (int)getpid(), dock->metrics.dock_x, dock->metrics.dock_y, dock->metrics.dock_w,
        dock->metrics.dock_h, dock->disp_w, dock->disp_h, dock->backing_scale, app_tile_count,
        dock->dark_mode, dock->hover_idx, dock_anim_has_active_bounce(&dock->anim) ? 1 : 0,
        dock->ctx_open, dock->stack_open, (int)dock->drag.mode, dock->trash_item_count,
        dock_prefs_orient_to_str(dock->prefs.orientation), dock->prefs.tile_size_pt,
        dock->prefs.magnification, dock->prefs.autohide, dock->autohide.reveal_current,
        dock->recent_count);
    double sc = hm_clamp_scale(dock->backing_scale);
    int tile_cy = dock->metrics.dock_y + dock->metrics.pill_y_local + dock->metrics.pill_h_px / 2 -
                  hm_pt_to_px(2.0, sc);
    int ti = 0;
    for (int i = 0; i < dock->tile_count; i++) {
        if (dock->tiles[i].type == DOCK_TILE_FOLDER || dock->tiles[i].type == DOCK_TILE_TRASH)
            continue;
        READY_APPEND("tile[%d]=%s cx=%d cy=%d running=%d min=%d badge=%s pinned=%d scale=%.2f "
                     "icon_src=%d pid=%d wid=%u wids=%d\n",
                     ti++, dock->tiles[i].name, dock->metrics.dock_x + dock->tiles[i].local_x,
                     tile_cy, dock->tiles[i].is_running, dock->tiles[i].is_minimized,
                     dock->tiles[i].badge, dock->tiles[i].is_pinned, dock->tiles[i].scale,
                     dock->tiles[i].icon_src, (int)dock->tiles[i].pid, dock->tiles[i].wid,
                     dock->tiles[i].wid_count);
    }
    if (apps_folder_idx >= 0) {
        int apps_open = (dock->stack_open && strcasecmp(dock->stack_title, "Applications") == 0);
        READY_APPEND(
            "stack=Applications cx=%d cy=%d open=%d items=%d popup_x=%d popup_y=%d popup_w=%d "
            "popup_h=%d\n",
            dock->metrics.dock_x + dock->tiles[apps_folder_idx].local_x, tile_cy, apps_open,
            apps_open ? dock->stack_item_count : 0, dock->stack_x, dock->stack_y, dock->stack_w,
            dock->stack_h);
        if (apps_open) {
            for (int si = 0; si < dock->stack_item_count; si++) {
                const char *hid = dock_harmony_icon_id(dock->stack_items[si].name,
                                                       dock->stack_items[si].bundle_id);
                READY_APPEND("stack_item[%d]=%s bundle_id=%s icon_src=%d harmony=%s\n", si,
                             dock->stack_items[si].name,
                             dock->stack_items[si].bundle_id[0] ? dock->stack_items[si].bundle_id
                                                                : "-",
                             dock->stack_items[si].icon_src, hid ? hid : "-");
            }
        }
    }
    if (dl_folder_idx >= 0) {
        int dl_open = (dock->stack_open && strcasecmp(dock->stack_title, "Downloads") == 0);
        READY_APPEND("stack_downloads=Downloads cx=%d cy=%d open=%d items=%d popup_x=%d popup_y=%d "
                     "popup_w=%d popup_h=%d\n",
                     dock->metrics.dock_x + dock->tiles[dl_folder_idx].local_x, tile_cy, dl_open,
                     dl_open ? dock->stack_item_count : 0, dock->stack_x, dock->stack_y,
                     dock->stack_w, dock->stack_h);
    }
    if (trash_idx >= 0) {
        READY_APPEND("trash=Trash cx=%d cy=%d items=%d\n",
                     dock->metrics.dock_x + dock->tiles[trash_idx].local_x, tile_cy,
                     dock->trash_item_count);
    }
    if (dock->hover_idx >= 0 && dock->hover_idx < dock->tile_count) {
        READY_APPEND("tooltip visible=1 text=%s scale=%.2f\n", dock->tiles[dock->hover_idx].name,
                     dock->tiles[dock->hover_idx].scale);
    }
    if (dock->ctx_open) {
        READY_APPEND("ctx_menu open=1 tile=%s x=%d y=%d w=%d h=%d items=%d\n",
                     dock->ctx_target.name, dock->ctx_x, dock->ctx_y, dock->ctx_w, dock->ctx_h,
                     dock->ctx_item_count);
        for (int i = 0; i < dock->ctx_item_count; i++) {
            if (!dock->ctx_items[i].is_sep) {
                READY_APPEND("ctx_item[%d]=%s action=%d cx=%d cy=%d\n", i, dock->ctx_items[i].label,
                             dock->ctx_items[i].action, dock->ctx_x + dock->ctx_w / 2,
                             dock->ctx_y + (dock->ctx_items[i].y0 + dock->ctx_items[i].y1) / 2);
            }
        }
    }
    pthread_mutex_unlock(&dock->lock);
#undef READY_APPEND

    if (strcmp(buf, s_last_ready) == 0)
        return;
    memcpy(s_last_ready, buf, pos + 1);

    char tmp[64];
    snprintf(tmp, sizeof(tmp), "/tmp/dock.ready.%d", (int)getpid());
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    (void)fwrite(buf, 1, pos, f);
    fclose(f);
    (void)rename(tmp, "/tmp/dock.ready");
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
