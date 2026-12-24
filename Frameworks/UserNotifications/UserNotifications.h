/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * UserNotifications.h -- Public umbrella header for EdenOS UserNotifications.framework.
 */

#ifndef EDEN_USER_NOTIFICATIONS_H
#define EDEN_USER_NOTIFICATIONS_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

FOUNDATION_EXPORT NSString *const UNErrorDomain;
FOUNDATION_EXPORT NSString *const UNNotificationDefaultActionIdentifier;
FOUNDATION_EXPORT NSString *const UNNotificationDismissActionIdentifier;

FOUNDATION_EXPORT NSString *const UNNotificationAttachmentOptionsTypeHintKey;
FOUNDATION_EXPORT NSString *const UNNotificationAttachmentOptionsThumbnailHiddenKey;
FOUNDATION_EXPORT NSString *const UNNotificationAttachmentOptionsThumbnailClippingRectKey;
FOUNDATION_EXPORT NSString *const UNNotificationAttachmentOptionsThumbnailTimeKey;

typedef NSString *UNNotificationSoundName;

typedef NS_ENUM(NSInteger, UNErrorCode) {
    UNErrorCodeNotificationsNotAllowed = 1,

    UNErrorCodeAttachmentInvalidURL = 100,
    UNErrorCodeAttachmentUnrecognizedType = 101,
    UNErrorCodeAttachmentInvalidFileSize = 102,
    UNErrorCodeAttachmentNotInDataStore = 103,
    UNErrorCodeAttachmentMoveIntoDataStoreFailed = 104,
    UNErrorCodeAttachmentCorrupt = 105,

    UNErrorCodeNotificationInvalidNoDate = 1400,
    UNErrorCodeNotificationInvalidNoContent = 1401,

    UNErrorCodeContentProvidingObjectNotAllowed = 1500,
    UNErrorCodeContentProvidingInvalid = 1501,

    UNErrorCodeBadgeInputInvalid = 1600,
};

typedef NS_OPTIONS(NSUInteger, UNAuthorizationOptions) {
    UNAuthorizationOptionNone = 0,
    UNAuthorizationOptionBadge = (1 << 0),
    UNAuthorizationOptionSound = (1 << 1),
    UNAuthorizationOptionAlert = (1 << 2),
    UNAuthorizationOptionCarPlay = (1 << 3),
    UNAuthorizationOptionCriticalAlert = (1 << 4),
    UNAuthorizationOptionProvidesAppNotificationSettings = (1 << 5),
    UNAuthorizationOptionProvisional = (1 << 6),
    UNAuthorizationOptionAnnouncement = (1 << 7),
};

typedef NS_ENUM(NSInteger, UNAuthorizationStatus) {
    UNAuthorizationStatusNotDetermined = 0,
    UNAuthorizationStatusDenied = 1,
    UNAuthorizationStatusAuthorized = 2,
    UNAuthorizationStatusProvisional = 3,
    UNAuthorizationStatusEphemeral = 4,
};

typedef NS_ENUM(NSInteger, UNShowPreviewsSetting) {
    UNShowPreviewsSettingAlways = 0,
    UNShowPreviewsSettingWhenAuthenticated = 1,
    UNShowPreviewsSettingNever = 2,
};

typedef NS_ENUM(NSInteger, UNNotificationSetting) {
    UNNotificationSettingNotSupported = 0,
    UNNotificationSettingDisabled = 1,
    UNNotificationSettingEnabled = 2,
};

typedef NS_ENUM(NSInteger, UNAlertStyle) {
    UNAlertStyleNone = 0,
    UNAlertStyleBanner = 1,
    UNAlertStyleAlert = 2,
};

typedef NS_ENUM(NSUInteger, UNNotificationInterruptionLevel) {
    UNNotificationInterruptionLevelPassive = 0,
    UNNotificationInterruptionLevelActive = 1,
    UNNotificationInterruptionLevelTimeSensitive = 2,
    UNNotificationInterruptionLevelCritical = 3,
};

