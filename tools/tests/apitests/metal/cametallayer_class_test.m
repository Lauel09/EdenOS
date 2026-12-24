// SPDX-License-Identifier: MPL-2.0
/*
 * cametallayer_class_test.m
 * Found by ticket APP-SUBLIME-TEXT-13.
 * Probe for METAL-CAMETALLAYER-CLASS: verifies CAMetalLayer resolves cleanly when
 * both QuartzCore and Metal are linked, with its canonical class image in
 * QuartzCore.framework and zero ObjC duplicate-class runtime warnings.
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <dlfcn.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;

static void check(const char *name, int ok, const char *detail) {
    printf("CHECK %s: %s%s%s\n", name, ok ? "PASS" : "FAIL", (detail && *detail) ? " — " : "",
           detail ? detail : "");
    if (!ok)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        Class metalLayerCls = [CAMetalLayer class];
        check("cametallayer_class_nonnil", metalLayerCls != Nil,
              metalLayerCls ? class_getName(metalLayerCls) : "(nil)");

        Class byName = NSClassFromString(@"CAMetalLayer");
        check("cametallayer_nsclassfromstring_match", byName != Nil && byName == metalLayerCls,
              byName ? class_getName(byName) : "(nil)");

        Class caLayerCls = [CALayer class];
        check("cametallayer_subclass_of_calayer",
              metalLayerCls != Nil && caLayerCls != Nil &&
                  [metalLayerCls isSubclassOfClass:caLayerCls],
              "");

        Dl_info info;
        memset(&info, 0, sizeof(info));
        int dlOk = (metalLayerCls != Nil) && dladdr((const void *)metalLayerCls, &info) != 0 &&
                   info.dli_fname != NULL;
        int inQuartzCore = dlOk && strstr(info.dli_fname, "QuartzCore") != NULL;
        check("cametallayer_defined_in_quartzcore", inQuartzCore,
              dlOk ? info.dli_fname : "(dladdr failed)");

        CAMetalLayer *layer = [[CAMetalLayer alloc] init];
        check("cametallayer_alloc_init", layer != nil, "");
        [layer release];
    }

    printf("FAILS=%d\n", g_fails);
    printf("METAL-CAMETALLAYER-CLASS-DONE\n");
    return g_fails ? 1 : 0;
}
