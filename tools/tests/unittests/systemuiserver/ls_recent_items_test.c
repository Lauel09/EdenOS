/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit test for the shared LaunchServices Recent Items store used by the
 * Eden menu (apps + documents, newest first, deduplicated, bounded, missing
 * paths dropped on read, Clear Menu).
 */

#include <CoreFoundation/CoreFoundation.h>

#include <assert.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void LSRecentItemsAddApplication(CFStringRef path);
void LSRecentItemsAddDocument(CFStringRef path);
CFArrayRef LSRecentItemsCopyApplications(void);
CFArrayRef LSRecentItemsCopyDocuments(void);
void LSRecentItemsClear(void);

static CFStringRef cfstr(const char *s) {
    return CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingUTF8);
}

static void cf_to_cstr(CFStringRef s, char *out, size_t out_sz) {
    assert(s != NULL);
    assert(CFStringGetCString(s, out, (CFIndex)out_sz, kCFStringEncodingUTF8));
}

static void add_cstr_path(void (*fn)(CFStringRef), const char *path) {
    CFStringRef s = cfstr(path);
    assert(s != NULL);
    fn(s);
    CFRelease(s);
}

static void make_dir(const char *path) {
    assert(mkdir(path, 0700) == 0);
}

static void make_empty_file(const char *path) {
    int fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, 0600);
    assert(fd >= 0);
    close(fd);
}

static void assert_array_is(CFArrayRef arr, const char *const *want, int want_count) {
    assert(arr != NULL);
    assert(CFArrayGetCount(arr) == want_count);
    for (int i = 0; i < want_count; i++) {
        char got[1024];
        cf_to_cstr((CFStringRef)CFArrayGetValueAtIndex(arr, i), got, sizeof(got));
        if (strcmp(got, want[i]) != 0) {
            fprintf(stderr, "index %d: got '%s' expected '%s'\n", i, got, want[i]);
            assert(0);
        }
    }
}

