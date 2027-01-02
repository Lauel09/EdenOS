/* SPDX-License-Identifier: MPL-2.0 */
/*
 * UIFoundation.m -- UIFoundation framework implementation.
 *
 * Implements:
 *   - UINibDecoder / UINibDecodedObject backed by nibarchive.c
 *   - NSParagraphStyle / NSMutableParagraphStyle
 *   - NSTextStorage (NSMutableAttributedString subclass)
 *   - NSTextContainer & NSLayoutManager core TextKit layout engine
 */

#import "UIFoundation.h"
#include "NSTextAlignmentSupport.h"
#import <CoreText/CoreText.h>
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

static id _UIFDefaultTextFont(void) {
    static id font = nil;
    if (!font) {
        Class cls = NSClassFromString(@"NSFont");
        if (!cls) cls = NSClassFromString(@"UIFont");
        if (cls && [cls respondsToSelector:sel_registerName("fontWithName:size:")])
            font = ((id (*)(id, SEL, id, double))objc_msgSend)((id)cls, sel_registerName("fontWithName:size:"), @"Helvetica", 12.0);
        if (!font && cls && [cls respondsToSelector:sel_registerName("systemFontOfSize:")])
            font = ((id (*)(id, SEL, double))objc_msgSend)((id)cls, sel_registerName("systemFontOfSize:"), 12.0);
        if (!font) {
            CTFontRef ctFont = CTFontCreateWithName(CFSTR("Helvetica"), 12.0, NULL);
            if (ctFont != NULL) font = (id)ctFont;
        }
    }
    return font;
}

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

static const float kUIFDefaultHyphenationFactor = 0.9f;

static NSArray *UIFParagraphDefaultTabStops(void) {
    static NSArray *stops = nil;
    if (stops == nil) {
        NSMutableArray *mutable = [[NSMutableArray alloc] init];
        for (NSUInteger i = 1; i <= 12; i++) {
            NSTextTab *tab = [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentLeft
                                                               location:(CGFloat)i * 28.0
                                                                options:nil];
            [mutable addObject:tab];
        }
        stops = [mutable copy];
    }
    return stops;
}

static NSArray *UIFParagraphEmptyArray(void) {
    static NSArray *array = nil;
    if (array == nil)
        array = [[NSArray alloc] init];
    return array;
}

static NSString *UIFParagraphEmptyString(void) {
    static NSString *string = nil;
    if (string == nil)
        string = @"";
    return string;
}

static NSInteger UIFCTAlignmentFromTextAlignment(NSTextAlignment alignment) {
    switch (alignment) {
        case NSTextAlignmentLeft:
            return 0;
        case NSTextAlignmentRight:
            return 1;
        case NSTextAlignmentCenter:
            return 2;
        case NSTextAlignmentJustified:
            return 3;
        default:
            return 4;
    }
}

static NSTextAlignment UIFTextAlignmentFromCTAlignment(NSInteger alignment) {
    switch (alignment) {
        case 0:
            return NSTextAlignmentLeft;
        case 1:
            return NSTextAlignmentRight;
        case 2:
            return NSTextAlignmentCenter;
        case 3:
            return NSTextAlignmentJustified;
        default:
            return NSTextAlignmentNatural;
    }
}

static NSInteger UIFHorizontalAlignmentFromCTAlignment(NSInteger alignment) {
    switch (alignment) {
        case 0:
            return 2;
        case 1:
            return 3;
        case 2:
            return 4;
        default:
            return 0;
    }
}

static NSInteger UIFCTAlignmentFromHorizontalAlignment(NSInteger alignment) {
    switch (alignment) {
        case 2:
            return 0;
        case 3:
            return 1;
        case 4:
            return 2;
        default:
            return 4;
    }
}

static BOOL UIFStringIsRightToLeft(NSString *language) {
    if (language == nil || [language length] == 0)
        return NO;
    NSString *lower = [language lowercaseString];
    NSArray *parts = [lower componentsSeparatedByCharactersInSet:
        [NSCharacterSet characterSetWithCharactersInString:@"-_"]];
    if ([parts count] == 0)
        return NO;
    NSString *primary = [parts objectAtIndex:0];
    NSSet *rtl = [NSSet setWithObjects:@"ar", @"he", @"iw", @"fa", @"ur", @"yi",
                                            @"ps", @"sd", @"ug", @"dv", @"ckb",
                                            @"syr", @"nqo", @"ks", nil];
    if ([rtl containsObject:primary])
        return YES;
    if ([parts count] > 1) {
        NSString *script = [parts objectAtIndex:1];
        if ([primary isEqualToString:@"pa"] && [script isEqualToString:@"arab"])
            return YES;
    }
    return NO;
}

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
    double _hyphenationFactorStored;
    CGFloat _defaultTabInterval;
    NSArray *_tabStops;
    NSArray *_textBlocks;
    NSArray *_textLists;
    NSInteger _headerLevel;
    float _tighteningFactorForTruncation;
    BOOL _allowsDefaultTighteningForTruncation;
    BOOL _usesDefaultHyphenation;
    NSLineBreakStrategy _lineBreakStrategy;
    BOOL _spansAllLines;
    BOOL _allowsHangingPunctuation;
    BOOL _usesOpticalAlignment;
    BOOL _isFullyJustified;
    BOOL _alignmentFollowsWritingDirection;
    NSLineBreakMode _secondaryLineBreakMode;
    NSInteger _baselineIntervalType;
    CGFloat _baselineInterval;
    NSInteger _compositionLanguage;
    NSInteger _horizontalAlignment;
    NSUInteger _lineBoundsOptions;
    NSArray *_presentationIntents;
    NSInteger _listIntentOrdinal;
    NSString *_codeBlockIntentLanguageHint;
    BOOL _hasExtraData;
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
@synthesize defaultTabInterval = _defaultTabInterval;
@synthesize headerLevel = _headerLevel;
@synthesize tighteningFactorForTruncation = _tighteningFactorForTruncation;
@synthesize allowsDefaultTighteningForTruncation = _allowsDefaultTighteningForTruncation;
@synthesize usesDefaultHyphenation = _usesDefaultHyphenation;
@synthesize lineBreakStrategy = _lineBreakStrategy;

+ (NSParagraphStyle *)defaultParagraphStyle {
    static NSParagraphStyle *sDefault = nil;
    if (!sDefault) {
        sDefault = [[NSParagraphStyle alloc] init];
    }
    return sDefault;
}

+ (NSWritingDirection)_defaultWritingDirection {
    return [self defaultWritingDirectionForLanguage:nil];
}

+ (NSWritingDirection)defaultWritingDirectionForLanguage:(nullable NSString *)languageName {
    if (languageName == nil || [languageName length] == 0)
        return NSWritingDirectionLeftToRight;
    return UIFStringIsRightToLeft(languageName) ? NSWritingDirectionRightToLeft : NSWritingDirectionLeftToRight;
}

+ (float)_defaultHyphenationFactor {
    return kUIFDefaultHyphenationFactor;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)_ensureExtraData {
    if (_hasExtraData)
        return;
    _hasExtraData = YES;
    if (_presentationIntents == nil)
        _presentationIntents = UIFParagraphEmptyArray();
    if (_codeBlockIntentLanguageHint == nil)
        _codeBlockIntentLanguageHint = UIFParagraphEmptyString();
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
    _hyphenationFactorStored = 0.0;
    _defaultTabInterval = 0.0;
    _tabStops = nil;
    _textBlocks = nil;
    _textLists = nil;
    _headerLevel = 0;
    _tighteningFactorForTruncation = 0.0f;
    _allowsDefaultTighteningForTruncation = YES;
    _usesDefaultHyphenation = NO;
    _lineBreakStrategy = NSLineBreakStrategyNone;
    _spansAllLines = NO;
    _allowsHangingPunctuation = NO;
    _usesOpticalAlignment = NO;
    _isFullyJustified = NO;
    _alignmentFollowsWritingDirection = NO;
    _secondaryLineBreakMode = 0;
    _baselineIntervalType = 0;
    _baselineInterval = 0.0;
    _compositionLanguage = 0;
    _horizontalAlignment = 0;
    _lineBoundsOptions = 0;
    _presentationIntents = nil;
    _listIntentOrdinal = 0;
    _codeBlockIntentLanguageHint = nil;
    _hasExtraData = NO;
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
    _hyphenationFactorStored = other->_hyphenationFactorStored;
    _defaultTabInterval = other->_defaultTabInterval;
    _tabStops = other->_tabStops ? [other->_tabStops copy] : nil;
    _textBlocks = other->_textBlocks ? [other->_textBlocks copy] : nil;
    _textLists = other->_textLists ? [other->_textLists copy] : nil;
    _headerLevel = other->_headerLevel;
    _tighteningFactorForTruncation = other->_tighteningFactorForTruncation;
    _allowsDefaultTighteningForTruncation = other->_allowsDefaultTighteningForTruncation;
    _usesDefaultHyphenation = other->_usesDefaultHyphenation;
    _lineBreakStrategy = other->_lineBreakStrategy;
    _spansAllLines = other->_spansAllLines;
    _allowsHangingPunctuation = other->_allowsHangingPunctuation;
    _usesOpticalAlignment = other->_usesOpticalAlignment;
    _isFullyJustified = other->_isFullyJustified;
    _alignmentFollowsWritingDirection = other->_alignmentFollowsWritingDirection;
    _secondaryLineBreakMode = other->_secondaryLineBreakMode;
    _baselineIntervalType = other->_baselineIntervalType;
    _baselineInterval = other->_baselineInterval;
    _compositionLanguage = other->_compositionLanguage;
    _horizontalAlignment = other->_horizontalAlignment;
    _lineBoundsOptions = other->_lineBoundsOptions;
    _hasExtraData = other->_hasExtraData;
    _presentationIntents = other->_presentationIntents ? [other->_presentationIntents copy] : nil;
    _listIntentOrdinal = other->_listIntentOrdinal;
    _codeBlockIntentLanguageHint = other->_codeBlockIntentLanguageHint ? [other->_codeBlockIntentLanguageHint copy] : nil;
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

- (NSArray *)tabStops {
    return _tabStops ? _tabStops : UIFParagraphDefaultTabStops();
}

- (NSArray *)textBlocks {
    return _textBlocks ? _textBlocks : UIFParagraphEmptyArray();
}

- (NSArray *)textLists {
    return _textLists ? _textLists : UIFParagraphEmptyArray();
}

- (float)hyphenationFactor {
    if (_hyphenationFactorStored == 0.0 && _usesDefaultHyphenation)
        return [[self class] _defaultHyphenationFactor];
    return (float)_hyphenationFactorStored;
}

- (BOOL)allowsHangingPunctuation {
    return (_lineBoundsOptions & 4) != 0;
}

- (BOOL)usesOpticalAlignment {
    return (_lineBoundsOptions & 16) != 0;
}

- (NSInteger)horizontalAlignment {
    return _horizontalAlignment;
}

- (BOOL)isFullyJustified {
    if (_hasExtraData)
        return _isFullyJustified;
    return _alignment == NSTextAlignmentJustified;
}

- (NSLineBreakMode)secondaryLineBreakMode {
    return _secondaryLineBreakMode;
}

- (BOOL)spansAllLines {
    return _spansAllLines;
}

- (NSInteger)baselineIntervalType {
    return _baselineIntervalType;
}

- (CGFloat)baselineInterval {
    return _baselineInterval;
}

- (NSInteger)compositionLanguage {
    return _compositionLanguage;
}

- (NSUInteger)_lineBoundsOptions {
    return _lineBoundsOptions;
}

- (NSUInteger)lineBoundsOptions {
    return _lineBoundsOptions;
}

- (BOOL)_alignmentFollowsWritingDirection {
    return _alignmentFollowsWritingDirection;
}

- (NSArray *)_presentationIntents {
    if (!_hasExtraData)
        return UIFParagraphEmptyArray();
    return _presentationIntents;
}

- (NSArray *)presentationIntents {
    return [self _presentationIntents];
}

- (NSInteger)_listIntentOrdinal {
    return _listIntentOrdinal;
}

- (NSInteger)listIntentOrdinal {
    return _listIntentOrdinal;
}

- (NSString *)codeBlockIntentLanguageHint {
    if (!_hasExtraData)
        return UIFParagraphEmptyString();
    return _codeBlockIntentLanguageHint;
}

- (BOOL)_coreFieldsEqual:(NSParagraphStyle *)o {
    if (_lineSpacing != o->_lineSpacing) return NO;
    if (_paragraphSpacing != o->_paragraphSpacing) return NO;
    if (_lineBreakMode != o->_lineBreakMode) return NO;
    if (_headIndent != o->_headIndent) return NO;
    if (_tailIndent != o->_tailIndent) return NO;
    if (_firstLineHeadIndent != o->_firstLineHeadIndent) return NO;
    if (_minimumLineHeight != o->_minimumLineHeight) return NO;
    if (_maximumLineHeight != o->_maximumLineHeight) return NO;
    if (_defaultTabInterval != o->_defaultTabInterval) return NO;
    if (_alignment != o->_alignment) return NO;
    if (_baseWritingDirection != o->_baseWritingDirection) return NO;
    if (_lineHeightMultiple != o->_lineHeightMultiple) return NO;
    if (_allowsDefaultTighteningForTruncation != o->_allowsDefaultTighteningForTruncation) return NO;
    if ([self tabStops] != [o tabStops] && ![[self tabStops] isEqualToArray:[o tabStops]]) return NO;
    return YES;
}

- (BOOL)_extraVsNoExtraEqual:(NSParagraphStyle *)extra noExtra:(NSParagraphStyle *)plain {
    if (extra->_lineHeightMultiple != plain->_lineHeightMultiple) return NO;
    if (extra->_paragraphSpacingBefore != 0.0) return NO;
    if (extra->_hyphenationFactorStored != 0.0) return NO;
    if (extra->_tighteningFactorForTruncation != 0.0f) return NO;
    if (extra->_headerLevel != 0) return NO;
    if (extra->_textBlocks != nil) return NO;
    if ([extra textLists] != nil && [[extra textLists] count] != 0) return NO;
    if (extra->_lineBoundsOptions != 0) return NO;
    if (extra->_lineBreakStrategy != 0) return NO;
    if (extra->_usesDefaultHyphenation != NO) return NO;
    if (extra->_spansAllLines != NO) return NO;
    if (extra->_secondaryLineBreakMode != 0) return NO;
    if (extra->_compositionLanguage != 0) return NO;
    if (extra->_alignmentFollowsWritingDirection != NO) return NO;
    if (extra->_baselineIntervalType != 0) return NO;
    if (extra->_baselineInterval != 0.0) return NO;
    if (extra->_listIntentOrdinal != 0) return NO;
    id pi = [extra _presentationIntents];
    if (pi != nil && [pi count] != 0) return NO;
    id hint = [extra codeBlockIntentLanguageHint];
    if (hint != nil && [hint length] != 0) return NO;
    if ([extra horizontalAlignment] != [plain horizontalAlignment]) return NO;
    if (extra->_isFullyJustified != NO) return NO;
    if (![extra _coreFieldsEqual:plain]) return NO;
    return YES;
}

- (BOOL)_extraFieldsEqual:(NSParagraphStyle *)o {
    if (_lineHeightMultiple != o->_lineHeightMultiple) return NO;
    if (_paragraphSpacingBefore != o->_paragraphSpacingBefore) return NO;
    if (_hyphenationFactorStored != o->_hyphenationFactorStored) return NO;
    if (_tighteningFactorForTruncation != o->_tighteningFactorForTruncation) return NO;
    if (_headerLevel != o->_headerLevel) return NO;
    if (_textBlocks != o->_textBlocks) {
        if (_textBlocks == nil || ![_textBlocks isEqual:o->_textBlocks]) return NO;
    }
    if (_textLists != o->_textLists) {
        id l1 = _textLists ?: UIFParagraphEmptyArray();
        id l2 = o->_textLists ?: UIFParagraphEmptyArray();
        if (![l1 isEqual:l2]) return NO;
    }
    if (_lineBoundsOptions != o->_lineBoundsOptions) return NO;
    if (_lineBreakStrategy != o->_lineBreakStrategy) return NO;
    if (_usesDefaultHyphenation != o->_usesDefaultHyphenation) return NO;
    if (_spansAllLines != o->_spansAllLines) return NO;
    if (_secondaryLineBreakMode != o->_secondaryLineBreakMode) return NO;
    if (_baselineIntervalType != o->_baselineIntervalType) return NO;
    if (_baselineInterval != o->_baselineInterval) return NO;
    if (_alignmentFollowsWritingDirection != o->_alignmentFollowsWritingDirection) return NO;
    if (_compositionLanguage != o->_compositionLanguage) return NO;
    id p1 = [self _presentationIntents] ?: UIFParagraphEmptyArray();
    id p2 = [o _presentationIntents] ?: UIFParagraphEmptyArray();
    if (![p1 isEqual:p2]) return NO;
    if (_listIntentOrdinal != o->_listIntentOrdinal) return NO;
    id h1 = [self codeBlockIntentLanguageHint] ?: UIFParagraphEmptyString();
    id h2 = [o codeBlockIntentLanguageHint] ?: UIFParagraphEmptyString();
    if (![h1 isEqual:h2]) return NO;
    if (_horizontalAlignment != o->_horizontalAlignment) return NO;
    if (_isFullyJustified != o->_isFullyJustified) return NO;
    return [self _coreFieldsEqual:o];
}

- (BOOL)_getterFieldsEqual:(NSParagraphStyle *)o {
    if ([self horizontalAlignment] != [o horizontalAlignment]) return NO;
    if ([self isFullyJustified] != [o isFullyJustified]) return NO;
    if ([self hyphenationFactor] != [o hyphenationFactor]) return NO;
    if ([self tighteningFactorForTruncation] != [o tighteningFactorForTruncation]) return NO;
    if (_paragraphSpacingBefore != o->_paragraphSpacingBefore) return NO;
    if (_headerLevel != o->_headerLevel) return NO;
    if ([self textBlocks] != [o textBlocks] && ![[self textBlocks] isEqualToArray:[o textBlocks]]) return NO;
    if ([self textLists] != [o textLists] && ![[self textLists] isEqualToArray:[o textLists]]) return NO;
    if ([self _lineBoundsOptions] != [o _lineBoundsOptions]) return NO;
    if (_lineBreakStrategy != o->_lineBreakStrategy) return NO;
    if (_usesDefaultHyphenation != o->_usesDefaultHyphenation) return NO;
    if ([self spansAllLines] != [o spansAllLines]) return NO;
    if ([self secondaryLineBreakMode] != [o secondaryLineBreakMode]) return NO;
    if ([self baselineIntervalType] != [o baselineIntervalType]) return NO;
    if ([self baselineInterval] != [o baselineInterval]) return NO;
    if ([self _alignmentFollowsWritingDirection] != [o _alignmentFollowsWritingDirection]) return NO;
    if ([self compositionLanguage] != [o compositionLanguage]) return NO;
    id p1 = [self _presentationIntents] ?: UIFParagraphEmptyArray();
    id p2 = [o _presentationIntents] ?: UIFParagraphEmptyArray();
    if (![p1 isEqual:p2]) return NO;
    if ([self _listIntentOrdinal] != [o _listIntentOrdinal]) return NO;
    id h1 = [self codeBlockIntentLanguageHint] ?: UIFParagraphEmptyString();
    id h2 = [o codeBlockIntentLanguageHint] ?: UIFParagraphEmptyString();
    if (![h1 isEqual:h2]) return NO;
    return [self _coreFieldsEqual:o];
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (object == nil) return NO;
    if (![object isKindOfClass:[NSParagraphStyle class]]) return NO;
    NSParagraphStyle *o = (NSParagraphStyle *)object;
    Class cls = object_getClass(self);
    Class otherClass = object_getClass(object);
    if ((cls == [NSParagraphStyle class] || cls == [NSMutableParagraphStyle class]) &&
        (otherClass == [NSParagraphStyle class] || otherClass == [NSMutableParagraphStyle class])) {
        if (!_hasExtraData || !o->_hasExtraData) {
            if (!_hasExtraData && o->_hasExtraData)
                return [o _extraVsNoExtraEqual:o noExtra:self];
            if (_hasExtraData && !o->_hasExtraData)
                return [self _extraVsNoExtraEqual:self noExtra:o];
            return [self _coreFieldsEqual:o];
        }
        return [self _extraFieldsEqual:o];
    }
    return [self _getterFieldsEqual:o];
}

- (NSUInteger)hash {
    NSUInteger hash = (NSUInteger)[self horizontalAlignment] * 0x1000000UL;
    if ([self isFullyJustified])
        hash += 0x10000000UL;
    hash += (NSUInteger)(long)_headIndent * 0x10000UL;
    hash += (NSUInteger)(long)_firstLineHeadIndent * 0x100UL;
    hash += _tabStops ? [_tabStops count] : 12;
    if (_hasExtraData) {
        id last = [_textBlocks count] ? [_textBlocks lastObject] : nil;
        if (last)
            hash += [last hash];
        last = [_textLists count] ? [_textLists lastObject] : nil;
        if (last)
            hash += [last hash];
        hash += [[self _presentationIntents] hash];
        hash += (NSUInteger)_listIntentOrdinal;
        hash += [[self codeBlockIntentLanguageHint] hash];
    }
    return hash;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding])
        return;
    NSInteger archivedAlignment = NSTextAlignmentToArchivedValue(_alignment);
    if (archivedAlignment != 0)
        [coder encodeInteger:archivedAlignment forKey:@"NSAlignment"];
    if (_lineBreakMode != 0)
        [coder encodeInteger:(NSInteger)_lineBreakMode forKey:@"NSLineBreakMode"];
    if (_lineSpacing != 0.0)
        [coder encodeDouble:_lineSpacing forKey:@"NSLineSpacing"];
    if (_paragraphSpacing != 0.0)
        [coder encodeDouble:_paragraphSpacing forKey:@"NSParagraphSpacing"];
    if (_headIndent != 0.0)
        [coder encodeDouble:_headIndent forKey:@"NSHeadIndent"];
    if (_firstLineHeadIndent != 0.0)
        [coder encodeDouble:_firstLineHeadIndent forKey:@"NSFirstLineHeadIndent"];
    if (_tailIndent != 0.0)
        [coder encodeDouble:_tailIndent forKey:@"NSTailIndent"];
    if (_minimumLineHeight != 0.0)
        [coder encodeDouble:_minimumLineHeight forKey:@"NSMinLineHeight"];
    if (_maximumLineHeight != 0.0)
        [coder encodeDouble:_maximumLineHeight forKey:@"NSMaxLineHeight"];
    if (_lineHeightMultiple != 0.0)
        [coder encodeDouble:_lineHeightMultiple forKey:@"NSLineHeightMultiple"];
    if (_paragraphSpacingBefore != 0.0)
        [coder encodeDouble:_paragraphSpacingBefore forKey:@"NSParagraphSpacingBefore"];
    if (_defaultTabInterval != 0.0)
        [coder encodeDouble:_defaultTabInterval forKey:@"NSDefaultTabInterval"];
    if (_tighteningFactorForTruncation != 0.0f)
        [coder encodeDouble:(double)_tighteningFactorForTruncation forKey:@"NSTighteningFactorForTruncation"];
    if (_hyphenationFactorStored != 0.0)
        [coder encodeDouble:_hyphenationFactorStored forKey:@"NSHyphenationFactor"];
    id stops = _tabStops ? [NSArray arrayWithArray:_tabStops] : nil;
    [coder encodeObject:stops forKey:@"NSTabStops"];
    if (_textBlocks)
        [coder encodeObject:_textBlocks forKey:@"NSTextBlocks"];
    if (_textLists)
        [coder encodeObject:_textLists forKey:@"NSTextLists"];
    if (_baseWritingDirection != NSWritingDirectionNatural)
        [coder encodeInteger:((NSInteger)_baseWritingDirection + 1) forKey:@"NSWritingDirection"];
    if (_headerLevel != 0)
        [coder encodeDouble:(double)_headerLevel forKey:@"NSHeaderLevel"];
    if (_allowsDefaultTighteningForTruncation)
        [coder encodeInteger:1 forKey:@"NSAllowsTighteningForTruncation"];
    if (_lineBreakStrategy != NSLineBreakStrategyNone)
        [coder encodeInteger:(NSInteger)_lineBreakStrategy forKey:@"NSLineBreakStrategy"];
    if (_usesDefaultHyphenation)
        [coder encodeBool:YES forKey:@"NSUsesDefaultHyphenation"];
    if (_spansAllLines)
        [coder encodeBool:YES forKey:@"NSSpansAllLines"];
    if (_secondaryLineBreakMode != 0)
        [coder encodeInteger:(NSInteger)_secondaryLineBreakMode forKey:@"NSSecondaryLineBreakMode"];
    if (_compositionLanguage != 0)
        [coder encodeInteger:_compositionLanguage forKey:@"NSCompositionLanguage"];
    NSInteger derivedHorizontal = UIFHorizontalAlignmentFromCTAlignment(UIFCTAlignmentFromTextAlignment(_alignment));
    BOOL derivedFull = (_alignment == NSTextAlignmentJustified);
    if (_horizontalAlignment != 0 &&
        (_horizontalAlignment != derivedHorizontal || _isFullyJustified != derivedFull)) {
        [coder encodeInteger:_horizontalAlignment forKey:@"NSTextHorizontalAlignment"];
    }
    if (_isFullyJustified && (_horizontalAlignment != derivedHorizontal || !derivedFull))
        [coder encodeBool:YES forKey:@"NSFullyJustified"];
    if (_alignmentFollowsWritingDirection)
        [coder encodeBool:YES forKey:@"NSAlignmentFollowsWritingDirection"];
    if (_baselineIntervalType != 0) {
        [coder encodeInteger:_baselineIntervalType forKey:@"NSBaselineIntervalType"];
        [coder encodeDouble:_baselineInterval forKey:@"NSBaselineInterval"];
    }
    if (_lineBoundsOptions != 0)
        [coder encodeInteger:(NSInteger)_lineBoundsOptions forKey:@"NSLineBoundsOptions"];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (!self) return nil;
    if (![coder allowsKeyedCoding])
        return self;
    _alignment = NSTextAlignmentFromArchivedValue([coder decodeIntegerForKey:@"NSAlignment"]);
    NSInteger narrowAlignment = UIFCTAlignmentFromTextAlignment(_alignment);
    _horizontalAlignment = UIFHorizontalAlignmentFromCTAlignment(narrowAlignment);
    _isFullyJustified = (narrowAlignment == 3);
    _lineBreakMode = (NSLineBreakMode)[coder decodeIntegerForKey:@"NSLineBreakMode"];
    _lineSpacing = (CGFloat)[coder decodeDoubleForKey:@"NSLineSpacing"];
    _paragraphSpacing = (CGFloat)[coder decodeDoubleForKey:@"NSParagraphSpacing"];
    _headIndent = (CGFloat)[coder decodeDoubleForKey:@"NSHeadIndent"];
    _firstLineHeadIndent = (CGFloat)[coder decodeDoubleForKey:@"NSFirstLineHeadIndent"];
    _tailIndent = (CGFloat)[coder decodeDoubleForKey:@"NSTailIndent"];
    _minimumLineHeight = (CGFloat)[coder decodeDoubleForKey:@"NSMinLineHeight"];
    _maximumLineHeight = (CGFloat)[coder decodeDoubleForKey:@"NSMaximumLineHeight"];
    _lineHeightMultiple = (CGFloat)[coder decodeDoubleForKey:@"NSLineHeightMultiple"];
    _paragraphSpacingBefore = (CGFloat)[coder decodeDoubleForKey:@"NSParagraphSpacingBefore"];
    _defaultTabInterval = (CGFloat)[coder decodeDoubleForKey:@"NSDefaultTabInterval"];
    if ([coder containsValueForKey:@"NSTighteningFactorForTruncation"])
        _tighteningFactorForTruncation = (float)[coder decodeDoubleForKey:@"NSTighteningFactorForTruncation"];
    _hyphenationFactorStored = [coder decodeDoubleForKey:@"NSHyphenationFactor"];
    _tabStops = [coder decodeObjectForKey:@"NSTabStops"];
    _textBlocks = [coder decodeObjectForKey:@"NSTextBlocks"];
    _textLists = [coder decodeObjectForKey:@"NSTextLists"];
    NSInteger archivedDirection = [coder decodeIntegerForKey:@"NSWritingDirection"];
    if (archivedDirection == 0)
        _baseWritingDirection = NSWritingDirectionNatural;
    else if (archivedDirection == 2)
        _baseWritingDirection = NSWritingDirectionRightToLeft;
    else
        _baseWritingDirection = NSWritingDirectionLeftToRight;
    _headerLevel = (NSInteger)[coder decodeDoubleForKey:@"NSHeaderLevel"];
    _allowsDefaultTighteningForTruncation = [coder decodeIntegerForKey:@"NSAllowsTighteningForTruncation"] != 0;
    _lineBreakStrategy = (NSLineBreakStrategy)[coder decodeIntegerForKey:@"NSLineBreakStrategy"];
    if ([coder containsValueForKey:@"NSUsesDefaultHyphenation"])
        _usesDefaultHyphenation = [coder decodeBoolForKey:@"NSUsesDefaultHyphenation"];
    if ([coder containsValueForKey:@"NSSpansAllLines"])
        _spansAllLines = [coder decodeBoolForKey:@"NSSpansAllLines"];
    if ([coder containsValueForKey:@"NSSecondaryLineBreakMode"])
        _secondaryLineBreakMode = (NSLineBreakMode)[coder decodeIntegerForKey:@"NSSecondaryLineBreakMode"];
    if ([coder containsValueForKey:@"NSCompositionLanguage"])
        _compositionLanguage = [coder decodeIntegerForKey:@"NSCompositionLanguage"];
    _lineBoundsOptions = (NSUInteger)[coder decodeIntegerForKey:@"NSLineBoundsOptions"];
    _allowsHangingPunctuation = (_lineBoundsOptions & 4) != 0;
    _usesOpticalAlignment = (_lineBoundsOptions & 16) != 0;
    if ([coder containsValueForKey:@"NSTextHorizontalAlignment"])
        _horizontalAlignment = [coder decodeIntegerForKey:@"NSTextHorizontalAlignment"];
    if ([coder containsValueForKey:@"NSFullyJustified"])
        _isFullyJustified = [coder decodeBoolForKey:@"NSFullyJustified"];
    if ([coder containsValueForKey:@"NSAlignmentFollowsWritingDirection"])
        _alignmentFollowsWritingDirection = [coder decodeBoolForKey:@"NSAlignmentFollowsWritingDirection"];
    if ([coder containsValueForKey:@"NSBaselineIntervalType"])
        _baselineIntervalType = [coder decodeIntegerForKey:@"NSBaselineIntervalType"];
    if ([coder containsValueForKey:@"NSBaselineInterval"])
        _baselineInterval = (CGFloat)[coder decodeDoubleForKey:@"NSBaselineInterval"];
    _presentationIntents = UIFParagraphEmptyArray();
    _codeBlockIntentLanguageHint = UIFParagraphEmptyString();
    _listIntentOrdinal = 0;
    BOOL extraNeeded = NO;
    if (_paragraphSpacingBefore != 0.0 || _hyphenationFactorStored != 0.0 ||
        _tighteningFactorForTruncation != 0.0f || _headerLevel != 0 ||
        _textBlocks != nil || _textLists != nil || _lineBoundsOptions != 0 ||
        _lineBreakStrategy != 0 || _usesDefaultHyphenation ||
        _spansAllLines || _secondaryLineBreakMode != 0 ||
        _compositionLanguage != 0 || _alignmentFollowsWritingDirection ||
        _baselineIntervalType != 0 || _baselineInterval != 0.0) {
        extraNeeded = YES;
    }
    if (_lineHeightMultiple != 0.0 && _lineHeightMultiple != 1.0 &&
        _lineHeightMultiple != 1.5 && _lineHeightMultiple != 2.0)
        extraNeeded = YES;
    NSInteger derivedHorizontal = UIFHorizontalAlignmentFromCTAlignment(UIFCTAlignmentFromTextAlignment(_alignment));
    BOOL derivedFull = (_alignment == NSTextAlignmentJustified);
    if (_horizontalAlignment != 0 &&
        (_horizontalAlignment != derivedHorizontal || _isFullyJustified != derivedFull))
        extraNeeded = YES;
    if (_isFullyJustified && !derivedFull)
        extraNeeded = YES;
    _hasExtraData = extraNeeded;
    return self;
}

