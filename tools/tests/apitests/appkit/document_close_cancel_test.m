/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * document_close_cancel_test.m -- Close/Quit answers on an NSDocument window:
 * Cancel/Don't Save/Save, save failures and save-panel cancellation, callback
 * count/arguments, custom windowShouldClose:, and NSTerminateLater.
 */
/* EDEN-MACOS-REF: -fobjc-exceptions -framework AppKit -framework Foundation */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <errno.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static int gFail;
static void expect(const char *name, BOOL ok) {
    printf("CHECK %s: %d\n", name, ok ? 1 : 0);
    fflush(stdout);
    if (!ok)
        gFail++;
}

/* ---- Prompt answering ---- */

static NSInteger gAlertAnswer = 0; /* 0 Cancel, 1 Don't Save, 2 Save */
static NSInteger gPanelAnswer = 0; /* 0 Cancel */
static int gAlertPrompts;
static int gPanelPrompts;
static BOOL gReviewAlertSeen;
static NSMutableSet *gSeenWindows;

static void collectButtons(NSView *view, NSMutableArray *out) {
    if ([view isKindOfClass:[NSButton class]])
        [out addObject:view];
    for (NSView *sub in [view subviews])
        collectButtons(sub, out);
}

static NSInteger roleForButtonTitle(NSString *title) {
    NSString *t = [title stringByReplacingOccurrencesOfString:@"\u2019" withString:@"'"];
    NSString *low = [t lowercaseString];
    if ([low isEqualToString:@"cancel"])
        return 0;
    if ([low isEqualToString:@"no"] || [low isEqualToString:@"don't save"] ||
        [low isEqualToString:@"discard changes"] || [low isEqualToString:@"delete"])
        return 1;
    if ([low isEqualToString:@"yes"] || [low isEqualToString:@"save"] || [low hasPrefix:@"save"] ||
        [low hasPrefix:@"review changes"])
        return 2;
    return -1;
}

static NSArray *runLoopModes(void) {
    return [NSArray arrayWithObjects:NSDefaultRunLoopMode, NSModalPanelRunLoopMode,
                                     NSEventTrackingRunLoopMode, nil];
}

@interface TCPromptClicker : NSObject
@end
@implementation TCPromptClicker
- (void)addTimer:(NSTimer *)timer {
    for (NSString *mode in runLoopModes())
        [[NSRunLoop mainRunLoop] addTimer:timer forMode:mode];
}
- (void)schedule:(SEL)selector object:(id)object {
    [object retain];
    NSTimer *timer = [NSTimer timerWithTimeInterval:0.01
                                             target:self
                                           selector:selector
                                           userInfo:object
                                            repeats:NO];
    [self addTimer:timer];
}
- (void)clickTimer:(NSTimer *)timer {
    NSButton *button = (NSButton *)[timer userInfo];
    [button performClick:nil];
    [button release];
}
- (void)cancelPanelTimer:(NSTimer *)timer {
    NSWindow *window = (NSWindow *)[timer userInfo];
    if ([window isKindOfClass:[NSSavePanel class]])
        [(NSSavePanel *)window cancel:nil];
    [window release];
}
- (void)handleWindow:(NSWindow *)window {
    if (window == nil)
        return;
    NSNumber *key = [NSNumber numberWithInteger:[window windowNumber]];
    if ([gSeenWindows containsObject:key])
        return;
    NSString *className = [[NSStringFromClass([window class]) lowercaseString] copy];
    BOOL isSavePanel = [window isKindOfClass:[NSSavePanel class]] ||
                       [className rangeOfString:@"filepanel"].location != NSNotFound;
    [className release];
    NSMutableArray *buttons = [NSMutableArray array];
    collectButtons([window contentView], buttons);
    if (isSavePanel) {
        if (![buttons count] && ![window isKindOfClass:[NSSavePanel class]])
            return;
        [gSeenWindows addObject:key];
        gPanelPrompts++;
        if ([window isKindOfClass:[NSSavePanel class]]) {
            [self schedule:@selector(cancelPanelTimer:) object:window];
            return;
        }
        NSButton *chosen = nil;
        for (NSButton *button in buttons)
            if (roleForButtonTitle([button title]) == gPanelAnswer)
                chosen = button;
        if (chosen != nil)
            [self schedule:@selector(clickTimer:) object:chosen];
        return;
    }
    if (![buttons count])
        return;
    BOOL anyRole = NO;
    for (NSButton *button in buttons)
        if (roleForButtonTitle([button title]) >= 0)
            anyRole = YES;
    if (!anyRole)
        return;
    NSInteger want = gAlertAnswer;
    gAlertPrompts++;
    for (NSButton *button in buttons) {
        NSString *low = [[button title] lowercaseString];
        if ([low rangeOfString:@"review changes"].location != NSNotFound ||
            [low rangeOfString:@"discard changes"].location != NSNotFound)
            gReviewAlertSeen = YES;
    }
    NSButton *chosen = nil;
    for (NSButton *button in buttons)
        if (roleForButtonTitle([button title]) == want) {
            chosen = button;
            break;
        }
    if (chosen == nil)
        chosen = [buttons objectAtIndex:0];
    [gSeenWindows addObject:key];
    [self schedule:@selector(clickTimer:) object:chosen];
}
- (void)tick:(NSTimer *)timer {
    (void)timer;
    NSMutableArray *candidates = [NSMutableArray array];
    NSWindow *modal = [NSApp modalWindow];
    if (modal != nil)
        [candidates addObject:modal];
    for (NSWindow *window in [NSApp windows]) {
        if ([window isVisible] && ![candidates containsObject:window])
            [candidates addObject:window];
        if ([window sheetParent] != nil && ![candidates containsObject:window])
            [candidates addObject:window];
        NSWindow *sheet = [window attachedSheet];
        if (sheet != nil && ![candidates containsObject:sheet])
            [candidates addObject:sheet];
    }
    for (NSWindow *window in candidates) {
        [self handleWindow:window];
    }
}
- (void)start {
    NSTimer *timer = [NSTimer timerWithTimeInterval:0.02
                                             target:self
                                           selector:@selector(tick:)
                                           userInfo:nil
                                            repeats:YES];
    [self addTimer:timer];
}
@end

