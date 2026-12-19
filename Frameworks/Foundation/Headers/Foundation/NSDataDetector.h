/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSRegularExpression.h>
#import <Foundation/NSTextCheckingResult.h>

@interface NSDataDetector : NSRegularExpression {
    NSTextCheckingTypes _checkingTypes;
    NSRegularExpression *_urlRegex;
    NSRegularExpression *_emailRegex;
    NSRegularExpression *_phoneRegex;
    NSRegularExpression *_dateRegex;
    NSRegularExpression *_addressRegex;
}

+ (NSDataDetector *)dataDetectorWithTypes:(NSTextCheckingTypes)checkingTypes error:(NSError **)error;
- (instancetype)initWithTypes:(NSTextCheckingTypes)checkingTypes error:(NSError **)error;

@property (readonly) NSTextCheckingTypes checkingTypes;

@end
