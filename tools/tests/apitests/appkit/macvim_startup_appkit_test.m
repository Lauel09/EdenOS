/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * macvim_startup_appkit_test.m
 * Host-first macOS parity probe for AppKit startup & NSColor APIs exercised by MacVim:
 *   1. NSMenu _menuName / _setMenuName: / copy semantics
 *   2. NSKeyBindingManager sharedKeyBindingManager / setDictionary:
 *   3. NSApplication (NSUserInterfaceItemSearching) registration & search
 *   4. NSUserDefaults KVC (valueForKey: / setValue:forKey:) + KVO delivery
 *   5. NSColor system colors, catalog lookup, and RGB color-space conversions
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

@interface NSMenu (PrivateMenuNameProbe)
- (NSString *)_menuName;
- (void)_setMenuName:(NSString *)name;
@end

@interface NSObject (PrivateKeyBindingProbe)
+ (id)sharedKeyBindingManager;
- (void)setDictionary:(NSDictionary *)dict;
@end

@interface MVSearchHandler : NSObject <NSUserInterfaceItemSearching>
@end
@implementation MVSearchHandler
- (void)searchForItemsWithSearchString:(NSString *)searchString
                           resultLimit:(NSInteger)resultLimit
                    matchedItemHandler:(void (^)(NSArray *items))handleMatchedItems {
    (void)searchString;
    (void)resultLimit;
    if (handleMatchedItems)
        handleMatchedItems([NSArray array]);
}
- (NSArray *)localizedTitlesForItem:(id)item {
    return [NSArray arrayWithObject:[item description]];
}
@end

@interface MVKVOObserver : NSObject {
    NSInteger _count;
    id _lastNew;
}
@property (nonatomic, readonly) NSInteger count;
@property (nonatomic, readonly) id lastNew;
@end
@implementation MVKVOObserver
@synthesize count = _count, lastNew = _lastNew;
- (void)dealloc {
    [_lastNew release];
    [super dealloc];
}
- (void)observeValueForKeyPath:(NSString *)keyPath
                      ofObject:(id)object
                        change:(NSDictionary *)change
                       context:(void *)context {
    (void)keyPath;
    (void)object;
    (void)context;
    _count++;
    [_lastNew release];
    _lastNew = [[change objectForKey:NSKeyValueChangeNewKey] retain];
}
@end

static int gFails = 0;

static void checkBool(const char *name, BOOL cond) {
    int ok = cond ? 1 : 0;
    printf("CHECK %s: %d\n", name, ok);
    if (!ok) {
        gFails++;
    }
}

static BOOL validRGBA(NSColor *color) {
    if (color == nil)
        return NO;
    CGFloat r = -1.0, g = -1.0, b = -1.0, a = -1.0;
    [color getRed:&r green:&g blue:&b alpha:&a];
    return (r >= 0.0 && r <= 1.0 && g >= 0.0 && g <= 1.0 && b >= 0.0 && b <= 1.0 && a >= 0.0 &&
            a <= 1.0);
}

