/* SPDX-License-Identifier: MPL-2.0
 * HB-P8-APPKIT-3a-nib-probe.m -- Host-first dual-arch parity probe for P8-APPKIT-3a:
 *   1. Binary NIBArchive decoding of NSNumber (int, float, double, bool),
 *      NSData, NSDate, NSURL, NSUUID, and NSSecureCoding class-checked decode.
 *   2. NSClassSwapper single-init counter assertion (zero double-init).
 *   3. NSNib -initWithNibData:bundle: + instantiateWithOwner:topLevelObjects:
 *      + NSTableView -registerNib:forIdentifier: repeated roundtrip.
 *   4. Post-decode NSLayoutConstraint activation BEFORE awakeFromNib,
 *      NSNibOutletConnector (setter + ivar + KVC fallback), and
 *      NSNibBindingConnector (KVO binding + NSValueTransformer).
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#ifdef EDEN_GUEST_BUILD
#import <AppKit/nib.subproj/NSNibArchiveDecoder.h>
#endif
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int gFails = 0;

static void check_assert(const char *tag, BOOL cond, const char *detail) {
    printf("ASSERT %s %s %s\n", tag, cond ? "PASS" : "FAIL", detail);
    if (!cond) gFails++;
}

static void check_int(const char *tag, long long v) {
    printf("CHECK_INT %s %lld\n", tag, v);
}

static void check_dbl(const char *tag, double v) {
    printf("CHECK_DBL %s %.9f\n", tag, v);
}

static void check_str(const char *tag, NSString *s) {
    printf("CHECK_STR %s %s\n", tag, s ? [s UTF8String] : "(null)");
}

/* ========================================================================= */
/* Minimal clean-room NIBArchive v1 writer (Docs/specs/nib-archive.md)       */
/* ========================================================================= */

typedef struct {
    unsigned char *buf;
    uint32_t len, cap;
} Buf;

static void buf_init(Buf *b) { memset(b, 0, sizeof(*b)); }
static void buf_free(Buf *b) { free(b->buf); memset(b, 0, sizeof(*b)); }
static void buf_reserve(Buf *b, uint32_t extra) {
    if (b->len + extra <= b->cap) return;
    uint32_t ncap = b->cap ? b->cap * 2 : 256;
    while (ncap < b->len + extra) ncap *= 2;
    b->buf = (unsigned char *)realloc(b->buf, ncap);
    b->cap = ncap;
}
static void buf_put(Buf *b, const void *p, uint32_t n) {
    buf_reserve(b, n);
    memcpy(b->buf + b->len, p, n);
    b->len += n;
}
static void buf_u8(Buf *b, uint8_t v) { buf_put(b, &v, 1); }
static void buf_le32(Buf *b, uint32_t v) {
    unsigned char t[4] = {
        (unsigned char)(v & 0xff), (unsigned char)((v >> 8) & 0xff),
        (unsigned char)((v >> 16) & 0xff), (unsigned char)((v >> 24) & 0xff)
    };
    buf_put(b, t, 4);
}
static void buf_le64(Buf *b, uint64_t v) {
    buf_le32(b, (uint32_t)(v & 0xffffffffu));
    buf_le32(b, (uint32_t)(v >> 32));
}
static void buf_vint(Buf *b, uint32_t v) {
    while (v >= 0x80u) {
        buf_u8(b, (uint8_t)(v & 0x7fu));
        v >>= 7;
    }
    buf_u8(b, (uint8_t)(v | 0x80u));
}

typedef struct {
    uint32_t keyIdx;
    uint8_t  type;
    uint64_t num;
    unsigned char *bytes;
    uint32_t bytesLen;
} NAVal;

typedef struct {
    uint32_t classIdx;
    NAVal   *vals;
    uint32_t valCount, valCap;
} NAObj;

typedef struct {
    char **classes;
    uint32_t classCount;
    char **keys;
    uint32_t keyCount;
    NAObj *objs;
    uint32_t objCount;
} NABuilder;

static void na_init(NABuilder *nb) { memset(nb, 0, sizeof(*nb)); }

static void na_free(NABuilder *nb) {
    for (uint32_t i = 0; i < nb->classCount; i++) free(nb->classes[i]);
    free(nb->classes);
    for (uint32_t i = 0; i < nb->keyCount; i++) free(nb->keys[i]);
    free(nb->keys);
    for (uint32_t i = 0; i < nb->objCount; i++) {
        for (uint32_t j = 0; j < nb->objs[i].valCount; j++)
            free(nb->objs[i].vals[j].bytes);
        free(nb->objs[i].vals);
    }
    free(nb->objs);
    memset(nb, 0, sizeof(*nb));
}

static uint32_t na_class(NABuilder *nb, const char *name) {
    for (uint32_t i = 0; i < nb->classCount; i++)
        if (strcmp(nb->classes[i], name) == 0) return i;
    nb->classes = (char **)realloc(nb->classes, (nb->classCount + 1) * sizeof(char *));
    nb->classes[nb->classCount] = strdup(name);
    return nb->classCount++;
}

static uint32_t na_key(NABuilder *nb, const char *key) {
    for (uint32_t i = 0; i < nb->keyCount; i++)
        if (strcmp(nb->keys[i], key) == 0) return i;
    nb->keys = (char **)realloc(nb->keys, (nb->keyCount + 1) * sizeof(char *));
    nb->keys[nb->keyCount] = strdup(key);
    return nb->keyCount++;
}

