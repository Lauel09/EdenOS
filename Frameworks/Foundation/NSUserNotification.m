// SPDX-License-Identifier: MPL-2.0
//
// NSUserNotification.m
// EdenOS Foundation — Legacy macOS NSUserNotification bridged to usernoted
//

#import "NSUserNotification.h"
#import <Foundation/NSBundle.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSUUID.h>
#import <Foundation/NSData.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSLock.h>

#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
#include <time.h>

NSString *const NSUserNotificationDefaultSoundName = @"NSUserNotificationDefaultSoundName";

static NSString *nsun_current_bundle_id(void) {
    NSString *bid = [[NSBundle mainBundle] bundleIdentifier];
    if (bid && [bid length] > 0) return bid;
    NSString *proc = [[NSProcessInfo processInfo] processName];
    if (proc && [proc length] > 0) return [NSString stringWithFormat:@"com.edenos.proc.%@", proc];
    return @"com.edenos.unknown";
}

// ============================================================================
// NSUserNotificationAction
// ============================================================================
@implementation NSUserNotificationAction

@synthesize identifier = _identifier;
@synthesize title = _title;

+ (instancetype)actionWithIdentifier:(NSString *)identifier title:(NSString *)title {
    NSUserNotificationAction *a = [[[self alloc] init] autorelease];
    a->_identifier = [identifier copy];
    a->_title = [title copy];
    return a;
}

- (id)copyWithZone:(NSZone *)zone {
    NSUserNotificationAction *c = [[NSUserNotificationAction allocWithZone:zone] init];
    c->_identifier = [_identifier copy];
    c->_title = [_title copy];
    return c;
}

- (void)dealloc {
    [_identifier release];
    [_title release];
    [super dealloc];
}

@end

// ============================================================================
// NSUserNotification
// ============================================================================
@implementation NSUserNotification

@synthesize title = _title;
@synthesize subtitle = _subtitle;
@synthesize informativeText = _informativeText;
@synthesize actionButtonTitle = _actionButtonTitle;
@synthesize userInfo = _userInfo;
@synthesize deliveryDate = _deliveryDate;
@synthesize deliveryTimeZone = _deliveryTimeZone;
@synthesize deliveryRepeatInterval = _deliveryRepeatInterval;
@synthesize actualDeliveryDate = _actualDeliveryDate;
@synthesize presented = _presented;
@synthesize remote = _remote;
@synthesize soundName = _soundName;
@synthesize hasActionButton = _hasActionButton;
@synthesize activationType = _activationType;
@synthesize otherButtonTitle = _otherButtonTitle;
@synthesize identifier = _identifier;
@synthesize hasReplyButton = _hasReplyButton;
@synthesize responsePlaceholder = _responsePlaceholder;
@synthesize response = _response;
@synthesize additionalActions = _additionalActions;
@synthesize additionalActivationAction = _additionalActivationAction;

