/* ravynOS NSUserActivity: API per macOS SDK Foundation/NSUserActivity.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSArray.h>

@class NSUserActivity, NSInputStream, NSOutputStream, NSError;

@protocol NSUserActivityDelegate <NSObject>
@optional
- (void)userActivityWillSave:(NSUserActivity *)userActivity;
- (void)userActivityWasContinued:(NSUserActivity *)userActivity;
- (void)userActivity:(NSUserActivity *)userActivity didReceiveInputStream:(NSInputStream *)inputStream outputStream:(NSOutputStream *)outputStream;
@end

typedef NSString *NSUserActivityPersistentIdentifier;

@interface NSUserActivity : NSObject {
    NSString *_activityType;
    NSString *_title;
    NSMutableDictionary *_userInfo;
    NSSet *_requiredUserInfoKeys;
    BOOL _needsSave;
    NSURL *_webpageURL;
    NSURL *_referrerURL;
    NSDate *_expirationDate;
    NSSet *_keywords;
    BOOL _supportsContinuationStreams;
    id _delegate;
    NSString *_targetContentIdentifier;
    NSString *_persistentIdentifier;
    BOOL _current;
    BOOL _invalidated;
}

- (instancetype)initWithActivityType:(NSString *)activityType;

@property (readonly, copy) NSString *activityType;
@property (copy) NSString *title;
@property (copy) NSDictionary *userInfo;
- (void)addUserInfoEntriesFromDictionary:(NSDictionary *)otherDictionary;
@property (copy) NSSet *requiredUserInfoKeys;
@property BOOL needsSave;
@property (copy) NSURL *webpageURL;
@property (copy) NSURL *referrerURL;
@property (copy) NSDate *expirationDate;
@property (copy) NSSet *keywords;
@property BOOL supportsContinuationStreams;
@property (assign) id<NSUserActivityDelegate> delegate;
@property (copy) NSString *targetContentIdentifier;
- (void)becomeCurrent;
- (void)resignCurrent;
- (void)invalidate;
- (void)getContinuationStreamsWithCompletionHandler:(void (^)(NSInputStream *inputStream, NSOutputStream *outputStream, NSError *error))completionHandler;
@property (readonly, getter=isEligibleForHandoff) BOOL eligibleForHandoff;
@property (readonly, getter=isEligibleForSearch) BOOL eligibleForSearch;
@property (readonly, getter=isEligibleForPublicIndexing) BOOL eligibleForPublicIndexing;
@property (readonly, getter=isEligibleForPrediction) BOOL eligibleForPrediction;
@property (copy) NSUserActivityPersistentIdentifier persistentIdentifier;
+ (void)deleteSavedUserActivitiesWithPersistentIdentifiers:(NSArray *)persistentIdentifiers completionHandler:(void (^)(void))handler;
+ (void)deleteAllSavedUserActivitiesWithCompletionHandler:(void (^)(void))handler;

@end
