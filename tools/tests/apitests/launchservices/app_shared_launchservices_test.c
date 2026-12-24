/* SPDX-License-Identifier: MPL-2.0
 *
 * app_shared_launchservices_test.c
 * Host-first differential parity probe for APP-SHARED-LAUNCHSERVICES-1
 * (CoreServices/LaunchServices + LSSharedFileList APIs imported by
 *  Firefox, VLC, VSCodium, iTerm2, and Transmission).
 */

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, int got, int expected) {
    g_checks++;
    printf("CHECK %s: %d\n", key, got);
    if (got != expected) {
        fprintf(stderr, "FAIL %s: got=%d expected=%d\n", key, got, expected);
        g_fails++;
    }
}

static void check_str_ci(const char *key, const char *got, const char *expected) {
    const char *safe = (got != NULL) ? got : "(null)";
    int match = (strcasecmp(safe, expected) == 0) ? 1 : 0;

    g_checks++;
    printf("CHECK %s: %d\n", key, match);
    if (!match) {
        fprintf(stderr, "FAIL %s: got='%s' expected_ci='%s'\n", key, safe, expected);
        g_fails++;
    }
}

static void check_cfstr_ci(const char *key, CFStringRef s, const char *expected) {
    char buf[512];

    if (s == NULL) {
        check_str_ci(key, NULL, expected);
        return;
    }
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        check_str_ci(key, "<non-utf8>", expected);
        return;
    }
    check_str_ci(key, buf, expected);
}

static int cfarray_contains_cfstr_ci(CFArrayRef arr, const char *needle) {
    if (arr == NULL || needle == NULL)
        return 0;
    CFIndex n = CFArrayGetCount(arr);
    for (CFIndex i = 0; i < n; i++) {
        CFTypeRef v = CFArrayGetValueAtIndex(arr, i);
        if (v == NULL || CFGetTypeID(v) != CFStringGetTypeID())
            continue;
        char buf[512];
        if (CFStringGetCString((CFStringRef)v, buf, sizeof(buf), kCFStringEncodingUTF8)) {
            if (strcasecmp(buf, needle) == 0)
                return 1;
        }
    }
    return 0;
}

static int url_matches_path(CFURLRef url, const char *expected_path) {
    if (url == NULL || expected_path == NULL)
        return 0;
    char canon_expected[PATH_MAX];
    const char *want = realpath(expected_path, canon_expected) ? canon_expected : expected_path;
    char buf[PATH_MAX];
    if (!CFURLGetFileSystemRepresentation(url, true, (UInt8 *)buf, sizeof(buf)))
        return 0;
    char canon_got[PATH_MAX];
    const char *got = realpath(buf, canon_got) ? canon_got : buf;
    return strcmp(got, want) == 0 ? 1 : 0;
}

static int cfarray_contains_path(CFArrayRef arr, const char *expected_path) {
    if (arr == NULL || expected_path == NULL)
        return 0;
    CFIndex n = CFArrayGetCount(arr);
    for (CFIndex i = 0; i < n; i++) {
        CFTypeRef v = CFArrayGetValueAtIndex(arr, i);
        if (v == NULL || CFGetTypeID(v) != CFURLGetTypeID())
            continue;
        if (url_matches_path((CFURLRef)v, expected_path))
            return 1;
    }
    return 0;
}

static int write_text_file(const char *path, const char *content, mode_t mode) {
    FILE *fp = fopen(path, "wb");
    if (fp == NULL)
        return -1;
    size_t len = strlen(content);
    size_t nw = fwrite(content, 1, len, fp);
    fclose(fp);
    if (nw != len)
        return -1;
    if (chmod(path, mode) != 0)
        return -1;
    return 0;
}

static void cleanup_app_bundle(const char *app_path, const char *exec_name) {
    char p[PATH_MAX];

    snprintf(p, sizeof(p), "%s/Contents/MacOS/%s", app_path, exec_name);
    unlink(p);
    snprintf(p, sizeof(p), "%s/Contents/MacOS", app_path);
    rmdir(p);
    snprintf(p, sizeof(p), "%s/Contents/Info.plist", app_path);
    unlink(p);
    snprintf(p, sizeof(p), "%s/Contents", app_path);
    rmdir(p);
    rmdir(app_path);
}

static void cleanup_tree(const char *root) {
    char p[PATH_MAX];

    snprintf(p, sizeof(p), "%s/EdenProbe.app", root);
    cleanup_app_bundle(p, "EdenProbe");
    snprintf(p, sizeof(p), "%s/EdenProbeAlt.app", root);
    cleanup_app_bundle(p, "EdenProbeAlt");

    snprintf(p, sizeof(p), "%s/sample.edenlsprobe", root);
    unlink(p);
    snprintf(p, sizeof(p), "%s/other.edenlsother", root);
    unlink(p);
    snprintf(p, sizeof(p), "%s/plain.txt", root);
    unlink(p);
    snprintf(p, sizeof(p), "%s/.hidden.txt", root);
    unlink(p);
    snprintf(p, sizeof(p), "%s/link.txt", root);
    unlink(p);
    snprintf(p, sizeof(p), "%s/subdir", root);
    rmdir(p);
    rmdir(root);
}

