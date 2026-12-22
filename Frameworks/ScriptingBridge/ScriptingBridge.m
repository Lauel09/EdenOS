/* SPDX-License-Identifier: MPL-2.0 */
#import <ScriptingBridge/ScriptingBridge.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <string.h>

/* Default launch flags matching macOS ScriptingBridge:
 * kLSLaunchDontAddToRecents (0x100) | kLSLaunchDontSwitch (0x200) |
 * kLSLaunchAndHide (0x100000). */
static const LSLaunchFlags kSBDefaultLaunchFlags = 0x00100300u;

static NSString *const kSBStateElementCodeKey = @"SBElementCode";
static NSString *const kSBStatePropertyCodeKey = @"SBPropertyCode";
static NSString *const kSBStatePropertiesKey = @"SBProperties";
static NSString *const kSBStateDataKey = @"SBData";
static NSString *const kSBStateValueKey = @"SBValue";
static NSString *const kSBStateKeyFormKey = @"SBKeyForm";
static NSString *const kSBStateKeyDataKey = @"SBKeyData";

static NSString *const kSBAppBundleIDKey = @"SBBundleID";
static NSString *const kSBAppURLKey = @"SBURL";
static NSString *const kSBAppPIDKey = @"SBPID";
static NSString *const kSBAppLaunchFlagsKey = @"SBLaunchFlags";
static NSString *const kSBAppSendModeKey = @"SBSendMode";
static NSString *const kSBAppTimeoutKey = @"SBTimeout";

@interface SBAppContext : NSObject {
@public
    NSString *_bundleIdentifier;
    NSURL *_url;
    pid_t _pid;
    id<SBApplicationDelegate> _delegate;
    LSLaunchFlags _launchFlags;
    AESendMode _sendMode;
    long _timeout;
    NSError *_lastError;
}
@end

@implementation SBAppContext

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _launchFlags = kSBDefaultLaunchFlags;
        _sendMode = kAEWaitReply;
        _timeout = kAEDefaultTimeout;
    }
    return self;
}

- (void)dealloc {
    [_bundleIdentifier release];
    [_url release];
    [(id)_delegate release];
    [_lastError release];
    [super dealloc];
}

@end

@interface SBObjectState : NSObject {
@public
    DescType _elementCode;
    AEKeyword _propertyCode;
    NSMutableDictionary *_properties;
    id _data;
    id _value;
    NSError *_lastError;
    SBObject *_parent;
    DescType _keyForm;
    id _keyData;
}
@end

@implementation SBObjectState

- (void)dealloc {
    [_properties release];
    [_data release];
    [_value release];
    [_lastError release];
    [_parent release];
    [_keyData release];
    [super dealloc];
}

@end

@interface SBObject (SBInternal)
- (SBObjectState *)_sbState;
- (SBAppContext *)_sbContext;
- (void)_setSBContext:(SBAppContext *)ctx;
@end

@interface SBElementArray (SBInternal)
- (instancetype)_initWithParent:(SBObject *)parent elementCode:(DescType)code;
@end

@implementation SBObject

- (SBObjectState *)_sbState {
    if (_reserved == nil) {
        _reserved = [[SBObjectState alloc] init];
    }
    return (SBObjectState *)_reserved;
}

- (SBAppContext *)_sbContext {
    return _ctx;
}

- (void)_setSBContext:(SBAppContext *)ctx {
    if (_ctx != ctx) {
        [_ctx release];
        _ctx = [ctx retain];
    }
}

- (instancetype)init {
    return [self initWithElementCode:0 properties:nil data:nil];
}

- (instancetype)initWithProperties:(NSDictionary *)properties {
    return [self initWithElementCode:0 properties:properties data:nil];
}

- (instancetype)initWithData:(id)data {
    return [self initWithElementCode:0 properties:nil data:data];
}

