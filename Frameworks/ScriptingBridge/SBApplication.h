/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _EDEN_SCRIPTINGBRIDGE_SBAPPLICATION_H_
#define _EDEN_SCRIPTINGBRIDGE_SBAPPLICATION_H_

#import <CoreServices/CoreServices.h>
#import <Foundation/Foundation.h>
#import <ScriptingBridge/SBObject.h>
#include <sys/types.h>

#if !defined(_EDEN_LAUNCHSERVICES_H_) && !defined(__LSOPEN__)
typedef OptionBits LSLaunchFlags;
#endif

NS_ASSUME_NONNULL_BEGIN

@protocol SBApplicationDelegate

- (nullable id)eventDidFail:(const AppleEvent *)event withError:(NSError *)error;

@end

@interface SBApplication : SBObject <NSCoding>

- (nullable __kindof SBApplication *)initWithBundleIdentifier:(NSString *)ident;
- (nullable __kindof SBApplication *)initWithURL:(NSURL *)url;
- (nullable __kindof SBApplication *)initWithProcessIdentifier:(pid_t)pid;

+ (nullable __kindof SBApplication *)applicationWithBundleIdentifier:(NSString *)ident;
+ (nullable __kindof SBApplication *)applicationWithURL:(NSURL *)url;
+ (nullable __kindof SBApplication *)applicationWithProcessIdentifier:(pid_t)pid;

- (nullable Class)classForScriptingClass:(NSString *)className;

@property (readonly, getter=isRunning) BOOL running;

- (void)activate;

@property (nullable, strong) id<SBApplicationDelegate> delegate;
@property LSLaunchFlags launchFlags;
@property AESendMode sendMode;
@property long timeout;

@end

NS_ASSUME_NONNULL_END

#endif /* _EDEN_SCRIPTINGBRIDGE_SBAPPLICATION_H_ */