static TCPromptClicker *gClicker;

static void pump(double seconds) {
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while ([end timeIntervalSinceNow] > 0) {
        [[NSRunLoop mainRunLoop] runMode:NSDefaultRunLoopMode
                              beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
}

/* ---- Test document and delegates ---- */

static NSMutableArray *gTempPaths;
static int gDocSeq;

@interface TCDocument : NSDocument {
    NSString *_text;
    NSString *_path;
    BOOL _closed;
    BOOL _failWrite;
}
- (NSString *)text;
- (void)setText:(NSString *)text;
- (NSString *)path;
- (void)setPath:(NSString *)path;
- (BOOL)wasClosed;
- (void)setFailWrite:(BOOL)flag;
@end

@implementation TCDocument
+ (BOOL)autosavesInPlace {
    return NO;
}
+ (BOOL)autosavesDrafts {
    return NO;
}
+ (BOOL)preservesVersions {
    return NO;
}
- (id)init {
    self = [super init];
    if (self != nil)
        _text = [@"ORIGINAL" copy];
    return self;
}
- (void)dealloc {
    [_text release];
    [_path release];
    [super dealloc];
}
- (NSString *)text {
    return _text;
}
- (void)setText:(NSString *)text {
    [_text release];
    _text = [text copy];
}
- (NSString *)path {
    return _path;
}
- (void)setPath:(NSString *)path {
    [_path release];
    _path = [path copy];
}
- (BOOL)wasClosed {
    return _closed;
}
- (void)setFailWrite:(BOOL)flag {
    _failWrite = flag;
}
- (void)close {
    _closed = YES;
    [super close];
}
- (NSData *)dataOfType:(NSString *)type error:(NSError **)error {
    (void)type;
    (void)error;
    return [_text dataUsingEncoding:NSUTF8StringEncoding];
}
- (BOOL)readFromData:(NSData *)data ofType:(NSString *)type error:(NSError **)error {
    (void)type;
    (void)error;
    NSString *s = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    if (s == nil)
        return NO;
    [_text release];
    _text = s;
    return YES;
}
- (BOOL)writeSafelyToURL:(NSURL *)url
                  ofType:(NSString *)type
        forSaveOperation:(NSSaveOperationType)operation
                   error:(NSError **)error {
    if (_failWrite) {
        if (error != NULL) {
            *error = [NSError
                errorWithDomain:@"TCDocument"
                           code:1
                       userInfo:[NSDictionary dictionaryWithObject:@"write failed"
                                                            forKey:NSLocalizedDescriptionKey]];
        }
        return NO;
    }
    return [super writeSafelyToURL:url ofType:type forSaveOperation:operation error:error];
}
- (BOOL)presentError:(NSError *)error {
    (void)error;
    return NO;
}
- (void)presentError:(NSError *)error
        modalForWindow:(NSWindow *)window
              delegate:(id)delegate
    didPresentSelector:(SEL)selector
           contextInfo:(void *)info {
    (void)error;
    (void)window;
    if (delegate != nil && selector != NULL && [delegate respondsToSelector:selector]) {
        void (*fn)(id, SEL, BOOL, void *) =
            (void (*)(id, SEL, BOOL, void *))[delegate methodForSelector:selector];
        fn(delegate, selector, NO, info);
    }
}
- (void)makeWindowControllers {
    NSWindow *window =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(80, 80, 320, 200)
                                    styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    NSWindowController *controller = [[NSWindowController alloc] initWithWindow:window];
    [self addWindowController:controller];
    [controller release];
    [window release];
}
@end

static TCDocument *makeDoc(BOOL untitled, BOOL failWrite) {
    NSString *path = nil;
    TCDocument *doc = nil;
    NSError *error = nil;
    if (untitled) {
        doc = [[TCDocument alloc] initWithType:@"public.data" error:&error];
    } else {
        path =
            [NSString stringWithFormat:@"/tmp/eden-doc-close-%d-%d.txt", (int)getpid(), gDocSeq++];
        [[@"ORIGINAL" dataUsingEncoding:NSUTF8StringEncoding] writeToFile:path atomically:YES];
        [gTempPaths addObject:path];
        doc = [[TCDocument alloc] initWithContentsOfURL:[NSURL fileURLWithPath:path]
                                                 ofType:@"public.data"
                                                  error:&error];
        [doc setPath:path];
    }
    [doc setFailWrite:failWrite];
    [doc setText:@"edited text"];
    [doc updateChangeCount:NSChangeDone];
    [[NSDocumentController sharedDocumentController] addDocument:doc];
    [doc makeWindowControllers];
    NSWindow *window = [[[doc windowControllers] objectAtIndex:0] window];
    [window setDelegate:(id)doc];
    [doc showWindows];
    return doc;
}

static NSWindow *docWindow(NSDocument *doc) {
    return [[[doc windowControllers] objectAtIndex:0] window];
}

static BOOL docIsOpen(NSDocument *doc) {
    return [[[NSDocumentController sharedDocumentController] documents]
               indexOfObjectIdenticalTo:doc] != NSNotFound;
}

static BOOL fileHasText(NSString *path, NSString *text) {
    if (path == nil)
        return NO;
    NSData *disk = [NSData dataWithContentsOfFile:path];
    NSData *want = [text dataUsingEncoding:NSUTF8StringEncoding];
    return disk != nil && [disk isEqualToData:want];
}

static void closeDocDirectly(NSDocument *doc) {
    if (doc == nil)
        return;
    [doc close];
    pump(0.05);
}

@interface TCCloseSpy : NSObject {
  @public
    int calls;
    NSDocument *document;
    BOOL shouldClose;
    void *contextInfo;
}
@end
@implementation TCCloseSpy
- (void)document:(NSDocument *)doc shouldClose:(BOOL)flag contextInfo:(void *)info {
    calls++;
    document = doc;
    shouldClose = flag;
    contextInfo = info;
}
@end

@interface TCVetoDelegate : NSObject {
  @public
    int calls;
    BOOL reply;
    int promptsWhenCalled;
}
@end
@implementation TCVetoDelegate
- (BOOL)windowShouldClose:(NSWindow *)window {
    (void)window;
    calls++;
    promptsWhenCalled = gAlertPrompts;
    return reply;
}
@end

/* ---- Application termination delegate ---- */

static BOOL gLaterReplyYes;
static BOOL gChildWriteMarker;

@interface TCAppDelegate : NSObject <NSApplicationDelegate> {
  @public
    int terminateCalls;
    NSApplicationTerminateReply reply;
    BOOL laterReplySent;
    BOOL willTerminateCalled;
    BOOL scheduled;
}
@end
@implementation TCAppDelegate
- (void)sendLaterReply {
    laterReplySent = YES;
    [NSApp replyToApplicationShouldTerminate:gLaterReplyYes ? YES : NO];
}
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender {
    (void)sender;
    terminateCalls++;
    if (reply == NSTerminateLater && !scheduled) {
        scheduled = YES;
        [self performSelector:@selector(sendLaterReply)
                   withObject:nil
                   afterDelay:0.15
                      inModes:runLoopModes()];
    }
    return reply;
}
- (void)applicationWillTerminate:(NSNotification *)note {
    (void)note;
    willTerminateCalled = YES;
    if (gChildWriteMarker) {
        NSString *marker =
            [NSString stringWithFormat:@"/tmp/eden-doc-close-later-yes-%d", (int)getpid()];
        [[NSFileManager defaultManager] createFileAtPath:marker
                                                contents:[NSData data]
                                              attributes:nil];
    }
}
@end

static TCAppDelegate *gAppDelegate;

static void setupApp(NSApplicationTerminateReply reply) {
    [[NSUserDefaults standardUserDefaults]
        registerDefaults:[NSDictionary dictionaryWithObject:[NSNumber numberWithBool:YES]
                                                     forKey:@"useSheets"]];
    NSApplication *app = [NSApplication sharedApplication];
    [app setActivationPolicy:NSApplicationActivationPolicyRegular];
    gAppDelegate = [[TCAppDelegate alloc] init];
    gAppDelegate->reply = reply;
    [app setDelegate:gAppDelegate];
    gClicker = [[TCPromptClicker alloc] init];
    [gClicker start];
    gSeenWindows = [[NSMutableSet alloc] init];
    gTempPaths = [[NSMutableArray alloc] init];
}

/* ---- Scenarios ---- */

static void finishScenario(void) {
    for (NSString *path in gTempPaths)
        [[NSFileManager defaultManager] removeItemAtPath:path error:nil];
}

static void scenarioCloseAnswers(void) {
    TCDocument *doc;
    /* Cancel keeps the document and text open. */
    gAlertAnswer = 0;
    doc = makeDoc(NO, NO);
    int before = gAlertPrompts;
    [docWindow(doc) performClose:nil];
    pump(0.35);
    expect("close_cancel_window_visible", [docWindow(doc) isVisible]);
    expect("close_cancel_doc_open", docIsOpen(doc));
    expect("close_cancel_edited", [doc isDocumentEdited]);
    expect("close_cancel_text_kept", [[doc text] isEqualToString:@"edited text"]);
    expect("close_cancel_one_alert", gAlertPrompts - before == 1);
    closeDocDirectly(doc);

    /* Don't Save closes the window and removes the document. */
    gAlertAnswer = 1;
    doc = makeDoc(NO, NO);
    NSWindow *win = docWindow(doc);
    before = gAlertPrompts;
    [win performClose:nil];
    pump(0.35);
    expect("close_dont_save_window_closed", ![win isVisible]);
    expect("close_dont_save_doc_closed", !docIsOpen(doc) && [doc wasClosed]);
    expect("close_dont_save_text_kept", [[doc text] isEqualToString:@"edited text"]);
    expect("close_dont_save_one_alert", gAlertPrompts - before == 1);

    /* Save writes the text, then closes. */
    gAlertAnswer = 2;
    doc = makeDoc(NO, NO);
    win = docWindow(doc);
    before = gAlertPrompts;
    [win performClose:nil];
    pump(0.35);
    expect("close_save_window_closed", ![win isVisible]);
    expect("close_save_doc_closed", !docIsOpen(doc));
    expect("close_save_file_text", fileHasText([doc path], @"edited text"));
    expect("close_save_cleared_edited", ![doc isDocumentEdited]);
    expect("close_save_one_alert", gAlertPrompts - before == 1);
}

static void scenarioCloseFailures(void) {
    TCDocument *doc;
    /* A failing save leaves the window, text and dirty state alone. */
    gAlertAnswer = 2;
    doc = makeDoc(NO, YES);
    NSWindow *win = docWindow(doc);
    int before = gAlertPrompts;
    [win performClose:nil];
    pump(0.4);
    expect("close_save_fail_window_open", [win isVisible]);
    expect("close_save_fail_doc_open", docIsOpen(doc));
    expect("close_save_fail_edited", [doc isDocumentEdited]);
    expect("close_save_fail_text_kept", [[doc text] isEqualToString:@"edited text"]);
    expect("close_save_fail_file_original", fileHasText([doc path], @"ORIGINAL"));
    expect("close_save_fail_one_alert", gAlertPrompts - before == 1);
    closeDocDirectly(doc);

    /* Cancelling the save panel keeps an untitled document open. */
    gAlertAnswer = 2;
    gPanelAnswer = 0;
    doc = makeDoc(YES, NO);
    win = docWindow(doc);
    int panelBefore = gPanelPrompts;
    [win performClose:nil];
    pump(0.4);
    expect("close_panel_cancel_window_open", [win isVisible]);
    expect("close_panel_cancel_doc_open", docIsOpen(doc));
    expect("close_panel_cancel_edited", [doc isDocumentEdited]);
    expect("close_panel_cancel_text_kept", [[doc text] isEqualToString:@"edited text"]);
    expect("close_panel_cancel_one_panel", gPanelPrompts - panelBefore == 1);
    closeDocDirectly(doc);
}

static void checkSpy(const char *prefix, TCCloseSpy *spy, NSDocument *doc, BOOL answer, void *ctx) {
    char key[128];
    snprintf(key, sizeof(key), "%s_called_once", prefix);
    expect(key, spy->calls == 1);
    snprintf(key, sizeof(key), "%s_document", prefix);
    expect(key, spy->document == doc);
    snprintf(key, sizeof(key), "%s_should_close", prefix);
    expect(key, spy->shouldClose == answer);
    snprintf(key, sizeof(key), "%s_context", prefix);
    expect(key, spy->contextInfo == ctx);
}

static void scenarioCanCloseAnswers(void) {
    void *ctx = (void *)(uintptr_t)0x5a5a;
    TCDocument *doc;
    TCCloseSpy *spy;

    gAlertAnswer = 0;
    doc = makeDoc(NO, NO);
    spy = [[TCCloseSpy alloc] init];
    [doc canCloseDocumentWithDelegate:spy
                  shouldCloseSelector:@selector(document:shouldClose:contextInfo:)
                          contextInfo:ctx];
    pump(0.35);
    checkSpy("can_cancel", spy, doc, NO, ctx);
    expect("can_cancel_window_open", [docWindow(doc) isVisible] && [doc isDocumentEdited]);
    closeDocDirectly(doc);

    gAlertAnswer = 1;
    doc = makeDoc(NO, NO);
    spy = [[TCCloseSpy alloc] init];
    [doc canCloseDocumentWithDelegate:spy
                  shouldCloseSelector:@selector(document:shouldClose:contextInfo:)
                          contextInfo:ctx];
    pump(0.35);
    checkSpy("can_dont_save", spy, doc, YES, ctx);
    expect("can_dont_save_text_kept", [[doc text] isEqualToString:@"edited text"]);
    closeDocDirectly(doc);

    gAlertAnswer = 2;
    doc = makeDoc(NO, NO);
    spy = [[TCCloseSpy alloc] init];
    [doc canCloseDocumentWithDelegate:spy
                  shouldCloseSelector:@selector(document:shouldClose:contextInfo:)
                          contextInfo:ctx];
    pump(0.35);
    checkSpy("can_save", spy, doc, YES, ctx);
    expect("can_save_file_text", fileHasText([doc path], @"edited text"));
    closeDocDirectly(doc);

    gAlertAnswer = 2;
    doc = makeDoc(NO, YES);
    spy = [[TCCloseSpy alloc] init];
    [doc canCloseDocumentWithDelegate:spy
                  shouldCloseSelector:@selector(document:shouldClose:contextInfo:)
                          contextInfo:ctx];
    pump(0.4);
    checkSpy("can_save_fail", spy, doc, NO, ctx);
    expect("can_save_fail_window_open", [docWindow(doc) isVisible] && [doc isDocumentEdited]);
    expect("can_save_fail_text_kept", [[doc text] isEqualToString:@"edited text"]);
    closeDocDirectly(doc);

    gAlertAnswer = 2;
    gPanelAnswer = 0;
    doc = makeDoc(YES, NO);
    spy = [[TCCloseSpy alloc] init];
    [doc canCloseDocumentWithDelegate:spy
                  shouldCloseSelector:@selector(document:shouldClose:contextInfo:)
                          contextInfo:ctx];
    pump(0.4);
    checkSpy("can_panel_cancel", spy, doc, NO, ctx);
    expect("can_panel_cancel_text_kept", [[doc text] isEqualToString:@"edited text"]);
    closeDocDirectly(doc);
}

static void scenarioShouldCloseWindowController(void) {
    void *ctx = (void *)(uintptr_t)0x6b6b;
    TCDocument *doc = makeDoc(NO, NO);
    TCCloseSpy *spy = [[TCCloseSpy alloc] init];
    NSWindowController *controller = [[doc windowControllers] objectAtIndex:0];
    gAlertAnswer = 0;
    [doc shouldCloseWindowController:controller
                            delegate:spy
                 shouldCloseSelector:@selector(document:shouldClose:contextInfo:)
                         contextInfo:ctx];
    pump(0.35);
    checkSpy("should_cancel", spy, doc, NO, ctx);
    expect("should_cancel_window_open", [docWindow(doc) isVisible] && [doc isDocumentEdited]);
    closeDocDirectly(doc);
}

static void scenarioCustomDelegateVeto(void) {
    TCDocument *doc = makeDoc(NO, NO);
    TCVetoDelegate *veto = [[TCVetoDelegate alloc] init];
    veto->reply = NO;
    [docWindow(doc) setDelegate:(id)veto];
    gAlertAnswer = 1; /* Don't Save, so the document allows closing */
    int before = gAlertPrompts;
    [docWindow(doc) performClose:nil];
    pump(0.35);
    expect("custom_veto_window_open", [docWindow(doc) isVisible] && docIsOpen(doc));
    expect("custom_veto_alert_first", gAlertPrompts - before == 1);
    expect("custom_veto_delegate_called_once_after_alert",
           veto->calls == 1 && veto->promptsWhenCalled == gAlertPrompts);
    closeDocDirectly(doc);
}

static void scenarioNoDocumentWindow(void) {
    NSWindow *window =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(90, 90, 240, 160)
                                    styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    TCVetoDelegate *veto = [[TCVetoDelegate alloc] init];
    veto->reply = NO;
    [window setDelegate:(id)veto];
    [window makeKeyAndOrderFront:nil];
    pump(0.05);
    [window performClose:nil];
    pump(0.15);
    expect("nodoc_veto_kept_open", [window isVisible] && veto->calls == 1);
    veto->reply = YES;
    [window performClose:nil];
    pump(0.15);
    expect("nodoc_allow_closed", ![window isVisible] && veto->calls == 2);
    [window release];
}

static void scheduleTerminate(void) {
    NSArray *modes = runLoopModes();
    [NSApp performSelector:@selector(terminate:) withObject:nil afterDelay:0.05 inModes:modes];
}

static void scenarioQuitOneCancel(void) {
    TCDocument *doc = makeDoc(NO, NO);
    int before = gAlertPrompts;
    gAlertAnswer = 0;
    scheduleTerminate();
    pump(0.5);
    expect("quit_one_cancel_review_not_used", !gReviewAlertSeen);
    expect("quit_one_cancel_one_alert", gAlertPrompts - before == 1);
    expect("quit_one_cancel_no_terminate", gAppDelegate->terminateCalls == 0);
    expect("quit_one_cancel_window_open", [docWindow(doc) isVisible] && docIsOpen(doc));
    expect("quit_one_cancel_text_kept", [[doc text] isEqualToString:@"edited text"]);
    closeDocDirectly(doc);
}

static void scenarioQuitOneDontSave(void) {
    TCDocument *doc = makeDoc(NO, NO);
    NSWindow *win = docWindow(doc);
    int before = gAlertPrompts;
    gAlertAnswer = 1;
    scheduleTerminate();
    pump(0.5);
    expect("quit_one_no_one_alert", gAlertPrompts - before == 1);
    expect("quit_one_no_doc_closed", ![win isVisible] && !docIsOpen(doc));
    expect("quit_one_no_terminate_asked", gAppDelegate->terminateCalls == 1);
    expect("quit_one_no_text_kept", [[doc text] isEqualToString:@"edited text"]);
}

static void scenarioQuitOneSave(void) {
    TCDocument *doc = makeDoc(NO, NO);
    NSWindow *win = docWindow(doc);
    gAlertAnswer = 2;
    scheduleTerminate();
    pump(0.5);
    expect("quit_one_save_doc_closed", ![win isVisible] && !docIsOpen(doc));
    expect("quit_one_save_file_text", fileHasText([doc path], @"edited text"));
    expect("quit_one_save_cleared_edited", ![doc isDocumentEdited]);
    expect("quit_one_save_terminate_asked", gAppDelegate->terminateCalls == 1);
}

static void scenarioQuitOneSaveFail(void) {
    TCDocument *doc = makeDoc(NO, YES);
    int before = gAlertPrompts;
    gAlertAnswer = 2;
    scheduleTerminate();
    pump(0.5);
    expect("quit_one_fail_one_alert", gAlertPrompts - before == 1);
    expect("quit_one_fail_window_open", [docWindow(doc) isVisible] && docIsOpen(doc));
    expect("quit_one_fail_text_kept", [[doc text] isEqualToString:@"edited text"]);
    expect("quit_one_fail_file_original", fileHasText([doc path], @"ORIGINAL"));
    expect("quit_one_fail_no_terminate", gAppDelegate->terminateCalls == 0);
    closeDocDirectly(doc);
}

static void scenarioQuitTwoCancel(void) {
    TCDocument *a = makeDoc(NO, NO);
    TCDocument *b = makeDoc(NO, NO);
    int before = gAlertPrompts;
    gAlertAnswer = 0;
    scheduleTerminate();
    pump(0.5);
    expect("quit_two_cancel_review_alert", gReviewAlertSeen);
    expect("quit_two_cancel_one_alert", gAlertPrompts - before == 1);
    expect("quit_two_cancel_no_terminate", gAppDelegate->terminateCalls == 0);
    expect("quit_two_cancel_both_open",
           [docWindow(a) isVisible] && [docWindow(b) isVisible] && docIsOpen(a) && docIsOpen(b));
    expect("quit_two_cancel_text_kept",
           [[a text] isEqualToString:@"edited text"] && [[b text] isEqualToString:@"edited text"]);
    closeDocDirectly(a);
    closeDocDirectly(b);
}

static void scenarioQuitTwoDiscard(void) {
    TCDocument *a = makeDoc(NO, NO);
    TCDocument *b = makeDoc(NO, NO);
    NSWindow *wa = docWindow(a);
    NSWindow *wb = docWindow(b);
    int before = gAlertPrompts;
    gAlertAnswer = 1;
    scheduleTerminate();
    pump(0.5);
    expect("quit_two_discard_review_alert", gReviewAlertSeen);
    expect("quit_two_discard_one_alert", gAlertPrompts - before == 1);
    expect("quit_two_discard_both_closed",
           ![wa isVisible] && ![wb isVisible] && !docIsOpen(a) && !docIsOpen(b));
    expect("quit_two_discard_files_original",
           fileHasText([a path], @"ORIGINAL") && fileHasText([b path], @"ORIGINAL"));
    expect("quit_two_discard_terminate_asked", gAppDelegate->terminateCalls == 1);
}

static void scenarioQuitTwoReview(void) {
    TCDocument *a = makeDoc(NO, NO);
    TCDocument *b = makeDoc(NO, NO);
    NSWindow *wa = docWindow(a);
    NSWindow *wb = docWindow(b);
    int before = gAlertPrompts;
    gAlertAnswer = 2;
    scheduleTerminate();
    pump(0.7);
    expect("quit_two_review_review_alert", gReviewAlertSeen);
    expect("quit_two_review_three_alerts", gAlertPrompts - before == 3);
    expect("quit_two_review_both_closed",
           ![wa isVisible] && ![wb isVisible] && !docIsOpen(a) && !docIsOpen(b));
    expect("quit_two_review_files_saved",
           fileHasText([a path], @"edited text") && fileHasText([b path], @"edited text"));
    expect("quit_two_review_terminate_asked", gAppDelegate->terminateCalls == 1);
}

@interface TCRunStopper : NSObject
@end
@implementation TCRunStopper
- (void)stopRun:(NSTimer *)timer {
    (void)timer;
    [NSApp stop:nil];
    NSEvent *event = [NSEvent otherEventWithType:NSApplicationDefined
                                        location:NSZeroPoint
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:0
                                         context:nil
                                         subtype:0
                                           data1:0
                                           data2:0];
    [NSApp postEvent:event atStart:YES];
}
@end

static void scenarioQuitLater(BOOL replyYes) {
    gLaterReplyYes = replyYes;
    gAppDelegate->reply = NSTerminateLater;
    gChildWriteMarker = replyYes;
    TCDocument *doc = makeDoc(NO, NO);
    NSWindow *win = docWindow(doc);
    gAlertAnswer = 1;
    NSArray *modes = runLoopModes();
    [NSApp performSelector:@selector(terminate:) withObject:nil afterDelay:0.05 inModes:modes];
    if (!replyYes) {
        TCRunStopper *stopper = [[TCRunStopper alloc] init];
        NSTimer *fallback = [NSTimer timerWithTimeInterval:0.9
                                                    target:stopper
                                                  selector:@selector(stopRun:)
                                                  userInfo:nil
                                                   repeats:NO];
        for (NSString *mode in modes)
            [[NSRunLoop mainRunLoop] addTimer:fallback forMode:mode];
    }
    [NSApp run];
    if (!replyYes) {
        expect("quit_later_no_doc_closed", ![win isVisible] && !docIsOpen(doc));
        expect("quit_later_no_terminate_asked", gAppDelegate->terminateCalls == 1);
        expect("quit_later_no_reply_sent", gAppDelegate->laterReplySent);
        expect("quit_later_no_will_terminate", !gAppDelegate->willTerminateCalled);
        expect("quit_later_no_text_kept", [[doc text] isEqualToString:@"edited text"]);
    }
}

/* ---- Entry and parent runner ---- */

static void alarmHandler(int sig) {
    (void)sig;
    _exit(2);
}

static int runScenario(const char *name) {
    signal(SIGALRM, alarmHandler);
    alarm(10);
    @autoreleasepool {
        setupApp(NSTerminateCancel);
        if (strcmp(name, "close_answers") == 0)
            scenarioCloseAnswers();
        else if (strcmp(name, "close_failures") == 0)
            scenarioCloseFailures();
        else if (strcmp(name, "can_close") == 0)
            scenarioCanCloseAnswers();
        else if (strcmp(name, "should_close") == 0)
            scenarioShouldCloseWindowController();
        else if (strcmp(name, "custom_veto") == 0)
            scenarioCustomDelegateVeto();
        else if (strcmp(name, "nodoc") == 0)
            scenarioNoDocumentWindow();
        else if (strcmp(name, "quit_one_cancel") == 0)
            scenarioQuitOneCancel();
        else if (strcmp(name, "quit_one_dont_save") == 0)
            scenarioQuitOneDontSave();
        else if (strcmp(name, "quit_one_save") == 0)
            scenarioQuitOneSave();
        else if (strcmp(name, "quit_one_save_fail") == 0)
            scenarioQuitOneSaveFail();
        else if (strcmp(name, "quit_two_cancel") == 0)
            scenarioQuitTwoCancel();
        else if (strcmp(name, "quit_two_discard") == 0)
            scenarioQuitTwoDiscard();
        else if (strcmp(name, "quit_two_review") == 0)
            scenarioQuitTwoReview();
        else if (strcmp(name, "quit_later_no") == 0)
            scenarioQuitLater(NO);
        else if (strcmp(name, "quit_later_yes") == 0) {
            gAppDelegate->reply = NSTerminateLater;
            scenarioQuitLater(YES);
        } else
            return 3;
        finishScenario();
    }
    return gFail == 0 ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "--scenario") == 0)
        return runScenario(argv[2]);

    const char *scenarios[] = {"close_answers",      "close_failures",     "can_close",
                               "should_close",       "custom_veto",        "nodoc",
                               "quit_one_cancel",    "quit_one_dont_save", "quit_one_save",
                               "quit_one_save_fail", "quit_two_cancel",    "quit_two_discard",
                               "quit_two_review",    "quit_later_no",      "quit_later_yes"};
    uint32_t size = 0;
    _NSGetExecutablePath(NULL, &size);
    char *self = malloc(size + 1);
    if (self == NULL || _NSGetExecutablePath(self, &size) != 0)
        return 2;

    int fails = 0;
    int count = (int)(sizeof(scenarios) / sizeof(scenarios[0]));
    for (int i = 0; i < count; i++) {
        char *args[] = {self, (char *)"--scenario", (char *)scenarios[i], NULL};
        pid_t pid = 0;
        int rc = posix_spawn(&pid, self, NULL, NULL, args, environ);
        int ok = 0;
        if (rc == 0) {
            int status = 0;
            if (waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0)
                ok = 1;
            if (strcmp(scenarios[i], "quit_later_yes") == 0) {
                char marker[128];
                snprintf(marker, sizeof(marker), "/tmp/eden-doc-close-later-yes-%d", (int)pid);
                if (access(marker, F_OK) != 0)
                    ok = 0;
                unlink(marker);
            }
        }
        printf("CHECK scenario_%s: %d\n", scenarios[i], ok);
        fflush(stdout);
        if (!ok)
            fails++;
    }
    free(self);
    printf("FAILS=%d\n", fails);
    printf("APPKIT-DOCUMENT-CLOSE-CANCEL-PROBE-DONE\n");
    return fails == 0 ? 0 : 1;
}
