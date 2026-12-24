/* SPDX-License-Identifier: MPL-2.0 */
/*
 * UIFoundation.m -- Clean-room Apple-compatible UIFoundation PrivateFramework.
 *
 * Implements:
 *   - UINibDecoder / UINibDecodedObject backed by nibarchive.c
 *   - NSParagraphStyle / NSMutableParagraphStyle
 *   - NSTextStorage (NSMutableAttributedString subclass)
 *   - NSTextContainer & NSLayoutManager core TextKit layout engine
 */

#import "UIFoundation.h"
#import <objc/message.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Cocoa awakeAfterUsingCoder: consumes self ([self release]) and returns +1.
 * Calling it via performSelector: under ARC causes a double-release of self. */
static id uif_awake_after_using_coder(id obj, NSCoder *coder) {
    if (!obj) return nil;
    SEL sel = @selector(awakeAfterUsingCoder:);
    if (![obj respondsToSelector:sel]) return obj;
    typedef void *(*AwakeFn)(void *, SEL, id);
    AwakeFn fn = (AwakeFn)objc_msgSend;
    void *consumed = (__bridge_retained void *)obj;
    void *res = fn(consumed, sel, coder);
    return res ? (__bridge_transfer id)res : nil;
}

#ifndef UIF_MIN
#define UIF_MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef UIF_MAX
#define UIF_MAX(a, b) ((a) > (b) ? (a) : (b))
#endif

const double UIFoundationVersionNumber = 908.0;
const unsigned char UIFoundationVersionString[] = "@(#)PROGRAM:UIFoundation  PROJECT:UIFoundation-908\n";

NSString *const NSTextStorageWillProcessEditingNotification = @"NSTextStorageWillProcessEditingNotification";
NSString *const NSTextStorageDidProcessEditingNotification  = @"NSTextStorageDidProcessEditingNotification";
NSString *const UIFoundationParagraphStyleAttributeName     = @"NSParagraphStyle";

/* ========================================================================= */
/* UINibDecodedObject                                                        */
/* ========================================================================= */

@implementation UINibDecodedObject {
    NSString *_nibClassName;
    NSArray *_nibFallbackClassNames;
    uint32_t _nibObjectIndex;
    NSDictionary *_attributes;
    NSArray *_inlinedValues;
}

@synthesize nibClassName = _nibClassName;
@synthesize nibFallbackClassNames = _nibFallbackClassNames;
@synthesize nibObjectIndex = _nibObjectIndex;
@synthesize attributes = _attributes;
@synthesize inlinedValues = _inlinedValues;

- (instancetype)_initWithClassName:(NSString *)className
                         fallbacks:(NSArray *)fallbacks
                       objectIndex:(uint32_t)objectIndex
                        attributes:(NSDictionary *)attributes
                     inlinedValues:(NSArray *)inlinedValues {
    self = [super init];
    if (!self) return nil;
    _nibClassName = [className copy] ?: @"NSObject";
    _nibFallbackClassNames = [fallbacks copy] ?: @[];
    _nibObjectIndex = objectIndex;
    _attributes = [attributes copy] ?: @{};
    _inlinedValues = [inlinedValues copy] ?: @[];
    return self;
}

- (nullable id)objectForKey:(NSString *)key {
    if (!key) return nil;
    return [_attributes objectForKey:key];
}

- (nullable id)valueForUndefinedKey:(NSString *)key {
    return [self objectForKey:key];
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<UINibDecodedObject:%p class=%@ idx=%u attrs=%lu>",
            self, _nibClassName, _nibObjectIndex, (unsigned long)[_attributes count]];
}

@end

/* ========================================================================= */
/* UINibDecoder                                                              */
/* ========================================================================= */

@implementation UINibDecoder {
    NSData *_backingData;
    nib_archive_t *_archive;
    NSMutableArray *_objectIndexStack;
    NSMutableDictionary *_decodedObjects; /* @(obj_index) -> id */
    NSMutableSet *_inProgressIndices;     /* cycle guard */
    NSMutableDictionary *_classMap;       /* codedName -> Class */
    __unsafe_unretained id _delegate;
    BOOL _finished;
}

@synthesize delegate = _delegate;

+ (BOOL)isNibArchiveData:(NSData *)data {
    if (!data || [data length] < 10) return NO;
    return memcmp([data bytes], "NIBArchive", 10) == 0;
}

+ (nullable id)unarchiveObjectWithFile:(NSString *)path {
    UINibDecoder *dec = [[UINibDecoder alloc] initWithContentsOfFile:path];
    if (!dec) return nil;
    id root = [dec decodeRootObject];
    [dec finishDecoding];
    return root;
}

+ (nullable id)unarchiveObjectWithData:(NSData *)data {
    UINibDecoder *dec = [[UINibDecoder alloc] initForReadingWithData:data];
    if (!dec) return nil;
    id root = [dec decodeRootObject];
    [dec finishDecoding];
    return root;
}

- (nullable instancetype)_initWithArchive:(nib_archive_t *)arch backingData:(nullable NSData *)data {
    self = [super init];
    if (!self) {
        nib_archive_close(arch);
        return nil;
    }
    if (nib_archive_validate(arch) != NIB_OK) {
        nib_archive_close(arch);
        return nil;
    }
    _backingData = data;
    _archive = arch;
    _objectIndexStack = [[NSMutableArray alloc] init];
    _decodedObjects = [[NSMutableDictionary alloc] init];
    _inProgressIndices = [[NSMutableSet alloc] init];
    _classMap = [[NSMutableDictionary alloc] init];
    _finished = NO;
    return self;
}

- (nullable instancetype)initForReadingWithData:(NSData *)data {
    if (!data || [data length] == 0) return nil;
    NSData *copy = [data copy];
    nib_archive_t *arch = NULL;
    if (nib_archive_open_memory((const uint8_t *)[copy bytes], [copy length], &arch) != NIB_OK) {
        return nil;
    }
    return [self _initWithArchive:arch backingData:copy];
}

- (nullable instancetype)initWithContentsOfFile:(NSString *)path {
    if (!path || [path length] == 0) return nil;
    nib_archive_t *arch = NULL;
    if (nib_archive_open_file([path UTF8String], &arch) != NIB_OK) {
        return nil;
    }
    return [self _initWithArchive:arch backingData:nil];
}

- (void)dealloc {
    if (_archive) {
        nib_archive_close(_archive);
        _archive = NULL;
    }
}

- (BOOL)allowsKeyedCoding { return YES; }

- (uint32_t)formatVersion { return _archive ? nib_archive_format_version(_archive) : 0; }
- (uint32_t)coderVersion  { return _archive ? nib_archive_coder_version(_archive) : 0; }
- (uint32_t)objectCount   { return _archive ? nib_archive_object_count(_archive) : 0; }
- (uint32_t)classCount    { return _archive ? nib_archive_class_count(_archive) : 0; }
- (uint32_t)keyCount      { return _archive ? nib_archive_key_count(_archive) : 0; }
- (uint32_t)valueCount    { return _archive ? nib_archive_value_count(_archive) : 0; }
- (BOOL)hasLNETrailer     { return _archive ? (nib_archive_has_lne_trailer(_archive) ? YES : NO) : NO; }

- (void)finishDecoding {
    _finished = YES;
    [_objectIndexStack removeAllObjects];
}

- (void)setClass:(nullable Class)cls forClassName:(NSString *)codedName {
    if (!codedName) return;
    if (cls) {
        [_classMap setObject:cls forKey:codedName];
    } else {
        [_classMap removeObjectForKey:codedName];
    }
}

- (nullable Class)classForClassName:(NSString *)codedName {
    if (!codedName) return Nil;
    return [_classMap objectForKey:codedName];
}

- (nullable NSString *)classNameForObjectAtIndex:(uint32_t)objectIndex {
    if (!_archive) return nil;
    const nib_object_t *obj = nib_archive_object_at(_archive, objectIndex);
    if (!obj) return nil;
    const nib_class_t *cls = nib_archive_class_at(_archive, obj->class_index);
    if (!cls || !cls->name) return nil;
    return [[NSString alloc] initWithBytes:cls->name length:cls->name_len encoding:NSUTF8StringEncoding];
}