int main(void) {
    char tmpl[] = "/tmp/eden-lsrecent.XXXXXX";
    char *tmp_root = mkdtemp(tmpl);
    assert(tmp_root != NULL);
    char root[PATH_MAX];
    assert(realpath(tmp_root, root) != NULL);

    char lib[512];
    snprintf(lib, sizeof(lib), "%s/Library/Preferences", root);
    /* Let the API create Library/Preferences itself. */
    assert(setenv("HOME", root, 1) == 0);

    char apps_dir[512], docs_dir[512], exec_path[1024], app_a[512], app_b[512];
    char exec_a[1024], doc_1[512], doc_2[512], doc_missing[512];
    snprintf(apps_dir, sizeof(apps_dir), "%s/Applications", root);
    snprintf(docs_dir, sizeof(docs_dir), "%s/Documents", root);
    make_dir(apps_dir);
    make_dir(docs_dir);

    /* App A is recorded through its bundle directory; app B through its
     * executable path so the /Contents/MacOS/... suffix is stripped. */
    snprintf(app_a, sizeof(app_a), "%s/Alpha.app", apps_dir);
    snprintf(exec_path, sizeof(exec_path), "%s/Contents/MacOS/Alpha", app_a);
    char macos[512], contents[512];
    snprintf(contents, sizeof(contents), "%s/Contents", app_a);
    snprintf(macos, sizeof(macos), "%s/Contents/MacOS", app_a);
    make_dir(app_a);
    make_dir(contents);
    make_dir(macos);
    make_empty_file(exec_path);

    snprintf(app_b, sizeof(app_b), "%s/Beta.app", apps_dir);
    make_dir(app_b);
    snprintf(exec_a, sizeof(exec_a), "%s/Contents/MacOS/Beta", app_b);
    snprintf(contents, sizeof(contents), "%s/Contents", app_b);
    snprintf(macos, sizeof(macos), "%s/Contents/MacOS", app_b);
    make_dir(contents);
    make_dir(macos);
    make_empty_file(exec_a);

    snprintf(doc_1, sizeof(doc_1), "%s/one.txt", docs_dir);
    snprintf(doc_2, sizeof(doc_2), "%s/two.txt", docs_dir);
    snprintf(doc_missing, sizeof(doc_missing), "%s/missing.txt", docs_dir);
    make_empty_file(doc_1);
    make_empty_file(doc_2);

    /* Empty store. */
    CFArrayRef arr = LSRecentItemsCopyApplications();
    assert_array_is(arr, NULL, 0);
    CFRelease(arr);
    arr = LSRecentItemsCopyDocuments();
    assert_array_is(arr, NULL, 0);
    CFRelease(arr);

    /* Add one of each; nullptr and empty input are ignored. */
    LSRecentItemsAddApplication(NULL);
    LSRecentItemsAddDocument(NULL);
    add_cstr_path(LSRecentItemsAddApplication, "");
    add_cstr_path(LSRecentItemsAddDocument, "");
    add_cstr_path(LSRecentItemsAddDocument, doc_missing);
    add_cstr_path(LSRecentItemsAddApplication, app_a);
    add_cstr_path(LSRecentItemsAddDocument, doc_1);

    const char *want_apps[] = {app_a};
    const char *want_docs[] = {doc_1};
    arr = LSRecentItemsCopyApplications();
    assert_array_is(arr, want_apps, 1);
    CFRelease(arr);
    arr = LSRecentItemsCopyDocuments();
    assert_array_is(arr, want_docs, 1);
    CFRelease(arr);

    /* Newest first, duplicates move to front, executable path normalizes. */
    add_cstr_path(LSRecentItemsAddApplication, exec_a);
    add_cstr_path(LSRecentItemsAddApplication, app_a);
    const char *want_apps2[] = {app_a, app_b};
    arr = LSRecentItemsCopyApplications();
    assert_array_is(arr, want_apps2, 2);
    CFRelease(arr);

    add_cstr_path(LSRecentItemsAddDocument, doc_2);
    add_cstr_path(LSRecentItemsAddDocument, doc_1);
    const char *want_docs2[] = {doc_1, doc_2};
    arr = LSRecentItemsCopyDocuments();
    assert_array_is(arr, want_docs2, 2);
    CFRelease(arr);

    /* Missing files are filtered on read, not returned as stale entries. */
    assert(unlink(doc_2) == 0);
    const char *want_docs3[] = {doc_1};
    arr = LSRecentItemsCopyDocuments();
    assert_array_is(arr, want_docs3, 1);
    CFRelease(arr);
    assert(unlink(doc_1) == 0);
    arr = LSRecentItemsCopyDocuments();
    assert_array_is(arr, NULL, 0);
    CFRelease(arr);

    /* Cap: at most 10 applications, newest first. */
    char paths[12][512];
    char names[12][64];
    for (int i = 0; i < 12; i++) {
        snprintf(paths[i], sizeof(paths[i]), "%s/App%02d.app", apps_dir, i);
        make_dir(paths[i]);
        add_cstr_path(LSRecentItemsAddApplication, paths[i]);
    }
    const char *want_cap[10];
    for (int i = 0; i < 10; i++) {
        snprintf(names[i], sizeof(names[i]), "%s", paths[11 - i]);
        want_cap[i] = names[i];
    }
    arr = LSRecentItemsCopyApplications();
    assert_array_is(arr, want_cap, 10);
    CFRelease(arr);

    /* Clear Menu removes both kinds. */
    add_cstr_path(LSRecentItemsAddDocument, doc_1);
    LSRecentItemsClear();
    arr = LSRecentItemsCopyApplications();
    assert_array_is(arr, NULL, 0);
    CFRelease(arr);
    arr = LSRecentItemsCopyDocuments();
    assert_array_is(arr, NULL, 0);
    CFRelease(arr);

    /* Dataset lives under HOME/Library/Preferences/org.edenos.RecentItems.list. */
    char list_path[600];
    snprintf(list_path, sizeof(list_path), "%s/org.edenos.RecentItems.list", lib);
    assert(access(list_path, F_OK) == 0);

    printf("[PASS] ls_recent_items_store\n");
    printf("PASS: ls_recent_items_test\n");
    return 0;
}