- (instancetype)initWithElementCode:(DescType)code
                         properties:(NSDictionary *)properties
                               data:(id)data {
    self = [super init];
    if (self != nil) {
        _specifier.descriptorType = typeNull;
        _specifier.dataHandle = NULL;
        _ctx = nil;
        SBObjectState *st = [[SBObjectState alloc] init];
        st->_elementCode = code;
        if (properties != nil) {
            st->_properties = [properties mutableCopy];
        }
        st->_data = [data retain];
        _reserved = st;
    }
    return self;
}

- (void)dealloc {
    _specifier.descriptorType = typeNull;
    _specifier.dataHandle = NULL;
    [_ctx release];
    [_reserved release];
    [super dealloc];
}

- (id)get {
    SBObjectState *st = [self _sbState];
    if (st->_value != nil) {
        return [[st->_value retain] autorelease];
    }
    if (st->_data != nil) {
        return [[st->_data retain] autorelease];
    }
    return nil;
}

- (NSError *)lastError {
    SBObjectState *st = [self _sbState];
    if (st->_lastError != nil) {
        return st->_lastError;
    }
    if (_ctx != nil) {
        return _ctx->_lastError;
    }
    return nil;
}

- (NSDictionary *)properties {
    SBObjectState *st = [self _sbState];
    if (st->_properties == nil) {
        return nil;
    }
    return [[st->_properties copy] autorelease];
}

- (void)setProperties:(NSDictionary *)properties {
    SBObjectState *st = [self _sbState];
    NSMutableDictionary *copy = properties != nil ? [properties mutableCopy] : nil;
    [st->_properties release];
    st->_properties = copy;
}

- (SBObject *)propertyWithCode:(AEKeyword)code {
    return [self propertyWithClass:[SBObject class] code:code];
}

- (SBObject *)propertyWithClass:(Class)cls code:(AEKeyword)code {
    Class targetClass = (cls != Nil && [cls isSubclassOfClass:[SBObject class]]) ? cls : [SBObject class];
    SBObject *prop = [[targetClass alloc] initWithElementCode:0 properties:nil data:nil];
    [prop _setSBContext:_ctx];
    SBObjectState *st = [prop _sbState];
    st->_propertyCode = code;
    st->_parent = [self retain];
    return [prop autorelease];
}

- (SBElementArray *)elementArrayWithCode:(DescType)code {
    SBElementArray *arr = [[SBElementArray alloc] _initWithParent:self elementCode:code];
    return [arr autorelease];
}

- (id)sendEvent:(AEEventClass)eventClass
             id:(AEEventID)eventID
     parameters:(DescType)firstParamCode, ... {
    va_list args;
    va_start(args, firstParamCode);
    DescType code = firstParamCode;
    while (code != 0) {
        (void)va_arg(args, id);
        code = va_arg(args, DescType);
    }
    va_end(args);

    AppleEvent ae;
    memset(&ae, 0, sizeof(ae));
    ae.descriptorType = typeAppleEvent;

    NSDictionary *info = [NSDictionary
        dictionaryWithObjectsAndKeys:
            [NSNumber numberWithInt:procNotFound], @"ErrorNumber",
            [NSString stringWithFormat:@"Apple event 0x%08x/0x%08x could not be delivered.",
                                       (unsigned int)eventClass, (unsigned int)eventID],
            @"ErrorString", nil];
    NSError *err = [NSError errorWithDomain:NSOSStatusErrorDomain
                                       code:procNotFound
                                   userInfo:info];
    SBObjectState *st = [self _sbState];
    [st->_lastError release];
    st->_lastError = [err retain];
    if (_ctx != nil) {
        [_ctx->_lastError release];
        _ctx->_lastError = [err retain];
        id<SBApplicationDelegate> del = _ctx->_delegate;
        if (del != nil && [(NSObject *)del respondsToSelector:@selector(eventDidFail:withError:)]) {
            return [del eventDidFail:&ae withError:err];
        }
    }
    return nil;
}

