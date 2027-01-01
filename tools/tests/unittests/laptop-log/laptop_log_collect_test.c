/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * laptop_log_collect_test.c -- Host test for eden-laptop-log collection of
 * crash reports from every /Users folder and the /tmp/dock.log tail (issue #414).
 */
#define main eden_laptop_log_main
#include "../../../../tools/laptop-log/eden-laptop-log.c"
#undef main

#include <limits.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, bool ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

static bool read_text(const char *path, char *buf, size_t cap) {
    FILE *fp = fopen(path, "r");
    if (!fp)
        return false;
    size_t len = fread(buf, 1, cap - 1, fp);
    fclose(fp);
    buf[len] = '\0';
    return true;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s <boot-log-out>\n", argv[0]);
        return 2;
    }
    const char *out_path = argv[1];
    save_current_boot_log(out_path, "test-ro", 1, "/tmp/eden-laptop-log-no-klog");

    static char buf[1024 * 1024];
    static char buf2[1024 * 1024];
    if (!read_text(out_path, buf, sizeof(buf))) {
        fprintf(stderr, "cannot read %s\n", out_path);
        return 2;
    }

    check("notes_user_crash_report", strstr(buf, "USER_EDEN_MARKER") != NULL);
    check("other_user_crash_report", strstr(buf, "USER_ALICE_MARKER") != NULL);

    const char *new_report =
        strstr(buf, "/Users/eden/Library/Logs/DiagnosticReports/abort-test.ips");
    const char *old_report = strstr(buf, "/Library/Logs/DiagnosticReports/old-11.ips");
    check("newest_user_report_sorted_first",
          new_report != NULL && old_report != NULL && new_report < old_report);
    check("old_report_limit_applies_after_sort", strstr(buf, "OLD_LIBRARY_MARKER_11") != NULL &&
                                                     strstr(buf, "OLD_LIBRARY_MARKER_00") == NULL);

    check("dock_log_tail_present", strstr(buf, "DOCK_LAST_LINE") != NULL);
    check("dock_log_head_trimmed", strstr(buf, "DOCK_FIRST_LINE") == NULL);

    check("symlink_report_file_skipped", strstr(buf, "PRIVATE_FILE_MARKER") == NULL);
    check("symlink_user_folder_skipped", strstr(buf, "LINKED_FOLDER_MARKER") == NULL);
    check("symlink_diag_folder_skipped", strstr(buf, "LINKED_DIAG_MARKER") == NULL);
    check("named_pipe_report_skipped", strstr(buf, "named-pipe.ips") == NULL);

    char private_dock[PATH_MAX];
    char out2[PATH_MAX];
    snprintf(private_dock, sizeof(private_dock), "%s.private", EDEN_DOCK_LOG_PATH);
    snprintf(out2, sizeof(out2), "%s.link", out_path);
    bool dock_symlink_skipped = false;
    if (unlink(EDEN_DOCK_LOG_PATH) == 0 && symlink(private_dock, EDEN_DOCK_LOG_PATH) == 0) {
        save_current_boot_log(out2, "test-ro", 2, "/tmp/eden-laptop-log-no-klog");
        if (read_text(out2, buf2, sizeof(buf2))) {
            dock_symlink_skipped = strstr(buf2, "DOCK_LINK_SECRET_MARKER") == NULL &&
                                   strstr(buf2, "DOCK_LAST_LINE") == NULL;
        }
        remove(out2);
    }
    check("symlink_dock_log_skipped", dock_symlink_skipped);

    static char buf3[1024 * 1024];
    char fifo_dock[PATH_MAX];
    char out3[PATH_MAX];
    snprintf(fifo_dock, sizeof(fifo_dock), "%s.fifo", EDEN_DOCK_LOG_PATH);
    snprintf(out3, sizeof(out3), "%s.fifo", out_path);
    bool dock_pipe_skipped = false;
    if (unlink(EDEN_DOCK_LOG_PATH) == 0 && rename(fifo_dock, EDEN_DOCK_LOG_PATH) == 0) {
        save_current_boot_log(out3, "test-ro", 3, "/tmp/eden-laptop-log-no-klog");
        if (read_text(out3, buf3, sizeof(buf3))) {
            dock_pipe_skipped = strstr(buf3, "DOCK_LAST_LINE") == NULL &&
                                strstr(buf3, "DOCK_LINK_SECRET_MARKER") == NULL;
        }
        remove(out3);
    }
    check("named_pipe_dock_log_skipped", dock_pipe_skipped);

    /* Verify Desktop screenshot sync to EDENUSB/Screenshots (idempotent + symlink-safe). */
    char ss_desktop[PATH_MAX];
    char ss_file[PATH_MAX];
    char ss_other[PATH_MAX];
    char ss_symlink[PATH_MAX];
    char ss_usb[PATH_MAX];
    char ss_usb_file[PATH_MAX];
    char ss_usb_other[PATH_MAX];
    char ss_usb_symlink[PATH_MAX];
    snprintf(ss_desktop, sizeof(ss_desktop), "%s/eden/Desktop", EDEN_USERS_DIR);
    mkdir(ss_desktop, 0755);
    snprintf(ss_file, sizeof(ss_file), "%s/Screenshot 2026-01-15 at 14.30.00.png", ss_desktop);
    snprintf(ss_other, sizeof(ss_other), "%s/notes.txt", ss_desktop);
    snprintf(ss_symlink, sizeof(ss_symlink), "%s/Screenshot 2026-01-15 at 14.30.01.png", ss_desktop);
    snprintf(ss_usb, sizeof(ss_usb), "%s.usb", out_path);
    mkdir(ss_usb, 0755);
    {
        FILE *sf = fopen(ss_file, "wb");
        if (sf) {
            fwrite("PNGDATA1234", 1, 11, sf);
            fclose(sf);
        }
        FILE *of = fopen(ss_other, "wb");
        if (of) {
            fwrite("ignore-me", 1, 9, of);
            fclose(of);
        }
        (void)symlink(ss_file, ss_symlink);
    }
    int first_copied = sync_screenshots_to_usb(ss_usb);
    int second_copied = sync_screenshots_to_usb(ss_usb);
    snprintf(ss_usb_file, sizeof(ss_usb_file),
             "%s/Screenshots/Screenshot 2026-01-15 at 14.30.00.png", ss_usb);
    snprintf(ss_usb_other, sizeof(ss_usb_other), "%s/Screenshots/notes.txt", ss_usb);
    snprintf(ss_usb_symlink, sizeof(ss_usb_symlink),
             "%s/Screenshots/Screenshot 2026-01-15 at 14.30.01.png", ss_usb);
    char ss_read[32] = {0};
    struct stat st_other, st_sym;
    check("screenshot_sync_copies_png",
          first_copied == 1 && read_text(ss_usb_file, ss_read, sizeof(ss_read)) &&
              strcmp(ss_read, "PNGDATA1234") == 0);
    check("screenshot_sync_idempotent", second_copied == 0);
    check("screenshot_sync_ignores_non_screenshot", stat(ss_usb_other, &st_other) != 0);
    check("screenshot_sync_skips_symlink", lstat(ss_usb_symlink, &st_sym) != 0);
    remove(ss_usb_file);
    snprintf(ss_usb_other, sizeof(ss_usb_other), "%s/Screenshots", ss_usb);
    rmdir(ss_usb_other);
    rmdir(ss_usb);

    remove(out_path);
    printf("CHECKS=%d\nFAILS=%d\nLAPTOP-LOG-COLLECT-PROBE-DONE\n", g_checks, g_fails);
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