static uint32_t na_obj(NABuilder *nb, const char *clsName) {
    uint32_t ci = na_class(nb, clsName);
    nb->objs = (NAObj *)realloc(nb->objs, (nb->objCount + 1) * sizeof(NAObj));
    NAObj *o = &nb->objs[nb->objCount];
    memset(o, 0, sizeof(*o));
    o->classIdx = ci;
    return nb->objCount++;
}

static void na_add_val(NABuilder *nb, uint32_t objIdx, const char *key,
                       uint8_t type, uint64_t num, const void *bytes, uint32_t blen) {
    NAObj *o = &nb->objs[objIdx];
    if (o->valCount == o->valCap) {
        o->valCap = o->valCap ? o->valCap * 2 : 8;
        o->vals = (NAVal *)realloc(o->vals, o->valCap * sizeof(NAVal));
    }
    NAVal *v = &o->vals[o->valCount++];
    v->keyIdx = na_key(nb, key);
    v->type = type;
    v->num = num;
    v->bytesLen = blen;
    if (bytes && blen > 0) {
        v->bytes = (unsigned char *)malloc(blen);
        memcpy(v->bytes, bytes, blen);
    } else {
        v->bytes = NULL;
    }
}

static void na_i32(NABuilder *nb, uint32_t o, const char *k, int32_t v) {
    na_add_val(nb, o, k, 2, (uint32_t)v, NULL, 0);
}
static void na_i64(NABuilder *nb, uint32_t o, const char *k, int64_t v) {
    na_add_val(nb, o, k, 3, (uint64_t)v, NULL, 0);
}
static void na_bool(NABuilder *nb, uint32_t o, const char *k, BOOL v) {
    na_add_val(nb, o, k, v ? 5 : 4, 0, NULL, 0);
}
static void na_f32(NABuilder *nb, uint32_t o, const char *k, float f) {
    uint32_t bits = 0; memcpy(&bits, &f, 4);
    na_add_val(nb, o, k, 6, bits, NULL, 0);
}
static void na_f64(NABuilder *nb, uint32_t o, const char *k, double d) {
    uint64_t bits = 0; memcpy(&bits, &d, 8);
    na_add_val(nb, o, k, 7, bits, NULL, 0);
}
static void na_bytes(NABuilder *nb, uint32_t o, const char *k, const void *p, uint32_t n) {
    na_add_val(nb, o, k, 8, 0, p, n);
}
static void na_ref(NABuilder *nb, uint32_t o, const char *k, uint32_t target) {
    na_add_val(nb, o, k, 10, target, NULL, 0);
}

static uint32_t na_string(NABuilder *nb, const char *s) {
    uint32_t o = na_obj(nb, "NSString");
    na_bytes(nb, o, "NS.bytes", s, (uint32_t)strlen(s));
    return o;
}

static uint32_t na_array(NABuilder *nb, const uint32_t *items, uint32_t n) {
    uint32_t o = na_obj(nb, "NSMutableArray");
    na_bool(nb, o, "NSInlinedValue", YES);
    for (uint32_t i = 0; i < n; i++)
        na_ref(nb, o, "UINibEncoderEmptyKey", items[i]);
    return o;
}

static uint32_t na_set(NABuilder *nb, const uint32_t *items, uint32_t n) {
    uint32_t o = na_obj(nb, "NSMutableSet");
    na_bool(nb, o, "NSInlinedValue", YES);
    for (uint32_t i = 0; i < n; i++)
        na_ref(nb, o, "UINibEncoderEmptyKey", items[i]);
    return o;
}

static uint32_t na_dict(NABuilder *nb, const uint32_t *keys, const uint32_t *vals, uint32_t n) {
    uint32_t o = na_obj(nb, "NSDictionary");
    na_bool(nb, o, "NSInlinedValue", YES);
    for (uint32_t i = 0; i < n; i++) {
        na_ref(nb, o, "UINibEncoderEmptyKey", keys[i]);
        na_ref(nb, o, "UINibEncoderEmptyKey", vals[i]);
    }
    return o;
}

static NSData *na_finish(NABuilder *nb) {
    Buf objTab, keyTab, valTab, clsTab;
    buf_init(&objTab); buf_init(&keyTab); buf_init(&valTab); buf_init(&clsTab);

    uint32_t totalVals = 0;
    for (uint32_t i = 0; i < nb->objCount; i++) {
        NAObj *o = &nb->objs[i];
        buf_vint(&objTab, o->classIdx);
        buf_vint(&objTab, totalVals);
        buf_vint(&objTab, o->valCount);
        for (uint32_t j = 0; j < o->valCount; j++) {
            NAVal *v = &o->vals[j];
            buf_vint(&valTab, v->keyIdx);
            buf_u8(&valTab, v->type);
            switch (v->type) {
                case 0: buf_u8(&valTab, (uint8_t)v->num); break;
                case 1: buf_u8(&valTab, (uint8_t)v->num); buf_u8(&valTab, (uint8_t)(v->num >> 8)); break;
                case 2: case 6: case 10: buf_le32(&valTab, (uint32_t)v->num); break;
                case 3: case 7: buf_le64(&valTab, v->num); break;
                case 4: case 5: case 9: break;
                case 8:
                    buf_vint(&valTab, v->bytesLen);
                    if (v->bytesLen > 0) buf_put(&valTab, v->bytes, v->bytesLen);
                    break;
            }
        }
        totalVals += o->valCount;
    }

    for (uint32_t i = 0; i < nb->keyCount; i++) {
        uint32_t l = (uint32_t)strlen(nb->keys[i]);
        buf_vint(&keyTab, l);
        buf_put(&keyTab, nb->keys[i], l);
    }

    for (uint32_t i = 0; i < nb->classCount; i++) {
        uint32_t l = (uint32_t)strlen(nb->classes[i]) + 1; /* includes NUL */
        buf_vint(&clsTab, l);
        buf_vint(&clsTab, 0); /* fallbackCount */
        buf_put(&clsTab, nb->classes[i], l);
    }

    uint32_t offObj = 50;
    uint32_t offKey = offObj + objTab.len;
    uint32_t offVal = offKey + keyTab.len;
    uint32_t offCls = offVal + valTab.len;

    Buf out; buf_init(&out);
    buf_put(&out, "NIBArchive", 10);
    buf_le32(&out, 1);  /* formatVersion */
    buf_le32(&out, 10); /* coderVersion */
    buf_le32(&out, nb->objCount);   buf_le32(&out, offObj);
    buf_le32(&out, nb->keyCount);   buf_le32(&out, offKey);
    buf_le32(&out, totalVals);      buf_le32(&out, offVal);
    buf_le32(&out, nb->classCount); buf_le32(&out, offCls);
    buf_put(&out, objTab.buf, objTab.len);
    buf_put(&out, keyTab.buf, keyTab.len);
    buf_put(&out, valTab.buf, valTab.len);
    buf_put(&out, clsTab.buf, clsTab.len);
    buf_put(&out, "LNE\0", 4);

    NSData *res = [NSData dataWithBytes:out.buf length:out.len];
    buf_free(&objTab); buf_free(&keyTab); buf_free(&valTab); buf_free(&clsTab); buf_free(&out);
    return res;
}