- (void)setTo:(id)value {
    SBObjectState *st = [self _sbState];
    if (st->_value != value) {
        [st->_value release];
        st->_value = [value retain];
    }
}

- (void)encodeWithCoder:(NSCoder *)coder {
    SBObjectState *st = [self _sbState];
    [coder encodeInt32:(int32_t)st->_elementCode forKey:kSBStateElementCodeKey];
    [coder encodeInt32:(int32_t)st->_propertyCode forKey:kSBStatePropertyCodeKey];
    [coder encodeInt32:(int32_t)st->_keyForm forKey:kSBStateKeyFormKey];
    if (st->_properties != nil) {
        [coder encodeObject:st->_properties forKey:kSBStatePropertiesKey];
    }
    if (st->_data != nil) {
        [coder encodeObject:st->_data forKey:kSBStateDataKey];
    }
    if (st->_value != nil) {
        [coder encodeObject:st->_value forKey:kSBStateValueKey];
    }
    if (st->_keyData != nil) {
        [coder encodeObject:st->_keyData forKey:kSBStateKeyDataKey];
    }
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    DescType elemCode = (DescType)[coder decodeInt32ForKey:kSBStateElementCodeKey];
    NSDictionary *props = [coder decodeObjectForKey:kSBStatePropertiesKey];
    id data = [coder decodeObjectForKey:kSBStateDataKey];
    self = [self initWithElementCode:elemCode properties:props data:data];
    if (self != nil) {
        SBObjectState *st = [self _sbState];
        st->_propertyCode = (AEKeyword)[coder decodeInt32ForKey:kSBStatePropertyCodeKey];
        st->_keyForm = (DescType)[coder decodeInt32ForKey:kSBStateKeyFormKey];
        st->_value = [[coder decodeObjectForKey:kSBStateValueKey] retain];
        st->_keyData = [[coder decodeObjectForKey:kSBStateKeyDataKey] retain];
    }
    return self;
}

@end

@implementation SBElementArray

static NSMutableArray *sb_array_storage(SBElementArray *arr) {
    if (arr->_reserved == NULL) {
        arr->_reserved = (void *)[[NSMutableArray alloc] init];
    }
    return (NSMutableArray *)arr->_reserved;
}

- (instancetype)_initWithParent:(SBObject *)parent elementCode:(DescType)code {
    self = [super init];
    if (self != nil) {
        _parent = [parent retain];
        _elementCode = code;
        _reserved = (void *)[[NSMutableArray alloc] init];
    }
    return self;
}

- (instancetype)init {
    return [self _initWithParent:nil elementCode:0];
}

- (instancetype)initWithCapacity:(NSUInteger)numItems {
    self = [super init];
    if (self != nil) {
        _parent = nil;
        _elementCode = 0;
        _reserved = (void *)[[NSMutableArray alloc] initWithCapacity:numItems];
    }
    return self;
}

- (void)dealloc {
    [_parent release];
    [(NSMutableArray *)_reserved release];
    _reserved = NULL;
    [super dealloc];
}

- (NSUInteger)count {
    return [sb_array_storage(self) count];
}

- (id)objectAtIndex:(NSUInteger)index {
    return [sb_array_storage(self) objectAtIndex:index];
}

- (void)insertObject:(id)anObject atIndex:(NSUInteger)index {
    [sb_array_storage(self) insertObject:anObject atIndex:index];
}

- (void)removeObjectAtIndex:(NSUInteger)index {
    [sb_array_storage(self) removeObjectAtIndex:index];
}

- (void)addObject:(id)anObject {
    [sb_array_storage(self) addObject:anObject];
}

- (void)removeLastObject {
    [sb_array_storage(self) removeLastObject];
}

- (void)replaceObjectAtIndex:(NSUInteger)index withObject:(id)anObject {
    [sb_array_storage(self) replaceObjectAtIndex:index withObject:anObject];
}