static int create_app_bundle(const char *app_path, const char *bundle_id, const char *app_name,
                             const char *sig) {
    char p[PATH_MAX];
    char plist[2048];

    if (mkdir(app_path, 0755) != 0 && errno != EEXIST)
        return -1;
    snprintf(p, sizeof(p), "%s/Contents", app_path);
    if (mkdir(p, 0755) != 0 && errno != EEXIST)
        return -1;
    snprintf(p, sizeof(p), "%s/Contents/MacOS", app_path);
    if (mkdir(p, 0755) != 0 && errno != EEXIST)
        return -1;

    int n = snprintf(plist, sizeof(plist),
                     "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                     "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                     "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                     "<plist version=\"1.0\">\n"
                     "<dict>\n"
                     "  <key>CFBundleIdentifier</key>\n"
                     "  <string>%s</string>\n"
                     "  <key>CFBundleName</key>\n"
                     "  <string>%s</string>\n"
                     "  <key>CFBundleExecutable</key>\n"
                     "  <string>%s</string>\n"
                     "  <key>CFBundlePackageType</key>\n"
                     "  <string>APPL</string>\n"
                     "  <key>CFBundleSignature</key>\n"
                     "  <string>%s</string>\n"
                     "  <key>CFBundleVersion</key>\n"
                     "  <string>1.0</string>\n"
                     "  <key>CFBundleShortVersionString</key>\n"
                     "  <string>1.0</string>\n"
                     "  <key>CFBundleDocumentTypes</key>\n"
                     "  <array>\n"
                     "    <dict>\n"
                     "      <key>CFBundleTypeName</key>\n"
                     "      <string>Eden LS Probe Document</string>\n"
                     "      <key>CFBundleTypeRole</key>\n"
                     "      <string>Editor</string>\n"
                     "      <key>CFBundleTypeExtensions</key>\n"
                     "      <array>\n"
                     "        <string>edenlsprobe</string>\n"
                     "      </array>\n"
                     "    </dict>\n"
                     "  </array>\n"
                     "  <key>CFBundleURLTypes</key>\n"
                     "  <array>\n"
                     "    <dict>\n"
                     "      <key>CFBundleURLName</key>\n"
                     "      <string>org.edenos.lsprobe.url</string>\n"
                     "      <key>CFBundleURLSchemes</key>\n"
                     "      <array>\n"
                     "        <string>x-eden-ls-probe</string>\n"
                     "      </array>\n"
                     "    </dict>\n"
                     "  </array>\n"
                     "</dict>\n"
                     "</plist>\n",
                     bundle_id, app_name, app_name, sig);
    if (n <= 0 || (size_t)n >= sizeof(plist))
        return -1;

    snprintf(p, sizeof(p), "%s/Contents/Info.plist", app_path);
    if (write_text_file(p, plist, 0644) != 0)
        return -1;

    snprintf(p, sizeof(p), "%s/Contents/MacOS/%s", app_path, app_name);
    if (write_text_file(p, "#!/bin/sh\nexit 0\n", 0755) != 0)
        return -1;

    return 0;
}

static int create_probe_fixture(char *root_out, size_t root_cap, char *app1_out, size_t app1_cap,
                                char *app2_out, size_t app2_cap) {
    char p[PATH_MAX];

    snprintf(root_out, root_cap, "/tmp/eden-ls-probe-%d", (int)getpid());
    if (mkdir(root_out, 0755) != 0 && errno != EEXIST)
        return -1;

    snprintf(app1_out, app1_cap, "%s/EdenProbe.app", root_out);
    if (create_app_bundle(app1_out, "org.edenos.lsprobe.testapp", "EdenProbe", "EDNP") != 0)
        return -1;

    snprintf(app2_out, app2_cap, "%s/EdenProbeAlt.app", root_out);
    if (create_app_bundle(app2_out, "org.edenos.lsprobe.altapp", "EdenProbeAlt", "EDNA") != 0)
        return -1;

    snprintf(p, sizeof(p), "%s/sample.edenlsprobe", root_out);
    if (write_text_file(p, "probe\n", 0644) != 0)
        return -1;

    snprintf(p, sizeof(p), "%s/other.edenlsother", root_out);
    if (write_text_file(p, "other\n", 0644) != 0)
        return -1;

    snprintf(p, sizeof(p), "%s/plain.txt", root_out);
    if (write_text_file(p, "hello\n", 0644) != 0)
        return -1;

    snprintf(p, sizeof(p), "%s/.hidden.txt", root_out);
    if (write_text_file(p, "secret\n", 0644) != 0)
        return -1;

    snprintf(p, sizeof(p), "%s/link.txt", root_out);
    unlink(p);
    if (symlink("plain.txt", p) != 0)
        return -1;

    snprintf(p, sizeof(p), "%s/subdir", root_out);
    if (mkdir(p, 0755) != 0 && errno != EEXIST)
        return -1;

    return 0;
}

