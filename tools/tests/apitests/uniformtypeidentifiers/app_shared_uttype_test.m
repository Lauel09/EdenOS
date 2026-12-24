/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * APP-SHARED-UTTYPE-1: Differential parity oracle for
 * UniformTypeIdentifiers.framework (UTType, dynamic UTIs, exported/imported
 * types, conformance, description/localizedDescription, NSSecureCoding,
 * NSString/NSURL UTAdditions, and tag lookup edge cases).
 *
 * Strictly macOS-clean: compiles with stock MacOSX.sdk and outputs
 * `CHECK <key>: <val>` lines plus `CHECKS=<n>`, `FAILS=<n>`, and
 * `HB-APP-SHARED-UTTYPE-OBJC-PROBE-DONE`.
 */

#import <Foundation/Foundation.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, int got, int expect) {
    g_checks++;
    printf("CHECK %s: %d\n", key, got);
    if (got != expect) {
        fprintf(stderr, "FAIL %s: got=%d expect=%d\n", key, got, expect);
        g_fails++;
    }
}

static void check_str(const char *key, NSString *got, const char *expect) {
    const char *s = got ? got.UTF8String : "(nil)";
    g_checks++;
    printf("CHECK %s: %s\n", key, s);
    if (!got || strcmp(s, expect) != 0) {
        fprintf(stderr, "FAIL %s: got=[%s] expect=[%s]\n", key, s, expect);
        g_fails++;
    }
}

static BOOL set_has_id(NSSet<UTType *> *set, NSString *ident) {
    for (UTType *t in set) {
        if ([t.identifier caseInsensitiveCompare:ident] == NSOrderedSame) {
            return YES;
        }
    }
    return NO;
}

