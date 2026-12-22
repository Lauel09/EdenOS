/* SPDX-License-Identifier: MPL-2.0 */
#import <Accessibility/Accessibility.h>
#include <math.h>

NSNotificationName const AXPrefersHorizontalTextLayoutDidChangeNotification =
    @"com.apple.accessibility.prefers.horizontal.text";

NSNotificationName const AXAnimatedImagesEnabledDidChangeNotification =
    @"com.apple.accessibility.reduce.motion.autoplay.animated.images.status";

NSNotificationName const AXPrefersNonBlinkingTextInsertionIndicatorDidChangeNotification =
    @"com.apple.accessibility.non.blinking.cursor.status";

static NSString *const kAXCustomContentLabelKey = @"label";
static NSString *const kAXCustomContentValueKey = @"value";
static NSString *const kAXCustomContentLabelRunsKey = @"labelRuns";
static NSString *const kAXCustomContentValueRunsKey = @"valueRuns";
static NSString *const kAXCustomContentImportanceKey = @"importance";

static NSArray *ax_encode_attr_runs(NSAttributedString *attrStr) {
    if (attrStr == nil) {
        return nil;
    }
    NSUInteger len = [attrStr length];
    NSMutableArray *runs = [NSMutableArray array];
    NSUInteger idx = 0;
    while (idx < len) {
        NSRange range = NSMakeRange(0, 0);
        NSDictionary *attrs = [attrStr attributesAtIndex:idx effectiveRange:&range];
        if (range.length == 0) {
            break;
        }
        if (attrs != nil && [attrs count] > 0) {
            NSDictionary *entry = [NSDictionary
                dictionaryWithObjectsAndKeys:[NSNumber numberWithUnsignedInteger:range.location],
                                             @"loc",
                                             [NSNumber numberWithUnsignedInteger:range.length],
                                             @"len", attrs, @"attrs", nil];
            [runs addObject:entry];
        }
        idx = NSMaxRange(range);
    }
    return runs;
}

static NSAttributedString *ax_decode_attr_string(NSString *plain, NSArray *runs) {
    if (plain == nil) {
        return nil;
    }
    if (runs == nil || [runs count] == 0) {
        return [[[NSAttributedString alloc] initWithString:plain] autorelease];
    }
    NSMutableAttributedString *mut = [[NSMutableAttributedString alloc] initWithString:plain];
    NSUInteger totalLen = [plain length];
    for (id item in runs) {
        if (![item isKindOfClass:[NSDictionary class]]) {
            continue;
        }
        NSDictionary *entry = (NSDictionary *)item;
        NSNumber *locNum = [entry objectForKey:@"loc"];
        NSNumber *lenNum = [entry objectForKey:@"len"];
        NSDictionary *attrs = [entry objectForKey:@"attrs"];
        if ([locNum isKindOfClass:[NSNumber class]] && [lenNum isKindOfClass:[NSNumber class]] &&
            [attrs isKindOfClass:[NSDictionary class]]) {
            NSUInteger loc = [locNum unsignedIntegerValue];
            NSUInteger rlen = [lenNum unsignedIntegerValue];
            if (loc <= totalLen && rlen <= totalLen - loc) {
                [mut setAttributes:attrs range:NSMakeRange(loc, rlen)];
            }
        }
    }
    NSAttributedString *result = [[mut copy] autorelease];
    [mut release];
    return result;
}

@implementation AXCustomContent

- (instancetype)_initWithAttributedLabel:(NSAttributedString *)label
                         attributedValue:(NSAttributedString *)value
                              importance:(AXCustomContentImportance)importance {
    self = [super init];
    if (self != nil) {
        _attributedLabel = [label copy];
        _attributedValue = [value copy];
        _importance = importance;
    }
    return self;
}

+ (instancetype)customContentWithLabel:(NSString *)label value:(NSString *)value {
    NSAttributedString *attrLabel =
        label != nil ? [[NSAttributedString alloc] initWithString:label] : nil;
    NSAttributedString *attrValue =
        value != nil ? [[NSAttributedString alloc] initWithString:value] : nil;
    AXCustomContent *content =
        [[self alloc] _initWithAttributedLabel:attrLabel
                               attributedValue:attrValue
                                    importance:AXCustomContentImportanceDefault];
    [attrLabel release];
    [attrValue release];
    return [content autorelease];
}