- (uint32_t)_currentObjectIndex {
    if ([_objectIndexStack count] == 0) return 0;
    return [[_objectIndexStack lastObject] unsignedIntValue];
}

- (const nib_value_t *)_valueForKey:(NSString *)key {
    if (!_archive || _finished || !key) return NULL;
    const char *ckey = [key UTF8String];
    if (!ckey) return NULL;
    return nib_archive_object_get(_archive, [self _currentObjectIndex], ckey);
}

- (nullable id)_decodeRawValue:(const nib_value_t *)val {
    if (!val) return nil;
    switch (val->type) {
        case NIB_VAL_INT8:
        case NIB_VAL_INT16:
        case NIB_VAL_INT32:
        case NIB_VAL_INT64:
            return [NSNumber numberWithLongLong:val->v.i64];
        case NIB_VAL_FALSE:
            return [NSNumber numberWithBool:NO];
        case NIB_VAL_TRUE:
            return [NSNumber numberWithBool:YES];
        case NIB_VAL_FLOAT:
            return [NSNumber numberWithFloat:val->v.f32];
        case NIB_VAL_DOUBLE:
            return [NSNumber numberWithDouble:val->v.f64];
        case NIB_VAL_BYTES:
            return [NSData dataWithBytes:val->v.bytes.ptr length:val->v.bytes.len];
        case NIB_VAL_NIL:
            return nil;
        case NIB_VAL_OBJECT_REF:
            return [self decodeObjectAtIndex:val->v.obj_ref];
    }
    return nil;
}

- (nullable id)decodeRootObject {
    if (!_archive || _finished || nib_archive_object_count(_archive) == 0) return nil;
    return [self decodeObjectAtIndex:0];
}

- (nullable Class)_resolveRuntimeClass:(const nib_class_t *)cls {
    if (!cls || !cls->name) return Nil;
    NSString *name = [[NSString alloc] initWithBytes:cls->name
                                              length:cls->name_len
                                            encoding:NSUTF8StringEncoding];
    if (name) {
        Class mapped = [_classMap objectForKey:name];
        if (mapped) return mapped;
        Class runtimeCls = NSClassFromString(name);
        if (runtimeCls) return runtimeCls;
    }
    for (uint32_t i = 0; i < cls->fallback_count; i++) {
        const nib_class_t *fb = nib_archive_class_at(_archive, cls->fallbacks[i]);
        if (!fb || !fb->name) continue;
        NSString *fbName = [[NSString alloc] initWithBytes:fb->name
                                                    length:fb->name_len
                                                  encoding:NSUTF8StringEncoding];
        if (!fbName) continue;
        Class mapped = [_classMap objectForKey:fbName];
        if (mapped) return mapped;
        Class runtimeCls = NSClassFromString(fbName);
        if (runtimeCls) return runtimeCls;
    }
    return Nil;
}

- (void)replaceObject:(id)object withObject:(id)newObject {
    if (!object || object == newObject) return;
    if (_delegate && [_delegate respondsToSelector:@selector(unarchiver:willReplaceObject:withObject:)]) {
        void (*fn)(id, SEL, id, id, id) =
            (void (*)(id, SEL, id, id, id))[_delegate methodForSelector:@selector(unarchiver:willReplaceObject:withObject:)];
        if (fn) fn(_delegate, @selector(unarchiver:willReplaceObject:withObject:), self, object, newObject);
    }
    NSArray *allKeys = [_decodedObjects allKeys];
    for (id k in allKeys) {
        if ([_decodedObjects objectForKey:k] == object) {
            [_decodedObjects setObject:(newObject ?: [NSNull null]) forKey:k];
        }
    }
}

