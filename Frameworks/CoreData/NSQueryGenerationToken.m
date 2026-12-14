// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSQueryGenerationToken.h>
#import <Foundation/NSCoder.h>

static NSQueryGenerationToken *currentToken=nil;

@implementation NSQueryGenerationToken

+ (NSQueryGenerationToken *)currentQueryGenerationToken {
    if(currentToken==nil)
        currentToken=[[NSQueryGenerationToken alloc] init];
    return currentToken;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (id)copyWithZone:(NSZone *)zone {
    return [self retain];
}

- (void)encodeWithCoder:(NSCoder *)coder {
}

- (id)initWithCoder:(NSCoder *)coder {
    [self release];
    return [[NSQueryGenerationToken currentQueryGenerationToken] retain];
}

- (BOOL)isEqual:(id)other {
    return other==self || [other isKindOfClass:[NSQueryGenerationToken class]];
}

- (NSUInteger)hash {
    return (NSUInteger)[[self class] hash];
}

@end
