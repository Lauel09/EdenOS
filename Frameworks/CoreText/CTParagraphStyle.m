/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CTParagraphStyle.h>
#import <CoreText/CTTextTab.h>
#import <CoreText/CTInternal.h>
#include <string.h>
#include <float.h>

@interface _EdenCTParagraphStyle : NSObject {
@public
    NSMutableDictionary *_values; /* NSNumber(spec) -> NSData(raw bytes) */
}
- initWithValues:(NSDictionary *)values;
- (NSData *)valueForSpecifier:(CTParagraphStyleSpecifier)spec;
@end

@implementation _EdenCTParagraphStyle
- initWithValues:(NSDictionary *)values {
    self = [super init];
    _values = values ? [values mutableCopy] : [[NSMutableDictionary alloc] init];
    return self;
}
- (void)dealloc { [_values release]; [super dealloc]; }
- (NSData *)valueForSpecifier:(CTParagraphStyleSpecifier)spec {
    return [_values objectForKey:[NSNumber numberWithUnsignedInt:spec]];
}
@end

/* The default tab array is a process-wide singleton returned borrowed: the
   host hands out the same array on every call with retain count 1, so
   releasing it corrupts the process (host probe). */
static CFArrayRef _EdenDefaultTabStops(void) {
    static CFArrayRef tabs = NULL;
    if (tabs == NULL) {
        CFMutableArrayRef mutable = CFArrayCreateMutable(NULL, 12, &kCFTypeArrayCallBacks);
        for (int i = 1; i <= 12; i++) {
            CTTextTabRef tab = CTTextTabCreate(kCTTextAlignmentLeft, i * 28.0, NULL);
            if (tab) { CFArrayAppendValue(mutable, tab); CFRelease(tab); }
        }
        tabs = mutable;
    }
    return tabs;
}

/* Defaults documented in the SDK CTParagraphStyle.h header; the tab stops
   are the documented 12 left-aligned tabs every 28 points. */
static NSData *_EdenDefaultValueForSpecifier(CTParagraphStyleSpecifier spec) {
    switch (spec) {
        case kCTParagraphStyleSpecifierAlignment: { CTTextAlignment v = kCTTextAlignmentNatural; return [NSData dataWithBytes:&v length:sizeof(v)]; }
        case kCTParagraphStyleSpecifierFirstLineHeadIndent:
        case kCTParagraphStyleSpecifierHeadIndent:
        case kCTParagraphStyleSpecifierTailIndent:
        case kCTParagraphStyleSpecifierDefaultTabInterval:
        case kCTParagraphStyleSpecifierLineHeightMultiple:
        case kCTParagraphStyleSpecifierMaximumLineHeight:
        case kCTParagraphStyleSpecifierMinimumLineHeight:
        case kCTParagraphStyleSpecifierLineSpacing:
        case kCTParagraphStyleSpecifierParagraphSpacing:
        case kCTParagraphStyleSpecifierParagraphSpacingBefore:
        case kCTParagraphStyleSpecifierMinimumLineSpacing:
        case kCTParagraphStyleSpecifierLineSpacingAdjustment:
        case kCTParagraphStyleSpecifierLineBoundsOptions: { CGFloat v = 0; return [NSData dataWithBytes:&v length:sizeof(v)]; }
        case kCTParagraphStyleSpecifierLineBreakMode: { CTLineBreakMode v = kCTLineBreakByWordWrapping; return [NSData dataWithBytes:&v length:sizeof(v)]; }
        case kCTParagraphStyleSpecifierBaseWritingDirection: { CTWritingDirection v = kCTWritingDirectionNatural; return [NSData dataWithBytes:&v length:sizeof(v)]; }
        case kCTParagraphStyleSpecifierMaximumLineSpacing: { CGFloat v = 1e7; return [NSData dataWithBytes:&v length:sizeof(v)]; }
        default: return nil;
    }
}

CFTypeID CTParagraphStyleGetTypeID(void) { return (CFTypeID)_EdenCTParagraphStyleTypeID; }

CTParagraphStyleRef CTParagraphStyleCreate(const CTParagraphStyleSetting *settings, size_t settingCount) {
    NSMutableDictionary *values = [NSMutableDictionary dictionary];
    for (size_t i = 0; settings && i < settingCount; i++) {
        if (settings[i].value == NULL || settings[i].valueSize == 0) continue;
        if (settings[i].spec >= kCTParagraphStyleSpecifierCount) continue;
        [values setObject:[NSData dataWithBytes:settings[i].value length:settings[i].valueSize]
                   forKey:[NSNumber numberWithUnsignedInt:settings[i].spec]];
    }
    return (CTParagraphStyleRef)[[_EdenCTParagraphStyle alloc] initWithValues:values];
}

CTParagraphStyleRef CTParagraphStyleCreateCopy(CTParagraphStyleRef paragraphStyle) {
    _EdenCTParagraphStyle *style = (_EdenCTParagraphStyle *)paragraphStyle;
    if (style == NULL) return NULL;
    return (CTParagraphStyleRef)[[_EdenCTParagraphStyle alloc] initWithValues:[style->_values copy]];
}

bool CTParagraphStyleGetValueForSpecifier(CTParagraphStyleRef paragraphStyle, CTParagraphStyleSpecifier spec, size_t valueBufferSize, void *valueBuffer) {
    _EdenCTParagraphStyle *style = (_EdenCTParagraphStyle *)paragraphStyle;
    if (valueBuffer == NULL) return false;
    if (style != NULL && ![style isKindOfClass:[_EdenCTParagraphStyle class]]) return false;
    if (spec >= kCTParagraphStyleSpecifierCount) return false;
    NSData *value = style ? [style valueForSpecifier:spec] : nil;
    if (value == nil && spec == kCTParagraphStyleSpecifierTabStops) {
        if (valueBufferSize < sizeof(CFArrayRef)) return false;
        CFArrayRef tabs = _EdenDefaultTabStops();
        memcpy(valueBuffer, &tabs, sizeof(tabs));
        return true;
    }
    if (value == nil) value = _EdenDefaultValueForSpecifier(spec);
    if (value == nil || [value length] > valueBufferSize) return false;
    memcpy(valueBuffer, [value bytes], [value length]);
    return true;
}
