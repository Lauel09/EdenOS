/*
 * Copyright (c) 2026 EdenOS Contributors
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/NSArray.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSException.h>
#import <Foundation/NSFileHandle.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSKeyValueCoding.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSValue.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static const NSInteger kEdenFileReadUnknownError = 256;
static const NSInteger kEdenFileReadCorruptFileError = 259;
static const NSInteger kEdenFileReadNoSuchFileError = 260;
static const NSInteger kEdenFeatureUnsupportedError = 3328;

@class NSAppleEventDescriptor;
@class NSPersonNameComponents;
@class NSScriptClassDescription;
@class NSScriptCommandDescription;

/* =========================================================================
 * NSScriptObjectSpecifier + NSIndexSpecifier / NSPropertySpecifier /
 * NSUniqueIDSpecifier
 * ========================================================================= */

@interface NSScriptObjectSpecifier : NSObject <NSCoding> {
    NSScriptObjectSpecifier *_containerSpecifier;
    NSScriptObjectSpecifier *_childSpecifier;
    NSString *_key;
    NSScriptClassDescription *_containerClassDescription;
    BOOL _containerIsObjectBeingTested;
    BOOL _containerIsRangeContainerObject;
    NSInteger _evaluationErrorNumber;
}

+ (NSScriptObjectSpecifier *)objectSpecifierWithDescriptor:(NSAppleEventDescriptor *)descriptor;
- (instancetype)initWithContainerSpecifier:(NSScriptObjectSpecifier *)container
                                       key:(NSString *)property;
- (instancetype)initWithContainerClassDescription:(NSScriptClassDescription *)classDesc
                               containerSpecifier:(NSScriptObjectSpecifier *)container
                                              key:(NSString *)property;

- (NSScriptObjectSpecifier *)childSpecifier;
- (void)setChildSpecifier:(NSScriptObjectSpecifier *)child;
- (NSScriptObjectSpecifier *)containerSpecifier;
- (void)setContainerSpecifier:(NSScriptObjectSpecifier *)container;
- (BOOL)containerIsObjectBeingTested;
- (void)setContainerIsObjectBeingTested:(BOOL)flag;
- (BOOL)containerIsRangeContainerObject;
- (void)setContainerIsRangeContainerObject:(BOOL)flag;
- (NSString *)key;
- (void)setKey:(NSString *)key;
- (NSScriptClassDescription *)containerClassDescription;
- (void)setContainerClassDescription:(NSScriptClassDescription *)classDesc;
- (NSScriptClassDescription *)keyClassDescription;
- (NSInteger *)indicesOfObjectsByEvaluatingWithContainer:(id)container count:(NSInteger *)count;
- (id)objectsByEvaluatingWithContainers:(id)containers;
- (id)objectsByEvaluatingSpecifier;
- (NSInteger)evaluationErrorNumber;
- (void)setEvaluationErrorNumber:(NSInteger)errNum;
- (NSScriptObjectSpecifier *)evaluationErrorSpecifier;
- (NSAppleEventDescriptor *)descriptor;

@end

@implementation NSScriptObjectSpecifier

+ (NSScriptObjectSpecifier *)objectSpecifierWithDescriptor:(NSAppleEventDescriptor *)descriptor {
    (void)descriptor;
    return nil;
}

- (instancetype)init {
    return [self initWithContainerClassDescription:nil containerSpecifier:nil key:@""];
}

- (instancetype)initWithContainerSpecifier:(NSScriptObjectSpecifier *)container
                                       key:(NSString *)property {
    return [self initWithContainerClassDescription:[container keyClassDescription]
                                containerSpecifier:container
                                               key:property];
}

- (instancetype)initWithContainerClassDescription:(NSScriptClassDescription *)classDesc
                               containerSpecifier:(NSScriptObjectSpecifier *)container
                                              key:(NSString *)property {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    _containerClassDescription = [classDesc retain];
    _containerSpecifier = [container retain];
    if (_containerSpecifier != nil) {
        [_containerSpecifier setChildSpecifier:self];
    }
    _key = [property copy];
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)inCoder {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    if ([inCoder allowsKeyedCoding]) {
        _containerSpecifier = [[inCoder decodeObjectForKey:@"NSContainerSpecifier"] retain];
        _key = [[inCoder decodeObjectForKey:@"NSKey"] copy];
        _containerClassDescription =
            [[inCoder decodeObjectForKey:@"NSContainerClassDescription"] retain];
        _containerIsObjectBeingTested = [inCoder decodeBoolForKey:@"NSContainerIsObjectBeingTested"];
        _containerIsRangeContainerObject =
            [inCoder decodeBoolForKey:@"NSContainerIsRangeContainerObject"];
    } else {
        _containerSpecifier = [[inCoder decodeObject] retain];
        _key = [[inCoder decodeObject] copy];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        if (_containerSpecifier != nil) {
            [coder encodeObject:_containerSpecifier forKey:@"NSContainerSpecifier"];
        }
        if (_key != nil) {
            [coder encodeObject:_key forKey:@"NSKey"];
        }
        if (_containerClassDescription != nil) {
            [coder encodeObject:_containerClassDescription forKey:@"NSContainerClassDescription"];
        }
        [coder encodeBool:_containerIsObjectBeingTested forKey:@"NSContainerIsObjectBeingTested"];
        [coder encodeBool:_containerIsRangeContainerObject
                   forKey:@"NSContainerIsRangeContainerObject"];
    } else {
        [coder encodeObject:_containerSpecifier];
        [coder encodeObject:_key];
    }
}

