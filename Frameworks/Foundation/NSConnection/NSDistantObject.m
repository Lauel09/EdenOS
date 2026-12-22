/* SPDX-License-Identifier: MPL-2.0
 * NSDistantObject.m -- Distributed Objects proxy over NSConnection.
 * Uses register-safe protocol trampolines on arm64/amd64 plus full
 * NSInvocation forwarding fallback.
 */
#import <Foundation/NSDistantObject.h>
#import <Foundation/NSConnection.h>
#import <Foundation/NSException.h>
#import <Foundation/NSInvocation.h>
#import <Foundation/NSMethodSignature.h>
#import <Foundation/NSString.h>
#import <objc/runtime.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

@interface NSProxy (NSProxyDOPrivate)
- (void)doesNotRecognizeSelector:(SEL)selector;
@end

@interface NSConnection (NSConnectionDOPrivate)
- (uint64_t)_exportLocalObject:(id)obj;
- (NSString *)_remoteRawTypesForWireID:(uint64_t)wireID selector:(SEL)sel;
- (uintptr_t)_sendRawSelector:(SEL)sel
                     rawTypes:(const char *)rawTypes
                       wireID:(uint64_t)wireID
                         args:(const uintptr_t *)rawArgs
                     argCount:(NSUInteger)argCount;
- (double)_sendRawSelectorFP:(SEL)sel
                    rawTypes:(const char *)rawTypes
                      wireID:(uint64_t)wireID
                        args:(const uintptr_t *)rawArgs
                    argCount:(NSUInteger)argCount;
- (void)_sendInvocation:(NSInvocation *)invocation
              forWireID:(uint64_t)wireID
               protocol:(Protocol *)protocol;
@end

static const char *_nsdo_skip_qualifiers(const char *t)
{
    if (t == NULL) return "";
    while (*t == 'r' || *t == 'n' || *t == 'N' || *t == 'o' ||
           *t == 'O' || *t == 'R' || *t == 'V') {
        t++;
    }
    return t;
}

static BOOL _nsdo_type_is_fp(const char *t)
{
    t = _nsdo_skip_qualifiers(t);
    return (t[0] == 'd' || t[0] == 'f');
}

static void _nsdo_strip_qualifiers(const char *src, char *dst, size_t cap)
{
    if (src == NULL || dst == NULL || cap == 0) {
        if (dst != NULL && cap > 0) dst[0] = '\0';
        return;
    }
    size_t out = 0;
    int depth = 0;
    BOOL inQuotes = NO;
    for (const char *p = src; *p != '\0' && out + 1 < cap; p++) {
        char c = *p;
        if (c == '"') {
            inQuotes = !inQuotes;
            dst[out++] = c;
            continue;
        }
        if (!inQuotes) {
            if (c == '{' || c == '(' || c == '[') {
                depth++;
            } else if ((c == '}' || c == ')' || c == ']') && depth > 0) {
                depth--;
            } else if (depth == 0 &&
                       (c == 'r' || c == 'n' || c == 'N' || c == 'o' ||
                        c == 'O' || c == 'R' || c == 'V')) {
                continue;
            }
        }
        dst[out++] = c;
    }
    dst[out] = '\0';
}

static struct objc_method_description _nsdo_find_protocol_method(Protocol *proto, SEL sel)
{
    struct objc_method_description empty = { NULL, NULL };
    if (proto == NULL || sel == NULL) return empty;
    struct objc_method_description desc = protocol_getMethodDescription(proto, sel, YES, YES);
    if (desc.types != NULL) return desc;
    desc = protocol_getMethodDescription(proto, sel, NO, YES);
    if (desc.types != NULL) return desc;
    unsigned int count = 0;
    Protocol **parents = protocol_copyProtocolList(proto, &count);
    if (parents != NULL) {
        for (unsigned int i = 0; i < count; i++) {
            desc = _nsdo_find_protocol_method(parents[i], sel);
            if (desc.types != NULL) {
                free(parents);
                return desc;
            }
        }
        free(parents);
    }
    return empty;
}

