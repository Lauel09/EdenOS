/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_darwin_notify_test.c -- APP-SHARED-DARWIN-NOTIFY-1
 *
 * macOS-clean differential parity probe for CoreFoundation's Darwin
 * CFNotificationCenter (CFNotificationCenterGetDarwinNotifyCenter).
 *
 * Exercises:
 *   - Singleton identity, type ID, distinctness from local/distributed centers
 *   - NULL name add ignored cleanly
 *   - Asynchronous delivery via notifyd + main CFRunLoop (not synchronous)
 *   - object and userInfo ignored on add/post and delivered as NULL
 *   - CFNotificationCenterPostNotificationWithOptions + raw notify_post interop
 *   - CFNotificationCenterPostNotification -> raw notify_register_check interop
 *   - Multiple observers on same name and distinct names
 *   - CFNotificationCenterRemoveObserver (specific name ignoring object,
 *     and NULL name removing all registrations for observer)
 *   - CFNotificationCenterRemoveEveryObserver
 *   - Re-entrant self-removal and add inside callback (lock released)
 *   - Background-thread registration delivering on main CFRunLoop
 *   - Cross-process delivery from exec'd child (notify_post, CFPost, CFPostOpts)
 *   - Local center synchronous delivery remains intact
 */

#include <CoreFoundation/CoreFoundation.h>
#include <notify.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void report_check(const char *name, int ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    fflush(stdout);
}

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

static void pump_until(const int *counter, int target, int timeout_ms) {
    uint64_t deadline = now_ms() + (uint64_t)timeout_ms;
    while (*counter < target && now_ms() < deadline) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, true);
        if (*counter < target) {
            usleep(2000);
        }
    }
}

static void pump_quiet(int ms) {
    uint64_t deadline = now_ms() + (uint64_t)ms;
    while (now_ms() < deadline) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
        usleep(5000);
    }
}

/* ---- Callback state ---- */

typedef struct {
    int hits;
    CFNotificationCenterRef last_center;
    void *last_observer;
    CFStringRef last_name;
    const void *last_object;
    CFDictionaryRef last_user_info;
    int last_on_main;
} obs_state_t;

static void reset_state(obs_state_t *st) {
    if (st->last_name) {
        CFRelease(st->last_name);
    }
    memset(st, 0, sizeof(*st));
    st->last_object = (const void *)(uintptr_t)0xdeadbeefULL;
    st->last_user_info = (CFDictionaryRef)(uintptr_t)0xdeadbeefULL;
    st->last_on_main = -1;
}

static void cb_record(CFNotificationCenterRef center, void *observer, CFNotificationName name,
                      const void *object, CFDictionaryRef userInfo) {
    obs_state_t *st = (obs_state_t *)observer;
    if (!st) {
        return;
    }
    st->hits++;
    st->last_center = center;
    st->last_observer = observer;
    if (st->last_name) {
        CFRelease(st->last_name);
        st->last_name = NULL;
    }
    if (name) {
        st->last_name = (CFStringRef)CFRetain(name);
    }
    st->last_object = object;
    st->last_user_info = userInfo;
    st->last_on_main = pthread_main_np() ? 1 : 0;
}

/* Re-entrant callback state */
static int g_reent_self_hits = 0;
static int g_reent_added_hits = 0;
static int g_reent_added_tag = 0;

static void cb_reent_added(CFNotificationCenterRef center, void *observer, CFNotificationName name,
                           const void *object, CFDictionaryRef userInfo) {
    (void)center;
    (void)observer;
    (void)name;
    (void)object;
    (void)userInfo;
    g_reent_added_hits++;
}

