/* SPDX-License-Identifier: MPL-2.0 */
/*
 * privacy_defaults_test.c -- Host ASan/UBSan tier0 guard for EdenOS
 * Freedom / Privacy-first / Opt-in-by-default invariants:
 *   1. Kernel ktrace wheel access defaults OFF (ktrace_allow_wheel = 0).
 *   2. Local AI daemon (org.edenos.modeld.plist) is strictly on-demand
 *      (RunAtLoad=false, KeepAlive=false).
 *   3. SystemSettings Harmony privacy toggles default OFF (BOOL enabled = NO)
 *      for LocalAI, LocationServices, DiagnosticsTelemetry, and CloudSync.
 *   4. tools/tests/apitests/ stays strictly macOS-clean (no Eden-only headers).
 */

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "eden/EdenDiag.h"

static char *read_entire_file(const char *path) {
    FILE *fp = fopen(path, "rb");
    EDEN_ASSERT_MSG(fp != NULL, "failed to open expected source-of-truth file");
    EDEN_ASSERT(fseek(fp, 0, SEEK_END) == 0);
    long len = ftell(fp);
    EDEN_ASSERT(len >= 0 && len < 32 * 1024 * 1024);
    EDEN_ASSERT(fseek(fp, 0, SEEK_SET) == 0);

    char *buf = (char *)malloc((size_t)len + 1);
    EDEN_ASSERT(buf != NULL);
    size_t nread = fread(buf, 1, (size_t)len, fp);
    fclose(fp);
    EDEN_ASSERT(nread == (size_t)len);
    buf[len] = '\0';
    return buf;
}

static void check_ktrace_default_off(void) {
    char *src = read_entire_file("Kernel/xnu/bsd/kern/kern_ktrace.c");
    EDEN_ASSERT_MSG(strstr(src, "static int ktrace_allow_wheel = 0;") != NULL,
                    "kern.ktrace.allow_wheel must default to 0 (opt-in only)");
    free(src);
    printf("CHECK freedom_ktrace_allow_wheel_default_off: ok\n");
}

static void check_modeld_not_run_at_load(void) {
    char *plist = read_entire_file("SystemLibrary/LaunchDaemons/org.edenos.modeld.plist");
    const char *run_at_load = strstr(plist, "<key>RunAtLoad</key>");
    EDEN_ASSERT_MSG(run_at_load != NULL, "org.edenos.modeld.plist must declare RunAtLoad");
    const char *false_after_run = strstr(run_at_load, "<false/>");
    const char *next_key_after_run = strstr(run_at_load + 20, "<key>");
    EDEN_ASSERT_MSG(false_after_run != NULL &&
                        (next_key_after_run == NULL || false_after_run < next_key_after_run),
                    "org.edenos.modeld.plist RunAtLoad must be <false/>");

    const char *keep_alive = strstr(plist, "<key>KeepAlive</key>");
    EDEN_ASSERT_MSG(keep_alive != NULL, "org.edenos.modeld.plist must declare KeepAlive");
    const char *false_after_keep = strstr(keep_alive, "<false/>");
    const char *next_key_after_keep = strstr(keep_alive + 20, "<key>");
    EDEN_ASSERT_MSG(false_after_keep != NULL &&
                        (next_key_after_keep == NULL || false_after_keep < next_key_after_keep),
                    "org.edenos.modeld.plist KeepAlive must be <false/>");

    free(plist);
    printf("CHECK freedom_modeld_on_demand_only: ok\n");
}

static void check_system_settings_privacy_defaults(void) {
    char *src = read_entire_file("CoreServices/SystemSettings/SSBackend.m");
    const char *helper = strstr(src, "- (BOOL)_harmonyOptInBoolForKey:(CFStringRef)key");
    EDEN_ASSERT_MSG(helper != NULL, "SSBackend.m must define _harmonyOptInBoolForKey:");
    const char *default_no = strstr(helper, "BOOL enabled = NO;");
    const char *setter = strstr(helper, "- (BOOL)_setHarmonyOptInBool:");
    EDEN_ASSERT_MSG(default_no != NULL && setter != NULL && default_no < setter,
                    "_harmonyOptInBoolForKey: must default BOOL enabled = NO");

    EDEN_ASSERT_MSG(strstr(src, "CFSTR(\"EnableLocalAI\")") != NULL,
                    "EnableLocalAI opt-in key must exist");
    EDEN_ASSERT_MSG(strstr(src, "CFSTR(\"EnableLocationServices\")") != NULL,
                    "EnableLocationServices opt-in key must exist");
    EDEN_ASSERT_MSG(strstr(src, "CFSTR(\"EnableDiagnosticsTelemetry\")") != NULL,
                    "EnableDiagnosticsTelemetry opt-in key must exist");
    EDEN_ASSERT_MSG(strstr(src, "CFSTR(\"EnableCloudSync\")") != NULL,
                    "EnableCloudSync opt-in key must exist");
    free(src);
    printf("CHECK freedom_system_settings_opt_in_off: ok\n");
}

static void scan_apitests_clean(const char *dir_path) {
    DIR *dir = opendir(dir_path);
    EDEN_ASSERT_MSG(dir != NULL, "failed to open tools/tests/apitests");
    struct dirent *ent = NULL;
    while ((ent = readdir(dir)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        char child[1024];
        int n = snprintf(child, sizeof(child), "%s/%s", dir_path, ent->d_name);
        EDEN_ASSERT(n > 0 && (size_t)n < sizeof(child));

        struct stat st;
        if (stat(child, &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            scan_apitests_clean(child);
            continue;
        }
        const char *ext = strrchr(ent->d_name, '.');
        if (ext != NULL && (strcmp(ext, ".c") == 0 || strcmp(ext, ".m") == 0 ||
                            strcmp(ext, ".mm") == 0 || strcmp(ext, ".h") == 0)) {
            char *src = read_entire_file(child);
            EDEN_ASSERT_MSG(strstr(src, "eden/HarmonyMetrics.h") == NULL,
                            "apitests must remain macOS-clean (no eden/HarmonyMetrics.h)");
            EDEN_ASSERT_MSG(strstr(src, "eden/EdenDiag.h") == NULL,
                            "apitests must remain macOS-clean (no eden/EdenDiag.h)");
            free(src);
        }
    }
    closedir(dir);
}

int main(void) {
    check_ktrace_default_off();
    check_modeld_not_run_at_load();
    check_system_settings_privacy_defaults();
    scan_apitests_clean("tools/tests/apitests");
    printf("CHECK freedom_apitests_macos_clean: ok\n");
    EDEN_LOG_INFO("FREEDOM",
                  "privacy_defaults_test passed (all opt-in defaults OFF, apitests clean)");
    return 0;
}