- (NSString *)description {
    NSString *alignmentName = @"Natural";
    switch (_alignment) {
        case NSTextAlignmentLeft:
            alignmentName = @"Left";
            break;
        case NSTextAlignmentCenter:
            alignmentName = @"Center";
            break;
        case NSTextAlignmentRight:
            alignmentName = @"Right";
            break;
        case NSTextAlignmentJustified:
            alignmentName = @"Justified";
            break;
        default:
            break;
    }
    NSString *lineBreakName = @"WordWrapping";
    switch (_lineBreakMode) {
        case NSLineBreakByCharWrapping:
            lineBreakName = @"CharWrapping";
            break;
        case NSLineBreakByClipping:
            lineBreakName = @"Clipping";
            break;
        case NSLineBreakByTruncatingHead:
            lineBreakName = @"TruncatingHead";
            break;
        case NSLineBreakByTruncatingTail:
            lineBreakName = @"TruncatingTail";
            break;
        case NSLineBreakByTruncatingMiddle:
            lineBreakName = @"TruncatingMiddle";
            break;
        default:
            break;
    }
    NSString *baseDirectionName = @"Natural";
    if (_baseWritingDirection == NSWritingDirectionLeftToRight)
        baseDirectionName = @"LeftToRight";
    else if (_baseWritingDirection == NSWritingDirectionRightToLeft)
        baseDirectionName = @"RightToLeft";
    NSString *spansSuffix = _spansAllLines ? @", SpansAllLines YES" : @"";
    NSString *baselineSuffix = @"";
    if (_baselineIntervalType != 0) {
        NSString *typeName = nil;
        if (_baselineIntervalType == 1)
            typeName = @"Multiple";
        else if (_baselineIntervalType == 2)
            typeName = @"Leading";
        else if (_baselineIntervalType == 3)
            typeName = @"Exact";
        else
            typeName = [NSString stringWithFormat:@"%ld", (long)_baselineIntervalType];
        baselineSuffix = [NSString stringWithFormat:@", BaselineInterval %@ %g",
                          typeName, (double)_baselineInterval];
    }
    NSString *secondarySuffix = @"";
    if (_secondaryLineBreakMode != 0) {
        secondarySuffix = [NSString stringWithFormat:@", SecondaryLineBreakMode %ld",
                           (long)_secondaryLineBreakMode];
    }
    NSMutableArray *tabDescriptions = [NSMutableArray array];
    for (NSTextTab *tab in [self tabStops])
        [tabDescriptions addObject:[tab description]];
    NSString *tabsDescription = [tabDescriptions description];
    NSMutableArray *blockDescriptions = [NSMutableArray array];
    for (id block in [self textBlocks])
        [blockDescriptions addObject:[NSString stringWithFormat:@"%@", block]];
    NSString *blocksDescription = [blockDescriptions description];
    NSMutableArray *listDescriptions = [NSMutableArray array];
    for (id list in [self textLists])
        [listDescriptions addObject:[NSString stringWithFormat:@"%@", list]];
    NSString *listsDescription = [listDescriptions description];
    NSMutableArray *intentDescriptions = [NSMutableArray array];
    for (id intent in ([self _presentationIntents] ?: UIFParagraphEmptyArray()))
        [intentDescriptions addObject:[NSString stringWithFormat:@"%@", intent]];
    NSString *intentsDescription = [intentDescriptions description];
    NSString *usesDefaultSuffix = _usesDefaultHyphenation ? @", UsesDefaultHyphenation YES" : @"";
    NSString *hint = [self codeBlockIntentLanguageHint];
    return [NSString stringWithFormat:
        @"Alignment %@%@, LineSpacing %g, ParagraphSpacing %g, ParagraphSpacingBefore %g, HeadIndent %g, TailIndent %g, FirstLineHeadIndent %g, LineHeight %g/%g, LineHeightMultiple %g%@ LineBreakMode %@%@, Tabs %@, DefaultTabInterval %g, Blocks %@, Lists %@, BaseWritingDirection %@, HyphenationFactor %g, TighteningForTruncation %@, HeaderLevel %ld LineBreakStrategy %lu%@ PresentationIntents %@ ListIntentOrdinal %ld CodeBlockIntentLanguageHint '%@'",
        alignmentName, spansSuffix,
        (double)_lineSpacing, (double)_paragraphSpacing, (double)_paragraphSpacingBefore,
        (double)_headIndent, (double)_tailIndent, (double)_firstLineHeadIndent,
        (double)_minimumLineHeight, (double)_maximumLineHeight, (double)_lineHeightMultiple,
        baselineSuffix, lineBreakName, secondarySuffix, tabsDescription,
        (double)_defaultTabInterval, blocksDescription, listsDescription,
        baseDirectionName, (double)[self hyphenationFactor],
        _allowsDefaultTighteningForTruncation ? @"YES" : @"NO",
        (long)_headerLevel, (unsigned long)_lineBreakStrategy, usesDefaultSuffix,
        intentsDescription, (long)_listIntentOrdinal, hint ?: @"(null)"];
}

@end

@implementation NSMutableParagraphStyle

@dynamic lineSpacing;
@dynamic paragraphSpacing;
@dynamic alignment;
@dynamic headIndent;
@dynamic tailIndent;
@dynamic firstLineHeadIndent;
@dynamic minimumLineHeight;
@dynamic maximumLineHeight;
@dynamic lineBreakMode;
@dynamic baseWritingDirection;
@dynamic lineHeightMultiple;
@dynamic paragraphSpacingBefore;
@dynamic defaultTabInterval;
@dynamic tabStops;
@dynamic textBlocks;
@dynamic textLists;
@dynamic headerLevel;
@dynamic tighteningFactorForTruncation;
@dynamic allowsDefaultTighteningForTruncation;
@dynamic usesDefaultHyphenation;
@dynamic lineBreakStrategy;
@dynamic hyphenationFactor;

- (void)setHyphenationFactor:(float)v {
    if (!_hasExtraData && v == 0.0f) return;
    if (!_hasExtraData) [self _ensureExtraData];
    _hyphenationFactorStored = (double)v;
}

- (void)setLineSpacing:(CGFloat)v { _lineSpacing = v; }
- (void)setParagraphSpacing:(CGFloat)v { _paragraphSpacing = v; }

- (void)setAlignment:(NSTextAlignment)v {
    _alignment = v;
    NSInteger ct = UIFCTAlignmentFromTextAlignment(v);
    _horizontalAlignment = UIFHorizontalAlignmentFromCTAlignment(ct);
    _isFullyJustified = (_alignment == NSTextAlignmentJustified);
    _alignmentFollowsWritingDirection = NO;
}

- (void)setHeadIndent:(CGFloat)v { _headIndent = v; }
- (void)setTailIndent:(CGFloat)v { _tailIndent = v; }
- (void)setFirstLineHeadIndent:(CGFloat)v { _firstLineHeadIndent = v; }
- (void)setMinimumLineHeight:(CGFloat)v { _minimumLineHeight = v; }
- (void)setMaximumLineHeight:(CGFloat)v { _maximumLineHeight = v; }
- (void)setLineBreakMode:(NSLineBreakMode)v { _lineBreakMode = v; }

- (void)setBaseWritingDirection:(NSWritingDirection)v {
    _baseWritingDirection = v;
}

- (void)setLineHeightMultiple:(CGFloat)v {
    if (!_hasExtraData && v != 0.0 && v != 1.0 && v != 1.5 && v != 2.0)
        [self _ensureExtraData];
    _lineHeightMultiple = v;
}

- (void)setParagraphSpacingBefore:(CGFloat)v {
    if (!_hasExtraData && v != 0.0)
        [self _ensureExtraData];
    _paragraphSpacingBefore = v;
}

- (void)setDefaultTabInterval:(CGFloat)v { _defaultTabInterval = v; }

- (void)setTabStops:(NSArray *)v {
    if (_tabStops == v) return;
    if (v == UIFParagraphDefaultTabStops()) {
        _tabStops = nil;
    } else {
        _tabStops = [v mutableCopy];
    }
}

- (void)_mutateTabStops {
    if (_tabStops == nil) {
        _tabStops = [UIFParagraphDefaultTabStops() mutableCopy];
    } else if (![_tabStops isKindOfClass:[NSMutableArray class]]) {
        _tabStops = [_tabStops mutableCopy];
    }
}

- (void)addTabStop:(NSTextTab *)anObject {
    [self _mutateTabStops];
    NSMutableArray *array = (NSMutableArray *)_tabStops;
    CGFloat location = [anObject location];
    NSUInteger count = [array count];
    NSUInteger index = count;
    for (NSUInteger i = 0; i < count; i++) {
        NSTextTab *otherTab = (NSTextTab *)[array objectAtIndex:i];
        CGFloat other = [otherTab location];
        if (location <= other) {
            index = i;
            break;
        }
    }
    [array insertObject:anObject atIndex:index];
}

- (void)removeTabStop:(NSTextTab *)anObject {
    [self _mutateTabStops];
    NSMutableArray *array = (NSMutableArray *)_tabStops;
    NSUInteger index = [array indexOfObject:anObject];
    if (index != NSNotFound)
        [array removeObjectAtIndex:index];
}

- (void)setTextBlocks:(NSArray *)v {
    if (!_hasExtraData) {
        if (v == nil) return;
        [self _ensureExtraData];
    }
    if (_textBlocks != v)
        _textBlocks = [v copy];
}

- (void)setTextLists:(NSArray *)v {
    if (!_hasExtraData) {
        if (v == nil) return;
        [self _ensureExtraData];
    }
    if (_textLists != v)
        _textLists = [v copy];
}

- (void)setHeaderLevel:(NSInteger)v {
    if (!_hasExtraData && v != 0) [self _ensureExtraData];
    _headerLevel = v;
}

- (void)setTighteningFactorForTruncation:(float)v {
    if (!_hasExtraData && v != 0.0f) [self _ensureExtraData];
    _tighteningFactorForTruncation = v;
    if (v == 0.0f)
        [self setAllowsDefaultTighteningForTruncation:NO];
}

- (void)setAllowsDefaultTighteningForTruncation:(BOOL)v {
    _allowsDefaultTighteningForTruncation = v;
}

- (void)setUsesDefaultHyphenation:(BOOL)v {
    if (_usesDefaultHyphenation == v) return;
    [self _ensureExtraData];
    _usesDefaultHyphenation = v;
}

- (void)setLineBreakStrategy:(NSLineBreakStrategy)v {
    if (!_hasExtraData && v != NSLineBreakStrategyNone)
        [self _ensureExtraData];
    _lineBreakStrategy = v;
}

- (void)setAllowsHangingPunctuation:(BOOL)v {
    [self _ensureExtraData];
    if (v)
        _lineBoundsOptions |= 4;
    else
        _lineBoundsOptions &= ~(NSUInteger)4;
    _allowsHangingPunctuation = v;
}

- (void)setUsesOpticalAlignment:(BOOL)v {
    [self _ensureExtraData];
    if (v)
        _lineBoundsOptions |= 16;
    else
        _lineBoundsOptions &= ~(NSUInteger)16;
    _usesOpticalAlignment = v;
}

- (void)_setLineBoundsOptions:(NSUInteger)options {
    [self _ensureExtraData];
    _lineBoundsOptions = options;
    _allowsHangingPunctuation = (options & 4) != 0;
    _usesOpticalAlignment = (options & 16) != 0;
}

- (void)setSecondaryLineBreakMode:(NSLineBreakMode)v {
    if (_secondaryLineBreakMode == v) return;
    [self _ensureExtraData];
    _secondaryLineBreakMode = v;
}

- (void)setSpansAllLines:(BOOL)v {
    if (_spansAllLines == v) return;
    [self _ensureExtraData];
    _spansAllLines = v;
}

- (void)setBaselineIntervalType:(NSInteger)v {
    if (_baselineIntervalType == v) return;
    [self _ensureExtraData];
    _baselineIntervalType = v;
}

- (void)setBaselineInterval:(CGFloat)v {
    if (_baselineInterval == v) return;
    [self _ensureExtraData];
    _baselineInterval = v;
}

- (void)setCompositionLanguage:(NSInteger)v {
    if (_compositionLanguage == v) return;
    [self _ensureExtraData];
    _compositionLanguage = v;
}

- (void)setHorizontalAlignment:(NSInteger)v {
    if (v == 0 || _horizontalAlignment != v) {
        [self _ensureExtraData];
        _horizontalAlignment = v;
        _alignmentFollowsWritingDirection = YES;
        if (!_isFullyJustified) {
            _alignment = UIFTextAlignmentFromCTAlignment(UIFCTAlignmentFromHorizontalAlignment(v));
        } else {
            _alignment = NSTextAlignmentJustified;
        }
    }
}

- (void)setFullyJustified:(BOOL)v {
    if (_isFullyJustified == v) return;
    [self _ensureExtraData];
    _isFullyJustified = v;
    if (v) {
        _alignment = NSTextAlignmentJustified;
    } else {
        _alignment = UIFTextAlignmentFromCTAlignment(UIFCTAlignmentFromHorizontalAlignment(_horizontalAlignment));
    }
}

- (void)_setPresentationIntents:(NSArray *)v {
    [self _ensureExtraData];
    if (_presentationIntents != v)
        _presentationIntents = [v copy];
}

- (void)setPresentationIntents:(NSArray *)v {
    [self _setPresentationIntents:v];
}

- (void)_setListIntentOrdinal:(NSInteger)v {
    if (v != 0 || _hasExtraData) {
        [self _ensureExtraData];
        _listIntentOrdinal = v;
    }
}

- (void)setListIntentOrdinal:(NSInteger)v {
    [self _setListIntentOrdinal:v];
}

- (void)setCodeBlockIntentLanguageHint:(NSString *)v {
    [self _ensureExtraData];
    if (_codeBlockIntentLanguageHint != v)
        _codeBlockIntentLanguageHint = [v copy];
}

- (void)setParagraphStyle:(NSParagraphStyle *)obj {
    [self setAlignment:obj.alignment];
    [self setLineSpacing:obj.lineSpacing];
    [self setLineBreakMode:obj.lineBreakMode];
    [self setFirstLineHeadIndent:obj.firstLineHeadIndent];
    [self setParagraphSpacing:obj.paragraphSpacing];
    [self setHeadIndent:obj.headIndent];
    [self setTailIndent:obj.tailIndent];
    [self setMinimumLineHeight:obj.minimumLineHeight];
    [self setMaximumLineHeight:obj.maximumLineHeight];
    [self setTabStops:obj.tabStops];
    [self setBaseWritingDirection:obj.baseWritingDirection];
    [self setLineHeightMultiple:obj.lineHeightMultiple];
    [self setParagraphSpacingBefore:obj.paragraphSpacingBefore];
    [self setDefaultTabInterval:obj.defaultTabInterval];
    [self setTighteningFactorForTruncation:obj.tighteningFactorForTruncation];
    [self setHeaderLevel:obj.headerLevel];
    [self setTextBlocks:obj.textBlocks];
    [self setTextLists:obj.textLists];
    [self setAllowsDefaultTighteningForTruncation:obj.allowsDefaultTighteningForTruncation];
    [self setLineBreakStrategy:obj.lineBreakStrategy];
    BOOL objUsesDefault = obj.usesDefaultHyphenation;
    float objFactor = obj.hyphenationFactor;
    [self setUsesDefaultHyphenation:objUsesDefault];
    float storedFactor = 0.0f;
    if (!(objUsesDefault && objFactor == [[NSParagraphStyle class] _defaultHyphenationFactor]))
        storedFactor = objFactor;
    [self setHyphenationFactor:storedFactor];
    [self setSpansAllLines:obj.spansAllLines];
    [self setSecondaryLineBreakMode:obj.secondaryLineBreakMode];
    [self setHorizontalAlignment:obj.horizontalAlignment];
    [self setFullyJustified:obj.isFullyJustified];
    BOOL follows = obj._alignmentFollowsWritingDirection;
    if (follows || _hasExtraData) {
        [self _ensureExtraData];
        _alignmentFollowsWritingDirection = follows;
    }
    [self setCompositionLanguage:obj.compositionLanguage];
}

@end

/* ========================================================================= */
/* NSTextStorage                                                             */
/* ========================================================================= */

@interface NSObject (_UIFoundationOptionalAppKit)
- (void)fixAttributesInRange:(NSRange)range;
- (void)textStorageWillProcessEditing:(NSNotification *)notification;
- (void)textStorageDidProcessEditing:(NSNotification *)notification;
@end

@interface NSConcreteTextStorage : NSTextStorage
@end

@implementation NSMutableAttributedString (NSMutableAttributedStringKitAdditions)

- (void)fixGlyphInfoAttributeInRange:(NSRange)range { (void)range; }

- (void)fixFontAttributeInRange:(NSRange)range {
    NSUInteger len = [self length];
    if (range.location >= len || range.length == 0)
        return;
    NSUInteger end = NSMaxRange(range);
    if (end > len) end = len;
    id font = _UIFDefaultTextFont();
    if (!font)
        return;
    NSUInteger pos = range.location;
    while (pos < end) {
        NSRange eff = NSMakeRange(0, 0);
        NSDictionary *attrs = [self attributesAtIndex:pos effectiveRange:&eff];
        NSRange inter = NSIntersectionRange(eff, NSMakeRange(range.location, end - range.location));
        if (inter.length > 0 && ![attrs objectForKey:@"NSFont"])
            [self addAttribute:@"NSFont" value:font range:inter];
        pos = NSMaxRange(eff);
    }
}

- (void)fixAttributesInRange:(NSRange)range {
    [self fixFontAttributeInRange:range];
    [self fixGlyphInfoAttributeInRange:range];
}

@end

@implementation NSTextStorage {
    NSMutableAttributedString *_backing;
    NSMutableArray *_layoutManagers;
    NSTextStorageEditActions _editedMask;
    NSRange _editedRange;
    NSInteger _changeInLength;
    NSUInteger _editingCount;
    __unsafe_unretained id<NSTextStorageDelegate> _delegate;
    NSRange _pendingInvalidatedRange;
    BOOL _inProcessEditing;
    BOOL _ensuresFixingAttributes;
    BOOL _ensuresFixingFontAttributes;
    BOOL _forceFixAttributes;
    BOOL _attributeFixingInProgress;
    BOOL _shouldSetOriginalFontAttribute;
    BOOL _usesSimpleTextEffects;
    BOOL _isSwiftAttributedString;
    NSInteger _fontFixingDisabledCount;
    __weak id _textStorageObserver;
    id _editingTracker;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

+ (id)allocWithZone:(NSZone *)zone {
    if (self == [NSTextStorage class]) {
        Class concrete = NSClassFromString(@"NSConcreteTextStorage");
        if (concrete)
            return [(id)concrete allocWithZone:zone];
    }
    return [super allocWithZone:zone];
}

- (void)_uif_commonInitWithBacking:(NSMutableAttributedString *)backing {
    _backing = backing;
    _layoutManagers = [[NSMutableArray alloc] initWithCapacity:1];
    _editedMask = 0;
    _editedRange = NSMakeRange(NSNotFound, 0);
    _changeInLength = 0;
    _editingCount = 0;
    _delegate = nil;
    _pendingInvalidatedRange = NSMakeRange(NSNotFound, 0);
    _inProcessEditing = NO;
    _ensuresFixingAttributes = YES;
    _ensuresFixingFontAttributes = NO;
    _forceFixAttributes = YES;
    _attributeFixingInProgress = NO;
    _shouldSetOriginalFontAttribute = NO;
    _usesSimpleTextEffects = NO;
    _isSwiftAttributedString = NO;
    _fontFixingDisabledCount = 0;
    _textStorageObserver = nil;
    _editingTracker = nil;
}

- (instancetype)init {
    if (!self) return nil;
    NSMutableAttributedString *backing = [[NSMutableAttributedString alloc] initWithString:@"" attributes:nil];
    [self _uif_commonInitWithBacking:backing];
    return self;
}

- (instancetype)initWithString:(NSString *)str {
    if (!self) return nil;
    NSMutableAttributedString *backing = [[NSMutableAttributedString alloc] initWithString:(str ?: @"") attributes:nil];
    [self _uif_commonInitWithBacking:backing];
    NSUInteger len = [backing length];
    if (len != 0)
        [self edited:(NSTextStorageEditedCharacters | NSTextStorageEditedAttributes)
               range:NSMakeRange(0, 0)
      changeInLength:(NSInteger)len];
    return self;
}

- (instancetype)initWithString:(NSString *)str attributes:(nullable NSDictionary *)attrs {
    if (!self) return nil;
    NSMutableAttributedString *backing = [[NSMutableAttributedString alloc] initWithString:(str ?: @"") attributes:attrs];
    [self _uif_commonInitWithBacking:backing];
    NSUInteger len = [backing length];
    if (len != 0)
        [self edited:(NSTextStorageEditedCharacters | NSTextStorageEditedAttributes)
               range:NSMakeRange(0, 0)
      changeInLength:(NSInteger)len];
    return self;
}

- (instancetype)initWithAttributedString:(NSAttributedString *)attrStr {
    if (!self) return nil;
    NSMutableAttributedString *backing = [[NSMutableAttributedString alloc] initWithAttributedString:(attrStr ?: [[NSAttributedString alloc] init])];
    [self _uif_commonInitWithBacking:backing];
    NSUInteger len = [backing length];
    if (len != 0)
        [self edited:(NSTextStorageEditedCharacters | NSTextStorageEditedAttributes)
               range:NSMakeRange(0, 0)
      changeInLength:(NSInteger)len];
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) {
        NSString *decodedString = nil;
        [coder decodeValueOfObjCType:@encode(id) at:&decodedString];
        self = [self initWithString:(decodedString ?: @"") attributes:nil];
        return self;
    }
    if (!self) return nil;
    NSMutableAttributedString *decoded = [[NSMutableAttributedString alloc] initWithCoder:coder];
    if (!decoded)
        decoded = [[NSMutableAttributedString alloc] initWithString:@"" attributes:nil];
    [self _uif_commonInitWithBacking:decoded];
    id delegate = [coder decodeObjectForKey:@"NSDelegate"];
    if (delegate)
        [self setDelegate:(id<NSTextStorageDelegate>)delegate];
    _ensuresFixingAttributes = YES;
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        [(id)_backing encodeWithCoder:coder];
        [coder encodeConditionalObject:_delegate forKey:@"NSDelegate"];
    } else {
        [(id)_backing encodeWithCoder:coder];
    }
}

