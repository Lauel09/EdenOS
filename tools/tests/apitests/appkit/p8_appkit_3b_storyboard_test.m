/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p8_appkit_3b_storyboard_test.m -- Host-first macOS & EdenOS dual-arch
 * parity test for P8-APPKIT-3b:
 *   - NSStoryboard: NSWindowControllerIdentifiersToNibNames +
 *     NSViewControllerIdentifiersToNibNames lookup
 *   - macOS 10.15+ instantiateControllerWithIdentifier:creator: &
 *     instantiateInitialControllerWithCreator: (non-nil custom + nil fallback)
 *   - NSStoryboardSegue modes: show, modal, sheet, popover, custom
 *   - Relationship segues: windowController.contentViewController,
 *     splitViewController split items, tabViewController tab items
 *   - NSSeguePerforming: shouldPerformSegueWithIdentifier:sender: (YES & NO),
 *     prepareForSegue:sender:, performSegueWithIdentifier:sender:, unknown-id exception
 *   - NSViewController presentation: presentViewControllerAsModalWindow:,
 *     presentViewControllerAsSheet:, presentViewController:asPopoverRelativeToRect:...,
 *     dismissViewController:, dismissController:
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int gFails = 0;

static void check_int(const char *key, long long val) {
    printf("CHECK %s: %lld\n", key, val);
}

static void check_str(const char *key, NSString *val) {
    printf("CHECK %s: %s\n", key, val ? [val UTF8String] : "(null)");
}

static void check_cond(const char *key, BOOL cond) {
    printf("CHECK %s: %d\n", key, cond ? 1 : 0);
    if (!cond)
        gFails++;
}

