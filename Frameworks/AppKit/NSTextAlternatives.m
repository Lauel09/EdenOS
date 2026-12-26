/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextAlternatives implementation. */
#import "NSTextAlternatives.h"

@implementation NSTextAlternatives {
    NSString *_primaryString;
    NSArray<NSString *> *_alternativeStrings;
    BOOL _lowConfidence;
}

- (instancetype)initWithPrimaryString:(NSString *)primaryString
                   alternativeStrings:(NSArray<NSString *> *)alternativeStrings {
    if (primaryString == nil) {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[NSTextAlternatives "
                           @"initWithPrimaryString:alternativeStrings:]: must "
                           @"have original text"];
    }
    if (alternativeStrings == nil) {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[NSTextAlternatives "
                           @"initWithPrimaryString:alternativeStrings:]: must "
                           @"have alternatives"];
    }
    self = [super init];
    if (self != nil) {
        _primaryString = [primaryString copy];
        _alternativeStrings = [alternativeStrings copy];
        _lowConfidence = YES;
    }
    return self;
}

- (void)dealloc {
    [_primaryString release];
    [_alternativeStrings release];
    [super dealloc];
}

- (NSString *)primaryString {
    return _primaryString;
}

- (NSArray<NSString *> *)alternativeStrings {
    return _alternativeStrings;
}

- (BOOL)isLowConfidence {
    return _lowConfidence;
}

@end