- (Class)classForCoder {
    return [NSTextStorage class];
}

- (NSArray *)layoutManagers {
    return _layoutManagers;
}

- (void)addLayoutManager:(NSLayoutManager *)aLayoutManager {
    if (!aLayoutManager) return;
    [_layoutManagers addObject:aLayoutManager];
    aLayoutManager.textStorage = self;
}

- (void)removeLayoutManager:(NSLayoutManager *)aLayoutManager {
    if (!aLayoutManager) return;
    aLayoutManager.textStorage = nil;
    NSUInteger index = [_layoutManagers indexOfObjectIdenticalTo:aLayoutManager];
    if (index != NSNotFound)
        [_layoutManagers removeObjectAtIndex:index];
}

- (NSTextStorageEditActions)editedMask {
    return _editedMask;
}

- (void)setEditedMask:(NSTextStorageEditActions)editedMask {
    _editedMask = editedMask;
}

- (NSRange)editedRange {
    return _editedRange;
}

- (NSInteger)changeInLength {
    return _changeInLength;
}

- (void)setDelegate:(nullable id<NSTextStorageDelegate>)delegate {
    if (_delegate == delegate)
        return;
    _delegate = delegate;
}

- (nullable id<NSTextStorageDelegate>)delegate {
    return _delegate;
}

- (NSString *)string {
    return [_backing string];
}

- (NSUInteger)length {
    return [_backing length];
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

- (void)replaceCharactersInRange:(NSRange)range withAttributedString:(NSAttributedString *)attrString {
    NSAttributedString *a = attrString ?: [[NSAttributedString alloc] init];
    NSInteger delta = (NSInteger)[a length] - (NSInteger)range.length;
    [_backing replaceCharactersInRange:range withAttributedString:a];
    [self edited:(NSTextStorageEditedCharacters | NSTextStorageEditedAttributes) range:range changeInLength:delta];
}

- (void)setAttributes:(nullable NSDictionary *)attrs range:(NSRange)range {
    [_backing setAttributes:attrs range:range];
    [self edited:NSTextStorageEditedAttributes range:range changeInLength:0];
}

- (void)addAttribute:(NSString *)name value:(id)value range:(NSRange)range {
    [_backing addAttribute:name value:value range:range];
    [self edited:NSTextStorageEditedAttributes range:range changeInLength:0];
}

- (void)addAttributes:(NSDictionary *)attrs range:(NSRange)range {
    [_backing addAttributes:attrs range:range];
    [self edited:NSTextStorageEditedAttributes range:range changeInLength:0];
}

- (void)removeAttribute:(NSString *)name range:(NSRange)range {
    [_backing removeAttribute:name range:range];
    [self edited:NSTextStorageEditedAttributes range:range changeInLength:0];
}

- (void)beginEditing {
    if (_editingCount == 0) {
        id observer = _textStorageObserver;
        SEL sel = sel_registerName("beginEditingTransaction");
        if (observer && [observer respondsToSelector:sel])
            ((void (*)(id, SEL))objc_msgSend)(observer, sel);
    }
    _editingCount++;
}

- (void)endEditing {
    if (_editingCount == 0)
        return;
    if (_editingCount == 1) {
        if (_editedRange.location != NSNotFound) {
            _inProcessEditing = YES;
            [self processEditing];
            _inProcessEditing = NO;
            _editedRange.location = NSNotFound;
            _changeInLength = 0;
        }
        _editedMask = 0;
        id observer = _textStorageObserver;
        SEL sel = sel_registerName("endEditingTransaction");
        if (observer && [observer respondsToSelector:sel])
            ((void (*)(id, SEL))objc_msgSend)(observer, sel);
        _editingCount = 0;
    } else {
        _editingCount--;
    }
}

- (void)edited:(NSTextStorageEditActions)editedMask
         range:(NSRange)editedRange
changeInLength:(NSInteger)delta {
    if (_editedRange.location == NSNotFound) {
        _editedRange = NSMakeRange(editedRange.location, editedRange.length + (NSUInteger)delta);
        _changeInLength = delta;
    } else {
        NSUInteger start = UIF_MIN(_editedRange.location, editedRange.location);
        NSUInteger end1 = NSMaxRange(_editedRange);
        NSUInteger end2 = NSMaxRange(editedRange);
        NSUInteger end = UIF_MAX(end1, end2);
        NSInteger newLength = (delta - (NSInteger)start) + (NSInteger)end;
        if (newLength < 0) newLength = 0;
        _editedRange = NSMakeRange(start, (NSUInteger)newLength);
        _changeInLength += delta;
    }
    if (delta != 0 && _pendingInvalidatedRange.location != NSNotFound) {
        NSUInteger oldStart = _pendingInvalidatedRange.location;
        NSUInteger oldEnd = NSMaxRange(_pendingInvalidatedRange);
        NSUInteger editStart = editedRange.location;
        NSUInteger editEnd = NSMaxRange(editedRange);
        if (oldStart < editEnd && oldEnd > editStart) {
            NSUInteger ns = UIF_MAX(oldStart, editStart);
            NSUInteger ne = UIF_MIN(oldEnd, editEnd);
            _pendingInvalidatedRange.location = ns;
            _pendingInvalidatedRange.length = (ne >= ns ? ne - ns : 0);
        }
        NSInteger newLen = (NSInteger)_pendingInvalidatedRange.length + delta;
        if (newLen < 0) newLen = 0;
        _pendingInvalidatedRange.length = (NSUInteger)newLen;
    }
    _editedMask |= editedMask;
    if (_editingCount == 0) {
        _inProcessEditing = YES;
        [self processEditing];
        _inProcessEditing = NO;
        _editedRange.location = NSNotFound;
        _changeInLength = 0;
        _editedMask = 0;
    }
    id tracker = _editingTracker;
    SEL sel = NSSelectorFromString(@"addEditForRange:lengthDelta:");
    if (tracker && [tracker respondsToSelector:sel])
        ((void (*)(id, SEL, NSRange, NSInteger))objc_msgSend)(tracker, sel, editedRange, delta);
}

- (void)processEditing {
    NSTextStorageEditActions mask = _editedMask;
    NSRange range = _editedRange;
    NSInteger delta = _changeInLength;
    [[NSNotificationCenter defaultCenter] postNotificationName:NSTextStorageWillProcessEditingNotification object:self];
    id<NSTextStorageDelegate> delegate = _delegate;
    if (delegate && [delegate respondsToSelector:@selector(textStorage:willProcessEditing:range:changeInLength:)]) {
        [delegate textStorage:self willProcessEditing:mask range:range changeInLength:delta];
    } else if (delegate && [delegate respondsToSelector:@selector(textStorageWillProcessEditing:)]) {
        NSNotification *note = [NSNotification notificationWithName:NSTextStorageWillProcessEditingNotification object:self userInfo:nil];
        [(id)delegate textStorageWillProcessEditing:note];
    }
    [self invalidateAttributesInRange:range];
    [[NSNotificationCenter defaultCenter] postNotificationName:NSTextStorageDidProcessEditingNotification object:self];
    if (delegate && [delegate respondsToSelector:@selector(textStorage:didProcessEditing:range:changeInLength:)]) {
        [delegate textStorage:self didProcessEditing:mask range:_editedRange changeInLength:delta];
    } else if (delegate && [delegate respondsToSelector:@selector(textStorageDidProcessEditing:)]) {
        NSNotification *note = [NSNotification notificationWithName:NSTextStorageDidProcessEditingNotification object:self userInfo:nil];
        [(id)delegate textStorageDidProcessEditing:note];
    }
    [self _notifyEdited:mask range:range changeInLength:delta invalidatedRange:_editedRange];
}

- (NSRange)_rangeByEstimatingAttributeFixingForRange:(NSRange)range {
    NSString *str = [self string];
    SEL sel = sel_registerName("paragraphRangeForRange:");
    if (str && [str respondsToSelector:sel])
        return ((NSRange (*)(id, SEL, NSRange))objc_msgSend)(str, sel, range);
    return range;
}

- (BOOL)_uif_concreteFixesAttributesLazily {
    if (_pendingInvalidatedRange.location == NSNotFound && _editedRange.location != NSNotFound)
        return (_editedRange.length & ~(NSUInteger)0xffffUL) != 0;
    return YES;
}

- (BOOL)fixesAttributesLazily {
    return NO;
}

- (BOOL)ensuresFixingAttributes {
    return _ensuresFixingAttributes;
}

- (void)setEnsuresFixingAttributes:(BOOL)value {
    _ensuresFixingAttributes = value;
}

- (BOOL)ensuresFixingFontAttributes {
    return _ensuresFixingFontAttributes;
}

- (void)setEnsuresFixingFontAttributes:(BOOL)value {
    _ensuresFixingFontAttributes = value;
}

- (BOOL)_forceFixAttributes {
    return _forceFixAttributes;
}

- (void)_setForceFixAttributes:(BOOL)value {
    _forceFixAttributes = value;
}

- (BOOL)_attributeFixingInProgress {
    return _attributeFixingInProgress;
}

- (void)_setAttributeFixingInProgress:(BOOL)value {
    _attributeFixingInProgress = value;
}

- (BOOL)_shouldSetOriginalFontAttribute {
    return _shouldSetOriginalFontAttribute;
}

- (void)_setShouldSetOriginalFontAttribute:(BOOL)value {
    _shouldSetOriginalFontAttribute = value;
}

- (BOOL)_usesSimpleTextEffects {
    return _usesSimpleTextEffects;
}

- (void)_setUsesSimpleTextEffects:(BOOL)value {
    _usesSimpleTextEffects = value;
}

- (BOOL)_isSwiftAttributedString {
    return _isSwiftAttributedString;
}

- (void)set_isSwiftAttributedString:(BOOL)value {
    _isSwiftAttributedString = value;
}

- (BOOL)_isEditing {
    return _editingCount != 0 || _inProcessEditing;
}

- (void)setTextStorageObserver:(nullable id)observer {
    _textStorageObserver = observer;
}

- (nullable id)textStorageObserver {
    return _textStorageObserver;
}

- (void)setTextStorageController:(nullable id)controller {
    [self setTextStorageObserver:controller];
}

- (nullable id)textStorageController {
    return _textStorageObserver;
}

- (BOOL)_shouldFixFontAttributes {
    if (!_ensuresFixingAttributes)
        return NO;
    if (!_ensuresFixingFontAttributes) {
        if ([_layoutManagers count] == 0)
            return _textStorageObserver == nil;
    }
    return YES;
}

- (NSRange)invalidatedRange {
    return _editedRange;
}

- (void)invalidateAttributesInRange:(NSRange)range {
    BOOL lazy = [self fixesAttributesLazily];
    if (!lazy && _ensuresFixingAttributes) {
        [self _fixAttributesInRange:range];
        return;
    }
    if (_pendingInvalidatedRange.location == NSNotFound) {
        _pendingInvalidatedRange = range;
    } else {
        NSUInteger start = UIF_MIN(_pendingInvalidatedRange.location, range.location);
        NSUInteger end = UIF_MAX(NSMaxRange(_pendingInvalidatedRange), NSMaxRange(range));
        _pendingInvalidatedRange = NSMakeRange(start, end - start);
    }
    if ([self _isEditing] && _editedRange.location != NSNotFound)
        _editedRange = [self _rangeByEstimatingAttributeFixingForRange:_editedRange];
}

- (void)ensureAttributesAreFixedInRange:(NSRange)range {
    if (_pendingInvalidatedRange.location == NSNotFound)
        return;
    NSUInteger start = UIF_MAX(_pendingInvalidatedRange.location, range.location);
    NSUInteger end = UIF_MIN(NSMaxRange(_pendingInvalidatedRange), NSMaxRange(range));
    if (start >= end)
        return;
    NSRange fixRange = NSMakeRange(start, end - start);
    NSRange oldEdited = _editedRange;
    NSRange oldPending = _pendingInvalidatedRange;
    NSInteger oldDelta = _changeInLength;
    NSTextStorageEditActions oldMask = _editedMask;
    _editedRange = fixRange;
    _changeInLength = 0;
    if (fixRange.location <= _pendingInvalidatedRange.location) {
        if (fixRange.length == _pendingInvalidatedRange.length) {
            _pendingInvalidatedRange = NSMakeRange(NSNotFound, 0);
        } else {
            _pendingInvalidatedRange.location += fixRange.length;
            _pendingInvalidatedRange.length -= fixRange.length;
        }
    } else {
        _pendingInvalidatedRange.length = fixRange.location - _pendingInvalidatedRange.location;
    }
    BOOL oldForce = _forceFixAttributes;
    _forceFixAttributes = NO;
    [self _fixAttributesInRange:fixRange];
    _forceFixAttributes = oldForce;
    _editedRange = oldEdited;
    _pendingInvalidatedRange = oldPending;
    _changeInLength = oldDelta;
    _editedMask = oldMask;
}

- (void)_fixAttributesInRange:(NSRange)range {
    BOOL shouldFix = [self _shouldFixFontAttributes];
    if (!shouldFix)
        _fontFixingDisabledCount++;
    [self fixAttributesInRange:range];
    if (!shouldFix)
        _fontFixingDisabledCount--;
}

- (void)fixAttributesInRange:(NSRange)range {
    [self fixFontAttributeInRange:range];
    [self fixGlyphInfoAttributeInRange:range];
}

- (void)fixFontAttributeInRange:(NSRange)range {
    NSUInteger len = [_backing length];
    if (range.location >= len || range.length == 0)
        return;
    NSUInteger end = NSMaxRange(range);
    if (end > len) end = len;
    id font = _UIFDefaultTextFont();
    if (!font)
        return;
    NSUInteger pos = range.location;
    while (pos < end) {
        NSRange eff = NSMakeRange(0, 0);
        NSDictionary *attrs = [_backing attributesAtIndex:pos effectiveRange:&eff];
        NSRange inter = NSIntersectionRange(eff, NSMakeRange(range.location, end - range.location));
        if (inter.length > 0 && ![attrs objectForKey:@"NSFont"])
            [_backing addAttribute:@"NSFont" value:font range:inter];
        pos = NSMaxRange(eff);
    }
}

- (void)fixGlyphInfoAttributeInRange:(NSRange)range {
    (void)range;
}

- (void)fontSetChanged {
    [self invalidateAttributesInRange:NSMakeRange(0, [self length])];
}

- (void)_notifyEdited:(NSTextStorageEditActions)editedMask
                range:(NSRange)range
       changeInLength:(NSInteger)delta
    invalidatedRange:(NSRange)invalidatedRange {
    NSArray *managers = [_layoutManagers copy];
    for (NSInteger i = (NSInteger)[managers count] - 1; i >= 0; i--) {
        id lm = [managers objectAtIndex:(NSUInteger)i];
        SEL sel = sel_registerName("processEditingForTextStorage:edited:range:changeInLength:invalidatedRange:");
        if ([lm respondsToSelector:sel])
            ((void (*)(id, SEL, id, NSUInteger, NSRange, NSInteger, NSRange))objc_msgSend)(lm, sel, self, (NSUInteger)editedMask, range, delta, invalidatedRange);
    }
    id observer = _textStorageObserver;
    if (observer) {
        SEL sel = sel_registerName("processEditingForTextStorage:edited:range:changeInLength:invalidatedRange:");
        if ([observer respondsToSelector:sel])
            ((void (*)(id, SEL, id, NSUInteger, NSRange, NSInteger, NSRange))objc_msgSend)(observer, sel, self, (NSUInteger)editedMask, range, delta, invalidatedRange);
    }
}

- (void)coordinateReading:(void (^)(NSTextStorage *storage))block {
    if (block)
        block(self);
}

- (void)coordinateEditing:(void (^)(NSTextStorage *storage))block {
    [self beginEditing];
    if (block)
        block(self);
    [self endEditing];
}

- (NSAttributedString *)_nsAttributedStringFromRange:(NSRange)range {
    return [self attributedSubstringFromRange:range];
}

- (nullable id)_editingTracker {
    return _editingTracker;
}

- (void)beginEditTrackingForContextRange:(NSRange)range {
    (void)range;
}

- (NSRange)endEditTracking {
    return NSMakeRange(NSNotFound, 0);
}

- (id)cuiCatalog {
    return nil;
}

- (id)cuiStyleEffects {
    return nil;
}

- (void)dealloc {
    for (id lm in [_layoutManagers copy]) {
        SEL getSel = sel_registerName("textStorage");
        if ([lm respondsToSelector:getSel]) {
            id lmStorage = ((id (*)(id, SEL))objc_msgSend)(lm, getSel);
            if (lmStorage == self && [lm respondsToSelector:@selector(setTextStorage:)])
                ((void (*)(id, SEL, id))objc_msgSend)(lm, @selector(setTextStorage:), nil);
        } else if ([lm respondsToSelector:@selector(setTextStorage:)]) {
            ((void (*)(id, SEL, id))objc_msgSend)(lm, @selector(setTextStorage:), nil);
        }
    }
    _textStorageObserver = nil;
    _delegate = nil;
}

@end

@implementation NSConcreteTextStorage

- (BOOL)fixesAttributesLazily {
    return [self _uif_concreteFixesAttributesLazily];
}

- (Class)classForCoder {
    return [NSTextStorage class];
}

- (void)replaceCharactersInRange:(NSRange)range withString:(NSString *)str {
    [self beginEditing];
    [super replaceCharactersInRange:range withString:str];
    [self endEditing];
}

- (void)replaceCharactersInRange:(NSRange)range withAttributedString:(NSAttributedString *)attrString {
    [self beginEditing];
    [super replaceCharactersInRange:range withAttributedString:attrString];
    [self endEditing];
}

- (void)setAttributes:(nullable NSDictionary *)attrs range:(NSRange)range {
    [self beginEditing];
    [super setAttributes:attrs range:range];
    [self endEditing];
}

- (void)addAttribute:(NSString *)name value:(id)value range:(NSRange)range {
    [self beginEditing];
    [super addAttribute:name value:value range:range];
    [self endEditing];
}

- (void)addAttributes:(NSDictionary *)attrs range:(NSRange)range {
    [self beginEditing];
    [super addAttributes:attrs range:range];
    [self endEditing];
}

- (void)removeAttribute:(NSString *)name range:(NSRange)range {
    [self beginEditing];
    [super removeAttribute:name range:range];
    [self endEditing];
}

@end

/* ========================================================================= */
/* NSTextContainer                                                           */
/* ========================================================================= */

typedef struct {
    CGFloat top;
    CGFloat left;
    CGFloat bottom;
    CGFloat right;
} _UIFTextContainerInsets;

typedef struct {
    CGFloat bandMinY;
    CGFloat bandMaxY;
    CGFloat minX;
    CGFloat maxX;
    BOOL hasPoint;
    CGPoint current;
    CGPoint subpathStart;
} _UIFPathBandScan;

static void _UIFPathScanAddX(_UIFPathBandScan *scan, CGFloat x) {
    if (!scan->hasPoint) {
        scan->minX = x;
        scan->maxX = x;
        scan->hasPoint = YES;
    } else {
        if (x < scan->minX) scan->minX = x;
        if (x > scan->maxX) scan->maxX = x;
    }
}

static void _UIFPathScanAddSegment(_UIFPathBandScan *scan, CGPoint a, CGPoint b) {
    CGFloat lo = scan->bandMinY;
    CGFloat hi = scan->bandMaxY;
    if ((a.y < lo && b.y < lo) || (a.y > hi && b.y > hi))
        return;
    if (a.y >= lo && a.y <= hi)
        _UIFPathScanAddX(scan, a.x);
    if (b.y >= lo && b.y <= hi)
        _UIFPathScanAddX(scan, b.x);
    if (a.y != b.y) {
        if ((a.y - lo) * (b.y - lo) < 0.0) {
            CGFloat t = (lo - a.y) / (b.y - a.y);
            _UIFPathScanAddX(scan, a.x + (b.x - a.x) * t);
        }
        if ((a.y - hi) * (b.y - hi) < 0.0) {
            CGFloat t = (hi - a.y) / (b.y - a.y);
            _UIFPathScanAddX(scan, a.x + (b.x - a.x) * t);
        }
    }
}

static void _UIFPathScanAddQuad(_UIFPathBandScan *scan, CGPoint p0, CGPoint c, CGPoint p1) {
    CGPoint prev = p0;
    for (NSUInteger i = 1; i <= 32; i++) {
        CGFloat t = (CGFloat)i / 32.0;
        CGFloat mt = 1.0 - t;
        CGPoint pt = {
            mt * mt * p0.x + 2.0 * mt * t * c.x + t * t * p1.x,
            mt * mt * p0.y + 2.0 * mt * t * c.y + t * t * p1.y
        };
        _UIFPathScanAddSegment(scan, prev, pt);
        prev = pt;
    }
}

static void _UIFPathScanAddCubic(_UIFPathBandScan *scan, CGPoint p0, CGPoint c1, CGPoint c2, CGPoint p1) {
    CGPoint prev = p0;
    for (NSUInteger i = 1; i <= 64; i++) {
        CGFloat t = (CGFloat)i / 64.0;
        CGFloat mt = 1.0 - t;
        CGFloat a = mt * mt * mt;
        CGFloat b = 3.0 * mt * mt * t;
        CGFloat c = 3.0 * mt * t * t;
        CGFloat d = t * t * t;
        CGPoint pt = {
            a * p0.x + b * c1.x + c * c2.x + d * p1.x,
            a * p0.y + b * c1.y + c * c2.y + d * p1.y
        };
        _UIFPathScanAddSegment(scan, prev, pt);
        prev = pt;
    }
}

static void _UIFPathScanApply(void *info, const CGPathElement *element) {
    _UIFPathBandScan *scan = (_UIFPathBandScan *)info;
    const CGPoint *p = element->points;
    switch (element->type) {
        case kCGPathElementMoveToPoint:
            scan->current = p[0];
            scan->subpathStart = p[0];
            break;
        case kCGPathElementAddLineToPoint:
            _UIFPathScanAddSegment(scan, scan->current, p[0]);
            scan->current = p[0];
            break;
        case kCGPathElementAddQuadCurveToPoint:
            _UIFPathScanAddQuad(scan, scan->current, p[0], p[1]);
            scan->current = p[1];
            break;
        case kCGPathElementAddCurveToPoint:
            _UIFPathScanAddCubic(scan, scan->current, p[0], p[1], p[2]);
            scan->current = p[2];
            break;
        case kCGPathElementCloseSubpath:
            _UIFPathScanAddSegment(scan, scan->current, scan->subpathStart);
            scan->current = scan->subpathStart;
            break;
    }
}

static BOOL _UIFPathHorizontalExtentInBand(id pathObject, CGFloat minY, CGFloat maxY, CGFloat *outMinX, CGFloat *outMaxX) {
    if (!pathObject)
        return NO;
    SEL cgPathSel = sel_registerName("CGPath");
    if (![pathObject respondsToSelector:cgPathSel])
        return NO;
    CGPathRef path = ((CGPathRef (*)(id, SEL))objc_msgSend)(pathObject, cgPathSel);
    if (!path)
        return NO;
    CGRect pathBounds = CGPathGetBoundingBox(path);
    if (CGRectGetMinY(pathBounds) >= maxY || CGRectGetMaxY(pathBounds) <= minY)
        return NO;
    CGPathRef flattened = CGPathCreateCopyByFlattening(path, 0.5);
    CGPathRef scanPath = flattened ? flattened : path;
    _UIFPathBandScan scan;
    memset(&scan, 0, sizeof(scan));
    scan.bandMinY = minY;
    scan.bandMaxY = maxY;
    CGPathApply(scanPath, &scan, _UIFPathScanApply);
    if (flattened)
        CGPathRelease(flattened);
    if (!scan.hasPoint)
        return NO;
    *outMinX = scan.minX;
    *outMaxX = scan.maxX;
    return YES;
}

static CGRect _UIFIntersectionRect(CGRect proposed, NSSize container) {
    CGFloat x = proposed.origin.x;
    CGFloat y = proposed.origin.y;
    CGFloat w = proposed.size.width;
    CGFloat h = proposed.size.height;
    BOOL widthConstrained = (container.width > 0.0 && container.width < 1e7);
    BOOL heightConstrained = (container.height > 0.0 && container.height < 1e7);
    if (w <= 0.0 || h <= 0.0)
        return proposed;
    if (widthConstrained) {
        if (x < 0.0) {
            w += x;
            if (w < 0.0) w = 0.0;
            x = 0.0;
        }
        CGFloat available = container.width - x;
        if (available < 0.0) available = 0.0;
        if (w > available) w = available;
    }
    if (heightConstrained) {
        if (y < 0.0)
            y = 0.0;
        if (y + h > container.height)
            return CGRectZero;
    }
    return CGRectMake(x, y, w, h);
}

@implementation NSTextContainer {
@protected
    __unsafe_unretained NSLayoutManager *_layoutManager;
    __unsafe_unretained id _textView;
    NSSize _size;
    CGFloat _lineFragmentPadding;
    NSUInteger _maximumNumberOfLines;
    NSLineBreakMode _lineBreakMode;
    BOOL _widthTracksTextView;
    BOOL _heightTracksTextView;
    unsigned short _flags;
    __weak NSTextLayoutManager *_textLayoutManager;
    NSArray *_exclusionPaths;
    CGFloat _minimumLineFragmentWidth;
    NSTextLayoutOrientation _layoutOrientation;
    NSDictionary *_attributesForExtraLineFragment;
    NSInteger _frameworkContext;
    id _viewportLayoutController;
}

+ (void)initialize {
    if (self == [NSTextContainer class])
        [self setVersion:1];
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)_commonInit {
    _layoutManager = nil;
    _textView = nil;
    _size = NSMakeSize(0.0, 0.0);
    _lineFragmentPadding = 5.0;
    _maximumNumberOfLines = 0;
    _lineBreakMode = NSLineBreakByWordWrapping;
    _flags = 0;
    _widthTracksTextView = NO;
    _heightTracksTextView = NO;
    SEL oldSel = @selector(lineFragmentRectForProposedRect:sweepDirection:movementDirection:remainingRect:);
    IMP baseOld = [[NSTextContainer class] instanceMethodForSelector:oldSel];
    if ([self methodForSelector:oldSel] != baseOld)
        _flags |= (1u << 7);
    _textLayoutManager = nil;
    _exclusionPaths = nil;
    _minimumLineFragmentWidth = 15.0;
    _layoutOrientation = NSTextLayoutOrientationHorizontal;
    _attributesForExtraLineFragment = nil;
    _frameworkContext = 2;
    _viewportLayoutController = nil;
}

- (instancetype)init {
    return [self initWithSize:NSMakeSize(1e7, 1e7)];
}

- (instancetype)initWithSize:(NSSize)size {
    self = [super init];
    if (self) {
        [self _commonInit];
        _size = size;
    }
    return self;
}

- (instancetype)initWithContainerSize:(NSSize)aContainerSize {
    return [self initWithSize:aContainerSize];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSInternalInconsistencyException
                    format:@"%@ *** NSTextContainer does not support non-keyed coding.", methodName];
    }
    self = [super init];
    if (!self) return nil;
    [self _commonInit];
    _size = NSMakeSize(1e7, 1e7);
    int flags = [coder decodeIntForKey:@"NSTCFlags"];
    if ([coder containsValueForKey:@"NSWidth"])
        _size.width = (CGFloat)[coder decodeDoubleForKey:@"NSWidth"];
    if ([coder containsValueForKey:@"NSHeight"])
        _size.height = (CGFloat)[coder decodeDoubleForKey:@"NSHeight"];
    if ([coder containsValueForKey:@"NSPadding"])
        _lineFragmentPadding = (CGFloat)[coder decodeDoubleForKey:@"NSPadding"];
    double minWidth = 0.0;
    if ([coder containsValueForKey:@"NSMinWidth"])
        minWidth = [coder decodeDoubleForKey:@"NSMinWidth"];
    _minimumLineFragmentWidth = (CGFloat)minWidth;
    [self setWidthTracksTextView:(flags & 1) != 0];
    [self setHeightTracksTextView:(flags & 2) != 0];
    id tv = [coder decodeObjectForKey:@"NSTextView"];
    [self setTextView:tv];
    id lm = [coder decodeObjectOfClass:[NSLayoutManager class] forKey:@"NSLayoutManager"];
    _layoutManager = (NSLayoutManager *)lm;
    id tlm = [coder decodeObjectOfClass:[NSTextLayoutManager class] forKey:@"NSTextLayoutManager"];
    [self setTextLayoutManager:tlm];
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSInternalInconsistencyException
                    format:@"%@ *** NSTextContainer does not support non-keyed coding.", methodName];
    }
    [coder encodeObject:_layoutManager forKey:@"NSLayoutManager"];
    [coder encodeObject:_textLayoutManager forKey:@"NSTextLayoutManager"];
    [coder encodeObject:_textView forKey:@"NSTextView"];
    if (_size.width > 0.0 && _size.width < 1e7)
        [coder encodeDouble:_size.width forKey:@"NSWidth"];
    if (_size.height > 0.0 && _size.height < 1e7)
        [coder encodeDouble:_size.height forKey:@"NSHeight"];
    if (_lineFragmentPadding != 5.0)
        [coder encodeDouble:_lineFragmentPadding forKey:@"NSPadding"];
    if (_minimumLineFragmentWidth != 0.0)
        [coder encodeDouble:_minimumLineFragmentWidth forKey:@"NSMinWidth"];
    [coder encodeInt:(int)(_flags & 3) forKey:@"NSTCFlags"];
}