/* ========================================================================= */
/* Minimal clean-room NIBArchive v1 writer                                   */
/* ========================================================================= */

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
            if (v->type == 2 || v->type == 6 || v->type == 10) {
                buf_le32(&valTab, (uint32_t)v->num);
            } else if (v->type == 8) {
                buf_vint(&valTab, v->bytesLen);
                if (v->bytesLen > 0)
                    buf_put(&valTab, v->bytes, v->bytesLen);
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

static void build_scene_nib(NSString *path, NABuilder *nb, uint32_t rootObj, uint32_t fileOwner,
                            const uint32_t *topObjs, uint32_t topCount,
                            const uint32_t *segueTemplates, uint32_t segueCount) {
    uint32_t objData = na_obj(nb, "NSIBObjectData");
    na_ref(nb, rootObj, "IB.objectdata", objData);
    uint32_t foName = na_string(nb, "File's Owner");
    na_ref(nb, objData, "NSNamesKeys", na_array(nb, &fileOwner, 1));
    na_ref(nb, objData, "NSNamesValues", na_array(nb, &foName, 1));
    na_ref(nb, objData, "NSRoot", fileOwner);

    uint32_t ph = na_obj(nb, "NSNibExternalObjectPlaceholder");
    na_ref(nb, ph, "NSExternalObjectPlaceholderIdentifier",
           na_string(nb, "NSStoryboardPlaceholder"));

    uint32_t objTotal = topCount + 1;
    uint32_t *ok = (uint32_t *)calloc(objTotal, sizeof(uint32_t));
    uint32_t *ov = (uint32_t *)calloc(objTotal, sizeof(uint32_t));
    for (uint32_t i = 0; i < topCount; i++) {
        ok[i] = topObjs[i];
        ov[i] = fileOwner;
    }
    ok[topCount] = ph;
    ov[topCount] = fileOwner;
    na_ref(nb, objData, "NSObjectsKeys", na_array(nb, ok, objTotal));
    na_ref(nb, objData, "NSObjectsValues", na_array(nb, ov, objTotal));
    free(ok);
    free(ov);

    uint32_t maxConns = 2 + segueCount * 2;
    uint32_t *conns = (uint32_t *)calloc(maxConns, sizeof(uint32_t));
    uint32_t nConns = 0;
    if (topCount > 0) {
        uint32_t c1 = na_obj(nb, "NSNibOutletConnector");
        na_ref(nb, c1, "NSSource", fileOwner);
        na_ref(nb, c1, "NSDestination", topObjs[0]);
        na_ref(nb, c1, "NSLabel", na_string(nb, "sceneController"));
        conns[nConns++] = c1;

        uint32_t c2 = na_obj(nb, "NSNibOutletConnector");
        na_ref(nb, c2, "NSSource", topObjs[0]);
        na_ref(nb, c2, "NSDestination", ph);
        na_ref(nb, c2, "NSLabel", na_string(nb, "storyboard"));
        conns[nConns++] = c2;

        for (uint32_t i = 0; i < segueCount; i++) {
            uint32_t cs = na_obj(nb, "NSNibOutletConnector");
            na_ref(nb, cs, "NSSource", segueTemplates[i]);
            na_ref(nb, cs, "NSDestination", topObjs[0]);
            na_ref(nb, cs, "NSLabel", na_string(nb, "controller"));
            conns[nConns++] = cs;

            uint32_t cb = na_obj(nb, "NSNibOutletConnector");
            na_ref(nb, cb, "NSSource", segueTemplates[i]);
            na_ref(nb, cb, "NSDestination", ph);
            na_ref(nb, cb, "NSLabel", na_string(nb, "storyboard"));
            conns[nConns++] = cb;
        }
    }
    na_ref(nb, objData, "NSConnections", na_array(nb, conns, nConns));
    free(conns);

    na_ref(nb, objData, "NSVisibleWindows", na_set(nb, NULL, 0));
    na_i32(nb, objData, "NSNextOid", 100);

    NSData *d = na_finish(nb);
    [d writeToFile:path atomically:YES];
}

/* ========================================================================= */
/* Test Controller & Custom Segue Subclasses                                 */
/* ========================================================================= */

static int gCustomSeguePerformCount = 0;
static NSString *gCustomSegueLastId = nil;
static int gShowWCShowCount = 0;

@interface P8CustomSegue : NSStoryboardSegue
@end

@implementation P8CustomSegue
- (void)perform {
    gCustomSeguePerformCount++;
    [gCustomSegueLastId release];
    gCustomSegueLastId = [[self identifier] copy];
}
@end

@interface P8WindowContentRelSegue : NSStoryboardSegue
@end

@implementation P8WindowContentRelSegue
- (void)perform {
    if ([[self sourceController] isKindOfClass:[NSWindowController class]] &&
        [[self destinationController] isKindOfClass:[NSViewController class]]) {
        [(NSWindowController *)[self sourceController]
            setContentViewController:(NSViewController *)[self destinationController]];
    }
}
@end

@interface P8SplitHostVC : NSViewController {
    NSMutableArray *_splitItemsLog;
}
@property (nonatomic, readonly) NSArray *splitItemsLog;
- (void)addSplitViewItem:(id)item;
@end

@interface P8TabHostVC : NSViewController {
    NSMutableArray *_tabItemsLog;
}
@property (nonatomic, readonly) NSArray *tabItemsLog;
- (void)addTabViewItem:(NSTabViewItem *)item;
@end

@interface P8SplitRelSegue : NSStoryboardSegue
@end

@implementation P8SplitRelSegue
- (void)perform {
    if ([[self sourceController] isKindOfClass:[P8SplitHostVC class]] &&
        [[self destinationController] isKindOfClass:[NSViewController class]]) {
        [(P8SplitHostVC *)[self sourceController]
            addChildViewController:(NSViewController *)[self destinationController]];
    }
}
@end

@interface P8TabRelSegue : NSStoryboardSegue
@end

@implementation P8TabRelSegue
- (void)perform {
    if ([[self sourceController] isKindOfClass:[P8TabHostVC class]] &&
        [[self destinationController] isKindOfClass:[NSViewController class]]) {
        NSViewController *dest = (NSViewController *)[self destinationController];
        NSTabViewItem *ti =
            [[[NSTabViewItem alloc] initWithIdentifier:([dest title] ?: @"tab")] autorelease];
        if ([dest title])
            [ti setLabel:[dest title]];
        [(P8TabHostVC *)[self sourceController] addTabViewItem:ti];
    }
}
@end

@interface P8DetailVC : NSViewController {
    NSInteger _injectedTag;
}
@property (nonatomic, assign) NSInteger injectedTag;
- (instancetype)initWithCoder:(NSCoder *)coder injectedTag:(NSInteger)tag;
@end

@implementation P8DetailVC
@synthesize injectedTag = _injectedTag;
- (instancetype)initWithCoder:(NSCoder *)coder injectedTag:(NSInteger)tag {
    self = [super initWithCoder:coder];
    if (self)
        _injectedTag = tag;
    return self;
}
- (void)loadView {
    [self setView:[[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 140)] autorelease]];
}
@end

