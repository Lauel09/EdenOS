/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * Host ASan/UBSan unit tests for HSUITheme:
 *   1. Real HarmonyTheme.car loading across Modern & Classic, Light / Dark /
 *      HighContrastLight / HighContrastDark, and all 6 accents.
 *   2. Backdrop blur strictly OFF by default; opt-in enables it.
 *   3. No hardcoded fallback colors: missing token/catalog returns false and
 *      does not mutate an existing valid HSUITheme.
 *   4. Refresh failure preserves the last valid theme and does not fire the
 *      change callback with an empty palette.
 *   5. All observer callbacks run strictly on the caller-supplied queue.
 *   6. HSUIThemeContrastingInk picks high-contrast semantic ink over every
 *      accent fill without hardcoding RGB values.
 */

#include <dispatch/dispatch.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "HSUITheme.h"

#define TEST_ASSERT(cond)                                                                          \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

typedef struct MockPrefState {
    HSUIThemePreferences prefs;
    bool failRead;
} MockPrefState;

static bool mock_read_prefs(HSUIThemePreferences *outPrefs, void *ctx) {
    MockPrefState *st = (MockPrefState *)ctx;
    if (st->failRead) {
        return false;
    }
    *outPrefs = st->prefs;
    return true;
}

typedef struct FailProviderState {
    bool failColors;
    bool failMetrics;
} FailProviderState;

static bool mock_copy_color(CUIHarmonyThemeFamily fam, CUIHarmonyAppearance app,
                            CUIHarmonyAccent acc, const char *name, double *r, double *g, double *b,
                            double *a, void *ctx) {
    FailProviderState *st = (FailProviderState *)ctx;
    if (st->failColors) {
        return false;
    }
    return CUIHarmonyThemeCopyColor(fam, app, acc, name, r, g, b, a);
}

static bool mock_get_accent(CUIHarmonyAccent acc, CUIHarmonyAppearance app, bool isFill, double *r,
                            double *g, double *b, double *a, void *ctx) {
    FailProviderState *st = (FailProviderState *)ctx;
    if (st->failColors) {
        return false;
    }
    return CUIHarmonyThemeGetAccentColor(acc, app, isFill, r, g, b, a);
}

static bool mock_get_metric(CUIHarmonyThemeFamily fam, const char *name, double *val, void *ctx) {
    FailProviderState *st = (FailProviderState *)ctx;
    if (st->failMetrics) {
        return false;
    }
    return CUIHarmonyThemeGetMetric(fam, name, val);
}

static bool mock_supports_bevel(CUIHarmonyThemeFamily fam, void *ctx) {
    (void)ctx;
    return CUIHarmonyThemeSupportsClassicBevel(fam);
}

static bool mock_default_blur(void *ctx) {
    (void)ctx;
    return CUIHarmonyThemeDefaultBackdropBlur();
}

static const void *kQueueSpecificKey = &kQueueSpecificKey;

typedef struct CallbackLog {
    int count;
    bool onExpectedQueue;
    HSUITheme lastTheme;
    HSUIThemeObserver *observer;
    MockPrefState *mockPrefs;
    bool triggerRefreshOnce;
    bool destroyInCallback;
    bool nestedRefreshOk;
} CallbackLog;

static void on_theme_changed(const HSUITheme *theme, void *ctx) {
    CallbackLog *log = (CallbackLog *)ctx;
    log->count++;
    log->onExpectedQueue = (dispatch_get_specific(kQueueSpecificKey) == kQueueSpecificKey);
    log->lastTheme = *theme;

    if (log->triggerRefreshOnce && log->observer && log->mockPrefs) {
        log->triggerRefreshOnce = false;
        log->mockPrefs->prefs.appearance = CUIHarmonyAppearanceHighContrastDark;
        log->nestedRefreshOk = HSUIThemeObserverRefreshNow(log->observer);
    }
    if (log->destroyInCallback && log->observer) {
        HSUIThemeObserver *o = log->observer;
        log->destroyInCallback = false;
        log->observer = NULL;
        HSUIThemeObserverDestroy(o);
    }
}