+ (instancetype)customContentWithAttributedLabel:(NSAttributedString *)label
                                 attributedValue:(NSAttributedString *)value {
    AXCustomContent *content =
        [[self alloc] _initWithAttributedLabel:label
                               attributedValue:value
                                    importance:AXCustomContentImportanceDefault];
    return [content autorelease];
}

- (void)dealloc {
    [_attributedLabel release];
    [_attributedValue release];
    [super dealloc];
}

- (NSString *)label {
    if (_attributedLabel == nil) {
        return nil;
    }
    return [[[_attributedLabel string] copy] autorelease];
}

- (NSAttributedString *)attributedLabel {
    return [[_attributedLabel copy] autorelease];
}

- (NSString *)value {
    if (_attributedValue == nil) {
        return nil;
    }
    return [[[_attributedValue string] copy] autorelease];
}

- (NSAttributedString *)attributedValue {
    return [[_attributedValue copy] autorelease];
}

- (AXCustomContentImportance)importance {
    return _importance;
}

- (void)setImportance:(AXCustomContentImportance)importance {
    _importance = importance;
}

- (id)copyWithZone:(NSZone *)zone {
    return [[[self class] allocWithZone:zone] _initWithAttributedLabel:_attributedLabel
                                                       attributedValue:_attributedValue
                                                            importance:_importance];
}

- (BOOL)isEqual:(id)object {
    if (object == self) {
        return YES;
    }
    if (![object isKindOfClass:[AXCustomContent class]]) {
        return NO;
    }
    AXCustomContent *other = (AXCustomContent *)object;
    if (_importance != other->_importance) {
        return NO;
    }
    BOOL labelsEqual = (_attributedLabel == other->_attributedLabel) ||
                       [_attributedLabel isEqualToAttributedString:other->_attributedLabel];
    if (!labelsEqual) {
        return NO;
    }
    BOOL valuesEqual = (_attributedValue == other->_attributedValue) ||
                       [_attributedValue isEqualToAttributedString:other->_attributedValue];
    return valuesEqual;
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)_importance;
    h = (h * 31u) ^ [_attributedLabel hash];
    h = (h * 31u) ^ [_attributedValue hash];
    return h;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (_attributedLabel != nil) {
        [coder encodeObject:[_attributedLabel string] forKey:kAXCustomContentLabelKey];
        NSArray *runs = ax_encode_attr_runs(_attributedLabel);
        if (runs != nil && [runs count] > 0) {
            [coder encodeObject:runs forKey:kAXCustomContentLabelRunsKey];
        }
    }
    if (_attributedValue != nil) {
        [coder encodeObject:[_attributedValue string] forKey:kAXCustomContentValueKey];
        NSArray *runs = ax_encode_attr_runs(_attributedValue);
        if (runs != nil && [runs count] > 0) {
            [coder encodeObject:runs forKey:kAXCustomContentValueRunsKey];
        }
    }
    [coder encodeInteger:(NSInteger)_importance forKey:kAXCustomContentImportanceKey];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSSet *runClasses = [NSSet setWithObjects:[NSArray class], [NSDictionary class],
                                              [NSString class], [NSNumber class], nil];
    NSString *labelStr = [coder decodeObjectOfClass:[NSString class]
                                             forKey:kAXCustomContentLabelKey];
    NSArray *labelRuns = [coder decodeObjectOfClasses:runClasses
                                               forKey:kAXCustomContentLabelRunsKey];
    NSString *valueStr = [coder decodeObjectOfClass:[NSString class]
                                             forKey:kAXCustomContentValueKey];
    NSArray *valueRuns = [coder decodeObjectOfClasses:runClasses
                                               forKey:kAXCustomContentValueRunsKey];
    AXCustomContentImportance importance =
        (AXCustomContentImportance)[coder decodeIntegerForKey:kAXCustomContentImportanceKey];
    NSAttributedString *label = ax_decode_attr_string(labelStr, labelRuns);
    NSAttributedString *value = ax_decode_attr_string(valueStr, valueRuns);
    return [self _initWithAttributedLabel:label attributedValue:value importance:importance];
}