- (nullable id)decodeObjectAtIndex:(uint32_t)objectIndex {
    if (!_archive || _finished) return nil;
    const nib_object_t *obj = nib_archive_object_at(_archive, objectIndex);
    if (!obj) return nil;

    NSNumber *key = @(objectIndex);
    id cached = [_decodedObjects objectForKey:key];
    if (cached) return (cached == [NSNull null]) ? nil : cached;
    if ([_inProgressIndices containsObject:key]) return nil;

    const nib_class_t *cls = nib_archive_class_at(_archive, obj->class_index);
    if (!cls || !cls->name) return nil;

    NSString *className = [[NSString alloc] initWithBytes:cls->name
                                                   length:cls->name_len
                                                 encoding:NSUTF8StringEncoding];
    [_inProgressIndices addObject:key];
    [_objectIndexStack addObject:key];

    id result = nil;

    /* Built-in Foundation NIBArchive representations */
    if ([className isEqualToString:@"NSString"] ||
        [className isEqualToString:@"NSMutableString"]) {
        const nib_value_t *bv = nib_archive_object_get(_archive, objectIndex, "NS.bytes");
        NSString *str = @"";
        if (bv && bv->type == NIB_VAL_BYTES) {
            str = [[NSString alloc] initWithBytes:bv->v.bytes.ptr
                                           length:bv->v.bytes.len
                                         encoding:NSUTF8StringEncoding] ?: @"";
        } else {
            const nib_value_t *sv = nib_archive_object_get(_archive, objectIndex, "NS.string");
            if (sv && sv->type == NIB_VAL_BYTES) {
                str = [[NSString alloc] initWithBytes:sv->v.bytes.ptr
                                               length:sv->v.bytes.len
                                             encoding:NSUTF8StringEncoding] ?: @"";
            } else if (sv && sv->type == NIB_VAL_OBJECT_REF) {
                id inner = [self decodeObjectAtIndex:sv->v.obj_ref];
                if ([inner isKindOfClass:[NSString class]]) str = inner;
            }
        }
        result = [className isEqualToString:@"NSMutableString"]
            ? [NSMutableString stringWithString:str] : str;
    } else if ([className isEqualToString:@"NSLocalizableString"]) {
        id dev = [self decodeObjectForKey:@"NSDev"];
        id str = [self decodeObjectForKey:@"NSStr"];
        if ([str isKindOfClass:[NSString class]]) result = str;
        else if ([dev isKindOfClass:[NSString class]]) result = dev;
        else result = @"";
    } else if ([className isEqualToString:@"NSData"] ||
               [className isEqualToString:@"NSMutableData"]) {
        const nib_value_t *bv = nib_archive_object_get(_archive, objectIndex, "NS.bytes");
        if (!bv) bv = nib_archive_object_get(_archive, objectIndex, "NS.data");
        NSData *d = (bv && bv->type == NIB_VAL_BYTES)
            ? [NSData dataWithBytes:bv->v.bytes.ptr length:bv->v.bytes.len]
            : [NSData data];
        result = [className isEqualToString:@"NSMutableData"]
            ? [NSMutableData dataWithData:d] : d;
    } else if ([className isEqualToString:@"NSArray"] ||
               [className isEqualToString:@"NSMutableArray"] ||
               [className isEqualToString:@"NSSet"] ||
               [className isEqualToString:@"NSMutableSet"]) {
        NSMutableArray *items = [NSMutableArray array];
        for (uint32_t i = 0; i < obj->value_count; i++) {
            const nib_value_t *v = nib_archive_value_at(_archive, obj->first_value + i);
            if (!v) continue;
            BOOL isElem = (v->key_len == 0) ||
                          (v->key && strcmp(v->key, "UINibEncoderEmptyKey") == 0) ||
                          (v->key && strncmp(v->key, "NS.object.", 10) == 0);
            if (isElem) {
                id elem = [self _decodeRawValue:v];
                if (elem) [items addObject:elem];
            }
        }
        if ([className isEqualToString:@"NSSet"]) {
            result = [NSSet setWithArray:items];
        } else if ([className isEqualToString:@"NSMutableSet"]) {
            result = [NSMutableSet setWithArray:items];
        } else if ([className isEqualToString:@"NSMutableArray"]) {
            result = items;
        } else {
            result = [items copy];
        }
    } else if ([className isEqualToString:@"NSDictionary"] ||
               [className isEqualToString:@"NSMutableDictionary"]) {
        NSMutableDictionary *dict = [NSMutableDictionary dictionary];
        NSMutableArray *inlined = [NSMutableArray array];
        for (uint32_t i = 0; i < obj->value_count; i++) {
            const nib_value_t *v = nib_archive_value_at(_archive, obj->first_value + i);
            if (!v) continue;
            if (v->key_len == 0 || (v->key && strcmp(v->key, "UINibEncoderEmptyKey") == 0)) {
                id elem = [self _decodeRawValue:v];
                [inlined addObject:elem ?: [NSNull null]];
            }
        }
        for (NSUInteger i = 0; i + 1 < [inlined count]; i += 2) {
            id k = [inlined objectAtIndex:i];
            id val = [inlined objectAtIndex:i + 1];
            if (k != [NSNull null] && val != [NSNull null] && [k conformsToProtocol:@protocol(NSCopying)]) {
                [dict setObject:val forKey:k];
            }
        }
        if ([dict count] == 0) {
            for (uint32_t idx = 0; ; idx++) {
                char kbuf[32], vbuf[32];
                snprintf(kbuf, sizeof(kbuf), "NS.key.%u", idx);
                snprintf(vbuf, sizeof(vbuf), "NS.object.%u", idx);
                const nib_value_t *kv = nib_archive_object_get(_archive, objectIndex, kbuf);
                const nib_value_t *vv = nib_archive_object_get(_archive, objectIndex, vbuf);
                if (!kv || !vv) break;
                id dk = [self _decodeRawValue:kv];
                id dv = [self _decodeRawValue:vv];
                if (dk && dv && [dk conformsToProtocol:@protocol(NSCopying)]) {
                    [dict setObject:dv forKey:dk];
                }
            }
        }
        result = [className isEqualToString:@"NSMutableDictionary"] ? dict : [dict copy];
    } else if ([className isEqualToString:@"NSNumber"]) {
        const nib_value_t *v = nib_archive_object_get(_archive, objectIndex, "NS.intval");
        if (!v) v = nib_archive_object_get(_archive, objectIndex, "NS.dblval");
        if (!v) v = nib_archive_object_get(_archive, objectIndex, "NS.fltval");
        if (!v) v = nib_archive_object_get(_archive, objectIndex, "NS.boolval");
        result = v ? [self _decodeRawValue:v] : @(0);
    } else if ([className isEqualToString:@"NSClassSwapper"]) {
        NSString *swapName = [self decodeObjectForKey:@"NSClassName"];
        NSString *origName = [self decodeObjectForKey:@"NSOriginalClassName"];
        Class swapCls = swapName ? ([_classMap objectForKey:swapName] ?: NSClassFromString(swapName)) : Nil;
        if (!swapCls && origName) {
            swapCls = [_classMap objectForKey:origName] ?: NSClassFromString(origName);
        }
        if (swapCls && [swapCls instancesRespondToSelector:@selector(initWithCoder:)]) {
            id inst = [[swapCls alloc] initWithCoder:self];
            inst = uif_awake_after_using_coder(inst, self);
            result = inst;
        } else if (swapCls) {
            result = [[swapCls alloc] init];
        }
    } else {
        /* Try mapped / runtime NSCoding class first (skip bare NSObject which loses nib attributes) */
        Class runtimeCls = [self _resolveRuntimeClass:cls];
        if (runtimeCls && runtimeCls != [NSObject class] &&
            [runtimeCls instancesRespondToSelector:@selector(initWithCoder:)]) {
            id inst = [[runtimeCls alloc] initWithCoder:self];
            inst = uif_awake_after_using_coder(inst, self);
            result = inst;
        }
        if (!result) {
            NSMutableDictionary *attrs = [NSMutableDictionary dictionary];
            NSMutableArray *inlined = [NSMutableArray array];
            for (uint32_t i = 0; i < obj->value_count; i++) {
                const nib_value_t *v = nib_archive_value_at(_archive, obj->first_value + i);
                if (!v) continue;
                id dv = [self _decodeRawValue:v];
                if (v->key_len == 0 || (v->key && strcmp(v->key, "UINibEncoderEmptyKey") == 0)) {
                    if (dv) [inlined addObject:dv];
                } else if (v->key) {
                    NSString *ks = [[NSString alloc] initWithBytes:v->key
                                                            length:v->key_len
                                                          encoding:NSUTF8StringEncoding];
                    if (ks && dv) [attrs setObject:dv forKey:ks];
                }
            }
            NSMutableArray *fbs = [NSMutableArray arrayWithCapacity:cls->fallback_count];
            for (uint32_t i = 0; i < cls->fallback_count; i++) {
                const nib_class_t *fb = nib_archive_class_at(_archive, cls->fallbacks[i]);
                if (fb && fb->name) {
                    NSString *fn = [[NSString alloc] initWithBytes:fb->name
                                                            length:fb->name_len
                                                          encoding:NSUTF8StringEncoding];
                    if (fn) [fbs addObject:fn];
                }
            }
            result = [[UINibDecodedObject alloc] _initWithClassName:className
                                                          fallbacks:fbs
                                                        objectIndex:objectIndex
                                                         attributes:attrs
                                                      inlinedValues:inlined];
        }
    }

    [_objectIndexStack removeLastObject];
    [_inProgressIndices removeObject:key];

    if (result && _delegate && [_delegate respondsToSelector:@selector(unarchiver:didDecodeObject:)]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        id replaced = [_delegate performSelector:@selector(unarchiver:didDecodeObject:)
                                      withObject:self
                                      withObject:result];
#pragma clang diagnostic pop
        if (replaced != nil) {
            result = replaced;
        }
    }

    [_decodedObjects setObject:(result ?: [NSNull null]) forKey:key];
    return result;
}

/* ---- NSCoder keyed decoding methods ---- */

- (BOOL)containsValueForKey:(NSString *)key {
    return [self _valueForKey:key] != NULL;
}

- (nullable id)decodeObjectForKey:(NSString *)key {
    const nib_value_t *v = [self _valueForKey:key];
    return [self _decodeRawValue:v];
}

- (BOOL)decodeBoolForKey:(NSString *)key {
    const nib_value_t *v = [self _valueForKey:key];
    if (!v) return NO;
    switch (v->type) {
        case NIB_VAL_TRUE:  return YES;
        case NIB_VAL_FALSE: return NO;
        case NIB_VAL_INT8:
        case NIB_VAL_INT16:
        case NIB_VAL_INT32:
        case NIB_VAL_INT64: return v->v.i64 != 0;
        case NIB_VAL_FLOAT: return v->v.f32 != 0.0f;
        case NIB_VAL_DOUBLE: return v->v.f64 != 0.0;
        default: return NO;
    }
}

- (int)decodeIntForKey:(NSString *)key {
    return (int)[self decodeInt64ForKey:key];
}

- (int32_t)decodeInt32ForKey:(NSString *)key {
    return (int32_t)[self decodeInt64ForKey:key];
}

- (int64_t)decodeInt64ForKey:(NSString *)key {
    const nib_value_t *v = [self _valueForKey:key];
    if (!v) return 0;
    switch (v->type) {
        case NIB_VAL_INT8:
        case NIB_VAL_INT16:
        case NIB_VAL_INT32:
        case NIB_VAL_INT64: return v->v.i64;
        case NIB_VAL_TRUE:  return 1;
        case NIB_VAL_FALSE: return 0;
        case NIB_VAL_FLOAT: return (int64_t)v->v.f32;
        case NIB_VAL_DOUBLE: return (int64_t)v->v.f64;
        default: return 0;
    }
}

- (NSInteger)decodeIntegerForKey:(NSString *)key {
    return (NSInteger)[self decodeInt64ForKey:key];
}

- (float)decodeFloatForKey:(NSString *)key {
    const nib_value_t *v = [self _valueForKey:key];
    if (!v) return 0.0f;
    switch (v->type) {
        case NIB_VAL_FLOAT:  return v->v.f32;
        case NIB_VAL_DOUBLE: return (float)v->v.f64;
        case NIB_VAL_INT8:
        case NIB_VAL_INT16:
        case NIB_VAL_INT32:
        case NIB_VAL_INT64:  return (float)v->v.i64;
        default: return 0.0f;
    }
}

