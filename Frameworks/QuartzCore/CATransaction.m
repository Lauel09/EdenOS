#import <QuartzCore/CATransaction.h>
#import <QuartzCore/CALayerContext.h>
#import <QuartzCore/CARenderServer.h>
#import <Foundation/Foundation.h>
#import <Foundation/Foundation.h>
#import <Foundation/Foundation.h>
#import <Foundation/NSThread-Private.h>
#import "CATransactionGroup.h"

NSString * const kCATransactionAnimationDuration=@"animationDuration";
NSString * const kCATransactionDisableActions=@"disableActions";
NSString * const kCATransactionAnimationTimingFunction=@"animationTimingFunction";
NSString * const kCATransactionCompletionBlock=@"completionBlock";

@implementation CATransaction

static NSMutableArray *transactionStack(){
   NSMutableDictionary *shared=[NSCurrentThread() sharedDictionary];
   id                   stack=[shared objectForKey:@"CATransactionStack"];

   if(stack==nil){
    stack=[NSMutableArray array];
    [shared setObject:stack forKey:@"CATransactionStack"];
   }

   return stack;
}

static CATransactionGroup *currentTransactionGroup(){
   return [transactionStack() lastObject];
}

static CATransactionGroup *createImplicitTransactionGroupIfNeeded(){
   CATransactionGroup *check=currentTransactionGroup();

   if(check==nil){
    check=[[CATransactionGroup alloc] init];

    [transactionStack() addObject:check];
    [check release];
    [[NSRunLoop currentRunLoop] performSelector:@selector(commit) target:[CATransaction class] argument:nil order:0 modes:[NSArray arrayWithObject:NSDefaultRunLoopMode]];
   }

   return check;
}

+valueForKey:(NSString *)key {
   NSArray *stack=transactionStack();

   for(NSInteger i=[stack count]-1;i>=0;i--){
    id value=[[stack objectAtIndex:i] valueForKey:key];

    if(value!=nil)
     return value;
   }

   if([key isEqualToString:kCATransactionAnimationDuration])
    return [NSNumber numberWithDouble:0.25];
   if([key isEqualToString:kCATransactionDisableActions])
    return [NSNumber numberWithBool:NO];

   return nil;
}

+(BOOL)disableActions {
   return [[self valueForKey:kCATransactionDisableActions] boolValue];
}

+(CFTimeInterval)animationDuration {
   return [[self valueForKey:kCATransactionAnimationDuration] doubleValue];
}

+(CAMediaTimingFunction *)animationTimingFunction {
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
   [self setValue:value forKey:kCATransactionCompletionBlock];
}

+ (void)_runCompletionBlock:(id)block {
   void (^completion)(void)=block;

   completion();
}

+ (void)setDisableActions:(BOOL)value {
   [self setValue:[NSNumber numberWithBool:value] forKey:kCATransactionDisableActions];
}

+ (void)setValue:value forKey:(NSString *)key {
   [createImplicitTransactionGroupIfNeeded() setValue:value forKey:key];
}

+ (void)begin {
   CATransactionGroup *group=[[CATransactionGroup alloc] init];

   [transactionStack() addObject:group];
   [group release];
}

+ (void)commit {
   NSMutableArray *stack=transactionStack();

   if([stack count]>0){
    CATransactionGroup *group=[stack lastObject];
    id completion=[group valueForKey:kCATransactionCompletionBlock];

    [stack removeLastObject];
    if(completion!=nil)
     [[NSRunLoop currentRunLoop] performSelector:@selector(_runCompletionBlock:)
        target:[CATransaction class] argument:completion order:0
        modes:[NSArray arrayWithObject:NSDefaultRunLoopMode]];
   }
   if([stack count]==0)
    _CACommitAllClients();
}

+ (void)flush {
   _CACommitAllClients();
}

+ (void)lock {
}

+ (void)unlock {
}

@end