@end

BOOL AXPrefersHorizontalTextLayout(void) {
    return NO;
}

BOOL AXAnimatedImagesEnabled(void) {
    return YES;
}

BOOL AXAssistiveAccessEnabled(void) {
    return NO;
}

BOOL AXPrefersNonBlinkingTextInsertionIndicator(void) {
    return NO;
}

void AXOpenSettingsFeature(AXSettingsFeature feature,
                           void (^completionHandler)(NSError *error)) {
    (void)feature;
    if (completionHandler != nil) {
        completionHandler(nil);
    }
}

static CGFloat ax_clamp01(CGFloat v) {
    if (v < 0.0) {
        return 0.0;
    }
    if (v > 1.0) {
        return 1.0;
    }
    return v;
}

NSString *AXNameFromColor(CGColorRef color) {
    if (color == NULL) {
        return @"";
    }

    CGFloat alpha = ax_clamp01(CGColorGetAlpha(color));
    if (alpha <= 0.01) {
        return @"transparent";
    }

    size_t n = CGColorGetNumberOfComponents(color);
    const CGFloat *comps = CGColorGetComponents(color);
    if (comps == NULL || n == 0) {
        return @"gray";
    }

    CGFloat r = 0.0;
    CGFloat g = 0.0;
    CGFloat b = 0.0;

    CGColorSpaceRef cs = CGColorGetColorSpace(color);
    CGColorSpaceModel model = cs != NULL ? CGColorSpaceGetModel(cs) : kCGColorSpaceModelUnknown;

    if (model == kCGColorSpaceModelMonochrome || n <= 2) {
        r = g = b = ax_clamp01(comps[0]);
    } else if (model == kCGColorSpaceModelCMYK && n >= 4) {
        CGFloat c = ax_clamp01(comps[0]);
        CGFloat m = ax_clamp01(comps[1]);
        CGFloat y = ax_clamp01(comps[2]);
        CGFloat k = ax_clamp01(comps[3]);
        r = (1.0 - c) * (1.0 - k);
        g = (1.0 - m) * (1.0 - k);
        b = (1.0 - y) * (1.0 - k);
    } else if (n >= 3) {
        r = ax_clamp01(comps[0]);
        g = ax_clamp01(comps[1]);
        b = ax_clamp01(comps[2]);
    }

    CGFloat maxc = fmax(r, fmax(g, b));
    CGFloat minc = fmin(r, fmin(g, b));
    CGFloat delta = maxc - minc;
    CGFloat lum = 0.5 * (maxc + minc);

    if (maxc <= 0.05) {
        return @"black";
    }
    if (minc >= 0.95) {
        return @"white";
    }

    CGFloat sat = (delta == 0.0) ? 0.0 : (delta / (1.0 - fabs(2.0 * lum - 1.0)));
    if (sat < 0.12) {
        if (lum < 0.30) {
            return @"dark gray";
        }
        if (lum > 0.72) {
            return @"light gray";
        }
        return @"gray";
    }

    CGFloat hue = 0.0;
    if (delta > 0.0) {
        if (maxc == r) {
            hue = 60.0 * fmod(((g - b) / delta), 6.0);
        } else if (maxc == g) {
            hue = 60.0 * (((b - r) / delta) + 2.0);
        } else {
            hue = 60.0 * (((r - g) / delta) + 4.0);
        }
        if (hue < 0.0) {
            hue += 360.0;
        }
    }

    if (hue < 15.0 || hue >= 345.0) {
        return @"red";
    }
    if (hue < 45.0) {
        return @"orange";
    }
    if (hue < 75.0) {
        return @"yellow";
    }
    if (hue < 165.0) {
        return @"green";
    }
    if (hue < 195.0) {
        return @"cyan";
    }
    if (hue < 255.0) {
        return @"blue";
    }
    if (hue < 290.0) {
        return @"purple";
    }
    return @"magenta";
}
