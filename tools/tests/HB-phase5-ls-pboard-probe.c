/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-phase5-ls-pboard-probe.c — Host-vs-Guest differential probe for Phase 5:
 *   1. LaunchServices: LSRegisterURL, LSCopyApplicationURLsForBundleIdentifier,
 *      LSCopyItemInfoForURL, LSOpenCFURLRef (reading real Info.plist
 *      CFBundleIdentifier & CFBundleExecutable).
 *   2. pboard Mach Pasteboard Daemon: bootstrap_look_up("com.apple.pasteboard.1")
 *      + cross-process copy/paste of UTF-8 text & arbitrary UTI binary data
 *      with changeCount tracking.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef EDEN_GUEST_PBOARD
#include "../../CoreServices/pboard/pboard_proto.h"
#else
#include <ApplicationServices/ApplicationServices.h>
#endif

static int g_pass = 0;
static int g_fail = 0;

static void check(const char *name, bool ok, const char *detail) {
    if (ok) {
        g_pass++;
        printf("P5-LS-PB CHECK %s PASS %s\n", name, detail ? detail : "");
    } else {
        g_fail++;
        printf("P5-LS-PB CHECK %s FAIL %s\n", name, detail ? detail : "");
    }
    fflush(stdout);
}

static bool write_text_file(const char *path, const char *content, mode_t mode) {
    int fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, mode);
    if (fd < 0) return false;
    size_t len = strlen(content);
    ssize_t w = write(fd, content, len);
    close(fd);
    if (w != (ssize_t)len) return false;
    chmod(path, mode);
    return true;
}

