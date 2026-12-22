/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: ok=%d\n", name, cond ? 1 : 0);
}

static void check_cfstr(const char *name, CFStringRef actual, const char *expected) {
    char buf[256];
    int ok = 0;
    buf[0] = '\0';
    if (actual != NULL && CFStringGetCString(actual, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        ok = (strcmp(buf, expected) == 0);
    }
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", name, buf[0] ? buf : "<null>");
}

static int cfstr_equals_cstr(CFStringRef s, const char *expected) {
    char buf[256];
    if (s == NULL) {
        return 0;
    }
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        return 0;
    }
    return strcmp(buf, expected) == 0;
}

int main(void) {
    /* 1. Quarantine ABI constants (exact macOS LSQuarantine.h values) */
    check_cfstr("quarantine_type_key", kLSQuarantineTypeKey, "LSQuarantineType");
    check_cfstr("quarantine_type_other_download", kLSQuarantineTypeOtherDownload,
                "LSQuarantineTypeOtherDownload");
    check_cfstr("quarantine_type_web_download", kLSQuarantineTypeWebDownload,
                "LSQuarantineTypeWebDownload");
    check_cfstr("quarantine_data_url_key", kLSQuarantineDataURLKey, "LSQuarantineDataURL");
    check_cfstr("quarantine_origin_url_key", kLSQuarantineOriginURLKey, "LSQuarantineOriginURL");
    check_cfstr("quarantine_agent_bundle_id_key", kLSQuarantineAgentBundleIdentifierKey,
                "LSQuarantineAgentBundleIdentifier");
    check_cfstr("quarantine_agent_name_key", kLSQuarantineAgentNameKey, "LSQuarantineAgentName");
    check_cfstr("quarantine_timestamp_key", kLSQuarantineTimeStampKey, "LSQuarantineTimeStamp");

    /* 2. Shared UTI constants */
    check_cfstr("uttype_html", kUTTypeHTML, "public.html");
    check_cfstr("uttype_file_url", kUTTypeFileURL, "public.file-url");
    check_cfstr("uttype_jpeg", kUTTypeJPEG, "public.jpeg");
    check_cfstr("uttype_png", kUTTypePNG, "public.png");

    check_bool("uttype_html_equal", UTTypeEqual(kUTTypeHTML, CFSTR("public.html")) != 0);
    check_bool("uttype_jpeg_equal", UTTypeEqual(kUTTypeJPEG, CFSTR("public.jpeg")) != 0);
    check_bool("uttype_png_equal", UTTypeEqual(kUTTypePNG, CFSTR("public.png")) != 0);
    check_bool("uttype_file_url_equal", UTTypeEqual(kUTTypeFileURL, CFSTR("public.file-url")) != 0);

    /* 3. LaunchServices default URL-scheme & content-type handlers */
    CFStringRef missingScheme =
        LSCopyDefaultHandlerForURLScheme(CFSTR("x-eden-nonexistent-scheme-991"));
    check_bool("ls_copy_default_scheme_missing", missingScheme == NULL);
    if (missingScheme) {
        CFRelease(missingScheme);
    }

    CFArrayRef missingAllSchemes =
        LSCopyAllHandlersForURLScheme(CFSTR("x-eden-nonexistent-scheme-991"));
    check_bool("ls_copy_all_schemes_missing", missingAllSchemes == NULL);
    if (missingAllSchemes) {
        CFRelease(missingAllSchemes);
    }

    CFStringRef missingCT =
        LSCopyDefaultRoleHandlerForContentType(CFSTR("org.eden.nonexistent-uti-991"), kLSRolesAll);
    check_bool("ls_copy_default_ct_missing", missingCT == NULL);
    if (missingCT) {
        CFRelease(missingCT);
    }

    OSStatus setSchemeRc = LSSetDefaultHandlerForURLScheme(CFSTR("x-eden-probe-scheme-731"),
                                                           CFSTR("org.eden.probe.Browser"));
    if (setSchemeRc == noErr) {
        int rtOk = 1;
        CFStringRef got1 = LSCopyDefaultHandlerForURLScheme(CFSTR("X-EDEN-PROBE-SCHEME-731"));
        if (!cfstr_equals_cstr(got1, "org.eden.probe.Browser")) {
            rtOk = 0;
        }
        if (got1) {
            CFRelease(got1);
        }

        CFArrayRef all = LSCopyAllHandlersForURLScheme(CFSTR("x-eden-probe-scheme-731"));
        int foundInAll = 0;
        if (all != NULL) {
            CFIndex n = CFArrayGetCount(all);
            for (CFIndex i = 0; i < n; i++) {
                CFStringRef item = (CFStringRef)CFArrayGetValueAtIndex(all, i);
                if (cfstr_equals_cstr(item, "org.eden.probe.Browser")) {
                    foundInAll = 1;
                    break;
                }
            }
            CFRelease(all);
        }
        if (!foundInAll) {
            rtOk = 0;
        }

        if (LSSetDefaultHandlerForURLScheme(CFSTR("x-eden-probe-scheme-731"),
                                            CFSTR("org.eden.probe.Browser2")) != noErr) {
            rtOk = 0;
        }
        CFStringRef got2 = LSCopyDefaultHandlerForURLScheme(CFSTR("x-eden-probe-scheme-731"));
        if (!cfstr_equals_cstr(got2, "org.eden.probe.Browser2")) {
            rtOk = 0;
        }
        if (got2) {
            CFRelease(got2);
        }

        /* Clean up test override */
        (void)LSSetDefaultHandlerForURLScheme(CFSTR("x-eden-probe-scheme-731"), CFSTR(""));
        check_bool("ls_url_scheme_roundtrip", rtOk);
    } else if (setSchemeRc != kLSServerCommunicationErr) {
        check_bool("ls_url_scheme_roundtrip", 0);
    }

    OSStatus setCtRc = LSSetDefaultRoleHandlerForContentType(
        CFSTR("org.eden.probe-uti-731"), kLSRolesViewer, CFSTR("org.eden.probe.Viewer"));
    if (setCtRc == noErr) {
        int ctOk = 1;
        CFStringRef gotViewer =
            LSCopyDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), kLSRolesViewer);
        if (!cfstr_equals_cstr(gotViewer, "org.eden.probe.Viewer")) {
            ctOk = 0;
        }
        if (gotViewer) {
            CFRelease(gotViewer);
        }

        if (LSSetDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), kLSRolesAll,
                                                  CFSTR("org.eden.probe.AllRole")) != noErr) {
            ctOk = 0;
        }
        CFStringRef gotAll =
            LSCopyDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), kLSRolesAll);
        if (!cfstr_equals_cstr(gotAll, "org.eden.probe.AllRole")) {
            ctOk = 0;
        }
        if (gotAll) {
            CFRelease(gotAll);
        }

        /* Clean up test overrides */
        (void)LSSetDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), kLSRolesViewer,
                                                    CFSTR(""));
        (void)LSSetDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), kLSRolesAll,
                                                    CFSTR(""));
        check_bool("ls_content_type_roundtrip", ctOk);
    } else if (setCtRc != kLSServerCommunicationErr) {
        check_bool("ls_content_type_roundtrip", 0);
    }

    /* 4. LSSharedFileList constants & lifecycle */
    check_cfstr("sfl_const_session_login_items", kLSSharedFileListSessionLoginItems,
                "com.apple.LSSharedFileList.SessionLoginItems");
    check_cfstr("sfl_const_login_item_hidden", kLSSharedFileListLoginItemHidden,
                "com.apple.loginitem.HideOnLaunch");
    check_bool("sfl_const_item_last_nonnull", kLSSharedFileListItemLast != NULL);

    LSSharedFileListRef list =
        LSSharedFileListCreate(kCFAllocatorDefault, kLSSharedFileListSessionLoginItems, NULL);
    check_bool("sfl_create_login_items", list != NULL);

    if (list != NULL) {
        UInt32 seed0 = 0;
        CFArrayRef snap0 = LSSharedFileListCopySnapshot(list, &seed0);
        check_bool("sfl_copy_snapshot_nonnull", snap0 != NULL);
        CFIndex baseCount = snap0 ? CFArrayGetCount(snap0) : 0;
        if (snap0) {
            CFRelease(snap0);
        }

        CFURLRef targetURL = CFURLCreateWithFileSystemPath(kCFAllocatorDefault, CFSTR("/tmp"),
                                                           kCFURLPOSIXPathStyle, true);
        CFStringRef propKeys[1] = {kLSSharedFileListLoginItemHidden};
        CFTypeRef propVals[1] = {kCFBooleanTrue};
        CFDictionaryRef props = CFDictionaryCreate(
            kCFAllocatorDefault, (const void **)propKeys, (const void **)propVals, 1,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

        LSSharedFileListItemRef item = LSSharedFileListInsertItemURL(
            list, kLSSharedFileListItemLast, CFSTR("EdenProbeLoginItem"), NULL, targetURL, props,
            NULL);
        if (item != NULL) {
            int sflOk = 1;
            UInt32 seed1 = 0;
            CFArrayRef snap1 = LSSharedFileListCopySnapshot(list, &seed1);
            if (!snap1 || CFArrayGetCount(snap1) != baseCount + 1 || seed1 == seed0) {
                sflOk = 0;
            }
            if (snap1) {
                CFRelease(snap1);
            }

            CFErrorRef err = NULL;
            CFURLRef resolved = LSSharedFileListItemCopyResolvedURL(
                item, kLSSharedFileListNoUserInteraction | kLSSharedFileListDoNotMountVolumes,
                &err);
            if (!resolved || err != NULL) {
                sflOk = 0;
            } else {
                char pbuf[256];
                if (!CFURLGetFileSystemRepresentation(resolved, true, (UInt8 *)pbuf,
                                                      sizeof(pbuf)) ||
                    (strcmp(pbuf, "/tmp") != 0 && strcmp(pbuf, "/private/tmp") != 0)) {
                    sflOk = 0;
                }
                CFRelease(resolved);
            }
            if (err) {
                CFRelease(err);
            }

            CFTypeRef hiddenVal =
                LSSharedFileListItemCopyProperty(item, kLSSharedFileListLoginItemHidden);
            if (hiddenVal != kCFBooleanTrue) {
                sflOk = 0;
            }
            if (hiddenVal) {
                CFRelease(hiddenVal);
            }

            CFTypeRef absentVal =
                LSSharedFileListItemCopyProperty(item, CFSTR("org.eden.nonexistent-prop"));
            if (absentVal != NULL) {
                sflOk = 0;
                CFRelease(absentVal);
            }

            OSStatus remRc = LSSharedFileListItemRemove(list, item);
            if (remRc != noErr) {
                sflOk = 0;
            }

            UInt32 seed2 = 0;
            CFArrayRef snap2 = LSSharedFileListCopySnapshot(list, &seed2);
            if (!snap2 || CFArrayGetCount(snap2) != baseCount) {
                sflOk = 0;
            }
            if (snap2) {
                CFRelease(snap2);
            }

            CFRelease(item);
            check_bool("sfl_lifecycle_roundtrip", sflOk);
        }

        if (props) {
            CFRelease(props);
        }
        if (targetURL) {
            CFRelease(targetURL);
        }
        CFRelease(list);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-FND-CORESERVICES-LS-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
