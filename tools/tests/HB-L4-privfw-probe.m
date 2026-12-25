/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-L4-privfw-probe.m -- In-guest verification probe for HB-L4-privateframeworks-wiring:
 *   (a) CoreAutoLayout: NSISEngine multi-view layout, inequalities, priority
 *       conflict resolution, and intrinsic content size (hugging & compression).
 *   (b) UIFoundation: UINibDecoder / NIBArchive decoding (both generated fixture
 *       and optional macOS compiled .nib) + NSParagraphStyle, NSTextStorage,
 *       NSTextContainer, NSLayoutManager.
 *   (c) CoreUI: CUICatalog BOM-backed Assets.car named color, bitmap image
 *       dimensions/decode/CGImage, and clean nil fallback on missing asset.
 */

#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSObjCRuntime.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSData.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSError.h>
#import <CoreAutoLayout/CoreAutoLayout.h>
#import <UIFoundation/UIFoundation.h>
#import <CoreUI/CoreUI.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(const char *name, BOOL ok, const char *detail) {
    if (ok) {
        printf("HB-L4-PRIVFW-CHECK PASS %-38s %s\n", name, detail ? detail : "");
        g_pass++;
    } else {
        printf("HB-L4-PRIVFW-CHECK FAIL %-38s %s\n", name, detail ? detail : "");
        g_fail++;
    }
    fflush(stdout);
}

static BOOL approx(double a, double b, double eps) {
    return fabs(a - b) <= eps;
}

/* ========================================================================= */
/* (a) CoreAutoLayout                                                        */
/* ========================================================================= */

