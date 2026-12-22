/* SPDX-License-Identifier: MPL-2.0 */
#import <Accessibility/Accessibility.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        g_fails++;
    }
}

static void check_str(const char *key, const char *actual, const char *expected) {
    const char *safe = actual != NULL ? actual : "(null)";
    g_checks++;
    printf("CHECK %s: %s\n", key, safe);
    if (expected == NULL || actual == NULL || strcmp(actual, expected) != 0) {
        g_fails++;
    }
}

static void check_color_exact(const char *key, CGFloat r, CGFloat g, CGFloat b, CGFloat a,
                              const char *expected) {
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGFloat comps[4] = {r, g, b, a};
    CGColorRef color = CGColorCreate(cs, comps);
    NSString *name = AXNameFromColor(color);
    check_str(key, name != nil ? [name UTF8String] : NULL, expected);
    CGColorRelease(color);
    CGColorSpaceRelease(cs);
}

static void check_color_contains(const char *key, CGFloat r, CGFloat g, CGFloat b, CGFloat a,
                                 const char *needle) {
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGFloat comps[4] = {r, g, b, a};
    CGColorRef color = CGColorCreate(cs, comps);
    NSString *name = AXNameFromColor(color);
    NSString *lower = [name lowercaseString];
    NSString *sub = [NSString stringWithUTF8String:needle];
    BOOL ok =
        (lower != nil && [lower length] > 0 && [lower rangeOfString:sub].location != NSNotFound);
    check_int(key, ok ? 1 : 0, 1);
    CGColorRelease(color);
    CGColorSpaceRelease(cs);
}

@interface AXTestContentProvider : NSObject <AXCustomContentProvider>
@property (nonatomic, copy, null_resettable) NSArray<AXCustomContent *> *accessibilityCustomContent;
@property (nonatomic, copy, nullable) AXCustomContentReturnBlock accessibilityCustomContentBlock;
@end

@implementation AXTestContentProvider
- (NSArray<AXCustomContent *> *)accessibilityCustomContent {
    return _accessibilityCustomContent != nil ? _accessibilityCustomContent : @[];
}
@end

