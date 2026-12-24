/* SPDX-License-Identifier: MPL-2.0 */
/* Host ASan/UBSan unit test for P2-LIVE-63(j): Pulse & Beacon idle timer removal,
 * Beacon stat()-mtime theme caching, and Pulse hidden/miniaturized redraw gating. */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include "../../../../Applications/Beacon/BCThemeCache.h"
#include "../../../../Applications/Pulse/PLIdlePolicy.h"

static int g_fails = 0;

static void check_cond(const char *name, bool ok, const char *detail) {
    if (ok) {
        printf("CHECK %s: PASS (%s)\n", name, detail ? detail : "ok");
    } else {
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
}

static bool has_pulse_idle_poll_bug(const char *src) {
    if (!src)
        return true;
    return (strstr(src, "resizeSyncTimer") != NULL ||
            strstr(src, "_pollSkyLightWindowSize") != NULL ||
            strstr(src, "scheduledTimerWithTimeInterval:0.25") != NULL);
}

static bool has_beacon_idle_poll_bug(const char *src) {
    if (!src)
        return true;
    return (strstr(src, "themeTimer") != NULL ||
            strstr(src, "scheduledTimerWithTimeInterval:0.8") != NULL);
}

static char *read_file_text(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp)
        return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long len = ftell(fp);
    if (len < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return NULL;
    }
    char *buf = (char *)malloc((size_t)len + 1u);
    if (!buf) {
        fclose(fp);
        return NULL;
    }
    size_t n = fread(buf, 1u, (size_t)len, fp);
    buf[n] = '\0';
    fclose(fp);
    return buf;
}

static bool write_text_file(const char *path, const char *content) {
    FILE *fp = fopen(path, "wb");
    if (!fp)
        return false;
    size_t len = strlen(content);
    bool ok = (fwrite(content, 1u, len, fp) == len);
    if (fclose(fp) != 0)
        ok = false;
    return ok;
}

typedef struct test_parse_ctx {
    uint64_t calls;
} test_parse_ctx_t;

static bool test_parse_plist_dark(const char *plist_path, void *ctx) {
    test_parse_ctx_t *pctx = (test_parse_ctx_t *)ctx;
    if (pctx)
        pctx->calls++;
    if (!plist_path)
        return false;
    char *txt = read_file_text(plist_path);
    if (!txt)
        return false;
    bool dark = (strstr(txt, "Dark") != NULL);
    free(txt);
    return dark;
}

static void test_negative_pre_fix_detection(void) {
    const char *pre_fix_pulse =
        "self.resizeSyncTimer = [NSTimer scheduledTimerWithTimeInterval:0.25 "
        "target:self selector:@selector(_pollSkyLightWindowSize:) userInfo:nil repeats:YES];";
    const char *pre_fix_beacon =
        "self.themeTimer = [NSTimer scheduledTimerWithTimeInterval:0.8 "
        "target:self selector:@selector(refreshThemeIfChanged) userInfo:nil repeats:YES];";

    bool caught_pulse = has_pulse_idle_poll_bug(pre_fix_pulse);
    bool caught_beacon = has_beacon_idle_poll_bug(pre_fix_beacon);
    check_cond("negative-pre-fix-timers-caught", caught_pulse && caught_beacon,
               "detector rejects 0.25s Pulse resizeSyncTimer and 0.8s Beacon themeTimer");
}

static void test_production_sources_clean(void) {
    /* Resolve repo-relative paths from CWD (standard for verify-code.sh & unit runners). */
    char *pulse_src = read_file_text("Applications/Pulse/PLAppController.m");
    char *beacon_src = read_file_text("Applications/Beacon/BCAppController.m");

    bool pulse_clean = (pulse_src != NULL && !has_pulse_idle_poll_bug(pulse_src) &&
                        strstr(pulse_src, "PLIdlePolicy.h") != NULL &&
                        strstr(pulse_src, "pl_idle_should_redraw_on_sample") != NULL &&
                        strstr(pulse_src, "windowDidMove:") != NULL &&
                        strstr(pulse_src, "windowDidDeminiaturize:") != NULL);
    check_cond("pulse-source-zero-idle-resize-timer", pulse_clean,
               "0.25s resizeSyncTimer removed; event-driven sync & idle gating wired");

    bool beacon_clean = (beacon_src != NULL && !has_beacon_idle_poll_bug(beacon_src) &&
                         strstr(beacon_src, "BCThemeCache.h") != NULL &&
                         strstr(beacon_src, "bc_theme_cache_resolve") != NULL &&
                         strstr(beacon_src, "org.edenos.harmony.themeChanged") != NULL &&
                         strstr(beacon_src, "AppleInterfaceThemeChangedNotification") != NULL);
    check_cond("beacon-source-zero-idle-theme-timer", beacon_clean,
               "0.8s themeTimer removed; stat-cached theme lookup & notifications wired");

    free(pulse_src);
    free(beacon_src);
}

