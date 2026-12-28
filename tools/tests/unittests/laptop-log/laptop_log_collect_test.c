/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: OpenCode
 * Contributor email: opencode@edenos.local
 * Year: 2026
 * laptop_log_collect_test.c -- Host test for eden-laptop-log collection of
 * crash reports from every /Users folder and the /tmp/dock.log tail (issue #414).
 */
#define main eden_laptop_log_main
#include "../../../../tools/laptop-log/eden-laptop-log.c"
#undef main

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, bool ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s <boot-log-out>\n", argv[0]);
        return 2;
    }
    const char *out_path = argv[1];
    save_current_boot_log(out_path, "test-ro", 1, "/tmp/eden-laptop-log-no-klog");

    FILE *fp = fopen(out_path, "r");
    if (!fp) {
        fprintf(stderr, "cannot read %s\n", out_path);
        return 2;
    }
    static char buf[1024 * 1024];
    size_t len = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[len] = '\0';

    check("notes_user_crash_report", strstr(buf, "USER_EDEN_MARKER") != NULL);
    check("other_user_crash_report", strstr(buf, "USER_ALICE_MARKER") != NULL);
    check("dock_log_tail_present", strstr(buf, "DOCK_LAST_LINE") != NULL);
    check("dock_log_head_trimmed", strstr(buf, "DOCK_FIRST_LINE") == NULL);

    remove(out_path);
    printf("CHECKS=%d\nFAILS=%d\nLAPTOP-LOG-COLLECT-PROBE-DONE\n", g_checks, g_fails);
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
