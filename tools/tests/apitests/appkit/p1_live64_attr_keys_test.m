/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p1_live64_attr_keys_test.m
 * Differential parity probe for P1-LIVE-64:
 *   - Exact string values of NS*AttributeName / NS*DocumentAttribute constants
 *   - Equality with CoreText kCT*AttributeName keys
 *   - CTLineCreateWithAttributedString resolving NSFontAttributeName (not
 *     falling back to Helvetica 12)
 */
#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#import <dlfcn.h>
#import <math.h>
#import <stdio.h>
#import <string.h>

static int g_fails = 0;

static void check_key(const char *name, NSString *actual, const char *expected) {
    const char *act = actual ? [actual UTF8String] : "(null)";
    int ok = (actual != nil && strcmp(act, expected) == 0);
    printf("CHECK key_%s %s\n", name, act);
    if (!ok) {
        printf("FAIL: %s actual=%s expected=%s\n", name, act, expected);
        g_fails++;
    }
}

static void check_int(const char *name, int val, int expected) {
    printf("CHECK %s %d\n", name, val);
    if (val != expected) {
        printf("FAIL: %s actual=%d expected=%d\n", name, val, expected);
        g_fails++;
    }
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* 1. All 30 NSAttributedString.m constants */
    check_key("NSFontAttributeName", NSFontAttributeName, "NSFont");
    check_key("NSParagraphStyleAttributeName", NSParagraphStyleAttributeName, "NSParagraphStyle");
    check_key("NSForegroundColorAttributeName", NSForegroundColorAttributeName, "NSColor");
    check_key("NSBackgroundColorAttributeName", NSBackgroundColorAttributeName,
              "NSBackgroundColor");
    check_key("NSUnderlineStyleAttributeName", NSUnderlineStyleAttributeName, "NSUnderline");
    check_key("NSUnderlineColorAttributeName", NSUnderlineColorAttributeName, "NSUnderlineColor");
    check_key("NSAttachmentAttributeName", NSAttachmentAttributeName, "NSAttachment");
    check_key("NSKernAttributeName", NSKernAttributeName, "NSKern");
    check_key("NSLigatureAttributeName", NSLigatureAttributeName, "NSLigature");
    check_key("NSStrikethroughStyleAttributeName", NSStrikethroughStyleAttributeName,
              "NSStrikethrough");
    check_key("NSStrikethroughColorAttributeName", NSStrikethroughColorAttributeName,
              "NSStrikethroughColor");
    check_key("NSObliquenessAttributeName", NSObliquenessAttributeName, "NSObliqueness");
    check_key("NSStrokeWidthAttributeName", NSStrokeWidthAttributeName, "NSStrokeWidth");
    check_key("NSStrokeColorAttributeName", NSStrokeColorAttributeName, "NSStrokeColor");
    check_key("NSBaselineOffsetAttributeName", NSBaselineOffsetAttributeName, "NSBaselineOffset");
    check_key("NSSuperscriptAttributeName", NSSuperscriptAttributeName, "NSSuperScript");
    check_key("NSLinkAttributeName", NSLinkAttributeName, "NSLink");
    check_key("NSShadowAttributeName", NSShadowAttributeName, "NSShadow");
    check_key("NSExpansionAttributeName", NSExpansionAttributeName, "NSExpansion");
    check_key("NSCursorAttributeName", NSCursorAttributeName, "NSCursor");
    check_key("NSToolTipAttributeName", NSToolTipAttributeName, "NSToolTip");
    check_key("NSBackgroundColorDocumentAttribute", NSBackgroundColorDocumentAttribute,
              "BackgroundColor");
    check_key("NSCharacterEncodingDocumentOption", NSCharacterEncodingDocumentOption,
              "CharacterEncoding");
    check_key("NSDocumentTypeDocumentAttribute", NSDocumentTypeDocumentAttribute, "DocumentType");
    check_key("NSRTFTextDocumentType", NSRTFTextDocumentType, "NSRTF");
    check_key("NSHTMLTextDocumentType", NSHTMLTextDocumentType, "NSHTML");
    check_key("NSSpellingStateAttributeName", NSSpellingStateAttributeName, "NSSpellingState");
    check_key("NSMarkedClauseSegmentAttributeName", NSMarkedClauseSegmentAttributeName,
              "NSMarkedClauseSegment");

    NSString **repSym =
        (NSString **)dlsym(RTLD_DEFAULT, "NSTextInputReplacementRangeAttributeName");
    check_key("NSTextInputReplacementRangeAttributeName", repSym ? *repSym : nil,
              "NSTextInputReplacementRangeAttributeName");

    check_key("NSWritingDirectionAttributeName", NSWritingDirectionAttributeName,
              "NSWritingDirection");

    /* 2. CoreText kCT*AttributeName key parity */
    check_int("eq_kCTFont",
              [NSFontAttributeName isEqualToString:(NSString *)kCTFontAttributeName] ? 1 : 0, 1);
    check_int(
        "eq_kCTParagraphStyle",
        [NSParagraphStyleAttributeName isEqualToString:(NSString *)kCTParagraphStyleAttributeName]
            ? 1
            : 0,
        1);
    check_int(
        "eq_kCTUnderlineStyle",
        [NSUnderlineStyleAttributeName isEqualToString:(NSString *)kCTUnderlineStyleAttributeName]
            ? 1
            : 0,
        1);
    check_int("eq_kCTKern",
              [NSKernAttributeName isEqualToString:(NSString *)kCTKernAttributeName] ? 1 : 0, 1);
    check_int(
        "eq_kCTLigature",
        [NSLigatureAttributeName isEqualToString:(NSString *)kCTLigatureAttributeName] ? 1 : 0, 1);
    check_int("eq_kCTStrokeWidth",
              [NSStrokeWidthAttributeName isEqualToString:(NSString *)kCTStrokeWidthAttributeName]
                  ? 1
                  : 0,
              1);
    check_int("eq_kCTWritingDirection",
              [NSWritingDirectionAttributeName
                  isEqualToString:(NSString *)kCTWritingDirectionAttributeName]
                  ? 1
                  : 0,
              1);

    /* 3. CTLineCreateWithAttributedString resolves NSFontAttributeName */
    NSFont *mono = [NSFont userFixedPitchFontOfSize:17.0];
    check_int("mono_font_nonnull", mono != nil ? 1 : 0, 1);

    NSDictionary *attrs = mono ? [NSDictionary dictionaryWithObject:mono forKey:NSFontAttributeName]
                               : [NSDictionary dictionary];
    NSAttributedString *attrStr = [[[NSAttributedString alloc] initWithString:@"MacVim 9.2"
                                                                   attributes:attrs] autorelease];
    CTLineRef line = CTLineCreateWithAttributedString((CFAttributedStringRef)attrStr);
    check_int("ctline_nonnull", line != NULL ? 1 : 0, 1);

    int runCountOk = 0;
    int ctFontNonNull = 0;
    int ctFontSizeOk = 0;
    int ctFontNameMatches = 0;
    int ctFontNotHelvetica12 = 0;

    if (line != NULL) {
        CFArrayRef runs = CTLineGetGlyphRuns(line);
        if (runs != NULL && CFArrayGetCount(runs) >= 1) {
            runCountOk = 1;
            CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, 0);
            CFDictionaryRef runAttrs = CTRunGetAttributes(run);
            CTFontRef ctFont =
                runAttrs ? (CTFontRef)CFDictionaryGetValue(runAttrs, kCTFontAttributeName) : NULL;
            if (ctFont != NULL) {
                ctFontNonNull = 1;
                CGFloat sz = CTFontGetSize(ctFont);
                if (fabs((double)sz - 17.0) < 0.01) {
                    ctFontSizeOk = 1;
                }
                CFStringRef psName = CTFontCopyPostScriptName(ctFont);
                NSString *reqName = [mono fontName];
                if (psName != NULL && reqName != nil) {
                    if ([(NSString *)psName isEqualToString:reqName]) {
                        ctFontNameMatches = 1;
                    }
                    if (!([(NSString *)psName isEqualToString:@"Helvetica"] &&
                          fabs((double)sz - 12.0) < 0.01)) {
                        ctFontNotHelvetica12 = 1;
                    }
                }
                if (psName != NULL) {
                    CFRelease(psName);
                }
            }
        }
        CFRelease(line);
    }

    check_int("ctline_has_runs", runCountOk, 1);
    check_int("ctline_font_nonnull", ctFontNonNull, 1);
    check_int("ctline_font_size_17", ctFontSizeOk, 1);
    check_int("ctline_font_name_matches", ctFontNameMatches, 1);
    check_int("ctline_font_not_helvetica12", ctFontNotHelvetica12, 1);

    printf("FAILS=%d\n", g_fails);
    printf("P1-LIVE-64-PROBE-DONE\n");
    fflush(stdout);

    [pool release];
    return g_fails == 0 ? 0 : 1;
}
