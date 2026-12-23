/* SPDX-License-Identifier: MPL-2.0 */
/* Clean-room OSAKit implementation providing OSALanguage and OSAScript
 * matching macOS OSAKit ABI, error keys, storage types, and defaults. */

#import "OSAKit.h"
#include <dispatch/dispatch.h>

NSString *const OSAScriptErrorMessageKey = @"OSAScriptErrorMessageKey";
NSString *const OSAScriptErrorBriefMessageKey = @"OSAScriptErrorBriefMessageKey";
NSString *const OSAScriptErrorNumberKey = @"OSAScriptErrorNumberKey";
NSString *const OSAScriptErrorPartialResultKey = @"OSAScriptErrorPartialResultKey";
NSString *const OSAScriptErrorOffendingObjectKey = @"OSAScriptErrorOffendingObjectKey";
NSString *const OSAScriptErrorExpectedTypeKey = @"OSAScriptErrorExpectedTypeKey";
NSString *const OSAScriptErrorAppAddressKey = @"OSAScriptErrorAppAddressKey";
NSString *const OSAScriptErrorAppNameKey = @"OSAScriptErrorAppNameKey";
NSString *const OSAScriptErrorRangeKey = @"OSAScriptErrorRangeKey";

NSString *const OSAScriptErrorMessage = @"OSAScriptErrorMessageKey";
NSString *const OSAScriptErrorNumber = @"OSAScriptErrorNumberKey";
NSString *const OSAScriptErrorAppName = @"OSAScriptErrorAppNameKey";
NSString *const OSAScriptErrorBriefMessage = @"OSAScriptErrorBriefMessageKey";
NSString *const OSAScriptErrorRange = @"OSAScriptErrorRangeKey";

NSString *const OSAStorageScriptType = @"script";
NSString *const OSAStorageScriptBundleType = @"script bundle";
NSString *const OSAStorageApplicationType = @"application";
NSString *const OSAStorageApplicationBundleType = @"application bundle";
NSString *const OSAStorageTextType = @"text";

/* ========================================================================
 * OSALanguage
 * ======================================================================== */

@interface OSALanguage ()
- (instancetype)initWithName:(NSString *)name
                        info:(NSString *)info
                     version:(NSString *)version
                        type:(OSType)type
                     subType:(OSType)subType
                manufacturer:(OSType)manufacturer
                    features:(OSALanguageFeatures)features
                  threadSafe:(BOOL)threadSafe;
@end

@implementation OSALanguage {
    NSString *_name;
    NSString *_info;
    NSString *_version;
    OSType _type;
    OSType _subType;
    OSType _manufacturer;
    OSALanguageFeatures _features;
    BOOL _threadSafe;
}

static OSALanguage *s_defaultLanguage = nil;

+ (NSArray *)availableLanguages {
    static NSArray *s_languages = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        OSALanguage *applescript = [[OSALanguage alloc]
            initWithName:@"AppleScript"
                    info:@"AppleScript."
                 version:@"2.8"
                    type:(OSType)0x6f736120 /* 'osa ' */
                 subType:(OSType)0x61736372 /* 'ascr' */
            manufacturer:(OSType)0x6170706c /* 'appl' */
                features:(OSALanguageFeatures)0x100001feUL
              threadSafe:YES];
        OSALanguage *javascript = [[OSALanguage alloc]
            initWithName:@"JavaScript"
                    info:@"JavaScript"
                 version:@"1.1"
                    type:(OSType)0x6f736120 /* 'osa ' */
                 subType:(OSType)0x6a736372 /* 'jscr' */
            manufacturer:(OSType)0x6170706c /* 'appl' */
                features:(OSALanguageFeatures)0x1000015eUL
              threadSafe:YES];
        s_languages = @[ applescript, javascript ];
        s_defaultLanguage = applescript;
    });
    return s_languages;
}

+ (nullable OSALanguage *)languageForName:(NSString *)name {
    if (!name) {
        return nil;
    }
    for (OSALanguage *lang in [self availableLanguages]) {
        if ([lang.name isEqualToString:name]) {
            return lang;
        }
    }
    return nil;
}

+ (nullable OSALanguage *)defaultLanguage {
    (void)[self availableLanguages];
    @synchronized(self) {
        return s_defaultLanguage;
    }
}

+ (void)setDefaultLanguage:(OSALanguage *)defaultLanguage {
    if (!defaultLanguage) {
        return;
    }
    (void)[self availableLanguages];
    @synchronized(self) {
        s_defaultLanguage = defaultLanguage;
    }
}

- (instancetype)initWithName:(NSString *)name
                        info:(NSString *)info
                     version:(NSString *)version
                        type:(OSType)type
                     subType:(OSType)subType
                manufacturer:(OSType)manufacturer
                    features:(OSALanguageFeatures)features
                  threadSafe:(BOOL)threadSafe {
    self = [super init];
    if (self) {
        _name = [name copy];
        _info = [info copy];
        _version = [version copy];
        _type = type;
        _subType = subType;
        _manufacturer = manufacturer;
        _features = features;
        _threadSafe = threadSafe;
    }
    return self;
}

- (nullable NSString *)name {
    return _name;
}

- (nullable NSString *)info {
    return _info;
}

- (nullable NSString *)version {
    return _version;
}

- (OSType)type {
    return _type;
}

- (OSType)subType {
    return _subType;
}

- (OSType)manufacturer {
    return _manufacturer;
}

- (OSALanguageFeatures)features {
    return _features;
}