static void test_url_scheme_and_role_handlers(const char *app2_path) {
    CFStringRef null_str = NULL;

    /* Invalid / NULL arguments */
    check_int("scheme_set_null_scheme",
              LSSetDefaultHandlerForURLScheme(null_str, CFSTR("org.edenos.lsprobe.testapp")),
              paramErr);
    check_int("scheme_set_null_bid",
              LSSetDefaultHandlerForURLScheme(CFSTR("x-eden-ls-probe"), null_str), paramErr);
    check_int("scheme_set_empty_scheme",
              LSSetDefaultHandlerForURLScheme(CFSTR(""), CFSTR("org.edenos.lsprobe.testapp")),
              paramErr);

    CFStringRef null_got = LSCopyDefaultHandlerForURLScheme(null_str);
    check_int("scheme_copy_null", null_got == NULL ? 1 : 0, 1);
    if (null_got != NULL)
        CFRelease(null_got);

    CFStringRef empty_got = LSCopyDefaultHandlerForURLScheme(CFSTR(""));
    check_int("scheme_copy_empty", empty_got == NULL ? 1 : 0, 1);
    if (empty_got != NULL)
        CFRelease(empty_got);

    CFArrayRef all_null = LSCopyAllHandlersForURLScheme(null_str);
    check_int("scheme_copyall_null", all_null == NULL ? 1 : 0, 1);
    if (all_null != NULL)
        CFRelease(all_null);

    CFArrayRef all_unknown = LSCopyAllHandlersForURLScheme(CFSTR("x-eden-ls-nonexistent-9999"));
    check_int("scheme_copyall_unknown_null", all_unknown == NULL ? 1 : 0, 1);
    if (all_unknown != NULL)
        CFRelease(all_unknown);

    /* Round-trip scheme handler using unique scratch scheme */
    CFStringRef scratch_scheme = CFSTR("x-eden-ls-probe");
    CFStringRef scratch_scheme_upper = CFSTR("X-EDEN-LS-PROBE");
    CFStringRef bid1 = CFSTR("org.edenos.lsprobe.testapp");
    CFStringRef bid2 = CFSTR("org.edenos.lsprobe.altapp");
    CFStringRef prev_scheme = LSCopyDefaultHandlerForURLScheme(scratch_scheme);

    OSStatus st = LSSetDefaultHandlerForURLScheme(scratch_scheme, bid2);
    check_int("scheme_set_ok", st, noErr);

    CFStringRef got_scheme = LSCopyDefaultHandlerForURLScheme(scratch_scheme);
    check_cfstr_ci("scheme_copy_roundtrip", got_scheme, "org.edenos.lsprobe.altapp");
    if (got_scheme != NULL)
        CFRelease(got_scheme);

    CFStringRef got_scheme_upper = LSCopyDefaultHandlerForURLScheme(scratch_scheme_upper);
    check_cfstr_ci("scheme_copy_case_insensitive", got_scheme_upper, "org.edenos.lsprobe.altapp");
    if (got_scheme_upper != NULL)
        CFRelease(got_scheme_upper);

    CFArrayRef all_handlers = LSCopyAllHandlersForURLScheme(scratch_scheme);
    check_int("scheme_copyall_nonnull", all_handlers != NULL ? 1 : 0, 1);
    check_int("scheme_copyall_contains_bid",
              cfarray_contains_cfstr_ci(all_handlers, "org.edenos.lsprobe.altapp"), 1);
    if (all_handlers != NULL)
        CFRelease(all_handlers);

    /* Default application for scheme URL must honor LSSetDefaultHandlerForURLScheme */
    CFURLRef scheme_url =
        CFURLCreateWithString(kCFAllocatorDefault, CFSTR("x-eden-ls-probe://override"), NULL);
    CFErrorRef err = NULL;
    CFURLRef def_override = LSCopyDefaultApplicationURLForURL(scheme_url, kLSRolesAll, &err);
    check_int("defapp_scheme_override_match", url_matches_path(def_override, app2_path), 1);
    if (def_override != NULL)
        CFRelease(def_override);
    if (err != NULL) {
        CFRelease(err);
        err = NULL;
    }
    if (scheme_url != NULL)
        CFRelease(scheme_url);

    /* Restore previous scheme handler */
    if (prev_scheme != NULL) {
        (void)LSSetDefaultHandlerForURLScheme(scratch_scheme, prev_scheme);
        CFRelease(prev_scheme);
    }

    /* Role handler invalid arguments */
    check_int("role_set_null_uti",
              LSSetDefaultRoleHandlerForContentType(null_str, kLSRolesViewer, bid1), paramErr);
    check_int("role_set_null_bid",
              LSSetDefaultRoleHandlerForContentType(CFSTR("org.edenos.lsprobe.doc"), kLSRolesViewer,
                                                    null_str),
              paramErr);
    check_int("role_set_zero_role",
              LSSetDefaultRoleHandlerForContentType(CFSTR("org.edenos.lsprobe.doc"), 0, bid1),
              paramErr);

    CFStringRef role_null = LSCopyDefaultRoleHandlerForContentType(null_str, kLSRolesViewer);
    check_int("role_copy_null_uti", role_null == NULL ? 1 : 0, 1);
    if (role_null != NULL)
        CFRelease(role_null);

    CFStringRef role_empty = LSCopyDefaultRoleHandlerForContentType(CFSTR(""), kLSRolesViewer);
    check_int("role_copy_empty_uti", role_empty == NULL ? 1 : 0, 1);
    if (role_empty != NULL)
        CFRelease(role_empty);

    CFStringRef role_zero = LSCopyDefaultRoleHandlerForContentType(CFSTR("public.plain-text"), 0);
    check_int("role_copy_zero_role", role_zero == NULL ? 1 : 0, 1);
    if (role_zero != NULL)
        CFRelease(role_zero);

    /* Round-trip role handler on unique scratch UTI */
    CFStringRef scratch_uti = CFSTR("org.edenos.lsprobe.doc");
    CFStringRef prev_role = LSCopyDefaultRoleHandlerForContentType(scratch_uti, kLSRolesAll);

    st = LSSetDefaultRoleHandlerForContentType(scratch_uti, kLSRolesEditor, bid1);
    check_int("role_set_editor_ok", st, noErr);

    CFStringRef got_role = LSCopyDefaultRoleHandlerForContentType(scratch_uti, kLSRolesEditor);
    check_cfstr_ci("role_copy_editor_roundtrip", got_role, "org.edenos.lsprobe.testapp");
    if (got_role != NULL)
        CFRelease(got_role);

    CFStringRef got_role_all = LSCopyDefaultRoleHandlerForContentType(scratch_uti, kLSRolesAll);
    check_cfstr_ci("role_copy_all_matches_editor", got_role_all, "org.edenos.lsprobe.testapp");
    if (got_role_all != NULL)
        CFRelease(got_role_all);

    /* Setting kLSRolesAll must supersede prior kLSRolesEditor handler */
    st = LSSetDefaultRoleHandlerForContentType(scratch_uti, kLSRolesAll, bid2);
    check_int("role_set_all_ok", st, noErr);

    CFStringRef got_role_superseded =
        LSCopyDefaultRoleHandlerForContentType(scratch_uti, kLSRolesEditor);
    check_cfstr_ci("role_copy_editor_superseded_by_all", got_role_superseded,
                   "org.edenos.lsprobe.altapp");
    if (got_role_superseded != NULL)
        CFRelease(got_role_superseded);

    if (prev_role != NULL) {
        (void)LSSetDefaultRoleHandlerForContentType(scratch_uti, kLSRolesAll, prev_role);
        CFRelease(prev_role);
    }
}