- (id)copyWithZone:(nullable NSZone *)zone {
    NSTextContainer *copy = [[[self class] allocWithZone:zone] initWithSize:[self size]];
    [copy setExclusionPaths:[self exclusionPaths]];
    [copy setLineBreakMode:[self lineBreakMode]];
    [copy setLineFragmentPadding:[self lineFragmentPadding]];
    [copy setMaximumNumberOfLines:[self maximumNumberOfLines]];
    [copy setWidthTracksTextView:[self widthTracksTextView]];
    [copy setHeightTracksTextView:[self heightTracksTextView]];
    return copy;
}

- (void)dealloc {
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    id tv = _textView;
    if (tv && [tv respondsToSelector:@selector(setTextContainer:)])
        ((void (*)(id, SEL, id))objc_msgSend)(tv, @selector(setTextContainer:), nil);
    _textView = nil;
    [self setTextLayoutManager:nil];
}

- (NSSize)size {
    return _size;
}

- (NSSize)containerSize {
    return [self size];
}

- (void)setContainerSize:(NSSize)aContainerSize {
    [self setSize:aContainerSize];
}

- (void)setSize:(NSSize)size {
    if (NSEqualSizes(_size, size))
        return;
    NSSize oldSize = _size;
    id tlm = _textLayoutManager;
    __unsafe_unretained NSLayoutManager *lm = (tlm == nil) ? _layoutManager : nil;
    _size = size;
    _exclusionPaths = nil;
    if (lm) {
        if ([lm respondsToSelector:@selector(textContainerChangedGeometry:)])
            [lm textContainerChangedGeometry:self];
    }
    if (tlm) {
        if ([tlm respondsToSelector:@selector(textContainerChangedGeometry:)])
            [tlm textContainerChangedGeometry:self];
    }
    if (_frameworkContext == 2 && _textView != nil) {
        id tv = _textView;
        NSRect frame = ((NSRect (*)(id, SEL))objc_msgSend)(tv, @selector(frame));
        if ([tv respondsToSelector:@selector(setFrameSize:)])
            ((void (*)(id, SEL, NSSize))objc_msgSend)(tv, @selector(setFrameSize:), frame.size);
    }
    id lmObject = (id)lm;
    if (lmObject && [lmObject respondsToSelector:@selector(delegate)]) {
        id delegate = ((id (*)(id, SEL))objc_msgSend)(lmObject, @selector(delegate));
        SEL sel = @selector(layoutManager:textContainer:didChangeGeometryFromSize:);
        if (delegate && [delegate respondsToSelector:sel])
            ((void (*)(id, SEL, id, id, NSSize))objc_msgSend)(delegate, sel, lmObject, self, oldSize);
    }
}

- (CGFloat)lineFragmentPadding {
    return _lineFragmentPadding;
}

- (void)setLineFragmentPadding:(CGFloat)lineFragmentPadding {
    if (_lineFragmentPadding == lineFragmentPadding)
        return;
    _lineFragmentPadding = lineFragmentPadding;
    id target = _textLayoutManager ? (id)_textLayoutManager : (id)_layoutManager;
    if ([target respondsToSelector:@selector(textContainerChangedGeometry:)])
        ((void (*)(id, SEL, id))objc_msgSend)(target, @selector(textContainerChangedGeometry:), self);
}

- (NSUInteger)maximumNumberOfLines {
    return _maximumNumberOfLines;
}

- (void)setMaximumNumberOfLines:(NSUInteger)maximumNumberOfLines {
    if (_maximumNumberOfLines == maximumNumberOfLines)
        return;
    _maximumNumberOfLines = maximumNumberOfLines;
    id target = _textLayoutManager ? (id)_textLayoutManager : (id)_layoutManager;
    if ([target respondsToSelector:@selector(textContainerChangedGeometry:)])
        ((void (*)(id, SEL, id))objc_msgSend)(target, @selector(textContainerChangedGeometry:), self);
}

- (NSLineBreakMode)lineBreakMode {
    return (NSLineBreakMode)((_flags >> 3) & 0x0f);
}

- (void)setLineBreakMode:(NSLineBreakMode)lineBreakMode {
    if ((NSUInteger)[self lineBreakMode] == (NSUInteger)lineBreakMode)
        return;
    id tlm = _textLayoutManager;
    __unsafe_unretained NSLayoutManager *lm = (tlm == nil) ? _layoutManager : nil;
    unsigned short bits = 0;
    if ((NSUInteger)lineBreakMode < 6)
        bits = (unsigned short)(((NSUInteger)lineBreakMode & 0x0f) << 3);
    _flags = (unsigned short)((_flags & 0xff87) | bits);
    if (tlm) {
        if ([tlm respondsToSelector:@selector(textContainerChangedGeometry:)])
            [tlm textContainerChangedGeometry:self];
        return;
    }
    if (lm) {
        NSTextStorage *ts = lm.textStorage;
        if (ts.length != 0) {
            id tv = [lm textContainerForGlyphAtIndex:0 effectiveRange:NULL];
            if (tv != self)
                tv = nil;
            if (tv == nil) {
                NSArray *containers = lm.textContainers;
                NSUInteger count = [containers count];
                NSUInteger location = 0;
                for (NSUInteger i = 0; i < count; i++) {
                    NSRange effective = NSMakeRange(0, 0);
                    NSTextContainer *found = [lm textContainerForGlyphAtIndex:location effectiveRange:&effective];
                    if (found == self) {
                        tv = found;
                        break;
                    }
                    location += effective.length;
                    if (effective.length == 0)
                        break;
                }
            }
            if (tv && [tv respondsToSelector:@selector(setNeedsDisplayInRect:avoidAdditionalLayout:)]) {
                NSRect bounds = ((NSRect (*)(id, SEL))objc_msgSend)(tv, @selector(bounds));
                ((void (*)(id, SEL, NSRect, BOOL))objc_msgSend)(tv, @selector(setNeedsDisplayInRect:avoidAdditionalLayout:), bounds, NO);
            }
        }
        if ([lm respondsToSelector:@selector(textContainerChangedGeometry:)])
            [lm textContainerChangedGeometry:self];
    }
}

- (BOOL)widthTracksTextView {
    return (_flags & 1) != 0;
}

- (void)setWidthTracksTextView:(BOOL)widthTracksTextView {
    _widthTracksTextView = widthTracksTextView;
    if (widthTracksTextView)
        _flags |= 1;
    else
        _flags &= (unsigned short)~1;
    [self _setContainerObservesTextViewFrameChanges:(widthTracksTextView || (_flags & 2) != 0)];
}

- (BOOL)heightTracksTextView {
    return (_flags & 2) != 0;
}

- (void)setHeightTracksTextView:(BOOL)heightTracksTextView {
    _heightTracksTextView = heightTracksTextView;
    if (heightTracksTextView)
        _flags |= 2;
    else
        _flags &= (unsigned short)~2;
    [self _setContainerObservesTextViewFrameChanges:((_flags & 1) != 0 || heightTracksTextView)];
}

- (BOOL)isSimpleRectangularTextContainer {
    SEL sel = @selector(lineFragmentRectForProposedRect:atIndex:writingDirection:remainingRect:);
    IMP baseImp = [[NSTextContainer class] instanceMethodForSelector:sel];
    if ([self methodForSelector:sel] != baseImp)
        return NO;
    if ((_flags >> 7) & 1)
        return NO;
    if ([[self exclusionPaths] count] != 0)
        return NO;
    if (_maximumNumberOfLines == 0)
        return YES;
    return _textLayoutManager != nil;
}

- (NSArray *)exclusionPaths {
    return _exclusionPaths ?: @[];
}

- (void)setExclusionPaths:(nullable NSArray *)exclusionPaths {
    [self setExclusionPaths:exclusionPaths temporarily:NO];
}

- (void)setExclusionPaths:(nullable NSArray *)exclusionPaths temporarily:(BOOL)temporarily {
    NSArray *paths = exclusionPaths ?: @[];
    if (_exclusionPaths == paths || [_exclusionPaths isEqualToArray:paths])
        return;
    _exclusionPaths = [paths copy];
    if (temporarily)
        return;
    id tlm = _textLayoutManager;
    __unsafe_unretained NSLayoutManager *lm = (tlm == nil) ? _layoutManager : nil;
    if (tlm) {
        if ([tlm respondsToSelector:@selector(textContainerChangedGeometry:)])
            [tlm textContainerChangedGeometry:self];
        return;
    }
    if (lm) {
        if ([lm respondsToSelector:@selector(textContainerChangedGeometry:)])
            [lm textContainerChangedGeometry:self];
    }
}

- (BOOL)_textViewAllowsMigratingToLayoutManager {
    return NO;
}

- (NSLayoutManager *)layoutManager {
    if (_frameworkContext == 2 && _textView != nil) {
        id tc = ((id (*)(id, SEL))objc_msgSend)(_textView, @selector(textContainer));
        if (tc == self && [_textView respondsToSelector:sel_registerName("_downgradeToLayoutManagerIfNeeded")]) {
            ((void (*)(id, SEL))objc_msgSend)(_textView, sel_registerName("_downgradeToLayoutManagerIfNeeded"));
        }
    }
    return _layoutManager;
}

- (void)setLayoutManager:(nullable NSLayoutManager *)layoutManager {
    if ([self _textViewAllowsMigratingToLayoutManager]) {
        id tv = _textView;
        SEL sel = sel_registerName("reconfigureWithLayoutManager:triggeredBySelector:");
        if ([tv respondsToSelector:sel])
            ((void (*)(id, SEL, id, SEL))objc_msgSend)(tv, sel, layoutManager, _cmd);
    }
    _layoutManager = layoutManager;
    if (layoutManager == nil) {
        _frameworkContext = 2;
    } else {
        _frameworkContext = 2;
        _textLayoutManager = nil;
    }
    id tv = _textView;
    if (tv) {
        id tc = ((id (*)(id, SEL))objc_msgSend)(tv, @selector(textContainer));
        if (tc == self && [tv respondsToSelector:@selector(setTextContainer:)])
            ((void (*)(id, SEL, id))objc_msgSend)(tv, @selector(setTextContainer:), self);
    }
}

- (NSTextLayoutManager *)textLayoutManager {
    return _textLayoutManager;
}

- (void)setTextLayoutManager:(nullable NSTextLayoutManager *)textLayoutManager {
    if (_textLayoutManager == textLayoutManager)
        return;
    _textLayoutManager = textLayoutManager;
    if (textLayoutManager == nil) {
        _frameworkContext = 2;
    } else {
        SEL ctxSel = @selector(applicationFrameworkContext);
        if ([textLayoutManager respondsToSelector:ctxSel])
            _frameworkContext = ((NSInteger (*)(id, SEL))objc_msgSend)(textLayoutManager, ctxSel);
        else
            _frameworkContext = 2;
        _layoutManager = nil;
    }
    _viewportLayoutController = nil;
    id tv = _textView;
    if (tv) {
        id tc = ((id (*)(id, SEL))objc_msgSend)(tv, @selector(textContainer));
        if (tc == self && [tv respondsToSelector:@selector(setTextContainer:)])
            ((void (*)(id, SEL, id))objc_msgSend)(tv, @selector(setTextContainer:), self);
    }
}

- (void)replaceLayoutManager:(NSLayoutManager *)newLayoutManager {
    if (newLayoutManager == nil) {
        [NSException raise:NSInvalidArgumentException
                    format:@"%@", NSStringFromSelector(_cmd)];
    }
    if (_layoutManager != nil) {
        NSLayoutManager *old = _layoutManager;
        NSTextStorage *storage = old.textStorage;
        NSArray *containers = old.textContainers;
        NSUInteger count = [containers count];
        if (storage) {
            [storage removeLayoutManager:old];
            [storage addLayoutManager:newLayoutManager];
        }
        for (NSUInteger i = 0; i < count; i++)
            [old removeTextContainerAtIndex:0];
        for (NSUInteger i = 0; i < count; i++)
            [newLayoutManager addTextContainer:[containers objectAtIndex:i]];
        return;
    }
    if (_textLayoutManager == nil) {
        [newLayoutManager addTextContainer:self];
        return;
    }
    [self setTextLayoutManager:nil];
    [newLayoutManager addTextContainer:self];
}

- (void)setTextView:(nullable id)textView {
    id oldTV = _textView;
    if (oldTV != nil && (_flags & 4) != 0) {
        [[NSNotificationCenter defaultCenter] removeObserver:self
                                                        name:@"NSViewFrameDidChangeNotification"
                                                      object:oldTV];
    }
    if (oldTV && oldTV != textView && [oldTV respondsToSelector:@selector(setTextContainer:)])
        ((void (*)(id, SEL, id))objc_msgSend)(oldTV, @selector(setTextContainer:), nil);
    if (textView && [textView respondsToSelector:@selector(setTextContainer:)])
        ((void (*)(id, SEL, id))objc_msgSend)(textView, @selector(setTextContainer:), self);
    _textView = textView;
    if (textView && [textView respondsToSelector:@selector(setTextContainer:)])
        ((void (*)(id, SEL, id))objc_msgSend)(textView, @selector(setTextContainer:), self);
    if (_textView != nil && (_flags & 4) != 0) {
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(_containerTextViewFrameChanged:)
                                                     name:@"NSViewFrameDidChangeNotification"
                                                   object:_textView];
    }
    if (_layoutManager && [_layoutManager respondsToSelector:@selector(textContainerChangedTextView:)])
        [_layoutManager textContainerChangedTextView:self];
    if (_textView != nil)
        [self _resizeAccordingToTextView:_textView];
}

- (void)_edenSetBridgeTextView:(nullable id)textView {
    _textView = textView;
}

- (id)textView {
    return _textView;
}

- (NSTextLayoutOrientation)layoutOrientation {
    id tv = _textView;
    if (tv && [tv respondsToSelector:@selector(layoutOrientation)])
        return (NSTextLayoutOrientation)((NSInteger (*)(id, SEL))objc_msgSend)(tv, @selector(layoutOrientation));
    return _layoutOrientation;
}

- (void)setLayoutOrientation:(NSTextLayoutOrientation)orientation {
    id tv = _textView;
    if (tv && [tv respondsToSelector:@selector(setLayoutOrientation:)]) {
        ((void (*)(id, SEL, NSInteger))objc_msgSend)(tv, @selector(setLayoutOrientation:), (NSInteger)orientation);
        return;
    }
    _layoutOrientation = orientation;
}

- (BOOL)_hasLayoutManager:(nullable NSLayoutManager *)layoutManager {
    return _layoutManager == layoutManager;
}

- (BOOL)_containerObservesTextViewFrameChanges {
    if (_frameworkContext != 2)
        return NO;
    return (_flags & 4) != 0;
}

- (void)_setContainerObservesTextViewFrameChanges:(BOOL)observes {
    if (_frameworkContext != 2)
        return;
    BOOL current = (_flags & 4) != 0;
    if (current == observes)
        return;
    if (observes)
        _flags |= 4;
    else
        _flags &= (unsigned short)~4;
    id tv = _textView;
    if (!tv)
        return;
    if (observes) {
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(_containerTextViewFrameChanged:)
                                                     name:@"NSViewFrameDidChangeNotification"
                                                   object:tv];
    } else {
        [[NSNotificationCenter defaultCenter] removeObserver:self
                                                        name:@"NSViewFrameDidChangeNotification"
                                                      object:tv];
    }
}

- (void)_containerTextViewFrameChanged:(nullable NSNotification *)notification {
    (void)notification;
    if (_frameworkContext == 2 && _textView != nil)
        [self _resizeAccordingToTextView:_textView];
}

- (void)_resizeAccordingToTextView:(nullable id)textView {
    if ((_flags & 3) == 0 || textView == nil)
        return;
    NSRect bounds = ((NSRect (*)(id, SEL))objc_msgSend)(textView, @selector(bounds));
    _UIFTextContainerInsets insets = {0.0, 0.0, 0.0, 0.0};
    if ([textView respondsToSelector:@selector(textContainerInsets)]) {
        insets = ((_UIFTextContainerInsets (*)(id, SEL))objc_msgSend)(textView, @selector(textContainerInsets));
    } else if ([textView respondsToSelector:@selector(textContainerInset)]) {
        NSSize inset = ((NSSize (*)(id, SEL))objc_msgSend)(textView, @selector(textContainerInset));
        insets.top = inset.height;
        insets.left = inset.width;
        insets.bottom = inset.height;
        insets.right = inset.width;
    }
    NSSize newSize = _size;
    if ((_flags & 1) != 0)
        newSize.width = bounds.size.width - (insets.left + insets.right);
    if ((_flags & 2) != 0)
        newSize.height = bounds.size.height - (insets.top + insets.bottom);
    [self setSize:newSize];
}

- (void)_invalidateTextContainerOrigin {
    id tv = _textView;
    if (tv && [tv respondsToSelector:sel_registerName("invalidateTextContainerOrigin")])
        ((void (*)(id, SEL))objc_msgSend)(tv, sel_registerName("invalidateTextContainerOrigin"));
}

- (NSPoint)textContainerOrigin {
    id tv = _textView;
    if (tv && [tv respondsToSelector:@selector(textContainerFrameForBounds:)]) {
        NSRect bounds = ((NSRect (*)(id, SEL))objc_msgSend)(tv, @selector(bounds));
        NSRect frame = ((NSRect (*)(id, SEL, NSRect))objc_msgSend)(tv, @selector(textContainerFrameForBounds:), bounds);
        return frame.origin;
    }
    if (tv && [tv respondsToSelector:@selector(textContainerOrigin)])
        return ((NSPoint (*)(id, SEL))objc_msgSend)(tv, @selector(textContainerOrigin));
    return NSZeroPoint;
}

- (NSParagraphStyle *)defaultParagraphStyle {
    id tv = _textView;
    if (tv && [tv respondsToSelector:@selector(defaultParagraphStyle)]) {
        id style = ((id (*)(id, SEL))objc_msgSend)(tv, @selector(defaultParagraphStyle));
        if (style)
            return style;
    }
    return [NSParagraphStyle defaultParagraphStyle];
}

static NSDictionary *_UIFSharedEmptyTextAttributes(void) {
    static NSDictionary *empty = nil;
    if (empty == nil)
        empty = [[NSDictionary alloc] init];
    return empty;
}

- (NSDictionary *)selectedTextAttributes {
    id tv = _textView;
    if (tv && [tv respondsToSelector:@selector(selectedTextAttributes)]) {
        id attrs = ((id (*)(id, SEL))objc_msgSend)(tv, @selector(selectedTextAttributes));
        if (attrs)
            return attrs;
    }
    return _UIFSharedEmptyTextAttributes();
}

- (NSDictionary *)linkTextAttributes {
    id tv = _textView;
    if (tv && [tv respondsToSelector:@selector(linkTextAttributes)])
        return ((id (*)(id, SEL))objc_msgSend)(tv, @selector(linkTextAttributes));
    return nil;
}

- (NSDictionary *)textHighlightRenderingAttributesForAttributes:(NSDictionary *)attributes {
    id tv = _textView;
    if (tv && [tv respondsToSelector:@selector(textHighlightRenderingAttributesForAttributes:)])
        return ((id (*)(id, SEL, id))objc_msgSend)(tv, @selector(textHighlightRenderingAttributesForAttributes:), attributes);
    return nil;
}

- (id)renderingColorForDocumentColor:(id)documentColor {
    id tv = _textView;
    if (tv && [tv respondsToSelector:@selector(renderingColorForDocumentColor:)]) {
        id color = ((id (*)(id, SEL, id))objc_msgSend)(tv, @selector(renderingColorForDocumentColor:), documentColor);
        if (color)
            return color;
    }
    return documentColor;
}

- (NSInteger)_textLength {
    id tlm = _textLayoutManager;
    if (tlm) {
        id cm = ((id (*)(id, SEL))objc_msgSend)(tlm, @selector(textContentManager));
        if (cm && [cm respondsToSelector:@selector(documentRange)] && [cm respondsToSelector:@selector(offsetFromLocation:toLocation:)]) {
            NSTextRange *docRange = ((id (*)(id, SEL))objc_msgSend)(cm, @selector(documentRange));
            if (docRange)
                return ((NSInteger (*)(id, SEL, id, id))objc_msgSend)(cm, @selector(offsetFromLocation:toLocation:), docRange.location, docRange.endLocation);
        }
        return 0;
    }
    NSLayoutManager *lm = [self layoutManager];
    if (!lm)
        return NSIntegerMax;
    return (NSInteger)lm.textStorage.length;
}

- (nullable NSDictionary *)markedTextAttributesAtCharacterIndex:(NSUInteger)characterIndex
                                                 effectiveRange:(nullable NSRangePointer)effectiveRange {
    NSRange resultRange = NSMakeRange(0, 0);
    id result = nil;
    id tv = _textView;
    if (tv && [tv respondsToSelector:@selector(markedRange)]) {
        NSRange marked = ((NSRange (*)(id, SEL))objc_msgSend)(tv, @selector(markedRange));
        if (marked.length != 0) {
            if (characterIndex < marked.location || characterIndex - marked.location >= marked.length) {
                NSInteger distance = (NSInteger)marked.location - (NSInteger)characterIndex;
                if (marked.location < characterIndex || distance == 0) {
                    NSInteger textLength = [self _textLength];
                    if (textLength != NSIntegerMax) {
                        resultRange.location = NSMaxRange(marked);
                        resultRange.length = (NSUInteger)(textLength - (NSInteger)resultRange.location);
                    }
                } else {
                    resultRange.location = characterIndex;
                    resultRange.length = (NSUInteger)distance;
                }
            } else {
                if ([tv respondsToSelector:@selector(attributedSubstringForMarkedRange)]) {
                    NSAttributedString *sub = ((id (*)(id, SEL))objc_msgSend)(tv, @selector(attributedSubstringForMarkedRange));
                    if (sub && sub.length == marked.length) {
                        NSRange effective = NSMakeRange(0, 0);
                        result = [sub attributesAtIndex:characterIndex - marked.location effectiveRange:&effective];
                        resultRange.location = effective.location + marked.location;
                        resultRange.length = effective.length;
                    }
                }
                if (result == nil) {
                    if ([tv respondsToSelector:@selector(markedTextAttributes)])
                        result = ((id (*)(id, SEL))objc_msgSend)(tv, @selector(markedTextAttributes));
                    else if ([tv respondsToSelector:@selector(markedTextStyle)])
                        result = ((id (*)(id, SEL))objc_msgSend)(tv, @selector(markedTextStyle));
                    if (result != nil)
                        resultRange = marked;
                }
            }
        }
    }
    if (effectiveRange)
        *effectiveRange = resultRange;
    return result ?: _UIFSharedEmptyTextAttributes();
}

- (NSDictionary *)attributesForExtraLineFragment {
    return _attributesForExtraLineFragment;
}

- (void)setAttributesForExtraLineFragment:(nullable NSDictionary *)attributes {
    if (_attributesForExtraLineFragment == attributes ||
        [_attributesForExtraLineFragment isEqualToDictionary:attributes])
        return;
    _attributesForExtraLineFragment = [attributes copy];
    id tlm = _textLayoutManager;
    if (tlm) {
        id tc = ((id (*)(id, SEL))objc_msgSend)(tlm, @selector(textContainer));
        if (tc == self && [tlm respondsToSelector:@selector(_invalidateTextParagraphForEmptyDocument)])
            ((void (*)(id, SEL))objc_msgSend)(tlm, @selector(_invalidateTextParagraphForEmptyDocument));
    } else if (_layoutManager && [_layoutManager respondsToSelector:@selector(textContainerChangedGeometry:)]) {
        [_layoutManager textContainerChangedGeometry:self];
    }
}

- (CGFloat)minimumLineFragmentWidth {
    return _minimumLineFragmentWidth;
}

- (void)setMinimumLineFragmentWidth:(CGFloat)minimumLineFragmentWidth {
    _minimumLineFragmentWidth = minimumLineFragmentWidth;
}

- (id)textViewportLayoutController {
    if (_viewportLayoutController == nil && _textLayoutManager != nil) {
        SEL sel = sel_registerName("_textViewportLayoutControllerForTextContainer:");
        if ([_textLayoutManager respondsToSelector:sel])
            _viewportLayoutController = ((id (*)(id, SEL, id))objc_msgSend)(_textLayoutManager, sel, self);
    }
    return _viewportLayoutController;
}