typedef NS_OPTIONS(NSUInteger, UNNotificationPresentationOptions) {
    UNNotificationPresentationOptionNone = 0,
    UNNotificationPresentationOptionBadge = (1 << 0),
    UNNotificationPresentationOptionSound = (1 << 1),
    UNNotificationPresentationOptionAlert = (1 << 2),
    UNNotificationPresentationOptionList = (1 << 3),
    UNNotificationPresentationOptionBanner = (1 << 4),
};

typedef NS_OPTIONS(NSUInteger, UNNotificationActionOptions) {
    UNNotificationActionOptionNone = 0,
    UNNotificationActionOptionAuthenticationRequired = (1 << 0),
    UNNotificationActionOptionDestructive = (1 << 1),
    UNNotificationActionOptionForeground = (1 << 2),
};

typedef NS_OPTIONS(NSUInteger, UNNotificationCategoryOptions) {
    UNNotificationCategoryOptionNone = 0,
    UNNotificationCategoryOptionCustomDismissAction = (1 << 0),
    UNNotificationCategoryOptionAllowInCarPlay = (1 << 1),
    UNNotificationCategoryOptionHiddenPreviewsShowTitle = (1 << 2),
    UNNotificationCategoryOptionHiddenPreviewsShowSubtitle = (1 << 3),
};

@interface UNNotificationAttachment : NSObject <NSCopying, NSSecureCoding> {
@private
    NSString *_identifier;
    NSURL *_URL;
    NSString *_type;
    NSDictionary *_options;
}
@property(nonatomic, copy, readonly) NSString *identifier;
@property(nonatomic, copy, readonly) NSURL *URL;
@property(nonatomic, copy, readonly) NSString *type;

+ (nullable instancetype)attachmentWithIdentifier:(NSString *)identifier
                                              URL:(NSURL *)URL
                                          options:(nullable NSDictionary *)options
                                            error:(NSError *_Nullable *_Nullable)error;

- (instancetype)init NS_UNAVAILABLE;
@end

@interface UNNotificationSound : NSObject <NSCopying, NSSecureCoding>
+ (instancetype)defaultSound;
+ (instancetype)defaultCriticalSound;
+ (instancetype)defaultCriticalSoundWithAudioVolume:(float)volume;
+ (instancetype)soundNamed:(UNNotificationSoundName)name;
+ (instancetype)criticalSoundNamed:(UNNotificationSoundName)name;
+ (instancetype)criticalSoundNamed:(UNNotificationSoundName)name withAudioVolume:(float)volume;
@property(nonatomic, copy, readonly) NSString *name;
@end

@interface UNNotificationContent : NSObject <NSCopying, NSMutableCopying, NSSecureCoding> {
@protected
    NSArray<UNNotificationAttachment *> *_attachments;
    NSString *_title;
    NSString *_subtitle;
    NSString *_body;
    NSNumber *_badge;
    UNNotificationSound *_sound;
    NSString *_launchImageName;
    NSDictionary *_userInfo;
    NSString *_categoryIdentifier;
    NSString *_threadIdentifier;
    NSString *_targetContentIdentifier;
    UNNotificationInterruptionLevel _interruptionLevel;
    double _relevanceScore;
    NSString *_filterCriteria;
}
@property(nonatomic, copy, readonly) NSArray<UNNotificationAttachment *> *attachments;
@property(nonatomic, copy, readonly, nullable) NSString *title;
@property(nonatomic, copy, readonly, nullable) NSString *subtitle;
@property(nonatomic, copy, readonly, nullable) NSString *body;
@property(nonatomic, copy, readonly, nullable) NSNumber *badge;
@property(nonatomic, copy, readonly, nullable) UNNotificationSound *sound;
@property(nonatomic, copy, readonly) NSString *launchImageName;
@property(nonatomic, copy, readonly, nullable) NSDictionary *userInfo;
@property(nonatomic, copy, readonly) NSString *categoryIdentifier;
@property(nonatomic, copy, readonly) NSString *threadIdentifier;
@property(nonatomic, copy, readonly, nullable) NSString *targetContentIdentifier;
@property(nonatomic, assign, readonly) UNNotificationInterruptionLevel interruptionLevel;
@property(nonatomic, assign, readonly) double relevanceScore;
@property(nonatomic, copy, readonly, nullable) NSString *filterCriteria;
@end