@interface P8RootVC : NSViewController {
    BOOL _blockNextSegue;
    NSMutableArray *_preparedIds;
    NSStoryboardSegue *_lastSegue;
}
@property (nonatomic, assign) BOOL blockNextSegue;
@property (nonatomic, readonly) NSArray *preparedIds;
@property (nonatomic, readonly) NSStoryboardSegue *lastSegue;
@end

@implementation P8RootVC
@synthesize blockNextSegue = _blockNextSegue;
@synthesize lastSegue = _lastSegue;

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self)
        _preparedIds = [[NSMutableArray alloc] init];
    return self;
}
- (void)dealloc {
    [_preparedIds release];
    [_lastSegue release];
    [super dealloc];
}
- (NSArray *)preparedIds {
    return _preparedIds;
}
- (void)loadView {
    [self setView:[[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 220)] autorelease]];
}
- (BOOL)shouldPerformSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(id)sender {
    (void)identifier;
    (void)sender;
    if (_blockNextSegue) {
        _blockNextSegue = NO;
        return NO;
    }
    return YES;
}
- (void)prepareForSegue:(NSStoryboardSegue *)segue sender:(id)sender {
    (void)sender;
    if ([segue identifier])
        [_preparedIds addObject:[segue identifier]];
    [_lastSegue release];
    _lastSegue = [segue retain];
}
@end

@interface P8MainWC : NSWindowController {
    NSMutableArray *_preparedIds;
}
@property (nonatomic, readonly) NSArray *preparedIds;
@end

@implementation P8MainWC
- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self)
        _preparedIds = [[NSMutableArray alloc] init];
    return self;
}
- (void)dealloc {
    [_preparedIds release];
    [super dealloc];
}
- (NSArray *)preparedIds {
    return _preparedIds;
}
- (void)prepareForSegue:(NSStoryboardSegue *)segue sender:(id)sender {
    (void)sender;
    if ([segue identifier])
        [_preparedIds addObject:[segue identifier]];
}
@end

@interface P8ShowWC : NSWindowController
@end

@implementation P8ShowWC
- (void)showWindow:(id)sender {
    (void)sender;
    gShowWCShowCount++;
}
@end

@implementation P8SplitHostVC
- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self)
        _splitItemsLog = [[NSMutableArray alloc] init];
    return self;
}
- (void)dealloc {
    [_splitItemsLog release];
    [super dealloc];
}
- (NSArray *)splitItemsLog {
    return _splitItemsLog;
}
- (void)addSplitViewItem:(id)item {
    if (item)
        [_splitItemsLog addObject:item];
}
- (void)addChildViewController:(NSViewController *)childViewController {
    [super addChildViewController:childViewController];
    if (childViewController)
        [_splitItemsLog addObject:childViewController];
}
- (void)loadView {
    [self setView:[[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 400, 240)] autorelease]];
}
@end

@implementation P8TabHostVC
- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self)
        _tabItemsLog = [[NSMutableArray alloc] init];
    return self;
}
- (void)dealloc {
    [_tabItemsLog release];
    [super dealloc];
}
- (NSArray *)tabItemsLog {
    return _tabItemsLog;
}
- (void)addTabViewItem:(NSTabViewItem *)item {
    if (item)
        [_tabItemsLog addObject:item];
}
- (void)loadView {
    [self setView:[[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 400, 240)] autorelease]];
}
@end

/* ========================================================================= */
/* Synthesize a compiled .storyboardc bundle in NSTemporaryDirectory()       */
/* ========================================================================= */

static void write_simple_vc_nib(NSString *path, const char *clsName, const char *title) {
    NABuilder nb;
    na_init(&nb);
    uint32_t root = na_obj(&nb, "NSObject");
    uint32_t fo = na_obj(&nb, "NSCustomObject");
    na_ref(&nb, fo, "NSClassName", na_string(&nb, "NSStoryboard"));
    uint32_t vc = na_obj(&nb, "NSClassSwapper");
    na_ref(&nb, vc, "NSClassName", na_string(&nb, clsName));
    na_ref(&nb, vc, "NSOriginalClassName", na_string(&nb, "NSViewController"));
    na_ref(&nb, vc, "NSTitle", na_string(&nb, title));
    build_scene_nib(path, &nb, root, fo, &vc, 1, NULL, 0);
    na_free(&nb);
}

