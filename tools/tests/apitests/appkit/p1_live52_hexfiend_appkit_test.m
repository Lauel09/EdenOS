/* SPDX-License-Identifier: MPL-2.0 */
/* p1_live52_hexfiend_appkit_test.m — Host macOS + EdenOS differential oracle
 * for P1-LIVE-52 (NSFont/CTFont toll-free bridge + NSView enclosingMenuItem)
 * and P2-LIVE-30 (NSWindow _updatePlatformWindowTitle).
 */
#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#include <math.h>
#include <stdio.h>

static int g_fails = 0;

static void check(const char *name, int cond) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        printf("FAIL: %s\n", name);
        g_fails++;
    }
}

@interface P1Live52DocumentWindow : NSWindow
@end

@implementation P1Live52DocumentWindow
@end

int main(void) {
    @autoreleasepool {
        /* 1. -[NSView enclosingMenuItem] */
        NSView *standalone = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 40, 20)] autorelease];
        check("enclosingMenuItem_standalone_nil", [standalone enclosingMenuItem] == nil);

        NSMenuItem *item = [[[NSMenuItem alloc] initWithTitle:@"Custom"
                                                       action:NULL
                                                keyEquivalent:@""] autorelease];
        NSView *root = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 120, 24)] autorelease];
        NSView *child = [[[NSView alloc] initWithFrame:NSMakeRect(4, 2, 80, 20)] autorelease];
        NSView *grandchild = [[[NSView alloc] initWithFrame:NSMakeRect(2, 2, 40, 16)] autorelease];
        [child addSubview:grandchild];
        [root addSubview:child];
        [item setView:root];

        check("enclosingMenuItem_root", [root enclosingMenuItem] == item);
        check("enclosingMenuItem_child", [child enclosingMenuItem] == item);
        check("enclosingMenuItem_grandchild", [grandchild enclosingMenuItem] == item);

        [child removeFromSuperview];
        check("enclosingMenuItem_detached_child_nil", [child enclosingMenuItem] == nil);
        check("enclosingMenuItem_detached_grandchild_nil", [grandchild enclosingMenuItem] == nil);
        check("enclosingMenuItem_root_still_attached", [root enclosingMenuItem] == item);

        [item setView:nil];
        check("enclosingMenuItem_cleared_setView_nil", [root enclosingMenuItem] == nil);

        @autoreleasepool {
            NSMenuItem *ephemeral = [[NSMenuItem alloc] initWithTitle:@"Temp"
                                                               action:NULL
                                                        keyEquivalent:@""];
            [ephemeral setView:root];
            check("enclosingMenuItem_ephemeral_attached", [root enclosingMenuItem] == ephemeral);
            [ephemeral release];
        }
        check("enclosingMenuItem_cleared_after_dealloc", [root enclosingMenuItem] == nil);

        /* 2. NSWindow & NSWindow subclass title / miniwindowTitle / documentEdited / representedFilename */
        int win_exc = 0;
        int win_title_ok = 0;
        int win_mini_ok = 0;
        int win_edited_yes = 0;
        int win_edited_no = 0;
        int win_rep_ok = 0;
        @try {
            P1Live52DocumentWindow *win = [[P1Live52DocumentWindow alloc]
                initWithContentRect:NSMakeRect(40, 40, 320, 200)
                          styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                     NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)
                            backing:NSBackingStoreBuffered
                              defer:YES];
            [win setReleasedWhenClosed:NO];
            [win setTitle:@"hf.bin"];
            win_title_ok = [[win title] isEqualToString:@"hf.bin"];
            [win setMiniwindowTitle:@"hf.bin mini"];
            win_mini_ok = [[win miniwindowTitle] isEqualToString:@"hf.bin mini"];
            [win setDocumentEdited:YES];
            win_edited_yes = ([win isDocumentEdited] == YES);
            [win setDocumentEdited:NO];
            win_edited_no = ([win isDocumentEdited] == NO);
            [win setRepresentedFilename:@"/tmp/hf.bin"];
            win_rep_ok = [[win representedFilename] isEqualToString:@"/tmp/hf.bin"];
            [win setTitleWithRepresentedFilename:@"/tmp/hf.bin"];
            [win close];
            [win release];
        } @catch (NSException *e) {
            (void)e;
            win_exc = 1;
        }
        check("window_subclass_no_exception", win_exc == 0);
        check("window_setTitle", win_title_ok);
        check("window_setMiniwindowTitle", win_mini_ok);
        check("window_setDocumentEdited_YES", win_edited_yes);
        check("window_setDocumentEdited_NO", win_edited_no);
        check("window_setRepresentedFilename", win_rep_ok);

        /* 3. Toll-free bridged NSFont -> CTFontRef (exact Hex Fiend threadedLoadGlyphs: path) */
        int ct_exc = 0;
        int mono_size_ok = 0;
        int mono_desc_ok = 0;
        int mono_cascade_ok = 0;
        int mono_ascii_ok = 0;
        int mono_fallback_ok = 0;
        int sys_desc_ok = 0;
        int sys_str_ok = 0;
        @try {
            NSFont *mono = [NSFont userFixedPitchFontOfSize:12.0];
            if (mono != nil) {
                CGFloat sz = CTFontGetSize((CTFontRef)mono);
                mono_size_ok = (fabs((double)sz - 12.0) < 0.5);

                CTFontDescriptorRef desc = CTFontCopyFontDescriptor((CTFontRef)mono);
                if (desc != NULL) {
                    mono_desc_ok = 1;
                    CFRelease(desc);
                }

                CFArrayRef cascade =
                    CTFontCopyDefaultCascadeListForLanguages((CTFontRef)mono, NULL);
                if (cascade != NULL) {
                    mono_cascade_ok = (CFArrayGetCount(cascade) > 0);
                    CFRelease(cascade);
                }

                CFStringRef ascii = CFSTR("deadbeef");
                CTFontRef f1 = CTFontCreateForString((CTFontRef)mono, ascii,
                                                     CFRangeMake(0, CFStringGetLength(ascii)));
                if (f1 != NULL) {
                    mono_ascii_ok = 1;
                    CFRelease(f1);
                }

                /* Non-ASCII glyph forces cascade lookup -> CTFontCopyDefaultCascadeListForLanguages
                 * -> CTFontCopyFontDescriptor -> [kt isUIFont]. */
                const UniChar unichars[2] = {0x2603, 0x25A1};
                CFStringRef sym = CFStringCreateWithCharacters(kCFAllocatorDefault, unichars, 2);
                if (sym != NULL) {
                    CTFontRef f2 = CTFontCreateForString((CTFontRef)mono, sym,
                                                         CFRangeMake(0, CFStringGetLength(sym)));
                    if (f2 != NULL) {
                        mono_fallback_ok = 1;
                        CFRelease(f2);
                    }
                    CFRelease(sym);
                }
            }

            NSFont *sysFont = [NSFont systemFontOfSize:13.0];
            if (sysFont != nil) {
                CTFontDescriptorRef sdesc = CTFontCopyFontDescriptor((CTFontRef)sysFont);
                if (sdesc != NULL) {
                    sys_desc_ok = 1;
                    CFRelease(sdesc);
                }
                CFStringRef s = CFSTR("Hex Fiend 2.18.1");
                CTFontRef sf = CTFontCreateForString((CTFontRef)sysFont, s,
                                                     CFRangeMake(0, CFStringGetLength(s)));
                if (sf != NULL) {
                    sys_str_ok = 1;
                    CFRelease(sf);
                }
            }
        } @catch (NSException *e) {
            (void)e;
            ct_exc = 1;
        }
        check("ctfont_nsfont_no_exception", ct_exc == 0);
        check("ctfont_mono_get_size", mono_size_ok);
        check("ctfont_mono_copy_descriptor", mono_desc_ok);
        check("ctfont_mono_default_cascade", mono_cascade_ok);
        check("ctfont_mono_create_for_ascii", mono_ascii_ok);
        check("ctfont_mono_create_for_fallback", mono_fallback_ok);
        check("ctfont_sys_copy_descriptor", sys_desc_ok);
        check("ctfont_sys_create_for_string", sys_str_ok);

        /* Hex Fiend reads a large PNG as bytes, decodes binary characters and
         * calls -[NSFont set] on fonts returned by CTFontCreateForString while
         * drawing in a background-loaded text view. A KTFont toll-free bridge
         * without NSFont's -set/-setInContext: aborts with NSInvalidArgumentException. */
        int ct_set_exc = 0;
        int ct_set_ok = 0;
        int ct_set_in_context_ok = 0;
        NSBitmapImageRep *rep =
            [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                     pixelsWide:8
                                                     pixelsHigh:8
                                                  bitsPerSample:8
                                                samplesPerPixel:4
                                                       hasAlpha:YES
                                                       isPlanar:NO
                                                 colorSpaceName:NSCalibratedRGBColorSpace
                                                    bytesPerRow:0
                                                   bitsPerPixel:0] autorelease];
        NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        NSGraphicsContext *previous = [NSGraphicsContext currentContext];
        @try {
            if (ctx != nil) {
                [NSGraphicsContext setCurrentContext:ctx];
                CTFontRef baseFont =
                    CTFontCreateWithName(CFSTR(".AppleSystemUIFontMonospaced"), 12.0, NULL);
                const UniChar setChars[1] = {0x2603};
                CFStringRef setStr = CFStringCreateWithCharacters(kCFAllocatorDefault, setChars, 1);
                if (baseFont != NULL && setStr != NULL) {
                    CTFontRef fallback = CTFontCreateForString(baseFont, setStr, CFRangeMake(0, 1));
                    if (fallback != NULL) {
                        [(NSFont *)fallback set];
                        ct_set_ok = 1;
                        [(NSFont *)fallback setInContext:ctx];
                        ct_set_in_context_ok = 1;
                        CFRelease(fallback);
                    }
                }
                if (setStr != NULL) {
                    CFRelease(setStr);
                }
                if (baseFont != NULL) {
                    CFRelease(baseFont);
                }
            }
        } @catch (NSException *e) {
            (void)e;
            ct_set_exc = 1;
        } @finally {
            [NSGraphicsContext setCurrentContext:previous];
        }
        check("ctfont_nsfont_set_no_exception", ct_set_exc == 0);
        check("ctfont_nsfont_set", ct_set_ok);
        check("ctfont_nsfont_setInContext", ct_set_in_context_ok);
    }

    printf("FAILS=%d\n", g_fails);
    printf("P1-LIVE-52-HEXFIEND-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