static void run_launchservices_tests(void) {
    pid_t pid = getpid();
    char root[256];
    snprintf(root, sizeof(root), "/tmp/hb-ls-test-%d", (int)pid);
    mkdir(root, 0755);

    char app_dir[320], contents[360], macos[400], plist_path[400], exec_path[440];
    char marker_path[360], doc_path[360];
    char bundle_id[128];

    snprintf(bundle_id, sizeof(bundle_id), "org.edenos.phase5.lsdemo.%d", (int)pid);
    snprintf(app_dir, sizeof(app_dir), "%s/EdenDemo.app", root);
    snprintf(contents, sizeof(contents), "%s/Contents", app_dir);
    snprintf(macos, sizeof(macos), "%s/MacOS", contents);
    snprintf(plist_path, sizeof(plist_path), "%s/Info.plist", contents);
    snprintf(exec_path, sizeof(exec_path), "%s/EdenDemoBin", macos);
    snprintf(marker_path, sizeof(marker_path), "%s/launched.txt", root);
    snprintf(doc_path, sizeof(doc_path), "%s/sample.edendoc", root);

    mkdir(app_dir, 0755);
    mkdir(contents, 0755);
    mkdir(macos, 0755);

    char plist_xml[2048];
    snprintf(plist_xml, sizeof(plist_xml),
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
        "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n"
        "<dict>\n"
        "  <key>CFBundleIdentifier</key>\n"
        "  <string>%s</string>\n"
        "  <key>CFBundleExecutable</key>\n"
        "  <string>EdenDemoBin</string>\n"
        "  <key>CFBundleName</key>\n"
        "  <string>EdenDemo</string>\n"
        "  <key>CFBundlePackageType</key>\n"
        "  <string>APPL</string>\n"
        "  <key>CFBundleSignature</key>\n"
        "  <string>EDNP</string>\n"
        "  <key>CFBundleVersion</key>\n"
        "  <string>1.0</string>\n"
        "  <key>CFBundleDocumentTypes</key>\n"
        "  <array>\n"
        "    <dict>\n"
        "      <key>CFBundleTypeName</key>\n"
        "      <string>EdenDoc</string>\n"
        "      <key>CFBundleTypeExtensions</key>\n"
        "      <array><string>edendoc</string></array>\n"
        "      <key>CFBundleTypeRole</key>\n"
        "      <string>Viewer</string>\n"
        "    </dict>\n"
        "  </array>\n"
        "</dict>\n"
        "</plist>\n", bundle_id);

    char script[512];
    snprintf(script, sizeof(script),
        "#!/bin/sh\n"
        "printf 'LAUNCHED:%%s:%%s\\n' \"$$\" \"$1\" > \"%s\"\n",
        marker_path);

    write_text_file(plist_path, plist_xml, 0644);
    write_text_file(exec_path, script, 0755);
    write_text_file(doc_path, "hello edendoc\n", 0644);

    CFURLRef appURL = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)app_dir, (CFIndex)strlen(app_dir), true);
    CFURLRef docURL = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)doc_path, (CFIndex)strlen(doc_path), false);

    /* 1. LSRegisterURL */
    OSStatus st = LSRegisterURL(appURL, true);
    char det[160];
    snprintf(det, sizeof(det), "status=%d", (int)st);
    check("ls_register_app", st == 0, det);

    /* 2. LSCopyApplicationURLsForBundleIdentifier (found) */
    CFStringRef bidRef = CFStringCreateWithCString(
        kCFAllocatorDefault, bundle_id, kCFStringEncodingUTF8);
    CFErrorRef err = NULL;
    CFArrayRef urls = LSCopyApplicationURLsForBundleIdentifier(bidRef, &err);
    bool found_match = false;
    CFIndex cnt = urls ? CFArrayGetCount(urls) : 0;
    for (CFIndex i = 0; i < cnt; i++) {
        CFURLRef u = (CFURLRef)CFArrayGetValueAtIndex(urls, i);
        char pbuf[PATH_MAX];
        if (CFURLGetFileSystemRepresentation(u, true, (UInt8 *)pbuf, sizeof(pbuf))) {
            if (strstr(pbuf, "EdenDemo.app") != NULL) {
                found_match = true;
            }
        }
    }
    snprintf(det, sizeof(det), "count=%ld matched=%d", (long)cnt, found_match ? 1 : 0);
    check("ls_lookup_bundle_id", urls != NULL && found_match, det);
    if (urls) CFRelease(urls);
    if (err) CFRelease(err);
    CFRelease(bidRef);

    /* 3. LSCopyApplicationURLsForBundleIdentifier (missing -> kLSApplicationNotFoundErr) */
    err = NULL;
    CFArrayRef miss = LSCopyApplicationURLsForBundleIdentifier(
        CFSTR("org.edenos.nonexistent.bundle.999999"), &err);
    CFIndex err_code = err ? CFErrorGetCode(err) : 0;
    snprintf(det, sizeof(det), "arr=%p err_code=%ld", (void *)miss, (long)err_code);
    check("ls_lookup_missing", miss == NULL && err_code == kLSApplicationNotFoundErr, det);
    if (miss) CFRelease(miss);
    if (err) CFRelease(err);

    /* 4. LSCopyItemInfoForURL on .app bundle */
    LSItemInfoRecord appInfo;
    memset(&appInfo, 0, sizeof(appInfo));
    st = LSCopyItemInfoForURL(appURL, kLSRequestAllInfo, &appInfo);
    char ext_buf[64] = {0};
    if (appInfo.extension) {
        CFStringGetCString(appInfo.extension, ext_buf, sizeof(ext_buf), kCFStringEncodingUTF8);
    }
    bool app_ok = (st == 0) &&
                  ((appInfo.flags & kLSItemInfoIsApplication) != 0) &&
                  ((appInfo.flags & kLSItemInfoIsPackage) != 0) &&
                  ((appInfo.flags & kLSItemInfoIsContainer) != 0) &&
                  ((appInfo.flags & kLSItemInfoIsPlainFile) == 0) &&
                  (strcasecmp(ext_buf, "app") == 0);
    snprintf(det, sizeof(det), "st=%d flags=0x%x ext=%s", (int)st, (unsigned)appInfo.flags, ext_buf);
    check("ls_item_info_app", app_ok, det);
    if (appInfo.extension) CFRelease(appInfo.extension);

    /* 5. LSCopyItemInfoForURL on plain file */
    LSItemInfoRecord docInfo;
    memset(&docInfo, 0, sizeof(docInfo));
    st = LSCopyItemInfoForURL(docURL, kLSRequestAllInfo, &docInfo);
    ext_buf[0] = '\0';
    if (docInfo.extension) {
        CFStringGetCString(docInfo.extension, ext_buf, sizeof(ext_buf), kCFStringEncodingUTF8);
    }
    bool doc_ok = (st == 0) &&
                  ((docInfo.flags & kLSItemInfoIsPlainFile) != 0) &&
                  ((docInfo.flags & kLSItemInfoIsApplication) == 0) &&
                  (strcasecmp(ext_buf, "edendoc") == 0);
    snprintf(det, sizeof(det), "st=%d flags=0x%x ext=%s", (int)st, (unsigned)docInfo.flags, ext_buf);
    check("ls_item_info_plain", doc_ok, det);
    if (docInfo.extension) CFRelease(docInfo.extension);

    /* 6. LSCopyItemInfoForURL on non-existent file -> fnfErr (-43) */
    char nope_path[360];
    snprintf(nope_path, sizeof(nope_path), "%s/does-not-exist.txt", root);
    CFURLRef nopeURL = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)nope_path, (CFIndex)strlen(nope_path), false);
    LSItemInfoRecord nopeInfo;
    memset(&nopeInfo, 0, sizeof(nopeInfo));
    st = LSCopyItemInfoForURL(nopeURL, kLSRequestAllInfo, &nopeInfo);
    snprintf(det, sizeof(det), "st=%d", (int)st);
    check("ls_item_info_fnf", st == -43, det);
    CFRelease(nopeURL);

    /* 7. LSOpenCFURLRef launches real CFBundleExecutable */
    unlink(marker_path);
    CFURLRef launchedURL = NULL;
    st = LSOpenCFURLRef(appURL, &launchedURL);
    bool marker_ok = false;
    char marker_buf[128] = {0};
    for (int i = 0; i < 40; i++) {
        int fd = open(marker_path, O_RDONLY);
        if (fd >= 0) {
            ssize_t n = read(fd, marker_buf, sizeof(marker_buf) - 1);
            close(fd);
            if (n > 0) {
                marker_buf[n] = '\0';
                while (n > 0 && (marker_buf[n - 1] == '\n' || marker_buf[n - 1] == '\r'))
                    marker_buf[--n] = '\0';
                if (strncmp(marker_buf, "LAUNCHED:", 9) == 0) {
                    marker_ok = true;
                    break;
                }
            }
        }
        usleep(100000);
    }
    snprintf(det, sizeof(det), "st=%d marker=%s", (int)st, marker_buf);
    check("ls_open_app", st == 0 && marker_ok, det);
    if (launchedURL) CFRelease(launchedURL);

    /* 8. LSOpenCFURLRef on broken .app (missing CFBundleExecutable) fails cleanly */
    char bad_app[320], bad_contents[360], bad_plist[400];
    snprintf(bad_app, sizeof(bad_app), "%s/Broken.app", root);
    snprintf(bad_contents, sizeof(bad_contents), "%s/Contents", bad_app);
    snprintf(bad_plist, sizeof(bad_plist), "%s/Info.plist", bad_contents);
    mkdir(bad_app, 0755);
    mkdir(bad_contents, 0755);
    write_text_file(bad_plist,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<plist version=\"1.0\"><dict>\n"
        "  <key>CFBundleIdentifier</key><string>org.edenos.broken</string>\n"
        "  <key>CFBundleExecutable</key><string>NoSuchBinary</string>\n"
        "</dict></plist>\n", 0644);
    CFURLRef badURL = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)bad_app, (CFIndex)strlen(bad_app), true);
    st = LSOpenCFURLRef(badURL, NULL);
    snprintf(det, sizeof(det), "st=%d", (int)st);
    check("ls_open_missing_exec", st != 0, det);
    CFRelease(badURL);

    CFRelease(appURL);
    CFRelease(docURL);
}

