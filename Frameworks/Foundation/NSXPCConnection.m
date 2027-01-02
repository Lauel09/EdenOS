/* SPDX-License-Identifier: MPL-2.0
 * NSXPCConnection.m -- Real NSXPCConnection, NSXPCInterface, and
 * NSXPCListenerEndpoint backed by libxpc (xpc_connection_t / xpc_endpoint_t).
 */
#import <Foundation/NSXPCConnection.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSException.h>
#import <Foundation/NSInvocation.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSMethodSignature.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSProxy.h>
#import <Foundation/NSString.h>
#include <objc/runtime.h>
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
#include <mach/mach.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

/* Cocoa XPC error codes (matching macOS FoundationErrors.h). */
enum {
    kNSXPCConnectionInterrupted = 4097,
    kNSXPCConnectionInvalid = 4099,
    kNSXPCConnectionReplyInvalid = 4101
};

/* Clang ObjC block ABI structures for reading reply block signatures. */
enum {
    kBlockHasCopyDispose = (1 << 25),
    kBlockHasSignature = (1 << 30)
};

struct _nsxpc_block_descriptor_1 {
    unsigned long int reserved;
    unsigned long int size;
};

struct _nsxpc_block_descriptor_2 {
    void (*copy)(void *dst, const void *src);
    void (*dispose)(const void *src);
};

struct _nsxpc_block_descriptor_3 {
    const char *signature;
    const char *layout;
};

struct _nsxpc_block_layout {
    void *isa;
    int flags;
    int reserved;
    void (*invoke)(void *, ...);
    struct _nsxpc_block_descriptor_1 *descriptor;
};

static const char *_nsxpc_block_signature(id block)
{
    if (block == nil) return NULL;
    struct _nsxpc_block_layout *blk = (struct _nsxpc_block_layout *)block;
    if ((blk->flags & kBlockHasSignature) == 0 || blk->descriptor == NULL) {
        return NULL;
    }
    uintptr_t p = (uintptr_t)blk->descriptor + sizeof(struct _nsxpc_block_descriptor_1);
    if (blk->flags & kBlockHasCopyDispose) {
        p += sizeof(struct _nsxpc_block_descriptor_2);
    }
    return ((struct _nsxpc_block_descriptor_3 *)p)->signature;
}

static const char *_nsxpc_skip_qualifiers(const char *t)
{
    if (t == NULL) return "";
    while (*t == 'r' || *t == 'n' || *t == 'N' || *t == 'o' ||
           *t == 'O' || *t == 'R' || *t == 'V') {
        t++;
    }
    return t;
}

static BOOL _nsxpc_type_is_block(const char *t)
{
    t = _nsxpc_skip_qualifiers(t);
    return (t[0] == '@' && t[1] == '?');
}

/* EdenOS NSMethodSignature strips '?' from "@?", so inspect the raw ObjC
 * protocol method encoding directly and also support runtime block detection. */
static BOOL _nsxpc_raw_types_has_trailing_block(const char *rawTypes)
{
    if (rawTypes == NULL) return NO;
    const char *lastAtQ = NULL;
    for (const char *p = rawTypes; *p != '\0'; p++) {
        if (p[0] == '@' && p[1] == '?') {
            lastAtQ = p;
        }
    }
    if (lastAtQ == NULL) return NO;
    const char *p = lastAtQ + 2;
    if (*p == '"') {
        p++;
        while (*p != '\0' && *p != '"') p++;
        if (*p == '"') p++;
    }
    while (*p >= '0' && *p <= '9') p++;
    return (*p == '\0');
}

static BOOL _nsxpc_protocol_selector_has_reply(Protocol *proto, SEL sel)
{
    if (proto == NULL || sel == NULL) return NO;
    struct objc_method_description desc = protocol_getMethodDescription(proto, sel, YES, YES);
    if (desc.types == NULL) {
        desc = protocol_getMethodDescription(proto, sel, NO, YES);
    }
    return _nsxpc_raw_types_has_trailing_block(desc.types);
}

static BOOL _nsxpc_is_block_object(id obj)
{
    if (obj == nil) return NO;
    Class cls = object_getClass(obj);
    while (cls != Nil) {
        const char *name = class_getName(cls);
        if (name != NULL && strstr(name, "Block") != NULL) {
            return YES;
        }
        cls = class_getSuperclass(cls);
    }
    return NO;
}

static BOOL _nsxpc_type_is_fp(const char *t)
{
    t = _nsxpc_skip_qualifiers(t);
    return (t[0] == 'd' || t[0] == 'f');
}

static BOOL _nsxpc_type_is_obj(const char *t)
{
    t = _nsxpc_skip_qualifiers(t);
    return (t[0] == '@' || t[0] == '#');
}

/* Thread-local context for out-of-band XPC_TYPE_ENDPOINT transfer during
 * NSKeyedArchiver / NSKeyedUnarchiver, plus currentConnection tracking. */
static _Thread_local xpc_object_t tls_xpc_encode_endpoints = NULL;
static _Thread_local xpc_object_t tls_xpc_decode_endpoints = NULL;
static _Thread_local NSXPCConnection *tls_current_connection = nil;

static NSData *_nsxpc_archive_with_endpoints(id obj, xpc_object_t *outEndpoints)
{
    xpc_object_t eps = xpc_array_create(NULL, 0);
    xpc_object_t prev = tls_xpc_encode_endpoints;
    tls_xpc_encode_endpoints = eps;
    NSData *data = nil;
    @try {
        data = [NSKeyedArchiver archivedDataWithRootObject:obj];
    } @catch (NSException *ex) {
        (void)ex;
        data = nil;
    }
    tls_xpc_encode_endpoints = prev;
    if (outEndpoints != NULL && eps != NULL && xpc_array_get_count(eps) > 0) {
        *outEndpoints = eps; /* caller releases */
    } else {
        if (outEndpoints != NULL) *outEndpoints = NULL;
        if (eps != NULL) xpc_release(eps);
    }
    return data;
}

static id _nsxpc_unarchive_with_endpoints(const void *bytes, size_t len, xpc_object_t endpoints)
{
    if (bytes == NULL || len == 0) return nil;
    NSData *data = [NSData dataWithBytes:bytes length:len];
    xpc_object_t prev = tls_xpc_decode_endpoints;
    tls_xpc_decode_endpoints = endpoints;
    id obj = nil;
    @try {
        obj = [NSKeyedUnarchiver unarchiveObjectWithData:data];
    } @catch (NSException *ex) {
        (void)ex;
        obj = nil;
    }
    tls_xpc_decode_endpoints = prev;
    return obj;
}

/* Private interfaces shared with NSXPCListener.m */
@interface NSXPCListenerEndpoint (NSXPCPrivate)
- (instancetype)_initWithXPCEndpoint:(void *)endpoint;
- (void *)_xpcEndpoint;
@end