- (instancetype)init {
    self = [super init];
    if (self) {
        _hasActionButton = YES;
        _identifier = [[[NSUUID UUID] UUIDString] copy];
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    NSUserNotification *c = [[NSUserNotification allocWithZone:zone] init];
    c->_title = [_title copy];
    c->_subtitle = [_subtitle copy];
    c->_informativeText = [_informativeText copy];
    c->_actionButtonTitle = [_actionButtonTitle copy];
    c->_userInfo = [_userInfo copy];
    c->_deliveryDate = [_deliveryDate copy];
    c->_deliveryTimeZone = [_deliveryTimeZone copy];
    c->_deliveryRepeatInterval = [_deliveryRepeatInterval copy];
    c->_actualDeliveryDate = [_actualDeliveryDate copy];
    c->_presented = _presented;
    c->_remote = _remote;
    c->_soundName = [_soundName copy];
    c->_hasActionButton = _hasActionButton;
    c->_activationType = _activationType;
    c->_otherButtonTitle = [_otherButtonTitle copy];
    c->_identifier = [_identifier copy];
    c->_hasReplyButton = _hasReplyButton;
    c->_responsePlaceholder = [_responsePlaceholder copy];
    c->_response = [_response copy];
    c->_additionalActions = [_additionalActions copy];
    c->_additionalActivationAction = [_additionalActivationAction copy];
    return c;
}

- (void)_setActualDeliveryDate:(NSDate *)date presented:(BOOL)presented {
    [_actualDeliveryDate release];
    _actualDeliveryDate = [date copy];
    _presented = presented;
}

- (void)dealloc {
    [_title release];
    [_subtitle release];
    [_informativeText release];
    [_actionButtonTitle release];
    [_userInfo release];
    [_deliveryDate release];
    [_deliveryTimeZone release];
    [_deliveryRepeatInterval release];
    [_actualDeliveryDate release];
    [_soundName release];
    [_otherButtonTitle release];
    [_identifier release];
    [_responsePlaceholder release];
    [_response release];
    [_additionalActions release];
    [_additionalActivationAction release];
    [super dealloc];
}

@end

// ============================================================================
// XPC Transport to usernoted (com.apple.usernoted.client)
// ============================================================================
static xpc_connection_t nsun_shared_connection(void) {
    static xpc_connection_t s_conn = NULL;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        dispatch_queue_t q = dispatch_queue_create("com.edenos.foundation.nsun.xpc", DISPATCH_QUEUE_SERIAL);
        s_conn = xpc_connection_create_mach_service("com.apple.usernoted.client", q, 0);
        if (s_conn) {
            xpc_connection_set_event_handler(s_conn, ^(xpc_object_t event) {
                (void)event;
            });
            xpc_connection_resume(s_conn);
        }
    });
    return s_conn;
}

static xpc_object_t nsun_send_sync(xpc_object_t req) {
    xpc_connection_t conn = nsun_shared_connection();
    if (!conn || !req) return NULL;
    xpc_object_t reply = xpc_connection_send_message_with_reply_sync(conn, req);
    if (!reply || xpc_get_type(reply) != XPC_TYPE_DICTIONARY) {
        if (reply) xpc_release(reply);
        return NULL;
    }
    return reply;
}

static NSUserNotification *nsun_from_xpc_item(xpc_object_t item, BOOL isDelivered) {
    if (!item || xpc_get_type(item) != XPC_TYPE_DICTIONARY) return nil;
    NSUserNotification *n = [[[NSUserNotification alloc] init] autorelease];

    const char *s;
    s = xpc_dictionary_get_string(item, "id");
    if (s) n.identifier = [NSString stringWithUTF8String:s];
    s = xpc_dictionary_get_string(item, "title");
    if (s) n.title = [NSString stringWithUTF8String:s];
    s = xpc_dictionary_get_string(item, "subtitle");
    if (s) n.subtitle = [NSString stringWithUTF8String:s];
    s = xpc_dictionary_get_string(item, "body");
    if (s) n.informativeText = [NSString stringWithUTF8String:s];
    s = xpc_dictionary_get_string(item, "sound");
    if (s && s[0]) n.soundName = [NSString stringWithUTF8String:s];

    size_t uilen = 0;
    const void *uibytes = xpc_dictionary_get_data(item, "user_info", &uilen);
    if (uibytes && uilen > 0) {
        NSData *d = [NSData dataWithBytes:uibytes length:uilen];
        id obj = [NSPropertyListSerialization propertyListWithData:d options:0 format:NULL error:NULL];
        if ([obj isKindOfClass:[NSDictionary class]]) {
            n.userInfo = (NSDictionary *)obj;
        }
    }

    if (isDelivered) {
        double del_sec = xpc_dictionary_get_double(item, "delivered_at");
        NSDate *dt = del_sec > 0.0 ? [NSDate dateWithTimeIntervalSince1970:del_sec] : [NSDate date];
        BOOL suppressed = xpc_dictionary_get_bool(item, "dnd_suppressed");
        [n _setActualDeliveryDate:dt presented:!suppressed];
    } else {
        double fire_sec = xpc_dictionary_get_double(item, "fire_at");
        if (fire_sec > 0.0) {
            n.deliveryDate = [NSDate dateWithTimeIntervalSince1970:fire_sec];
        }
    }
    return n;
}

