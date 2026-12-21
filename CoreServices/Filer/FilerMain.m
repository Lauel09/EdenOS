// SPDX-License-Identifier: MPL-2.0
// FilerMain.m -- EdenOS native Harmony file manager (Atlas.app).

#import <Cocoa/Cocoa.h>
#import "FLBrowserController.h"
#import "FLFileModel.h"
#import "FLFileOps.h"
#import "FLSidebarView.h"
#include <stdio.h>
#include <string.h>

static NSString *const FLControlNotification = @"com.edenos.Filer.Control";

@interface FilerAppDelegate : NSObject <NSApplicationDelegate>
@property (nonatomic, strong) NSMutableArray<FLBrowserController *> *controllers;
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
    }
    return self;
}

- (nullable FLBrowserController *)activeController {
    NSWindow *keyWin = [NSApp keyWindow];
    for (FLBrowserController *c in self.controllers) {
        if (c.window == keyWin) return c;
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
    [fileMenu addItemWithTitle:@"New Atlas Window" action:@selector(menuNewWindow:) keyEquivalent:@"n"];
    NSMenuItem *newFolderItem = [fileMenu addItemWithTitle:@"New Folder" action:@selector(menuNewFolder:) keyEquivalent:@"N"];
    [newFolderItem setKeyEquivalentModifierMask:(NSEventModifierFlagCommand | NSEventModifierFlagShift)];
    [fileMenu addItem:[NSMenuItem separatorItem]];
    [fileMenu addItemWithTitle:@"Open" action:@selector(menuOpen:) keyEquivalent:@"o"];
    [fileMenu addItemWithTitle:@"Get Info" action:@selector(menuGetInfo:) keyEquivalent:@"i"];
    [fileMenu addItemWithTitle:@"Rename..." action:@selector(menuRename:) keyEquivalent:@""];
    [fileMenu addItemWithTitle:@"Duplicate" action:@selector(menuDuplicate:) keyEquivalent:@"d"];
    [fileMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *trashItem = [fileMenu addItemWithTitle:@"Move to Trash" action:@selector(menuMoveToTrash:) keyEquivalent:@"\b"];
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
    [goMenu addItemWithTitle:@"Enclosing Folder" action:@selector(menuGoEnclosing:) keyEquivalent:upKey];
    [goMenu addItem:[NSMenuItem separatorItem]];
    [goMenu addItemWithTitle:@"Applications" action:@selector(menuGoApplications:) keyEquivalent:@""];
    [goMenu addItemWithTitle:@"Desktop" action:@selector(menuGoDesktop:) keyEquivalent:@""];
    [goMenu addItemWithTitle:@"Documents" action:@selector(menuGoDocuments:) keyEquivalent:@""];
    [goMenu addItemWithTitle:@"Downloads" action:@selector(menuGoDownloads:) keyEquivalent:@""];
    [goMenu addItemWithTitle:@"Home" action:@selector(menuGoHome:) keyEquivalent:@""];
    [goMenu addItemWithTitle:@"EdenOS" action:@selector(menuGoRoot:) keyEquivalent:@""];
    [goItem setSubmenu:goMenu];
    [mainMenu addItem:goItem];

    /* Window menu */
    NSMenuItem *winItem = [[NSMenuItem alloc] initWithTitle:@"Window" action:NULL keyEquivalent:@""];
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
    FLBrowserController *c = [self _createAndTrackControllerWithPath:[self activeController].currentPath ?: @"/Applications"];
    [c showWindow];
}

- (void)menuNewFolder:(id)sender      { [[self activeController] newFolder:sender]; }
- (void)menuOpen:(id)sender           { [[self activeController] openSelectedItem:sender]; }
- (void)menuGetInfo:(id)sender        { [[self activeController] showGetInfo:sender]; }
- (void)menuRename:(id)sender         { [[self activeController] renameSelectedItem:sender]; }
- (void)menuDuplicate:(id)sender      { [[self activeController] duplicateSelectedItem:sender]; }
- (void)menuCut:(id)sender            { [[self activeController] cutSelectedItem:sender]; }
- (void)menuCopy:(id)sender           { [[self activeController] copySelectedItem:sender]; }
- (void)menuPaste:(id)sender          { [[self activeController] pasteItems:sender]; }
- (void)menuMoveToTrash:(id)sender    { [[self activeController] moveSelectedToTrash:sender]; }
- (void)menuEmptyTrash:(id)sender     { [[self activeController] emptyTrash:sender]; }
- (void)menuFocusSearch:(id)sender    { [[self activeController] focusSearchField:sender]; }
- (void)menuViewGrid:(id)sender       { (void)sender; [[self activeController] setViewMode:FLViewModeGrid]; }
- (void)menuViewList:(id)sender       { (void)sender; [[self activeController] setViewMode:FLViewModeList]; }
- (void)menuRefresh:(id)sender        { (void)sender; [[self activeController] reloadDirectory]; }
- (void)menuGoBack:(id)sender         { [[self activeController] goBack:sender]; }
- (void)menuGoForward:(id)sender      { [[self activeController] goForward:sender]; }
- (void)menuGoEnclosing:(id)sender    { [[self activeController] goEnclosingFolder:sender]; }
- (void)menuGoApplications:(id)sender { (void)sender; [[self activeController] navigateToPath:@"/Applications" pushHistory:YES]; }
- (void)menuGoDesktop:(id)sender      { (void)sender; [[self activeController] navigateToPath:[[FLFileModel homeDirectory] stringByAppendingPathComponent:@"Desktop"] pushHistory:YES]; }
- (void)menuGoDocuments:(id)sender    { (void)sender; [[self activeController] navigateToPath:[[FLFileModel homeDirectory] stringByAppendingPathComponent:@"Documents"] pushHistory:YES]; }
- (void)menuGoDownloads:(id)sender    { (void)sender; [[self activeController] navigateToPath:[[FLFileModel homeDirectory] stringByAppendingPathComponent:@"Downloads"] pushHistory:YES]; }
- (void)menuGoHome:(id)sender         { (void)sender; [[self activeController] navigateToPath:[FLFileModel homeDirectory] pushHistory:YES]; }
- (void)menuGoRoot:(id)sender         { (void)sender; [[self activeController] navigateToPath:@"/" pushHistory:YES]; }

/* ---- Distributed Notification Handlers (Live Theme & Gate Control) ---- */

- (void)_wakeMainRunLoop {
    NSEvent *ev = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                     location:NSZeroPoint
                                modifierFlags:0
                                    timestamp:0
                                 windowNumber:0
                                      context:nil
                                      subtype:0
                                        data1:0
                                        data2:0];
    if (ev) [NSApp postEvent:ev atStart:NO];
}

- (void)_onDistributedThemeChanged:(NSNotification *)note {
    (void)note;
    dispatch_block_t work = ^{
        BOOL dark = FLIsDarkMode();
        for (FLBrowserController *c in [self.controllers copy]) {
            [c applyThemeWithDarkMode:dark];
        }
    };
    if ([NSThread isMainThread]) {
        work();
    } else {
        dispatch_async(dispatch_get_main_queue(), work);
        [self _wakeMainRunLoop];
    }
}

- (void)_onDistributedControl:(NSNotification *)note {
    NSDictionary *info = [note.userInfo copy];
    dispatch_block_t work = ^{
        FLBrowserController *c = [self activeController];
        if (!c) return;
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

/* ---- Automated Self-Test for File Operations (used by HB-P8-filer-gate.sh) ---- */

- (int)runSelfTest {
    int fails = 0;
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *sandbox = [NSString stringWithFormat:@"/tmp/filer-selftest-%d", (int)getpid()];
    [fm removeItemAtPath:sandbox error:nil];
    [fm createDirectoryAtPath:sandbox withIntermediateDirectories:YES attributes:nil error:nil];

    /* 1. Create folder */
    NSString *createdDir = nil;
    NSError *err = nil;
    BOOL mkOk = [FLFileOps createNewFolderInDirectory:sandbox baseName:@"ProjectAlpha" createdPath:&createdDir error:&err];
    BOOL dirExists = NO;
    mkOk = mkOk && createdDir && [fm fileExistsAtPath:createdDir isDirectory:&dirExists] && dirExists;
    printf("FILER_SELFTEST_NEW_FOLDER=%s path=%s\n", mkOk ? "PASS" : "FAIL", [createdDir UTF8String] ?: "");
    if (!mkOk) fails++;

    /* 2. Write file, duplicate, rename */
    NSString *fileA = [sandbox stringByAppendingPathComponent:@"notes.txt"];
    [@"EdenOS Filer test payload\n" writeToFile:fileA atomically:YES encoding:NSUTF8StringEncoding error:nil];
    NSString *dupPath = nil;
    BOOL dupOk = [FLFileOps duplicateItemAtPath:fileA newPath:&dupPath error:&err];
    NSString *renPath = nil;
    BOOL renOk = dupOk && [FLFileOps renameItemAtPath:dupPath toNewName:@"renamed-notes.txt" newPath:&renPath error:&err];
    BOOL renExists = renOk && [fm fileExistsAtPath:renPath] && ![fm fileExistsAtPath:dupPath];
    printf("FILER_SELFTEST_COPY_RENAME=%s path=%s\n", renExists ? "PASS" : "FAIL", [renPath UTF8String] ?: "");
    if (!renExists) fails++;

    /* 3. Pasteboard copy + paste into subfolder */
    [FLFileOps copyPathsToPasteboard:@[fileA] cut:NO];
    NSArray<NSString *> *pasted = nil;
    BOOL pasteOk = [FLFileOps pasteItemsIntoDirectory:createdDir createdPaths:&pasted error:&err];
    BOOL pasteExists = pasteOk && pasted.count == 1 && [fm fileExistsAtPath:pasted[0]];
    printf("FILER_SELFTEST_PASTEBOARD=%s count=%lu\n", pasteExists ? "PASS" : "FAIL", (unsigned long)pasted.count);
    if (!pasteExists) fails++;

    /* 4. Directory enumeration + live search filter + sort */
    NSArray<FLFileItem *> *all = [FLFileModel contentsOfDirectoryAtPath:sandbox showHidden:NO error:&err];
    NSArray<FLFileItem *> *filtered = [FLFileModel filterItems:all withQuery:@"renamed"];
    BOOL filterOk = (all.count == 3 && filtered.count == 1 && [filtered[0].name isEqualToString:@"renamed-notes.txt"]);
    printf("FILER_SELFTEST_FILTER=%s all=%lu filtered=%lu\n",
           filterOk ? "PASS" : "FAIL", (unsigned long)all.count, (unsigned long)filtered.count);
    if (!filterOk) fails++;

    /* 5. Move to ~/.Trash and verify on disk */
    NSString *trashedPath = nil;
    BOOL trashOk = [FLFileOps moveItemToTrash:renPath trashedPath:&trashedPath error:&err];
    BOOL trashVerified = trashOk && trashedPath && [fm fileExistsAtPath:trashedPath] && ![fm fileExistsAtPath:renPath];
    printf("FILER_SELFTEST_TRASH=%s trashed=%s\n", trashVerified ? "PASS" : "FAIL", [trashedPath UTF8String] ?: "");
    if (!trashVerified) fails++;

    /* Clean up sandbox + trashed test artifact */
    if (trashedPath) [fm removeItemAtPath:trashedPath error:nil];
    [fm removeItemAtPath:sandbox error:nil];

    printf("FILER_SELFTEST_RESULT=%s FAILS=%d\n", (fails == 0) ? "PASS" : "FAIL", fails);
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    if (self.selfTestMode) {
        int rc = [self runSelfTest];
        exit(rc);
    }

    FLApplyAppearance(FLIsDarkMode(), nil);
    [self _buildMainMenu];

    [[NSDistributedNotificationCenter defaultCenter] addObserver:self
                                                        selector:@selector(_onDistributedThemeChanged:)
                                                            name:FLAppleInterfaceThemeChangedNotification
                                                          object:nil];
    [[NSDistributedNotificationCenter defaultCenter] addObserver:self
                                                        selector:@selector(_onDistributedControl:)
                                                            name:FLControlNotification
                                                          object:nil];

    FLBrowserController *ctrl = [self _createAndTrackControllerWithPath:self.initialPath];
    if (self.initialViewMode != FLViewModeList) {
        [ctrl setViewMode:self.initialViewMode];
    }
    [ctrl showWindow];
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
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
}

@end

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];

        FilerAppDelegate *delegate = [[FilerAppDelegate alloc] init];
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--self-test") == 0) {
                delegate.selfTestMode = YES;
            } else if (strcmp(argv[i], "--path") == 0 && i + 1 < argc) {
                delegate.initialPath = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(argv[i], "--view") == 0 && i + 1 < argc) {
                const char *v = argv[++i];
                if (strcasecmp(v, "grid") == 0) delegate.initialViewMode = FLViewModeGrid;
                else delegate.initialViewMode = FLViewModeList;
            }
        }
        [app setDelegate:delegate];
        [app run];
    }
    return 0;
}
