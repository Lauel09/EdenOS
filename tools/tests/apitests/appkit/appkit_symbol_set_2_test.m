// SPDX-License-Identifier: MPL-2.0
//
// appkit_symbol_set_2_test.m
// Differential host macOS vs EdenOS AppKit parity test for APP-VSCODIUM-1
// Covers all 10 AppKit symbols clearing VSCodium 1.143.17232 load gaps (0/10 -> 0/0).
//

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

@interface NSAccessibilityRemoteUIElement : NSObject
+ (BOOL)isRemoteUIApp;
+ (void)setRemoteUIApp:(BOOL)flag;
+ (void)registerRemoteUIProcessIdentifier:(pid_t)pid;
+ (void)unregisterRemoteUIProcessIdentifier:(pid_t)pid;
+ (NSData *)remoteTokenForLocalUIElement:(id)element;
- (instancetype)initWithRemoteToken:(NSData *)token;
- (pid_t)processIdentifier;
- (id)windowUIElement;
- (void)setWindowUIElement:(id)element;
- (id)topLevelUIElement;
- (void)setTopLevelUIElement:(id)element;
- (id)presenterView;
- (void)setPresenterView:(id)view;
- (BOOL)accessibilityIsIgnored;
- (NSArray *)accessibilityAttributeNames;
- (id)accessibilityAttributeValue:(NSString *)attribute;
- (BOOL)accessibilityIsAttributeSettable:(NSString *)attribute;
@end

@interface VSCodiumAXNode : NSObject {
    BOOL _ignored;
    NSString *_nodeTag;
    NSArray *_children;
}
- (instancetype)initWithTag:(NSString *)nodeTag ignored:(BOOL)ignored children:(NSArray *)children;
- (NSString *)nodeTag;
@end

@implementation VSCodiumAXNode

- (instancetype)initWithTag:(NSString *)nodeTag ignored:(BOOL)ignored children:(NSArray *)children {
    self = [super init];
    if (self != nil) {
        _nodeTag = [nodeTag copy];
        _ignored = ignored;
        _children = [children copy];
    }
    return self;
}

- (void)dealloc {
    [_nodeTag release];
    [_children release];
    [super dealloc];
}

- (NSString *)nodeTag {
    return _nodeTag;
}

- (BOOL)accessibilityIsIgnored {
    return _ignored;
}

- (NSArray *)accessibilityAttributeNames {
    return [NSArray arrayWithObject:NSAccessibilityChildrenAttribute];
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityChildrenAttribute]) {
        return _children;
    }
    return nil;
}

@end

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int actual, int expected) {
    g_checks++;
    if (actual != expected) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", name, actual);
}

static void check_str(const char *name, NSString *actual, const char *expected) {
    g_checks++;
    const char *s = actual ? [actual UTF8String] : "(null)";
    if (!actual || strcmp(s, expected) != 0) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", name, s);
}

