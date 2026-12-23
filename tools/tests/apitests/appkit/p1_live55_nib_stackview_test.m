/* SPDX-License-Identifier: MPL-2.0
 * P1-LIVE-55 differential parity test (strictly macOS-clean):
 *   1. NSStackView initWithCoder: empty-coder defaults.
 *   2. NSStackView NSKeyedArchiver/Unarchiver roundtrips (Vertical spacing=0.0,
 *      custom insets/alignment/distribution/priorities/gravity views, and
 *      Horizontal FillEqually detachesHiddenViews=YES).
 *   3. Compiled NIBArchive (NSNib initWithNibData:bundle:) decoding of:
 *      - NSStackView properties + NSStackViewContainer views
 *      - NSView AutoLayout flag (NSDoNotTranslateAutoresizingMask / inverted
 *        translatesAutoresizingMaskIntoConstraints)
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fails = 0;

static void check(const char *name, BOOL cond, const char *detail) {
    if (cond) {
        printf("CHECK %s PASS\n", name);
    } else {
        printf("CHECK %s FAIL (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
}

/* ---- Minimal clean-room NIBArchive v1 writer ---- */

typedef struct {
    unsigned char *buf;
    uint32_t len, cap;
} Buf;

static void buf_init(Buf *b) {
    memset(b, 0, sizeof(*b));
}
static void buf_free(Buf *b) {
    free(b->buf);
    memset(b, 0, sizeof(*b));
}
static void buf_reserve(Buf *b, uint32_t extra) {
    if (b->len + extra <= b->cap)
        return;
    uint32_t ncap = b->cap ? b->cap * 2 : 256;
    while (ncap < b->len + extra)
        ncap *= 2;
    b->buf = (unsigned char *)realloc(b->buf, ncap);
    b->cap = ncap;
}
static void buf_put(Buf *b, const void *p, uint32_t n) {
    buf_reserve(b, n);
    memcpy(b->buf + b->len, p, n);
    b->len += n;
}
static void buf_u8(Buf *b, uint8_t v) {
    buf_put(b, &v, 1);
}
static void buf_le32(Buf *b, uint32_t v) {
    unsigned char t[4] = {(unsigned char)(v & 0xff), (unsigned char)((v >> 8) & 0xff),
                          (unsigned char)((v >> 16) & 0xff), (unsigned char)((v >> 24) & 0xff)};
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
    uint8_t type;
    uint64_t num;
    unsigned char *bytes;
    uint32_t bytesLen;
} NAVal;

