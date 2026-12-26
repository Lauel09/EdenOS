/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* cgcontext_gstate_restore_test.m -- Differential probe for CG-GSTATE-RESTORE:
 * Found by ticket APP-VLC-14.
 * CGContextRestoreGState / O2ContextRestoreGState must never pop the base
 * graphics state or dereference NULL on stack underflow.
 */

#import <CoreGraphics/CoreGraphics.h>
#import <math.h>
#import <stdio.h>
#import <string.h>

static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        g_fails++;
    }
}

static int near_f(CGFloat a, CGFloat b) {
    return fabs((double)a - (double)b) < 1e-4;
}

static int ctm_eq(CGAffineTransform t, CGFloat a, CGFloat b, CGFloat c, CGFloat d, CGFloat tx,
                  CGFloat ty) {
    return near_f(t.a, a) && near_f(t.b, b) && near_f(t.c, c) && near_f(t.d, d) &&
           near_f(t.tx, tx) && near_f(t.ty, ty);
}

int main(void) {
    /* 1. NULL context is a safe no-op */
    CGContextRestoreGState(NULL);
    CGContextSaveGState(NULL);
    check_bool("null_ctx_noop", 1);

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    unsigned char buf[16 * 16 * 4];
    memset(buf, 0, sizeof(buf));
    CGContextRef ctx = CGBitmapContextCreate(buf, 16, 16, 8, 16 * 4, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    check_bool("ctx_created", ctx != NULL);
    if (ctx == NULL) {
        CGColorSpaceRelease(cs);
        printf("FAILS=%d\nCG-GSTATE-RESTORE-PROBE-DONE\n", g_fails);
        return 1;
    }

    /* 2. Establish base state and trigger unmatched restores on depth-1 stack */
    CGContextTranslateCTM(ctx, 4.0, 5.0);
    CGContextSetRGBFillColor(ctx, 1.0, 0.0, 0.0, 1.0);

    CGContextRestoreGState(ctx);
    CGContextRestoreGState(ctx);
    CGAffineTransform ctm1 = CGContextGetCTM(ctx);
    check_bool("underflow_preserves_base_ctm", ctm_eq(ctm1, 1.0, 0.0, 0.0, 1.0, 4.0, 5.0));

    /* 3. Balanced save/restore followed by extra unmatched restores */
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, 10.0, 20.0);
    CGAffineTransform ctm2 = CGContextGetCTM(ctx);
    check_bool("save_push_ctm", ctm_eq(ctm2, 1.0, 0.0, 0.0, 1.0, 14.0, 25.0));

    CGContextRestoreGState(ctx);
    CGAffineTransform ctm3 = CGContextGetCTM(ctx);
    check_bool("matched_restore_ctm", ctm_eq(ctm3, 1.0, 0.0, 0.0, 1.0, 4.0, 5.0));

    CGContextRestoreGState(ctx);
    CGContextRestoreGState(ctx);
    CGAffineTransform ctm4 = CGContextGetCTM(ctx);
    check_bool("extra_restore_preserves_base_ctm", ctm_eq(ctm4, 1.0, 0.0, 0.0, 1.0, 4.0, 5.0));

    /* 4. Nested save/save/restore/restore + extra restore */
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, 1.0, 2.0);
    CGContextSaveGState(ctx);
    CGContextScaleCTM(ctx, 2.0, 2.0);
    CGAffineTransform ctm5 = CGContextGetCTM(ctx);
    check_bool("nested_save2_ctm", ctm_eq(ctm5, 2.0, 0.0, 0.0, 2.0, 5.0, 7.0));

    CGContextRestoreGState(ctx);
    CGAffineTransform ctm6 = CGContextGetCTM(ctx);
    check_bool("nested_restore1_ctm", ctm_eq(ctm6, 1.0, 0.0, 0.0, 1.0, 5.0, 7.0));

    CGContextRestoreGState(ctx);
    CGAffineTransform ctm7 = CGContextGetCTM(ctx);
    check_bool("nested_restore2_ctm", ctm_eq(ctm7, 1.0, 0.0, 0.0, 1.0, 4.0, 5.0));

    CGContextRestoreGState(ctx);
    CGAffineTransform ctm8 = CGContextGetCTM(ctx);
    check_bool("nested_extra_restore_ctm", ctm_eq(ctm8, 1.0, 0.0, 0.0, 1.0, 4.0, 5.0));

    /* 5. Drawing still works cleanly after underflow using preserved base fill & CTM */
    CGContextFillRect(ctx, CGRectMake(0.0, 0.0, 4.0, 4.0));
    /* CTM tx=4, ty=5 in bottom-left CG coords -> y in [5,9) -> top-down rows [7,11) */
    int hit_row = 16 - 1 - 6; /* y=6 in bottom-left -> row 9 */
    int hit_off = (hit_row * 16 + 5) * 4;
    check_bool("draw_after_underflow_red_pixel", buf[hit_off + 0] == 255 && buf[hit_off + 1] == 0 &&
                                                     buf[hit_off + 2] == 0 &&
                                                     buf[hit_off + 3] == 255);
    int miss_off = (0 * 16 + 0) * 4;
    check_bool("draw_after_underflow_outside_clear",
               buf[miss_off + 0] == 0 && buf[miss_off + 1] == 0 && buf[miss_off + 2] == 0 &&
                   buf[miss_off + 3] == 0);

    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);

    printf("FAILS=%d\n", g_fails);
    printf("CG-GSTATE-RESTORE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