- (void)dealloc {
    if (_containerSpecifier != nil && [_containerSpecifier childSpecifier] == self) {
        [_containerSpecifier setChildSpecifier:nil];
    }
    [_containerSpecifier release];
    [_key release];
    [_containerClassDescription release];
    [super dealloc];
}

- (NSScriptObjectSpecifier *)childSpecifier {
    return _childSpecifier;
}

- (void)setChildSpecifier:(NSScriptObjectSpecifier *)child {
    _childSpecifier = child;
}

- (NSScriptObjectSpecifier *)containerSpecifier {
    return _containerSpecifier;
}

- (void)setContainerSpecifier:(NSScriptObjectSpecifier *)container {
    if (_containerSpecifier != container) {
        if (_containerSpecifier != nil && [_containerSpecifier childSpecifier] == self) {
            [_containerSpecifier setChildSpecifier:nil];
        }
        [_containerSpecifier release];
        _containerSpecifier = [container retain];
        if (_containerSpecifier != nil) {
            [_containerSpecifier setChildSpecifier:self];
        }
    }
}

- (BOOL)containerIsObjectBeingTested {
    return _containerIsObjectBeingTested;
}

- (void)setContainerIsObjectBeingTested:(BOOL)flag {
    _containerIsObjectBeingTested = flag;
}

- (BOOL)containerIsRangeContainerObject {
    return _containerIsRangeContainerObject;
}

- (void)setContainerIsRangeContainerObject:(BOOL)flag {
    _containerIsRangeContainerObject = flag;
}

- (NSString *)key {
    return _key;
}

- (void)setKey:(NSString *)key {
    if (_key != key) {
        [_key release];
        _key = [key copy];
    }
}

- (NSScriptClassDescription *)containerClassDescription {
    return _containerClassDescription;
}

- (void)setContainerClassDescription:(NSScriptClassDescription *)classDesc {
    if (_containerClassDescription != classDesc) {
        [_containerClassDescription release];
        _containerClassDescription = [classDesc retain];
    }
}

- (NSScriptClassDescription *)keyClassDescription {
    return nil;
}

- (NSInteger *)indicesOfObjectsByEvaluatingWithContainer:(id)container count:(NSInteger *)count {
    (void)container;
    if (count != NULL) {
        *count = 0;
    }
    return NULL;
}

- (id)objectsByEvaluatingWithContainers:(id)containers {
    if (containers == nil || _key == nil || [_key length] == 0) {
        return nil;
    }
    @try {
        return [containers valueForKey:_key];
    } @catch (NSException *ex) {
        (void)ex;
        return nil;
    }
}

- (id)objectsByEvaluatingSpecifier {
    if (_containerSpecifier != nil) {
        id containerObj = [_containerSpecifier objectsByEvaluatingSpecifier];
        if (containerObj != nil) {
            return [self objectsByEvaluatingWithContainers:containerObj];
        }
    }
    return nil;
}

- (NSInteger)evaluationErrorNumber {
    return _evaluationErrorNumber;
}

- (void)setEvaluationErrorNumber:(NSInteger)errNum {
    _evaluationErrorNumber = errNum;
}

- (NSScriptObjectSpecifier *)evaluationErrorSpecifier {
    if (_evaluationErrorNumber != 0) {
        return self;
    }
    return [_containerSpecifier evaluationErrorSpecifier];
}

- (NSAppleEventDescriptor *)descriptor {
    return nil;
}

@end

@interface NSIndexSpecifier : NSScriptObjectSpecifier {
    NSInteger _index;
}

- (instancetype)initWithContainerClassDescription:(NSScriptClassDescription *)classDesc
                               containerSpecifier:(NSScriptObjectSpecifier *)container
                                              key:(NSString *)property
                                            index:(NSInteger)index;
- (NSInteger)index;
- (void)setIndex:(NSInteger)index;

@end

@implementation NSIndexSpecifier

