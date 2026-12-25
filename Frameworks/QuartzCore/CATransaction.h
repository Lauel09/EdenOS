#import <Foundation/NSObject.h>
#import <QuartzCore/CABase.h>

@class CAMediaTimingFunction;

CA_EXPORT NSString *const kCATransactionAnimationDuration;
CA_EXPORT NSString *const kCATransactionDisableActions;
CA_EXPORT NSString *const kCATransactionAnimationTimingFunction;
CA_EXPORT NSString *const kCATransactionCompletionBlock;

typedef enum CATransactionPhase {
    kCATransactionPhaseNull = -1,
    kCATransactionPhasePreLayout = 0,
    kCATransactionPhasePreCommit = 1,
    kCATransactionPhasePostCommit = 2,
    kCATransactionPhasePostLayout = 3,
    kCATransactionPhasePreUpdate = 4,
    kCATransactionPhasePostDraw = 5,
} CATransactionPhase;

@interface CATransaction : NSObject

+ (BOOL)disableActions;
+ (CFTimeInterval)animationDuration;
+ (CAMediaTimingFunction *)animationTimingFunction;
+ (void (^)(void))completionBlock;
+ valueForKey:(NSString *)key;

+ (void)setAnimationDuration:(CFTimeInterval)value;
+ (void)setAnimationTimingFunction:(CAMediaTimingFunction *)value;
+ (void)setCompletionBlock:(void (^)(void))value;
+ (void)setDisableActions:(BOOL)value;
+ (void)setValue:value forKey:(NSString *)key;

+ (BOOL)addCommitHandler:(void (^)(void))block forPhase:(CATransactionPhase)phase;

+ (void)begin;
+ (void)commit;
+ (void)flush;

+ (void)lock;
+ (void)unlock;

@end