int main(void) {
    @autoreleasepool {
        /* 1. Dynamic UTIs & +[UTType typeWithIdentifier:] round-trip */
        UTType *dyn1 = [UTType typeWithFilenameExtension:@"edenxyz999"];
        check_int("dyn1_nonnull", dyn1 != nil, 1);
        check_int("dyn1_is_dyn", dyn1.isDynamic ? 1 : 0, 1);
        check_int("dyn1_is_decl", dyn1.isDeclared ? 1 : 0, 0);
        check_int("dyn1_is_pub", dyn1.isPublicType ? 1 : 0, 0);
        check_str("dyn1_pref_ext", dyn1.preferredFilenameExtension, "edenxyz999");
        check_int("dyn1_conf_data", [dyn1 conformsToType:UTTypeData] ? 1 : 0, 1);
        check_int("dyn1_conf_self", [dyn1 conformsToType:dyn1] ? 1 : 0, 1);

        UTType *dyn1_rt = dyn1 ? [UTType typeWithIdentifier:dyn1.identifier] : nil;
        check_int("dyn1_rt_nonnull", dyn1_rt != nil, 1);
        check_int("dyn1_rt_eq", (dyn1 && dyn1_rt && [dyn1 isEqual:dyn1_rt]) ? 1 : 0, 1);
        check_int("dyn1_rt_is_dyn", dyn1_rt.isDynamic ? 1 : 0, 1);
        check_int("dyn1_rt_is_decl", dyn1_rt.isDeclared ? 1 : 0, 0);
        check_str("dyn1_rt_pref_ext", dyn1_rt.preferredFilenameExtension, "edenxyz999");
        check_int("dyn1_rt_conf_data", [dyn1_rt conformsToType:UTTypeData] ? 1 : 0, 1);
        check_int("dyn1_rt_conf_item", [dyn1_rt conformsToType:UTTypeItem] ? 1 : 0, 1);

        UTType *dyn2 = [UTType typeWithTag:@"edenxyz999"
                                  tagClass:UTTagClassFilenameExtension
                          conformingToType:nil];
        UTType *dyn2_rt = dyn2 ? [UTType typeWithIdentifier:dyn2.identifier] : nil;
        check_int("dyn2_rt_nonnull", dyn2_rt != nil, 1);
        check_int("dyn2_rt_is_dyn", dyn2_rt.isDynamic ? 1 : 0, 1);
        check_int("dyn2_rt_is_decl", dyn2_rt.isDeclared ? 1 : 0, 0);
        check_str("dyn2_rt_pref_ext", dyn2_rt.preferredFilenameExtension, "edenxyz999");
        check_int("dyn2_rt_conf_data", [dyn2_rt conformsToType:UTTypeData] ? 1 : 0, 0);
        check_int("dyn2_rt_conf_self", (dyn2_rt && [dyn2_rt conformsToType:dyn2_rt]) ? 1 : 0, 1);
        check_int("dyn2_rt_sups_empty", (dyn2_rt && dyn2_rt.supertypes.count == 0) ? 1 : 0, 1);

        UTType *dyn3 = [UTType typeWithMIMEType:@"application/x-edenxyz999"];
        UTType *dyn3_rt = dyn3 ? [UTType typeWithIdentifier:dyn3.identifier] : nil;
        check_int("dyn3_rt_nonnull", dyn3_rt != nil, 1);
        check_int("dyn3_rt_is_dyn", dyn3_rt.isDynamic ? 1 : 0, 1);
        check_str("dyn3_rt_pref_mime", dyn3_rt.preferredMIMEType, "application/x-edenxyz999");
        check_int("dyn3_rt_conf_data", [dyn3_rt conformsToType:UTTypeData] ? 1 : 0, 1);

        check_int("dyn_bare_nil", [UTType typeWithIdentifier:@"dyn."] == nil, 1);

        /* 2. Exported & imported types */
        UTType *exp1 = [UTType exportedTypeWithIdentifier:@"com.example.eden-exp-1"];
        check_str("exp1_id", exp1.identifier, "com.example.eden-exp-1");
        check_int("exp1_is_decl", exp1.isDeclared ? 1 : 0, 1);
        check_int("exp1_is_dyn", exp1.isDynamic ? 1 : 0, 0);
        check_int("exp1_is_pub", exp1.isPublicType ? 1 : 0, 0);

        UTType *exp2 = [UTType exportedTypeWithIdentifier:@"com.example.eden-exp-2"
                                         conformingToType:UTTypePlainText];
        check_str("exp2_id", exp2.identifier, "com.example.eden-exp-2");
        check_int("exp2_is_decl", exp2.isDeclared ? 1 : 0, 1);
        check_int("exp2_is_dyn", exp2.isDynamic ? 1 : 0, 0);
        check_int("exp2_conf_plain", [exp2 conformsToType:UTTypePlainText] ? 1 : 0, 1);
        check_int("exp2_conf_text", [exp2 conformsToType:UTTypeText] ? 1 : 0, 1);
        check_int("exp2_conf_data", [exp2 conformsToType:UTTypeData] ? 1 : 0, 1);
        check_int("exp2_conf_img", [exp2 conformsToType:UTTypeImage] ? 1 : 0, 0);
        check_int("exp2_sups_has_plain", set_has_id(exp2.supertypes, @"public.plain-text") ? 1 : 0,
                  1);
        check_int("exp2_sups_has_text", set_has_id(exp2.supertypes, @"public.text") ? 1 : 0, 1);
        check_int("exp2_is_sub_plain", [exp2 isSubtypeOfType:UTTypePlainText] ? 1 : 0, 1);
        check_int("plain_is_sup_exp2", [UTTypePlainText isSupertypeOfType:exp2] ? 1 : 0, 1);

        UTType *imp2 = [UTType importedTypeWithIdentifier:@"com.example.eden-imp-2"
                                         conformingToType:UTTypeJSON];
        check_str("imp2_id", imp2.identifier, "com.example.eden-imp-2");
        check_int("imp2_is_decl", imp2.isDeclared ? 1 : 0, 1);
        check_int("imp2_is_dyn", imp2.isDynamic ? 1 : 0, 0);
        check_int("imp2_conf_json", [imp2 conformsToType:UTTypeJSON] ? 1 : 0, 1);
        check_int("imp2_conf_text", [imp2 conformsToType:UTTypeText] ? 1 : 0, 1);
        check_int("imp2_conf_img", [imp2 conformsToType:UTTypeImage] ? 1 : 0, 0);

        UTType *expKnown = [UTType exportedTypeWithIdentifier:@"public.plain-text"];
        check_str("exp_known_id", expKnown.identifier, "public.plain-text");
        check_int("exp_known_is_pub", expKnown.isPublicType ? 1 : 0, 1);
        check_int("twi_after_exp2_nil",
                  [UTType typeWithIdentifier:@"com.example.eden-exp-2"] == nil, 1);

        /* 3. Conformance & supertypes edge cases */
        check_int("plain_conf_self", [UTTypePlainText conformsToType:UTTypePlainText] ? 1 : 0, 1);
        check_int("plain_is_sub_self", [UTTypePlainText isSubtypeOfType:UTTypePlainText] ? 1 : 0,
                  0);
        check_int("plain_is_sup_self", [UTTypePlainText isSupertypeOfType:UTTypePlainText] ? 1 : 0,
                  0);
        check_int("plain_conf_text", [UTTypePlainText conformsToType:UTTypeText] ? 1 : 0, 1);
        check_int("plain_conf_data", [UTTypePlainText conformsToType:UTTypeData] ? 1 : 0, 1);
        check_int("plain_conf_item", [UTTypePlainText conformsToType:UTTypeItem] ? 1 : 0, 1);
        check_int("plain_conf_img", [UTTypePlainText conformsToType:UTTypeImage] ? 1 : 0, 0);
        check_int("plain_is_sub_text", [UTTypePlainText isSubtypeOfType:UTTypeText] ? 1 : 0, 1);
        check_int("text_is_sup_plain", [UTTypeText isSupertypeOfType:UTTypePlainText] ? 1 : 0, 1);
        check_int("png_sups_has_image", set_has_id(UTTypePNG.supertypes, @"public.image") ? 1 : 0,
                  1);
        check_int("png_sups_has_data", set_has_id(UTTypePNG.supertypes, @"public.data") ? 1 : 0, 1);
        check_int("png_sups_no_self", set_has_id(UTTypePNG.supertypes, @"public.png") ? 0 : 1, 1);

        /* 4. description, localizedDescription, NSSecureCoding */
        check_str("desc_plain", UTTypePlainText.description, "public.plain-text");
        check_int("desc_dyn_eq_id",
                  (dyn1 && [dyn1.description isEqualToString:dyn1.identifier]) ? 1 : 0, 1);
        check_int("loc_desc_plain_nonempty",
                  (UTTypePlainText.localizedDescription.length > 0) ? 1 : 0, 1);
        check_int("loc_desc_png_nonempty", (UTTypePNG.localizedDescription.length > 0) ? 1 : 0, 1);
        check_int("loc_desc_dyn_nil", (dyn1.localizedDescription == nil) ? 1 : 0, 1);

        check_int("sec_coding_supported", [UTType supportsSecureCoding] ? 1 : 0, 1);
        NSError *err = nil;
        NSData *dPlain = [NSKeyedArchiver archivedDataWithRootObject:UTTypePlainText
                                               requiringSecureCoding:YES
                                                               error:&err];
        UTType *uPlain = dPlain ? [NSKeyedUnarchiver unarchivedObjectOfClass:[UTType class]
                                                                    fromData:dPlain
                                                                       error:&err]
                                : nil;
        check_int("coded_plain_ok", uPlain != nil, 1);
        check_int("coded_plain_eq", (uPlain && [uPlain isEqual:UTTypePlainText]) ? 1 : 0, 1);
        check_int("coded_plain_decl", uPlain.isDeclared ? 1 : 0, 1);
        check_int("coded_plain_dyn", uPlain.isDynamic ? 1 : 0, 0);

        err = nil;
        NSData *dDyn = dyn1 ? [NSKeyedArchiver archivedDataWithRootObject:dyn1
                                                    requiringSecureCoding:YES
                                                                    error:&err]
                            : nil;
        UTType *uDyn = dDyn ? [NSKeyedUnarchiver unarchivedObjectOfClass:[UTType class]
                                                                fromData:dDyn
                                                                   error:&err]
                            : nil;
        check_int("coded_dyn_ok", uDyn != nil, 1);
        check_int("coded_dyn_eq", (uDyn && dyn1 && [uDyn isEqual:dyn1]) ? 1 : 0, 1);
        check_int("coded_dyn_is_dyn", uDyn.isDynamic ? 1 : 0, 1);
        check_int("coded_dyn_is_decl", uDyn.isDeclared ? 1 : 0, 0);
        check_int("coded_dyn_conf_data", [uDyn conformsToType:UTTypeData] ? 1 : 0, 1);
        check_str("coded_dyn_pref_ext", uDyn.preferredFilenameExtension, "edenxyz999");

        /* 5. NSString (UTAdditions) & NSURL (UTAdditions) */
        check_str("str_appComp_plain",
                  [@"/tmp" stringByAppendingPathComponent:@"readme"
                                         conformingToType:UTTypePlainText],
                  "/tmp/readme.txt");
        check_str("str_appComp_jpg_img",
                  [@"/tmp" stringByAppendingPathComponent:@"puppy.jpg"
                                         conformingToType:UTTypeImage],
                  "/tmp/puppy.jpg");
        check_str("str_appComp_JPG_img",
                  [@"/tmp" stringByAppendingPathComponent:@"puppy.JPG"
                                         conformingToType:UTTypeImage],
                  "/tmp/puppy.JPG");
        check_str("str_appComp_jpg_txt",
                  [@"/tmp" stringByAppendingPathComponent:@"puppy.jpg"
                                         conformingToType:UTTypePlainText],
                  "/tmp/puppy.jpg.txt");
        check_str("str_appComp_data",
                  [@"/tmp" stringByAppendingPathComponent:@"blob" conformingToType:UTTypeData],
                  "/tmp/blob");
        check_str("str_appComp_dir",
                  [@"/tmp" stringByAppendingPathComponent:@"sub" conformingToType:UTTypeDirectory],
                  "/tmp/sub");
        check_str("str_appComp_app",
                  [@"/tmp" stringByAppendingPathComponent:@"MyApp"
                                         conformingToType:UTTypeApplicationBundle],
                  "/tmp/MyApp.app");
        check_str("str_appComp_app_has",
                  [@"/tmp" stringByAppendingPathComponent:@"MyApp.app"
                                         conformingToType:UTTypeApplicationBundle],
                  "/tmp/MyApp.app");
        check_str("str_appComp_empty",
                  [@"/tmp" stringByAppendingPathComponent:@"" conformingToType:UTTypePlainText],
                  "/tmp");
        check_str("str_appExt_plain",
                  [@"readme" stringByAppendingPathExtensionForType:UTTypePlainText], "readme.txt");
        check_str("str_appExt_jpg_img",
                  [@"puppy.jpg" stringByAppendingPathExtensionForType:UTTypeImage], "puppy.jpg");
        check_str("str_appExt_jpg_txt",
                  [@"puppy.jpg" stringByAppendingPathExtensionForType:UTTypePlainText],
                  "puppy.jpg.txt");
        check_str("str_appExt_data", [@"blob" stringByAppendingPathExtensionForType:UTTypeData],
                  "blob");
        check_str("str_appExt_dir", [@"sub" stringByAppendingPathExtensionForType:UTTypeDirectory],
                  "sub");

        NSURL *base = [NSURL fileURLWithPath:@"/tmp" isDirectory:YES];
        NSURL *u1 = [base URLByAppendingPathComponent:@"readme" conformingToType:UTTypePlainText];
        NSURL *u2 = [base URLByAppendingPathComponent:@"puppy.jpg" conformingToType:UTTypeImage];
        NSURL *u3 = [base URLByAppendingPathComponent:@"puppy.jpg"
                                     conformingToType:UTTypePlainText];
        NSURL *u4 = [base URLByAppendingPathComponent:@"blob" conformingToType:UTTypeData];
        NSURL *u5 = [base URLByAppendingPathComponent:@"sub" conformingToType:UTTypeDirectory];
        NSURL *u6 = [base URLByAppendingPathComponent:@"MyApp"
                                     conformingToType:UTTypeApplicationBundle];
        NSURL *u7 = [base URLByAppendingPathComponent:@"Notes" conformingToType:UTTypeRTFD];
        check_str("url_appComp_plain", u1.absoluteString, "file:///tmp/readme.txt");
        check_int("url_appComp_plain_dir", u1.hasDirectoryPath ? 1 : 0, 0);
        check_str("url_appComp_jpg_img", u2.absoluteString, "file:///tmp/puppy.jpg");
        check_int("url_appComp_jpg_img_dir", u2.hasDirectoryPath ? 1 : 0, 0);
        check_str("url_appComp_jpg_txt", u3.absoluteString, "file:///tmp/puppy.jpg.txt");
        check_str("url_appComp_data", u4.absoluteString, "file:///tmp/blob");
        check_int("url_appComp_data_dir", u4.hasDirectoryPath ? 1 : 0, 0);
        check_str("url_appComp_dir", u5.absoluteString, "file:///tmp/sub/");
        check_int("url_appComp_dir_isDir", u5.hasDirectoryPath ? 1 : 0, 1);
        check_int("url_appComp_app_isDir", u6.hasDirectoryPath ? 1 : 0, 1);
        check_int("url_appComp_rtfd_isDir", u7.hasDirectoryPath ? 1 : 0, 1);

        NSURL *f1 = [NSURL fileURLWithPath:@"/tmp/readme" isDirectory:NO];
        NSURL *f2 = [NSURL fileURLWithPath:@"/tmp/puppy.jpg" isDirectory:NO];
        NSURL *f4 = [NSURL fileURLWithPath:@"/tmp/sub" isDirectory:NO];
        NSURL *uDir = [NSURL fileURLWithPath:@"/tmp/dir" isDirectory:YES];
        NSURL *fe1 = [f1 URLByAppendingPathExtensionForType:UTTypePlainText];
        NSURL *fe2 = [f2 URLByAppendingPathExtensionForType:UTTypeImage];
        NSURL *fe3 = [f2 URLByAppendingPathExtensionForType:UTTypePlainText];
        NSURL *fe4 = [f4 URLByAppendingPathExtensionForType:UTTypeDirectory];
        NSURL *fe5 = [uDir URLByAppendingPathExtensionForType:UTTypePlainText];
        check_str("url_appExt_plain", fe1.absoluteString, "file:///tmp/readme.txt");
        check_int("url_appExt_plain_dir", fe1.hasDirectoryPath ? 1 : 0, 0);
        check_str("url_appExt_jpg_img", fe2.absoluteString, "file:///tmp/puppy.jpg");
        check_str("url_appExt_jpg_txt", fe3.absoluteString, "file:///tmp/puppy.jpg.txt");
        check_str("url_appExt_dir", fe4.absoluteString, "file:///tmp/sub/");
        check_int("url_appExt_dir_isDir", fe4.hasDirectoryPath ? 1 : 0, 1);
        check_str("url_dir_appExt_plain", fe5.absoluteString, "file:///tmp/dir.txt");
        check_int("url_dir_appExt_plain_dir", fe5.hasDirectoryPath ? 1 : 0, 0);

        /* 6. Lookup edge cases */
        check_str("ext_txt", [UTType typeWithFilenameExtension:@"txt"].identifier,
                  "public.plain-text");
        check_str("ext_PNG", [UTType typeWithFilenameExtension:@"PNG"].identifier, "public.png");
        check_int("ext_dot_txt_nil", [UTType typeWithFilenameExtension:@".txt"] == nil, 1);
        check_int("ext_dotdot_txt_nil", [UTType typeWithFilenameExtension:@"..txt"] == nil, 1);
        check_int("ext_dot_nil", [UTType typeWithFilenameExtension:@"."] == nil, 1);
        check_int("ext_empty_nil", [UTType typeWithFilenameExtension:@""] == nil, 1);
        check_int("ext_slash_nil", [UTType typeWithFilenameExtension:@"a/b"] == nil, 1);
        check_int("ext_targz_nil", [UTType typeWithFilenameExtension:@"tar.gz"] == nil, 1);
        check_int("ext_space_nil", [UTType typeWithFilenameExtension:@"a b"] == nil, 1);
        check_int("types_dot_txt_count",
                  (int)[UTType typesWithTag:@".txt"
                                   tagClass:UTTagClassFilenameExtension
                           conformingToType:nil]
                      .count,
                  0);
        check_int("types_empty_count",
                  (int)[UTType typesWithTag:@""
                                   tagClass:UTTagClassFilenameExtension
                           conformingToType:nil]
                      .count,
                  0);
        check_str("mime_png", [UTType typeWithMIMEType:@"image/png"].identifier, "public.png");
        check_str("mime_UPPER", [UTType typeWithMIMEType:@"IMAGE/PNG"].identifier, "public.png");
        check_int("mime_empty_nil", [UTType typeWithMIMEType:@""] == nil, 1);
        check_str("id_UPPER", [UTType typeWithIdentifier:@"PUBLIC.PLAIN-TEXT"].identifier,
                  "public.plain-text");
        check_int("id_empty_nil", [UTType typeWithIdentifier:@""] == nil, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-SHARED-UTTYPE-OBJC-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
