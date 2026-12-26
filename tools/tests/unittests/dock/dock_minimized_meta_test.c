/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockMinimizedMeta.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct mock_fs {
    pid_t pid;
    const char *exec_path;
    const char *existing_paths[8];
} mock_fs_t;

static int mock_pidpath(pid_t pid, char *buf, size_t buf_sz, void *ctx) {
    const mock_fs_t *fs = (const mock_fs_t *)ctx;
    if (!fs || pid != fs->pid || !fs->exec_path || !fs->exec_path[0])
        return 0;
    int n = snprintf(buf, buf_sz, "%s", fs->exec_path);
    return (n > 0 && (size_t)n < buf_sz) ? n : 0;
}

static bool mock_exists(const char *path, void *ctx) {
    const mock_fs_t *fs = (const mock_fs_t *)ctx;
    if (!fs || !path)
        return false;
    for (size_t i = 0; i < 8; i++) {
        if (fs->existing_paths[i] && strcmp(fs->existing_paths[i], path) == 0)
            return true;
    }
    return false;
}

static void test_extract_app_bundle_from_exec_path(void) {
    char bundle[256];
    char app[64];

    assert(dock_extract_app_bundle_from_exec_path(
        "/Applications/Alacritty.app/Contents/MacOS/alacritty", bundle, sizeof(bundle), app,
        sizeof(app)));
    assert(strcmp(bundle, "/Applications/Alacritty.app") == 0);
    assert(strcmp(app, "Alacritty") == 0);

    assert(dock_extract_app_bundle_from_exec_path(
        "/System/Applications/System Settings.app/Contents/MacOS/System Settings", bundle,
        sizeof(bundle), app, sizeof(app)));
    assert(strcmp(bundle, "/System/Applications/System Settings.app") == 0);
    assert(strcmp(app, "System Settings") == 0);

    assert(dock_extract_app_bundle_from_exec_path("/System/Library/CoreServices/Atlas.app", bundle,
                                                  sizeof(bundle), app, sizeof(app)));
    assert(strcmp(bundle, "/System/Library/CoreServices/Atlas.app") == 0);
    assert(strcmp(app, "Atlas") == 0);

    /* Non-bundle Unix binary returns false and leaves outputs empty. */
    assert(!dock_extract_app_bundle_from_exec_path("/usr/bin/python3", bundle, sizeof(bundle), app,
                                                   sizeof(app)));
    assert(bundle[0] == '\0');
    assert(app[0] == '\0');
    printf("PASS test_extract_app_bundle_from_exec_path\n");
}

static void test_unpinned_only_window_minimized_pidpath(void) {
    mock_fs_t fs;
    memset(&fs, 0, sizeof(fs));
    fs.pid = 777;
    fs.exec_path = "/usr/local/Applications/Hex Fiend.app/Contents/MacOS/Hex Fiend";
    fs.existing_paths[0] = "/usr/local/Applications/Hex Fiend.app";

    char bundle[256];
    char app[64];
    char label[128];

    /* Unpinned app whose only window is minimized (wi->app_name empty, document title set). */
    assert(dock_resolve_minimized_bundle_path(777, "", "firmware.bin", mock_pidpath, mock_exists,
                                              &fs, bundle, sizeof(bundle), app, sizeof(app)));
    assert(strcmp(bundle, "/usr/local/Applications/Hex Fiend.app") == 0);
    assert(strcmp(app, "Hex Fiend") == 0);

    dock_format_minimized_label("firmware.bin", app, label, sizeof(label));
    assert(strcmp(label, "firmware.bin \xe2\x80\x94 Hex Fiend") == 0);
    printf("PASS test_unpinned_only_window_minimized_pidpath\n");
}

static void test_csd_empty_title_and_core_services_fallback(void) {
    mock_fs_t fs;
    memset(&fs, 0, sizeof(fs));
    fs.pid = 888;
    fs.exec_path = "/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas";
    fs.existing_paths[0] = "/System/Library/CoreServices/Atlas.app";

    char bundle[256];
    char app[64];
    char label[128];

    /* CSD AppKit window with empty wi->title -> resolves real bundle & app name. */
    assert(dock_resolve_minimized_bundle_path(888, "", "", mock_pidpath, mock_exists, &fs, bundle,
                                              sizeof(bundle), app, sizeof(app)));
    assert(strcmp(bundle, "/System/Library/CoreServices/Atlas.app") == 0);
    assert(strcmp(app, "Atlas") == 0);

    dock_format_minimized_label("", app, label, sizeof(label));
    assert(strcmp(label, "Atlas") == 0);

    /* Even when pidpath is unavailable (pid=0), standard CoreServices / usr/local/share search works. */
    mock_fs_t fs2;
    memset(&fs2, 0, sizeof(fs2));
    fs2.existing_paths[0] = "/System/Library/CoreServices/Atlas.app";
    assert(dock_resolve_minimized_bundle_path(0, "Atlas", "", mock_pidpath, mock_exists, &fs2,
                                              bundle, sizeof(bundle), app, sizeof(app)));
    assert(strcmp(bundle, "/System/Library/CoreServices/Atlas.app") == 0);
    assert(strcmp(app, "Atlas") == 0);
    printf("PASS test_csd_empty_title_and_core_services_fallback\n");
}

static void test_document_title_and_dedup_and_fallback(void) {
    char label[128];

    /* Document window owned by Alacritty -> "README.md — Alacritty". */
    dock_format_minimized_label("README.md", "Alacritty", label, sizeof(label));
    assert(strcmp(label, "README.md \xe2\x80\x94 Alacritty") == 0);

    /* Window title already containing app name -> no duplicate suffix. */
    dock_format_minimized_label("System Settings", "System Settings", label, sizeof(label));
    assert(strcmp(label, "System Settings") == 0);

    dock_format_minimized_label("alacritty - zsh", "Alacritty", label, sizeof(label));
    assert(strcmp(label, "alacritty - zsh") == 0);

    /* Title only -> title. */
    dock_format_minimized_label("Notes", "", label, sizeof(label));
    assert(strcmp(label, "Notes") == 0);

    /* App only (whitespace title) -> app. */
    dock_format_minimized_label("   ", "Pulse", label, sizeof(label));
    assert(strcmp(label, "Pulse") == 0);

    /* Both empty -> "Window". */
    dock_format_minimized_label("", "", label, sizeof(label));
    assert(strcmp(label, "Window") == 0);
    dock_format_minimized_label(NULL, "  \t ", label, sizeof(label));
    assert(strcmp(label, "Window") == 0);
    printf("PASS test_document_title_and_dedup_and_fallback\n");
}

int main(void) {
    test_extract_app_bundle_from_exec_path();
    test_unpinned_only_window_minimized_pidpath();
    test_csd_empty_title_and_core_services_fallback();
    test_document_title_and_dedup_and_fallback();
    printf("ALL dock_minimized_meta_test PASSED\n");
    return 0;
}
