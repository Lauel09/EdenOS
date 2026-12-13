/* ravynOS NSBlockOperation, clean-room from the public Foundation/NSOperation.h
   interface and host behaviour probes. */
#import <Foundation/NSOperation.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSException.h>
#import <Foundation/NSString.h>

@implementation NSBlockOperation

+ (instancetype)blockOperationWithBlock:(void (^)(void))block {
    NSBlockOperation *op = [[[self alloc] init] autorelease];
    [op addExecutionBlock:block];
    return op;
}

- (instancetype)init {
    self = [super init];
    if (self) _blocks = [[NSMutableArray alloc] init];
    return self;
}
- (void)dealloc {
    [_blocks release];
    [super dealloc];
}

- (void)addExecutionBlock:(void (^)(void))block {
    if ([self isExecuting] || [self isFinished])
        [NSException raise:NSInvalidArgumentException
            format:@"blocks cannot be added after the operation has started executing or finished"];
    void (^copied)(void) = [block copy];
    [_blocks addObject:copied];
    [copied release];
}

- (NSArray *)executionBlocks {
    return [NSArray arrayWithArray:_blocks];
}

- (void)main {
    for (void (^block)(void) in _blocks) block();
}

@end
