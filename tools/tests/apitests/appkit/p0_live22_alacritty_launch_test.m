/*
 * SPDX-License-Identifier: MPL-2.0
 * p0_live22_alacritty_launch_test.m
 *
 * Differential AppKit oracle for P0-LIVE-22 (QA-119 — Alacritty 0.17.0 SIGABRT):
 * Verifies that AppKit.framework itself registers the NSTextInputClient ObjC
 * protocol at runtime so dynamically registered NSView subclasses (such as
 * Rust winit/objc2 WinitView, which never emit a static @protocol reference
 * in the app binary) can look up objc_getProtocol("NSTextInputClient"), attach
 * conformance via class_addProtocol, and obtain a non-nil NSTextInputContext
 * with a non-nil selectedKeyboardInputSource from -[NSView inputContext].
 *
 * IMPORTANT: Do NOT reference @protocol(NSTextInputClient) statically in this
 * file; the whole point is to verify AppKit.framework exports it dynamically.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>

static int g_fails = 0;

static void check_int(const char *key, int got, int expected) {
    printf("CHECK %s: %d\n", key, got);
    if (got != expected) {
        fprintf(stderr, "FAIL: %s got=%d expected=%d\n", key, got, expected);
        g_fails++;
    }
}

/* Subclass implementing NSTextInputClient methods WITHOUT protocol conformance */
@interface P0Live22MethodsOnlyView : NSView
@end

@implementation P0Live22MethodsOnlyView
- (BOOL)acceptsFirstResponder {
    return YES;
}
- (void)insertText:(id)string replacementRange:(NSRange)replacementRange {
    (void)string;
    (void)replacementRange;
}
- (void)doCommandBySelector:(SEL)selector {
    (void)selector;
}
- (void)setMarkedText:(id)string
        selectedRange:(NSRange)selectedRange
     replacementRange:(NSRange)replacementRange {
    (void)string;
    (void)selectedRange;
    (void)replacementRange;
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
    (void)range;
    if (actualRange)
        *actualRange = NSMakeRange(NSNotFound, 0);
    return nil;
}
- (NSArray *)validAttributesForMarkedText {
    return @[];
}
- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actualRange {
    (void)range;
    if (actualRange)
        *actualRange = NSMakeRange(NSNotFound, 0);
    return NSZeroRect;
}
- (NSUInteger)characterIndexForPoint:(NSPoint)point {
    (void)point;
    return NSNotFound;
}
@end

/* C IMPs for dynamically allocated NSView subclass (exact winit/objc2 pattern) */
static BOOL dyn_acceptsFirstResponder(id self, SEL _cmd) {
    (void)self;
    (void)_cmd;
    return YES;
}

static void dyn_insertText(id self, SEL _cmd, id string, NSRange replacementRange) {
    (void)self;
    (void)_cmd;
    (void)string;
    (void)replacementRange;
}

static void dyn_doCommandBySelector(id self, SEL _cmd, SEL selector) {
    (void)self;
    (void)_cmd;
    (void)selector;
}

static void dyn_setMarkedText(id self, SEL _cmd, id string, NSRange selectedRange,
                              NSRange replacementRange) {
    (void)self;
    (void)_cmd;
    (void)string;
    (void)selectedRange;
    (void)replacementRange;
}

static void dyn_unmarkText(id self, SEL _cmd) {
    (void)self;
    (void)_cmd;
}

static NSRange dyn_selectedRange(id self, SEL _cmd) {
    (void)self;
    (void)_cmd;
    return NSMakeRange(0, 0);
}

static NSRange dyn_markedRange(id self, SEL _cmd) {
    (void)self;
    (void)_cmd;
    return NSMakeRange(NSNotFound, 0);
}

static BOOL dyn_hasMarkedText(id self, SEL _cmd) {
    (void)self;
    (void)_cmd;
    return NO;
}

static NSAttributedString *dyn_attributedSubstring(id self, SEL _cmd, NSRange range,
                                                   NSRangePointer actualRange) {
    (void)self;
    (void)_cmd;
    (void)range;
    if (actualRange)
        *actualRange = NSMakeRange(NSNotFound, 0);
    return nil;
}

static NSArray *dyn_validAttributesForMarkedText(id self, SEL _cmd) {
    (void)self;
    (void)_cmd;
    return @[];
}

static NSRect dyn_firstRectForCharacterRange(id self, SEL _cmd, NSRange range,
                                             NSRangePointer actualRange) {
    (void)self;
    (void)_cmd;
    (void)range;
    if (actualRange)
        *actualRange = NSMakeRange(NSNotFound, 0);
    return NSZeroRect;
}

static NSUInteger dyn_characterIndexForPoint(id self, SEL _cmd, NSPoint point) {
    (void)self;
    (void)_cmd;
    (void)point;
    return NSNotFound;
}

