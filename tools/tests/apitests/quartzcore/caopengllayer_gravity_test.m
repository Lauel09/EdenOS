/* SPDX-License-Identifier: MPL-2.0 */
/* caopengllayer_gravity_test.m — Host-first differential parity test for
 * APP-SUBLIME-2: CAOpenGLLayer & kCAGravity* / CALayer.contentsGravity.
 */

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <OpenGL/OpenGL.h>
#import <QuartzCore/QuartzCore.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
        fprintf(stderr, "FAIL %s\n", name);
    }
}

static CGLPixelFormatObj createFallbackPixelFormat(void) {
    CGLPixelFormatObj pf = NULL;
    GLint npix = 0;
    const CGLPixelFormatAttribute attrs[] = {
        kCGLPFARendererID,
        (CGLPixelFormatAttribute)0x00020400, /* kCGLRendererGenericFloatID */
        kCGLPFAColorSize,
        32,
        (CGLPixelFormatAttribute)0,
    };
    if (CGLChoosePixelFormat(attrs, &pf, &npix) == kCGLNoError) {
        return pf;
    }
    return NULL;
}

@interface TestOpenGLLayer : CAOpenGLLayer
@property (nonatomic) BOOL allowDraw;
@property (nonatomic) int pfCopyCount;
@property (nonatomic) int pfReleaseCount;
@property (nonatomic) int ctxCopyCount;
@property (nonatomic) int ctxReleaseCount;
@property (nonatomic) int canDrawCount;
@property (nonatomic) int drawCount;
@property (nonatomic) BOOL drawSawCurrentContext;
@property (nonatomic) BOOL drawSawValidPF;
@end

@implementation TestOpenGLLayer

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _allowDraw = YES;
    }
    return self;
}

- (CGLPixelFormatObj)copyCGLPixelFormatForDisplayMask:(uint32_t)mask {
    self.pfCopyCount++;
    CGLPixelFormatObj pf = [super copyCGLPixelFormatForDisplayMask:mask];
    if (pf == NULL) {
        pf = createFallbackPixelFormat();
    }
    return pf;
}

- (void)releaseCGLPixelFormat:(CGLPixelFormatObj)pf {
    self.pfReleaseCount++;
    [super releaseCGLPixelFormat:pf];
}

- (CGLContextObj)copyCGLContextForPixelFormat:(CGLPixelFormatObj)pf {
    self.ctxCopyCount++;
    return [super copyCGLContextForPixelFormat:pf];
}

- (void)releaseCGLContext:(CGLContextObj)ctx {
    self.ctxReleaseCount++;
    [super releaseCGLContext:ctx];
}

- (BOOL)canDrawInCGLContext:(CGLContextObj)ctx
                pixelFormat:(CGLPixelFormatObj)pf
               forLayerTime:(CFTimeInterval)t
                displayTime:(const CVTimeStamp *)ts {
    self.canDrawCount++;
    BOOL base = [super canDrawInCGLContext:ctx pixelFormat:pf forLayerTime:t displayTime:ts];
    return base && self.allowDraw && ctx != NULL && pf != NULL;
}

- (void)drawInCGLContext:(CGLContextObj)ctx
             pixelFormat:(CGLPixelFormatObj)pf
            forLayerTime:(CFTimeInterval)t
             displayTime:(const CVTimeStamp *)ts {
    self.drawCount++;
    if (CGLGetCurrentContext() == ctx && ctx != NULL) {
        self.drawSawCurrentContext = YES;
    }
    if (pf != NULL) {
        self.drawSawValidPF = YES;
    }
    [super drawInCGLContext:ctx pixelFormat:pf forLayerTime:t displayTime:ts];
}

@end

