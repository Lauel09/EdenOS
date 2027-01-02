/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */

#include "HLSStyle.h"

#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <CoreFoundation/CoreFoundation.h>
#include <CoreUI/HarmonyTheme.h>
#include <SkyLight/SkyLight.h>

static const HLSStyleOps *const kHLSStyles[] = {
    &kHLSStyleModern,
    &kHLSStyleClassic,
};

const HLSStyleOps *HLSStyleResolve(const char *styleName) {
    if (styleName && styleName[0] != '\0') {
        for (size_t i = 0; i < sizeof(kHLSStyles) / sizeof(kHLSStyles[0]); ++i) {
            if (strcmp(kHLSStyles[i]->name, styleName) == 0) {
                return kHLSStyles[i];
            }
        }
    }
    return &kHLSStyleModern;
}

static int hls_read_theme_id_from_plist(const char *path, char *outId, size_t outCap) {
    if (!path || !outId || outCap < 2)
        return 0;

    FILE *fp = fopen(path, "rb");
    if (!fp)
        return 0;
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return 0;
    }
    long sz = ftell(fp);
    if (sz <= 0 || sz > 262144) {
        fclose(fp);
        return 0;
    }
    if (fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return 0;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) {
        fclose(fp);
        return 0;
    }
    size_t n = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    if (n != (size_t)sz) {
        free(buf);
        return 0;
    }

    CFDataRef data =
        CFDataCreateWithBytesNoCopy(kCFAllocatorDefault, buf, (CFIndex)sz, kCFAllocatorNull);
    if (!data) {
        free(buf);
        return 0;
    }
    CFPropertyListRef plist = CFPropertyListCreateWithData(kCFAllocatorDefault, data,
                                                           kCFPropertyListImmutable, NULL, NULL);
    CFRelease(data);
    free(buf);
    if (!plist)
        return 0;

    int found = 0;
    if (CFGetTypeID(plist) == CFDictionaryGetTypeID()) {
        CFDictionaryRef dict = (CFDictionaryRef)plist;
        CFTypeRef val = CFDictionaryGetValue(dict, CFSTR("ThemeId"));
        if (val && CFGetTypeID(val) == CFStringGetTypeID()) {
            if (CFStringGetCString((CFStringRef)val, outId, (CFIndex)outCap,
                                   kCFStringEncodingUTF8) &&
                outId[0] != '\0') {
                found = 1;
            }
        }
        if (!found) {
            CFTypeRef fam = CFDictionaryGetValue(dict, CFSTR("ThemeFamily"));
            if (fam && CFGetTypeID(fam) == CFNumberGetTypeID()) {
                int32_t v = 0;
                if (CFNumberGetValue((CFNumberRef)fam, kCFNumberSInt32Type, &v)) {
                    const char *id = CUIHarmonyThemeIdFromLegacyFamily(
                        (v == 1) ? CUIHarmonyThemeFamilyClassic : CUIHarmonyThemeFamilyModern);
                    snprintf(outId, outCap, "%s", id);
                    found = 1;
                }
            } else if (fam && CFGetTypeID(fam) == CFStringGetTypeID()) {
                if (CFStringGetCString((CFStringRef)fam, outId, (CFIndex)outCap,
                                       kCFStringEncodingUTF8) &&
                    outId[0] != '\0') {
                    found = 1;
                }
            }
        }
    }
    CFRelease(plist);
    return found;
}

const HLSStyleOps *HLSResolveStyleForUser(uint32_t cid, const char *username, char *outThemeId,
                                          size_t themeIdCap, char *outStyleName,
                                          size_t styleNameCap) {
    char requested[64] = "";

    /* 1. Prefer live SkyLightServer Harmony preferences when available (captures
     * immediate theme switches made during an active session before lock). */
    if (cid != 0) {
        SLHarmonyPreferences hp;
        memset(&hp, 0, sizeof(hp));
        if (SLSGetHarmonyPreferences((CGSConnectionID)cid, &hp) == kSLSErrorSuccess) {
            if (hp.theme_id[0] != '\0') {
                snprintf(requested, sizeof(requested), "%s", hp.theme_id);
            } else if (hp.theme_family == SLHarmonyThemeClassic) {
                snprintf(requested, sizeof(requested), "classic");
            }
        }
    }

    /* 2. At pre-session Login Screen boot (or if SkyLightServer still has default
     * modern before user agents push preferences), read the user's persisted
     * org.edenos.Harmony.plist directly. */
    if (requested[0] == '\0' || strcmp(requested, "modern") == 0) {
        char home[384] = "";
        if (username && username[0] != '\0') {
            struct passwd pwd, *res = NULL;
            char pwbuf[4096];
            if (getpwnam_r(username, &pwd, pwbuf, sizeof(pwbuf), &res) == 0 && res != NULL &&
                res->pw_dir && res->pw_dir[0] != '\0') {
                snprintf(home, sizeof(home), "%s", res->pw_dir);
                if (res->pw_uid != 0 && strcmp(home, "/var/root") == 0) {
                    snprintf(home, sizeof(home), "/Users/%s", username);
                }
            }
            if (home[0] == '\0')
                snprintf(home, sizeof(home), "/Users/%s", username);
        }
        char user_plist[512];
        char plist_id[64] = "";
        int got_plist = 0;
        if (home[0] != '\0') {
            snprintf(user_plist, sizeof(user_plist),
                     "%s/Library/Preferences/org.edenos.Harmony.plist", home);
            got_plist = hls_read_theme_id_from_plist(user_plist, plist_id, sizeof(plist_id));
        }
        if (!got_plist) {
            got_plist = hls_read_theme_id_from_plist(
                "/Library/Preferences/org.edenos.Harmony.plist", plist_id, sizeof(plist_id));
        }
        if (got_plist && plist_id[0] != '\0') {
            snprintf(requested, sizeof(requested), "%s", plist_id);
        }
    }

    char resolved_id[64] = "modern";
    (void)CUIHarmonyThemeResolveId(requested[0] ? requested : "modern", resolved_id,
                                   sizeof(resolved_id));

    char style_name[32] = "modern";
    if (!CUIHarmonyThemeGetStyleForId(resolved_id, "loginScreen.style", style_name,
                                      sizeof(style_name))) {
        snprintf(style_name, sizeof(style_name), "modern");
    }

    if (outThemeId && themeIdCap > 0) {
        snprintf(outThemeId, themeIdCap, "%s", resolved_id);
    }
    if (outStyleName && styleNameCap > 0) {
        snprintf(outStyleName, styleNameCap, "%s", style_name);
    }

    return HLSStyleResolve(style_name);
}