static void test_core_autolayout(void) {
    NSISEngine *eng = [[NSISEngine alloc] init];
    NSObject *container = [[NSObject alloc] init];
    NSObject *leftView  = [[NSObject alloc] init];
    NSObject *rightView = [[NSObject alloc] init];

    /* Container pinned at (0, 0, 400, 200) */
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:container attribute:NSLayoutAttributeLeft relatedBy:NSLayoutRelationEqual toItem:nil attribute:NSLayoutAttributeNotAnAttribute multiplier:1.0 constant:0.0]];
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:container attribute:NSLayoutAttributeTop relatedBy:NSLayoutRelationEqual toItem:nil attribute:NSLayoutAttributeNotAnAttribute multiplier:1.0 constant:0.0]];
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:container attribute:NSLayoutAttributeWidth relatedBy:NSLayoutRelationEqual toItem:nil attribute:NSLayoutAttributeNotAnAttribute multiplier:1.0 constant:400.0]];
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:container attribute:NSLayoutAttributeHeight relatedBy:NSLayoutRelationEqual toItem:nil attribute:NSLayoutAttributeNotAnAttribute multiplier:1.0 constant:200.0]];

    /* Pinned 16pt margins, 12pt gap, equal widths, 20pt vertical margins */
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:leftView attribute:NSLayoutAttributeLeft relatedBy:NSLayoutRelationEqual toItem:container attribute:NSLayoutAttributeLeft multiplier:1.0 constant:16.0]];
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:rightView attribute:NSLayoutAttributeLeft relatedBy:NSLayoutRelationEqual toItem:leftView attribute:NSLayoutAttributeRight multiplier:1.0 constant:12.0]];
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:rightView attribute:NSLayoutAttributeRight relatedBy:NSLayoutRelationEqual toItem:container attribute:NSLayoutAttributeRight multiplier:1.0 constant:-16.0]];
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:leftView attribute:NSLayoutAttributeWidth relatedBy:NSLayoutRelationEqual toItem:rightView attribute:NSLayoutAttributeWidth multiplier:1.0 constant:0.0]];
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:leftView attribute:NSLayoutAttributeTop relatedBy:NSLayoutRelationEqual toItem:container attribute:NSLayoutAttributeTop multiplier:1.0 constant:20.0]];
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:leftView attribute:NSLayoutAttributeBottom relatedBy:NSLayoutRelationEqual toItem:container attribute:NSLayoutAttributeBottom multiplier:1.0 constant:-20.0]];
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:rightView attribute:NSLayoutAttributeTop relatedBy:NSLayoutRelationEqual toItem:leftView attribute:NSLayoutAttributeTop multiplier:1.0 constant:0.0]];
    [eng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:rightView attribute:NSLayoutAttributeHeight relatedBy:NSLayoutRelationEqual toItem:leftView attribute:NSLayoutAttributeHeight multiplier:1.0 constant:0.0]];

    [eng optimize];
    NSRect lf = [eng solvedFrameForItem:leftView];
    NSRect rf = [eng solvedFrameForItem:rightView];
    char buf[160];
    snprintf(buf, sizeof(buf), "left=(%.1f,%.1f,%.1f,%.1f) right=(%.1f,%.1f,%.1f,%.1f)",
             (double)lf.origin.x, (double)lf.origin.y, (double)lf.size.width, (double)lf.size.height,
             (double)rf.origin.x, (double)rf.origin.y, (double)rf.size.width, (double)rf.size.height);
    check("autolayout.multiview_margins_equalw",
          approx(lf.origin.x, 16.0, 1e-4) && approx(lf.origin.y, 20.0, 1e-4) &&
          approx(lf.size.width, 178.0, 1e-4) && approx(lf.size.height, 160.0, 1e-4) &&
          approx(rf.origin.x, 206.0, 1e-4) && approx(rf.origin.y, 20.0, 1e-4) &&
          approx(rf.size.width, 178.0, 1e-4) && approx(rf.size.height, 160.0, 1e-4),
          buf);

    /* Priority conflict resolution + inequality + live constant update */
    NSObject *barView = [[NSObject alloc] init];
    NSLayoutConstraint *maxW = [NSLayoutConstraint constraintWithItem:barView attribute:NSLayoutAttributeWidth relatedBy:NSLayoutRelationLessThanOrEqual toItem:nil attribute:NSLayoutAttributeNotAnAttribute multiplier:1.0 constant:300.0];
    maxW.priority = NSLayoutPriorityRequired;
    NSLayoutConstraint *hiW = [NSLayoutConstraint constraintWithItem:barView attribute:NSLayoutAttributeWidth relatedBy:NSLayoutRelationEqual toItem:nil attribute:NSLayoutAttributeNotAnAttribute multiplier:1.0 constant:350.0];
    hiW.priority = NSLayoutPriorityDefaultHigh;
    NSLayoutConstraint *loW = [NSLayoutConstraint constraintWithItem:barView attribute:NSLayoutAttributeWidth relatedBy:NSLayoutRelationEqual toItem:nil attribute:NSLayoutAttributeNotAnAttribute multiplier:1.0 constant:120.0];
    loW.priority = NSLayoutPriorityDefaultLow;
    [eng addLayoutConstraint:maxW];
    [eng addLayoutConstraint:hiW];
    [eng addLayoutConstraint:loW];
    [eng optimize];
    double bw1 = (double)[eng solvedFrameForItem:barView].size.width;
    maxW.constant = 260.0;
    [eng updateConstantForLayoutConstraint:maxW];
    [eng optimize];
    double bw2 = (double)[eng solvedFrameForItem:barView].size.width;
    snprintf(buf, sizeof(buf), "w1=%.1f w2=%.1f", bw1, bw2);
    check("autolayout.priority_ineq_update",
          approx(bw1, 300.0, 1e-4) && approx(bw2, 260.0, 1e-4), buf);

    /* Intrinsic content size: hugging (stretch) & compression resistance */
    NSISEngine *hugEng = [[NSISEngine alloc] init];
    NSObject *row = [[NSObject alloc] init];
    NSObject *lblA = [[NSObject alloc] init];
    NSObject *lblB = [[NSObject alloc] init];
    NSLayoutConstraint *rowW = [NSLayoutConstraint constraintWithItem:row attribute:NSLayoutAttributeWidth relatedBy:NSLayoutRelationEqual toItem:nil attribute:NSLayoutAttributeNotAnAttribute multiplier:1.0 constant:300.0];
    [hugEng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:row attribute:NSLayoutAttributeLeft relatedBy:NSLayoutRelationEqual toItem:nil attribute:NSLayoutAttributeNotAnAttribute multiplier:1.0 constant:0.0]];
    [hugEng addLayoutConstraint:rowW];
    [hugEng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:lblA attribute:NSLayoutAttributeLeft relatedBy:NSLayoutRelationEqual toItem:row attribute:NSLayoutAttributeLeft multiplier:1.0 constant:0.0]];
    [hugEng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:lblB attribute:NSLayoutAttributeLeft relatedBy:NSLayoutRelationEqual toItem:lblA attribute:NSLayoutAttributeRight multiplier:1.0 constant:0.0]];
    [hugEng addLayoutConstraint:[NSLayoutConstraint constraintWithItem:lblB attribute:NSLayoutAttributeRight relatedBy:NSLayoutRelationEqual toItem:row attribute:NSLayoutAttributeRight multiplier:1.0 constant:0.0]];

    /* lblA hugs strongly (750) & resists compression strongly (750); lblB hugs weakly (250) & resists weakly (250) */
    [hugEng addIntrinsicContentSize:NSMakeSize(100.0, 22.0) forItem:lblA
          horizontalHuggingPriority:NSLayoutPriorityDefaultHigh
            verticalHuggingPriority:NSLayoutPriorityDefaultHigh
    horizontalCompressionResistancePriority:NSLayoutPriorityDefaultHigh
      verticalCompressionResistancePriority:NSLayoutPriorityDefaultHigh];
    [hugEng addIntrinsicContentSize:NSMakeSize(100.0, 22.0) forItem:lblB
          horizontalHuggingPriority:NSLayoutPriorityDefaultLow
            verticalHuggingPriority:NSLayoutPriorityDefaultLow
    horizontalCompressionResistancePriority:NSLayoutPriorityDefaultLow
      verticalCompressionResistancePriority:NSLayoutPriorityDefaultLow];

    [hugEng optimize];
    double awStretch = (double)[hugEng solvedFrameForItem:lblA].size.width;
    double bwStretch = (double)[hugEng solvedFrameForItem:lblB].size.width;

    /* Shrink row to 150pt to verify compression resistance */
    rowW.constant = 150.0;
    [hugEng updateConstantForLayoutConstraint:rowW];
    [hugEng optimize];
    double awComp = (double)[hugEng solvedFrameForItem:lblA].size.width;
    double bwComp = (double)[hugEng solvedFrameForItem:lblB].size.width;

    snprintf(buf, sizeof(buf), "stretch=(%.1f,%.1f) comp=(%.1f,%.1f)",
             awStretch, bwStretch, awComp, bwComp);
    check("autolayout.intrinsic_hug_compress",
          approx(awStretch, 100.0, 1e-4) && approx(bwStretch, 200.0, 1e-4) &&
          approx(awComp, 100.0, 1e-4) && approx(bwComp, 50.0, 1e-4),
          buf);
}