- (instancetype)initWithContainerClassDescription:(NSScriptClassDescription *)classDesc
                               containerSpecifier:(NSScriptObjectSpecifier *)container
                                              key:(NSString *)property
                                            index:(NSInteger)index {
    self = [super initWithContainerClassDescription:classDesc
                                 containerSpecifier:container
                                                key:property];
    if (self == nil) {
        return nil;
    }
    _index = index;
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)inCoder {
    self = [super initWithCoder:inCoder];
    if (self == nil) {
        return nil;
    }
    if ([inCoder allowsKeyedCoding]) {
        _index = [inCoder decodeIntegerForKey:@"NSIndex"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding]) {
        [coder encodeInteger:_index forKey:@"NSIndex"];
    }
}

- (NSInteger)index {
    return _index;
}

- (void)setIndex:(NSInteger)index {
    _index = index;
}

- (id)objectsByEvaluatingWithContainers:(id)containers {
    id collection = [super objectsByEvaluatingWithContainers:containers];
    if (![collection isKindOfClass:[NSArray class]]) {
        return nil;
    }
    NSArray *arr = (NSArray *)collection;
    NSInteger count = (NSInteger)[arr count];
    NSInteger resolved = (_index < 0) ? (count + _index) : _index;
    if (resolved < 0 || resolved >= count) {
        return nil;
    }
    return [arr objectAtIndex:(NSUInteger)resolved];
}

@end

@interface NSPropertySpecifier : NSScriptObjectSpecifier
@end

@implementation NSPropertySpecifier
@end

@interface NSUniqueIDSpecifier : NSScriptObjectSpecifier {
    id _uniqueID;
}

- (instancetype)initWithContainerClassDescription:(NSScriptClassDescription *)classDesc
                               containerSpecifier:(NSScriptObjectSpecifier *)container
                                              key:(NSString *)property
                                         uniqueID:(id)uniqueID;
- (id)uniqueID;
- (void)setUniqueID:(id)uniqueID;

@end

@implementation NSUniqueIDSpecifier

- (instancetype)initWithContainerClassDescription:(NSScriptClassDescription *)classDesc
                               containerSpecifier:(NSScriptObjectSpecifier *)container
                                              key:(NSString *)property
                                         uniqueID:(id)uniqueID {
    self = [super initWithContainerClassDescription:classDesc
                                 containerSpecifier:container
                                                key:property];
    if (self == nil) {
        return nil;
    }
    _uniqueID = [uniqueID copy];
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)inCoder {
    self = [super initWithCoder:inCoder];
    if (self == nil) {
        return nil;
    }
    if ([inCoder allowsKeyedCoding]) {
        _uniqueID = [[inCoder decodeObjectForKey:@"NSUniqueID"] copy];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding] && _uniqueID != nil) {
        [coder encodeObject:_uniqueID forKey:@"NSUniqueID"];
    }
}

- (void)dealloc {
    [_uniqueID release];
    [super dealloc];
}

- (id)uniqueID {
    return _uniqueID;
}

- (void)setUniqueID:(id)uniqueID {
    if (_uniqueID != uniqueID) {
        [_uniqueID release];
        _uniqueID = [uniqueID copy];
    }
}

- (id)objectsByEvaluatingWithContainers:(id)containers {
    if (_uniqueID == nil) {
        return nil;
    }
    id collection = [super objectsByEvaluatingWithContainers:containers];
    if (![collection isKindOfClass:[NSArray class]]) {
        return nil;
    }
    for (id item in (NSArray *)collection) {
        @try {
            id itemID = [item valueForKey:@"uniqueID"];
            if (itemID != nil && [itemID isEqual:_uniqueID]) {
                return item;
            }
        } @catch (NSException *ex) {
            (void)ex;
        }
    }
    return nil;
}

@end

/* =========================================================================
 * NSScriptSuiteRegistry
 * ========================================================================= */

@interface NSScriptSuiteRegistry : NSObject {
    NSMutableDictionary *_suiteBundles;
    NSMutableDictionary *_suiteCodes;
    NSMutableDictionary *_codeToSuite;
    NSMutableDictionary *_suiteClasses;
    NSMutableDictionary *_suiteCommands;
}

+ (NSScriptSuiteRegistry *)sharedScriptSuiteRegistry;
+ (void)setSharedScriptSuiteRegistry:(NSScriptSuiteRegistry *)registry;
- (void)loadSuitesFromBundle:(NSBundle *)bundle;
- (void)loadSuiteWithDictionary:(NSDictionary *)suiteDeclaration fromBundle:(NSBundle *)bundle;
- (void)registerClassDescription:(NSScriptClassDescription *)classDescription;
- (void)registerCommandDescription:(NSScriptCommandDescription *)commandDescription;
- (NSArray *)suiteNames;
- (FourCharCode)appleEventCodeForSuite:(NSString *)suiteName;
- (NSBundle *)bundleForSuite:(NSString *)suiteName;
- (NSDictionary *)classDescriptionsInSuite:(NSString *)suiteName;
- (NSDictionary *)commandDescriptionsInSuite:(NSString *)suiteName;
- (NSString *)suiteForAppleEventCode:(FourCharCode)appleEventCode;
- (NSScriptClassDescription *)classDescriptionWithAppleEventCode:(FourCharCode)appleEventCode;
- (NSScriptCommandDescription *)commandDescriptionWithAppleEventClass:(FourCharCode)eventClass
                                                    andAppleEventCode:(FourCharCode)eventID;
