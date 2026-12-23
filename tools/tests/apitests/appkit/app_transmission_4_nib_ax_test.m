/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_transmission_4_nib_ax_test.m
 * Differential parity probe for APP-TRANSMISSION-4:
 *   - NSNibAXRelationshipConnector -establishConnection & -_isAXConnector
 *   - AXTitleUIElement / AXLinkedUIElements wiring via
 *     accessibilitySetOverrideValue:forAttribute:
 *   - Nil-safety and unsupported-attribute graceful no-op (zero exceptions)
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/message.h>
#import <objc/runtime.h>
#import <stdio.h>

@interface NSNibConnector : NSObject
- (id)source;
- (void)setSource:(id)source;
- (id)destination;
- (void)setDestination:(id)destination;
- (NSString *)label;
- (void)setLabel:(NSString *)label;
- (void)replaceObject:(id)original withObject:(id)replacement;
- (void)establishConnection;
@end

@interface TestAXElement : NSObject {
    NSMutableDictionary *_overrides;
    NSArray *_supportedAttrs;
}
- (instancetype)initWithSupportedAttributes:(NSArray *)attrs;
@end

@implementation TestAXElement

- (instancetype)initWithSupportedAttributes:(NSArray *)attrs {
    self = [super init];
    if (self != nil) {
        _overrides = [[NSMutableDictionary alloc] init];
        _supportedAttrs = [attrs copy];
    }
    return self;
}

- (void)dealloc {
    [_overrides release];
    [_supportedAttrs release];
    [super dealloc];
}

- (BOOL)accessibilityIsIgnored {
    return NO;
}

- (NSArray *)accessibilityAttributeNames {
    return _supportedAttrs ? _supportedAttrs : [NSArray array];
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if (attribute == nil) {
        return nil;
    }
    return [_overrides objectForKey:attribute];
}

- (BOOL)accessibilitySetOverrideValue:(id)value forAttribute:(NSString *)attribute {
    if (attribute == nil) {
        return NO;
    }
    if (value == nil) {
        [_overrides removeObjectForKey:attribute];
    } else {
        [_overrides setObject:value forKey:attribute];
    }
    return YES;
}

@end

static int g_fails = 0;

static void check_int(const char *name, int val, int expected) {
    printf("CHECK %s %d\n", name, val);
    if (val != expected) {
        printf("FAIL: %s actual=%d expected=%d\n", name, val, expected);
        g_fails++;
    }
}