- (CGRect)lineFragmentRectForProposedRect:(CGRect)proposedRect
                                  atIndex:(NSUInteger)characterIndex
                         writingDirection:(NSWritingDirection)baseWritingDirection
                            remainingRect:(nullable CGRect *)remainingRect {
    (void)characterIndex;
    if ((_flags >> 7) & 1) {
        NSRect rem = NSZeroRect;
        NSRect result = [self lineFragmentRectForProposedRect:proposedRect
                                             sweepDirection:(baseWritingDirection != NSWritingDirectionRightToLeft ? NSLineSweepRight : NSLineSweepLeft)
                                          movementDirection:NSLineMovesDown
                                              remainingRect:&rem];
        if (remainingRect)
            *remainingRect = rem;
        return result;
    }
    CGRect rect = _UIFIntersectionRect(proposedRect, _size);
    CGRect remaining = CGRectZero;
    NSArray *paths = [self exclusionPaths];
    NSUInteger pathCount = [paths count];
    if (pathCount != 0 && rect.size.width > 0.0 && rect.size.height > 0.0) {
        CGFloat rectMinX = CGRectGetMinX(rect);
        CGFloat rectMaxX = CGRectGetMaxX(rect);
        CGFloat rectMinY = CGRectGetMinY(rect);
        CGFloat rectMaxY = CGRectGetMaxY(rect);
        BOOL rtl = (baseWritingDirection == NSWritingDirectionRightToLeft);
        CGFloat minWidth = _minimumLineFragmentWidth;
        if (minWidth < 0.0) minWidth = 0.0;
        BOOL done = NO;
        if (!rtl) {
            CGFloat cursor = rectMinX;
            while (!done && cursor < rectMaxX) {
                BOOL covered = NO;
                CGFloat coverMax = cursor;
                for (NSUInteger i = 0; i < pathCount; i++) {
                    CGFloat pMinX = 0.0, pMaxX = 0.0;
                    if (!_UIFPathHorizontalExtentInBand([paths objectAtIndex:i], rectMinY, rectMaxY, &pMinX, &pMaxX))
                        continue;
                    if (pMinX <= cursor && pMaxX > cursor) {
                        covered = YES;
                        if (pMaxX > coverMax) coverMax = pMaxX;
                    }
                }
                if (covered) {
                    cursor = coverMax;
                    continue;
                }
                CGFloat gapEnd = rectMaxX;
                CGFloat gapNextEnd = rectMaxX;
                BOOL hasPathAhead = NO;
                for (NSUInteger i = 0; i < pathCount; i++) {
                    CGFloat pMinX = 0.0, pMaxX = 0.0;
                    if (!_UIFPathHorizontalExtentInBand([paths objectAtIndex:i], rectMinY, rectMaxY, &pMinX, &pMaxX))
                        continue;
                    if (pMinX > cursor && pMinX < gapEnd) {
                        gapEnd = pMinX;
                        gapNextEnd = pMaxX;
                        hasPathAhead = YES;
                    }
                }
                CGFloat gapWidth = gapEnd - cursor;
                if (gapWidth < minWidth && gapWidth > 0.0) {
                    if (hasPathAhead) {
                        cursor = gapNextEnd;
                        continue;
                    }
                    cursor = rectMaxX;
                    break;
                }
                if (gapWidth < 0.0)
                    gapWidth = 0.0;
                rect.origin.x = cursor;
                rect.size.width = gapWidth;
                if (hasPathAhead) {
                    if (gapNextEnd < rectMaxX)
                        remaining = CGRectMake(gapNextEnd, rect.origin.y, rectMaxX - gapNextEnd, rect.size.height);
                    else
                        remaining = CGRectZero;
                }
                done = YES;
            }
        } else {
            CGFloat cursor = rectMaxX;
            while (!done && cursor > rectMinX) {
                BOOL covered = NO;
                CGFloat coverMin = cursor;
                for (NSUInteger i = 0; i < pathCount; i++) {
                    CGFloat pMinX = 0.0, pMaxX = 0.0;
                    if (!_UIFPathHorizontalExtentInBand([paths objectAtIndex:i], rectMinY, rectMaxY, &pMinX, &pMaxX))
                        continue;
                    if (pMaxX >= cursor && pMinX < cursor) {
                        covered = YES;
                        if (pMinX < coverMin) coverMin = pMinX;
                    }
                }
                if (covered) {
                    cursor = coverMin;
                    continue;
                }
                CGFloat gapStart = rectMinX;
                CGFloat gapPrevStart = rectMinX;
                BOOL hasPathBehind = NO;
                for (NSUInteger i = 0; i < pathCount; i++) {
                    CGFloat pMinX = 0.0, pMaxX = 0.0;
                    if (!_UIFPathHorizontalExtentInBand([paths objectAtIndex:i], rectMinY, rectMaxY, &pMinX, &pMaxX))
                        continue;
                    if (pMaxX < cursor && pMaxX > gapStart) {
                        gapStart = pMaxX;
                        gapPrevStart = pMinX;
                        hasPathBehind = YES;
                    }
                }
                CGFloat gapWidth = cursor - gapStart;
                if (gapWidth < minWidth && gapWidth > 0.0) {
                    if (hasPathBehind) {
                        cursor = gapPrevStart;
                        continue;
                    }
                    cursor = rectMinX;
                    break;
                }
                if (gapWidth < 0.0)
                    gapWidth = 0.0;
                rect.origin.x = gapStart;
                rect.size.width = gapWidth;
                if (hasPathBehind) {
                    CGFloat restWidth = gapPrevStart;
                    if (restWidth < 0.0) restWidth = 0.0;
                    if (restWidth > 0.0)
                        remaining = CGRectMake(0.0, rect.origin.y, restWidth, rect.size.height);
                    else
                        remaining = CGRectZero;
                }
                done = YES;
            }
        }
        if (!done)
            rect = CGRectZero;
    }
    if (remainingRect)
        *remainingRect = remaining;
    return rect;
}

- (CGRect)lineFragmentRectForProposedRect:(CGRect)proposedRect
                            remainingRect:(nullable CGRect *)remainingRect {
    return [self lineFragmentRectForProposedRect:proposedRect
                                         atIndex:0
                                writingDirection:NSWritingDirectionLeftToRight
                                   remainingRect:remainingRect];
}

- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposedRect
                           sweepDirection:(NSLineSweepDirection)sweepDirection
                        movementDirection:(NSLineMovementDirection)movementDirection
                            remainingRect:(nullable NSRectPointer)remainingRect {
    CGFloat containerWidth = _size.width;
    CGFloat containerHeight = _size.height;
    if (containerWidth <= 0.0)
        containerWidth = 1e7;
    if (containerHeight <= 0.0)
        containerHeight = 1e7;
    NSRect rect = proposedRect;
    if (movementDirection < 3) {
        if (movementDirection == NSLineMovesLeft) {
            if (containerWidth < rect.origin.x + rect.size.width)
                rect.origin.x = rect.origin.x + (containerWidth - (rect.origin.x + rect.size.width));
        } else if (movementDirection == NSLineMovesRight) {
            if (rect.origin.x < 0.0)
                rect.origin.x = 0.0;
        }
    } else if (movementDirection == NSLineMovesDown) {
        if (rect.origin.y < 0.0)
            rect.origin.y = 0.0;
    } else if (movementDirection == NSLineMovesUp) {
        if (containerHeight < rect.origin.y + rect.size.height)
            rect.origin.y = rect.origin.y + (containerWidth - (rect.origin.x + rect.size.width));
    }
    NSRect adjusted = rect;
    if (rect.origin.x < 0.0) {
        rect.size.width += rect.origin.x;
        if (rect.size.width < 0.0) rect.size.width = 0.0;
        rect.origin.x = 0.0;
    }
    if (rect.origin.y < 0.0) {
        rect.size.height += rect.origin.y;
        if (rect.size.height < 0.0) rect.size.height = 0.0;
        rect.origin.y = 0.0;
    }
    CGFloat availableWidth = containerWidth - rect.origin.x;
    if (availableWidth < 0.0) availableWidth = 0.0;
    if (rect.size.width > availableWidth)
        rect.size.width = availableWidth;
    CGFloat availableHeight = containerHeight - rect.origin.y;
    if (availableHeight < 0.0) availableHeight = 0.0;
    if (rect.size.height > availableHeight)
        rect.size.height = availableHeight;
    if (sweepDirection < 2) {
        if (rect.size.height < adjusted.size.height)
            rect = NSZeroRect;
    } else {
        if (rect.size.width < adjusted.size.width)
            rect = NSZeroRect;
    }
    if (remainingRect)
        *remainingRect = NSZeroRect;
    return rect;
}

- (BOOL)containsPoint:(NSPoint)point {
    CGFloat width = _size.width;
    CGFloat height = _size.height;
    BOOL widthLimited = (width > 0.0 && width < 1e7);
    BOOL heightLimited = (height > 0.0 && height < 1e7);
    if (widthLimited && heightLimited)
        return NSPointInRect(point, NSMakeRect(0.0, 0.0, width, height));
    if (widthLimited == heightLimited)
        return YES;
    if (widthLimited)
        return point.x < width;
    return point.y < height;
}

- (NSString *)description {
    return [NSString stringWithFormat:
        @"<%@: %p size = (%f,%f); widthTracksTextView = %@; heightTracksTextView = %@>; exclusionPaths = %p; lineBreakMode = %ld",
        NSStringFromClass([self class]), self,
        (double)_size.width, (double)_size.height,
        [self widthTracksTextView] ? @"YES" : @"NO",
        [self heightTracksTextView] ? @"YES" : @"NO",
        [self exclusionPaths], (long)_lineBreakMode];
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

@interface _UIFGlyphRecord : NSObject {
@public
    NSGlyph glyph;
    NSUInteger charIndex;
    NSGlyphInscription inscription;
    BOOL elastic;
    BOOL notShown;
    BOOL drawsOutside;
    BOOL ellipsis;
    BOOL hasLocation;
    NSPoint location;
    NSSize attachmentSize;
    NSInteger attr0;
    NSInteger attr1;
    NSInteger attr2;
    NSInteger attr5;
    unsigned char bidiLevel;
}
@end

@implementation _UIFGlyphRecord
@end

@interface _UIFTempAttrStorage : NSObject {
@public
    NSMutableArray *_items;
}
- (NSUInteger)count;
- (NSDictionary *)objectAtIndex:(NSUInteger)index effectiveRange:(NSRangePointer)range;
- (void)insertObject:(NSDictionary *)object range:(NSRange)range;
- (void)replaceObjectsInRange:(NSRange)range withObject:(NSDictionary *)object length:(NSUInteger)newLength;
@end

@implementation _UIFTempAttrStorage

- (instancetype)init {
    self = [super init];
    if (self) _items = [[NSMutableArray alloc] init];
    return self;
}

- (NSUInteger)count {
    return [_items count];
}

- (NSDictionary *)objectAtIndex:(NSUInteger)index effectiveRange:(NSRangePointer)range {
    if (index >= [_items count]) {
        if (range) *range = NSMakeRange(index, 0);
        return @{};
    }
    id obj = [_items objectAtIndex:index];
    NSUInteger start = index;
    while (start > 0 && [[_items objectAtIndex:start - 1] isEqual:obj])
        start--;
    NSUInteger end = index + 1;
    NSUInteger count = [_items count];
    while (end < count && [[_items objectAtIndex:end] isEqual:obj])
        end++;
    if (range) *range = NSMakeRange(start, end - start);
    return obj;
}

- (void)insertObject:(NSDictionary *)object range:(NSRange)range {
    NSDictionary *obj = object ?: @{};
    for (NSUInteger i = 0; i < range.length; i++) {
        if (range.location + i <= [_items count])
            [_items insertObject:obj atIndex:range.location + i];
    }
}

- (void)replaceObjectsInRange:(NSRange)range withObject:(NSDictionary *)object length:(NSUInteger)newLength {
    NSDictionary *obj = object ?: @{};
    if (NSMaxRange(range) > [_items count])
        range.length = [_items count] > range.location ? [_items count] - range.location : 0;
    if (range.length > 0)
        [_items removeObjectsInRange:range];
    for (NSUInteger i = 0; i < newLength; i++)
        [_items insertObject:obj atIndex:range.location + i];
}

@end

static id _UIFDefaultGlyphGeneratorInstance = nil;
static id _UIFDefaultTypesetterInstance = nil;

static id _UIFDefaultGlyphGeneratorIMP(id self, SEL _cmd) {
    (void)_cmd;
    if (!_UIFDefaultGlyphGeneratorInstance)
        _UIFDefaultGlyphGeneratorInstance = [[self alloc] init];
    return _UIFDefaultGlyphGeneratorInstance;
}

static id _UIFSharedTypesetterIMP(id self, SEL _cmd) {
    (void)_cmd;
    if (!_UIFDefaultTypesetterInstance)
        _UIFDefaultTypesetterInstance = [[self alloc] init];
    return _UIFDefaultTypesetterInstance;
}

static void _UIFEnsureLayoutSupportClasses(void) {
    Class cls = NSClassFromString(@"NSGlyphGenerator");
    if (!cls) {
        cls = objc_allocateClassPair([NSObject class], "NSGlyphGenerator", 0);
        if (cls) {
            class_addMethod(object_getClass(cls), sel_registerName("defaultGlyphGenerator"), (IMP)_UIFDefaultGlyphGeneratorIMP, "@@:");
            class_addMethod(object_getClass(cls), sel_registerName("sharedGlyphGenerator"), (IMP)_UIFDefaultGlyphGeneratorIMP, "@@:");
            objc_registerClassPair(cls);
        }
    }
    cls = NSClassFromString(@"NSATSTypesetter");
    if (!cls) {
        cls = objc_allocateClassPair([NSObject class], "NSATSTypesetter", 0);
        if (cls) {
            class_addMethod(object_getClass(cls), sel_registerName("sharedSystemTypesetterForBehavior:"), (IMP)_UIFSharedTypesetterIMP, "@@:q");
            class_addMethod(object_getClass(cls), sel_registerName("sharedTypesetter"), (IMP)_UIFSharedTypesetterIMP, "@@:");
            class_addMethod(object_getClass(cls), sel_registerName("sharedInstance"), (IMP)_UIFSharedTypesetterIMP, "@@:");
            objc_registerClassPair(cls);
        }
    }
}

@implementation NSLayoutManager {
@protected
    __unsafe_unretained NSTextStorage *_textStorage;
    NSMutableArray *_textContainers;
    NSMutableArray *_lineFragments;
    BOOL _layoutValid;
    CGFloat _defaultLineHeight;
    CGFloat _defaultGlyphAdvance;

    /* AppKit TextKit 1 layout engine ivars (managed by AppKit's MRC category) */
    __unsafe_unretained id _glyphGenerator;
    __unsafe_unretained id _typesetter;
    __unsafe_unretained id _delegate;
    void *_glyphFragments;
    void *_invalidFragments;
    void *_rangeToTemporaryAttributes;
    BOOL _layoutInvalid;
    NSRect _extraLineFragmentRect;
    NSRect _extraLineFragmentUsedRect;
    __unsafe_unretained id _extraLineFragmentTextContainer;
    NSUInteger _rectCacheCapacity;
    NSUInteger _rectCacheCount;
    NSRect *_rectCache;
    void *_textBlockRects;
    NSUInteger _textBlockRectCount;
    NSUInteger _textBlockRectCapacity;
    BOOL _allowsNonContiguousLayout;
    BOOL _backgroundLayoutEnabled;

    NSMutableArray *_glyphs;
    _UIFTempAttrStorage *_temporaryAttributes;
    BOOL _hasGlyphStorage;
    BOOL _usesScreenFonts;
    BOOL _showsInvisibleCharacters;
    BOOL _showsControlCharacters;
    BOOL _synchronizesAlignmentToDirection;
    BOOL _usesFontLeading;
    BOOL _usesDefaultHyphenation;
    BOOL _limitsLayoutForSuspiciousContents;
    BOOL _allowsOriginalFontMetricsOverride;
    BOOL _drawsUnderlinesLikeWebKit;
    BOOL _forcesTrackingFloor;
    BOOL _flipsIfNeeded;
    BOOL _ignoresAntialiasThreshold;
    BOOL _ignoresViewTransformations;
    BOOL _drawsDebugBaselines;
    BOOL _alwaysDrawsActive;
    BOOL _hasSeenRightToLeft;
    BOOL _needToFlushGlyph;
    BOOL _mirrorsTextAlignment;
    NSInteger _defaultAttachmentScaling;
    NSInteger _typesetterBehavior;
    NSInteger _applicationFrameworkContext;
    double _hyphenationFactor;
    id _didCompleteLayoutObserverBlock;
    id _styleEffectConfiguration;
    id _paragraphArbitrator;
    id _rowArrayCache;
}

+ (void)initialize {
    if (self == [NSLayoutManager class])
        _UIFEnsureLayoutSupportClasses();
}

+ (BOOL)supportsSecureCoding { return YES; }
+ (BOOL)usesScreenFonts { return NO; }
+ (BOOL)_usesScreenFonts { return NO; }
+ (BOOL)showsInvisibleCharacters { return NO; }
+ (BOOL)_showsInvisibleCharacters { return NO; }
+ (BOOL)showsControlCharacters { return NO; }
+ (BOOL)_showsControlCharacters { return NO; }
+ (BOOL)_ignoresViewTransformations { return NO; }
+ (float)prepareHyphenationFactor { return 0.0f; }

@synthesize textStorage = _textStorage;
@synthesize delegate = _delegate;
@synthesize defaultLineHeight = _defaultLineHeight;
@synthesize defaultGlyphAdvance = _defaultGlyphAdvance;

- (void)_commonInit {
    _textContainers = [[NSMutableArray alloc] init];
    _lineFragments = [[NSMutableArray alloc] init];
    _glyphs = [[NSMutableArray alloc] init];
    _layoutValid = NO;
    _defaultLineHeight = 14.0;
    _defaultGlyphAdvance = 6.7;
    _allowsNonContiguousLayout = NO;
    _backgroundLayoutEnabled = YES;
    _usesScreenFonts = NO;
    _showsInvisibleCharacters = NO;
    _showsControlCharacters = NO;
    _synchronizesAlignmentToDirection = NO;
    _usesFontLeading = YES;
    _usesDefaultHyphenation = NO;
    _limitsLayoutForSuspiciousContents = NO;
    _allowsOriginalFontMetricsOverride = NO;
    _defaultAttachmentScaling = 2;
    _typesetterBehavior = 4;
    _applicationFrameworkContext = 2;
    _hyphenationFactor = 0.0;
    _extraLineFragmentRect = NSZeroRect;
    _extraLineFragmentUsedRect = NSZeroRect;
    _extraLineFragmentTextContainer = nil;
    _temporaryAttributes = nil;
    _hasGlyphStorage = NO;
    _delegate = nil;
    _glyphGenerator = nil;
    _typesetter = nil;
    _didCompleteLayoutObserverBlock = nil;
    _textBlockRects = NULL;
    _textBlockRectCount = 0;
    _textBlockRectCapacity = 0;
}

- (instancetype)init {
    self = [super init];
    if (!self) return nil;
    [self _commonInit];
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSInvalidArgumentException
                    format:@"%@ *** -[NSLayoutManager initWithCoder:]: only keyed coding supported.", methodName];
    }
    self = [super init];
    if (!self) return nil;
    [self _commonInit];
    float hf = [coder decodeFloatForKey:@"NSHyphenationFactor"];
    _hyphenationFactor = (double)hf;
    if ([coder containsValueForKey:@"NSUsesDefaultHyphenation"])
        _usesDefaultHyphenation = [coder decodeBoolForKey:@"NSUsesDefaultHyphenation"];
    int flags = [coder decodeIntForKey:@"NSLMFlags"] ^ 0x20;
    _defaultAttachmentScaling = flags & 3;
    _backgroundLayoutEnabled = (flags & 4) != 0;
    _showsInvisibleCharacters = (flags & 8) != 0;
    _showsControlCharacters = (flags & 16) != 0;
    _usesScreenFonts = NO;
    _usesFontLeading = (flags & 64) != 0;
    _allowsNonContiguousLayout = (flags & 128) != 0;
    _synchronizesAlignmentToDirection = (flags & 256) != 0;
    NSArray *containers = nil;
    if ([coder requiresSecureCoding] && [coder respondsToSelector:sel_registerName("decodeArrayOfObjectsOfClass:forKey:")])
        containers = ((id (*)(id, SEL, Class, NSString *))objc_msgSend)(coder, sel_registerName("decodeArrayOfObjectsOfClass:forKey:"), [NSTextContainer class], @"NSTextContainers");
    else
        containers = [coder decodeObjectForKey:@"NSTextContainers"];
    _textContainers = containers ? [containers mutableCopy] : [[NSMutableArray alloc] init];
    NSTextStorage *storage = [coder decodeObjectOfClass:[NSTextStorage class] forKey:@"NSTextStorage"];
    if (storage)
        [storage addLayoutManager:self];
    id delegate = [coder decodeObjectForKey:@"NSDelegate"];
    if (delegate)
        [self setDelegate:delegate];
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) {
        return;
    }
    int flags = (int)(_defaultAttachmentScaling & 3);
    if (_backgroundLayoutEnabled) flags |= 4;
    if (_showsInvisibleCharacters) flags |= 8;
    if (_showsControlCharacters) flags |= 16;
    if (_usesScreenFonts) flags |= 32;
    if (_usesFontLeading) flags |= 64;
    if (_allowsNonContiguousLayout) flags |= 128;
    if (_synchronizesAlignmentToDirection) flags |= 256;
    flags ^= 0x20;
    [coder encodeObject:_textStorage forKey:@"NSTextStorage"];
    [coder encodeObject:_textContainers forKey:@"NSTextContainers"];
    if (_hyphenationFactor != 0.0)
        [coder encodeFloat:(float)_hyphenationFactor forKey:@"NSHyphenationFactor"];
    if (_usesDefaultHyphenation)
        [coder encodeBool:YES forKey:@"NSUsesDefaultHyphenation"];
    [coder encodeInt:flags forKey:@"NSLMFlags"];
    [coder encodeConditionalObject:_delegate forKey:@"NSDelegate"];
}

- (void)awakeFromNib {
}

- (NSString *)description {
    NSUInteger containerCount = [_textContainers count];
    NSUInteger charCount = [self lengthOfStorage];
    NSUInteger glyphCount = [self numberOfGlyphs];
    NSMutableString *str = [NSMutableString stringWithFormat:@"<%@: %p>\n", NSStringFromClass([self class]), self];
    [str appendFormat:@"    %lu containers, text backing has %lu characters\n", (unsigned long)containerCount, (unsigned long)charCount];
    [str appendString:@"    selected character range {0, 0} affinity: upstream granularity: character\n"];
    [str appendString:@"    marked character range {0, 0}\n"];
    [str appendFormat:@"    Currently holding %lu glyphs.\n", (unsigned long)glyphCount];
    [str appendFormat:@"    Glyph tree contents:  %lu characters, %lu glyphs, 1 nodes, 64 node bytes, 0 storage bytes, 64 total bytes, 0.00 bytes per character, 0.00 bytes per glyph\n", (unsigned long)charCount, (unsigned long)glyphCount];
    [str appendFormat:@"    Layout tree contents:  %lu characters, %lu glyphs, 0 laid glyphs, 0 laid line fragments, 1 nodes, 64 node bytes, 0 storage bytes, 64 total bytes, 0.00 bytes per character, 0.00 bytes per glyph, 0.00 laid glyphs per laid line fragment, 0.00 bytes per laid line fragment\n", (unsigned long)charCount, (unsigned long)glyphCount];
    return str;
}

- (void)dealloc {
    _delegate = nil;
    _textStorage = nil;
    _textContainers = nil;
    _lineFragments = nil;
    _glyphs = nil;
    _temporaryAttributes = nil;
    _didCompleteLayoutObserverBlock = nil;
    if (_rectCache) {
        free(_rectCache);
        _rectCache = NULL;
    }
}

- (NSTextStorage *)textStorage { return _textStorage; }
- (NSAttributedString *)attributedString { return _textStorage; }
- (NSArray *)textContainers { return _textContainers; }
- (id)delegate { return _delegate; }

- (void)setDelegate:(id)delegate {
    _delegate = delegate;
}

- (void)setTextStorage:(NSTextStorage *)textStorage {
    _textStorage = textStorage;
    [_lineFragments removeAllObjects];
    _layoutValid = NO;
    [_glyphs removeAllObjects];
    _temporaryAttributes = nil;
    _extraLineFragmentRect = NSZeroRect;
    _extraLineFragmentUsedRect = NSZeroRect;
    _extraLineFragmentTextContainer = nil;
    _hasGlyphStorage = (textStorage != nil);
    if (textStorage) {
        NSUInteger len = [textStorage length];
        for (NSUInteger i = 0; i < len; i++) {
            _UIFGlyphRecord *g = [[_UIFGlyphRecord alloc] init];
            g->charIndex = i;
            g->glyph = 0xffffff;
            g->inscription = NSGlyphInscribeBase;
            g->attachmentSize = NSZeroSize;
            g->attr0 = -1; g->attr1 = -1; g->attr2 = -1; g->attr5 = -1;
            [_glyphs addObject:g];
        }
    }
}

- (void)replaceTextStorage:(NSTextStorage *)newStorage {
    if (!newStorage) {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSInvalidArgumentException
                    format:@"%@ *** -[NSLayoutManager replaceTextStorage:]: nil text storage", methodName];
    }
    NSTextStorage *oldStorage = _textStorage;
    if (!oldStorage) {
        [newStorage addLayoutManager:self];
        return;
    }
    NSArray *managers = [NSArray arrayWithArray:[oldStorage layoutManagers]];
    for (NSLayoutManager *lm in managers) {
        [oldStorage removeLayoutManager:lm];
        [newStorage addLayoutManager:lm];
    }
}

- (NSGlyphGenerator *)glyphGenerator {
    if (!_glyphGenerator) {
        _UIFEnsureLayoutSupportClasses();
        Class cls = NSClassFromString(@"NSGlyphGenerator");
        if ([cls respondsToSelector:sel_registerName("defaultGlyphGenerator")])
            return ((id (*)(id, SEL))objc_msgSend)(cls, sel_registerName("defaultGlyphGenerator"));
        if ([cls respondsToSelector:sel_registerName("sharedGlyphGenerator")])
            return ((id (*)(id, SEL))objc_msgSend)(cls, sel_registerName("sharedGlyphGenerator"));
    }
    return _glyphGenerator;
}

- (void)setGlyphGenerator:(NSGlyphGenerator *)generator {
    if (_glyphGenerator == generator) return;
    _glyphGenerator = generator;
    if ([self lengthOfStorage] != 0) {
        _layoutValid = NO;
    }
}

- (NSTypesetter *)typesetter {
    if (!_typesetter) {
        _UIFEnsureLayoutSupportClasses();
        Class cls = NSClassFromString(@"NSATSTypesetter");
        if ([cls respondsToSelector:sel_registerName("sharedSystemTypesetterForBehavior:")])
            return ((id (*)(id, SEL, NSInteger))objc_msgSend)(cls, sel_registerName("sharedSystemTypesetterForBehavior:"), _typesetterBehavior);
        if ([cls respondsToSelector:sel_registerName("sharedTypesetter")])
            return ((id (*)(id, SEL))objc_msgSend)(cls, sel_registerName("sharedTypesetter"));
    }
    return _typesetter;
}

- (void)setTypesetter:(NSTypesetter *)typesetter {
    if (_typesetter == typesetter) return;
    _typesetter = typesetter;
    if ([self lengthOfStorage] != 0) _layoutValid = NO;
}

- (NSUInteger)lengthOfStorage {
    return _textStorage ? [_textStorage length] : 0;
}

- (NSUInteger)layoutOptions {
    NSUInteger opts = 0;
    if (_showsInvisibleCharacters) opts |= 2;
    if (_showsControlCharacters) opts |= 1;
    return opts;
}