static void test_beacon_theme_stat_cache(void) {
    char dir_tmpl[] = "/tmp/p2-live63-bc-cache.XXXXXX";
    char *dir = mkdtemp(dir_tmpl);
    if (!dir) {
        check_cond("beacon-theme-cache-setup", false, "mkdtemp failed");
        return;
    }

    char plist_path[512];
    char atomic_tmp[512];
    snprintf(plist_path, sizeof(plist_path), "%s/.GlobalPreferences.plist", dir);
    snprintf(atomic_tmp, sizeof(atomic_tmp), "%s/.GlobalPreferences.plist.tmp", dir);

    bc_theme_cache_t cache;
    bc_theme_cache_init(&cache);
    test_parse_ctx_t pctx = {0};

    /* 1. Initial Light Mode parse */
    assert(write_text_file(plist_path, "<dict></dict>\n"));
    bool d0 = bc_theme_cache_resolve(&cache, plist_path, test_parse_plist_dark, &pctx);
    bool init_ok = (!d0 && pctx.calls == 1 && cache.parse_count == 1 && cache.stat_hits == 0);
    check_cond("beacon-cache-initial-parse", init_ok, "cold cache parses once for Light");

    /* 2. 50 repeated notifications with unchanged plist -> 0 extra parses */
    bool hit_all_light = true;
    for (int i = 0; i < 50; i++) {
        if (bc_theme_cache_resolve(&cache, plist_path, test_parse_plist_dark, &pctx)) {
            hit_all_light = false;
        }
    }
    bool hits_ok = (hit_all_light && pctx.calls == 1 && cache.stat_hits == 50);
    check_cond("beacon-cache-unchanged-zero-parses", hits_ok,
               "50 repeated lookups performed 0 plist parses");

    /* 3. Content + size change to Dark Mode triggers immediate reload */
    assert(write_text_file(plist_path,
                           "<dict><key>AppleInterfaceStyle</key><string>Dark</string></dict>\n"));
    bool d1 = bc_theme_cache_resolve(&cache, plist_path, test_parse_plist_dark, &pctx);
    bool dark_ok = (d1 && pctx.calls == 2 && cache.parse_count == 2);
    check_cond("beacon-cache-reloads-on-size-change", dark_ok,
               "size/content change to Dark triggers single reload");

    /* 4. 20 more repeated notifications -> still 0 extra parses */
    bool hit_all_dark = true;
    for (int i = 0; i < 20; i++) {
        if (!bc_theme_cache_resolve(&cache, plist_path, test_parse_plist_dark, &pctx)) {
            hit_all_dark = false;
        }
    }
    check_cond("beacon-cache-dark-steady-hits",
               hit_all_dark && pctx.calls == 2 && cache.stat_hits == 70,
               "20 steady Dark lookups performed 0 parses");

    /* 5. Same-size mtime bump triggers reload */
    struct stat st_before;
    assert(stat(plist_path, &st_before) == 0);
    struct timeval tvs[2];
    tvs[0].tv_sec = st_before.st_mtime + 2;
    tvs[0].tv_usec = 0;
    tvs[1].tv_sec = st_before.st_mtime + 2;
    tvs[1].tv_usec = 0;
    assert(utimes(plist_path, tvs) == 0);
    bool d2 = bc_theme_cache_resolve(&cache, plist_path, test_parse_plist_dark, &pctx);
    check_cond("beacon-cache-reloads-on-mtime-bump", d2 && pctx.calls == 3,
               "mtime change triggers reload even with identical file size");

    /* 6. Atomic rename replacement (new inode) back to Light Mode */
    assert(write_text_file(atomic_tmp,
                           "<dict><key>AppleInterfaceStyle</key><string>Lite</string></dict>\n"));
    assert(rename(atomic_tmp, plist_path) == 0);
    bool d3 = bc_theme_cache_resolve(&cache, plist_path, test_parse_plist_dark, &pctx);
    check_cond("beacon-cache-reloads-on-atomic-rename", !d3 && pctx.calls == 4,
               "atomic rename (inode change) back to Light triggers reload");

    /* 7. Explicit invalidation forces next parse */
    bc_theme_cache_invalidate(&cache);
    bool d4 = bc_theme_cache_resolve(&cache, plist_path, test_parse_plist_dark, &pctx);
    check_cond("beacon-cache-invalidate-reloads", !d4 && pctx.calls == 5,
               "explicit invalidation forces reload");

    /* 8. Missing file degrades cleanly without poisoning cache */
    assert(unlink(plist_path) == 0);
    bool d5 = bc_theme_cache_resolve(&cache, plist_path, test_parse_plist_dark, &pctx);
    check_cond("beacon-cache-missing-file-safe", !d5 && !cache.valid && pctx.calls == 6,
               "missing plist returns Light and leaves cache unpinned");

    /* 9. NULL, empty, and failed-stat paths must not read uninitialized struct stat (UBSan) */
    bc_theme_cache_t ub_cache;
    bc_theme_cache_init(&ub_cache);
    test_parse_ctx_t ub_ctx = {0};
    bool d_null = bc_theme_cache_resolve(&ub_cache, NULL, test_parse_plist_dark, &ub_ctx);
    bool d_empty = bc_theme_cache_resolve(&ub_cache, "", test_parse_plist_dark, &ub_ctx);
    bool d_missing = bc_theme_cache_resolve(&ub_cache, "/tmp/p2-live63-nonexistent-plist.plist",
                                            test_parse_plist_dark, &ub_ctx);
    bool ub_ok = (!d_null && !d_empty && !d_missing && !ub_cache.valid && !ub_cache.have_stat &&
                  ub_cache.mtime_sec == 0 && ub_cache.mtime_nsec == 0 && ub_ctx.calls == 3);
    check_cond("beacon-cache-null-empty-failed-stat-no-ub", ub_ok,
               "NULL/empty/missing plist paths guarded without uninitialized stat read");

    rmdir(dir);
}

