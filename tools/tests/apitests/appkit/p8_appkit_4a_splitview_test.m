/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p8_appkit_4a_splitview_test.m -- Host-first macOS & EdenOS dual-arch
 * parity test for P8-APPKIT-4a:
 *   - NSSplitViewItem factories, default properties, mutations, and coding
 *   - NSSplitViewController add/insert/remove/collapse/expand/toggleSidebar/
 *     toggleInspector, child-VC attachment, and NSSplitViewDelegate conformance
 *   - NSSplitView arrangedSubviews, arrangesAllSubviews, holdingPriority,
 *     dividerThickness/dividerColor, and min/max position constraints
 *   - NSStoryboard split-item relationship segue integration
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int gFails = 0;

static void check_int(const char *key, long long val) {
    printf("CHECK %s: %lld\n", key, val);
}

static void check_dbl(const char *key, double val) {
    printf("CHECK %s: %.2f\n", key, val);
}

static void check_str(const char *key, NSString *val) {
    printf("CHECK %s: %s\n", key, val ? [val UTF8String] : "(null)");
}

static void check_cond(const char *key, BOOL cond) {
    printf("CHECK %s: %d\n", key, cond ? 1 : 0);
    if (!cond) {
        gFails++;
    }
}

/* ========================================================================= */
/* Minimal clean-room NIBArchive v1 writer for .storyboardc split segue test */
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
/* Helper subclasses for testing                                             */
/* ========================================================================= */

@interface P8PaneVC : NSViewController
@end

@implementation P8PaneVC
- (void)loadView {
    [self setView:[[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 400)] autorelease]];
}
@end

@interface P8SplitRelSegue : NSStoryboardSegue
@end

@implementation P8SplitRelSegue
- (void)perform {
    if ([[self sourceController] isKindOfClass:[NSSplitViewController class]] &&
        [[self destinationController] isKindOfClass:[NSViewController class]]) {
        NSSplitViewItem *item = [NSSplitViewItem
            splitViewItemWithViewController:(NSViewController *)[self destinationController]];
        [(NSSplitViewController *)[self sourceController] addSplitViewItem:item];
    }
}
@end

@interface P8SplitDelegate : NSObject <NSSplitViewDelegate> {
  @public
    CGFloat minCoord;
    CGFloat maxCoord;
    BOOL canCollapseFirst;
}
@end

@implementation P8SplitDelegate
- (BOOL)splitView:(NSSplitView *)splitView canCollapseSubview:(NSView *)subview {
    NSArray *arr = [splitView arrangedSubviews];
    if ([arr count] > 0 && subview == [arr objectAtIndex:0]) {
        return canCollapseFirst;
    }
    return NO;
}
- (CGFloat)splitView:(NSSplitView *)splitView
    constrainMinCoordinate:(CGFloat)proposedMinimumPosition
               ofSubviewAt:(NSInteger)dividerIndex {
    (void)splitView;
    (void)dividerIndex;
    return proposedMinimumPosition < minCoord ? minCoord : proposedMinimumPosition;
}
- (CGFloat)splitView:(NSSplitView *)splitView
    constrainMaxCoordinate:(CGFloat)proposedMaximumPosition
               ofSubviewAt:(NSInteger)dividerIndex {
    (void)splitView;
    (void)dividerIndex;
    return proposedMaximumPosition > maxCoord ? maxCoord : proposedMaximumPosition;
}
@end

@interface P8FakeMenuItem : NSObject <NSValidatedUserInterfaceItem> {
    SEL _action;
    NSInteger _tag;
}
- (instancetype)initWithAction:(SEL)action;
@end

@implementation P8FakeMenuItem
- (instancetype)initWithAction:(SEL)action {
    self = [super init];
    if (self) {
        _action = action;
        _tag = 0;
    }
    return self;
}
- (SEL)action {
    return _action;
}
- (NSInteger)tag {
    return _tag;
}
@end