@interface NSXPCConnection (NSXPCPrivate)
- (instancetype)_initWithXPCConnection:(void *)xpcConn;
- (void *)_xpcConnection;
- (void *)_dispatchQueue;
- (BOOL)_isInvalidated;
- (void)_handleXPCEvent:(xpc_object_t)event;
@end

/* Box an argument value from NSInvocation into an NSSecureCoding-friendly object. */
static id _nsxpc_box_invocation_arg(NSInvocation *inv, NSUInteger idx, const char *typeStr)
{
    const char *t = _nsxpc_skip_qualifiers(typeStr);
    switch (t[0]) {
        case '@':
        case '#': {
            id obj = nil;
            [inv getArgument:&obj atIndex:idx];
            return obj ? obj : [NSNull null];
        }
        case 'c': {
            char v = 0;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithChar:v];
        }
        case 'C': {
            unsigned char v = 0;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithUnsignedChar:v];
        }
        case 'B': {
            bool v = false;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithBool:v ? YES : NO];
        }
        case 's': {
            short v = 0;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithShort:v];
        }
        case 'S': {
            unsigned short v = 0;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithUnsignedShort:v];
        }
        case 'i': {
            int v = 0;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithInt:v];
        }
        case 'I': {
            unsigned int v = 0;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithUnsignedInt:v];
        }
        case 'l': {
            long v = 0;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithLong:v];
        }
        case 'L': {
            unsigned long v = 0;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithUnsignedLong:v];
        }
        case 'q': {
            long long v = 0;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithLongLong:v];
        }
        case 'Q': {
            unsigned long long v = 0;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithUnsignedLongLong:v];
        }
        case 'f': {
            float v = 0.0f;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithFloat:v];
        }
        case 'd': {
            double v = 0.0;
            [inv getArgument:&v atIndex:idx];
            return [NSNumber numberWithDouble:v];
        }
        case '*': {
            const char *s = NULL;
            [inv getArgument:&s atIndex:idx];
            return s ? [NSString stringWithUTF8String:s] : [NSNull null];
        }
        default:
            return [NSNull null];
    }
}

