// SPDX-License-Identifier: MPL-2.0
// cayer_geometry_flipped_test.m -- Differential host-vs-EdenOS parity probe
// for CALayer geometryFlipped (setGeometryFlipped:, isGeometryFlipped,
// contentsAreFlipped, KVC, normalization, sublayer XOR, and needsLayout).

#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/message.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, BOOL cond, const char *detail) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "mismatch");
    }
}

static void check_str(const char *name, const char *got, const char *expected) {
    g_checks++;
    if (got && expected && strcmp(got, expected) == 0) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (got=%s expected=%s)\n", name, got ? got : "(null)",
               expected ? expected : "(null)");
    }
}

static void check_int(const char *name, long got, long expected) {
    g_checks++;
    if (got == expected) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (got=%ld expected=%ld)\n", name, got, expected);
    }
}

int main(void) {
    @autoreleasepool {
        Class cls = [CALayer class];

        // 1. Selectors and exact ObjC method type encodings
        SEL setSel = @selector(setGeometryFlipped:);
        SEL getSel = @selector(isGeometryFlipped);
        SEL plainSel = NSSelectorFromString(@"geometryFlipped");
        SEL contentsSel = @selector(contentsAreFlipped);

        BOOL hasSet = [cls instancesRespondToSelector:setSel];
        BOOL hasGet = [cls instancesRespondToSelector:getSel];
        BOOL hasPlain = [cls instancesRespondToSelector:plainSel];
        BOOL hasContents = [cls instancesRespondToSelector:contentsSel];

        check_bool("responds_setGeometryFlipped", hasSet, "setGeometryFlipped: missing");
        check_bool("responds_isGeometryFlipped", hasGet, "isGeometryFlipped missing");
        check_bool("no_plain_geometryFlipped_getter", !hasPlain,
                   "unexpected geometryFlipped getter");
        check_bool("responds_contentsAreFlipped", hasContents, "contentsAreFlipped missing");

        Method mSet = class_getInstanceMethod(cls, setSel);
        Method mGet = class_getInstanceMethod(cls, getSel);
        Method mContents = class_getInstanceMethod(cls, contentsSel);
        check_str("enc_setGeometryFlipped", mSet ? method_getTypeEncoding(mSet) : NULL,
                  "v20@0:8B16");
        check_str("enc_isGeometryFlipped", mGet ? method_getTypeEncoding(mGet) : NULL, "B16@0:8");
        check_str("enc_contentsAreFlipped", mContents ? method_getTypeEncoding(mContents) : NULL,
                  "B16@0:8");

        objc_property_t prop = class_getProperty(cls, "geometryFlipped");
        const char *attrs = prop ? property_getAttributes(prop) : NULL;
        check_bool("property_geometryFlipped_exists", prop != NULL, "property missing");
        check_bool("property_geometryFlipped_is_bool_with_getter",
                   attrs != NULL && strstr(attrs, "TB") != NULL &&
                       strstr(attrs, "GisGeometryFlipped") != NULL,
                   attrs ? attrs : "(null)");

        if (!hasSet || !hasGet || !hasContents) {
            printf("CHECKS=%d\n", g_checks);
            printf("FAILS=%d\n", g_fails);
            printf("QUARTZCORE-LAYER-GEOMETRY-FLIPPED-PROBE-DONE\n");
            return g_fails == 0 ? 0 : 1;
        }

        // 2. Default state on freshly created layer
        CALayer *layer = [CALayer layer];
        check_int("default_isGeometryFlipped", [layer isGeometryFlipped] ? 1 : 0, 0);
        check_int("default_contentsAreFlipped", [layer contentsAreFlipped] ? 1 : 0, 0);
        check_int("default_kvc_geometryFlipped",
                  [[layer valueForKey:@"geometryFlipped"] boolValue] ? 1 : 0, 0);

        // 3. Toggle YES -> NO and verify readback + KVC + needsLayout side effect
        check_int("initial_needsLayout", [layer needsLayout] ? 1 : 0, 0);
        check_int("initial_needsDisplay", [layer needsDisplay] ? 1 : 0, 0);
        [layer setGeometryFlipped:YES];
        check_int("after_yes_isGeometryFlipped", [layer isGeometryFlipped] ? 1 : 0, 1);
        check_int("after_yes_contentsAreFlipped", [layer contentsAreFlipped] ? 1 : 0, 1);
        check_int("after_yes_kvc", [[layer valueForKey:@"geometryFlipped"] boolValue] ? 1 : 0, 1);
        check_int("after_yes_needsLayout", [layer needsLayout] ? 1 : 0, 1);
        check_int("after_yes_needsDisplay", [layer needsDisplay] ? 1 : 0, 0);

        [layer setGeometryFlipped:NO];
        check_int("after_no_isGeometryFlipped", [layer isGeometryFlipped] ? 1 : 0, 0);
        check_int("after_no_contentsAreFlipped", [layer contentsAreFlipped] ? 1 : 0, 0);
        check_int("after_no_kvc", [[layer valueForKey:@"geometryFlipped"] boolValue] ? 1 : 0, 0);

        // 4. Non-1 truthy BOOL normalization
        ((void (*)(id, SEL, BOOL))objc_msgSend)(layer, setSel, (BOOL)2);
        check_int("truthy_2_normalized_to_1", (long)[layer isGeometryFlipped], 1);

        // 5. KVC setValue:forKey:
        [layer setValue:@NO forKey:@"geometryFlipped"];
        check_int("kvc_set_no", [layer isGeometryFlipped] ? 1 : 0, 0);
        [layer setValue:@YES forKey:@"geometryFlipped"];
        check_int("kvc_set_yes", [layer isGeometryFlipped] ? 1 : 0, 1);

        // 6. Per-layer independence and sublayer contentsAreFlipped XOR inheritance
        CALayer *parent = [CALayer layer];
        CALayer *child = [CALayer layer];
        CALayer *grandchild = [CALayer layer];
        [parent addSublayer:child];
        [child addSublayer:grandchild];

        check_int("tree_default_child_contents", [child contentsAreFlipped] ? 1 : 0, 0);
        check_int("tree_default_grandchild_contents", [grandchild contentsAreFlipped] ? 1 : 0, 0);

        [parent setGeometryFlipped:YES];
        check_int("tree_parent_yes_parent_gf", [parent isGeometryFlipped] ? 1 : 0, 1);
        check_int("tree_parent_yes_child_gf", [child isGeometryFlipped] ? 1 : 0, 0);
        check_int("tree_parent_yes_parent_contents", [parent contentsAreFlipped] ? 1 : 0, 1);
        check_int("tree_parent_yes_child_contents", [child contentsAreFlipped] ? 1 : 0, 1);
        check_int("tree_parent_yes_grandchild_contents", [grandchild contentsAreFlipped] ? 1 : 0,
                  1);

        [child setGeometryFlipped:YES];
        check_int("tree_both_yes_parent_contents", [parent contentsAreFlipped] ? 1 : 0, 1);
        check_int("tree_both_yes_child_contents", [child contentsAreFlipped] ? 1 : 0, 0);
        check_int("tree_both_yes_grandchild_contents", [grandchild contentsAreFlipped] ? 1 : 0, 0);

        [grandchild setGeometryFlipped:YES];
        check_int("tree_all3_yes_grandchild_contents", [grandchild contentsAreFlipped] ? 1 : 0, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("QUARTZCORE-LAYER-GEOMETRY-FLIPPED-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
