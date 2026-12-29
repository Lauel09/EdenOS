/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * document_close_cancel_test.m -- Close/Quit answers on an NSDocument window:
 * Cancel/Don't Save/Save, save failures and panels, callbacks, custom delegate
 * order, late answer and NSTerminateLater.
 */
/* EDEN-MACOS-REF: -fobjc-exceptions -framework AppKit -framework Foundation */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#pragma clang diagnostic ignored "-Wunused-parameter"
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

@interface NSDocument (TCLegacyClose)
- (BOOL)shouldCloseWindowController:(NSWindowController *)controller;
@end

enum { CL, CAN, SH, CUST, NODOC, QUIT, LATE, LATER_NO, LATER_YES };
enum { F_NONE, F_ORIG, F_EDIT };
enum { S_UNTITLED = 1, S_FAIL = 2, S_OPEN = 4, S_CALLBACK = 8 };

static int gFail;
static void check(const char *scenario, const char *what, BOOL ok) {
    char key[96];
    snprintf(key, sizeof(key), "%s_%s", scenario, what);
    printf("CHECK %s: %d\n", key, ok ? 1 : 0);
    fflush(stdout);
    if (!ok)
        gFail++;
}

/* ---- Prompt answering and delegates ---- */
static NSInteger gAlertAnswer, gPanelAnswer; /* 0 Cancel, 1 Don't Save, 2 Save */
static int gAlertPrompts, gPanelPrompts, gAlertAnswered, gPanelAnswered;
static BOOL gReviewAlertSeen, gLaterReplyYes, gChildWriteMarker;
static NSMutableSet *gSeenWindows;
static NSArray *gModes;
static int gIdleScheduled, gIdleFired;
static id gTimerTarget;
static const double kWaitSeconds = 5.0;

static void collectButtons(NSView *view, NSMutableArray *out) {
    if ([view isKindOfClass:[NSButton class]])
        [out addObject:view];
    for (NSView *sub in [view subviews])
        collectButtons(sub, out);
}

static NSInteger roleForButtonTitle(NSString *title) {
    NSString *low = [[title stringByReplacingOccurrencesOfString:@"\u2019"
                                                      withString:@"'"] lowercaseString];
    return [low isEqualToString:@"cancel"] ? 0
           : ([low isEqualToString:@"no"] || [low isEqualToString:@"don't save"] ||
              [low isEqualToString:@"discard changes"] || [low isEqualToString:@"delete"])
               ? 1
           : ([low isEqualToString:@"yes"] || [low hasPrefix:@"save"] ||
              [low hasPrefix:@"review changes"])
               ? 2
               : -1;
}