/* Unbox a decoded argument object and set it on NSInvocation. */
static void _nsxpc_unbox_invocation_arg(NSInvocation *inv, NSUInteger idx, const char *typeStr, id boxed)
{
    const char *t = _nsxpc_skip_qualifiers(typeStr);
    if (boxed == [NSNull null]) boxed = nil;
    switch (t[0]) {
        case '@':
        case '#': {
            [inv setArgument:&boxed atIndex:idx];
            break;
        }
        case 'c': {
            char v = [boxed isKindOfClass:[NSNumber class]] ? [boxed charValue] : 0;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 'C': {
            unsigned char v = [boxed isKindOfClass:[NSNumber class]] ? [boxed unsignedCharValue] : 0;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 'B': {
            bool v = [boxed isKindOfClass:[NSNumber class]] ? ([boxed boolValue] ? true : false) : false;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 's': {
            short v = [boxed isKindOfClass:[NSNumber class]] ? [boxed shortValue] : 0;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 'S': {
            unsigned short v = [boxed isKindOfClass:[NSNumber class]] ? [boxed unsignedShortValue] : 0;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 'i': {
            int v = [boxed isKindOfClass:[NSNumber class]] ? [boxed intValue] : 0;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 'I': {
            unsigned int v = [boxed isKindOfClass:[NSNumber class]] ? [boxed unsignedIntValue] : 0;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 'l': {
            long v = [boxed isKindOfClass:[NSNumber class]] ? [boxed longValue] : 0;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 'L': {
            unsigned long v = [boxed isKindOfClass:[NSNumber class]] ? [boxed unsignedLongValue] : 0;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 'q': {
            long long v = [boxed isKindOfClass:[NSNumber class]] ? [boxed longLongValue] : 0;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 'Q': {
            unsigned long long v = [boxed isKindOfClass:[NSNumber class]] ? [boxed unsignedLongLongValue] : 0;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 'f': {
            float v = [boxed isKindOfClass:[NSNumber class]] ? [boxed floatValue] : 0.0f;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case 'd': {
            double v = [boxed isKindOfClass:[NSNumber class]] ? [boxed doubleValue] : 0.0;
            [inv setArgument:&v atIndex:idx];
            break;
        }
        case '*': {
            const char *s = [boxed isKindOfClass:[NSString class]] ? [boxed UTF8String] : NULL;
            [inv setArgument:&s atIndex:idx];
            break;
        }
        default:
            break;
    }
}

/* Convert a boxed reply arg into a GP register value (id or integer) for
 * invoking the client's reply block. */
static uintptr_t _nsxpc_unbox_gp(id boxed, const char *typeStr)
{
    const char *t = _nsxpc_skip_qualifiers(typeStr);
    if (boxed == [NSNull null]) boxed = nil;
    if (_nsxpc_type_is_obj(t)) {
        return (uintptr_t)boxed;
    }
    if ([boxed isKindOfClass:[NSNumber class]]) {
        switch (t[0]) {
            case 'B': return (uintptr_t)([boxed boolValue] ? 1 : 0);
            case 'c': return (uintptr_t)(intptr_t)[boxed charValue];
            case 'C': return (uintptr_t)[boxed unsignedCharValue];
            case 's': return (uintptr_t)(intptr_t)[boxed shortValue];
            case 'S': return (uintptr_t)[boxed unsignedShortValue];
            case 'i': return (uintptr_t)(intptr_t)[boxed intValue];
            case 'I': return (uintptr_t)[boxed unsignedIntValue];
            case 'l': return (uintptr_t)[boxed longValue];
            case 'L': return (uintptr_t)[boxed unsignedLongValue];
            case 'q': return (uintptr_t)(int64_t)[boxed longLongValue];
            case 'Q': return (uintptr_t)(uint64_t)[boxed unsignedLongLongValue];
            default:  return (uintptr_t)(int64_t)[boxed longLongValue];
        }
    }
    return 0;
}

static double _nsxpc_unbox_fp(id boxed)
{
    if ([boxed isKindOfClass:[NSNumber class]]) {
        return [boxed doubleValue];
    }
    return 0.0;
}

/* Invoke a client reply block with decoded arguments (0..4 args) respecting
 * AAPCS64 and SysV AMD64 GP vs FP register calling conventions. */
static void _nsxpc_invoke_reply_block(id replyBlock, NSArray *decodedArgs)
{
    if (replyBlock == nil) return;
    const char *sigStr = _nsxpc_block_signature(replyBlock);
    NSMethodSignature *bsig = sigStr ? [NSMethodSignature signatureWithObjCTypes:sigStr] : nil;
    NSUInteger n = bsig ? ([bsig numberOfArguments] > 0 ? [bsig numberOfArguments] - 1 : 0)
                        : [decodedArgs count];
    if (n > 4) n = 4;

    const char *types[4] = { "@", "@", "@", "@" };
    uintptr_t gp[4] = { 0, 0, 0, 0 };
    double fp[4] = { 0.0, 0.0, 0.0, 0.0 };
    unsigned fpMask = 0;

    for (NSUInteger i = 0; i < n; i++) {
        if (bsig != nil && (i + 1) < [bsig numberOfArguments]) {
            types[i] = [bsig getArgumentTypeAtIndex:i + 1];
        }
        id item = (i < [decodedArgs count]) ? [decodedArgs objectAtIndex:i] : nil;
        if (_nsxpc_type_is_fp(types[i])) {
            fp[i] = _nsxpc_unbox_fp(item);
            fpMask |= (1u << i);
        } else {
            gp[i] = _nsxpc_unbox_gp(item, types[i]);
        }
    }

    if (n == 0) {
        ((void (^)(void))replyBlock)();
    } else if (n == 1) {
        if (fpMask == 0x1) {
            ((void (^)(double))replyBlock)(fp[0]);
        } else {
            ((void (^)(uintptr_t))replyBlock)(gp[0]);
        }
    } else if (n == 2) {
        switch (fpMask) {
            case 0x0: ((void (^)(uintptr_t, uintptr_t))replyBlock)(gp[0], gp[1]); break;
            case 0x1: ((void (^)(double, uintptr_t))replyBlock)(fp[0], gp[1]); break;
            case 0x2: ((void (^)(uintptr_t, double))replyBlock)(gp[0], fp[1]); break;
            case 0x3: ((void (^)(double, double))replyBlock)(fp[0], fp[1]); break;
        }
    } else if (n == 3) {
        if (fpMask == 0) {
            ((void (^)(uintptr_t, uintptr_t, uintptr_t))replyBlock)(gp[0], gp[1], gp[2]);
        } else if (fpMask == 0x1) {
            ((void (^)(double, uintptr_t, uintptr_t))replyBlock)(fp[0], gp[1], gp[2]);
        } else if (fpMask == 0x2) {
            ((void (^)(uintptr_t, double, uintptr_t))replyBlock)(gp[0], fp[1], gp[2]);
        } else if (fpMask == 0x4) {
            ((void (^)(uintptr_t, uintptr_t, double))replyBlock)(gp[0], gp[1], fp[2]);
        } else {
            ((void (^)(double, double, double))replyBlock)(fp[0], fp[1], fp[2]);
        }
    } else {
        ((void (^)(uintptr_t, uintptr_t, uintptr_t, uintptr_t))replyBlock)(gp[0], gp[1], gp[2], gp[3]);
    }
}

/* Box a raw GP register argument received by a server-synthesized reply block. */
static id _nsxpc_box_raw_gp(uintptr_t raw, const char *typeStr)
{
    const char *t = _nsxpc_skip_qualifiers(typeStr);
    if (_nsxpc_type_is_obj(t)) {
        id obj = (id)raw;
        return obj ? obj : [NSNull null];
    }
    switch (t[0]) {
        case 'B': return [NSNumber numberWithBool:(raw & 0xff) != 0];
        case 'c': return [NSNumber numberWithChar:(char)raw];
        case 'C': return [NSNumber numberWithUnsignedChar:(unsigned char)raw];
        case 's': return [NSNumber numberWithShort:(short)raw];
        case 'S': return [NSNumber numberWithUnsignedShort:(unsigned short)raw];
        case 'i': return [NSNumber numberWithInt:(int)raw];
        case 'I': return [NSNumber numberWithUnsignedInt:(unsigned int)raw];
        case 'l': return [NSNumber numberWithLong:(long)raw];
        case 'L': return [NSNumber numberWithUnsignedLong:(unsigned long)raw];
        case 'q': return [NSNumber numberWithLongLong:(long long)raw];
        case 'Q': return [NSNumber numberWithUnsignedLongLong:(unsigned long long)raw];
        default:  return [NSNumber numberWithLongLong:(long long)raw];
    }
}

/* Send an XPC reply dictionary containing archived reply arguments (plus OOB endpoints). */
static void _nsxpc_send_reply_array(xpc_connection_t xpcConn, xpc_object_t reqEvent,
                                    NSArray *replyArgs)
{
    xpc_object_t reply = xpc_dictionary_create_reply(reqEvent);
    if (reply != NULL) {
        xpc_object_t eps = NULL;
        NSData *data = _nsxpc_archive_with_endpoints(replyArgs ?: [NSArray array], &eps);
        if (data != nil) {
            xpc_dictionary_set_data(reply, "_nsxpc_reply_args", [data bytes], [data length]);
        }
        if (eps != NULL) {
            xpc_dictionary_set_value(reply, "_nsxpc_eps", eps);
            xpc_release(eps);
        }
        xpc_connection_send_message(xpcConn, reply);
        xpc_release(reply);
    }
}

/* Holds XPC reply resources for the exact lifetime of the synthesized reply block. */
@interface _NSXPCReplyState : NSObject {
    xpc_connection_t _xpcConn;
    xpc_object_t _reqEvent;
    _Atomic int _replied;
}
- (instancetype)initWithConnection:(xpc_connection_t)conn request:(xpc_object_t)req;
- (void)sendReplyArray:(NSArray *)replyArgs;
@end

@implementation _NSXPCReplyState
- (instancetype)initWithConnection:(xpc_connection_t)conn request:(xpc_object_t)req
{
    if ((self = [super init]) != nil) {
        _xpcConn = conn ? (xpc_connection_t)xpc_retain(conn) : NULL;
        _reqEvent = req ? xpc_retain(req) : NULL;
        atomic_init(&_replied, 0);
    }
    return self;
}

- (void)sendReplyArray:(NSArray *)replyArgs
{
    int expected = 0;
    if (!atomic_compare_exchange_strong(&_replied, &expected, 1)) {
        NSLog(@"NSXPCConnection: reply block invoked more than once; ignoring duplicate reply");
        return;
    }
    if (_xpcConn != NULL && _reqEvent != NULL) {
        _nsxpc_send_reply_array(_xpcConn, _reqEvent, replyArgs);
    }
}

- (void)dealloc
{
    if (_reqEvent != NULL) {
        xpc_release(_reqEvent);
        _reqEvent = NULL;
    }
    if (_xpcConn != NULL) {
        xpc_release(_xpcConn);
        _xpcConn = NULL;
    }
    [super dealloc];
}
@end

/* Synthesize a server-side reply block matching the client's reply block signature. */
static id _nsxpc_make_server_reply_block(xpc_connection_t xpcConn,
                                         xpc_object_t reqEvent,
                                         const char *replySigStr)
{
    NSMethodSignature *bsig = (replySigStr && replySigStr[0])
        ? [NSMethodSignature signatureWithObjCTypes:replySigStr]
        : nil;
    NSUInteger n = bsig ? ([bsig numberOfArguments] > 0 ? [bsig numberOfArguments] - 1 : 0) : 1;
    if (n > 4) n = 4;

    NSString *t0 = (bsig && n > 0) ? [NSString stringWithUTF8String:[bsig getArgumentTypeAtIndex:1]] : @"@";
    NSString *t1 = (bsig && n > 1) ? [NSString stringWithUTF8String:[bsig getArgumentTypeAtIndex:2]] : @"@";
    NSString *t2 = (bsig && n > 2) ? [NSString stringWithUTF8String:[bsig getArgumentTypeAtIndex:3]] : @"@";
    NSString *t3 = (bsig && n > 3) ? [NSString stringWithUTF8String:[bsig getArgumentTypeAtIndex:4]] : @"@";

    unsigned fpMask = 0;
    if (n > 0 && _nsxpc_type_is_fp([t0 UTF8String])) fpMask |= 0x1;
    if (n > 1 && _nsxpc_type_is_fp([t1 UTF8String])) fpMask |= 0x2;
    if (n > 2 && _nsxpc_type_is_fp([t2 UTF8String])) fpMask |= 0x4;
    if (n > 3 && _nsxpc_type_is_fp([t3 UTF8String])) fpMask |= 0x8;

    _NSXPCReplyState *state = [[_NSXPCReplyState alloc] initWithConnection:xpcConn request:reqEvent];

    id block = nil;
    if (n == 0) {
        block = [^{
            [state sendReplyArray:[NSArray array]];
        } copy];
    } else if (n == 1) {
        if (fpMask == 0x1) {
            block = [^(double a0) {
                [state sendReplyArray:[NSArray arrayWithObject:[NSNumber numberWithDouble:a0]]];
            } copy];
        } else {
            block = [^(uintptr_t a0) {
                id o0 = _nsxpc_box_raw_gp(a0, [t0 UTF8String]);
                [state sendReplyArray:[NSArray arrayWithObject:o0]];
            } copy];
        }
    } else if (n == 2) {
        if (fpMask == 0x0) {
            block = [^(uintptr_t a0, uintptr_t a1) {
                NSArray *arr = [NSArray arrayWithObjects:
                    _nsxpc_box_raw_gp(a0, [t0 UTF8String]),
                    _nsxpc_box_raw_gp(a1, [t1 UTF8String]), nil];
                [state sendReplyArray:arr];
            } copy];
        } else if (fpMask == 0x1) {
            block = [^(double a0, uintptr_t a1) {
                NSArray *arr = [NSArray arrayWithObjects:
                    [NSNumber numberWithDouble:a0],
                    _nsxpc_box_raw_gp(a1, [t1 UTF8String]), nil];
                [state sendReplyArray:arr];
            } copy];
        } else if (fpMask == 0x2) {
            block = [^(uintptr_t a0, double a1) {
                NSArray *arr = [NSArray arrayWithObjects:
                    _nsxpc_box_raw_gp(a0, [t0 UTF8String]),
                    [NSNumber numberWithDouble:a1], nil];
                [state sendReplyArray:arr];
            } copy];
        } else {
            block = [^(double a0, double a1) {
                NSArray *arr = [NSArray arrayWithObjects:
                    [NSNumber numberWithDouble:a0],
                    [NSNumber numberWithDouble:a1], nil];
                [state sendReplyArray:arr];
            } copy];
        }
    } else if (n == 3) {
        block = [^(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
            NSArray *arr = [NSArray arrayWithObjects:
                _nsxpc_box_raw_gp(a0, [t0 UTF8String]),
                _nsxpc_box_raw_gp(a1, [t1 UTF8String]),
                _nsxpc_box_raw_gp(a2, [t2 UTF8String]), nil];
            [state sendReplyArray:arr];
        } copy];
    } else {
        block = [^(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
            NSArray *arr = [NSArray arrayWithObjects:
                _nsxpc_box_raw_gp(a0, [t0 UTF8String]),
                _nsxpc_box_raw_gp(a1, [t1 UTF8String]),
                _nsxpc_box_raw_gp(a2, [t2 UTF8String]),
                _nsxpc_box_raw_gp(a3, [t3 UTF8String]), nil];
            [state sendReplyArray:arr];
        } copy];
    }

    [state release];
    return [block autorelease];
}

/* -------------------------------------------------------------------------- */
/* _NSXPCConnectionProxy                                                      */
/* -------------------------------------------------------------------------- */

@interface _NSXPCConnectionProxy : NSObject {
    NSXPCConnection *_connection;
    void (^_errorHandler)(NSError *error);
    BOOL _synchronous;
}
- (instancetype)initWithConnection:(NSXPCConnection *)connection
                      errorHandler:(void (^)(NSError *error))handler
                       synchronous:(BOOL)sync;
@end

@implementation _NSXPCConnectionProxy

- (instancetype)initWithConnection:(NSXPCConnection *)connection
                      errorHandler:(void (^)(NSError *error))handler
                       synchronous:(BOOL)sync
{
    self = [super init];
    if (self != nil) {
        _connection = [connection retain];
        _errorHandler = [handler copy];
        _synchronous = sync;
    }
    return self;
}

- (void)dealloc
{
    [_connection release];
    [_errorHandler release];
    [super dealloc];
}

- (NSMethodSignature *)methodSignatureForSelector:(SEL)sel
{
    Protocol *proto = [[_connection remoteObjectInterface] protocol];
    if (proto != NULL) {
        struct objc_method_description desc = protocol_getMethodDescription(proto, sel, YES, YES);
        if (desc.types == NULL) {
            desc = protocol_getMethodDescription(proto, sel, NO, YES);
        }
        if (desc.types != NULL) {
            return [NSMethodSignature signatureWithObjCTypes:desc.types];
        }
    }
    return [NSMethodSignature signatureWithObjCTypes:"v@:"];
}

- (void)_deliverErrorCode:(NSInteger)code message:(NSString *)msg
{
    if (_errorHandler != nil) {
        NSError *err = [NSError errorWithDomain:NSCocoaErrorDomain
                                           code:code
                                       userInfo:[NSDictionary dictionaryWithObject:msg
                                                                            forKey:NSLocalizedDescriptionKey]];
        _errorHandler(err);
    }
}

- (void)_sendSelector:(SEL)sel
           packedArgs:(NSArray *)packedArgs
             hasReply:(BOOL)hasReply
           replyBlock:(id)replyBlock
{
    xpc_connection_t xpcConn = (xpc_connection_t)[_connection _xpcConnection];
    if (xpcConn == NULL || [_connection _isInvalidated]) {
        [self _deliverErrorCode:kNSXPCConnectionInvalid
                        message:@"The connection to service was invalidated."];
        return;
    }

    id copiedReply = replyBlock ? [replyBlock copy] : nil;

    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "_nsxpc_sel", sel_getName(sel));
    xpc_dictionary_set_bool(msg, "_nsxpc_reply", hasReply ? true : false);

    if (hasReply && copiedReply != nil) {
        const char *rsig = _nsxpc_block_signature(copiedReply);
        if (rsig != NULL) {
            xpc_dictionary_set_string(msg, "_nsxpc_reply_sig", rsig);
        }
    }

    xpc_object_t eps = NULL;
    NSData *argData = _nsxpc_archive_with_endpoints(packedArgs ?: [NSArray array], &eps);
    if (argData != nil) {
        xpc_dictionary_set_data(msg, "_nsxpc_args", [argData bytes], [argData length]);
    }
    if (eps != NULL) {
        xpc_dictionary_set_value(msg, "_nsxpc_eps", eps);
        xpc_release(eps);
    }

    if (!hasReply) {
        xpc_connection_send_message(xpcConn, msg);
        xpc_release(msg);
        [copiedReply release];
        return;
    }

    void (^handleReply)(xpc_object_t) = ^(xpc_object_t reply) {
        if (reply == NULL || xpc_get_type(reply) == XPC_TYPE_ERROR) {
            NSInteger code = (reply == XPC_ERROR_CONNECTION_INTERRUPTED)
                ? kNSXPCConnectionInterrupted
                : kNSXPCConnectionInvalid;
            NSString *desc = (code == kNSXPCConnectionInterrupted)
                ? @"The connection to service was interrupted."
                : @"The connection to service was invalidated.";
            [self _deliverErrorCode:code message:desc];
            return;
        }
        if (xpc_dictionary_get_bool(reply, "_nsxpc_err")) {
            const char *emsg = xpc_dictionary_get_string(reply, "_nsxpc_err_msg");
            [self _deliverErrorCode:kNSXPCConnectionReplyInvalid
                            message:emsg ? [NSString stringWithUTF8String:emsg] : @"Remote XPC invocation failed."];
            return;
        }
        size_t rlen = 0;
        const void *rbytes = xpc_dictionary_get_data(reply, "_nsxpc_reply_args", &rlen);
        xpc_object_t reps = xpc_dictionary_get_value(reply, "_nsxpc_eps");
        if (reps != NULL && xpc_get_type(reps) != XPC_TYPE_ARRAY) reps = NULL;
        id decoded = _nsxpc_unarchive_with_endpoints(rbytes, rlen, reps);
        NSArray *arr = [decoded isKindOfClass:[NSArray class]] ? (NSArray *)decoded : [NSArray array];
        _nsxpc_invoke_reply_block(copiedReply, arr);
    };

    if (_synchronous) {
        xpc_object_t reply = xpc_connection_send_message_with_reply_sync(xpcConn, msg);
        xpc_release(msg);
        handleReply(reply);
        if (reply != NULL) xpc_release(reply);
        [copiedReply release];
    } else {
        dispatch_queue_t q = (dispatch_queue_t)[_connection _dispatchQueue];
        if (q == NULL) q = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
        [self retain];
        xpc_connection_send_message_with_reply(xpcConn, msg, q, ^(xpc_object_t reply) {
            handleReply(reply);
            [copiedReply release];
            [self release];
        });
        xpc_release(msg);
    }
}

- (void)_dispatchRawSelector:(SEL)sel args:(const uintptr_t *)rawArgs argCount:(NSUInteger)maxRaw
{
    NSMethodSignature *sig = [self methodSignatureForSelector:sel];
    NSUInteger nargs = [sig numberOfArguments];
    NSUInteger userArgs = (nargs > 2) ? (nargs - 2) : 0;
    if (userArgs > maxRaw) userArgs = maxRaw;

    BOOL hasReply = NO;
    id replyBlock = nil;
    NSUInteger payloadCount = userArgs;

    if (userArgs > 0) {
        const char *lastType = [sig getArgumentTypeAtIndex:2 + userArgs - 1];
        id lastObj = _nsxpc_type_is_obj(lastType) ? (id)(void *)rawArgs[userArgs - 1] : nil;
        if (_nsxpc_type_is_block(lastType) ||
            _nsxpc_protocol_selector_has_reply([[_connection remoteObjectInterface] protocol], sel) ||
            _nsxpc_is_block_object(lastObj)) {
            hasReply = YES;
            payloadCount = userArgs - 1;
            replyBlock = lastObj;
        }
    }

    NSMutableArray *packedArgs = [NSMutableArray arrayWithCapacity:payloadCount];
    for (NSUInteger i = 0; i < payloadCount; i++) {
        const char *type = [sig getArgumentTypeAtIndex:2 + i];
        id boxed = _nsxpc_box_raw_gp(rawArgs[i], type);
        [packedArgs addObject:boxed];
    }

    [self _sendSelector:sel packedArgs:packedArgs hasReply:hasReply replyBlock:replyBlock];
}

- (void)forwardInvocation:(NSInvocation *)invocation
{
    SEL sel = [invocation selector];
    NSMethodSignature *sig = [invocation methodSignature];
    NSUInteger nargs = [sig numberOfArguments];

    BOOL hasReply = NO;
    id replyBlock = nil;
    NSUInteger payloadEnd = nargs;

    if (nargs > 2) {
        const char *lastType = [sig getArgumentTypeAtIndex:nargs - 1];
        id lastObj = nil;
        if (_nsxpc_type_is_obj(lastType)) {
            [invocation getArgument:&lastObj atIndex:nargs - 1];
        }
        if (_nsxpc_type_is_block(lastType) ||
            _nsxpc_protocol_selector_has_reply([[_connection remoteObjectInterface] protocol], sel) ||
            _nsxpc_is_block_object(lastObj)) {
            hasReply = YES;
            payloadEnd = nargs - 1;
            replyBlock = lastObj;
        }
    }

    NSMutableArray *packedArgs = [NSMutableArray arrayWithCapacity:(payloadEnd > 2 ? payloadEnd - 2 : 0)];
    for (NSUInteger i = 2; i < payloadEnd; i++) {
        id boxed = _nsxpc_box_invocation_arg(invocation, i, [sig getArgumentTypeAtIndex:i]);
        [packedArgs addObject:boxed];
    }

    [self _sendSelector:sel packedArgs:packedArgs hasReply:hasReply replyBlock:replyBlock];
}

- (BOOL)conformsToProtocol:(Protocol *)aProtocol
{
    Protocol *proto = [[_connection remoteObjectInterface] protocol];
    if (proto != NULL && aProtocol != NULL) {
        return protocol_conformsToProtocol(proto, aProtocol);
    }
    return NO;
}

@end

/* Register-safe proxy trampolines (bypasses variadic forwarding on arm64). */
static void _nsxpc_proxy_trampoline_gp4(id self, SEL _cmd,
                                        uintptr_t a0, uintptr_t a1,
                                        uintptr_t a2, uintptr_t a3)
{
    uintptr_t args[4] = { a0, a1, a2, a3 };
    [(_NSXPCConnectionProxy *)self _dispatchRawSelector:_cmd args:args argCount:4];
}

static void _nsxpc_proxy_trampoline_gp6(id self, SEL _cmd,
                                        uintptr_t a0, uintptr_t a1,
                                        uintptr_t a2, uintptr_t a3,
                                        uintptr_t a4, uintptr_t a5)
{
    uintptr_t args[6] = { a0, a1, a2, a3, a4, a5 };
    [(_NSXPCConnectionProxy *)self _dispatchRawSelector:_cmd args:args argCount:6];
}

static void _nsxpc_register_protocol_trampolines(Protocol *proto)
{
    if (proto == NULL) return;
    Class proxyCls = [_NSXPCConnectionProxy class];
    for (int reqPass = 0; reqPass < 2; reqPass++) {
        unsigned int count = 0;
        struct objc_method_description *descs =
            protocol_copyMethodDescriptionList(proto, reqPass == 0 ? YES : NO, YES, &count);
        if (descs != NULL) {
            for (unsigned int i = 0; i < count; i++) {
                SEL sel = descs[i].name;
                const char *types = descs[i].types;
                if (sel == NULL || types == NULL) continue;
                NSMethodSignature *sig = [NSMethodSignature signatureWithObjCTypes:types];
                if (sig == nil) continue;
                NSUInteger nargs = [sig numberOfArguments];
                NSUInteger userArgs = (nargs > 2) ? (nargs - 2) : 0;
                if (userArgs > 6) continue;
                BOOL hasFP = NO;
                for (NSUInteger a = 2; a < nargs; a++) {
                    if (_nsxpc_type_is_fp([sig getArgumentTypeAtIndex:a])) {
                        hasFP = YES;
                        break;
                    }
                }
                if (hasFP) continue;
                IMP imp = (userArgs <= 4)
                    ? (IMP)_nsxpc_proxy_trampoline_gp4
                    : (IMP)_nsxpc_proxy_trampoline_gp6;
                class_addMethod(proxyCls, sel, imp, types);
            }
            free(descs);
        }
    }
    unsigned int pcount = 0;
    Protocol **parents = protocol_copyProtocolList(proto, &pcount);
    if (parents != NULL) {
        for (unsigned int i = 0; i < pcount; i++) {
            _nsxpc_register_protocol_trampolines(parents[i]);
        }
        free(parents);
    }
}

/* -------------------------------------------------------------------------- */
/* NSXPCInterface                                                             */
/* -------------------------------------------------------------------------- */

@implementation NSXPCInterface

+ (NSXPCInterface *)interfaceWithProtocol:(Protocol *)protocol
{
    NSXPCInterface *ifc = [[[self alloc] init] autorelease];
    ifc.protocol = protocol;
    return ifc;
}

- (instancetype)init
{
    self = [super init];
    if (self != nil) {
        _classesMap = [[NSMutableDictionary alloc] init];
        _interfacesMap = [[NSMutableDictionary alloc] init];
    }
    return self;
}

- (void)dealloc
{
    [_classesMap release];
    [_interfacesMap release];
    [super dealloc];
}

- (Protocol *)protocol
{
    return _protocol;
}

- (void)setProtocol:(Protocol *)protocol
{
    _protocol = protocol;
    _nsxpc_register_protocol_trampolines(protocol);
}

- (NSString *)_keyForSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply
{
    return [NSString stringWithFormat:@"%s:%lu:%d", sel ? sel_getName(sel) : "", (unsigned long)arg, ofReply ? 1 : 0];
}

- (void)setClasses:(NSSet *)classes forSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply
{
    NSString *key = [self _keyForSelector:sel argumentIndex:arg ofReply:ofReply];
    if (classes != nil) {
        [_classesMap setObject:[[classes copy] autorelease] forKey:key];
    } else {
        [_classesMap removeObjectForKey:key];
    }
}

- (NSSet *)classesForSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply
{
    return [_classesMap objectForKey:[self _keyForSelector:sel argumentIndex:arg ofReply:ofReply]];
}

- (void)setInterface:(NSXPCInterface *)ifc forSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply
{
    NSString *key = [self _keyForSelector:sel argumentIndex:arg ofReply:ofReply];
    if (ifc != nil) {
        [_interfacesMap setObject:ifc forKey:key];
    } else {
        [_interfacesMap removeObjectForKey:key];
    }
}

- (NSXPCInterface *)interfaceForSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply
{
    return [_interfacesMap objectForKey:[self _keyForSelector:sel argumentIndex:arg ofReply:ofReply]];
}

@end

/* -------------------------------------------------------------------------- */
/* NSXPCListenerEndpoint                                                      */
/* -------------------------------------------------------------------------- */

@implementation NSXPCListenerEndpoint

+ (BOOL)supportsSecureCoding
{
    return YES;
}

- (instancetype)_initWithXPCEndpoint:(void *)endpoint
{
    self = [super init];
    if (self != nil) {
        if (endpoint != NULL) {
            _xpcEndpoint = xpc_retain((xpc_object_t)endpoint);
        }
    }
    return self;
}

- (void *)_xpcEndpoint
{
    return _xpcEndpoint;
}

- (void)dealloc
{
    if (_xpcEndpoint != NULL) {
        xpc_release((xpc_object_t)_xpcEndpoint);
        _xpcEndpoint = NULL;
    }
    [_targetObject release];
    [super dealloc];
}

- (void)encodeWithCoder:(NSCoder *)coder
{
    if (tls_xpc_encode_endpoints != NULL && _xpcEndpoint != NULL) {
        size_t idx = xpc_array_get_count(tls_xpc_encode_endpoints);
        xpc_array_append_value(tls_xpc_encode_endpoints, (xpc_object_t)_xpcEndpoint);
        [coder encodeInt64:(int64_t)idx forKey:@"_nsxpc_ep_idx"];
    } else {
        [coder encodeInt64:-1 forKey:@"_nsxpc_ep_idx"];
    }
}

- (instancetype)initWithCoder:(NSCoder *)coder
{
    self = [super init];
    if (self != nil) {
        int64_t idx = [coder decodeInt64ForKey:@"_nsxpc_ep_idx"];
        if (idx >= 0 && tls_xpc_decode_endpoints != NULL &&
            (size_t)idx < xpc_array_get_count(tls_xpc_decode_endpoints)) {
            xpc_object_t ep = xpc_array_get_value(tls_xpc_decode_endpoints, (size_t)idx);
            if (ep != NULL && xpc_get_type(ep) == XPC_TYPE_ENDPOINT) {
                _xpcEndpoint = xpc_retain(ep);
            }
        }
    }
    return self;
}

@end

/* -------------------------------------------------------------------------- */
/* NSXPCConnection                                                            */
/* -------------------------------------------------------------------------- */

@implementation NSXPCConnection

+ (NSXPCConnection *)currentConnection
{
    return tls_current_connection;
}

- (instancetype)initWithServiceName:(NSString *)serviceName
{
    self = [super init];
    if (self != nil) {
        _serviceName = [serviceName copy];
        _options = 0;
        _machPort = MACH_PORT_NULL;
        _queue = dispatch_queue_create("com.eden.nsxpc.connection", DISPATCH_QUEUE_SERIAL);
        if (_serviceName != nil && [_serviceName length] > 0) {
            _xpcConnection = xpc_connection_create([_serviceName UTF8String], (dispatch_queue_t)_queue);
        }
    }
    return self;
}

- (instancetype)initWithMachServiceName:(NSString *)name options:(NSXPCConnectionOptions)options
{
    self = [super init];
    if (self != nil) {
        _serviceName = [name copy];
        _options = options;
        _machPort = MACH_PORT_NULL;
        _queue = dispatch_queue_create("com.eden.nsxpc.mach", DISPATCH_QUEUE_SERIAL);
        if (_serviceName != nil && [_serviceName length] > 0) {
            uint64_t xflags = (options & NSXPCConnectionPrivileged)
                ? XPC_CONNECTION_MACH_SERVICE_PRIVILEGED : 0;
            _xpcConnection = xpc_connection_create_mach_service(
                [_serviceName UTF8String], (dispatch_queue_t)_queue, xflags);
        }
    }
    return self;
}

- (instancetype)initWithListenerEndpoint:(NSXPCListenerEndpoint *)endpoint
{
    self = [super init];
    if (self != nil) {
        _endpoint = [endpoint retain];
        _machPort = MACH_PORT_NULL;
        _queue = dispatch_queue_create("com.eden.nsxpc.endpoint", DISPATCH_QUEUE_SERIAL);
        xpc_endpoint_t ep = (xpc_endpoint_t)[endpoint _xpcEndpoint];
        if (ep != NULL) {
            _xpcConnection = xpc_connection_create_from_endpoint(ep);
            if (_xpcConnection != NULL) {
                xpc_connection_set_target_queue((xpc_connection_t)_xpcConnection, (dispatch_queue_t)_queue);
            }
        }
    }
    return self;
}

- (instancetype)_initWithXPCConnection:(void *)xpcConn
{
    self = [super init];
    if (self != nil) {
        _machPort = MACH_PORT_NULL;
        _isListenerPeer = YES;
        _queue = dispatch_queue_create("com.eden.nsxpc.peer", DISPATCH_QUEUE_SERIAL);
        if (xpcConn != NULL) {
            _xpcConnection = xpc_retain((xpc_object_t)xpcConn);
            xpc_connection_set_target_queue((xpc_connection_t)_xpcConnection, (dispatch_queue_t)_queue);
        }
    }
    return self;
}

- (void)dealloc
{
    if (_xpcConnection != NULL) {
        xpc_release((xpc_object_t)_xpcConnection);
        _xpcConnection = NULL;
    }
    if (_queue != NULL) {
        dispatch_release((dispatch_queue_t)_queue);
        _queue = NULL;
    }
    if (_machPort != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), _machPort);
        _machPort = MACH_PORT_NULL;
    }
    [_serviceName release];
    [_endpoint release];
    [_exportedInterface release];
    [_exportedObject release];
    [_remoteObjectInterface release];
    [_interruptionHandler release];
    [_invalidationHandler release];
    [super dealloc];
}

- (void *)_xpcConnection { return _xpcConnection; }
- (void *)_dispatchQueue { return _queue; }
- (BOOL)_isInvalidated { return _invalidated; }

- (NSString *)serviceName { return _serviceName; }
- (NSXPCListenerEndpoint *)endpoint { return _endpoint; }

- (NSXPCInterface *)exportedInterface { return _exportedInterface; }
- (void)setExportedInterface:(NSXPCInterface *)ifc
{
    if (_exportedInterface != ifc) {
        [_exportedInterface release];
        _exportedInterface = [ifc retain];
    }
}

- (id)exportedObject { return _exportedObject; }
- (void)setExportedObject:(id)obj
{
    if (_exportedObject != obj) {
        [_exportedObject release];
        _exportedObject = [obj retain];
    }
}

- (NSXPCInterface *)remoteObjectInterface { return _remoteObjectInterface; }
- (void)setRemoteObjectInterface:(NSXPCInterface *)ifc
{
    if (_remoteObjectInterface != ifc) {
        [_remoteObjectInterface release];
        _remoteObjectInterface = [ifc retain];
    }
}

- (void (^)(void))interruptionHandler { return _interruptionHandler; }
- (void)setInterruptionHandler:(void (^)(void))handler
{
    if (_interruptionHandler != handler) {
        [_interruptionHandler release];
        _interruptionHandler = [handler copy];
    }
}

- (void (^)(void))invalidationHandler { return _invalidationHandler; }
- (void)setInvalidationHandler:(void (^)(void))handler
{
    if (_invalidationHandler != handler) {
        [_invalidationHandler release];
        _invalidationHandler = [handler copy];
    }
}

- (id)remoteObjectProxy
{
    return [self remoteObjectProxyWithErrorHandler:nil];
}

- (id)remoteObjectProxyWithErrorHandler:(void (^)(NSError *error))handler
{
    return [[[_NSXPCConnectionProxy alloc] initWithConnection:self errorHandler:handler synchronous:NO] autorelease];
}

- (id)synchronousRemoteObjectProxyWithErrorHandler:(void (^)(NSError *error))handler
{
    return [[[_NSXPCConnectionProxy alloc] initWithConnection:self errorHandler:handler synchronous:YES] autorelease];
}

- (void)_handleXPCEvent:(xpc_object_t)event
{
    if (event == NULL) return;
    xpc_type_t type = xpc_get_type(event);

    if (type == XPC_TYPE_ERROR) {
        if (event == XPC_ERROR_CONNECTION_INTERRUPTED) {
            void (^ih)(void) = [_interruptionHandler retain];
            if (ih != nil) {
                ih();
                [ih release];
            }
        } else if (event == XPC_ERROR_CONNECTION_INVALID ||
                   event == XPC_ERROR_TERMINATION_IMMINENT) {
            _invalidated = YES;
            void (^invh)(void) = [_invalidationHandler retain];
            [_invalidationHandler release];
            _invalidationHandler = nil;
            [_interruptionHandler release];
            _interruptionHandler = nil;
            if (invh != nil) {
                invh();
                [invh release];
            }
            if (_xpcConnection != NULL) {
                xpc_connection_set_event_handler((xpc_connection_t)_xpcConnection, ^(xpc_object_t e) {
                    (void)e;
                });
            }
        }
        return;
    }

    if (type != XPC_TYPE_DICTIONARY) return;

    const char *selName = xpc_dictionary_get_string(event, "_nsxpc_sel");
    if (selName == NULL || _exportedObject == nil) return;

    BOOL hasReply = xpc_dictionary_get_bool(event, "_nsxpc_reply") ? YES : NO;
    const char *replySigStr = xpc_dictionary_get_string(event, "_nsxpc_reply_sig");

    SEL sel = sel_registerName(selName);
    NSMethodSignature *sig = [_exportedObject methodSignatureForSelector:sel];
    if (sig == nil && _exportedInterface != nil && [_exportedInterface protocol] != NULL) {
        struct objc_method_description desc = protocol_getMethodDescription([_exportedInterface protocol], sel, YES, YES);
        if (desc.types == NULL) {
            desc = protocol_getMethodDescription([_exportedInterface protocol], sel, NO, YES);
        }
        if (desc.types != NULL) {
            sig = [NSMethodSignature signatureWithObjCTypes:desc.types];
        }
    }
    if (sig == nil) {
        if (hasReply) {
            xpc_object_t reply = xpc_dictionary_create_reply(event);
            if (reply != NULL) {
                xpc_dictionary_set_bool(reply, "_nsxpc_err", true);
                xpc_dictionary_set_string(reply, "_nsxpc_err_msg", "Unrecognized selector on exportedObject");
                xpc_connection_send_message((xpc_connection_t)_xpcConnection, reply);
                xpc_release(reply);
            }
        }
        return;
    }

    size_t alen = 0;
    const void *abytes = xpc_dictionary_get_data(event, "_nsxpc_args", &alen);
    xpc_object_t aeps = xpc_dictionary_get_value(event, "_nsxpc_eps");
    if (aeps != NULL && xpc_get_type(aeps) != XPC_TYPE_ARRAY) aeps = NULL;
    id decoded = _nsxpc_unarchive_with_endpoints(abytes, alen, aeps);
    NSArray *argArr = [decoded isKindOfClass:[NSArray class]] ? (NSArray *)decoded : [NSArray array];

    NSUInteger nargs = [sig numberOfArguments];
    NSUInteger userArgs = (nargs > 2) ? (nargs - 2) : 0;
    NSUInteger payloadEnd = (hasReply && nargs > 2) ? (nargs - 1) : nargs;

    id synthReply = nil;
    if (hasReply && nargs > 2) {
        synthReply = _nsxpc_make_server_reply_block((xpc_connection_t)_xpcConnection, event, replySigStr);
    }

    BOOL canDirectCall = (userArgs <= 4);
    for (NSUInteger i = 2; canDirectCall && i < nargs; i++) {
        if (_nsxpc_type_is_fp([sig getArgumentTypeAtIndex:i])) {
            canDirectCall = NO;
        }
    }

    IMP directImp = canDirectCall ? [_exportedObject methodForSelector:sel] : NULL;

    NSXPCConnection *prevConn = tls_current_connection;
    tls_current_connection = self;
    @try {
        if (directImp != NULL) {
            uintptr_t gp[4] = {0, 0, 0, 0};
            for (NSUInteger i = 2; i < payloadEnd; i++) {
                id item = ((i - 2) < [argArr count]) ? [argArr objectAtIndex:(i - 2)] : nil;
                gp[i - 2] = _nsxpc_unbox_gp(item, [sig getArgumentTypeAtIndex:i]);
            }
            if (hasReply && userArgs > 0) {
                gp[userArgs - 1] = (uintptr_t)synthReply;
            }
            switch (userArgs) {
                case 0: ((void (*)(id, SEL))directImp)(_exportedObject, sel); break;
                case 1: ((void (*)(id, SEL, uintptr_t))directImp)(_exportedObject, sel, gp[0]); break;
                case 2: ((void (*)(id, SEL, uintptr_t, uintptr_t))directImp)(_exportedObject, sel, gp[0], gp[1]); break;
                case 3: ((void (*)(id, SEL, uintptr_t, uintptr_t, uintptr_t))directImp)(_exportedObject, sel, gp[0], gp[1], gp[2]); break;
                default: ((void (*)(id, SEL, uintptr_t, uintptr_t, uintptr_t, uintptr_t))directImp)(_exportedObject, sel, gp[0], gp[1], gp[2], gp[3]); break;
            }
        } else {
            NSInvocation *inv = [NSInvocation invocationWithMethodSignature:sig];
            [inv setTarget:_exportedObject];
            [inv setSelector:sel];
            for (NSUInteger i = 2; i < payloadEnd; i++) {
                id item = ((i - 2) < [argArr count]) ? [argArr objectAtIndex:(i - 2)] : nil;
                _nsxpc_unbox_invocation_arg(inv, i, [sig getArgumentTypeAtIndex:i], item);
            }
            if (hasReply && nargs > 2) {
                [inv setArgument:&synthReply atIndex:nargs - 1];
            }
            [inv invoke];
        }
    } @catch (NSException *ex) {
        if (hasReply) {
            xpc_object_t reply = xpc_dictionary_create_reply(event);
            if (reply != NULL) {
                xpc_dictionary_set_bool(reply, "_nsxpc_err", true);
                const char *reason = [[ex reason] UTF8String];
                xpc_dictionary_set_string(reply, "_nsxpc_err_msg", reason ? reason : "Exception in exportedObject");
                xpc_connection_send_message((xpc_connection_t)_xpcConnection, reply);
                xpc_release(reply);
            }
        }
    }
    tls_current_connection = prevConn;
}

- (void)resume
{
    if (_invalidated) return;
    _suspended = NO;
    if (!_resumed) {
        _resumed = YES;
        if (_xpcConnection != NULL) {
            xpc_connection_set_event_handler((xpc_connection_t)_xpcConnection, ^(xpc_object_t event) {
                [self _handleXPCEvent:event];
            });
            xpc_connection_resume((xpc_connection_t)_xpcConnection);
        }
    } else if (_xpcConnection != NULL) {
        xpc_connection_resume((xpc_connection_t)_xpcConnection);
    }
}

- (void)activate
{
    [self resume];
}

- (void)suspend
{
    if (_invalidated) return;
    _suspended = YES;
    if (_xpcConnection != NULL) {
        xpc_connection_suspend((xpc_connection_t)_xpcConnection);
    }
}

- (void)invalidate
{
    if (_invalidated) return;
    _invalidated = YES;
    if (_xpcConnection != NULL) {
        xpc_connection_cancel((xpc_connection_t)_xpcConnection);
    }
    void (^handler)(void) = [_invalidationHandler retain];
    [_invalidationHandler release];
    _invalidationHandler = nil;
    [_interruptionHandler release];
    _interruptionHandler = nil;
    if (handler != nil) {
        handler();
        [handler release];
    }
}

- (au_asid_t)auditSessionIdentifier
{
    if (_xpcConnection != NULL) {
        return xpc_connection_get_asid((xpc_connection_t)_xpcConnection);
    }
    return 0;
}

- (pid_t)processIdentifier
{
    if (_xpcConnection != NULL) {
        return xpc_connection_get_pid((xpc_connection_t)_xpcConnection);
    }
    return 0;
}

- (uid_t)effectiveUserIdentifier
{
    if (_xpcConnection != NULL) {
        return xpc_connection_get_euid((xpc_connection_t)_xpcConnection);
    }
    return geteuid();
}

- (gid_t)effectiveGroupIdentifier
{
    if (_xpcConnection != NULL) {
        return xpc_connection_get_egid((xpc_connection_t)_xpcConnection);
    }
    return getegid();
}

@end