- (BOOL)allowsNonContiguousLayout { return _allowsNonContiguousLayout; }
- (void)setAllowsNonContiguousLayout:(BOOL)flag {
    _allowsNonContiguousLayout = flag;
    if (flag) _layoutValid = NO;
}
- (BOOL)hasNonContiguousLayout { return NO; }
- (BOOL)backgroundLayoutEnabled { return _backgroundLayoutEnabled; }
- (void)setBackgroundLayoutEnabled:(BOOL)flag { _backgroundLayoutEnabled = flag; }
- (BOOL)usesScreenFonts { return _usesScreenFonts; }
- (void)setUsesScreenFonts:(BOOL)flag {
    if (_usesScreenFonts == flag) return;
    _usesScreenFonts = flag;
    if ([self lengthOfStorage] != 0) _layoutValid = NO;
}
- (BOOL)showsInvisibleCharacters { return _showsInvisibleCharacters; }
- (void)setShowsInvisibleCharacters:(BOOL)flag {
    if (_showsInvisibleCharacters == flag) return;
    _showsInvisibleCharacters = flag;
    if ([self lengthOfStorage] != 0) _layoutValid = NO;
}
- (BOOL)showsControlCharacters { return _showsControlCharacters; }
- (void)setShowsControlCharacters:(BOOL)flag {
    if (_showsControlCharacters == flag) return;
    _showsControlCharacters = flag;
    if ([self lengthOfStorage] != 0) _layoutValid = NO;
}
- (BOOL)synchronizesAlignmentToDirection { return _synchronizesAlignmentToDirection; }
- (void)setSynchronizesAlignmentToDirection:(BOOL)flag { _synchronizesAlignmentToDirection = flag; }
- (BOOL)usesFontLeading { return _usesFontLeading; }
- (void)setUsesFontLeading:(BOOL)flag {
    if (_usesFontLeading == flag) return;
    _usesFontLeading = flag;
    if ([self lengthOfStorage] != 0) _layoutValid = NO;
}
- (BOOL)usesDefaultHyphenation { return _usesDefaultHyphenation; }
- (void)setUsesDefaultHyphenation:(BOOL)flag { _usesDefaultHyphenation = flag; }
- (float)hyphenationFactor { return (float)_hyphenationFactor; }
- (void)setHyphenationFactor:(float)factor {
    if (_hyphenationFactor == (double)factor) return;
    _hyphenationFactor = (double)factor;
    if ([self lengthOfStorage] != 0) _layoutValid = NO;
}
- (double)_hyphenationFactor { return _hyphenationFactor; }
- (void)_setHyphenationFactor:(double)factor {
    if (_hyphenationFactor == factor) return;
    _hyphenationFactor = factor;
    if ([self lengthOfStorage] != 0) _layoutValid = NO;
}
- (NSInteger)typesetterBehavior { return _typesetterBehavior; }
- (void)setTypesetterBehavior:(NSInteger)behavior { _typesetterBehavior = behavior; }
- (NSInteger)defaultAttachmentScaling { return _defaultAttachmentScaling; }
- (void)setDefaultAttachmentScaling:(NSInteger)scaling { _defaultAttachmentScaling = scaling & 3; }
- (BOOL)limitsLayoutForSuspiciousContents { return _limitsLayoutForSuspiciousContents; }
- (void)setLimitsLayoutForSuspiciousContents:(BOOL)flag { _limitsLayoutForSuspiciousContents = flag; }
- (BOOL)allowsOriginalFontMetricsOverride { return _allowsOriginalFontMetricsOverride; }
- (void)setAllowsOriginalFontMetricsOverride:(BOOL)flag { _allowsOriginalFontMetricsOverride = flag; }
- (NSInteger)applicationFrameworkContext { return _applicationFrameworkContext; }
- (void)setApplicationFrameworkContext:(NSInteger)context { _applicationFrameworkContext = context; }
- (id)styleEffectConfiguration { return _styleEffectConfiguration; }
- (void)setStyleEffectConfiguration:(id)obj { _styleEffectConfiguration = obj; }
- (id)paragraphArbitrator { return _paragraphArbitrator; }
- (void)setParagraphArbitrator:(id)obj { _paragraphArbitrator = obj; }
- (id)didCompleteLayoutObserverBlock { return _didCompleteLayoutObserverBlock; }
- (void)setDidCompleteLayoutObserverBlock:(id)block { _didCompleteLayoutObserverBlock = block; }
- (BOOL)_drawsUnderlinesLikeWebKit { return _drawsUnderlinesLikeWebKit; }
- (void)_setDrawsUnderlinesLikeWebKit:(BOOL)flag { _drawsUnderlinesLikeWebKit = flag; }
- (BOOL)_forcesTrackingFloor { return _forcesTrackingFloor; }
- (void)_setForcesTrackingFloor:(BOOL)flag { _forcesTrackingFloor = flag; }
- (BOOL)flipsIfNeeded { return _flipsIfNeeded; }
- (void)setFlipsIfNeeded:(BOOL)flag { _flipsIfNeeded = flag; }
- (BOOL)ignoresAntialiasThreshold { return _ignoresAntialiasThreshold; }
- (void)setIgnoresAntialiasThreshold:(BOOL)flag { _ignoresAntialiasThreshold = flag; }
- (BOOL)_ignoresViewTransformations { return _ignoresViewTransformations; }
- (void)setIgnoresViewTransformations:(BOOL)flag { _ignoresViewTransformations = flag; }
- (BOOL)_drawsDebugBaselines { return _drawsDebugBaselines; }
- (void)_setDrawsDebugBaselines:(BOOL)flag { _drawsDebugBaselines = flag; }
- (BOOL)_alwaysDrawsActive { return _alwaysDrawsActive; }
- (void)_setAlwaysDrawsActive:(BOOL)flag { _alwaysDrawsActive = flag; }
- (BOOL)_hasSeenRightToLeft { return _hasSeenRightToLeft; }
- (void)_setHasSeenRightToLeft:(BOOL)flag { _hasSeenRightToLeft = flag; }
- (BOOL)_needToFlushGlyph { return _needToFlushGlyph; }
- (void)_setNeedToFlushGlyph:(BOOL)flag { _needToFlushGlyph = flag; }
- (BOOL)_mirrorsTextAlignment { return _mirrorsTextAlignment; }
- (void)_setMirrorsTextAlignment:(BOOL)flag { _mirrorsTextAlignment = flag; }
- (id)_rowArrayCache { return _rowArrayCache; }
- (void)setRowArrayCache:(id)obj { _rowArrayCache = obj; }

- (void)addTextContainer:(NSTextContainer *)container {
    [self insertTextContainer:container atIndex:[_textContainers count]];
}

- (void)insertTextContainer:(NSTextContainer *)container atIndex:(NSUInteger)index {
    NSUInteger count = [_textContainers count];
    if (index > count) {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSRangeException
                    format:@"*** %@: container index %lu is beyond the range of containers (count %lu)",
                    methodName, (unsigned long)index, (unsigned long)count];
    }
    [_textContainers insertObject:container atIndex:index];
    container.layoutManager = self;
    _layoutValid = NO;
}

- (void)removeTextContainerAtIndex:(NSUInteger)index {
    NSUInteger count = [_textContainers count];
    if (index >= count) {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSRangeException
                    format:@"*** %@: container index %lu is beyond the range of containers (%lu)",
                    methodName, (unsigned long)index, (unsigned long)count];
    }
    NSTextContainer *c = [_textContainers objectAtIndex:index];
    c.layoutManager = nil;
    [_textContainers removeObjectAtIndex:index];
    _layoutValid = NO;
}

- (void)textContainerChangedGeometry:(NSTextContainer *)container {
    (void)container;
    _layoutValid = NO;
}

- (void)textContainerChangedTextView:(NSTextContainer *)container { (void)container; }
- (void)textContainerChangedTextView:(NSTextContainer *)container fromTextView:(id)tv { (void)container; (void)tv; }
- (void)_firstTextViewChanged { }
- (void)_resetCachedTextContainer { }

- (void)textStorage:(NSTextStorage *)str
             edited:(NSTextStorageEditActions)editedMask
              range:(NSRange)newCharRange
     changeInLength:(NSInteger)delta
   invalidatedRange:(NSRange)invalidatedCharRange {
    (void)str; (void)editedMask; (void)newCharRange; (void)delta; (void)invalidatedCharRange;
    _layoutValid = NO;
    [_lineFragments removeAllObjects];
    if (_textStorage) {
        NSUInteger len = [_textStorage length];
        if ((NSUInteger)_glyphs.count != len) {
            [_glyphs removeAllObjects];
            for (NSUInteger i = 0; i < len; i++) {
                _UIFGlyphRecord *g = [[_UIFGlyphRecord alloc] init];
                g->charIndex = i; g->glyph = 0xffffff; g->attachmentSize = NSZeroSize;
                g->attr0 = -1; g->attr1 = -1; g->attr2 = -1; g->attr5 = -1;
                [_glyphs addObject:g];
            }
        }
    }
    if ((editedMask & NSTextStorageEditedCharacters) && _temporaryAttributes) {
        NSInteger oldCount = (NSInteger)[_temporaryAttributes count];
        NSInteger loc = (NSInteger)newCharRange.location;
        NSInteger oldLen = (NSInteger)newCharRange.length - delta;
        if (loc < 0) loc = 0;
        if (loc > oldCount) loc = oldCount;
        if (oldLen < 0) oldLen = 0;
        if (loc + oldLen > oldCount) oldLen = oldCount - loc;
        NSDictionary *empty = @{};
        NSRange r = NSMakeRange((NSUInteger)loc, (NSUInteger)oldLen);
        NSUInteger newLen = newCharRange.length > 0 ? newCharRange.length : 0;
        if (newLen != r.length || oldLen != 0)
            [_temporaryAttributes replaceObjectsInRange:r withObject:empty length:newLen];
    }
}

- (void)processEditingForTextStorage:(NSTextStorage *)str
                               edited:(NSTextStorageEditActions)editedMask
                                range:(NSRange)newCharRange
                       changeInLength:(NSInteger)delta
                     invalidatedRange:(NSRange)invalidatedCharRange {
    [self textStorage:str edited:editedMask range:newCharRange changeInLength:delta invalidatedRange:invalidatedCharRange];
}

- (NSRange)_uifExtendedCharRangeForRange:(NSRange)range {
    NSUInteger len = [self lengthOfStorage];
    if (len == 0) return NSMakeRange(0, 0);
    if (range.location >= len) return NSMakeRange(len, 0);
    NSString *s = [_textStorage string];
    NSUInteger start = range.location;
    while (start > 0) {
        unichar c = [s characterAtIndex:start - 1];
        if (c == '\n' || c == '\r' || c == 0x2028 || c == 0x2029) break;
        start--;
    }
    NSUInteger end = NSMaxRange(range);
    if (end > len) end = len;
    while (end < len) {
        unichar c = [s characterAtIndex:end];
        end++;
        if (c == '\n' || c == '\r' || c == 0x2028 || c == 0x2029) break;
    }
    return NSMakeRange(start, end - start);
}

- (void)_invalidateGlyphsForCharacterRange:(NSRange)charRange
                       editedCharacterRange:(NSRange)editedCharRange
                           changeInLength:(NSInteger)delta
                     actualCharacterRange:(nullable NSRangePointer)actualCharRange {
    (void)editedCharRange; (void)delta;
    NSRange actual = [self _uifExtendedCharRangeForRange:charRange];
    if (actualCharRange) *actualCharRange = actual;
    _layoutValid = NO;
    [_lineFragments removeAllObjects];
}

- (void)invalidateGlyphsForCharacterRange:(NSRange)charRange
                          changeInLength:(NSInteger)delta
                    actualCharacterRange:(nullable NSRangePointer)actualCharRange {
    [self _invalidateGlyphsForCharacterRange:charRange editedCharacterRange:charRange
                              changeInLength:delta actualCharacterRange:actualCharRange];
}

- (void)invalidateLayoutForCharacterRange:(NSRange)charRange
                     actualCharacterRange:(nullable NSRangePointer)actualCharRange {
    [self invalidateLayoutForCharacterRange:charRange isSoft:NO actualCharacterRange:actualCharRange];
}

- (void)invalidateLayoutForCharacterRange:(NSRange)charRange
                                   isSoft:(BOOL)isSoft
                     actualCharacterRange:(nullable NSRangePointer)actualCharRange {
    (void)isSoft;
    NSRange actual = [self _uifExtendedCharRangeForRange:charRange];
    if (actualCharRange) *actualCharRange = actual;
    _layoutValid = NO;
    [_lineFragments removeAllObjects];
}

- (void)invalidateDisplayForCharacterRange:(NSRange)charRange { (void)charRange; }
- (void)invalidateDisplayForGlyphRange:(NSRange)glyphRange { (void)glyphRange; }
- (void)_primitiveInvalidateDisplayForGlyphRange:(NSRange)glyphRange { (void)glyphRange; }

- (void)_generateGlyphsIfNeeded {
    if (!_hasGlyphStorage || !_textStorage) return;
    NSString *s = [_textStorage string];
    NSUInteger len = [_glyphs count];
    if ([s length] != len) return;
    for (NSUInteger i = 0; i < len; i++) {
        _UIFGlyphRecord *g = [_glyphs objectAtIndex:i];
        if (g->glyph == 0xffffff) {
            unichar c = [s characterAtIndex:i];
            if (c >= 'a' && c <= 'z') g->glyph = (NSGlyph)(68 + (c - 'a'));
            else if (c >= 'A' && c <= 'Z') g->glyph = (NSGlyph)(36 + (c - 'A'));
            else if (c >= '0' && c <= '9') g->glyph = (NSGlyph)(18 + (c - '0'));
            else if (c == ' ') g->glyph = 3;
            else if (c < 32 || c == 0x7f) g->glyph = 0;
            else g->glyph = c;
        }
    }
}

- (NSUInteger)numberOfGlyphs {
    if (!_hasGlyphStorage) return 0;
    [self _generateGlyphsIfNeeded];
    return [_glyphs count];
}

- (void)ensureGlyphsForCharacterRange:(NSRange)charRange {
    (void)charRange;
    [self _generateGlyphsIfNeeded];
}

- (void)ensureGlyphsForGlyphRange:(NSRange)glyphRange {
    (void)glyphRange;
    [self _generateGlyphsIfNeeded];
}

- (void)ensureLayoutForCharacterRange:(NSRange)charRange {
    [self ensureGlyphsForCharacterRange:charRange];
    [self ensureLayoutForGlyphRange:[self glyphRangeForCharacterRange:charRange actualCharacterRange:NULL]];
}

- (void)ensureLayoutForGlyphRange:(NSRange)glyphRange {
    (void)glyphRange;
    [self _rebuildLayoutIfNeeded];
}

- (void)ensureLayoutForTextContainer:(NSTextContainer *)container {
    (void)container;
    [self _rebuildLayoutIfNeeded];
}

- (void)ensureLayoutForBoundingRect:(NSRect)bounds inTextContainer:(NSTextContainer *)container {
    (void)bounds; (void)container;
    [self _rebuildLayoutIfNeeded];
}

- (void)_fillGlyphHoleAtIndex:(NSUInteger)idx {
    (void)idx;
    [self _generateGlyphsIfNeeded];
}

- (NSGlyph)glyphAtIndex:(NSUInteger)glyphIndex isValidIndex:(nullable BOOL *)isValid {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) {
        if (isValid) *isValid = NO;
        return 0;
    }
    if (isValid) *isValid = YES;
    return ((_UIFGlyphRecord *)[_glyphs objectAtIndex:glyphIndex])->glyph;
}

- (NSGlyph)glyphAtIndex:(NSUInteger)glyphIndex {
    BOOL valid = NO;
    NSGlyph g = [self glyphAtIndex:glyphIndex isValidIndex:&valid];
    if (!valid) {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSRangeException
                    format:@"*** %@: glyph index %lu not valid in layout manager %p",
                    methodName, (unsigned long)glyphIndex, self];
    }
    return g;
}

- (CGGlyph)CGGlyphAtIndex:(NSUInteger)glyphIndex isValidIndex:(nullable BOOL *)isValid {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) {
        if (isValid) *isValid = NO;
        return 0xffff;
    }
    if (isValid) *isValid = YES;
    NSGlyph g = ((_UIFGlyphRecord *)[_glyphs objectAtIndex:glyphIndex])->glyph;
    if (g == 0xffffff) return 0xffff;
    return (CGGlyph)g;
}

- (CGGlyph)CGGlyphAtIndex:(NSUInteger)glyphIndex {
    return [self CGGlyphAtIndex:glyphIndex isValidIndex:NULL];
}

- (BOOL)isValidGlyphIndex:(NSUInteger)glyphIndex {
    BOOL valid = NO;
    [self glyphAtIndex:glyphIndex isValidIndex:&valid];
    return valid;
}

- (NSUInteger)characterIndexForGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return glyphIndex;
    return ((_UIFGlyphRecord *)[_glyphs objectAtIndex:glyphIndex])->charIndex;
}

- (NSUInteger)glyphIndexForCharacterAtIndex:(NSUInteger)charIndex {
    [self _generateGlyphsIfNeeded];
    NSUInteger count = [_glyphs count];
    if (count == 0) return charIndex;
    for (NSUInteger i = 0; i < count; i++) {
        NSUInteger ci = ((_UIFGlyphRecord *)[_glyphs objectAtIndex:i])->charIndex;
        if (ci >= charIndex) return i;
    }
    return count - 1;
}

- (NSInteger)intAttribute:(NSInteger)attribute forGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return -1;
    _UIFGlyphRecord *g = [_glyphs objectAtIndex:glyphIndex];
    switch (attribute) {
        case 0: return g->attr0 > 0 ? 1 : 0;
        case 1: return g->attr1 > 0 ? 1 : 0;
        case 2: return g->attr2 > 0 ? g->attr2 : 0;
        case 5: return g->attr5 > 0 ? 3 : 0;
        default: return -1;
    }
}

- (void)setIntAttribute:(NSInteger)attribute value:(NSInteger)val forGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return;
    _UIFGlyphRecord *g = [_glyphs objectAtIndex:glyphIndex];
    switch (attribute) {
        case 0: g->attr0 = val; break;
        case 1: g->attr1 = val; break;
        case 2: if (val != 0) g->attr2 = val; break;
        case 5: g->attr5 = val; break;
        default: break;
    }
}

- (unsigned char)propertyForGlyphAtIndex:(NSUInteger)glyphIndex {
    if (!_hasGlyphStorage) return 0;
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return 0;
    _UIFGlyphRecord *g = [_glyphs objectAtIndex:glyphIndex];
    unsigned char p = 0;
    if (g->glyph == 0xffffff) p = 2;
    else if (g->glyph == 0) p = 1;
    if (g->attr1 > 0) p |= 4;
    if (g->attr5 > 0) p |= 8;
    return p;
}

- (void)insertGlyphs:(const NSGlyph *)glyphs length:(NSUInteger)length
forStartingGlyphAtIndex:(NSUInteger)glyphIndex characterIndex:(NSUInteger)charIndex {
    if (length == 0 || !glyphs) return;
    if (!_hasGlyphStorage) {
        return;
    }
    if (glyphIndex > [_glyphs count]) glyphIndex = [_glyphs count];
    for (NSUInteger i = 0; i < length; i++) {
        _UIFGlyphRecord *g = [[_UIFGlyphRecord alloc] init];
        g->glyph = glyphs[i];
        g->charIndex = charIndex + i;
        g->attachmentSize = NSZeroSize;
        g->attr0 = -1; g->attr1 = -1; g->attr2 = -1; g->attr5 = -1;
        [_glyphs insertObject:g atIndex:glyphIndex + i];
    }
    _layoutValid = NO;
}

- (void)insertGlyph:(NSGlyph)glyph atGlyphIndex:(NSUInteger)glyphIndex characterIndex:(NSUInteger)charIndex {
    NSGlyph g = glyph;
    [self insertGlyphs:&g length:1 forStartingGlyphAtIndex:glyphIndex characterIndex:charIndex];
}

- (void)replaceGlyphAtIndex:(NSUInteger)glyphIndex withGlyph:(NSGlyph)newGlyph {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return;
    _UIFGlyphRecord *g = [_glyphs objectAtIndex:glyphIndex];
    g->glyph = newGlyph;
}

- (void)deleteGlyphsInRange:(NSRange)glyphRange {
    [self _generateGlyphsIfNeeded];
    if (glyphRange.location >= [_glyphs count]) return;
    NSUInteger len = glyphRange.length;
    if (glyphRange.location + len > [_glyphs count]) len = [_glyphs count] - glyphRange.location;
    [_glyphs removeObjectsInRange:NSMakeRange(glyphRange.location, len)];
    _layoutValid = NO;
}

- (void)setCharacterIndex:(NSUInteger)charIndex forGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return;
    if (charIndex >= [self lengthOfStorage]) {
        return;
    }
    _UIFGlyphRecord *g = [_glyphs objectAtIndex:glyphIndex];
    g->charIndex = charIndex;
}

- (void)setGlyphs:(const NSGlyph *)glyphs properties:(const NSInteger *)props
 characterIndexes:(const NSUInteger *)charIndexes font:(id)font forGlyphRange:(NSRange)glyphRange {
    (void)props; (void)font;
    [self _generateGlyphsIfNeeded];
    if (glyphRange.location >= [_glyphs count]) return;
    NSUInteger end = NSMaxRange(glyphRange);
    if (end > [_glyphs count]) end = [_glyphs count];
    for (NSUInteger i = glyphRange.location; i < end; i++) {
        _UIFGlyphRecord *g = [_glyphs objectAtIndex:i];
        if (glyphs) g->glyph = glyphs[i - glyphRange.location];
        if (charIndexes) g->charIndex = charIndexes[i - glyphRange.location];
    }
}

- (NSUInteger)getGlyphsInRange:(NSRange)glyphRange glyphs:(nullable NSGlyph *)glyphs
              characterIndexes:(nullable NSUInteger *)charIndexes
            glyphInscriptions:(nullable NSGlyphInscription *)inscriptions
                  elasticBits:(nullable BOOL *)elasticBits
                   bidiLevels:(nullable unsigned char *)bidiLevels {
    [self _generateGlyphsIfNeeded];
    NSUInteger count = [_glyphs count];
    if (glyphRange.location >= count) return 0;
    NSUInteger len = glyphRange.length;
    if (glyphRange.location + len > count) len = count - glyphRange.location;
    for (NSUInteger i = 0; i < len; i++) {
        _UIFGlyphRecord *g = [_glyphs objectAtIndex:glyphRange.location + i];
        if (glyphs) glyphs[i] = g->glyph;
        if (charIndexes) charIndexes[i] = g->charIndex;
        if (inscriptions) inscriptions[i] = g->inscription;
        if (elasticBits) elasticBits[i] = g->elastic;
        if (bidiLevels) bidiLevels[i] = g->bidiLevel;
    }
    return len;
}

- (NSUInteger)getGlyphsInRange:(NSRange)glyphRange glyphs:(nullable NSGlyph *)glyphs
              characterIndexes:(nullable NSUInteger *)charIndexes
            glyphInscriptions:(nullable NSGlyphInscription *)inscriptions
                  elasticBits:(nullable BOOL *)elasticBits {
    return [self getGlyphsInRange:glyphRange glyphs:glyphs characterIndexes:charIndexes
                 glyphInscriptions:inscriptions elasticBits:elasticBits bidiLevels:NULL];
}

- (NSUInteger)getGlyphsInRange:(NSRange)glyphRange glyphs:(nullable NSGlyph *)glyphs
                    properties:(nullable NSInteger *)props
              characterIndexes:(nullable NSUInteger *)charIndexes
                    bidiLevels:(nullable unsigned char *)bidiLevels {
    [self _generateGlyphsIfNeeded];
    NSUInteger count = [_glyphs count];
    if (glyphRange.location >= count) return 0;
    NSUInteger len = glyphRange.length;
    if (glyphRange.location + len > count) len = count - glyphRange.location;
    for (NSUInteger i = 0; i < len; i++) {
        NSUInteger gi = glyphRange.location + i;
        _UIFGlyphRecord *g = [_glyphs objectAtIndex:gi];
        if (glyphs) glyphs[i] = g->glyph;
        if (props) props[i] = [self propertyForGlyphAtIndex:gi];
        if (charIndexes) charIndexes[i] = g->charIndex;
        if (bidiLevels) bidiLevels[i] = g->bidiLevel;
    }
    return len;
}

- (NSUInteger)getGlyphs:(NSGlyph *)glyphs range:(NSRange)glyphRange {
    [self _generateGlyphsIfNeeded];
    NSUInteger count = [_glyphs count];
    if (glyphRange.location >= count) return 0;
    NSUInteger len = glyphRange.length;
    if (glyphRange.location + len > count) len = count - glyphRange.location;
    NSUInteger out = 0;
    for (NSUInteger i = 0; i < len; i++) {
        _UIFGlyphRecord *g = [_glyphs objectAtIndex:glyphRange.location + i];
        if (g->notShown) continue;
        if (glyphs) glyphs[out] = g->glyph;
        out++;
    }
    return out;
}

- (void)setNotShownAttribute:(BOOL)flag forGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return;
    ((_UIFGlyphRecord *)[_glyphs objectAtIndex:glyphIndex])->notShown = flag;
}

- (BOOL)notShownAttributeForGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return NO;
    return ((_UIFGlyphRecord *)[_glyphs objectAtIndex:glyphIndex])->notShown;
}

- (void)setDrawsOutsideLineFragment:(BOOL)flag forGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return;
    ((_UIFGlyphRecord *)[_glyphs objectAtIndex:glyphIndex])->drawsOutside = flag;
}

- (BOOL)drawsOutsideLineFragmentForGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return NO;
    return ((_UIFGlyphRecord *)[_glyphs objectAtIndex:glyphIndex])->drawsOutside;
}

- (void)setAttachmentSize:(NSSize)attachmentSize forGlyphRange:(NSRange)glyphRange {
    [self _generateGlyphsIfNeeded];
    NSUInteger count = [_glyphs count];
    if (glyphRange.location >= count) return;
    NSUInteger end = NSMaxRange(glyphRange);
    if (end > count) end = count;
    for (NSUInteger i = glyphRange.location; i < end; i++)
        ((_UIFGlyphRecord *)[_glyphs objectAtIndex:i])->attachmentSize = attachmentSize;
}

- (NSSize)attachmentSizeForGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return NSZeroSize;
    return ((_UIFGlyphRecord *)[_glyphs objectAtIndex:glyphIndex])->attachmentSize;
}

- (void)setEllipsisGlyphAttribute:(BOOL)flag forGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return;
    ((_UIFGlyphRecord *)[_glyphs objectAtIndex:glyphIndex])->ellipsis = flag;
}

- (void)setTextContainer:(NSTextContainer *)container forGlyphRange:(NSRange)glyphRange {
    for (_UIFLineFragment *f in _lineFragments) {
        if (NSIntersectionRange(f->glyphRange, glyphRange).length > 0)
            f->container = container;
    }
}

- (void)setLineFragmentRect:(NSRect)fragmentRect forGlyphRange:(NSRange)glyphRange usedRect:(NSRect)usedRect {
    for (_UIFLineFragment *f in _lineFragments) {
        if (f->glyphRange.location == glyphRange.location && f->glyphRange.length == glyphRange.length) {
            f->rect = fragmentRect;
            f->usedRect = usedRect;
            return;
        }
    }
    _UIFLineFragment *f = [[_UIFLineFragment alloc] init];
    f->glyphRange = glyphRange;
    f->rect = fragmentRect;
    f->usedRect = usedRect;
    if ([_textContainers count] > 0) f->container = [_textContainers objectAtIndex:0];
    [_lineFragments addObject:f];
}

