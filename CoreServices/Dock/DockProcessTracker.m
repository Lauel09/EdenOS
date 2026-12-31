/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

#define DOCK_REAP_RING_SZ 64
static volatile pid_t g_reap_ring[DOCK_REAP_RING_SZ];
static volatile sig_atomic_t g_reap_ring_wr = 0;
static volatile sig_atomic_t g_reap_ring_rd = 0;

void on_sigchld(int sig) {
    int saved_errno = errno;
    (void)sig;
    int status = 0;
    pid_t p;
    while ((p = waitpid(-1, &status, WNOHANG)) > 0) {
        sig_atomic_t next = (g_reap_ring_wr + 1) % DOCK_REAP_RING_SZ;
        if (next != g_reap_ring_rd) {
            g_reap_ring[g_reap_ring_wr] = p;
            g_reap_ring_wr = next;
        }
        g_dock_child_reap_seq++;
    }
    g_dock_child_exited = 1;
    dock_notify_sigchld_from_signal();
    errno = saved_errno;
}

int dock_reap_children(void) {
    int reaped = 0;
    int status = 0;
    g_dock_child_exited = 0;
    while (g_reap_ring_rd != g_reap_ring_wr) {
        pid_t p = g_reap_ring[g_reap_ring_rd];
        g_reap_ring_rd = (g_reap_ring_rd + 1) % DOCK_REAP_RING_SZ;
        if (p > 0) {
            dock_note_app_pid_exit(p);
            reaped++;
        }
    }
    pid_t p;
    while ((p = waitpid(-1, &status, WNOHANG)) > 0) {
        g_dock_child_reap_seq++;
        dock_note_app_pid_exit(p);
        reaped++;
    }
    return reaped;
}

pid_t dock_find_pid_for_app(dock_state_t *dock, const char *app_name, const char *exec_name,
                            char *out_bundle_path, size_t out_sz) {
    if (out_bundle_path && out_sz > 0)
        out_bundle_path[0] = '\0';
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t sz = 0;
    if (sysctl(mib, 3, NULL, &sz, NULL, 0) != 0 || sz == 0)
        return 0;
    sz += sz / 8 + sizeof(struct kinfo_proc) * 4;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
    if (!procs)
        return 0;
    if (sysctl(mib, 3, procs, &sz, NULL, 0) != 0) {
        free(procs);
        return 0;
    }
    int count = (int)(sz / sizeof(struct kinfo_proc));
    pid_t my_pid = getpid();
    pid_t found = 0;

    for (int i = 0; i < count; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        if (p <= 1 || p == my_pid || procs[i].kp_proc.p_stat == SZOMB)
            continue;
        const char *comm = procs[i].kp_proc.p_comm;
        char pbuf[PATH_MAX];
        pbuf[0] = '\0';
        int have_path = (dock && dock->proc_pidpath_fn &&
                         dock->proc_pidpath_fn((int)p, pbuf, sizeof(pbuf)) > 0);
        const char *exe_base = NULL;
        if (have_path) {
            const char *slash = strrchr(pbuf, '/');
            exe_base = slash ? (slash + 1) : pbuf;
        }
        const char *candidate = (exe_base && exe_base[0]) ? exe_base : comm;
        if (!candidate || !candidate[0])
            continue;

        int match = 0;
        if (exec_name && exec_name[0]) {
            if (strcasecmp(candidate, exec_name) == 0)
                match = 1;
        } else if (app_name && app_name[0]) {
            if (strcasecmp(candidate, app_name) == 0)
                match = 1;
        }
        if (match) {
            found = p;
            if (out_bundle_path && out_sz > 0 && have_path) {
                char *cm = strstr(pbuf, ".app/Contents/");
                if (cm) {
                    size_t blen = (size_t)(cm - pbuf) + 4;
                    if (blen < out_sz) {
                        memcpy(out_bundle_path, pbuf, blen);
                        out_bundle_path[blen] = '\0';
                    }
                }
            }
            break;
        }
    }
    free(procs);
    return found;
}

/* ---- Dock Pinned Apps Persistence (~/Library/Preferences/com.apple.dock.plist) ---- */

static void dock_prefs_path(char *buf, size_t sz) {
    const char *home = getenv("HOME");
    if (!home || !home[0])
        home = "/var/root";
    snprintf(buf, sz, "%s/Library/Preferences/com.apple.dock.plist", home);
}