static NSString *create_test_bundle(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *baseDir = [NSTemporaryDirectory()
        stringByAppendingPathComponent:[NSString stringWithFormat:@"p8_appkit_3b_%d.bundle",
                                                                  (int)getpid()]];
    [fm removeItemAtPath:baseDir error:nil];

    NSString *resDir = [baseDir stringByAppendingPathComponent:@"Contents/Resources"];
    NSString *sbDir = [resDir stringByAppendingPathComponent:@"P8Test.storyboardc"];
    [fm createDirectoryAtPath:sbDir withIntermediateDirectories:YES attributes:nil error:nil];

    NSDictionary *bundleInfo = @{
        @"CFBundleIdentifier" : @"org.edenos.test.p8appkit3b",
        @"CFBundleName" : @"P8AppKit3bBundle",
        @"CFBundlePackageType" : @"BNDL",
        @"CFBundleVersion" : @"1.0"
    };
    [bundleInfo writeToFile:[baseDir stringByAppendingPathComponent:@"Contents/Info.plist"]
                 atomically:YES];

    NSDictionary *sbInfo = @{
        @"NSStoryboardDesignatedEntryPointIdentifier" : @"MainWC",
        @"NSStoryboardVersion" : @1,
        @"NSWindowControllerIdentifiersToNibNames" :
            @{@"MainWC" : @"MainWCScene", @"ShowWC" : @"ShowWCScene"},
        @"NSViewControllerIdentifiersToNibNames" : @{
            @"MainWC" : @"MainWCScene",
            @"ShowWC" : @"ShowWCScene",
            @"RootVC" : @"RootVCScene",
            @"DetailVC" : @"DetailVCScene",
            @"ModalVC" : @"ModalVCScene",
            @"SheetVC" : @"SheetVCScene",
            @"PopoverVC" : @"PopoverVCScene",
            @"CustomVC" : @"CustomVCScene",
            @"SplitHostVC" : @"SplitHostScene",
            @"SplitLeftVC" : @"SplitLeftScene",
            @"SplitRightVC" : @"SplitRightScene",
            @"TabHostVC" : @"TabHostScene",
            @"TabOneVC" : @"TabOneScene",
            @"TabTwoVC" : @"TabTwoScene"
        }
    };
    [sbInfo writeToFile:[sbDir stringByAppendingPathComponent:@"Info.plist"] atomically:YES];

    /* 1. MainWCScene.nib: P8MainWC + window content segue -> RootVC + showWC segue */
    {
        NABuilder nb;
        na_init(&nb);
        uint32_t root = na_obj(&nb, "NSObject");
        uint32_t fo = na_obj(&nb, "NSCustomObject");
        na_ref(&nb, fo, "NSClassName", na_string(&nb, "NSStoryboard"));
        uint32_t wc = na_obj(&nb, "P8MainWC");

        uint32_t rel = na_obj(&nb, "NSStoryboardSegueTemplate");
        na_ref(&nb, rel, "NSIdentifier", na_string(&nb, "windowContentRel"));
        na_ref(&nb, rel, "NSDestinationControllerIdentifier", na_string(&nb, "RootVC"));
        na_ref(&nb, rel, "NSSegueClassName", na_string(&nb, "P8WindowContentRelSegue"));

        uint32_t showSeg = na_obj(&nb, "NSStoryboardShowSegueTemplate");
        na_ref(&nb, showSeg, "NSIdentifier", na_string(&nb, "showWC"));
        na_ref(&nb, showSeg, "NSDestinationControllerIdentifier", na_string(&nb, "ShowWC"));

        uint32_t segArr[2] = {rel, showSeg};
        na_ref(&nb, wc, "NSStoryboardSegueTemplates", na_array(&nb, segArr, 2));

        uint32_t tops[3] = {wc, rel, showSeg};
        build_scene_nib([sbDir stringByAppendingPathComponent:@"MainWCScene.nib"], &nb, root, fo,
                        tops, 3, segArr, 2);
        na_free(&nb);
    }

    /* 2. ShowWCScene.nib */
    {
        NABuilder nb;
        na_init(&nb);
        uint32_t root = na_obj(&nb, "NSObject");
        uint32_t fo = na_obj(&nb, "NSCustomObject");
        na_ref(&nb, fo, "NSClassName", na_string(&nb, "NSStoryboard"));
        uint32_t wc = na_obj(&nb, "P8ShowWC");
        build_scene_nib([sbDir stringByAppendingPathComponent:@"ShowWCScene.nib"], &nb, root, fo,
                        &wc, 1, NULL, 0);
        na_free(&nb);
    }

    /* 3. RootVCScene.nib: P8RootVC with show/modal/sheet/popover/custom segue templates */
    {
        NABuilder nb;
        na_init(&nb);
        uint32_t root = na_obj(&nb, "NSObject");
        uint32_t fo = na_obj(&nb, "NSCustomObject");
        na_ref(&nb, fo, "NSClassName", na_string(&nb, "NSStoryboard"));
        uint32_t vc = na_obj(&nb, "P8RootVC");
        na_ref(&nb, vc, "NSTitle", na_string(&nb, "RootScene"));

        uint32_t sShow = na_obj(&nb, "NSStoryboardShowSegueTemplate");
        na_ref(&nb, sShow, "NSIdentifier", na_string(&nb, "toDetail"));
        na_ref(&nb, sShow, "NSDestinationControllerIdentifier", na_string(&nb, "DetailVC"));

        uint32_t sModal = na_obj(&nb, "NSStoryboardModalSegueTemplate");
        na_ref(&nb, sModal, "NSIdentifier", na_string(&nb, "toModal"));
        na_ref(&nb, sModal, "NSDestinationControllerIdentifier", na_string(&nb, "ModalVC"));

        uint32_t sSheet = na_obj(&nb, "NSStoryboardSheetSegueTemplate");
        na_ref(&nb, sSheet, "NSIdentifier", na_string(&nb, "toSheet"));
        na_ref(&nb, sSheet, "NSDestinationControllerIdentifier", na_string(&nb, "SheetVC"));

        uint32_t sPop = na_obj(&nb, "NSStoryboardPopoverSegueTemplate");
        na_ref(&nb, sPop, "NSIdentifier", na_string(&nb, "toPopover"));
        na_ref(&nb, sPop, "NSDestinationControllerIdentifier", na_string(&nb, "PopoverVC"));
        na_i32(&nb, sPop, "NSPopoverBehavior", (int32_t)NSPopoverBehaviorTransient);
        na_i32(&nb, sPop, "NSPreferredEdge", (int32_t)NSMaxYEdge);

        uint32_t sCust = na_obj(&nb, "NSStoryboardSegueTemplate");
        na_ref(&nb, sCust, "NSIdentifier", na_string(&nb, "toCustom"));
        na_ref(&nb, sCust, "NSDestinationControllerIdentifier", na_string(&nb, "CustomVC"));
        na_ref(&nb, sCust, "NSSegueClassName", na_string(&nb, "P8CustomSegue"));

        uint32_t segArr[5] = {sShow, sModal, sSheet, sPop, sCust};
        na_ref(&nb, vc, "NSStoryboardSegueTemplates", na_array(&nb, segArr, 5));

        uint32_t tops[6] = {vc, sShow, sModal, sSheet, sPop, sCust};
        build_scene_nib([sbDir stringByAppendingPathComponent:@"RootVCScene.nib"], &nb, root, fo,
                        tops, 6, segArr, 5);
        na_free(&nb);
    }

    /* 4. Destination VC scenes */
    write_simple_vc_nib([sbDir stringByAppendingPathComponent:@"DetailVCScene.nib"], "P8DetailVC",
                        "DetailTitle");
    write_simple_vc_nib([sbDir stringByAppendingPathComponent:@"ModalVCScene.nib"], "P8DetailVC",
                        "ModalTitle");
    write_simple_vc_nib([sbDir stringByAppendingPathComponent:@"SheetVCScene.nib"], "P8DetailVC",
                        "SheetTitle");
    write_simple_vc_nib([sbDir stringByAppendingPathComponent:@"PopoverVCScene.nib"], "P8DetailVC",
                        "PopoverTitle");
    write_simple_vc_nib([sbDir stringByAppendingPathComponent:@"CustomVCScene.nib"], "P8DetailVC",
                        "CustomTitle");

    /* 5. SplitHostScene.nib: P8SplitHostVC + 2 split relationship segues */
    {
        NABuilder nb;
        na_init(&nb);
        uint32_t root = na_obj(&nb, "NSObject");
        uint32_t fo = na_obj(&nb, "NSCustomObject");
        na_ref(&nb, fo, "NSClassName", na_string(&nb, "NSStoryboard"));
        uint32_t vc = na_obj(&nb, "P8SplitHostVC");

        uint32_t r1 = na_obj(&nb, "NSStoryboardSegueTemplate");
        na_ref(&nb, r1, "NSIdentifier", na_string(&nb, "splitLeft"));
        na_ref(&nb, r1, "NSDestinationControllerIdentifier", na_string(&nb, "SplitLeftVC"));
        na_ref(&nb, r1, "NSSegueClassName", na_string(&nb, "P8SplitRelSegue"));

        uint32_t r2 = na_obj(&nb, "NSStoryboardSegueTemplate");
        na_ref(&nb, r2, "NSIdentifier", na_string(&nb, "splitRight"));
        na_ref(&nb, r2, "NSDestinationControllerIdentifier", na_string(&nb, "SplitRightVC"));
        na_ref(&nb, r2, "NSSegueClassName", na_string(&nb, "P8SplitRelSegue"));

        uint32_t segArr[2] = {r1, r2};
        na_ref(&nb, vc, "NSStoryboardSegueTemplates", na_array(&nb, segArr, 2));
        uint32_t tops[3] = {vc, r1, r2};
        build_scene_nib([sbDir stringByAppendingPathComponent:@"SplitHostScene.nib"], &nb, root, fo,
                        tops, 3, segArr, 2);
        na_free(&nb);
    }
    write_simple_vc_nib([sbDir stringByAppendingPathComponent:@"SplitLeftScene.nib"], "P8DetailVC",
                        "LeftPane");
    write_simple_vc_nib([sbDir stringByAppendingPathComponent:@"SplitRightScene.nib"], "P8DetailVC",
                        "RightPane");

    /* 6. TabHostScene.nib: P8TabHostVC + 2 tab relationship segues */
    {
        NABuilder nb;
        na_init(&nb);
        uint32_t root = na_obj(&nb, "NSObject");
        uint32_t fo = na_obj(&nb, "NSCustomObject");
        na_ref(&nb, fo, "NSClassName", na_string(&nb, "NSStoryboard"));
        uint32_t vc = na_obj(&nb, "P8TabHostVC");

        uint32_t r1 = na_obj(&nb, "NSStoryboardSegueTemplate");
        na_ref(&nb, r1, "NSIdentifier", na_string(&nb, "tabOne"));
        na_ref(&nb, r1, "NSDestinationControllerIdentifier", na_string(&nb, "TabOneVC"));
        na_ref(&nb, r1, "NSSegueClassName", na_string(&nb, "P8TabRelSegue"));

        uint32_t r2 = na_obj(&nb, "NSStoryboardSegueTemplate");
        na_ref(&nb, r2, "NSIdentifier", na_string(&nb, "tabTwo"));
        na_ref(&nb, r2, "NSDestinationControllerIdentifier", na_string(&nb, "TabTwoVC"));
        na_ref(&nb, r2, "NSSegueClassName", na_string(&nb, "P8TabRelSegue"));

        uint32_t segArr[2] = {r1, r2};
        na_ref(&nb, vc, "NSStoryboardSegueTemplates", na_array(&nb, segArr, 2));
        uint32_t tops[3] = {vc, r1, r2};
        build_scene_nib([sbDir stringByAppendingPathComponent:@"TabHostScene.nib"], &nb, root, fo,
                        tops, 3, segArr, 2);
        na_free(&nb);
    }
    write_simple_vc_nib([sbDir stringByAppendingPathComponent:@"TabOneScene.nib"], "P8DetailVC",
                        "TabOne");
    write_simple_vc_nib([sbDir stringByAppendingPathComponent:@"TabTwoScene.nib"], "P8DetailVC",
                        "TabTwo");

    return baseDir;
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. Protocol conformance & direct NSViewController presentation APIs */
        NSViewController *presHost = [[[NSViewController alloc] init] autorelease];
        [presHost setView:[[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 180)] autorelease]];
        NSWindow *hostWin = [NSWindow windowWithContentViewController:presHost];
        (void)hostWin;

        check_cond("vc_conforms_segue", [presHost conformsToProtocol:@protocol(NSSeguePerforming)]);
        check_cond("wc_conforms_segue", [[[[NSWindowController alloc] init] autorelease]
                                            conformsToProtocol:@protocol(NSSeguePerforming)]);
        check_int("initial_presented_count",
                  (long long)[[presHost presentedViewControllers] count]);
        check_cond("initial_presenting_nil", [presHost presentingViewController] == nil);
        check_cond("default_should_perform", [presHost shouldPerformSegueWithIdentifier:@"any"
                                                                                 sender:nil]);

        /* Direct modal presentation + dismissViewController: */
        NSViewController *directModal = [[[NSViewController alloc] init] autorelease];
        [directModal
            setView:[[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 120, 90)] autorelease]];
        [presHost presentViewControllerAsModalWindow:directModal];
        check_int("direct_modal_count", (long long)[[presHost presentedViewControllers] count]);
        check_cond("direct_modal_presenter", [directModal presentingViewController] == presHost);
        [presHost dismissViewController:directModal];
        check_int("direct_modal_after_dismiss",
                  (long long)[[presHost presentedViewControllers] count]);
        check_cond("direct_modal_presenter_cleared", [directModal presentingViewController] == nil);

        /* Direct sheet presentation + dismissViewController: */
        NSViewController *directSheet = [[[NSViewController alloc] init] autorelease];
        [directSheet
            setView:[[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 120, 90)] autorelease]];
        [presHost presentViewControllerAsSheet:directSheet];
        check_int("direct_sheet_count", (long long)[[presHost presentedViewControllers] count]);
        check_cond("direct_sheet_presenter", [directSheet presentingViewController] == presHost);
        [presHost dismissViewController:directSheet];
        check_int("direct_sheet_after_dismiss",
                  (long long)[[presHost presentedViewControllers] count]);

        /* Direct popover presentation + dismissController: */
        NSViewController *directPop = [[[NSViewController alloc] init] autorelease];
        [directPop setView:[[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 120, 90)] autorelease]];
        [presHost presentViewController:directPop
                asPopoverRelativeToRect:NSMakeRect(10, 10, 20, 20)
                                 ofView:[presHost view]
                          preferredEdge:NSMaxYEdge
                               behavior:NSPopoverBehaviorTransient];
        check_int("direct_popover_count", (long long)[[presHost presentedViewControllers] count]);
        check_cond("direct_popover_presenter", [directPop presentingViewController] == presHost);
        [directPop dismissController:nil];
        check_int("direct_popover_after_dismiss",
                  (long long)[[presHost presentedViewControllers] count]);
        check_cond("direct_popover_presenter_cleared", [directPop presentingViewController] == nil);

        /* 2. Compiled .storyboardc loading & lookup */
        NSString *bundlePath = create_test_bundle();
        NSBundle *bundle = [NSBundle bundleWithPath:bundlePath];
        NSStoryboard *sb = [NSStoryboard storyboardWithName:@"P8Test" bundle:bundle];
        check_cond("storyboard_loaded", sb != nil);

        /* Initial controller + window content relationship segue */
        P8MainWC *mainWC = [sb instantiateInitialController];
        check_cond("initial_wc_is_mainwc", [mainWC isKindOfClass:[P8MainWC class]]);
        check_cond("initial_wc_storyboard", [mainWC storyboard] == sb);
        [mainWC performSegueWithIdentifier:@"windowContentRel" sender:mainWC];
        P8RootVC *rootVC = (P8RootVC *)[mainWC contentViewController];
        check_cond("rel_window_content_vc", [rootVC isKindOfClass:[P8RootVC class]]);
        check_str("rel_window_content_title", [rootVC title]);
        check_cond("root_vc_storyboard", [rootVC storyboard] == sb);

        /* Attach a window to rootVC so sheet/popover segues have a valid host window */
        NSWindow *rootWin = [NSWindow windowWithContentViewController:rootVC];
        (void)rootWin;

        /* 3. macOS 10.15+ creator: block API (non-nil custom + nil fallback) */
        __block BOOL creatorCalled = NO;
        P8DetailVC *created =
            [sb instantiateControllerWithIdentifier:@"DetailVC"
                                            creator:^id(NSCoder *coder) {
                                                creatorCalled = YES;
                                                return [[[P8DetailVC alloc] initWithCoder:coder
                                                                              injectedTag:777]
                                                    autorelease];
                                            }];
        check_cond("creator_called", creatorCalled);
        check_cond("creator_class", [created isKindOfClass:[P8DetailVC class]]);
        check_int("creator_tag", (long long)[created injectedTag]);
        check_str("creator_title", [created title]);

        __block BOOL nilCreatorCalled = NO;
        P8DetailVC *fallback = [sb instantiateControllerWithIdentifier:@"DetailVC"
                                                               creator:^id(NSCoder *coder) {
                                                                   (void)coder;
                                                                   nilCreatorCalled = YES;
                                                                   return nil;
                                                               }];
        check_cond("creator_nil_called", nilCreatorCalled);
        check_cond("creator_nil_fallback_class", [fallback isKindOfClass:[P8DetailVC class]]);
        check_str("creator_nil_fallback_title", [fallback title]);

        /* 4. Segues from NSWindowController (showWC) */
        gShowWCShowCount = 0;
        [mainWC performSegueWithIdentifier:@"showWC" sender:mainWC];
        check_int("wc_show_segue_count", gShowWCShowCount);
        check_int("wc_prepared_count", (long long)[[mainWC preparedIds] count]);

        /* 5. shouldPerformSegueWithIdentifier: returning NO blocks segue */
        [rootVC setBlockNextSegue:YES];
        NSUInteger beforeBlockCount = [[rootVC preparedIds] count];
        [rootVC performSegueWithIdentifier:@"toModal" sender:rootVC];
        check_cond("should_perform_no_blocked", [[rootVC preparedIds] count] == beforeBlockCount &&
                                                    [[rootVC presentedViewControllers] count] == 0);

        /* 6. Modal segue + dismiss */
        [rootVC performSegueWithIdentifier:@"toModal" sender:rootVC];
        check_int("segue_modal_count", (long long)[[rootVC presentedViewControllers] count]);
        NSViewController *modalDest = [[rootVC presentedViewControllers] lastObject];
        check_str("segue_modal_title", [modalDest title]);
        [rootVC dismissViewController:modalDest];
        check_int("segue_modal_dismissed", (long long)[[rootVC presentedViewControllers] count]);

        /* 7. Sheet segue + dismiss */
        [rootVC performSegueWithIdentifier:@"toSheet" sender:rootVC];
        check_int("segue_sheet_count", (long long)[[rootVC presentedViewControllers] count]);
        NSViewController *sheetDest = [[rootVC presentedViewControllers] lastObject];
        check_str("segue_sheet_title", [sheetDest title]);
        [rootVC dismissViewController:sheetDest];
        check_int("segue_sheet_dismissed", (long long)[[rootVC presentedViewControllers] count]);

        /* 8. Popover segue + dismissController: */
        [rootVC performSegueWithIdentifier:@"toPopover" sender:[rootVC view]];
        check_int("segue_popover_count", (long long)[[rootVC presentedViewControllers] count]);
        NSViewController *popDest = [[rootVC presentedViewControllers] lastObject];
        check_str("segue_popover_title", [popDest title]);
        [popDest dismissController:nil];
        check_int("segue_popover_dismissed", (long long)[[rootVC presentedViewControllers] count]);

        /* 9. Show segue (VC -> VC) */
        [rootVC performSegueWithIdentifier:@"toDetail" sender:rootVC];
        check_str("segue_show_last_id", [[rootVC lastSegue] identifier]);
        check_str("segue_show_dest_title", [[[rootVC lastSegue] destinationController] title]);

        /* 10. Custom segue */
        gCustomSeguePerformCount = 0;
        [rootVC performSegueWithIdentifier:@"toCustom" sender:rootVC];
        check_int("segue_custom_count", gCustomSeguePerformCount);
        check_str("segue_custom_id", gCustomSegueLastId);

        /* 11. Unknown segue identifier is a safe no-op on macOS AppKit */
        BOOL unknownThrew = NO;
        @try {
            [rootVC performSegueWithIdentifier:@"nonExistentSegueId" sender:rootVC];
        } @catch (NSException *ex) {
            (void)ex;
            unknownThrew = YES;
        }
        check_cond("unknown_segue_no_throw", !unknownThrew);

        /* 12. SplitViewController & TabViewController relationship segues */
        P8SplitHostVC *splitHost = [sb instantiateControllerWithIdentifier:@"SplitHostVC"];
        check_cond("split_host_loaded", [splitHost isKindOfClass:[P8SplitHostVC class]]);
        [splitHost performSegueWithIdentifier:@"splitLeft" sender:splitHost];
        [splitHost performSegueWithIdentifier:@"splitRight" sender:splitHost];
        check_int("split_rel_item_count", (long long)[[splitHost splitItemsLog] count]);

        P8TabHostVC *tabHost = [sb instantiateControllerWithIdentifier:@"TabHostVC"];
        check_cond("tab_host_loaded", [tabHost isKindOfClass:[P8TabHostVC class]]);
        [tabHost performSegueWithIdentifier:@"tabOne" sender:tabHost];
        [tabHost performSegueWithIdentifier:@"tabTwo" sender:tabHost];
        check_int("tab_rel_item_count", (long long)[[tabHost tabItemsLog] count]);

        [[NSFileManager defaultManager] removeItemAtPath:bundlePath error:nil];
    }
    printf("PROBE_DONE FAILS=%d\n", gFails);
    return gFails == 0 ? 0 : 1;
}
