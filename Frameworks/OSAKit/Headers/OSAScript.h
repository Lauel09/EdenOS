/* SPDX-License-Identifier: MPL-2.0 */
#ifndef OSAKIT_OSASCRIPT_H
#define OSAKIT_OSASCRIPT_H

#import <Foundation/Foundation.h>
#import "OSALanguage.h"

NS_ASSUME_NONNULL_BEGIN

@class NSAppleEventDescriptor;
@class NSAttributedString;

extern NSString *const OSAScriptErrorMessageKey;
extern NSString *const OSAScriptErrorBriefMessageKey;
extern NSString *const OSAScriptErrorNumberKey;
extern NSString *const OSAScriptErrorPartialResultKey;
extern NSString *const OSAScriptErrorOffendingObjectKey;
extern NSString *const OSAScriptErrorExpectedTypeKey;
extern NSString *const OSAScriptErrorAppAddressKey;
extern NSString *const OSAScriptErrorAppNameKey;
extern NSString *const OSAScriptErrorRangeKey;

extern NSString *const OSAScriptErrorMessage;
extern NSString *const OSAScriptErrorNumber;
extern NSString *const OSAScriptErrorAppName;
extern NSString *const OSAScriptErrorBriefMessage;
extern NSString *const OSAScriptErrorRange;

extern NSString *const OSAStorageScriptType;
extern NSString *const OSAStorageScriptBundleType;
extern NSString *const OSAStorageApplicationType;
extern NSString *const OSAStorageApplicationBundleType;
extern NSString *const OSAStorageTextType;

typedef NS_OPTIONS(NSUInteger, OSAStorageOptions) {
    OSANull = 0x00000000,
    OSAPreventGetSource = 0x00000001,
    OSACompileIntoContext = 0x00000002,
    OSADontSetScriptLocation = 0x01000000,
    OSAStayOpenApplet = 0x10000000,
    OSAShowStartupScreen = 0x20000000,
};

@interface OSAScript : NSObject <NSCopying>

- (instancetype)initWithSource:(NSString *)source;
- (instancetype)initWithSource:(NSString *)source language:(nullable OSALanguage *)language;
- (nullable instancetype)initWithContentsOfURL:(NSURL *)url
                                         error:(NSDictionary *_Nullable *_Nullable)errorInfo;
- (nullable instancetype)initWithContentsOfURL:(NSURL *)url
                                      language:(OSALanguage *)language
                                         error:(NSDictionary *_Nullable *_Nullable)errorInfo;

@property (readonly, copy) NSString *source;
@property (nullable, readonly, copy) NSURL *url;
@property (strong) OSALanguage *language;
@property (getter=isCompiled, readonly) BOOL compiled;
@property (nullable, readonly, copy) NSAttributedString *richTextSource;

- (BOOL)compileAndReturnError:(NSDictionary *_Nullable *_Nullable)errorInfo;
- (nullable NSAppleEventDescriptor *)executeAndReturnError:
    (NSDictionary *_Nullable *_Nullable)errorInfo;
- (nullable NSAppleEventDescriptor *)executeAppleEvent:(NSAppleEventDescriptor *)event
                                                 error:(NSDictionary *_Nullable *_Nullable)errorInfo;
- (nullable NSAppleEventDescriptor *)executeHandlerWithName:(NSString *)name
                                                  arguments:(NSArray *)arguments
                                                      error:(NSDictionary *_Nullable *_Nullable)errorInfo;
- (BOOL)writeToURL:(NSURL *)url
            ofType:(NSString *)type
             error:(NSDictionary *_Nullable *_Nullable)errorInfo;
- (BOOL)writeToURL:(NSURL *)url
            ofType:(NSString *)type
usingStorageOptions:(OSAStorageOptions)storageOptions
             error:(NSDictionary *_Nullable *_Nullable)errorInfo;

@end

NS_ASSUME_NONNULL_END

#endif /* OSAKIT_OSASCRIPT_H */