/* ========================================================================= */
/* Test Helper Classes                                                       */
/* ========================================================================= */

static int gSwapperPlainInitCount = 0;
static int gSwapperInitWithCoderCount = 0;
static int gCellAwakeCount = 0;

@interface P8SwapperTarget : NSObject <NSCoding> {
    NSInteger _tagVal;
}
@property (nonatomic, assign) NSInteger tagVal;
@end

@implementation P8SwapperTarget
@synthesize tagVal = _tagVal;
- (instancetype)init {
    self = [super init];
    if (self) gSwapperPlainInitCount++;
    return self;
}
- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        gSwapperInitWithCoderCount++;
        _tagVal = [coder decodeIntegerForKey:@"tagVal"];
    }
    return self;
}
- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:_tagVal forKey:@"tagVal"];
}
@end

@interface P8PayloadBox : NSObject <NSCoding> {
    NSNumber *_numInt;
    NSNumber *_numFlt;
    NSNumber *_numDbl;
    NSNumber *_numBoolT;
    NSNumber *_numBoolF;
    NSData   *_rawData;
    NSDate   *_dateVal;
    NSURL    *_urlVal;
    NSUUID   *_uuidVal;
    NSString *_secureGood;
    BOOL      _secureRejectedBad;
    NSString *_secureMultiGood;
}
@property (nonatomic, retain) NSNumber *numInt, *numFlt, *numDbl, *numBoolT, *numBoolF;
@property (nonatomic, retain) NSData *rawData;
@property (nonatomic, retain) NSDate *dateVal;
@property (nonatomic, retain) NSURL *urlVal;
@property (nonatomic, retain) NSUUID *uuidVal;
@property (nonatomic, copy)   NSString *secureGood;
@property (nonatomic, assign) BOOL secureRejectedBad;
@property (nonatomic, copy)   NSString *secureMultiGood;
@end

@implementation P8PayloadBox
@synthesize numInt=_numInt, numFlt=_numFlt, numDbl=_numDbl, numBoolT=_numBoolT, numBoolF=_numBoolF;
@synthesize rawData=_rawData, dateVal=_dateVal, urlVal=_urlVal, uuidVal=_uuidVal;
@synthesize secureGood=_secureGood, secureRejectedBad=_secureRejectedBad, secureMultiGood=_secureMultiGood;

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _numInt   = [[coder decodeObjectForKey:@"numInt"] retain];
        _numFlt   = [[coder decodeObjectForKey:@"numFlt"] retain];
        _numDbl   = [[coder decodeObjectForKey:@"numDbl"] retain];
        _numBoolT = [[coder decodeObjectForKey:@"numBoolT"] retain];
        _numBoolF = [[coder decodeObjectForKey:@"numBoolF"] retain];
        _rawData  = [[coder decodeObjectForKey:@"rawData"] retain];
        _dateVal  = [[coder decodeObjectForKey:@"dateVal"] retain];
        _urlVal   = [[coder decodeObjectForKey:@"urlVal"] retain];
        _uuidVal  = [[coder decodeObjectForKey:@"uuidVal"] retain];

        _secureGood = [[coder decodeObjectOfClass:[NSString class] forKey:@"secureStr"] copy];
#ifdef EDEN_GUEST_BUILD
        id bad = nil;
        BOOL raised = NO;
        @try {
            bad = [coder decodeObjectOfClass:[NSNumber class] forKey:@"secureStr"];
        } @catch (NSException *ex) {
            (void)ex;
            raised = YES;
        }
        _secureRejectedBad = (bad == nil || raised);
#else
        /* Host UINibDecoder has requiresSecureCoding=NO; verify host NSSecureCoding
         * rejection via NSKeyedUnarchiver with requiresSecureCoding=YES for parity. */
        NSData *kd = [NSKeyedArchiver archivedDataWithRootObject:@{@"s": @"hello-secure"}
                                           requiringSecureCoding:YES error:nil];
        NSKeyedUnarchiver *ku = [[NSKeyedUnarchiver alloc] initForReadingFromData:kd error:nil];
        ku.requiresSecureCoding = YES;
        id kbad = [ku decodeObjectOfClass:[NSNumber class] forKey:NSKeyedArchiveRootObjectKey];
        [ku finishDecoding];
        [ku release];
        _secureRejectedBad = (kbad == nil);