- (NSData *)aeteResource:(NSString *)languageName;

@end

static NSScriptSuiteRegistry *gSharedScriptSuiteRegistry = nil;

@implementation NSScriptSuiteRegistry

+ (NSScriptSuiteRegistry *)sharedScriptSuiteRegistry {
    @synchronized(self) {
        if (gSharedScriptSuiteRegistry == nil) {
            gSharedScriptSuiteRegistry = [[NSScriptSuiteRegistry alloc] init];
        }
        return gSharedScriptSuiteRegistry;
    }
}

+ (void)setSharedScriptSuiteRegistry:(NSScriptSuiteRegistry *)registry {
    @synchronized(self) {
        if (gSharedScriptSuiteRegistry != registry) {
            [gSharedScriptSuiteRegistry release];
            gSharedScriptSuiteRegistry = [registry retain];
        }
    }
}

- (instancetype)init {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    _suiteBundles = [[NSMutableDictionary alloc] init];
    _suiteCodes = [[NSMutableDictionary alloc] init];
    _codeToSuite = [[NSMutableDictionary alloc] init];
    _suiteClasses = [[NSMutableDictionary alloc] init];
    _suiteCommands = [[NSMutableDictionary alloc] init];
    return self;
}

- (void)dealloc {
    [_suiteBundles release];
    [_suiteCodes release];
    [_codeToSuite release];
    [_suiteClasses release];
    [_suiteCommands release];
    [super dealloc];
}

- (void)loadSuitesFromBundle:(NSBundle *)bundle {
    (void)bundle;
}

- (void)loadSuiteWithDictionary:(NSDictionary *)suiteDeclaration fromBundle:(NSBundle *)bundle {
    if (suiteDeclaration == nil) {
        return;
    }
    NSString *name = [suiteDeclaration objectForKey:@"Name"];
    if (name == nil || [name length] == 0) {
        return;
    }
    if (bundle != nil) {
        [_suiteBundles setObject:bundle forKey:name];
    }
    id codeVal = [suiteDeclaration objectForKey:@"AppleEventCode"];
    if ([codeVal isKindOfClass:[NSString class]] && [(NSString *)codeVal length] == 4) {
        const char *s = [(NSString *)codeVal UTF8String];
        if (s != NULL && strlen(s) == 4) {
            FourCharCode code = ((FourCharCode)(unsigned char)s[0] << 24) |
                                ((FourCharCode)(unsigned char)s[1] << 16) |
                                ((FourCharCode)(unsigned char)s[2] << 8) |
                                (FourCharCode)(unsigned char)s[3];
            NSNumber *num = [NSNumber numberWithUnsignedInt:code];
            [_suiteCodes setObject:num forKey:name];
            [_codeToSuite setObject:name forKey:num];
        }
    }
}

- (void)registerClassDescription:(NSScriptClassDescription *)classDescription {
    (void)classDescription;
}

- (void)registerCommandDescription:(NSScriptCommandDescription *)commandDescription {
    (void)commandDescription;
}

- (NSArray *)suiteNames {
    NSMutableDictionary *merged = [NSMutableDictionary dictionaryWithDictionary:_suiteBundles];
    [merged addEntriesFromDictionary:_suiteCodes];
    return [merged allKeys];
}

- (FourCharCode)appleEventCodeForSuite:(NSString *)suiteName {
    if (suiteName == nil) {
        return 0;
    }
    NSNumber *num = [_suiteCodes objectForKey:suiteName];
    return num != nil ? (FourCharCode)[num unsignedIntValue] : 0;
}

- (NSBundle *)bundleForSuite:(NSString *)suiteName {
    if (suiteName == nil) {
        return nil;
    }
    return [_suiteBundles objectForKey:suiteName];
}

- (NSDictionary *)classDescriptionsInSuite:(NSString *)suiteName {
    if (suiteName == nil) {
        return nil;
    }
    return [_suiteClasses objectForKey:suiteName];
}

- (NSDictionary *)commandDescriptionsInSuite:(NSString *)suiteName {
    if (suiteName == nil) {
        return nil;
    }
    return [_suiteCommands objectForKey:suiteName];
}

- (NSString *)suiteForAppleEventCode:(FourCharCode)appleEventCode {
    return [_codeToSuite objectForKey:[NSNumber numberWithUnsignedInt:appleEventCode]];
}

- (NSScriptClassDescription *)classDescriptionWithAppleEventCode:(FourCharCode)appleEventCode {
    (void)appleEventCode;
    return nil;
}