void dock_save_prefs_locked(const dock_state_t *dock) {
    if (!dock)
        return;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    char ppath[512];
    dock_prefs_path(ppath, sizeof(ppath));

    const char *home = getenv("HOME");
    if (!home || !home[0])
        home = "/var/root";
    char dir1[512], dir2[512];
    snprintf(dir1, sizeof(dir1), "%s/Library", home);
    snprintf(dir2, sizeof(dir2), "%s/Library/Preferences", home);
    mkdir(dir1, 0755);
    mkdir(dir2, 0755);

    NSMutableArray *arr = [NSMutableArray arrayWithCapacity:(NSUInteger)dock->pinned_count];
    for (int i = 0; i < dock->pinned_count; i++) {
        NSString *path = [NSString stringWithUTF8String:dock->pinned_paths[i]];
        NSString *urlStr = [NSString stringWithFormat:@"file://%@", path];
        NSDictionary *fileData = [NSDictionary
            dictionaryWithObjectsAndKeys:urlStr, @"_CFURLString", [NSNumber numberWithInt:15],
                                         @"_CFURLStringType", nil];
        NSDictionary *tileData = [NSDictionary
            dictionaryWithObjectsAndKeys:fileData, @"file-data",
                                         [[path lastPathComponent] stringByDeletingPathExtension],
                                         @"file-label", nil];
        NSDictionary *entry = [NSDictionary
            dictionaryWithObjectsAndKeys:tileData, @"tile-data", @"file-tile", @"tile-type", nil];
        [arr addObject:entry];
    }

    NSMutableArray *others =
        [NSMutableArray arrayWithCapacity:(NSUInteger)dock->pinned_folder_count];
    for (int i = 0; i < dock->pinned_folder_count; i++) {
        NSString *path = [NSString stringWithUTF8String:dock->pinned_folders[i]];
        NSString *label = [NSString stringWithUTF8String:dock->pinned_folder_labels[i]];
        NSString *urlStr = [NSString stringWithFormat:@"file://%@/", path];
        NSDictionary *fileData = [NSDictionary
            dictionaryWithObjectsAndKeys:urlStr, @"_CFURLString", [NSNumber numberWithInt:15],
                                         @"_CFURLStringType", nil];
        NSDictionary *tileData = [NSDictionary
            dictionaryWithObjectsAndKeys:fileData, @"file-data", label, @"file-label", nil];
        NSDictionary *entry =
            [NSDictionary dictionaryWithObjectsAndKeys:tileData, @"tile-data", @"directory-tile",
                                                       @"tile-type", nil];
        [others addObject:entry];
    }

    NSMutableArray *recents = [NSMutableArray arrayWithCapacity:(NSUInteger)dock->recent_count];
    for (int i = 0; i < dock->recent_count; i++) {
        if (!dock->recent_paths[i][0])
            continue;
        NSString *path = [NSString stringWithUTF8String:dock->recent_paths[i]];
        NSString *urlStr = [NSString stringWithFormat:@"file://%@", path];
        NSDictionary *fileData = [NSDictionary
            dictionaryWithObjectsAndKeys:urlStr, @"_CFURLString", [NSNumber numberWithInt:15],
                                         @"_CFURLStringType", nil];
        NSDictionary *tileData = [NSDictionary
            dictionaryWithObjectsAndKeys:fileData, @"file-data",
                                         [[path lastPathComponent] stringByDeletingPathExtension],
                                         @"file-label", nil];
        NSDictionary *entry = [NSDictionary
            dictionaryWithObjectsAndKeys:tileData, @"tile-data", @"file-tile", @"tile-type", nil];
        [recents addObject:entry];
    }

    NSString *orientStr =
        [NSString stringWithUTF8String:dock_prefs_orient_to_str(dock->prefs.orientation)];
    NSString *nsPath = [NSString stringWithUTF8String:ppath];
    NSDictionary *existing = [NSDictionary dictionaryWithContentsOfFile:nsPath];
    NSMutableDictionary *plist = [existing isKindOfClass:[NSDictionary class]]
                                     ? [NSMutableDictionary dictionaryWithDictionary:existing]
                                     : [NSMutableDictionary dictionary];
    [plist setObject:arr forKey:@"persistent-apps"];
    [plist setObject:others forKey:@"persistent-others"];
    [plist setObject:recents forKey:@"recent-apps"];
    [plist setObject:orientStr forKey:@"orientation"];
    [plist setObject:[NSNumber numberWithBool:dock->prefs.magnification != 0]
              forKey:@"magnification"];
    [plist setObject:[NSNumber numberWithDouble:dock->prefs.tile_size_pt] forKey:@"tilesize"];
    [plist setObject:[NSNumber numberWithDouble:dock->prefs.large_size_pt] forKey:@"largesize"];
    [plist setObject:[NSNumber numberWithBool:dock->prefs.autohide != 0] forKey:@"autohide"];
    [plist setObject:[NSNumber numberWithBool:dock->prefs.show_recents != 0]
              forKey:@"show-recents"];
    BOOL ok = [plist writeToFile:nsPath atomically:YES];
    fprintf(stderr,
            "DOCK: saved com.apple.dock.plist path=%s pins=%d folders=%d recents=%d "
            "orient=%s size=%.0f large=%.0f mag=%d autohide=%d ok=%d\n",
            ppath, dock->pinned_count, dock->pinned_folder_count, dock->recent_count,
            dock_prefs_orient_to_str(dock->prefs.orientation), dock->prefs.tile_size_pt,
            dock->prefs.large_size_pt, dock->prefs.magnification, dock->prefs.autohide, (int)ok);
    [pool release];
}

static void dock_normalize_path(const char *in, char *out, size_t out_sz) {
    if (!out || out_sz == 0)
        return;
    out[0] = '\0';
    if (!in || !in[0])
        return;
    char resolved[PATH_MAX];
    const char *src = in;
    if (realpath(in, resolved) != NULL)
        src = resolved;
    strncpy(out, src, out_sz - 1);
    out[out_sz - 1] = '\0';
    size_t len = strlen(out);
    while (len > 1 && out[len - 1] == '/')
        out[--len] = '\0';
}

static int dock_resolve_app_exec_path(const char *app_path, const char *exec_name, char *out_norm,
                                      size_t out_sz) {
    if (!app_path || !app_path[0] || !out_norm || out_sz == 0)
        return 0;
    out_norm[0] = '\0';
    char raw_target[PATH_MAX];
    raw_target[0] = '\0';
    size_t alen = strlen(app_path);
    int is_bundle = (alen > 4 && strcasecmp(app_path + alen - 4, ".app") == 0);
    if (!is_bundle) {
        char macos_dir[PATH_MAX];
        snprintf(macos_dir, sizeof(macos_dir), "%s/Contents/MacOS", app_path);
        if (access(macos_dir, F_OK) == 0)
            is_bundle = 1;
    }
    if (is_bundle) {
        char exe_buf[256];
        exe_buf[0] = '\0';
        if (exec_name && exec_name[0]) {
            strncpy(exe_buf, exec_name, sizeof(exe_buf) - 1);
            exe_buf[sizeof(exe_buf) - 1] = '\0';
        } else {
            NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
            NSString *plistPath = [NSString stringWithFormat:@"%s/Contents/Info.plist", app_path];
            NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:plistPath];
            NSString *cfExe = [info objectForKey:@"CFBundleExecutable"];
            if ([cfExe isKindOfClass:[NSString class]] && [cfExe length] > 0) {
                const char *u = [cfExe UTF8String];
                if (u && u[0]) {
                    strncpy(exe_buf, u, sizeof(exe_buf) - 1);
                    exe_buf[sizeof(exe_buf) - 1] = '\0';
                }
            }
            [pool release];
            if (!exe_buf[0]) {
                const char *slash = strrchr(app_path, '/');
                const char *base = slash ? (slash + 1) : app_path;
                strncpy(exe_buf, base, sizeof(exe_buf) - 1);
                exe_buf[sizeof(exe_buf) - 1] = '\0';
                size_t blen = strlen(exe_buf);
                if (blen > 4 && strcasecmp(exe_buf + blen - 4, ".app") == 0)
                    exe_buf[blen - 4] = '\0';
            }
        }
        if (!exe_buf[0])
            return 0;
        snprintf(raw_target, sizeof(raw_target), "%s/Contents/MacOS/%s", app_path, exe_buf);
    } else {
        snprintf(raw_target, sizeof(raw_target), "%s", app_path);
    }
    dock_normalize_path(raw_target, out_norm, out_sz);
    return out_norm[0] != '\0';
}

