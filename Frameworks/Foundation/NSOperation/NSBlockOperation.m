/* ravynOS NSBlockOperation, clean-room from the public Foundation/NSOperation.h
   interface and host behaviour probes. */
#import <Foundation/NSOperation.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSException.h>
#import <Foundation/NSString.h>
#include <Block.h>
#include <stdio.h>
#include <objc/runtime.h>

@implementation NSBlockOperation

+ (instancetype)blockOperationWithBlock:(void (^)(void))block {
    return [[[self alloc] initWithBlock:block] autorelease];
}

- (instancetype)init {
    self = [super init];
    if (self) _blocks = [[NSMutableArray alloc] init];
    return self;
}
- (instancetype)initWithBlock:(void (^)(void))block {
    if (block == nil)
        [NSException raise:NSInvalidArgumentException
            format:@"*** -[%@ initWithBlock:]: block is nil", NSStringFromClass([self class])];
    self = [self init];
    if (self) [self addExecutionBlock:block];
    return self;
}
- (void)dealloc {
    [_blocks release];
    [super dealloc];
}

- (void)addExecutionBlock:(void (^)(void))block {
    if ([self isExecuting] || [self isFinished])
        [NSException raise:NSInvalidArgumentException
            format:@"*** -[%@ addExecutionBlock:]: blocks cannot be added after the operation has started executing or finished", NSStringFromClass([self class])];
    void (^copied)(void) = Block_copy(block);
    [_blocks addObject:copied];
    Block_release(copied);
}

- (NSArray *)executionBlocks {
    return [NSArray arrayWithArray:_blocks];
}

- (void)main {
    for (void (^block)(void) in _blocks) block();
}

@end