- (NSScriptCommandDescription *)commandDescriptionWithAppleEventClass:(FourCharCode)eventClass
                                                    andAppleEventCode:(FourCharCode)eventID {
    (void)eventClass;
    (void)eventID;
    return nil;
}

- (NSData *)aeteResource:(NSString *)languageName {
    (void)languageName;
    return nil;
}

@end

/* =========================================================================
 * NSFileVersion
 * ========================================================================= */

@interface NSFileVersion : NSObject {
    NSURL *_url;
    NSString *_localizedName;
    NSDate *_modificationDate;
    id<NSCoding> _persistentIdentifier;
    BOOL _conflict;
    BOOL _resolved;
    BOOL _discardable;
    BOOL _hasLocalContents;
    BOOL _hasThumbnail;
}

+ (NSFileVersion *)currentVersionOfItemAtURL:(NSURL *)url;
+ (NSArray *)otherVersionsOfItemAtURL:(NSURL *)url;
+ (NSArray *)unresolvedConflictVersionsOfItemAtURL:(NSURL *)url;
+ (void)getNonlocalVersionsOfItemAtURL:(NSURL *)url
                     completionHandler:(void (^)(NSArray *nonlocalFileVersions,
                                                 NSError *error))completionHandler;
+ (NSFileVersion *)versionOfItemAtURL:(NSURL *)url
              forPersistentIdentifier:(id)persistentIdentifier;
+ (NSFileVersion *)addVersionOfItemAtURL:(NSURL *)url
                       withContentsOfURL:(NSURL *)contentsURL
                                 options:(NSUInteger)options
                                   error:(NSError **)outError;
+ (NSURL *)temporaryDirectoryURLForNewVersionOfItemAtURL:(NSURL *)url;
+ (BOOL)removeOtherVersionsOfItemAtURL:(NSURL *)url error:(NSError **)outError;

- (NSURL *)URL;
- (NSString *)localizedName;
- (NSString *)localizedNameOfSavingComputer;
- (NSPersonNameComponents *)originatorNameComponents;
- (NSDate *)modificationDate;
- (id<NSCoding>)persistentIdentifier;
- (BOOL)isConflict;
- (BOOL)isResolved;
- (void)setResolved:(BOOL)resolved;
- (BOOL)isDiscardable;
- (void)setDiscardable:(BOOL)discardable;
- (BOOL)hasLocalContents;
- (BOOL)hasThumbnail;
- (NSURL *)replaceItemAtURL:(NSURL *)url options:(NSUInteger)options error:(NSError **)error;
- (BOOL)removeAndReturnError:(NSError **)outError;

@end

@implementation NSFileVersion

- (instancetype)_initWithFileURL:(NSURL *)url {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    NSString *path = [url path];
    _url = [url copy];
    _localizedName = [[path lastPathComponent] copy];
    NSDictionary *attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:path error:NULL];
    _modificationDate = [[attrs objectForKey:NSFileModificationDate] copy];
    struct stat st;
    if (path != nil && stat([path fileSystemRepresentation], &st) == 0) {
        _persistentIdentifier = [[NSString stringWithFormat:@"%llu:%llu",
                                                            (unsigned long long)st.st_dev,
                                                            (unsigned long long)st.st_ino] retain];
    } else {
        _persistentIdentifier = [path copy];
    }
    _conflict = NO;
    _resolved = NO;
    _discardable = NO;
    _hasLocalContents = YES;
    _hasThumbnail = NO;
    return self;
}

- (void)dealloc {
    [_url release];
    [_localizedName release];
    [_modificationDate release];
    [_persistentIdentifier release];
    [super dealloc];
}

+ (NSFileVersion *)currentVersionOfItemAtURL:(NSURL *)url {
    if (url == nil || ![url isFileURL]) {
        return nil;
    }
    NSString *path = [url path];
    if (path == nil || ![[NSFileManager defaultManager] fileExistsAtPath:path]) {
        return nil;
    }
    return [[[self alloc] _initWithFileURL:url] autorelease];
}

+ (NSArray *)otherVersionsOfItemAtURL:(NSURL *)url {
    if (url == nil || ![url isFileURL]) {
        return nil;
    }
    NSString *path = [url path];
    if (path == nil || ![[NSFileManager defaultManager] fileExistsAtPath:path]) {
        return nil;
    }
    return [NSArray array];
}

+ (NSArray *)unresolvedConflictVersionsOfItemAtURL:(NSURL *)url {
    if (url == nil || ![url isFileURL]) {
        return nil;
    }
    NSString *path = [url path];
    if (path == nil || ![[NSFileManager defaultManager] fileExistsAtPath:path]) {
        return nil;
    }
    return [NSArray array];
}