/* Returns 1 if pid's executable path matches app_path, 0 if it definitely belongs
 * to a different executable, or -1 if either path cannot be resolved. */
int dock_pid_matches_app_path(dock_state_t *dock, pid_t pid, const char *app_path,
                              const char *exec_name) {
    if (!dock || pid <= 1 || !app_path || !app_path[0] || !dock->proc_pidpath_fn)
        return -1;
    char norm_target[PATH_MAX];
    if (!dock_resolve_app_exec_path(app_path, exec_name, norm_target, sizeof(norm_target)))
        return -1;
    char pbuf[PATH_MAX];
    if (dock->proc_pidpath_fn((int)pid, pbuf, sizeof(pbuf)) <= 0)
        return -1;
    char norm_proc[PATH_MAX];
    dock_normalize_path(pbuf, norm_proc, sizeof(norm_proc));
    if (!norm_proc[0])
        return -1;
    return (strcmp(norm_proc, norm_target) == 0) ? 1 : 0;
}

int dock_collect_pids_for_app_path(dock_state_t *dock, const char *app_path, const char *exec_name,
                                   int include_pre_restart, pid_t *out_pids, int max_pids) {
    if (!dock || !app_path || !app_path[0] || !dock->proc_pidpath_fn || !out_pids || max_pids <= 0)
        return 0;
    char norm_target[PATH_MAX];
    if (!dock_resolve_app_exec_path(app_path, exec_name, norm_target, sizeof(norm_target)))
        return 0;

    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t sz = 0;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) != 0 || sz == 0)
        return 0;
    sz += sz / 4;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
    if (!procs)
        return 0;
    if (sysctl(mib, 4, procs, &sz, NULL, 0) != 0) {
        free(procs);
        return 0;
    }
    size_t count = sz / sizeof(struct kinfo_proc);
    pid_t my_pid = getpid();
    /* Locate the current SkyLightServer's start time so callers that exclude
     * pre-restart apps (whose Mach 40202 connection is dead) do not route
     * reopenApplication to an instance that cannot show a window. */
    struct timeval sky_start = {0, 0};
    int has_sky_start = 0;
    if (!include_pre_restart) {
        for (size_t i = 0; i < count; i++) {
            if (procs[i].kp_proc.p_stat == SZOMB)
                continue;
            if (strcmp(procs[i].kp_proc.p_comm, "SkyLightServer") == 0) {
                struct timeval st = procs[i].kp_proc.p_starttime;
                if ((st.tv_sec > 0 || st.tv_usec > 0) &&
                    (!has_sky_start || st.tv_sec > sky_start.tv_sec ||
                     (st.tv_sec == sky_start.tv_sec && st.tv_usec > sky_start.tv_usec))) {
                    sky_start = st;
                    has_sky_start = 1;
                }
            }
        }
    }
    int found = 0;
    for (size_t i = 0; i < count && found < max_pids; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        if (p <= 1 || p == my_pid)
            continue;
        if (procs[i].kp_proc.p_stat == SZOMB)
            continue;
        if (has_sky_start) {
            struct timeval st = procs[i].kp_proc.p_starttime;
            if ((st.tv_sec > 0 || st.tv_usec > 0) &&
                (st.tv_sec < sky_start.tv_sec ||
                 (st.tv_sec == sky_start.tv_sec && st.tv_usec < sky_start.tv_usec))) {
                continue;
            }
        }
        char pbuf[PATH_MAX];
        if (dock->proc_pidpath_fn((int)p, pbuf, sizeof(pbuf)) <= 0)
            continue;
        char norm_proc[PATH_MAX];
        dock_normalize_path(pbuf, norm_proc, sizeof(norm_proc));
        if (norm_proc[0] && strcmp(norm_proc, norm_target) == 0) {
            out_pids[found++] = p;
        }
    }
    free(procs);
    return found;
}

pid_t dock_find_pid_for_app_path(dock_state_t *dock, const char *app_path, const char *exec_name) {
    pid_t found = 0;
    return dock_collect_pids_for_app_path(dock, app_path, exec_name, 0, &found, 1) > 0 ? found : 0;
}

/* Mark pinned tiles whose app process survived a SkyLightServer restart (and thus
 * currently has no window in wl->wins) as running so the process stays visible
 * (running dot) and quittable via the Dock context menu without ever killing it. */
void dock_mark_surviving_pinned_tiles_locked(dock_state_t *dock) {
    if (!dock || !dock->proc_pidpath_fn)
        return;
    int need_scan = 0;
    char norm_targets[DOCK_MAX_TILES][PATH_MAX];
    for (int i = 0; i < dock->tile_count; i++) {
        norm_targets[i][0] = '\0';
        if (dock->tiles[i].type != DOCK_TILE_APP || !dock->tiles[i].is_pinned ||
            dock->tiles[i].is_running || !dock->tiles[i].app_path[0])
            continue;
        if (dock_resolve_app_exec_path(dock->tiles[i].app_path, dock->tiles[i].exec_name,
                                       norm_targets[i], sizeof(norm_targets[i]))) {
            need_scan = 1;
        }
    }
    if (!need_scan)
        return;

    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t sz = 0;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) != 0 || sz == 0)
        return;
    sz += sz / 4;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
    if (!procs)
        return;
    if (sysctl(mib, 4, procs, &sz, NULL, 0) != 0) {
        free(procs);
        return;
    }
    size_t count = sz / sizeof(struct kinfo_proc);
    pid_t my_pid = getpid();
    for (size_t i = 0; i < count; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        if (p <= 1 || p == my_pid || procs[i].kp_proc.p_stat == SZOMB)
            continue;
        char pbuf[PATH_MAX];
        if (dock->proc_pidpath_fn((int)p, pbuf, sizeof(pbuf)) <= 0)
            continue;
        char norm_proc[PATH_MAX];
        dock_normalize_path(pbuf, norm_proc, sizeof(norm_proc));
        if (!norm_proc[0])
            continue;
        for (int j = 0; j < dock->tile_count; j++) {
            if (!norm_targets[j][0] || dock->tiles[j].is_running)
                continue;
            if (strcmp(norm_proc, norm_targets[j]) == 0) {
                dock->tiles[j].is_running = 1;
                if (dock->tiles[j].pid <= 1)
                    dock->tiles[j].pid = p;
                break;
            }
        }
    }
    free(procs);
}