- (double)decodeDoubleForKey:(NSString *)key {
    const nib_value_t *v = [self _valueForKey:key];
    if (!v) return 0.0;
    switch (v->type) {
        case NIB_VAL_DOUBLE: return v->v.f64;
        case NIB_VAL_FLOAT:  return (double)v->v.f32;
        case NIB_VAL_INT8:
        case NIB_VAL_INT16:
        case NIB_VAL_INT32:
        case NIB_VAL_INT64:  return (double)v->v.i64;
        default: return 0.0;
    }
}

- (const uint8_t *)decodeBytesForKey:(NSString *)key returnedLength:(NSUInteger *)lengthp {
    const nib_value_t *v = [self _valueForKey:key];
    if (!v || v->type != NIB_VAL_BYTES) {
        if (lengthp) *lengthp = 0;
        return NULL;
    }
    if (lengthp) *lengthp = v->v.bytes.len;
    return v->v.bytes.ptr;
}

- (NSRect)decodeRectForKey:(NSString *)key {
    id obj = [self decodeObjectForKey:key];
    if ([obj isKindOfClass:[NSString class]]) {
        return NSRectFromString((NSString *)obj);
    }
    if ([obj isKindOfClass:[NSData class]]) {
        NSString *s = [[NSString alloc] initWithData:(NSData *)obj encoding:NSUTF8StringEncoding];
        if (s) return NSRectFromString(s);
    }
    return NSZeroRect;
}

- (NSSize)decodeSizeForKey:(NSString *)key {
    id obj = [self decodeObjectForKey:key];
    if ([obj isKindOfClass:[NSString class]]) {
        return NSSizeFromString((NSString *)obj);
    }
    if ([obj isKindOfClass:[NSData class]]) {
        NSString *s = [[NSString alloc] initWithData:(NSData *)obj encoding:NSUTF8StringEncoding];
        if (s) return NSSizeFromString(s);
    }
    return NSZeroSize;
}

- (NSPoint)decodePointForKey:(NSString *)key {
    id obj = [self decodeObjectForKey:key];
    if ([obj isKindOfClass:[NSString class]]) {
        return NSPointFromString((NSString *)obj);
    }
    if ([obj isKindOfClass:[NSData class]]) {
        NSString *s = [[NSString alloc] initWithData:(NSData *)obj encoding:NSUTF8StringEncoding];
        if (s) return NSPointFromString(s);
    }
    return NSZeroPoint;
}

@end

/* ========================================================================= */
/* NSParagraphStyle / NSMutableParagraphStyle                                */
/* ========================================================================= */

@implementation NSParagraphStyle {
@protected
    CGFloat _lineSpacing;
    CGFloat _paragraphSpacing;
    NSTextAlignment _alignment;
    CGFloat _headIndent;
    CGFloat _tailIndent;
    CGFloat _firstLineHeadIndent;
    CGFloat _minimumLineHeight;
    CGFloat _maximumLineHeight;
    NSLineBreakMode _lineBreakMode;
    NSWritingDirection _baseWritingDirection;
    CGFloat _lineHeightMultiple;
    CGFloat _paragraphSpacingBefore;
    float _hyphenationFactor;
    CGFloat _defaultTabInterval;
    NSArray *_tabStops;
}

@synthesize lineSpacing = _lineSpacing;
@synthesize paragraphSpacing = _paragraphSpacing;
@synthesize alignment = _alignment;
@synthesize headIndent = _headIndent;
@synthesize tailIndent = _tailIndent;
@synthesize firstLineHeadIndent = _firstLineHeadIndent;
@synthesize minimumLineHeight = _minimumLineHeight;
@synthesize maximumLineHeight = _maximumLineHeight;
@synthesize lineBreakMode = _lineBreakMode;
@synthesize baseWritingDirection = _baseWritingDirection;
@synthesize lineHeightMultiple = _lineHeightMultiple;
@synthesize paragraphSpacingBefore = _paragraphSpacingBefore;
@synthesize hyphenationFactor = _hyphenationFactor;
@synthesize defaultTabInterval = _defaultTabInterval;
@synthesize tabStops = _tabStops;

+ (NSParagraphStyle *)defaultParagraphStyle {
    static NSParagraphStyle *sDefault = nil;
    if (!sDefault) {
        sDefault = [[NSParagraphStyle alloc] init];
    }
    return sDefault;
}

+ (NSWritingDirection)defaultWritingDirectionForLanguage:(nullable NSString *)languageName {
    if (languageName && ([languageName hasPrefix:@"ar"] || [languageName hasPrefix:@"he"] ||
                         [languageName hasPrefix:@"fa"] || [languageName hasPrefix:@"ur"])) {
        return NSWritingDirectionRightToLeft;
    }
    return NSWritingDirectionLeftToRight;
}

- (instancetype)init {
    self = [super init];
    if (!self) return nil;
    _lineSpacing = 0.0;
    _paragraphSpacing = 0.0;
    _alignment = NSTextAlignmentNatural;
    _headIndent = 0.0;
    _tailIndent = 0.0;
    _firstLineHeadIndent = 0.0;
    _minimumLineHeight = 0.0;
    _maximumLineHeight = 0.0;
    _lineBreakMode = NSLineBreakByWordWrapping;
    _baseWritingDirection = NSWritingDirectionNatural;
    _lineHeightMultiple = 0.0;
    _paragraphSpacingBefore = 0.0;
    _hyphenationFactor = 0.0f;
    _defaultTabInterval = 0.0;
    _tabStops = @[];
    return self;
}

- (void)_copyFieldsFrom:(NSParagraphStyle *)other {
    if (!other) return;
    _lineSpacing = other->_lineSpacing;
    _paragraphSpacing = other->_paragraphSpacing;
    _alignment = other->_alignment;
    _headIndent = other->_headIndent;
    _tailIndent = other->_tailIndent;
    _firstLineHeadIndent = other->_firstLineHeadIndent;
    _minimumLineHeight = other->_minimumLineHeight;
    _maximumLineHeight = other->_maximumLineHeight;
    _lineBreakMode = other->_lineBreakMode;
    _baseWritingDirection = other->_baseWritingDirection;
    _lineHeightMultiple = other->_lineHeightMultiple;
    _paragraphSpacingBefore = other->_paragraphSpacingBefore;
    _hyphenationFactor = other->_hyphenationFactor;
    _defaultTabInterval = other->_defaultTabInterval;
    _tabStops = [other->_tabStops copy] ?: @[];
}

- (id)copyWithZone:(nullable NSZone *)zone {
    if ([self isMemberOfClass:[NSParagraphStyle class]]) {
        return self;
    }
    NSParagraphStyle *copy = [[NSParagraphStyle allocWithZone:zone] init];
    [copy _copyFieldsFrom:self];
    return copy;
}

- (id)mutableCopyWithZone:(nullable NSZone *)zone {
    NSMutableParagraphStyle *copy = [[NSMutableParagraphStyle allocWithZone:zone] init];
    [copy _copyFieldsFrom:self];
    return copy;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[NSParagraphStyle class]]) return NO;
    NSParagraphStyle *o = (NSParagraphStyle *)object;
    return _alignment == o->_alignment &&
           _lineBreakMode == o->_lineBreakMode &&
           _baseWritingDirection == o->_baseWritingDirection &&
           fabs((double)_lineSpacing - (double)o->_lineSpacing) < 1e-6 &&
           fabs((double)_paragraphSpacing - (double)o->_paragraphSpacing) < 1e-6 &&
           fabs((double)_headIndent - (double)o->_headIndent) < 1e-6 &&
           fabs((double)_tailIndent - (double)o->_tailIndent) < 1e-6 &&
           fabs((double)_firstLineHeadIndent - (double)o->_firstLineHeadIndent) < 1e-6 &&
           fabs((double)_minimumLineHeight - (double)o->_minimumLineHeight) < 1e-6 &&
           fabs((double)_maximumLineHeight - (double)o->_maximumLineHeight) < 1e-6 &&
           fabs((double)_lineHeightMultiple - (double)o->_lineHeightMultiple) < 1e-6 &&
           fabs((double)_paragraphSpacingBefore - (double)o->_paragraphSpacingBefore) < 1e-6 &&
           fabs((double)_defaultTabInterval - (double)o->_defaultTabInterval) < 1e-6 &&
           [_tabStops isEqualToArray:o->_tabStops];
}

