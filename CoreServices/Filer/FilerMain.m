// SPDX-License-Identifier: GPL-3.0-only
// Additional permission: LICENSES/EdenOS-app-exception.txt
// Parts from the original ravynOS Filer: Copyright (C) 2026 Jack Davenport,
// BSD-2-Clause (LICENSES/BSD-2-Clause-Filer.txt).
// FilerMain.m -- EdenOS native Harmony file manager (Atlas.app).

#import <Cocoa/Cocoa.h>
#import <CoreFoundation/CoreFoundation.h>
#import <notify.h>
#import <stdatomic.h>
#import "FLBrowserController.h"
#import "FLFileModel.h"
#import "FLFileOps.h"
#import "FLInspectorPanel.h"
#import "FLSidebarView.h"

@interface NSApplication (FLWakeSupport)
- (void)_wakeUp;
@end

@interface NSAppearance (FLHarmonyMetrics)
+ (CGFloat)_harmonyMenuBarHeight;
@end

@interface FLBrowserController (FLSlot2Helpers)
- (void)toggleGetInfo:(nullable id)sender;
- (void)copySelectedPath:(nullable id)sender;
- (BOOL)isInspectorVisible;
- (FLInspectorPanel *)activeInspectorPanel;
- (nullable NSMenu *)contextMenuForItemAtIndex:(NSInteger)index;
- (nullable NSMenu *)gridContextMenuForIndex:(NSInteger)index;
- (BOOL)simulateSidebarHitTestClickForPath:(NSString *)path atPitchGap:(BOOL)atPitchGap;
@end
#include <eden/HarmonyMetrics.h>
#include "FLWindowGeometry.h"
#include <stdio.h>
#include <string.h>

static NSString *const FLControlNotification = @"com.edenos.Filer.Control";

static uint64_t FLMixThemeSig(uint64_t h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    return h;
}

