/*
 * SPDX-License-Identifier: MPL-2.0
 * app_sublime_text_3_test.m
 *
 * Differential AppKit reproducer for APP-SUBLIME-TEXT-3 (Sublime Text 4215
 * post-main() NSInvalidArgumentException / SIGABRT):
 * Unmodified Sublime Text 4215 subclasses NSApplication (PXApplication) and
 * invokes -[PXApplication setAppleMenu:] from px_init() right after
 * -[PXApplication setServicesMenu:]. On macOS AppKit, NSApplication implements
 * -[NSApplication setAppleMenu:] (accepting an NSMenu * or nil without
 * throwing). On EdenOS, Frameworks/AppKit/NSApplication.m omits setAppleMenu:,
 * causing NSInvalidArgumentException -> SIGABRT before window creation.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>

@interface NSApplication (AppSublimeText3AppleMenu)
- (void)setAppleMenu:(NSMenu *)menu;
@end

@interface AppSublimeText3Application : NSApplication
@end

@implementation AppSublimeText3Application
@end

static int g_fails = 0;

static void check_int(const char *key, int got, int expected) {
    printf("CHECK %s: %d\n", key, got);
    if (got != expected) {
        fprintf(stderr, "FAIL: %s got=%d expected=%d\n", key, got, expected);
        g_fails++;
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        SEL setAppleSel = @selector(setAppleMenu:);

        /* 1. NSApplication class and subclass must respond to -setAppleMenu: */
        check_int("nsapp_class_responds_setAppleMenu",
                  [NSApplication instancesRespondToSelector:setAppleSel] ? 1 : 0, 1);

        NSApplication *app = [AppSublimeText3Application sharedApplication];
        check_int("shared_app_nonnil", app != nil ? 1 : 0, 1);
        check_int("shared_app_is_subclass",
                  [app isKindOfClass:[AppSublimeText3Application class]] ? 1 : 0, 1);
        check_int("app_responds_setAppleMenu", [app respondsToSelector:setAppleSel] ? 1 : 0, 1);

        /* 2. Method signature parity (void return, 3 args: self, _cmd, NSMenu *) */
        int sig_ok = 0;
        int sig_argc = 0;
        @try {
            NSMethodSignature *sig = [app methodSignatureForSelector:setAppleSel];
            if (sig != nil) {
                sig_ok = 1;
                sig_argc = (int)[sig numberOfArguments];
            }
        } @catch (NSException *ex) {
            fprintf(stderr, "EXCEPTION methodSignatureForSelector: %s: %s\n",
                    ex.name ? ex.name.UTF8String : "(null)",
                    ex.reason ? ex.reason.UTF8String : "(null)");
        }
        check_int("setAppleMenu_signature_nonnil", sig_ok, 1);
        check_int("setAppleMenu_signature_argc", sig_argc, 3);

        /* 3. Sublime Text px_init() menu setup sequence: mainMenu + servicesMenu + setAppleMenu: */
        NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@"MainMenu"];
        NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:@"Sublime Text"
                                                         action:NULL
                                                  keyEquivalent:@""];
        NSMenu *appleMenu = [[NSMenu alloc] initWithTitle:@"Sublime Text"];
        NSMenuItem *servicesItem = [[NSMenuItem alloc] initWithTitle:@"Services"
                                                              action:NULL
                                                       keyEquivalent:@""];
        NSMenu *servicesMenu = [[NSMenu alloc] initWithTitle:@"Services"];
        [servicesItem setSubmenu:servicesMenu];
        [appleMenu addItem:servicesItem];
        [appItem setSubmenu:appleMenu];
        [mainMenu addItem:appItem];

        [app setMainMenu:mainMenu];

        int services_no_throw = 0;
        @try {
            [app setServicesMenu:servicesMenu];
            services_no_throw = 1;
        } @catch (NSException *ex) {
            fprintf(stderr, "EXCEPTION setServicesMenu: %s: %s\n",
                    ex.name ? ex.name.UTF8String : "(null)",
                    ex.reason ? ex.reason.UTF8String : "(null)");
        }
        check_int("setServicesMenu_no_throw", services_no_throw, 1);

        int set_apple_no_throw = 0;
        @try {
            [app setAppleMenu:appleMenu];
            set_apple_no_throw = 1;
        } @catch (NSException *ex) {
            fprintf(stderr, "EXCEPTION setAppleMenu: %s: %s\n",
                    ex.name ? ex.name.UTF8String : "(null)",
                    ex.reason ? ex.reason.UTF8String : "(null)");
        }
        check_int("setAppleMenu_menu_no_throw", set_apple_no_throw, 1);

        /* 4. mainMenu remains intact and setAppleMenu:nil does not throw */
        check_int("mainMenu_preserved", [app mainMenu] == mainMenu ? 1 : 0, 1);

        int set_apple_nil_no_throw = 0;
        @try {
            [app setAppleMenu:nil];
            set_apple_nil_no_throw = 1;
        } @catch (NSException *ex) {
            fprintf(stderr, "EXCEPTION setAppleMenu(nil): %s: %s\n",
                    ex.name ? ex.name.UTF8String : "(null)",
                    ex.reason ? ex.reason.UTF8String : "(null)");
        }
        check_int("setAppleMenu_nil_no_throw", set_apple_nil_no_throw, 1);

        [servicesMenu release];
        [servicesItem release];
        [appleMenu release];
        [appItem release];
        [mainMenu release];

        printf("FAILS=%d\n", g_fails);
        printf("APP-SUBLIME-TEXT-3-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