int main(void) {
    @autoreleasepool {
        /* 1. Notification string constants */
        check_str("const.notif.horizontal",
                  [AXPrefersHorizontalTextLayoutDidChangeNotification UTF8String],
                  "com.apple.accessibility.prefers.horizontal.text");
        check_str("const.notif.animated", [AXAnimatedImagesEnabledDidChangeNotification UTF8String],
                  "com.apple.accessibility.reduce.motion.autoplay.animated.images.status");
        check_str("const.notif.nonblinking",
                  [AXPrefersNonBlinkingTextInsertionIndicatorDidChangeNotification UTF8String],
                  "com.apple.accessibility.non.blinking.cursor.status");

        /* 2. Settings default return values */
        check_int("settings.prefersHorizontal", AXPrefersHorizontalTextLayout() ? 1 : 0, 0);
        check_int("settings.animatedImages", AXAnimatedImagesEnabled() ? 1 : 0, 1);
        check_int("settings.assistiveAccess", AXAssistiveAccessEnabled() ? 1 : 0, 0);
        check_int("settings.nonBlinkingCursor",
                  AXPrefersNonBlinkingTextInsertionIndicator() ? 1 : 0, 0);

        /* 3. Importance enum values */
        check_int("enum.importance.default", (long)AXCustomContentImportanceDefault, 0);
        check_int("enum.importance.high", (long)AXCustomContentImportanceHigh, 1);

        /* 4. Class metadata & protocol conformance */
        check_int("class.supportsSecureCoding", [AXCustomContent supportsSecureCoding] ? 1 : 0, 1);
        Protocol *copyingProto = objc_getProtocol("NSCopying");
        Protocol *secureCodingProto = objc_getProtocol("NSSecureCoding");
        check_int(
            "class.conformsCopying",
            (copyingProto != nil && [AXCustomContent conformsToProtocol:copyingProto]) ? 1 : 0, 1);
        check_int(
            "class.conformsSecureCoding",
            (secureCodingProto != nil && [AXCustomContent conformsToProtocol:secureCodingProto])
                ? 1
                : 0,
            1);

        /* 5. Plain string construction & mutable isolation */
        NSMutableString *mutLabel = [NSMutableString stringWithString:@"Orientation"];
        NSMutableString *mutValue = [NSMutableString stringWithString:@"Landscape"];
        AXCustomContent *c1 = [AXCustomContent customContentWithLabel:mutLabel value:mutValue];
        [mutLabel appendString:@"-changed"];
        [mutValue appendString:@"-changed"];

        check_int("plain.nonnil", c1 != nil ? 1 : 0, 1);
        check_str("plain.label", [c1.label UTF8String], "Orientation");
        check_str("plain.value", [c1.value UTF8String], "Landscape");
        check_str("plain.attrLabel", [c1.attributedLabel.string UTF8String], "Orientation");
        check_str("plain.attrValue", [c1.attributedValue.string UTF8String], "Landscape");
        check_int("plain.defaultImportance", (long)c1.importance, 0);

        /* 6. Equality & importance */
        AXCustomContent *c2 = [AXCustomContent customContentWithLabel:@"Orientation"
                                                                value:@"Landscape"];
        check_int("eq.sameValues", [c1 isEqual:c2] ? 1 : 0, 1);
        check_int("eq.self", [c1 isEqual:c1] ? 1 : 0, 1);
        check_int("eq.nil", [c1 isEqual:nil] ? 1 : 0, 0);
        check_int("eq.otherClass", [c1 isEqual:@"Orientation"] ? 1 : 0, 0);

        c2.importance = AXCustomContentImportanceHigh;
        check_int("eq.diffImportance", [c1 isEqual:c2] ? 1 : 0, 0);
        check_int("prop.importanceHigh", (long)c2.importance, 1);

        /* 7. Copy contract */
        AXCustomContent *c2Copy = [c2 copy];
        check_int("copy.nonnil", c2Copy != nil ? 1 : 0, 1);
        check_int("copy.isEqual", [c2Copy isEqual:c2] ? 1 : 0, 1);
        check_int("copy.hashMatch", c2Copy.hash == c2.hash ? 1 : 0, 1);
        check_int("copy.importance", (long)c2Copy.importance, 1);
        check_str("copy.label", [c2Copy.label UTF8String], "Orientation");
        check_str("copy.value", [c2Copy.value UTF8String], "Landscape");

        /* 8. Attributed construction & attribute equality */
        NSAttributedString *al = [[NSAttributedString alloc] initWithString:@"Size"
                                                                 attributes:@{
                                                                     @"AXTestKey" : @42
                                                                 }];
        NSAttributedString *av =
            [[NSAttributedString alloc] initWithString:@"12 KB" attributes:@{@"AXValKey" : @"yes"}];
        AXCustomContent *ca = [AXCustomContent customContentWithAttributedLabel:al
                                                                attributedValue:av];
        ca.importance = AXCustomContentImportanceHigh;
        check_str("attr.label", [ca.label UTF8String], "Size");
        check_str("attr.value", [ca.value UTF8String], "12 KB");
        NSDictionary *gotAttrs = [ca.attributedLabel attributesAtIndex:0 effectiveRange:NULL];
        check_int("attr.preservedKey", [[gotAttrs objectForKey:@"AXTestKey"] integerValue], 42);

        AXCustomContent *cp = [AXCustomContent customContentWithLabel:@"Size" value:@"12 KB"];
        cp.importance = AXCustomContentImportanceHigh;
        check_int("attr.diffFromPlain", [ca isEqual:cp] ? 1 : 0, 0);

        /* 9. NSSecureCoding roundtrip */
        NSError *err = nil;
        NSData *plainData = [NSKeyedArchiver archivedDataWithRootObject:c2
                                                  requiringSecureCoding:YES
                                                                  error:&err];
        check_int("coding.plain.archived",
                  (plainData != nil && plainData.length > 0 && err == nil) ? 1 : 0, 1);
        AXCustomContent *plainDec =
            [NSKeyedUnarchiver unarchivedObjectOfClass:[AXCustomContent class]
                                              fromData:plainData
                                                 error:&err];
        check_int("coding.plain.unarchived", (plainDec != nil && err == nil) ? 1 : 0, 1);
        check_int("coding.plain.isEqual", [plainDec isEqual:c2] ? 1 : 0, 1);
        check_str("coding.plain.label", [plainDec.label UTF8String], "Orientation");
        check_str("coding.plain.value", [plainDec.value UTF8String], "Landscape");
        check_int("coding.plain.importance", (long)plainDec.importance, 1);

        NSData *attrData = [NSKeyedArchiver archivedDataWithRootObject:ca
                                                 requiringSecureCoding:YES
                                                                 error:&err];
        check_int("coding.attr.archived",
                  (attrData != nil && attrData.length > 0 && err == nil) ? 1 : 0, 1);
        AXCustomContent *attrDec =
            [NSKeyedUnarchiver unarchivedObjectOfClass:[AXCustomContent class]
                                              fromData:attrData
                                                 error:&err];
        check_int("coding.attr.unarchived", (attrDec != nil && err == nil) ? 1 : 0, 1);
        check_int("coding.attr.isEqual", [attrDec isEqual:ca] ? 1 : 0, 1);
        check_str("coding.attr.label", [attrDec.label UTF8String], "Size");
        check_str("coding.attr.value", [attrDec.value UTF8String], "12 KB");
        check_int("coding.attr.importance", (long)attrDec.importance, 1);

        /* 10. Nil-input resilience */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnonnull"
        AXCustomContent *cnil = [AXCustomContent customContentWithLabel:nil value:nil];
        check_int("nil.plain.nonnil", cnil != nil ? 1 : 0, 1);
        check_int("nil.plain.labelNil", cnil.label == nil ? 1 : 0, 1);
        check_int("nil.plain.valueNil", cnil.value == nil ? 1 : 0, 1);
        AXCustomContent *anil = [AXCustomContent customContentWithAttributedLabel:nil
                                                                  attributedValue:nil];
        check_int("nil.attr.nonnil", anil != nil ? 1 : 0, 1);
        check_int("nil.attr.labelNil", anil.attributedLabel == nil ? 1 : 0, 1);
#pragma clang diagnostic pop

        /* 11. AXCustomContentProvider protocol */
        AXTestContentProvider *provider = [[AXTestContentProvider alloc] init];
        Protocol *providerProto = objc_getProtocol("AXCustomContentProvider");
        check_int("provider.conforms",
                  (providerProto != nil && [provider conformsToProtocol:providerProto]) ? 1 : 0, 1);
        provider.accessibilityCustomContent = @[ c1, c2 ];
        check_int("provider.count", (long)provider.accessibilityCustomContent.count, 2);
        provider.accessibilityCustomContentBlock = ^NSArray<AXCustomContent *> *_Nullable {
            return @[ ca ];
        };
        NSArray<AXCustomContent *> *fromBlock = provider.accessibilityCustomContentBlock();
        check_int("provider.blockCount", (long)fromBlock.count, 1);
        check_str("provider.blockLabel", [fromBlock.firstObject.label UTF8String], "Size");

        /* 12. AXNameFromColor */
        check_color_exact("color.black", 0.0, 0.0, 0.0, 1.0, "black");
        check_color_exact("color.white", 1.0, 1.0, 1.0, 1.0, "white");
        check_color_exact("color.gray", 0.5, 0.5, 0.5, 1.0, "gray");
        check_color_exact("color.transparent", 0.0, 0.0, 0.0, 0.0, "transparent");
        check_color_contains("color.red", 1.0, 0.0, 0.0, 1.0, "red");
        check_color_contains("color.green", 0.0, 1.0, 0.0, 1.0, "green");
        check_color_contains("color.blue", 0.0, 0.0, 1.0, 1.0, "blue");
        check_color_contains("color.yellow", 1.0, 1.0, 0.0, 1.0, "yellow");

        CGColorSpaceRef gcs = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
        CGFloat gblackComps[2] = {0.0, 1.0};
        CGColorRef gblack = CGColorCreate(gcs, gblackComps);
        check_str("color.graySpaceBlack", [AXNameFromColor(gblack) UTF8String], "black");
        CGFloat gwhiteComps[2] = {1.0, 1.0};
        CGColorRef gwhite = CGColorCreate(gcs, gwhiteComps);
        check_str("color.graySpaceWhite", [AXNameFromColor(gwhite) UTF8String], "white");
        CGColorRelease(gblack);
        CGColorRelease(gwhite);
        CGColorSpaceRelease(gcs);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-FND-ACCESSIBILITY-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
