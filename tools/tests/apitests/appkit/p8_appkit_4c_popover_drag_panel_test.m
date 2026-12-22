/* SPDX-License-Identifier: MPL-2.0
 * p8_appkit_4c_popover_drag_panel_test.m -- Strictly macOS-clean parity probe
 * for P8-APPKIT-4c:
 *   1. NSPopover enums, constants, properties, delegate lifecycle & close veto
 *   2. NSDraggingSession, NSDraggingFormation, NSDraggingItem,
 *      NSDraggingImageComponent, NSFilePromiseProvider & NSFilePromiseReceiver
 *      (including async NSOperationQueue file delivery to /tmp with zero TCC)
 *   3. NSOpenPanel & NSSavePanel allowedContentTypes (UTType) <->
 *      allowedFileTypes bridging, accessoryViewDisclosed & showsTagField
 *
 * Emits deterministic `CHECK <key>: <val>` lines for tools/tests/diff-oracle.sh
 * and ends with `PROBE_DONE FAILS=<n>`.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int gFails = 0;

static void check_str(const char *key, const char *val) {
    printf("CHECK %s: %s\n", key, val ? val : "(null)");
}

static void check_int(const char *key, long long val) {
    printf("CHECK %s: %lld\n", key, val);
}

static void check_dbl(const char *key, double val) {
    printf("CHECK %s: %.2f\n", key, val);
}

static void assert_true(int cond, const char *msg) {
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", msg);
        gFails++;
    }
}

@interface P84cPopoverDelegate : NSObject <NSPopoverDelegate> {
    int _willShowCount;
    int _didShowCount;
    int _shouldCloseCount;
    int _willCloseCount;
    int _didCloseCount;
    int _shouldDetachCount;
    int _didDetachCount;
    BOOL _allowClose;
    BOOL _allowDetach;
    NSString *_lastCloseReason;
}
- (int)willShowCount;
- (int)didShowCount;
- (int)shouldCloseCount;
- (int)willCloseCount;
- (int)didCloseCount;
- (int)shouldDetachCount;
- (int)didDetachCount;
- (void)setAllowClose:(BOOL)flag;
- (void)setAllowDetach:(BOOL)flag;
- (NSString *)lastCloseReason;
@end

@implementation P84cPopoverDelegate

- (id)init {
    self = [super init];
    if (self) {
        _allowClose = YES;
        _allowDetach = NO;
    }
    return self;
}

- (void)dealloc {
    [_lastCloseReason release];
    [super dealloc];
}

- (int)willShowCount {
    return _willShowCount;
}
- (int)didShowCount {
    return _didShowCount;
}
- (int)shouldCloseCount {
    return _shouldCloseCount;
}
- (int)willCloseCount {
    return _willCloseCount;
}
- (int)didCloseCount {
    return _didCloseCount;
}
- (int)shouldDetachCount {
    return _shouldDetachCount;
}
- (int)didDetachCount {
    return _didDetachCount;
}
- (void)setAllowClose:(BOOL)flag {
    _allowClose = flag;
}
- (void)setAllowDetach:(BOOL)flag {
    _allowDetach = flag;
}
- (NSString *)lastCloseReason {
    return _lastCloseReason;
}

- (void)popoverWillShow:(NSNotification *)notification {
    (void)notification;
    _willShowCount++;
}

- (void)popoverDidShow:(NSNotification *)notification {
    (void)notification;
    _didShowCount++;
}

- (BOOL)popoverShouldClose:(NSPopover *)popover {
    (void)popover;
    _shouldCloseCount++;
    return _allowClose;
}

- (void)popoverWillClose:(NSNotification *)notification {
    _willCloseCount++;
    NSString *reason = [[notification userInfo] objectForKey:NSPopoverCloseReasonKey];
    [_lastCloseReason release];
    _lastCloseReason = [reason copy];
}

- (void)popoverDidClose:(NSNotification *)notification {
    (void)notification;
    _didCloseCount++;
}

- (BOOL)popoverShouldDetach:(NSPopover *)popover {
    (void)popover;
    _shouldDetachCount++;
    return _allowDetach;
}

- (void)popoverDidDetach:(NSPopover *)popover {
    (void)popover;
    _didDetachCount++;
}

@end

@interface P84cFilePromiseDelegate : NSObject <NSFilePromiseProviderDelegate> {
    NSOperationQueue *_queue;
    int _writeCount;
    BOOL _ranOffMainThread;
}
- (id)initWithQueue:(NSOperationQueue *)queue;
- (int)writeCount;
- (BOOL)ranOffMainThread;
@end

@implementation P84cFilePromiseDelegate

- (id)initWithQueue:(NSOperationQueue *)queue {
    self = [super init];
    if (self) {
        _queue = [queue retain];
    }
    return self;
}

- (void)dealloc {
    [_queue release];
    [super dealloc];
}

- (int)writeCount {
    return _writeCount;
}
- (BOOL)ranOffMainThread {
    return _ranOffMainThread;
}

- (NSOperationQueue *)operationQueueForFilePromiseProvider:
    (NSFilePromiseProvider *)filePromiseProvider {
    (void)filePromiseProvider;
    return _queue;
}

- (NSString *)filePromiseProvider:(NSFilePromiseProvider *)filePromiseProvider
                  fileNameForType:(NSString *)fileType {
    (void)filePromiseProvider;
    (void)fileType;
    return @"eden_promise_payload.txt";
}

- (void)filePromiseProvider:(NSFilePromiseProvider *)filePromiseProvider
          writePromiseToURL:(NSURL *)url
          completionHandler:(void (^)(NSError *errorOrNil))completionHandler {
    (void)filePromiseProvider;
    _writeCount++;
    if (![NSThread isMainThread])
        _ranOffMainThread = YES;
    NSString *payload = @"EdenOS-P8-APPKIT-4c-FilePromise-OK";
    NSError *err = nil;
    [payload writeToURL:url atomically:YES encoding:NSUTF8StringEncoding error:&err];
    if (completionHandler != nil)
        completionHandler(err);
}

@end

@interface P84cDragSource : NSObject <NSDraggingSource> {
    int _maskCalls;
    int _willBeginCalls;
    BOOL _sawNonNilSession;
}
- (int)maskCalls;
- (int)willBeginCalls;
- (BOOL)sawNonNilSession;
@end

@implementation P84cDragSource

- (int)maskCalls {
    return _maskCalls;
}
- (int)willBeginCalls {
    return _willBeginCalls;
}
- (BOOL)sawNonNilSession {
    return _sawNonNilSession;
}

- (NSDragOperation)draggingSession:(NSDraggingSession *)session
    sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
    (void)context;
    _maskCalls++;
    if (session != nil)
        _sawNonNilSession = YES;
    return NSDragOperationCopy | NSDragOperationMove;
}

- (void)draggingSession:(NSDraggingSession *)session willBeginAtPoint:(NSPoint)screenPoint {
    (void)session;
    (void)screenPoint;
    _willBeginCalls++;
}

@end

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    /* ------------------------------------------------------------------ *
     * 1. Exact Apple SDK enum & constant parity                           *
     * ------------------------------------------------------------------ */
    check_int("enum_popover_behavior_app", (long long)NSPopoverBehaviorApplicationDefined);
    check_int("enum_popover_behavior_transient", (long long)NSPopoverBehaviorTransient);
    check_int("enum_popover_behavior_semitransient", (long long)NSPopoverBehaviorSemitransient);
    check_str("const_popover_close_reason_key", [NSPopoverCloseReasonKey UTF8String]);
    check_str("const_popover_close_reason_std", [NSPopoverCloseReasonStandard UTF8String]);
    check_str("const_popover_close_reason_detach", [NSPopoverCloseReasonDetachToWindow UTF8String]);
    check_str("const_popover_notif_will_show", [NSPopoverWillShowNotification UTF8String]);
    check_str("const_popover_notif_did_show", [NSPopoverDidShowNotification UTF8String]);
    check_str("const_popover_notif_will_close", [NSPopoverWillCloseNotification UTF8String]);
    check_str("const_popover_notif_did_close", [NSPopoverDidCloseNotification UTF8String]);

    check_int("enum_drag_formation_default", (long long)NSDraggingFormationDefault);
    check_int("enum_drag_formation_none", (long long)NSDraggingFormationNone);
    check_int("enum_drag_formation_pile", (long long)NSDraggingFormationPile);
    check_int("enum_drag_formation_list", (long long)NSDraggingFormationList);
    check_int("enum_drag_formation_stack", (long long)NSDraggingFormationStack);
    check_int("enum_drag_ctx_outside", (long long)NSDraggingContextOutsideApplication);
    check_int("enum_drag_ctx_within", (long long)NSDraggingContextWithinApplication);
    check_int("enum_drag_enum_concurrent", (long long)NSDraggingItemEnumerationConcurrent);
    check_int("enum_drag_enum_clear", (long long)NSDraggingItemEnumerationClearNonenumeratedImages);
    check_str("const_drag_comp_icon", [NSDraggingImageComponentIconKey UTF8String]);
    check_str("const_drag_comp_label", [NSDraggingImageComponentLabelKey UTF8String]);

    /* ------------------------------------------------------------------ *
     * 2. NSPopover properties, behavior & delegate selectors              *
     * ------------------------------------------------------------------ */
    NSPopover *pop = [[[NSPopover alloc] init] autorelease];
    check_int("pop_default_behavior", (long long)[pop behavior]);
    check_int("pop_default_animates", [pop animates] ? 1 : 0);
    check_int("pop_default_shown", [pop isShown] ? 1 : 0);
    check_int("pop_default_detached", [pop isDetached] ? 1 : 0);

    [pop setBehavior:NSPopoverBehaviorTransient];
    check_int("pop_set_transient", (long long)[pop behavior]);
    [pop setBehavior:NSPopoverBehaviorSemitransient];
    check_int("pop_set_semitransient", (long long)[pop behavior]);
    [pop setAnimates:NO];
    check_int("pop_set_animates_no", [pop animates] ? 1 : 0);
    [pop setContentSize:NSMakeSize(260.0, 180.0)];
    check_dbl("pop_content_w", [pop contentSize].width);
    check_dbl("pop_content_h", [pop contentSize].height);
    check_dbl("pop_default_pos_x", [pop positioningRect].origin.x);
    check_dbl("pop_default_pos_w", [pop positioningRect].size.width);
    check_int("sel_pop_set_pos_rect",
              [NSPopover instancesRespondToSelector:@selector(setPositioningRect:)] ? 1 : 0);

    NSViewController *popVC = [[[NSViewController alloc] init] autorelease];
    NSView *popContent =
        [[[NSView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 260.0, 180.0)] autorelease];
    [popVC setView:popContent];
    [popVC setTitle:@"Inspector Popover"];
    [pop setContentViewController:popVC];
    check_int("pop_has_vc", [pop contentViewController] == popVC ? 1 : 0);

    P84cPopoverDelegate *popDel = [[[P84cPopoverDelegate alloc] init] autorelease];
    [pop setDelegate:popDel];
    check_int("pop_delegate_set", [pop delegate] == popDel ? 1 : 0);

    /* ------------------------------------------------------------------ *
     * 3. NSDraggingImageComponent, NSDraggingItem & NSFilePromiseProvider *
     * ------------------------------------------------------------------ */
    NSDraggingImageComponent *comp =
        [NSDraggingImageComponent draggingImageComponentWithKey:NSDraggingImageComponentIconKey];
    [comp setFrame:NSMakeRect(2.0, 4.0, 48.0, 48.0)];
    check_str("drag_comp_key", [[comp key] UTF8String]);
    check_dbl("drag_comp_w", [comp frame].size.width);
    check_dbl("drag_comp_h", [comp frame].size.height);

    NSDraggingImageComponent *lblComp =
        [NSDraggingImageComponent draggingImageComponentWithKey:NSDraggingImageComponentLabelKey];
    check_str("drag_lbl_comp_key", [[lblComp key] UTF8String]);

    NSPasteboardItem *pbItem = [[[NSPasteboardItem alloc] init] autorelease];
    [pbItem setString:@"Hello Drag" forType:NSPasteboardTypeString];
    NSDraggingItem *dragItem =
        [[[NSDraggingItem alloc] initWithPasteboardWriter:pbItem] autorelease];
    [dragItem setDraggingFrame:NSMakeRect(10.0, 20.0, 120.0, 32.0) contents:nil];
    check_int("drag_item_has_writer", [dragItem item] == pbItem ? 1 : 0);
    check_dbl("drag_item_frame_x", [dragItem draggingFrame].origin.x);
    check_dbl("drag_item_frame_w", [dragItem draggingFrame].size.width);
    check_dbl("drag_item_frame_h", [dragItem draggingFrame].size.height);

    /* NSDraggingSession & NSView dragging selector ABI */
    check_int(
        "sel_view_begin_drag",
        [NSView instancesRespondToSelector:@selector(beginDraggingSessionWithItems:event:source:)]
            ? 1
            : 0);
    check_int("sel_sess_formation",
              [NSDraggingSession instancesRespondToSelector:@selector(draggingFormation)] ? 1 : 0);
    check_int("sel_sess_set_formation",
              [NSDraggingSession instancesRespondToSelector:@selector(setDraggingFormation:)] ? 1
                                                                                              : 0);
    check_int("sel_sess_animates",
              [NSDraggingSession
                  instancesRespondToSelector:@selector(animatesToStartingPositionsOnCancelOrFail)]
                  ? 1
                  : 0);
    check_int("sel_sess_leader",
              [NSDraggingSession instancesRespondToSelector:@selector(draggingLeaderIndex)] ? 1
                                                                                            : 0);
    check_int("sel_sess_pb",
              [NSDraggingSession instancesRespondToSelector:@selector(draggingPasteboard)] ? 1 : 0);
    check_int("sel_sess_seq",
              [NSDraggingSession instancesRespondToSelector:@selector(draggingSequenceNumber)] ? 1
                                                                                               : 0);
    check_int("sel_sess_enum",
              [NSDraggingSession
                  instancesRespondToSelector:@selector(enumerateDraggingItemsWithOptions:forView:
                                                       classes:searchOptions:usingBlock:)]
                  ? 1
                  : 0);

    /* NSFilePromiseProvider & async NSOperationQueue delivery to /tmp */
    NSOperationQueue *promiseQueue = [[[NSOperationQueue alloc] init] autorelease];
    P84cFilePromiseDelegate *fpDel =
        [[[P84cFilePromiseDelegate alloc] initWithQueue:promiseQueue] autorelease];
    NSFilePromiseProvider *provider = [[[NSFilePromiseProvider alloc] init] autorelease];
    [provider setDelegate:fpDel];
    [provider setUserInfo:@"meta-4c"];
    check_int("fp_provider_nonnull", provider != nil ? 1 : 0);
    check_int("fp_provider_delegate", [provider delegate] == fpDel ? 1 : 0);
    check_str("fp_provider_userinfo", [(NSString *)[provider userInfo] UTF8String]);
    check_int("fp_receiver_has_readable",
              [[NSFilePromiseReceiver readableDraggedTypes] count] > 0 ? 1 : 0);

    /* Exercise async background NSOperationQueue file promise delivery to /tmp */
    NSString *tmpDir = [NSString stringWithFormat:@"/tmp/p8_4c_fp_%d", (int)getpid()];
    [[NSFileManager defaultManager] createDirectoryAtPath:tmpDir
                              withIntermediateDirectories:YES
                                               attributes:nil
                                                    error:NULL];
    NSString *fname = [fpDel filePromiseProvider:provider
                                 fileNameForType:UTTypePlainText.identifier];
    NSURL *destURL = [[NSURL fileURLWithPath:tmpDir
                                 isDirectory:YES] URLByAppendingPathComponent:fname];
    NSCondition *cond = [[[NSCondition alloc] init] autorelease];
    __block BOOL promiseDone = NO;
    __block NSError *promiseErr = nil;
    NSOperationQueue *q = [fpDel operationQueueForFilePromiseProvider:provider];
    [q addOperationWithBlock:^{
        [fpDel filePromiseProvider:provider
                 writePromiseToURL:destURL
                 completionHandler:^(NSError *err) {
                     [cond lock];
                     promiseErr = [err retain];
                     promiseDone = YES;
                     [cond signal];
                     [cond unlock];
                 }];
    }];
    [cond lock];
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:30.0];
    while (!promiseDone) {
        if (![cond waitUntilDate:deadline])
            break;
    }
    [cond unlock];
    [q waitUntilAllOperationsAreFinished];
    NSString *readBack = [NSString stringWithContentsOfURL:destURL
                                                  encoding:NSUTF8StringEncoding
                                                     error:NULL];
    check_int("fp_async_done", promiseDone ? 1 : 0);
    check_int("fp_async_no_err", promiseErr == nil ? 1 : 0);
    check_int("fp_async_off_main", [fpDel ranOffMainThread] ? 1 : 0);
    check_int("fp_async_write_count", [fpDel writeCount]);
    check_str("fp_async_payload", readBack ? [readBack UTF8String] : "(missing)");
    assert_true(promiseDone && promiseErr == nil &&
                    [readBack isEqualToString:@"EdenOS-P8-APPKIT-4c-FilePromise-OK"],
                "async NSFilePromiseProvider delivery to /tmp");
    [promiseErr release];
    [[NSFileManager defaultManager] removeItemAtPath:tmpDir error:NULL];

    /* ------------------------------------------------------------------ *
     * 4. Modern NSOpenPanel / NSSavePanel ABI & UTType parity             *
     * ------------------------------------------------------------------ */
    check_int("sel_save_allowed_ct",
              [NSSavePanel instancesRespondToSelector:@selector(allowedContentTypes)] ? 1 : 0);
    check_int("sel_save_set_allowed_ct",
              [NSSavePanel instancesRespondToSelector:@selector(setAllowedContentTypes:)] ? 1 : 0);
    check_int("sel_save_shows_tag",
              [NSSavePanel instancesRespondToSelector:@selector(showsTagField)] ? 1 : 0);
    check_int("sel_save_set_shows_tag",
              [NSSavePanel instancesRespondToSelector:@selector(setShowsTagField:)] ? 1 : 0);
    check_int("sel_save_tag_names",
              [NSSavePanel instancesRespondToSelector:@selector(tagNames)] ? 1 : 0);
    check_int("sel_open_acc_disclosed",
              [NSOpenPanel instancesRespondToSelector:@selector(isAccessoryViewDisclosed)] ? 1 : 0);
    check_int("sel_open_set_acc_disclosed",
              [NSOpenPanel instancesRespondToSelector:@selector(setAccessoryViewDisclosed:)] ? 1
                                                                                             : 0);
    check_str("ut_plain_text_id", [UTTypePlainText.identifier UTF8String]);
    check_str("ut_plain_text_ext", [UTTypePlainText.preferredFilenameExtension UTF8String]);
    check_str("ut_png_id", [UTTypePNG.identifier UTF8String]);
    check_str("ut_png_ext", [UTTypePNG.preferredFilenameExtension UTF8String]);

    /* ------------------------------------------------------------------ *
     * 5. Live in-process runtime tests (skipped only when macOS CLI       *
     *    sandbox blocks Powerbox/WindowServer XPC via P8_4C_SKIP_XPC=1)   *
     * ------------------------------------------------------------------ */
    if (getenv("P8_4C_SKIP_XPC") == NULL) {
        /* 5a. NSPopover show, edge-flip, transient close veto, and close */
        NSWindow *hostWin = [[[NSWindow alloc]
            initWithContentRect:NSMakeRect(10.0, 10.0, 300.0, 200.0)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:NO] autorelease];
        NSView *anchorView =
            [[[NSView alloc] initWithFrame:NSMakeRect(4.0, 4.0, 40.0, 24.0)] autorelease];
        [[hostWin contentView] addSubview:anchorView];
        [hostWin orderFront:nil];

        [popDel setAllowClose:NO];
        [pop showRelativeToRect:[anchorView bounds] ofView:anchorView preferredEdge:NSMinYEdge];
        check_int("live_pop_shown", [pop isShown] ? 1 : 0);
        check_int("live_pop_will_show", [popDel willShowCount]);
        check_int("live_pop_did_show", [popDel didShowCount]);
        assert_true([pop isShown] && [popDel willShowCount] == 1 && [popDel didShowCount] == 1,
                    "popover show lifecycle");

        [pop performClose:nil];
        check_int("live_pop_vetoed_still_shown", [pop isShown] ? 1 : 0);
        check_int("live_pop_should_close_calls", [popDel shouldCloseCount]);
        assert_true([pop isShown] && [popDel shouldCloseCount] == 1, "popoverShouldClose veto");

        [popDel setAllowClose:YES];
        [pop performClose:nil];
        check_int("live_pop_closed", [pop isShown] ? 0 : 1);
        check_int("live_pop_will_close", [popDel willCloseCount]);
        check_int("live_pop_did_close", [popDel didCloseCount]);
        check_str("live_pop_close_reason", [[popDel lastCloseReason] UTF8String]);
        assert_true(![pop isShown] && [popDel willCloseCount] == 1 && [popDel didCloseCount] == 1,
                    "popover close lifecycle");

        /* 5b. NSView beginDraggingSessionWithItems:event:source: */
        P84cDragSource *dragSrc = [[[P84cDragSource alloc] init] autorelease];
        NSEvent *dragEvt = [NSEvent mouseEventWithType:NSLeftMouseDragged
                                              location:NSMakePoint(12.0, 12.0)
                                         modifierFlags:0
                                             timestamp:0.0
                                          windowNumber:0
                                               context:nil
                                           eventNumber:1
                                            clickCount:1
                                              pressure:1.0];
        NSDraggingSession *sess =
            [anchorView beginDraggingSessionWithItems:[NSArray arrayWithObject:dragItem]
                                                event:dragEvt
                                               source:dragSrc];
        check_int("live_drag_sess_nonnull", sess != nil ? 1 : 0);
        check_int("live_drag_sess_default_formation", (long long)[sess draggingFormation]);
        check_int("live_drag_sess_default_animates",
                  [sess animatesToStartingPositionsOnCancelOrFail] ? 1 : 0);
        check_int("live_drag_sess_seq_pos", [sess draggingSequenceNumber] > 0 ? 1 : 0);
        check_int("live_drag_sess_pb_nonnull", [sess draggingPasteboard] != nil ? 1 : 0);
        check_int("live_drag_src_mask_called", [dragSrc maskCalls] >= 1 ? 1 : 0);
        check_int("live_drag_src_saw_sess", [dragSrc sawNonNilSession] ? 1 : 0);
        check_int("live_drag_src_will_begin", [dragSrc willBeginCalls] == 1 ? 1 : 0);
        [sess setDraggingFormation:NSDraggingFormationStack];
        [sess setAnimatesToStartingPositionsOnCancelOrFail:NO];
        check_int("live_drag_sess_set_formation", (long long)[sess draggingFormation]);
        check_int("live_drag_sess_set_animates",
                  [sess animatesToStartingPositionsOnCancelOrFail] ? 1 : 0);
        __block NSInteger enumCount = 0;
        [sess enumerateDraggingItemsWithOptions:0
                                        forView:anchorView
                                        classes:[NSArray arrayWithObject:[NSPasteboardItem class]]
                                  searchOptions:[NSDictionary dictionary]
                                     usingBlock:^(NSDraggingItem *di, NSInteger idx, BOOL *stop) {
                                         (void)di;
                                         (void)idx;
                                         (void)stop;
                                         enumCount++;
                                     }];
        check_int("live_drag_sess_enum_count", (long long)enumCount);
        assert_true(sess != nil && [sess draggingFormation] == NSDraggingFormationStack &&
                        ![sess animatesToStartingPositionsOnCancelOrFail] && enumCount == 1 &&
                        [dragSrc sawNonNilSession],
                    "NSDraggingSession live creation, formation, and enumeration");

        /* 5c. NSSavePanel & NSOpenPanel allowedContentTypes / tags / disclosed */
        NSSavePanel *sp = [NSSavePanel savePanel];
        check_int("live_sp_default_ct_count", (long long)[[sp allowedContentTypes] count]);
        check_int("live_sp_default_ft_nil", [sp allowedFileTypes] == nil ? 1 : 0);
        check_int("live_sp_default_shows_tag", [sp showsTagField] ? 1 : 0);
        check_int("live_sp_default_tags_nonnull", [sp tagNames] != nil ? 1 : 0);
        [sp setTagNames:[NSArray arrayWithObjects:@"Work", @"Eden", nil]];
        check_int("live_sp_tags_count", (long long)[[sp tagNames] count]);
        [sp setShowsTagField:NO];
        check_int("live_sp_tags_nil_when_hidden", [sp tagNames] == nil ? 1 : 0);

        [sp setAllowedContentTypes:[NSArray arrayWithObjects:UTTypePNG, UTTypePlainText, nil]];
        check_int("live_sp_ct_count", (long long)[[sp allowedContentTypes] count]);
        check_int("live_sp_bridged_ft_count", (long long)[[sp allowedFileTypes] count]);
        check_str("live_sp_bridged_ft0", [[[sp allowedFileTypes] objectAtIndex:0] UTF8String]);
        check_str("live_sp_bridged_ft1", [[[sp allowedFileTypes] objectAtIndex:1] UTF8String]);
        [sp setAllowedContentTypes:[NSArray array]];
        check_int("live_sp_ct_empty_ft_nil", [sp allowedFileTypes] == nil ? 1 : 0);
        assert_true([[sp allowedContentTypes] count] == 0 && [sp allowedFileTypes] == nil,
                    "NSSavePanel allowedContentTypes bridging");

        NSOpenPanel *op = [NSOpenPanel openPanel];
        check_int("live_op_default_disclosed", [op isAccessoryViewDisclosed] ? 1 : 0);
        [op setAccessoryViewDisclosed:YES];
        check_int("live_op_set_disclosed", [op isAccessoryViewDisclosed] ? 1 : 0);
        [op setAllowedFileTypes:[NSArray arrayWithObjects:@"txt", @"png", nil]];
        check_int("live_op_ft_to_ct_count", (long long)[[op allowedContentTypes] count]);
        UTType *ct0 = [[op allowedContentTypes] objectAtIndex:0];
        UTType *ct1 = [[op allowedContentTypes] objectAtIndex:1];
        check_str("live_op_ft_to_ct0", [[ct0 identifier] UTF8String]);
        check_str("live_op_ft_to_ct1", [[ct1 identifier] UTF8String]);
        assert_true([op isAccessoryViewDisclosed] && [[op allowedContentTypes] count] == 2 &&
                        [[ct0 identifier] isEqualToString:@"public.plain-text"] &&
                        [[ct1 identifier] isEqualToString:@"public.png"],
                    "NSOpenPanel accessoryViewDisclosed and allowedFileTypes->allowedContentTypes");
    }

    printf("PROBE_DONE FAILS=%d\n", gFails);
    [pool drain];
    return gFails ? 1 : 0;
}