static int run_establish_no_throw(NSNibConnector *conn) {
    int ok = 1;
    @try {
        [conn establishConnection];
    } @catch (NSException *ex) {
        (void)ex;
        ok = 0;
    }
    return ok;
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    Class relCls = objc_getClass("NSNibAXRelationshipConnector");
    Class baseCls = objc_getClass("NSNibConnector");
    check_int("class_exists", relCls != Nil ? 1 : 0, 1);
    check_int("subclass_of_NSNibConnector",
              (relCls != Nil && baseCls != Nil && [relCls isSubclassOfClass:baseCls]) ? 1 : 0, 1);

    if (relCls != Nil) {
        NSNibConnector *conn = [[[relCls alloc] init] autorelease];

        SEL isAxSel = NSSelectorFromString(@"_isAXConnector");
        int respondsIsAx = [conn respondsToSelector:isAxSel] ? 1 : 0;
        check_int("responds_isAXConnector", respondsIsAx, 1);
        int isAxVal = 0;
        if (respondsIsAx) {
            isAxVal = ((BOOL (*)(id, SEL))objc_msgSend)(conn, isAxSel) ? 1 : 0;
        }
        check_int("isAXConnector_yes", isAxVal, 1);

        NSArray *supported =
            [NSArray arrayWithObjects:@"AXRole", @"AXTitleUIElement", @"AXLinkedUIElements",
                                      @"AXServesAsTitleForUIElements", nil];
        TestAXElement *src =
            [[[TestAXElement alloc] initWithSupportedAttributes:supported] autorelease];
        TestAXElement *dst1 =
            [[[TestAXElement alloc] initWithSupportedAttributes:supported] autorelease];
        TestAXElement *dst2 =
            [[[TestAXElement alloc] initWithSupportedAttributes:supported] autorelease];

        /* 1. AXTitleUIElement single-object relationship */
        [conn setSource:src];
        [conn setDestination:dst1];
        [conn setLabel:@"AXTitleUIElement"];
        check_int("no_throw_title_ui", run_establish_no_throw(conn), 1);
        id titleVal = [src accessibilityAttributeValue:@"AXTitleUIElement"];
        check_int("title_ui_matches_dst1", titleVal == dst1 ? 1 : 0, 1);

        /* replaceObject:withObject: updates destination and re-wires cleanly */
        [conn replaceObject:dst1 withObject:dst2];
        check_int("replace_dest_updated", [conn destination] == dst2 ? 1 : 0, 1);
        check_int("no_throw_title_ui_replaced", run_establish_no_throw(conn), 1);
        id titleVal2 = [src accessibilityAttributeValue:@"AXTitleUIElement"];
        check_int("title_ui_matches_dst2", titleVal2 == dst2 ? 1 : 0, 1);

        /* 2. AXLinkedUIElements array relationship */
        [conn setSource:src];
        [conn setDestination:dst1];
        [conn setLabel:@"AXLinkedUIElements"];
        check_int("no_throw_linked_1", run_establish_no_throw(conn), 1);
        id linked1 = [src accessibilityAttributeValue:@"AXLinkedUIElements"];
        check_int("linked1_is_array", [linked1 isKindOfClass:[NSArray class]] ? 1 : 0, 1);
        check_int("linked1_count_1",
                  ([linked1 isKindOfClass:[NSArray class]] && [(NSArray *)linked1 count] == 1) ? 1
                                                                                               : 0,
                  1);
        check_int(
            "linked1_has_dst1",
            ([linked1 isKindOfClass:[NSArray class]] && [(NSArray *)linked1 containsObject:dst1])
                ? 1
                : 0,
            1);

        /* Second AXLinkedUIElements replaces with 1-element array matching
         * macOS */
        [conn setDestination:dst2];
        check_int("no_throw_linked_2", run_establish_no_throw(conn), 1);
        id linked2 = [src accessibilityAttributeValue:@"AXLinkedUIElements"];
        check_int("linked2_count_1",
                  ([linked2 isKindOfClass:[NSArray class]] && [(NSArray *)linked2 count] == 1) ? 1
                                                                                               : 0,
                  1);
        check_int(
            "linked2_has_dst1",
            ([linked2 isKindOfClass:[NSArray class]] && [(NSArray *)linked2 containsObject:dst1])
                ? 1
                : 0,
            0);
        check_int(
            "linked2_has_dst2",
            ([linked2 isKindOfClass:[NSArray class]] && [(NSArray *)linked2 containsObject:dst2])
                ? 1
                : 0,
            1);

        /* 3. Unrecognized relationship label does not throw or set override */
        [conn setSource:src];
        [conn setDestination:dst1];
        [conn setLabel:@"AXServesAsTitleForUIElements"];
        check_int("no_throw_serves_as_title", run_establish_no_throw(conn), 1);
        check_int("serves_as_title_not_set",
                  [src accessibilityAttributeValue:@"AXServesAsTitleForUIElements"] == nil ? 1 : 0,
                  1);

        /* 4. Unignored object advertising only AXRole still receives
         * AXTitleUIElement override on macOS */
        TestAXElement *plainObj = [[[TestAXElement alloc]
            initWithSupportedAttributes:[NSArray arrayWithObject:@"AXRole"]] autorelease];
        [conn setSource:plainObj];
        [conn setDestination:dst1];
        [conn setLabel:@"AXTitleUIElement"];
        check_int("no_throw_plain_obj", run_establish_no_throw(conn), 1);
        check_int("plain_obj_title_ui_matches_dst1",
                  [plainObj accessibilityAttributeValue:@"AXTitleUIElement"] == dst1 ? 1 : 0, 1);

        /* 5. Real NSView objects do not throw */
        NSView *v1 = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 80, 20)] autorelease];
        NSView *v2 = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 80, 20)] autorelease];
        [conn setSource:v1];
        [conn setDestination:v2];
        [conn setLabel:@"AXTitleUIElement"];
        check_int("no_throw_nsview", run_establish_no_throw(conn), 1);

        /* 6. Nil safety */
        [conn setSource:nil];
        [conn setDestination:dst1];
        [conn setLabel:@"AXTitleUIElement"];
        check_int("no_throw_nil_source", run_establish_no_throw(conn), 1);

        [conn setSource:src];
        [conn setDestination:nil];
        [conn setLabel:@"AXTitleUIElement"];
        check_int("no_throw_nil_dest", run_establish_no_throw(conn), 1);

        [conn setSource:src];
        [conn setDestination:dst1];
        [conn setLabel:nil];
        check_int("no_throw_nil_label", run_establish_no_throw(conn), 1);

        [conn setSource:nil];
        [conn setDestination:nil];
        [conn setLabel:nil];
        check_int("no_throw_all_nil", run_establish_no_throw(conn), 1);
    }

    printf("FAILS=%d\n", g_fails);
    printf("APP-TRANSMISSION-4-PROBE-DONE\n");
    fflush(stdout);

    [pool release];
    return g_fails == 0 ? 0 : 1;
}