void dock_add_pin_path_locked(dock_state_t *dock, const char *path) {
    if (!dock || !path || !path[0] || dock->pinned_count >= DOCK_MAX_PINNED)
        return;
    char norm[256];
    dock_normalize_path(path, norm, sizeof(norm));
    if (!norm[0])
        return;
    for (int i = 0; i < dock->pinned_count; i++) {
        if (strcmp(dock->pinned_paths[i], norm) == 0)
            return;
    }
    strncpy(dock->pinned_paths[dock->pinned_count], norm, sizeof(dock->pinned_paths[0]) - 1);
    dock->pinned_paths[dock->pinned_count][sizeof(dock->pinned_paths[0]) - 1] = '\0';
    dock->pinned_count++;
}

int dock_remove_pin_path_locked(dock_state_t *dock, const char *path) {
    if (!dock || !path || !path[0])
        return 0;
    char norm[256];
    dock_normalize_path(path, norm, sizeof(norm));
    int removed = 0;
    for (int i = 0; i < dock->pinned_count;) {
        if (strcmp(dock->pinned_paths[i], norm) == 0 || strcmp(dock->pinned_paths[i], path) == 0) {
            for (int j = i; j + 1 < dock->pinned_count; j++)
                memcpy(dock->pinned_paths[j], dock->pinned_paths[j + 1],
                       sizeof(dock->pinned_paths[0]));
            dock->pinned_count--;
            removed = 1;
        } else {
            i++;
        }
    }
    return removed;
}

int cmp_cstr(const void *a, const void *b) {
    return strcasecmp((const char *)a, (const char *)b);
}

int dock_str_has_prefix_ci(const char *s, const char *prefix) {
    if (!s || !prefix)
        return 0;
    size_t plen = strlen(prefix);
    return strncasecmp(s, prefix, plen) == 0;
}

int dock_str_has_suffix_ci(const char *s, const char *suffix) {
    if (!s || !suffix)
        return 0;
    size_t slen = strlen(s), suflen = strlen(suffix);
    if (slen < suflen)
        return 0;
    return strcasecmp(s + slen - suflen, suffix) == 0;
}

static int dock_show_test_harnesses_enabled(void) {
    const char *env = getenv("DOCK_SHOW_TEST_HARNESSES");
    return (env != NULL && strcmp(env, "1") == 0);
}

/* Returns 1 when an app bundle is an internal EdenOS test/gate harness that
 * should be hidden from default Dock auto-pinning and /Applications stack
 * enumeration unless DOCK_SHOW_TEST_HARNESSES=1 or explicitly pinned in plist. */
int dock_is_internal_test_harness(const char *name, const char *bundle_id) {
    if (dock_show_test_harnesses_enabled())
        return 0;

    char base[128];
    base[0] = '\0';
    if (name && name[0]) {
        strncpy(base, name, sizeof(base) - 1);
        base[sizeof(base) - 1] = '\0';
        size_t len = strlen(base);
        if (len > 4 && strcasecmp(base + len - 4, ".app") == 0)
            base[len - 4] = '\0';
    }

    if (base[0]) {
        static const char *const kExactHarnesses[] = {"HBStatusApp",
                                                      "HB-L5-StoryboardGate",
                                                      "HBPhase4Cocoa",
                                                      "WMAlpha",
                                                      "WMBeta",
                                                      "DockProbeApp",
                                                      NULL};
        for (int i = 0; kExactHarnesses[i] != NULL; i++) {
            if (strcasecmp(base, kExactHarnesses[i]) == 0)
                return 1;
        }
        if (dock_str_has_prefix_ci(base, "HB-") || dock_str_has_prefix_ci(base, "HBPhase") ||
            dock_str_has_prefix_ci(base, "HBStatus") || dock_str_has_prefix_ci(base, "EdenTest") ||
            dock_str_has_prefix_ci(base, "EdenProbe")) {
            return 1;
        }
        if (dock_str_has_suffix_ci(base, "Gate") || dock_str_has_suffix_ci(base, "Probe") ||
            dock_str_has_suffix_ci(base, "ProbeApp") || dock_str_has_suffix_ci(base, "Harness") ||
            dock_str_has_suffix_ci(base, "TestApp")) {
            return 1;
        }
    }

    if (bundle_id && bundle_id[0]) {
        if (strcasestr(bundle_id, "hbstatus") != NULL || strcasestr(bundle_id, "hbphase") != NULL ||
            strcasestr(bundle_id, "storyboardgate") != NULL ||
            strcasestr(bundle_id, "wmalpha") != NULL || strcasestr(bundle_id, "wmbeta") != NULL ||
            strcasestr(bundle_id, "dockprobe") != NULL || strcasestr(bundle_id, ".gate") != NULL ||
            strcasestr(bundle_id, ".probe") != NULL || strcasestr(bundle_id, ".harness") != NULL ||
            strcasestr(bundle_id, ".test.") != NULL || dock_str_has_suffix_ci(bundle_id, ".test")) {
            return 1;
        }
    }
    return 0;
}

int dock_app_bundle_is_test_harness(const char *app_path, const char *entry_name) {
    if (dock_show_test_harnesses_enabled())
        return 0;
    if (dock_is_internal_test_harness(entry_name, NULL))
        return 1;
    if (!app_path || !app_path[0])
        return 0;

    int is_harness = 0;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *nsPath = [NSString stringWithUTF8String:app_path];
    NSDictionary *info =
        nsPath ? [NSDictionary dictionaryWithContentsOfFile:
                                   [nsPath stringByAppendingPathComponent:@"Contents/Info.plist"]]
               : nil;
    NSString *bid = [info objectForKey:@"CFBundleIdentifier"];
    NSString *bname = [info objectForKey:@"CFBundleName"];
    const char *bid_c = [bid isKindOfClass:[NSString class]] ? [bid UTF8String] : NULL;
    const char *bname_c = [bname isKindOfClass:[NSString class]] ? [bname UTF8String] : entry_name;
    if (dock_is_internal_test_harness(bname_c, bid_c))
        is_harness = 1;
    [pool release];
    return is_harness;
}

