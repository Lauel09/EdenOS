// SPDX-License-Identifier: MPL-2.0
//
// NSUserNotification.h
// EdenOS Foundation — Legacy macOS NSUserNotification bridged to usernoted
//

#import <Foundation/NSObjCRuntime.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSTimeZone.h>
#import <Foundation/NSCalendar.h>
#import <Foundation/NSAttributedString.h>

FOUNDATION_EXPORT NSString *const NSUserNotificationDefaultSoundName;

typedef enum {
    NSUserNotificationActivationTypeNone = 0,
    NSUserNotificationActivationTypeContentsClicked = 1,
    NSUserNotificationActivationTypeActionButtonClicked = 2,
    NSUserNotificationActivationTypeReplied = 3,
    NSUserNotificationActivationTypeAdditionalActionClicked = 4
} NSUserNotificationActivationType;

@interface NSUserNotificationAction : NSObject <NSCopying> {
@private
    NSString *_identifier;
    NSString *_title;
}

+ (instancetype)actionWithIdentifier:(NSString *)identifier title:(NSString *)title;
@property (readonly, copy) NSString *identifier;
@property (readonly, copy) NSString *title;

@end

@interface NSUserNotification : NSObject <NSCopying> {
@private
    NSString *_title;
    NSString *_subtitle;
    NSString *_informativeText;
    NSString *_actionButtonTitle;
    NSDictionary *_userInfo;
    NSDate *_deliveryDate;
    NSTimeZone *_deliveryTimeZone;
    NSDateComponents *_deliveryRepeatInterval;
    NSDate *_actualDeliveryDate;
    BOOL _presented;
    BOOL _remote;
    NSString *_soundName;
    BOOL _hasActionButton;
    NSUserNotificationActivationType _activationType;
    NSString *_otherButtonTitle;
    NSString *_identifier;
    BOOL _hasReplyButton;
    NSString *_responsePlaceholder;
    NSAttributedString *_response;
    NSArray *_additionalActions;
    NSUserNotificationAction *_additionalActivationAction;
}

@property (copy) NSString *title;
@property (copy) NSString *subtitle;
@property (copy) NSString *informativeText;
@property (copy) NSString *actionButtonTitle;
@property (copy) NSDictionary *userInfo;
@property (copy) NSDate *deliveryDate;
@property (copy) NSTimeZone *deliveryTimeZone;
@property (copy) NSDateComponents *deliveryRepeatInterval;
@property (readonly, copy) NSDate *actualDeliveryDate;
@property (readonly, getter=isPresented) BOOL presented;
@property (readonly, getter=isRemote) BOOL remote;
@property (copy) NSString *soundName;
@property BOOL hasActionButton;
@property (readonly) NSUserNotificationActivationType activationType;
@property (copy) NSString *otherButtonTitle;
@property (copy) NSString *identifier;
@property BOOL hasReplyButton;
@property (copy) NSString *responsePlaceholder;
@property (readonly, copy) NSAttributedString *response;
@property (copy) NSArray *additionalActions;
@property (readonly, copy) NSUserNotificationAction *additionalActivationAction;

@end

@class NSUserNotificationCenter;

@protocol NSUserNotificationCenterDelegate <NSObject>
@optional
- (void)userNotificationCenter:(NSUserNotificationCenter *)center
        didDeliverNotification:(NSUserNotification *)notification;
- (void)userNotificationCenter:(NSUserNotificationCenter *)center
       didActivateNotification:(NSUserNotification *)notification;
- (BOOL)userNotificationCenter:(NSUserNotificationCenter *)center
     shouldPresentNotification:(NSUserNotification *)notification;
@end

@interface NSUserNotificationCenter : NSObject {
@private
    id<NSUserNotificationCenterDelegate> _delegate;
}

+ (NSUserNotificationCenter *)defaultUserNotificationCenter;

@property (assign) id<NSUserNotificationCenterDelegate> delegate;
@property (copy) NSArray *scheduledNotifications;
@property (readonly, copy) NSArray *deliveredNotifications;

- (void)scheduleNotification:(NSUserNotification *)notification;
- (void)removeScheduledNotification:(NSUserNotification *)notification;
- (void)deliverNotification:(NSUserNotification *)notification;
- (void)removeDeliveredNotification:(NSUserNotification *)notification;
- (void)removeAllDeliveredNotifications;

@end
