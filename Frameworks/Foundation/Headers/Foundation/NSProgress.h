/* ravynOS NSProgress: API per macOS SDK Foundation/NSProgress.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSString.h>
#import <Foundation/NSNumber.h>

@class NSURL;

typedef NSString *NSProgressKind;
typedef NSString *NSProgressUserInfoKey;
typedef NSString *NSProgressFileOperationKind;

FOUNDATION_EXPORT NSProgressKind const NSProgressKindFile;
FOUNDATION_EXPORT NSProgressFileOperationKind const NSProgressFileOperationKindDownloading;
FOUNDATION_EXPORT NSProgressFileOperationKind const NSProgressFileOperationKindDecompressingAfterDownloading;
FOUNDATION_EXPORT NSProgressFileOperationKind const NSProgressFileOperationKindReceiving;
FOUNDATION_EXPORT NSProgressFileOperationKind const NSProgressFileOperationKindCopying;
FOUNDATION_EXPORT NSProgressFileOperationKind const NSProgressFileOperationKindUploading;
FOUNDATION_EXPORT NSProgressFileOperationKind const NSProgressFileOperationKindDuplicating;
FOUNDATION_EXPORT NSProgressUserInfoKey const NSProgressEstimatedTimeRemainingKey;
FOUNDATION_EXPORT NSProgressUserInfoKey const NSProgressThroughputKey;
FOUNDATION_EXPORT NSProgressUserInfoKey const NSProgressFileOperationKindKey;
FOUNDATION_EXPORT NSProgressUserInfoKey const NSProgressFileURLKey;
FOUNDATION_EXPORT NSProgressUserInfoKey const NSProgressFileTotalCountKey;
FOUNDATION_EXPORT NSProgressUserInfoKey const NSProgressFileCompletedCountKey;
FOUNDATION_EXPORT NSProgressUserInfoKey const NSProgressFileAnimationImageKey;
FOUNDATION_EXPORT NSProgressUserInfoKey const NSProgressFileAnimationImageOriginalRectKey;
FOUNDATION_EXPORT NSProgressUserInfoKey const NSProgressFileIconKey;

@class NSProgress;

@interface NSProgress : NSObject {
    long long _totalUnitCount;
    long long _completedUnitCount;
    NSMutableDictionary *_userInfo;
    NSString *_kind;
    NSString *_localizedDescription;
    NSString *_localizedAdditionalDescription;
    BOOL _cancellable;
    BOOL _pausable;
    BOOL _cancelled;
    BOOL _paused;
    id _cancellationHandler;
    id _pausingHandler;
    id _resumingHandler;
    NSMutableArray *_children;
    NSProgress *_parent;
    long long _pendingFromParent;
    BOOL _creditedToParent;
}

+ (NSProgress *)currentProgress;
+ (NSProgress *)progressWithTotalUnitCount:(long long)unitCount;
+ (NSProgress *)discreteProgressWithTotalUnitCount:(long long)unitCount;
+ (NSProgress *)progressWithTotalUnitCount:(long long)unitCount parent:(NSProgress *)parent pendingUnitCount:(long long)portionOfParentTotalUnitCount;
- (instancetype)initWithParent:(NSProgress *)parentProgressOrNil userInfo:(NSDictionary *)userInfoOrNil;
- (void)becomeCurrentWithPendingUnitCount:(long long)unitCount;
- (void)performAsCurrentWithPendingUnitCount:(long long)unitCount usingBlock:(void (^)(void))work;
- (void)resignCurrent;
- (void)addChild:(NSProgress *)child withPendingUnitCount:(long long)inUnitCount;

@property long long totalUnitCount;
@property long long completedUnitCount;
@property (copy) NSString *localizedDescription;
@property (copy) NSString *localizedAdditionalDescription;
@property (getter=isCancellable) BOOL cancellable;
@property (getter=isPausable) BOOL pausable;
@property (readonly, getter=isCancelled) BOOL cancelled;
@property (readonly, getter=isPaused) BOOL paused;
@property (copy) void (^cancellationHandler)(void);
@property (copy) void (^pausingHandler)(void);
@property (copy) void (^resumingHandler)(void);
- (void)setUserInfoObject:(id)objectOrNil forKey:(NSProgressUserInfoKey)key;
@property (readonly, getter=isIndeterminate) BOOL indeterminate;
@property (readonly) double fractionCompleted;
@property (readonly, getter=isFinished) BOOL finished;
- (void)cancel;
- (void)pause;
- (void)resume;
@property (readonly, copy) NSDictionary *userInfo;
@property (copy) NSProgressKind kind;
@property (copy) NSNumber *estimatedTimeRemaining;
@property (copy) NSNumber *throughput;
@property (copy) NSProgressFileOperationKind fileOperationKind;
@property (copy) NSURL *fileURL;
@property (copy) NSNumber *fileTotalCount;
@property (copy) NSNumber *fileCompletedCount;
- (void)publish;
- (void)unpublish;
+ (id)addSubscriberForFileURL:(NSURL *)url withPublishingHandler:(id)publishingHandler;
+ (void)removeSubscriber:(id)subscriber;
@property (readonly, getter=isOld) BOOL old;

@end

@protocol NSProgressReporting <NSObject>
@property (readonly) NSProgress *progress;
@end