static BOOL _nsdo_is_reserved_selector(SEL sel)
{
    if (sel == NULL) return YES;
    const char *name = sel_getName(sel);
    if (name == NULL) return YES;
    static const char *const kReserved[] = {
        "retain", "release", "autorelease", "retainCount", "dealloc",
        "finalize", "class", "superclass", "self", "zone", "isProxy",
        "hash", "isEqual:", "description", "debugDescription",
        "connectionForProxy", "setProtocolForProxy:", "conformsToProtocol:",
        "methodSignatureForSelector:", "forwardInvocation:",
        "respondsToSelector:", "doesNotRecognizeSelector:",
        "isKindOfClass:", "isMemberOfClass:",
        "performSelector:", "performSelector:withObject:",
        "performSelector:withObject:withObject:",
        "initWithLocal:connection:", "initWithTarget:connection:",
        "encodeWithCoder:", "initWithCoder:",
        NULL
    };
    for (int i = 0; kReserved[i] != NULL; i++) {
        if (strcmp(name, kReserved[i]) == 0) {
            return YES;
        }
    }
    return NO;
}

@implementation NSDistantObject {
    uint64_t _wireID;
    BOOL _isRemote;
}

- (instancetype)initWithLocal:(id)local connection:(NSConnection *)connection
{
    _connection = [connection retain];
    _protocol = nil;
    _localOrRemote = [local retain];
    _isRemote = NO;
    _wireID = connection != nil ? [connection _exportLocalObject:local] : 0;
    return self;
}

- (instancetype)initWithTarget:(id)remote connection:(NSConnection *)connection
{
    _connection = [connection retain];
    _protocol = nil;
    _localOrRemote = remote;
    _isRemote = YES;
    _wireID = (uint64_t)(uintptr_t)remote;
    return self;
}

+ (NSDistantObject *)proxyWithLocal:(id)local connection:(NSConnection *)connection
{
    return [[[self alloc] initWithLocal:local connection:connection] autorelease];
}

+ (NSDistantObject *)proxyWithTarget:(id)remote connection:(NSConnection *)connection
{
    return [[[self alloc] initWithTarget:remote connection:connection] autorelease];
}

- (void)dealloc
{
    if (!_isRemote) {
        [_localOrRemote release];
    }
    [_connection release];
    [super dealloc];
}

- (uint64_t)_wireID
{
    return _wireID;
}

- (BOOL)_isRemote
{
    return _isRemote;
}

- (id)_localTarget
{
    return _isRemote ? nil : _localOrRemote;
}

- (NSConnection *)connectionForProxy
{
    return _connection;
}

static uintptr_t _nsdo_trampoline_gp4(id self, SEL _cmd,
                                      uintptr_t a0, uintptr_t a1,
                                      uintptr_t a2, uintptr_t a3);
static uintptr_t _nsdo_trampoline_gp6(id self, SEL _cmd,
                                      uintptr_t a0, uintptr_t a1,
                                      uintptr_t a2, uintptr_t a3,
                                      uintptr_t a4, uintptr_t a5);
static double _nsdo_trampoline_fp_ret(id self, SEL _cmd,
                                      uintptr_t a0, uintptr_t a1,
                                      uintptr_t a2, uintptr_t a3);

