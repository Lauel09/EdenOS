/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSInflectionRule: clean-room from the public SDK header and en_US host
   behaviour probes (tools/tests/F42-probe/morphology.m golden). */
#import <Foundation/NSInflectionRule.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSLocale.h>

@interface _NSInflectionRuleAutomatic : NSInflectionRule
@end

static NSString *F42PrimaryLanguage(NSString *language) {
    if (![language isKindOfClass:[NSString class]] || [language length] == 0) return nil;
    NSString *lower = [language lowercaseString];
    NSRange dash = [lower rangeOfString:@"-"];
    NSRange underscore = [lower rangeOfString:@"_"];
    NSUInteger end = [lower length];
    if (dash.location != NSNotFound && dash.location < end) end = dash.location;
    if (underscore.location != NSNotFound && underscore.location < end) end = underscore.location;
    if (end == 0) return nil;
    return [lower substringToIndex:end];
}

static BOOL F42CanInflectPrimary(NSString *primary) {
    if (primary == nil) return NO;
    return [primary isEqualToString:@"de"] || [primary isEqualToString:@"en"] ||
           [primary isEqualToString:@"es"] || [primary isEqualToString:@"fr"] ||
           [primary isEqualToString:@"hi"] || [primary isEqualToString:@"it"] ||
           [primary isEqualToString:@"ko"] || [primary isEqualToString:@"nl"] ||
           [primary isEqualToString:@"pt"];
}

@implementation NSInflectionRule

+ (NSInflectionRule *)automaticRule {
    static NSInflectionRule *automaticRule = nil;
    if (automaticRule == nil) automaticRule = [[_NSInflectionRuleAutomatic alloc] init];
    return [[automaticRule retain] autorelease];
}

+ (BOOL)canInflectLanguage:(NSString *)language {
    return F42CanInflectPrimary(F42PrimaryLanguage(language));
}

+ (BOOL)canInflectPreferredLocalization {
    NSArray *languages = [NSLocale preferredLanguages];
    NSString *language = [languages count] > 0 ? [languages objectAtIndex:0]
                                               : [[NSLocale currentLocale] localeIdentifier];
    return [self canInflectLanguage:language];
}

- (id)copyWithZone:(NSZone *)zone {
    return [self retain];
}

+ (BOOL)supportsSecureCoding { return YES; }

- (void)encodeWithCoder:(NSCoder *)coder {
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    return [super init];
}

@end

@implementation _NSInflectionRuleAutomatic

- (NSString *)description {
    return [NSString stringWithFormat:@"<%@: %p> (automatic inflection rule)",
            NSStringFromClass([self class]), self];
}

@end

@implementation NSInflectionRuleExplicit

- (instancetype)initWithMorphology:(NSMorphology *)morphology {
    self = [super init];
    if (self) _morphology = [morphology copy];
    return self;
}

- (void)dealloc {
    [_morphology release];
    [super dealloc];
}

- (NSMorphology *)morphology { return _morphology; }

- (id)copyWithZone:(NSZone *)zone {
    NSInflectionRuleExplicit *copy = [[NSInflectionRuleExplicit allocWithZone:zone] initWithMorphology:_morphology];
    return copy;
}

- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (![other isKindOfClass:[NSInflectionRuleExplicit class]]) return NO;
    NSInflectionRuleExplicit *o = other;
    return (_morphology == nil && o->_morphology == nil) || [_morphology isEqual:o->_morphology];
}

- (NSUInteger)hash {
    return [_morphology hash];
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<%@: %p> { morphology = %@ }",
            NSStringFromClass([self class]), self, _morphology];
}

+ (BOOL)supportsSecureCoding { return YES; }

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    [coder encodeObject:_morphology forKey:@"NS.morphology"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSMorphology *morphology = [coder decodeObjectForKey:@"NS.morphology"];
    return [self initWithMorphology:morphology];
}

@end