static uint64_t FLHashThemePref(uint64_t h, CFStringRef domain, CFStringRef key) {
    CFPropertyListRef v =
        CFPreferencesCopyValue(key, domain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    uint64_t hv = 0;
    if (v != NULL) {
        if (CFGetTypeID(v) == CFBooleanGetTypeID())
            hv = CFBooleanGetValue((CFBooleanRef)v) ? 2ULL : 1ULL;
        else
            hv = (uint64_t)CFHash(v);
        CFRelease(v);
    }
    return FLMixThemeSig(h, hv);
}

/* Hash every preference that changes Atlas' rendered chrome/colors so the
 * duplicate Darwin + distributed theme notifications coalesce into one
 * repaint per switch (#149). */
static uint64_t FLThemeSignature(void) {
    CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
    CFPreferencesAppSynchronize(CFSTR("org.edenos.Harmony"));
    uint64_t h = 14695981039346656037ULL;
    h = FLHashThemePref(h, kCFPreferencesAnyApplication, CFSTR("AppleInterfaceStyle"));
    h = FLHashThemePref(h, CFSTR("org.edenos.Harmony"), CFSTR("ThemeFamily"));
    h = FLHashThemePref(h, CFSTR("org.edenos.Harmony"), CFSTR("AccentColor"));
    h = FLHashThemePref(h, CFSTR("org.edenos.Harmony"), CFSTR("EnableBackdropBlur"));
    h = FLHashThemePref(h, CFSTR("org.edenos.Harmony"), CFSTR("IncreaseContrast"));
    h = FLHashThemePref(h, CFSTR("com.apple.universalaccess"), CFSTR("increaseContrast"));
    return h ? h : 1ULL;
}

@interface FilerAppDelegate : NSObject <NSApplicationDelegate, NSMenuDelegate> {
    int _harmonyNotifyToken;
    atomic_bool _themeRefreshPending;
    BOOL _isApplyingTheme;
    BOOL _hasLastThemeSig;
    uint64_t _lastThemeSig;
}
@property (nonatomic, strong) NSMutableArray<FLBrowserController *> *controllers;
@property (nonatomic, strong, nullable) NSMenu *openWithFileSubmenu;
@property (nonatomic, copy, nullable) NSString *initialPath;
@property (nonatomic, assign) FLViewMode initialViewMode;
@property (nonatomic, assign) BOOL selfTestMode;
@end

@implementation FilerAppDelegate

- (instancetype)init {
    self = [super init];
    if (self) {
        _controllers = [NSMutableArray array];
        _initialViewMode = FLViewModeList;
        _harmonyNotifyToken = -1;
        atomic_init(&_themeRefreshPending, false);
        _isApplyingTheme = NO;
        _hasLastThemeSig = NO;
        _lastThemeSig = 0;
    }
    return self;
}

- (void)dealloc {
    if (_harmonyNotifyToken >= 0) {
        notify_cancel(_harmonyNotifyToken);
        _harmonyNotifyToken = -1;
    }
}

- (nullable FLBrowserController *)activeController {
    NSWindow *keyWin = [NSApp keyWindow];
    for (FLBrowserController *c in self.controllers) {
        if (c.window == keyWin)
            return c;
    }
    return [self.controllers lastObject];
}

- (void)_buildMainMenu {
    NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@"MainMenu"];

    /* Atlas menu */
    NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:@"Atlas" action:NULL keyEquivalent:@""];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"Atlas"];
    [appMenu addItemWithTitle:@"About Atlas" action:@selector(showAboutFiler:) keyEquivalent:@""];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"Empty Trash" action:@selector(menuEmptyTrash:) keyEquivalent:@""];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"Quit Atlas" action:@selector(terminate:) keyEquivalent:@"q"];
    [appItem setSubmenu:appMenu];
    [mainMenu addItem:appItem];

    /* File menu */
    NSMenuItem *fileItem = [[NSMenuItem alloc] initWithTitle:@"File" action:NULL keyEquivalent:@""];
    NSMenu *fileMenu = [[NSMenu alloc] initWithTitle:@"File"];
    NSMenuItem *newWinItem = [fileMenu addItemWithTitle:@"New Atlas Window"
                                                 action:@selector(menuNewWindow:)
                                          keyEquivalent:@"n"];
    [newWinItem setTarget:self];
    NSMenuItem *newFolderItem = [fileMenu addItemWithTitle:@"New Folder"
                                                    action:@selector(menuNewFolder:)
                                             keyEquivalent:@"N"];
    [newFolderItem
        setKeyEquivalentModifierMask:(NSEventModifierFlagCommand | NSEventModifierFlagShift)];
    [fileMenu addItem:[NSMenuItem separatorItem]];
    [fileMenu addItemWithTitle:@"Open" action:@selector(menuOpen:) keyEquivalent:@"o"];
    NSMenuItem *openWithMenuItem = [[NSMenuItem alloc] initWithTitle:@"Open With"
                                                              action:NULL
                                                       keyEquivalent:@""];
    NSMenu *openWithSub = [[NSMenu alloc] initWithTitle:@"Open With"];
    [openWithSub setAutoenablesItems:NO];
    [openWithSub setDelegate:self];
    [openWithMenuItem setSubmenu:openWithSub];
    self.openWithFileSubmenu = openWithSub;
    [fileMenu addItem:openWithMenuItem];
    NSMenuItem *infoMenuItem = [fileMenu addItemWithTitle:@"Get Info"
                                                   action:@selector(menuGetInfo:)
                                            keyEquivalent:@"i"];
    [infoMenuItem setTarget:self];
    [fileMenu addItemWithTitle:@"Rename..." action:@selector(menuRename:) keyEquivalent:@""];
    [fileMenu addItemWithTitle:@"Duplicate" action:@selector(menuDuplicate:) keyEquivalent:@"d"];
    NSMenuItem *moveToMenuItem = [fileMenu addItemWithTitle:@"Move To..."
                                                     action:@selector(menuMoveTo:)
                                              keyEquivalent:@""];
    [moveToMenuItem setTarget:self];
    [fileMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *trashItem = [fileMenu addItemWithTitle:@"Move to Trash"
                                                action:@selector(menuMoveToTrash:)
                                         keyEquivalent:@"\b"];
    [trashItem setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
    [fileMenu addItemWithTitle:@"Close Window" action:@selector(performClose:) keyEquivalent:@"w"];
    [fileItem setSubmenu:fileMenu];
    [mainMenu addItem:fileItem];

    /* Edit menu */
    NSMenuItem *editItem = [[NSMenuItem alloc] initWithTitle:@"Edit" action:NULL keyEquivalent:@""];
    NSMenu *editMenu = [[NSMenu alloc] initWithTitle:@"Edit"];
    [editMenu addItemWithTitle:@"Cut" action:@selector(menuCut:) keyEquivalent:@"x"];
    [editMenu addItemWithTitle:@"Copy" action:@selector(menuCopy:) keyEquivalent:@"c"];
    [editMenu addItemWithTitle:@"Paste" action:@selector(menuPaste:) keyEquivalent:@"v"];
    [editMenu addItemWithTitle:@"Select All" action:@selector(menuSelectAll:) keyEquivalent:@"a"];
    [editMenu addItem:[NSMenuItem separatorItem]];
    [editMenu addItemWithTitle:@"Find..." action:@selector(menuFocusSearch:) keyEquivalent:@"f"];
    [editItem setSubmenu:editMenu];
    [mainMenu addItem:editItem];

    /* View menu */
    NSMenuItem *viewItem = [[NSMenuItem alloc] initWithTitle:@"View" action:NULL keyEquivalent:@""];
    NSMenu *viewMenu = [[NSMenu alloc] initWithTitle:@"View"];
    [viewMenu addItemWithTitle:@"as Icons" action:@selector(menuViewGrid:) keyEquivalent:@"1"];
    [viewMenu addItemWithTitle:@"as List" action:@selector(menuViewList:) keyEquivalent:@"2"];
    [viewMenu addItem:[NSMenuItem separatorItem]];
    [viewMenu addItemWithTitle:@"Refresh" action:@selector(menuRefresh:) keyEquivalent:@"r"];
    [viewItem setSubmenu:viewMenu];
    [mainMenu addItem:viewItem];

    /* Go menu */
    NSMenuItem *goItem = [[NSMenuItem alloc] initWithTitle:@"Go" action:NULL keyEquivalent:@""];
    NSMenu *goMenu = [[NSMenu alloc] initWithTitle:@"Go"];
    [goMenu addItemWithTitle:@"Back" action:@selector(menuGoBack:) keyEquivalent:@"["];
    [goMenu addItemWithTitle:@"Forward" action:@selector(menuGoForward:) keyEquivalent:@"]"];
    NSString *upKey = [NSString stringWithFormat:@"%C", (unichar)NSUpArrowFunctionKey];
    [goMenu addItemWithTitle:@"Enclosing Folder"
                      action:@selector(menuGoEnclosing:)
               keyEquivalent:upKey];
    [goMenu addItem:[NSMenuItem separatorItem]];
    [goMenu addItemWithTitle:@"Applications"
                      action:@selector(menuGoApplications:)
               keyEquivalent:@""];
    [goMenu addItemWithTitle:@"Desktop" action:@selector(menuGoDesktop:) keyEquivalent:@""];
    [goMenu addItemWithTitle:@"Documents" action:@selector(menuGoDocuments:) keyEquivalent:@""];
    [goMenu addItemWithTitle:@"Downloads" action:@selector(menuGoDownloads:) keyEquivalent:@""];
    [goMenu addItemWithTitle:@"Home" action:@selector(menuGoHome:) keyEquivalent:@""];
    [goMenu addItemWithTitle:@"EdenOS" action:@selector(menuGoRoot:) keyEquivalent:@""];
    [goItem setSubmenu:goMenu];
    [mainMenu addItem:goItem];

    /* Window menu */
    NSMenuItem *winItem = [[NSMenuItem alloc] initWithTitle:@"Window"
                                                     action:NULL
                                              keyEquivalent:@""];
    NSMenu *winMenu = [[NSMenu alloc] initWithTitle:@"Window"];
    [winMenu addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
    [winMenu addItemWithTitle:@"Zoom" action:@selector(performZoom:) keyEquivalent:@""];
    [winItem setSubmenu:winMenu];
    [mainMenu addItem:winItem];

    [NSApp setMainMenu:mainMenu];
}

/* ---- Menu Actions ---- */

- (void)showAboutFiler:(id)sender {
    (void)sender;
    NSAlert *a = [[NSAlert alloc] init];
    [a setMessageText:@"Atlas"];
    [a setInformativeText:@"EdenOS Harmony File Manager\nVersion 14.0"];
    [a runModal];
}

- (FLBrowserController *)_createAndTrackControllerWithPath:(nullable NSString *)path {
    FLBrowserController *c = [[FLBrowserController alloc] initWithInitialPath:path];
    __weak typeof(self) weakSelf = self;
    c.onWindowWillClose = ^(FLBrowserController *closed) {
        __strong typeof(weakSelf) strongSelf = weakSelf;
        if (strongSelf && closed) {
            [strongSelf.controllers removeObjectIdenticalTo:closed];
        }
    };
    [self.controllers addObject:c];
    return c;
}

- (void)menuNewWindow:(id)sender {
    (void)sender;
    FLBrowserController *prev = [self activeController];
    FLBrowserController *c =
        [self _createAndTrackControllerWithPath:prev.currentPath ?: @"/Applications"];
    [c showWindowCascadedFromWindow:prev.window];
}

- (void)newWindow:(id)sender {
    [self menuNewWindow:sender];
}

- (void)newDocument:(id)sender {
    [self menuNewWindow:sender];
}

- (BOOL)application:(NSApplication *)sender openFile:(NSString *)filename {
    (void)sender;
    if (!filename || filename.length == 0)
        return NO;
    BOOL isDir = NO;
    if (![[NSFileManager defaultManager] fileExistsAtPath:filename isDirectory:&isDir])
        return NO;
    NSString *dirPath = isDir ? filename : [filename stringByDeletingLastPathComponent];
    for (FLBrowserController *existing in self.controllers) {
        if ([existing.currentPath isEqualToString:dirPath]) {
            [existing.window makeKeyAndOrderFront:nil];
            [NSApp activateIgnoringOtherApps:YES];
            return YES;
        }
    }
    FLBrowserController *prev = [self activeController];
    FLBrowserController *c = [self _createAndTrackControllerWithPath:dirPath];
    if (prev && prev.window)
        [c showWindowCascadedFromWindow:prev.window];
    else
        [c showWindow];
    [NSApp activateIgnoringOtherApps:YES];
    return YES;
}

- (void)application:(NSApplication *)application openURLs:(NSArray<NSURL *> *)urls {
    for (NSURL *u in urls) {
        if ([u isFileURL] && u.path.length > 0)
            [self application:application openFile:u.path];
    }
}

- (void)menuNewFolder:(id)sender {
    [[self activeController] newFolder:sender];
}
- (void)menuOpen:(id)sender {
    [[self activeController] openSelectedItem:sender];
}
- (void)menuGetInfo:(id)sender {
    [[self activeController] toggleGetInfo:sender];
}
- (void)menuRename:(id)sender {
    [[self activeController] renameSelectedItem:sender];
}
- (void)menuDuplicate:(id)sender {
    [[self activeController] duplicateSelectedItem:sender];
}
- (void)menuCut:(id)sender {
    FLBrowserController *c = [self activeController];
    if ([c performTextEditAction:@selector(cut:) sender:sender])
        return;
    [c cutSelectedItem:sender];
}
- (void)menuCopy:(id)sender {
    FLBrowserController *c = [self activeController];
    if ([c performTextEditAction:@selector(copy:) sender:sender])
        return;
    [c copySelectedItem:sender];
}
- (void)menuPaste:(id)sender {
    FLBrowserController *c = [self activeController];
    if ([c performTextEditAction:@selector(paste:) sender:sender])
        return;
    [c pasteItems:sender];
}
- (void)menuSelectAll:(id)sender {
    FLBrowserController *c = [self activeController];
    if ([c performTextEditAction:@selector(selectAll:) sender:sender])
        return;
    [c selectAllItems:sender];
}
- (void)menuMoveTo:(id)sender {
    [[self activeController] moveSelectedItems:sender];
}
- (void)menuMoveToTrash:(id)sender {
    [[self activeController] moveSelectedToTrash:sender];
}
- (void)menuNeedsUpdate:(NSMenu *)menu {
    if (menu != self.openWithFileSubmenu) {
        return;
    }
    [menu removeAllItems];
    FLBrowserController *c = [self activeController];
    FLFileItem *sel = nil;
    if (c) {
        NSInteger idx = [c selectedTableRow];
        if (idx >= 0 && idx < (NSInteger)c.displayedItems.count) {
            sel = c.displayedItems[(NSUInteger)idx];
        }
    }
    NSMenu *built = c ? [c buildOpenWithSubmenuForItem:sel] : nil;
    if (built) {
        for (NSMenuItem *mi in [[built itemArray] copy]) {
            [built removeItem:mi];
            [menu addItem:mi];
        }
    } else {
        NSMenuItem *otherItem = [menu addItemWithTitle:@"Other..."
                                                action:NULL
                                         keyEquivalent:@""];
        [otherItem setEnabled:NO];
    }
}
- (void)menuEmptyTrash:(id)sender {
    [[self activeController] emptyTrash:sender];
}
- (void)menuFocusSearch:(id)sender {
    [[self activeController] focusSearchField:sender];
}
- (void)menuViewGrid:(id)sender {
    (void)sender;
    [[self activeController] setViewMode:FLViewModeGrid];
}
- (void)menuViewList:(id)sender {
    (void)sender;
    [[self activeController] setViewMode:FLViewModeList];
}
- (void)menuRefresh:(id)sender {
    (void)sender;
    [[self activeController] reloadDirectory];
}
- (void)menuGoBack:(id)sender {
    [[self activeController] goBack:sender];
}
- (void)menuGoForward:(id)sender {
    [[self activeController] goForward:sender];
}
- (void)menuGoEnclosing:(id)sender {
    [[self activeController] goEnclosingFolder:sender];
}
- (void)menuGoApplications:(id)sender {
    (void)sender;
    [[self activeController] navigateToPath:@"/Applications" pushHistory:YES];
}
- (void)menuGoDesktop:(id)sender {
    (void)sender;
    [[self activeController]
        navigateToPath:[[FLFileModel homeDirectory] stringByAppendingPathComponent:@"Desktop"]
           pushHistory:YES];
}
- (void)menuGoDocuments:(id)sender {
    (void)sender;
    [[self activeController]
        navigateToPath:[[FLFileModel homeDirectory] stringByAppendingPathComponent:@"Documents"]
           pushHistory:YES];
}
- (void)menuGoDownloads:(id)sender {
    (void)sender;
    [[self activeController]
        navigateToPath:[[FLFileModel homeDirectory] stringByAppendingPathComponent:@"Downloads"]
           pushHistory:YES];
}
- (void)menuGoHome:(id)sender {
    (void)sender;
    [[self activeController] navigateToPath:[FLFileModel homeDirectory] pushHistory:YES];
}
- (void)menuGoRoot:(id)sender {
    (void)sender;
    [[self activeController] navigateToPath:@"/" pushHistory:YES];
}

/* ---- Distributed Notification Handlers (Live Theme & Gate Control) ---- */

- (void)_wakeMainRunLoop {
    if (getenv("FILER_SELFTEST_MODE"))
        return;
    if (![NSThread isMainThread]) {
        CFRunLoopWakeUp(CFRunLoopGetMain());
        return;
    }
    NSEvent *ev = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                     location:NSZeroPoint
                                modifierFlags:0
                                    timestamp:0
                                 windowNumber:0
                                      context:nil
                                      subtype:0
                                        data1:0
                                        data2:0];
    if (ev)
        [NSApp postEvent:ev atStart:NO];
    if ([NSApp respondsToSelector:@selector(_wakeUp)])
        [NSApp _wakeUp];
    CFRunLoopWakeUp(CFRunLoopGetMain());
}

- (void)_applyDistributedThemeInfo:(nullable NSDictionary *)info {
    if (_isApplyingTheme) {
        atomic_store(&_themeRefreshPending, true);
        return;
    }
    _isApplyingTheme = YES;
    atomic_store(&_themeRefreshPending, false);
    BOOL dark = FLIsDarkMode();
    id styleObj = info[@"AppleInterfaceStyle"];
    if ([styleObj isKindOfClass:[NSString class]]) {
        dark = ([(NSString *)styleObj caseInsensitiveCompare:@"Dark"] == NSOrderedSame);
    }
    uint64_t sig = FLThemeSignature();
    if ([styleObj isKindOfClass:[NSString class]])
        sig = FLMixThemeSig(sig, (uint64_t)[styleObj hash]);
    if (_hasLastThemeSig && sig == _lastThemeSig) {
        _isApplyingTheme = NO;
        return;
    }
    _lastThemeSig = sig;
    _hasLastThemeSig = YES;
    {
        SEL refSel = NSSelectorFromString(@"_refreshSystemAppearance");
        if ([NSAppearance respondsToSelector:refSel]) {
            ((void (*)(id, SEL))[(id)[NSAppearance class] methodForSelector:refSel])(
                [NSAppearance class], refSel);
        }
    }
    FLApplyAppearance(dark, nil);
    for (FLBrowserController *c in [self.controllers copy]) {
        [c applyThemeWithDarkMode:dark];
    }
    _isApplyingTheme = NO;
    [self _wakeMainRunLoop];
    if (atomic_exchange(&_themeRefreshPending, false)) {
        __weak typeof(self) weakSelf = self;
        dispatch_async(dispatch_get_main_queue(), ^{
            [weakSelf _applyDistributedThemeInfo:nil];
        });
    }
}

- (void)_onDistributedThemeChanged:(NSNotification *)note {
    NSDictionary *info = [note.userInfo copy];
    if ([NSThread isMainThread]) {
        [self _applyDistributedThemeInfo:info];
        return;
    }
    if (info == nil && atomic_exchange(&_themeRefreshPending, true)) {
        CFRunLoopWakeUp(CFRunLoopGetMain());
        return;
    }
    __weak typeof(self) weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        [weakSelf _applyDistributedThemeInfo:info];
    });
    CFRunLoopWakeUp(CFRunLoopGetMain());
}