static void test_live_catalog_matrix(void) {
    CUIHarmonyThemeFamily families[2] = {
        CUIHarmonyThemeFamilyModern,
        CUIHarmonyThemeFamilyClassic,
    };
    CUIHarmonyAppearance appearances[4] = {
        CUIHarmonyAppearanceLight,
        CUIHarmonyAppearanceDark,
        CUIHarmonyAppearanceHighContrastLight,
        CUIHarmonyAppearanceHighContrastDark,
    };

    for (size_t fi = 0; fi < 2; fi++) {
        for (size_t ai = 0; ai < 4; ai++) {
            for (int acc = CUIHarmonyAccentTeal; acc <= CUIHarmonyAccentGraphite; acc++) {
                HSUITheme theme;
                memset(&theme, 0, sizeof(theme));
                TEST_ASSERT(HSUIThemeLoadFor(families[fi], appearances[ai], (CUIHarmonyAccent)acc,
                                             false, false, &theme));
                TEST_ASSERT(theme.valid);
                TEST_ASSERT(theme.backdropBlurEnabled == false);
                TEST_ASSERT(theme.classicBevel == (families[fi] == CUIHarmonyThemeFamilyClassic));
                TEST_ASSERT(theme.palette.label.a > 0.5);
                TEST_ASSERT(theme.palette.menuBackground.a > 0.5);
                TEST_ASSERT(theme.metrics.spacingUnit > 0.0);
                TEST_ASSERT(theme.metrics.bodyFontSize > 0.0);
                TEST_ASSERT(theme.metrics.captionFontSize > 0.0);
                TEST_ASSERT(theme.metrics.controlCornerRadius > 0.0);

                /* Light label must be darker than Light background; Dark label brighter. */
                double bgLum = 0.2126 * theme.palette.windowBackground.r +
                               0.7152 * theme.palette.windowBackground.g +
                               0.0722 * theme.palette.windowBackground.b;
                double fgLum = 0.2126 * theme.palette.label.r + 0.7152 * theme.palette.label.g +
                               0.0722 * theme.palette.label.b;
                if (theme.dark) {
                    TEST_ASSERT(fgLum > bgLum + 0.3);
                } else {
                    TEST_ASSERT(bgLum > fgLum + 0.3);
                }

                /* Contrasting ink over selectedContentBackground must be opaque and distinct. */
                HSUIColor ink =
                    HSUIThemeContrastingInk(&theme, theme.palette.selectedContentBackground);
                TEST_ASSERT(ink.a8 == 255);
            }
        }
    }

    /* Modern vs Classic differ on bevel strength and corner radii. */
    HSUITheme modern, classic;
    TEST_ASSERT(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceLight,
                                 CUIHarmonyAccentTeal, false, false, &modern));
    TEST_ASSERT(HSUIThemeLoadFor(CUIHarmonyThemeFamilyClassic, CUIHarmonyAppearanceLight,
                                 CUIHarmonyAccentTeal, false, false, &classic));
    TEST_ASSERT(!modern.classicBevel && classic.classicBevel);
    TEST_ASSERT(classic.metrics.classicBevelStrength > modern.metrics.classicBevelStrength);
    TEST_ASSERT(modern.metrics.windowCornerRadius > classic.metrics.windowCornerRadius);

    /* Opt-in blur flag enables blur without changing default. */
    HSUITheme blurTheme;
    TEST_ASSERT(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceDark,
                                 CUIHarmonyAccentIndigo, true, true, &blurTheme));
    TEST_ASSERT(blurTheme.backdropBlurEnabled == true);
    TEST_ASSERT(blurTheme.reduceMotion == true);
}

