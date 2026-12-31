/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "SIAppDelegate.h"
#import "SIHardwareModel.h"
#import "SILayoutMetrics.h"
#import "SIMainWindowController.h"

#include <stdio.h>

@interface SIAppDelegate () {
    SIHardwareModel *_model;
    SIMainWindowController *_mainController;
}
@end

@implementation SIAppDelegate

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;

    [self buildMenuBar];

    _model = [[SIHardwareModel alloc] init];
    _mainController = [[SIMainWindowController alloc] initWithModel:_model];
    [_mainController showWindow:self];
    [[_mainController window] makeKeyAndOrderFront:self];

    [self registerThemeObservers];
    [NSApp activateIgnoringOtherApps:YES];
}

- (void)applicationWillTerminate:(NSNotification *)notification {
    (void)notification;
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
    [[NSNotificationCenter defaultCenter] removeObserver:self];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return YES;
}

- (void)registerThemeObservers {
    NSDistributedNotificationCenter *dnc = [NSDistributedNotificationCenter defaultCenter];
    [dnc addObserver:self
            selector:@selector(themeDidChange:)
                name:@"AppleInterfaceThemeChangedNotification"
              object:nil];
    [dnc addObserver:self
            selector:@selector(themeDidChange:)
                name:@"org.edenos.harmony.themeChanged"
              object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(themeDidChange:)
                                                 name:NSSystemColorsDidChangeNotification
                                               object:nil];
}

- (void)themeDidChange:(NSNotification *)notification {
    (void)notification;
    [_mainController refreshAppearance];
}

#pragma mark - Menu Bar

- (NSMenuItem *)addItemToMenu:(NSMenu *)menu
                        title:(NSString *)title
                       action:(SEL)action
                keyEquivalent:(NSString *)keyEquiv
                    modifiers:(NSEventModifierFlags)modifiers
                       target:(id)target {
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:title
                                                  action:action
                                           keyEquivalent:keyEquiv ?: @""];
    if (modifiers != 0) {
        [item setKeyEquivalentModifierMask:modifiers];
    }
    [item setTarget:target];
    [menu addItem:item];
    return item;
}