static void dock_add_pinned_folder_locked(dock_state_t *dock, const char *path, const char *label) {
    if (!dock || !path || !path[0] || dock->pinned_folder_count >= DOCK_MAX_PINNED_OTHERS)
        return;
    for (int i = 0; i < dock->pinned_folder_count; i++) {
        if (strcmp(dock->pinned_folders[i], path) == 0)
            return;
    }
    int idx = dock->pinned_folder_count++;
    snprintf(dock->pinned_folders[idx], sizeof(dock->pinned_folders[0]), "%s", path);
    if (label && label[0]) {
        snprintf(dock->pinned_folder_labels[idx], sizeof(dock->pinned_folder_labels[0]), "%s",
                 label);
    } else {
        const char *slash = strrchr(path, '/');
        snprintf(dock->pinned_folder_labels[idx], sizeof(dock->pinned_folder_labels[0]), "%s",
                 (slash && slash[1]) ? (slash + 1) : path);
    }
}

void dock_init_pinned_apps_locked(dock_state_t *dock) {
    if (!dock || dock->prefs_loaded)
        return;
    dock->prefs_loaded = 1;
    dock->pinned_count = 0;
    dock->pinned_folder_count = 0;

    int had_prefs_file = 0;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    char ppath[512];
    dock_prefs_path(ppath, sizeof(ppath));
    NSDictionary *plist =
        [NSDictionary dictionaryWithContentsOfFile:[NSString stringWithUTF8String:ppath]];
    if (plist && [plist isKindOfClass:[NSDictionary class]]) {
        had_prefs_file = 1;
        NSString *orientObj = [plist objectForKey:@"orientation"];
        if (orientObj && [orientObj isKindOfClass:[NSString class]])
            dock->prefs.orientation = dock_prefs_orient_from_str([orientObj UTF8String]);
        id tsObj = [plist objectForKey:@"tilesize"];
        if (tsObj && [tsObj respondsToSelector:@selector(doubleValue)])
            dock->prefs.tile_size_pt = [tsObj doubleValue];
        id lsObj = [plist objectForKey:@"largesize"];
        if (lsObj && [lsObj respondsToSelector:@selector(doubleValue)])
            dock->prefs.large_size_pt = [lsObj doubleValue];
        id magObj = [plist objectForKey:@"magnification"];
        if (magObj && [magObj respondsToSelector:@selector(boolValue)])
            dock->prefs.magnification = [magObj boolValue] ? 1 : 0;
        id ahObj = [plist objectForKey:@"autohide"];
        if (ahObj && [ahObj respondsToSelector:@selector(boolValue)])
            dock->prefs.autohide = [ahObj boolValue] ? 1 : 0;
        id srObj = [plist objectForKey:@"show-recents"];
        if (srObj && [srObj respondsToSelector:@selector(boolValue)])
            dock->prefs.show_recents = [srObj boolValue] ? 1 : 0;
        dock_prefs_clamp(&dock->prefs);
        dock->orientation = dock->prefs.orientation;

        NSArray *recArr = [plist objectForKey:@"recent-apps"];
        dock->recent_count = 0;
        if (recArr && [recArr isKindOfClass:[NSArray class]]) {
            for (id item in recArr) {
                if (dock->recent_count >= DOCK_MAX_RECENTS)
                    break;
                NSString *raw = nil;
                if ([item isKindOfClass:[NSString class]]) {
                    raw = (NSString *)item;
                } else if ([item isKindOfClass:[NSDictionary class]]) {
                    NSDictionary *td = [item objectForKey:@"tile-data"];
                    NSDictionary *fd = [td objectForKey:@"file-data"];
                    raw = [fd objectForKey:@"_CFURLString"];
                }
                if (raw && [raw isKindOfClass:[NSString class]] && [raw length] > 0) {
                    char decoded[256];
                    if (dock_decode_file_url_path([raw UTF8String], decoded, sizeof(decoded)) &&
                        access(decoded, F_OK) == 0) {
                        strncpy(dock->recent_paths[dock->recent_count], decoded, 255);
                        dock->recent_paths[dock->recent_count][255] = '\0';
                        dock->recent_count++;
                    }
                }
            }
        }

        NSArray *pers = [plist objectForKey:@"persistent-apps"];
        if (pers && [pers isKindOfClass:[NSArray class]]) {
            for (id item in pers) {
                NSString *raw = nil;
                if ([item isKindOfClass:[NSString class]]) {
                    raw = (NSString *)item;
                } else if ([item isKindOfClass:[NSDictionary class]]) {
                    NSDictionary *td = [item objectForKey:@"tile-data"];
                    NSDictionary *fd = [td objectForKey:@"file-data"];
                    raw = [fd objectForKey:@"_CFURLString"];
                }
                if (raw && [raw isKindOfClass:[NSString class]] && [raw length] > 0) {
                    char decoded[256];
                    if (dock_decode_file_url_path([raw UTF8String], decoded, sizeof(decoded)) &&
                        access(decoded, F_OK) == 0) {
                        dock_add_pin_path_locked(dock, decoded);
                    }
                }
            }
        }
        NSArray *others = [plist objectForKey:@"persistent-others"];
        if (others && [others isKindOfClass:[NSArray class]]) {
            for (id item in others) {
                if (![item isKindOfClass:[NSDictionary class]])
                    continue;
                NSDictionary *td = [item objectForKey:@"tile-data"];
                NSDictionary *fd = [td objectForKey:@"file-data"];
                NSString *raw = [fd objectForKey:@"_CFURLString"];
                NSString *lbl = [td objectForKey:@"file-label"];
                if (raw && [raw isKindOfClass:[NSString class]] && [raw length] > 0) {
                    char decoded[256];
                    if (dock_decode_file_url_path([raw UTF8String], decoded, sizeof(decoded))) {
                        const char *lc =
                            (lbl && [lbl isKindOfClass:[NSString class]]) ? [lbl UTF8String] : NULL;
                        dock_add_pinned_folder_locked(dock, decoded, lc);
                    }
                }
            }
        }
    }
    [pool release];

    if (dock->pinned_count == 0 && !had_prefs_file) {
        if (access("/System/Applications/Utilities/Terminal.app", F_OK) == 0)
            dock_add_pin_path_locked(dock, "/System/Applications/Utilities/Terminal.app");
        if (access("/System/Library/CoreServices/Atlas.app", F_OK) == 0)
            dock_add_pin_path_locked(dock, "/System/Library/CoreServices/Atlas.app");
        if (access("/System/Applications/System Settings.app", F_OK) == 0)
            dock_add_pin_path_locked(dock, "/System/Applications/System Settings.app");
        else if (access("/System/Library/CoreServices/System Settings.app", F_OK) == 0)
            dock_add_pin_path_locked(dock, "/System/Library/CoreServices/System Settings.app");

        char found[16][256];
        int nfound = 0;
        DIR *d = opendir("/Applications");
        if (d != NULL) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL && nfound < 16) {
                size_t len = strlen(de->d_name);
                if (len > 4 && strcmp(de->d_name + len - 4, ".app") == 0) {
                    char cand[256];
                    snprintf(cand, sizeof(cand), "/Applications/%s", de->d_name);
                    if (dock_app_bundle_is_test_harness(cand, de->d_name))
                        continue;
                    strncpy(found[nfound], cand, sizeof(found[0]) - 1);
                    found[nfound][sizeof(found[0]) - 1] = '\0';
                    nfound++;
                }
            }
            closedir(d);
        }
        if (nfound > 1)
            qsort(found, (size_t)nfound, sizeof(found[0]), cmp_cstr);
        for (int i = 0; i < nfound && dock->pinned_count < 8; i++)
            dock_add_pin_path_locked(dock, found[i]);
    }

    if (dock->pinned_folder_count == 0) {
        const char *home = getenv("HOME");
        if (!home || !home[0])
            home = "/var/root";
        char dl_path[256];
        snprintf(dl_path, sizeof(dl_path), "%s/Downloads", home);
        dock_add_pinned_folder_locked(dock, "/Applications", "Applications");
        dock_add_pinned_folder_locked(dock, dl_path, "Downloads");
    }

    if (!had_prefs_file && dock->pinned_count > 0)
        dock_save_prefs_locked(dock);
}