static void check_int(const char *name, long actual, long expected) {
    g_checks++;
    if (actual != expected) {
        g_fails++;
    }
    printf("CHECK %s: %ld\n", name, actual);
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    // 1. Exact string values of all 7 notification / attribute / hint constants
    check_str("const.NSAccessibilityLayoutChangedNotification",
              NSAccessibilityLayoutChangedNotification, "AXLayoutChanged");
    check_str("const.NSAccessibilityRequiredAttribute", NSAccessibilityRequiredAttribute,
              "AXRequired");
    check_str("const.NSImageHintCTM", NSImageHintCTM, "NSImageHintCTM");
    check_str("const.NSMenuDidBeginTrackingNotification", NSMenuDidBeginTrackingNotification,
              "NSMenuDidBeginTrackingNotification");
    check_str("const.NSWindowDidChangeBackingPropertiesNotification",
              NSWindowDidChangeBackingPropertiesNotification,
              "NSWindowDidChangeBackingPropertiesNotification");
    check_str("const.NSWorkspaceScreensDidSleepNotification",
              NSWorkspaceScreensDidSleepNotification, "NSWorkspaceScreensDidSleepNotification");
    check_str("const.NSWorkspaceScreensDidWakeNotification", NSWorkspaceScreensDidWakeNotification,
              "NSWorkspaceScreensDidWakeNotification");

    // 2. NSAccessibilityUnignoredChildren filtering, one-level unwrapping, order, and nil/empty
    NSArray *nilArg = nil;
    NSArray *nilRes = NSAccessibilityUnignoredChildren(nilArg);
    check_bool("ax.unignored.nil_nonnil", nilRes != nil ? 1 : 0, 1);
    check_int("ax.unignored.nil_count", (long)[nilRes count], 0);

    NSArray *emptyRes = NSAccessibilityUnignoredChildren([NSArray array]);
    check_bool("ax.unignored.empty_nonnil", emptyRes != nil ? 1 : 0, 1);
    check_int("ax.unignored.empty_count", (long)[emptyRes count], 0);

    VSCodiumAXNode *a = [[[VSCodiumAXNode alloc] initWithTag:@"A" ignored:NO
                                                    children:nil] autorelease];
    VSCodiumAXNode *b1 = [[[VSCodiumAXNode alloc] initWithTag:@"B1" ignored:NO
                                                     children:nil] autorelease];
    VSCodiumAXNode *b2a = [[[VSCodiumAXNode alloc] initWithTag:@"B2A" ignored:NO
                                                      children:nil] autorelease];
    VSCodiumAXNode *b2 =
        [[[VSCodiumAXNode alloc] initWithTag:@"B2_ign"
                                     ignored:YES
                                    children:[NSArray arrayWithObject:b2a]] autorelease];
    VSCodiumAXNode *b =
        [[[VSCodiumAXNode alloc] initWithTag:@"B_ign"
                                     ignored:YES
                                    children:[NSArray arrayWithObjects:b1, b2, nil]] autorelease];
    VSCodiumAXNode *c = [[[VSCodiumAXNode alloc] initWithTag:@"C" ignored:NO
                                                    children:nil] autorelease];
    VSCodiumAXNode *d = [[[VSCodiumAXNode alloc] initWithTag:@"D_ign" ignored:YES
                                                    children:nil] autorelease];

    NSArray *filtered =
        NSAccessibilityUnignoredChildren([NSArray arrayWithObjects:a, b, c, d, nil]);
    check_int("ax.unignored.filtered_count", (long)[filtered count], 4);
    if ([filtered count] == 4) {
        check_str("ax.unignored.filtered_0", [[filtered objectAtIndex:0] nodeTag], "A");
        check_str("ax.unignored.filtered_1", [[filtered objectAtIndex:1] nodeTag], "B1");
        check_str("ax.unignored.filtered_2", [[filtered objectAtIndex:2] nodeTag], "B2_ign");
        check_str("ax.unignored.filtered_3", [[filtered objectAtIndex:3] nodeTag], "C");
    }

    NSObject *plainObj = [[[NSObject alloc] init] autorelease];
    NSArray *plainFiltered =
        NSAccessibilityUnignoredChildren([NSArray arrayWithObjects:plainObj, a, nil]);
    check_int("ax.unignored.plain_count", (long)[plainFiltered count], 1);
    if ([plainFiltered count] == 1) {
        check_bool("ax.unignored.plain_is_a", [plainFiltered objectAtIndex:0] == a ? 1 : 0, 1);
    }

    // 3. NSAccessibilityRemoteUIElement
    check_bool("ax.remote.class_nonnil", [NSAccessibilityRemoteUIElement class] != Nil ? 1 : 0, 1);
    check_bool("ax.remote.isRemoteUIApp_init",
               [NSAccessibilityRemoteUIElement isRemoteUIApp] ? 1 : 0, 0);
    [NSAccessibilityRemoteUIElement setRemoteUIApp:YES];
    check_bool("ax.remote.isRemoteUIApp_yes",
               [NSAccessibilityRemoteUIElement isRemoteUIApp] ? 1 : 0, 1);
    [NSAccessibilityRemoteUIElement setRemoteUIApp:NO];
    check_bool("ax.remote.isRemoteUIApp_no", [NSAccessibilityRemoteUIElement isRemoteUIApp] ? 1 : 0,
               0);

    [NSAccessibilityRemoteUIElement registerRemoteUIProcessIdentifier:12345];
    [NSAccessibilityRemoteUIElement unregisterRemoteUIProcessIdentifier:12345];
    check_bool("ax.remote.register_pid_ok", 1, 1);

    NSData *localTok = [NSAccessibilityRemoteUIElement remoteTokenForLocalUIElement:a];
    check_bool("ax.remote.token_for_plain_nil", localTok == nil ? 1 : 0, 1);

    NSAccessibilityRemoteUIElement *remNil =
        [[[NSAccessibilityRemoteUIElement alloc] initWithRemoteToken:nil] autorelease];
    check_bool("ax.remote.init_nil_nonnil", remNil != nil ? 1 : 0, 1);

    NSData *tok = [NSData dataWithBytes:"12345678" length:8];
    NSAccessibilityRemoteUIElement *rem =
        [[[NSAccessibilityRemoteUIElement alloc] initWithRemoteToken:tok] autorelease];
    check_bool("ax.remote.init_tok_nonnil", rem != nil ? 1 : 0, 1);
    check_bool("ax.remote.is_ignored", [rem accessibilityIsIgnored] ? 1 : 0, 0);
    check_int("ax.remote.pid", (long)[rem processIdentifier], 0);
    check_bool("ax.remote.window_init_nil", [rem windowUIElement] == nil ? 1 : 0, 1);
    check_bool("ax.remote.toplevel_init_nil", [rem topLevelUIElement] == nil ? 1 : 0, 1);

    NSObject *winObj = [[[NSObject alloc] init] autorelease];
    NSObject *topObj = [[[NSObject alloc] init] autorelease];
    NSObject *presObj = [[[NSObject alloc] init] autorelease];
    [rem setWindowUIElement:winObj];
    [rem setTopLevelUIElement:topObj];
    [rem setPresenterView:presObj];
    check_bool("ax.remote.window_roundtrip", [rem windowUIElement] == winObj ? 1 : 0, 1);
    check_bool("ax.remote.toplevel_roundtrip", [rem topLevelUIElement] == topObj ? 1 : 0, 1);
    check_bool("ax.remote.presenter_roundtrip", [rem presenterView] == presObj ? 1 : 0, 1);
    check_bool("ax.remote.attr_window",
               [rem accessibilityAttributeValue:NSAccessibilityWindowAttribute] == winObj ? 1 : 0,
               1);
    check_bool("ax.remote.attr_toplevel",
               [rem accessibilityAttributeValue:NSAccessibilityTopLevelUIElementAttribute] == topObj
                   ? 1
                   : 0,
               1);

    NSArray *remAttrs = [rem accessibilityAttributeNames];
    check_int("ax.remote.attrs_count", (long)[remAttrs count], 2);
    check_bool("ax.remote.attrs_has_window",
               [remAttrs containsObject:NSAccessibilityWindowAttribute] ? 1 : 0, 1);
    check_bool("ax.remote.attrs_has_toplevel",
               [remAttrs containsObject:NSAccessibilityTopLevelUIElementAttribute] ? 1 : 0, 1);
    check_bool("ax.remote.window_settable",
               [rem accessibilityIsAttributeSettable:NSAccessibilityWindowAttribute] ? 1 : 0, 0);

    // 4. NSColorSampler
    NSColorSampler *sampler = [[[NSColorSampler alloc] init] autorelease];
    check_bool("colorsampler.init_nonnil", sampler != nil ? 1 : 0, 1);
    check_bool("colorsampler.iskind", [sampler isKindOfClass:[NSColorSampler class]] ? 1 : 0, 1);
    check_bool("colorsampler.responds_show",
               [sampler respondsToSelector:@selector(showSamplerWithSelectionHandler:)] ? 1 : 0, 1);
    NSMethodSignature *sig =
        [sampler methodSignatureForSelector:@selector(showSamplerWithSelectionHandler:)];
    check_bool("colorsampler.sig_nonnil", sig != nil ? 1 : 0, 1);
    check_int("colorsampler.sig_args", (long)[sig numberOfArguments], 3);
    check_bool("colorsampler.sig_ret_void",
               (sig != nil && strcmp([sig methodReturnType], "v") == 0) ? 1 : 0, 1);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-VSCODIUM-1-PROBE-DONE\n");

    [pool drain];
    return g_fails == 0 ? 0 : 1;
}