- (void)_onDistributedControl:(NSNotification *)note {
    NSDictionary *info = [note.userInfo copy];
    dispatch_block_t work = ^{
        FLBrowserController *c = [self activeController];
        if (!c)
            return;
        NSString *action = info[@"action"];
        NSString *arg = info[@"arg"];
        if ([action isEqualToString:@"navigate"] && arg.length > 0) {
            [c navigateToPath:arg pushHistory:YES];
        } else if ([action isEqualToString:@"view"]) {
            [c setViewMode:([arg isEqualToString:@"grid"] ? FLViewModeGrid : FLViewModeList)];
        } else if ([action isEqualToString:@"info"]) {
            [c showGetInfo:nil];
        } else if ([action isEqualToString:@"close_info"]) {
            [c closeGetInfo:nil];
        } else if ([action isEqualToString:@"search"]) {
            [c setSearchQuery:(arg ?: @"")];
            if (getenv("FILER_GATE_READY_MARKER")) {
                printf("FILER_SEARCH_READY=%lu\n", (unsigned long)c.displayedItems.count);
                fflush(stdout);
            }
        } else if ([action isEqualToString:@"zoom"]) {
            [c.window performZoom:nil];
            [c.window display];
            if (getenv("FILER_GATE_READY_MARKER")) {
                NSRect zf = c.window.frame;
                printf("FILER_ZOOM_READY=%.0f,%.0f,%.0f,%.0f\n", zf.origin.x, zf.origin.y,
                       zf.size.width, zf.size.height);
                fflush(stdout);
            }
        } else if ([action isEqualToString:@"new_window"]) {
            [self menuNewWindow:nil];
            FLBrowserController *nc = [self activeController];
            if (getenv("FILER_GATE_READY_MARKER")) {
                NSRect nf = nc.window.frame;
                printf("FILER_NEW_WINDOW_READY=%lu frame=%.0f,%.0f,%.0f,%.0f count=%lu\n",
                       (unsigned long)nc.tableRowCount, nf.origin.x, nf.origin.y, nf.size.width,
                       nf.size.height, (unsigned long)self.controllers.count);
                fflush(stdout);
            }
        } else if ([action isEqualToString:@"refresh"]) {
            [c reloadDirectory];
        }
    };
    if ([NSThread isMainThread]) {
        work();
    } else {
        dispatch_async(dispatch_get_main_queue(), work);
        [self _wakeMainRunLoop];
    }
}

/* ---- Automated Self-Test for File Operations ---- */

