/* SPDX-License-Identifier: MPL-2.0 */
/* ScreenCaptureKit shareable content, window, display, and application types. */

#ifndef SCREENCAPTUREKIT_SCSHAREABLECONTENT_H
#define SCREENCAPTUREKIT_SCSHAREABLECONTENT_H

#import <CoreGraphics/CGDirectDisplay.h>
#import <CoreGraphics/CGGeometry.h>
#import <CoreGraphics/CGWindow.h>
#import <Foundation/Foundation.h>
#include <sys/types.h>

NS_ASSUME_NONNULL_BEGIN

@class SCContentFilter;

typedef NS_ENUM(NSInteger, SCShareableContentStyle) {
    SCShareableContentStyleNone = 0,
    SCShareableContentStyleWindow = 1,
    SCShareableContentStyleDisplay = 2,
    SCShareableContentStyleApplication = 3,
};

@interface SCRunningApplication : NSObject
@property (readonly) NSString *bundleIdentifier;
@property (readonly) NSString *applicationName;
@property (readonly) pid_t processID;
- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;
@end

@interface SCWindow : NSObject
@property (readonly) CGWindowID windowID;
@property (readonly) CGRect frame;
@property (readonly, nullable) NSString *title;
@property (readonly) NSInteger windowLayer;
@property (readonly, nullable) SCRunningApplication *owningApplication;
@property (readonly, getter=isOnScreen) BOOL onScreen;
@property (readonly, getter=isActive) BOOL active;
- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;
@end

@interface SCDisplay : NSObject
@property (readonly) CGDirectDisplayID displayID;
@property (readonly) NSInteger width;
@property (readonly) NSInteger height;
@property (readonly) CGRect frame;
- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;
@end

@interface SCShareableContentInfo : NSObject
@property (nonatomic, readonly) SCShareableContentStyle style;
@property (nonatomic, readonly) float pointPixelScale;
@property (nonatomic, readonly) CGRect contentRect;
@end

@interface SCShareableContent : NSObject
+ (void)getShareableContentWithCompletionHandler:
    (void (^)(SCShareableContent *_Nullable shareableContent,
              NSError *_Nullable error))completionHandler;
+ (void)getCurrentProcessShareableContentWithCompletionHandler:
    (void (^)(SCShareableContent *_Nullable shareableContent,
              NSError *_Nullable error))completionHandler;
+ (void)getShareableContentExcludingDesktopWindows:(BOOL)excludeDesktopWindows
                               onScreenWindowsOnly:(BOOL)onScreenWindowsOnly
                                 completionHandler:
                                     (void (^)(SCShareableContent *_Nullable shareableContent,
                                               NSError *_Nullable error))completionHandler;
+ (void)getShareableContentExcludingDesktopWindows:(BOOL)excludeDesktopWindows
                    onScreenWindowsOnlyBelowWindow:(SCWindow *)window
                                 completionHandler:
                                     (void (^)(SCShareableContent *_Nullable shareableContent,
                                               NSError *_Nullable error))completionHandler;
+ (void)getShareableContentExcludingDesktopWindows:(BOOL)excludeDesktopWindows
                    onScreenWindowsOnlyAboveWindow:(SCWindow *)window
                                 completionHandler:
                                     (void (^)(SCShareableContent *_Nullable shareableContent,
                                               NSError *_Nullable error))completionHandler;
+ (SCShareableContentInfo *)infoForFilter:(nonnull SCContentFilter *)filter;

@property (readonly) NSArray *windows;
@property (readonly) NSArray *displays;
@property (readonly) NSArray *applications;
- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;
@end

NS_ASSUME_NONNULL_END

#endif /* SCREENCAPTUREKIT_SCSHAREABLECONTENT_H */
