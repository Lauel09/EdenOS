/* SPDX-License-Identifier: MPL-2.0
 * nsworkspace_filetype_icon_test.m -- macOS-clean differential parity test
 * Found by ticket APP-TRANSMISSION-12.
 * for APPKIT-NSWORKSPACE-FILETYPE-ICON: -[NSWorkspace iconForFileType:].
 *
 * Verifies:
 *   - Non-nil NSImage returned for common extensions, UTIs, HFS type codes,
 *     unknown extensions (including "torrent"), empty string, and nil.
 *   - Point size matches macOS host default (32x32) with non-empty representations
 *     and non-zero pixel dimensions.
 *   - Cached identity and normalization (case-insensitive, leading dot stripped,
 *     unknown extensions & empty/nil sharing the generic document icon).
 *   - Pre-fix abstract stub raises NSInvalidArgumentException (caught -> FAILS > 0).
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long got, long want) {
    g_checks++;
    if (got == want) {
        printf("CHECK %s: %ld\n", key, got);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL got=%ld want=%ld\n", key, got, want);
    }
}

static NSImage *fetch_icon_safe(NSWorkspace *ws, NSString *type, const char *label, int *out_ok) {
    NSImage *img = nil;
    int ok = 1;
    @try {
        img = [ws iconForFileType:type];
    } @catch (NSException *ex) {
        ok = 0;
        fprintf(stderr, "EXCEPTION [%s]: %s: %s\n", label, [[ex name] UTF8String],
                [ex reason] ? [[ex reason] UTF8String] : "(no reason)");
    }
    if (out_ok)
        *out_ok = ok;
    return img;
}

static NSImage *check_file_type(NSWorkspace *ws, const char *label, NSString *type,
                                int check_cached_ptr) {
    char key[128];
    int ok1 = 0, ok2 = 0;
    NSImage *img1 = fetch_icon_safe(ws, type, label, &ok1);
    NSImage *img2 = fetch_icon_safe(ws, type, label, &ok2);

    snprintf(key, sizeof(key), "%s_no_exception", label);
    check_int(key, (ok1 && ok2) ? 1 : 0, 1);

    snprintf(key, sizeof(key), "%s_non_nil", label);
    check_int(key, img1 != nil ? 1 : 0, 1);

    snprintf(key, sizeof(key), "%s_is_nsimage", label);
    check_int(key, [img1 isKindOfClass:[NSImage class]] ? 1 : 0, 1);

    NSSize sz = img1 ? [img1 size] : NSZeroSize;
    snprintf(key, sizeof(key), "%s_size_w", label);
    check_int(key, (long)sz.width, 32);

    snprintf(key, sizeof(key), "%s_size_h", label);
    check_int(key, (long)sz.height, 32);

    NSArray *reps = img1 ? [img1 representations] : nil;
    NSImageRep *rep0 = ([reps count] > 0) ? [reps objectAtIndex:0] : nil;
    snprintf(key, sizeof(key), "%s_reps_nonzero", label);
    check_int(key, ([reps count] > 0) ? 1 : 0, 1);

    snprintf(key, sizeof(key), "%s_rep0_px_nonzero", label);
    check_int(key, (rep0 != nil && [rep0 pixelsWide] > 0 && [rep0 pixelsHigh] > 0) ? 1 : 0, 1);

    if (check_cached_ptr) {
        snprintf(key, sizeof(key), "%s_cached_same_ptr", label);
        check_int(key, (img1 != nil && img1 == img2) ? 1 : 0, 1);

        snprintf(key, sizeof(key), "%s_cached_is_equal", label);
        check_int(key, (img1 != nil && img2 != nil && [img1 isEqual:img2]) ? 1 : 0, 1);
    }

    return img1;
}

int main(void) {
    @autoreleasepool {
        NSWorkspace *ws = [NSWorkspace sharedWorkspace];
        check_int("shared_workspace_non_nil", ws != nil ? 1 : 0, 1);

        NSImage *imgTorrent = check_file_type(ws, "torrent", @"torrent", 1);
        (void)imgTorrent;
        NSImage *imgPng = check_file_type(ws, "png", @"png", 1);
        (void)imgPng;
        NSImage *imgTxt = check_file_type(ws, "txt", @"txt", 1);
        NSImage *imgTxtUpper = check_file_type(ws, "txt_upper", @"TXT", 1);
        NSImage *imgDotTxt = check_file_type(ws, "dot_txt", @".txt", 1);
        NSImage *imgPdf = check_file_type(ws, "pdf", @"pdf", 1);
        (void)imgPdf;
        NSImage *imgApp = check_file_type(ws, "app", @"app", 1);
        (void)imgApp;
        NSImage *imgUtiText = check_file_type(ws, "uti_plain_text", @"public.plain-text", 1);
        (void)imgUtiText;
        NSImage *imgUtiFolder = check_file_type(ws, "uti_folder", @"public.folder", 1);
        (void)imgUtiFolder;

        NSImage *imgUnk1 = check_file_type(ws, "unknown_1", @"eden_nonexistent_ext_9999", 1);
        NSImage *imgUnk2 = check_file_type(ws, "unknown_2", @"eden_nonexistent_ext_8888", 1);
        NSImage *imgEmpty = check_file_type(ws, "empty", @"", 1);

        NSString *nilType = nil;
        NSImage *imgNil = check_file_type(ws, "nil_type", nilType, 1);

        /* HFS type codes (macOS host returns fresh 32x32 NSImage instances) */
        check_file_type(ws, "hfs_folder", NSFileTypeForHFSTypeCode(kGenericFolderIcon), 0);
        check_file_type(ws, "hfs_doc", NSFileTypeForHFSTypeCode(kGenericDocumentIcon), 0);

        /* Normalization & generic fallback identity invariants matching macOS host */
        check_int("txt_case_insensitive_same_ptr", (imgTxt != nil && imgTxt == imgTxtUpper) ? 1 : 0,
                  1);
        check_int("txt_leading_dot_same_ptr", (imgTxt != nil && imgTxt == imgDotTxt) ? 1 : 0, 1);
        check_int("unknown_pair_same_ptr", (imgUnk1 != nil && imgUnk1 == imgUnk2) ? 1 : 0, 1);
        check_int("unknown_matches_empty", (imgUnk1 != nil && imgUnk1 == imgEmpty) ? 1 : 0, 1);
        check_int("nil_matches_empty", (imgNil != nil && imgNil == imgEmpty) ? 1 : 0, 1);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-NSWORKSPACE-FILETYPE-ICON-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