- (int)runSelfTest {
    setenv("FILER_SELFTEST_MODE", "1", 1);
    int fails = 0;
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *sandbox = [NSString stringWithFormat:@"/tmp/filer-selftest-%d", (int)getpid()];
    [fm removeItemAtPath:sandbox error:nil];
    [fm createDirectoryAtPath:sandbox withIntermediateDirectories:YES attributes:nil error:nil];

    /* 1. Create folder */
    NSString *createdDir = nil;
    NSError *err = nil;
    BOOL mkOk = [FLFileOps createNewFolderInDirectory:sandbox
                                             baseName:@"ProjectAlpha"
                                          createdPath:&createdDir
                                                error:&err];
    BOOL dirExists = NO;
    mkOk =
        mkOk && createdDir && [fm fileExistsAtPath:createdDir isDirectory:&dirExists] && dirExists;
    printf("FILER_SELFTEST_NEW_FOLDER=%s path=%s\n", mkOk ? "PASS" : "FAIL",
           [createdDir UTF8String] ?: "");
    if (!mkOk)
        fails++;

    /* 2. Write file, duplicate, rename */
    NSString *fileA = [sandbox stringByAppendingPathComponent:@"notes.txt"];
    [@"EdenOS Filer test payload\n" writeToFile:fileA
                                     atomically:YES
                                       encoding:NSUTF8StringEncoding
                                          error:nil];
    NSString *dupPath = nil;
    BOOL dupOk = [FLFileOps duplicateItemAtPath:fileA newPath:&dupPath error:&err];
    NSString *renPath = nil;
    BOOL renOk = dupOk && [FLFileOps renameItemAtPath:dupPath
                                            toNewName:@"renamed-notes.txt"
                                              newPath:&renPath
                                                error:&err];
    BOOL renExists = renOk && [fm fileExistsAtPath:renPath] && ![fm fileExistsAtPath:dupPath];
    printf("FILER_SELFTEST_COPY_RENAME=%s path=%s\n", renExists ? "PASS" : "FAIL",
           [renPath UTF8String] ?: "");
    if (!renExists)
        fails++;

    /* 3. Pasteboard copy + paste into subfolder */
    [FLFileOps copyPathsToPasteboard:@[ fileA ] cut:NO];
    NSArray<NSString *> *pasted = nil;
    BOOL pasteOk = [FLFileOps pasteItemsIntoDirectory:createdDir createdPaths:&pasted error:&err];
    BOOL pasteExists = pasteOk && pasted.count == 1 && [fm fileExistsAtPath:pasted[0]];
    printf("FILER_SELFTEST_PASTEBOARD=%s count=%lu\n", pasteExists ? "PASS" : "FAIL",
           (unsigned long)pasted.count);
    if (!pasteExists)
        fails++;

    /* 4. Directory enumeration + live search filter + sort */
    NSArray<FLFileItem *> *all = [FLFileModel contentsOfDirectoryAtPath:sandbox
                                                             showHidden:NO
                                                                  error:&err];
    NSArray<FLFileItem *> *filtered = [FLFileModel filterItems:all withQuery:@"renamed"];
    BOOL filterOk = (all.count == 3 && filtered.count == 1 &&
                     [filtered[0].name isEqualToString:@"renamed-notes.txt"]);
    printf("FILER_SELFTEST_FILTER=%s all=%lu filtered=%lu\n", filterOk ? "PASS" : "FAIL",
           (unsigned long)all.count, (unsigned long)filtered.count);
    if (!filterOk)
        fails++;

    /* 5. Live UI invariants: Zoom work-area clamping, filter clear, Cmd+N rows, toolbar count layout */
    FLBrowserController *ctrl1 = [[FLBrowserController alloc] initWithInitialPath:sandbox];
    NSRect screenF = (ctrl1.window.screen ?: [NSScreen mainScreen]).frame;
    if (screenF.size.width < 640.0 || screenF.size.height < 480.0) {
        screenF = NSMakeRect(0, 0, 1280.0, 800.0);
    }
    NSRect zoomedF = [ctrl1 windowWillUseStandardFrame:ctrl1.window
                                          defaultFrame:NSMakeRect(0, 0, 2560.0, 1600.0)];
    CGFloat menuBarH = [NSAppearance respondsToSelector:@selector(_harmonyMenuBarHeight)]
                           ? [NSAppearance _harmonyMenuBarHeight]
                           : (CGFloat)HM_MENUBAR_HEIGHT_PT;
    CGFloat maxAllowedTop = NSMaxY(screenF) - menuBarH + 0.5;
    BOOL zoomOk = (zoomedF.size.width > 0.0 && zoomedF.size.height > 0.0 &&
                   zoomedF.origin.y >= screenF.origin.y + 48.0 &&
                   NSMaxY(zoomedF) <= maxAllowedTop && zoomedF.size.height < screenF.size.height);
    printf("FILER_SELFTEST_ZOOM_WORKAREA=%s frame=%.0f,%.0f,%.0f,%.0f screen=%.0f,%.0f\n",
           zoomOk ? "PASS" : "FAIL", zoomedF.origin.x, zoomedF.origin.y, zoomedF.size.width,
           zoomedF.size.height, screenF.size.width, screenF.size.height);
    if (!zoomOk)
        fails++;

    [ctrl1 setSearchQuery:@"renamed"];
    NSUInteger narrowedCount = ctrl1.displayedItems.count;
    NSInteger narrowedRows = ctrl1.tableRowCount;
    [ctrl1 setSearchQuery:@""];
    NSUInteger restoredCount = ctrl1.displayedItems.count;
    NSInteger restoredRows = ctrl1.tableRowCount;
    [ctrl1 setSearchQuery:@"\x7f"];
    NSUInteger ctrlCharCount = ctrl1.displayedItems.count;
    BOOL filterClearOk = (narrowedCount == 1 && narrowedRows == 1 && restoredCount == 3 &&
                          restoredRows == 3 && ctrlCharCount == 3);
    printf("FILER_SELFTEST_FILTER_CLEAR=%s narrowed=%lu/%ld restored=%lu/%ld ctrl=%lu\n",
           filterClearOk ? "PASS" : "FAIL", (unsigned long)narrowedCount, (long)narrowedRows,
           (unsigned long)restoredCount, (long)restoredRows, (unsigned long)ctrlCharCount);
    if (!filterClearOk)
        fails++;

    FLBrowserController *ctrl2 = [[FLBrowserController alloc] initWithInitialPath:sandbox];
    NSArray<NSTableColumn *> *cols = [ctrl2 tableColumns];
    BOOL colsOk = (cols.count == 4);
    for (NSTableColumn *col in cols) {
        NSCell *cell = col.dataCell;
        if (col.width < 64.0 || cell.lineBreakMode != NSLineBreakByTruncatingTail || cell.wraps) {
            colsOk = NO;
        }
    }
    BOOL newWinOk = (ctrl2.displayedItems.count == 3 && ctrl2.tableRowCount == 3 && colsOk);
    printf("FILER_SELFTEST_NEW_WINDOW_ROWS=%s items=%lu rows=%ld cols=%lu colsOk=%d\n",
           newWinOk ? "PASS" : "FAIL", (unsigned long)ctrl2.displayedItems.count,
           (long)ctrl2.tableRowCount, (unsigned long)cols.count, colsOk ? 1 : 0);
    if (!newWinOk)
        fails++;

    NSRect countRect = [ctrl1 toolbarItemCountRect];
    NSRect segRect = [ctrl1 viewModeControlFrame];
    BOOL toolbarOk = (countRect.size.width > 0.0 && countRect.size.height > 0.0 &&
                      segRect.size.width > 0.0 && NSMaxX(countRect) <= NSMinX(segRect));
    printf(
        "FILER_SELFTEST_TOOLBAR_LAYOUT=%s count=(%.0f,%.0f,%.0f,%.0f) seg=(%.0f,%.0f,%.0f,%.0f)\n",
        toolbarOk ? "PASS" : "FAIL", countRect.origin.x, countRect.origin.y, countRect.size.width,
        countRect.size.height, segRect.origin.x, segRect.origin.y, segRect.size.width,
        segRect.size.height);
    if (!toolbarOk)
        fails++;

    /* 5b. P0-LIVE-16: Dark Mode -> Grid -> List -> navigate "/" -> "/usr" */
    [ctrl1 applyThemeWithDarkMode:YES];
    [ctrl1 setViewMode:FLViewModeGrid];
    [ctrl1 setViewMode:FLViewModeList];
    [ctrl1 navigateToPath:@"/" pushHistory:YES];
    NSUInteger rootCount = ctrl1.displayedItems.count;
    [ctrl1 navigateToPath:@"/usr" pushHistory:YES];
    BOOL darkUsrOk = ([ctrl1.currentPath isEqualToString:@"/usr"] && rootCount > 0 &&
                      ctrl1.displayedItems.count > 0 &&
                      ctrl1.tableRowCount == (NSInteger)ctrl1.displayedItems.count);
    printf("FILER_SELFTEST_DARK_GRID_LIST_USR=%s root=%lu usr=%lu rows=%ld\n",
           darkUsrOk ? "PASS" : "FAIL", (unsigned long)rootCount,
           (unsigned long)ctrl1.displayedItems.count, (long)ctrl1.tableRowCount);
    if (!darkUsrOk)
        fails++;
    [ctrl1 applyThemeWithDarkMode:NO];

    /* 5c. P1-LIVE-26: Grid tile label rect never left-clips short or long filenames */
    NSRect tileBounds = NSMakeRect(0.0, 0.0, 108.0, 94.0);
    NSArray<NSString *> *testNames = @[
        @"bin", @"EdenInstaller.pkg", @"ReleaseImage.dmg",
        @"VeryLongFilenameThatMustTruncateCleanly.txt"
    ];
    BOOL gridLabelOk = YES;
    for (NSString *tn in testNames) {
        NSRect lr = [ctrl1 gridLabelRectForName:tn tileBounds:tileBounds];
        if (lr.origin.x < tileBounds.origin.x || NSMaxX(lr) > NSMaxX(tileBounds) ||
            lr.size.width <= 0.0 || lr.size.height <= 0.0) {
            gridLabelOk = NO;
        }
    }
    printf("FILER_SELFTEST_GRID_LABEL_CLIP=%s\n", gridLabelOk ? "PASS" : "FAIL");
    if (!gridLabelOk)
        fails++;

    /* 5d. P2-LIVE-10: Unfocused Light selected row uses dark ink; focused/Dark use light ink */
    NSColorSpace *srgb = [NSColorSpace sRGBColorSpace];
    NSColor *unfocusedLight = [ctrl1 selectedRowTextColorForFocused:NO darkMode:NO primary:YES];
    unfocusedLight = [unfocusedLight colorUsingColorSpace:srgb] ?: unfocusedLight;
    NSColor *focusedLight = [ctrl1 selectedRowTextColorForFocused:YES darkMode:NO primary:YES];
    focusedLight = [focusedLight colorUsingColorSpace:srgb] ?: focusedLight;
    NSColor *unfocusedDark = [ctrl1 selectedRowTextColorForFocused:NO darkMode:YES primary:YES];
    unfocusedDark = [unfocusedDark colorUsingColorSpace:srgb] ?: unfocusedDark;
    NSColor *focusedDark = [ctrl1 selectedRowTextColorForFocused:YES darkMode:YES primary:YES];
    focusedDark = [focusedDark colorUsingColorSpace:srgb] ?: focusedDark;
    CGFloat ulLuma =
        ([unfocusedLight redComponent] * 0.2126 + [unfocusedLight greenComponent] * 0.7152 +
         [unfocusedLight blueComponent] * 0.0722);
    CGFloat flLuma =
        ([focusedLight redComponent] * 0.2126 + [focusedLight greenComponent] * 0.7152 +
         [focusedLight blueComponent] * 0.0722);
    CGFloat udLuma =
        ([unfocusedDark redComponent] * 0.2126 + [unfocusedDark greenComponent] * 0.7152 +
         [unfocusedDark blueComponent] * 0.0722);
    CGFloat fdLuma = ([focusedDark redComponent] * 0.2126 + [focusedDark greenComponent] * 0.7152 +
                      [focusedDark blueComponent] * 0.0722);
    BOOL contrastOk = (ulLuma < 0.35 && flLuma > 0.85 && udLuma > 0.85 && fdLuma > 0.85);
    printf("FILER_SELFTEST_UNFOCUSED_LIGHT_CONTRAST=%s ul=%.2f fl=%.2f ud=%.2f fd=%.2f\n",
           contrastOk ? "PASS" : "FAIL", ulLuma, flLuma, udLuma, fdLuma);
    if (!contrastOk)
        fails++;

    /* 5e. P1-LIVE-30 + P2-LIVE-23: newWindow spawns a visibly cascaded 2nd window inside work area */
    [self.controllers addObject:ctrl1];
    [ctrl1 showWindowCascadedFromWindow:nil];
    NSRect win1F = ctrl1.window.frame;
    [self menuNewWindow:nil];
    FLBrowserController *ctrl3 = [self.controllers lastObject];
    NSRect win3F = ctrl3 ? ctrl3.window.frame : NSZeroRect;
    NSRect wa3 = ctrl3 ? [ctrl3 currentWorkArea] : NSZeroRect;
    CGFloat dxCascade = win3F.origin.x - win1F.origin.x;
    CGFloat dyCascade = win3F.origin.y - win1F.origin.y;
    BOOL cascadeOk =
        (ctrl3 != nil && ctrl3 != ctrl1 && [ctrl3.window isVisible] && win3F.size.width >= 760.0 &&
         win3F.size.height >= 480.0 && (fabs(dxCascade) >= 20.0 || fabs(dyCascade) >= 20.0) &&
         win3F.origin.x >= NSMinX(wa3) - 0.5 && NSMaxX(win3F) <= NSMaxX(wa3) + 0.5 &&
         win3F.origin.y >= NSMinY(wa3) - 0.5 && NSMaxY(win3F) <= NSMaxY(wa3) + 0.5);
    printf("FILER_SELFTEST_NEW_WINDOW_CASCADE=%s w1=(%.0f,%.0f) w2=(%.0f,%.0f,%.0f,%.0f) vis=%d\n",
           cascadeOk ? "PASS" : "FAIL", win1F.origin.x, win1F.origin.y, win3F.origin.x,
           win3F.origin.y, win3F.size.width, win3F.size.height,
           (ctrl3 && [ctrl3.window isVisible]) ? 1 : 0);
    if (!cascadeOk)
        fails++;
    BOOL cascadeOffsetOk = (cascadeOk && fabs(dxCascade) >= 20.0 && fabs(dyCascade) >= 20.0);
    printf("FILER_SELFTEST_CASCADE_OFFSET=%s dx=%.0f dy=%.0f wa=(%.0f,%.0f,%.0f,%.0f)\n",
           cascadeOffsetOk ? "PASS" : "FAIL", dxCascade, dyCascade, wa3.origin.x, wa3.origin.y,
           wa3.size.width, wa3.size.height);
    if (!cascadeOffsetOk)
        fails++;

    /* 5e2. P1-LIVE-9: Right-click context menus (List + Grid, item + empty space) */
    NSMenu *itemMenu = [ctrl1 contextMenuForItemAtIndex:0];
    NSMenu *bgMenu = [ctrl1 contextMenuForItemAtIndex:-1];
    NSMenu *gridItemMenu = [ctrl1 gridContextMenuForIndex:0];
    NSMenu *gridBgMenu = [ctrl1 gridContextMenuForIndex:-1];
    BOOL itemMenuOk = (itemMenu != nil && [itemMenu itemWithTitle:@"Open"] != nil &&
                       [itemMenu itemWithTitle:@"Get Info"] != nil &&
                       [itemMenu itemWithTitle:@"Rename..."] != nil &&
                       [itemMenu itemWithTitle:@"Duplicate"] != nil &&
                       [itemMenu itemWithTitle:@"Copy Path"] != nil &&
                       [itemMenu itemWithTitle:@"Move to Trash"] != nil);
    BOOL bgMenuOk = (bgMenu != nil && [bgMenu itemWithTitle:@"New Folder"] != nil &&
                     [bgMenu itemWithTitle:@"New Atlas Window"] != nil &&
                     [bgMenu itemWithTitle:@"Toggle List / Grid"] != nil &&
                     [bgMenu itemWithTitle:@"Refresh"] != nil);
    BOOL gridMenuOk = (gridItemMenu != nil && [gridItemMenu itemWithTitle:@"Open"] != nil &&
                       gridBgMenu != nil && [gridBgMenu itemWithTitle:@"New Folder"] != nil);
    NSString *expectedCopyPath =
        (ctrl1.displayedItems.count > 0) ? ctrl1.displayedItems[0].path : ctrl1.currentPath;
    [ctrl1 copySelectedPath:nil];
    NSString *copiedPath = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
    BOOL copyPathOk = (copiedPath.length > 0 && [copiedPath isEqualToString:expectedCopyPath]);
    BOOL ctxMenuOk = (itemMenuOk && bgMenuOk && gridMenuOk && copyPathOk);
    printf("FILER_SELFTEST_CONTEXT_MENU=%s item=%d bg=%d grid=%d copyPath=%d\n",
           ctxMenuOk ? "PASS" : "FAIL", itemMenuOk ? 1 : 0, bgMenuOk ? 1 : 0, gridMenuOk ? 1 : 0,
           copyPathOk ? 1 : 0);
    if (!ctxMenuOk)
        fails++;

    /* 5e3. P2-LIVE-19: Inspector Cmd+I open/toggle + Esc & Cmd+W keyboard close */
    [ctrl1 toggleGetInfo:nil];
    BOOL openedByCmdI = [ctrl1 isInspectorVisible];
    FLInspectorPanel *insp = [ctrl1 activeInspectorPanel];
    BOOL notReleasedOnClose = (insp.panel != nil && ![insp.panel isReleasedWhenClosed]);
    NSEvent *escEv = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                      location:NSZeroPoint
                                 modifierFlags:0
                                     timestamp:0
                                  windowNumber:[insp.panel windowNumber]
                                       context:nil
                                    characters:@"\x1b"
                   charactersIgnoringModifiers:@"\x1b"
                                     isARepeat:NO
                                       keyCode:53];
    [insp.panel keyDown:escEv];
    BOOL closedByEsc = ![ctrl1 isInspectorVisible];
    [ctrl1 toggleGetInfo:nil];
    BOOL reopenedByCmdI = [ctrl1 isInspectorVisible];
    NSEvent *cmdWEv = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                       location:NSZeroPoint
                                  modifierFlags:NSEventModifierFlagCommand
                                      timestamp:0
                                   windowNumber:[insp.panel windowNumber]
                                        context:nil
                                     characters:@"w"
                    charactersIgnoringModifiers:@"w"
                                      isARepeat:NO
                                        keyCode:13];
    BOOL cmdWHandled = [insp.panel performKeyEquivalent:cmdWEv];
    BOOL closedByCmdW = ![ctrl1 isInspectorVisible];
    BOOL inspKeysOk = (openedByCmdI && notReleasedOnClose && closedByEsc && reopenedByCmdI &&
                       cmdWHandled && closedByCmdW);
    printf("FILER_SELFTEST_INSPECTOR_KEYS=%s open=%d esc=%d reopen=%d cmdW=%d/%d rwc=%d\n",
           inspKeysOk ? "PASS" : "FAIL", openedByCmdI ? 1 : 0, closedByEsc ? 1 : 0,
           reopenedByCmdI ? 1 : 0, cmdWHandled ? 1 : 0, closedByCmdW ? 1 : 0,
           notReleasedOnClose ? 0 : 1);
    if (!inspKeysOk)
        fails++;

    /* 5f. P1-LIVE-21 (reopened): performZoom clamps strictly inside work area & repaints */
    [ctrl1.window performZoom:nil];
    NSRect zActual = ctrl1.window.frame;
    NSRect wa1 = [ctrl1 currentWorkArea];
    BOOL zoomRepaintOk =
        (zActual.size.width >= 760.0 && zActual.size.height >= 480.0 &&
         zActual.origin.y >= NSMinY(wa1) - 0.5 && NSMaxY(zActual) <= NSMaxY(wa1) + 0.5);
    printf("FILER_SELFTEST_ZOOM_REPAINT=%s frame=(%.0f,%.0f,%.0f,%.0f) wa=(%.0f,%.0f,%.0f,%.0f)\n",
           zoomRepaintOk ? "PASS" : "FAIL", zActual.origin.x, zActual.origin.y, zActual.size.width,
           zActual.size.height, wa1.origin.x, wa1.origin.y, wa1.size.width, wa1.size.height);
    if (!zoomRepaintOk)
        fails++;

    /* 5g. P1-LIVE-10: initial List header visible + Down-arrow row advance & scroll in /usr/bin */
    BOOL initHeaderOk = [ctrl2 hasVisibleTableHeader];
    [ctrl2 navigateToPath:@"/usr/bin" pushHistory:YES];
    NSInteger rowBefore = [ctrl2 selectedTableRow];
    BOOL movedDown = [ctrl2 selectNextRowAndScroll];
    NSInteger rowAfter = [ctrl2 selectedTableRow];
    CGFloat scrollBefore = [ctrl2 listScrollOriginY];
    [ctrl2 scrollListByDeltaY:-120.0];
    CGFloat scrollAfter = [ctrl2 listScrollOriginY];
    BOOL listNavOk = (initHeaderOk && movedDown && rowAfter == rowBefore + 1 &&
                      (ctrl2.tableRowCount <= 15 || scrollAfter > scrollBefore));
    printf("FILER_SELFTEST_LIST_HEADER_AND_NAV=%s hdr=%d row=%ld->%ld scroll=%.0f->%.0f rows=%ld\n",
           listNavOk ? "PASS" : "FAIL", initHeaderOk ? 1 : 0, (long)rowBefore, (long)rowAfter,
           scrollBefore, scrollAfter, (long)ctrl2.tableRowCount);
    if (!listNavOk)
        fails++;

    /* 5h. P1-LIVE-29: Same-transition Light -> Dark -> Light CFPreferences sync (zero 1-step lag) */
    CFPropertyListRef savedStyle =
        CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication,
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), CFSTR("Dark"), kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    BOOL readDark1 = FLIsDarkMode();
    [ctrl1 applyThemeWithDarkMode:readDark1];
    NSString *darkAppName = [[ctrl1.window appearance] name] ?: @"";
    NSInteger darkRows = ctrl1.tableRowCount;
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), NULL, kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    BOOL readLight1 = FLIsDarkMode();
    [ctrl1 applyThemeWithDarkMode:readLight1];
    NSString *lightAppName = [[ctrl1.window appearance] name] ?: @"";
    NSInteger lightRows = ctrl1.tableRowCount;
    BOOL themeSyncOk =
        (readDark1 == YES && readLight1 == NO &&
         [darkAppName isEqualToString:NSAppearanceNameDarkAqua] &&
         [lightAppName isEqualToString:NSAppearanceNameAqua] && darkRows > 0 && lightRows > 0);
    printf("FILER_SELFTEST_LIVE_THEME_SYNC=%s dark=%d(%s,rows=%ld) light=%d(%s,rows=%ld)\n",
           themeSyncOk ? "PASS" : "FAIL", readDark1 ? 1 : 0, [darkAppName UTF8String],
           (long)darkRows, readLight1 ? 1 : 0, [lightAppName UTF8String], (long)lightRows);
    if (!themeSyncOk)
        fails++;

    if (ctrl3 && ctrl3 != ctrl1) {
        [ctrl3.window close];
    }
    [self.controllers removeAllObjects];
    [ctrl2.window close];
    [ctrl1.window close];

    /* 5i. P2-LIVE-13: Initial Dark-Mode open + focus transitions keep body populated */
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), CFSTR("Dark"), kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    FLBrowserController *darkInitCtrl = [[FLBrowserController alloc] initWithInitialPath:sandbox];
    [darkInitCtrl showWindowCascadedFromWindow:nil];
    NSInteger initDarkRows = darkInitCtrl.tableRowCount;
    BOOL initDarkHdr = [darkInitCtrl hasVisibleTableHeader];
    NSString *initDarkApp = [[darkInitCtrl.window appearance] name] ?: @"";
    [darkInitCtrl
        windowDidResignKey:[NSNotification notificationWithName:NSWindowDidResignKeyNotification
                                                         object:darkInitCtrl.window]];
    [darkInitCtrl
        windowDidResignMain:[NSNotification notificationWithName:NSWindowDidResignMainNotification
                                                          object:darkInitCtrl.window]];
    NSInteger resignRows = darkInitCtrl.tableRowCount;
    [darkInitCtrl
        windowDidBecomeKey:[NSNotification notificationWithName:NSWindowDidBecomeKeyNotification
                                                         object:darkInitCtrl.window]];
    [darkInitCtrl
        windowDidBecomeMain:[NSNotification notificationWithName:NSWindowDidBecomeMainNotification
                                                          object:darkInitCtrl.window]];
    NSInteger regainRows = darkInitCtrl.tableRowCount;
    BOOL darkInitFocusOk = (initDarkRows == 3 && initDarkHdr &&
                            [initDarkApp isEqualToString:NSAppearanceNameDarkAqua] &&
                            resignRows == 3 && regainRows == 3);
    printf("FILER_SELFTEST_DARK_INIT_AND_FOCUS=%s init=%ld hdr=%d app=%s resign=%ld regain=%ld\n",
           darkInitFocusOk ? "PASS" : "FAIL", (long)initDarkRows, initDarkHdr ? 1 : 0,
           [initDarkApp UTF8String], (long)resignRows, (long)regainRows);
    if (!darkInitFocusOk)
        fails++;

    /* 5j. P2-LIVE-24: Sidebar width stays <= 30% (180..230pt) with non-overlapping right pane at 1x & 2x */
    BOOL sidebarRatioOk = YES;
    CGFloat testWidths[4] = {760.0, 960.0, 1280.0, 1920.0};
    CGFloat lastSbW = 0.0;
    NSRect lastRightF = NSZeroRect;
    for (int wi = 0; wi < 4; wi++) {
        CGFloat tw = testWidths[wi];
        NSRect wf = darkInitCtrl.window.frame;
        wf.size.width = tw;
        [darkInitCtrl.window setFrame:wf display:NO];
        [darkInitCtrl
            windowDidResize:[NSNotification notificationWithName:NSWindowDidResizeNotification
                                                          object:darkInitCtrl.window]];
        CGFloat sbW = [darkInitCtrl sidebarWidth];
        NSRect rpF = [darkInitCtrl rightPaneFrame];
        CGFloat actualW = darkInitCtrl.window.frame.size.width;
        if (sbW < 179.5 || sbW > 230.5 || sbW > floor(actualW * 0.30) + 0.5 || rpF.origin.x < sbW ||
            rpF.size.width < 360.0) {
            sidebarRatioOk = NO;
        }
        lastSbW = sbW;
        lastRightF = rpF;
    }
    printf("FILER_SELFTEST_SIDEBAR_RATIO_1X=%s sbW=%.0f right=(%.0f,%.0f)\n",
           sidebarRatioOk ? "PASS" : "FAIL", lastSbW, lastRightF.origin.x, lastRightF.size.width);
    if (!sidebarRatioOk)
        fails++;

    /* 5k. P1-LIVE-37: List<->Grid toggle & Inspector open/close flush synchronously with zero lag */
    NSUInteger fl0 = [darkInitCtrl synchronousFlushCount];
    [darkInitCtrl setViewMode:FLViewModeGrid];
    NSUInteger fl1 = [darkInitCtrl synchronousFlushCount];
    BOOL gridClean = ![darkInitCtrl.window viewsNeedDisplay];
    [darkInitCtrl setViewMode:FLViewModeList];
    NSUInteger fl2 = [darkInitCtrl synchronousFlushCount];
    BOOL listClean = ![darkInitCtrl.window viewsNeedDisplay];
    [darkInitCtrl showGetInfo:nil];
    NSUInteger fl3 = [darkInitCtrl synchronousFlushCount];
    BOOL inspVis = [darkInitCtrl isInspectorVisible];
    BOOL inspClean = (darkInitCtrl.activeInspectorPanel.panel != nil &&
                      ![darkInitCtrl.activeInspectorPanel.panel viewsNeedDisplay]);
    [darkInitCtrl closeGetInfo:nil];
    NSUInteger fl4 = [darkInitCtrl synchronousFlushCount];
    BOOL idleFlushOk = (fl1 > fl0 && fl2 > fl1 && fl3 > fl2 && fl4 > fl3 && gridClean &&
                        listClean && inspVis && inspClean && ![darkInitCtrl isInspectorVisible]);
    printf("FILER_SELFTEST_IDLE_CLICK_FLUSH=%s fl=%lu->%lu->%lu->%lu->%lu clean=%d/%d/%d\n",
           idleFlushOk ? "PASS" : "FAIL", (unsigned long)fl0, (unsigned long)fl1,
           (unsigned long)fl2, (unsigned long)fl3, (unsigned long)fl4, gridClean ? 1 : 0,
           listClean ? 1 : 0, inspClean ? 1 : 0);
    if (!idleFlushOk)
        fails++;

    /* 5l. P1-LIVE-37: viewModeControl & sibling toolbar controls accept first mouse */
    BOOL vmFirstMouse = [darkInitCtrl viewModeControlAcceptsFirstMouse];
    BOOL allFirstMouse = [darkInitCtrl toolbarControlsAcceptFirstMouse];
    BOOL acceptFirstMouseOk = (vmFirstMouse && allFirstMouse);
    printf("FILER_SELFTEST_ACCEPT_FIRST_MOUSE=%s viewMode=%d allToolbar=%d\n",
           acceptFirstMouseOk ? "PASS" : "FAIL", vmFirstMouse ? 1 : 0, allFirstMouse ? 1 : 0);
    if (!acceptFirstMouseOk)
        fails++;

    /* 5m. P1-LIVE-42: Unfocused live Light <-> Dark toggle repaints non-blank without focus */
    [darkInitCtrl
        windowDidResignKey:[NSNotification notificationWithName:NSWindowDidResignKeyNotification
                                                         object:darkInitCtrl.window]];
    [darkInitCtrl
        windowDidResignMain:[NSNotification notificationWithName:NSWindowDidResignMainNotification
                                                          object:darkInitCtrl.window]];
    NSUInteger ufl0 = [darkInitCtrl synchronousFlushCount];
    [darkInitCtrl applyThemeWithDarkMode:NO];
    NSUInteger ufl1 = [darkInitCtrl synchronousFlushCount];
    NSString *unfocusedLightApp = [[darkInitCtrl.window appearance] name] ?: @"";
    NSInteger unfocusedLightRows = darkInitCtrl.tableRowCount;
    BOOL unfocusedLightHdr = [darkInitCtrl hasVisibleTableHeader];
    BOOL unfocusedLightClean = ![darkInitCtrl.window viewsNeedDisplay];
    [darkInitCtrl applyThemeWithDarkMode:YES];
    NSUInteger ufl2 = [darkInitCtrl synchronousFlushCount];
    NSString *unfocusedDarkApp = [[darkInitCtrl.window appearance] name] ?: @"";
    NSInteger unfocusedDarkRows = darkInitCtrl.tableRowCount;
    BOOL unfocusedDarkHdr = [darkInitCtrl hasVisibleTableHeader];
    BOOL unfocusedDarkClean = ![darkInitCtrl.window viewsNeedDisplay];
    BOOL unfocusedThemeOk =
        (ufl1 > ufl0 && ufl2 > ufl1 && [unfocusedLightApp isEqualToString:NSAppearanceNameAqua] &&
         [unfocusedDarkApp isEqualToString:NSAppearanceNameDarkAqua] && unfocusedLightRows == 3 &&
         unfocusedDarkRows == 3 && unfocusedLightHdr && unfocusedDarkHdr && unfocusedLightClean &&
         unfocusedDarkClean);
    printf("FILER_SELFTEST_UNFOCUSED_THEME_REPAINT=%s fl=%lu->%lu->%lu rows=%ld/%ld hdr=%d/%d "
           "clean=%d/%d\n",
           unfocusedThemeOk ? "PASS" : "FAIL", (unsigned long)ufl0, (unsigned long)ufl1,
           (unsigned long)ufl2, (long)unfocusedLightRows, (long)unfocusedDarkRows,
           unfocusedLightHdr ? 1 : 0, unfocusedDarkHdr ? 1 : 0, unfocusedLightClean ? 1 : 0,
           unfocusedDarkClean ? 1 : 0);
    if (!unfocusedThemeOk)
        fails++;

    /* 5n. P1-LIVE-48: Post-drag (+250,+80) sidebar clicks update highlight, header, breadcrumb & list */
    NSString *homeDir = [[FLFileModel homeDirectory] stringByStandardizingPath];
    NSString *downloadsPath = [homeDir stringByAppendingPathComponent:@"Downloads"];
    NSString *documentsPath = [homeDir stringByAppendingPathComponent:@"Documents"];
    NSString *missingNonStdPath =
        [sandbox stringByAppendingPathComponent:@"nonexistent-sidebar-dir"];
    [darkInitCtrl navigateToPath:@"/Applications" pushHistory:YES];
    NSRect preDragF = darkInitCtrl.window.frame;
    NSRect postDragF = preDragF;
    postDragF.origin.x += 250.0;
    postDragF.origin.y += 80.0;
    [darkInitCtrl.window setFrame:postDragF display:NO];
    [darkInitCtrl windowDidMove:[NSNotification notificationWithName:NSWindowDidMoveNotification
                                                              object:darkInitCtrl.window]];
    NSUInteger pdFl0 = [darkInitCtrl synchronousFlushCount];
    BOOL dlRowMatched = [darkInitCtrl simulateSidebarHitTestClickForPath:downloadsPath
                                                              atPitchGap:YES];
    NSUInteger pdFl1 = [darkInitCtrl synchronousFlushCount];
    BOOL dlNavOk =
        (dlRowMatched &&
         [[darkInitCtrl.currentPath stringByStandardizingPath] isEqualToString:downloadsPath] &&
         [[darkInitCtrl.sidebarSelectedPath stringByStandardizingPath]
             isEqualToString:downloadsPath] &&
         [darkInitCtrl.toolbarFolderTitle isEqualToString:@"Downloads"] &&
         [[darkInitCtrl.pathBarCurrentPath stringByStandardizingPath]
             isEqualToString:downloadsPath] &&
         pdFl1 > pdFl0 && ![darkInitCtrl.window viewsNeedDisplay]);
    BOOL docRowMatched = [darkInitCtrl simulateSidebarClickForPath:documentsPath];
    NSUInteger pdFl2 = [darkInitCtrl synchronousFlushCount];
    BOOL docNavOk =
        (docRowMatched &&
         [[darkInitCtrl.currentPath stringByStandardizingPath] isEqualToString:documentsPath] &&
         [[darkInitCtrl.sidebarSelectedPath stringByStandardizingPath]
             isEqualToString:documentsPath] &&
         [darkInitCtrl.toolbarFolderTitle isEqualToString:@"Documents"] &&
         [[darkInitCtrl.pathBarCurrentPath stringByStandardizingPath]
             isEqualToString:documentsPath] &&
         pdFl2 > pdFl1 && ![darkInitCtrl.window viewsNeedDisplay]);
    /* Clicking an arbitrary non-existent path must never desync sidebar highlight from currentPath */
    [darkInitCtrl simulateSidebarClickForPath:missingNonStdPath];
    BOOL rejectSyncOk =
        ([[darkInitCtrl.currentPath stringByStandardizingPath] isEqualToString:documentsPath] &&
         [[darkInitCtrl.sidebarSelectedPath stringByStandardizingPath]
             isEqualToString:documentsPath] &&
         [darkInitCtrl.toolbarFolderTitle isEqualToString:@"Documents"]);
    BOOL postDragSidebarOk = (dlNavOk && docNavOk && rejectSyncOk);
    printf("FILER_SELFTEST_POST_DRAG_SIDEBAR_NAV=%s dl=%d doc=%d rejectSync=%d fl=%lu->%lu->%lu\n",
           postDragSidebarOk ? "PASS" : "FAIL", dlNavOk ? 1 : 0, docNavOk ? 1 : 0,
           rejectSyncOk ? 1 : 0, (unsigned long)pdFl0, (unsigned long)pdFl1, (unsigned long)pdFl2);
    if (!postDragSidebarOk)
        fails++;

    /* 5o. P1-LIVE-59: 6-cycle zoomed Light <-> Dark + focus/resign + sidebar/view/inspector soak */
    [self.controllers addObject:darkInitCtrl];
    [darkInitCtrl navigateToPath:sandbox pushHistory:YES];
    NSRect soakZoomF = [darkInitCtrl clampedStandardFrame];
    [darkInitCtrl.window setFrame:soakZoomF display:NO];
    [darkInitCtrl windowDidResize:[NSNotification notificationWithName:NSWindowDidResizeNotification
                                                                object:darkInitCtrl.window]];
    NSRect soakWA = [darkInitCtrl currentWorkArea];
    NSUInteger soakFlStart = [darkInitCtrl synchronousFlushCount];
    BOOL soakOk = YES;
    const int kSoakCycles = 6;
    NSInteger failCyc = -1;
    NSString *failApp = @"";
    NSInteger failRows = -1;
    BOOL failHdr = NO;
    BOOL failClean = NO;
    BOOL failFrame = NO;
    for (int cyc = 0; cyc < kSoakCycles * 2; cyc++) {
        BOOL wantDark = ((cyc % 2) == 0);
        CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), wantDark ? CFSTR("Dark") : NULL,
                              kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                              kCFPreferencesAnyHost);
        CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                                 kCFPreferencesAnyHost);
        NSNotification *themeNote =
            ((cyc % 3) == 0)
                ? nil
                : [NSNotification
                      notificationWithName:FLAppleInterfaceThemeChangedNotification
                                    object:nil
                                  userInfo:@{
                                      @"AppleInterfaceStyle" : wantDark ? @"Dark" : @"Light"
                                  }];
        [self _onDistributedThemeChanged:themeNote];
        [darkInitCtrl
            windowDidResignKey:[NSNotification notificationWithName:NSWindowDidResignKeyNotification
                                                             object:darkInitCtrl.window]];
        [darkInitCtrl windowDidResignMain:[NSNotification
                                              notificationWithName:NSWindowDidResignMainNotification
                                                            object:darkInitCtrl.window]];
        [darkInitCtrl
            windowDidBecomeKey:[NSNotification notificationWithName:NSWindowDidBecomeKeyNotification
                                                             object:darkInitCtrl.window]];
        [darkInitCtrl windowDidBecomeMain:[NSNotification
                                              notificationWithName:NSWindowDidBecomeMainNotification
                                                            object:darkInitCtrl.window]];
        if ((cyc % 2) == 0) {
            [darkInitCtrl setViewMode:FLViewModeGrid];
            [darkInitCtrl setViewMode:FLViewModeList];
        }
        if ((cyc % 3) == 0) {
            [darkInitCtrl showGetInfo:nil];
            [darkInitCtrl closeGetInfo:nil];
        }
        [darkInitCtrl simulateSidebarClickForPath:((cyc % 2) == 0 ? downloadsPath : documentsPath)];
        [darkInitCtrl navigateToPath:sandbox pushHistory:NO];
        NSString *wantApp = wantDark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua;
        NSString *gotApp = [[darkInitCtrl.window appearance] name] ?: @"";
        NSRect curF = darkInitCtrl.window.frame;
        BOOL hasScreen = (darkInitCtrl.window.screen != nil);
        BOOL frameOk = (curF.size.width >= 760.0 && curF.size.height >= 480.0 &&
                        (!hasScreen || (curF.origin.y >= NSMinY(soakWA) - 0.5 &&
                                        NSMaxY(curF) <= NSMaxY(soakWA) + 0.5)));
        BOOL hdrOk = [darkInitCtrl hasVisibleTableHeader];
        BOOL cleanOk = ![darkInitCtrl.window viewsNeedDisplay];
        if (![gotApp isEqualToString:wantApp] || darkInitCtrl.tableRowCount != 3 || !hdrOk ||
            !cleanOk || !frameOk) {
            soakOk = NO;
            failCyc = cyc;
            failApp = gotApp;
            failRows = darkInitCtrl.tableRowCount;
            failHdr = hdrOk;
            failClean = cleanOk;
            failFrame = frameOk;
            break;
        }
    }
    NSUInteger soakFlEnd = [darkInitCtrl synchronousFlushCount];
    soakOk = soakOk && (soakFlEnd >= soakFlStart + (NSUInteger)(kSoakCycles * 2));
    printf("FILER_SELFTEST_THEME_FOCUS_SOAK=%s cycles=%d transitions=%d fl=%lu->%lu "
           "(failCyc=%ld app=%s rows=%ld hdr=%d clean=%d frame=%d)\n",
           soakOk ? "PASS" : "FAIL", kSoakCycles, kSoakCycles * 2, (unsigned long)soakFlStart,
           (unsigned long)soakFlEnd, (long)failCyc, [failApp UTF8String], (long)failRows,
           failHdr ? 1 : 0, failClean ? 1 : 0, failFrame ? 1 : 0);
    if (!soakOk)
        fails++;
    [self.controllers removeObjectIdenticalTo:darkInitCtrl];

    [darkInitCtrl.window close];
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), savedStyle, kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    if (savedStyle)
        CFRelease(savedStyle);
    FLApplyAppearance(FLIsDarkMode(), nil);

    /* 6. Move to ~/.Trash and verify on disk */
    NSString *trashedPath = nil;
    BOOL trashOk = [FLFileOps moveItemToTrash:renPath trashedPath:&trashedPath error:&err];
    BOOL trashVerified = trashOk && trashedPath && [fm fileExistsAtPath:trashedPath] &&
                         ![fm fileExistsAtPath:renPath];
    printf("FILER_SELFTEST_TRASH=%s trashed=%s\n", trashVerified ? "PASS" : "FAIL",
           [trashedPath UTF8String] ?: "");
    if (!trashVerified)
        fails++;

    /* Clean up sandbox + trashed test artifact */
    if (trashedPath)
        [fm removeItemAtPath:trashedPath error:nil];
    [fm removeItemAtPath:sandbox error:nil];

    printf("FILER_SELFTEST_RESULT=%s FAILS=%d\n", (fails == 0) ? "PASS" : "FAIL", fails);
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}

