/* SPDX-License-Identifier: MPL-2.0 */
/*
 * APP-TRANSMISSION-5 differential parity test:
 *   NSNibConnector (-establishConnection no-op, keyed encode/decode, replaceObject:withObject:)
 *   NSNibAuxiliaryActionConnector (superclass, NSTrigger coding, -establishConnection semantics)
 *
 * Strictly macOS-clean: compiles and passes on stock host macOS SDK first,
 * then cross-compiled for EdenOS arm64 and compared via diff-oracle.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *key, BOOL ok) {
    g_checks++;
    printf("CHECK %s: %s\n", key, ok ? "PASS" : "FAIL");
    if (!ok) {
        g_fails++;
    }
}

static void check_str(const char *key, const char *val) {
    g_checks++;
    printf("CHECK %s: %s\n", key, val ? val : "(null)");
}

static void check_int(const char *key, long val) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, val);
}

@protocol EdenNibConnectorAPI <NSObject>
- (id)source;
- (id)destination;
- (NSString *)label;
- (void)setSource:(id)source;
- (void)setDestination:(id)destination;
- (void)setLabel:(NSString *)label;
- (void)replaceObject:(id)original withObject:(id)replacement;
- (void)establishConnection;
@end

@protocol EdenNibAuxConnectorAPI <EdenNibConnectorAPI>
- (NSString *)trigger;
- (void)setTrigger:(NSString *)trigger;
@end

@interface NibConnDummyTarget : NSObject <NSCoding> {
    NSInteger _hits;
}
- (void)doAux:(id)sender;
- (void)noColonAction;
@end

@implementation NibConnDummyTarget
- (void)doAux:(id)sender {
    (void)sender;
    _hits++;
}
- (void)noColonAction {
    _hits++;
}
- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}
- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [super init];
}
@end

@interface NibConnDummySource : NSObject <NSCoding> {
    id _target;
    SEL _doubleAction;
    SEL _customAuxAction;
    NSInteger _setTargetHits;
}
- (id)target;
- (void)setTarget:(id)target;
- (SEL)doubleAction;
- (void)setDoubleAction:(SEL)action;
- (SEL)customAuxAction;
- (void)setCustomAuxAction:(SEL)action;
- (NSInteger)setTargetHits;
@end

@implementation NibConnDummySource
- (id)target {
    return _target;
}
- (void)setTarget:(id)target {
    _target = target;
    _setTargetHits++;
}
- (SEL)doubleAction {
    return _doubleAction;
}
- (void)setDoubleAction:(SEL)action {
    _doubleAction = action;
}
- (SEL)customAuxAction {
    return _customAuxAction;
}
- (void)setCustomAuxAction:(SEL)action {
    _customAuxAction = action;
}
- (NSInteger)setTargetHits {
    return _setTargetHits;
}
- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}
- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [super init];
}
@end

int main(void) {
    @autoreleasepool {
        (void)[NSApplication sharedApplication];

        Class baseCls = NSClassFromString(@"NSNibConnector");
        Class auxCls = NSClassFromString(@"NSNibAuxiliaryActionConnector");
        check_bool("base_class_exists", baseCls != Nil);
        check_bool("aux_class_exists", auxCls != Nil);
        check_bool("aux_superclass_is_base",
                   auxCls != Nil && class_getSuperclass(auxCls) == baseCls);

        if (baseCls != Nil) {
            id<EdenNibConnectorAPI> base = [[[baseCls alloc] init] autorelease];
            NibConnDummySource *src = [[[NibConnDummySource alloc] init] autorelease];
            NibConnDummyTarget *dst = [[[NibConnDummyTarget alloc] init] autorelease];
            NibConnDummyTarget *dst2 = [[[NibConnDummyTarget alloc] init] autorelease];

            [base setSource:src];
            [base setDestination:dst];
            [base setLabel:@"baseLabel:"];

            BOOL baseThrew = NO;
            @try {
                [base establishConnection];
            } @catch (NSException *ex) {
                (void)ex;
                baseThrew = YES;
            }
            check_bool("base_establish_no_throw", !baseThrew);

            /* Keyed coding round-trip for NSNibConnector. */
            NSMutableData *data = [NSMutableData data];
            NSKeyedArchiver *arch =
                [[[NSKeyedArchiver alloc] initForWritingWithMutableData:data] autorelease];
            BOOL encodeThrew = NO;
            @try {
                [arch encodeObject:base forKey:@"root"];
                [arch finishEncoding];
            } @catch (NSException *ex) {
                (void)ex;
                encodeThrew = YES;
            }
            check_bool("base_encode_no_throw", !encodeThrew && [data length] > 0);

            id<EdenNibConnectorAPI> decoded = nil;
            if (!encodeThrew && [data length] > 0) {
                NSKeyedUnarchiver *unarch =
                    [[[NSKeyedUnarchiver alloc] initForReadingWithData:data] autorelease];
                decoded = [unarch decodeObjectForKey:@"root"];
                [unarch finishDecoding];
            }
            check_bool("base_decode_nonnull", decoded != nil);
            check_str("base_decode_label", [[decoded label] UTF8String]);
            check_bool("base_decode_src_nonnull", [decoded source] != nil);
            check_bool("base_decode_dst_nonnull", [decoded destination] != nil);

            /* replaceObject:withObject: */
            [base replaceObject:dst withObject:dst2];
            check_bool("base_replace_dst", [base destination] == dst2);
        }

        if (auxCls != Nil) {
            /* 1. Custom trigger + colon action on dummy source. */
            NibConnDummySource *s1 = [[[NibConnDummySource alloc] init] autorelease];
            NibConnDummyTarget *t1 = [[[NibConnDummyTarget alloc] init] autorelease];
            id<EdenNibAuxConnectorAPI> a1 = [[[auxCls alloc] init] autorelease];
            [a1 setSource:s1];
            [a1 setDestination:t1];
            [a1 setLabel:@"doAux:"];
            [a1 setTrigger:@"customAuxAction"];
            check_str("aux_trigger_roundtrip", [[a1 trigger] UTF8String]);

            BOOL a1Threw = NO;
            @try {
                [a1 establishConnection];
            } @catch (NSException *ex) {
                (void)ex;
                a1Threw = YES;
            }
            check_bool("aux_custom_no_throw", !a1Threw);
            check_bool("aux_custom_target_match", [s1 target] == t1);
            check_int("aux_custom_target_hits", (long)[s1 setTargetHits]);
            check_str("aux_custom_action_sel",
                      [s1 customAuxAction] ? sel_getName([s1 customAuxAction]) : "(null)");

            /* 2. Keyed coding round-trip for NSNibAuxiliaryActionConnector (NSTrigger). */
            NSMutableData *adata = [NSMutableData data];
            NSKeyedArchiver *aarch =
                [[[NSKeyedArchiver alloc] initForWritingWithMutableData:adata] autorelease];
            [aarch encodeObject:a1 forKey:@"root"];
            [aarch finishEncoding];
            NSKeyedUnarchiver *aunarch =
                [[[NSKeyedUnarchiver alloc] initForReadingWithData:adata] autorelease];
            id<EdenNibAuxConnectorAPI> adecoded = [aunarch decodeObjectForKey:@"root"];
            [aunarch finishDecoding];
            check_bool("aux_decode_is_aux", [adecoded isKindOfClass:auxCls]);
            check_str("aux_decode_trigger", [[adecoded trigger] UTF8String]);
            check_str("aux_decode_label", [[adecoded label] UTF8String]);

            /* 3. Real NSTableView with trigger=@"doubleAction". */
            NSTableView *tv =
                [[[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 200, 120)] autorelease];
            id<EdenNibAuxConnectorAPI> a2 = [[[auxCls alloc] init] autorelease];
            [a2 setSource:tv];
            [a2 setDestination:t1];
            [a2 setLabel:@"doAux:"];
            [a2 setTrigger:@"doubleAction"];
            [a2 establishConnection];
            check_bool("aux_tableview_target_match", [tv target] == t1);
            check_str("aux_tableview_double_action",
                      [tv doubleAction] ? sel_getName([tv doubleAction]) : "(null)");

            /* 4. Colon-less selector when target responds. */
            NibConnDummySource *s3 = [[[NibConnDummySource alloc] init] autorelease];
            id<EdenNibAuxConnectorAPI> a3 = [[[auxCls alloc] init] autorelease];
            [a3 setSource:s3];
            [a3 setDestination:t1];
            [a3 setLabel:@"noColonAction"];
            [a3 setTrigger:@"doubleAction"];
            [a3 establishConnection];
            check_str("aux_nocolon_responding",
                      [s3 doubleAction] ? sel_getName([s3 doubleAction]) : "(null)");

            /* 5. Concrete destination that does not respond skips setting action. */
            NibConnDummySource *s4 = [[[NibConnDummySource alloc] init] autorelease];
            id<EdenNibAuxConnectorAPI> a4 = [[[auxCls alloc] init] autorelease];
            [a4 setSource:s4];
            [a4 setDestination:t1];
            [a4 setLabel:@"missingAction:"];
            [a4 setTrigger:@"doubleAction"];
            [a4 establishConnection];
            check_bool("aux_nonresponding_target_set", [s4 target] == t1);
            check_bool("aux_nonresponding_action_null", [s4 doubleAction] == NULL);

            /* 6. First Responder (destination == nil) sets action regardless. */
            NibConnDummySource *s5 = [[[NibConnDummySource alloc] init] autorelease];
            id<EdenNibAuxConnectorAPI> a5 = [[[auxCls alloc] init] autorelease];
            [a5 setSource:s5];
            [a5 setDestination:nil];
            [a5 setLabel:@"firstResponderAux:"];
            [a5 setTrigger:@"doubleAction"];
            [a5 establishConnection];
            check_str("aux_nil_dst_action",
                      [s5 doubleAction] ? sel_getName([s5 doubleAction]) : "(null)");

            /* 7. nil trigger sets target without throwing. */
            NibConnDummySource *s6 = [[[NibConnDummySource alloc] init] autorelease];
            id<EdenNibAuxConnectorAPI> a6 = [[[auxCls alloc] init] autorelease];
            [a6 setSource:s6];
            [a6 setDestination:t1];
            [a6 setLabel:@"doAux:"];
            [a6 setTrigger:nil];
            BOOL nilTrigThrew = NO;
            @try {
                [a6 establishConnection];
            } @catch (NSException *ex) {
                (void)ex;
                nilTrigThrew = YES;
            }
            check_bool("aux_nil_trigger_no_throw", !nilTrigThrew);
            check_bool("aux_nil_trigger_target_set", [s6 target] == t1);

            /* 8. nil source is a safe no-op. */
            id<EdenNibAuxConnectorAPI> a7 = [[[auxCls alloc] init] autorelease];
            [a7 setSource:nil];
            [a7 setDestination:t1];
            [a7 setLabel:@"doAux:"];
            [a7 setTrigger:@"doubleAction"];
            BOOL nilSrcThrew = NO;
            @try {
                [a7 establishConnection];
            } @catch (NSException *ex) {
                (void)ex;
                nilSrcThrew = YES;
            }
            check_bool("aux_nil_source_no_throw", !nilSrcThrew);
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-TRANSMISSION-5-PROBE-DONE\n");
        fflush(stdout);
        return (g_fails == 0) ? 0 : 1;
    }
}