static void test_pulse_hidden_miniaturized_gating(void) {
    pl_idle_state_t st;
    pl_idle_state_init(&st);

    /* Visible, active window -> redraws proceed */
    bool r0 = pl_idle_should_redraw_on_sample(&st, true, true, false, false);
    check_cond("pulse-visible-draws",
               r0 && st.performed_redraws == 1 && st.skipped_redraws == 0 && !st.deferred_refresh,
               "visible non-miniaturized window samples and redraws");

    /* Hidden window -> 30 periodic ticks skipped, deferred_refresh latched */
    bool any_hidden_draw = false;
    for (int i = 0; i < 30; i++) {
        if (pl_idle_should_redraw_on_sample(&st, true, false, false, false)) {
            any_hidden_draw = true;
        }
    }
    check_cond("pulse-hidden-skips-redraws",
               !any_hidden_draw && st.skipped_redraws == 30 && st.performed_redraws == 1 &&
                   st.deferred_refresh,
               "30 ticks while hidden skipped 100% of redraws and latched deferred_refresh");

    /* Miniaturized window -> 30 periodic ticks skipped */
    bool any_mini_draw = false;
    for (int i = 0; i < 30; i++) {
        if (pl_idle_should_redraw_on_sample(&st, true, true, true, false)) {
            any_mini_draw = true;
        }
    }
    check_cond("pulse-miniaturized-skips-redraws",
               !any_mini_draw && st.skipped_redraws == 60 && st.performed_redraws == 1 &&
                   st.deferred_refresh,
               "30 ticks while miniaturized skipped 100% of redraws");

    /* Reveal while still miniaturized does not fire */
    bool premature = pl_idle_consume_deferred_on_reveal(&st, true, true, true);
    check_cond("pulse-no-premature-reveal", !premature && st.deferred_refresh,
               "reveal ignored while still miniaturized");

    /* Deminiaturize/show -> consumes deferred refresh once */
    bool reveal1 = pl_idle_consume_deferred_on_reveal(&st, true, true, false);
    bool reveal2 = pl_idle_consume_deferred_on_reveal(&st, true, true, false);
    check_cond("pulse-resumes-on-reveal", reveal1 && !reveal2 && !st.deferred_refresh,
               "deminiaturized/shown window triggers single immediate catch-up sample");

    /* Forced sample (launch / explicit user Refresh) works even before window is shown */
    bool forced = pl_idle_should_redraw_on_sample(&st, true, false, false, true);
    check_cond("pulse-force-refresh-allowed", forced && st.performed_redraws == 2,
               "explicit force refresh runs before initial makeKeyAndOrderFront");
}

int main(void) {
    test_negative_pre_fix_detection();
    test_production_sources_clean();
    test_beacon_theme_stat_cache();
    test_pulse_hidden_miniaturized_gating();

    printf("FAILS=%d\n", g_fails);
    printf("P2-LIVE-63-PULSE-BEACON-IDLE-UNIT-%s\n", g_fails == 0 ? "PASS" : "FAIL");
    return g_fails == 0 ? 0 : 1;
}