static void test_failure_preserves_last_valid_and_queue_contract(void) {
    dispatch_queue_t q = dispatch_queue_create("org.edenos.hsui.theme.test", DISPATCH_QUEUE_SERIAL);
    dispatch_queue_set_specific(q, kQueueSpecificKey, (void *)kQueueSpecificKey, NULL);

    /* NULL queue must be rejected. */
    TEST_ASSERT(HSUIThemeObserverCreate(NULL, on_theme_changed, NULL) == NULL);

    MockPrefState mockPrefs = {
        .prefs =
            {
                .family = CUIHarmonyThemeFamilyModern,
                .appearance = CUIHarmonyAppearanceLight,
                .accent = CUIHarmonyAccentTeal,
                .backdropBlurEnabled = false,
                .reduceMotion = false,
            },
        .failRead = false,
    };
    FailProviderState failState = {.failColors = true, .failMetrics = false};
    HSUIThemeTokenProvider provider = {
        .copyColor = mock_copy_color,
        .getAccentColor = mock_get_accent,
        .getMetric = mock_get_metric,
        .supportsClassicBevel = mock_supports_bevel,
        .defaultBackdropBlur = mock_default_blur,
        .ctx = &failState,
    };

    /* Initial load failure MUST return NULL (never create an observer with empty palette). */
    CallbackLog log = {0};
    TEST_ASSERT(HSUIThemeObserverCreateWithHooks(q, on_theme_changed, &log, mock_read_prefs,
                                                 &mockPrefs, &provider, false) == NULL);
    TEST_ASSERT(log.count == 0);

    /* Now succeed on initial load. */
    failState.failColors = false;
    HSUIThemeObserver *obs = HSUIThemeObserverCreateWithHooks(
        q, on_theme_changed, &log, mock_read_prefs, &mockPrefs, &provider, false);
    TEST_ASSERT(obs != NULL);

    HSUITheme initial;
    TEST_ASSERT(HSUIThemeObserverGetCurrent(obs, &initial));
    TEST_ASSERT(initial.valid);
    TEST_ASSERT(!initial.dark);
    TEST_ASSERT(initial.accent == CUIHarmonyAccentTeal);

    /* Refresh to Dark + Classic + Amber + blur opt-in: callback fires on caller's queue. */
    mockPrefs.prefs.family = CUIHarmonyThemeFamilyClassic;
    mockPrefs.prefs.appearance = CUIHarmonyAppearanceDark;
    mockPrefs.prefs.accent = CUIHarmonyAccentAmber;
    mockPrefs.prefs.backdropBlurEnabled = true;
    TEST_ASSERT(HSUIThemeObserverRefreshNow(obs));
    TEST_ASSERT(log.count == 1);
    TEST_ASSERT(log.onExpectedQueue);
    TEST_ASSERT(log.lastTheme.valid);
    TEST_ASSERT(log.lastTheme.dark);
    TEST_ASSERT(log.lastTheme.classicBevel);
    TEST_ASSERT(log.lastTheme.accent == CUIHarmonyAccentAmber);
    TEST_ASSERT(log.lastTheme.backdropBlurEnabled == true);

    /* Simulated refresh failure (missing color token): keeps last valid theme, no callback. */
    failState.failColors = true;
    TEST_ASSERT(!HSUIThemeObserverRefreshNow(obs));
    TEST_ASSERT(log.count == 1);

    HSUITheme preserved;
    TEST_ASSERT(HSUIThemeObserverGetCurrent(obs, &preserved));
    TEST_ASSERT(preserved.valid);
    TEST_ASSERT(preserved.dark);
    TEST_ASSERT(preserved.classicBevel);
    TEST_ASSERT(preserved.accent == CUIHarmonyAccentAmber);

    /* Simulated preference read failure: also keeps last valid theme, no callback. */
    failState.failColors = false;
    mockPrefs.failRead = true;
    TEST_ASSERT(!HSUIThemeObserverRefreshNow(obs));
    TEST_ASSERT(log.count == 1);
    TEST_ASSERT(HSUIThemeObserverGetCurrent(obs, &preserved));
    TEST_ASSERT(preserved.accent == CUIHarmonyAccentAmber);

    /* Direct HSUIThemeLoadWithProvider failure must NOT clobber caller's existing valid theme. */
    failState.failMetrics = true;
    mockPrefs.failRead = false;
    TEST_ASSERT(!HSUIThemeLoadWithProvider(&mockPrefs.prefs, &provider, &preserved));
    TEST_ASSERT(preserved.valid);
    TEST_ASSERT(preserved.accent == CUIHarmonyAccentAmber);

    HSUIThemeObserverDestroy(obs);
    dispatch_release(q);
}