- (void)setLineFragmentRect:(NSRect)fragmentRect forGlyphRange:(NSRange)glyphRange usedRect:(NSRect)usedRect baselineOffset:(CGFloat)baselineOffset {
    (void)baselineOffset;
    [self setLineFragmentRect:fragmentRect forGlyphRange:glyphRange usedRect:usedRect];
}

- (void)setLocation:(NSPoint)location forStartOfGlyphRange:(NSRange)glyphRange coalesceRuns:(BOOL)coalesce {
    (void)coalesce;
    [self _generateGlyphsIfNeeded];
    if (glyphRange.location >= [_glyphs count]) return;
    _UIFGlyphRecord *g = [_glyphs objectAtIndex:glyphRange.location];
    g->hasLocation = YES;
    g->location = location;
}

- (void)setLocation:(NSPoint)location forStartOfGlyphRange:(NSRange)glyphRange {
    [self setLocation:location forStartOfGlyphRange:glyphRange coalesceRuns:YES];
}

- (void)setLocations:(NSPoint *)locations startingGlyphIndexes:(NSUInteger *)glyphIndexes count:(NSUInteger)count forGlyphRange:(NSRange)glyphRange {
    for (NSUInteger i = 0; i < count; i++) {
        NSUInteger start = glyphIndexes[i];
        NSRange r;
        if (i + 1 < count) r = NSMakeRange(start, glyphIndexes[i + 1] - start);
        else r = NSMakeRange(start, NSMaxRange(glyphRange) - start);
        [self setLocation:locations[i] forStartOfGlyphRange:r coalesceRuns:NO];
    }
}

- (void)setExtraLineFragmentRect:(NSRect)fragmentRect usedRect:(NSRect)usedRect textContainer:(NSTextContainer *)container {
    _extraLineFragmentRect = fragmentRect;
    _extraLineFragmentUsedRect = usedRect;
    _extraLineFragmentTextContainer = container;
}

- (NSRect)extraLineFragmentRect { return _extraLineFragmentRect; }
- (NSRect)extraLineFragmentUsedRect { return _extraLineFragmentUsedRect; }
- (NSTextContainer *)extraLineFragmentTextContainer { return _extraLineFragmentTextContainer; }

- (void)_commonLayoutRebuild {
    [_lineFragments removeAllObjects];
    _layoutValid = YES;
    if (!_textStorage || [_textContainers count] == 0) return;
    NSString *str = [_textStorage string];
    NSUInteger totalLen = [str length];
    if (totalLen == 0) return;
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
        if ([psObj isKindOfClass:[NSParagraphStyle class]]) ps = (NSParagraphStyle *)psObj;
        else ps = [NSParagraphStyle defaultParagraphStyle];
        NSUInteger lineStart = pos;
        NSUInteger lineEnd = pos;
        NSUInteger lastSpace = NSNotFound;
        BOOL hitNewline = NO;
        while (lineEnd < totalLen && (lineEnd - lineStart) < maxCharsPerLine) {
            unichar ch = [str characterAtIndex:lineEnd];
            if (ch == '\n') { lineEnd++; hitNewline = YES; break; }
            if (ch == ' ' || ch == '\t') lastSpace = lineEnd;
            lineEnd++;
        }
        if (!hitNewline && lineEnd < totalLen &&
            ps.lineBreakMode == NSLineBreakByWordWrapping &&
            lastSpace != NSNotFound && lastSpace > lineStart)
            lineEnd = lastSpace + 1;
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
        frag->rect = NSMakeRect(0.0, y, tc.size.width, lineHeight);
        frag->usedRect = NSMakeRect(0.0, y, usedW, lineHeight);
        frag->container = tc;
        [_lineFragments addObject:frag];
        y += lineHeight + ps.lineSpacing + (hitNewline ? ps.paragraphSpacing : 0.0);
        pos = lineEnd;
        lineCount++;
    }
}

- (void)_rebuildLayoutIfNeeded {
    if (_layoutValid) return;
    [self _generateGlyphsIfNeeded];
    [self _commonLayoutRebuild];
}

- (NSRange)glyphRangeForTextContainer:(NSTextContainer *)container {
    if (container.layoutManager != self) {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSInvalidArgumentException
                    format:@"%@: text container %p does not belong to layout manager %p",
                    methodName, container, self];
    }
    [self _rebuildLayoutIfNeeded];
    NSUInteger start = NSNotFound, end = 0;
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
        if (glyphIndex >= f->glyphRange.location && glyphIndex < NSMaxRange(f->glyphRange))
            return f;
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

- (NSRect)lineFragmentRectForGlyphAtIndex:(NSUInteger)glyphIndex
                           effectiveRange:(nullable NSRangePointer)effectiveGlyphRange
                  withoutAdditionalLayout:(BOOL)flag {
    if (flag) {
        if (!_layoutValid) {
            if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(NSNotFound, 0);
            return NSZeroRect;
        }
        for (_UIFLineFragment *f in _lineFragments) {
            if (glyphIndex >= f->glyphRange.location && glyphIndex < NSMaxRange(f->glyphRange)) {
                if (effectiveGlyphRange) *effectiveGlyphRange = f->glyphRange;
                return f->rect;
            }
        }
        if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(NSNotFound, 0);
        return NSZeroRect;
    }
    return [self lineFragmentRectForGlyphAtIndex:glyphIndex effectiveRange:effectiveGlyphRange];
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

- (NSRect)lineFragmentUsedRectForGlyphAtIndex:(NSUInteger)glyphIndex
                               effectiveRange:(nullable NSRangePointer)effectiveGlyphRange
                          withoutAdditionalLayout:(BOOL)flag {
    if (flag) {
        if (!_layoutValid) {
            if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(NSNotFound, 0);
            return NSZeroRect;
        }
        for (_UIFLineFragment *f in _lineFragments) {
            if (glyphIndex >= f->glyphRange.location && glyphIndex < NSMaxRange(f->glyphRange)) {
                if (effectiveGlyphRange) *effectiveGlyphRange = f->glyphRange;
                return f->usedRect;
            }
        }
        if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(NSNotFound, 0);
        return NSZeroRect;
    }
    return [self lineFragmentUsedRectForGlyphAtIndex:glyphIndex effectiveRange:effectiveGlyphRange];
}

- (NSRect)lineFragmentUsedRectForGlyphAtIndex:(NSUInteger)glyphIndex
                               effectiveRange:(nullable NSRangePointer)effectiveGlyphRange
                                  allowLayout:(BOOL)flag {
    return [self lineFragmentUsedRectForGlyphAtIndex:glyphIndex effectiveRange:effectiveGlyphRange withoutAdditionalLayout:!flag];
}

- (NSPoint)locationForGlyphAtIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    _UIFLineFragment *f = [self _fragmentForGlyphAtIndex:glyphIndex];
    CGFloat pad = f && f->container ? f->container.lineFragmentPadding : 0.0;
    CGFloat x = pad + (CGFloat)glyphIndex * _defaultGlyphAdvance;
    CGFloat y = (f ? f->rect.size.height : _defaultLineHeight) * 0.8;
    if (glyphIndex < [_glyphs count]) {
        _UIFGlyphRecord *g = [_glyphs objectAtIndex:glyphIndex];
        if (g->hasLocation) return g->location;
        for (NSInteger j = (NSInteger)glyphIndex - 1; j >= 0; j--) {
            _UIFGlyphRecord *pg = [_glyphs objectAtIndex:(NSUInteger)j];
            if (pg->hasLocation) {
                NSPoint p = pg->location;
                p.x += (CGFloat)(glyphIndex - (NSUInteger)j) * _defaultGlyphAdvance;
                return p;
            }
            if (f && (NSUInteger)j < f->glyphRange.location) break;
        }
    }
    return NSMakePoint(x, y);
}

- (NSTextContainer *)textContainerForGlyphAtIndex:(NSUInteger)glyphIndex
                                   effectiveRange:(nullable NSRangePointer)effectiveGlyphRange {
    if (!_hasGlyphStorage || [_textContainers count] == 0) {
        if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(0, 0);
        return nil;
    }
    _UIFLineFragment *f = [self _fragmentForGlyphAtIndex:glyphIndex];
    if (!f) {
        if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(0, 0);
        return nil;
    }
    if (effectiveGlyphRange) *effectiveGlyphRange = f->glyphRange;
    return f->container;
}

- (NSTextContainer *)textContainerForGlyphAtIndex:(NSUInteger)glyphIndex
                                   effectiveRange:(nullable NSRangePointer)effectiveGlyphRange
                          withoutAdditionalLayout:(BOOL)flag {
    if (flag) {
        if (!_layoutValid) {
            if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(NSNotFound, 0);
            return nil;
        }
        return [self textContainerForGlyphAtIndex:glyphIndex effectiveRange:effectiveGlyphRange withoutAdditionalLayout:NO];
    }
    return [self textContainerForGlyphAtIndex:glyphIndex effectiveRange:effectiveGlyphRange];
}

- (NSRect)usedRectForTextContainer:(NSTextContainer *)container {
    [self _rebuildLayoutIfNeeded];
    NSRect result = NSZeroRect;
    BOOL first = YES;
    for (_UIFLineFragment *f in _lineFragments) {
        if (f->container != container) continue;
        if (first) { result = f->usedRect; first = NO; }
        else result = NSUnionRect(result, f->usedRect);
    }
    return result;
}

- (NSRange)glyphRangeForCharacterRange:(NSRange)charRange
                  actualCharacterRange:(nullable NSRangePointer)actualCharRange {
    if (!_hasGlyphStorage) {
        if (actualCharRange) *actualCharRange = NSMakeRange(0, 0);
        return NSMakeRange(0, 0);
    }
    [self _generateGlyphsIfNeeded];
    NSUInteger len = [self lengthOfStorage];
    NSUInteger loc = charRange.location > len ? len : charRange.location;
    NSUInteger maxLen = len - loc;
    NSUInteger l = charRange.length > maxLen ? maxLen : charRange.length;
    NSRange actual = NSMakeRange(loc, l);
    if (actualCharRange) *actualCharRange = actual;
    if (l == 0) return NSMakeRange(loc, 0);
    NSUInteger gStart = [self glyphIndexForCharacterAtIndex:loc];
    NSUInteger gEnd = [self glyphIndexForCharacterAtIndex:loc + l - 1];
    if (gEnd < gStart) gEnd = gStart;
    return NSMakeRange(gStart, gEnd - gStart + 1);
}

- (NSRange)characterRangeForGlyphRange:(NSRange)glyphRange
                      actualGlyphRange:(nullable NSRangePointer)actualGlyphRange {
    if (!_hasGlyphStorage) {
        if (actualGlyphRange) *actualGlyphRange = NSMakeRange(0, 0);
        return NSMakeRange(0, 0);
    }
    [self _generateGlyphsIfNeeded];
    NSUInteger len = [_glyphs count];
    if (glyphRange.location >= len) {
        if (actualGlyphRange) *actualGlyphRange = NSMakeRange(glyphRange.location, 0);
        return NSMakeRange([self lengthOfStorage], 0);
    }
    NSUInteger l = glyphRange.length;
    if (glyphRange.location + l > len) l = len - glyphRange.location;
    NSRange actual = NSMakeRange(glyphRange.location, l);
    if (actualGlyphRange) *actualGlyphRange = actual;
    if (l == 0) return NSMakeRange([self characterIndexForGlyphAtIndex:glyphRange.location], 0);
    NSUInteger cStart = [self characterIndexForGlyphAtIndex:glyphRange.location];
    NSUInteger cEnd;
    if (glyphRange.location + l < len)
        cEnd = [self characterIndexForGlyphAtIndex:glyphRange.location + l];
    else
        cEnd = [self characterIndexForGlyphAtIndex:glyphRange.location + l - 1] + 1;
    if (cEnd <= cStart) cEnd = cStart + 1;
    return NSMakeRange(cStart, cEnd - cStart);
}

- (NSUInteger)firstUnlaidCharacterIndex {
    NSUInteger len = [self lengthOfStorage];
    if (!_layoutValid) return 0;
    return len;
}

- (NSUInteger)firstUnlaidGlyphIndex {
    NSUInteger count = [self numberOfGlyphs];
    if (!_layoutValid) return 0;
    return count;
}

- (void)getFirstUnlaidCharacterIndex:(nullable NSUInteger *)charIndex glyphIndex:(nullable NSUInteger *)glyphIndex {
    if (charIndex) *charIndex = [self firstUnlaidCharacterIndex];
    if (glyphIndex) *glyphIndex = [self firstUnlaidGlyphIndex];
}

- (NSRange)rangeOfNominallySpacedGlyphsContainingIndex:(NSUInteger)glyphIndex {
    [self _generateGlyphsIfNeeded];
    if (glyphIndex >= [_glyphs count]) return NSMakeRange(0, 0);
    if ([self notShownAttributeForGlyphAtIndex:glyphIndex])
        return NSMakeRange(glyphIndex, 1);
    _UIFLineFragment *f = [self _fragmentForGlyphAtIndex:glyphIndex];
    if (!f) return NSMakeRange(glyphIndex, 1);
    NSUInteger end = glyphIndex + 1;
    while (end < NSMaxRange(f->glyphRange) && ![self notShownAttributeForGlyphAtIndex:end])
        end++;
    NSUInteger effStart = glyphIndex;
    while (effStart > f->glyphRange.location && ![self notShownAttributeForGlyphAtIndex:effStart - 1])
        effStart--;
    return NSMakeRange(effStart, end - effStart);
}

- (NSRect)boundingRectForGlyphRange:(NSRange)glyphRange inTextContainer:(NSTextContainer *)container {
    [self _generateGlyphsIfNeeded];
    [self _rebuildLayoutIfNeeded];
    NSRect result = NSZeroRect;
    BOOL first = YES;
    for (_UIFLineFragment *f in _lineFragments) {
        if (f->container != container) continue;
        NSRange inter = NSIntersectionRange(f->glyphRange, glyphRange);
        if (inter.length == 0 && !(glyphRange.length == 0 && (glyphRange.location >= f->glyphRange.location && glyphRange.location < NSMaxRange(f->glyphRange))))
            continue;
        NSRect r = f->usedRect;
        if (first) { result = r; first = NO; }
        else result = NSUnionRect(result, r);
    }
    return result;
}

- (NSRect *)rectArrayForGlyphRange:(NSRange)glyphRange
             withinSelectedGlyphRange:(NSRange)selectedGlyphRange
                      inTextContainer:(NSTextContainer *)container
                             rectCount:(NSUInteger *)rectCount {
    (void)selectedGlyphRange;
    if (rectCount) *rectCount = 0;
    if (!_rectCache) {
        _rectCacheCapacity = 16;
        _rectCache = (NSRect *)calloc(_rectCacheCapacity, sizeof(NSRect));
    }
    if (!_rectCache) return NULL;
    [self _generateGlyphsIfNeeded];
    [self _rebuildLayoutIfNeeded];
    NSUInteger count = 0;
    for (_UIFLineFragment *f in _lineFragments) {
        if (f->container != container) continue;
        if (NSIntersectionRange(f->glyphRange, glyphRange).length == 0) continue;
        if (count >= _rectCacheCapacity) {
            _rectCacheCapacity *= 2;
            _rectCache = (NSRect *)realloc(_rectCache, _rectCacheCapacity * sizeof(NSRect));
        }
        _rectCache[count++] = f->rect;
    }
    if (rectCount) *rectCount = count;
    return _rectCache;
}

- (NSRect *)rectArrayForCharacterRange:(NSRange)charRange
            withinSelectedCharacterRange:(NSRange)selectedCharRange
                         inTextContainer:(NSTextContainer *)container
                                rectCount:(NSUInteger *)rectCount {
    (void)selectedCharRange;
    NSRange gr = [self glyphRangeForCharacterRange:charRange actualCharacterRange:NULL];
    return [self rectArrayForGlyphRange:gr withinSelectedGlyphRange:NSMakeRange(NSNotFound, 0)
                        inTextContainer:container rectCount:rectCount];
}

- (void)enumerateLineFragmentsForGlyphRange:(NSRange)glyphRange usingBlock:(void (^)(NSRect rect, NSRect usedRect, NSTextContainer *container, NSRange glyphRange, BOOL *stop))block {
    if (!block) return;
    [self _rebuildLayoutIfNeeded];
    BOOL stop = NO;
    for (_UIFLineFragment *f in _lineFragments) {
        if (NSIntersectionRange(f->glyphRange, glyphRange).length == 0 && glyphRange.length != 0) continue;
        block(f->rect, f->usedRect, f->container, f->glyphRange, &stop);
        if (stop) break;
    }
}

- (void)enumerateEnclosingRectsForGlyphRange:(NSRange)glyphRange withinSelectedGlyphRange:(NSRange)selectedGlyphRange inTextContainer:(NSTextContainer *)container usingBlock:(void (^)(NSRect rect, BOOL *stop))block {
    if (!block) return;
    NSUInteger count = 0;
    NSRect *rects = [self rectArrayForGlyphRange:glyphRange withinSelectedGlyphRange:selectedGlyphRange inTextContainer:container rectCount:&count];
    BOOL stop = NO;
    for (NSUInteger i = 0; i < count; i++) {
        block(rects[i], &stop);
        if (stop) break;
    }
}

- (void)enumerateEnclosingRectsForCharacterRange:(NSRange)charRange withinSelectedCharacterRange:(NSRange)selectedCharRange inTextContainer:(NSTextContainer *)container usingBlock:(void (^)(NSRect rect, BOOL *stop))block {
    NSRange gr = [self glyphRangeForCharacterRange:charRange actualCharacterRange:NULL];
    [self enumerateEnclosingRectsForGlyphRange:gr withinSelectedGlyphRange:selectedCharRange inTextContainer:container usingBlock:block];
}

- (NSRange)glyphRangeForBoundingRect:(NSRect)bounds inTextContainer:(NSTextContainer *)container {
    [self _rebuildLayoutIfNeeded];
    NSUInteger start = NSNotFound, end = 0;
    for (_UIFLineFragment *f in _lineFragments) {
        if (f->container != container) continue;
        if (NSIntersectsRect(bounds, f->rect)) {
            if (start == NSNotFound) start = f->glyphRange.location;
            end = NSMaxRange(f->glyphRange);
        }
    }
    if (start == NSNotFound) return NSMakeRange(0, 0);
    return NSMakeRange(start, end - start);
}

- (NSRange)glyphRangeForBoundingRectWithoutAdditionalLayout:(NSRect)bounds inTextContainer:(NSTextContainer *)container {
    if (!_layoutValid) return NSMakeRange(0, 0);
    NSUInteger start = NSNotFound, end = 0;
    for (_UIFLineFragment *f in _lineFragments) {
        if (f->container != container) continue;
        if (NSIntersectsRect(bounds, f->rect)) {
            if (start == NSNotFound) start = f->glyphRange.location;
            end = NSMaxRange(f->glyphRange);
        }
    }
    if (start == NSNotFound) return NSMakeRange(0, 0);
    return NSMakeRange(start, end - start);
}

- (NSUInteger)glyphIndexForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container fractionOfDistanceThroughGlyph:(nullable CGFloat *)fraction {
    [self _generateGlyphsIfNeeded];
    [self _rebuildLayoutIfNeeded];
    NSUInteger count = [self numberOfGlyphs];
    if (count == 0) {
        if (fraction) *fraction = 0.0;
        return 0;
    }
    for (_UIFLineFragment *f in _lineFragments) {
        if (f->container != container) continue;
        if (point.y >= f->rect.origin.y && point.y < NSMaxY(f->rect)) {
            CGFloat x = point.x - f->rect.origin.x;
            NSUInteger idx = f->glyphRange.location;
            if (x > 0) idx += (NSUInteger)floor((double)(x / _defaultGlyphAdvance));
            if (idx >= NSMaxRange(f->glyphRange)) idx = NSMaxRange(f->glyphRange) - 1;
            if (fraction) {
                CGFloat local = x - (CGFloat)(idx - f->glyphRange.location) * _defaultGlyphAdvance;
                CGFloat fr = local / _defaultGlyphAdvance;
                if (fr < 0) fr = 0; if (fr > 1) fr = 1;
                *fraction = fr;
            }
            return idx;
        }
    }
    if (fraction) *fraction = 0.0;
    return count - 1;
}

- (NSUInteger)glyphIndexForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container {
    return [self glyphIndexForPoint:point inTextContainer:container fractionOfDistanceThroughGlyph:NULL];
}

- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container {
    CGFloat fr = 0.0;
    [self glyphIndexForPoint:point inTextContainer:container fractionOfDistanceThroughGlyph:&fr];
    return fr;
}

- (NSUInteger)characterIndexForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container fractionOfDistanceBetweenInsertionPoints:(nullable CGFloat *)fraction {
    NSUInteger gi = [self glyphIndexForPoint:point inTextContainer:container fractionOfDistanceThroughGlyph:fraction];
    return [self characterIndexForGlyphAtIndex:gi];
}

- (NSRect)layoutRectForTextBlock:(id)block glyphRange:(NSRange)glyphRange { (void)block; (void)glyphRange; return NSZeroRect; }
- (NSRect)boundsRectForTextBlock:(id)block glyphRange:(NSRange)glyphRange { (void)block; (void)glyphRange; return NSZeroRect; }
- (NSRect)layoutRectForTextBlock:(id)block atIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange {
    (void)block; (void)glyphIndex;
    if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(NSNotFound, 0);
    return NSZeroRect;
}
- (NSRect)boundsRectForTextBlock:(id)block atIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange {
    (void)block; (void)glyphIndex;
    if (effectiveGlyphRange) *effectiveGlyphRange = NSMakeRange(NSNotFound, 0);
    return NSZeroRect;
}
- (void)setLayoutRect:(NSRect)rect forTextBlock:(id)block glyphRange:(NSRange)glyphRange { (void)rect; (void)block; (void)glyphRange; }
- (void)setBoundsRect:(NSRect)rect forTextBlock:(id)block glyphRange:(NSRange)glyphRange { (void)rect; (void)block; (void)glyphRange; }
- (NSRange)truncatedGlyphRangeInLineFragmentForGlyphAtIndex:(NSUInteger)glyphIndex {
    [self lineFragmentRectForGlyphAtIndex:glyphIndex effectiveRange:NULL];
    return NSMakeRange(NSNotFound, 0);
}

/* Temporary attributes */
- (void)_clearTemporaryAttributes {
    _temporaryAttributes = nil;
}

- (void)_clearTemporaryAttributesForCharacterRange:(NSRange)charRange changeInLength:(NSInteger)delta {
    if (!_temporaryAttributes) return;
    NSInteger oldCount = (NSInteger)[_temporaryAttributes count];
    NSInteger loc = (NSInteger)charRange.location;
    if (loc < 0) loc = 0;
    if (loc > oldCount) loc = oldCount;
    NSInteger oldLen = (NSInteger)charRange.length;
    if (oldLen < 0) oldLen = 0;
    if (loc + oldLen > oldCount) oldLen = oldCount - loc;
    NSInteger newLen = oldLen + delta;
    if (newLen < 0) newLen = 0;
    [_temporaryAttributes replaceObjectsInRange:NSMakeRange((NSUInteger)loc, (NSUInteger)oldLen)
                                     withObject:@{}
                                         length:(NSUInteger)newLen];
}

- (void)_ensureTempStorage {
    if (_temporaryAttributes) return;
    _temporaryAttributes = [[_UIFTempAttrStorage alloc] init];
    [_temporaryAttributes insertObject:@{} range:NSMakeRange(0, [self lengthOfStorage])];
}

- (NSDictionary *)temporaryAttributesAtCharacterIndex:(NSUInteger)charIndex
                                       effectiveRange:(nullable NSRangePointer)effectiveCharRange {
    if (!_temporaryAttributes) {
        if (effectiveCharRange) *effectiveCharRange = NSMakeRange(0, [self lengthOfStorage]);
        return @{};
    }
    NSUInteger count = [_temporaryAttributes count];
    if (charIndex < count)
        return [_temporaryAttributes objectAtIndex:charIndex effectiveRange:effectiveCharRange];
    if (effectiveCharRange) {
        NSUInteger len = [self lengthOfStorage];
        if (charIndex < len) *effectiveCharRange = NSMakeRange(count, len - count);
        else *effectiveCharRange = NSMakeRange(charIndex, 1);
    }
    return @{};
}

- (void)setTemporaryAttributes:(NSDictionary *)attrs forCharacterRange:(NSRange)charRange {
    if (charRange.length == 0) return;
    if (!_temporaryAttributes) {
        if ([attrs count] == 0) return;
        [self _ensureTempStorage];
    }
    NSUInteger count = [_temporaryAttributes count];
    NSRange inter = NSIntersectionRange(charRange, NSMakeRange(0, count));
    if (inter.length == 0) return;
    [_temporaryAttributes replaceObjectsInRange:inter withObject:(attrs ?: @{}) length:inter.length];
    [self invalidateDisplayForCharacterRange:inter];
}

- (void)addTemporaryAttributes:(NSDictionary *)attrs forCharacterRange:(NSRange)charRange {
    if (charRange.length == 0) return;
    if (!_temporaryAttributes) [self _ensureTempStorage];
    NSUInteger count = [_temporaryAttributes count];
    NSRange inter = NSIntersectionRange(charRange, NSMakeRange(0, count));
    if (inter.length > 0) {
        NSUInteger pos = inter.location;
        NSUInteger remaining = inter.length;
        while (remaining > 0) {
            NSRange eff = NSMakeRange(0, 0);
            NSDictionary *cur = [_temporaryAttributes objectAtIndex:pos effectiveRange:&eff];
            NSMutableDictionary *mut = [cur mutableCopy];
            [mut addEntriesFromDictionary:attrs];
            NSUInteger chunk = NSMaxRange(eff) - pos;
            if (chunk > remaining) chunk = remaining;
            if (chunk > 0) {
                [_temporaryAttributes replaceObjectsInRange:NSMakeRange(pos, chunk) withObject:mut length:chunk];
                pos += chunk;
                remaining -= chunk;
            } else break;
        }
    }
    [self invalidateDisplayForCharacterRange:inter];
}

- (void)addTemporaryAttribute:(NSString *)attrName value:(id)value forCharacterRange:(NSRange)charRange {
    if (charRange.length == 0) return;
    if (!_temporaryAttributes) [self _ensureTempStorage];
    NSUInteger count = [_temporaryAttributes count];
    NSRange inter = NSIntersectionRange(charRange, NSMakeRange(0, count));
    if (inter.length > 0) {
        NSUInteger pos = inter.location;
        NSUInteger remaining = inter.length;
        while (remaining > 0) {
            NSRange eff = NSMakeRange(0, 0);
            NSDictionary *cur = [_temporaryAttributes objectAtIndex:pos effectiveRange:&eff];
            NSMutableDictionary *mut = [cur mutableCopy];
            if (attrName && value) [mut setObject:value forKey:attrName];
            NSUInteger chunk = NSMaxRange(eff) - pos;
            if (chunk > remaining) chunk = remaining;
            if (chunk > 0) {
                [_temporaryAttributes replaceObjectsInRange:NSMakeRange(pos, chunk) withObject:mut length:chunk];
                pos += chunk;
                remaining -= chunk;
            } else break;
        }
    }
    [self invalidateDisplayForCharacterRange:inter];
}

