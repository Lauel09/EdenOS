/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSListFormatter: clean-room from the public SDK header and en_US
   host behaviour probes (tools/tests/F42-probe/formatters.m golden). */
#import <Foundation/NSListFormatter.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSString.h>
#import <Foundation/NSFormatter.h>

static id F42CopyOrRetain(id object) {
    if (object == nil) return nil;
    if ([object respondsToSelector:@selector(copyWithZone:)]) return [object copy];
    return [object retain];
}

@implementation NSListFormatter

- (instancetype)init {
    self = [super init];
    if (self) {
        _locale = [[NSLocale currentLocale] copy];
    }
    return self;
}

- (void)dealloc {
    [_locale release];
    [_itemFormatter release];
    [super dealloc];
}

- (NSLocale *)locale {
    if (_locale == nil) _locale = [[NSLocale currentLocale] copy];
    return _locale;
}

- (void)setLocale:(NSLocale *)locale {
    NSLocale *old = _locale;
    _locale = F42CopyOrRetain(locale);
    [old release];
}

- (NSFormatter *)itemFormatter { return _itemFormatter; }

- (void)setItemFormatter:(NSFormatter *)formatter {
    NSFormatter *old = _itemFormatter;
    _itemFormatter = F42CopyOrRetain(formatter);
    [old release];
}

+ (NSString *)localizedStringByJoiningStrings:(NSArray *)strings {
    NSUInteger count = [strings count];
    if (count == 0) return @"";
    if (count == 1) return [strings objectAtIndex:0];
    NSMutableString *result = [NSMutableString string];
    for (NSUInteger i = 0; i < count; i++) {
        id item = [strings objectAtIndex:i];
        NSString *s = [item isKindOfClass:[NSString class]] ? item : [item description];
        if (i == 0) {
            [result appendString:s];
        } else if (i + 1 == count) {
            [result appendFormat:count == 2 ? @" and %@" : @", and %@", s];
        } else {
            [result appendFormat:@", %@", s];
        }
    }
    return result;
}

- (NSString *)stringForItem:(id)item {
    if (_itemFormatter != nil) {
        NSString *s = [_itemFormatter stringForObjectValue:item];
        if (s != nil) return s;
    }
    if ([item respondsToSelector:@selector(descriptionWithLocale:)])
        return [item descriptionWithLocale:(id)[self locale]];
    if ([item respondsToSelector:@selector(localizedDescription)])
        return [item performSelector:@selector(localizedDescription)];
    return [item description];
}

- (NSString *)stringFromItems:(NSArray *)items {
    if (items == nil) return nil;
    NSUInteger count = [items count];
    if (count == 0) return @"";
    if (count == 1) return [self stringForItem:[items objectAtIndex:0]];
    NSMutableString *result = [NSMutableString string];
    for (NSUInteger i = 0; i < count; i++) {
        NSString *s = [self stringForItem:[items objectAtIndex:i]];
        if (s == nil) return nil;
        if (i == 0) {
            [result appendString:s];
        } else if (i + 1 == count) {
            [result appendFormat:count == 2 ? @" and %@" : @", and %@", s];
        } else {
            [result appendFormat:@", %@", s];
        }
    }
    return result;
}

- (NSString *)stringForObjectValue:(id)obj {
    if (![obj isKindOfClass:[NSArray class]]) return nil;
    return [self stringFromItems:obj];
}

@end
