/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_uttypes_test.c -- APP-SHARED-UTTYPES-1
 * Strictly macOS-clean CoreServices/LaunchServices UTType parity probe.
 * Emits deterministic CHECK <key>: <val> lines for host-vs-EdenOS diff oracle.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static bool cfstr_to_cstr(CFStringRef s, char *buf, size_t buf_sz) {
    if (s == NULL || buf == NULL || buf_sz == 0) {
        return false;
    }
    return CFStringGetCString(s, buf, (CFIndex)buf_sz, kCFStringEncodingUTF8) != false;
}

static void check_int(const char *key, int got, int expected) {
    g_checks++;
    printf("CHECK %s: %d\n", key, got);
    if (got != expected) {
        fprintf(stderr, "FAIL %s: got=%d expected=%d\n", key, got, expected);
        g_fails++;
    }
}

static void check_str_eq(const char *key, CFStringRef got, const char *expected) {
    char buf[256];
    g_checks++;
    if (got != NULL && cfstr_to_cstr(got, buf, sizeof(buf))) {
        printf("CHECK %s: %s\n", key, buf);
        if (strcasecmp(buf, expected) != 0) {
            fprintf(stderr, "FAIL %s: got='%s' expected='%s'\n", key, buf, expected);
            g_fails++;
        }
    } else {
        printf("CHECK %s: NULL\n", key);
        fprintf(stderr, "FAIL %s: got=NULL expected='%s'\n", key, expected);
        g_fails++;
    }
}

static void check_str_eq_exact(const char *key, CFStringRef got, const char *expected) {
    char buf[256];
    g_checks++;
    if (got != NULL && cfstr_to_cstr(got, buf, sizeof(buf))) {
        printf("CHECK %s: %s\n", key, buf);
        if (strcmp(buf, expected) != 0) {
            fprintf(stderr, "FAIL %s: got='%s' expected='%s'\n", key, buf, expected);
            g_fails++;
        }
    } else {
        printf("CHECK %s: NULL\n", key);
        fprintf(stderr, "FAIL %s: got=NULL expected='%s'\n", key, expected);
        g_fails++;
    }
}

static void check_nonempty_str(const char *key, CFStringRef got) {
    char buf[256];
    int ok = (got != NULL && cfstr_to_cstr(got, buf, sizeof(buf)) && buf[0] != '\0') ? 1 : 0;
    check_int(key, ok, 1);
}

static bool cfarray_contains_exact(CFArrayRef arr, const char *expected) {
    if (arr == NULL || expected == NULL) {
        return false;
    }
    CFIndex count = CFArrayGetCount(arr);
    for (CFIndex i = 0; i < count; i++) {
        CFStringRef item = (CFStringRef)CFArrayGetValueAtIndex(arr, i);
        char buf[256];
        if (cfstr_to_cstr(item, buf, sizeof(buf)) && strcmp(buf, expected) == 0) {
            return true;
        }
    }
    return false;
}

