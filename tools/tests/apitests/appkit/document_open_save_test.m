/* SPDX-License-Identifier: MPL-2.0 */
/*
 * document_open_save_test.m -- Host-first macOS & EdenOS parity reference test
 * for APP-HEXFIEND-1 (NSMenuItem submenu target lifecycle, NSMenu Shift-aware
 * performKeyEquivalent:, NSView identifier, NSColor semantic colors, and
 * NSDocument/NSDocumentController save & reload).
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>

static int gFails = 0;

static void check_cond(const char *name, BOOL cond) {
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", name);
        gFails++;
    }
}

@interface TestMenuTarget : NSObject {
    int _saveCount;
    int _saveAsCount;
}
- (int)saveCount;
- (int)saveAsCount;
- (void)doSave:(id)sender;
- (void)doSaveAs:(id)sender;
@end

@implementation TestMenuTarget
- (int)saveCount {
    return _saveCount;
}
- (int)saveAsCount {
    return _saveAsCount;
}
- (void)doSave:(id)sender {
    (void)sender;
    _saveCount++;
}
- (void)doSaveAs:(id)sender {
    (void)sender;
    _saveAsCount++;
}
@end

@interface TestBinaryDoc : NSDocument {
    NSData *_payload;
}
- (NSData *)payload;
- (void)setPayload:(NSData *)data;
@end

@implementation TestBinaryDoc
+ (BOOL)autosavesInPlace {
    return YES;
}
- (void)dealloc {
    [_payload release];
    [super dealloc];
}
- (NSData *)payload {
    return _payload;
}
- (void)setPayload:(NSData *)data {
    NSData *copy = [data copy];
    [_payload release];
    _payload = copy;
}
- (BOOL)readFromData:(NSData *)data ofType:(NSString *)typeName error:(NSError **)outError {
    (void)typeName;
    (void)outError;
    [self setPayload:data];
    return YES;
}
- (NSData *)dataOfType:(NSString *)typeName error:(NSError **)outError {
    (void)typeName;
    (void)outError;
    return _payload ? _payload : [NSData data];
}
@end

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. NSMenuItem setSubmenu: target/action lifecycle (no dangling target) */
        NSMenu *root = [[NSMenu alloc] initWithTitle:@"Root"];
        NSMenuItem *subItem = [[NSMenuItem alloc] initWithTitle:@"Grouping"
                                                         action:NULL
                                                  keyEquivalent:@""];
        [root addItem:subItem];

        NSMenu *m1 = [[NSMenu alloc] initWithTitle:@"M1"];
        [subItem setSubmenu:m1];
        check_cond("submenu_set_action", [subItem action] == @selector(submenuAction:));
        check_cond("submenu_set_target", [subItem target] == m1);
        check_cond("submenu_set_supermenu", [m1 supermenu] == root);

        NSMenu *m2 = [[NSMenu alloc] initWithTitle:@"M2"];
        [subItem setSubmenu:m2];
        [m1 release];
        m1 = nil;
        check_cond("submenu_replace_target_m2", [subItem target] == m2);
        check_cond("submenu_replace_supermenu", [m2 supermenu] == root);

        /* Menu update after m1 is freed must not touch freed m1 */
        [root update];
        check_cond("submenu_update_after_replace", [subItem target] == m2);

        NSMenuItem *copied = [subItem copy];
        check_cond("submenu_copy_distinct",
                   [copied submenu] != nil && [copied submenu] != m2 && [copied target] != nil);
        [copied release];

        [subItem setSubmenu:nil];
        check_cond("submenu_clear_target", [subItem target] == nil);
        check_cond("submenu_clear_action", [subItem action] == NULL);
        check_cond("submenu_clear_supermenu", [m2 supermenu] == nil);
        [m2 release];
        [subItem release];
        [root release];

        /* 2. NSMenu performKeyEquivalent: Shift vs non-Shift matching */
        NSMenu *fileMenu = [[NSMenu alloc] initWithTitle:@"File"];
        TestMenuTarget *tgt = [[TestMenuTarget alloc] init];

        NSMenuItem *saveAs = [[NSMenuItem alloc] initWithTitle:@"Save As"
                                                        action:@selector(doSaveAs:)
                                                 keyEquivalent:@"S"];
        [saveAs setTarget:tgt];
        [saveAs setKeyEquivalentModifierMask:(NSCommandKeyMask | NSShiftKeyMask)];
        [fileMenu addItem:saveAs];

        NSMenuItem *save = [[NSMenuItem alloc] initWithTitle:@"Save"
                                                      action:@selector(doSave:)
                                               keyEquivalent:@"s"];
        [save setTarget:tgt];
        [save setKeyEquivalentModifierMask:NSCommandKeyMask];
        [fileMenu addItem:save];

        NSEvent *cmdS = [NSEvent keyEventWithType:NSKeyDown
                                         location:NSZeroPoint
                                    modifierFlags:NSCommandKeyMask
                                        timestamp:0.0
                                     windowNumber:0
                                          context:nil
                                       characters:@"s"
                      charactersIgnoringModifiers:@"s"
                                        isARepeat:NO
                                          keyCode:1];
        BOOL handledCmdS = [fileMenu performKeyEquivalent:cmdS];
        check_cond("menu_cmds_handled", handledCmdS);
        check_cond("menu_cmds_save_count", [tgt saveCount] == 1 && [tgt saveAsCount] == 0);

        NSEvent *cmdShiftS = [NSEvent keyEventWithType:NSKeyDown
                                              location:NSZeroPoint
                                         modifierFlags:(NSCommandKeyMask | NSShiftKeyMask)
                                             timestamp:0.0
                                          windowNumber:0
                                               context:nil
                                            characters:@"S"
                           charactersIgnoringModifiers:@"S"
                                             isARepeat:NO
                                               keyCode:1];
        BOOL handledCmdShiftS = [fileMenu performKeyEquivalent:cmdShiftS];
        check_cond("menu_cmd_shifts_handled", handledCmdShiftS);
        check_cond("menu_cmd_shifts_saveas_count", [tgt saveCount] == 1 && [tgt saveAsCount] == 1);

        [save release];
        [saveAs release];
        [tgt release];
        [fileMenu release];

        /* 3. NSView identifier (NSUserInterfaceItemIdentification) */
        NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 20)];
        check_cond("view_ident_default_nil", [v identifier] == nil);
        NSMutableString *mutId = [NSMutableString stringWithString:@"saveLabelField"];
        [v setIdentifier:mutId];
        [mutId appendString:@"_mutated"];
        check_cond("view_ident_copied", [[v identifier] isEqualToString:@"saveLabelField"]);
        [v setIdentifier:nil];
        check_cond("view_ident_cleared", [v identifier] == nil);
        [v release];

        /* 4. NSColor semantic colors */
        check_cond("color_text_insertion_point", [NSColor textInsertionPointColor] != nil);
        check_cond("color_link", [NSColor linkColor] != nil);
        check_cond("color_find_highlight", [NSColor findHighlightColor] != nil);
        check_cond("color_unemph_sel_text", [NSColor unemphasizedSelectedTextColor] != nil);
        check_cond("color_unemph_sel_bg", [NSColor unemphasizedSelectedTextBackgroundColor] != nil);

        /* 5. NSDocumentController selector + NSDocument save & reload */
        check_cond("doc_ctrl_open_completion_sel",
                   [NSDocumentController
                       instancesRespondToSelector:
                           @selector(openDocumentWithContentsOfURL:display:completionHandler:)]);

        NSString *tmpPath =
            [NSString stringWithFormat:@"/tmp/eden-doc-save-test-%d.bin", (int)getpid()];
        NSURL *tmpURL = [NSURL fileURLWithPath:tmpPath];
        NSData *origData = [NSData dataWithBytes:"EDEN_HEX_000000\n" length:16];
        [origData writeToURL:tmpURL atomically:YES];

        NSError *err = nil;
        TestBinaryDoc *doc = [[TestBinaryDoc alloc] initWithContentsOfURL:tmpURL
                                                                   ofType:@"public.data"
                                                                    error:&err];
        check_cond("doc_open_ok", doc != nil && [[doc payload] isEqualToData:origData]);

        NSData *modData = [NSData dataWithBytes:"ABEDEN_HEX_000000\n" length:18];
        [doc setPayload:modData];
        BOOL saved = [doc writeSafelyToURL:tmpURL
                                    ofType:@"public.data"
                          forSaveOperation:NSSaveOperation
                                     error:&err];
        check_cond("doc_save_ok", saved);
        [doc release];

        NSData *reloaded = [NSData dataWithContentsOfURL:tmpURL];
        check_cond("doc_reload_persisted",
                   reloaded != nil && [reloaded length] == 18 && [reloaded isEqualToData:modData]);
        [[NSFileManager defaultManager] removeItemAtURL:tmpURL error:nil];

        /* 6. NSDocument locking, moving and autosaving update the file on disk */
        NSFileManager *fm = [NSFileManager defaultManager];
        NSString *moveFrom =
            [NSString stringWithFormat:@"/tmp/eden-doc-lock-test-%d.bin", (int)getpid()];
        NSString *moveTo =
            [NSString stringWithFormat:@"/tmp/eden-doc-moved-test-%d.bin", (int)getpid()];
        [fm removeItemAtPath:moveTo error:nil];
        NSData *initial = [NSData dataWithBytes:"LOCKED_DOC\n" length:11];
        [initial writeToFile:moveFrom atomically:YES];
        TestBinaryDoc *moveDoc =
            [[TestBinaryDoc alloc] initWithContentsOfURL:[NSURL fileURLWithPath:moveFrom]
                                                  ofType:@"public.data"
                                                   error:&err];
        check_cond("doc_lock_init_unlocked", moveDoc != nil && ![moveDoc isLocked]);

        __block BOOL lockDone = NO;
        __block BOOL lockOK = NO;
        [moveDoc lockDocumentWithCompletionHandler:^(BOOL didLock) {
            lockOK = didLock;
            lockDone = YES;
        }];
        for (int i = 0; i < 100 && !lockDone; i++)
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        check_cond("doc_lock_callback", lockDone && lockOK);
        check_cond("doc_lock_isLocked", [moveDoc isLocked]);
        NSDictionary *lockAttrs = [fm attributesOfItemAtPath:moveFrom error:NULL];
        check_cond("doc_lock_disk_attribute", [[lockAttrs objectForKey:NSFileImmutable] boolValue]);

        __block BOOL unlockDone = NO;
        __block BOOL unlockOK = NO;
        [moveDoc unlockDocumentWithCompletionHandler:^(BOOL didUnlock) {
            unlockOK = didUnlock;
            unlockDone = YES;
        }];
        for (int i = 0; i < 100 && !unlockDone; i++)
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        check_cond("doc_unlock_callback", unlockDone && unlockOK);
        check_cond("doc_unlock_not_locked", ![moveDoc isLocked]);
        NSDictionary *unlockAttrs = [fm attributesOfItemAtPath:moveFrom error:NULL];
        check_cond("doc_unlock_disk_attribute",
                   ![[unlockAttrs objectForKey:NSFileImmutable] boolValue]);

        __block BOOL moveDone = NO;
        __block NSError *moveErr = nil;
        [moveDoc moveToURL:[NSURL fileURLWithPath:moveTo]
            completionHandler:^(NSError *error) {
                moveErr = [error retain];
                moveDone = YES;
            }];
        for (int i = 0; i < 100 && !moveDone; i++)
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        check_cond("doc_move_done", moveDone && moveErr == nil);
        check_cond("doc_move_disk_state",
                   ![fm fileExistsAtPath:moveFrom] && [fm fileExistsAtPath:moveTo]);
        check_cond("doc_move_url", [[[moveDoc fileURL] path] isEqualToString:moveTo]);

        NSData *autoData = [NSData dataWithBytes:"AUTOSAVED_DOC\n" length:14];
        [moveDoc setPayload:autoData];
        [moveDoc updateChangeCount:NSChangeDone];
        __block BOOL autoDone = NO;
        __block NSError *autoErr = nil;
        [moveDoc autosaveWithImplicitCancellability:YES
                                  completionHandler:^(NSError *error) {
                                      autoErr = [error retain];
                                      autoDone = YES;
                                  }];
        for (int i = 0; i < 100 && !autoDone; i++)
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        NSData *diskAuto = [NSData dataWithContentsOfFile:moveTo];
        check_cond("doc_autosave_done", autoDone && autoErr == nil);
        check_cond("doc_autosave_disk_content",
                   diskAuto != nil && [diskAuto isEqualToData:autoData]);
        check_cond("doc_autosave_cleared_edited", ![moveDoc isDocumentEdited]);
        [moveErr release];
        [autoErr release];
        [moveDoc release];
        [fm removeItemAtPath:moveFrom error:nil];
        [fm removeItemAtPath:moveTo error:nil];
    }
    printf("PROBE_DONE FAILS=%d\n", gFails);
    return gFails == 0 ? 0 : 1;
}