- (NSUInteger)hash {
    return (NSUInteger)_alignment ^ ((NSUInteger)_lineBreakMode << 4) ^
           ((NSUInteger)(_lineSpacing * 100.0) << 8);
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeDouble:(double)_lineSpacing forKey:@"NSLineSpacing"];
    [coder encodeDouble:(double)_paragraphSpacing forKey:@"NSParagraphSpacing"];
    [coder encodeInteger:(NSInteger)_alignment forKey:@"NSAlignment"];
    [coder encodeDouble:(double)_headIndent forKey:@"NSHeadIndent"];
    [coder encodeDouble:(double)_tailIndent forKey:@"NSTailIndent"];
    [coder encodeDouble:(double)_firstLineHeadIndent forKey:@"NSFirstLineHeadIndent"];
    [coder encodeDouble:(double)_minimumLineHeight forKey:@"NSMinLineHeight"];
    [coder encodeDouble:(double)_maximumLineHeight forKey:@"NSMaxLineHeight"];
    [coder encodeInteger:(NSInteger)_lineBreakMode forKey:@"NSLineBreakMode"];
    [coder encodeInteger:(NSInteger)_baseWritingDirection forKey:@"NSBaseWritingDirection"];
    [coder encodeDouble:(double)_lineHeightMultiple forKey:@"NSLineHeightMultiple"];
    [coder encodeDouble:(double)_paragraphSpacingBefore forKey:@"NSParagraphSpacingBefore"];
    [coder encodeFloat:_hyphenationFactor forKey:@"NSHyphenationFactor"];
    [coder encodeDouble:(double)_defaultTabInterval forKey:@"NSDefaultTabInterval"];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (!self) return nil;
    if ([coder containsValueForKey:@"NSLineSpacing"])
        _lineSpacing = (CGFloat)[coder decodeDoubleForKey:@"NSLineSpacing"];
    if ([coder containsValueForKey:@"NSParagraphSpacing"])
        _paragraphSpacing = (CGFloat)[coder decodeDoubleForKey:@"NSParagraphSpacing"];
    if ([coder containsValueForKey:@"NSAlignment"])
        _alignment = (NSTextAlignment)[coder decodeIntegerForKey:@"NSAlignment"];
    if ([coder containsValueForKey:@"NSHeadIndent"])
        _headIndent = (CGFloat)[coder decodeDoubleForKey:@"NSHeadIndent"];
    if ([coder containsValueForKey:@"NSTailIndent"])
        _tailIndent = (CGFloat)[coder decodeDoubleForKey:@"NSTailIndent"];
    if ([coder containsValueForKey:@"NSFirstLineHeadIndent"])
        _firstLineHeadIndent = (CGFloat)[coder decodeDoubleForKey:@"NSFirstLineHeadIndent"];
    if ([coder containsValueForKey:@"NSMinLineHeight"])
        _minimumLineHeight = (CGFloat)[coder decodeDoubleForKey:@"NSMinLineHeight"];
    if ([coder containsValueForKey:@"NSMaxLineHeight"])
        _maximumLineHeight = (CGFloat)[coder decodeDoubleForKey:@"NSMaxLineHeight"];
    if ([coder containsValueForKey:@"NSLineBreakMode"])
        _lineBreakMode = (NSLineBreakMode)[coder decodeIntegerForKey:@"NSLineBreakMode"];
    if ([coder containsValueForKey:@"NSBaseWritingDirection"])
        _baseWritingDirection = (NSWritingDirection)[coder decodeIntegerForKey:@"NSBaseWritingDirection"];
    if ([coder containsValueForKey:@"NSLineHeightMultiple"])
        _lineHeightMultiple = (CGFloat)[coder decodeDoubleForKey:@"NSLineHeightMultiple"];
    if ([coder containsValueForKey:@"NSParagraphSpacingBefore"])
        _paragraphSpacingBefore = (CGFloat)[coder decodeDoubleForKey:@"NSParagraphSpacingBefore"];
    if ([coder containsValueForKey:@"NSHyphenationFactor"])
        _hyphenationFactor = [coder decodeFloatForKey:@"NSHyphenationFactor"];
    if ([coder containsValueForKey:@"NSDefaultTabInterval"])
        _defaultTabInterval = (CGFloat)[coder decodeDoubleForKey:@"NSDefaultTabInterval"];
    return self;
}

@end

@implementation NSMutableParagraphStyle

- (void)setLineSpacing:(CGFloat)v { _lineSpacing = v; }
- (void)setParagraphSpacing:(CGFloat)v { _paragraphSpacing = v; }
- (void)setAlignment:(NSTextAlignment)v { _alignment = v; }
- (void)setHeadIndent:(CGFloat)v { _headIndent = v; }
- (void)setTailIndent:(CGFloat)v { _tailIndent = v; }
- (void)setFirstLineHeadIndent:(CGFloat)v { _firstLineHeadIndent = v; }
- (void)setMinimumLineHeight:(CGFloat)v { _minimumLineHeight = v; }
- (void)setMaximumLineHeight:(CGFloat)v { _maximumLineHeight = v; }
- (void)setLineBreakMode:(NSLineBreakMode)v { _lineBreakMode = v; }
- (void)setBaseWritingDirection:(NSWritingDirection)v { _baseWritingDirection = v; }
- (void)setLineHeightMultiple:(CGFloat)v { _lineHeightMultiple = v; }
- (void)setParagraphSpacingBefore:(CGFloat)v { _paragraphSpacingBefore = v; }
- (void)setHyphenationFactor:(float)v { _hyphenationFactor = v; }
- (void)setDefaultTabInterval:(CGFloat)v { _defaultTabInterval = v; }
- (void)setTabStops:(NSArray *)v { _tabStops = [v copy] ?: @[]; }

- (void)setParagraphStyle:(NSParagraphStyle *)obj {
    [self _copyFieldsFrom:obj];
}

@end

/* ========================================================================= */
/* NSTextStorage                                                             */
/* ========================================================================= */

@implementation NSTextStorage {
    NSMutableAttributedString *_backing;
    NSMutableArray *_layoutManagers;
    NSTextStorageEditActions _editedMask;
    NSRange _editedRange;
    NSInteger _changeInLength;
    NSUInteger _editingCount;
    __weak id<NSTextStorageDelegate> _delegate;
}

@synthesize editedMask = _editedMask;
@synthesize editedRange = _editedRange;
@synthesize changeInLength = _changeInLength;
@synthesize delegate = _delegate;

- (instancetype)init {
    return [self initWithString:@"" attributes:nil];
}

- (instancetype)initWithString:(NSString *)str {
    return [self initWithString:str attributes:nil];
}

- (instancetype)initWithString:(NSString *)str attributes:(nullable NSDictionary *)attrs {
    if (!self) return nil;
    _backing = [[NSMutableAttributedString alloc] initWithString:(str ?: @"") attributes:attrs];
    _layoutManagers = [[NSMutableArray alloc] init];
    _editedRange = NSMakeRange(NSNotFound, 0);
    return self;
}

- (instancetype)initWithAttributedString:(NSAttributedString *)attrStr {
    if (!self) return nil;
    _backing = [[NSMutableAttributedString alloc] initWithAttributedString:(attrStr ?: [[NSAttributedString alloc] init])];
    _layoutManagers = [[NSMutableArray alloc] init];
    _editedRange = NSMakeRange(NSNotFound, 0);
    return self;
}

- (NSArray *)layoutManagers {
    return [_layoutManagers copy];
}

- (void)addLayoutManager:(NSLayoutManager *)aLayoutManager {
    if (!aLayoutManager) return;
    if (![_layoutManagers containsObject:aLayoutManager]) {
        [_layoutManagers addObject:aLayoutManager];
        aLayoutManager.textStorage = self;
        [aLayoutManager textStorage:self
                             edited:NSTextStorageEditedCharacters | NSTextStorageEditedAttributes
                              range:NSMakeRange(0, [self length])
                     changeInLength:(NSInteger)[self length]
                   invalidatedRange:NSMakeRange(0, [self length])];
    }
}

- (void)removeLayoutManager:(NSLayoutManager *)aLayoutManager {
    if (!aLayoutManager) return;
    if ([_layoutManagers containsObject:aLayoutManager]) {
        if (aLayoutManager.textStorage == self) {
            aLayoutManager.textStorage = nil;
        }
        [_layoutManagers removeObject:aLayoutManager];
    }
}