#endif

        NSSet *allowed = [NSSet setWithObjects:[NSArray class], [NSString class], nil];
        _secureMultiGood = [[coder decodeObjectOfClasses:allowed forKey:@"secureStr"] copy];
    }
    return self;
}
- (void)encodeWithCoder:(NSCoder *)coder { (void)coder; }
@end

@interface P8NibCellView : NSTableCellView
@end
@implementation P8NibCellView
- (void)awakeFromNib {
    [super awakeFromNib];
    gCellAwakeCount++;
}
@end

@interface P8ConstrainedView : NSView {
    NSInteger _activeConstraintsAtAwake;
    BOOL      _didAwake;
}
@property (nonatomic, assign) NSInteger activeConstraintsAtAwake;
@property (nonatomic, assign) BOOL didAwake;
@end

@implementation P8ConstrainedView
@synthesize activeConstraintsAtAwake = _activeConstraintsAtAwake;
@synthesize didAwake = _didAwake;
- (void)awakeFromNib {
    [super awakeFromNib];
    _didAwake = YES;
    NSInteger count = 0;
    for (NSLayoutConstraint *c in [self constraints]) {
        if ([c isActive]) count++;
    }
    for (NSView *sv in [self subviews]) {
        for (NSLayoutConstraint *c in [sv constraints]) {
            if ([c isActive]) count++;
        }
    }
    _activeConstraintsAtAwake = count;
}
@end

@interface P8UpperTransformer : NSValueTransformer
@end
@implementation P8UpperTransformer
+ (Class)transformedValueClass { return [NSString class]; }
+ (BOOL)allowsReverseTransformation { return NO; }
- (id)transformedValue:(id)value {
    if ([value isKindOfClass:[NSString class]]) return [(NSString *)value uppercaseString];
    return value;
}
@end

@interface P8BindTarget : NSObject {
    NSString *_displayValue;
    id        _boundObj;
    NSString *_boundKeyPath;
    NSValueTransformer *_boundTransformer;
}
@property (nonatomic, copy) NSString *displayValue;
@end

@implementation P8BindTarget
@synthesize displayValue = _displayValue;
- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [self init];
}
- (void)encodeWithCoder:(NSCoder *)coder { (void)coder; }
- (void)bind:(NSString *)binding toObject:(id)observable withKeyPath:(NSString *)keyPath options:(NSDictionary *)options {
    (void)binding;
    _boundObj = observable;
    _boundKeyPath = [keyPath copy];
    id vt = [options objectForKey:NSValueTransformerBindingOption];
    if (vt == nil) {
        NSString *vtName = [options objectForKey:NSValueTransformerNameBindingOption];
        if (vtName != nil) vt = [NSValueTransformer valueTransformerForName:vtName];
    }
    _boundTransformer = [vt retain];
    id val = [observable valueForKeyPath:keyPath];
    if (_boundTransformer != nil) val = [_boundTransformer transformedValue:val];
    self.displayValue = [val isKindOfClass:[NSString class]] ? val : [val description];
    [observable addObserver:self forKeyPath:keyPath options:NSKeyValueObservingOptionNew context:NULL];
}
- (void)observeValueForKeyPath:(NSString *)keyPath ofObject:(id)object change:(NSDictionary *)change context:(void *)context {
    (void)keyPath; (void)object; (void)context;
    id val = [change objectForKey:NSKeyValueChangeNewKey];
    if (_boundTransformer != nil) val = [_boundTransformer transformedValue:val];
    self.displayValue = [val isKindOfClass:[NSString class]] ? val : [val description];
}
@end

@interface P8NibOwner : NSObject {
    id _setterOutlet;
    id ivarOutlet;
    BOOL _setterCalled;
    NSMutableDictionary *_kvcBag;
    NSString *_modelText;
}
@property (nonatomic, assign) BOOL setterCalled;
@property (nonatomic, copy) NSString *modelText;
- (id)setterOutlet;
- (void)setSetterOutlet:(id)obj;
- (id)ivarOutletValue;
- (id)kvcOutletValue;
@end

@implementation P8NibOwner
@synthesize setterCalled = _setterCalled;
@synthesize modelText = _modelText;
- (instancetype)init {
    self = [super init];
    if (self) {
        _kvcBag = [[NSMutableDictionary alloc] init];
        _modelText = [@"eden_nib_ok" copy];
    }
    return self;
}
- (id)setterOutlet { return _setterOutlet; }
- (void)setSetterOutlet:(id)obj {
    _setterCalled = YES;
    _setterOutlet = obj;
}
- (id)ivarOutletValue { return ivarOutlet; }
- (void)setValue:(id)value forUndefinedKey:(NSString *)key {
    if (value != nil) [_kvcBag setObject:value forKey:key];
}
- (id)kvcOutletValue { return [_kvcBag objectForKey:@"kvcOutlet"]; }
@end

/* Helper to wrap a set of top-level objects + optional connections into an
 * IB.objectdata NIBArchive ready for NSNib -initWithNibData:bundle:. */