- (void)buildMenuBar {
    NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@""];
    [NSApp setMainMenu:mainMenu];

    /* Application menu */
    NSMenuItem *appMenuItem = [[NSMenuItem alloc] initWithTitle:@"System Information"
                                                         action:NULL
                                                  keyEquivalent:@""];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"System Information"];
    [self addItemToMenu:appMenu
                  title:@"About System Information"
                 action:@selector(showAbout:)
          keyEquivalent:@""
              modifiers:0
                 target:self];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [self addItemToMenu:appMenu
                  title:@"Hide System Information"
                 action:@selector(hide:)
          keyEquivalent:@"h"
              modifiers:NSEventModifierFlagCommand
                 target:NSApp];
    [self addItemToMenu:appMenu
                  title:@"Hide Others"
                 action:@selector(hideOtherApplications:)
          keyEquivalent:@"h"
              modifiers:NSEventModifierFlagCommand | NSEventModifierFlagOption
                 target:NSApp];
    [self addItemToMenu:appMenu
                  title:@"Show All"
                 action:@selector(unhideAllApplications:)
          keyEquivalent:@""
              modifiers:0
                 target:NSApp];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [self addItemToMenu:appMenu
                  title:@"Quit System Information"
                 action:@selector(terminate:)
          keyEquivalent:@"q"
              modifiers:NSEventModifierFlagCommand
                 target:NSApp];
    [appMenuItem setSubmenu:appMenu];
    [mainMenu addItem:appMenuItem];

    /* File menu */
    NSMenuItem *fileMenuItem = [[NSMenuItem alloc] initWithTitle:@"File"
                                                          action:NULL
                                                   keyEquivalent:@""];
    NSMenu *fileMenu = [[NSMenu alloc] initWithTitle:@"File"];
    [self addItemToMenu:fileMenu
                  title:@"Refresh Information"
                 action:@selector(refreshInfoAction:)
          keyEquivalent:@"r"
              modifiers:NSEventModifierFlagCommand
                 target:self];
    [fileMenu addItem:[NSMenuItem separatorItem]];
    [self addItemToMenu:fileMenu
                  title:@"Save As Text..."
                 action:@selector(saveReportAsText:)
          keyEquivalent:@"s"
              modifiers:NSEventModifierFlagCommand
                 target:self];
    [fileMenu addItem:[NSMenuItem separatorItem]];
    [self addItemToMenu:fileMenu
                  title:@"Close"
                 action:@selector(performClose:)
          keyEquivalent:@"w"
              modifiers:NSEventModifierFlagCommand
                 target:nil];
    [fileMenuItem setSubmenu:fileMenu];
    [mainMenu addItem:fileMenuItem];

    /* Edit menu */
    NSMenuItem *editMenuItem = [[NSMenuItem alloc] initWithTitle:@"Edit"
                                                          action:NULL
                                                   keyEquivalent:@""];
    NSMenu *editMenu = [[NSMenu alloc] initWithTitle:@"Edit"];
    [self addItemToMenu:editMenu
                  title:@"Copy"
                 action:@selector(copy:)
          keyEquivalent:@"c"
              modifiers:NSEventModifierFlagCommand
                 target:nil];
    [self addItemToMenu:editMenu
                  title:@"Select All"
                 action:@selector(selectAll:)
          keyEquivalent:@"a"
              modifiers:NSEventModifierFlagCommand
                 target:nil];
    [editMenuItem setSubmenu:editMenu];
    [mainMenu addItem:editMenuItem];

    /* View menu */
    NSMenuItem *viewMenuItem = [[NSMenuItem alloc] initWithTitle:@"View"
                                                          action:NULL
                                                   keyEquivalent:@""];
    NSMenu *viewMenu = [[NSMenu alloc] initWithTitle:@"View"];
    [self addItemToMenu:viewMenu
                  title:@"Make Text Bigger"
                 action:@selector(zoomIn:)
          keyEquivalent:@"+"
              modifiers:NSEventModifierFlagCommand
                 target:nil];
    [self addItemToMenu:viewMenu
                  title:@"Make Text Smaller"
                 action:@selector(zoomOut:)
          keyEquivalent:@"-"
              modifiers:NSEventModifierFlagCommand
                 target:nil];
    [self addItemToMenu:viewMenu
                  title:@"Make Text Normal Size"
                 action:@selector(resetZoom:)
          keyEquivalent:@"0"
              modifiers:NSEventModifierFlagCommand
                 target:nil];
    [viewMenuItem setSubmenu:viewMenu];
    [mainMenu addItem:viewMenuItem];

    /* Window menu */
    NSMenuItem *winMenuItem = [[NSMenuItem alloc] initWithTitle:@"Window"
                                                         action:NULL
                                                  keyEquivalent:@""];
    NSMenu *winMenu = [[NSMenu alloc] initWithTitle:@"Window"];
    [self addItemToMenu:winMenu
                  title:@"Minimize"
                 action:@selector(performMiniaturize:)
          keyEquivalent:@"m"
              modifiers:NSEventModifierFlagCommand
                 target:nil];
    [self addItemToMenu:winMenu
                  title:@"Zoom"
                 action:@selector(performZoom:)
          keyEquivalent:@""
              modifiers:0
                 target:nil];
    [winMenu addItem:[NSMenuItem separatorItem]];
    [self addItemToMenu:winMenu
                  title:@"Bring All to Front"
                 action:@selector(arrangeInFront:)
          keyEquivalent:@""
              modifiers:0
                 target:NSApp];
    [winMenuItem setSubmenu:winMenu];
    [NSApp setWindowsMenu:winMenu];
    [mainMenu addItem:winMenuItem];

    /* Help menu */
    NSMenuItem *helpMenuItem = [[NSMenuItem alloc] initWithTitle:@"Help"
                                                          action:NULL
                                                   keyEquivalent:@""];
    NSMenu *helpMenu = [[NSMenu alloc] initWithTitle:@"Help"];
    [NSApp setHelpMenu:helpMenu];
    [helpMenuItem setSubmenu:helpMenu];
    [mainMenu addItem:helpMenuItem];
}

#pragma mark - Actions

- (void)refreshInfoAction:(id)sender {
    (void)sender;
    [_mainController refreshInformation];
}

- (BOOL)writeFullReportToURL:(NSURL *)url error:(NSError **)outError {
    if (!url) {
        if (outError) {
            *outError = [NSError
                errorWithDomain:NSCocoaErrorDomain
                           code:NSFileWriteInvalidFileNameError
                       userInfo:@{
                           NSLocalizedDescriptionKey : @"No destination file URL was specified."
                       }];
        }
        return NO;
    }
    NSString *fullReport = [_model fullReportPlainText];
    return [fullReport writeToURL:url atomically:YES encoding:NSUTF8StringEncoding error:outError];
}

- (void)saveReportAsText:(id)sender {
    (void)sender;
    NSSavePanel *panel = [NSSavePanel savePanel];
    NSString *comp = _model.hardwareOverview.computerName ?: @"SystemReport";
    [panel setNameFieldStringValue:[NSString stringWithFormat:@"%@.txt", comp]];
    NSWindow *win = [_mainController window];
    if (win != nil) {
        [panel beginSheetModalForWindow:win
                      completionHandler:^(NSModalResponse result) {
                          if (result == NSModalResponseOK && panel.URL != nil) {
                              NSError *writeErr = nil;
                              if (![self writeFullReportToURL:panel.URL error:&writeErr]) {
                                  NSAlert *errAlert = [NSAlert alertWithError:writeErr];
                                  [errAlert beginSheetModalForWindow:win completionHandler:nil];
                              }
                          }
                      }];
    }
}

