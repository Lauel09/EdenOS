/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSInflectionRule: API per macOS SDK Foundation/NSInflectionRule.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSMorphology.h>

@interface NSInflectionRule : NSObject <NSCopying, NSSecureCoding>

@property (class, readonly) NSInflectionRule *automaticRule;
+ (BOOL)canInflectLanguage:(NSString *)language;
@property (class, readonly) BOOL canInflectPreferredLocalization;

@end

@interface NSInflectionRuleExplicit : NSInflectionRule {
    NSMorphology *_morphology;
}

- (instancetype)initWithMorphology:(NSMorphology *)morphology;
@property (readonly, copy) NSMorphology *morphology;

@end
