/* ravynOS NSUserActivity, clean-room from the public
   Foundation/NSUserActivity.h interface and host behaviour probes. */
#import <Foundation/NSUserActivity.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSError.h>
#import <Foundation/NSException.h>
#import <Foundation/NSData.h>
#import <Foundation/NSStream.h>
#import <Foundation/NSThread.h>
#import <Block.h>
#include <stdio.h>

@interface _F12BlockRunner : NSObject {
    void (^_block)(void);
}
- (instancetype)initWithBlock:(void (^)(void))block;
- (void)run;
@end

@implementation _F12BlockRunner
- (instancetype)initWithBlock:(void (^)(void))block {
    self = [super init];
    if (self) _block = Block_copy(block);
    return self;
}
- (void)dealloc {
    Block_release(_block);
    [super dealloc];
}
- (void)run {
    _F12BlockRunner *keep = [self retain];
    if (_block) _block();
    [keep release];
}
@end

static NSError *F12StreamsError(void) {
    NSError *under = [[NSError alloc] initWithDomain:NSPOSIXErrorDomain code:45
        userInfo:[NSDictionary dictionaryWithObject:@"Activity doesn't support streams" forKey:NSLocalizedDescriptionKey]];
    NSDictionary *info = [NSDictionary dictionaryWithObjectsAndKeys:
        under, NSUnderlyingErrorKey,
        @"The requested operation couldn\u2019t be completed because the feature is not supported.", NSLocalizedDescriptionKey,
        nil];
    NSError *err = [[NSError alloc] initWithDomain:NSCocoaErrorDomain code:3328 userInfo:info];
    [under release];
    return [err autorelease];
}

@implementation NSUserActivity

- (instancetype)initWithActivityType:(NSString *)activityType {
    if (!activityType) {
        [NSException raise:NSInvalidArgumentException
            format:@"Caller did not provide an activityType, and this process does not have a NSUserActivityTypes in its Info.plist."];
    }
    self = [super init];
    if (self) {
        _activityType = [activityType copy];
        _userInfo = [[NSMutableDictionary alloc] init];
        _needsSave = YES;
    }
    return self;
}

- (instancetype)init {
    [NSException raise:NSInvalidArgumentException
        format:@"Caller did not provide an activityType, and this process does not have a NSUserActivityTypes in its Info.plist."];
    return [self initWithActivityType:nil];
}

- (void)dealloc {
    [_activityType release];
    [_title release];
    [_userInfo release];
    [_requiredUserInfoKeys release];
    [_webpageURL release];
    [_referrerURL release];
    [_expirationDate release];
    [_keywords release];
    [_targetContentIdentifier release];
    [_persistentIdentifier release];
    [super dealloc];
}

- (NSString *)activityType { return _activityType; }
- (NSString *)title { return _title; }
- (void)setTitle:(NSString *)v { [_title release]; _title = [v copy]; }

- (NSDictionary *)userInfo {
    return [[_userInfo copy] autorelease];
}

- (void)setUserInfo:(NSDictionary *)v {
    [_userInfo release];
    _userInfo = v ? [[v mutableCopy] retain] : [[NSMutableDictionary alloc] init];
}

- (void)addUserInfoEntriesFromDictionary:(NSDictionary *)other {
    if (!other) return;
    [_userInfo addEntriesFromDictionary:other];
}

- (NSSet *)requiredUserInfoKeys { return _requiredUserInfoKeys; }
- (void)setRequiredUserInfoKeys:(NSSet *)v { [_requiredUserInfoKeys release]; _requiredUserInfoKeys = [v copy]; }
- (BOOL)needsSave { return _needsSave; }
- (void)setNeedsSave:(BOOL)v { _needsSave = v; }
- (NSURL *)webpageURL { return _webpageURL; }
- (void)setWebpageURL:(NSURL *)v { [_webpageURL release]; _webpageURL = [v copy]; }
- (NSURL *)referrerURL { return _referrerURL; }
- (void)setReferrerURL:(NSURL *)v { [_referrerURL release]; _referrerURL = [v copy]; }
- (NSDate *)expirationDate { return _expirationDate; }
- (void)setExpirationDate:(NSDate *)v { [_expirationDate release]; _expirationDate = [v copy]; }
- (NSSet *)keywords { return _keywords; }
- (void)setKeywords:(NSSet *)v { [_keywords release]; _keywords = [v copy]; }
- (BOOL)supportsContinuationStreams { return _supportsContinuationStreams; }
- (void)setSupportsContinuationStreams:(BOOL)v { _supportsContinuationStreams = v; }
- (id<NSUserActivityDelegate>)delegate { return _delegate; }
- (void)setDelegate:(id<NSUserActivityDelegate>)v { _delegate = v; }
- (NSString *)targetContentIdentifier { return _targetContentIdentifier; }
- (void)setTargetContentIdentifier:(NSString *)v { [_targetContentIdentifier release]; _targetContentIdentifier = [v copy]; }
- (NSString *)persistentIdentifier { return _persistentIdentifier; }
- (void)setPersistentIdentifier:(NSString *)v { [_persistentIdentifier release]; _persistentIdentifier = [v copy]; }

- (BOOL)isEligibleForHandoff { return YES; }
- (BOOL)isEligibleForSearch { return NO; }
- (BOOL)isEligibleForPublicIndexing { return NO; }
- (BOOL)isEligibleForPrediction { return NO; }

- (void)becomeCurrent {
    if (_invalidated) return;
    _current = YES;
    if (_needsSave && _delegate && [_delegate respondsToSelector:@selector(userActivityWillSave:)]) {
        _needsSave = NO;
        [_delegate userActivityWillSave:self];
    }
}

- (void)resignCurrent {
    _current = NO;
}

- (void)invalidate {
    _invalidated = YES;
    _current = NO;
}

- (void)getContinuationStreamsWithCompletionHandler:(void (^)(NSInputStream *, NSOutputStream *, NSError *))handler {
    if (!handler) return;
    if (_supportsContinuationStreams && _current && !_invalidated) {
        NSInputStream *in = [NSInputStream inputStreamWithData:[NSData data]];
        NSOutputStream *out = [NSOutputStream outputStreamToMemory];
        handler(in, out, nil);
    } else {
        handler(nil, nil, F12StreamsError());
    }
}

+ (void)deleteSavedUserActivitiesWithPersistentIdentifiers:(NSArray *)ids completionHandler:(void (^)(void))handler {
    (void)ids;
    if (!handler) return;
    _F12BlockRunner *r = [[_F12BlockRunner alloc] initWithBlock:handler];
    [NSThread detachNewThreadSelector:@selector(run) toTarget:r withObject:nil];
    [r release];
}

+ (void)deleteAllSavedUserActivitiesWithCompletionHandler:(void (^)(void))handler {
    if (!handler) return;
    _F12BlockRunner *r = [[_F12BlockRunner alloc] initWithBlock:handler];
    [NSThread detachNewThreadSelector:@selector(run) toTarget:r withObject:nil];
    [r release];
}

@end