static Class register_winit_like_view_class(Protocol *ticProto) {
    Class cls = objc_allocateClassPair([NSView class], "P0Live22WinitLikeView", 0);
    if (!cls)
        return Nil;

    if (ticProto != NULL)
        class_addProtocol(cls, ticProto);

    class_addMethod(cls, @selector(acceptsFirstResponder), (IMP)dyn_acceptsFirstResponder, "c@:");
    class_addMethod(cls, @selector(insertText:replacementRange:), (IMP)dyn_insertText,
                    "v@:@{_NSRange=QQ}");
    class_addMethod(cls, @selector(doCommandBySelector:), (IMP)dyn_doCommandBySelector, "v@::");
    class_addMethod(cls, @selector(setMarkedText:selectedRange:replacementRange:),
                    (IMP)dyn_setMarkedText, "v@:@{_NSRange=QQ}{_NSRange=QQ}");
    class_addMethod(cls, @selector(unmarkText), (IMP)dyn_unmarkText, "v@:");
    class_addMethod(cls, @selector(selectedRange), (IMP)dyn_selectedRange, "{_NSRange=QQ}@:");
    class_addMethod(cls, @selector(markedRange), (IMP)dyn_markedRange, "{_NSRange=QQ}@:");
    class_addMethod(cls, @selector(hasMarkedText), (IMP)dyn_hasMarkedText, "c@:");
    class_addMethod(cls, @selector(attributedSubstringForProposedRange:actualRange:),
                    (IMP)dyn_attributedSubstring, "@@:{_NSRange=QQ}^{_NSRange=QQ}");
    class_addMethod(cls, @selector(validAttributesForMarkedText),
                    (IMP)dyn_validAttributesForMarkedText, "@@:");
    class_addMethod(cls, @selector(firstRectForCharacterRange:actualRange:),
                    (IMP)dyn_firstRectForCharacterRange,
                    "{CGRect={CGPoint=dd}{CGSize=dd}}@:{_NSRange=QQ}^{_NSRange=QQ}");
    class_addMethod(cls, @selector(characterIndexForPoint:), (IMP)dyn_characterIndexForPoint,
                    "Q@:{CGPoint=dd}");

    objc_registerClassPair(cls);
    return cls;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. AppKit must export NSTextInputClient dynamically */
        Protocol *proto = objc_getProtocol("NSTextInputClient");
        check_int("protocol_registered", proto != NULL ? 1 : 0, 1);

        /* 2. Plain NSView does not conform and returns nil inputContext */
        NSView *plainView = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 100)];
        check_int("plain_view_conforms",
                  (proto != NULL && [plainView conformsToProtocol:proto]) ? 1 : 0, 0);
        check_int("plain_view_input_context_nil", [plainView inputContext] == nil ? 1 : 0, 1);

        /* 3. View implementing methods without protocol conformance returns nil */
        P0Live22MethodsOnlyView *methodsOnly =
            [[P0Live22MethodsOnlyView alloc] initWithFrame:NSMakeRect(0, 0, 200, 100)];
        check_int("methods_only_conforms",
                  (proto != NULL && [methodsOnly conformsToProtocol:proto]) ? 1 : 0, 0);
        check_int("methods_only_input_context_nil", [methodsOnly inputContext] == nil ? 1 : 0, 1);

        /* 4. Dynamically registered NSView subclass (winit/objc2 pattern) */
        Class dynCls = register_winit_like_view_class(proto);
        check_int("dyn_class_allocated", dynCls != Nil ? 1 : 0, 1);

        NSView *dynView = [[dynCls alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
        check_int("dyn_view_conforms",
                  (proto != NULL && [dynView conformsToProtocol:proto]) ? 1 : 0, 1);

        NSTextInputContext *ctx1 = [dynView inputContext];
        check_int("dyn_view_input_context_nonnil", ctx1 != nil ? 1 : 0, 1);

        NSTextInputContext *ctx2 = [dynView inputContext];
        check_int("dyn_view_input_context_stable", (ctx1 != nil && ctx1 == ctx2) ? 1 : 0, 1);
        check_int("dyn_view_input_context_client",
                  (ctx1 != nil && (id)[ctx1 client] == (id)dynView) ? 1 : 0, 1);

        NSString *src = ctx1 ? [ctx1 selectedKeyboardInputSource] : nil;
        check_int("dyn_view_input_source_nonnil", (src != nil && [src length] > 0) ? 1 : 0, 1);

        /* 5. Window integration: makeFirstResponder + invalidateCharacterCoordinates + discardMarkedText */
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(100, 100, 400, 300)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                 NSWindowStyleMaskResizable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [win setReleasedWhenClosed:NO];
        [win setContentView:dynView];
        BOOL madeFR = [win makeFirstResponder:dynView];
        check_int("dyn_view_first_responder", madeFR ? 1 : 0, 1);

        if (ctx1) {
            [ctx1 invalidateCharacterCoordinates];
            [ctx1 discardMarkedText];
        }
        check_int("dyn_view_context_after_window", [dynView inputContext] == ctx1 ? 1 : 0, 1);

        [win close];
        [plainView release];
        [methodsOnly release];
        [dynView release];
        [win release];

        printf("FAILS=%d\n", g_fails);
        printf("P0-LIVE-22-ALACRITTY-LAUNCH-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
