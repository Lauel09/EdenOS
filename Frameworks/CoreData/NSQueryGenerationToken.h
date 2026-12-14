// SPDX-License-Identifier: MPL-2.0
#import <Foundation/NSObject.h>

@interface NSQueryGenerationToken : NSObject <NSCopying, NSSecureCoding>

@property (class, readonly, strong) NSQueryGenerationToken *currentQueryGenerationToken;

@end