- (void)removeTemporaryAttribute:(NSString *)attrName forCharacterRange:(NSRange)charRange {
    if (!_temporaryAttributes || charRange.length == 0) return;
    NSUInteger count = [_temporaryAttributes count];
    NSRange inter = NSIntersectionRange(charRange, NSMakeRange(0, count));
    if (inter.length > 0) {
        NSUInteger pos = inter.location;
        NSUInteger remaining = inter.length;
        while (remaining > 0) {
            NSRange eff = NSMakeRange(0, 0);
            NSDictionary *cur = [_temporaryAttributes objectAtIndex:pos effectiveRange:&eff];
            NSMutableDictionary *mut = [cur mutableCopy];
            if (attrName) [mut removeObjectForKey:attrName];
            NSUInteger chunk = NSMaxRange(eff) - pos;
            if (chunk > remaining) chunk = remaining;
            if (chunk > 0) {
                [_temporaryAttributes replaceObjectsInRange:NSMakeRange(pos, chunk) withObject:mut length:chunk];
                pos += chunk;
                remaining -= chunk;
            } else break;
        }
    }
    [self invalidateDisplayForCharacterRange:inter];
}

- (id)temporaryAttribute:(NSString *)attrName atCharacterIndex:(NSUInteger)location effectiveRange:(nullable NSRangePointer)range {
    return [[self temporaryAttributesAtCharacterIndex:location effectiveRange:range] objectForKey:attrName];
}

- (NSDictionary *)temporaryAttributesAtCharacterIndex:(NSUInteger)location
                              longestEffectiveRange:(nullable NSRangePointer)range
                                            inRange:(NSRange)rangeLimit {
    NSRange eff = NSMakeRange(0, 0);
    NSDictionary *attrs = [self temporaryAttributesAtCharacterIndex:location effectiveRange:&eff];
    if (range) {
        NSUInteger limitEnd = NSMaxRange(rangeLimit);
        NSUInteger textLen = [self lengthOfStorage];
        if (limitEnd > textLen) limitEnd = textLen;
        NSUInteger start = eff.location;
        NSUInteger end = NSMaxRange(eff);
        while (end < limitEnd) {
            NSRange next = NSMakeRange(0, 0);
            NSDictionary *a = [self temporaryAttributesAtCharacterIndex:end effectiveRange:&next];
            if (![a isEqualToDictionary:attrs]) break;
            end = NSMaxRange(next);
        }
        while (start > rangeLimit.location) {
            NSRange prev = NSMakeRange(0, 0);
            NSDictionary *a = [self temporaryAttributesAtCharacterIndex:start - 1 effectiveRange:&prev];
            if (![a isEqualToDictionary:attrs]) break;
            start = prev.location;
        }
        *range = NSIntersectionRange(rangeLimit, NSMakeRange(start, end - start));
    }
    return attrs;
}

- (id)temporaryAttribute:(NSString *)attrName atCharacterIndex:(NSUInteger)location
     longestEffectiveRange:(nullable NSRangePointer)range inRange:(NSRange)rangeLimit {
    NSRange eff = NSMakeRange(0, 0);
    id val = [self temporaryAttribute:attrName atCharacterIndex:location effectiveRange:&eff];
    if (range) {
        NSUInteger limitEnd = NSMaxRange(rangeLimit);
        NSUInteger textLen = [self lengthOfStorage];
        if (limitEnd > textLen) limitEnd = textLen;
        NSUInteger start = eff.location;
        NSUInteger end = NSMaxRange(eff);
        while (end < limitEnd) {
            NSRange next = NSMakeRange(0, 0);
            id v = [self temporaryAttribute:attrName atCharacterIndex:end effectiveRange:&next];
            if (v != val && ![v isEqual:val]) break;
            end = NSMaxRange(next);
        }
        while (start > rangeLimit.location) {
            NSRange prev = NSMakeRange(0, 0);
            id v = [self temporaryAttribute:attrName atCharacterIndex:start - 1 effectiveRange:&prev];
            if (v != val && ![v isEqual:val]) break;
            start = prev.location;
        }
        *range = NSIntersectionRange(rangeLimit, NSMakeRange(start, end - start));
    }
    return val;
}

- (id)_temporaryAttribute:(NSString *)attrName atCharacterIndex:(NSUInteger)location effectiveRange:(nullable NSRangePointer)range {
    return [self temporaryAttribute:attrName atCharacterIndex:location effectiveRange:range];
}
- (id)_temporaryAttribute:(NSString *)attrName atCharacterIndex:(NSUInteger)location longestEffectiveRange:(nullable NSRangePointer)range inRange:(NSRange)rangeLimit {
    return [self temporaryAttribute:attrName atCharacterIndex:location longestEffectiveRange:range inRange:rangeLimit];
}
- (NSDictionary *)_temporaryAttributesAtCharacterIndex:(NSUInteger)location longestEffectiveRange:(nullable NSRangePointer)range inRange:(NSRange)rangeLimit {
    return [self temporaryAttributesAtCharacterIndex:location longestEffectiveRange:range inRange:rangeLimit];
}

/* Drawing / misc */
- (void)showPackedGlyphs:(char *)glyphs length:(NSUInteger)length glyphRange:(NSRange)glyphRange atPoint:(NSPoint)point font:(id)font color:(id)color printingAdjustment:(NSSize)printingAdjustment {
    (void)glyphs; (void)length; (void)glyphRange; (void)point; (void)font; (void)color; (void)printingAdjustment;
}
- (void)drawBackgroundForGlyphRange:(NSRange)glyphRange atPoint:(NSPoint)origin { (void)glyphRange; (void)origin; }
- (void)drawGlyphsForGlyphRange:(NSRange)glyphRange atPoint:(NSPoint)origin { (void)glyphRange; (void)origin; }
- (void)drawUnderlineForGlyphRange:(NSRange)glyphRange underlineType:(NSInteger)underlineVal baselineOffset:(CGFloat)baselineOffset lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin {
    (void)glyphRange; (void)underlineVal; (void)baselineOffset; (void)lineRect; (void)lineGlyphRange; (void)containerOrigin;
}
- (void)underlineGlyphRange:(NSRange)glyphRange underlineType:(NSInteger)underlineVal lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin {
    (void)glyphRange; (void)underlineVal; (void)lineRect; (void)lineGlyphRange; (void)containerOrigin;
}
- (void)drawStrikethroughForGlyphRange:(NSRange)glyphRange strikethroughType:(NSInteger)strikethroughVal baselineOffset:(CGFloat)baselineOffset lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin {
    (void)glyphRange; (void)strikethroughVal; (void)baselineOffset; (void)lineRect; (void)lineGlyphRange; (void)containerOrigin;
}
- (void)strikethroughGlyphRange:(NSRange)glyphRange strikethroughType:(NSInteger)strikethroughVal lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin {
    (void)glyphRange; (void)strikethroughVal; (void)lineRect; (void)lineGlyphRange; (void)containerOrigin;
}
- (void)fillBackgroundRectArray:(const NSRect *)rectArray count:(NSUInteger)rectCount forCharacterRange:(NSRange)charRange color:(id)color {
    (void)rectArray; (void)rectCount; (void)charRange; (void)color;
}
- (void)fillMarkedBackgroundRectArray:(const NSRect *)rectArray count:(NSUInteger)rectCount forCharacterRange:(NSRange)charRange color:(id)color {
    (void)rectArray; (void)rectCount; (void)charRange; (void)color;
}
- (void)showAttachmentCell:(id)cell inRect:(NSRect)rect characterIndex:(NSUInteger)characterIndex { (void)cell; (void)rect; (void)characterIndex; }
- (void)showAttachment:(id)attachment inRect:(NSRect)rect textContainer:(NSTextContainer *)tc characterIndex:(NSUInteger)ci fast:(BOOL)fast {
    (void)attachment; (void)rect; (void)tc; (void)ci; (void)fast;
}
- (void)showCGGlyphs:(const CGGlyph *)glyphs positions:(const NSPoint *)positions count:(NSUInteger)count font:(id)font textMatrix:(CGAffineTransform)textMatrix attributes:(NSDictionary *)attributes inContext:(CGContextRef)context {
    (void)glyphs; (void)positions; (void)count; (void)font; (void)textMatrix; (void)attributes; (void)context;
}
- (void)showCGGlyphs:(const CGGlyph *)glyphs positions:(const NSPoint *)positions count:(NSUInteger)count font:(id)font matrix:(CGAffineTransform)matrix attributes:(NSDictionary *)attributes inContext:(CGContextRef)context {
    [self showCGGlyphs:glyphs positions:positions count:count font:font textMatrix:matrix attributes:attributes inContext:context];
}
- (void)_showAttachmentCell:(id)cell inRect:(NSRect)rect characterIndex:(NSUInteger)characterIndex { (void)cell; (void)rect; (void)characterIndex; }
- (void)_showCGGlyphs:(const CGGlyph *)glyphs positions:(const NSPoint *)positions count:(NSUInteger)count font:(id)font textMatrix:(CGAffineTransform)textMatrix attributes:(NSDictionary *)attributes inContext:(CGContextRef)context {
    (void)glyphs; (void)positions; (void)count; (void)font; (void)textMatrix; (void)attributes; (void)context;
}
- (void)showPackedGlyphs:(char *)glyphs length:(NSUInteger)length glyphRange:(NSRange)glyphRange atPoint:(NSPoint)point font:(id)font color:(id)color printingAdjustment:(NSSize)printingAdjustment inContext:(CGContextRef)context {
    (void)glyphs; (void)length; (void)glyphRange; (void)point; (void)font; (void)color; (void)printingAdjustment; (void)context;
}

- (CGFloat)defaultLineHeightForFont:(id)font {
    if (font && [font respondsToSelector:@selector(ascender)] && [font respondsToSelector:@selector(descender)]) {
        CGFloat asc = ((CGFloat (*)(id, SEL))objc_msgSend)(font, @selector(ascender));
        CGFloat desc = ((CGFloat (*)(id, SEL))objc_msgSend)(font, @selector(descender));
        CGFloat lead = 0.0;
        if (_usesFontLeading && [font respondsToSelector:@selector(leading)])
            lead = ((CGFloat (*)(id, SEL))objc_msgSend)(font, @selector(leading));
        CGFloat h = asc - desc + lead;
        if (h > 0) return h;
    }
    return 14.0;
}

- (CGFloat)defaultBaselineOffsetForFont:(id)font {
    if (font && [font respondsToSelector:@selector(ascender)]) {
        CGFloat asc = ((CGFloat (*)(id, SEL))objc_msgSend)(font, @selector(ascender));
        if (asc > 0) return asc;
    }
    return 11.0;
}

- (id)substituteFontForFont:(id)font {
    if (_usesScreenFonts && font && [font respondsToSelector:@selector(screenFontWithRenderingMode:)])
        return ((id (*)(id, SEL, NSInteger))objc_msgSend)(font, @selector(screenFontWithRenderingMode:), 0);
    return font;
}

- (id)firstTextView { return nil; }
- (id)textViewForBeginningOfSelection { return nil; }
- (BOOL)layoutManagerOwnsFirstResponderInWindow:(id)window { (void)window; return NO; }
- (id)rulerMarkersForTextView:(id)view paragraphStyle:(NSParagraphStyle *)style ruler:(id)ruler {
    (void)view; (void)style; (void)ruler; return @[];
}
- (id)rulerAccessoryViewForTextView:(id)view paragraphStyle:(NSParagraphStyle *)style ruler:(id)ruler enabled:(BOOL)isEnabled {
    (void)view; (void)style; (void)ruler; (void)isEnabled; return nil;
}
- (void)setViewProvider:(id)provider forTextAttachment:(id)attachment characterIndex:(NSUInteger)charIndex { (void)provider; (void)attachment; (void)charIndex; }
- (id)viewProviderForTextAttachment:(id)attachment characterIndex:(NSUInteger)charIndex { (void)attachment; (void)charIndex; return nil; }
- (void)beginScrollingForView:(id)view textContainer:(NSTextContainer *)tc { (void)view; (void)tc; }
- (void)endScrollingForView:(id)view textContainer:(NSTextContainer *)tc { (void)view; (void)tc; }
- (BOOL)isScrolling { return NO; }
- (void)setUnderlineColorForSpelling:(id)color { (void)color; }
- (id)underlineColorForSpelling { return nil; }
- (void)setUnderlineColorForTextAlternatives:(id)color { (void)color; }
- (id)underlineColorForTextAlternatives { return nil; }
- (id)renderingColorForDocumentColor:(id)color { return color; }
- (id)linkAttributesForAttributes:(id)attrs forCharacterAtIndex:(NSUInteger)charIndex { (void)charIndex; return attrs; }
- (id)linkAttributesForLink:(id)link forCharacterAtIndex:(NSUInteger)charIndex { (void)link; (void)charIndex; return nil; }
- (id)selectedTextAttributesForCharacterAtIndex:(NSUInteger)charIndex effectiveRange:(nullable NSRangePointer)range { if (range) *range = NSMakeRange(charIndex, 0); return nil; }
- (NSRange)rangeOfCharacterClusterAtIndex:(NSUInteger)charIndex type:(NSInteger)type { (void)type; return NSMakeRange(charIndex, 1); }
- (BOOL)backgroundColorProvidesOpaqueSurface { return NO; }
- (void)coordinateAccess:(void (^)(void))block { if (block) block(); }
- (void)_invalidateUsageForTextContainersInRange:(NSRange)range { (void)range; }
- (void)_updateUsageForTextContainer:(NSTextContainer *)tc addingUsedRect:(NSRect)rect { (void)tc; (void)rect; }
- (void)_recalculateUsageForTextContainerAtIndex:(NSUInteger)index { (void)index; }
- (NSRect)_validatedStoredUsageForTextContainerAtIndex:(NSUInteger)index { (void)index; return NSZeroRect; }
- (void)_invalidateInsertionPoint { }
- (void)_markSelfAsDirtyForBackgroundLayout:(id)obj { (void)obj; }
- (void)_forceDisplayToBeCorrectForViewsWithUnlaidGlyphs { }
- (void)_noteFirstTextViewVisibleCharacterRangeIfAfterIndex:(NSUInteger)index { (void)index; }
- (void)_fixSelectionAfterChangeInCharacterRange:(NSRange)range changeInLength:(NSInteger)delta { (void)range; (void)delta; }
- (void)_adjustCharacterIndicesForRawGlyphRange:(NSRange)range byDelta:(NSInteger)delta { (void)range; (void)delta; }
- (NSRange)_blockRangeForCharRange:(NSRange)range { return range; }
- (NSRange)_blockRangeForGlyphRange:(NSRange)range { return range; }
- (NSRange)_blockRowRangeForCharRange:(NSRange)range { return range; }
- (NSRange)_blockRowRangeForGlyphRange:(NSRange)range { return range; }
- (NSRange)_blockRowRangeForCharRange:(NSRange)range completeRows:(nullable BOOL *)complete { if (complete) *complete = YES; return range; }
- (NSRange)_blockRowRangeForGlyphRange:(NSRange)range completeRows:(nullable BOOL *)complete { if (complete) *complete = YES; return range; }
- (NSRange)_exactGlyphRangeForCharacterRange:(NSRange)range { return [self glyphRangeForCharacterRange:range actualCharacterRange:NULL]; }
- (NSRange)_primitiveCharacterRangeForGlyphRange:(NSRange)range actualGlyphRange:(nullable NSRangePointer)actual {
    return [self characterRangeForGlyphRange:range actualGlyphRange:actual];
}
- (NSRange)_primitiveGlyphRangeForCharacterRange:(NSRange)range actualCharacterRange:(nullable NSRangePointer)actual {
    return [self glyphRangeForCharacterRange:range actualCharacterRange:actual];
}
- (NSRange)_glyphRangeForCharacterRange:(NSRange)range actualCharacterRange:(nullable NSRangePointer)actual okToFillHoles:(BOOL)ok {
    (void)ok; return [self glyphRangeForCharacterRange:range actualCharacterRange:actual];
}
- (NSUInteger)_glyphIndexForCharacterIndex:(NSUInteger)charIndex startOfRange:(nullable NSUInteger *)start okToFillHoles:(BOOL)ok {
    (void)start; (void)ok; return [self glyphIndexForCharacterAtIndex:charIndex];
}
- (NSUInteger)_glyphIndexForCharacterIndex:(NSUInteger)charIndex startOfRange:(nullable NSUInteger *)start okToFillHoles:(BOOL)ok considerNulls:(BOOL)nulls {
    (void)start; (void)ok; (void)nulls; return [self glyphIndexForCharacterAtIndex:charIndex];
}
- (NSUInteger)_smallEncodingGlyphIndexForCharacterIndex:(NSUInteger)charIndex startOfRange:(nullable NSUInteger *)start okToFillHoles:(BOOL)ok {
    (void)start; (void)ok; return [self glyphIndexForCharacterAtIndex:charIndex];
}
- (NSUInteger)_smallEncodingGlyphIndexForCharacterIndex:(NSUInteger)charIndex startOfRange:(nullable NSUInteger *)start okToFillHoles:(BOOL)ok considerNulls:(BOOL)nulls {
    (void)start; (void)ok; (void)nulls; return [self glyphIndexForCharacterAtIndex:charIndex];
}
- (NSUInteger)_indexOfFirstGlyphInTextContainer:(NSTextContainer *)container okToFillHoles:(BOOL)ok {
    (void)ok; return [self glyphRangeForTextContainer:container].location;
}
- (NSRange)_characterRangeCurrentlyInAndAfterContainer:(NSTextContainer *)container {
    NSUInteger len = [self lengthOfStorage];
    for (NSUInteger i = 0; i < [_textContainers count]; i++) {
        if ([_textContainers objectAtIndex:i] == container)
            return NSMakeRange(i == 0 ? 0 : len, i == 0 ? len : 0);
    }
    return NSMakeRange(0, 0);
}
- (id)_selectedRanges { return nil; }
- (NSRange)_selectionRangesForInsertionPointRange:(NSRange)range { return range; }
- (void)_setCurrentAttachmentRect:(NSRect)rect index:(NSUInteger)index { (void)rect; (void)index; }
- (NSRect)_currentAttachmentRect { return NSZeroRect; }
- (NSUInteger)_currentAttachmentIndex { return 0; }
- (void)_clearCurrentAttachmentSettings { }
- (NSRect)_attachmentSizesRun { return NSZeroRect; }
- (void)_setCachedTextContainer:(NSTextContainer *)tc isVertical:(BOOL)isVertical { (void)tc; (void)isVertical; }
- (void)_setGlyphsPerLineEstimate:(NSUInteger)g integerOffsetPerLineEstimate:(CGFloat)o { (void)g; (void)o; }
- (void)_setGlyphsPerLineEstimate:(NSUInteger)g offsetPerLineEstimate:(CGFloat)o { (void)g; (void)o; }
- (void)_setRowArrayCache:(id)obj { _rowArrayCache = obj; }
- (void)_setRotation:(NSInteger)rot forGlyphAtIndex:(NSUInteger)gi { (void)rot; (void)gi; }
- (NSInteger)_rotationForGlyphAtIndex:(NSUInteger)gi effectiveRange:(nullable NSRangePointer)range { if (range) *range = NSMakeRange(gi, 1); return 0; }
- (CGFloat)baselineOffsetForGlyphAtIndex:(NSUInteger)gi { (void)gi; return 0.0; }
- (void)setBaselineOffset:(CGFloat)off forGlyphAtIndex:(NSUInteger)gi { (void)off; (void)gi; }
- (BOOL)_canDoLayout { return YES; }
- (void)_doLayoutWithFullContainerStartingAtGlyphIndex:(NSUInteger)gi nextGlyphIndex:(NSUInteger *)next {
    (void)gi; if (next) *next = [self numberOfGlyphs]; [self _rebuildLayoutIfNeeded];
}
- (void)_doOptimizedLayoutStartingAtGlyphIndex:(NSUInteger)gi forCharacterRange:(NSRange)cr inTextContainer:(NSTextContainer *)tc lineLimit:(NSUInteger)limit nextGlyphIndex:(NSUInteger *)next {
    (void)gi; (void)cr; (void)tc; (void)limit; if (next) *next = [self numberOfGlyphs]; [self _rebuildLayoutIfNeeded];
}
- (void)_invalidateDisplayIfNeeded { }
- (void)drawSpellingUnderlineForGlyphRange:(NSRange)gr spellingState:(NSInteger)state inGlyphRange:(NSRange)inGr lineFragmentRect:(NSRect)rect lineFragmentGlyphRange:(NSRange)lineGr containerOrigin:(NSPoint)origin {
    (void)gr; (void)state; (void)inGr; (void)rect; (void)lineGr; (void)origin;
}
- (void)_drawBackgroundForGlyphRange:(NSRange)gr atPoint:(NSPoint)pt { (void)gr; (void)pt; }
- (void)_drawGlyphsForGlyphRange:(NSRange)gr atPoint:(NSPoint)pt { (void)gr; (void)pt; }
- (void)_drawGlyphsForGlyphRange:(NSRange)gr atPoint:(NSPoint)pt parameters:(id)params { (void)gr; (void)pt; (void)params; }
- (void)_drawLineForGlyphRange:(NSRange)gr inContext:(CGContextRef)ctx from:(NSPoint)from to:(NSPoint)to at:(NSPoint)at thickness:(CGFloat)thickness lineOrigin:(NSPoint)origin breakForDescenders:(BOOL)brk {
    (void)gr; (void)ctx; (void)from; (void)to; (void)at; (void)thickness; (void)origin; (void)brk;
}
- (void)_drawLineForGlyphRange:(NSRange)gr inContext:(CGContextRef)ctx from:(NSPoint)from to:(NSPoint)to at:(NSPoint)at thickness:(CGFloat)thickness lineOrigin:(NSPoint)origin breakForDescenders:(BOOL)brk flipped:(BOOL)flipped {
    (void)gr; (void)ctx; (void)from; (void)to; (void)at; (void)thickness; (void)origin; (void)brk; (void)flipped;
}
- (void)_drawLineForGlyphRange:(NSRange)gr type:(NSInteger)type baselineOffset:(CGFloat)off lineFragmentRect:(NSRect)rect lineFragmentGlyphRange:(NSRange)lineGr containerOrigin:(NSPoint)origin isStrikethrough:(BOOL)strike {
    (void)gr; (void)type; (void)off; (void)rect; (void)lineGr; (void)origin; (void)strike;
}
- (id)_lineGlyphRange:(NSRange)gr type:(NSInteger)type lineFragmentRect:(NSRect)rect lineFragmentGlyphRange:(NSRange)lineGr containerOrigin:(NSPoint)origin isStrikethrough:(BOOL)strike {
    (void)gr; (void)type; (void)rect; (void)lineGr; (void)origin; (void)strike; return nil;
}
- (id)_blockDescription { return @""; }
- (id)_containerDescription { return @""; }
- (id)_glyphDescription { return @""; }
- (id)_glyphDescriptionForGlyphRange:(NSRange)range { (void)range; return @""; }
- (id)_glyphHoleDescription { return @""; }
- (id)_glyphLocationDescription { return @""; }
- (id)_glyphTreeDescription { return @""; }
- (id)_layoutHoleDescription { return @""; }
- (id)_layoutTreeDescription { return @""; }
- (id)_lineFragmentDescription { return @""; }
- (id)_lineFragmentDescription:(NSRange)range { (void)range; return @""; }
- (id)_lineFragmentDescriptionForGlyphRange:(NSRange)range includeGlyphLocations:(BOOL)include { (void)range; (void)include; return @""; }
- (id)_stringForLoggingLineFragmentForGlyphAtIndex:(NSUInteger)gi { (void)gi; return @""; }
- (NSRange)_extendedCharRangeForInvalidation:(NSRange)range editedCharRange:(NSRange)edited {
    (void)edited; return [self _uifExtendedCharRangeForRange:range];
}
- (void)_invalidateGlyphsForExtendedCharacterRange:(NSRange)range changeInLength:(NSInteger)delta {
    (void)range; (void)delta; _layoutValid = NO; [_lineFragments removeAllObjects];
}
- (void)_invalidateGlyphsForExtendedCharacterRange:(NSRange)range changeInLength:(NSInteger)delta includeBlocks:(BOOL)include {
    (void)range; (void)delta; (void)include; _layoutValid = NO; [_lineFragments removeAllObjects];
}
- (void)_invalidateLayoutForExtendedCharacterRange:(NSRange)range isSoft:(BOOL)isSoft {
    (void)range; (void)isSoft; _layoutValid = NO; [_lineFragments removeAllObjects];
}
- (void)_invalidateLayoutForExtendedCharacterRange:(NSRange)range isSoft:(BOOL)isSoft invalidateUsage:(BOOL)invalidateUsage {
    (void)range; (void)isSoft; (void)invalidateUsage; _layoutValid = NO; [_lineFragments removeAllObjects];
}
- (void)_invalidateGlyphsOnLayoutInvalidationForGlyphRange:(NSRange)range { (void)range; }
- (void)invalidateGlyphsOnLayoutInvalidationForGlyphRange:(NSRange)range { (void)range; }
- (void)_fillGlyphHoleForCharacterRange:(NSRange)range startGlyphIndex:(NSUInteger)gi desiredNumberOfCharacters:(NSUInteger)num { (void)range; (void)gi; (void)num; }
- (void)_fillLayoutHoleAtIndex:(NSUInteger)gi desiredNumberOfLines:(NSUInteger)lines { (void)gi; (void)lines; }
- (void)_fillLayoutHoleForCharacterRange:(NSRange)range desiredNumberOfLines:(NSUInteger)lines isSoft:(BOOL)isSoft { (void)range; (void)lines; (void)isSoft; }
- (void)_mergeGlyphHoles { }
- (void)_mergeLayoutHoles { }
- (void)_primitiveDeleteGlyphsInRange:(NSRange)range { (void)range; }
- (void)_simpleDeleteGlyphsInRange:(NSRange)range { (void)range; }
- (void)_simpleInsertGlyph:(NSGlyph)g atGlyphIndex:(NSUInteger)gi characterIndex:(NSUInteger)ci elastic:(BOOL)elastic {
    NSGlyph glyph = g;
    [self insertGlyphs:&glyph length:1 forStartingGlyphAtIndex:gi characterIndex:ci];
    if (elastic && gi < [_glyphs count]) ((_UIFGlyphRecord *)[_glyphs objectAtIndex:gi])->elastic = YES;
}
- (void)_insertGlyphs:(const NSGlyph *)glyphs elasticAttributes:(const BOOL *)elastic count:(NSUInteger)count atGlyphIndex:(NSUInteger)gi characterIndex:(NSUInteger)ci {
    (void)elastic; [self insertGlyphs:glyphs length:count forStartingGlyphAtIndex:gi characterIndex:ci];
}
- (void)_packedGlyphs:(void *)glyphs range:(NSRange)range length:(NSUInteger)length { (void)glyphs; (void)range; (void)length; }
- (void)_promoteGlyphStoreToFormat:(NSInteger)format { (void)format; }
- (void)_growCachedRectArrayToSize:(NSUInteger)size {
    if (size > _rectCacheCapacity) {
        _rectCacheCapacity = size;
        _rectCache = (NSRect *)realloc(_rectCache, _rectCacheCapacity * sizeof(NSRect));
    }
}
- (void)_resizeTextViewForTextContainer:(NSTextContainer *)tc { (void)tc; }

@end