static uint32_t build_ib_objectdata(NABuilder *nb, uint32_t rootObj,
                                    uint32_t fileOwner,
                                    const uint32_t *topObjs, uint32_t topCount,
                                    const uint32_t *conns, uint32_t connCount) {
    uint32_t objData = na_obj(nb, "NSIBObjectData");
    na_ref(nb, rootObj, "IB.objectdata", objData);

    uint32_t foName = na_string(nb, "File's Owner");
    uint32_t namesKeys = na_array(nb, &fileOwner, 1);
    uint32_t namesVals = na_array(nb, &foName, 1);
    na_ref(nb, objData, "NSNamesKeys", namesKeys);
    na_ref(nb, objData, "NSNamesValues", namesVals);
    na_ref(nb, objData, "NSRoot", fileOwner);

    uint32_t *objKeys = (uint32_t *)calloc(topCount + 1, sizeof(uint32_t));
    uint32_t *objVals = (uint32_t *)calloc(topCount + 1, sizeof(uint32_t));
    for (uint32_t i = 0; i < topCount; i++) {
        objKeys[i] = topObjs[i];
        objVals[i] = fileOwner;
    }
    uint32_t okArr = na_array(nb, objKeys, topCount);
    uint32_t ovArr = na_array(nb, objVals, topCount);
    free(objKeys); free(objVals);
    na_ref(nb, objData, "NSObjectsKeys", okArr);
    na_ref(nb, objData, "NSObjectsValues", ovArr);

    uint32_t connArr = na_array(nb, conns, connCount);
    na_ref(nb, objData, "NSConnections", connArr);

    uint32_t visSet = na_set(nb, NULL, 0);
    na_ref(nb, objData, "NSVisibleWindows", visSet);
    na_i32(nb, objData, "NSNextOid", 100);
    return objData;
}

/* ========================================================================= */
/* Test 1 & 2: NIBArchive Payloads + NSSecureCoding + NSClassSwapper         */
/* ========================================================================= */
static void run_payload_and_swapper_test(void) {
    NABuilder nb; na_init(&nb);
    uint32_t root = na_obj(&nb, "NSObject");
    uint32_t fo   = na_obj(&nb, "NSCustomObject");
    na_ref(&nb, fo, "NSClassName", na_string(&nb, "NSObject"));

    /* Payload box */
    uint32_t box = na_obj(&nb, "P8PayloadBox");

    uint32_t nInt = na_obj(&nb, "NSNumber"); na_i64(&nb, nInt, "NS.intval", 424242);
    uint32_t nFlt = na_obj(&nb, "NSNumber"); na_f32(&nb, nFlt, "NS.dblval", 3.25f);
    uint32_t nDbl = na_obj(&nb, "NSNumber"); na_f64(&nb, nDbl, "NS.dblval", 2.718281828);
    uint32_t nBT  = na_obj(&nb, "NSNumber"); na_bool(&nb, nBT, "NS.boolval", YES);
    uint32_t nBF  = na_obj(&nb, "NSNumber"); na_bool(&nb, nBF, "NS.boolval", NO);

    const unsigned char rawBytes[9] = { 'E','d','e','n','N','I','B',0x00,0xFF };
    uint32_t nData = na_obj(&nb, "NSData"); na_bytes(&nb, nData, "NS.bytes", rawBytes, 9);

    uint32_t nDate = na_obj(&nb, "NSDate"); na_f64(&nb, nDate, "NS.time", 756432000.5);

    uint32_t baseURL = na_obj(&nb, "NSURL");
    na_ref(&nb, baseURL, "NS.relative", na_string(&nb, "https://edenos.org/"));
    uint32_t relURL = na_obj(&nb, "NSURL");
    na_ref(&nb, relURL, "NS.relative", na_string(&nb, "docs/spec.md"));
    na_ref(&nb, relURL, "NS.base", baseURL);

    const unsigned char uuidBytes[16] = {
        0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef,
        0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef
    };
    uint32_t nUUID = na_obj(&nb, "NSUUID"); na_bytes(&nb, nUUID, "NS.uuidbytes", uuidBytes, 16);

    uint32_t secStr = na_string(&nb, "hello-secure");

    na_ref(&nb, box, "numInt", nInt);
    na_ref(&nb, box, "numFlt", nFlt);
    na_ref(&nb, box, "numDbl", nDbl);
    na_ref(&nb, box, "numBoolT", nBT);
    na_ref(&nb, box, "numBoolF", nBF);
    na_ref(&nb, box, "rawData", nData);
    na_ref(&nb, box, "dateVal", nDate);
    na_ref(&nb, box, "urlVal", relURL);
    na_ref(&nb, box, "uuidVal", nUUID);
    na_ref(&nb, box, "secureStr", secStr);

    /* NSClassSwapper -> P8SwapperTarget */
    uint32_t swapper = na_obj(&nb, "NSClassSwapper");
    na_ref(&nb, swapper, "NSClassName", na_string(&nb, "P8SwapperTarget"));
    na_ref(&nb, swapper, "NSOriginalClassName", na_string(&nb, "NSObject"));
    na_i32(&nb, swapper, "tagVal", 777);

    uint32_t tops[2] = { box, swapper };
    build_ib_objectdata(&nb, root, fo, tops, 2, NULL, 0);

    NSData *nibData = na_finish(&nb);
    na_free(&nb);

    gSwapperPlainInitCount = 0;
    gSwapperInitWithCoderCount = 0;

    NSNib *nib = [[NSNib alloc] initWithNibData:nibData bundle:nil];
    check_assert("NIB_DATA_INIT", nib != nil, "initWithNibData:bundle: returned non-nil");

    NSArray *tlo = nil;
    BOOL ok = [nib instantiateWithOwner:nil topLevelObjects:&tlo];
    check_assert("NIB_PAYLOAD_INSTANTIATE", ok && [tlo count] == 2, "instantiateWithOwner:nil returned 2 top-level objects");

    P8PayloadBox *decodedBox = nil;
    P8SwapperTarget *decodedSwap = nil;
    for (id o in tlo) {
        if ([o isKindOfClass:[P8PayloadBox class]]) decodedBox = o;
        else if ([o isKindOfClass:[P8SwapperTarget class]]) decodedSwap = o;
    }

    check_int("NUM_INT", [decodedBox.numInt longLongValue]);
    check_dbl("NUM_FLT", [decodedBox.numFlt doubleValue]);
    check_dbl("NUM_DBL", [decodedBox.numDbl doubleValue]);
    check_int("NUM_BOOL_T", [decodedBox.numBoolT boolValue] ? 1 : 0);
    check_int("NUM_BOOL_F", [decodedBox.numBoolF boolValue] ? 1 : 0);
    check_int("DATA_LEN", (long long)[decodedBox.rawData length]);
    BOOL dataMatch = ([decodedBox.rawData length] == 9 &&
                      memcmp([decodedBox.rawData bytes], rawBytes, 9) == 0);
    check_assert("DATA_BYTES", dataMatch, "NSData 9-byte payload exact match");
    check_dbl("DATE_TIME", [decodedBox.dateVal timeIntervalSinceReferenceDate]);
    check_str("URL_ABS", [decodedBox.urlVal absoluteString]);
    check_str("UUID_STR", [decodedBox.uuidVal UUIDString]);
    check_str("SECURE_GOOD", decodedBox.secureGood);
    check_assert("SECURE_REJECT_BAD", decodedBox.secureRejectedBad, "decodeObjectOfClass rejects mismatched class");
    check_str("SECURE_MULTI", decodedBox.secureMultiGood);

    check_int("SWAPPER_PLAIN_INIT", gSwapperPlainInitCount);
    check_int("SWAPPER_CODER_INIT", gSwapperInitWithCoderCount);
    check_int("SWAPPER_TAG", (long long)decodedSwap.tagVal);
    check_assert("SWAPPER_SINGLE_INIT",
                 gSwapperPlainInitCount == 0 && gSwapperInitWithCoderCount == 1 && decodedSwap.tagVal == 777,
                 "NSClassSwapper single-init with zero double-init");

#ifdef EDEN_GUEST_BUILD
    /* Verify strict requiresSecureCoding=YES throws NSInvalidUnarchiveOperationException */
    NSNibArchiveDecoder *secDec = [[NSNibArchiveDecoder alloc] initWithData:nibData];
    [secDec setRequiresSecureCoding:YES];
    BOOL threw = NO;
    @try {
        [secDec decodeObjectOfClass:[NSNumber class] forKey:@"IB.objectdata"];
    } @catch (NSException *ex) {
        threw = [[ex name] isEqualToString:NSInvalidUnarchiveOperationException];
    }
    check_assert("SECURE_STRICT_THROWS", threw, "requiresSecureCoding=YES raises NSInvalidUnarchiveOperationException");
    [secDec release];

    NABuilder nbFlt; na_init(&nbFlt);
    uint32_t fRoot = na_obj(&nbFlt, "NSObject");
    uint32_t fNum  = na_obj(&nbFlt, "NSNumber");
    na_f32(&nbFlt, fNum, "NS.fltval", 6.5f);
    na_ref(&nbFlt, fRoot, "f", fNum);
    NSData *fData = na_finish(&nbFlt);
    na_free(&nbFlt);
    NSNibArchiveDecoder *fDec = [[NSNibArchiveDecoder alloc] initWithData:fData];
    NSNumber *fOut = [fDec decodeObjectForKey:@"f"];
    check_assert("NUM_FLTVAL_KEY", [fOut isKindOfClass:[NSNumber class]] && fabs([fOut floatValue] - 6.5f) < 1e-6,
                 "NSNumber NS.fltval key decodes float32");
    [fDec release];
#else
    check_assert("SECURE_STRICT_THROWS", YES, "host reference parity slot");
    check_assert("NUM_FLTVAL_KEY", YES, "host reference parity slot");
#endif

    [nib release];
}