static void test_app_discovery_and_item_info(const char *root, const char *app1_path,
                                             const char *app2_path) {
    CFURLRef null_url = NULL;
    CFStringRef null_str = NULL;
    Boolean *null_bool = NULL;
    const LSLaunchURLSpec *null_spec = NULL;
    LSItemInfoRecord info;

    CFURLRef http_url =
        CFURLCreateWithString(kCFAllocatorDefault, CFSTR("https://example.com"), NULL);

    /* LSRegisterURL invalid arguments */
    check_int("reg_null_url", LSRegisterURL(null_url, false), paramErr);
    check_int("reg_http_url", LSRegisterURL(http_url, false), paramErr);

    CFURLRef missing_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)"/tmp/eden-ls-definitely-does-not-exist-9999.app",
        (CFIndex)strlen("/tmp/eden-ls-definitely-does-not-exist-9999.app"), true);
    check_int("reg_missing_fnf", LSRegisterURL(missing_url, false), fnfErr);

    char path_buf[PATH_MAX];
    snprintf(path_buf, sizeof(path_buf), "%s/plain.txt", root);
    CFURLRef plain_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)path_buf, (CFIndex)strlen(path_buf), false);
    check_int("reg_notanapp_file", LSRegisterURL(plain_url, false), kLSNotAnApplicationErr);

    /* Register our scratch .app bundles */
    CFURLRef app1_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)app1_path, (CFIndex)strlen(app1_path), true);
    CFURLRef app2_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)app2_path, (CFIndex)strlen(app2_path), true);
    check_int("reg_app_ok", LSRegisterURL(app1_url, true), noErr);
    check_int("reg_app2_ok", LSRegisterURL(app2_url, true), noErr);

    /* LSCopyApplicationURLsForBundleIdentifier */
    CFErrorRef err = NULL;
    CFArrayRef bid_null = LSCopyApplicationURLsForBundleIdentifier(null_str, &err);
    check_int("bid_null_ret", bid_null == NULL ? 1 : 0, 1);
    check_int("bid_null_err_nonnull", err != NULL ? 1 : 0, 1);
    if (err != NULL) {
        check_int("bid_null_err_code", (int)CFErrorGetCode(err), paramErr);
        CFRelease(err);
        err = NULL;
    }

    CFArrayRef bid_empty = LSCopyApplicationURLsForBundleIdentifier(CFSTR(""), &err);
    check_int("bid_empty_ret", bid_empty == NULL ? 1 : 0, 1);
    check_int("bid_empty_err_nonnull", err != NULL ? 1 : 0, 1);
    if (err != NULL) {
        check_int("bid_empty_err_code", (int)CFErrorGetCode(err), paramErr);
        CFRelease(err);
        err = NULL;
    }

    CFArrayRef bid_missing =
        LSCopyApplicationURLsForBundleIdentifier(CFSTR("org.edenos.definitely.missing.9999"), &err);
    check_int("bid_missing_ret", bid_missing == NULL ? 1 : 0, 1);
    check_int("bid_missing_err_nonnull", err != NULL ? 1 : 0, 1);
    if (err != NULL) {
        check_int("bid_missing_err_code", (int)CFErrorGetCode(err), kLSApplicationNotFoundErr);
        CFRelease(err);
        err = NULL;
    }

    CFArrayRef bid_found =
        LSCopyApplicationURLsForBundleIdentifier(CFSTR("org.edenos.lsprobe.testapp"), &err);
    check_int("bid_found_nonnull", bid_found != NULL ? 1 : 0, 1);
    check_int("bid_found_contains_app", cfarray_contains_path(bid_found, app1_path), 1);
    check_int("bid_found_err_null", err == NULL ? 1 : 0, 1);
    if (bid_found != NULL)
        CFRelease(bid_found);
    if (err != NULL) {
        CFRelease(err);
        err = NULL;
    }

    /* LSCopyItemInfoForURL */
    check_int("iteminfo_null_url", LSCopyItemInfoForURL(null_url, kLSRequestAllInfo, &info),
              paramErr);
    check_int("iteminfo_null_out", LSCopyItemInfoForURL(app1_url, kLSRequestAllInfo, NULL),
              paramErr);
    check_int("iteminfo_missing_fnf", LSCopyItemInfoForURL(missing_url, kLSRequestAllInfo, &info),
              fnfErr);
    check_int("iteminfo_http_paramerr", LSCopyItemInfoForURL(http_url, kLSRequestAllInfo, &info),
              paramErr);

    /* Plain file */
    memset(&info, 0, sizeof(info));
    check_int("iteminfo_plain_ok", LSCopyItemInfoForURL(plain_url, kLSRequestAllInfo, &info),
              noErr);
    check_int("iteminfo_plain_is_plain", (info.flags & kLSItemInfoIsPlainFile) ? 1 : 0, 1);
    check_int("iteminfo_plain_not_container", (info.flags & kLSItemInfoIsContainer) ? 1 : 0, 0);
    check_int("iteminfo_plain_not_app", (info.flags & kLSItemInfoIsApplication) ? 1 : 0, 0);
    check_cfstr_ci("iteminfo_plain_ext", info.extension, "txt");
    if (info.extension != NULL)
        CFRelease(info.extension);

    /* Hidden file */
    snprintf(path_buf, sizeof(path_buf), "%s/.hidden.txt", root);
    CFURLRef hidden_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)path_buf, (CFIndex)strlen(path_buf), false);
    memset(&info, 0, sizeof(info));
    check_int("iteminfo_hidden_ok", LSCopyItemInfoForURL(hidden_url, kLSRequestAllFlags, &info),
              noErr);
    check_int("iteminfo_hidden_invisible", (info.flags & kLSItemInfoIsInvisible) ? 1 : 0, 1);
    check_int("iteminfo_hidden_no_ext_when_unrequested", info.extension == NULL ? 1 : 0, 1);
    if (hidden_url != NULL)
        CFRelease(hidden_url);

    /* Symlink */
    snprintf(path_buf, sizeof(path_buf), "%s/link.txt", root);
    CFURLRef link_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)path_buf, (CFIndex)strlen(path_buf), false);
    memset(&info, 0, sizeof(info));
    check_int("iteminfo_link_ok", LSCopyItemInfoForURL(link_url, kLSRequestAllFlags, &info), noErr);
    check_int("iteminfo_link_is_symlink", (info.flags & kLSItemInfoIsSymlink) ? 1 : 0, 1);
    check_int("iteminfo_link_is_alias", (info.flags & kLSItemInfoIsAliasFile) ? 1 : 0, 1);
    if (link_url != NULL)
        CFRelease(link_url);

    /* Directory */
    snprintf(path_buf, sizeof(path_buf), "%s/subdir", root);
    CFURLRef dir_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)path_buf, (CFIndex)strlen(path_buf), true);
    memset(&info, 0, sizeof(info));
    check_int("iteminfo_dir_ok", LSCopyItemInfoForURL(dir_url, kLSRequestAllInfo, &info), noErr);
    check_int("iteminfo_dir_is_container", (info.flags & kLSItemInfoIsContainer) ? 1 : 0, 1);
    check_int("iteminfo_dir_not_package", (info.flags & kLSItemInfoIsPackage) ? 1 : 0, 0);
    check_int("iteminfo_dir_not_plain", (info.flags & kLSItemInfoIsPlainFile) ? 1 : 0, 0);
    if (info.extension != NULL)
        CFRelease(info.extension);

    /* .app bundle */
    memset(&info, 0, sizeof(info));
    check_int("iteminfo_app_ok", LSCopyItemInfoForURL(app1_url, kLSRequestAllInfo, &info), noErr);
    check_int("iteminfo_app_is_app", (info.flags & kLSItemInfoIsApplication) ? 1 : 0, 1);
    check_int("iteminfo_app_is_package", (info.flags & kLSItemInfoIsPackage) ? 1 : 0, 1);
    check_int("iteminfo_app_is_container", (info.flags & kLSItemInfoIsContainer) ? 1 : 0, 1);
    check_cfstr_ci("iteminfo_app_ext", info.extension, "app");
    if (info.extension != NULL)
        CFRelease(info.extension);

    /* LSCanURLAcceptURL */
    Boolean accepts = false;
    check_int("canaccept_null_item",
              LSCanURLAcceptURL(null_url, app1_url, kLSRolesAll, kLSAcceptDefault, &accepts),
              paramErr);
    check_int("canaccept_null_target",
              LSCanURLAcceptURL(plain_url, null_url, kLSRolesAll, kLSAcceptDefault, &accepts),
              paramErr);
    check_int("canaccept_null_out",
              LSCanURLAcceptURL(plain_url, app1_url, kLSRolesAll, kLSAcceptDefault, null_bool),
              paramErr);
    check_int("canaccept_http_target",
              LSCanURLAcceptURL(plain_url, http_url, kLSRolesAll, kLSAcceptDefault, &accepts),
              paramErr);

    snprintf(path_buf, sizeof(path_buf), "%s/sample.edenlsprobe", root);
    CFURLRef sample_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)path_buf, (CFIndex)strlen(path_buf), false);
    accepts = false;
    check_int("canaccept_doc_ok",
              LSCanURLAcceptURL(sample_url, app1_url, kLSRolesAll, kLSAcceptDefault, &accepts),
              noErr);
    check_int("canaccept_doc_true", accepts ? 1 : 0, 1);

    snprintf(path_buf, sizeof(path_buf), "%s/other.edenlsother", root);
    CFURLRef other_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)path_buf, (CFIndex)strlen(path_buf), false);
    accepts = true;
    check_int("canaccept_other_ok",
              LSCanURLAcceptURL(other_url, app1_url, kLSRolesAll, kLSAcceptDefault, &accepts),
              noErr);
    check_int("canaccept_other_false", accepts ? 1 : 0, 0);

    CFURLRef scheme_url =
        CFURLCreateWithString(kCFAllocatorDefault, CFSTR("x-eden-ls-probe://hello"), NULL);
    accepts = false;
    check_int("canaccept_scheme_ok",
              LSCanURLAcceptURL(scheme_url, app1_url, kLSRolesAll, kLSAcceptDefault, &accepts),
              noErr);
    check_int("canaccept_scheme_true", accepts ? 1 : 0, 1);

    /* LSCopyApplicationURLsForURL & LSCopyDefaultApplicationURLForURL */
    CFArrayRef apps_for_null = LSCopyApplicationURLsForURL(null_url, kLSRolesAll);
    check_int("appsforurl_null", apps_for_null == NULL ? 1 : 0, 1);
    if (apps_for_null != NULL)
        CFRelease(apps_for_null);

    CFArrayRef apps_for_doc = LSCopyApplicationURLsForURL(sample_url, kLSRolesAll);
    check_int("appsforurl_doc_nonnull", apps_for_doc != NULL ? 1 : 0, 1);
    check_int("appsforurl_doc_contains_app", cfarray_contains_path(apps_for_doc, app1_path), 1);
    if (apps_for_doc != NULL)
        CFRelease(apps_for_doc);

    CFArrayRef apps_for_scheme = LSCopyApplicationURLsForURL(scheme_url, kLSRolesAll);
    check_int("appsforurl_scheme_nonnull", apps_for_scheme != NULL ? 1 : 0, 1);
    check_int("appsforurl_scheme_contains_app", cfarray_contains_path(apps_for_scheme, app1_path),
              1);
    if (apps_for_scheme != NULL)
        CFRelease(apps_for_scheme);

    CFURLRef def_null = LSCopyDefaultApplicationURLForURL(null_url, kLSRolesAll, &err);
    check_int("defapp_null_ret", def_null == NULL ? 1 : 0, 1);
    check_int("defapp_null_err_nonnull", err != NULL ? 1 : 0, 1);
    if (err != NULL) {
        check_int("defapp_null_err_code", (int)CFErrorGetCode(err), paramErr);
        CFRelease(err);
        err = NULL;
    }

    CFURLRef unknown_scheme_url = CFURLCreateWithString(
        kCFAllocatorDefault, CFSTR("x-eden-ls-nonexistent-9999://test"), NULL);
    CFURLRef def_unknown = LSCopyDefaultApplicationURLForURL(unknown_scheme_url, kLSRolesAll, &err);
    check_int("defapp_unknown_ret", def_unknown == NULL ? 1 : 0, 1);
    check_int("defapp_unknown_err_nonnull", err != NULL ? 1 : 0, 1);
    if (err != NULL) {
        check_int("defapp_unknown_err_code", (int)CFErrorGetCode(err), kLSApplicationNotFoundErr);
        CFRelease(err);
        err = NULL;
    }
    if (unknown_scheme_url != NULL)
        CFRelease(unknown_scheme_url);

    CFURLRef def_scheme = LSCopyDefaultApplicationURLForURL(scheme_url, kLSRolesAll, &err);
    check_int("defapp_scheme_nonnull", def_scheme != NULL ? 1 : 0, 1);
    check_int("defapp_scheme_err_null", err == NULL ? 1 : 0, 1);
    if (def_scheme != NULL)
        CFRelease(def_scheme);
    if (err != NULL) {
        CFRelease(err);
        err = NULL;
    }

    /* LSOpenFromURLSpec — null/invalid validation ONLY (do NOT launch GUI apps) */
    check_int("open_null_spec", LSOpenFromURLSpec(null_spec, NULL), paramErr);

    LSLaunchURLSpec spec;
    memset(&spec, 0, sizeof(spec));
    check_int("open_empty_spec", LSOpenFromURLSpec(&spec, NULL), paramErr);

    CFArrayRef empty_arr = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    spec.itemURLs = empty_arr;
    check_int("open_empty_items", LSOpenFromURLSpec(&spec, NULL), paramErr);
    if (empty_arr != NULL)
        CFRelease(empty_arr);

    memset(&spec, 0, sizeof(spec));
    spec.appURL = missing_url;
    check_int("open_missing_app", LSOpenFromURLSpec(&spec, NULL), fnfErr);

    memset(&spec, 0, sizeof(spec));
    spec.appURL = http_url;
    check_int("open_http_app", LSOpenFromURLSpec(&spec, NULL), paramErr);

    if (scheme_url != NULL)
        CFRelease(scheme_url);
    if (other_url != NULL)
        CFRelease(other_url);
    if (sample_url != NULL)
        CFRelease(sample_url);
    if (dir_url != NULL)
        CFRelease(dir_url);
    if (plain_url != NULL)
        CFRelease(plain_url);
    if (app2_url != NULL)
        CFRelease(app2_url);
    if (app1_url != NULL)
        CFRelease(app1_url);
    if (missing_url != NULL)
        CFRelease(missing_url);
    if (http_url != NULL)
        CFRelease(http_url);
}

