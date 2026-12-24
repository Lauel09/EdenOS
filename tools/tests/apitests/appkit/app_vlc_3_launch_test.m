/* SPDX-License-Identifier: MPL-2.0
 * app_vlc_3_launch_test.m
 *
 * Differential host-vs-EdenOS parity probe for APP-VLC-3:
 *   1. NSDocumentController singleton lifetime when a subclass is instantiated
 *      via [[Sub alloc] init] and immediately released (ARC +load pattern used
 *      by VLC's VLCDocumentController) — must stay retained as shared instance
 *      so -[NSApplication finishLaunching] never hits a dangling pointer
 *      (-[NSMutableArray_concrete defaultType]).
 *   2. NSApplication KVC compliance for the `dockMenu` nib outlet
 *      (-setDockMenu: present, -dockMenu absent, setValue:forKey:@"dockMenu"
 *      succeeds without NSUnknownKeyException).
 *   3. +[NSLocale characterDirectionForLanguage:] and +lineDirectionForLanguage:
 *      used by VLC's MainMenu.nib awakeFromNib (LTR/RTL/empty/nil parity).
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

static int g_fails = 0;

static void check_int(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) {
        printf("FAIL: %s got=%ld want=%ld\n", key, got, want);
        g_fails++;
    }
}

@interface NSApplication (AppVlc3LayoutDirDecl)
- (NSUserInterfaceLayoutDirection)userInterfaceLayoutDirection;
@end

@interface NSCell (AppVlc3LayoutDirDecl)
- (NSUserInterfaceLayoutDirection)userInterfaceLayoutDirection;
- (void)setUserInterfaceLayoutDirection:(NSUserInterfaceLayoutDirection)direction;
@end

@interface AppVlc3DocController : NSDocumentController
@end

@implementation AppVlc3DocController
@end

int main(void) {
    @autoreleasepool {
        /* 1. NSDocumentController subclass singleton lifetime (VLCDocumentController +load) */
        AppVlc3DocController *c1 = [[AppVlc3DocController alloc] init];
        NSDocumentController *s1 = [NSDocumentController sharedDocumentController];
        check_int("doc_first_is_shared", (c1 == s1) ? 1 : 0, 1);
        check_int("doc_first_is_subclass", [s1 isKindOfClass:[AppVlc3DocController class]] ? 1 : 0,
                  1);

        /* Release caller's reference (matches ARC releasing temporary in +load) */
        [c1 release];

        /* Allocate NSMutableArray objects to encourage reuse if c1 was freed */
        NSMutableArray *spray = [[NSMutableArray alloc] initWithCapacity:64];
        for (int i = 0; i < 64; i++) {
            NSMutableArray *arr = [[NSMutableArray alloc] initWithCapacity:4];
            [arr addObject:[NSNumber numberWithInt:i]];
            [spray addObject:arr];
            [arr release];
        }

        NSDocumentController *s2 = [NSDocumentController sharedDocumentController];
        check_int("doc_after_release_same", (s2 == s1) ? 1 : 0, 1);

        int defaultTypeOk = 0;
        int docClassNil = 0;
        @try {
            if ([s2 isKindOfClass:[AppVlc3DocController class]]) {
                NSString *dt = [s2 defaultType];
                Class cls = [s2 documentClassForType:dt];
                defaultTypeOk = 1;
                docClassNil = (cls == Nil) ? 1 : 0;
            }
        } @catch (NSException *ex) {
            printf("FAIL: doc_after_release_exception=%s reason=%s\n", [[ex name] UTF8String],
                   [[ex reason] UTF8String]);
            defaultTypeOk = 0;
        }
        check_int("doc_after_release_defaultType_ok", defaultTypeOk, 1);
        check_int("doc_after_release_docClass_nil", docClassNil, 1);

        /* Second [[Sub alloc] init] returns the existing shared singleton */
        AppVlc3DocController *c2 = [[AppVlc3DocController alloc] init];
        NSDocumentController *s3 = [NSDocumentController sharedDocumentController];
        check_int("doc_second_init_returns_shared", (c2 == s1 && s3 == s1) ? 1 : 0, 1);
        [c2 release];
        [spray release];

        /* 2. NSApplication dockMenu outlet KVC parity */
        NSApplication *app = [NSApplication sharedApplication];
        check_int("app_responds_setDockMenu",
                  [app respondsToSelector:@selector(setDockMenu:)] ? 1 : 0, 1);
        check_int("app_responds_dockMenu", [app respondsToSelector:@selector(dockMenu)] ? 1 : 0, 0);

        NSMenu *dockMenu = [[NSMenu alloc] initWithTitle:@"Dock"];
        int kvcSetOk = 1;
        @try {
            [app setValue:dockMenu forKey:@"dockMenu"];
        } @catch (NSException *ex) {
            printf("FAIL: kvc_setDockMenu_exception=%s\n", [[ex name] UTF8String]);
            kvcSetOk = 0;
        }
        check_int("app_kvc_set_dockMenu_ok", kvcSetOk, 1);

        int kvcClearOk = 1;
        @try {
            [app setValue:nil forKey:@"dockMenu"];
        } @catch (NSException *ex) {
            printf("FAIL: kvc_clearDockMenu_exception=%s\n", [[ex name] UTF8String]);
            kvcClearOk = 0;
        }
        check_int("app_kvc_clear_dockMenu_ok", kvcClearOk, 1);
        [dockMenu release];

        /* 3. NSLocale characterDirectionForLanguage: & lineDirectionForLanguage: */
        check_int("locale_responds_charDir",
                  [NSLocale respondsToSelector:@selector(characterDirectionForLanguage:)] ? 1 : 0,
                  1);
        check_int("locale_responds_lineDir",
                  [NSLocale respondsToSelector:@selector(lineDirectionForLanguage:)] ? 1 : 0, 1);

        long dirEn = -1, dirEnUS = -1, dirAr = -1, dirArEG = -1, dirHe = -1;
        long dirFa = -1, dirUr = -1, dirJa = -1, dirEmpty = -1, dirNil = -1;
        long lineEn = -1, lineAr = -1, lineEmpty = -1, lineNil = -1;
        @try {
            dirEn = (long)[NSLocale characterDirectionForLanguage:@"en"];
            dirEnUS = (long)[NSLocale characterDirectionForLanguage:@"en-US"];
            dirAr = (long)[NSLocale characterDirectionForLanguage:@"ar"];
            dirArEG = (long)[NSLocale characterDirectionForLanguage:@"ar_EG"];
            dirHe = (long)[NSLocale characterDirectionForLanguage:@"he"];
            dirFa = (long)[NSLocale characterDirectionForLanguage:@"fa"];
            dirUr = (long)[NSLocale characterDirectionForLanguage:@"ur"];
            dirJa = (long)[NSLocale characterDirectionForLanguage:@"ja"];
            dirEmpty = (long)[NSLocale characterDirectionForLanguage:@""];
            NSString *nilLang = nil;
            dirNil = (long)[NSLocale characterDirectionForLanguage:nilLang];
            lineEn = (long)[NSLocale lineDirectionForLanguage:@"en"];
            lineAr = (long)[NSLocale lineDirectionForLanguage:@"ar"];
            lineEmpty = (long)[NSLocale lineDirectionForLanguage:@""];
            lineNil = (long)[NSLocale lineDirectionForLanguage:nilLang];
        } @catch (NSException *ex) {
            printf("FAIL: locale_dir_exception=%s\n", [[ex name] UTF8String]);
        }
        check_int("locale_charDir_en", dirEn, (long)NSLocaleLanguageDirectionLeftToRight);
        check_int("locale_charDir_en_US", dirEnUS, (long)NSLocaleLanguageDirectionLeftToRight);
        check_int("locale_charDir_ar", dirAr, (long)NSLocaleLanguageDirectionRightToLeft);
        check_int("locale_charDir_ar_EG", dirArEG, (long)NSLocaleLanguageDirectionRightToLeft);
        check_int("locale_charDir_he", dirHe, (long)NSLocaleLanguageDirectionRightToLeft);
        check_int("locale_charDir_fa", dirFa, (long)NSLocaleLanguageDirectionRightToLeft);
        check_int("locale_charDir_ur", dirUr, (long)NSLocaleLanguageDirectionRightToLeft);
        check_int("locale_charDir_ja", dirJa, (long)NSLocaleLanguageDirectionLeftToRight);
        check_int("locale_charDir_empty", dirEmpty, (long)NSLocaleLanguageDirectionLeftToRight);
        check_int("locale_charDir_nil", dirNil, (long)NSLocaleLanguageDirectionLeftToRight);
        check_int("locale_lineDir_en", lineEn, (long)NSLocaleLanguageDirectionTopToBottom);
        check_int("locale_lineDir_ar", lineAr, (long)NSLocaleLanguageDirectionTopToBottom);
        check_int("locale_lineDir_empty", lineEmpty, (long)NSLocaleLanguageDirectionTopToBottom);
        check_int("locale_lineDir_nil", lineNil, (long)NSLocaleLanguageDirectionTopToBottom);

        /* 4. NSApplication & NSCell/NSSliderCell userInterfaceLayoutDirection (VLCVolumeSliderCell)
         */
        check_int("app_responds_layoutDir",
                  [app respondsToSelector:@selector(userInterfaceLayoutDirection)] ? 1 : 0, 1);
        check_int("app_layoutDir_default", (long)[app userInterfaceLayoutDirection],
                  (long)NSUserInterfaceLayoutDirectionLeftToRight);

        NSCell *cell = [[NSCell alloc] init];
        check_int("cell_responds_layoutDir",
                  [cell respondsToSelector:@selector(userInterfaceLayoutDirection)] ? 1 : 0, 1);
        check_int("cell_responds_setLayoutDir",
                  [cell respondsToSelector:@selector(setUserInterfaceLayoutDirection:)] ? 1 : 0, 1);
        check_int("cell_layoutDir_default", (long)[cell userInterfaceLayoutDirection],
                  (long)NSUserInterfaceLayoutDirectionLeftToRight);
        [cell setUserInterfaceLayoutDirection:NSUserInterfaceLayoutDirectionRightToLeft];
        check_int("cell_layoutDir_rtl", (long)[cell userInterfaceLayoutDirection],
                  (long)NSUserInterfaceLayoutDirectionRightToLeft);
        [cell setUserInterfaceLayoutDirection:NSUserInterfaceLayoutDirectionLeftToRight];
        check_int("cell_layoutDir_ltr", (long)[cell userInterfaceLayoutDirection],
                  (long)NSUserInterfaceLayoutDirectionLeftToRight);
        [cell release];

        NSSliderCell *sliderCell = [[NSSliderCell alloc] init];
        check_int("sliderCell_layoutDir_default", (long)[sliderCell userInterfaceLayoutDirection],
                  (long)NSUserInterfaceLayoutDirectionLeftToRight);
        [sliderCell setUserInterfaceLayoutDirection:NSUserInterfaceLayoutDirectionRightToLeft];
        check_int("sliderCell_layoutDir_rtl", (long)[sliderCell userInterfaceLayoutDirection],
                  (long)NSUserInterfaceLayoutDirectionRightToLeft);
        [sliderCell release];

        NSSlider *slider = [[NSSlider alloc] initWithFrame:NSMakeRect(0, 0, 100, 20)];
        [[slider cell] setControlView:slider];
        [slider setUserInterfaceLayoutDirection:NSUserInterfaceLayoutDirectionRightToLeft];
        check_int("slider_controlView_rtl", (long)[slider userInterfaceLayoutDirection],
                  (long)NSUserInterfaceLayoutDirectionRightToLeft);
        check_int("slider_cell_inherits_rtl", (long)[[slider cell] userInterfaceLayoutDirection],
                  (long)NSUserInterfaceLayoutDirectionRightToLeft);
        [slider release];
    }

    printf("FAILS=%d\n", g_fails);
    printf("APP-VLC-3-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