static void _nsdo_register_protocol_trampolines(Protocol *proto)
{
    if (proto == NULL) return;
    Class cls = [NSDistantObject class];
    for (int reqPass = 0; reqPass < 2; reqPass++) {
        unsigned int count = 0;
        struct objc_method_description *descs =
            protocol_copyMethodDescriptionList(proto, reqPass == 0 ? YES : NO, YES, &count);
        if (descs != NULL) {
            for (unsigned int i = 0; i < count; i++) {
                SEL sel = descs[i].name;
                const char *types = descs[i].types;
                if (sel == NULL || types == NULL || _nsdo_is_reserved_selector(sel)) {
                    continue;
                }
                char cleanTypes[512];
                _nsdo_strip_qualifiers(types, cleanTypes, sizeof(cleanTypes));
                NSMethodSignature *sig = [NSMethodSignature signatureWithObjCTypes:cleanTypes];
                if (sig == nil) continue;
                NSUInteger nargs = [sig numberOfArguments];
                NSUInteger userArgs = (nargs > 2) ? (nargs - 2) : 0;
                if (userArgs > 6) continue;
                BOOL hasFPArg = NO;
                for (NSUInteger a = 2; a < nargs; a++) {
                    if (_nsdo_type_is_fp([sig getArgumentTypeAtIndex:a])) {
                        hasFPArg = YES;
                        break;
                    }
                }
                if (hasFPArg) continue;
                const char *retType = [sig methodReturnType];
                IMP imp = NULL;
                if (_nsdo_type_is_fp(retType)) {
                    if (userArgs <= 4) {
                        imp = (IMP)_nsdo_trampoline_fp_ret;
                    }
                } else {
                    imp = (userArgs <= 4)
                        ? (IMP)_nsdo_trampoline_gp4
                        : (IMP)_nsdo_trampoline_gp6;
                }
                if (imp != NULL) {
                    class_addMethod(cls, sel, imp, cleanTypes);
                }
            }
            free(descs);
        }
    }
    unsigned int pcount = 0;
    Protocol **parents = protocol_copyProtocolList(proto, &pcount);
    if (parents != NULL) {
        for (unsigned int i = 0; i < pcount; i++) {
            _nsdo_register_protocol_trampolines(parents[i]);
        }
        free(parents);
    }
}

- (void)setProtocolForProxy:(Protocol *)protocol
{
    _protocol = protocol;
    if (protocol != NULL) {
        _nsdo_register_protocol_trampolines(protocol);
    }
}

- (BOOL)conformsToProtocol:(Protocol *)aProtocol
{
    if (_protocol != NULL && aProtocol != NULL) {
        if (protocol_conformsToProtocol(_protocol, aProtocol)) {
            return YES;
        }
    }
    if (!_isRemote && _localOrRemote != nil) {
        return [_localOrRemote conformsToProtocol:aProtocol];
    }
    return NO;
}

- (BOOL)respondsToSelector:(SEL)aSelector
{
    if (_protocol != NULL) {
        struct objc_method_description desc = _nsdo_find_protocol_method(_protocol, aSelector);
        if (desc.types != NULL) return YES;
    }
    if (!_isRemote && _localOrRemote != nil) {
        return [_localOrRemote respondsToSelector:aSelector];
    }
    return ([self methodSignatureForSelector:aSelector] != nil);
}

- (NSMethodSignature *)methodSignatureForSelector:(SEL)aSelector
{
    if (!_isRemote && _localOrRemote != nil) {
        return [_localOrRemote methodSignatureForSelector:aSelector];
    }
    if (_protocol != NULL) {
        struct objc_method_description desc = _nsdo_find_protocol_method(_protocol, aSelector);
        if (desc.types != NULL) {
            char cleanTypes[512];
            _nsdo_strip_qualifiers(desc.types, cleanTypes, sizeof(cleanTypes));
            return [NSMethodSignature signatureWithObjCTypes:cleanTypes];
        }
    }
    if (_connection != nil) {
        NSString *rawTypes = [_connection _remoteRawTypesForWireID:_wireID selector:aSelector];
        if (rawTypes != nil && [rawTypes length] > 0) {
            char cleanTypes[512];
            _nsdo_strip_qualifiers([rawTypes UTF8String], cleanTypes, sizeof(cleanTypes));
            return [NSMethodSignature signatureWithObjCTypes:cleanTypes];
        }
    }
    return nil;
}

- (void)forwardInvocation:(NSInvocation *)anInvocation
{
    if (!_isRemote && _localOrRemote != nil) {
        [anInvocation invokeWithTarget:_localOrRemote];
        return;
    }
    if (_connection == nil || ![_connection isValid]) {
        [NSException raise:NSObjectInaccessibleException
                    format:@"NSDistantObject connection is invalid"];
        return;
    }
    [_connection _sendInvocation:anInvocation forWireID:_wireID protocol:_protocol];
}

