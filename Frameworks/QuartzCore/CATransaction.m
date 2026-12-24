#import <Foundation/Foundation.h>
#import <Foundation/NSThread-Private.h>
#import <QuartzCore/CALayerContext.h>
#import <QuartzCore/CARenderServer.h>
#import <QuartzCore/CATransaction.h>
#import "CATransactionGroup.h"
#include <pthread.h>

NSString *const kCATransactionAnimationDuration = @"animationDuration";
NSString *const kCATransactionDisableActions = @"disableActions";
NSString *const kCATransactionAnimationTimingFunction = @"animationTimingFunction";
NSString *const kCATransactionCompletionBlock = @"completionBlock";

static pthread_mutex_t s_transaction_lock;
static pthread_once_t s_transaction_lock_once = PTHREAD_ONCE_INIT;

static void initTransactionLock(void) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&s_transaction_lock, &attr);
    pthread_mutexattr_destroy(&attr);
}

@implementation CATransaction

static NSMutableArray *transactionStack(void) {
    NSMutableDictionary *shared = [NSCurrentThread() sharedDictionary];
    id stack = [shared objectForKey:@"CATransactionStack"];

    if (stack == nil) {
        stack = [NSMutableArray array];
        [shared setObject:stack forKey:@"CATransactionStack"];
    }

    return stack;
}

static CATransactionGroup *currentTransactionGroup(void) {
    return [transactionStack() lastObject];
}

static CATransactionGroup *createImplicitTransactionGroupIfNeeded(void) {
    CATransactionGroup *check = currentTransactionGroup();

    if (check == nil) {
        check = [[CATransactionGroup alloc] init];

        [transactionStack() addObject:check];
        [check release];
        [[NSRunLoop currentRunLoop] performSelector:@selector(commit)
                                             target:[CATransaction class]
                                           argument:nil
                                              order:0
                                              modes:[NSArray arrayWithObject:NSDefaultRunLoopMode]];
    }

    return check;
}

+ (id)valueForKey:(NSString *)key {
    if (key == nil) {
        return nil;
    }
    NSArray *stack = transactionStack();

    for (NSInteger i = (NSInteger)[stack count] - 1; i >= 0; i--) {
        id value = [[stack objectAtIndex:(NSUInteger)i] valueForKey:key];

        if (value != nil) {
            if (value == [NSNull null]) {
                if ([key isEqualToString:kCATransactionAnimationDuration]) {
                    return [NSNumber numberWithDouble:0.0];
                }
                if ([key isEqualToString:kCATransactionDisableActions]) {
                    return [NSNumber numberWithBool:NO];
                }
                return nil;
            }
            return value;
        }
    }

    if ([key isEqualToString:kCATransactionAnimationDuration]) {
        return [NSNumber numberWithDouble:0.25];
    }
    if ([key isEqualToString:kCATransactionDisableActions]) {
        return [NSNumber numberWithBool:NO];
    }

    return nil;
}

+ (BOOL)disableActions {
    return [[self valueForKey:kCATransactionDisableActions] boolValue];
}

+ (CFTimeInterval)animationDuration {
    return [[self valueForKey:kCATransactionAnimationDuration] doubleValue];
}

+ (CAMediaTimingFunction *)animationTimingFunction {
    return [self valueForKey:kCATransactionAnimationTimingFunction];
}

+ (void)setAnimationDuration:(CFTimeInterval)value {
    [self setValue:[NSNumber numberWithDouble:value] forKey:kCATransactionAnimationDuration];
}

+ (void)setAnimationTimingFunction:(CAMediaTimingFunction *)value {
    [self setValue:value forKey:kCATransactionAnimationTimingFunction];
}

+ (void (^)(void))completionBlock {
    return [self valueForKey:kCATransactionCompletionBlock];
}

+ (void)setCompletionBlock:(void (^)(void))value {
    void (^copied)(void) = value != nil ? [[value copy] autorelease] : nil;
    [self setValue:copied forKey:kCATransactionCompletionBlock];
}

+ (void)_runCompletionBlock:(id)block {
    void (^completion)(void) = block;

    if (completion != nil) {
        completion();
    }
}

+ (void)setDisableActions:(BOOL)value {
    [self setValue:[NSNumber numberWithBool:value] forKey:kCATransactionDisableActions];
}

+ (void)setValue:(id)value forKey:(NSString *)key {
    if (key == nil) {
        return;
    }
    if (value != nil && [key isEqualToString:kCATransactionCompletionBlock]) {
        value = [[value copy] autorelease];
    }
    [createImplicitTransactionGroupIfNeeded() setValue:value forKey:key];
}

+ (void)begin {
    CATransactionGroup *group = [[CATransactionGroup alloc] init];

    [transactionStack() addObject:group];
    [group release];
}

+ (void)commit {
    NSMutableArray *stack = transactionStack();

    if ([stack count] > 0) {
        CATransactionGroup *group = [stack lastObject];
        id completion = [group valueForKey:kCATransactionCompletionBlock];
        if (completion == [NSNull null]) {
            completion = nil;
        }
        if (completion != nil) {
            completion = [completion copy];
        }

        [stack removeLastObject];
        if (completion != nil) {
            [[NSRunLoop currentRunLoop]
                performSelector:@selector(_runCompletionBlock:)
                         target:[CATransaction class]
                       argument:completion
                          order:0
                          modes:[NSArray arrayWithObject:NSDefaultRunLoopMode]];
            [completion release];
        }
    }
    if ([stack count] == 0) {
        _CACommitAllClients();
    }
}

+ (void)flush {
    _CACommitAllClients();
}

+ (void)lock {
    pthread_once(&s_transaction_lock_once, initTransactionLock);
    pthread_mutex_lock(&s_transaction_lock);
}

+ (void)unlock {
    pthread_once(&s_transaction_lock_once, initTransactionLock);
    pthread_mutex_unlock(&s_transaction_lock);
}

@end