+ (void)getNonlocalVersionsOfItemAtURL:(NSURL *)url
                     completionHandler:(void (^)(NSArray *nonlocalFileVersions,
                                                 NSError *error))completionHandler {
    if (completionHandler == NULL) {
        return;
    }
    void (^handlerCopy)(NSArray *, NSError *) = [completionHandler copy];
    BOOL exists = (url != nil && [url isFileURL] && [url path] != nil &&
                   [[NSFileManager defaultManager] fileExistsAtPath:[url path]]);
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        if (exists) {
            handlerCopy([NSArray array], nil);
        } else {
            NSError *err = [NSError errorWithDomain:NSCocoaErrorDomain
                                               code:kEdenFileReadNoSuchFileError
                                           userInfo:nil];
            handlerCopy(nil, err);
        }
        [handlerCopy release];
    });
}

+ (NSFileVersion *)versionOfItemAtURL:(NSURL *)url
              forPersistentIdentifier:(id)persistentIdentifier {
    if (persistentIdentifier == nil) {
        return nil;
    }
    NSFileVersion *current = [self currentVersionOfItemAtURL:url];
    if (current != nil && [[current persistentIdentifier] isEqual:persistentIdentifier]) {
        return current;
    }
    return nil;
}

+ (NSFileVersion *)addVersionOfItemAtURL:(NSURL *)url
                       withContentsOfURL:(NSURL *)contentsURL
                                 options:(NSUInteger)options
                                   error:(NSError **)outError {
    (void)url;
    (void)contentsURL;
    (void)options;
    if (outError != NULL) {
        *outError = [NSError errorWithDomain:NSCocoaErrorDomain
                                        code:kEdenFeatureUnsupportedError
                                    userInfo:nil];
    }
    return nil;
}

+ (NSURL *)temporaryDirectoryURLForNewVersionOfItemAtURL:(NSURL *)url {
    (void)url;
    return [NSURL fileURLWithPath:NSTemporaryDirectory()];
}

+ (BOOL)removeOtherVersionsOfItemAtURL:(NSURL *)url error:(NSError **)outError {
    if (url == nil || ![url isFileURL] || [url path] == nil ||
        ![[NSFileManager defaultManager] fileExistsAtPath:[url path]]) {
        if (outError != NULL) {
            *outError = [NSError errorWithDomain:NSCocoaErrorDomain
                                            code:kEdenFileReadNoSuchFileError
                                        userInfo:nil];
        }
        return NO;
    }
    return YES;
}

- (NSURL *)URL {
    return _url;
}

- (NSString *)localizedName {
    return _localizedName;
}

- (NSString *)localizedNameOfSavingComputer {
    return nil;
}

- (NSPersonNameComponents *)originatorNameComponents {
    return nil;
}

- (NSDate *)modificationDate {
    return _modificationDate;
}

- (id<NSCoding>)persistentIdentifier {
    return _persistentIdentifier;
}

- (BOOL)isConflict {
    return _conflict;
}

- (BOOL)isResolved {
    return _resolved;
}

- (void)setResolved:(BOOL)resolved {
    _resolved = resolved;
}

- (BOOL)isDiscardable {
    return _discardable;
}

- (void)setDiscardable:(BOOL)discardable {
    _discardable = discardable;
}

- (BOOL)hasLocalContents {
    return _hasLocalContents;
}

- (BOOL)hasThumbnail {
    return _hasThumbnail;
}

- (NSURL *)replaceItemAtURL:(NSURL *)url options:(NSUInteger)options error:(NSError **)error {
    (void)options;
    if (url == nil || ![url isFileURL] || _url == nil) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                         code:kEdenFileReadNoSuchFileError
                                     userInfo:nil];
        }
        return nil;
    }
    if ([[url path] isEqualToString:[_url path]]) {
        return url;
    }
    NSFileManager *fm = [NSFileManager defaultManager];
    if ([fm fileExistsAtPath:[url path]]) {
        [fm removeItemAtURL:url error:NULL];
    }
    if (![fm copyItemAtURL:_url toURL:url error:error]) {
        return nil;
    }
    return url;
}

- (BOOL)removeAndReturnError:(NSError **)outError {
    if (outError != NULL) {
        *outError = [NSError errorWithDomain:NSCocoaErrorDomain
                                        code:kEdenFeatureUnsupportedError
                                    userInfo:nil];
    }
    return NO;
}

@end

/* =========================================================================
 * NSUserScriptTask + NSUserUnixTask + NSUserAppleScriptTask
 * ========================================================================= */

@interface NSUserScriptTask : NSObject {
    NSURL *_scriptURL;
}

- (instancetype)initWithURL:(NSURL *)url error:(NSError **)error;
- (NSURL *)scriptURL;
- (void)executeWithCompletionHandler:(void (^)(NSError *error))handler;

@end

@implementation NSUserScriptTask

- (instancetype)init {
    [self release];
    return nil;
}