@interface UNMutableNotificationContent : UNNotificationContent
@property(nonatomic, copy) NSArray<UNNotificationAttachment *> *attachments;
@property(nonatomic, copy, nullable) NSString *title;
@property(nonatomic, copy, nullable) NSString *subtitle;
@property(nonatomic, copy, nullable) NSString *body;
@property(nonatomic, copy, nullable) NSNumber *badge;
@property(nonatomic, copy, nullable) UNNotificationSound *sound;
@property(nonatomic, copy) NSString *launchImageName;
@property(nonatomic, copy, nullable) NSDictionary *userInfo;
@property(nonatomic, copy) NSString *categoryIdentifier;
@property(nonatomic, copy) NSString *threadIdentifier;
@property(nonatomic, copy, nullable) NSString *targetContentIdentifier;
@property(nonatomic, assign) UNNotificationInterruptionLevel interruptionLevel;
@property(nonatomic, assign) double relevanceScore;
@property(nonatomic, copy, nullable) NSString *filterCriteria;
@end

@interface UNNotificationTrigger : NSObject <NSCopying, NSSecureCoding> {
@protected
    BOOL _repeats;
}
@property(nonatomic, readonly) BOOL repeats;
@end

@interface UNTimeIntervalNotificationTrigger : UNNotificationTrigger {
@private
    NSTimeInterval _timeInterval;
    NSDate *_createdAt;
}
@property(nonatomic, readonly) NSTimeInterval timeInterval;
+ (instancetype)triggerWithTimeInterval:(NSTimeInterval)timeInterval repeats:(BOOL)repeats;
- (nullable NSDate *)nextTriggerDate;
@end

@interface UNCalendarNotificationTrigger : UNNotificationTrigger {
@private
    NSDateComponents *_dateComponents;
}
@property(nonatomic, copy, readonly) NSDateComponents *dateComponents;
+ (instancetype)triggerWithDateMatchingComponents:(NSDateComponents *)dateComponents repeats:(BOOL)repeats;
- (nullable NSDate *)nextTriggerDate;
@end

@interface UNNotificationAction : NSObject <NSCopying, NSSecureCoding> {
@protected
    NSString *_identifier;
    NSString *_title;
    UNNotificationActionOptions _options;
}
@property(nonatomic, copy, readonly) NSString *identifier;
@property(nonatomic, copy, readonly) NSString *title;
@property(nonatomic, readonly) UNNotificationActionOptions options;
+ (instancetype)actionWithIdentifier:(NSString *)identifier
                               title:(NSString *)title
                             options:(UNNotificationActionOptions)options;
@end

@interface UNTextInputNotificationAction : UNNotificationAction {
@private
    NSString *_textInputButtonTitle;
    NSString *_textInputPlaceholder;
}
@property(nonatomic, copy, readonly) NSString *textInputButtonTitle;
@property(nonatomic, copy, readonly) NSString *textInputPlaceholder;
+ (instancetype)actionWithIdentifier:(NSString *)identifier
                               title:(NSString *)title
                             options:(UNNotificationActionOptions)options
                textInputButtonTitle:(NSString *)textInputButtonTitle
                textInputPlaceholder:(NSString *)textInputPlaceholder;
@end