@interface TCContext : NSObject <NSApplicationDelegate> {
  @public
    int calls, promptsWhenCalled, terminateCalls;
    NSDocument *document;
    NSApplicationTerminateReply reply;
    BOOL shouldClose, laterReplySent, willTerminateCalled, scheduled;
    void *contextInfo;
}
@end
@implementation TCContext
- (void)scan:(NSTimer *)timer {
    for (NSWindow *window in [NSApp windows]) {
        if (![window isVisible])
            continue;
        NSNumber *key = [NSNumber numberWithInteger:[window windowNumber]];
        if ([gSeenWindows containsObject:key])
            continue;
        NSMutableArray *buttons = [NSMutableArray array];
        collectButtons([window contentView], buttons);
        BOOL isPanelClass = [window isKindOfClass:[NSSavePanel class]];
        BOOL panel =
            isPanelClass || [[[window class] description] rangeOfString:@"FilePanel"
                                                                options:NSCaseInsensitiveSearch]
                                    .location != NSNotFound;
        if (![buttons count] && !isPanelClass)
            continue;
        NSButton *chosen = nil;
        for (NSButton *button in buttons) {
            NSInteger role = roleForButtonTitle([button title]);
            if (role == (panel ? gPanelAnswer : gAlertAnswer))
                chosen = button;
            if (!panel &&
                [[[button title] lowercaseString] rangeOfString:@"review"].location != NSNotFound)
                gReviewAlertSeen = YES;
        }
        [gSeenWindows addObject:key];
        if (panel)
            gPanelPrompts++;
        else
            gAlertPrompts++;
        if (isPanelClass) {
            [self performSelector:@selector(answerPanel:)
                       withObject:window
                       afterDelay:0.01
                          inModes:gModes];
        } else {
            if (chosen == nil)
                chosen = [buttons firstObject];
            [self performSelector:@selector(answerAlert:)
                       withObject:chosen
                       afterDelay:0.01
                          inModes:gModes];
        }
    }
}
- (void)answerAlert:(NSButton *)button {
    [button performClick:nil];
    gAlertAnswered++;
}
- (void)answerPanel:(NSWindow *)window {
    [window performSelector:@selector(cancel:) withObject:nil];
    gPanelAnswered++;
}
- (void)idleTick:(NSTimer *)timer {
    gIdleFired++;
}
- (void)start {
    NSTimer *timer = [NSTimer timerWithTimeInterval:0.02
                                             target:self
                                           selector:@selector(scan:)
                                           userInfo:nil
                                            repeats:YES];
    for (NSString *mode in gModes)
        [[NSRunLoop mainRunLoop] addTimer:timer forMode:mode];
}
- (void)document:(NSDocument *)doc shouldClose:(BOOL)flag contextInfo:(void *)info {
    calls++;
    document = doc;
    shouldClose = flag;
    contextInfo = info;
}
- (BOOL)windowShouldClose:(NSWindow *)window {
    calls++;
    promptsWhenCalled = gAlertPrompts;
    return reply;
}
- (void)sendLaterReply {
    laterReplySent = YES;
    [NSApp replyToApplicationShouldTerminate:gLaterReplyYes];
}
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender {
    terminateCalls++;
    if (reply == NSTerminateLater && !scheduled) {
        scheduled = YES;
        [self performSelector:@selector(sendLaterReply)
                   withObject:nil
                   afterDelay:0.01
                      inModes:gModes];
    }
    return reply;
}
- (void)applicationWillTerminate:(NSNotification *)note {
    willTerminateCalled = YES;
    if (gChildWriteMarker)
        [[NSData data] writeToFile:[NSString stringWithFormat:@"/tmp/eden-doc-close-later-yes-%d",
                                                              (int)getpid()]
                        atomically:YES];
}
- (void)requestTerminate:(id)unused {
    [NSApp terminate:nil];
}
@end

static BOOL pumpUntil(BOOL (^ready)(void), double maxSeconds) {
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:maxSeconds];
    while (!ready()) {
        if ([deadline timeIntervalSinceNow] <= 0)
            return NO;
        [[NSRunLoop mainRunLoop] runMode:NSDefaultRunLoopMode
                              beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.005]];
    }
    return YES;
}

static void waitForIdle(void) {
    int target = ++gIdleScheduled;
    NSTimer *timer = [NSTimer timerWithTimeInterval:0.0
                                             target:gTimerTarget
                                           selector:@selector(idleTick:)
                                           userInfo:nil
                                            repeats:NO];
    for (NSString *mode in gModes)
        [[NSRunLoop mainRunLoop] addTimer:timer forMode:mode];
    pumpUntil(
        ^BOOL {
            return gIdleFired >= target;
        },
        kWaitSeconds);
}

static void waitSettled(void) {
    for (;;) {
        if (gAlertPrompts > gAlertAnswered || gPanelPrompts > gPanelAnswered) {
            int alerts = gAlertPrompts, panels = gPanelPrompts;
            if (!pumpUntil(
                    ^BOOL {
                        return gAlertAnswered >= alerts && gPanelAnswered >= panels;
                    },
                    kWaitSeconds))
                return;
            continue;
        }
        int alerts = gAlertPrompts, panels = gPanelPrompts;
        waitForIdle();
        if (gAlertPrompts == alerts && gPanelPrompts == panels)
            return;
    }
}