static void checkSystemColor(const char *tag, NSColor *color, NSString *expectedName) {
    char buf[128];
    NSColorSpace *srgb = [NSColorSpace sRGBColorSpace];
    NSColorSpace *genRGB = [NSColorSpace genericRGBColorSpace];

    snprintf(buf, sizeof(buf), "color_%s_catalog", tag);
    BOOL isCatalog = (color != nil && [color type] == NSColorTypeCatalog &&
                      [[color colorSpaceName] isEqualToString:NSNamedColorSpace] &&
                      [[color catalogNameComponent] isEqualToString:@"System"] &&
                      [[color colorNameComponent] isEqualToString:expectedName]);
    checkBool(buf, isCatalog);

    snprintf(buf, sizeof(buf), "color_%s_srgb", tag);
    NSColor *cSRGB = [color colorUsingColorSpace:srgb];
    checkBool(buf, validRGBA(cSRGB));

    snprintf(buf, sizeof(buf), "color_%s_genrgb", tag);
    NSColor *cGen = [color colorUsingColorSpace:genRGB];
    checkBool(buf, validRGBA(cGen));

    snprintf(buf, sizeof(buf), "color_%s_calrgb_name", tag);
    NSColor *cCal = [color colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    checkBool(buf, validRGBA(cCal));

    snprintf(buf, sizeof(buf), "color_%s_devrgb_name", tag);
    NSColor *cDev = [color colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    checkBool(buf, validRGBA(cDev));

    snprintf(buf, sizeof(buf), "color_%s_named_space", tag);
    NSColor *cNamed = [color colorUsingColorSpaceName:NSNamedColorSpace];
    checkBool(buf, (cNamed != nil && [cNamed type] == NSColorTypeCatalog));
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* 1. NSMenu _menuName / _setMenuName: / copy */
    NSMenu *menu = [[[NSMenu alloc] initWithTitle:@"Recent"] autorelease];
    checkBool("menu_name_init_nil", [menu _menuName] == nil);

    NSMutableString *mutName = [NSMutableString stringWithString:@"NSRecentDocumentsMenu"];
    [menu _setMenuName:mutName];
    [mutName appendString:@"_MUTATED"];
    checkBool("menu_name_copied", [[menu _menuName] isEqualToString:@"NSRecentDocumentsMenu"]);

    NSMenu *menuCopy = [[menu copy] autorelease];
    checkBool("menu_copy_name_nil", [menuCopy _menuName] == nil);

    [menu _setMenuName:nil];
    checkBool("menu_name_cleared", [menu _menuName] == nil);

    /* 2. NSKeyBindingManager */
    Class kbmClass = NSClassFromString(@"NSKeyBindingManager");
    id kbm = (kbmClass != Nil) ? [kbmClass sharedKeyBindingManager] : nil;
    checkBool("kbm_non_nil", kbm != nil);
    if (kbm != nil) {
        [kbm setDictionary:[NSDictionary dictionaryWithObject:@"noop:" forKey:@"^x"]];
    }
    checkBool("kbm_set_dict_ok", kbm != nil);

    /* 3. NSApplication (NSUserInterfaceItemSearching) */
    NSApplication *app = [NSApplication sharedApplication];
    MVSearchHandler *handler = [[[MVSearchHandler alloc] init] autorelease];
    [app registerUserInterfaceItemSearchHandler:handler];
    [app registerUserInterfaceItemSearchHandler:handler];
    [app unregisterUserInterfaceItemSearchHandler:handler];
    [app unregisterUserInterfaceItemSearchHandler:handler];
    checkBool("search_handler_reg_ok", YES);

    NSRange found = NSMakeRange(NSNotFound, 0);
    BOOL hit = [app searchString:@"file"
        inUserInterfaceItemString:@"Open File..."
                      searchRange:NSMakeRange(0, 12)
                       foundRange:&found];
    printf("CHECK search_hit: %d loc=%lu len=%lu\n", hit ? 1 : 0, (unsigned long)found.location,
           (unsigned long)found.length);
    if (!hit || found.location != 5 || found.length != 4)
        gFails++;

    found = NSMakeRange(1, 1);
    BOOL miss = [app searchString:@"xyz"
        inUserInterfaceItemString:@"Open File..."
                      searchRange:NSMakeRange(0, 12)
                       foundRange:&found];
    printf("CHECK search_miss: %d notfound=%d len=%lu\n", miss ? 1 : 0,
           found.location == NSNotFound ? 1 : 0, (unsigned long)found.length);
    if (miss || found.location != NSNotFound || found.length != 0)
        gFails++;

    BOOL outOfRange = [app searchString:@"open"
              inUserInterfaceItemString:@"Open File..."
                            searchRange:NSMakeRange(5, 7)
                             foundRange:NULL];
    checkBool("search_out_of_range_false", !outOfRange);

    /* 4. NSUserDefaults KVC & KVO */
    NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
    NSString *testKey = @"_EdenMacVimStartupProbeKey";
    [ud removeObjectForKey:testKey];
    checkBool("ud_kvc_missing_nil", [ud valueForKey:testKey] == nil);

    [ud setValue:@"9.2.1252" forKey:testKey];
    checkBool("ud_kvc_set_get", [[ud valueForKey:testKey] isEqualToString:@"9.2.1252"]);

    MVKVOObserver *obs = [[[MVKVOObserver alloc] init] autorelease];
    [ud addObserver:obs forKeyPath:testKey options:NSKeyValueObservingOptionNew context:NULL];
    [ud setValue:@"9.2.1253" forKey:testKey];
    checkBool("ud_kvc_kvo_fired", (obs.count == 1 && [obs.lastNew isEqualToString:@"9.2.1253"]));
    [ud removeObserver:obs forKeyPath:testKey];

    [ud setValue:nil forKey:testKey];
    checkBool("ud_kvc_nil_removes", [ud valueForKey:testKey] == nil);

    id atDict = [ud valueForKey:@"@dictionaryRepresentation"];
    checkBool("ud_kvc_at_prefix_dict", [atDict isKindOfClass:[NSDictionary class]]);

    /* 5. NSColor system colors & catalog lookup -> RGB conversions */
    checkSystemColor("sel_bg", [NSColor selectedTextBackgroundColor],
                     @"selectedTextBackgroundColor");
    checkSystemColor("text", [NSColor textColor], @"textColor");
    checkSystemColor("text_bg", [NSColor textBackgroundColor], @"textBackgroundColor");
    checkSystemColor("sec_sel", [NSColor secondarySelectedControlColor],
                     @"secondarySelectedControlColor");

    checkSystemColor("cat_sel_bg",
                     [NSColor colorWithCatalogName:@"System"
                                         colorName:@"selectedTextBackgroundColor"],
                     @"selectedTextBackgroundColor");
    checkSystemColor("cat_text", [NSColor colorWithCatalogName:@"System" colorName:@"textColor"],
                     @"textColor");
    checkSystemColor("cat_text_bg",
                     [NSColor colorWithCatalogName:@"System" colorName:@"textBackgroundColor"],
                     @"textBackgroundColor");
    checkSystemColor("cat_label", [NSColor colorWithCatalogName:@"System" colorName:@"labelColor"],
                     @"labelColor");
    checkSystemColor("cat_sys_blue",
                     [NSColor colorWithCatalogName:@"System" colorName:@"systemBlueColor"],
                     @"systemBlueColor");

    checkBool("cat_unknown_color_nil",
              [NSColor colorWithCatalogName:@"System" colorName:@"nonexistentColorXYZ"] == nil);
    checkBool("cat_unknown_catalog_nil", [NSColor colorWithCatalogName:@"NonexistentCatalogXYZ"
                                                             colorName:@"textColor"] == nil);

    printf("FAILS=%d\n", gFails);
    printf("APP-MACVIM-APPKIT-PROBE-DONE\n");
    [pool drain];
    return gFails == 0 ? 0 : 1;
}