/* ========================================================================= */
/* (b) UIFoundation                                                          */
/* ========================================================================= */

static void test_uifoundation(const char *optHostNibPath) {
    /* 1. Build a valid NIBArchive binary fixture with nib_writer_* */
    nib_writer_t *w = nib_writer_create();
    uint32_t cWin = 0, cStr = 0, cArr = 0, cBtn = 0, cPara = 0;
    nib_writer_add_class(w, "EdenProbeWindow", NULL, 0, &cWin);
    nib_writer_add_class(w, "NSString", NULL, 0, &cStr);
    nib_writer_add_class(w, "NSArray", NULL, 0, &cArr);
    nib_writer_add_class(w, "EdenProbeButton", NULL, 0, &cBtn);
    nib_writer_add_class(w, "NSParagraphStyle", NULL, 0, &cPara);

    uint32_t oWin = 0, oTitle = 0, oBtnTitle = 0, oBtn = 0, oSubviews = 0, oPara = 0;
    /* Pre-assign indices: 0=Window, 1=Title(NSString), 2=BtnTitle(NSString), 3=Button, 4=Subviews(NSArray), 5=NSParagraphStyle */
    nib_writer_begin_object(w, cWin, &oWin);
    nib_writer_put_ref(w, "NSTitle", 1);
    nib_writer_put_int(w, "NSWidth", 480);
    nib_writer_put_int(w, "NSHeight", 320);
    nib_writer_put_bool(w, "NSVisible", true);
    nib_writer_put_ref(w, "NSSubviews", 4);
    nib_writer_put_ref(w, "NSDefaultParagraphStyle", 5);

    nib_writer_begin_object(w, cStr, &oTitle);
    nib_writer_put_bytes(w, "NS.bytes", (const uint8_t *)"EdenProbeWindow", 15);

    nib_writer_begin_object(w, cStr, &oBtnTitle);
    nib_writer_put_bytes(w, "NS.bytes", (const uint8_t *)"LaunchEden", 10);

    nib_writer_begin_object(w, cBtn, &oBtn);
    nib_writer_put_ref(w, "NSTitle", 2);
    nib_writer_put_int(w, "NSTag", 42);

    nib_writer_begin_object(w, cArr, &oSubviews);
    nib_writer_put_ref(w, "", 3);

    nib_writer_begin_object(w, cPara, &oPara);
    nib_writer_put_int(w, "NSAlignment", (int64_t)2); /* archived Center: Right=1, Center=2 */
    nib_writer_put_double(w, "NSLineSpacing", 6.5);
    nib_writer_put_double(w, "NSMinLineHeight", 20.0);

    nib_writer_set_lne_trailer(w, true);
    uint8_t *nibBytes = NULL;
    size_t nibLen = 0;
    nib_status_t wst = nib_writer_finish(w, &nibBytes, &nibLen);
    nib_writer_destroy(w);

    const char *nibPath = "/tmp/hb-l4-fixture.nib";
    FILE *fp = (wst == NIB_OK && nibBytes) ? fopen(nibPath, "wb") : NULL;
    if (fp) {
        fwrite(nibBytes, 1, nibLen, fp);
        fclose(fp);
    }
    free(nibBytes);

    UINibDecoder *dec = [[UINibDecoder alloc] initWithContentsOfFile:[NSString stringWithUTF8String:nibPath]];
    id rootObj = [dec decodeRootObject];
    BOOL nibOk = NO;
    char buf[200] = "";
    if ([rootObj isKindOfClass:[UINibDecodedObject class]]) {
        UINibDecodedObject *win = (UINibDecodedObject *)rootObj;
        NSString *title = [win objectForKey:@"NSTitle"];
        NSNumber *width = [win objectForKey:@"NSWidth"];
        NSNumber *vis = [win objectForKey:@"NSVisible"];
        NSArray *subs = [win objectForKey:@"NSSubviews"];
        UINibDecodedObject *btn = ([subs count] == 1) ? [subs objectAtIndex:0] : nil;
        NSParagraphStyle *ps = [win objectForKey:@"NSDefaultParagraphStyle"];
        nibOk = [win.nibClassName isEqualToString:@"EdenProbeWindow"] &&
                [title isEqualToString:@"EdenProbeWindow"] &&
                [width integerValue] == 480 &&
                [vis boolValue] == YES &&
                [btn isKindOfClass:[UINibDecodedObject class]] &&
                [btn.nibClassName isEqualToString:@"EdenProbeButton"] &&
                [[btn objectForKey:@"NSTitle"] isEqualToString:@"LaunchEden"] &&
                [[btn objectForKey:@"NSTag"] integerValue] == 42 &&
                [ps isKindOfClass:[NSParagraphStyle class]] &&
                ps.alignment == NSTextAlignmentCenter &&
                approx((double)ps.lineSpacing, 6.5, 1e-4) &&
                approx((double)ps.minimumLineHeight, 20.0, 1e-4) &&
                dec.hasLNETrailer;
        snprintf(buf, sizeof(buf), "objs=%u title=%s btn=%s paraAlign=%ld lineSp=%.1f",
                 dec.objectCount,
                 title ? [title UTF8String] : "nil",
                 btn ? [[btn objectForKey:@"NSTitle"] UTF8String] : "nil",
                 (long)(ps ? ps.alignment : -1),
                 ps ? (double)ps.lineSpacing : -1.0);
    }
    [dec finishDecoding];
    check("uifoundation.nibarchive_decode", nibOk, buf);

    if (optHostNibPath && optHostNibPath[0] != '\0') {
        UINibDecoder *hdec = [[UINibDecoder alloc] initWithContentsOfFile:[NSString stringWithUTF8String:optHostNibPath]];
        id hroot = [hdec decodeRootObject];
        snprintf(buf, sizeof(buf), "objs=%u classes=%u root=%s",
                 hdec ? hdec.objectCount : 0,
                 hdec ? hdec.classCount : 0,
                 hroot ? [NSStringFromClass([hroot class]) UTF8String] : "nil");
        check("uifoundation.host_compiled_nib",
              hdec != nil && hdec.objectCount > 0 && hdec.classCount > 0 && hroot != nil,
              buf);
        [hdec finishDecoding];
    }

    /* 2. NSParagraphStyle + NSTextStorage + NSTextContainer + NSLayoutManager */
    NSMutableParagraphStyle *mps = [[NSMutableParagraphStyle alloc] init];
    mps.alignment = NSTextAlignmentJustified;
    mps.lineSpacing = 4.0;
    mps.minimumLineHeight = 20.0;
    NSParagraphStyle *psCopy = [mps copy];

    NSTextStorage *ts = [[NSTextStorage alloc] initWithString:@"Hello EdenOS PrivateFrameworks!\nSecond line of text."
                                                   attributes:@{ UIFoundationParagraphStyleAttributeName: psCopy }];
    NSLayoutManager *lm = [[NSLayoutManager alloc] init];
    NSTextContainer *tc = [[NSTextContainer alloc] initWithSize:NSMakeSize(160.0, 400.0)];
    [lm addTextContainer:tc];
    [ts addLayoutManager:lm];
    [lm ensureLayoutForTextContainer:tc];

    NSUInteger g1 = [lm numberOfGlyphs];
    NSRange line0 = NSMakeRange(0, 0);
    NSRect frag0 = [lm lineFragmentRectForGlyphAtIndex:0 effectiveRange:&line0];
    NSRect used1 = [lm usedRectForTextContainer:tc];

    [ts replaceCharactersInRange:NSMakeRange(0, 5) withString:@"Greetings"];
    [lm ensureLayoutForTextContainer:tc];
    NSUInteger g2 = [lm numberOfGlyphs];
    NSRect used2 = [lm usedRectForTextContainer:tc];

    snprintf(buf, sizeof(buf), "g1=%lu g2=%lu frag0H=%.1f usedH=%.1f->%.1f",
             (unsigned long)g1, (unsigned long)g2,
             (double)frag0.size.height, (double)used1.size.height, (double)used2.size.height);
    check("uifoundation.textkit_primitives",
          g1 == 52 && g2 == 56 &&
          approx((double)frag0.size.height, 20.0, 1e-4) &&
          line0.length > 0 && line0.length < g1 &&
          used1.size.height >= 40.0 && used2.size.height >= 40.0,
          buf);
}