- (SBObject *)_makeReferenceWithKeyForm:(DescType)keyForm keyData:(id)keyData {
    SBObject *obj = [[SBObject alloc] initWithElementCode:_elementCode properties:nil data:nil];
    if (_parent != nil) {
        [obj _setSBContext:[_parent _sbContext]];
    }
    SBObjectState *st = [obj _sbState];
    st->_parent = [_parent retain];
    st->_keyForm = keyForm;
    st->_keyData = [keyData retain];
    return [obj autorelease];
}

- (id)objectWithName:(NSString *)name {
    NSMutableArray *storage = sb_array_storage(self);
    for (id item in storage) {
        if ([item isKindOfClass:[SBObject class]]) {
            SBObject *sb = (SBObject *)item;
            NSDictionary *props = [sb properties];
            id itemName = props != nil ? [props objectForKey:@"name"] : nil;
            if (itemName != nil && [itemName isEqual:name]) {
                return item;
            }
            SBObjectState *st = [sb _sbState];
            if (st->_keyForm == 'name' && st->_keyData != nil && [st->_keyData isEqual:name]) {
                return item;
            }
        }
    }
    return [self _makeReferenceWithKeyForm:'name' keyData:name];
}

- (id)objectWithID:(id)identifier {
    NSMutableArray *storage = sb_array_storage(self);
    for (id item in storage) {
        if ([item isKindOfClass:[SBObject class]]) {
            SBObject *sb = (SBObject *)item;
            NSDictionary *props = [sb properties];
            id itemID = props != nil ? [props objectForKey:@"id"] : nil;
            if (itemID != nil && [itemID isEqual:identifier]) {
                return item;
            }
            SBObjectState *st = [sb _sbState];
            if (st->_keyForm == 'ID  ' && st->_keyData != nil &&
                [st->_keyData isEqual:identifier]) {
                return item;
            }
        }
    }
    return [self _makeReferenceWithKeyForm:'ID  ' keyData:identifier];
}

- (id)objectAtLocation:(id)location {
    NSMutableArray *storage = sb_array_storage(self);
    if ([location isKindOfClass:[NSNumber class]]) {
        NSInteger idx = [(NSNumber *)location integerValue];
        if (idx >= 0 && (NSUInteger)idx < [storage count]) {
            return [storage objectAtIndex:(NSUInteger)idx];
        }
    }
    return [self _makeReferenceWithKeyForm:'indx' keyData:location];
}

- (NSArray *)arrayByApplyingSelector:(SEL)selector {
    NSMutableArray *storage = sb_array_storage(self);
    NSMutableArray *results = [NSMutableArray arrayWithCapacity:[storage count]];
    if (selector == NULL) {
        return results;
    }
    for (id item in storage) {
        if ([item respondsToSelector:selector]) {
            id res = [item performSelector:selector];
            if (res != nil) {
                [results addObject:res];
            }
        }
    }
    return results;
}

- (NSArray *)arrayByApplyingSelector:(SEL)aSelector withObject:(id)argument {
    NSMutableArray *storage = sb_array_storage(self);
    NSMutableArray *results = [NSMutableArray arrayWithCapacity:[storage count]];
    if (aSelector == NULL) {
        return results;
    }
    for (id item in storage) {
        if ([item respondsToSelector:aSelector]) {
            id res = [item performSelector:aSelector withObject:argument];
            if (res != nil) {
                [results addObject:res];
            }
        }
    }
    return results;
}

- (NSArray *)get {
    return [NSArray arrayWithArray:sb_array_storage(self)];
}

@end

@implementation SBApplication