/* Primitive NSAttributedString / NSMutableAttributedString methods */

- (NSString *)string {
    return [_backing string];
}

- (NSDictionary *)attributesAtIndex:(NSUInteger)location effectiveRange:(nullable NSRangePointer)range {
    return [_backing attributesAtIndex:location effectiveRange:range];
}

- (void)replaceCharactersInRange:(NSRange)range withString:(NSString *)str {
    NSString *s = str ?: @"";
    NSInteger delta = (NSInteger)[s length] - (NSInteger)range.length;
    [_backing replaceCharactersInRange:range withString:s];
    [self edited:NSTextStorageEditedCharacters range:range changeInLength:delta];
}

- (void)setAttributes:(nullable NSDictionary *)attrs range:(NSRange)range {
    [_backing setAttributes:attrs range:range];
    [self edited:NSTextStorageEditedAttributes range:range changeInLength:0];
}

- (void)beginEditing {
    _editingCount++;
}

- (void)endEditing {
    if (_editingCount > 0) {
        _editingCount--;
        if (_editingCount == 0 && _editedMask != 0) {
            [self processEditing];
        }
    }
}

- (void)edited:(NSTextStorageEditActions)editedMask
         range:(NSRange)editedRange
changeInLength:(NSInteger)delta {
    _editedMask |= editedMask;
    NSRange newRange = NSMakeRange(editedRange.location, (NSUInteger)((NSInteger)editedRange.length + delta));
    if (_editedRange.location == NSNotFound) {
        _editedRange = newRange;
    } else {
        NSUInteger start = UIF_MIN(_editedRange.location, newRange.location);
        NSUInteger end1 = NSMaxRange(_editedRange);
        NSUInteger end2 = NSMaxRange(newRange);
        _editedRange = NSMakeRange(start, UIF_MAX(end1, end2) - start);
    }
    _changeInLength += delta;
    if (_editingCount == 0) {
        [self processEditing];
    }
}

- (void)processEditing {
    if (_editedMask == 0) return;
    NSTextStorageEditActions mask = _editedMask;
    NSRange range = _editedRange;
    NSInteger delta = _changeInLength;

    if ([_delegate respondsToSelector:@selector(textStorage:willProcessEditing:range:changeInLength:)]) {
        [_delegate textStorage:self willProcessEditing:mask range:range changeInLength:delta];
    }
    [[NSNotificationCenter defaultCenter] postNotificationName:NSTextStorageWillProcessEditingNotification
                                                        object:self];

    [self invalidateAttributesInRange:range];

    if ([_delegate respondsToSelector:@selector(textStorage:didProcessEditing:range:changeInLength:)]) {
        [_delegate textStorage:self didProcessEditing:mask range:range changeInLength:delta];
    }
    [[NSNotificationCenter defaultCenter] postNotificationName:NSTextStorageDidProcessEditingNotification
                                                        object:self];

    for (NSLayoutManager *lm in [_layoutManagers copy]) {
        [lm textStorage:self edited:mask range:range changeInLength:delta invalidatedRange:range];
    }

    _editedMask = 0;
    _editedRange = NSMakeRange(NSNotFound, 0);
    _changeInLength = 0;
}

- (void)invalidateAttributesInRange:(NSRange)range {
    (void)range;
}

@end

/* ========================================================================= */
/* NSTextContainer                                                           */
/* ========================================================================= */

static NSString *const kUIFViewFrameDidChangeNotification = @"NSViewFrameDidChangeNotification";

@implementation NSTextContainer {
    __weak NSLayoutManager *_layoutManager;
    __weak id _textView;
    NSSize _size;
    CGFloat _lineFragmentPadding;
    NSUInteger _maximumNumberOfLines;
    NSLineBreakMode _lineBreakMode;
    NSArray *_exclusionPaths;
    BOOL _widthTracksTextView;
    BOOL _heightTracksTextView;
    BOOL _observingTextView;
}

@synthesize layoutManager = _layoutManager;
@synthesize lineFragmentPadding = _lineFragmentPadding;
@synthesize maximumNumberOfLines = _maximumNumberOfLines;
@synthesize lineBreakMode = _lineBreakMode;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    return [self initWithSize:NSMakeSize(1e7, 1e7)];
}

- (instancetype)initWithSize:(NSSize)size {
    self = [super init];
    if (!self) return nil;
    _size = size;
    _lineFragmentPadding = 5.0;
    _maximumNumberOfLines = 0;
    _lineBreakMode = NSLineBreakByWordWrapping;
    _exclusionPaths = @[];
    _widthTracksTextView = NO;
    _heightTracksTextView = NO;
    _observingTextView = NO;
    return self;
}

- (instancetype)initWithContainerSize:(NSSize)aContainerSize {
    return [self initWithSize:aContainerSize];
}