- (void)applicationWillFinishLaunching:(NSNotification *)notification {
    (void)notification;
    if (self.selfTestMode) {
        return;
    }
    FLApplyAppearance(FLIsDarkMode(), nil);
    [self _buildMainMenu];
}

- (BOOL)applicationShouldOpenUntitledFile:(NSApplication *)sender {
    (void)sender;
    return !self.selfTestMode && self.initialPath == nil;
}

- (BOOL)applicationOpenUntitledFile:(NSApplication *)sender {
    (void)sender;
    if (self.selfTestMode) {
        return NO;
    }
    FLBrowserController *ctrl = [self _createAndTrackControllerWithPath:nil];
    if (self.initialViewMode != FLViewModeList) {
        [ctrl setViewMode:self.initialViewMode];
    }
    [ctrl showWindow];
    return YES;
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    if (self.selfTestMode) {
        int rc = [self runSelfTest];
        exit(rc);
    }

    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(_onDistributedThemeChanged:)
               name:FLAppleInterfaceThemeChangedNotification
             object:nil];
    [[NSDistributedNotificationCenter defaultCenter] addObserver:self
                                                        selector:@selector(_onDistributedControl:)
                                                            name:FLControlNotification
                                                          object:nil];
    __weak typeof(self) weakSelf = self;
    notify_register_dispatch("org.edenos.harmony.themeChanged", &_harmonyNotifyToken,
                             dispatch_get_main_queue(), ^(int token) {
                                 (void)token;
                                 [weakSelf _onDistributedThemeChanged:nil];
                             });

    if (self.initialPath != nil && self.controllers.count == 0) {
        FLBrowserController *ctrl = [self _createAndTrackControllerWithPath:self.initialPath];
        if (self.initialViewMode != FLViewModeList) {
            [ctrl setViewMode:self.initialViewMode];
        }
        [ctrl showWindow];
    }
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return NO;
}