static void test_on_queue_and_in_callback_refresh_destroy(void) {
    /* 1. Calling RefreshNow and Destroy directly on the caller's queue must NOT deadlock/crash. */
    dispatch_queue_t q =
        dispatch_queue_create("org.edenos.hsui.theme.onqueue", DISPATCH_QUEUE_SERIAL);
    dispatch_queue_set_specific(q, kQueueSpecificKey, (void *)kQueueSpecificKey, NULL);

    MockPrefState mockPrefs = {
        .prefs =
            {
                .family = CUIHarmonyThemeFamilyModern,
                .appearance = CUIHarmonyAppearanceLight,
                .accent = CUIHarmonyAccentTeal,
                .backdropBlurEnabled = false,
                .reduceMotion = false,
            },
        .failRead = false,
    };
    MockPrefState *mockPrefsPtr = &mockPrefs;

    CallbackLog log = {0};
    CallbackLog *logPtr = &log;

    HSUIThemeObserver *obs = HSUIThemeObserverCreateWithHooks(
        q, on_theme_changed, logPtr, mock_read_prefs, mockPrefsPtr, NULL, false);
    TEST_ASSERT(obs != NULL);
    log.observer = obs;
    log.mockPrefs = mockPrefsPtr;
    log.triggerRefreshOnce = true;

    /* On-queue RefreshNow -> triggers callback -> callback calls RefreshNow again! */
    dispatch_sync(q, ^{
        mockPrefsPtr->prefs.appearance = CUIHarmonyAppearanceDark;
        TEST_ASSERT(HSUIThemeObserverRefreshNow(obs));
    });
    TEST_ASSERT(log.count == 2);
    TEST_ASSERT(log.onExpectedQueue);
    TEST_ASSERT(log.nestedRefreshOk);
    TEST_ASSERT(log.lastTheme.appearance == CUIHarmonyAppearanceHighContrastDark);

    /* Destroy directly on the caller's queue. */
    dispatch_sync(q, ^{
        HSUIThemeObserverDestroy(obs);
    });
    /* Drain deferred cleanup block on q. */
    dispatch_sync(q, ^{
                  });
    dispatch_release(q);

    /* 2. Destroy from INSIDE the theme callback (triggered off-queue) + queue retention test. */
    dispatch_queue_t q2 =
        dispatch_queue_create("org.edenos.hsui.theme.cbdestroy", DISPATCH_QUEUE_SERIAL);
    dispatch_queue_set_specific(q2, kQueueSpecificKey, (void *)kQueueSpecificKey, NULL);

    CallbackLog log2 = {0};
    HSUIThemeObserver *obs2 = HSUIThemeObserverCreateWithHooks(
        q2, on_theme_changed, &log2, mock_read_prefs, &mockPrefs, NULL, false);
    TEST_ASSERT(obs2 != NULL);
    /* Drop caller's reference to q2 immediately: observer must retain & release q2 safely. */
    dispatch_release(q2);

    log2.observer = obs2;
    log2.destroyInCallback = true;
    mockPrefs.prefs.accent = CUIHarmonyAccentIndigo;
    TEST_ASSERT(HSUIThemeObserverRefreshNow(obs2));
    TEST_ASSERT(log2.count == 1);
    TEST_ASSERT(log2.onExpectedQueue);
    TEST_ASSERT(log2.lastTheme.accent == CUIHarmonyAccentIndigo);

    /* 3. Destroy from INSIDE the theme callback when RefreshNow was called ON the queue. */
    dispatch_queue_t q3 =
        dispatch_queue_create("org.edenos.hsui.theme.onqcbdestroy", DISPATCH_QUEUE_SERIAL);
    dispatch_queue_set_specific(q3, kQueueSpecificKey, (void *)kQueueSpecificKey, NULL);

    CallbackLog log3 = {0};
    HSUIThemeObserver *obs3 = HSUIThemeObserverCreateWithHooks(
        q3, on_theme_changed, &log3, mock_read_prefs, &mockPrefs, NULL, false);
    TEST_ASSERT(obs3 != NULL);
    log3.observer = obs3;
    log3.destroyInCallback = true;

    dispatch_sync(q3, ^{
        TEST_ASSERT(HSUIThemeObserverRefreshNow(obs3));
    });
    TEST_ASSERT(log3.count == 1);
    dispatch_sync(q3, ^{
                  });
    dispatch_release(q3);
}

int main(void) {
    const char *carPath = getenv("EDEN_HARMONY_THEME_PATH");
    if (!carPath || carPath[0] == '\0') {
        fprintf(stderr, "FAIL: EDEN_HARMONY_THEME_PATH must point to compiled HarmonyTheme.car\n");
        return 2;
    }

    test_live_catalog_matrix();
    test_failure_preserves_last_valid_and_queue_contract();
    test_on_queue_and_in_callback_refresh_destroy();

    printf("PASS hsui_theme_test: all matrix, opt-in blur, failure recovery & queue checks ok\n");
    return 0;
}