void dock_reload_prefs_locked(dock_state_t *dock) {
    if (!dock)
        return;
    int prev_autohide = dock->prefs.autohide;
    dock->prefs_loaded = 0;
    dock_prefs_init_defaults(&dock->prefs);
    dock_init_pinned_apps_locked(dock);
    if (dock->prefs.autohide != prev_autohide) {
        dock_autohide_init(&dock->autohide, dock->prefs.autohide);
    }
    dock->last_icon_hash = 0;
    dock->dock_bounds_dirty = 1;
    dock->dock_rect_dirty = 1;
}

void dock_color_for_name(const char *name, uint8_t *r, uint8_t *g, uint8_t *b) {
    static const uint8_t pal[][3] = {
        {46, 138, 248}, /* macOS Blue */
        {244, 88, 72},  /* Coral Red */
        {48, 196, 122}, /* Emerald */
        {138, 92, 240}, /* Indigo Violet */
        {246, 162, 42}, /* Warm Amber */
        {44, 182, 212}, /* Ocean Teal */
    };
    unsigned h = 0;
    for (const char *p = name; p && *p; p++)
        h = h * 31u + (unsigned char)*p;
    const uint8_t *c = pal[h % 6];
    *r = c[0];
    *g = c[1];
    *b = c[2];
}

const char *lookup_badge_locked(const dock_state_t *dock, const char *bundle_id, const char *name) {
    if (!dock)
        return "";
    for (int i = 0; i < DOCK_MAX_BADGES; i++) {
        if (!dock->badges[i].used)
            continue;
        if ((bundle_id && bundle_id[0] && strcasecmp(dock->badges[i].key, bundle_id) == 0) ||
            (name && name[0] && strcasecmp(dock->badges[i].key, name) == 0))
            return dock->badges[i].badge;
    }
    return "";
}

void populate_tile_from_bundle(dock_tile_t *t, const char *app_path) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *nsPath = [NSString stringWithUTF8String:app_path];
    NSString *plistPath = [nsPath stringByAppendingPathComponent:@"Contents/Info.plist"];
    NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:plistPath];

    NSString *name = [info objectForKey:@"CFBundleDisplayName"];
    if (!name)
        name = [info objectForKey:@"CFBundleName"];
    if (!name)
        name = [[nsPath lastPathComponent] stringByDeletingPathExtension];
    NSString *bid = [info objectForKey:@"CFBundleIdentifier"];
    NSString *exe = [info objectForKey:@"CFBundleExecutable"];

    strncpy(t->name, [name UTF8String] ?: "App", sizeof(t->name) - 1);
    if (bid)
        strncpy(t->bundle_id, [bid UTF8String], sizeof(t->bundle_id) - 1);
    if (exe)
        strncpy(t->exec_name, [exe UTF8String], sizeof(t->exec_name) - 1);
    strncpy(t->app_path, app_path, sizeof(t->app_path) - 1);
    dock_color_for_name(t->name, &t->cr, &t->cg, &t->cb);
    [pool release];
}

static pthread_mutex_t g_launch_mu = PTHREAD_MUTEX_INITIALIZER;
static dock_launch_guard_t g_launch_guard;
static int g_launch_guard_inited = 0;

static void dock_launch_guard_ensure_locked(void) {
    if (!g_launch_guard_inited) {
        dock_launch_guard_init(&g_launch_guard, DOCK_LAUNCH_GUARD_DEFAULT_WINDOW_MS);
        g_launch_guard_inited = 1;
    }
}

static int dock_try_begin_launch(const char *app_path, uint64_t *out_token) {
    if (out_token)
        *out_token = 0;
    if (!app_path || !app_path[0])
        return 1;
    uint64_t now = dock_now_ms();
    pthread_mutex_lock(&g_launch_mu);
    dock_launch_guard_ensure_locked();
    int ok = dock_launch_guard_try_begin(&g_launch_guard, app_path, now, out_token);
    pthread_mutex_unlock(&g_launch_mu);
    return ok;
}

static void dock_finish_launch(const char *app_path, uint64_t token, int succeeded,
                               pid_t child_pid) {
    if (!app_path || !app_path[0] || token == 0)
        return;
    pthread_mutex_lock(&g_launch_mu);
    dock_launch_guard_ensure_locked();
    dock_launch_guard_finish(&g_launch_guard, app_path, token, succeeded, child_pid);
    pthread_mutex_unlock(&g_launch_mu);
}

void dock_note_app_pid_exit(pid_t pid) {
    if (pid <= 0)
        return;
    pthread_mutex_lock(&g_launch_mu);
    if (g_launch_guard_inited)
        dock_launch_guard_note_pid_exit(&g_launch_guard, pid);
    pthread_mutex_unlock(&g_launch_mu);
}

static int dock_action_allowed_now(dock_state_t *dock) {
    pthread_mutex_lock(&dock->lock);
    int allowed = dock_lock_guard_action(dock->screen_locked);
    pthread_mutex_unlock(&dock->lock);
    return allowed;
}