/* ---- Test document, delegates and application state ---- */
static NSMutableArray *gTempPaths;
static int gDocSeq;

@interface TCDocument : NSDocument {
  @public
    NSString *_text, *_path;
    BOOL _failWrite, _late;
    id _lateDelegate;
    SEL _lateSelector;
    void *_lateContext;
}
@end
@implementation TCDocument
- (NSData *)dataOfType:(NSString *)type error:(NSError **)error {
    return [_text dataUsingEncoding:NSUTF8StringEncoding];
}
- (BOOL)readFromData:(NSData *)data ofType:(NSString *)type error:(NSError **)error {
    return YES;
}
- (BOOL)writeSafelyToURL:(NSURL *)url
                  ofType:(NSString *)type
        forSaveOperation:(NSSaveOperationType)operation
                   error:(NSError **)error {
    if (_failWrite) {
        if (error != NULL)
            *error = [NSError errorWithDomain:@"TCDocument" code:1 userInfo:nil];
        return NO;
    }
    return [super writeSafelyToURL:url ofType:type forSaveOperation:operation error:error];
}
- (BOOL)presentError:(NSError *)error {
    return NO;
}
- (void)presentError:(NSError *)error
        modalForWindow:(NSWindow *)window
              delegate:(id)delegate
    didPresentSelector:(SEL)selector
           contextInfo:(void *)info {
    if (delegate != nil && selector != NULL && [delegate respondsToSelector:selector]) {
        void (*fn)(id, SEL, BOOL, void *) =
            (void (*)(id, SEL, BOOL, void *))[delegate methodForSelector:selector];
        fn(delegate, selector, NO, info);
    }
}
- (void)saveDocumentWithDelegate:(id)delegate
                 didSaveSelector:(SEL)selector
                     contextInfo:(void *)info {
    if (_late) {
        _lateDelegate = delegate;
        _lateSelector = selector;
        _lateContext = info;
        return;
    }
    [super saveDocumentWithDelegate:delegate didSaveSelector:selector contextInfo:info];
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

static TCDocument *makeDoc(unsigned flags, BOOL late) {
    TCDocument *doc = nil;
    if (flags & S_UNTITLED) {
        doc = [[TCDocument alloc] initWithType:@"public.data" error:NULL];
    } else {
        NSString *path =
            [NSString stringWithFormat:@"/tmp/eden-doc-close-%d-%d.txt", (int)getpid(), gDocSeq++];
        [[@"ORIGINAL" dataUsingEncoding:NSUTF8StringEncoding] writeToFile:path atomically:YES];
        [gTempPaths addObject:path];
        doc = [[TCDocument alloc] initWithContentsOfURL:[NSURL fileURLWithPath:path]
                                                 ofType:@"public.data"
                                                  error:NULL];
        doc->_path = [path copy];
    }
    doc->_failWrite = (flags & S_FAIL) != 0;
    doc->_late = late;
    [doc->_text release];
    doc->_text = [@"edited text" copy];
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
    NSData *disk = path != nil ? [NSData dataWithContentsOfFile:path] : nil;
    return disk != nil && [disk isEqualToData:[text dataUsingEncoding:NSUTF8StringEncoding]];
}

static TCContext *gAppDelegate;

static void setupCommon(void) {
    gModes = [[NSArray alloc] initWithObjects:NSDefaultRunLoopMode, NSModalPanelRunLoopMode,
                                              NSEventTrackingRunLoopMode, nil];
    gSeenWindows = [[NSMutableSet alloc] init];
    gTempPaths = [[NSMutableArray alloc] init];
    gTimerTarget = [[TCContext alloc] init];
}

static void setupAppOnly(void) {
    [[NSUserDefaults standardUserDefaults] setBool:YES forKey:@"useSheets"];
    NSApplication *app = [NSApplication sharedApplication];
    [app setActivationPolicy:NSApplicationActivationPolicyRegular];
    gAppDelegate = [[TCContext alloc] init];
    gAppDelegate->reply = NSTerminateCancel;
    [app setDelegate:gAppDelegate];
    [gAppDelegate start];
}

/* ---- Scenario table ---- */
typedef struct {
    const char *name;
    int op, docs, answer, panels, file, alerts, callbacks, terminate, review, edited;
    unsigned flags;
} Scenario;

static const Scenario kScenarios[] = {
    {"nodoc", NODOC, 0, 0, 0, F_NONE, 0, 1, -1, -1, -1, 0},
    {"close_cancel", CL, 1, 0, 0, F_ORIG, 1, -1, -1, -1, 1, S_OPEN},
    {"close_dont_save", CL, 1, 1, 0, F_ORIG, 1, -1, -1, -1, -1, 0},
    {"close_save", CL, 1, 2, 0, F_EDIT, 1, -1, -1, -1, 0, 0},
    {"close_save_fail", CL, 1, 2, 0, F_ORIG, 1, -1, -1, -1, 1, S_FAIL | S_OPEN},
    {"close_panel_cancel", CL, 1, 2, 1, F_NONE, -1, -1, -1, -1, 1, S_UNTITLED | S_OPEN},
    {"can_cancel", CAN, 1, 0, 0, F_ORIG, 1, 1, -1, -1, 1, S_OPEN},
    {"can_dont_save", CAN, 1, 1, 0, F_ORIG, 1, 1, -1, -1, 1, S_OPEN | S_CALLBACK},
    {"can_save", CAN, 1, 2, 0, F_EDIT, 1, 1, -1, -1, 0, S_OPEN | S_CALLBACK},
    {"can_save_fail", CAN, 1, 2, 0, F_ORIG, 1, 1, -1, -1, 1, S_FAIL | S_OPEN},
    {"can_panel_cancel", CAN, 1, 2, 1, F_NONE, -1, 1, -1, -1, 1, S_UNTITLED | S_OPEN},
    {"should_cancel", SH, 1, 0, 0, F_ORIG, 1, 1, -1, -1, 1, S_OPEN},
    {"custom_veto", CUST, 1, 1, 0, F_ORIG, 1, 1, -1, -1, 1, S_OPEN},
    {"quit_one_cancel", QUIT, 1, 0, 0, F_ORIG, 1, -1, 0, 0, 1, S_OPEN},
    {"quit_one_dont_save", QUIT, 1, 1, 0, F_ORIG, 1, -1, 1, 0, -1, 0},
    {"quit_one_save", QUIT, 1, 2, 0, F_EDIT, 1, -1, 1, 0, 0, 0},
    {"quit_one_save_fail", QUIT, 1, 2, 0, F_ORIG, 1, -1, 0, 0, 1, S_FAIL | S_OPEN},
    {"quit_two_cancel", QUIT, 2, 0, 0, F_ORIG, 1, -1, 0, 1, 1, S_OPEN},
    {"quit_two_discard", QUIT, 2, 1, 0, F_ORIG, 1, -1, 1, 1, -1, 0},
    {"quit_two_review", QUIT, 2, 2, 0, F_EDIT, 3, -1, 1, 1, -1, 0},
    {"quit_later_no", LATER_NO, 1, 1, 0, F_ORIG, 1, -1, 1, 0, -1, 0},
    {"quit_later_yes", LATER_YES, 1, 1, 0, F_ORIG, 1, -1, 1, 0, -1, 0},
    {"late_answer", LATE, 1, 2, 0, F_ORIG, -1, -1, -1, -1, 1, S_OPEN},
};

static void scheduleTerminate(void) {
    [gAppDelegate performSelector:@selector(requestTerminate:)
                       withObject:nil
                       afterDelay:0.0
                          inModes:gModes];
}

static BOOL promptsAnswered(const Scenario *s, int alertDoneBefore, int panelDoneBefore) {
    return (s->alerts <= 0 || gAlertAnswered - alertDoneBefore >= s->alerts) &&
           (s->panels <= 0 || gPanelAnswered - panelDoneBefore >= s->panels);
}

static void runScenarioRow(const Scenario *s) {
    int alertBefore = gAlertPrompts, panelBefore = gPanelPrompts;
    int alertDoneBefore = gAlertAnswered, panelDoneBefore = gPanelAnswered;
    if (s->op == NODOC) {
        NSWindow *window =
            [[NSWindow alloc] initWithContentRect:NSMakeRect(90, 90, 240, 160)
                                        styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
        TCContext *veto = [[TCContext alloc] init];
        veto->reply = NO;
        [window setDelegate:(id)veto];
        [window makeKeyAndOrderFront:nil];
        pumpUntil(
            ^BOOL {
                return [window isVisible];
            },
            kWaitSeconds);
        [window performClose:nil];
        pumpUntil(
            ^BOOL {
                return veto->calls >= 1;
            },
            kWaitSeconds);
        check("nodoc", "callback", [window isVisible] && veto->calls == 1);
        veto->reply = YES;
        [window performClose:nil];
        pumpUntil(
            ^BOOL {
                return ![window isVisible] && veto->calls == 2;
            },
            kWaitSeconds);
        waitForIdle();
        check("nodoc", "state", ![window isVisible] && veto->calls == 2);
        return;
    }
    TCDocument *docs[2] = {nil, nil};
    NSWindow *windows[2] = {nil, nil};
    for (int i = 0; i < s->docs; i++) {
        docs[i] = makeDoc(s->flags, s->op == LATE);
        windows[i] = docWindow(docs[i]);
    }
    NSWindowController *controller = [[docs[0] windowControllers] objectAtIndex:0];
    TCContext *spy = nil;
    void *ctx = (void *)(uintptr_t)0x5a5a;
    gAlertAnswer = s->answer;
    gPanelAnswer = 0;
    if (s->op == CUST) {
        spy = [[TCContext alloc] init];
        spy->reply = NO;
        [windows[0] setDelegate:(id)spy];
    }
    if (s->op == CAN || s->op == SH)
        spy = [[TCContext alloc] init];
    if (s->op == CAN) {
        [docs[0] canCloseDocumentWithDelegate:spy
                          shouldCloseSelector:@selector(document:shouldClose:contextInfo:)
                                  contextInfo:ctx];
        pumpUntil(
            ^BOOL {
                return spy->calls >= s->callbacks &&
                       promptsAnswered(s, alertDoneBefore, panelDoneBefore);
            },
            kWaitSeconds);
        waitForIdle();
    } else if (s->op == SH) {
        [docs[0] shouldCloseWindowController:controller
                                    delegate:spy
                         shouldCloseSelector:@selector(document:shouldClose:contextInfo:)
                                 contextInfo:ctx];
        pumpUntil(
            ^BOOL {
                return spy->calls >= s->callbacks &&
                       promptsAnswered(s, alertDoneBefore, panelDoneBefore);
            },
            kWaitSeconds);
        waitForIdle();
    } else if (s->op == LATE) {
        BOOL immediate = [docs[0] shouldCloseWindowController:controller];
        pumpUntil(
            ^BOOL {
                return gAlertPrompts > alertBefore || gPanelPrompts > panelBefore;
            },
            kWaitSeconds);
        waitSettled();
        id delegate = docs[0]->_lateDelegate;
        SEL selector = docs[0]->_lateSelector;
        BOOL prompted = gAlertPrompts > alertBefore;
        BOOL alive = delegate != nil && selector != NULL &&
                     [delegate respondsToSelector:selector] && [delegate retainCount] == 1;
        BOOL invoked = NO;
        if (alive) {
            void (*fn)(id, SEL, id, BOOL, void *) =
                (void (*)(id, SEL, id, BOOL, void *))[delegate methodForSelector:selector];
            fn(delegate, selector, docs[0], YES, docs[0]->_lateContext);
            invoked = YES;
            waitForIdle();
        }
        BOOL late = prompted
                        ? (gAlertPrompts - alertBefore == 1 && gPanelPrompts - panelBefore == 0 &&
                           ((immediate == NO && alive && invoked) || (immediate == YES && !alive)))
                        : (immediate == YES && !invoked && gAlertPrompts == alertBefore &&
                           gPanelPrompts == panelBefore);
        check(s->name, "late_answer", late);
    } else if (s->op == QUIT) {
        scheduleTerminate();
        pumpUntil(
            ^BOOL {
                return promptsAnswered(s, alertDoneBefore, panelDoneBefore) &&
                       (s->terminate <= 0 || gAppDelegate->terminateCalls >= s->terminate);
            },
            kWaitSeconds);
        waitForIdle();
    } else if (s->op == LATER_NO || s->op == LATER_YES) {
        gLaterReplyYes = s->op == LATER_YES;
        gChildWriteMarker = gLaterReplyYes;
        gAppDelegate->reply = NSTerminateLater;
        scheduleTerminate();
        if (gLaterReplyYes) {
            pumpUntil(
                ^BOOL {
                    return gAppDelegate->willTerminateCalled;
                },
                kWaitSeconds);
            return;
        }
        pumpUntil(
            ^BOOL {
                return promptsAnswered(s, alertDoneBefore, panelDoneBefore) &&
                       gAppDelegate->terminateCalls >= 1 && gAppDelegate->laterReplySent;
            },
            kWaitSeconds);
        waitForIdle();
        check(s->name, "later_state",
              gAppDelegate->laterReplySent && !gAppDelegate->willTerminateCalled);
    } else {
        [windows[0] performClose:nil];
        BOOL wantOpen = (s->flags & S_OPEN) != 0;
        NSWindow *initialWindow = windows[0];
        TCDocument *initialDoc = docs[0];
        pumpUntil(
            ^BOOL {
                if (!promptsAnswered(s, alertDoneBefore, panelDoneBefore))
                    return NO;
                if (s->op == CUST && spy->calls < s->callbacks)
                    return NO;
                BOOL open = [initialWindow isVisible] && docIsOpen(initialDoc);
                return open == wantOpen;
            },
            kWaitSeconds);
        waitForIdle();
    }
    BOOL state = YES, text = YES;
    for (int i = 0; i < s->docs; i++) {
        TCDocument *doc = docs[i];
        BOOL isOpen = [windows[i] isVisible] && docIsOpen(doc);
        state = state && (((s->flags & S_OPEN) != 0) == isOpen) &&
                (s->edited < 0 || (int)[doc isDocumentEdited] == s->edited) &&
                (s->file == F_NONE ||
                 fileHasText(doc->_path, s->file == F_EDIT ? @"edited text" : @"ORIGINAL"));
        text = text && [doc->_text isEqualToString:@"edited text"];
    }
    check(s->name, "state", state && text);
    check(s->name, "prompts",
          (s->alerts < 0 || gAlertPrompts - alertBefore == s->alerts) &&
              gPanelPrompts - panelBefore == s->panels);
    if (s->callbacks >= 0) {
        BOOL callbacks =
            s->op == CUST
                ? (spy->calls == s->callbacks && spy->promptsWhenCalled == gAlertPrompts)
                : (spy->calls == s->callbacks && spy->document == docs[0] &&
                   spy->shouldClose == ((s->flags & S_CALLBACK) != 0) && spy->contextInfo == ctx);
        check(s->name, "callback", callbacks);
    }
    if (s->review >= 0 || s->terminate >= 0) {
        BOOL quit = (s->review < 0 || gReviewAlertSeen == (s->review != 0)) &&
                    (s->terminate < 0 || gAppDelegate->terminateCalls == s->terminate);
        check(s->name, "quit", quit);
    }
    for (int i = 0; i < s->docs; i++) {
        if (docIsOpen(docs[i])) {
            [docs[i] updateChangeCount:NSChangeCleared];
            [docs[i] close];
        }
    }
    for (NSString *path in gTempPaths)
        [[NSFileManager defaultManager] removeItemAtPath:path error:nil];
}

/* ---- Entry and runner ---- */
static void resetScenarioState(void) {
    gFail = 0;
    gAlertPrompts = gPanelPrompts = gAlertAnswered = gPanelAnswered = 0;
    gReviewAlertSeen = NO;
    gLaterReplyYes = NO;
    gChildWriteMarker = NO;
    [gSeenWindows removeAllObjects];
    [gTempPaths removeAllObjects];
    if (gAppDelegate != nil) {
        gAppDelegate->calls = 0;
        gAppDelegate->promptsWhenCalled = 0;
        gAppDelegate->terminateCalls = 0;
        gAppDelegate->document = nil;
        gAppDelegate->reply = NSTerminateCancel;
        gAppDelegate->shouldClose = NO;
        gAppDelegate->laterReplySent = NO;
        gAppDelegate->willTerminateCalled = NO;
        gAppDelegate->scheduled = NO;
        gAppDelegate->contextInfo = NULL;
    }
}

int main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "--scenario") == 0) {
        alarm(10);
        for (size_t i = 0; i < sizeof(kScenarios) / sizeof(kScenarios[0]); i++) {
            if (strcmp(kScenarios[i].name, argv[2]) == 0) {
                @autoreleasepool {
                    setupCommon();
                    if (kScenarios[i].op != NODOC)
                        setupAppOnly();
                    runScenarioRow(&kScenarios[i]);
                }
                return gFail == 0 ? 0 : 1;
            }
        }
        return 3;
    }
    uint32_t size = 0;
    _NSGetExecutablePath(NULL, &size);
    char *self = malloc(size + 1);
    if (self == NULL || _NSGetExecutablePath(self, &size) != 0)
        return 2;
    setupCommon();
    BOOL appStarted = NO;
    int fails = 0;
    for (size_t i = 0; i < sizeof(kScenarios) / sizeof(kScenarios[0]); i++) {
        const Scenario *s = &kScenarios[i];
        int ok = 0;
        if (s->op == LATER_YES) {
            char *args[] = {self, (char *)"--scenario", (char *)s->name, NULL};
            pid_t pid = 0;
            int rc = posix_spawn(&pid, self, NULL, NULL, args, environ);
            if (rc == 0) {
                int status = 0;
                if (waitpid(pid, &status, 0) == pid && WIFEXITED(status) &&
                    WEXITSTATUS(status) == 0)
                    ok = 1;
                char marker[128];
                snprintf(marker, sizeof(marker), "/tmp/eden-doc-close-later-yes-%d", (int)pid);
                if (access(marker, F_OK) != 0)
                    ok = 0;
                unlink(marker);
            }
        } else {
            if (s->op != NODOC && !appStarted) {
                setupAppOnly();
                appStarted = YES;
            }
            resetScenarioState();
            @autoreleasepool {
                runScenarioRow(s);
            }
            ok = gFail == 0;
        }
        printf("CHECK scenario_%s: %d\n", s->name, ok);
        fflush(stdout);
        if (!ok)
            fails++;
    }
    free(self);
    printf("FAILS=%d\n", fails);
    printf("APPKIT-DOCUMENT-CLOSE-CANCEL-PROBE-DONE\n");
    return fails == 0 ? 0 : 1;
}