static void cb_reent_self(CFNotificationCenterRef center, void *observer, CFNotificationName name,
                          const void *object, CFDictionaryRef userInfo) {
    (void)object;
    (void)userInfo;
    g_reent_self_hits++;
    CFNotificationCenterRemoveObserver(center, observer, name, NULL);
    CFNotificationCenterAddObserver(center, &g_reent_added_tag, cb_reent_added, name, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
}

/* Background thread registration helper */
typedef struct {
    CFStringRef name;
    obs_state_t *state;
} bg_reg_arg_t;

static void *bg_register_thread(void *arg) {
    bg_reg_arg_t *a = (bg_reg_arg_t *)arg;
    CFNotificationCenterRef dc = CFNotificationCenterGetDarwinNotifyCenter();
    CFNotificationCenterAddObserver(dc, a->state, cb_record, a->name, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    return NULL;
}

static int run_child_poster(const char *self_path, const char *mode, const char *c_name) {
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        char *argv[5];
        argv[0] = (char *)(uintptr_t)self_path;
        argv[1] = (char *)(uintptr_t)"--post-child";
        argv[2] = (char *)(uintptr_t)mode;
        argv[3] = (char *)(uintptr_t)c_name;
        argv[4] = NULL;
        execv(self_path, argv);
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) {
        return -1;
    }
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 0 : -1;
}

static int handle_child_mode(const char *mode, const char *c_name) {
    if (strcmp(mode, "notify_post") == 0) {
        return (notify_post(c_name) == NOTIFY_STATUS_OK) ? 0 : 1;
    }
    CFNotificationCenterRef dc = CFNotificationCenterGetDarwinNotifyCenter();
    CFStringRef cf_name =
        CFStringCreateWithCString(kCFAllocatorDefault, c_name, kCFStringEncodingUTF8);
    if (!dc || !cf_name) {
        if (cf_name) {
            CFRelease(cf_name);
        }
        return 1;
    }
    CFStringRef k = CFSTR("childKey");
    CFStringRef v = CFSTR("childVal");
    CFDictionaryRef ui =
        CFDictionaryCreate(kCFAllocatorDefault, (const void **)&k, (const void **)&v, 1,
                           &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (strcmp(mode, "cf_post") == 0) {
        CFNotificationCenterPostNotification(dc, cf_name, CFSTR("childObj"), ui, true);
    } else if (strcmp(mode, "cf_post_opts") == 0) {
        CFNotificationCenterPostNotificationWithOptions(dc, cf_name, CFSTR("childObj"), ui,
                                                        kCFNotificationDeliverImmediately |
                                                            kCFNotificationPostToAllSessions);
    } else {
        if (ui) {
            CFRelease(ui);
        }
        CFRelease(cf_name);
        return 2;
    }
    if (ui) {
        CFRelease(ui);
    }
    CFRelease(cf_name);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 4 && strcmp(argv[1], "--post-child") == 0) {
        return handle_child_mode(argv[2], argv[3]);
    }

    char self_path_buf[1024];
    const char *self_path = argv[0];
    if (realpath(argv[0], self_path_buf) != NULL) {
        self_path = self_path_buf;
    }

    CFNotificationCenterRef dc = CFNotificationCenterGetDarwinNotifyCenter();
    CFNotificationCenterRef dc2 = CFNotificationCenterGetDarwinNotifyCenter();
    CFNotificationCenterRef lc = CFNotificationCenterGetLocalCenter();
    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();

    report_check("darwin_center_nonnull", dc != NULL);
    report_check("darwin_center_singleton", dc != NULL && dc == dc2);
    report_check("darwin_center_distinct", dc != NULL && dc != lc && dc != dist);
    report_check("darwin_type_id",
                 dc != NULL && CFGetTypeID(dc) == CFNotificationCenterGetTypeID());

    /* NULL name on AddObserver must be ignored without crashing */
    obs_state_t null_obs;
    memset(&null_obs, 0, sizeof(null_obs));
    reset_state(&null_obs);
    CFNotificationCenterAddObserver(dc, &null_obs, cb_record, NULL, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    report_check("null_name_add_ignored", null_obs.hits == 0);

    /* Probe notifyd reachability */
    char probe_topic[128];
    snprintf(probe_topic, sizeof(probe_topic), "com.eden.darwinnotify.%d.probe", (int)getpid());
    int probe_tok = NOTIFY_TOKEN_INVALID;
    uint32_t probe_rc = notify_register_check(probe_topic, &probe_tok);
    if (probe_tok != NOTIFY_TOKEN_INVALID) {
        notify_cancel(probe_tok);
    }
    const char *req_env = getenv("EDEN_REQUIRE_NOTIFYD");
    int require_notifyd = (req_env != NULL && req_env[0] == '1');
    if (probe_rc == NOTIFY_STATUS_SERVER_NOT_FOUND && !require_notifyd) {
        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-SHARED-DARWIN-NOTIFY-1-PROBE-DONE\n");
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }

    report_check("notifyd_reachable", probe_rc == NOTIFY_STATUS_OK);

    int pid = (int)getpid();
    char c_basic[128], c_raw[128], c_m1[128], c_m2[128], c_reent[128], c_bg[128];
    char c_x1[128], c_x2[128], c_x3[128];
    snprintf(c_basic, sizeof(c_basic), "com.eden.darwinnotify.%d.basic", pid);
    snprintf(c_raw, sizeof(c_raw), "com.eden.darwinnotify.%d.raw", pid);
    snprintf(c_m1, sizeof(c_m1), "com.eden.darwinnotify.%d.m1", pid);
    snprintf(c_m2, sizeof(c_m2), "com.eden.darwinnotify.%d.m2", pid);
    snprintf(c_reent, sizeof(c_reent), "com.eden.darwinnotify.%d.reent", pid);
    snprintf(c_bg, sizeof(c_bg), "com.eden.darwinnotify.%d.bg", pid);
    snprintf(c_x1, sizeof(c_x1), "com.eden.darwinnotify.%d.x1", pid);
    snprintf(c_x2, sizeof(c_x2), "com.eden.darwinnotify.%d.x2", pid);
    snprintf(c_x3, sizeof(c_x3), "com.eden.darwinnotify.%d.x3", pid);

    CFStringRef n_basic =
        CFStringCreateWithCString(kCFAllocatorDefault, c_basic, kCFStringEncodingUTF8);
    CFStringRef n_raw =
        CFStringCreateWithCString(kCFAllocatorDefault, c_raw, kCFStringEncodingUTF8);
    CFStringRef n_m1 = CFStringCreateWithCString(kCFAllocatorDefault, c_m1, kCFStringEncodingUTF8);
    CFStringRef n_m2 = CFStringCreateWithCString(kCFAllocatorDefault, c_m2, kCFStringEncodingUTF8);
    CFStringRef n_reent =
        CFStringCreateWithCString(kCFAllocatorDefault, c_reent, kCFStringEncodingUTF8);
    CFStringRef n_bg = CFStringCreateWithCString(kCFAllocatorDefault, c_bg, kCFStringEncodingUTF8);
    CFStringRef n_x1 = CFStringCreateWithCString(kCFAllocatorDefault, c_x1, kCFStringEncodingUTF8);
    CFStringRef n_x2 = CFStringCreateWithCString(kCFAllocatorDefault, c_x2, kCFStringEncodingUTF8);
    CFStringRef n_x3 = CFStringCreateWithCString(kCFAllocatorDefault, c_x3, kCFStringEncodingUTF8);

    CFStringRef k = CFSTR("k");
    CFStringRef v = CFSTR("v");
    CFDictionaryRef ui =
        CFDictionaryCreate(kCFAllocatorDefault, (const void **)&k, (const void **)&v, 1,
                           &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

    /* 1. Basic in-process post: async via runloop, object/userInfo ignored -> NULL */
    obs_state_t st_basic;
    memset(&st_basic, 0, sizeof(st_basic));
    reset_state(&st_basic);
    CFNotificationCenterAddObserver(dc, &st_basic, cb_record, n_basic, CFSTR("regObj"),
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterPostNotification(dc, n_basic, CFSTR("postObj"), ui, true);
    int sync_hits = st_basic.hits;
    report_check("async_not_sync", sync_hits == 0);
    pump_until(&st_basic.hits, 1, 1500);
    report_check("inproc_delivered", st_basic.hits == 1);
    report_check("callback_center_eq", st_basic.last_center == dc);
    report_check("callback_observer_eq", st_basic.last_observer == &st_basic);
    report_check("callback_name_eq",
                 st_basic.last_name != NULL && CFEqual(st_basic.last_name, n_basic));
    report_check("callback_object_null", st_basic.last_object == NULL);
    report_check("callback_userinfo_null", st_basic.last_user_info == NULL);
    report_check("callback_on_main_thread", st_basic.last_on_main == 1);

    /* 2. PostNotificationWithOptions & raw notify_post -> CF observer */
    reset_state(&st_basic);
    CFNotificationCenterPostNotificationWithOptions(dc, n_basic, CFSTR("optObj"), ui,
                                                    kCFNotificationDeliverImmediately |
                                                        kCFNotificationPostToAllSessions);
    pump_until(&st_basic.hits, 1, 1500);
    report_check("post_with_options", st_basic.hits == 1 && st_basic.last_object == NULL &&
                                          st_basic.last_user_info == NULL);

    reset_state(&st_basic);
    uint32_t np_rc = notify_post(c_basic);
    pump_until(&st_basic.hits, 1, 1500);
    report_check("raw_notify_post_to_cf", np_rc == NOTIFY_STATUS_OK && st_basic.hits == 1);
    CFNotificationCenterRemoveObserver(dc, &st_basic, n_basic, NULL);

    /* 3. CF post -> raw notify_register_check */
    int raw_tok = NOTIFY_TOKEN_INVALID;
    int raw_changed = 0;
    uint32_t raw_reg = notify_register_check(c_raw, &raw_tok);
    if (raw_reg == NOTIFY_STATUS_OK) {
        (void)notify_check(raw_tok, &raw_changed);
        raw_changed = 0;
        CFNotificationCenterPostNotification(dc, n_raw, NULL, NULL, true);
        uint64_t dl = now_ms() + 1500ULL;
        while (!raw_changed && now_ms() < dl) {
            (void)notify_check(raw_tok, &raw_changed);
            if (!raw_changed) {
                usleep(5000);
            }
        }
        notify_cancel(raw_tok);
    }
    report_check("cf_post_to_raw_notify", raw_reg == NOTIFY_STATUS_OK && raw_changed != 0);

    /* 4. Multiple observers on same name & distinct names */
    obs_state_t st_a, st_b, st_c;
    memset(&st_a, 0, sizeof(st_a));
    memset(&st_b, 0, sizeof(st_b));
    memset(&st_c, 0, sizeof(st_c));
    reset_state(&st_a);
    reset_state(&st_b);
    reset_state(&st_c);
    CFNotificationCenterAddObserver(dc, &st_a, cb_record, n_m1, CFSTR("objA"),
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(dc, &st_b, cb_record, n_m1, CFSTR("objB"),
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(dc, &st_c, cb_record, n_m2, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterPostNotification(dc, n_m1, NULL, NULL, true);
    pump_until(&st_a.hits, 1, 1500);
    pump_until(&st_b.hits, 1, 1500);
    pump_quiet(60);
    int m1_ok = (st_a.hits == 1 && st_b.hits == 1 && st_c.hits == 0);
    CFNotificationCenterPostNotification(dc, n_m2, NULL, NULL, true);
    pump_until(&st_c.hits, 1, 1500);
    pump_quiet(60);
    int m2_ok = (st_a.hits == 1 && st_b.hits == 1 && st_c.hits == 1);
    report_check("multi_observer_routing", m1_ok && m2_ok);

    /* 5. RemoveObserver ignores object */
    reset_state(&st_a);
    reset_state(&st_b);
    CFNotificationCenterRemoveObserver(dc, &st_a, n_m1, CFSTR("unrelatedObj"));
    CFNotificationCenterPostNotification(dc, n_m1, NULL, NULL, true);
    pump_until(&st_b.hits, 1, 1500);
    pump_quiet(80);
    report_check("remove_ignores_object", st_a.hits == 0 && st_b.hits == 1);
    CFNotificationCenterRemoveObserver(dc, &st_b, n_m1, NULL);
    CFNotificationCenterRemoveObserver(dc, &st_c, n_m2, NULL);

    /* 6. RemoveObserver with NULL name removes all names for observer */
    obs_state_t st_d;
    memset(&st_d, 0, sizeof(st_d));
    reset_state(&st_d);
    CFNotificationCenterAddObserver(dc, &st_d, cb_record, n_m1, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(dc, &st_d, cb_record, n_m2, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterRemoveObserver(dc, &st_d, NULL, CFSTR("ignoredObj"));
    CFNotificationCenterPostNotification(dc, n_m1, NULL, NULL, true);
    CFNotificationCenterPostNotification(dc, n_m2, NULL, NULL, true);
    pump_quiet(100);
    report_check("remove_null_name_all", st_d.hits == 0);

    /* 7. RemoveEveryObserver removes all names for observer */
    obs_state_t st_e;
    memset(&st_e, 0, sizeof(st_e));
    reset_state(&st_e);
    CFNotificationCenterAddObserver(dc, &st_e, cb_record, n_m1, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(dc, &st_e, cb_record, n_m2, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterRemoveEveryObserver(dc, &st_e);
    CFNotificationCenterPostNotification(dc, n_m1, NULL, NULL, true);
    CFNotificationCenterPostNotification(dc, n_m2, NULL, NULL, true);
    pump_quiet(100);
    report_check("remove_every_observer", st_e.hits == 0);

    /* 8. Re-entrant self-removal and add inside callback */
    int reent_self_tag = 0;
    g_reent_self_hits = 0;
    g_reent_added_hits = 0;
    CFNotificationCenterAddObserver(dc, &reent_self_tag, cb_reent_self, n_reent, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterPostNotification(dc, n_reent, NULL, NULL, true);
    pump_until(&g_reent_self_hits, 1, 1500);
    pump_quiet(60);
    int r1_ok = (g_reent_self_hits == 1 && g_reent_added_hits == 0);
    CFNotificationCenterPostNotification(dc, n_reent, NULL, NULL, true);
    pump_until(&g_reent_added_hits, 1, 1500);
    pump_quiet(60);
    int r2_ok = (g_reent_self_hits == 1 && g_reent_added_hits == 1);
    CFNotificationCenterRemoveEveryObserver(dc, &g_reent_added_tag);
    CFNotificationCenterPostNotification(dc, n_reent, NULL, NULL, true);
    pump_quiet(100);
    int r3_ok = (g_reent_self_hits == 1 && g_reent_added_hits == 1);
    report_check("reentrant_self_remove_and_add", r1_ok && r2_ok && r3_ok);

    /* 9. Background-thread registration delivers on main CFRunLoop */
    obs_state_t st_bg;
    memset(&st_bg, 0, sizeof(st_bg));
    reset_state(&st_bg);
    bg_reg_arg_t bg_arg = {.name = n_bg, .state = &st_bg};
    pthread_t th;
    int pt_rc = pthread_create(&th, NULL, bg_register_thread, &bg_arg);
    if (pt_rc == 0) {
        pthread_join(th, NULL);
    }
    CFNotificationCenterPostNotification(dc, n_bg, NULL, NULL, true);
    pump_until(&st_bg.hits, 1, 1500);
    report_check("bg_thread_reg_main_rl", pt_rc == 0 && st_bg.hits == 1 && st_bg.last_on_main == 1);
    CFNotificationCenterRemoveObserver(dc, &st_bg, n_bg, NULL);

    /* 10. Cross-process delivery via exec'd child process */
    obs_state_t st_x1, st_x2, st_x3;
    memset(&st_x1, 0, sizeof(st_x1));
    memset(&st_x2, 0, sizeof(st_x2));
    memset(&st_x3, 0, sizeof(st_x3));
    reset_state(&st_x1);
    reset_state(&st_x2);
    reset_state(&st_x3);

    CFNotificationCenterAddObserver(dc, &st_x1, cb_record, n_x1, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    int c1_rc = run_child_poster(self_path, "notify_post", c_x1);
    pump_until(&st_x1.hits, 1, 2000);
    report_check("xproc_child_notify_post", c1_rc == 0 && st_x1.hits == 1 &&
                                                st_x1.last_object == NULL &&
                                                st_x1.last_user_info == NULL);
    CFNotificationCenterRemoveObserver(dc, &st_x1, n_x1, NULL);

    CFNotificationCenterAddObserver(dc, &st_x2, cb_record, n_x2, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    int c2_rc = run_child_poster(self_path, "cf_post", c_x2);
    pump_until(&st_x2.hits, 1, 2000);
    report_check("xproc_child_cf_post", c2_rc == 0 && st_x2.hits == 1 &&
                                            st_x2.last_object == NULL &&
                                            st_x2.last_user_info == NULL);
    CFNotificationCenterRemoveObserver(dc, &st_x2, n_x2, NULL);

    CFNotificationCenterAddObserver(dc, &st_x3, cb_record, n_x3, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    int c3_rc = run_child_poster(self_path, "cf_post_opts", c_x3);
    pump_until(&st_x3.hits, 1, 2000);
    report_check("xproc_child_cf_post_opts", c3_rc == 0 && st_x3.hits == 1 &&
                                                 st_x3.last_object == NULL &&
                                                 st_x3.last_user_info == NULL);
    CFNotificationCenterRemoveObserver(dc, &st_x3, n_x3, NULL);

    /* 11. Local center synchronous delivery remains intact */
    obs_state_t st_local;
    memset(&st_local, 0, sizeof(st_local));
    reset_state(&st_local);
    CFStringRef local_obj = CFSTR("localObj");
    CFStringRef local_name = CFSTR("com.eden.local.nonregress");
    CFNotificationCenterAddObserver(lc, &st_local, cb_record, local_name, local_obj,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterPostNotification(lc, local_name, local_obj, ui, true);
    report_check("local_center_sync_intact", st_local.hits == 1 && st_local.last_center == lc &&
                                                 st_local.last_object == local_obj &&
                                                 st_local.last_user_info == ui);
    CFNotificationCenterRemoveEveryObserver(lc, &st_local);

    /* Cleanup retained names in state structs */
    reset_state(&null_obs);
    reset_state(&st_basic);
    reset_state(&st_a);
    reset_state(&st_b);
    reset_state(&st_c);
    reset_state(&st_d);
    reset_state(&st_e);
    reset_state(&st_bg);
    reset_state(&st_x1);
    reset_state(&st_x2);
    reset_state(&st_x3);
    reset_state(&st_local);

    CFRelease(ui);
    CFRelease(n_basic);
    CFRelease(n_raw);
    CFRelease(n_m1);
    CFRelease(n_m2);
    CFRelease(n_reent);
    CFRelease(n_bg);
    CFRelease(n_x1);
    CFRelease(n_x2);
    CFRelease(n_x3);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-DARWIN-NOTIFY-1-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