typedef struct {
    uint32_t classIdx;
    NAVal *vals;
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

static void na_init(NABuilder *nb) {
    memset(nb, 0, sizeof(*nb));
}
static void na_free(NABuilder *nb) {
    for (uint32_t i = 0; i < nb->classCount; i++)
        free(nb->classes[i]);
    free(nb->classes);
    for (uint32_t i = 0; i < nb->keyCount; i++)
        free(nb->keys[i]);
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
        if (strcmp(nb->classes[i], name) == 0)
            return i;
    nb->classes = (char **)realloc(nb->classes, (nb->classCount + 1) * sizeof(char *));
    nb->classes[nb->classCount] = strdup(name);
    return nb->classCount++;
}

static uint32_t na_key(NABuilder *nb, const char *key) {
    for (uint32_t i = 0; i < nb->keyCount; i++)
        if (strcmp(nb->keys[i], key) == 0)
            return i;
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

static void na_add_val(NABuilder *nb, uint32_t objIdx, const char *key, uint8_t type, uint64_t num,
                       const void *bytes, uint32_t blen) {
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
static void na_bool(NABuilder *nb, uint32_t o, const char *k, BOOL v) {
    na_add_val(nb, o, k, v ? 5 : 4, 0, NULL, 0);
}
static void na_f32(NABuilder *nb, uint32_t o, const char *k, float f) {
    uint32_t bits = 0;
    memcpy(&bits, &f, 4);
    na_add_val(nb, o, k, 6, bits, NULL, 0);
}
static void na_f64(NABuilder *nb, uint32_t o, const char *k, double d) {
    uint64_t bits = 0;
    memcpy(&bits, &d, 8);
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

static NSData *na_finish(NABuilder *nb) {
    Buf objTab, keyTab, valTab, clsTab;
    buf_init(&objTab);
    buf_init(&keyTab);
    buf_init(&valTab);
    buf_init(&clsTab);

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
            case 2:
            case 6:
            case 10:
                buf_le32(&valTab, (uint32_t)v->num);
                break;
            case 3:
            case 7:
                buf_le64(&valTab, v->num);
                break;
            case 4:
            case 5:
            case 9:
                break;
            case 8:
                buf_vint(&valTab, v->bytesLen);
                if (v->bytesLen > 0)
                    buf_put(&valTab, v->bytes, v->bytesLen);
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
        uint32_t l = (uint32_t)strlen(nb->classes[i]) + 1;
        buf_vint(&clsTab, l);
        buf_vint(&clsTab, 0);
        buf_put(&clsTab, nb->classes[i], l);
    }

    uint32_t offObj = 50;
    uint32_t offKey = offObj + objTab.len;
    uint32_t offVal = offKey + keyTab.len;
    uint32_t offCls = offVal + valTab.len;

    Buf out;
    buf_init(&out);
    buf_put(&out, "NIBArchive", 10);
    buf_le32(&out, 1);
    buf_le32(&out, 10);
    buf_le32(&out, nb->objCount);
    buf_le32(&out, offObj);
    buf_le32(&out, nb->keyCount);
    buf_le32(&out, offKey);
    buf_le32(&out, totalVals);
    buf_le32(&out, offVal);
    buf_le32(&out, nb->classCount);
    buf_le32(&out, offCls);
    buf_put(&out, objTab.buf, objTab.len);
    buf_put(&out, keyTab.buf, keyTab.len);
    buf_put(&out, valTab.buf, valTab.len);
    buf_put(&out, clsTab.buf, clsTab.len);
    buf_put(&out, "LNE\0", 4);

    NSData *res = [NSData dataWithBytes:out.buf length:out.len];
    buf_free(&objTab);
    buf_free(&keyTab);
    buf_free(&valTab);
    buf_free(&clsTab);
    buf_free(&out);
    return res;
}

static void build_ib_objectdata(NABuilder *nb, uint32_t rootObj, uint32_t fileOwner,
                                const uint32_t *topObjs, uint32_t topCount) {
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
    na_ref(nb, objData, "NSObjectsKeys", na_array(nb, objKeys, topCount));
    na_ref(nb, objData, "NSObjectsValues", na_array(nb, objVals, topCount));
    free(objKeys);
    free(objVals);

    na_ref(nb, objData, "NSConnections", na_array(nb, NULL, 0));
    na_ref(nb, objData, "NSVisibleWindows", na_set(nb, NULL, 0));
    na_i32(nb, objData, "NSNextOid", 100);
}

static void test_stackview_empty_coder(void) {
    NSMutableData *emptyData = [NSMutableData data];
    NSKeyedArchiver *arch = [[NSKeyedArchiver alloc] initForWritingWithMutableData:emptyData];
    [arch finishEncoding];
    [arch release];

    NSKeyedUnarchiver *unarch = [[NSKeyedUnarchiver alloc] initForReadingWithData:emptyData];
    NSStackView *sv = [[NSStackView alloc] initWithCoder:unarch];
    [unarch finishDecoding];
    [unarch release];

    check("sv_empty_non_nil", sv != nil, "initWithCoder: returned nil");
    check("sv_empty_orientation", sv.orientation == NSUserInterfaceLayoutOrientationHorizontal,
          "expected Horizontal");
    check("sv_empty_alignment", sv.alignment == NSLayoutAttributeCenterY, "expected CenterY");
    check("sv_empty_distribution", sv.distribution == NSStackViewDistributionGravityAreas,
          "expected GravityAreas");
    check("sv_empty_spacing", fabs(sv.spacing - 8.0) < 1e-6, "expected 8.0");
    check("sv_empty_detaches", sv.detachesHiddenViews == NO, "expected NO for absent key");
    check("sv_empty_insets",
          fabs(sv.edgeInsets.top) < 1e-6 && fabs(sv.edgeInsets.left) < 1e-6 &&
              fabs(sv.edgeInsets.bottom) < 1e-6 && fabs(sv.edgeInsets.right) < 1e-6,
          "expected zero insets");
    check("sv_empty_hugging",
          fabs([sv huggingPriorityForOrientation:NSLayoutConstraintOrientationHorizontal] - 250.0) <
                  1e-3 &&
              fabs([sv huggingPriorityForOrientation:NSLayoutConstraintOrientationVertical] -
                   250.0) < 1e-3,
          "expected hugging 250");
    check(
        "sv_empty_clipping",
        fabs([sv clippingResistancePriorityForOrientation:NSLayoutConstraintOrientationHorizontal] -
             1000.0) < 1e-3 &&
            fabs([sv clippingResistancePriorityForOrientation:
                         NSLayoutConstraintOrientationVertical] -
                 1000.0) < 1e-3,
        "expected clipping 1000");
    [sv release];
}

@interface P1CodableView : NSView
@end

@implementation P1CodableView
- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        [coder encodeRect:[self frame] forKey:@"NSFrame"];
    }
}
- (instancetype)initWithCoder:(NSCoder *)coder {
    NSRect frame = NSZeroRect;
    if ([coder allowsKeyedCoding] && [coder containsValueForKey:@"NSFrame"]) {
        frame = [coder decodeRectForKey:@"NSFrame"];
    }
    return [super initWithFrame:frame];
}
@end

static void test_stackview_keyed_roundtrip(void) {
    /* Case A: Vertical, spacing=0.0, Fill, Leading, custom insets/priorities, 3 gravity views */
    NSStackView *sv = [[NSStackView alloc] initWithFrame:NSMakeRect(0, 0, 320, 200)];
    sv.orientation = NSUserInterfaceLayoutOrientationVertical;
    sv.alignment = NSLayoutAttributeLeading;
    sv.distribution = NSStackViewDistributionFill;
    sv.spacing = 0.0;
    sv.edgeInsets = NSEdgeInsetsMake(4.0, 8.0, 12.0, 16.0);
    sv.detachesHiddenViews = NO;
    [sv setHuggingPriority:750.0f forOrientation:NSLayoutConstraintOrientationHorizontal];
    [sv setHuggingPriority:500.0f forOrientation:NSLayoutConstraintOrientationVertical];
    [sv setClippingResistancePriority:600.0f
                       forOrientation:NSLayoutConstraintOrientationHorizontal];
    [sv setClippingResistancePriority:400.0f forOrientation:NSLayoutConstraintOrientationVertical];

    NSView *v1 = [[[P1CodableView alloc] initWithFrame:NSMakeRect(0, 0, 60, 20)] autorelease];
    NSView *v2 = [[[P1CodableView alloc] initWithFrame:NSMakeRect(0, 0, 60, 20)] autorelease];
    NSView *v3 = [[[P1CodableView alloc] initWithFrame:NSMakeRect(0, 0, 60, 20)] autorelease];
    [sv addView:v1 inGravity:NSStackViewGravityTop];
    [sv addView:v2 inGravity:NSStackViewGravityCenter];
    [sv addView:v3 inGravity:NSStackViewGravityBottom];

    NSData *data = [NSKeyedArchiver archivedDataWithRootObject:sv
                                         requiringSecureCoding:NO
                                                         error:NULL];
    [sv release];
    check("sv_vert_archived", data != nil && [data length] > 0, "archive failed");

    NSKeyedUnarchiver *u = [[NSKeyedUnarchiver alloc] initForReadingWithData:data];
    NSStackView *dec = [u decodeObjectForKey:NSKeyedArchiveRootObjectKey];
    [u finishDecoding];

    char buf[128];
    snprintf(buf, sizeof(buf), "ori=%ld align=%ld dist=%ld sp=%.2f det=%d", (long)dec.orientation,
             (long)dec.alignment, (long)dec.distribution, (double)dec.spacing,
             dec.detachesHiddenViews);
    check("sv_vert_orientation", dec.orientation == NSUserInterfaceLayoutOrientationVertical, buf);
    check("sv_vert_alignment", dec.alignment == NSLayoutAttributeLeading, buf);
    check("sv_vert_distribution", dec.distribution == NSStackViewDistributionFill, buf);
    check("sv_vert_spacing_zero", fabs(dec.spacing - 0.0) < 1e-6, buf);
    check("sv_vert_detaches_no", dec.detachesHiddenViews == NO, buf);
    check("sv_vert_insets",
          fabs(dec.edgeInsets.top - 4.0) < 1e-6 && fabs(dec.edgeInsets.left - 8.0) < 1e-6 &&
              fabs(dec.edgeInsets.bottom - 12.0) < 1e-6 && fabs(dec.edgeInsets.right - 16.0) < 1e-6,
          "insets mismatch");
    check("sv_vert_hugging",
          fabs([dec huggingPriorityForOrientation:NSLayoutConstraintOrientationHorizontal] -
               750.0) < 1e-3 &&
              fabs([dec huggingPriorityForOrientation:NSLayoutConstraintOrientationVertical] -
                   500.0) < 1e-3,
          "hugging mismatch");
    check(
        "sv_vert_clipping",
        fabs(
            [dec clippingResistancePriorityForOrientation:NSLayoutConstraintOrientationHorizontal] -
            600.0) < 1e-3 &&
            fabs([dec clippingResistancePriorityForOrientation:
                          NSLayoutConstraintOrientationVertical] -
                 400.0) < 1e-3,
        "clipping mismatch");
    check("sv_vert_views_count", [dec.views count] == 3, "expected 3 views");
    check("sv_vert_gravity_counts",
          [[dec viewsInGravity:NSStackViewGravityTop] count] == 1 &&
              [[dec viewsInGravity:NSStackViewGravityCenter] count] == 1 &&
              [[dec viewsInGravity:NSStackViewGravityBottom] count] == 1,
          "expected 1 view per gravity");
    [u release];

    /* Case B: Horizontal, FillEqually, spacing=14.5, detachesHiddenViews=YES */
    NSStackView *svB = [[NSStackView alloc] initWithFrame:NSMakeRect(0, 0, 200, 50)];
    svB.orientation = NSUserInterfaceLayoutOrientationHorizontal;
    svB.alignment = NSLayoutAttributeBottom;
    svB.distribution = NSStackViewDistributionFillEqually;
    svB.spacing = 14.5;
    svB.detachesHiddenViews = YES;
    NSData *dataB = [NSKeyedArchiver archivedDataWithRootObject:svB
                                          requiringSecureCoding:NO
                                                          error:NULL];
    [svB release];
    NSKeyedUnarchiver *uB = [[NSKeyedUnarchiver alloc] initForReadingWithData:dataB];
    NSStackView *decB = [uB decodeObjectForKey:NSKeyedArchiveRootObjectKey];
    [uB finishDecoding];

    check("sv_horiz_orientation", decB.orientation == NSUserInterfaceLayoutOrientationHorizontal,
          "expected Horizontal");
    check("sv_horiz_alignment", decB.alignment == NSLayoutAttributeBottom, "expected Bottom");
    check("sv_horiz_distribution", decB.distribution == NSStackViewDistributionFillEqually,
          "expected FillEqually");
    check("sv_horiz_spacing", fabs(decB.spacing - 14.5) < 1e-6, "expected 14.5");
    check("sv_horiz_detaches_yes", decB.detachesHiddenViews == YES, "expected YES");
    [uB release];
}

static void test_nibarchive_stackview_and_autolayout(void) {
    NABuilder nb;
    na_init(&nb);
    uint32_t root = na_obj(&nb, "NSObject");
    uint32_t fo = na_obj(&nb, "NSCustomObject");
    na_ref(&nb, fo, "NSClassName", na_string(&nb, "NSObject"));

    /* 1. NSView with NSDoNotTranslateAutoresizingMask = YES (Apple IB key) */
    uint32_t vNoTamic = na_obj(&nb, "NSView");
    na_ref(&nb, vNoTamic, "NSFrame", na_string(&nb, "{{0, 0}, {100, 40}}"));
    na_bool(&nb, vNoTamic, "NSDoNotTranslateAutoresizingMask", YES);

    /* 2. NSView with default (no flag -> translatesAutoresizingMaskIntoConstraints == YES) */
    uint32_t vDefault = na_obj(&nb, "NSView");
    na_ref(&nb, vDefault, "NSFrame", na_string(&nb, "{{0, 0}, {80, 30}}"));

    /* 3. NSStackView with Vertical, spacing=0.0, Fill, Leading, insets, and BeginningContainer */
    uint32_t sv = na_obj(&nb, "NSStackView");
    na_ref(&nb, sv, "NSFrame", na_string(&nb, "{{0, 0}, {240, 120}}"));
    na_i32(&nb, sv, "NSStackViewOrientation", (int32_t)NSUserInterfaceLayoutOrientationVertical);
    na_i32(&nb, sv, "NSStackViewAlignment", (int32_t)NSLayoutAttributeLeading);
    na_i32(&nb, sv, "NSStackViewdistribution", (int32_t)NSStackViewDistributionFill);
    na_f64(&nb, sv, "NSStackViewSpacing", 0.0);
    na_f64(&nb, sv, "NSStackViewEdgeInsets.top", 2.0);
    na_f64(&nb, sv, "NSStackViewEdgeInsets.left", 4.0);
    na_f64(&nb, sv, "NSStackViewEdgeInsets.bottom", 6.0);
    na_f64(&nb, sv, "NSStackViewEdgeInsets.right", 8.0);
    na_bool(&nb, sv, "NSStackViewDetachesHiddenViews", YES);
    na_f32(&nb, sv, "NSStackViewHorizontalHugging", 300.0f);
    na_f32(&nb, sv, "NSStackViewVerticalHugging", 400.0f);
    na_f32(&nb, sv, "NSStackViewHorizontalClippingResistance", 700.0f);
    na_f32(&nb, sv, "NSStackViewVerticalClippingResistance", 800.0f);
    na_bool(&nb, sv, "NSDoNotTranslateAutoresizingMask", YES);

    uint32_t childA = na_obj(&nb, "NSView");
    na_ref(&nb, childA, "NSFrame", na_string(&nb, "{{0, 0}, {240, 30}}"));
    na_bool(&nb, childA, "NSDoNotTranslateAutoresizingMask", YES);
    uint32_t childB = na_obj(&nb, "NSView");
    na_ref(&nb, childB, "NSFrame", na_string(&nb, "{{0, 0}, {240, 30}}"));
    na_bool(&nb, childB, "NSDoNotTranslateAutoresizingMask", YES);

    uint32_t begViews[2] = {childA, childB};
    uint32_t begContainer = na_obj(&nb, "NSStackViewContainer");
    na_ref(&nb, begContainer, "NSStackViewContainerNonDroppedViews", na_array(&nb, begViews, 2));
    na_ref(&nb, sv, "NSStackViewBeginningContainer", begContainer);
    na_ref(&nb, sv, "NSSubviews", na_array(&nb, begViews, 2));

    uint32_t tops[3] = {vNoTamic, vDefault, sv};
    build_ib_objectdata(&nb, root, fo, tops, 3);
    NSData *nibData = na_finish(&nb);
    na_free(&nb);

    NSNib *nib = [[NSNib alloc] initWithNibData:nibData bundle:nil];
    NSArray *tlo = nil;
    BOOL ok = [nib instantiateWithOwner:nil topLevelObjects:&tlo];
    check("nib_instantiate_ok", ok && [tlo count] == 3, "NSNib instantiate failed");

    NSView *decNoTamic = nil;
    NSView *decDefault = nil;
    NSStackView *decSV = nil;
    for (id obj in tlo) {
        if ([obj isKindOfClass:[NSStackView class]]) {
            decSV = (NSStackView *)obj;
        } else if ([obj isKindOfClass:[NSView class]]) {
            NSView *v = (NSView *)obj;
            if (fabs(v.frame.size.width - 100.0) < 1.0)
                decNoTamic = v;
            else if (fabs(v.frame.size.width - 80.0) < 1.0)
                decDefault = v;
        }
    }

    check("nib_view_no_tamic",
          decNoTamic != nil && decNoTamic.translatesAutoresizingMaskIntoConstraints == NO,
          "NSDoNotTranslateAutoresizingMask=YES must set "
          "translatesAutoresizingMaskIntoConstraints=NO");
    check("nib_view_default_tamic",
          decDefault != nil && decDefault.translatesAutoresizingMaskIntoConstraints == YES,
          "default NSView must have translatesAutoresizingMaskIntoConstraints=YES");
    check("nib_sv_no_tamic", decSV != nil && decSV.translatesAutoresizingMaskIntoConstraints == NO,
          "NSStackView NSDoNotTranslateAutoresizingMask=YES must set NO");
    check("nib_sv_orientation",
          decSV != nil && decSV.orientation == NSUserInterfaceLayoutOrientationVertical,
          "expected Vertical");
    check("nib_sv_alignment", decSV != nil && decSV.alignment == NSLayoutAttributeLeading,
          "expected Leading");
    check("nib_sv_distribution", decSV != nil && decSV.distribution == NSStackViewDistributionFill,
          "expected Fill");
    check("nib_sv_spacing_zero", decSV != nil && fabs(decSV.spacing - 0.0) < 1e-6, "expected 0.0");
    check("nib_sv_detaches_yes", decSV != nil && decSV.detachesHiddenViews == YES, "expected YES");
    check("nib_sv_insets",
          decSV != nil && fabs(decSV.edgeInsets.top - 2.0) < 1e-6 &&
              fabs(decSV.edgeInsets.left - 4.0) < 1e-6 &&
              fabs(decSV.edgeInsets.bottom - 6.0) < 1e-6 &&
              fabs(decSV.edgeInsets.right - 8.0) < 1e-6,
          "insets mismatch");
    check("nib_sv_views",
          decSV != nil && [[decSV viewsInGravity:NSStackViewGravityTop] count] == 2 &&
              [decSV.views count] == 2,
          "expected 2 views in BeginningContainer");

    [nib release];
}

static void test_control_intrinsic_size_and_sparkle_stack_layout(void) {
    NSTextField *tf = [[[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 100, 16)] autorelease];
    [tf setBezeled:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setStringValue:@"Check for updates automatically?"];
    NSSize tfIntr = [tf intrinsicContentSize];
    check("ctrl_textfield_intrinsic",
          tfIntr.width > 50.0 && tfIntr.height >= 12.0 && tfIntr.height < 40.0,
          "NSTextField intrinsicContentSize must be positive and bounded");

    NSButton *btn = [[[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 100, 24)] autorelease];
    [btn setTitle:@"Check Automatically"];
    NSSize btnIntr = [btn intrinsicContentSize];
    check("ctrl_button_intrinsic",
          btnIntr.width > 40.0 && btnIntr.height >= 14.0 && btnIntr.height < 48.0,
          "NSButton intrinsicContentSize must be positive and bounded");

    NSControl *bare = [[[NSControl alloc] initWithFrame:NSMakeRect(0, 0, 40, 20)] autorelease];
    [bare setCell:nil];
    NSSize bareIntr = [bare intrinsicContentSize];
    check("ctrl_nil_cell_intrinsic",
          bareIntr.width == NSViewNoIntrinsicMetric && bareIntr.height == NSViewNoIntrinsicMetric,
          "nil-cell NSControl must return NSViewNoIntrinsicMetric");

    /* Replicate Sparkle SUUpdatePermissionPrompt vertical NSStackView inside a 437x379 container:
     * Row 1 has title (height >= 16) + body (height >= 34) with no fixed row height;
     * Row 2 has buttons ("Check Automatically").
     * With NSControl intrinsicContentSize, Row 1 must stay compact (< 150pt) and Row 2
     * buttons must remain fully visible inside [0, 379]. */
    NSView *host = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 437, 379)];
    NSStackView *sv = [[[NSStackView alloc] initWithFrame:NSMakeRect(0, 0, 437, 379)] autorelease];
    sv.translatesAutoresizingMaskIntoConstraints = NO;
    sv.orientation = NSUserInterfaceLayoutOrientationVertical;
    sv.distribution = NSStackViewDistributionGravityAreas;
    sv.spacing = 0.0;
    [host addSubview:sv];
    [host addConstraints:@[
        [NSLayoutConstraint constraintWithItem:sv
                                     attribute:NSLayoutAttributeLeading
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:host
                                     attribute:NSLayoutAttributeLeading
                                    multiplier:1.0
                                      constant:0.0],
        [NSLayoutConstraint constraintWithItem:sv
                                     attribute:NSLayoutAttributeTrailing
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:host
                                     attribute:NSLayoutAttributeTrailing
                                    multiplier:1.0
                                      constant:0.0],
        [NSLayoutConstraint constraintWithItem:sv
                                     attribute:NSLayoutAttributeTop
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:host
                                     attribute:NSLayoutAttributeTop
                                    multiplier:1.0
                                      constant:0.0],
        [NSLayoutConstraint constraintWithItem:sv
                                     attribute:NSLayoutAttributeBottom
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:host
                                     attribute:NSLayoutAttributeBottom
                                    multiplier:1.0
                                      constant:0.0],
    ]];

    NSView *row1 = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 437, 78)] autorelease];
    row1.translatesAutoresizingMaskIntoConstraints = NO;
    NSTextField *title =
        [[[NSTextField alloc] initWithFrame:NSMakeRect(104, 42, 315, 16)] autorelease];
    title.translatesAutoresizingMaskIntoConstraints = NO;
    [title setBezeled:NO];
    [title setEditable:NO];
    [title setStringValue:@"Check for updates automatically?"];
    NSTextField *body =
        [[[NSTextField alloc] initWithFrame:NSMakeRect(104, 0, 315, 34)] autorelease];
    body.translatesAutoresizingMaskIntoConstraints = NO;
    [body setBezeled:NO];
    [body setEditable:NO];
    [body setStringValue:@"Should MacVim automatically check for updates?"];
    [row1 addSubview:title];
    [row1 addSubview:body];
    [row1 addConstraints:@[
        [NSLayoutConstraint constraintWithItem:row1
                                     attribute:NSLayoutAttributeWidth
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:nil
                                     attribute:NSLayoutAttributeNotAnAttribute
                                    multiplier:1.0
                                      constant:437.0],
        [NSLayoutConstraint constraintWithItem:title
                                     attribute:NSLayoutAttributeTop
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:row1
                                     attribute:NSLayoutAttributeTop
                                    multiplier:1.0
                                      constant:20.0],
        [NSLayoutConstraint constraintWithItem:title
                                     attribute:NSLayoutAttributeLeading
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:row1
                                     attribute:NSLayoutAttributeLeading
                                    multiplier:1.0
                                      constant:104.0],
        [NSLayoutConstraint constraintWithItem:title
                                     attribute:NSLayoutAttributeHeight
                                     relatedBy:NSLayoutRelationGreaterThanOrEqual
                                        toItem:nil
                                     attribute:NSLayoutAttributeNotAnAttribute
                                    multiplier:1.0
                                      constant:16.0],
        [NSLayoutConstraint constraintWithItem:body
                                     attribute:NSLayoutAttributeTop
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:title
                                     attribute:NSLayoutAttributeBottom
                                    multiplier:1.0
                                      constant:8.0],
        [NSLayoutConstraint constraintWithItem:body
                                     attribute:NSLayoutAttributeLeading
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:row1
                                     attribute:NSLayoutAttributeLeading
                                    multiplier:1.0
                                      constant:104.0],
        [NSLayoutConstraint constraintWithItem:body
                                     attribute:NSLayoutAttributeHeight
                                     relatedBy:NSLayoutRelationGreaterThanOrEqual
                                        toItem:nil
                                     attribute:NSLayoutAttributeNotAnAttribute
                                    multiplier:1.0
                                      constant:34.0],
        [NSLayoutConstraint constraintWithItem:row1
                                     attribute:NSLayoutAttributeBottom
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:body
                                     attribute:NSLayoutAttributeBottom
                                    multiplier:1.0
                                      constant:0.0],
    ]];

    NSView *row2 = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 437, 59)] autorelease];
    row2.translatesAutoresizingMaskIntoConstraints = NO;
    NSButton *okBtn = [[[NSButton alloc] initWithFrame:NSMakeRect(267, 20, 150, 24)] autorelease];
    okBtn.translatesAutoresizingMaskIntoConstraints = NO;
    [okBtn setTitle:@"Check Automatically"];
    [row2 addSubview:okBtn];
    [row2 addConstraints:@[
        [NSLayoutConstraint constraintWithItem:row2
                                     attribute:NSLayoutAttributeWidth
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:nil
                                     attribute:NSLayoutAttributeNotAnAttribute
                                    multiplier:1.0
                                      constant:437.0],
        [NSLayoutConstraint constraintWithItem:okBtn
                                     attribute:NSLayoutAttributeTop
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:row2
                                     attribute:NSLayoutAttributeTop
                                    multiplier:1.0
                                      constant:15.0],
        [NSLayoutConstraint constraintWithItem:row2
                                     attribute:NSLayoutAttributeBottom
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:okBtn
                                     attribute:NSLayoutAttributeBottom
                                    multiplier:1.0
                                      constant:20.0],
        [NSLayoutConstraint constraintWithItem:row2
                                     attribute:NSLayoutAttributeTrailing
                                     relatedBy:NSLayoutRelationEqual
                                        toItem:okBtn
                                     attribute:NSLayoutAttributeTrailing
                                    multiplier:1.0
                                      constant:20.0],
        [NSLayoutConstraint constraintWithItem:okBtn
                                     attribute:NSLayoutAttributeWidth
                                     relatedBy:NSLayoutRelationGreaterThanOrEqual
                                        toItem:nil
                                     attribute:NSLayoutAttributeNotAnAttribute
                                    multiplier:1.0
                                      constant:150.0],
    ]];

    [sv addView:row1 inGravity:NSStackViewGravityTop];
    [sv addView:row2 inGravity:NSStackViewGravityTop];
    [host layoutSubtreeIfNeeded];

    char sbuf[160];
    snprintf(sbuf, sizeof(sbuf), "row1=%s row2=%s okBtn=%s",
             NSStringFromRect(row1.frame).UTF8String, NSStringFromRect(row2.frame).UTF8String,
             NSStringFromRect(okBtn.frame).UTF8String);
    check("sparkle_row1_compact", row1.frame.size.height >= 70.0 && row1.frame.size.height < 150.0,
          sbuf);
    check("sparkle_buttons_unclipped",
          row2.frame.origin.y >= 0.0 && row2.frame.size.height >= 45.0 &&
              okBtn.frame.size.width >= 150.0 && okBtn.frame.size.height >= 14.0,
          sbuf);
    [host release];
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];
        test_stackview_empty_coder();
        test_stackview_keyed_roundtrip();
        test_nibarchive_stackview_and_autolayout();
        test_control_intrinsic_size_and_sparkle_stack_layout();
        printf("FAILS=%d\n", g_fails);
        printf("P1-LIVE-55-NIB-STACKVIEW-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