static NSURL *sb_find_app_url_for_bundle_id(NSString *ident) {
    if (ident == nil || [ident length] == 0) {
        return nil;
    }
    NSBundle *mainBundle = [NSBundle mainBundle];
    NSString *mainID = [mainBundle bundleIdentifier];
    if (mainID != nil && [mainID isEqualToString:ident]) {
        NSString *mainPath = [mainBundle bundlePath];
        return mainPath != nil ? [NSURL fileURLWithPath:mainPath] : nil;
    }
    NSFileManager *fm = [NSFileManager defaultManager];
    NSArray *searchDirs = [NSArray arrayWithObjects:@"/Applications", @"/System/Applications",
                                                    @"/System/Library/CoreServices", nil];
    for (NSString *dir in searchDirs) {
        NSArray *entries = [fm contentsOfDirectoryAtPath:dir error:nil];
        for (NSString *entry in entries) {
            if (![[entry pathExtension] isEqualToString:@"app"]) {
                continue;
            }
            NSString *fullPath = [dir stringByAppendingPathComponent:entry];
            NSBundle *bundle = [NSBundle bundleWithPath:fullPath];
            NSString *bid = [bundle bundleIdentifier];
            if (bid != nil && [bid isEqualToString:ident]) {
                return [NSURL fileURLWithPath:fullPath];
            }
        }
    }
    return nil;
}

- (SBApplication *)initWithBundleIdentifier:(NSString *)ident {
    if (ident == nil || [ident length] == 0) {
        [self release];
        return nil;
    }
    NSURL *resolvedURL = sb_find_app_url_for_bundle_id(ident);
    if (resolvedURL == nil) {
        [self release];
        return nil;
    }
    self = [super initWithElementCode:'capp' properties:nil data:nil];
    if (self != nil) {
        SBAppContext *ctx = [[SBAppContext alloc] init];
        ctx->_bundleIdentifier = [ident copy];
        ctx->_url = [resolvedURL copy];
        [self _setSBContext:ctx];
        [ctx release];
    }
    return self;
}

- (SBApplication *)initWithURL:(NSURL *)url {
    if (url == nil) {
        [self release];
        return nil;
    }
    NSString *scheme = [url scheme];
    if ([url isFileURL]) {
        NSString *path = [url path];
        if (path == nil || ![[NSFileManager defaultManager] fileExistsAtPath:path]) {
            [self release];
            return nil;
        }
    } else if (scheme == nil || [scheme caseInsensitiveCompare:@"eppc"] != NSOrderedSame) {
        [self release];
        return nil;
    }
    self = [super initWithElementCode:'capp' properties:nil data:nil];
    if (self != nil) {
        SBAppContext *ctx = [[SBAppContext alloc] init];
        ctx->_url = [url copy];
        if ([url isFileURL]) {
            NSString *path = [url path];
            NSBundle *bundle = path != nil ? [NSBundle bundleWithPath:path] : nil;
            NSString *bid = [bundle bundleIdentifier];
            if (bid != nil) {
                ctx->_bundleIdentifier = [bid copy];
            }
        }
        [self _setSBContext:ctx];
        [ctx release];
    }
    return self;
}

- (SBApplication *)initWithProcessIdentifier:(pid_t)pid {
    if (pid <= 0) {
        [self release];
        return nil;
    }
    self = [super initWithElementCode:'capp' properties:nil data:nil];
    if (self != nil) {
        SBAppContext *ctx = [[SBAppContext alloc] init];
        ctx->_pid = pid;
        [self _setSBContext:ctx];
        [ctx release];
    }
    return self;
}

+ (SBApplication *)applicationWithBundleIdentifier:(NSString *)ident {
    return [[[self alloc] initWithBundleIdentifier:ident] autorelease];
}

+ (SBApplication *)applicationWithURL:(NSURL *)url {
    return [[[self alloc] initWithURL:url] autorelease];
}

+ (SBApplication *)applicationWithProcessIdentifier:(pid_t)pid {
    return [[[self alloc] initWithProcessIdentifier:pid] autorelease];
}

- (Class)classForScriptingClass:(NSString *)className {
    if (className == nil || [className length] == 0) {
        return Nil;
    }
    Class cls = NSClassFromString(className);
    if (cls != Nil && [cls isSubclassOfClass:[SBObject class]]) {
        return cls;
    }
    return Nil;
}