static void dock_abort_locked_action(dock_state_t *dock, const dock_tile_t *chosen) {
    int need_render = 0;
    pthread_mutex_lock(&dock->lock);
    if (dock->press_idx != -1 || dock->press_state.active ||
        dock_anim_has_active_bounce(&dock->anim)) {
        dock->press_idx = -1;
        dock_press_reset(&dock->press_state);
        dock_anim_stop_bounce(&dock->anim, true);
        need_render = 1;
    }
    pthread_mutex_unlock(&dock->lock);
    if (need_render)
        dock_signal_event(dock, DOCK_DIRTY_RENDER);
    fprintf(stderr, "DOCK: refused pending action tile=%s (screen locked)\n",
            chosen ? chosen->name : "");
}

typedef struct dock_action_job {
    dock_state_t *dock;
    dock_tile_t tile;
} dock_action_job_t;

static void *dock_action_worker(void *arg) {
    dock_action_job_t *job = (dock_action_job_t *)arg;
    if (!job || !job->dock) {
        free(job);
        return NULL;
    }
    dock_state_t *dock = job->dock;
    dock_tile_t *chosen = &job->tile;
    if (!dock_action_allowed_now(dock)) {
        dock_abort_locked_action(dock, chosen);
        free(job);
        return NULL;
    }

    int has_app_path = (chosen->app_path[0] != '\0');
    pid_t live_pid = 0;
    if (has_app_path)
        live_pid = dock_find_pid_for_app_path(dock, chosen->app_path, chosen->exec_name);
    int app_live = has_app_path ? (live_pid > 0) : 1;
    int did_activate = 0;
    ca_msg_win_list_rep_t pre_wl;
    memset(&pre_wl, 0, sizeof(pre_wl));
    int have_pre_wl = (dock_sls_win_list(dock, &pre_wl) == 0);
    if (!dock_action_allowed_now(dock)) {
        dock_abort_locked_action(dock, chosen);
        free(job);
        return NULL;
    }

    if (app_live && chosen->is_minimized && chosen->wid != 0) {
        const char *atitle = chosen->win_title[0] ? chosen->win_title : chosen->name;
        int rc = dock_sls_activate(dock, chosen->wid, atitle);
        fprintf(stderr, "DOCK: click tile=%s unminimize wid=%u rc=%d\n", chosen->name, chosen->wid,
                rc);
        did_activate = (rc == 0);
    } else if (app_live && have_pre_wl) {
        uint32_t match_wids[DOCK_MAX_TILE_WIDS];
        char match_titles[DOCK_MAX_TILE_WIDS][CA_TITLE_MAX];
        int mcnt = 0;
        uint32_t min_wid = 0;
        char min_title[CA_TITLE_MAX] = "";
        for (uint32_t i = 0; i < pre_wl.count; i++) {
            const ca_win_info_t *wi = &pre_wl.wins[i];
            int is_known_wid = (chosen->wid != 0 && wi->wid == chosen->wid);
            for (int k = 0; !is_known_wid && k < chosen->wid_count; k++) {
                if (chosen->wids[k] == wi->wid)
                    is_known_wid = 1;
            }
            pid_t opid = (wi->owner_pid > 0) ? (pid_t)wi->owner_pid : 0;
            char oapp[CA_TITLE_MAX] = "";
            if (wi->app_name[0] != '\0') {
                strncpy(oapp, wi->app_name, sizeof(oapp) - 1);
                oapp[sizeof(oapp) - 1] = '\0';
            }
            if (opid <= 0 || oapp[0] == '\0') {
                pid_t lpid = 0;
                char lapp[CA_TITLE_MAX] = "";
                if (dock_owner_lookup(wi->wid, &lpid, lapp, sizeof(lapp))) {
                    if (opid <= 0 && lpid > 0)
                        opid = lpid;
                    if (oapp[0] == '\0' && lapp[0] != '\0') {
                        strncpy(oapp, lapp, sizeof(oapp) - 1);
                        oapp[sizeof(oapp) - 1] = '\0';
                    }
                }
            }
            int owner_hit = 0;
            int path_mismatch = 0;
            if (opid > 0 || oapp[0] != '\0') {
                int path_match = -1;
                if (opid > 0 && has_app_path) {
                    path_match =
                        dock_pid_matches_app_path(dock, opid, chosen->app_path, chosen->exec_name);
                }
                if (has_app_path && opid > 0) {
                    if (path_match == 0) {
                        path_mismatch = 1;
                    } else if (path_match == 1 || (live_pid > 0 && opid == live_pid)) {
                        owner_hit = 1;
                    } else {
                        /* Owner is gone or cannot be resolved as this app. */
                        path_mismatch = 1;
                    }
                } else if (path_match == 0) {
                    path_mismatch = 1;
                } else if (path_match == 1 || (chosen->pid > 0 && opid == chosen->pid) ||
                           (oapp[0] && dock_title_matches_tile(oapp, chosen))) {
                    owner_hit = 1;
                }
            }
            if (has_app_path && opid > 0 && !owner_hit)
                continue;
            int title_hit = (!path_mismatch && dock_title_matches_tile(wi->title, chosen));
            if (!is_known_wid && !owner_hit && !title_hit)
                continue;
            if (wi->minimized) {
                if (min_wid == 0) {
                    min_wid = wi->wid;
                    strncpy(min_title, wi->title, sizeof(min_title) - 1);
                }
                continue;
            }
            if (dock_window_is_aux_or_hidden(wi))
                continue;
            if (mcnt < DOCK_MAX_TILE_WIDS) {
                match_wids[mcnt] = wi->wid;
                strncpy(match_titles[mcnt], wi->title, CA_TITLE_MAX - 1);
                match_titles[mcnt][CA_TITLE_MAX - 1] = '\0';
                mcnt++;
            }
        }
        if (mcnt > 0) {
            int primary = mcnt - 1;
            for (int m = 0; m < mcnt; m++) {
                if (match_wids[m] == chosen->wid) {
                    primary = m;
                    break;
                }
            }
            int rc = -1;
            for (int m = 0; m < mcnt; m++) {
                if (m == primary)
                    continue;
                (void)dock_sls_activate(dock, match_wids[m],
                                        match_titles[m][0] ? match_titles[m] : chosen->name);
            }
            rc = dock_sls_activate(dock, match_wids[primary],
                                   match_titles[primary][0] ? match_titles[primary] : chosen->name);
            fprintf(stderr, "DOCK: click tile=%s activate wid=%u count=%d rc=%d\n", chosen->name,
                    match_wids[primary], mcnt, rc);
            did_activate = (rc == 0);
        } else if (min_wid != 0) {
            int rc = dock_sls_activate(dock, min_wid, min_title[0] ? min_title : chosen->name);
            fprintf(stderr, "DOCK: click tile=%s restore-min wid=%u rc=%d\n", chosen->name, min_wid,
                    rc);
            did_activate = (rc == 0);
        }
    }

    if (!did_activate && app_live && (chosen->is_running || chosen->is_minimized) &&
        chosen->wid != 0) {
        const char *atitle = chosen->win_title[0] ? chosen->win_title : chosen->name;
        int rc = dock_sls_activate(dock, chosen->wid, atitle);
        fprintf(stderr, "DOCK: click tile=%s activate-fallback wid=%u rc=%d\n", chosen->name,
                chosen->wid, rc);
        did_activate = (rc == 0);
    }

    if (!did_activate && has_app_path) {
        if (live_pid > 0) {
            if (have_pre_wl) {
                for (uint32_t i = 0; i < pre_wl.count; i++) {
                    const ca_win_info_t *wi = &pre_wl.wins[i];
                    pid_t opid = (wi->owner_pid > 0) ? (pid_t)wi->owner_pid : 0;
                    if (opid <= 0)
                        (void)dock_owner_lookup(wi->wid, &opid, NULL, 0);
                    if (opid == live_pid && !dock_window_is_aux_or_hidden(wi)) {
                        const char *atitle = wi->title[0] ? wi->title : chosen->name;
                        (void)dock_sls_activate(dock, wi->wid, atitle);
                        did_activate = 1;
                        break;
                    }
                }
            }
            if (!did_activate) {
                char topic[96];
                snprintf(topic, sizeof(topic), "org.edenos.appkit.reopenApplication.%d",
                         (int)live_pid);
                uint32_t nrc = notify_post(topic);
                did_activate = (nrc == NOTIFY_STATUS_OK) ? 1 : 0;
                fprintf(stderr,
                        "DOCK: click tile=%s already running pid=%d "
                        "(activated=%d, sent reopen rc=%u)\n",
                        chosen->name, (int)live_pid, did_activate, (unsigned)nrc);
            } else {
                fprintf(stderr,
                        "DOCK: click tile=%s already running pid=%d (activated=1, raised window)\n",
                        chosen->name, (int)live_pid);
            }
        } else {
            if (!dock_action_allowed_now(dock)) {
                dock_abort_locked_action(dock, chosen);
                free(job);
                return NULL;
            }
            uint64_t launch_tok = 0;
            if (!dock_try_begin_launch(chosen->app_path, &launch_tok)) {
                fprintf(stderr, "DOCK: click tile=%s launch already in flight path=%s (skipped)\n",
                        chosen->name, chosen->app_path);
            } else {
                struct stat sb;
                Boolean is_dir =
                    (stat(chosen->app_path, &sb) == 0 && S_ISDIR(sb.st_mode)) ? true : false;
                CFURLRef url = CFURLCreateFromFileSystemRepresentation(
                    kCFAllocatorDefault, (const UInt8 *)chosen->app_path,
                    (CFIndex)strlen(chosen->app_path), is_dir);
                OSStatus st = -1;
                if (url != NULL) {
                    st = LSOpenCFURLRef(url, NULL);
                    CFRelease(url);
                }
                pid_t spawned_pid = (st == 0) ? dock_find_pid_for_app_path(dock, chosen->app_path,
                                                                           chosen->exec_name)
                                              : 0;
                dock_finish_launch(chosen->app_path, launch_tok, st == 0 ? 1 : 0, spawned_pid);
                fprintf(stderr,
                        "DOCK: click tile=%s launched path=%s via LSOpenCFURLRef st=%d pid=%d\n",
                        chosen->name, chosen->app_path, (int)st, (int)spawned_pid);
            }
        }
    }
    free(job);
    ca_msg_win_list_rep_t wl;
    memset(&wl, 0, sizeof(wl));
    int wl_ok = did_activate ? (dock_sls_win_list(dock, &wl) == 0) : 0;
    int rebuilt = 0;
    if (did_activate)
        (void)dock_apply_win_list_query(dock, wl_ok, &wl, 0, 0, &rebuilt);
    int need_render = 0;
    pthread_mutex_lock(&dock->lock);
    if (dock->press_idx != -1 || rebuilt) {
        dock->press_idx = -1;
        need_render = 1;
    }
    pthread_mutex_unlock(&dock->lock);
    if (wl_ok)
        dock_watch_running_tiles(dock);
    if (need_render)
        dock_signal_event(dock, DOCK_DIRTY_RENDER);
    return NULL;
}