- (void)dealloc {
    if (_observingTextView) {
        [[NSNotificationCenter defaultCenter] removeObserver:self];
        _observingTextView = NO;
    }
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (!self) return nil;
    if ([coder allowsKeyedCoding]) {
        if ([coder containsValueForKey:@"NSWidth"]) {
            _size.width = (CGFloat)[coder decodeDoubleForKey:@"NSWidth"];
        }
        if ([coder containsValueForKey:@"NSHeight"]) {
            _size.height = (CGFloat)[coder decodeDoubleForKey:@"NSHeight"];
        }
        if ([coder containsValueForKey:@"NSTCFlags"]) {
            int flags = [coder decodeIntForKey:@"NSTCFlags"];
            _widthTracksTextView = (flags & 1) != 0;
            _heightTracksTextView = (flags & 2) != 0;
        }
        if ([coder containsValueForKey:@"NSLineFragmentPadding"]) {
            _lineFragmentPadding = (CGFloat)[coder decodeDoubleForKey:@"NSLineFragmentPadding"];
        }
        if ([coder containsValueForKey:@"NSMaximumNumberOfLines"]) {
            _maximumNumberOfLines = (NSUInteger)[coder decodeIntegerForKey:@"NSMaximumNumberOfLines"];
        }
        if ([coder containsValueForKey:@"NSLineBreakMode"]) {
            _lineBreakMode = (NSLineBreakMode)[coder decodeIntegerForKey:@"NSLineBreakMode"];
        }
        id lm = [coder decodeObjectForKey:@"NSLayoutManager"];
        if (lm) {
            _layoutManager = lm;
        }
        id tv = [coder decodeObjectForKey:@"NSTextView"];
        if (tv) {
            _textView = tv;
            [self _uifUpdateTextViewObservation];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) return;
    [coder encodeDouble:(double)_size.width forKey:@"NSWidth"];
    [coder encodeDouble:(double)_size.height forKey:@"NSHeight"];
    int flags = (_widthTracksTextView ? 1 : 0) | (_heightTracksTextView ? 2 : 0);
    [coder encodeInt:flags forKey:@"NSTCFlags"];
    [coder encodeDouble:(double)_lineFragmentPadding forKey:@"NSLineFragmentPadding"];
    [coder encodeInteger:(NSInteger)_maximumNumberOfLines forKey:@"NSMaximumNumberOfLines"];
    [coder encodeInteger:(NSInteger)_lineBreakMode forKey:@"NSLineBreakMode"];
    NSLayoutManager *lm = _layoutManager;
    if (lm) {
        [coder encodeConditionalObject:lm forKey:@"NSLayoutManager"];
    }
    id tv = _textView;
    if (tv) {
        [coder encodeConditionalObject:tv forKey:@"NSTextView"];
    }
}

- (NSSize)size {
    return _size;
}

- (void)setSize:(NSSize)size {
    if (NSEqualSizes(_size, size)) return;
    _size = size;
    NSLayoutManager *lm = _layoutManager;
    if (lm) {
        SEL changedSel = @selector(textContainerChangedGeometry:);
        if ([lm respondsToSelector:changedSel]) {
            ((void (*)(id, SEL, id))objc_msgSend)(lm, changedSel, self);
        } else {
            [lm invalidateLayoutForCharacterRange:NSMakeRange(0, [lm numberOfGlyphs])
                             actualCharacterRange:NULL];
        }
    }
}

- (NSSize)containerSize {
    return _size;
}

- (void)setContainerSize:(NSSize)containerSize {
    [self setSize:containerSize];
}

- (NSArray *)exclusionPaths {
    return _exclusionPaths ?: @[];
}

- (void)setExclusionPaths:(NSArray *)exclusionPaths {
    _exclusionPaths = exclusionPaths ? [exclusionPaths copy] : @[];
}

- (BOOL)isSimpleRectangularTextContainer {
    return ([_exclusionPaths count] == 0 && _maximumNumberOfLines == 0);
}

- (void)_uifUpdateTextViewObservation {
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    if (_observingTextView) {
        [nc removeObserver:self name:kUIFViewFrameDidChangeNotification object:nil];
        _observingTextView = NO;
    }
    id tv = _textView;
    if (tv && (_widthTracksTextView || _heightTracksTextView)) {
        SEL postsSel = @selector(setPostsFrameChangedNotifications:);
        if ([tv respondsToSelector:postsSel]) {
            ((void (*)(id, SEL, BOOL))objc_msgSend)(tv, postsSel, YES);
        }
        [nc addObserver:self
               selector:@selector(_uifTextViewFrameDidChange:)
                   name:kUIFViewFrameDidChangeNotification
                 object:tv];
        _observingTextView = YES;
    }
}

- (void)_uifTextViewFrameDidChange:(NSNotification *)notification {
    id tv = _textView;
    if (!tv || [notification object] != tv) return;
    if (![tv respondsToSelector:@selector(frame)]) return;
    NSRect frame = ((NSRect (*)(id, SEL))objc_msgSend)(tv, @selector(frame));
    NSSize newSize = _size;
    if (_widthTracksTextView) {
        newSize.width = frame.size.width;
    }
    if (_heightTracksTextView) {
        newSize.height = frame.size.height;
    }
    [self setSize:newSize];
}

- (nullable id)textView {
    return _textView;
}

- (void)setTextView:(nullable id)textView {
    if (_textView == textView) return;
    _textView = textView;
    if (textView) {
        SEL getTCSel = @selector(textContainer);
        SEL setTCSel = @selector(setTextContainer:);
        id existing = nil;
        if ([textView respondsToSelector:getTCSel]) {
            existing = ((id (*)(id, SEL))objc_msgSend)(textView, getTCSel);
        }
        if (existing != self && [textView respondsToSelector:setTCSel]) {
            ((void (*)(id, SEL, id))objc_msgSend)(textView, setTCSel, self);
        }
    }
    [self _uifUpdateTextViewObservation];
}

- (BOOL)widthTracksTextView {
    return _widthTracksTextView;
}

- (void)setWidthTracksTextView:(BOOL)flag {
    if (_widthTracksTextView == flag) return;
    _widthTracksTextView = flag;
    [self _uifUpdateTextViewObservation];
}

- (BOOL)heightTracksTextView {
    return _heightTracksTextView;
}

- (void)setHeightTracksTextView:(BOOL)flag {
    if (_heightTracksTextView == flag) return;
    _heightTracksTextView = flag;
    [self _uifUpdateTextViewObservation];
}

- (void)replaceLayoutManager:(NSLayoutManager *)newLayoutManager {
    NSLayoutManager *oldLM = _layoutManager;
    if (oldLM == newLayoutManager) return;

    NSTextStorage *ts = oldLM ? oldLM.textStorage : nil;
    if (oldLM) {
        NSArray *containers = [oldLM textContainers];
        NSUInteger idx = [containers indexOfObjectIdenticalTo:self];
        if (idx != NSNotFound) {
            [oldLM removeTextContainerAtIndex:idx];
        }
    }
    if (newLayoutManager) {
        [newLayoutManager addTextContainer:self];
    } else {
        _layoutManager = nil;
    }
    if (ts) {
        if (newLayoutManager) {
            [ts addLayoutManager:newLayoutManager];
        }
        if (oldLM) {
            [ts removeLayoutManager:oldLM];
        }
    }
}

- (BOOL)containsPoint:(NSPoint)point {
    return NSPointInRect(point, NSMakeRect(0.0, 0.0, _size.width, _size.height));
}

- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposedRect
                                  atIndex:(NSUInteger)characterIndex
                         writingDirection:(NSWritingDirection)baseWritingDirection
                            remainingRect:(nullable NSRectPointer)remainingRect {
    (void)characterIndex;
    (void)baseWritingDirection;
    if (remainingRect) {
        *remainingRect = NSZeroRect;
    }
    NSRect bounds = NSMakeRect(0.0, 0.0, _size.width, _size.height);
    NSRect result = NSIntersectionRect(bounds, proposedRect);
    if (result.size.width <= 0.0 || result.size.height <= 0.0) {
        return NSZeroRect;
    }
    return result;
}

- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposed
                           sweepDirection:(NSLineSweepDirection)sweep
                        movementDirection:(NSLineMovementDirection)movement
                            remainingRect:(nullable NSRectPointer)remaining {
    (void)sweep;
    (void)movement;
    if (remaining) {
        *remaining = NSZeroRect;
    }
    NSRect bounds = NSMakeRect(_lineFragmentPadding, 0.0,
                               _size.width - _lineFragmentPadding, _size.height);
    NSRect result = NSIntersectionRect(bounds, proposed);
    if (result.origin.x + result.size.width > _size.width) {
        result.size.width = _size.width - result.origin.x;
    }
    if (result.size.width <= 0.0 || result.size.height <= 0.0) {
        return NSZeroRect;
    }
    return result;
}

@end

/* ========================================================================= */
/* NSLayoutManager                                                           */
/* ========================================================================= */

@interface _UIFLineFragment : NSObject {
@public
    NSRange glyphRange;
    NSRect rect;
    NSRect usedRect;
    __unsafe_unretained NSTextContainer *container;
}
@end

@implementation _UIFLineFragment
@end

@implementation NSLayoutManager {
    __weak NSTextStorage *_textStorage;
    NSMutableArray *_textContainers;
    NSMutableArray *_lineFragments;
    BOOL _layoutValid;
    CGFloat _defaultLineHeight;
    CGFloat _defaultGlyphAdvance;
}

@synthesize textStorage = _textStorage;
@synthesize defaultLineHeight = _defaultLineHeight;
@synthesize defaultGlyphAdvance = _defaultGlyphAdvance;

- (instancetype)init {
    self = [super init];
    if (!self) return nil;
    _textContainers = [[NSMutableArray alloc] init];
    _lineFragments = [[NSMutableArray alloc] init];
    _layoutValid = NO;
    _defaultLineHeight = 16.0;
    _defaultGlyphAdvance = 8.0;
    return self;
}

- (NSArray *)textContainers {
    return [_textContainers copy];
}

- (void)addTextContainer:(NSTextContainer *)container {
    if (!container) return;
    [self insertTextContainer:container atIndex:[_textContainers count]];
}

- (void)insertTextContainer:(NSTextContainer *)container atIndex:(NSUInteger)index {
    if (!container) return;
    if (index > [_textContainers count]) index = [_textContainers count];
    [_textContainers insertObject:container atIndex:index];
    container.layoutManager = self;
    _layoutValid = NO;
}

- (void)removeTextContainerAtIndex:(NSUInteger)index {
    if (index >= [_textContainers count]) return;
    NSTextContainer *c = [_textContainers objectAtIndex:index];
    if (c.layoutManager == self) c.layoutManager = nil;
    [_textContainers removeObjectAtIndex:index];
    _layoutValid = NO;
}

- (NSUInteger)numberOfGlyphs {
    return [_textStorage length];
}

- (void)textStorage:(NSTextStorage *)str
             edited:(NSTextStorageEditActions)editedMask
              range:(NSRange)newCharRange
     changeInLength:(NSInteger)delta
   invalidatedRange:(NSRange)invalidatedCharRange {
    (void)str; (void)editedMask; (void)newCharRange; (void)delta; (void)invalidatedCharRange;
    _layoutValid = NO;
}

- (void)invalidateLayoutForCharacterRange:(NSRange)charRange
                     actualCharacterRange:(nullable NSRangePointer)actualCharRange {
    if (actualCharRange) *actualCharRange = charRange;
    _layoutValid = NO;
}

- (NSRange)glyphRangeForCharacterRange:(NSRange)charRange
                  actualCharacterRange:(nullable NSRangePointer)actualCharRange {
    NSUInteger len = [self numberOfGlyphs];
    NSUInteger loc = UIF_MIN(charRange.location, len);
    NSUInteger maxLen = len - loc;
    NSRange clamped = NSMakeRange(loc, UIF_MIN(charRange.length, maxLen));
    if (actualCharRange) *actualCharRange = clamped;
    return clamped;
}

- (NSRange)characterRangeForGlyphRange:(NSRange)glyphRange
                      actualGlyphRange:(nullable NSRangePointer)actualGlyphRange {
    NSUInteger len = [self numberOfGlyphs];
    NSUInteger loc = UIF_MIN(glyphRange.location, len);
    NSUInteger maxLen = len - loc;
    NSRange clamped = NSMakeRange(loc, UIF_MIN(glyphRange.length, maxLen));
    if (actualGlyphRange) *actualGlyphRange = clamped;
    return clamped;
}

- (void)_rebuildLayoutIfNeeded {
    if (_layoutValid) return;
    [_lineFragments removeAllObjects];
    _layoutValid = YES;

    if (!_textStorage || [_textContainers count] == 0) return;

    NSString *str = [_textStorage string];
    NSUInteger totalLen = [str length];
    NSTextContainer *tc = [_textContainers objectAtIndex:0];
    CGFloat maxWidth = tc.size.width - 2.0 * tc.lineFragmentPadding;
    if (maxWidth < _defaultGlyphAdvance) maxWidth = _defaultGlyphAdvance;

    NSUInteger maxCharsPerLine = (NSUInteger)floor((double)maxWidth / (double)_defaultGlyphAdvance);
    if (maxCharsPerLine < 1) maxCharsPerLine = 1;

    CGFloat y = 0.0;
    NSUInteger pos = 0;
    NSUInteger lineCount = 0;

    while (pos < totalLen) {
        if (tc.maximumNumberOfLines > 0 && lineCount >= tc.maximumNumberOfLines) break;

        NSParagraphStyle *ps = nil;
        NSDictionary *attrs = [_textStorage attributesAtIndex:pos effectiveRange:NULL];
        id psObj = [attrs objectForKey:UIFoundationParagraphStyleAttributeName];
        if ([psObj isKindOfClass:[NSParagraphStyle class]]) {
            ps = (NSParagraphStyle *)psObj;
        } else {
            ps = [NSParagraphStyle defaultParagraphStyle];
        }

        /* Find next newline or wrap boundary */
        NSUInteger lineStart = pos;
        NSUInteger lineEnd = pos;
        NSUInteger lastSpace = NSNotFound;
        BOOL hitNewline = NO;

        while (lineEnd < totalLen && (lineEnd - lineStart) < maxCharsPerLine) {
            unichar ch = [str characterAtIndex:lineEnd];
            if (ch == '\n') {
                lineEnd++;
                hitNewline = YES;
                break;
            }
            if (ch == ' ' || ch == '\t') {
                lastSpace = lineEnd;
            }
            lineEnd++;
        }

        if (!hitNewline && lineEnd < totalLen &&
            ps.lineBreakMode == NSLineBreakByWordWrapping &&
            lastSpace != NSNotFound && lastSpace > lineStart) {
            lineEnd = lastSpace + 1;
        }

        NSUInteger visibleChars = lineEnd - lineStart;
        if (hitNewline && visibleChars > 0) visibleChars--;

        CGFloat lineHeight = _defaultLineHeight;
        if (ps.lineHeightMultiple > 0.0) lineHeight *= ps.lineHeightMultiple;
        if (ps.minimumLineHeight > 0.0 && lineHeight < ps.minimumLineHeight) lineHeight = ps.minimumLineHeight;
        if (ps.maximumLineHeight > 0.0 && lineHeight > ps.maximumLineHeight) lineHeight = ps.maximumLineHeight;

        CGFloat usedW = (CGFloat)visibleChars * _defaultGlyphAdvance + 2.0 * tc.lineFragmentPadding;
        if (usedW > tc.size.width) usedW = tc.size.width;

        _UIFLineFragment *frag = [[_UIFLineFragment alloc] init];
        frag->glyphRange = NSMakeRange(lineStart, lineEnd - lineStart);
        frag->rect = NSMakeRange(0, 0).length ? NSZeroRect : NSMakeRect(0.0, y, tc.size.width, lineHeight);
        frag->usedRect = NSMakeRect(0.0, y, usedW, lineHeight);
        frag->container = tc;
        [_lineFragments addObject:frag];

        y += lineHeight + ps.lineSpacing + (hitNewline ? ps.paragraphSpacing : 0.0);
        pos = lineEnd;
        lineCount++;
    }
}

- (void)ensureLayoutForTextContainer:(NSTextContainer *)container {
    (void)container;
    [self _rebuildLayoutIfNeeded];
}

- (NSRange)glyphRangeForTextContainer:(NSTextContainer *)container {
    [self _rebuildLayoutIfNeeded];
    NSUInteger start = NSNotFound;
    NSUInteger end = 0;
    for (_UIFLineFragment *f in _lineFragments) {
        if (f->container == container) {
            if (start == NSNotFound) start = f->glyphRange.location;
            end = NSMaxRange(f->glyphRange);
        }
    }
    if (start == NSNotFound) return NSMakeRange(0, 0);
    return NSMakeRange(start, end - start);
}

- (nullable _UIFLineFragment *)_fragmentForGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _rebuildLayoutIfNeeded];
    for (_UIFLineFragment *f in _lineFragments) {
        if (glyphIndex >= f->glyphRange.location && glyphIndex < NSMaxRange(f->glyphRange)) {
            return f;
        }
    }
    return nil;
}