- (BOOL)isThreadSafe {
    return _threadSafe;
}

@end

/* ========================================================================
 * OSAScript
 * ======================================================================== */

static NSDictionary *osa_error_dict(NSString *message, NSInteger errNum) {
    NSString *msg = message ?: @"OSA script error.";
    return @{
        OSAScriptErrorMessageKey : msg,
        OSAScriptErrorBriefMessageKey : msg,
        OSAScriptErrorNumberKey : @(errNum),
        OSAScriptErrorRangeKey : [NSValue valueWithRange:NSMakeRange(0, 0)],
    };
}

@implementation OSAScript {
    NSString *_source;
    NSURL *_url;
    OSALanguage *_language;
    BOOL _compiled;
}

- (instancetype)initWithSource:(NSString *)source {
    return [self initWithSource:source language:nil];
}

- (instancetype)initWithSource:(NSString *)source language:(nullable OSALanguage *)language {
    self = [super init];
    if (self) {
        _source = source ? [source copy] : @"";
        _url = nil;
        _language = language ?: [OSALanguage defaultLanguage];
        _compiled = NO;
    }
    return self;
}

- (nullable instancetype)initWithContentsOfURL:(NSURL *)url
                                         error:(NSDictionary *_Nullable *_Nullable)errorInfo {
    return [self initWithContentsOfURL:url language:[OSALanguage defaultLanguage] error:errorInfo];
}

- (nullable instancetype)initWithContentsOfURL:(NSURL *)url
                                      language:(OSALanguage *)language
                                         error:(NSDictionary *_Nullable *_Nullable)errorInfo {
    if (!url) {
        if (errorInfo) {
            *errorInfo = nil;
        }
        return nil;
    }
    NSError *readError = nil;
    NSString *contents = [NSString stringWithContentsOfURL:url
                                                  encoding:NSUTF8StringEncoding
                                                     error:&readError];
    if (!contents) {
        if (errorInfo) {
            *errorInfo = nil;
        }
        return nil;
    }
    self = [super init];
    if (self) {
        _source = [contents copy];
        _url = [url copy];
        _language = language ?: [OSALanguage defaultLanguage];
        _compiled = NO;
    }
    return self;
}

- (id)copyWithZone:(nullable NSZone *)zone {
    OSAScript *copy = [[[self class] allocWithZone:zone] initWithSource:_source language:_language];
    if (copy) {
        copy->_url = [_url copy];
        copy->_compiled = _compiled;
    }
    return copy;
}

- (NSString *)source {
    return _source;
}

- (nullable NSURL *)url {
    return _url;
}

- (OSALanguage *)language {
    return _language;
}

- (void)setLanguage:(OSALanguage *)language {
    if (language && language != _language) {
        _language = language;
        _compiled = NO;
    }
}

- (BOOL)isCompiled {
    return _compiled;
}

- (nullable NSAttributedString *)richTextSource {
    return nil;
}

- (BOOL)compileAndReturnError:(NSDictionary *_Nullable *_Nullable)errorInfo {
    if (errorInfo) {
        *errorInfo = osa_error_dict(@"OSA scripting component is unavailable.", -1753);
    }
    _compiled = NO;
    return NO;
}

- (nullable NSAppleEventDescriptor *)executeAndReturnError:
    (NSDictionary *_Nullable *_Nullable)errorInfo {
    if (errorInfo) {
        *errorInfo = osa_error_dict(@"OSA script execution is unavailable.", -1753);
    }
    return nil;
}

- (nullable NSAppleEventDescriptor *)executeAppleEvent:(NSAppleEventDescriptor *)event
                                                 error:(NSDictionary *_Nullable *_Nullable)errorInfo {
    (void)event;
    if (errorInfo) {
        *errorInfo = osa_error_dict(@"OSA AppleEvent execution is unavailable.", -1753);
    }
    return nil;
}

- (nullable NSAppleEventDescriptor *)executeHandlerWithName:(NSString *)name
                                                  arguments:(NSArray *)arguments
                                                      error:(NSDictionary *_Nullable *_Nullable)errorInfo {
    (void)name;
    (void)arguments;
    if (errorInfo) {
        *errorInfo = osa_error_dict(@"OSA handler execution is unavailable.", -1753);
    }
    return nil;
}

- (BOOL)writeToURL:(NSURL *)url
            ofType:(NSString *)type
             error:(NSDictionary *_Nullable *_Nullable)errorInfo {
    return [self writeToURL:url ofType:type usingStorageOptions:OSANull error:errorInfo];
}

- (BOOL)writeToURL:(NSURL *)url
            ofType:(NSString *)type
usingStorageOptions:(OSAStorageOptions)storageOptions
             error:(NSDictionary *_Nullable *_Nullable)errorInfo {
    (void)storageOptions;
    if (!url) {
        if (errorInfo) {
            *errorInfo = osa_error_dict(@"Invalid destination URL.", -50);
        }
        return NO;
    }
    if ([type isEqualToString:OSAStorageTextType] || type == nil) {
        NSError *writeErr = nil;
        BOOL ok = [_source writeToURL:url
                           atomically:YES
                             encoding:NSUTF8StringEncoding
                                error:&writeErr];
        if (!ok && errorInfo) {
            *errorInfo = osa_error_dict(writeErr.localizedDescription, -36);
        }
        return ok;
    }
    if (errorInfo) {
        *errorInfo = osa_error_dict(@"Unsupported OSA storage type.", -1753);
    }
    return NO;
}

@end
