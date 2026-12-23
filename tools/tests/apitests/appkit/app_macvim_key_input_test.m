/* SPDX-License-Identifier: MPL-2.0 */
/* app_macvim_key_input_test.m
 * Differential AppKit oracle for APP-MACVIM-5:
 *   - NSWindow firstResponder + NSKeyDown routing + NSTextInputContext activation
 *   - NSView -inputContext contract (nil unless conforming to NSTextInputClient)
 *   - NSResponder -interpretKeyEvents: dispatch for printable text, Escape
 *     (cancelOperation:), Return/Tab/BackTab/Backspace, arrows (+Shift),
 *     navigation/delete function keys, Emacs Ctrl bindings, unbound Ctrl -> noop:,
 *     legacy insertText:-only views, and plain NSView responders.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;

static void check_eq_int(const char *name, long got, long want) {
    if (got == want) {
        printf("CHECK %s: PASS (%ld)\n", name, got);
    } else {
        printf("FAIL: %s got=%ld want=%ld\n", name, got, want);
        g_fails++;
    }
}

static void check_eq_str(const char *name, const char *got, const char *want) {
    if (got != NULL && want != NULL && strcmp(got, want) == 0) {
        printf("CHECK %s: PASS (%s)\n", name, got);
    } else {
        printf("FAIL: %s got=%s want=%s\n", name, got ? got : "(null)", want ? want : "(null)");
        g_fails++;
    }
}

@interface PlainKeyView : NSView {
    NSMutableArray *_log;
}
- (NSArray *)log;
- (void)clearLog;
@end

@implementation PlainKeyView
- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        _log = [[NSMutableArray alloc] init];
    }
    return self;
}
- (void)dealloc {
    [_log release];
    [super dealloc];
}
- (BOOL)acceptsFirstResponder {
    return YES;
}
- (void)doCommandBySelector:(SEL)sel {
    [_log addObject:[NSString stringWithFormat:@"cmd:%s", sel ? sel_getName(sel) : "NULL"]];
}
- (NSArray *)log {
    return _log;
}
- (void)clearLog {
    [_log removeAllObjects];
}
@end

@interface LegacyKeyView : NSView {
    NSMutableArray *_log;
}
- (NSArray *)log;
- (void)clearLog;
@end

@implementation LegacyKeyView
- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        _log = [[NSMutableArray alloc] init];
    }
    return self;
}
- (void)dealloc {
    [_log release];
    [super dealloc];
}
- (BOOL)acceptsFirstResponder {
    return YES;
}
- (void)insertText:(id)string {
    NSString *s = [string isKindOfClass:[NSAttributedString class]] ? [string string] : string;
    [_log addObject:[NSString stringWithFormat:@"legacy:%@", s]];
}
- (void)doCommandBySelector:(SEL)sel {
    [_log addObject:[NSString stringWithFormat:@"cmd:%s", sel ? sel_getName(sel) : "NULL"]];
}
- (NSArray *)log {
    return _log;
}
- (void)clearLog {
    [_log removeAllObjects];
}
@end

@interface ClientKeyView : NSView <NSTextInputClient> {
    NSMutableArray *_log;
}
- (NSArray *)log;
- (void)clearLog;
@end

@implementation ClientKeyView
- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        _log = [[NSMutableArray alloc] init];
    }
    return self;
}
- (void)dealloc {
    [_log release];
    [super dealloc];
}
- (BOOL)acceptsFirstResponder {
    return YES;
}
- (void)keyDown:(NSEvent *)event {
    [self interpretKeyEvents:[NSArray arrayWithObject:event]];
}
- (void)insertText:(id)string replacementRange:(NSRange)replacementRange {
    NSString *s = [string isKindOfClass:[NSAttributedString class]] ? [string string] : string;
    int isNotFound =
        (replacementRange.location == NSNotFound && replacementRange.length == 0) ? 1 : 0;
    [_log addObject:[NSString stringWithFormat:@"ins:%@:nf=%d", s, isNotFound]];
}
- (void)doCommandBySelector:(SEL)sel {
    [_log addObject:[NSString stringWithFormat:@"cmd:%s", sel ? sel_getName(sel) : "NULL"]];
}
- (void)setMarkedText:(id)string
        selectedRange:(NSRange)selectedRange
     replacementRange:(NSRange)replacementRange {
}
- (void)unmarkText {
}
- (NSRange)selectedRange {
    return NSMakeRange(0, 0);
}
- (NSRange)markedRange {
    return NSMakeRange(NSNotFound, 0);
}
- (BOOL)hasMarkedText {
    return NO;
}
- (NSAttributedString *)attributedSubstringForProposedRange:(NSRange)range
                                                actualRange:(NSRangePointer)actualRange {
    return nil;
}
- (NSArray<NSAttributedStringKey> *)validAttributesForMarkedText {
    return [NSArray array];
}
- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actualRange {
    return NSZeroRect;
}
- (NSUInteger)characterIndexForPoint:(NSPoint)point {
    return 0;
}
- (NSArray *)log {
    return _log;
}
- (void)clearLog {
    [_log removeAllObjects];
}
@end

static NSEvent *mk_key(NSWindow *win, NSString *ch, NSString *ig, NSEventModifierFlags mods,
                       unsigned short kc) {
    return [NSEvent keyEventWithType:NSEventTypeKeyDown
                            location:NSZeroPoint
                       modifierFlags:mods
                           timestamp:0
                        windowNumber:win ? [win windowNumber] : 0
                             context:nil
                          characters:ch
         charactersIgnoringModifiers:ig
                           isARepeat:NO
                             keyCode:kc];
}

static NSString *unichar_str(unichar u) {
    return [NSString stringWithCharacters:&u length:1];
}

static void verify_client_key(ClientKeyView *v, NSWindow *win, const char *name, NSString *ch,
                              NSString *ig, NSEventModifierFlags mods, unsigned short kc,
                              const char *want) {
    [v clearLog];
    NSEvent *ev = mk_key(win, ch, ig, mods, kc);
    [win sendEvent:ev];
    NSString *joined = [[v log] componentsJoinedByString:@","];
    check_eq_str(name, [joined UTF8String], want);
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    NSWindow *win =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 400, 300)
                                    styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];

    PlainKeyView *pv = [[PlainKeyView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    LegacyKeyView *lv = [[LegacyKeyView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    ClientKeyView *cv = [[ClientKeyView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    [[win contentView] addSubview:pv];
    [[win contentView] addSubview:lv];
    [[win contentView] addSubview:cv];

    /* 1. inputContext contract */
    check_eq_int("input_context_plain_nil", [pv inputContext] == nil ? 1 : 0, 1);
    check_eq_int("input_context_legacy_nil", [lv inputContext] == nil ? 1 : 0, 1);
    NSTextInputContext *ctx = [cv inputContext];
    check_eq_int("input_context_client_nonnil", ctx != nil ? 1 : 0, 1);
    check_eq_int("input_context_client_matches", [ctx client] == cv ? 1 : 0, 1);

    /* 2. makeFirstResponder + reset to window on nil */
    BOOL made = [win makeFirstResponder:cv];
    check_eq_int("make_first_responder_client", made ? 1 : 0, 1);
    check_eq_int("first_responder_is_client", [win firstResponder] == cv ? 1 : 0, 1);

    /* 3. NSWindow sendEvent -> ClientKeyView keyDown -> interpretKeyEvents */
    verify_client_key(cv, win, "key_printable_o", @"o", @"o", 0, 31, "ins:o:nf=1");
    verify_client_key(cv, win, "key_printable_colon", @":", @";", NSEventModifierFlagShift, 41,
                      "ins:::nf=1");
    verify_client_key(cv, win, "key_return", @"\r", @"\r", 0, 36, "cmd:insertNewline:");
    verify_client_key(cv, win, "key_newline", @"\n", @"\n", 0, 36, "cmd:insertNewline:");
    verify_client_key(cv, win, "key_tab", @"\t", @"\t", 0, 48, "cmd:insertTab:");
    verify_client_key(cv, win, "key_backtab", @"\x19", @"\x19", NSEventModifierFlagShift, 48,
                      "cmd:insertBacktab:");
    verify_client_key(cv, win, "key_backspace", @"\x7f", @"\x7f", 0, 51, "cmd:deleteBackward:");
    verify_client_key(cv, win, "key_escape", @"\x1b", @"\x1b", 0, 53, "cmd:cancelOperation:");

    /* 4. Arrow + Shift+Arrow + Navigation + Forward Delete */
    verify_client_key(cv, win, "key_up", unichar_str(NSUpArrowFunctionKey),
                      unichar_str(NSUpArrowFunctionKey), 0, 126, "cmd:moveUp:");
    verify_client_key(cv, win, "key_down", unichar_str(NSDownArrowFunctionKey),
                      unichar_str(NSDownArrowFunctionKey), 0, 125, "cmd:moveDown:");
    verify_client_key(cv, win, "key_left", unichar_str(NSLeftArrowFunctionKey),
                      unichar_str(NSLeftArrowFunctionKey), 0, 123, "cmd:moveLeft:");
    verify_client_key(cv, win, "key_right", unichar_str(NSRightArrowFunctionKey),
                      unichar_str(NSRightArrowFunctionKey), 0, 124, "cmd:moveRight:");
    verify_client_key(cv, win, "key_shift_up", unichar_str(NSUpArrowFunctionKey),
                      unichar_str(NSUpArrowFunctionKey), NSEventModifierFlagShift, 126,
                      "cmd:moveUpAndModifySelection:");
    verify_client_key(cv, win, "key_shift_down", unichar_str(NSDownArrowFunctionKey),
                      unichar_str(NSDownArrowFunctionKey), NSEventModifierFlagShift, 125,
                      "cmd:moveDownAndModifySelection:");
    verify_client_key(cv, win, "key_shift_left", unichar_str(NSLeftArrowFunctionKey),
                      unichar_str(NSLeftArrowFunctionKey), NSEventModifierFlagShift, 123,
                      "cmd:moveLeftAndModifySelection:");
    verify_client_key(cv, win, "key_shift_right", unichar_str(NSRightArrowFunctionKey),
                      unichar_str(NSRightArrowFunctionKey), NSEventModifierFlagShift, 124,
                      "cmd:moveRightAndModifySelection:");
    verify_client_key(cv, win, "key_fwd_delete", unichar_str(NSDeleteFunctionKey),
                      unichar_str(NSDeleteFunctionKey), 0, 117, "cmd:deleteForward:");
    verify_client_key(cv, win, "key_home", unichar_str(NSHomeFunctionKey),
                      unichar_str(NSHomeFunctionKey), 0, 115, "cmd:scrollToBeginningOfDocument:");
    verify_client_key(cv, win, "key_end", unichar_str(NSEndFunctionKey),
                      unichar_str(NSEndFunctionKey), 0, 119, "cmd:scrollToEndOfDocument:");
    verify_client_key(cv, win, "key_page_up", unichar_str(NSPageUpFunctionKey),
                      unichar_str(NSPageUpFunctionKey), 0, 116, "cmd:scrollPageUp:");
    verify_client_key(cv, win, "key_page_down", unichar_str(NSPageDownFunctionKey),
                      unichar_str(NSPageDownFunctionKey), 0, 121, "cmd:scrollPageDown:");

    /* 5. Control keys (Emacs bindings + unbound -> noop:) */
    verify_client_key(cv, win, "key_ctrl_a", @"\x01", @"a", NSEventModifierFlagControl, 0,
                      "cmd:moveToBeginningOfParagraph:");
    verify_client_key(cv, win, "key_ctrl_e", @"\x05", @"e", NSEventModifierFlagControl, 14,
                      "cmd:moveToEndOfParagraph:");
    verify_client_key(cv, win, "key_ctrl_b", @"\x02", @"b", NSEventModifierFlagControl, 11,
                      "cmd:moveBackward:");
    verify_client_key(cv, win, "key_ctrl_f", @"\x06", @"f", NSEventModifierFlagControl, 3,
                      "cmd:moveForward:");
    verify_client_key(cv, win, "key_ctrl_n", @"\x0e", @"n", NSEventModifierFlagControl, 45,
                      "cmd:moveDown:");
    verify_client_key(cv, win, "key_ctrl_p", @"\x10", @"p", NSEventModifierFlagControl, 35,
                      "cmd:moveUp:");
    verify_client_key(cv, win, "key_ctrl_d", @"\x04", @"d", NSEventModifierFlagControl, 2,
                      "cmd:deleteForward:");
    verify_client_key(cv, win, "key_ctrl_h", @"\x08", @"h", NSEventModifierFlagControl, 4,
                      "cmd:deleteBackward:");
    verify_client_key(cv, win, "key_ctrl_k", @"\x0b", @"k", NSEventModifierFlagControl, 40,
                      "cmd:deleteToEndOfParagraph:");
    verify_client_key(cv, win, "key_ctrl_y", @"\x19", @"y", NSEventModifierFlagControl, 16,
                      "cmd:yank:");
    verify_client_key(cv, win, "key_ctrl_c", @"\x03", @"c", NSEventModifierFlagControl, 8,
                      "cmd:noop:");
    verify_client_key(cv, win, "key_ctrl_w", @"\x17", @"w", NSEventModifierFlagControl, 13,
                      "cmd:noop:");
    verify_client_key(cv, win, "key_ctrl_lbracket", @"\x1b", @"[", NSEventModifierFlagControl, 33,
                      "cmd:noop:");

    /* 6. Legacy insertText:-only responder + Plain responder */
    [lv clearLog];
    [lv interpretKeyEvents:[NSArray arrayWithObject:mk_key(win, @"\x1b", @"\x1b", 0, 53)]];
    [lv interpretKeyEvents:[NSArray arrayWithObject:mk_key(win, @"\r", @"\r", 0, 36)]];
    [lv interpretKeyEvents:[NSArray arrayWithObject:mk_key(win, @"a", @"a", 0, 0)]];
    check_eq_str("legacy_view_dispatch", [[[lv log] componentsJoinedByString:@","] UTF8String],
                 "cmd:cancelOperation:,cmd:insertNewline:,legacy:a");

    [pv clearLog];
    [pv interpretKeyEvents:[NSArray arrayWithObject:mk_key(win, @"\x1b", @"\x1b", 0, 53)]];
    check_eq_str("plain_view_escape", [[[pv log] componentsJoinedByString:@","] UTF8String],
                 "cmd:cancelOperation:");

    /* 7. makeFirstResponder:nil resets to window */
    BOOL resetOk = [win makeFirstResponder:nil];
    check_eq_int("make_first_responder_nil_ok", resetOk ? 1 : 0, 1);
    check_eq_int("first_responder_reset_window", [win firstResponder] == win ? 1 : 0, 1);

    [cv release];
    [lv release];
    [pv release];
    [win release];

    printf("FAILS=%d\n", g_fails);
    printf("APP-MACVIM-5-KEY-INPUT-PROBE-DONE\n");
    [pool drain];
    return g_fails == 0 ? 0 : 1;
}
