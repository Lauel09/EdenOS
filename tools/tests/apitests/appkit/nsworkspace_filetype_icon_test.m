/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * nsworkspace_filetype_icon_test.m -- macOS-clean differential parity test
 * Found by ticket APP-TRANSMISSION-12.
 * for APPKIT-NSWORKSPACE-FILETYPE-ICON: -[NSWorkspace iconForFileType:].
 *
 * Verifies:
 *   - Non-nil NSImage returned for common extensions, UTIs, HFS type codes,
 *     unknown extensions (including "torrent"), empty string, and nil.
 *   - Point size matches macOS host default (32x32) with non-empty representations
 *     and non-zero pixel dimensions.
 *   - Repeated calls and normalized forms (case-insensitive, leading dot stripped,
 *     unknown extensions & empty/nil) render identical 32x32 icon content without
 *     assuming pointer identity (macOS may return fresh NSImage wrappers per call).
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

static int render_icon_32x32(NSImage *img, unsigned char out[32 * 32 * 4]) {
    if (img == nil)
        return 0;
    memset(out, 0, 32 * 32 * 4);
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                                    pixelsWide:32
                                                                    pixelsHigh:32
                                                                 bitsPerSample:8
                                                               samplesPerPixel:4
                                                                      hasAlpha:YES
                                                                      isPlanar:NO
                                                                colorSpaceName:NSDeviceRGBColorSpace
                                                                   bytesPerRow:32 * 4
                                                                  bitsPerPixel:32];
    if (rep == nil)
        return 0;
    unsigned char *data = [rep bitmapData];
    if (data == NULL) {
        [rep release];
        return 0;
    }
    memset(data, 0, 32 * 32 * 4);
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    if (ctx == nil) {
        [NSGraphicsContext restoreGraphicsState];
        [rep release];
        return 0;
    }
    [NSGraphicsContext setCurrentContext:ctx];
    [img drawInRect:NSMakeRect(0, 0, 32, 32)
           fromRect:NSZeroRect
          operation:NSCompositingOperationCopy
           fraction:1.0];
    [NSGraphicsContext restoreGraphicsState];
    memcpy(out, data, 32 * 32 * 4);
    [rep release];
    return 1;
}

static int images_same_content_32x32(NSImage *a, NSImage *b) {
    unsigned char bufA[32 * 32 * 4];
    unsigned char bufB[32 * 32 * 4];
    if (!render_icon_32x32(a, bufA) || !render_icon_32x32(b, bufB))
        return 0;
    int any_nonzero = 0;
    for (size_t i = 0; i < sizeof(bufA); i++) {
        if (bufA[i] != 0) {
            any_nonzero = 1;
            break;
        }
    }
    if (!any_nonzero)
        return 0;
    return memcmp(bufA, bufB, sizeof(bufA)) == 0 ? 1 : 0;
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
                                int check_repeat_content) {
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

    if (check_repeat_content) {
        NSSize sz2 = img2 ? [img2 size] : NSZeroSize;
        snprintf(key, sizeof(key), "%s_second_call_valid", label);
        check_int(key,
                  (img2 != nil && [img2 isKindOfClass:[NSImage class]] && (long)sz2.width == 32 &&
                   (long)sz2.height == 32)
                      ? 1
                      : 0,
                  1);

        snprintf(key, sizeof(key), "%s_same_content", label);
        check_int(key, images_same_content_32x32(img1, img2), 1);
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

        /* Normalization & generic fallback content invariants matching macOS host */
        check_int("txt_case_insensitive_same_content",
                  images_same_content_32x32(imgTxt, imgTxtUpper), 1);
        check_int("txt_leading_dot_same_content", images_same_content_32x32(imgTxt, imgDotTxt), 1);
        check_int("unknown_pair_same_content", images_same_content_32x32(imgUnk1, imgUnk2), 1);
        check_int("unknown_matches_empty_content", images_same_content_32x32(imgUnk1, imgEmpty), 1);
        check_int("nil_matches_empty_content", images_same_content_32x32(imgNil, imgEmpty), 1);

        /* Executable files use the macOS generic Unix exec icon. */
        NSImage *execCurl = [ws iconForFile:@"/usr/bin/curl"];
        NSImage *execNc = [ws iconForFile:@"/usr/bin/nc"];
        check_int("exec_file_icon_non_nil", execCurl != nil ? 1 : 0, 1);
        check_int("exec_file_icon_size",
                  (execCurl != nil && (long)[execCurl size].width == 32 &&
                   (long)[execCurl size].height == 32)
                      ? 1
                      : 0,
                  1);
        unsigned char execBuf[32 * 32 * 4];
        check_int("exec_file_icon_renders", render_icon_32x32(execCurl, execBuf), 1);
        int execGreen = 0, execMaxX = -1;
        for (int y = 0; y < 32; y++) {
            for (int x = 0; x < 32; x++) {
                unsigned char *px = &execBuf[(y * 32 + x) * 4];
                if (px[1] > 100 && px[1] > px[0] * 1.3 && px[1] > px[2] * 1.2) {
                    execGreen++;
                    if (x > execMaxX)
                        execMaxX = x;
                }
            }
        }
        check_int("exec_file_icon_text_present", execGreen > 0 ? 1 : 0, 1);
        check_int("exec_file_icon_text_right_margin", execMaxX <= 20 ? 1 : 0, 1);
        check_int("exec_files_same_content", images_same_content_32x32(execCurl, execNc), 1);
        unsigned char pngBuf[32 * 32 * 4];
        render_icon_32x32(imgPng, pngBuf);
        check_int("exec_differs_from_png", memcmp(execBuf, pngBuf, sizeof(execBuf)) != 0 ? 1 : 0,
                  1);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-NSWORKSPACE-FILETYPE-ICON-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