// ============================================================================
// NSUserNotificationCenter
// ============================================================================
@implementation NSUserNotificationCenter

@synthesize delegate = _delegate;

+ (NSUserNotificationCenter *)defaultUserNotificationCenter {
    static NSUserNotificationCenter *s_default = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        s_default = [[NSUserNotificationCenter alloc] init];
    });
    return s_default;
}

- (void)_sendNotification:(NSUserNotification *)notification
                scheduled:(BOOL)scheduled {
    if (!notification) return;
    if (!notification.identifier || [notification.identifier length] == 0) {
        notification.identifier = [[NSUUID UUID] UUIDString];
    }

    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(req, "op", "add_request");
    xpc_dictionary_set_string(req, "bundle_id", [nsun_current_bundle_id() UTF8String]);
    xpc_dictionary_set_string(req, "id", [notification.identifier UTF8String]);
    xpc_dictionary_set_string(req, "title", notification.title ? [notification.title UTF8String] : "");
    xpc_dictionary_set_string(req, "subtitle", notification.subtitle ? [notification.subtitle UTF8String] : "");
    xpc_dictionary_set_string(req, "body", notification.informativeText ? [notification.informativeText UTF8String] : "");
    xpc_dictionary_set_string(req, "sound", notification.soundName ? [notification.soundName UTF8String] : "");

    if (notification.userInfo && [notification.userInfo count] > 0) {
        NSData *plist = [NSPropertyListSerialization dataWithPropertyList:notification.userInfo
                                                                   format:NSPropertyListBinaryFormat_v1_0
                                                                  options:0
                                                                    error:NULL];
        if (plist && [plist length] > 0) {
            xpc_dictionary_set_data(req, "user_info", [plist bytes], [plist length]);
        }
    }

    if (scheduled) {
        NSTimeInterval nowSec = [[NSDate date] timeIntervalSince1970];
        NSTimeInterval fireSec = notification.deliveryDate
            ? [notification.deliveryDate timeIntervalSince1970]
            : nowSec;
        double interval = fireSec - nowSec;
        if (interval < 0.0) interval = 0.0;
        xpc_dictionary_set_int64(req, "trigger_type", 1);
        xpc_dictionary_set_double(req, "fire_at", fireSec);
        xpc_dictionary_set_double(req, "interval", interval);
        xpc_dictionary_set_bool(req, "repeats", notification.deliveryRepeatInterval != nil);
    } else {
        xpc_dictionary_set_int64(req, "trigger_type", 0);
    }

    xpc_object_t reply = nsun_send_sync(req);
    xpc_release(req);

    BOOL suppressed = NO;
    if (reply) {
        suppressed = xpc_dictionary_get_bool(reply, "dnd_suppressed");
        xpc_release(reply);
    }

    if (!scheduled) {
        BOOL shouldPresent = !suppressed;
        id<NSUserNotificationCenterDelegate> del = _delegate;
        if (del && [del respondsToSelector:@selector(userNotificationCenter:shouldPresentNotification:)]) {
            shouldPresent = [del userNotificationCenter:self shouldPresentNotification:notification];
        }
        [notification _setActualDeliveryDate:[NSDate date] presented:shouldPresent];
        if (del && [del respondsToSelector:@selector(userNotificationCenter:didDeliverNotification:)]) {
            [del userNotificationCenter:self didDeliverNotification:notification];
        }
    }
}

- (void)deliverNotification:(NSUserNotification *)notification {
    [self _sendNotification:notification scheduled:NO];
}