void dock_launch_tile_async(dock_state_t *dock, const dock_tile_t *src, int start_bounce) {
    if (!dock || !src)
        return;
    if (!dock_action_allowed_now(dock)) {
        dock_abort_locked_action(dock, src);
        return;
    }
    dock_action_job_t *job = (dock_action_job_t *)malloc(sizeof(dock_action_job_t));
    if (!job)
        return;
    job->dock = dock;
    job->tile = *src;
    if ((job->tile.type == DOCK_TILE_APP || job->tile.type == DOCK_TILE_RECENT_APP) &&
        !job->tile.is_pinned && job->tile.app_path[0]) {
        pthread_mutex_lock(&dock->lock);
        if (dock_recents_record(dock->recent_paths, &dock->recent_count, DOCK_MAX_RECENTS,
                                job->tile.app_path)) {
            dock_save_prefs_locked(dock);
        }
        pthread_mutex_unlock(&dock->lock);
    }
    if (start_bounce && !job->tile.is_running) {
        pthread_mutex_lock(&dock->lock);
        if (!dock_lock_guard_action(dock->screen_locked)) {
            pthread_mutex_unlock(&dock->lock);
            free(job);
            dock_abort_locked_action(dock, src);
            return;
        }
        dock_anim_start_bounce(&dock->anim, job->tile.name, job->tile.app_path, dock_anim_now_ns());
        pthread_mutex_unlock(&dock->lock);
        dock_signal_event(dock, DOCK_DIRTY_RENDER);
        fprintf(stderr, "DOCK: launch bounce started app=%s\n", job->tile.name);
    }
    pthread_t th;
    if (pthread_create(&th, NULL, dock_action_worker, job) == 0)
        pthread_detach(th);
    else
        dock_action_worker(job);
}
