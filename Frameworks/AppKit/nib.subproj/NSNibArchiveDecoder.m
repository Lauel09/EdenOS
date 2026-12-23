/* Clean-room NIBArchive keyed decoder.  Implemented from
 * Docs/specs/nib-archive.md and Docs/specs/nib-appkit-keys.md only. */
#import "NSNibArchiveDecoder.h"
#import "D1NibArchiveCore.h"
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSUUID.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSException.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <AppKit/NSView.h>
#import <CoreAutoLayout/CoreAutoLayout.h>

/* The NIB delegate's hooks are declared by NSKeyedUnarchiver; type them here
 * so the calls below are checked rather than implicitly returning id. */
@interface NSObject (D1UnarchiverDelegateHooks)
- (id)unarchiver:(id)unarchiver didDecodeObject:(id)object;
- (void)unarchiver:(id)unarchiver willReplaceObject:(id)object withObject:(id)replacement;
- (id)awakeAfterUsingCoder:(id)coder;
@end

static BOOL d1_keyeq(D1Archive *a, uint32_t keyRef, NSString *key) {
    if (keyRef >= a->keyCount) return NO;
    const char *s = [key UTF8String];
    NSUInteger n = [key lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
    return (n == a->keyLens[keyRef] &&
            memcmp(s, a->keys[keyRef], n) == 0) ? YES : NO;
}

@implementation NSNibArchiveDecoder

+ (BOOL)isNibArchiveData:(NSData *)data {
    if ([data length] < 10) return NO;
    return memcmp([data bytes], "NIBArchive", 10) == 0;
}

- (id)initWithData:(NSData *)data {
    self = [super init];
    if (self == nil) return nil;
    _data = [data retain];
    if (d1_archive_parse(&_archive, (const unsigned char *)[data bytes],
                         (uint32_t)[data length]) != 0) {
        [_data release]; _data = nil;
        [self release];
        return nil;
    }
    _cache = [[NSMutableDictionary alloc] init];
    _stack = [[NSMutableArray alloc] init];
    _archivedConstraints = [[NSMutableArray alloc] init];
    _requiresSecureCoding = NO;
    return self;
}

- (void)dealloc {
    d1_archive_free(&_archive);
    [_data release];
    [_cache release];
    [_stack release];
    [_archivedConstraints release];
    [_delegate release];
    [super dealloc];
}

- (BOOL)isValid { return _data != nil; }
- (id)delegate { return _delegate; }
- (void)setDelegate:(id)delegate {
    [delegate retain];
    [_delegate release];
    _delegate = delegate;
}
- (NSArray *)archivedConstraints {
    return [[_archivedConstraints copy] autorelease];
}
- (BOOL)allowsKeyedCoding { return YES; }
- (BOOL)requiresSecureCoding { return _requiresSecureCoding; }
- (void)setRequiresSecureCoding:(BOOL)flag { _requiresSecureCoding = flag; }
- (void)dumpToStdout { d1_archive_dump(stdout, _archive.data, _archive.len); }

- (NSString *)_classNameAtIndex:(uint32_t)idx {
    if (idx >= _archive.classCount) return @"NSObject";
    D1ClassEntry *c = &_archive.classes[idx];
    uint32_t n = c->nameLen ? c->nameLen - 1 : 0;
    return [[[NSString alloc] initWithBytes:c->name length:n
                                    encoding:NSUTF8StringEncoding] autorelease];
}

- (uint32_t)_currentObjectIndex {
    if ([_stack count] == 0) return 0;   /* the root is the decoder's start */
    return [[_stack lastObject] unsignedIntValue];
}

- (D1ValueEntry *)_valueOfObject:(uint32_t)idx forKey:(NSString *)key {
    if (idx >= _archive.objectCount) return NULL;
    D1ObjectEntry *o = &_archive.objects[idx];
    uint32_t i;
    for (i = 0; i < o->valueCount; i++) {
        D1ValueEntry *v = &_archive.values[o->firstValue + i];
        if (d1_keyeq(&_archive, v->keyRef, key)) return v;
    }
    return NULL;
}

- (const uint8_t *)_bytesOfObject:(uint32_t)idx forKey:(NSString *)key
                            length:(NSUInteger *)lengthp {
    D1ValueEntry *v = [self _valueOfObject:idx forKey:key];
    if (v == NULL || v->type != 8) { if (lengthp) *lengthp = 0; return NULL; }
    if (lengthp) *lengthp = v->payloadLen;
    return _archive.data + v->offset;
}

static int64_t d1_signed(D1ValueEntry *v, const unsigned char *p) {
    switch (v->type) {
        case 0: return (int8_t)p[0];
        case 1: return (int16_t)d1_le16(p);
        case 2: return (int32_t)(uint32_t)d1_le32(p);
        case 3: {
            uint32_t lo = (uint32_t)d1_le32(p), hi = (uint32_t)d1_le32(p + 4);
            return (int64_t)(((uint64_t)hi << 32) | lo);
        }
        default: return 0;
    }
}

static BOOL d1_bool(D1ValueEntry *v, const unsigned char *p) {
    if (v == NULL) return NO;
    if (v->type == 5) return YES;
    if (v->type == 4) return NO;
    return d1_signed(v, p) != 0;
}

- (int64_t)_int64OfObject:(uint32_t)idx forKey:(NSString *)key {
    D1ValueEntry *v = [self _valueOfObject:idx forKey:key];
    if (v == NULL) return 0;
    return d1_signed(v, _archive.data + v->offset);
}

- (double)_doubleOfObject:(uint32_t)idx forKey:(NSString *)key {
    D1ValueEntry *v = [self _valueOfObject:idx forKey:key];
    if (v == NULL) return 0.0;
    const unsigned char *p = _archive.data + v->offset;
    if (v->type == 6) {
        uint32_t bits = (uint32_t)d1_le32(p);
        float f; memcpy(&f, &bits, 4);
        return (double)f;
    }
    if (v->type == 7) {
        uint32_t lo = (uint32_t)d1_le32(p), hi = (uint32_t)d1_le32(p + 4);
        uint64_t bits = ((uint64_t)hi << 32) | lo;
        double d; memcpy(&d, &bits, 8);
        return d;
    }
    return (double)d1_signed(v, p);
}

- (NSString *)_stringOfObject:(uint32_t)idx forKey:(NSString *)key {
    D1ValueEntry *v = [self _valueOfObject:idx forKey:key];
    if (v == NULL) return nil;
    if (v->type == 8) {
        return [[[NSString alloc] initWithBytes:_archive.data + v->offset
                                         length:v->payloadLen
                                       encoding:NSUTF8StringEncoding] autorelease];
    }
    if (v->type == 10) {
        id obj = [self _materializeObjectAtIndex:(uint32_t)d1_le32(_archive.data + v->offset)];
        if ([obj isKindOfClass:[NSString class]]) return (NSString *)obj;
    }
    return nil;
}

- (id)_materializeObjectAtIndex:(uint32_t)idx {
    if (idx >= _archive.objectCount) return nil;
    NSNumber *cacheKey = [NSNumber numberWithUnsignedInt:idx];
    id cached = [_cache objectForKey:cacheKey];
    if (cached != nil) return cached;
    if ([_stack containsObject:cacheKey]) return nil;  /* reference cycle */

    NSString *cls = [self _classNameAtIndex:_archive.objects[idx].classIndex];
    id object = nil;

    if ([cls isEqualToString:@"NSString"] ||
        [cls isEqualToString:@"NSMutableString"] ||
        [cls isEqualToString:@"NSLocalizableString"]) {
        NSUInteger n = 0;
        const uint8_t *b = [self _bytesOfObject:idx forKey:@"NS.bytes" length:&n];
        BOOL isMutable = [cls isEqualToString:@"NSMutableString"];
        if (b != NULL) {
            if (isMutable)
                object = [[[NSMutableString alloc] initWithBytes:b length:n
                                                        encoding:NSUTF8StringEncoding] autorelease];
            else
                object = [[[NSString alloc] initWithBytes:b length:n
                                                 encoding:NSUTF8StringEncoding] autorelease];
        } else {
            object = isMutable ? (id)[NSMutableString string] : @"";
        }
    } else if ([cls isEqualToString:@"NSNumber"] ||
               [cls isEqualToString:@"NSDecimalNumberPlaceholder"]) {
        D1ValueEntry *v = NULL;
        if ((v = [self _valueOfObject:idx forKey:@"NS.boolval"]) != NULL) {
            object = [NSNumber numberWithBool:d1_bool(v, _archive.data + v->offset)];
        } else if ((v = [self _valueOfObject:idx forKey:@"NS.dblval"]) != NULL) {
            object = [NSNumber numberWithDouble:[self _doubleOfObject:idx forKey:@"NS.dblval"]];
        } else if ((v = [self _valueOfObject:idx forKey:@"NS.fltval"]) != NULL) {
            object = [NSNumber numberWithFloat:(float)[self _doubleOfObject:idx forKey:@"NS.fltval"]];
        } else if ((v = [self _valueOfObject:idx forKey:@"NS.intval"]) != NULL) {
            object = [NSNumber numberWithLongLong:[self _int64OfObject:idx forKey:@"NS.intval"]];
        } else {
            object = [NSNumber numberWithLongLong:0];
        }
    } else if ([cls isEqualToString:@"NSData"] ||
               [cls isEqualToString:@"NSMutableData"]) {
        NSUInteger n = 0;
        const uint8_t *b = [self _bytesOfObject:idx forKey:@"NS.bytes" length:&n];
        if (b == NULL)
            b = [self _bytesOfObject:idx forKey:@"NS.data" length:&n];
        BOOL isMutable = [cls isEqualToString:@"NSMutableData"];
        if (b != NULL) {
            object = isMutable ? (id)[NSMutableData dataWithBytes:b length:n]
                               : (id)[NSData dataWithBytes:b length:n];
        } else {
            object = isMutable ? (id)[NSMutableData data] : (id)[NSData data];
        }
    } else if ([cls isEqualToString:@"NSDate"]) {
        double t = [self _doubleOfObject:idx forKey:@"NS.time"];
        object = [NSDate dateWithTimeIntervalSinceReferenceDate:t];
    } else if ([cls isEqualToString:@"NSURL"]) {
        NSString *rel = [self _stringOfObject:idx forKey:@"NS.relative"];
        if (rel == nil) rel = [self _stringOfObject:idx forKey:@"NS.string"];
        NSURL *baseURL = nil;
        D1ValueEntry *bv = [self _valueOfObject:idx forKey:@"NS.base"];
        if (bv != NULL && bv->type == 10) {
            id bobj = [self _materializeObjectAtIndex:(uint32_t)d1_le32(_archive.data + bv->offset)];
            if ([bobj isKindOfClass:[NSURL class]]) baseURL = (NSURL *)bobj;
        }
        if (rel != nil) {
            object = (baseURL != nil) ? [NSURL URLWithString:rel relativeToURL:baseURL]
                                      : [NSURL URLWithString:rel];
        } else if (baseURL != nil) {
            object = baseURL;
        }
    } else if ([cls isEqualToString:@"NSUUID"]) {
        NSUInteger n = 0;
        const uint8_t *b = [self _bytesOfObject:idx forKey:@"NS.uuidbytes" length:&n];
        if (b != NULL && n == 16) {
            object = [[[NSUUID alloc] initWithUUIDBytes:b] autorelease];
        } else {
            NSString *uuidStr = [self _stringOfObject:idx forKey:@"NS.uuidstring"];
            if (uuidStr != nil)
                object = [[[NSUUID alloc] initWithUUIDString:uuidStr] autorelease];
            else
                object = [NSUUID UUID];
        }
    } else if ([cls isEqualToString:@"NSArray"] ||
               [cls isEqualToString:@"NSMutableArray"] ||
               [cls isEqualToString:@"NSSet"] ||
               [cls isEqualToString:@"NSMutableSet"]) {
        BOOL mutableArray = [cls isEqualToString:@"NSMutableArray"];
        BOOL isSet = ([cls isEqualToString:@"NSSet"] ||
                      [cls isEqualToString:@"NSMutableSet"]);
        NSMutableArray *items = mutableArray ? [NSMutableArray array]
                                             : [[NSMutableArray new] autorelease];
        D1ObjectEntry *o = &_archive.objects[idx];
        uint32_t i;
        for (i = 0; i < o->valueCount; i++) {
            D1ValueEntry *v = &_archive.values[o->firstValue + i];
            if (v->type == 10 &&
                d1_keyeq(&_archive, v->keyRef, @"UINibEncoderEmptyKey")) {
                uint32_t ref = (uint32_t)d1_le32(_archive.data + v->offset);
                id child = [self _materializeObjectAtIndex:ref];
                if (child != nil) [items addObject:child];
            }
        }
        if (isSet) {
            object = [cls isEqualToString:@"NSMutableSet"]
                     ? (id)[NSMutableSet setWithArray:items]
                     : (id)[NSSet setWithArray:items];
        } else {
            object = (id)items;
        }
    } else if ([cls isEqualToString:@"NSDictionary"] ||
               [cls isEqualToString:@"NSMutableDictionary"]) {
        NSMutableDictionary *dict = [NSMutableDictionary dictionary];
        D1ObjectEntry *o = &_archive.objects[idx];
        id pendingKey = nil;
        BOOL haveKey = NO;
        uint32_t i;
        for (i = 0; i < o->valueCount; i++) {
            D1ValueEntry *e = &_archive.values[o->firstValue + i];
            if (e->type != 10 || !d1_keyeq(&_archive, e->keyRef, @"UINibEncoderEmptyKey"))
                continue;
            id obj = [self _materializeObjectAtIndex:
                      (uint32_t)d1_le32(_archive.data + e->offset)];
            if (!haveKey) {
                pendingKey = obj;
                haveKey = YES;
            } else {
                if (pendingKey != nil && obj != nil) [dict setObject:obj forKey:pendingKey];
                pendingKey = nil;
                haveKey = NO;
            }
        }
        object = dict;
    } else {
        /* NSClassSwapper stands in for the real class named by NSClassName.
         * Substitute at allocation time BEFORE initWithCoder: so the target
         * class is allocated and initialized exactly once (zero double-init). */
        if ([cls isEqualToString:@"NSClassSwapper"]) {
            NSString *real = [self _stringOfObject:idx forKey:@"NSClassName"];
            if (real != nil && NSClassFromString(real) != Nil) {
                cls = real;
            } else {
                NSString *orig = [self _stringOfObject:idx forKey:@"NSOriginalClassName"];
                if (orig != nil && NSClassFromString(orig) != Nil) {
                    cls = orig;
                }
            }
        }
        Class targetClass = NSClassFromString(cls);
        if (targetClass == Nil) {
            /* Fallbacks are consulted in table order (spec 3.2). */
            uint32_t ci = _archive.objects[idx].classIndex;
            D1ClassEntry *ce = &_archive.classes[ci];
            uint32_t j;
            for (j = 0; j < ce->fallbackCount; j++) {
                uint32_t fi = (uint32_t)d1_le32(_archive.data +
                                               ce->fallbacksOffset + j * 4);
                NSString *fn = [self _classNameAtIndex:fi];
                Class fc = NSClassFromString(fn);
                if (fc != Nil) { targetClass = fc; cls = fn; break; }
            }
        }
        if (targetClass == Nil) {
            NSLog(@"D1 nib: unknown class %@ (object %u)", cls, idx);
            targetClass = [NSObject class];
        }
        [_stack addObject:cacheKey];
        /* Single allocation + single init: probe class-level selector before
         * instantiating so -init is never called followed by -initWithCoder:. */
        if ([targetClass instancesRespondToSelector:@selector(initWithCoder:)]) {
            object = [[[targetClass alloc] initWithCoder:self] autorelease];
        } else {
            object = [[[targetClass alloc] init] autorelease];
        }
        [_stack removeLastObject];
        if (object != nil && [object respondsToSelector:@selector(awakeAfterUsingCoder:)]) {
            id replacement = [object awakeAfterUsingCoder:self];
            if (replacement != nil && replacement != object) {
                object = replacement;
            }
        }
    }

    if (object == nil) return nil;
    [_cache setObject:object forKey:cacheKey];

    /* Decode archived Auto Layout metadata for NSView instances after caching
     * the view so self-referential NSLayoutConstraint items resolve cleanly. */
    if ([object isKindOfClass:[NSView class]]) {
        if ([object respondsToSelector:@selector(setTranslatesAutoresizingMaskIntoConstraints:)]) {
            D1ValueEntry *noTamic = [self
                _valueOfObject:idx
                        forKey:@"NSViewDoesNotTranslateAutoresizingMaskIntoConstraints"];
            if (noTamic == NULL) {
                noTamic = [self _valueOfObject:idx forKey:@"NSDoNotTranslateAutoresizingMask"];
            }
            if (noTamic != NULL) {
                [(NSView *)object
                    setTranslatesAutoresizingMaskIntoConstraints:!d1_bool(
                        noTamic, _archive.data + noTamic->offset)];
            } else {
                D1ValueEntry *tamic =
                    [self _valueOfObject:idx
                                  forKey:@"NSViewTranslatesAutoresizingMaskIntoConstraints"];
                if (tamic != NULL) {
                    [(NSView *)object
                        setTranslatesAutoresizingMaskIntoConstraints:d1_bool(
                            tamic, _archive.data + tamic->offset)];
                }
            }
        }
        D1ValueEntry *cv = [self _valueOfObject:idx forKey:@"NSViewConstraints"];
        if (cv != NULL && cv->type == 10) {
            uint32_t cref = (uint32_t)d1_le32(_archive.data + cv->offset);
            id constraints = [self _materializeObjectAtIndex:cref];
            if ([constraints isKindOfClass:[NSArray class]]) {
                for (id c in (NSArray *)constraints) {
                    if ([c isKindOfClass:[NSLayoutConstraint class]] &&
                        [_archivedConstraints indexOfObjectIdenticalTo:c] == NSNotFound) {
                        [_archivedConstraints addObject:c];
                    }
                }
            }
        }
    }

    if ([_delegate respondsToSelector:@selector(unarchiver:didDecodeObject:)])
        [_delegate unarchiver:self didDecodeObject:object];
    return object;
}

- (id)decodeRootObject { return [self _materializeObjectAtIndex:0]; }

- (BOOL)containsValueForKey:(NSString *)key {
    return [self _valueOfObject:[self _currentObjectIndex] forKey:key] != NULL;
}

- (id)decodeObjectForKey:(NSString *)key {
    D1ValueEntry *v = [self _valueOfObject:[self _currentObjectIndex] forKey:key];
    if (v == NULL || v->type != 10) return nil;  /* spec 3.2 */
    return [self _materializeObjectAtIndex:(uint32_t)d1_le32(_archive.data + v->offset)];
}

- (id)decodeObjectOfClass:(Class)aClass forKey:(NSString *)key {
    if (aClass == Nil) return nil;
    return [self decodeObjectOfClasses:[NSSet setWithObject:aClass] forKey:key];
}

- (id)decodeObjectOfClasses:(NSSet *)classes forKey:(NSString *)key {
    id obj = [self decodeObjectForKey:key];
    if (obj == nil) return nil;
    if (classes != nil) {
        for (Class allowed in classes) {
            if ([obj isKindOfClass:allowed]) return obj;
        }
    }
    if (_requiresSecureCoding) {
        [NSException raise:NSInvalidUnarchiveOperationException
                    format:@"NSNibArchiveDecoder: decoded object of class %@ for key '%@' is not allowed by %@",
                           NSStringFromClass([obj class]), key, classes];
    }
    return nil;
}

- (int)decodeIntForKey:(NSString *)key {
    return (int)[self _int64OfObject:[self _currentObjectIndex] forKey:key];
}
- (int32_t)decodeInt32ForKey:(NSString *)key {
    return (int32_t)[self _int64OfObject:[self _currentObjectIndex] forKey:key];
}
- (int64_t)decodeInt64ForKey:(NSString *)key {
    return [self _int64OfObject:[self _currentObjectIndex] forKey:key];
}
- (BOOL)decodeBoolForKey:(NSString *)key {
    D1ValueEntry *v = [self _valueOfObject:[self _currentObjectIndex] forKey:key];
    if (v == NULL) return NO;
    return d1_bool(v, _archive.data + v->offset);
}
- (float)decodeFloatForKey:(NSString *)key {
    return (float)[self _doubleOfObject:[self _currentObjectIndex] forKey:key];
}
- (double)decodeDoubleForKey:(NSString *)key {
    return [self _doubleOfObject:[self _currentObjectIndex] forKey:key];
}
- (const uint8_t *)decodeBytesForKey:(NSString *)key
                      returnedLength:(NSUInteger *)lengthp {
    return [self _bytesOfObject:[self _currentObjectIndex] forKey:key length:lengthp];
}

/* Rect/size/point payloads are NSString references holding a textual geometry
 * (spec 2: "Rect, size ... values are stored as a NSString reference"), e.g.
 * "{{94, 225}, {320, 139}}".  Scan the four numbers without depending on the
 * exact brace/space layout. */
static int d1_scan_floats(NSString *s, double *out, int max) {
    const char *t = [s UTF8String];
    int n = 0;
    if (t == NULL) return 0;
    while (*t != '\0' && n < max) {
        if (*t == '-' || *t == '+' || (*t >= '0' && *t <= '9') || *t == '.') {
            char *end;
            double v = strtod(t, &end);
            if (end == t) { t++; continue; }
            out[n++] = v;
            t = end;
        } else t++;
    }
    return n;
}
- (NSPoint)decodePointForKey:(NSString *)key {
    id o = [self decodeObjectForKey:key];
    double v[4] = {0, 0, 0, 0};
    if ([o isKindOfClass:[NSString class]]) d1_scan_floats(o, v, 2);
    return NSMakePoint(v[0], v[1]);
}
- (NSSize)decodeSizeForKey:(NSString *)key {
    id o = [self decodeObjectForKey:key];
    double v[4] = {0, 0, 0, 0};
    if ([o isKindOfClass:[NSString class]]) d1_scan_floats(o, v, 2);
    return NSMakeSize(v[0], v[1]);
}
- (NSRect)decodeRectForKey:(NSString *)key {
    id o = [self decodeObjectForKey:key];
    double v[4] = {0, 0, 0, 0};
    if ([o isKindOfClass:[NSString class]]) d1_scan_floats(o, v, 4);
    return NSMakeRect(v[0], v[1], v[2], v[3]);
}
- (NSInteger)decodeIntegerForKey:(NSString *)key {
    return (NSInteger)[self _int64OfObject:[self _currentObjectIndex] forKey:key];
}

- (void)replaceObject:(id)oldObject withObject:(id)newObject {
    NSArray *keys = [_cache allKeysForObject:oldObject];
    NSUInteger i;
    for (i = 0; i < [keys count]; i++) [_cache setObject:newObject forKey:[keys objectAtIndex:i]];
    if ([_delegate respondsToSelector:@selector(unarchiver:willReplaceObject:withObject:)])
        [_delegate unarchiver:self willReplaceObject:oldObject withObject:newObject];
}

@end
