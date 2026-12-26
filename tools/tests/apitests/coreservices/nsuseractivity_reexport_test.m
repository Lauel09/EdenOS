/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * nsuseractivity_reexport_test.m
 * Found by ticket APP-VSCODIUM-2.
 * Differential parity probe for CORESERVICES-NSUSERACTIVITY-REEXPORT:
 *   Verifies that CoreServices.framework and its re-exported subframework
 *   LaunchServices.framework export _OBJC_CLASS_$_NSUserActivity and
 *   _OBJC_METACLASS_$_NSUserActivity resolving to Foundation's NSUserActivity,
 *   and that a Mach-O binary with a two-level namespace bind to
 *   _OBJC_CLASS_$_NSUserActivity (from CoreServices) loads and executes cleanly.
 */

#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: ok=%d\n", name, cond ? 1 : 0);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        const char *cs_path =
            "/System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices";
        const char *ls_path =
            "/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/"
            "LaunchServices.framework/Versions/A/LaunchServices";
        const char *fnd_path =
            "/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation";

        void *cs = dlopen(cs_path, RTLD_LAZY);
        void *ls = dlopen(ls_path, RTLD_LAZY);
        void *fnd = dlopen(fnd_path, RTLD_LAZY);

        check_bool("dlopen_coreservices", cs != NULL);
        check_bool("dlopen_launchservices", ls != NULL);
        check_bool("dlopen_foundation", fnd != NULL);

        void *cls_cs = cs ? dlsym(cs, "OBJC_CLASS_$_NSUserActivity") : NULL;
        void *meta_cs = cs ? dlsym(cs, "OBJC_METACLASS_$_NSUserActivity") : NULL;
        void *cls_ls = ls ? dlsym(ls, "OBJC_CLASS_$_NSUserActivity") : NULL;
        void *meta_ls = ls ? dlsym(ls, "OBJC_METACLASS_$_NSUserActivity") : NULL;
        void *cls_fnd = fnd ? dlsym(fnd, "OBJC_CLASS_$_NSUserActivity") : NULL;
        void *meta_fnd = fnd ? dlsym(fnd, "OBJC_METACLASS_$_NSUserActivity") : NULL;

        check_bool("dlsym_cs_class", cls_cs != NULL);
        check_bool("dlsym_cs_metaclass", meta_cs != NULL);
        check_bool("dlsym_ls_class", cls_ls != NULL);
        check_bool("dlsym_ls_metaclass", meta_ls != NULL);
        check_bool("dlsym_fnd_class", cls_fnd != NULL);
        check_bool("dlsym_fnd_metaclass", meta_fnd != NULL);

        Class rt_cls = objc_getClass("NSUserActivity");
        Class rt_meta = rt_cls ? object_getClass((id)rt_cls) : Nil;

        check_bool("identity_cs_equals_ls", cls_cs != NULL && cls_cs == cls_ls);
        check_bool("identity_cs_equals_fnd", cls_cs != NULL && cls_cs == cls_fnd);
        check_bool("identity_cs_equals_runtime", cls_cs != NULL && cls_cs == (void *)rt_cls);
        check_bool("identity_meta_cs_equals_ls", meta_cs != NULL && meta_cs == meta_ls);
        check_bool("identity_meta_cs_equals_fnd", meta_cs != NULL && meta_cs == meta_fnd);
        check_bool("identity_meta_cs_equals_runtime",
                   meta_cs != NULL && meta_cs == (void *)rt_meta);

        /* Exercise real NSUserActivity instance created through the CoreServices-resolved Class. */
        int inst_ok = 0;
        int kind_ok = 0;
        int type_ok = 0;
        int title_ok = 0;
        int userinfo_ok = 0;
        int url_ok = 0;
        int lifecycle_ok = 0;

        if (cls_cs != NULL) {
            Class ua_cls = (Class)cls_cs;
            NSUserActivity *act =
                [[ua_cls alloc] initWithActivityType:@"org.edenos.useractivity.probe"];
            if (act != nil) {
                inst_ok = 1;
                kind_ok = [act isKindOfClass:[NSUserActivity class]] ? 1 : 0;
                type_ok =
                    [[act activityType] isEqualToString:@"org.edenos.useractivity.probe"] ? 1 : 0;

                [act setTitle:@"Workspace Session"];
                title_ok = [[act title] isEqualToString:@"Workspace Session"] ? 1 : 0;

                [act setUserInfo:@{@"k1" : @"v1"}];
                [act addUserInfoEntriesFromDictionary:@{@"k2" : @"v2"}];
                NSDictionary *ui = [act userInfo];
                userinfo_ok = (ui != nil && [[ui objectForKey:@"k1"] isEqualToString:@"v1"] &&
                               [[ui objectForKey:@"k2"] isEqualToString:@"v2"])
                                  ? 1
                                  : 0;

                NSURL *u = [NSURL URLWithString:@"https://example.org/project"];
                [act setWebpageURL:u];
                url_ok = ([[[act webpageURL] absoluteString]
                             isEqualToString:@"https://example.org/project"])
                             ? 1
                             : 0;

                [act setNeedsSave:YES];
                [act becomeCurrent];
                [act resignCurrent];
                [act invalidate];
                lifecycle_ok = 1;
                [act release];
            }
        }

        check_bool("cs_class_alloc_init", inst_ok);
        check_bool("cs_class_is_kind_of_nsuseractivity", kind_ok);
        check_bool("cs_class_activity_type", type_ok);
        check_bool("cs_class_title_roundtrip", title_ok);
        check_bool("cs_class_userinfo_roundtrip", userinfo_ok);
        check_bool("cs_class_webpage_url_roundtrip", url_ok);
        check_bool("cs_class_lifecycle_no_exception", lifecycle_ok);

        /* Two-level namespace Mach-O consumer dylib (bound strictly to CoreServices). */
        if (argc > 1 && argv[1] != NULL && argv[1][0] != '\0') {
            void *bind_mod = dlopen(argv[1], RTLD_NOW);
            if (bind_mod == NULL) {
                fprintf(stderr, "bind_probe dlopen error: %s\n", dlerror());
            }
            check_bool("two_level_bind_dlopen", bind_mod != NULL);
            typedef void *(*bind_fn_t)(void);
            bind_fn_t fn = bind_mod ? (bind_fn_t)dlsym(bind_mod, "cs_ua_bind_probe_class") : NULL;
            void *bound_cls = fn ? fn() : NULL;
            check_bool("two_level_bind_class_matches",
                       bound_cls != NULL && bound_cls == (void *)rt_cls);
            if (bind_mod != NULL) {
                dlclose(bind_mod);
            }
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("CORESERVICES-NSUSERACTIVITY-REEXPORT-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