static void run_pboard_tests(void) {
    static const char kUtf8Payload[] = "EdenOS Phase5 Pasteboard \xE2\x9C\x93 \xF0\x9F\x9A\x80";
    static const uint8_t kBinPayload[] = { 0x00, 0x01, 0xDE, 0xAD, 0xBE, 0xEF, 0xFF, 0x42 };
    static const char kCustomUTI[] = "org.edenos.phase5.custom-bin";
    char pb_name[128];
    snprintf(pb_name, sizeof(pb_name), "org.edenos.phase5.pb.%d", (int)getpid());
    char det[192];

    /* 9. Verify com.apple.pasteboard.1 is registered in Mach bootstrap */
    mach_port_t svc = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootstrap_port, "com.apple.pasteboard.1", &svc);
    snprintf(det, sizeof(det), "kr=%d port=%u", (int)kr, (unsigned)svc);
    check("pboard_bootstrap_lookup", kr == KERN_SUCCESS && svc != MACH_PORT_NULL, det);

#ifdef EDEN_GUEST_PBOARD
    if (kr != KERN_SUCCESS || svc == MACH_PORT_NULL) {
        check("pboard_xproc_utf8", false, "no service port");
        check("pboard_xproc_custom_uti", false, "no service port");
        check("pboard_change_count", false, "no service port");
        return;
    }

    /* Parent opens pasteboard and records initial changeCount */
    char canon_name[128] = {0};
    uint64_t cc0 = 0;
    pb_status_t st = pboard_client_open(svc, pb_name, canon_name, sizeof(canon_name), &cc0);
    if (st != PB_OK) {
        snprintf(det, sizeof(det), "open st=%d", (int)st);
        check("pboard_xproc_utf8", false, det);
        check("pboard_xproc_custom_uti", false, det);
        check("pboard_change_count", false, det);
        return;
    }

    /* Fork child process to write UTF-8 text + arbitrary UTI binary data */
    pid_t child = fork();
    if (child == 0) {
        mach_port_t csvc = MACH_PORT_NULL;
        if (pboard_client_connect(&csvc) != KERN_SUCCESS) _exit(10);
        uint64_t cgen = 0;
        if (pboard_client_open(csvc, pb_name, NULL, 0, &cgen) != PB_OK) _exit(11);
        if (pboard_client_clear(csvc, pb_name, &cgen) != PB_OK) _exit(12);
        if (pboard_client_put_flavor(csvc, pb_name, 1, "public.utf8-plain-text",
                                     kUtf8Payload, strlen(kUtf8Payload), 0) != PB_OK) _exit(13);
        if (pboard_client_put_flavor(csvc, pb_name, 1, kCustomUTI,
                                     kBinPayload, sizeof(kBinPayload), 0) != PB_OK) _exit(14);
        _exit(0);
    }

    int wstatus = 0;
    waitpid(child, &wstatus, 0);
    bool child_ok = WIFEXITED(wstatus) && WEXITSTATUS(wstatus) == 0;

    /* Parent syncs and verifies changeCount incremented + PB_SYNC_MODIFIED */
    uint64_t cc1 = 0;
    uint32_t sflags = 0;
    st = pboard_client_sync(svc, pb_name, cc0, &cc1, &sflags);
    uint32_t icnt = 0;
    uint64_t iid = 0;
    pb_status_t st_cnt = pboard_client_get_item_count(svc, pb_name, &icnt);
    pb_status_t st_iid = pboard_client_get_item_id(svc, pb_name, 0, &iid);

    /* Read back UTF-8 text */
    uint8_t *utf8_out = NULL;
    size_t utf8_len = 0;
    pb_status_t st_u = pboard_client_get_flavor_data(
        svc, pb_name, iid, "public.utf8-plain-text", &utf8_out, &utf8_len, NULL);
    bool utf8_match = child_ok && st_u == PB_OK && utf8_out != NULL &&
                      utf8_len == strlen(kUtf8Payload) &&
                      memcmp(utf8_out, kUtf8Payload, utf8_len) == 0;
    snprintf(det, sizeof(det), "child_ok=%d st=%d len=%zu icnt=%u",
             child_ok ? 1 : 0, (int)st_u, utf8_len, icnt);
    check("pboard_xproc_utf8", utf8_match && st_cnt == PB_OK && st_iid == PB_OK, det);
    free(utf8_out);

    /* Read back arbitrary UTI binary payload */
    uint8_t *bin_out = NULL;
    size_t bin_len = 0;
    pb_status_t st_b = pboard_client_get_flavor_data(
        svc, pb_name, iid, kCustomUTI, &bin_out, &bin_len, NULL);
    bool bin_match = child_ok && st_b == PB_OK && bin_out != NULL &&
                     bin_len == sizeof(kBinPayload) &&
                     memcmp(bin_out, kBinPayload, sizeof(kBinPayload)) == 0;
    snprintf(det, sizeof(det), "st=%d len=%zu", (int)st_b, bin_len);
    check("pboard_xproc_custom_uti", bin_match, det);
    free(bin_out);

    /* Verify changeCount tracking across clear */
    uint64_t cc2 = 0;
    pb_status_t st_clr = pboard_client_clear(svc, pb_name, &cc2);
    uint32_t icnt_after = 99;
    pboard_client_get_item_count(svc, pb_name, &icnt_after);
    bool cc_ok = (st == PB_OK) && ((sflags & PB_SYNC_MODIFIED) != 0) &&
                 (cc1 > cc0) && (st_clr == PB_OK) && (cc2 > cc1) &&
                 (icnt_after == 0);
    snprintf(det, sizeof(det), "cc0=%llu cc1=%llu cc2=%llu sflags=0x%x after=%u",
             (unsigned long long)cc0, (unsigned long long)cc1,
             (unsigned long long)cc2, sflags, icnt_after);
    check("pboard_change_count", cc_ok, det);
    mach_port_deallocate(mach_task_self(), svc);