- (BOOL)isRunning {
    SBAppContext *ctx = [self _sbContext];
    if (ctx == nil) {
        return NO;
    }
    if (ctx->_pid > 0) {
        if (kill(ctx->_pid, 0) == 0) {
            return YES;
        }
        return (errno == EPERM) ? YES : NO;
    }
    if (ctx->_bundleIdentifier != nil) {
        NSString *mainID = [[NSBundle mainBundle] bundleIdentifier];
        if (mainID != nil && [mainID isEqualToString:ctx->_bundleIdentifier]) {
            return YES;
        }
    }
    return NO;
}

- (void)activate {
    /* Clean-room no-op when target app IPC activation is unavailable. */
}

- (id<SBApplicationDelegate>)delegate {
    SBAppContext *ctx = [self _sbContext];
    return ctx != nil ? ctx->_delegate : nil;
}

- (void)setDelegate:(id<SBApplicationDelegate>)delegate {
    SBAppContext *ctx = [self _sbContext];
    if (ctx != nil && ctx->_delegate != delegate) {
        [(id)ctx->_delegate release];
        ctx->_delegate = [(id)delegate retain];
    }
}

- (LSLaunchFlags)launchFlags {
    SBAppContext *ctx = [self _sbContext];
    return ctx != nil ? ctx->_launchFlags : kSBDefaultLaunchFlags;
}

- (void)setLaunchFlags:(LSLaunchFlags)launchFlags {
    SBAppContext *ctx = [self _sbContext];
    if (ctx != nil) {
        ctx->_launchFlags = launchFlags;
    }
}

- (AESendMode)sendMode {
    SBAppContext *ctx = [self _sbContext];
    return ctx != nil ? ctx->_sendMode : kAEWaitReply;
}

- (void)setSendMode:(AESendMode)sendMode {
    SBAppContext *ctx = [self _sbContext];
    if (ctx != nil) {
        ctx->_sendMode = sendMode;
    }
}

- (long)timeout {
    SBAppContext *ctx = [self _sbContext];
    return ctx != nil ? ctx->_timeout : kAEDefaultTimeout;
}

- (void)setTimeout:(long)timeout {
    SBAppContext *ctx = [self _sbContext];
    if (ctx != nil) {
        ctx->_timeout = timeout;
    }
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    SBAppContext *ctx = [self _sbContext];
    if (ctx != nil) {
        if (ctx->_bundleIdentifier != nil) {
            [coder encodeObject:ctx->_bundleIdentifier forKey:kSBAppBundleIDKey];
        }
        if (ctx->_url != nil) {
            [coder encodeObject:ctx->_url forKey:kSBAppURLKey];
        }
        [coder encodeInt32:(int32_t)ctx->_pid forKey:kSBAppPIDKey];
        [coder encodeInt32:(int32_t)ctx->_launchFlags forKey:kSBAppLaunchFlagsKey];
        [coder encodeInt32:(int32_t)ctx->_sendMode forKey:kSBAppSendModeKey];
        [coder encodeInteger:(NSInteger)ctx->_timeout forKey:kSBAppTimeoutKey];
    }
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        SBAppContext *ctx = [[SBAppContext alloc] init];
        ctx->_bundleIdentifier = [[coder decodeObjectForKey:kSBAppBundleIDKey] copy];
        ctx->_url = [[coder decodeObjectForKey:kSBAppURLKey] copy];
        ctx->_pid = (pid_t)[coder decodeInt32ForKey:kSBAppPIDKey];
        ctx->_launchFlags = (LSLaunchFlags)[coder decodeInt32ForKey:kSBAppLaunchFlagsKey];
        ctx->_sendMode = (AESendMode)[coder decodeInt32ForKey:kSBAppSendModeKey];
        ctx->_timeout = (long)[coder decodeIntegerForKey:kSBAppTimeoutKey];
        [self _setSBContext:ctx];
        [ctx release];
    }
    return self;
}

@end