int main(void) {
    /* 1. Standard filename extension -> UTI */
    CFStringRef u_html =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("html"), NULL);
    CFStringRef u_png =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("png"), NULL);
    CFStringRef u_txt =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("txt"), NULL);
    CFStringRef u_json =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("json"), NULL);
    CFStringRef u_pdf =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("pdf"), NULL);

    check_str_eq("ext_html", u_html, "public.html");
    check_str_eq("ext_png", u_png, "public.png");
    check_str_eq("ext_txt", u_txt, "public.plain-text");
    check_str_eq("ext_json", u_json, "public.json");
    check_str_eq("ext_pdf", u_pdf, "com.adobe.pdf");
    check_int("decl_html", UTTypeIsDeclared(CFSTR("public.html")) ? 1 : 0, 1);
    check_int("decl_pdf", UTTypeIsDeclared(CFSTR("com.adobe.pdf")) ? 1 : 0, 1);

    /* 2. Standard MIME type -> UTI */
    CFStringRef m_html =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, CFSTR("text/html"), NULL);
    CFStringRef m_png =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, CFSTR("image/png"), NULL);
    CFStringRef m_json =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, CFSTR("application/json"), NULL);
    CFStringRef m_pdf =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, CFSTR("application/pdf"), NULL);

    check_str_eq("mime_html", m_html, "public.html");
    check_str_eq("mime_png", m_png, "public.png");
    check_str_eq("mime_json", m_json, "public.json");
    check_str_eq("mime_pdf", m_pdf, "com.adobe.pdf");

    /* 3. Reverse lookup: UTTypeCopyPreferredTagWithClass */
    CFStringRef rev_html_ext =
        UTTypeCopyPreferredTagWithClass(CFSTR("public.html"), kUTTagClassFilenameExtension);
    CFStringRef rev_html_mime =
        UTTypeCopyPreferredTagWithClass(CFSTR("public.html"), kUTTagClassMIMEType);
    CFStringRef rev_png_ext =
        UTTypeCopyPreferredTagWithClass(CFSTR("public.png"), kUTTagClassFilenameExtension);
    CFStringRef rev_png_mime =
        UTTypeCopyPreferredTagWithClass(CFSTR("public.png"), kUTTagClassMIMEType);
    CFStringRef rev_pdf_ext =
        UTTypeCopyPreferredTagWithClass(CFSTR("com.adobe.pdf"), kUTTagClassFilenameExtension);

    check_str_eq("rev_html_ext", rev_html_ext, "html");
    check_str_eq("rev_html_mime", rev_html_mime, "text/html");
    check_str_eq("rev_png_ext", rev_png_ext, "png");
    check_str_eq("rev_png_mime", rev_png_mime, "image/png");
    check_str_eq("rev_pdf_ext", rev_pdf_ext, "pdf");

    /* 4. UTTypeConformsTo: self, direct, transitive, negative */
    check_int("conforms_self_html",
              UTTypeConformsTo(CFSTR("public.html"), CFSTR("public.html")) ? 1 : 0, 1);
    check_int("conforms_direct_png_image",
              UTTypeConformsTo(CFSTR("public.png"), CFSTR("public.image")) ? 1 : 0, 1);
    check_int("conforms_trans_png_data",
              UTTypeConformsTo(CFSTR("public.png"), CFSTR("public.data")) ? 1 : 0, 1);
    check_int("conforms_trans_png_item",
              UTTypeConformsTo(CFSTR("public.png"), CFSTR("public.item")) ? 1 : 0, 1);
    check_int("conforms_trans_folder_item",
              UTTypeConformsTo(CFSTR("public.folder"), CFSTR("public.item")) ? 1 : 0, 1);
    check_int("conforms_trans_csource_plaintext",
              UTTypeConformsTo(CFSTR("public.c-source"), CFSTR("public.plain-text")) ? 1 : 0, 1);
    check_int("conforms_pdf_data",
              UTTypeConformsTo(CFSTR("com.adobe.pdf"), CFSTR("public.data")) ? 1 : 0, 1);
    check_int("conforms_neg_png_text",
              UTTypeConformsTo(CFSTR("public.png"), CFSTR("public.text")) ? 1 : 0, 0);

    /* 5. UTTypeEqual: case-insensitivity and negative */
    check_int("equal_case_html", UTTypeEqual(CFSTR("public.html"), CFSTR("PUBLIC.HTML")) ? 1 : 0,
              1);
    check_int("equal_neg_html_png", UTTypeEqual(CFSTR("public.html"), CFSTR("public.png")) ? 1 : 0,
              0);

    /* 6. Dynamic UTI synthesis & round-trip for unknown extension */
    CFStringRef dyn_ext = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension,
                                                                CFSTR("edencustomext"), NULL);
    int dyn_nonnull = (dyn_ext != NULL) ? 1 : 0;
    int dyn_prefix = (dyn_ext != NULL && CFStringHasPrefix(dyn_ext, CFSTR("dyn."))) ? 1 : 0;
    int dyn_is_dyn = (dyn_ext != NULL && UTTypeIsDynamic(dyn_ext)) ? 1 : 0;
    int dyn_is_decl = (dyn_ext != NULL && UTTypeIsDeclared(dyn_ext)) ? 1 : 0;
    check_int("dyn_nonnull", dyn_nonnull, 1);
    check_int("dyn_prefix", dyn_prefix, 1);
    check_int("dyn_is_dynamic", dyn_is_dyn, 1);
    check_int("dyn_is_declared", dyn_is_decl, 0);

    if (dyn_ext != NULL) {
        check_int("dyn_conforms_self", UTTypeConformsTo(dyn_ext, dyn_ext) ? 1 : 0, 1);
        check_int("dyn_equal_self", UTTypeEqual(dyn_ext, dyn_ext) ? 1 : 0, 1);
        CFStringRef dyn_tag =
            UTTypeCopyPreferredTagWithClass(dyn_ext, kUTTagClassFilenameExtension);
        check_str_eq("dyn_roundtrip_ext", dyn_tag, "edencustomext");
        if (dyn_tag != NULL) {
            CFRelease(dyn_tag);
        }
    }

    CFStringRef dyn_data = UTTypeCreatePreferredIdentifierForTag(
        kUTTagClassFilenameExtension, CFSTR("edencustomext"), CFSTR("public.data"));
    int dyn_data_ok = (dyn_data != NULL && UTTypeIsDynamic(dyn_data)) ? 1 : 0;
    check_int("dyn_data_is_dynamic", dyn_data_ok, 1);
    if (dyn_data != NULL) {
        check_int("dyn_data_conforms_data",
                  UTTypeConformsTo(dyn_data, CFSTR("public.data")) ? 1 : 0, 1);
        CFStringRef dyn_data_tag =
            UTTypeCopyPreferredTagWithClass(dyn_data, kUTTagClassFilenameExtension);
        check_str_eq("dyn_data_roundtrip_ext", dyn_data_tag, "edencustomext");
        if (dyn_data_tag != NULL) {
            CFRelease(dyn_data_tag);
        }
        CFRelease(dyn_data);
    }

    /* 7. UTTypeCopyDescription non-empty for standard UTIs including com.adobe.pdf */
    CFStringRef desc_html = UTTypeCopyDescription(CFSTR("public.html"));
    CFStringRef desc_png = UTTypeCopyDescription(CFSTR("public.png"));
    CFStringRef desc_pdf = UTTypeCopyDescription(CFSTR("com.adobe.pdf"));
    check_nonempty_str("desc_html_nonempty", desc_html);
    check_nonempty_str("desc_png_nonempty", desc_png);
    check_nonempty_str("desc_pdf_nonempty", desc_pdf);

    /* 8. OSType declared & dynamic matching */
    CFStringRef os_png =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassOSType, CFSTR("PNGf"), NULL);
    CFStringRef rev_png_os =
        UTTypeCopyPreferredTagWithClass(CFSTR("public.png"), kUTTagClassOSType);
    check_str_eq("ostype_png", os_png, "public.png");
    check_str_eq_exact("rev_png_ostype", rev_png_os, "PNGf");

    CFStringRef dyn_os = UTTypeCreatePreferredIdentifierForTag(kUTTagClassOSType, CFSTR("EDN1"),
                                                               CFSTR("public.data"));
    CFStringRef dyn_os_lo =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassOSType, CFSTR("edn1"), NULL);
    CFStringRef dyn_os_hi =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassOSType, CFSTR("EDN1"), NULL);
    check_int("dyn_ostype_is_dynamic", (dyn_os != NULL && UTTypeIsDynamic(dyn_os)) ? 1 : 0, 1);
    check_int("dyn_ostype_conforms_data",
              (dyn_os != NULL && UTTypeConformsTo(dyn_os, CFSTR("public.data"))) ? 1 : 0, 1);
    CFStringRef dyn_os_tag =
        (dyn_os != NULL) ? UTTypeCopyPreferredTagWithClass(dyn_os, kUTTagClassOSType) : NULL;
    CFStringRef dyn_os_wrong =
        (dyn_os != NULL) ? UTTypeCopyPreferredTagWithClass(dyn_os, kUTTagClassFilenameExtension)
                         : NULL;
    check_str_eq_exact("dyn_ostype_roundtrip", dyn_os_tag, "EDN1");
    check_int("dyn_ostype_wrong_class_null", (dyn_os_wrong == NULL) ? 1 : 0, 1);
    check_int("dyn_ostype_case_ne",
              (dyn_os_hi != NULL && dyn_os_lo != NULL && UTTypeEqual(dyn_os_hi, dyn_os_lo)) ? 1 : 0,
              0);

    /* 9. NSPboardType declared & dynamic matching */
    CFStringRef pb_html = UTTypeCreatePreferredIdentifierForTag(
        kUTTagClassNSPboardType, CFSTR("Apple HTML pasteboard type"), NULL);
    CFStringRef pb_pdf = UTTypeCreatePreferredIdentifierForTag(
        kUTTagClassNSPboardType, CFSTR("Apple PDF pasteboard type"), NULL);
    CFStringRef pb_utf8 = UTTypeCreatePreferredIdentifierForTag(kUTTagClassNSPboardType,
                                                                CFSTR("NSStringPboardType"), NULL);
    CFStringRef rev_html_pb =
        UTTypeCopyPreferredTagWithClass(CFSTR("public.html"), kUTTagClassNSPboardType);
    CFArrayRef rev_pdf_pb_all =
        UTTypeCopyAllTagsWithClass(CFSTR("com.adobe.pdf"), kUTTagClassNSPboardType);
    check_str_eq("pboard_html", pb_html, "public.html");
    check_str_eq("pboard_pdf", pb_pdf, "com.adobe.pdf");
    check_str_eq("pboard_utf8", pb_utf8, "public.utf8-plain-text");
    check_str_eq_exact("rev_html_pboard", rev_html_pb, "Apple HTML pasteboard type");
    check_int("rev_pdf_pboard_all",
              cfarray_contains_exact(rev_pdf_pb_all, "Apple PDF pasteboard type") ? 1 : 0, 1);

    CFStringRef dyn_pb = UTTypeCreatePreferredIdentifierForTag(
        kUTTagClassNSPboardType, CFSTR("com.eden.test.pboard"), CFSTR("public.data"));
    check_int("dyn_pboard_is_dynamic", (dyn_pb != NULL && UTTypeIsDynamic(dyn_pb)) ? 1 : 0, 1);
    check_int("dyn_pboard_conforms_data",
              (dyn_pb != NULL && UTTypeConformsTo(dyn_pb, CFSTR("public.data"))) ? 1 : 0, 1);
    CFStringRef dyn_pb_tag =
        (dyn_pb != NULL) ? UTTypeCopyPreferredTagWithClass(dyn_pb, kUTTagClassNSPboardType) : NULL;
    CFStringRef dyn_pb_wrong =
        (dyn_pb != NULL) ? UTTypeCopyPreferredTagWithClass(dyn_pb, kUTTagClassOSType) : NULL;
    check_str_eq_exact("dyn_pboard_roundtrip", dyn_pb_tag, "com.eden.test.pboard");
    check_int("dyn_pboard_wrong_class_null", (dyn_pb_wrong == NULL) ? 1 : 0, 1);

    /* 10. Custom / unknown tag class must NOT fall back to pboards */
    CFStringRef custom_cls = CFSTR("com.eden.custom-tag-class");
    CFArrayRef html_custom_all = UTTypeCopyAllTagsWithClass(CFSTR("public.html"), custom_cls);
    CFStringRef html_custom_pref =
        UTTypeCopyPreferredTagWithClass(CFSTR("public.html"), custom_cls);
    check_int("custom_cls_html_all_null", (html_custom_all == NULL) ? 1 : 0, 1);
    check_int("custom_cls_html_pref_null", (html_custom_pref == NULL) ? 1 : 0, 1);

    CFStringRef dyn_cust = UTTypeCreatePreferredIdentifierForTag(
        custom_cls, CFSTR("Apple HTML pasteboard type"), NULL);
    check_int("custom_cls_dyn_is_dynamic", (dyn_cust != NULL && UTTypeIsDynamic(dyn_cust)) ? 1 : 0,
              1);
    check_int("custom_cls_dyn_is_declared",
              (dyn_cust != NULL && UTTypeIsDeclared(dyn_cust)) ? 1 : 0, 0);
    CFStringRef dyn_cust_tag =
        (dyn_cust != NULL) ? UTTypeCopyPreferredTagWithClass(dyn_cust, custom_cls) : NULL;
    CFStringRef dyn_cust_pb =
        (dyn_cust != NULL) ? UTTypeCopyPreferredTagWithClass(dyn_cust, kUTTagClassNSPboardType)
                           : NULL;
    check_str_eq_exact("custom_cls_dyn_roundtrip", dyn_cust_tag, "Apple HTML pasteboard type");
    check_int("custom_cls_dyn_pboard_null", (dyn_cust_pb == NULL) ? 1 : 0, 1);
    check_int("custom_cls_dyn_ne_html",
              (dyn_cust != NULL && UTTypeEqual(dyn_cust, CFSTR("public.html"))) ? 1 : 0, 0);

    /* 11. Literal '%' and '_' tags must NOT act as wildcards */
    CFStringRef dyn_pct =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("%"), NULL);
    CFArrayRef all_pct =
        UTTypeCreateAllIdentifiersForTag(kUTTagClassFilenameExtension, CFSTR("%"), NULL);
    int pct_all_ok = 0;
    if (all_pct != NULL && CFArrayGetCount(all_pct) == 1) {
        CFStringRef first = (CFStringRef)CFArrayGetValueAtIndex(all_pct, 0);
        pct_all_ok = (first != NULL && UTTypeIsDynamic(first)) ? 1 : 0;
    }
    CFStringRef dyn_pct_tag =
        (dyn_pct != NULL) ? UTTypeCopyPreferredTagWithClass(dyn_pct, kUTTagClassFilenameExtension)
                          : NULL;
    check_int("pct_is_dynamic", (dyn_pct != NULL && UTTypeIsDynamic(dyn_pct)) ? 1 : 0, 1);
    check_int("pct_is_declared", (dyn_pct != NULL && UTTypeIsDeclared(dyn_pct)) ? 1 : 0, 0);
    check_str_eq_exact("pct_roundtrip", dyn_pct_tag, "%");
    check_int("pct_all_single_dyn", pct_all_ok, 1);

    CFStringRef dyn_und =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("___"), NULL);
    CFArrayRef all_und =
        UTTypeCreateAllIdentifiersForTag(kUTTagClassFilenameExtension, CFSTR("___"), NULL);
    int und_all_ok = 0;
    if (all_und != NULL && CFArrayGetCount(all_und) == 1) {
        CFStringRef first = (CFStringRef)CFArrayGetValueAtIndex(all_und, 0);
        und_all_ok = (first != NULL && UTTypeIsDynamic(first)) ? 1 : 0;
    }
    CFStringRef dyn_und_tag =
        (dyn_und != NULL) ? UTTypeCopyPreferredTagWithClass(dyn_und, kUTTagClassFilenameExtension)
                          : NULL;
    check_int("und_is_dynamic", (dyn_und != NULL && UTTypeIsDynamic(dyn_und)) ? 1 : 0, 1);
    check_int("und_is_declared", (dyn_und != NULL && UTTypeIsDeclared(dyn_und)) ? 1 : 0, 0);
    check_str_eq_exact("und_roundtrip", dyn_und_tag, "___");
    check_int("und_all_single_dyn", und_all_ok, 1);

    /* 12. Cross-class MIME-vs-extension dynamic non-match */
    CFStringRef dyn_mime_html =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, CFSTR("html"), NULL);
    CFStringRef dyn_mime_html_tag =
        (dyn_mime_html != NULL)
            ? UTTypeCopyPreferredTagWithClass(dyn_mime_html, kUTTagClassMIMEType)
            : NULL;
    CFStringRef dyn_mime_html_ext =
        (dyn_mime_html != NULL)
            ? UTTypeCopyPreferredTagWithClass(dyn_mime_html, kUTTagClassFilenameExtension)
            : NULL;
    check_int("cross_mime_html_is_dynamic",
              (dyn_mime_html != NULL && UTTypeIsDynamic(dyn_mime_html)) ? 1 : 0, 1);
    check_int("cross_mime_html_ne_pub_html",
              (dyn_mime_html != NULL && UTTypeEqual(dyn_mime_html, CFSTR("public.html"))) ? 1 : 0,
              0);
    check_int("cross_pub_html_ne_mime_html",
              (dyn_mime_html != NULL && UTTypeEqual(CFSTR("public.html"), dyn_mime_html)) ? 1 : 0,
              0);
    check_int("cross_mime_html_not_conforms_html",
              (dyn_mime_html != NULL && UTTypeConformsTo(dyn_mime_html, CFSTR("public.html"))) ? 1
                                                                                               : 0,
              0);
    check_str_eq("cross_mime_html_roundtrip_mime", dyn_mime_html_tag, "html");
    check_int("cross_mime_html_ext_null", (dyn_mime_html_ext == NULL) ? 1 : 0, 1);

    /* 13. NULL safety (via local vars to avoid -Wnonnull on macOS SDK) */
    CFStringRef null_cf = NULL;
    check_int("null_equal", UTTypeEqual(null_cf, null_cf) ? 1 : 0, 0);
    check_int("null_conforms", UTTypeConformsTo(null_cf, CFSTR("public.data")) ? 1 : 0, 0);
    check_int("null_is_dynamic", UTTypeIsDynamic(null_cf) ? 1 : 0, 0);
    check_int("null_is_declared", UTTypeIsDeclared(null_cf) ? 1 : 0, 0);
    CFStringRef null_pref = UTTypeCreatePreferredIdentifierForTag(null_cf, CFSTR("html"), null_cf);
    check_int("null_create_pref", (null_pref == NULL) ? 1 : 0, 1);
    CFStringRef null_tag = UTTypeCopyPreferredTagWithClass(null_cf, kUTTagClassFilenameExtension);
    check_int("null_copy_tag", (null_tag == NULL) ? 1 : 0, 1);
    CFStringRef null_desc = UTTypeCopyDescription(null_cf);
    check_int("null_copy_desc", (null_desc == NULL) ? 1 : 0, 1);

    if (u_html != NULL) {
        CFRelease(u_html);
    }
    if (u_png != NULL) {
        CFRelease(u_png);
    }
    if (u_txt != NULL) {
        CFRelease(u_txt);
    }
    if (u_json != NULL) {
        CFRelease(u_json);
    }
    if (u_pdf != NULL) {
        CFRelease(u_pdf);
    }
    if (m_html != NULL) {
        CFRelease(m_html);
    }
    if (m_png != NULL) {
        CFRelease(m_png);
    }
    if (m_json != NULL) {
        CFRelease(m_json);
    }
    if (m_pdf != NULL) {
        CFRelease(m_pdf);
    }
    if (rev_html_ext != NULL) {
        CFRelease(rev_html_ext);
    }
    if (rev_html_mime != NULL) {
        CFRelease(rev_html_mime);
    }
    if (rev_png_ext != NULL) {
        CFRelease(rev_png_ext);
    }
    if (rev_png_mime != NULL) {
        CFRelease(rev_png_mime);
    }
    if (rev_pdf_ext != NULL) {
        CFRelease(rev_pdf_ext);
    }
    if (dyn_ext != NULL) {
        CFRelease(dyn_ext);
    }
    if (desc_html != NULL) {
        CFRelease(desc_html);
    }
    if (desc_png != NULL) {
        CFRelease(desc_png);
    }
    if (desc_pdf != NULL) {
        CFRelease(desc_pdf);
    }
    if (os_png != NULL) {
        CFRelease(os_png);
    }
    if (rev_png_os != NULL) {
        CFRelease(rev_png_os);
    }
    if (dyn_os != NULL) {
        CFRelease(dyn_os);
    }
    if (dyn_os_lo != NULL) {
        CFRelease(dyn_os_lo);
    }
    if (dyn_os_hi != NULL) {
        CFRelease(dyn_os_hi);
    }
    if (dyn_os_tag != NULL) {
        CFRelease(dyn_os_tag);
    }
    if (dyn_os_wrong != NULL) {
        CFRelease(dyn_os_wrong);
    }
    if (pb_html != NULL) {
        CFRelease(pb_html);
    }
    if (pb_pdf != NULL) {
        CFRelease(pb_pdf);
    }
    if (pb_utf8 != NULL) {
        CFRelease(pb_utf8);
    }
    if (rev_html_pb != NULL) {
        CFRelease(rev_html_pb);
    }
    if (rev_pdf_pb_all != NULL) {
        CFRelease(rev_pdf_pb_all);
    }
    if (dyn_pb != NULL) {
        CFRelease(dyn_pb);
    }
    if (dyn_pb_tag != NULL) {
        CFRelease(dyn_pb_tag);
    }
    if (dyn_pb_wrong != NULL) {
        CFRelease(dyn_pb_wrong);
    }
    if (html_custom_all != NULL) {
        CFRelease(html_custom_all);
    }
    if (html_custom_pref != NULL) {
        CFRelease(html_custom_pref);
    }
    if (dyn_cust != NULL) {
        CFRelease(dyn_cust);
    }
    if (dyn_cust_tag != NULL) {
        CFRelease(dyn_cust_tag);
    }
    if (dyn_cust_pb != NULL) {
        CFRelease(dyn_cust_pb);
    }
    if (dyn_pct != NULL) {
        CFRelease(dyn_pct);
    }
    if (all_pct != NULL) {
        CFRelease(all_pct);
    }
    if (dyn_pct_tag != NULL) {
        CFRelease(dyn_pct_tag);
    }
    if (dyn_und != NULL) {
        CFRelease(dyn_und);
    }
    if (all_und != NULL) {
        CFRelease(all_und);
    }
    if (dyn_und_tag != NULL) {
        CFRelease(dyn_und_tag);
    }
    if (dyn_mime_html != NULL) {
        CFRelease(dyn_mime_html);
    }
    if (dyn_mime_html_tag != NULL) {
        CFRelease(dyn_mime_html_tag);
    }
    if (dyn_mime_html_ext != NULL) {
        CFRelease(dyn_mime_html_ext);
    }
    if (null_pref != NULL) {
        CFRelease(null_pref);
    }
    if (null_tag != NULL) {
        CFRelease(null_tag);
    }
    if (null_desc != NULL) {
        CFRelease(null_desc);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-UTTYPES-1-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
