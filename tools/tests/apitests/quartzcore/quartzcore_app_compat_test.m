/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <math.h>
#import <stdio.h>
#import <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, int val, int expect) {
    g_checks++;
    printf("CHECK %s: %d\n", key, val);
    if (val != expect) {
        fprintf(stderr, "FAIL %s: got %d expected %d\n", key, val, expect);
        g_fails++;
    }
}

static void check_str(const char *key, const char *val, const char *expect) {
    const char *safe = val ? val : "(nil)";
    g_checks++;
    printf("CHECK %s: %s\n", key, safe);
    if (strcmp(safe, expect) != 0) {
        fprintf(stderr, "FAIL %s: got '%s' expected '%s'\n", key, safe, expect);
        g_fails++;
    }
}

static void check_dbl4(const char *key, double val, double expect, double tol) {
    g_checks++;
    printf("CHECK %s: %.4f\n", key, val);
    if (fabs(val - expect) > tol) {
        fprintf(stderr, "FAIL %s: got %.6f expected %.6f (tol %.6f)\n", key, val, expect, tol);
        g_fails++;
    }
}

int main(void) {
    @autoreleasepool {
        /* 1. CAFrameRateRange */
        check_int("frr_sizeof", (int)sizeof(CAFrameRateRange), 12);
        CAFrameRateRange def = CAFrameRateRangeDefault;
        check_dbl4("frr_default_min", def.minimum, 0.0, 1e-6);
        check_dbl4("frr_default_max", def.maximum, 0.0, 1e-6);
        check_dbl4("frr_default_pref", def.preferred, 0.0, 1e-6);

        CAFrameRateRange r1 = CAFrameRateRangeMake(30.0f, 120.0f, 60.0f);
        CAFrameRateRange r2 = CAFrameRateRangeMake(30.0f, 120.0f, 60.0f);
        CAFrameRateRange r3 = CAFrameRateRangeMake(30.0f, 120.0f, 0.0f);
        check_dbl4("frr_make_min", r1.minimum, 30.0, 1e-6);
        check_dbl4("frr_make_max", r1.maximum, 120.0, 1e-6);
        check_dbl4("frr_make_pref", r1.preferred, 60.0, 1e-6);
        check_int("frr_eq_same", CAFrameRateRangeIsEqualToRange(r1, r2) ? 1 : 0, 1);
        check_int("frr_eq_diff", CAFrameRateRangeIsEqualToRange(r1, r3) ? 1 : 0, 0);

        /* 2. CASpringAnimation */
        CASpringAnimation *sp = [CASpringAnimation animationWithKeyPath:@"position.x"];
        check_int("spring_is_basic", [sp isKindOfClass:[CABasicAnimation class]] ? 1 : 0, 1);
        check_dbl4("spring_def_mass", sp.mass, 1.0, 1e-6);
        check_dbl4("spring_def_stiffness", sp.stiffness, 100.0, 1e-6);
        check_dbl4("spring_def_damping", sp.damping, 10.0, 1e-6);
        check_dbl4("spring_def_velocity", sp.initialVelocity, 0.0, 1e-6);
        check_int("spring_def_overdamp", sp.allowsOverdamping ? 1 : 0, 0);
        check_dbl4("spring_def_settle", sp.settlingDuration, 1.4727, 0.001);

        CASpringAnimation *sp2 = [CASpringAnimation animation];
        sp2.mass = 2.0;
        sp2.stiffness = 200.0;
        sp2.damping = 15.0;
        sp2.initialVelocity = 0.0;
        check_dbl4("spring_under_settle", sp2.settlingDuration, 1.9327, 0.001);

        CASpringAnimation *spVel = [CASpringAnimation animation];
        spVel.mass = 1.0;
        spVel.stiffness = 300.0;
        spVel.damping = 10.0;
        spVel.initialVelocity = 5.0;
        check_dbl4("spring_vel_pos_settle", spVel.settlingDuration, 1.3816, 0.001);

        CASpringAnimation *spCrit = [CASpringAnimation animation];
        spCrit.mass = 1.0;
        spCrit.stiffness = 100.0;
        spCrit.damping = 20.0;
        check_dbl4("spring_crit_settle", spCrit.settlingDuration, 1.0000, 0.001);

        CASpringAnimation *spClamp = [CASpringAnimation animation];
        spClamp.mass = 1.0;
        spClamp.stiffness = 100.0;
        spClamp.damping = 40.0;
        spClamp.allowsOverdamping = NO;
        check_dbl4("spring_clamp_settle", spClamp.settlingDuration, 1.0000, 0.001);

        CASpringAnimation *spOver = [CASpringAnimation animation];
        spOver.mass = 1.0;
        spOver.stiffness = 100.0;
        spOver.damping = 40.0;
        spOver.allowsOverdamping = YES;
        check_int(
            "spring_over_gt_crit",
            (spOver.settlingDuration > spCrit.settlingDuration && spOver.settlingDuration < 10.0)
                ? 1
                : 0,
            1);

        CASpringAnimation *spZero = [CASpringAnimation animation];
        spZero.damping = 0.0;
        check_int("spring_zero_damp_huge", spZero.settlingDuration > 1e30 ? 1 : 0, 1);

        CASpringAnimation *spCopy = [spOver copy];
        check_dbl4("spring_copy_damping", spCopy.damping, 40.0, 1e-6);
        check_int("spring_copy_overdamp", spCopy.allowsOverdamping ? 1 : 0, 1);

        /* 3. CAEmitterCell */
        CAEmitterCell *cell = [CAEmitterCell emitterCell];
        check_int("cell_nonnull", cell != nil ? 1 : 0, 1);
        check_int("cell_def_name_nil", cell.name == nil ? 1 : 0, 1);
        check_int("cell_def_enabled", cell.enabled ? 1 : 0, 1);
        check_dbl4("cell_def_birthRate", cell.birthRate, 0.0, 1e-6);
        check_dbl4("cell_def_lifetime", cell.lifetime, 0.0, 1e-6);
        check_dbl4("cell_def_velocity", cell.velocity, 0.0, 1e-6);
        check_dbl4("cell_def_scale", cell.scale, 1.0, 1e-6);
        check_int("cell_def_color_nonnull", cell.color != NULL ? 1 : 0, 1);
        check_dbl4("cell_def_rect_w", cell.contentsRect.size.width, 1.0, 1e-6);
        check_dbl4("cell_def_rect_h", cell.contentsRect.size.height, 1.0, 1e-6);
        check_dbl4("cell_def_speed", cell.speed, 1.0, 1e-6);

        cell.name = @"spark";
        cell.birthRate = 25.0f;
        cell.lifetime = 2.5f;
        cell.velocity = 80.0;
        cell.scale = 0.5;
        cell.enabled = NO;
        CAEmitterCell *cellCopy = [cell copy];
        check_str("cell_copy_name", cellCopy.name.UTF8String, "spark");
        check_dbl4("cell_copy_birthRate", cellCopy.birthRate, 25.0, 1e-6);
        check_dbl4("cell_copy_lifetime", cellCopy.lifetime, 2.5, 1e-6);
        check_dbl4("cell_copy_velocity", cellCopy.velocity, 80.0, 1e-6);
        check_dbl4("cell_copy_scale", cellCopy.scale, 0.5, 1e-6);
        check_int("cell_copy_enabled", cellCopy.enabled ? 1 : 0, 0);

        /* 4. CAEmitterLayer & constants */
        check_str("const_point", kCAEmitterLayerPoint.UTF8String, "point");
        check_str("const_line", kCAEmitterLayerLine.UTF8String, "line");
        check_str("const_rectangle", kCAEmitterLayerRectangle.UTF8String, "rectangle");
        check_str("const_cuboid", kCAEmitterLayerCuboid.UTF8String, "cuboid");
        check_str("const_circle", kCAEmitterLayerCircle.UTF8String, "circle");
        check_str("const_sphere", kCAEmitterLayerSphere.UTF8String, "sphere");
        check_str("const_points", kCAEmitterLayerPoints.UTF8String, "points");
        check_str("const_outline", kCAEmitterLayerOutline.UTF8String, "outline");
        check_str("const_surface", kCAEmitterLayerSurface.UTF8String, "surface");
        check_str("const_volume", kCAEmitterLayerVolume.UTF8String, "volume");
        check_str("const_unordered", kCAEmitterLayerUnordered.UTF8String, "unordered");
        check_str("const_oldestFirst", kCAEmitterLayerOldestFirst.UTF8String, "oldestFirst");
        check_str("const_oldestLast", kCAEmitterLayerOldestLast.UTF8String, "oldestLast");
        check_str("const_backToFront", kCAEmitterLayerBackToFront.UTF8String, "backToFront");
        check_str("const_additive", kCAEmitterLayerAdditive.UTF8String, "additive");

        CAEmitterLayer *el = [CAEmitterLayer layer];
        check_int("emitter_is_layer", [el isKindOfClass:[CALayer class]] ? 1 : 0, 1);
        check_dbl4("emitter_def_birthRate", el.birthRate, 1.0, 1e-6);
        check_dbl4("emitter_def_lifetime", el.lifetime, 1.0, 1e-6);
        check_str("emitter_def_shape", el.emitterShape.UTF8String, "point");
        check_str("emitter_def_mode", el.emitterMode.UTF8String, "volume");
        check_str("emitter_def_render", el.renderMode.UTF8String, "unordered");
        check_int("emitter_def_preservesDepth", el.preservesDepth ? 1 : 0, 0);
        check_int("emitter_def_seed", (int)el.seed, 0);

        el.emitterCells = @[ cellCopy ];
        el.emitterPosition = CGPointMake(100.0, 200.0);
        el.emitterSize = CGSizeMake(50.0, 25.0);
        el.emitterShape = kCAEmitterLayerPoint;
        el.renderMode = kCAEmitterLayerAdditive;
        el.seed = 42u;
        el.preservesDepth = YES;
        check_int("emitter_cells_count", (int)el.emitterCells.count, 1);
        check_dbl4("emitter_pos_x", el.emitterPosition.x, 100.0, 1e-6);
        check_dbl4("emitter_size_w", el.emitterSize.width, 50.0, 1e-6);
        check_str("emitter_set_render", el.renderMode.UTF8String, "additive");
        check_int("emitter_set_seed", (int)el.seed, 42);
        check_int("emitter_set_preservesDepth", el.preservesDepth ? 1 : 0, 1);

        /* 5. CATransformLayer */
        CATransformLayer *tl = [CATransformLayer layer];
        check_int("transform_is_layer", [tl isKindOfClass:[CALayer class]] ? 1 : 0, 1);
        check_dbl4("transform_def_opacity", tl.opacity, 1.0, 1e-6);
        CALayer *sub = [CALayer layer];
        [tl addSublayer:sub];
        check_int("transform_sublayers_count", (int)tl.sublayers.count, 1);

        /* 6. CAEDRMetadata */
        check_int("edr_is_available", [CAEDRMetadata isAvailable] ? 1 : 0, 1);
        CAEDRMetadata *hlg = [CAEDRMetadata HLGMetadata];
        CAEDRMetadata *hlg2 = [CAEDRMetadata HLGMetadata];
        check_int("edr_hlg_nonnull", hlg != nil ? 1 : 0, 1);
        check_int("edr_hlg_equal", [hlg isEqual:hlg2] ? 1 : 0, 1);
        CAEDRMetadata *hdr10 = [CAEDRMetadata HDR10MetadataWithDisplayInfo:nil
                                                               contentInfo:nil
                                                        opticalOutputScale:100.0f];
        CAEDRMetadata *hdr10Copy = [hdr10 copy];
        check_int("edr_hdr10_nonnull", hdr10 != nil ? 1 : 0, 1);
        check_int("edr_hdr10_copy_equal", [hdr10 isEqual:hdr10Copy] ? 1 : 0, 1);
        CAEDRMetadata *hdr10Lum = [CAEDRMetadata HDR10MetadataWithMinLuminance:0.005f
                                                                  maxLuminance:1000.0f
                                                            opticalOutputScale:100.0f];
        check_int("edr_hdr10_lum_nonnull", hdr10Lum != nil ? 1 : 0, 1);

        /* 7. CALayerHost (SPI class resolved at runtime for stock-SDK compile) */
        Class lhCls = NSClassFromString(@"CALayerHost");
        check_int("layerhost_class_exists", lhCls != Nil ? 1 : 0, 1);
        id lh = [lhCls layer];
        check_int("layerhost_is_layer", [lh isKindOfClass:[CALayer class]] ? 1 : 0, 1);
        check_int("layerhost_def_contextId", (int)[[lh valueForKey:@"contextId"] unsignedIntValue],
                  0);
        check_int("layerhost_def_preservesFlip",
                  [[lh valueForKey:@"preservesFlip"] boolValue] ? 1 : 0, 0);
        [lh setValue:@(12345u) forKey:@"contextId"];
        [lh setValue:@(YES) forKey:@"preservesFlip"];
        check_int("layerhost_set_contextId", (int)[[lh valueForKey:@"contextId"] unsignedIntValue],
                  12345);
        check_int("layerhost_set_preservesFlip",
                  [[lh valueForKey:@"preservesFlip"] boolValue] ? 1 : 0, 1);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-FND-QUARTZCORE-COMPAT-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