- (BOOL)applicationShouldHandleReopen:(NSApplication *)sender hasVisibleWindows:(BOOL)flag {
    (void)sender;
    if (!flag || self.controllers.count == 0) {
        [self menuNewWindow:nil];
    }
    return YES;
}

- (void)applicationWillTerminate:(NSNotification *)notification {
    (void)notification;
    if (_harmonyNotifyToken >= 0) {
        notify_cancel(_harmonyNotifyToken);
        _harmonyNotifyToken = -1;
    }
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
}

@end

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        FilerAppDelegate *delegate = [[FilerAppDelegate alloc] init];
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--self-test") == 0) {
                delegate.selfTestMode = YES;
            } else if (strcmp(argv[i], "--path") == 0 && i + 1 < argc) {
                delegate.initialPath = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(argv[i], "--view") == 0 && i + 1 < argc) {
                const char *v = argv[++i];
                if (strcasecmp(v, "grid") == 0)
                    delegate.initialViewMode = FLViewModeGrid;
                else
                    delegate.initialViewMode = FLViewModeList;
            }
        }
        [app setDelegate:delegate];
        if (delegate.selfTestMode) {
            [app setActivationPolicy:NSApplicationActivationPolicyProhibited];
            return [delegate runSelfTest];
        }
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app run];
    }
    return 0;
}