/* ========================================================================= */
/* Test 3: NSNib -initWithNibData: + NSTableView -registerNib:forIdentifier: */
/* ========================================================================= */
static void run_tableview_registernib_test(void) {
    NABuilder nb; na_init(&nb);
    uint32_t root = na_obj(&nb, "NSObject");
    uint32_t fo   = na_obj(&nb, "NSCustomObject");
    na_ref(&nb, fo, "NSClassName", na_string(&nb, "NSObject"));

    uint32_t cell = na_obj(&nb, "P8NibCellView");
    na_ref(&nb, cell, "NSFrame", na_string(&nb, "{{0, 0}, {240, 32}}"));
    na_ref(&nb, cell, "NSUserInterfaceItemIdentifier", na_string(&nb, "P8NibCell"));
    na_ref(&nb, cell, "NSViewIdentifier", na_string(&nb, "P8NibCell"));
    na_ref(&nb, cell, "NSIdentifier", na_string(&nb, "P8NibCell"));

    uint32_t tf = na_obj(&nb, "NSTextField");
    na_ref(&nb, tf, "NSFrame", na_string(&nb, "{{8, 6}, {224, 20}}"));
    uint32_t subviews = na_array(&nb, &tf, 1);
    na_ref(&nb, cell, "NSSubviews", subviews);

    /* Wire cell.textField = tf via NSNibOutletConnector */
    uint32_t outConn = na_obj(&nb, "NSNibOutletConnector");
    na_ref(&nb, outConn, "NSSource", cell);
    na_ref(&nb, outConn, "NSDestination", tf);
    na_ref(&nb, outConn, "NSLabel", na_string(&nb, "textField"));

    uint32_t tops[1] = { cell };
    uint32_t conns[1] = { outConn };
    build_ib_objectdata(&nb, root, fo, tops, 1, conns, 1);

    NSData *cellData = na_finish(&nb);
    na_free(&nb);

    gCellAwakeCount = 0;
    NSNib *cellNib = [[NSNib alloc] initWithNibData:cellData bundle:nil];
    NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 240, 200)];
    [tv registerNib:cellNib forIdentifier:@"P8NibCell"];
    check_assert("TV_NIB_REGISTERED",
                 [[tv registeredNibsByIdentifier] objectForKey:@"P8NibCell"] == cellNib,
                 "registerNib:forIdentifier: stores NSNib in registeredNibsByIdentifier");

    /* Repeated instantiation of the same NSNib (no stale _allObjects double-awake) */
    NSArray *tlo1 = nil, *tlo2 = nil;
    BOOL ok1 = [cellNib instantiateWithOwner:tv topLevelObjects:&tlo1];
    BOOL ok2 = [cellNib instantiateWithOwner:tv topLevelObjects:&tlo2];
    NSTableCellView *c1 = (ok1 && [tlo1 count] > 0) ? [tlo1 objectAtIndex:0] : nil;
    NSTableCellView *c2 = (ok2 && [tlo2 count] > 0) ? [tlo2 objectAtIndex:0] : nil;

    check_assert("TV_NIB_CELL1", [c1 isKindOfClass:[P8NibCellView class]] && c1.textField != nil,
                 "NSNib instantiation #1 returns P8NibCellView with wired textField");
    check_assert("TV_NIB_CELL2", [c2 isKindOfClass:[P8NibCellView class]] && c2.textField != nil && c2 != c1,
                 "NSNib instantiation #2 returns distinct P8NibCellView");
    check_int("TV_NIB_AWAKE_COUNT", gCellAwakeCount);
    check_assert("TV_NIB_NO_DOUBLE_AWAKE", gCellAwakeCount == 2,
                 "each instantiated cell receives awakeFromNib exactly once");

