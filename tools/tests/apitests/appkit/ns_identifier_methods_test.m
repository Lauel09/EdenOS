// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// ns_identifier_methods_test.m
// Differential parity probe for NSUserInterfaceItemIdentification on the six
// AppKit classes that did not provide identifier/setIdentifier: in EdenOS:
// NSCell, NSMenu, NSMenuItem, NSViewController, NSWindow, NSWindowTemplate.
// Host macOS 26.0 observations:
//   - identifier defaults to nil; setter copies mutable strings; nil clears.
//   - NSCell copy clears identifier; NSMenu/NSMenuItem copy keeps it.
//   - keyed archiving keeps identifier (keys: NSCellIdentifier,
//     NSMenuIdentifier, NSMenuItemIdentifier, NSReuseIdentifierKey,
//     NSUserInterfaceItemIdentifier). NSWindow does not support archiving.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <stdio.h>
#import <unistd.h>

@interface NSObject (EdenIdentifierProbe)
- (NSString *)identifier;
- (void)setIdentifier:(NSString *)identifier;
@end

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, BOOL ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

static BOOL str_eq(NSString *value, const char *expected) {
    if (expected == NULL)
        return value == nil;
    return value != nil && [value isEqualToString:[NSString stringWithUTF8String:expected]];
}

static void test_identifier_basics(const char *label, id obj) {
    char name[160];
    NSMutableString *mutable;

    snprintf(name, sizeof(name), "%s_responds", label);
    check(name, [obj respondsToSelector:@selector(identifier)] &&
                    [obj respondsToSelector:@selector(setIdentifier:)]);
    if (![obj respondsToSelector:@selector(identifier)] ||
        ![obj respondsToSelector:@selector(setIdentifier:)])
        return;

    snprintf(name, sizeof(name), "%s_default_nil", label);
    check(name, [obj identifier] == nil);

    mutable = [NSMutableString stringWithString:@"com.eden.one"];
    [obj setIdentifier:mutable];
    [mutable appendString:@".mutated"];
    snprintf(name, sizeof(name), "%s_set_copies_mutable", label);
    check(name, str_eq([obj identifier], "com.eden.one"));

    [obj setIdentifier:nil];
    snprintf(name, sizeof(name), "%s_set_nil_clears", label);
    check(name, [obj identifier] == nil);

    [obj setIdentifier:@"com.eden.two"];
    snprintf(name, sizeof(name), "%s_set_string", label);
    check(name, str_eq([obj identifier], "com.eden.two"));
}

static id archive_roundtrip(const char *label, id obj) {
    NSData *data = [NSKeyedArchiver archivedDataWithRootObject:obj];
    char name[160];
    snprintf(name, sizeof(name), "%s_archive_nonempty", label);
    check(name, data != nil && [data length] > 0);
    if (data == nil)
        return nil;
    return [NSKeyedUnarchiver unarchiveObjectWithData:data];
}

int main(void) {
    setbuf(stdout, NULL);
    @autoreleasepool {
        NSCell *cell = [[NSCell alloc] init];
        NSMenu *menu = [[NSMenu alloc] init];
        NSMenuItem *item = [[NSMenuItem alloc] init];
        NSViewController *vc = [[NSViewController alloc] init];
        NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 16, 16)
                                                       styleMask:NSWindowStyleMaskTitled
                                                         backing:NSBackingStoreBuffered
                                                           defer:NO];
        Class windowTemplateClass = NSClassFromString(@"NSWindowTemplate");
        id windowTemplate = windowTemplateClass ? [[windowTemplateClass alloc] init] : nil;

        test_identifier_basics("cell", cell);
        test_identifier_basics("menu", menu);
        test_identifier_basics("menuitem", item);
        test_identifier_basics("viewcontroller", vc);
        test_identifier_basics("window", window);
        check("windowtemplate_class", windowTemplate != nil);
        if (windowTemplate != nil)
            test_identifier_basics("windowtemplate", windowTemplate);

        /* Copy parity measured on macOS. */
        [cell setIdentifier:@"com.eden.cell"];
        NSCell *cellCopy = [cell copy];
        check("nscell_copy_clears_identifier", [cellCopy identifier] == nil);
        [cell release];
        [cellCopy release];

        [menu setIdentifier:@"com.eden.menu"];
        NSMenu *menuCopy = [menu copy];
        check("nsmenu_copy_keeps_identifier", str_eq([menuCopy identifier], "com.eden.menu"));
        [menu release];
        [menuCopy release];

        [item setIdentifier:@"com.eden.item"];
        NSMenuItem *itemCopy = [item copy];
        check("nsmenuitem_copy_keeps_identifier", str_eq([itemCopy identifier], "com.eden.item"));
        [item release];
        [itemCopy release];

        /* Archival parity measured on macOS. */
        NSCell *cellArchive = [[NSCell alloc] init];
        [cellArchive setIdentifier:@"com.eden.cell.archive"];
        NSCell *cellDecoded = archive_roundtrip("nscell", cellArchive);
        check("nscell_archive_identifier",
              cellDecoded != nil && str_eq([cellDecoded identifier], "com.eden.cell.archive"));
        [cellArchive release];
        [cellDecoded release];

        NSMenu *menuArchive = [[NSMenu alloc] init];
        [menuArchive setIdentifier:@"com.eden.menu.archive"];
        NSMenu *menuDecoded = archive_roundtrip("nsmenu", menuArchive);
        check("nsmenu_archive_identifier",
              menuDecoded != nil && str_eq([menuDecoded identifier], "com.eden.menu.archive"));
        [menuArchive release];
        [menuDecoded release];

        NSMenuItem *itemArchive = [[NSMenuItem alloc] init];
        [itemArchive setIdentifier:@"com.eden.item.archive"];
        NSMenuItem *itemDecoded = archive_roundtrip("nsmenuitem", itemArchive);
        check("nsmenuitem_archive_identifier",
              itemDecoded != nil && str_eq([itemDecoded identifier], "com.eden.item.archive"));
        [itemArchive release];
        [itemDecoded release];

        NSViewController *vcArchive = [[NSViewController alloc] init];
        [vcArchive setIdentifier:@"com.eden.vc.archive"];
        NSViewController *vcDecoded = archive_roundtrip("nsviewcontroller", vcArchive);
        check("nsviewcontroller_archive_identifier",
              vcDecoded != nil && str_eq([vcDecoded identifier], "com.eden.vc.archive"));
        [vcArchive release];
        [vcDecoded release];

        if (windowTemplate != nil) {
            [windowTemplate setIdentifier:@"com.eden.wt.archive"];
            id wtDecoded = archive_roundtrip("nswindowtemplate", windowTemplate);
            check("nswindowtemplate_archive_identifier",
                  wtDecoded != nil && str_eq([wtDecoded identifier], "com.eden.wt.archive"));
        }

        [vc release];
        /* Leave NSWindow/NSWindowTemplate alive until exit: deallocation
           requires an NSApplication in this headless CLI probe. */

        printf("CHECKS=%d\nFAILS=%d\nNS-IDENTIFIER-PROBE-DONE\n", g_checks, g_fails);
        fflush(stdout);
        /* Avoid autorelease-pool teardown of NSWindow without NSApplication. */
        _exit(g_fails ? 1 : 0);
    }
    return 0;
}