- (NSRect)lineFragmentRectForGlyphAtIndex:(NSUInteger)glyphIndex
                           effectiveRange:(nullable NSRangePointer)effectiveGlyphRange {
    _UIFLineFragment *f = [self _fragmentForGlyphAtIndex:glyphIndex];
    if (!f) {
        if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(NSNotFound, 0);
        return NSZeroRect;
    }
    if (effectiveGlyphRange) *effectiveGlyphRange = f->glyphRange;
    return f->rect;
}

- (NSRect)lineFragmentUsedRectForGlyphAtIndex:(NSUInteger)glyphIndex
                               effectiveRange:(nullable NSRangePointer)effectiveGlyphRange {
    _UIFLineFragment *f = [self _fragmentForGlyphAtIndex:glyphIndex];
    if (!f) {
        if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(NSNotFound, 0);
        return NSZeroRect;
    }
    if (effectiveGlyphRange) *effectiveGlyphRange = f->glyphRange;
    return f->usedRect;
}

- (NSPoint)locationForGlyphAtIndex:(NSUInteger)glyphIndex {
    _UIFLineFragment *f = [self _fragmentForGlyphAtIndex:glyphIndex];
    if (!f) return NSZeroPoint;
    CGFloat pad = f->container ? f->container.lineFragmentPadding : 0.0;
    CGFloat x = pad + (CGFloat)(glyphIndex - f->glyphRange.location) * _defaultGlyphAdvance;
    return NSMakePoint(x, f->rect.size.height * 0.8);
}

- (NSRect)usedRectForTextContainer:(NSTextContainer *)container {
    [self _rebuildLayoutIfNeeded];
    NSRect result = NSZeroRect;
    BOOL first = YES;
    for (_UIFLineFragment *f in _lineFragments) {
        if (f->container != container) continue;
        if (first) {
            result = f->usedRect;
            first = NO;
        } else {
            result = NSUnionRect(result, f->usedRect);
        }
    }
    return result;
}

- (nullable NSTextContainer *)textContainerForGlyphAtIndex:(NSUInteger)glyphIndex
                                            effectiveRange:(nullable NSRangePointer)effectiveGlyphRange {
    _UIFLineFragment *f = [self _fragmentForGlyphAtIndex:glyphIndex];
    if (!f) {
        if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(NSNotFound, 0);
        return nil;
    }
    if (effectiveGlyphRange) *effectiveGlyphRange = f->glyphRange;
    return f->container;
}

@end