- (void)showAbout:(id)sender {
    (void)sender;
    NSAlert *alert = [[NSAlert alloc] init];
    [alert setMessageText:@"System Information"];
    [alert setInformativeText:@"Version 1.0\nReal hardware, network, and software report."];
    [alert addButtonWithTitle:@"OK"];
    [alert runModal];
}

#pragma mark - Self-Test

+ (int)runHeadlessSelfTest {
    int fails = 0;
    SIHardwareModel *model = [[SIHardwareModel alloc] init];
    NSArray<SISidebarNode *> *groups = model.rootGroups;
    BOOL groupsOk = (groups.count == 3 && [groups[0].title isEqualToString:@"Hardware"] &&
                     [groups[1].title isEqualToString:@"Network"] &&
                     [groups[2].title isEqualToString:@"Software"]);
    if (!groupsOk) {
        fails++;
    }
    printf("CHECK SYSINFO_GROUPS_OK: %d\n", groupsOk ? 1 : 0);

    BOOL hwCountOk = (groups.count >= 1 && groups[0].children.count == 25 &&
                      [groups[0].children.firstObject.title isEqualToString:@"ATA"] &&
                      [groups[0].children.lastObject.title isEqualToString:@"USB"]);
    if (!hwCountOk) {
        fails++;
    }
    printf("CHECK SYSINFO_HW_SIDEBAR_ORDER_OK: %d\n", hwCountOk ? 1 : 0);

    SIHardwareOverview *ov = model.hardwareOverview;
    BOOL realHwOk = (ov.modelName.length > 0 && ov.modelIdentifier.length > 0 &&
                     ov.totalNumberOfCores.length > 0 && ov.memoryText.length > 0);
    if (!realHwOk) {
        fails++;
    }
    printf("CHECK SYSINFO_REAL_HARDWARE_OK: %d\n", realHwOk ? 1 : 0);
    NSMutableArray<NSString *> *overviewParts = [NSMutableArray array];
    for (SIFieldPair *pair in [ov orderedFieldPairs]) {
        [overviewParts addObject:[NSString stringWithFormat:@"%@ %@", pair.label, pair.value]];
    }
    NSString *overviewText = [overviewParts componentsJoinedByString:@"\n"];
    [NSApplication sharedApplication];
    SIMainWindowController *windowController = [[SIMainWindowController alloc] initWithModel:model];
    NSString *windowTitle = [[windowController window] title] ?: @"";
    BOOL noRavynOS =
        [overviewText rangeOfString:@"ravynOS" options:NSCaseInsensitiveSearch].location ==
            NSNotFound &&
        [windowTitle rangeOfString:@"ravynOS" options:NSCaseInsensitiveSearch].location ==
            NSNotFound;
    if (!noRavynOS) {
        fails++;
    }
    printf("CHECK SYSINFO_MODEL_ID: %s\n", ov.modelIdentifier.UTF8String);
    printf("CHECK SYSINFO_MODEL_NAME: %s\n", ov.modelName.UTF8String);
    printf("CHECK SYSINFO_TITLE: %s\n", windowTitle.UTF8String);
    printf("CHECK SYSINFO_NO_RAVYNOS_OK: %d\n", noRavynOS ? 1 : 0);
    printf("CHECK SYSINFO_CORES: %s\n", ov.totalNumberOfCores.UTF8String);
    printf("CHECK SYSINFO_MEMORY: %s\n", ov.memoryText.UTF8String);
    printf("CHECK SYSINFO_PROCESSORS: %ld\n", (long)ov.numberOfProcessors);
    printf("CHECK SYSINFO_L2_CACHE: %s\n", (ov.l2CacheText ?: @"").UTF8String);
    printf("CHECK SYSINFO_FIRMWARE: %s\n", (ov.firmwareVersion ?: @"").UTF8String);
    printf("CHECK SYSINFO_COMPUTER_NAME: %s\n", ov.computerName.UTF8String);

    BOOL allSectionsOk = YES;
    for (SISidebarNode *g in groups) {
        if ([model detailSectionsForNode:g].count == 0) {
            allSectionsOk = NO;
        }
        for (SISidebarNode *c in g.children) {
            NSArray<SIDetailSection *> *secs = [model detailSectionsForNode:c];
            if (secs.count == 0 ||
                (secs[0].fields.count == 0 && secs[0].emptyMessage.length == 0)) {
                allSectionsOk = NO;
            }
        }
    }
    if (!allSectionsOk) {
        fails++;
    }
    printf("CHECK SYSINFO_ALL_SECTIONS_OK: %d\n", allSectionsOk ? 1 : 0);
    printf("SYSINFO_SELF_TEST_RESULT=%s FAILS=%d\n", fails == 0 ? "PASS" : "FAIL", fails);
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}

@end