- (instancetype)initWithURL:(NSURL *)url error:(NSError **)error {
    if (url == nil || ![url isFileURL]) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                         code:kEdenFileReadNoSuchFileError
                                     userInfo:nil];
        }
        [self release];
        return nil;
    }
    NSString *path = [url path];
    if (path == nil || ![[NSFileManager defaultManager] fileExistsAtPath:path]) {
        if (error != NULL) {
            NSDictionary *info = path != nil ? [NSDictionary dictionaryWithObject:path
                                                                           forKey:NSFilePathErrorKey]
                                             : nil;
            *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                         code:kEdenFileReadNoSuchFileError
                                     userInfo:info];
        }
        [self release];
        return nil;
    }
    self = [super init];
    if (self == nil) {
        return nil;
    }
    _scriptURL = [url copy];
    return self;
}

- (void)dealloc {
    [_scriptURL release];
    [super dealloc];
}

- (NSURL *)scriptURL {
    return _scriptURL;
}

- (void)executeWithCompletionHandler:(void (^)(NSError *error))handler {
    if (handler == NULL) {
        return;
    }
    void (^handlerCopy)(NSError *) = [handler copy];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSError *err = [NSError errorWithDomain:NSCocoaErrorDomain
                                           code:kEdenFeatureUnsupportedError
                                       userInfo:nil];
        handlerCopy(err);
        [handlerCopy release];
    });
}

@end

@interface NSUserUnixTask : NSUserScriptTask {
    NSFileHandle *_standardInput;
    NSFileHandle *_standardOutput;
    NSFileHandle *_standardError;
}

- (NSFileHandle *)standardInput;
- (void)setStandardInput:(NSFileHandle *)handle;
- (NSFileHandle *)standardOutput;
- (void)setStandardOutput:(NSFileHandle *)handle;
- (NSFileHandle *)standardError;
- (void)setStandardError:(NSFileHandle *)handle;
- (void)executeWithArguments:(NSArray *)arguments
           completionHandler:(void (^)(NSError *error))handler;

@end

@implementation NSUserUnixTask

- (instancetype)initWithURL:(NSURL *)url error:(NSError **)error {
    self = [super initWithURL:url error:error];
    if (self == nil) {
        return nil;
    }
    const char *fsPath = [[_scriptURL path] fileSystemRepresentation];
    if (fsPath == NULL || access(fsPath, X_OK) != 0) {
        if (error != NULL) {
            NSDictionary *info = [NSDictionary dictionaryWithObject:[_scriptURL path]
                                                             forKey:NSFilePathErrorKey];
            *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                         code:kEdenFileReadCorruptFileError
                                     userInfo:info];
        }
        [self release];
        return nil;
    }
    return self;
}

- (void)dealloc {
    [_standardInput release];
    [_standardOutput release];
    [_standardError release];
    [super dealloc];
}

- (NSFileHandle *)standardInput {
    return _standardInput;
}

- (void)setStandardInput:(NSFileHandle *)handle {
    if (_standardInput != handle) {
        [_standardInput release];
        _standardInput = [handle retain];
    }
}

- (NSFileHandle *)standardOutput {
    return _standardOutput;
}

- (void)setStandardOutput:(NSFileHandle *)handle {
    if (_standardOutput != handle) {
        [_standardOutput release];
        _standardOutput = [handle retain];
    }
}

- (NSFileHandle *)standardError {
    return _standardError;
}

- (void)setStandardError:(NSFileHandle *)handle {
    if (_standardError != handle) {
        [_standardError release];
        _standardError = [handle retain];
    }
}

- (void)executeWithCompletionHandler:(void (^)(NSError *error))handler {
    [self executeWithArguments:nil completionHandler:handler];
}

