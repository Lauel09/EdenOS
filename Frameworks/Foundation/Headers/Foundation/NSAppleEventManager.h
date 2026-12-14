/* ravynOS NSAppleEventManager: API per macOS SDK Foundation/NSAppleEventManager.h. */
#import <Foundation/NSObject.h>
#import <CoreServices/CoreServices.h>
#import <Foundation/NSNotification.h>

@class NSAppleEventDescriptor, NSMutableArray, NSMutableDictionary;

typedef const struct __NSAppleEventManagerSuspension *NSAppleEventManagerSuspensionID;

extern const double NSAppleEventTimeOutDefault;
extern const double NSAppleEventTimeOutNone;
extern NSNotificationName const NSAppleEventManagerWillProcessFirstEventNotification;

@interface NSAppleEventManager : NSObject {
    NSMutableDictionary *_handlers;
    NSMutableArray *_suspensions;
}

+ (NSAppleEventManager *)sharedAppleEventManager;

- (void)setEventHandler:(id)handler andSelector:(SEL)handleEventSelector forEventClass:(AEEventClass)eventClass andEventID:(AEEventID)eventID;
- (void)removeEventHandlerForEventClass:(AEEventClass)eventClass andEventID:(AEEventID)eventID;

- (OSErr)dispatchRawAppleEvent:(const AppleEvent *)theAppleEvent withRawReply:(AppleEvent *)theReply handlerRefCon:(SRefCon)handlerRefCon;

@property (readonly, retain) NSAppleEventDescriptor *currentAppleEvent;
@property (readonly, retain) NSAppleEventDescriptor *currentReplyAppleEvent;

- (NSAppleEventManagerSuspensionID)suspendCurrentAppleEvent;
- (NSAppleEventDescriptor *)appleEventForSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID;
- (NSAppleEventDescriptor *)replyAppleEventForSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID;
- (void)setCurrentAppleEventAndReplyEventWithSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID;
- (void)resumeWithSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID;

@end
