/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSPersonNameComponentsFormatter: clean-room from the public SDK
   header and en_US host behaviour probes (tools/tests/F42-probe/person.m).
   Only the en name order is measured; other locales fall back to en. */
#import <Foundation/NSPersonNameComponentsFormatter.h>
#import <Foundation/NSPersonNameComponents.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSAttributedString.h>

/* The NSPersonNameComponent* key constants live in NSConstantKeys.m. */

static NSString *F42Join(NSArray *parts) {
    NSMutableArray *nonEmpty = [NSMutableArray array];
    for (NSString *part in parts)
        if (part != nil && [part length] > 0) [nonEmpty addObject:part];
    return [nonEmpty componentsJoinedByString:@" "];
}

static NSString *F42Initial(NSString *s) {
    if (s == nil || [s length] == 0) return nil;
    return [[s substringToIndex:1] uppercaseString];
}

@implementation NSPersonNameComponentsFormatter

- (instancetype)init {
    self = [super init];
    if (self) {
        _style = NSPersonNameComponentsFormatterStyleDefault;
    }
    return self;
}

- (void)dealloc {
    [_locale release];
    [super dealloc];
}

- (NSPersonNameComponentsFormatterStyle)style { return _style; }
- (void)setStyle:(NSPersonNameComponentsFormatterStyle)style { _style = style; }
- (BOOL)isPhonetic { return _phonetic; }
- (void)setPhonetic:(BOOL)flag { _phonetic = flag; }

- (NSLocale *)locale {
    if (_locale == nil) _locale = [[NSLocale currentLocale] copy];
    return _locale;
}

- (void)setLocale:(NSLocale *)locale {
    NSLocale *old = _locale;
    _locale = locale ? [locale copy] : nil;
    [old release];
}

+ (NSString *)localizedStringFromPersonNameComponents:(NSPersonNameComponents *)components
                                                style:(NSPersonNameComponentsFormatterStyle)nameFormatStyle
                                              options:(NSPersonNameComponentsFormatterOptions)nameOptions {
    NSPersonNameComponentsFormatter *formatter = [[[self alloc] init] autorelease];
    formatter.style = nameFormatStyle;
    formatter.phonetic = (nameOptions & NSPersonNameComponentsFormatterPhonetic) != 0;
    return [formatter stringFromPersonNameComponents:components];
}

- (NSString *)stringFromPersonNameComponents:(NSPersonNameComponents *)components {
    if (components == nil) return nil;
    if (_phonetic && components.phoneticRepresentation != nil)
        components = components.phoneticRepresentation;

    NSString *prefix = components.namePrefix;
    NSString *given = components.givenName;
    NSString *middle = components.middleName;
    NSString *family = components.familyName;
    NSString *suffix = components.nameSuffix;
    NSString *nickname = components.nickname;

    switch (_style) {
        case NSPersonNameComponentsFormatterStyleShort:
            if ([nickname length] > 0) return nickname;
            if ([given length] > 0) return given;
            if ([family length] > 0) return family;
            return @"";
        case NSPersonNameComponentsFormatterStyleAbbreviated: {
            NSString *givenInitial = F42Initial(given);
            NSString *familyInitial = F42Initial(family);
            if (givenInitial != nil && familyInitial != nil)
                return [givenInitial stringByAppendingString:familyInitial];
            if (givenInitial != nil) return givenInitial;
            if (familyInitial != nil) return familyInitial;
            if ([nickname length] > 0) return nickname;
            return @"";
        }
        case NSPersonNameComponentsFormatterStyleLong: {
            NSString *joined = F42Join([NSArray arrayWithObjects:
                prefix ? prefix : @"", given ? given : @"", middle ? middle : @"",
                family ? family : @"", suffix ? suffix : @"", nil]);
            if ([joined length] > 0) return joined;
            return nickname ? nickname : @"";
        }
        default: {
            NSString *joined = F42Join([NSArray arrayWithObjects:
                given ? given : @"", family ? family : @"", nil]);
            return joined;
        }
    }
}

- (NSString *)stringForObjectValue:(id)object {
    if (![object isKindOfClass:[NSPersonNameComponents class]]) return nil;
    return [self stringFromPersonNameComponents:object];
}

- (NSAttributedString *)annotatedStringFromPersonNameComponents:(NSPersonNameComponents *)components {
    NSString *string = [self stringFromPersonNameComponents:components];
    return [[[NSAttributedString alloc] initWithString:(string ? string : @"")] autorelease];
}

- (NSPersonNameComponents *)personNameComponentsFromString:(NSString *)string {
    NSPersonNameComponents *components = [[[NSPersonNameComponents alloc] init] autorelease];
    if (string == nil) return nil;
    NSMutableArray *tokens = [NSMutableArray array];
    for (NSString *token in [string componentsSeparatedByString:@" "])
        if ([token length] > 0) [tokens addObject:token];
    if ([tokens count] == 0) return components;

    NSUInteger first = 0, last = [tokens count];
    NSMutableArray *prefixes = [NSMutableArray array];
    NSMutableArray *suffixes = [NSMutableArray array];
    while (first < last && [[tokens objectAtIndex:first] hasSuffix:@"."])
        [prefixes addObject:[tokens objectAtIndex:first++]];
    while (last > first && [[tokens objectAtIndex:last - 1] hasSuffix:@"."])
        [suffixes insertObject:[tokens objectAtIndex:--last] atIndex:0];
    if ([prefixes count] > 0)
        components.namePrefix = [prefixes componentsJoinedByString:@" "];
    if ([suffixes count] > 0)
        components.nameSuffix = [suffixes componentsJoinedByString:@" "];
    if (first < last) {
        components.givenName = [tokens objectAtIndex:first++];
        if (first < last) {
            NSArray *rest = [tokens subarrayWithRange:NSMakeRange(first, last - first)];
            components.familyName = [rest componentsJoinedByString:@" "];
        }
    }
    return components;
}

- (BOOL)getObjectValue:(id *)obj forString:(NSString *)string errorDescription:(NSString **)error {
    NSPersonNameComponents *components = [self personNameComponentsFromString:string];
    if (obj != NULL) *obj = components;
    return components != nil;
}

@end