- (uintptr_t)_dispatchRawSelector:(SEL)sel args:(const uintptr_t *)rawArgs argCount:(NSUInteger)argCount
{
    if (!_isRemote && _localOrRemote != nil) {
        IMP imp = [_localOrRemote methodForSelector:sel];
        if (imp == NULL) {
            [self doesNotRecognizeSelector:sel];
            return 0;
        }
        if (argCount <= 4) {
            return ((uintptr_t (*)(id, SEL, uintptr_t, uintptr_t, uintptr_t, uintptr_t))imp)(
                _localOrRemote, sel, rawArgs[0], rawArgs[1], rawArgs[2], rawArgs[3]);
        }
        return ((uintptr_t (*)(id, SEL, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t))imp)(
            _localOrRemote, sel, rawArgs[0], rawArgs[1], rawArgs[2], rawArgs[3], rawArgs[4], rawArgs[5]);
    }
    if (_connection == nil || ![_connection isValid]) {
        [NSException raise:NSObjectInaccessibleException
                    format:@"NSDistantObject connection is invalid"];
        return 0;
    }
    const char *rawTypes = NULL;
    NSString *fetchedTypes = nil;
    if (_protocol != NULL) {
        struct objc_method_description desc = _nsdo_find_protocol_method(_protocol, sel);
        rawTypes = desc.types;
    }
    if (rawTypes == NULL) {
        fetchedTypes = [_connection _remoteRawTypesForWireID:_wireID selector:sel];
        rawTypes = fetchedTypes ? [fetchedTypes UTF8String] : NULL;
    }
    if (rawTypes == NULL) {
        [self doesNotRecognizeSelector:sel];
        return 0;
    }
    return [_connection _sendRawSelector:sel
                                rawTypes:rawTypes
                                  wireID:_wireID
                                    args:rawArgs
                                argCount:argCount];
}

- (double)_dispatchRawSelectorFP:(SEL)sel args:(const uintptr_t *)rawArgs argCount:(NSUInteger)argCount
{
    if (!_isRemote && _localOrRemote != nil) {
        IMP imp = [_localOrRemote methodForSelector:sel];
        if (imp == NULL) {
            [self doesNotRecognizeSelector:sel];
            return 0.0;
        }
        return ((double (*)(id, SEL, uintptr_t, uintptr_t, uintptr_t, uintptr_t))imp)(
            _localOrRemote, sel, rawArgs[0], rawArgs[1], rawArgs[2], rawArgs[3]);
    }
    if (_connection == nil || ![_connection isValid]) {
        [NSException raise:NSObjectInaccessibleException
                    format:@"NSDistantObject connection is invalid"];
        return 0.0;
    }
    const char *rawTypes = NULL;
    NSString *fetchedTypes = nil;
    if (_protocol != NULL) {
        struct objc_method_description desc = _nsdo_find_protocol_method(_protocol, sel);
        rawTypes = desc.types;
    }
    if (rawTypes == NULL) {
        fetchedTypes = [_connection _remoteRawTypesForWireID:_wireID selector:sel];
        rawTypes = fetchedTypes ? [fetchedTypes UTF8String] : NULL;
    }
    if (rawTypes == NULL) {
        [self doesNotRecognizeSelector:sel];
        return 0.0;
    }
    return [_connection _sendRawSelectorFP:sel
                                  rawTypes:rawTypes
                                    wireID:_wireID
                                      args:rawArgs
                                  argCount:argCount];
}

static uintptr_t _nsdo_trampoline_gp4(id self, SEL _cmd,
                                      uintptr_t a0, uintptr_t a1,
                                      uintptr_t a2, uintptr_t a3)
{
    uintptr_t args[4] = { a0, a1, a2, a3 };
    return [(NSDistantObject *)self _dispatchRawSelector:_cmd args:args argCount:4];
}

static uintptr_t _nsdo_trampoline_gp6(id self, SEL _cmd,
                                      uintptr_t a0, uintptr_t a1,
                                      uintptr_t a2, uintptr_t a3,
                                      uintptr_t a4, uintptr_t a5)
{
    uintptr_t args[6] = { a0, a1, a2, a3, a4, a5 };
    return [(NSDistantObject *)self _dispatchRawSelector:_cmd args:args argCount:6];
}

static double _nsdo_trampoline_fp_ret(id self, SEL _cmd,
                                      uintptr_t a0, uintptr_t a1,
                                      uintptr_t a2, uintptr_t a3)
{
    uintptr_t args[4] = { a0, a1, a2, a3 };
    return [(NSDistantObject *)self _dispatchRawSelectorFP:_cmd args:args argCount:4];
}

@end