- (void)executeWithArguments:(NSArray *)arguments
           completionHandler:(void (^)(NSError *error))handler {
    void (^handlerCopy)(NSError *) = handler != NULL ? [handler copy] : NULL;
    NSString *scriptPath = [[_scriptURL path] copy];
    NSArray *argsCopy = arguments != nil ? [arguments copy] : nil;
    NSFileHandle *inHandle = [_standardInput retain];
    NSFileHandle *outHandle = [_standardOutput retain];
    NSFileHandle *errHandle = [_standardError retain];

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        NSError *execError = nil;
        const char *cpath = [scriptPath fileSystemRepresentation];
        NSUInteger argCount = [argsCopy count];
        char **argv = (char **)calloc(argCount + 2, sizeof(char *));
        if (argv == NULL || cpath == NULL) {
            execError = [NSError errorWithDomain:NSPOSIXErrorDomain code:ENOMEM userInfo:nil];
        } else {
            argv[0] = strdup(cpath);
            for (NSUInteger i = 0; i < argCount; i++) {
                NSString *a = [[argsCopy objectAtIndex:i] description];
                const char *utf8 = [a UTF8String];
                argv[i + 1] = strdup(utf8 != NULL ? utf8 : "");
            }
            argv[argCount + 1] = NULL;

            posix_spawn_file_actions_t actions;
            posix_spawn_file_actions_init(&actions);
            if (inHandle != nil) {
                int fd = [inHandle fileDescriptor];
                if (fd >= 0 && fd != STDIN_FILENO) {
                    posix_spawn_file_actions_adddup2(&actions, fd, STDIN_FILENO);
                }
            }
            if (outHandle != nil) {
                int fd = [outHandle fileDescriptor];
                if (fd >= 0 && fd != STDOUT_FILENO) {
                    posix_spawn_file_actions_adddup2(&actions, fd, STDOUT_FILENO);
                }
            }
            if (errHandle != nil) {
                int fd = [errHandle fileDescriptor];
                if (fd >= 0 && fd != STDERR_FILENO) {
                    posix_spawn_file_actions_adddup2(&actions, fd, STDERR_FILENO);
                }
            }

            pid_t pid = -1;
            int spawnRC = posix_spawn(&pid, cpath, &actions, NULL, argv, environ);
            posix_spawn_file_actions_destroy(&actions);

            if (spawnRC != 0) {
                execError = [NSError errorWithDomain:NSPOSIXErrorDomain code:spawnRC userInfo:nil];
            } else {
                int status = 0;
                while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
                }
                if (!(WIFEXITED(status) && WEXITSTATUS(status) == 0)) {
                    NSString *desc = [NSString
                        stringWithFormat:@"Script exited with status %d",
                                         WIFEXITED(status) ? WEXITSTATUS(status) : status];
                    execError = [NSError
                        errorWithDomain:NSCocoaErrorDomain
                                   code:kEdenFileReadUnknownError
                               userInfo:[NSDictionary dictionaryWithObject:desc
                                                                    forKey:NSLocalizedDescriptionKey]];
                }
            }

            for (NSUInteger i = 0; i < argCount + 1; i++) {
                free(argv[i]);
            }
            free(argv);
        }

        if (handlerCopy != NULL) {
            handlerCopy(execError);
            [handlerCopy release];
        }
        [scriptPath release];
        [argsCopy release];
        [inHandle release];
        [outHandle release];
        [errHandle release];
        [pool drain];
    });
}

@end

@interface NSUserAppleScriptTask : NSUserScriptTask

- (void)executeWithAppleEvent:(NSAppleEventDescriptor *)event
            completionHandler:(void (^)(NSAppleEventDescriptor *result, NSError *error))handler;

@end

@implementation NSUserAppleScriptTask

- (void)executeWithCompletionHandler:(void (^)(NSError *error))handler {
    [self executeWithAppleEvent:nil
              completionHandler:^(NSAppleEventDescriptor *result, NSError *error) {
                  (void)result;
                  if (handler != NULL) {
                      handler(error);
                  }
              }];
}

- (void)executeWithAppleEvent:(NSAppleEventDescriptor *)event
            completionHandler:(void (^)(NSAppleEventDescriptor *result, NSError *error))handler {
    (void)event;
    void (^handlerCopy)(NSAppleEventDescriptor *, NSError *) =
        handler != NULL ? [handler copy] : NULL;
    NSString *scriptPath = [[_scriptURL path] copy];

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        NSError *execError = nil;
        const char *osascriptPath = "/usr/bin/osascript";
        if (access(osascriptPath, X_OK) != 0) {
            execError = [NSError
                errorWithDomain:NSCocoaErrorDomain
                           code:kEdenFeatureUnsupportedError
                       userInfo:[NSDictionary
                                    dictionaryWithObject:@"osascript is not available on this system"
                                                  forKey:NSLocalizedDescriptionKey]];
        } else {
            const char *cpath = [scriptPath fileSystemRepresentation];
            char *argv[3];
            argv[0] = strdup(osascriptPath);
            argv[1] = strdup(cpath != NULL ? cpath : "");
            argv[2] = NULL;
            pid_t pid = -1;
            int spawnRC = posix_spawn(&pid, osascriptPath, NULL, NULL, argv, environ);
            free(argv[0]);
            free(argv[1]);
            if (spawnRC != 0) {
                execError = [NSError errorWithDomain:NSPOSIXErrorDomain code:spawnRC userInfo:nil];
            } else {
                int status = 0;
                while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
                }
                if (!(WIFEXITED(status) && WEXITSTATUS(status) == 0)) {
                    execError = [NSError errorWithDomain:NSCocoaErrorDomain
                                                    code:kEdenFileReadUnknownError
                                                userInfo:nil];
                }
            }
        }

        if (handlerCopy != NULL) {
            handlerCopy(nil, execError);
            [handlerCopy release];
        }
        [scriptPath release];
        [pool drain];
    });
}

@end