#else
    /* Host macOS differential reference using ApplicationServices Pasteboard API */
    if (svc != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), svc);
    CFStringRef pbNameRef = CFStringCreateWithCString(
        kCFAllocatorDefault, pb_name, kCFStringEncodingUTF8);
    PasteboardRef pb = NULL;
    OSStatus pst = PasteboardCreate(pbNameRef, &pb);
    PasteboardSyncFlags sf0 = PasteboardSynchronize(pb);
    (void)sf0;

    pid_t child = fork();
    if (child == 0) {
        PasteboardRef cpb = NULL;
        if (PasteboardCreate(pbNameRef, &cpb) != 0 || !cpb) _exit(10);
        if (PasteboardClear(cpb) != 0) _exit(11);
        CFDataRef udata = CFDataCreate(kCFAllocatorDefault,
                                       (const UInt8 *)kUtf8Payload,
                                       (CFIndex)strlen(kUtf8Payload));
        CFDataRef bdata = CFDataCreate(kCFAllocatorDefault,
                                       kBinPayload,
                                       (CFIndex)sizeof(kBinPayload));
        CFStringRef cuti = CFStringCreateWithCString(
            kCFAllocatorDefault, kCustomUTI, kCFStringEncodingUTF8);
        OSStatus r1 = PasteboardPutItemFlavor(
            cpb, (PasteboardItemID)1, CFSTR("public.utf8-plain-text"), udata, 0);
        OSStatus r2 = PasteboardPutItemFlavor(
            cpb, (PasteboardItemID)1, cuti, bdata, 0);
        CFRelease(udata);
        CFRelease(bdata);
        CFRelease(cuti);
        CFRelease(cpb);
        _exit((r1 == 0 && r2 == 0) ? 0 : 12);
    }

    int wstatus = 0;
    waitpid(child, &wstatus, 0);
    bool child_ok = WIFEXITED(wstatus) && WEXITSTATUS(wstatus) == 0;

    PasteboardSyncFlags sf1 = PasteboardSynchronize(pb);
    ItemCount icnt = 0;
    PasteboardGetItemCount(pb, &icnt);
    PasteboardItemID iid = 0;
    PasteboardGetItemIdentifier(pb, 1, &iid);

    CFDataRef uout = NULL;
    OSStatus st_u = PasteboardCopyItemFlavorData(pb, iid, CFSTR("public.utf8-plain-text"), &uout);
    bool utf8_match = child_ok && pst == 0 && st_u == 0 && uout != NULL &&
                      (size_t)CFDataGetLength(uout) == strlen(kUtf8Payload) &&
                      memcmp(CFDataGetBytePtr(uout), kUtf8Payload, strlen(kUtf8Payload)) == 0;
    snprintf(det, sizeof(det), "child_ok=%d st=%d icnt=%lu", child_ok ? 1 : 0, (int)st_u, (unsigned long)icnt);
    check("pboard_xproc_utf8", utf8_match, det);
    if (uout) CFRelease(uout);

    CFStringRef cuti = CFStringCreateWithCString(kCFAllocatorDefault, kCustomUTI, kCFStringEncodingUTF8);
    CFDataRef bout = NULL;
    OSStatus st_b = PasteboardCopyItemFlavorData(pb, iid, cuti, &bout);
    bool bin_match = child_ok && st_b == 0 && bout != NULL &&
                     (size_t)CFDataGetLength(bout) == sizeof(kBinPayload) &&
                     memcmp(CFDataGetBytePtr(bout), kBinPayload, sizeof(kBinPayload)) == 0;
    snprintf(det, sizeof(det), "st=%d", (int)st_b);
    check("pboard_xproc_custom_uti", bin_match, det);
    if (bout) CFRelease(bout);
    CFRelease(cuti);

    OSStatus st_clr = PasteboardClear(pb);
    ItemCount icnt_after = 99;
    PasteboardGetItemCount(pb, &icnt_after);
    bool cc_ok = ((sf1 & kPasteboardModified) != 0) && st_clr == 0 && icnt_after == 0;
    snprintf(det, sizeof(det), "sf1=0x%x after=%lu", (unsigned)sf1, (unsigned long)icnt_after);
    check("pboard_change_count", cc_ok, det);

    if (pb) CFRelease(pb);
    CFRelease(pbNameRef);
#endif
}

int main(void) {
    run_launchservices_tests();
    run_pboard_tests();
    printf("P5-LS-PB SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
    if (g_fail == 0) {
        printf("PHASE5-LS-PBOARD-PASS\n");
        return 0;
    }
    printf("PHASE5-LS-PBOARD-FAIL\n");
    return 1;
}