/* ========================================================================= */
/* (c) CoreUI                                                                */
/* ========================================================================= */

static void test_coreui(const char *carPath,
                        const char *colorName, double expR, double expG, double expB, double expA,
                        const char *imgName, int expW, int expH, double expScale) {
    NSError *err = nil;
    CUICatalog *cat = [[CUICatalog alloc] initWithURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:carPath]]
                                                error:&err];
    char buf[220];
    snprintf(buf, sizeof(buf), "renditions=%u facets=%u err=%s",
             cat ? cat.renditionCount : 0, cat ? cat.facetCount : 0,
             err ? [[err localizedDescription] UTF8String] : "none");
    check("coreui.catalog_open", cat != nil && cat.renditionCount > 0 && cat.facetCount > 0, buf);
    if (!cat) return;

    /* Named color lookup */
    CUINamedColor *col = [cat colorWithName:[NSString stringWithUTF8String:colorName]
                               displayGamut:CUIDisplayGamutSRGB];
    snprintf(buf, sizeof(buf), "name=%s rgba=(%.3f,%.3f,%.3f,%.3f) comps=%u",
             colorName,
             col ? (double)col.redComponent : -1.0,
             col ? (double)col.greenComponent : -1.0,
             col ? (double)col.blueComponent : -1.0,
             col ? (double)col.alphaComponent : -1.0,
             col ? col.componentCount : 0);
    check("coreui.named_color",
          col != nil &&
          approx((double)col.redComponent, expR, 0.02) &&
          approx((double)col.greenComponent, expG, 0.02) &&
          approx((double)col.blueComponent, expB, 0.02) &&
          approx((double)col.alphaComponent, expA, 0.02),
          buf);

    /* Named image lookup + pixel dimensions + decoded bitmap payload */
    CUINamedImage *img = [cat imageWithName:[NSString stringWithUTF8String:imgName]
                                scaleFactor:(CGFloat)expScale];
    snprintf(buf, sizeof(buf), "name=%s px=%ux%u pt=%.1fx%.1f bmp=%luB bpr=%u bpp=%u",
             imgName,
             img ? img.pixelWidth : 0, img ? img.pixelHeight : 0,
             img ? (double)img.size.width : 0.0, img ? (double)img.size.height : 0.0,
             (unsigned long)(img.bitmapData ? [img.bitmapData length] : 0),
             img ? img.bytesPerRow : 0, img ? img.bytesPerPixel : 0);
    check("coreui.named_image_dimensions",
          img != nil &&
          (int)img.pixelWidth == expW && (int)img.pixelHeight == expH &&
          [img.bitmapData length] >= (NSUInteger)(expW * expH),
          buf);

    /* Clean nil fallback when asset is absent */
    NSString *missing = @"__EdenMissingAsset_DoesNotExist__";
    CUINamedImage *noImg = [cat imageWithName:missing scaleFactor:2.0];
    CUINamedColor *noCol = [cat colorWithName:missing displayGamut:CUIDisplayGamutSRGB];
    CUIThemeRendition *noRend = [cat renditionWithName:missing scaleFactor:1.0 appearanceName:@"NSAppearanceNameDarkAqua"];
    CUINamedData *noData = [cat dataWithName:missing];
    check("coreui.missing_asset_fallback",
          noImg == nil && noCol == nil && noRend == nil && noData == nil,
          "all 4 missing lookups returned nil cleanly");
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 11) {
            fprintf(stderr, "usage: %s <Assets.car> <colorName> <r> <g> <b> <a> <imgName> <w> <h> <scale> [optHostNib]\n", argv[0]);
            return 2;
        }
        test_core_autolayout();
        test_uifoundation(argc >= 12 ? argv[11] : NULL);
        test_coreui(argv[1],
                    argv[2], atof(argv[3]), atof(argv[4]), atof(argv[5]), atof(argv[6]),
                    argv[7], atoi(argv[8]), atoi(argv[9]), atof(argv[10]));

        printf("HB-L4-PRIVFW-SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
        fflush(stdout);
        return (g_fail == 0) ? 0 : 1;
    }
}