@interface UNNotificationCategory : NSObject <NSCopying, NSSecureCoding> {
@private
    NSString *_identifier;
    NSArray<UNNotificationAction *> *_actions;
    NSArray<NSString *> *_intentIdentifiers;
    UNNotificationCategoryOptions _options;
    NSString *_hiddenPreviewsBodyPlaceholder;
    NSString *_categorySummaryFormat;
}
@property(nonatomic, copy, readonly) NSString *identifier;
@property(nonatomic, copy, readonly) NSArray<UNNotificationAction *> *actions;
@property(nonatomic, copy, readonly) NSArray<NSString *> *intentIdentifiers;
@property(nonatomic, readonly) UNNotificationCategoryOptions options;
@property(nonatomic, copy, readonly) NSString *hiddenPreviewsBodyPlaceholder;
@property(nonatomic, copy, readonly) NSString *categorySummaryFormat;
+ (instancetype)categoryWithIdentifier:(NSString *)identifier
                               actions:(NSArray<UNNotificationAction *> *)actions
                     intentIdentifiers:(NSArray<NSString *> *)intentIdentifiers
                               options:(UNNotificationCategoryOptions)options;
+ (instancetype)categoryWithIdentifier:(NSString *)identifier
                               actions:(NSArray<UNNotificationAction *> *)actions
                     intentIdentifiers:(NSArray<NSString *> *)intentIdentifiers
         hiddenPreviewsBodyPlaceholder:(NSString *)hiddenPreviewsBodyPlaceholder
                               options:(UNNotificationCategoryOptions)options;
+ (instancetype)categoryWithIdentifier:(NSString *)identifier
                               actions:(NSArray<UNNotificationAction *> *)actions
                     intentIdentifiers:(NSArray<NSString *> *)intentIdentifiers
         hiddenPreviewsBodyPlaceholder:(nullable NSString *)hiddenPreviewsBodyPlaceholder
                 categorySummaryFormat:(nullable NSString *)categorySummaryFormat
                               options:(UNNotificationCategoryOptions)options;
@end

@interface UNNotificationRequest : NSObject <NSCopying, NSSecureCoding> {
@private
    NSString *_identifier;
    UNNotificationContent *_content;
    UNNotificationTrigger *_trigger;
}
@property(nonatomic, copy, readonly) NSString *identifier;
@property(nonatomic, copy, readonly) UNNotificationContent *content;
@property(nonatomic, copy, readonly, nullable) UNNotificationTrigger *trigger;
+ (instancetype)requestWithIdentifier:(NSString *)identifier
                              content:(UNNotificationContent *)content
                              trigger:(nullable UNNotificationTrigger *)trigger;
@end

@interface UNNotification : NSObject <NSCopying, NSSecureCoding> {
@private
    NSDate *_date;
    UNNotificationRequest *_request;
    BOOL _dndSuppressed;
}
@property(nonatomic, copy, readonly) NSDate *date;
@property(nonatomic, copy, readonly) UNNotificationRequest *request;
@property(nonatomic, readonly) BOOL dndSuppressed;
@end

@interface UNNotificationResponse : NSObject <NSCopying, NSSecureCoding> {
@protected
    UNNotification *_notification;
    NSString *_actionIdentifier;
}
@property(nonatomic, copy, readonly) UNNotification *notification;
@property(nonatomic, copy, readonly) NSString *actionIdentifier;
@end

@interface UNTextInputNotificationResponse : UNNotificationResponse {
@private
    NSString *_userText;
}
@property(nonatomic, copy, readonly) NSString *userText;
@end

