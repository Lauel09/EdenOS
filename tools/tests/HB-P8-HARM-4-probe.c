/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-HARM-4-probe.c -- Live Harmony theme/accent/blur driver & verifier
 * for the P8-HARM-4 EdenOS brand & visual critique gate.
 *
 * Usage:
 *   HB-P8-HARM-4-probe set <modern|classic> <dark:0|1> <accent:0..5> <blur:0|1>
 *   HB-P8-HARM-4-probe query
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <notify.h>
#include <CoreFoundation/CoreFoundation.h>
#include "SkyLight/SkyLight.h"

extern int SLSSetAppearanceMode(CGSConnectionID cid, int darkMode);

static const char *accent_name(uint32_t acc)
{
    switch (acc) {
        case 0u: return "Teal";
        case 1u: return "Sage";
        case 2u: return "Amber";
        case 3u: return "Terracotta";
        case 4u: return "Indigo";
        case 5u: return "Graphite";
        default: return "Teal";
    }
}

static void write_harmony_prefs(uint32_t family, int dark, uint32_t accent, uint32_t blur)
{
    CFStringRef domain = CFSTR("org.edenos.Harmony");
    CFStringRef famStr = (family == 1u) ? CFSTR("Classic") : CFSTR("Modern");
    CFStringRef accStr = CFStringCreateWithCString(kCFAllocatorDefault, accent_name(accent), kCFStringEncodingUTF8);
    CFPreferencesSetValue(CFSTR("ThemeFamily"), famStr, domain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (accStr) {
        CFPreferencesSetValue(CFSTR("AccentColor"), accStr, domain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
        CFRelease(accStr);
    }
    CFPreferencesSetValue(CFSTR("EnableBackdropBlur"),
                          blur ? kCFBooleanTrue : kCFBooleanFalse,
                          domain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(domain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);

    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"),
                          dark ? (CFTypeRef)CFSTR("Dark") : NULL,
                          kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
}

int main(int argc, char **argv)
{
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid == 0) {
        fprintf(stderr, "P8-HARM4-PROBE FAIL: SLSMainConnectionID() == 0\n");
        return 1;
    }

    if (argc >= 2 && strcmp(argv[1], "query") == 0) {
        SLHarmonyPreferences p;
        SLHarmonyCompositorState st;
        memset(&p, 0, sizeof(p));
        memset(&st, 0, sizeof(st));
        SLSError ep = SLSGetHarmonyPreferences(cid, &p);
        SLSError es = SLSGetHarmonyCompositorState(cid, &st);
        if (ep != kSLSErrorSuccess || es != kSLSErrorSuccess) {
            fprintf(stderr, "P8-HARM4-PROBE FAIL: query ep=%d es=%d\n", (int)ep, (int)es);
            return 1;
        }
        printf("P8-HARM4-STATE family=%u accent=%u blur=%u cache_bytes=%llu cache_limit=%llu\n",
               p.theme_family, p.accent_color, p.enable_backdrop_blur,
               (unsigned long long)st.blur_cache_bytes,
               (unsigned long long)st.blur_cache_cap_bytes);
        return 0;
    }

    if (argc < 6 || strcmp(argv[1], "set") != 0) {
        fprintf(stderr, "Usage: %s set <modern|classic> <dark:0|1> <accent:0..5> <blur:0|1>\n", argv[0]);
        return 2;
    }

    uint32_t family = (strcasecmp(argv[2], "classic") == 0) ? 1u : 0u;
    int dark = atoi(argv[3]) ? 1 : 0;
    uint32_t accent = (uint32_t)atoi(argv[4]);
    if (accent > 5u) accent = 0u;
    uint32_t blur = atoi(argv[5]) ? 1u : 0u;

    write_harmony_prefs(family, dark, accent, blur);
    (void)SLSSetAppearanceMode(cid, dark);

    SLHarmonyPreferences req;
    memset(&req, 0, sizeof(req));
    req.mask = SLHarmonyPrefThemeFamily | SLHarmonyPrefAccentColor | SLHarmonyPrefBackdropBlur;
    req.theme_family = family;
    req.accent_color = accent;
    req.enable_backdrop_blur = blur;
    SLSError rc = kSLSErrorFailure;
    for (int attempt = 0; attempt < 4; attempt++) {
        rc = SLSSetHarmonyPreferences(cid, &req);
        if (rc == kSLSErrorSuccess) break;
        usleep(300000);
    }
    if (rc != kSLSErrorSuccess) {
        fprintf(stderr, "P8-HARM4-PROBE FAIL: SLSSetHarmonyPreferences rc=%d\n", (int)rc);
        return 1;
    }

    notify_post("org.edenos.harmony.themeChanged");
    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterPostNotification(
            dist, CFSTR("AppleInterfaceThemeChangedNotification"),
            NULL, NULL, true);
    }

    usleep(250000);

    SLHarmonyPreferences got;
    SLHarmonyCompositorState st;
    memset(&got, 0, sizeof(got));
    memset(&st, 0, sizeof(st));
    SLSError gp = kSLSErrorFailure, gs = kSLSErrorFailure;
    for (int attempt = 0; attempt < 4; attempt++) {
        gp = SLSGetHarmonyPreferences(cid, &got);
        gs = SLSGetHarmonyCompositorState(cid, &st);
        if (gp == kSLSErrorSuccess && gs == kSLSErrorSuccess) break;
        usleep(300000);
    }
    if (gp != kSLSErrorSuccess || gs != kSLSErrorSuccess) {
        fprintf(stderr, "P8-HARM4-PROBE FAIL: verify query failed gp=%d gs=%d\n", (int)gp, (int)gs);
        return 1;
    }

    int fail = 0;
    if (got.theme_family != family) {
        fprintf(stderr, "P8-HARM4-PROBE FAIL: family mismatch got=%u want=%u\n", got.theme_family, family);
        fail = 1;
    }
    if (got.accent_color != accent) {
        fprintf(stderr, "P8-HARM4-PROBE FAIL: accent mismatch got=%u want=%u\n", got.accent_color, accent);
        fail = 1;
    }
    if ((got.enable_backdrop_blur ? 1u : 0u) != blur) {
        fprintf(stderr, "P8-HARM4-PROBE FAIL: blur mismatch got=%u want=%u\n", got.enable_backdrop_blur, blur);
        fail = 1;
    }
    if ((blur == 0 || family == SLHarmonyThemeClassic) && st.blur_cache_bytes != 0) {
        fprintf(stderr, "P8-HARM4-PROBE FAIL: blur OFF or Classic but blur_cache_bytes=%llu != 0\n",
                (unsigned long long)st.blur_cache_bytes);
        fail = 1;
    }
    if (blur == 1 && st.blur_cache_cap_bytes > 0 && st.blur_cache_bytes > st.blur_cache_cap_bytes) {
        fprintf(stderr, "P8-HARM4-PROBE FAIL: blur_cache_bytes=%llu > limit=%llu\n",
                (unsigned long long)st.blur_cache_bytes,
                (unsigned long long)st.blur_cache_cap_bytes);
        fail = 1;
    }

    printf("P8-HARM4-STATE family=%u dark=%d accent=%u blur=%u cache_bytes=%llu cache_limit=%llu ok=%d\n",
           got.theme_family, dark, got.accent_color, got.enable_backdrop_blur,
           (unsigned long long)st.blur_cache_bytes,
           (unsigned long long)st.blur_cache_cap_bytes, fail ? 0 : 1);
    return fail;
}