- (void)scheduleNotification:(NSUserNotification *)notification {
    if (!notification) return;
    if (!notification.deliveryDate || [notification.deliveryDate timeIntervalSinceNow] <= 0.0) {
        [self deliverNotification:notification];
        return;
    }
    [self _sendNotification:notification scheduled:YES];
}

- (void)removeScheduledNotification:(NSUserNotification *)notification {
    if (!notification || !notification.identifier) return;
    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(req, "op", "remove_pending");
    xpc_dictionary_set_string(req, "bundle_id", [nsun_current_bundle_id() UTF8String]);
    xpc_object_t arr = xpc_array_create(NULL, 0);
    xpc_array_set_string(arr, XPC_ARRAY_APPEND, [notification.identifier UTF8String]);
    xpc_dictionary_set_value(req, "ids", arr);
    xpc_release(arr);
    xpc_object_t reply = nsun_send_sync(req);
    xpc_release(req);
    if (reply) xpc_release(reply);
}

- (NSArray *)scheduledNotifications {
    NSMutableArray *result = [NSMutableArray array];
    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(req, "op", "get_pending");
    xpc_dictionary_set_string(req, "bundle_id", [nsun_current_bundle_id() UTF8String]);
    xpc_object_t reply = nsun_send_sync(req);
    xpc_release(req);
    if (reply) {
        xpc_object_t items = xpc_dictionary_get_value(reply, "items");
        if (items && xpc_get_type(items) == XPC_TYPE_ARRAY) {
            size_t count = xpc_array_get_count(items);
            for (size_t i = 0; i < count; i++) {
                NSUserNotification *n = nsun_from_xpc_item(xpc_array_get_value(items, i), NO);
                if (n) [result addObject:n];
            }
        }
        xpc_release(reply);
    }
    return result;
}

- (void)setScheduledNotifications:(NSArray *)notifications {
    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(req, "op", "remove_pending");
    xpc_dictionary_set_string(req, "bundle_id", [nsun_current_bundle_id() UTF8String]);
    xpc_object_t reply = nsun_send_sync(req);
    xpc_release(req);
    if (reply) xpc_release(reply);

    for (NSUserNotification *n in notifications) {
        [self scheduleNotification:n];
    }
}

- (NSArray *)deliveredNotifications {
    NSMutableArray *result = [NSMutableArray array];
    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(req, "op", "get_delivered");
    xpc_dictionary_set_string(req, "bundle_id", [nsun_current_bundle_id() UTF8String]);
    xpc_object_t reply = nsun_send_sync(req);
    xpc_release(req);
    if (reply) {
        xpc_object_t items = xpc_dictionary_get_value(reply, "items");
        if (items && xpc_get_type(items) == XPC_TYPE_ARRAY) {
            size_t count = xpc_array_get_count(items);
            for (size_t i = 0; i < count; i++) {
                NSUserNotification *n = nsun_from_xpc_item(xpc_array_get_value(items, i), YES);
                if (n) [result addObject:n];
            }
        }
        xpc_release(reply);
    }
    return result;
}

- (void)removeDeliveredNotification:(NSUserNotification *)notification {
    if (!notification || !notification.identifier) return;
    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(req, "op", "remove_delivered");
    xpc_dictionary_set_string(req, "bundle_id", [nsun_current_bundle_id() UTF8String]);
    xpc_object_t arr = xpc_array_create(NULL, 0);
    xpc_array_set_string(arr, XPC_ARRAY_APPEND, [notification.identifier UTF8String]);
    xpc_dictionary_set_value(req, "ids", arr);
    xpc_release(arr);
    xpc_object_t reply = nsun_send_sync(req);
    xpc_release(req);
    if (reply) xpc_release(reply);
}

- (void)removeAllDeliveredNotifications {
    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(req, "op", "remove_delivered");
    xpc_dictionary_set_string(req, "bundle_id", [nsun_current_bundle_id() UTF8String]);
    xpc_object_t reply = nsun_send_sync(req);
    xpc_release(req);
    if (reply) xpc_release(reply);
}

@end