static void write_pane_nib(NSString *path, const char *title) {
    NABuilder nb;
    na_init(&nb);
    uint32_t root = na_obj(&nb, "NSObject");
    uint32_t fo = na_obj(&nb, "NSCustomObject");
    na_ref(&nb, fo, "NSClassName", na_string(&nb, "NSStoryboard"));
    uint32_t vc = na_obj(&nb, "NSClassSwapper");
    na_ref(&nb, vc, "NSClassName", na_string(&nb, "P8PaneVC"));
    na_ref(&nb, vc, "NSOriginalClassName", na_string(&nb, "NSViewController"));
    na_ref(&nb, vc, "NSTitle", na_string(&nb, title));
    build_scene_nib(path, &nb, root, fo, &vc, 1, NULL, 0);
    na_free(&nb);
}

static NSString *create_split_storyboard_bundle(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *baseDir = [NSTemporaryDirectory()
        stringByAppendingPathComponent:[NSString stringWithFormat:@"p8_appkit_4a_%d.bundle",
                                                                  (int)getpid()]];
    [fm removeItemAtPath:baseDir error:nil];

    NSString *resDir = [baseDir stringByAppendingPathComponent:@"Contents/Resources"];
    NSString *sbDir = [resDir stringByAppendingPathComponent:@"SplitTest.storyboardc"];
    [fm createDirectoryAtPath:sbDir withIntermediateDirectories:YES attributes:nil error:nil];

    NSDictionary *bundleInfo = @{
        @"CFBundleIdentifier" : @"org.edenos.test.p8appkit4a",
        @"CFBundleName" : @"P8AppKit4aBundle",
        @"CFBundlePackageType" : @"BNDL",
        @"CFBundleVersion" : @"1.0"
    };
    [bundleInfo writeToFile:[baseDir stringByAppendingPathComponent:@"Contents/Info.plist"]
                 atomically:YES];

    NSDictionary *sbInfo = @{
        @"NSStoryboardDesignatedEntryPointIdentifier" : @"SplitRoot",
        @"NSStoryboardVersion" : @1,
        @"NSViewControllerIdentifiersToNibNames" : @{
            @"SplitRoot" : @"SplitRootScene",
            @"SidebarPane" : @"SidebarPaneScene",
            @"DetailPane" : @"DetailPaneScene"
        }
    };
    [sbInfo writeToFile:[sbDir stringByAppendingPathComponent:@"Info.plist"] atomically:YES];

    {
        NABuilder nb;
        na_init(&nb);
        uint32_t root = na_obj(&nb, "NSObject");
        uint32_t fo = na_obj(&nb, "NSCustomObject");
        na_ref(&nb, fo, "NSClassName", na_string(&nb, "NSStoryboard"));
        uint32_t svc = na_obj(&nb, "NSSplitViewController");

        uint32_t r1 = na_obj(&nb, "NSStoryboardSegueTemplate");
        na_ref(&nb, r1, "NSIdentifier", na_string(&nb, "relSidebar"));
        na_ref(&nb, r1, "NSDestinationControllerIdentifier", na_string(&nb, "SidebarPane"));
        na_ref(&nb, r1, "NSSegueClassName", na_string(&nb, "P8SplitRelSegue"));

        uint32_t r2 = na_obj(&nb, "NSStoryboardSegueTemplate");
        na_ref(&nb, r2, "NSIdentifier", na_string(&nb, "relDetail"));
        na_ref(&nb, r2, "NSDestinationControllerIdentifier", na_string(&nb, "DetailPane"));
        na_ref(&nb, r2, "NSSegueClassName", na_string(&nb, "P8SplitRelSegue"));

        uint32_t segArr[2] = {r1, r2};
        na_ref(&nb, svc, "NSStoryboardSegueTemplates", na_array(&nb, segArr, 2));
        uint32_t tops[3] = {svc, r1, r2};
        build_scene_nib([sbDir stringByAppendingPathComponent:@"SplitRootScene.nib"], &nb, root, fo,
                        tops, 3, segArr, 2);
        na_free(&nb);
    }

    write_pane_nib([sbDir stringByAppendingPathComponent:@"SidebarPaneScene.nib"], "SidebarTitle");
    write_pane_nib([sbDir stringByAppendingPathComponent:@"DetailPaneScene.nib"], "DetailTitle");
    return baseDir;
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. Constants & enums */
        check_dbl("const_unspecified_dim", (double)NSSplitViewItemUnspecifiedDimension);
        check_cond("const_auto_dim_is_neg_flt_max",
                   NSSplitViewControllerAutomaticDimension == (CGFloat)-FLT_MAX);
        check_int("enum_beh_default", (long long)NSSplitViewItemBehaviorDefault);
        check_int("enum_beh_sidebar", (long long)NSSplitViewItemBehaviorSidebar);
        check_int("enum_beh_contentlist", (long long)NSSplitViewItemBehaviorContentList);
        check_int("enum_beh_inspector", (long long)NSSplitViewItemBehaviorInspector);
        check_int("enum_collapse_default", (long long)NSSplitViewItemCollapseBehaviorDefault);
        check_int(
            "enum_collapse_fixed_sib",
            (long long)NSSplitViewItemCollapseBehaviorPreferResizingSplitViewWithFixedSiblings);
        check_int(
            "enum_collapse_fixed_sv",
            (long long)NSSplitViewItemCollapseBehaviorPreferResizingSiblingsWithFixedSplitView);
        check_int("enum_collapse_constraints",
                  (long long)NSSplitViewItemCollapseBehaviorUseConstraints);
        check_int("enum_div_thick", (long long)NSSplitViewDividerStyleThick);
        check_int("enum_div_thin", (long long)NSSplitViewDividerStyleThin);
        check_int("enum_div_pane", (long long)NSSplitViewDividerStylePaneSplitter);
        check_int("enum_tbsep_auto", (long long)NSTitlebarSeparatorStyleAutomatic);
        check_int("enum_tbsep_none", (long long)NSTitlebarSeparatorStyleNone);
        check_int("enum_tbsep_line", (long long)NSTitlebarSeparatorStyleLine);
        check_int("enum_tbsep_shadow", (long long)NSTitlebarSeparatorStyleShadow);

        /* 2. NSSplitViewItem factories & defaults */
        P8PaneVC *vcDef = [[[P8PaneVC alloc] init] autorelease];
        P8PaneVC *vcSide = [[[P8PaneVC alloc] init] autorelease];
        P8PaneVC *vcList = [[[P8PaneVC alloc] init] autorelease];
        P8PaneVC *vcInsp = [[[P8PaneVC alloc] init] autorelease];

        NSSplitViewItem *itemDef = [NSSplitViewItem splitViewItemWithViewController:vcDef];
        NSSplitViewItem *itemSide = [NSSplitViewItem sidebarWithViewController:vcSide];
        NSSplitViewItem *itemList = [NSSplitViewItem contentListWithViewController:vcList];
        NSSplitViewItem *itemInsp = [NSSplitViewItem inspectorWithViewController:vcInsp];

        check_int("def_behavior", (long long)[itemDef behavior]);
        check_cond("def_vc_match", [itemDef viewController] == vcDef);
        check_int("def_collapsed", [itemDef isCollapsed] ? 1 : 0);
        check_int("def_can_collapse", [itemDef canCollapse] ? 1 : 0);
        check_dbl("def_min_thick", (double)[itemDef minimumThickness]);
        check_dbl("def_max_thick", (double)[itemDef maximumThickness]);
        check_dbl("def_pref_frac", (double)[itemDef preferredThicknessFraction]);
        check_dbl("def_hold_prio", (double)[itemDef holdingPriority]);
        check_dbl("def_auto_max", (double)[itemDef automaticMaximumThickness]);
        check_int("def_spring", [itemDef isSpringLoaded] ? 1 : 0);
        check_int("def_full_height", [itemDef allowsFullHeightLayout] ? 1 : 0);
        check_int("def_tb_sep", (long long)[itemDef titlebarSeparatorStyle]);

        check_int("side_behavior", (long long)[itemSide behavior]);
        check_int("side_can_collapse", [itemSide canCollapse] ? 1 : 0);
        check_dbl("side_min_thick", (double)[itemSide minimumThickness]);
        check_dbl("side_pref_frac", (double)[itemSide preferredThicknessFraction]);
        check_dbl("side_hold_prio", (double)[itemSide holdingPriority]);
        check_dbl("side_auto_max", (double)[itemSide automaticMaximumThickness]);
        check_int("side_spring", [itemSide isSpringLoaded] ? 1 : 0);
        check_int("side_full_height", [itemSide allowsFullHeightLayout] ? 1 : 0);

        check_int("list_behavior", (long long)[itemList behavior]);
        check_int("list_can_collapse", [itemList canCollapse] ? 1 : 0);
        check_dbl("list_min_thick", (double)[itemList minimumThickness]);
        check_dbl("list_pref_frac", (double)[itemList preferredThicknessFraction]);
        check_dbl("list_hold_prio", (double)[itemList holdingPriority]);
        check_dbl("list_auto_max", (double)[itemList automaticMaximumThickness]);

        check_int("insp_behavior", (long long)[itemInsp behavior]);
        check_int("insp_can_collapse", [itemInsp canCollapse] ? 1 : 0);
        check_dbl("insp_min_thick", (double)[itemInsp minimumThickness]);
        check_dbl("insp_max_thick", (double)[itemInsp maximumThickness]);
        check_dbl("insp_hold_prio", (double)[itemInsp holdingPriority]);

        /* Coding round-trip for NSSplitViewItem */
        NSSplitViewItem *encItem = [NSSplitViewItem sidebarWithViewController:vcSide];
        [encItem setMinimumThickness:160.0];
        [encItem setMaximumThickness:320.0];
        [encItem setHoldingPriority:275.0f];
        [encItem setCollapseBehavior:NSSplitViewItemCollapseBehaviorUseConstraints];
        [encItem setTitlebarSeparatorStyle:NSTitlebarSeparatorStyleLine];
        [encItem setAllowsFullHeightLayout:NO];
        NSData *encoded = [NSKeyedArchiver archivedDataWithRootObject:encItem];
        NSSplitViewItem *decItem = [NSKeyedUnarchiver unarchiveObjectWithData:encoded];
        check_cond("item_coded_ok", [decItem isKindOfClass:[NSSplitViewItem class]]);
        check_int("item_coded_can_collapse", [decItem canCollapse] ? 1 : 0);
        check_dbl("item_coded_min", (double)[decItem minimumThickness]);
        check_dbl("item_coded_max", (double)[decItem maximumThickness]);
        check_dbl("item_coded_hold", (double)[decItem holdingPriority]);
        check_int("item_coded_collapse_beh", (long long)[decItem collapseBehavior]);
        check_int("item_coded_tb_sep", (long long)[decItem titlebarSeparatorStyle]);
        check_int("item_coded_full_height", [decItem allowsFullHeightLayout] ? 1 : 0);

        /* 3. NSSplitViewController lifecycle, child VC sync, collapse & delegate */
        NSSplitViewController *svc = [[[NSSplitViewController alloc] init] autorelease];
        check_int("svc_default_vertical", [[svc splitView] isVertical] ? 1 : 0);
        check_int("svc_default_div_style", (long long)[[svc splitView] dividerStyle]);
        check_dbl("svc_default_div_thick", (double)[[svc splitView] dividerThickness]);
        check_cond("svc_default_delegate_self", [[svc splitView] delegate] == svc);
        check_cond("svc_default_min_inline_auto", [svc minimumThicknessForInlineSidebars] ==
                                                      NSSplitViewControllerAutomaticDimension);
        check_int("svc_initial_items", (long long)[[svc splitViewItems] count]);

        /* Add before view loaded */
        [svc addSplitViewItem:itemSide];
        [svc addSplitViewItem:itemDef];
        [svc insertSplitViewItem:itemInsp atIndex:2];
        check_int("svc_items_count", (long long)[[svc splitViewItems] count]);
        check_int("svc_child_vc_count", (long long)[[svc childViewControllers] count]);
        check_cond("svc_child_parent_side", [vcSide parentViewController] == svc);
        check_cond("svc_child_parent_def", [vcDef parentViewController] == svc);
        check_cond("svc_child_parent_insp", [vcInsp parentViewController] == svc);
        check_cond("svc_lookup_side", [svc splitViewItemForViewController:vcSide] == itemSide);
        check_cond("svc_lookup_def", [svc splitViewItemForViewController:vcDef] == itemDef);
        check_cond("svc_lookup_nil", [svc splitViewItemForViewController:vcList] == nil);
        check_int("svc_arranged_before_view",
                  (long long)[[[svc splitView] arrangedSubviews] count]);

        /* Trigger view load */
        NSView *svcView = [svc view];
        check_cond("svc_view_loaded", svcView != nil && [svc isViewLoaded]);
        check_int("svc_arranged_after_view", (long long)[[[svc splitView] arrangedSubviews] count]);

        /* Delegate queries */
        NSArray *svcArranged = [[svc splitView] arrangedSubviews];
        check_int("svc_can_collapse_side", [svc splitView:[svc splitView]
                                               canCollapseSubview:[svcArranged objectAtIndex:0]]
                                               ? 1
                                               : 0);
        check_int("svc_can_collapse_def", [svc splitView:[svc splitView]
                                              canCollapseSubview:[svcArranged objectAtIndex:1]]
                                              ? 1
                                              : 0);
        check_int("svc_can_collapse_insp", [svc splitView:[svc splitView]
                                               canCollapseSubview:[svcArranged objectAtIndex:2]]
                                               ? 1
                                               : 0);
        check_int("svc_dblclick_collapse",
                  [svc splitView:[svc splitView]
                               shouldCollapseSubview:[svcArranged objectAtIndex:0]
                      forDoubleClickOnDividerAtIndex:0]
                      ? 1
                      : 0);
        check_int("svc_hide_div0_open",
                  [svc splitView:[svc splitView] shouldHideDividerAtIndex:0] ? 1 : 0);
        check_int("svc_hide_div1_open",
                  [svc splitView:[svc splitView] shouldHideDividerAtIndex:1] ? 1 : 0);

        /* UI validation */
        P8FakeMenuItem *miSidebar =
            [[[P8FakeMenuItem alloc] initWithAction:@selector(toggleSidebar:)] autorelease];
        P8FakeMenuItem *miInspector =
            [[[P8FakeMenuItem alloc] initWithAction:@selector(toggleInspector:)] autorelease];
        check_int("svc_validate_sidebar", [svc validateUserInterfaceItem:miSidebar] ? 1 : 0);
        check_int("svc_validate_inspector", [svc validateUserInterfaceItem:miInspector] ? 1 : 0);

        /* Toggle sidebar & inspector */
        [svc toggleSidebar:nil];
        check_int("svc_side_collapsed_1", [itemSide isCollapsed] ? 1 : 0);
        check_int("svc_hide_div0_collapsed",
                  [svc splitView:[svc splitView] shouldHideDividerAtIndex:0] ? 1 : 0);
        [svc toggleSidebar:nil];
        check_int("svc_side_collapsed_2", [itemSide isCollapsed] ? 1 : 0);

        [svc toggleInspector:nil];
        check_int("svc_insp_collapsed_1", [itemInsp isCollapsed] ? 1 : 0);
        check_int("svc_hide_div1_collapsed",
                  [svc splitView:[svc splitView] shouldHideDividerAtIndex:1] ? 1 : 0);
        [svc toggleInspector:nil];
        check_int("svc_insp_collapsed_2", [itemInsp isCollapsed] ? 1 : 0);

        /* Remove splitViewItem */
        [svc removeSplitViewItem:itemInsp];
        check_int("svc_items_after_remove", (long long)[[svc splitViewItems] count]);
        check_int("svc_child_vc_after_remove", (long long)[[svc childViewControllers] count]);
        check_cond("svc_removed_parent_nil", [vcInsp parentViewController] == nil);
        check_int("svc_arranged_after_remove",
                  (long long)[[[svc splitView] arrangedSubviews] count]);
        check_int("svc_validate_inspector_gone",
                  [svc validateUserInterfaceItem:miInspector] ? 1 : 0);

        /* 4. Modern NSSplitView arrangedSubviews, holdingPriority, dividerColor & setPosition */
        NSSplitView *sv =
            [[[NSSplitView alloc] initWithFrame:NSMakeRect(0, 0, 600, 400)] autorelease];
        check_int("sv_default_vertical", [sv isVertical] ? 1 : 0);
        check_int("sv_default_style", (long long)[sv dividerStyle]);
        check_dbl("sv_thick_width", (double)[sv dividerThickness]);
        [sv setDividerStyle:NSSplitViewDividerStyleThin];
        check_dbl("sv_thin_width", (double)[sv dividerThickness]);
        [sv setDividerStyle:NSSplitViewDividerStylePaneSplitter];
        check_dbl("sv_pane_width", (double)[sv dividerThickness]);
        [sv setDividerStyle:NSSplitViewDividerStyleThin];
        [sv setVertical:YES];
        check_cond("sv_divider_color_nonnil", [sv dividerColor] != nil);
        check_int("sv_arranges_all_default", [sv arrangesAllSubviews] ? 1 : 0);

        NSView *p0 = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 400)] autorelease];
        NSView *p1 = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 399, 400)] autorelease];
        [sv addArrangedSubview:p0];
        [sv addArrangedSubview:p1];
        check_int("sv_arranged_count_2", (long long)[[sv arrangedSubviews] count]);
        check_dbl("sv_default_hold_0", (double)[sv holdingPriorityForSubviewAtIndex:0]);
        [sv setHoldingPriority:265.0f forSubviewAtIndex:0];
        check_dbl("sv_custom_hold_0", (double)[sv holdingPriorityForSubviewAtIndex:0]);

        /* Min/max constraints & setPosition:ofDividerAtIndex: */
        P8SplitDelegate *del = [[[P8SplitDelegate alloc] init] autorelease];
        del->minCoord = 120.0;
        del->maxCoord = 420.0;
        del->canCollapseFirst = YES;
        [sv setDelegate:del];
        [sv adjustSubviews];

        [sv setPosition:250.0 ofDividerAtIndex:0];
        check_dbl("sv_pos_250_p0_w", (double)NSWidth([p0 frame]));
        check_int("sv_pos_250_p0_collapsed", [sv isSubviewCollapsed:p0] ? 1 : 0);

        [sv setPosition:480.0 ofDividerAtIndex:0];
        check_dbl("sv_pos_clamped_max_p0_w", (double)NSWidth([p0 frame]));

        /* removeArrangedSubview with arrangesAllSubviews=YES vs NO */
        [sv setDelegate:nil];
        [sv removeArrangedSubview:p0];
        check_int("sv_remove_all_yes_arranged", (long long)[[sv arrangedSubviews] count]);
        check_int("sv_remove_all_yes_superview", [p0 superview] != nil ? 1 : 0);

        [sv setArrangesAllSubviews:NO];
        [sv insertArrangedSubview:p0 atIndex:0];
        check_int("sv_insert_all_no_arranged", (long long)[[sv arrangedSubviews] count]);
        [sv removeArrangedSubview:p0];
        check_int("sv_remove_all_no_arranged", (long long)[[sv arrangedSubviews] count]);
        check_int("sv_remove_all_no_superview", [p0 superview] != nil ? 1 : 0);

        /* 5. NSStoryboard split-item relationship segue integration */
        NSString *bundlePath = create_split_storyboard_bundle();
        NSBundle *bundle = [NSBundle bundleWithPath:bundlePath];
        NSStoryboard *sb = [NSStoryboard storyboardWithName:@"SplitTest" bundle:bundle];
        check_cond("sb_loaded", sb != nil);
        NSSplitViewController *sbSVC = [sb instantiateInitialController];
        check_cond("sb_svc_class", [sbSVC isKindOfClass:[NSSplitViewController class]]);
        [sbSVC performSegueWithIdentifier:@"relSidebar" sender:sbSVC];
        [sbSVC performSegueWithIdentifier:@"relDetail" sender:sbSVC];
        check_int("sb_svc_items_count", (long long)[[sbSVC splitViewItems] count]);
        if ([[sbSVC splitViewItems] count] == 2) {
            NSSplitViewItem *si0 = [[sbSVC splitViewItems] objectAtIndex:0];
            NSSplitViewItem *si1 = [[sbSVC splitViewItems] objectAtIndex:1];
            check_str("sb_svc_item0_title", [[si0 viewController] title]);
            check_str("sb_svc_item1_title", [[si1 viewController] title]);
        }
        [[NSFileManager defaultManager] removeItemAtPath:bundlePath error:nil];
    }
    printf("PROBE_DONE FAILS=%d\n", gFails);
    return gFails == 0 ? 0 : 1;
}