static void test_shared_file_list(const char *app1_path, const char *app2_path) {
    CFURLRef null_url = NULL;
    LSSharedFileListItemRef null_item = NULL;

    /* Constants non-NULL */
    check_int("sfl_const_login_items", kLSSharedFileListSessionLoginItems != NULL ? 1 : 0, 1);
    check_int("sfl_const_hidden", kLSSharedFileListLoginItemHidden != NULL ? 1 : 0, 1);
    check_int("sfl_const_before_first", kLSSharedFileListItemBeforeFirst != NULL ? 1 : 0, 1);
    check_int("sfl_const_last", kLSSharedFileListItemLast != NULL ? 1 : 0, 1);

    /* Valid login items list */
    LSSharedFileListRef list =
        LSSharedFileListCreate(kCFAllocatorDefault, kLSSharedFileListSessionLoginItems, NULL);
    check_int("sfl_create_login_nonnull", list != NULL ? 1 : 0, 1);
    if (list == NULL)
        return;

    /* CFType retain/release lifecycle */
    CFTypeID list_tid = CFGetTypeID(list);
    check_int("sfl_list_tid_nonzero", list_tid != 0 ? 1 : 0, 1);
    CFRetain(list);
    CFRelease(list);

    /* Snapshot before insert */
    UInt32 seed0 = 0;
    CFArrayRef snap0 = LSSharedFileListCopySnapshot(list, &seed0);
    check_int("sfl_snap0_nonnull", snap0 != NULL ? 1 : 0, 1);
    CFIndex count0 = (snap0 != NULL) ? CFArrayGetCount(snap0) : -1;
    if (snap0 != NULL)
        CFRelease(snap0);

    /* Invalid insert / remove / resolve / property */
    CFURLRef app1_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)app1_path, (CFIndex)strlen(app1_path), true);
    CFURLRef app2_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)app2_path, (CFIndex)strlen(app2_path), true);

    LSSharedFileListItemRef bad_ins = LSSharedFileListInsertItemURL(
        list, kLSSharedFileListItemLast, NULL, NULL, null_url, NULL, NULL);
    check_int("sfl_insert_null_url", bad_ins == NULL ? 1 : 0, 1);
    if (bad_ins != NULL)
        CFRelease(bad_ins);

    CFErrorRef err = NULL;
    CFURLRef bad_res = LSSharedFileListItemCopyResolvedURL(null_item, 0, &err);
    check_int("sfl_resolve_null_item", bad_res == NULL ? 1 : 0, 1);
    if (bad_res != NULL)
        CFRelease(bad_res);
    if (err != NULL) {
        CFRelease(err);
        err = NULL;
    }

    CFTypeRef bad_prop =
        LSSharedFileListItemCopyProperty(null_item, kLSSharedFileListLoginItemHidden);
    check_int("sfl_prop_null_item", bad_prop == NULL ? 1 : 0, 1);
    if (bad_prop != NULL)
        CFRelease(bad_prop);

    check_int("sfl_remove_null_item", LSSharedFileListItemRemove(list, null_item), paramErr);

    /* Insert item1 at Last with Hidden = true */
    const void *keys[1] = {kLSSharedFileListLoginItemHidden};
    const void *vals[1] = {kCFBooleanTrue};
    CFDictionaryRef props =
        CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 1, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);

    LSSharedFileListItemRef item1 = LSSharedFileListInsertItemURL(
        list, kLSSharedFileListItemLast, CFSTR("EdenProbe"), NULL, app1_url, props, NULL);
    if (props != NULL)
        CFRelease(props);
    check_int("sfl_insert_ok", item1 != NULL ? 1 : 0, 1);

    if (item1 != NULL) {
        check_int("sfl_item_tid_nonzero", CFGetTypeID(item1) != 0 ? 1 : 0, 1);
        CFRetain(item1);
        CFRelease(item1);

        /* Snapshot after insert */
        UInt32 seed1 = 0;
        CFArrayRef snap1 = LSSharedFileListCopySnapshot(list, &seed1);
        check_int("sfl_snap1_nonnull", snap1 != NULL ? 1 : 0, 1);
        CFIndex count1 = (snap1 != NULL) ? CFArrayGetCount(snap1) : -1;
        check_int("sfl_snap1_grew", count1 >= count0 + 1 ? 1 : 0, 1);
        check_int("sfl_seed_changed_on_insert", seed1 != seed0 ? 1 : 0, 1);
        if (snap1 != NULL)
            CFRelease(snap1);

        /* Resolve URL */
        CFURLRef resolved = LSSharedFileListItemCopyResolvedURL(
            item1, kLSSharedFileListNoUserInteraction | kLSSharedFileListDoNotMountVolumes, &err);
        check_int("sfl_resolve_nonnull", resolved != NULL ? 1 : 0, 1);
        check_int("sfl_resolve_path_match", url_matches_path(resolved, app1_path), 1);
        if (resolved != NULL)
            CFRelease(resolved);
        if (err != NULL) {
            CFRelease(err);
            err = NULL;
        }

        /* Property readback */
        CFTypeRef hidden_val =
            LSSharedFileListItemCopyProperty(item1, kLSSharedFileListLoginItemHidden);
        check_int("sfl_prop_hidden_nonnull", hidden_val != NULL ? 1 : 0, 1);
        check_int("sfl_prop_hidden_true",
                  (hidden_val != NULL && CFGetTypeID(hidden_val) == CFBooleanGetTypeID() &&
                   CFBooleanGetValue((CFBooleanRef)hidden_val))
                      ? 1
                      : 0,
                  1);
        if (hidden_val != NULL)
            CFRelease(hidden_val);

        CFTypeRef unknown_prop =
            LSSharedFileListItemCopyProperty(item1, CFSTR("org.edenos.unknown.prop"));
        check_int("sfl_prop_unknown_null", unknown_prop == NULL ? 1 : 0, 1);
        if (unknown_prop != NULL)
            CFRelease(unknown_prop);

        /* Insert item2 at BeforeFirst and verify ordering */
        LSSharedFileListItemRef item2 =
            LSSharedFileListInsertItemURL(list, kLSSharedFileListItemBeforeFirst,
                                          CFSTR("EdenProbeAlt"), NULL, app2_url, NULL, NULL);
        check_int("sfl_insert_before_first_ok", item2 != NULL ? 1 : 0, 1);
        if (item2 != NULL) {
            CFArrayRef snap_order = LSSharedFileListCopySnapshot(list, NULL);
            int first_is_item2 = 0;
            if (snap_order != NULL && CFArrayGetCount(snap_order) >= 2) {
                LSSharedFileListItemRef first =
                    (LSSharedFileListItemRef)CFArrayGetValueAtIndex(snap_order, 0);
                CFURLRef first_url = LSSharedFileListItemCopyResolvedURL(
                    first, kLSSharedFileListNoUserInteraction, NULL);
                first_is_item2 = url_matches_path(first_url, app2_path);
                if (first_url != NULL)
                    CFRelease(first_url);
            }
            check_int("sfl_before_first_order", first_is_item2, 1);
            if (snap_order != NULL)
                CFRelease(snap_order);

            check_int("sfl_remove_item2_ok", LSSharedFileListItemRemove(list, item2), noErr);
            CFRelease(item2);
        }

        /* Remove item1 so host login items remain completely clean */
        check_int("sfl_remove_ok", LSSharedFileListItemRemove(list, item1), noErr);

        UInt32 seed2 = 0;
        CFArrayRef snap2 = LSSharedFileListCopySnapshot(list, &seed2);
        CFIndex count2 = (snap2 != NULL) ? CFArrayGetCount(snap2) : -1;
        check_int("sfl_snap2_restored", count2 == count0 ? 1 : 0, 1);
        check_int("sfl_seed_changed_on_remove", seed2 != seed1 ? 1 : 0, 1);
        if (snap2 != NULL)
            CFRelease(snap2);

        CFRelease(item1);
    }

    if (app2_url != NULL)
        CFRelease(app2_url);
    if (app1_url != NULL)
        CFRelease(app1_url);
    CFRelease(list);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);

    char root[PATH_MAX];
    char app1_path[PATH_MAX];
    char app2_path[PATH_MAX];
    if (create_probe_fixture(root, sizeof(root), app1_path, sizeof(app1_path), app2_path,
                             sizeof(app2_path)) != 0) {
        fprintf(stderr, "FATAL: failed to create probe fixture\n");
        return 2;
    }

    test_app_discovery_and_item_info(root, app1_path, app2_path);
    test_url_scheme_and_role_handlers(app2_path);
    test_shared_file_list(app1_path, app2_path);

    cleanup_tree(root);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-LAUNCHSERVICES-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}

#pragma clang diagnostic pop