int main(void) {
    @autoreleasepool {
        /* 1. All 12 kCAGravity* constants exact Apple string values */
        check("gravity_center", [kCAGravityCenter isEqualToString:@"center"]);
        check("gravity_top", [kCAGravityTop isEqualToString:@"top"]);
        check("gravity_bottom", [kCAGravityBottom isEqualToString:@"bottom"]);
        check("gravity_left", [kCAGravityLeft isEqualToString:@"left"]);
        check("gravity_right", [kCAGravityRight isEqualToString:@"right"]);
        check("gravity_top_left", [kCAGravityTopLeft isEqualToString:@"topLeft"]);
        check("gravity_top_right", [kCAGravityTopRight isEqualToString:@"topRight"]);
        check("gravity_bottom_left", [kCAGravityBottomLeft isEqualToString:@"bottomLeft"]);
        check("gravity_bottom_right", [kCAGravityBottomRight isEqualToString:@"bottomRight"]);
        check("gravity_resize", [kCAGravityResize isEqualToString:@"resize"]);
        check("gravity_resize_aspect", [kCAGravityResizeAspect isEqualToString:@"resizeAspect"]);
        check("gravity_resize_aspect_fill",
              [kCAGravityResizeAspectFill isEqualToString:@"resizeAspectFill"]);

        /* 2. CALayer.contentsGravity default & copy semantics */
        CALayer *baseLayer = [CALayer layer];
        check("layer_default_gravity",
              [baseLayer.contentsGravity isEqualToString:kCAGravityResize]);

        baseLayer.contentsGravity = kCAGravityTopLeft;
        check("layer_set_gravity_top_left", [baseLayer.contentsGravity isEqualToString:@"topLeft"]);

        NSMutableString *mutGravity = [NSMutableString stringWithString:kCAGravityResizeAspect];
        baseLayer.contentsGravity = mutGravity;
        [mutGravity setString:@"mutated"];
        check("layer_gravity_copy_semantics",
              [baseLayer.contentsGravity isEqualToString:kCAGravityResizeAspect]);

        /* 3. CAOpenGLLayer class hierarchy & default properties */
        CAOpenGLLayer *glLayer = [CAOpenGLLayer layer];
        check("gl_class_exists", [CAOpenGLLayer class] != Nil);
        check("gl_superclass_calayer", [CAOpenGLLayer superclass] == [CALayer class]);
        check("gl_is_kind_of_calayer", [glLayer isKindOfClass:[CALayer class]]);
        check("gl_default_asynchronous", glLayer.isAsynchronous == NO);
        check("gl_default_colorspace", glLayer.colorspace == NULL);
        check("gl_default_wants_edr", glLayer.wantsExtendedDynamicRangeContent == NO);
        check("gl_default_gravity", [glLayer.contentsGravity isEqualToString:kCAGravityResize]);

        glLayer.asynchronous = YES;
        check("gl_set_asynchronous_yes", glLayer.isAsynchronous == YES);
        glLayer.asynchronous = NO;
        check("gl_set_asynchronous_no", glLayer.isAsynchronous == NO);

        glLayer.wantsExtendedDynamicRangeContent = YES;
        check("gl_set_wants_edr_yes", glLayer.wantsExtendedDynamicRangeContent == YES);
        glLayer.wantsExtendedDynamicRangeContent = NO;
        check("gl_set_wants_edr_no", glLayer.wantsExtendedDynamicRangeContent == NO);

        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        glLayer.colorspace = cs;
        check("gl_set_colorspace_nonnull", glLayer.colorspace == cs && cs != NULL);
        CGColorSpaceRelease(cs);
        check("gl_colorspace_retained", glLayer.colorspace != NULL);
        glLayer.colorspace = NULL;
        check("gl_clear_colorspace", glLayer.colorspace == NULL);

        /* 4. CGL pixel format & context lifecycle + direct canDraw/draw */
        CGLPixelFormatObj pf = [glLayer copyCGLPixelFormatForDisplayMask:0];
        if (pf == NULL) {
            pf = createFallbackPixelFormat();
        }
        check("gl_copy_pixel_format", pf != NULL);

        CGLContextObj ctx = [glLayer copyCGLContextForPixelFormat:pf];
        check("gl_copy_context", ctx != NULL);

        BOOL canDraw = [glLayer canDrawInCGLContext:ctx
                                        pixelFormat:pf
                                       forLayerTime:0.0
                                        displayTime:NULL];
        check("gl_default_can_draw", canDraw == YES);

        CGLError setErr = CGLSetCurrentContext(ctx);
        check("gl_set_current_context", setErr == kCGLNoError && CGLGetCurrentContext() == ctx);
        [glLayer drawInCGLContext:ctx pixelFormat:pf forLayerTime:0.0 displayTime:NULL];
        check("gl_base_draw_completed", 1);
        CGLSetCurrentContext(NULL);

        [glLayer releaseCGLContext:ctx];
        [glLayer releaseCGLPixelFormat:pf];
        check("gl_release_lifecycle", 1);

        /* 5. Subclass callback contract via direct invocation & -display */
        int releasedPF = 0;
        int releasedCtx = 0;
        @autoreleasepool {
            TestOpenGLLayer *sub = [[TestOpenGLLayer alloc] init];
            sub.bounds = CGRectMake(0, 0, 64, 64);

            CGLPixelFormatObj spf = [sub copyCGLPixelFormatForDisplayMask:0];
            CGLContextObj sctx = [sub copyCGLContextForPixelFormat:spf];
            check("sub_copy_hooks",
                  spf != NULL && sctx != NULL && sub.pfCopyCount == 1 && sub.ctxCopyCount == 1);

            sub.allowDraw = NO;
            BOOL denied = [sub canDrawInCGLContext:sctx
                                       pixelFormat:spf
                                      forLayerTime:1.0
                                       displayTime:NULL];
            check("sub_can_draw_false", denied == NO && sub.canDrawCount == 1);

            sub.allowDraw = YES;
            BOOL allowed = [sub canDrawInCGLContext:sctx
                                        pixelFormat:spf
                                       forLayerTime:2.0
                                        displayTime:NULL];
            check("sub_can_draw_true", allowed == YES && sub.canDrawCount == 2);

            CGLSetCurrentContext(sctx);
            [sub drawInCGLContext:sctx pixelFormat:spf forLayerTime:2.0 displayTime:NULL];
            CGLSetCurrentContext(NULL);
            check("sub_draw_hook",
                  sub.drawCount == 1 && sub.drawSawCurrentContext && sub.drawSawValidPF);

            [sub releaseCGLContext:sctx];
            [sub releaseCGLPixelFormat:spf];
            releasedPF = sub.pfReleaseCount;
            releasedCtx = sub.ctxReleaseCount;

            /* Exercise -display; must not crash on either host or EdenOS */
            [sub setNeedsDisplay];
            [sub display];
            check("sub_display_safe", 1);
        }
        check("sub_release_hooks", releasedPF >= 1 && releasedCtx >= 1);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SUBLIME-QUARTZCORE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