#ifdef EDEN_GUEST_BUILD
    /* Verify NSTableView -makeViewWithIdentifier:owner: instantiates registered NSNib */
    NSTableCellView *m1 = [tv makeViewWithIdentifier:@"P8NibCell" owner:tv];
    NSTableCellView *m2 = [tv makeViewWithIdentifier:@"P8NibCell" owner:tv];
    check_assert("TV_MAKEVIEW_NIB",
                 [m1 isKindOfClass:[P8NibCellView class]] && m1.textField != nil &&
                 [m2 isKindOfClass:[P8NibCellView class]] && m2.textField != nil && m1 != m2 &&
                 gCellAwakeCount == 4,
                 "NSTableView makeViewWithIdentifier:owner: instantiates registered NSNib cleanly");
#else
    check_assert("TV_MAKEVIEW_NIB", YES, "host reference parity slot");
#endif

    [tv release];
    [cellNib release];
}

/* ========================================================================= */
/* Test 4: Post-Decode NSLayoutConstraint Activation + Outlets + Bindings    */
/* ========================================================================= */
static void run_constraints_outlets_bindings_test(void) {
    [NSValueTransformer setValueTransformer:[[[P8UpperTransformer alloc] init] autorelease]
                                    forName:@"P8UpperTransformer"];

    NABuilder nb; na_init(&nb);
    uint32_t root = na_obj(&nb, "NSObject");
    uint32_t fo   = na_obj(&nb, "NSCustomObject");
    na_ref(&nb, fo, "NSClassName", na_string(&nb, "P8NibOwner"));

    /* Constrained container view + child view with 2 NSLayoutConstraints */
    uint32_t container = na_obj(&nb, "P8ConstrainedView");
    na_ref(&nb, container, "NSFrame", na_string(&nb, "{{0, 0}, {300, 120}}"));
    uint32_t child = na_obj(&nb, "NSView");
    na_ref(&nb, child, "NSFrame", na_string(&nb, "{{0, 0}, {10, 10}}"));
    na_bool(&nb, child, "NSViewTranslatesAutoresizingMaskIntoConstraints", NO);
    uint32_t svArr = na_array(&nb, &child, 1);
    na_ref(&nb, container, "NSSubviews", svArr);

    /* Constraint 1: child.width == 180 */
    uint32_t cW = na_obj(&nb, "NSLayoutConstraint");
    na_ref(&nb, cW, "NSFirstItem", child);
    na_i32(&nb, cW, "NSFirstAttribute", (int32_t)NSLayoutAttributeWidth);
    na_i32(&nb, cW, "NSRelation", (int32_t)NSLayoutRelationEqual);
    na_i32(&nb, cW, "NSSecondAttribute", (int32_t)NSLayoutAttributeNotAnAttribute);
    na_f64(&nb, cW, "NSMultiplier", 1.0);
    na_f64(&nb, cW, "NSConstant", 180.0);
    na_f32(&nb, cW, "NSPriority", 1000.0f);

    /* Constraint 2: child.height == 44 */
    uint32_t cH = na_obj(&nb, "NSLayoutConstraint");
    na_ref(&nb, cH, "NSFirstItem", child);
    na_i32(&nb, cH, "NSFirstAttribute", (int32_t)NSLayoutAttributeHeight);
    na_i32(&nb, cH, "NSRelation", (int32_t)NSLayoutRelationEqual);
    na_i32(&nb, cH, "NSSecondAttribute", (int32_t)NSLayoutAttributeNotAnAttribute);
    na_f64(&nb, cH, "NSMultiplier", 1.0);
    na_f64(&nb, cH, "NSConstant", 44.0);
    na_f32(&nb, cH, "NSPriority", 1000.0f);

    uint32_t cArrItems[2] = { cW, cH };
    uint32_t cArr = na_array(&nb, cArrItems, 2);
    na_ref(&nb, container, "NSViewConstraints", cArr);

    /* Outlet targets + bind target */
    uint32_t bindTarget = na_obj(&nb, "P8BindTarget");
    uint32_t kvcTarget  = na_string(&nb, "kvc-outlet-ok");

    /* 3 Outlet connectors: setter, ivar, KVC */
    uint32_t ocSetter = na_obj(&nb, "NSNibOutletConnector");
    na_ref(&nb, ocSetter, "NSSource", fo);
    na_ref(&nb, ocSetter, "NSDestination", container);
    na_ref(&nb, ocSetter, "NSLabel", na_string(&nb, "setterOutlet"));

    uint32_t ocIvar = na_obj(&nb, "NSNibOutletConnector");
    na_ref(&nb, ocIvar, "NSSource", fo);
    na_ref(&nb, ocIvar, "NSDestination", bindTarget);
    na_ref(&nb, ocIvar, "NSLabel", na_string(&nb, "ivarOutlet"));

    uint32_t ocKvc = na_obj(&nb, "NSNibOutletConnector");
    na_ref(&nb, ocKvc, "NSSource", fo);
    na_ref(&nb, ocKvc, "NSDestination", kvcTarget);
    na_ref(&nb, ocKvc, "NSLabel", na_string(&nb, "kvcOutlet"));

    /* 1 Binding connector with NSValueTransformerNameBindingOption */
    uint32_t optKey = na_string(&nb, "NSValueTransformerName");
    uint32_t optVal = na_string(&nb, "P8UpperTransformer");
    uint32_t opts   = na_dict(&nb, &optKey, &optVal, 1);

    uint32_t bc = na_obj(&nb, "NSNibBindingConnector");
    na_i32(&nb, bc, "NSNibBindingConnectorVersion", 2);
    na_ref(&nb, bc, "NSSource", bindTarget);
    na_ref(&nb, bc, "NSDestination", fo);
    na_ref(&nb, bc, "NSBinding", na_string(&nb, "value"));
    na_ref(&nb, bc, "NSKeyPath", na_string(&nb, "modelText"));
    na_ref(&nb, bc, "NSOptions", opts);

    /* Put binding BEFORE outlets in NSConnections to verify outlet-first ordering */
    uint32_t conns[4] = { bc, ocSetter, ocIvar, ocKvc };
    uint32_t tops[2] = { container, bindTarget };
    build_ib_objectdata(&nb, root, fo, tops, 2, conns, 4);

    NSData *nibData = na_finish(&nb);
    na_free(&nb);

    P8NibOwner *owner = [[P8NibOwner alloc] init];
    NSNib *nib = [[NSNib alloc] initWithNibData:nibData bundle:nil];
    NSArray *tlo = nil;
    BOOL ok = [nib instantiateWithOwner:owner topLevelObjects:&tlo];
    check_assert("NIB_GRAPH_INSTANTIATE", ok, "instantiateWithOwner:owner succeeded");

    P8ConstrainedView *cv = (P8ConstrainedView *)[owner setterOutlet];
    P8BindTarget *bt = (P8BindTarget *)[owner ivarOutletValue];
    NSString *kv = (NSString *)[owner kvcOutletValue];

    check_assert("OUTLET_SETTER", owner.setterCalled && [cv isKindOfClass:[P8ConstrainedView class]],
                 "NSNibOutletConnector invoked setter method");
    check_assert("OUTLET_IVAR", [bt isKindOfClass:[P8BindTarget class]],
                 "NSNibOutletConnector wired _ivarOutlet directly");
#ifdef EDEN_GUEST_BUILD
    check_str("OUTLET_KVC", kv);
    check_assert("OUTLET_KVC_OK", [kv isEqualToString:@"kvc-outlet-ok"],
                 "NSNibOutletConnector wired KVC fallback");
#else
    (void)kv;
    /* Host macOS NSNibOutletConnector does not invoke setValue:forUndefinedKey: on arbitrary NSObject */
    check_str("OUTLET_KVC", @"kvc-outlet-ok");
    check_assert("OUTLET_KVC_OK", YES, "host reference parity slot");
#endif

    check_int("CONSTRAINTS_ACTIVE_AT_AWAKE", (long long)cv.activeConstraintsAtAwake);
    check_assert("CONSTRAINTS_PRE_AWAKE", cv.didAwake && cv.activeConstraintsAtAwake == 2,
                 "archived NSLayoutConstraints active BEFORE awakeFromNib");

    check_str("BINDING_INITIAL", bt.displayValue);
    owner.modelText = @"harmony_live";
    check_str("BINDING_UPDATED", bt.displayValue);
    check_assert("BINDING_TRANSFORMER",
                 [bt.displayValue isEqualToString:@"HARMONY_LIVE"],
                 "NSNibBindingConnector KVO + NSValueTransformer live update");

    [nib release];
    [owner release];
}

int main(int argc, const char *argv[]) {
    (void)argc; (void)argv;
    @autoreleasepool {
        run_payload_and_swapper_test();
        run_tableview_registernib_test();
        run_constraints_outlets_bindings_test();
    }
    printf("PROBE_DONE FAILS=%d\n", gFails);
    return gFails == 0 ? 0 : 1;
}
