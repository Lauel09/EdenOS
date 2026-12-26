/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSPDFInfo defaults, setters and deep copy. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSPDFInfo *info = [[NSPDFInfo alloc] init];
        check(info.URL == nil, "url_default_nil");
        check(info.tagNames.count == 0, "tag_names_default_empty");
        check(info.orientation == NSPaperOrientationPortrait, "orientation_default_portrait");
        check(info.paperSize.width == 595.0 && info.paperSize.height == 842.0,
              "a4_paper_size_default");
        check(info.isFileExtensionHidden, "file_extension_hidden_default");
        check(info.attributes != nil && info.attributes.count == 0, "attributes_default_empty");

        [info.attributes setObject:@1 forKey:@"k"];
        check(info.attributes.count == 1, "attributes_mutable");

        info.URL = [NSURL fileURLWithPath:@"/tmp/x.pdf"];
        check([info.URL.path isEqualToString:@"/tmp/x.pdf"], "url_set");
        info.tagNames = @[ @"Red", @"Work" ];
        check(info.tagNames.count == 2, "tag_names_set");
        info.orientation = NSPaperOrientationLandscape;
        check(info.orientation == NSPaperOrientationLandscape, "orientation_set");
        info.paperSize = CGSizeMake(612, 792);
        check(info.paperSize.width == 612, "paper_size_set");
        info.fileExtensionHidden = NO;
        check(!info.isFileExtensionHidden, "file_extension_hidden_set");

        NSPDFInfo *copy = [info copy];
        check([copy isKindOfClass:[NSPDFInfo class]], "copy_is_pdf_info");
        check([copy.URL isEqual:info.URL] && copy.tagNames.count == 2 &&
                  copy.orientation == NSPaperOrientationLandscape && copy.paperSize.width == 612 &&
                  !copy.isFileExtensionHidden,
              "copy_carries_scalars");
        check(copy.attributes != info.attributes, "copy_attributes_independent_object");
        check(copy.attributes.count == 1, "copy_attributes_content_preserved");
        [copy.attributes setObject:@2 forKey:@"k2"];
        check(info.attributes.count == 1, "mutating_copy_keeps_original");
    }
    printf("SUMMARY appkit_nspdfinfo_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