@interface UNNotificationSettings : NSObject <NSCopying, NSSecureCoding> {
@private
    UNAuthorizationStatus _authorizationStatus;
    UNNotificationSetting _soundSetting;
    UNNotificationSetting _badgeSetting;
    UNNotificationSetting _alertSetting;
    UNNotificationSetting _notificationCenterSetting;
    UNNotificationSetting _lockScreenSetting;
    UNAlertStyle _alertStyle;
    UNShowPreviewsSetting _showPreviewsSetting;
    UNNotificationSetting _criticalAlertSetting;
    BOOL _providesAppNotificationSettings;
    UNNotificationSetting _timeSensitiveSetting;
    UNNotificationSetting _scheduledDeliverySetting;
    UNNotificationSetting _directMessagesSetting;
}
@property(nonatomic, readonly) UNAuthorizationStatus authorizationStatus;
@property(nonatomic, readonly) UNNotificationSetting soundSetting;
@property(nonatomic, readonly) UNNotificationSetting badgeSetting;
@property(nonatomic, readonly) UNNotificationSetting alertSetting;
@property(nonatomic, readonly) UNNotificationSetting notificationCenterSetting;
@property(nonatomic, readonly) UNNotificationSetting lockScreenSetting;
@property(nonatomic, readonly) UNAlertStyle alertStyle;
@property(nonatomic, readonly) UNShowPreviewsSetting showPreviewsSetting;
@property(nonatomic, readonly) UNNotificationSetting criticalAlertSetting;
@property(nonatomic, readonly) BOOL providesAppNotificationSettings;
@property(nonatomic, readonly) UNNotificationSetting timeSensitiveSetting;
@property(nonatomic, readonly) UNNotificationSetting scheduledDeliverySetting;
@property(nonatomic, readonly) UNNotificationSetting directMessagesSetting;
@end

@class UNUserNotificationCenter;

@protocol UNUserNotificationCenterDelegate <NSObject>
@optional
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
       willPresentNotification:(UNNotification *)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions options))completionHandler;
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
didReceiveNotificationResponse:(UNNotificationResponse *)response
         withCompletionHandler:(void (^)(void))completionHandler;
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
    openSettingsForNotification:(nullable UNNotification *)notification;
@end

@interface UNUserNotificationCenter : NSObject
@property(nonatomic, assign, nullable) id<UNUserNotificationCenterDelegate> delegate;
@property(nonatomic, readonly) BOOL supportsContentExtensions;

+ (UNUserNotificationCenter *)currentNotificationCenter;

- (void)requestAuthorizationWithOptions:(UNAuthorizationOptions)options
                      completionHandler:(void (^)(BOOL granted, NSError *_Nullable error))completionHandler;
- (void)getNotificationSettingsWithCompletionHandler:(void (^)(UNNotificationSettings *settings))completionHandler;

- (void)setNotificationCategories:(NSSet *)categories;
- (void)getNotificationCategoriesWithCompletionHandler:(void (^)(NSSet *categories))completionHandler;

- (void)addNotificationRequest:(UNNotificationRequest *)request
         withCompletionHandler:(nullable void (^)(NSError *_Nullable error))completionHandler;
- (void)getPendingNotificationRequestsWithCompletionHandler:(void (^)(NSArray<UNNotificationRequest *> *requests))completionHandler;
- (void)removePendingNotificationRequestsWithIdentifiers:(NSArray<NSString *> *)identifiers;
- (void)removeAllPendingNotificationRequests;

- (void)getDeliveredNotificationsWithCompletionHandler:(void (^)(NSArray<UNNotification *> *notifications))completionHandler;
- (void)removeDeliveredNotificationsWithIdentifiers:(NSArray<NSString *> *)identifiers;
- (void)removeAllDeliveredNotifications;

- (void)setBadgeCount:(NSInteger)newBadgeCount
    withCompletionHandler:(nullable void (^)(NSError *_Nullable error))completionHandler;

/* EdenOS Do-Not-Disturb / Focus & interactive action helpers */
+ (BOOL)isDoNotDisturbEnabled;
+ (BOOL)setDoNotDisturbEnabled:(BOOL)enabled;
- (BOOL)triggerActionIdentifier:(NSString *)actionIdentifier
      forNotificationIdentifier:(NSString *)notificationIdentifier
                       userText:(nullable NSString *)userText;
@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_USER_NOTIFICATIONS_H */
